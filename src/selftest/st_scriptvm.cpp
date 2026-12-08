// Differential self-tests for the I39 chunk-1 script VM hooks (session 149).
// CScriptVM_ctor/dtor are not testable here: they use Mem_Alloc/Free (the self-test
// process never runs the CRT start-up, selftest.h rule "no heap").
#include "../core/selftest.h"
#include "../game/scriptvm.h"
#include "../game/containers.h"
#include "../data/globals.h"
#include <string.h>

RE_SELFTEST(0x004b3db0, "ScriptVM_WildcardStringMatch", 300) {
    static const char alpha[5] = {'a', 'b', 'c', '*', '?'};
    char *s1 = (char *)st.buf(0, 16);
    char *s2 = (char *)st.buf(1, 16);
    uint32_t pick = st.rand() & 7;
    if (pick == 0) s1 = 0;                       // NULL paths (0x004b3db6 / 0x004b3dbf)
    else {
        size_t n1 = st.range(0, 8);
        for (size_t i = 0; i < n1; ++i) s1[i] = alpha[st.range(0, 4)];
        s1[n1] = 0;
    }
    if (pick == 1) s2 = 0;
    else {
        size_t n2 = st.range(0, 8);
        for (size_t i = 0; i < n2; ++i) s2[i] = alpha[st.range(0, 4)];
        s2[n2] = 0;
    }
    st.ret(st.call<int (__attribute__((fastcall)) *)(const char *, const char *)>(s1, s2));
}

RE_SELFTEST(0x004b1080, "CScriptVM_SetEntryPoint", 300) {
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    for (size_t i = 0; i < sizeof(CScriptVM) / 4; ++i) {   // dirty the three fields
        ((int32_t *)vm)[i] = (int32_t)st.rand();
    }
    int32_t entry = (int32_t)st.rand();
    st.call<void (__attribute__((thiscall)) *)(CScriptVM *, int32_t)>(vm, entry);
}

RE_SELFTEST(0x004b0990, "CCameraController_ExitBuildModeIfMapViewActive", 300) {
    CCameraController *cam = (CCameraController *)st.buf(0, sizeof(CCameraController));
    memset(cam, 0, sizeof(*cam));
    cam->mode38 = (int32_t)st.range(0, 4);
    cam->field3c = (int32_t)st.rand();
    cam->field40 = (int32_t)st.range(0, 4);
    g_MapViewActive_5b7158 = (int32_t)st.range(0, 1);
    g_bMultiplayerMode_5b8868 = (uint8_t)st.range(0, 1);
    st.call<void (__attribute__((thiscall)) *)(CCameraController *)>(cam);
}

// T17 (session 237): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_SetProjectileRegister (0x004b4420,
// __thiscall(CScriptVM*, uint32_t regArg, uint32_t value), RET 8; asm
// 0x004b4420-0x004b455a re-read THIS session; jump table 0x004b4560 is inside
// the function's own tail so only low-byte AL decides the arm).
//
// reg 0 -> vm+0x110; reg 1 -> vm+0x114 THEN (bGlobalVM +0xbc == 0) derefs
// pOwnerFortress +0xf4 with NO null test (0x004b4455-0x004b4467 clears
// [fort+0x1b60]/[+0x1b64]); reg 2..5 -> AND EAX,0xff (0x004b447b) so HIGH BYTES
// OF THE ARG NEVER MATTER, index-2 signed CMP nRegsE (+0xe8, JGE skips);
// reg >=6 -> pCurFortress +0xfc tested non-NULL, (reg&0xff)-6 CMP 5/JA skips,
// cases 6..0xb: rb+0x110, rb[+0xe4][0..3] (rb = [fort+0x1b34]; the array ptr is
// DEREFERENCED WITH NO NULL TEST at 0x004b44e0), rb+0x114 then [fort+0x1b60/64]=0.
// Fixture: both +0xf4 and +0xfc always point at one 0x1b68 fake fortress (so the
// unguarded stores land), its +0x1b34 -> a 0x200 CFortressRegBlock whose +0xe4
// -> a 4-dword array; vm+0xe4 pRegsE -> another 4-dword array, nRegsE pinned 4.
// regArg = random low byte (all of 0..0xff arms incl. 0xc..0xff skip) with random
// high bytes in 1/3 of cases. No return value (EAX undefined at RET 8); every
// touched buffer is an st buffer and gets compared. No globals written.
RE_SELFTEST(0x004b4420, "CScriptVM_SetProjectileRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1b68);
    st.fill(fort, 0x1b68);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x200);
    st.fill(rb, 0x200);
    uint32_t *eArr = (uint32_t *)st.buf(3, 16);      // vm->pRegsE target
    st.fill(eArr, 16);
    uint32_t *rbE = (uint32_t *)st.buf(4, 16);       // rb->arrE4 target
    st.fill(rbE, 16);

    *(void **)(fort + 0x1b34) = rb;
    *(void **)(rb + 0xe4) = rbE;
    *(void **)((uint8_t *)vm + 0xe4) = eArr;                    // pRegsE
    // M145-18 (row t3_s0498_scriptvm): two test gaps, both verified in asm THIS session.
    // (1) The old uniform `st.rand() & 0xff` made 244/256 draws leave as no-ops at
    //     004b44b5 (ADD EAX,-0x6 / CMP EAX,0x5 / JA 0x004b4559), so each of the 12 valid
    //     registers 0x00..0x0b was hit ~0.7 times in 250 cases. The draw is now a ladder:
    //     1/3 walks 0x00..0x0b by st.index, 1/3 random within 0x00..0x0b, 1/3 keeps the
    //     uniform 0x00..0xff (the 0x0c..0xff no-op arms stay covered).
    // (2) nRegsE was hardcoded 4, so with reg 2..5 (idx 0..3) the signed bounds test
    //     004b4483 CMP EAX,EDX / 004b4485 JGE 0x004b4559 never failed and the fall-through
    //     to RET (NOT into the fort chain at 0x004b449c) was untested. nRegsE is random
    //     0..5 now, and a rebuild that sent an out-of-range 2..5 into [fort+0x1b34] would
    //     show up in the compared st.buf cells.
    *(int32_t *)((uint8_t *)vm + 0xe8) = (int32_t)st.range(0, 5);   // nRegsE
    vm->bGlobalVM = (int32_t)st.range(0, 1);
    *(void **)((uint8_t *)vm + 0xf4) = fort;                    // pOwnerFortress, never NULL
    *(void **)((uint8_t *)vm + 0xfc) = (st.range(0, 3) != 0) ? fort : NULL;  // pCurFortress

    uint32_t reg;
    const int pick = (int)(st.index % 3);
    if (pick == 0)      reg = (uint32_t)(st.index % 12);            // cycle the valid regs
    else if (pick == 1) reg = (uint32_t)st.range(0, 0x0b);          // same set, random order
    else                reg = st.rand() & 0xff;                     // no-op arms stay covered
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8);            // high bytes ignored (0x004b447b)
    uint32_t value = st.rand();
    st.call<void (__attribute__((thiscall)) *)(CScriptVM *, uint32_t, uint32_t)>(
        vm, reg, value);
}

// T17 (session 237): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_SetComponentRegister (0x004b4210,
// __thiscall(CScriptVM*, uint32_t regArg, uint32_t value), RET 8 (value at
// [ESP+0x18] after PUSH EBX/EBP/ESI/EDI; EBP=self); asm 0x004b4210-0x004b4405
// re-read THIS session; own jump table 0x004b4408, CMP EAX,5/JA -> 0x18..0x1a
// return at once, AL>=0x1b goes to the pCurComponent arm which only reacts to
// 0x1b (0x004b43e5 JNZ)).
//
// Arms: 0 -> vm+0x108; 1 -> vm+0x10c; 2..0x11 -> AND 0xff, signed CMP
// nRegsD(+0xe0), pRegsD(+0xdc)[AL-2]; 0x12..0x17 -> pCurFortress +0xfc GUARDED
// but rb=[fort+0x1b34] UNGUARDED (0x004b42a2/42b9): rb+0x108, rb+0xdc[0..3]
// (array ptr UNGUARDED 0x004b42c3). 0x17: value==0 (CMP EBX,EDX 0x004b4324) ->
// rb+0x10c=0 then clear the 8-slot target queue of EVERY weapon in
// [fort+0x3d88]: count dword +0x3d8c, weapon-ptr array +0x3d90 (loop
// 0x004b43a4-0x004b43d0, STOSD 8 dwords at weapon+0x160, entry 0 would fault -
// array stays fully valid); value!=0 -> rb+0x10c=value then per weapon CALL
// 0x00445110 (drop-equal-from-queue + clear +0x17c) and 0x00445160 (shift
// +0x160..0x178 into +0x164..0x17c, store value at +0x160) - Ghidra decompile
// THIS session: both touch ONLY [obj+0x160..0x17c] dwords, no dereference.
// 0x1b: pCurComponent(+0x108) guard, value guard, then the same two queue calls
// on it (PUSH value; callee RET 4).
// Fixture: 0x3e00 fake fort (its +0x1b34 -> 0x200 rb whose +0xdc -> 4-dword
// arrDC; +0x3d8c count 0..4; +0x3d90 -> 4 weapon ptrs, all into 0x200 weapon
// buffers); pRegsD -> 4 dwords with nRegsD=4; pCurComponent -> 0x200 (queue
// region compared). pCurFortress NULL in 1/4.
RE_SELFTEST(0x004b4210, "CScriptVM_SetComponentRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x3e00);
    st.fill(fort, 0x3e00);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x200);
    st.fill(rb, 0x200);
    uint32_t *regD = (uint32_t *)st.buf(3, 16);     // vm->pRegsD target
    st.fill(regD, 16);
    uint32_t *arrDC = (uint32_t *)st.buf(4, 16);    // rb->arrDC target
    st.fill(arrDC, 16);
    uint32_t *wpArr = (uint32_t *)st.buf(5, 16);    // [fort+0x3d90] weapon ptrs
    uint8_t *wbuf = (uint8_t *)st.buf(6, 4 * 0x200);
    uint8_t *wep[4];
    for (int k = 0; k < 4; ++k) {
        wep[k] = wbuf + k * 0x200;                  // queue region +0x160..0x17c
        st.fill(wep[k], 0x200);
        wpArr[k] = (uint32_t)(uintptr_t)wep[k];
    }
    uint8_t *comp;

    *(void **)(fort + 0x1b34) = rb;
    *(void **)(rb + 0xdc) = arrDC;
    *(int32_t *)(fort + 0x3d8c) = (int32_t)st.range(0, 4);   // weapon count
    *(void **)(fort + 0x3d90) = wpArr;
    *(void **)((uint8_t *)vm + 0xdc) = regD;                   // pRegsD
    *(int32_t *)((uint8_t *)vm + 0xe0) = 4;                    // nRegsD
    *(void **)((uint8_t *)vm + 0xfc) = (st.range(0, 3) != 0) ? fort : NULL;   // pCurFortress
    comp = (uint8_t *)st.buf(7, 0x200);             // pCurComponent
    st.fill(comp, 0x200);
    *(void **)((uint8_t *)vm + 0x108) = comp;

    uint32_t reg = (st.range(0, 1) ? st.range(0, 0x1b) : st.range(0, 0xff));
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8);
    uint32_t value = (st.range(0, 2) == 0) ? 0 : st.rand();     // hit the 0x17 both-sides split
    st.call<void (__attribute__((thiscall)) *)(CScriptVM *, uint32_t, uint32_t)>(
        vm, reg, value);
}

// T17 (session 237): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_SetStringRegister (0x004b4580,
// __thiscall(CScriptVM*, uint32_t regArg, const char *value), RET 8 (value at
// [ESP+0x14]); asm 0x004b4580-0x004b4992 read fully THIS session; tables read
// via read_memory THIS session: jump 0x004b4998 (9->4603,a->4619,f->4633,
// 3->exit), BYTE table 0x004b49a8 = 00 01 01 01 01 03 02 02 02 02 for reg-9 =
// 0..9, jump 0x004b49b4 (0x16..0x19), jump 0x004b49c4 (0x1a..0x1e)).
//
// Arms (AL, ANDed 0xff before index math at 45a9/45e3/46fd/483b): 0 ->
// vm+0x118=value RAW; 1..8 -> signed CMP (reg-1) nRegsF(+0xf0), pRegsF(+0xec)
// [reg-1] RAW; 9..0x12 -> pCurFortress(+0xfc) guard (rb=[fort+0x1b34] UNGUARDED):
// 9 -> rb+0x118; 0xa..0xd -> [rb+0xec] RAW array, store at +reg*4-0x28 (0..0xc);
// 0xe -> byte-table value 3 = exit; 0xf..0x12 -> CRT_strncpy(rb+reg*0x20+0x1019,
// value, 0x20) + force rb+reg*0x20+0x1038=0 (NULL value: only
// rb+reg*0x20+0x1019=0). rb IS the fortress's own CScriptVM (offsets 0x11f9
// szButtonLabel etc. land exactly) - fixture rb is a 0x1284 buffer.
// 0x13 no-op; 0x14 -> obj=vm+0x100 guard then UNBOUNDED string copy to
// obj+0x17c (value NULL: byte only) - string kept <= 0x40; 0x15 no-op;
// 0x16..0x19 -> global [0x005bc4a8] guard (player table: dest base
// [tbl+0x28]+180*[vm+0xc0]+0x5d/0x71/0x91, [tbl+0x34]+36*[vm+0xc4]+0x10,
// UNBOUNDED copy, NULL byte-arm); 0x1a -> [0x005b6dfc]+0x11d4 UNBOUNDED copy
// then DEREF globals [0x005bc1f8] (byte+1 test, byte+4=1) and [0x005bbe64]
// (byte+1 test, byte+2=1) UNGUARDED (0x004b4884-48a1); 0x1b -> [0x005b6dfc]
// +0x12d4; 0x1c..0x1e -> CRT_strncpy(vm+0x1139/0x1179/0x11b9, value, 0x40) +
// terminator vm+0x1178/0x11b8/0x11f8 (NULL: first byte only). vm+0xc0 pinned
// 0..7, vm+0xc4 pinned 0..31, all UNBOUNDED copies get a string terminated
// within 0x40, and every global pointer above points into st buffers.
RE_SELFTEST(0x004b4580, "CScriptVM_SetStringRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1b38);
    st.fill(fort, 0x1b38);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x1284);     // fortress VM block
    st.fill(rb, 0x1284);
    uint8_t *sm = (uint8_t *)st.buf(3, 0x40);
    st.fill(sm, 0x40);
    uint8_t *obj = (uint8_t *)st.buf(4, 0x400);
    st.fill(obj, 0x400);
    char *str = (char *)st.buf(5, 0x100);
    st.fill(str, 0x100);
    uint8_t *big = (uint8_t *)st.buf(6, 0x3600);    // ptbl | A | B | C | s1 | s2
    st.fill(big, 0x3600);
    uint8_t *ptbl = big, *bufA = big + 0x100, *bufB = big + 0x1100,
            *bufC = big + 0x2100, *s1 = big + 0x3500, *s2 = big + 0x3510;

    *(void **)(fort + 0x1b34) = rb;
    *(void **)(rb + 0xec) = sm + 0x10;              // rb pRegsF-like 4-dword array
    *(void **)((uint8_t *)vm + 0xec) = sm;                     // vm pRegsF (8 dwords)
    *(int32_t *)((uint8_t *)vm + 0xf0) = (int32_t)st.range(0, 8);          // nRegsF
    *(void **)((uint8_t *)vm + 0xfc) = (st.range(0, 3) != 0) ? fort : NULL;
    *(void **)((uint8_t *)vm + 0x100) = (st.range(0, 3) != 0) ? obj : NULL;
    *(int32_t *)((uint8_t *)vm + 0xc0) = (int32_t)st.range(0, 7);          // player index
    *(int32_t *)((uint8_t *)vm + 0xc4) = (int32_t)st.range(0, 31);         // stat index
    *(void **)(ptbl + 0x28) = bufA;
    *(void **)(ptbl + 0x34) = bufB;
    g_GameStats_5bc4a8 = (st.range(0, 3) != 0) ? ptbl : NULL;
    g_HudState_5b6dfc = bufC;
    g_pWorldTerrain_5bc1f8 = s1;
    g_pScreen5bbe64 = (ScreenView5bbe64 *)s2;

    str[st.range(0, 0x3f)] = 0;                     // copy stays <= 0x40
    str[0xff] = 0;
    const char *value = (st.range(0, 3) == 0) ? (const char *)NULL : str;

    uint32_t reg = (st.range(0, 1) ? st.range(0, 0x1e) : st.range(0, 0xff));
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8);
    st.call<void (__attribute__((thiscall)) *)(CScriptVM *, uint32_t, const char *)>(
        vm, reg, value);
}

// T17 (session 237): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_GetFortressRegister (0x004b49e0,
// __thiscall(CScriptVM*, uint32_t regArg), RET 4, result in EAX; asm
// 0x004b49e0-0x004b4b33 re-read THIS session; its own jump table 0x004b4b38 is
// indexed after CMP EAX,5/JA so only AL (0x13..0x18) steers the switch).
//
// AL = index, high arg bytes ignored (TEST AL / CMP AL everywhere, AND EAX,0xff
// at 0x004b4a15/4a47/4ad2/4b08 before index math). Arms: 0/1/2 -> vm +0xf4/+0xfc/
// +0xf8; 3..0x12 -> signed CMP nRegsB(+0xd0) JGE -> 0 else pRegsB(+0xcc)[idx-3];
// 0x13..0x18 -> pCurFortress(+0xfc) TEST/JZ -> 0, rb=[fort+0x1b34]: rb+0xfc,
// rb+0xcc[0..3] (the array pointer DEREFERENCED UNGUARDED at 0x004b4a7a etc.),
// rb+0xf8; 0x19/0x1a -> pCurComponent(+0x108) TEST/JZ -> 0, comp+0x3f0/+0x3f4;
// 0x1b -> global camera [0x005bde80] TEST/JZ then *cam (0x004b4af5-4b03);
// 0x1c -> MOV EAX,[0x00574c80] (startup .data, identical both sides);
// 0x1d -> *pCurFortress ([fort+0], 0x004b4b1a-24); else 0.
// Fixture: nRegsB pinned 4 with a 4-dword pRegsB array (bounds 3..0x12 into
// return-0 arms), one 0x1b68 fake fortress whose +0x1b34 -> a 0x200 regblock
// whose +0xcc -> a 4-dword arrCC array, a 0x400 component and a 0x10 camera
// buffer; [0x005bde80] set to the camera buffer (a global both sides write the
// same value). pCurFortress NULL in 1/4 cases, pCurComponent NULL in 1/4.
RE_SELFTEST(0x004b49e0, "CScriptVM_GetFortressRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1b68);
    st.fill(fort, 0x1b68);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x200);
    st.fill(rb, 0x200);
    uint32_t *regB = (uint32_t *)st.buf(3, 16);      // vm->pRegsB target
    st.fill(regB, 16);
    uint32_t *arrCC = (uint32_t *)st.buf(4, 16);     // rb->arrCC target
    st.fill(arrCC, 16);
    uint8_t *comp = (uint8_t *)st.buf(5, 0x400);     // pCurComponent
    st.fill(comp, 0x400);
    uint8_t *cam = (uint8_t *)st.buf(6, 0x10);       // camera at [0x005bde80]
    st.fill(cam, 0x10);

    *(void **)(fort + 0x1b34) = rb;
    *(void **)(rb + 0xcc) = arrCC;
    *(void **)((uint8_t *)vm + 0xcc) = regB;                    // pRegsB
    *(int32_t *)((uint8_t *)vm + 0xd0) = 4;                     // nRegsB
    *(void **)((uint8_t *)vm + 0xfc) = (st.range(0, 3) != 0) ? fort : NULL;   // pCurFortress
    *(void **)((uint8_t *)vm + 0x108) = (st.range(0, 3) != 0) ? comp : NULL;  // pCurComponent
    g_pCameraController_5bde80 = (CCameraController *)cam;

    uint32_t reg = (st.range(0, 1) ? st.range(0, 0x1d) : st.range(0, 0xff));
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8);
    st.ret(st.call<uint32_t (__attribute__((thiscall)) *)(CScriptVM *, uint32_t)>(
        vm, reg));
}

// T17 (session 237): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_GetWorldObjectRegister (0x004b4b50,
// __thiscall(CScriptVM*, uint32_t regArg), RET 4; asm 0x004b4b50-0x004b4c97
// re-read THIS session; own jump table 0x004b4c9c after CMP EAX,6/JA, index
// = AL ANDed at 0x004b4b78/4baa/4c3e/4c5c).
//
// Arms: 0 -> vm+0x100 (pCurEditorObj); 1 -> vm+0x104; 2..0x11 -> signed CMP
// nRegsC(+0xd8), pRegsC(+0xd4)[AL-2]; 0x12..0x18 -> pCurFortress(+0xfc) guard,
// rb=[fort+0x1b34] NO null test: rb+0x100, rb+0xd4[0..3] (array ptr DEREFED
// UNGUARDED 0x004b4bdd), fort+0x1c00 (0x17, NOT the rb), rb+0x104;
// 0x19/0x1a -> obj=+0x100 guard then obj+0x158 / CALL 0x0044fd70;
// 0x1b -> CALL 0x004578f0 with ECX=[vm+0x14], EDX=&vm+0x10 (NO obj guard,
// 0x004b4c8c-92); 0x1c -> obj guard then CALL 0x00457930 (naked stub: callee
// pops the pushed obj; RET 4). All three callees walk the six layer-list heads
// at 0x0058ad74 + k*0x50 - read_memory THIS session shows those 480 bytes ALL
// ZERO in the image, and WorldEditor_DoesLayerMatchFilter (0x00457980)
// returns false on a zero head (Ghidra decompile THIS session), so
// GetFirst/GetNext/FindLinking return NULL with no dereference of obj
// (GetNext only READS obj[0x00] as its result; FindLinking never touches
// obj); GetFirst also stores the layer counter 0..6 into vm+0x10
// (compared). [vm+0x14] pinned 0..8 (WorldEditor_DoesLayerMatchFilter
// head index *0x50, stays in zeroed .data).
// Fixture: nRegsC pinned 4 + 4-dword pRegsC array, 0x1c04 fake fortress whose
// +0x1b34 -> regblock (rb+0xd4 -> 4-dword arrD4), 0x400 obj buffer NULL in
// 1/4 cases; regArg biased 0..0x1c / full 0..0xff with random high bytes.
RE_SELFTEST(0x004b4b50, "CScriptVM_GetWorldObjectRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1c04);   // +0x1b34 rb, +0x1c00 field
    st.fill(fort, 0x1c04);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x200);
    st.fill(rb, 0x200);
    uint32_t *regC = (uint32_t *)st.buf(3, 16);     // vm->pRegsC target
    st.fill(regC, 16);
    uint32_t *arrD4 = (uint32_t *)st.buf(4, 16);    // rb->arrD4 target
    st.fill(arrD4, 16);
    uint8_t *obj = (uint8_t *)st.buf(5, 0x400);     // pCurEditorObj
    st.fill(obj, 0x400);

    *(void **)(fort + 0x1b34) = rb;
    *(void **)(rb + 0xd4) = arrD4;
    *(void **)((uint8_t *)vm + 0xd4) = regC;                   // pRegsC
    *(int32_t *)((uint8_t *)vm + 0xd8) = 4;                    // nRegsC
    *(void **)((uint8_t *)vm + 0xfc) = (st.range(0, 3) != 0) ? fort : NULL;   // pCurFortress
    *(void **)((uint8_t *)vm + 0x100) = (st.range(0, 3) != 0) ? obj : NULL;   // pCurEditorObj
    *(int32_t *)((uint8_t *)vm + 0x14) = (int32_t)st.range(0, 8);             // filter arg

    uint32_t reg = (st.range(0, 1) ? st.range(0, 0x1c) : st.range(0, 0xff));
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8);
    st.ret(st.call<uint32_t (__attribute__((thiscall)) *)(CScriptVM *, uint32_t)>(
        vm, reg));
}

// T17 (session 237): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_SetWorldObjectRegister (0x004b4060,
// __thiscall(CScriptVM*, uint32_t regArg, uint32_t value), RET 8 (value at
// [ESP+0x10] after PUSH EBX;PUSH ESI); asm 0x004b4060-0x004b41e3 re-read THIS
// session; own jump table 0x004b41e8, CMP EAX,6/JA guard).
//
// AL arms: 0 -> vm+0x100; 1 -> vm+0x104 then bGlobalVM(+0xbc)==0 -> pOwnerFortress
// +0xf4 DEREFED UNGUARDED (0x004b4097 clears fort+0x1b60/64); 2..0x11 -> AND
// 0xff, signed CMP nRegsC(+0xd8), pRegsC(+0xd4)[AL-2]; 0x12..0x18 -> pCurFortress
// +0xFC GUARDED and ALSO rb=[fort+0x1b34] GUARDED (0x004b40ee/0x40fe, unlike the
// getter), then rb+0x100, rb+0xd4[0..3] (array ptr UNGUARDED at 0x004b4135),
// fort+0x1c00 (0x17), rb+0x104 + fort+0x1b60/64=0; AL>=0x19 -> obj=+0x100 guard:
// 0x19 stores obj+0x158=value (0x004b41db), 0x1a CALLs 0x0044fd70 (thiscall obj;
// six layer heads at 0x0058ad74 image-zero -> returns NULL -> JZ 0x004b41c6
// skips the store, verified read_memory THIS session), any other AL -> no-op.
// Fixture: pOwnerFortress always the 0x1c04 fake fort; pCurFortress NULL in
// 1/4; fort+0x1b34 -> 0x200 regblock (NULL in 1/8 to hit the rb guard) whose
// +0xd4 -> a 4-dword arrD4; pRegsC -> 4 dwords, nRegsC=4; obj 0x400 (NULL 1/4).
RE_SELFTEST(0x004b4060, "CScriptVM_SetWorldObjectRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1c04);
    st.fill(fort, 0x1c04);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x200);
    st.fill(rb, 0x200);
    uint32_t *regC = (uint32_t *)st.buf(3, 16);
    st.fill(regC, 16);
    uint32_t *arrD4 = (uint32_t *)st.buf(4, 16);
    st.fill(arrD4, 16);
    uint8_t *obj = (uint8_t *)st.buf(5, 0x400);
    st.fill(obj, 0x400);

    *(void **)(fort + 0x1b34) = (st.range(0, 7) != 0) ? rb : NULL;
    *(void **)(rb + 0xd4) = arrD4;
    *(void **)((uint8_t *)vm + 0xd4) = regC;                   // pRegsC
    *(int32_t *)((uint8_t *)vm + 0xd8) = 4;                    // nRegsC
    vm->bGlobalVM = (int32_t)st.range(0, 1);
    *(void **)((uint8_t *)vm + 0xf4) = fort;                   // pOwnerFortress, never NULL
    *(void **)((uint8_t *)vm + 0xfc) = (st.range(0, 3) != 0) ? fort : NULL;   // pCurFortress
    *(void **)((uint8_t *)vm + 0x100) = (st.range(0, 3) != 0) ? obj : NULL;   // pCurEditorObj

    uint32_t reg = (st.range(0, 1) ? st.range(0, 0x1a) : st.range(0, 0xff));
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8);
    uint32_t value = st.rand();
    st.call<void (__attribute__((thiscall)) *)(CScriptVM *, uint32_t, uint32_t)>(
        vm, reg, value);
}

// T17 (session 238): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_GetProjectileRegister (0x004b4e80,
// __thiscall(CScriptVM*, uint32_t regArg), RET 4, value in EAX; asm
// 0x004b4e80-0x004b4f49 re-read THIS session; own jump table 0x004b4f4c is
// inside the function tail so only low byte AL decides the arm).
//
// reg 0 -> [vm+0x110] (0x004b4e88); reg 1 -> [vm+0x114] (0x004b4e95);
// 2..5 -> AND EAX,0xff (0x004b4ea8) idx=AL-2, SIGNED CMP nRegsE(+0xe8)
// (JGE 0x004b4eb2 skips), return [pRegsE(+0xe4) + idx*4] (0x004b4ebe) else 0;
// >=6 -> pCurFortress(+0xfc) TEST/JZ 0x004b4eca -> 0, then (AL-6) CMP 5/JA
// 0x004b4ed9 -> 0 for 0xc..0xff; rb=[fort+0x1b34] UNGUARDED (0x004b4ee2 etc,
// no TEST after the load), arrE4=[rb+0xe4] UNGUARDED; cases 6..0xb return
// rb+0x110, arrE4[0..3], rb+0x114; fall-through 0x004b4f47 XOR EAX -> 0.
// Fixture mirrors the 0x004b4420 setter test: one 0x1b68 fake fort whose
// +0x1b34 -> 0x200 rb whose +0xe4 -> 4-dword array (always linked so the
// unguarded derefs land whenever pCurFortress != NULL); vm+0xe4 -> 4-dword
// pRegsE, nRegsE=4. pCurFortress NULL in 1/4 (then reg>=6 returns 0 without
// touching fort/rb). regArg random low byte, high bytes garbage in 1/3.
// Return compared via st.ret (uint32). No globals written.
typedef uint32_t (__attribute__((thiscall)) *GetProjReg_t)(CScriptVM *, uint32_t);
RE_SELFTEST(0x004b4e80, "CScriptVM_GetProjectileRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1b68);
    st.fill(fort, 0x1b68);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x200);
    st.fill(rb, 0x200);
    uint32_t *eArr = (uint32_t *)st.buf(3, 16);      // vm->pRegsE target
    st.fill(eArr, 16);
    uint32_t *rbE = (uint32_t *)st.buf(4, 16);       // rb->arrE4 target
    st.fill(rbE, 16);

    *(void **)(fort + 0x1b34) = rb;
    *(void **)(rb + 0xe4) = rbE;
    *(void **)((uint8_t *)vm + 0xe4) = eArr;                    // pRegsE
    // M145-18 (row t3_s0500_scriptvm): same two test gaps as the 0x004b4420 setter, both
    // verified in asm THIS session (0x004b4e80..0x004b4f49). (1) uniform st.rand()&0xff:
    // 004b4ed9 `JA 0x004b4f47` swallowed ~95% of the draws, each valid register 0x00..0x0b
    // hit ~0.7 times in 250 -> ladder over the valid set plus the random no-op arm.
    // (2) nRegsE hardcoded 4 made 004b4eb0 CMP EAX,EDX / 004b4eb2 JGE 0x004b4f47 (SIGNED,
    // EAX = (AL&0xff)-2) always pass for reg 2..5, so the "return 0 at 0x004b4f47" tail
    // was only ever reached through the NULL-fort arm. nRegsE random 0..5 now: the
    // st.ret then compares a genuine out-of-bounds zero against the rebuild's.
    *(int32_t *)((uint8_t *)vm + 0xe8) = (int32_t)st.range(0, 5);   // nRegsE
    *(void **)((uint8_t *)vm + 0xfc) = (st.range(0, 3) != 0) ? fort : NULL;  // pCurFortress

    uint32_t reg;
    const int pick = (int)(st.index % 3);
    if (pick == 0)      reg = (uint32_t)(st.index % 12);            // cycle the valid regs
    else if (pick == 1) reg = (uint32_t)st.range(0, 0x0b);          // same set, random order
    else                reg = st.rand() & 0xff;                     // no-op arms stay covered
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8);            // high bytes ignored
    st.ret(st.call<GetProjReg_t>(vm, reg));
}

// T17 (session 238): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_GetStringRegister (0x004b4f70,
// __thiscall(CScriptVM*, uint32_t regArg), RET 4, EAX = char*; asm
// 0x004b4f70-0x004b5160 re-read THIS session).
//
// reg 0 -> [vm+0x118]; 1..8 -> AND 0xff, idx=AL-1 SIGNED CMP nRegsF(+0xf0),
// [pRegsF(+0xec)+idx*4] else 0; 9..0x12 -> pCurFortress(+0xfc) GUARDED, byte
// table 0x004b5178 = 00 01 01 01 01 02 03 03 03 03 -> switch 0x004b5164
// {4b4fda,4b4fea,4b4ffe,4b5008,4b515d} (read_memory THIS session): 0x09 ->
// [[fort+0x1b34]+0x118] (rb UNGUARDED), 0x0a..0x0d -> [[rb+0xec] + reg*4-0x28]
// (both derefs UNGUARDED), 0x0e -> LEA fort+0x2ed, 0x0f..0x12 -> LEA
// rb+reg*0x20+0x1019; 0x13/0x14 -> pCurEditorObj(+0x100) GUARDED, 0x13 ->
// name table [0x0058bc80[[obj+0x154]*4], 0x14 -> LEA obj+0x17c; 0x15 ->
// pCurComponent(+0x108) GUARDED then [[comp+0x54c]+0] DOUBLE DEREF UNGUARDED;
// 0x16..0x19 -> global [0x005bc4a8] GUARDED, idx [vm+0xc0] (0x17 uses
// [vm+0xc4], stride 76 from [+0x34]; others stride 180 from [+0x28], offs
// 0x5d/0x71/0x91; LEA ONLY, no deref); 0x1a/0x1b -> [0x005b6dfc]+0x11d4/0x12d4
// (no guard), 0x1c..0x1e -> LEA vm+0x1139/0x1179/0x11b9; rest -> 0 (0x4b515d).
// Fixture: fort+0x1b34 -> rb (0x1284, covers reg*0x20+0x1019 = 0x1259),
// rb+0xec -> 4-dword arr, vm+0xec -> 4-dword arr, nRegsF=4; obj 0x180 with
// obj+0x154 pinned 0..63 (64-entry name table, stays in-image); comp 0x550
// with +0x54c -> 16-byte defBuf ([def+0] returned raw); g_GameStats_5bc4a8 ->
// rb and g_pUnk5b6dfc -> fort (arithmetic-only arms, contents from fill);
// vm+0xc0/c4 random. pCurFortress/obj/comp NULL in 1/4 each.
typedef char * (__attribute__((thiscall)) *GetStringReg_t)(CScriptVM *, uint32_t);
RE_SELFTEST(0x004b4f70, "CScriptVM_GetStringRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1b68);
    st.fill(fort, 0x1b68);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x1284);
    st.fill(rb, 0x1284);
    uint32_t *rbF = (uint32_t *)st.buf(3, 16);
    st.fill(rbF, 16);
    uint32_t *vmF = (uint32_t *)st.buf(4, 16);
    st.fill(vmF, 16);
    uint8_t *obj = (uint8_t *)st.buf(5, 0x180);
    st.fill(obj, 0x180);
    uint8_t *comp = (uint8_t *)st.buf(6, 0x550);
    st.fill(comp, 0x550);
    uint32_t *defBuf = (uint32_t *)st.buf(7, 16);
    st.fill(defBuf, 16);

    *(void **)(fort + 0x1b34) = rb;
    *(void **)(rb + 0xec) = rbF;
    *(void **)((uint8_t *)vm + 0xec) = vmF;                   // pRegsF
    *(int32_t *)((uint8_t *)vm + 0xf0) = 4;                   // nRegsF
    *(void **)((uint8_t *)vm + 0xfc) = (st.range(0, 3) != 0) ? fort : NULL;
    *(void **)((uint8_t *)vm + 0x100) = (st.range(0, 3) != 0) ? obj : NULL;
    *(void **)((uint8_t *)vm + 0x108) = (st.range(0, 3) != 0) ? comp : NULL;
    *(uint32_t *)(obj + 0x154) = st.range(0, 63);             // 64-entry name table
    *(void **)(comp + 0x54c) = defBuf;                        // comp->def
    *(void **)(uintptr_t)0x005bc4a8 = rb;                     // g_GameStats (read only)
    *(void **)(uintptr_t)0x005b6dfc = fort;                   // read only

    uint32_t reg = (st.range(0, 3) == 0) ? st.range(0, 0xff) : st.range(0, 0x1e);
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8);
    char *r = st.call<GetStringReg_t>(vm, reg);
    st.ret((uint32_t)(uintptr_t)r);
}

// T17 (session 238): the three VM-reference clearers, asm 0x004bac80/0x004bacf0/
// 0x004bad50 re-read THIS session. Identical shape: __thiscall(ECX=vm, pDead on
// stack, RET 4). Compare+zero the named scalar fields, then a SIGNED-count scan
// (XOR EDX / TEST count / JLE skip) over a dword array: base pointer re-LOADED
// [vm+base] and count re-LOADED [vm+count] every iteration (0x004bacd0/4bace0
// etc), entry==pDead -> store 0 at that entry. pDead is NEVER dereferenced
// (compare only), so it can be any value. No return, no globals.
// Fixture: arr 8 dwords always linked as the array base; count -3..7 (negative
// and 0 take the skip path); each scalar field and one random entry set to
// pDead with prob 1/2 so the compare/zero arms run both ways.

typedef void (__attribute__((thiscall)) *ClearFortressRefs_t)(CScriptVM *, void *);
// 0x004bac80: fields +0xf4 pOwnerFortress (loaded FIRST 0x004bac80), +0xfc
// pCurFortress, +0xf8 pFortressReg2; scan +0xcc pRegsB / +0xd0 nRegsB.
RE_SELFTEST(0x004bac80, "CScriptVM_ClearFortressReferences", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint32_t *arr = (uint32_t *)st.buf(1, 32);
    st.fill(arr, 32);
    int32_t count = (int32_t)st.range(0, 10) - 3;
    *(void **)((uint8_t *)vm + 0xcc) = arr;
    *(int32_t *)((uint8_t *)vm + 0xd0) = count;
    uint32_t dead = (uint32_t)(uintptr_t)arr;             // a buffer address...
    if (st.range(0, 1)) dead = st.rand();                 // ...or any value
    if (st.range(0, 1)) *(uint32_t *)((uint8_t *)vm + 0xf4) = dead;
    if (st.range(0, 1)) *(uint32_t *)((uint8_t *)vm + 0xfc) = dead;
    if (st.range(0, 1)) *(uint32_t *)((uint8_t *)vm + 0xf8) = dead;
    if (count > 0 && st.range(0, 1)) arr[st.range(0, (uint32_t)count - 1)] = dead;
    st.call<ClearFortressRefs_t>(vm, (void *)(uintptr_t)dead);
}

typedef void (__attribute__((thiscall)) *ClearComponentRefs_t)(CScriptVM *, void *);
// 0x004bacf0: fields +0x108 pCurComponent, +0x10c unk_10c; scan +0xdc pRegsD /
// +0xe0 nRegsD (loop 0x004bad28-4bad47).
RE_SELFTEST(0x004bacf0, "CScriptVM_ClearComponentReferences", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint32_t *arr = (uint32_t *)st.buf(1, 32);
    st.fill(arr, 32);
    int32_t count = (int32_t)st.range(0, 10) - 3;
    *(void **)((uint8_t *)vm + 0xdc) = arr;
    *(int32_t *)((uint8_t *)vm + 0xe0) = count;
    uint32_t dead = (uint32_t)(uintptr_t)arr;
    if (st.range(0, 1)) dead = st.rand();
    if (st.range(0, 1)) *(uint32_t *)((uint8_t *)vm + 0x108) = dead;
    if (st.range(0, 1)) *(uint32_t *)((uint8_t *)vm + 0x10c) = dead;
    if (count > 0 && st.range(0, 1)) arr[st.range(0, (uint32_t)count - 1)] = dead;
    st.call<ClearComponentRefs_t>(vm, (void *)(uintptr_t)dead);
}

typedef void (__attribute__((thiscall)) *ClearProjectileRefs_t)(CScriptVM *, void *);
// 0x004bad50: fields +0x110 unk_110, +0x114 unk_114; scan +0xe4 pRegsE /
// +0xe8 nRegsE (loop 0x004bad88-4bada7).
RE_SELFTEST(0x004bad50, "CScriptVM_ClearProjectileReferences", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint32_t *arr = (uint32_t *)st.buf(1, 32);
    st.fill(arr, 32);
    int32_t count = (int32_t)st.range(0, 10) - 3;
    *(void **)((uint8_t *)vm + 0xe4) = arr;
    *(int32_t *)((uint8_t *)vm + 0xe8) = count;
    uint32_t dead = (uint32_t)(uintptr_t)arr;
    if (st.range(0, 1)) dead = st.rand();
    if (st.range(0, 1)) *(uint32_t *)((uint8_t *)vm + 0x110) = dead;
    if (st.range(0, 1)) *(uint32_t *)((uint8_t *)vm + 0x114) = dead;
    if (count > 0 && st.range(0, 1)) arr[st.range(0, (uint32_t)count - 1)] = dead;
    st.call<ClearProjectileRefs_t>(vm, (void *)(uintptr_t)dead);
}

// ===================================================================================
// M138e (session 453): CScriptVM_ExecuteSlice 0x004b10a0 driven by SYNTHETIC multi-
// opcode bytecode programs. Interpreter structure re-read from decomp/strat_all.asm
// THIS session: loop top 0x004b10ee (timer gate: if [ESI+8]!=0 and [ESI+8] >
// [0x005bd94c]+[0x00574cd0] -> exit 0x004b3a51, 0x004b10ee-0x004b1105; yield flag
// [ESI+0xc] 0x004b110b; entry reset [ESI+0x00]!=0 -> [ESI+0x18] = [[ESI+0xb0]] +
// word [[ESI+0xb0]+2*[ESI+4]] 0x004b1114-1132, [ESI+0x9c]=ESI+0x1c 0x004b1127,
// [ESI+0x00]=0, [ESI+0xfc]=[ESI+0xf4] 0x004b113b-3d); fetch/dispatch 0x004b1143-52
// (opcode > 0x96 -> JA 0x004b10ee; jump table 0x004b3a8c, read by Ghidra this
// session); advance 0x004b3a39-49: pIp += (int8)table[pIp[0]], lengths 0x00565e00
// (also [0x00565e05] for opcode 0x05 at 0x004b1205); skipNext 0x004b2017-27 (advance
// past the CURRENT, then enter 0x004b3a3c = skip the FOLLOWING instruction too);
// tail 0x004b3a51-7b (bGlobalVM==0 && [ESI+0xf4]!=0: owner re-read at 0x004b3a6f,
// owner+0x2a8 = owner+0x1b70, owner+0x2b4 = owner+0x1b6c).
// Handler encodings verified in asm this session:
//   00 w16 JMP codeBase+w (0x004b1159-67) | 01 w16 CALL: u16 (ip-base+3) at
//     [ESI+0x9c], pStackPtr+=2, ip=base+w (0x004b116c-1a3) | 02 RET: pStackPtr-=2,
//     u16 -> ip (0x004b11ab-c7) | 03 nYieldFlag=1 -> 0x004b3a39 (0x004b11cf)
//   04 nYieldFlag=1, MP gate 0x004b11e3 MOV CL,[0x005b8868]: 0 -> [0x00574b80]=1,
//     continue loop -> exit via +0xc (0x004b11db-0x004b1200)
//   05 pIp = ip + [0x00565e05] (=1), then normal advance = skip next (0x004b1205)
//   09 i8: sprintf("%d",(int8)ip[1]) -> CALL 0x004b9ff0 color 6 (site 0x004b1596-9d
//     shows the shared PUSH 6/PUSH 0x5bbd60 tail; caseD_09 handler 0x004b140e)
//   1f c w16 f32: prop vs float compare, mode switch table 0x004b3d18 (cases at
//     0x004b1a30..0x004b1a96: 0 C3-eq-or-NaN, 1 !C3, 2 !C0, 3 C3||C0, 4 !(C3||C0),
//     5 C0; c>5 false at 0x004b1b5f); false -> skipNext 0x004b1a39/1a59/... (0x004b19f7)
//   26 w16 i8 pad: SetPropertyFloat(word ip+1, (float)(int8)ip[3]) (0x004b1cab-cc7)
//   27 w16 i16 pad pad: SetPropertyFloat(word ip+1, (float)(int16)ip[3]) (0x004b1ccc)
//   30 r: SetFortressRegister(ip[1], 0) (0x004b1dd0) | 3d r: GetFortressRegister
//     (ip[1]) == NULL -> skipNext (0x004b1f31-c0, TEST EAX/EAX + JZ)
//   35 c prop pad i8 pad: ApplyCompoundAssignment(ip[2] prop, ip[1] op, (float)
//     (int8)ip[4]) (0x004b1e25-44; PUSH order value, DL=op, EAX=prop)
//   39 w16: GetPropertyFloat(w) then FSUB [0x0053d0fc]; shared tail 0x004b1ed5
//     RE-READS [ESI+0x18], takes the same w, FSTPs the float and CALLs
//     SetPropertyFloat (0x004b1eaf-ee8; 0x3a = same with [0x0053d100])
//   59 i8 pad: uWaitUntilTick = (int8)ip[1] + [0x005bd94c] + [0x00574cd0]
//     (0x004b2ce8-0d0f) | 86 i8 pad: FILD, FSTP dword [ESI+0x9c], pStackPtr+=4
//     (0x004b387e-8ab) | 8a r: EAX=GetFortressRegister(ip[1]), MOV [pStackPtr],EAX,
//     +4 (0x004b38d5-0x004b3925) | 90 r: pStackPtr-=4, dword -> SetFortressRegister
//     (ip[1], val) (0x004b3959-0x004b3a18 advance) | 95: pStackPtr-=2 (0x004b3a09-12)
// Lengths from the 0x00565e00 table (Ghidra read_memory this session): 00/01=3,
// 02/03/04/05=1, 09=2, 1f=8, 26=5, 27=7, 30=2, 35=6, 39=3, 3d=2, 59=3, 86=3, 8a=2,
// 90=2, 95=1.
// Fixture: fortress VM (bGlobalVM=0, pOwnerFortress=fort) so the tail copy runs;
// [0x005b8868]=0 keeps opcode 0x04 on the global store, never the MP fortress path;
// pCurFortress (st.fill junk) is overwritten by the entry reset / entry copy before
// any use. All opcodes run to a yield or a future sleep - never opcode > 0x96, and
// the code buffer is filled with 0x03 (yield) so a stray fetch cannot loop forever.
typedef void (__attribute__((thiscall)) *ExecuteSlice_t)(CScriptVM *);
RE_SELFTEST(0x004b10a0, "CScriptVM_ExecuteSlice", 240)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    int32_t *regsA = (int32_t *)st.buf(1, 0x100);
    uint8_t *code = (uint8_t *)st.buf(2, 256);
    int32_t *regsB = (int32_t *)st.buf(3, 0x20);
    uint8_t *fort = (uint8_t *)st.buf(4, 0x4800);
    uint8_t *regsCDE = (uint8_t *)st.buf(5, 0x60);
    int32_t *regsF = (int32_t *)st.buf(6, 0x40);
    st.fill(vm, sizeof(CScriptVM));
    st.fill(regsA, 0x100);
    st.fill(regsB, 0x20);
    st.fill(regsCDE, 0x60);
    st.fill(regsF, 0x40);
    memset(fort, 0, 0x4800);
    memset(code, 0x03, 256);                       // stray fetch -> yield, never a hang
    *(int32_t *)(fort + 0x1b6c) = (int32_t)st.rand();
    *(float *)(fort + 0x1b70) = (float)((int32_t)st.range(0, 2000) - 1000);

    int c3 = (int)st.range(0, 255) - 128;          // opcode 26 int8 const
    uint32_t op = st.range(0, 4);                  // opcode 35 compound op
    int m1 = (int)st.range(1, 127);                // opcode 35 int8 (never 0)
    uint32_t md = st.range(0, 6);                  // 1f compare mode (6 -> op>5 false)
    static const float kRhs[4] = { 0.5f, -2.0f, 0.0f, 300.0f };
    float rhs = kRhs[st.range(0, 3)];
    uint32_t p0 = st.range(0, 5), p1 = st.range(0, 5), p2 = st.range(0, 5);
    uint32_t r1 = st.range(0, 9), r3 = st.range(0, 9), r4 = st.range(0, 9),
             r5 = st.range(0, 9), r2 = st.range(3, 9);   // 30: pRegsB slots only
    int c4 = (int)st.range(0, 255) - 128;
    int i16 = (int)st.range(0, 65535) - 32768;     // opcode 27 int16
    int pv = (int)st.range(0, 255) - 128;          // 86/09 operands
    int tt = (st.range(0, 3) == 0) ? (int)st.range(1, 40)   // sleep into future: stop
                                   : -(int)st.range(0, 30); // sleep past: continue
    if (st.range(0, 3) == 0) regsB[0] = 0;         // GetFortress(3) NULL case for 3d

    *(uint16_t *)(code + 0) = 16;                  // entry 0: arithmetic/cond/sleep chain
    *(uint16_t *)(code + 2) = 64;                  // entry 1: CALL/RET sub-chunk
    *(uint16_t *)(code + 4) = 83;                  // entry 2: 05 skip test
    *(uint16_t *)(code + 6) = 92;                  // entry 3: 04 yield + end
    size_t q = 16;
    code[q] = 0x26; *(uint16_t *)(code + q + 1) = (uint16_t)p0;
    code[q + 3] = (uint8_t)c3; q += 5;
    code[q] = 0x35; code[q + 1] = (uint8_t)op; code[q + 2] = (uint8_t)p0;
    code[q + 4] = (uint8_t)m1; q += 6;
    code[q] = 0x39; *(uint16_t *)(code + q + 1) = (uint16_t)p1; q += 3;
    code[q] = 0x1f; code[q + 1] = (uint8_t)md; *(uint16_t *)(code + q + 2) = (uint16_t)p0;
    *(float *)(code + q + 4) = rhs; q += 8;
    code[q] = 0x26; *(uint16_t *)(code + q + 1) = (uint16_t)p2;
    code[q + 3] = (uint8_t)c4; q += 5;
    code[q] = 0x3d; code[q + 1] = (uint8_t)r1; q += 2;
    code[q] = 0x30; code[q + 1] = (uint8_t)r2; q += 2;
    code[q] = 0x86; code[q + 1] = (uint8_t)pv; q += 3;
    code[q] = 0x90; code[q + 1] = (uint8_t)r3; q += 2;
    code[q] = 0x8a; code[q + 1] = (uint8_t)r4; q += 2;
    code[q] = 0x90; code[q + 1] = (uint8_t)r5; q += 2;
    code[q] = 0x59; code[q + 1] = (uint8_t)tt; q += 3;
    code[q] = 0x09; code[q + 1] = (uint8_t)pv; q += 2;
    code[q] = 0x03; q += 1;                        // yield at 61
    code[64] = 0x01; *(uint16_t *)(code + 65) = 74;
    code[67] = 0x26; *(uint16_t *)(code + 68) = (uint16_t)p1; code[70] = (uint8_t)c4;
    code[72] = 0x03;
    code[74] = 0x27; *(uint16_t *)(code + 75) = (uint16_t)p2;
    *(int16_t *)(code + 77) = (int16_t)i16;
    code[81] = 0x02;                               // RET -> 67
    code[83] = 0x05;
    code[84] = 0x26; *(uint16_t *)(code + 85) = (uint16_t)p2; code[87] = (uint8_t)c3;
    code[89] = 0x03;
    code[92] = 0x04;

    g_TickCounter = 0x00010000u;                   // 0x005bd94c (loop gate + sleeps)
    g_TickInFrame = 0x20u;                         // 0x00574cd0
    g_bMultiplayerMode_5b8868 = 0;
    vm->pCodeBase = code;
    vm->pIp = code + st.range(0, 100);             // junk: entry reset overwrites it
    vm->pStackPtr = vm->abStack + 2u * st.range(0, 8);
    vm->nEntryIndex = (int32_t)st.range(0, 3);
    vm->bResetEntryPoint = (st.range(0, 4) == 0) ? 0 : 1;
    vm->uWaitUntilTick = (st.range(0, 3) == 0) ? (st.range(0, 1) ? 5u : 0x100000u) : 0u;
    vm->pRegsA = regsA; vm->nRegsA = 0x40;
    vm->pRegsB = regsB; vm->nRegsB = 8;
    vm->pRegsC = (int32_t *)(regsCDE + 0x00); vm->nRegsC = 4;
    vm->pRegsD = (int32_t *)(regsCDE + 0x20); vm->nRegsD = 4;
    vm->pRegsE = (int32_t *)(regsCDE + 0x40); vm->nRegsE = 4;
    vm->pRegsF = regsF; vm->nRegsF = (int32_t)st.range(0, 4);
    vm->bGlobalVM = 0;
    vm->pOwnerFortress = (CFortress *)fort;
    st.call<ExecuteSlice_t>(vm);
    // timeslice resume: a future sleep left pIp inside the program; raise the clock
    // and run again (the entry flag is clear, so it resumes without re-entering).
    if (vm->nYieldFlag == 0 && vm->uWaitUntilTick != 0 && vm->bResetEntryPoint == 0) {
        g_TickCounter = 0x00020000u;
        st.call<ExecuteSlice_t>(vm);
    }
}

// ---- M138e batch 2 (session 453): the six I41-chunk mission-VM helpers. Prologues
// re-read from decomp/strat_all.asm THIS session (fnctx/sed); rebuilt C bodies:
// src/game/scriptvm.cpp:4247..4500 (session 161). ----

// 0x004b9b00 GetFortressToFortressDistance: thiscall(self, mode BYTE [E+4], f1 [E+8],
// f2 [E+0xc]), RET 0xc. 0x004b9b00-9c47: f1/f2 NULL or mode!=0 -> FLD [0x0053d104]=0.0;
// (f1+0x2e0 & 0x200000)==0 && (f2+0x2e0&3)==1 -> sqrt raw-path * (float)[0x0053d114]
// (x10.0, 0x004b9b77); else [f1+0x1bc8]!=0 -> CALL 0x004bb2b0 (waypoint table, kept
// OFF here by +0x1bc8=0; tested under its own VA); else plain sqrt. sqrt arg:
// FSUB raw, FST float slot, FMUL slot + FMUL ST2 raw (0x004b9b61-71).
typedef long double (__attribute__((thiscall)) *FortFortDist_t)(
    CScriptVM *, uint32_t, CFortress *, CFortress *);
RE_SELFTEST(0x004b9b00, "CScriptVM_GetFortressToFortressDistance", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *f1 = (uint8_t *)st.buf(1, 0x4800);
    uint8_t *f2 = (uint8_t *)st.buf(2, 0x4800);
    st.fill(f1, 0x4800);
    st.fill(f2, 0x4800);
    // M135h: arm the waypoint branch (0x004b9b85 MOV ESI,[f1+0x1bc8] /
    // 0x004b9b8f body / CALL 0x004bb2b0 at 0x004b9bf5) in 1/3 of the cases.
    // g_NavNextHop_58a018 is pinned NULL so 0x004bb2b0 takes its own
    // early-return (0x004bb2da JZ -> 0x004bbe51 FLD [ESP+0x34]) on BOTH sides
    // without touching the nav fixture; its graph arms are covered under
    // 0x004bb2b0's own test.
    *(uint32_t *)(f1 + 0x1bc8) = (st.range(0, 2) == 0) ? (st.rand() | 1u) : 0u;
    *(uint32_t *)(f2 + 0x1bc8) = 0;
    g_NavNextHop_58a018 = NULL;
    if (st.range(0, 3) == 0) {                          // steer the 0x2e0 flag gates
        *(uint32_t *)(f1 + 0x2e0) = st.rand();
        *(uint32_t *)(f2 + 0x2e0) = st.range(0, 1) ? 1u : st.rand();
    }
    CFortress *p1 = (st.range(0, 7) == 0) ? NULL : (CFortress *)f1;
    CFortress *p2 = (st.range(0, 7) == 0) ? NULL : (CFortress *)f2;
    // M135h: the 0x004b9b29 gates need mode's BYTE (MOV BL,[E+4]/TEST BL at
    // 0x004b9b1d) to be 0: pass BL==0 in 3/4 of the cases. Before this the
    // random st.rand() almost always had BL != 0 and NOTHING past 0x004b9b23
    // was ever reached (4 of 11 blocks).
    uint32_t mode = (st.range(0, 3) == 0) ? st.rand() : (st.rand() & 0xffffff00u);
    st.ret_ld(st.call<FortFortDist_t>(vm, mode, p1, p2));
}

// 0x004b9c50 GetObjectToFortressDistance: thiscall(self, mode BYTE, pObj [E+8],
// pFort [E+0xc]), RET 0xc (0x004b9c50-9d2f): NULL/mode!=0 -> 0.0; [pFort+0x1bc8]!=0
// -> CALL 0x004bb2b0 (kept off); else sqrt(obj+0x14 - fort+0x1fc, obj+0x1c - fort+0x200).
typedef long double (__attribute__((thiscall)) *ObjFortDist_t)(
    CScriptVM *, uint32_t, CEditorPlacedObject *, CFortress *);
RE_SELFTEST(0x004b9c50, "CScriptVM_GetObjectToFortressDistance", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *obj = (uint8_t *)st.buf(1, 0x200);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x4800);
    st.fill(obj, 0x200);
    st.fill(fort, 0x4800);
    // M135h (see the 0x004b9b00 test for the why): mode BYTE gate 0 at
    // 0x004b9c65-ish, waypoint arm [pFort+0x1bc8] != 0 (0x004b9c79/0x004b9c83,
    // CALL 0x004b9ce3) in 1/3 of the cases, nav graph pinned off; the plain
    // sqrt tail 0x004b9cf0 runs otherwise.
    *(uint32_t *)(fort + 0x1bc8) = (st.range(0, 2) == 0) ? (st.rand() | 1u) : 0u;
    g_NavNextHop_58a018 = NULL;
    CEditorPlacedObject *po = (st.range(0, 7) == 0) ? NULL : (CEditorPlacedObject *)obj;
    CFortress *pf = (st.range(0, 7) == 0) ? NULL : (CFortress *)fort;
    uint32_t mode = (st.range(0, 3) == 0) ? st.rand() : (st.rand() & 0xffffff00u);
    st.ret_ld(st.call<ObjFortDist_t>(vm, mode, po, pf));
}

// 0x004b9d40 GetFortressToObjectDistance: same with the args SWAPPED: pFort [E+8]
// (waypoint gate read from the FORT: MOV ESI,[EAX+0x1bc8] 0x004b9d69), pObj [E+0xc].
// M145-18 (row t3_s0500_scriptvm): both claims TRUE, verified in asm THIS session
// (0x004b9d40..0x004b9e1f dump). (1) mode was the raw st.rand(): only its LOW BYTE
// is tested (MOV BL,[E+0x4] 004b9d5d / TEST BL,BL / JNZ 004b9e14), so ~99.6% of the
// 250 cases returned FLD [0x0053d104] and the sqrt tail 0x004b9de0..0a and the
// waypoint CALL 0x004b9dd3 NEVER RAN (the mode fix is the M135h recipe of the
// 0x004b9b00/0x004b9c50 tests). (2) fort+0x1bc8 was hardcoded 0; now non-zero in
// 1/3 of the cases (004b9d69/004b9d71), with g_NavNextHop_58a018 pinned NULL so the
// callee takes its own straight-line early return (MOV EAX,[0x0058a018] 004bb2da /
// JZ 004bbe51 004bb2fb) on both sides; the nav-graph arms stay under 0x004bb2b0's
// own test. The sqrt leg is now really compared: x87expr 0x004b9d40 gives
//   004b9df6 slot[E+0x4] = ([EDX+0x14] - [EAX+0x1fc])  and
//   sqrt( dx_raw * slot + dz_raw * dz_raw ),
// which is what src/game/scriptvm.cpp:4335-4338 writes (volatile float dxr).
typedef long double (__attribute__((thiscall)) *FortObjDist_t)(
    CScriptVM *, uint32_t, CFortress *, CEditorPlacedObject *);
RE_SELFTEST(0x004b9d40, "CScriptVM_GetFortressToObjectDistance", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x4800);
    uint8_t *obj = (uint8_t *)st.buf(2, 0x200);
    st.fill(fort, 0x4800);
    st.fill(obj, 0x200);
    *(uint32_t *)(fort + 0x1bc8) = (st.index % 3 == 0) ? (st.rand() | 1u) : 0u;
    g_NavNextHop_58a018 = NULL;
    CFortress *pf = (st.range(0, 7) == 0) ? NULL : (CFortress *)fort;
    CEditorPlacedObject *po = (st.range(0, 7) == 0) ? NULL : (CEditorPlacedObject *)obj;
    uint32_t mode = (st.range(0, 3) == 0) ? st.rand() : (st.rand() & 0xffffff00u);
    st.ret_ld(st.call<FortObjDist_t>(vm, mode, pf, po));
}

// 0x004b9e30 GetObjectToObjectDistance: thiscall(self, mode BYTE, o1 [E+8], o2
// [E+0xc]), RET 0xc (0x004b9e30-9f0d): NULL/mode!=0 -> 0.0; the waypoint CALL 0x004bb2b0
// runs ONLY when self+0xfc (pCurFortress) != 0 AND [that+0x1bc8] != 0 (0x004b9e59-6b).
// M145-18 (row t3_s0501_scriptvm): claims TRUE, verified in asm THIS session
// (0x004b9e30..0x004b9f0d dump). (1) raw st.rand() mode: only the LOW BYTE gates
// (MOV BL,[E+0x4] 004b9e4d / TEST BL,BL / JNZ 004b9f02) -> ~99.6% early 0.0, the
// sqrt tail 0x004b9ed4..f8 and the waypoint leg never ran. (2) the pCurFortress arm
// only ever had i1bc8 == 0, so BOTH gates of 004b9e61/004b9e6b were on the same side
// and the CALL 0x004b9ec7 was never executed. Now: pCurFortress NULL 1/8 (the JZ
// arm), else a fort whose +0x1bc8 is non-zero 1/3 of the time, g_NavNextHop_58a018
// pinned NULL (callee MOV EAX,[0x0058a018] 004bb2da / JZ 004bbe51 - same straight-line
// distance on both sides). x87expr 0x004b9e30 for the sqrt leg:
//   004b9ee4 slot[E+0x4] = ([EDX+0x14] - [EAX+0x14]),
//   sqrt( dx_raw * slot + dz_raw * dz_raw )  -> scriptvm.cpp:4359-4362.
typedef long double (__attribute__((thiscall)) *ObjObjDist_t)(
    CScriptVM *, uint32_t, CEditorPlacedObject *, CEditorPlacedObject *);
RE_SELFTEST(0x004b9e30, "CScriptVM_GetObjectToObjectDistance", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *o1 = (uint8_t *)st.buf(1, 0x200);
    uint8_t *o2 = (uint8_t *)st.buf(2, 0x200);
    st.fill(o1, 0x200);
    st.fill(o2, 0x200);
    if (st.range(0, 7) == 0) {                          // NULL pCurFortress arm 004b9e61
        vm->pCurFortress = NULL;
    } else {
        uint8_t *fort = (uint8_t *)st.buf(3, 0x4800);
        st.fill(fort, 0x4800);
        *(uint32_t *)(fort + 0x1bc8) = (st.index % 3 == 0) ? (st.rand() | 1u) : 0u;
        g_NavNextHop_58a018 = NULL;
        vm->pCurFortress = (CFortress *)fort;
    }
    CEditorPlacedObject *p1 = (st.range(0, 7) == 0) ? NULL : (CEditorPlacedObject *)o1;
    CEditorPlacedObject *p2 = (st.range(0, 7) == 0) ? NULL : (CEditorPlacedObject *)o2;
    uint32_t mode = (st.range(0, 3) == 0) ? st.rand() : (st.rand() & 0xffffff00u);
    st.ret_ld(st.call<ObjObjDist_t>(vm, mode, p1, p2));
}

// 0x004b9f10 ApplyCompoundAssignment: thiscall(self, propId BYTE [E+4], op [E+8],
// val float [E+0xc]), RET 0xc (0x004b9f10-9fdc): propId AND 0xff, switch table
// 0x004b9fe0: 0 FADD / 1 FSUB / 2 FMUL / 3 FDIV of the RAW 80-bit GetPropertyFloat
// (0x004b7920) result with (float val) [E+0xc], then FSTP float -> SetPropertyFloat
// (0x004b51b0); op 3 FIRST tests FCOMP [0x0053d104]: C3 (val == 0.0f OR NaN) ->
// store 0.0 instead (0x004b9f96-ca); op > 3 -> nothing (JA 0x004b9fda falls into the
// epilogue). propId > 0x3f routes through the fort/obj/comp groups (gates seen at
// 0x004b51ed-0x004b521e).
typedef void (__attribute__((thiscall)) *Compound_t)(CScriptVM *, uint32_t, uint32_t,
                                                     float);
RE_SELFTEST(0x004b9f10, "CScriptVM_ApplyCompoundAssignment", 300)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    int32_t *regsA = (int32_t *)st.buf(1, 0x100);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x4800);
    uint8_t *objcomp = (uint8_t *)st.buf(3, 0x600);     // pObj @0, pComp @0x200
    uint8_t *cam = (uint8_t *)st.buf(4, 0x100);
    st.fill(regsA, 0x100);
    st.fill(fort, 0x4800);
    st.fill(objcomp, 0x600);
    st.fill(cam, 0x100);
    *(uint32_t *)(fort + 0x4700) = 1;                   // setter fort-group gate
    vm->pRegsA = regsA;
    vm->nRegsA = 0x40;
    vm->pCurFortress = (CFortress *)fort;
    vm->pCurEditorObj = (CEditorPlacedObject *)objcomp;
    vm->pCurComponent = (CFortressComponent *)(objcomp + 0x200);
    g_pCameraController_5bde80 = (CCameraController *)cam;
    // callee zero-extends the byte: MOVZX DI,byte [ESP+0xc] -> E+0x4 at 0x004b9f2d,
    // so propId effectively covers 0..0xff (VM regs / fort / world+comp groups).
    g_ClockPauseCount_5bd960 = 1;              // the prop arms reach timeGetTime only
    g_ClockPausedAt_5bd964 = 0x00123456u;      // via the un-paused clock branch
    // M145-18 (row t3_s0501_scriptvm): both claims TRUE, verified in asm THIS session
    // (0x004b9f10..0x004b9fdc dump). (1) op was the raw st.rand(): 004b9f15 AND EAX,0xff
    // then 004b9f1b CMP EAX,3 / 004b9f20 JA 0x004b9fda, so ~98.4% of the 300 cases took
    // the no-op and each switch case (0 FADD 004b9f3b / 1 FSUB / 2 FMUL / 3 FDIV) ran
    // ~1.2 times. The op byte is now a 5-cycle ladder: cases 0,1,2,3 each 1/5, byte 4
    // (the JA no-op) 1/5, and high-byte garbage kept in 1/3 (proves the AND 0xff).
    // (2) val was (float)(int32_t)st.rand() - a NUMERIC cast, so despite the old comment
    // it never held a 0.0 or NaN bit pattern: the case-3 gate 004b9f96 FLD val /
    // 004b9f9a FCOMP dword [0x0053d104] / TEST AH,0x40 / JNZ 0x004b9fca (C3 = equal OR
    // unordered -> SetPropertyFloat(prop,0.0f) at 0x004b9fd0, NO getter call) never ran.
    // val is now a raw bit pattern: +0.0 and a quiet NaN in 1/4 of the cases each,
    // masked finite bits in 1/4, arbitrary (inf/nan/denormal) in 1/4. The rebuild's
    // `val != 0.0f && val == val` guard (scriptvm.cpp:4397) is what this arms.
    uint32_t prop = (st.range(0, 1) == 0) ? st.range(0, 0x3f) : st.range(0, 0xff);
    const int k = (int)(st.index % 5);
    uint32_t opbyte = (uint32_t)(k == 4 ? 4 : k);
    if (st.range(0, 2) == 0) opbyte |= (st.rand() << 8);      // AND EAX,0xff ignores them
    const int vq = (int)(st.index % 4);
    uint32_t vbits = (vq == 0) ? 0x00000000u                  // +0.0f  -> C3 set
                 : (vq == 1) ? 0x7fc00001u                    // qNaN   -> C3 set (unordered)
                 : (vq == 2) ? (st.rand() & 0x807fffffu)      // finite (maybe denormal)
                 : st.rand();                                 // arbitrary
    float val;
    memcpy(&val, &vbits, sizeof val);                         // bits, NOT a numeric cast
    st.call<Compound_t>(vm, prop, opbyte, val);
}

// 0x004b9ff0 PrintMessageToLog: thiscall(self, msg [E+4], color [E+8]), RET 8
// (0x004b9ff0-ba25b). Color byte source switch table 0x004ba260 (Ghidra read this
// session): 0..3 -> [0x005b702b + color*3*8] (LEA 0x004ba00c), 4 -> [0x00576959],
// 5 -> [0x0057695f], 6 -> [0x0057695d], 7 -> [0x0057695b], 8 -> [0x00576961],
// > 8 -> [0x00576958] (JA 0x004ba040). bGlobalVM!=0 && [0x005b6dfc]!=0 takes the HUD
// path (timeGetTime via [0x006007b0] 0x004ba088 - NONDET, kept OFF with bGlobalVM=0);
// ring path 0x004ba1f3: consoleWriteIdx++ wrapping (signed CMP 0x10 -> 0), strncpy
// (CRT 0x00528220) msg into consoleLines[idx] cap 0xff, NUL at +0x21f,
// consoleLineColors[idx] = BL (0x004ba223-4a). consoleWriteIdx pinned 0..15 so the
// line offset EAX<<8 stays inside the VM buffer (0x004ba202).
typedef void (__attribute__((thiscall)) *Print_t)(CScriptVM *, const char *, int32_t);
// M135h: the HUD arm (0x004ba046..0x004ba1e0, 13 of the 20 blocks) is now the
// DEFAULT (3/4 of the cases) and the plain ring path (0x004ba1f3-0x004ba24a)
// keeps 1/4 plus the bGlobalVM!=0/HudState==NULL variant that falls through to
// it via the second guard (0x004ba05c).
RE_SELFTEST(0x004b9ff0, "CScriptVM_PrintMessageToLog", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    char *msg = (char *)st.buf(1, 240);
    int hudArm = (st.range(0, 3) != 0);
    vm->bGlobalVM = (uint32_t)hudArm;
    // The 1998 CBitmapFont_CountWrappedLines (CALL 0x00471fa0 at 0x004ba0da)
    // strcpy's the whole string into its 240-byte frame buffer ([ESP+0x20] in
    // SUB ESP,0x110): keep len <= 235 so the original never overruns its frame.
    uint32_t len = (uint32_t)st.range(0, 235);
    // Bytes 0x20..0x7e ONLY: WrapLineToWidth primes charWidth with the STRING
    // POINTER (0x00471ec5) and control/0x80+ bytes at a line start keep that
    // value (0x00471f13 JLE path), making it return 0 chars at i=0 ->
    // CountWrappedLines' do/while (offset < totalLen, 0x00472037) never
    // terminates. maxWidth (MOVSX [layout+0x116]) stays >= 2 for the same
    // reason (curWidth >= maxWidth at i=0 otherwise, 1-width glyphs + 1).
    for (uint32_t i = 0; i < len; ++i)
        msg[i] = (char)st.range(0x20, 0x7e);
    msg[len] = 0;
    uint8_t *hudst = (uint8_t *)st.buf(2, 0x100);   // g_HudState_5b6dfc: the only
    st.fill(hudst, 0x100);                          // write here is
                                                    // CHudManager_InvalidateStatusPanel's
                                                    // MOV dword [ECX+0x48],1 (0x0047e980)
    uint8_t *layout = (uint8_t *)st.buf(3, 0x200);  // g_pHudLayout_5b6e10: +0x0b fontIdx,
    st.fill(layout, 0x200);                         // +0x116 maxWidth, +0x3f ring rows
    g_pHudLayout_5b6e10 = layout;
    g_HudState_5b6dfc = (hudArm && st.range(0, 5) != 0) ? (void *)hudst : NULL;
    *(int16_t *)(layout + 0x116) = (int16_t)st.range(2, 60);
    layout[0x3f] = (uint8_t)st.range(1, 17);        // with consoleWriteIdx 0..20 both
    layout[0x0b] = (uint8_t)st.range(0, 3);         // no-wrap and >=-rows wrap arms
                                                    // (0x004ba0f8 JL / 0x004ba0fc) fire
    vm->consoleWriteIdx = (int32_t)st.range(0, 20);
    // Clock gate 0x004ba062-0x004ba094: the paused arm (g_ClockPauseCount != 0)
    // loads g_ClockPausedAt_5bd964; the non-paused arm CALLs the real
    // timeGetTime and its result only lands in
    // g_nHudMessageExpireTime_5b70f8 -> st.ignore those 4 bytes (NONDET).
    g_ClockPauseCount_5bd960 = (int32_t)st.range(0, 1);
    g_ClockPausedAt_5bd964 = st.rand();
    g_ClockBaseTick_5bd968 = st.rand();
    st.ignore(0x005b70f8, 4);
    // Game-mode-8 voice cue (0x004ba0b2-0x004ba0bd): SoundAccumChannel 0x005221c0
    // queues channelIdx 0xc4 = 196; its channelTable pointer (+0x394, entry
    // stride 0x1c per msound.h static_asserts) points at an array whose
    // soundIdx is -1 in every entry, so SoundQueueChannel 0x005221e0 returns at
    // its soundIdx guard on both sides - no fault, no clock, no queue write.
    uint8_t *smgr = (uint8_t *)st.buf(4, 0x800);
    uint8_t *chent = (uint8_t *)st.buf(5, 200 * 0x1c);
    *(void **)(smgr + 0x394) = chent;
    for (int e = 0; e < 200; ++e)
        *(int16_t *)(chent + e * 0x1c) = -1;
    g_SoundMgr_5b78c8 = (SoundManager *)smgr;
    g_GameMode_5ba2dc = (uint8_t)((st.range(0, 3) == 0) ? 8 : st.range(0, 255));
    st.call<Print_t>(vm, msg, (int32_t)st.range(0, 11));
}

// 0x004b51b0 SetPropertyFloat: thiscall(self, propId WORD [E+4], val float [E+8]),
// RET 8 (0x004b51b0-0x004b5250 re-read): propId < 0x40 -> pRegsA[prop] when
// prop < nRegsA signed (JGE -> default 0x004b757b, store skipped); 0x40 <= propId <
// 0xbb -> [self+0xfc] NULL (0x004b51ff) or [fort+0x4700]==0 (0x004b5207) -> default,
// else switch(prop-0x40 <= 0x7a) table 0x004b7588 (caseD_40 stores the val BITS as
// [fort+0x1b38] dword 0x004b522b). >= 0xbb chain at 0x004b63c4. Fixture gives every
// group a real object so the chains stay inside st.buf.
typedef void (__attribute__((thiscall)) *SetProp_t)(CScriptVM *, uint32_t, float);
RE_SELFTEST(0x004b51b0, "CScriptVM_SetPropertyFloat", 300)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    int32_t *regsA = (int32_t *)st.buf(1, 0x100);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x4800);
    uint8_t *objcomp = (uint8_t *)st.buf(3, 0x800);   // M145-47: 0x600->0x800 so comp =
    // objcomp+0x200 holds comp+0x54c..0x5c0 = objcomp+0x74c..0x7c0 (propId 0xcc/0xd1/0xd2/
    // 0xd3 legs in this setter; the getter got the same fix in M144-50 :1059).
    uint8_t *cam = (uint8_t *)st.buf(4, 0x100);
    st.fill(regsA, 0x100);
    st.fill(fort, 0x4800);
    st.fill(objcomp, 0x800);
    st.fill(cam, 0x100);
    // M145-47 (row r2_x0308ap2: prop = st.rand() hit cases 0xe2-0x130 only by chance):
    // pin the chains those cases walk. Evidence this session: Ghidra C of 0x004b51b0
    // (pack) for the case bodies; asm 004b7038 `MOV ECX,EDI` right before
    // `CALL 0x0051b1a0` (004b703a) = the pinned g_GameStats; 0x0051b1a0 itself
    // = CGameStatsScreen_SetEnemyUnitsKilled (thiscall ECX=stats, store
    // [[ECX+0x28]+idx*0xb4], net-send skipped while g_NetSession_574644 == 0).
    uint8_t *stats = (uint8_t *)st.buf(5, 0x40);
    uint8_t *statA = (uint8_t *)st.buf(6, 0x100);     // [stats+0x28] row, idx 0
    uint8_t *statB = (uint8_t *)st.buf(7, 0x100);     // [stats+0x34] row, idx 0
    st.fill(stats, 0x40); st.fill(statA, 0x100); st.fill(statB, 0x100);
    *(void **)(stats + 0x28) = (void *)(uintptr_t)statA;
    *(void **)(stats + 0x34) = (void *)(uintptr_t)statB;
    g_GameStats_5bc4a8 = (void *)(uintptr_t)stats;    // 0x103.. chain gate != 0
    g_MissionScriptVM_5bdeac = (void *)(uintptr_t)vm; // 0xe3-0xea: **[g_vm+0xb4] = regsA
    g_NetSession_574644 = (CNetWorldSyncManager *)0;  // 0x10e-0x110 gate + callee net-send
    g_ActiveWeatherSystem_5e0a44 = (CWeatherParticleSystem *)0; // case 0xee skips the call
    g_nHudScriptIndex_5b6f58 = 0;                    // 0xfd index into g_abSlotStates
    vm->nPlayerNumber = 0;                           // +0xc0: idx for 0x103-0x11f
    vm->unk_c4 = 0;                                  // +0xc4: idx for 0x120-0x125
    *(uint32_t *)(fort + 0x4700) = (st.range(0, 3) == 0) ? 0u : 1u;
    vm->pRegsA = regsA;
    vm->nRegsA = (st.range(0, 3) == 0) ? (int32_t)st.range(0, 0x60) : 0x40;
    vm->pCurFortress = (st.range(0, 3) == 0) ? NULL : (CFortress *)fort;
    vm->pCurEditorObj = (CEditorPlacedObject *)objcomp;
    vm->pCurComponent = (CFortressComponent *)(objcomp + 0x200);
    g_pCameraController_5bde80 = (CCameraController *)cam;
    uint32_t r = st.range(0, 9);
    uint32_t prop;
    if (r <= 3)      prop = st.range(0, 0x3f);
    else if (r <= 6) prop = st.range(0x40, 0xba);
    else if (r == 7) prop = st.range(0xbb, 0xdc);       // world + component groups
    else if (r == 8) prop = st.range(0xdd, 0xdf);       // camera group
    else {
        // M145-47: the >= 0xe0 global/property group as a deterministic ladder (58 of
        // the 73 case values). Excluded legs (their callees need live subsystems):
        // 0xed (0x004d82c0), 0xef (0x004d4e30), 0xfb (0x004badb0), 0xfe, 0xff, 0x100,
        // 0x101 - those stay on st.rand().
        static const uint16_t kHi[] = {
            0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xeb, 0xec, 0xee,
            0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa, 0xfc,
            0xfd, 0x102, 0x103, 0x104, 0x105, 0x106, 0x107, 0x108, 0x109, 0x10b,
            0x10c, 0x10d, 0x10e, 0x10f, 0x110, 0x111, 0x112, 0x113, 0x114, 0x115,
            0x116, 0x117, 0x118, 0x119, 0x11a, 0x11b, 0x11c, 0x11d, 0x11e, 0x11f,
            0x120, 0x121, 0x122, 0x123, 0x124, 0x125, 0x12c, 0x12d, 0x12e, 0x130,
        };
        prop = (st.range(0, 1) == 0) ? kHi[st.range(0, 57)] : st.rand();
    }
    g_ClockPauseCount_5bd960 = 1;              // arms that read timeGetTime (property
    g_ClockPausedAt_5bd964 = 0x00123456u;      // 0x86/0xe0 style) become deterministic
    st.call<SetProp_t>(vm, prop, (float)((int32_t)st.range(0, 8000) - 4000) * 0.125f);
}

// 0x004b7920 GetPropertyFloat: thiscall(self, propId WORD [E+4]), RET 4, long double
// ST(0) (0x004b7920-0x004b79a9 re-read): < 0x40 -> FLD [pRegsA[i]] when i < nRegsA
// (JGE -> default 0x004b971f); 0x40..0xba: pCurFortress NULL -> default, else
// switch(prop-0x40 <= 0x7a) table 0x004b973c (caseD_40: FLD [fort+0x1b38] - the RAW
// float field, widened, no narrowing); >= 0xbb at 0x004b889f. Result compared as the
// full 80-bit ST(0) (st.ret_ld).
typedef long double (__attribute__((thiscall)) *GetProp_t)(CScriptVM *, uint32_t);
RE_SELFTEST(0x004b7920, "CScriptVM_GetPropertyFloat", 300)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    int32_t *regsA = (int32_t *)st.buf(1, 0x100);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x4800);
    uint8_t *objcomp = (uint8_t *)st.buf(3, 0x800);   // M144-50: 0x600->0x800 so comp
    // = objcomp+0x200 holds +0x54c/0x550/0x554/0x558 (0x74c..0x75c) for the 0xcc/0xcd
    // divisor arms below; the old size left those slots past the buffer end.
    uint8_t *cam = (uint8_t *)st.buf(4, 0x100);
    st.fill(regsA, 0x100);
    st.fill(fort, 0x4800);                              // float fields incl NaN/inf bits
    st.fill(objcomp, 0x800);
    st.fill(cam, 0x100);
    vm->pRegsA = regsA;
    vm->nRegsA = (st.range(0, 3) == 0) ? (int32_t)st.range(0, 0x60) : 0x40;
    vm->pCurFortress = (st.range(0, 3) == 0) ? NULL : (CFortress *)fort;
    vm->pCurEditorObj = (CEditorPlacedObject *)objcomp;
    vm->pCurComponent = (CFortressComponent *)(objcomp + 0x200);
    g_pCameraController_5bde80 = (CCameraController *)cam;
    // M145-46 (review row: nested pointers inside fort/vm left to st.fill, so
    // the pointer legs only fault-paired): the fixture now supplies them and
    // the legs EXECUTE (data only, no heap).
    //  - fort+0x3d8c/+0x3d90: 0..3 component stubs; comp+0x54c -> def stub,
    //    def+0x3e & 7 (st.fill) picks the class for cases 0x8b..0x90 (count is
    //    re-read at the loop tail but never written, so 0..3 stays bounded).
    //  - fort+0x1b34 -> rb: case 0x80 reads [rb+4]; 0xb0..0xb8 read
    //    [[rb+0xb4]+0..0xc] floats and MOVSX bytes [rbreg+0x1130..0x1134] ->
    //    rb+0xb4 -> rbreg (0x1138 bytes).
    //  - vm->pFortressReg2 (+0xf8) -> objA (fortress-shaped, 0x4800): case 0x76
    //    CALLs 0x004b9b00 = CScriptVM_GetFortressToFortressDistance (Ghidra
    //    body THIS session: reads param_3 +0x2e0 flags, +0x1bc8, +0x1fc/0x200),
    //    0x77/0x78 read +0x1fc/+0x200 through FastMath atan2/angle-delta.
    //  - vm->unk_104 -> objB: 0x79 CALLs 0x004b9d40 (Ghidra THIS session:
    //    reads param_3 +0x14/+0x1c), 0x7a/0x7b read +0x14/+0x1c/+0x24.
    //  - vm->unk_114 -> objC: 0x7c reads +0x16c/+0x170/+0x174 (waypoint leg
    //    0x004bb2b0 when fort+0x1bc8 != 0 - st.fill gives both legs), 0x7d the
    //    atan2 pair.
    uint8_t *xs = (uint8_t *)st.buf(5, 0x3a00);
    st.fill(xs, 0x3a00);
    uint8_t *comps = xs;                          // 3 x 0x560 component stubs
    uint8_t *defs  = xs + 0x1020;                 // 2 x 0x40 def stubs
    uint32_t *carr = (uint32_t *)(xs + 0x10b0);   // components pointer array
    uint8_t *rb    = xs + 0x1100;                 // fort+0x1b34 target
    uint8_t *rbreg = xs + 0x2300;                 // rb+0xb4 target
    uint8_t *objB  = xs + 0x3440;                 // vm+0x104 target
    *(void **)(rb + 0xb4) = rbreg;
    for (int i = 0; i < 3; ++i) {
        *(void **)(comps + i * 0x560 + 0x54c) = defs + (i & 1) * 0x40;
        carr[i] = (uint32_t)(uintptr_t)(comps + i * 0x560);
    }
    *(int32_t *)(fort + 0x3d8c) = (int32_t)st.range(0, 3);
    *(void **)(fort + 0x3d90) = carr;
    *(void **)(fort + 0x1b34) = rb;
    uint8_t *objA = (uint8_t *)st.buf(6, 0x4800);
    uint8_t *objC = (uint8_t *)st.buf(7, 0x400);
    st.fill(objA, 0x4800);
    st.fill(objB, 0x500);
    st.fill(objC, 0x400);
    vm->pFortressReg2 = (CFortress *)objA;
    vm->unk_104 = (uint32_t)(uintptr_t)objB;
    vm->unk_114 = (uint32_t)(uintptr_t)objC;
    uint32_t r = st.range(0, 9);
    uint32_t prop;
    if (r <= 3)      prop = st.range(0, 0x3f);
    else if (r <= 6) prop = st.range(0x40, 0xba);
    else if (r == 7) prop = st.range(0xbb, 0xdc);
    else if (r == 8) prop = st.range(0xdd, 0xdf);
    else             prop = st.rand();
    g_ClockPauseCount_5bd960 = 1;              // getter case 0x86 (0x004b819b) and 0xe0
    g_ClockPausedAt_5bd964 = 0x00123456u;      // (0x004b8c32) call timeGetTime when the
                                               // clock is not paused -> pin it
    // M144-50 arm: the five divisor gates are FCOMP [0x0053d104]; FNSTSW;
    // TEST AH,0x40; JNZ 0x004b971f (FLD [0x0053d104] -> return 0.0f) for ids
    // 0x6e (004b7cb5/cbd/cc0), 0x6f (004b7ce2/cea/ced), 0xc1 (004b893b/8943/8946),
    // 0xcc (004b8a43/8a4b/8a4e) and 0xcd (004b8a6d/8a75/8a78): C3 = EQUAL-or-NaN,
    // so a NaN divisor returns 0.0f. st.fill gives those fields NaN only by
    // chance; force divisor {NaN, +0.0, 2.0} and prop = the gate under test.
    uint32_t dsel = st.range(0, 5);
    if (dsel) {
        uint32_t dpat = (st.range(0, 2) == 0) ? 0x7fc00001u        // QNaN
                        : (st.range(0, 1) == 0) ? 0x00000000u      // +0.0f
                                                : 0x40000000u;     // 2.0f
        if (dsel == 1) {          // 0x6e: fort +0x4f8 / +0x4fc
            vm->pCurFortress = (CFortress *)fort;
            *(uint32_t *)(fort + 0x4f8) = dpat;
            *(uint32_t *)(fort + 0x4fc) = 0x40400000u;             // 3.0f
            prop = 0x6e;
        } else if (dsel == 2) {   // 0x6f: fort +0x4dc / +0x500
            vm->pCurFortress = (CFortress *)fort;
            *(uint32_t *)(fort + 0x4dc) = dpat;
            *(uint32_t *)(fort + 0x500) = 0x40400000u;
            prop = 0x6f;
        } else if (dsel == 3) {   // 0xc1: obj +0x16c / +0x170
            *(uint32_t *)(objcomp + 0x16c) = dpat;
            *(uint32_t *)(objcomp + 0x170) = 0x40400000u;
            prop = 0xc1;
        } else if (dsel == 4) {   // 0xcc: comp(+0x200)+0x54c def -> objcomp+0
            *(uint32_t *)(objcomp + 0x200 + 0x54c) = (uint32_t)(uintptr_t)objcomp;
            *(uint32_t *)(objcomp + 0x28) = dpat;                 // def maxHealth28
            *(uint32_t *)(objcomp + 0x200 + 0x550) = 0x40400000u; // curHealth 3.0f
            prop = 0xcc;
        } else {                  // 0xcd: comp +0x554 / +0x558
            *(uint32_t *)(objcomp + 0x200 + 0x554) = dpat;
            *(uint32_t *)(objcomp + 0x200 + 0x558) = 0x40400000u;
            prop = 0xcd;
        }
    }
    st.ret_ld(st.call<GetProp_t>(vm, prop));
}

// RE_SELFTEST_SKIP(0x004b0b70): CScriptVM_ctor allocates SIX register arrays through
// Mem_Alloc CALL 0x00523420 (fnctx callee list THIS session; Ghidra C shows the six
// crt_operator_new (0x00523420) calls storing +0xb4/cc/d4/dc/e4/ec), sprintf
// "Button %d" via 0x00528320, and the multiplayer branch reaches
// EnterCriticalSection/Leave on the g_NetSession_574644 object plus
// CNetWorldSyncManager_GetPlayerNumberBySlot (0x0041ca30) and
// NullSub_DebugLogStub (0x00404200) (print with timeGetTime, NONDET).
// Self-test rule: no heap.
// RE_SELFTEST_SKIP(0x004b1020): CScriptVM_dtor frees +0xb4/cc/d4/dc/e4/ec through
// Mem_Free CALL 0x00523220 x6 (fnctx callee list + Ghidra C THIS session); with the
// self-test buffers the pointers are st.buf addresses -> SmartHeap corruption.

// M138e (session 453): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_SetFortressRegister (0x004b3e70,
// __thiscall(CScriptVM*, uint32_t regByte [E+4], uint32_t value [E+8]), RET 8;
// Ghidra C of 0x004b3e70..0x004b403e via fnctx.py THIS session; callees 0x004adfe0,
// 0x004ade70, 0x00481220, 0x00489c10 - all only reachable through the 0x1b camera
// arm, so the test pins g_pCameraController_5bde80 = NULL and that whole arm
// degrades to a no-op (decomp guard "(param_1 < 0x1c) &&
// g_pCameraController_5bde80 != 0").
//
// Arms (regByte is a BYTE, high operand bytes ignored): 0 -> vm+0xf4=value;
// 1 -> vm+0xfc=value; 2 -> vm+0xf8=value, and when vm+0xbc == 0 ALSO stores 0 at
// [[vm+0xf4]+0x1b60] and +0x1b64 (re-reads +0xf4 AFTER the value write, so for
// reg 2 the fort pointer is the one already in place); 3..0x12 -> signed
// (reg-3) < vm+0xd0 (nRegsB) then vm+0xcc (pRegsB)[reg-3]=value; 0x13..0x18 ->
// vm+0xfc guard AND [[vm+0xfc]+0x1b34] != 0, rb = that nested fortress CScriptVM:
// 0x13 -> rb+0xfc, 0x14 -> **[[rb]+0xcc] = arr[0], 0x15..0x17 -> arr[1..3],
// 0x18 -> rb+0xf8 then [fort+0x1b60]=[fort+0x1b64]=0; 0x19/0x1a -> vm+0x108 guard,
// comp+0x3f0 / +0x3f4; 0x1b -> camera arm (pinned off in 2/3, armed in 1/3 of the
// cases since M145-18 - see the pins below); >= 0x1c -> nothing.
// Fixture: +0xf4 always points at the 0x1b68 fake fort (reg 2 store lands),
// fort+0x1b34 -> 0x1284 rb whose +0xcc -> a 4-dword array; vm+0xcc (pRegsB) -> own
// 8-dword array with nRegsB 0..7; vm+0x108 -> 0x400 comp (covers +0x3f0/0x3f4). No
// return value (EAX undefined at RET 8); everything touched is an st buffer.
// M145-18 FIX in the fixture: this leg reads the VM's pRegsB/nRegsB at +0xcc/+0xd0
// (004b3ed7 MOV EDX,[ECX+0xd0], 004b3eed MOV ECX,[ECX+0xcc], 004b3ef7 the store -
// asm read THIS session, and scriptvm.cpp:388-392 uses pRegsB), but the body pinned
// vm->pRegsC/nRegsC (+0xd4/+0xd8, scriptvm.h:40-41 static_asserts) instead, so
// [vm+0xcc] stayed st.fill noise and 16 of the 28 register values faulted through a
// random pointer on BOTH sides instead of being compared. Now pinned properly, and
// nRegsB is random 0..7 so the signed JGE exit at 0x004b3ee7 also runs.
RE_SELFTEST(0x004b3e70, "CScriptVM_SetFortressRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1b68);
    st.fill(fort, 0x1b68);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x1284);       // nested fortress VM (fort+0x1b34)
    st.fill(rb, 0x1284);
    uint32_t *arrCC = (uint32_t *)st.buf(3, 16);      // rb->pRegsC target
    st.fill(arrCC, 16);
    int32_t *regB = (int32_t *)st.buf(4, 32);         // vm->pRegsB target (8 dwords)
    st.fill(regB, 32);
    uint8_t *comp = (uint8_t *)st.buf(5, 0x400);      // vm->pCurComponent
    st.fill(comp, 0x400);

    *(void **)(fort + 0x1b34) = rb;
    *(void **)(rb + 0xcc) = arrCC;
    vm->pRegsB = regB;
    vm->nRegsB = (int32_t)st.range(0, 7);
    vm->pOwnerFortress = (CFortress *)fort;
    vm->pCurFortress = (st.range(0, 3) != 0) ? (CFortress *)fort : NULL;
    vm->pCurComponent = (CFortressComponent *)comp;
    vm->bGlobalVM = (int32_t)st.range(0, 1);
    g_pCameraController_5bde80 = NULL;

    // M145-18 (row t3_s0496_scriptvm): claim TRUE - the camera arm really was pinned off
    // (g_pCameraController_5bde80 = NULL -> 004b3fec MOV ECX,[0x005bde80] / 004b3ff2
    // CMP ECX,EBX / 004b3ff4 JZ 0x004b403d). 1/3 of the cases now force reg = 0x1b and
    // run it (asm 0x004b3fe8..0x004b4038 read THIS session):
    //  - cam (slot 6, 0x100: 0x004ade70 writes int indices up to +0x3b = byte 0xEC) is
    //    the controller; DAT_00574c80 (the 0x004ade70 node walk, puVar1[0x705] = 0) and
    //    DAT_005b6f5c / 0x005b6ec8 / 0x005b70dc (the 0x00489c10 vtable-slot-0 loop) are
    //    pinned NULL, and DAT_00574b94 pinned 1 so 0x004afd10 takes its constant branch
    //    instead of reading cam[0] + 0x1d74 / + 0x1d78.
    //  - value != 0 (004b4000 JNZ -> 004b4002 PUSH 1 / PUSH value / CALL 0x004adfe0):
    //    value = a 0x220 st.buf (slot 7), so the pointer 0x004adfe0 stores at cam[0]
    //    stays readable at +0x20c when 0x004ade70 copies it into cam[+0x50..0x5c], and
    //    the six 0x004afd10 scan calls only touch the image tables 0x00576994 /
    //    0x005769c5..c7 / 0x0054632c (bounded: iVar5 wraps above 0x7d).
    //  - value == 0 (004b400e MOV EDX,[ECX+4] / MOV [ECX],EDX): cam[1] pinned 0 makes
    //    cam[0] 0, so 0x004ade70 skips the *cam half and the caller takes
    //    004b4023 CMP [EAX],EBX / 004b4025 JZ 0x004b4038 -> CALL 0x00489c10, which with
    //    the three globals NULL only writes 0 to them (a real .data diff if the rebuild
    //    got the leg wrong).
    //  - STILL OPEN (needs a mock vtable): cam[1] != 0 -> 004b4027 MOV ECX,[0x005b70dc]
    //    / CALL 0x00481220 (walks [ECX+0x10], calls (*vtable + 0x48)(1)), and the
    //    DAT_005b70dc != 0 leg inside 0x004adfe0. Both are left off by those pins.
    const bool camArm = (st.index % 3 == 0);
    uint8_t *camTarget = NULL;
    if (camArm) {
        uint8_t *cam = (uint8_t *)st.buf(6, 0x100);
        st.fill(cam, 0x100);
        // cam[1] must be 0: the value==0 leg copies it over cam[0]
        // (004b400e MOV EDX,[ECX+4] / MOV [ECX],EDX) and CCameraController_-
        // ResetStateForFortress 0x004ade70 then derefs cam[0] at 004adf01/004adf07
        // (MOV EDX,[ESI] / MOV EDX,[EDX+0x20c]) - st.fill noise faults there. The
        // value!=0 leg overwrites both cells in 0x004adfe0 anyway.
        *(uint32_t *)(cam + 0x00) = 0u;
        *(uint32_t *)(cam + 0x04) = 0u;
        camTarget = (uint8_t *)st.buf(7, 0x220);
        st.fill(camTarget, 0x220);
        *(volatile uint32_t *)(uintptr_t)0x00574c80 = 0u;    // 0x004ade70 list head
        *(volatile uint32_t *)(uintptr_t)0x005b6f5c = 0u;    // 0x00489c10 slot-0 trio
        *(volatile uint32_t *)(uintptr_t)0x005b6ec8 = 0u;
        *(volatile uint32_t *)(uintptr_t)0x005b70dc = 0u;    // also 0x004adfe0's gate
        *(volatile uint32_t *)(uintptr_t)0x00574b94 = 1u;    // 0x004afd10 const branch
        g_pCameraController_5bde80 = (CCameraController *)cam;
    }

    uint32_t reg = (camArm ? 0x1bu
                           : (st.range(0, 1) ? st.range(0, 0x1b) : st.range(0, 0xff)));
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8); // high bytes ignored (byte cmp)
    uint32_t value = camArm
        ? ((st.index % 6 < 3) ? 0u : (uint32_t)(uintptr_t)camTarget)
        : st.rand();
    st.call<void (__attribute__((thiscall)) *)(CScriptVM *, uint32_t, uint32_t)>(
        vm, reg, value);
}

// M138e (session 453): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_GetComponentRegister (0x004b4cc0,
// __thiscall(CScriptVM*, uint32_t regByte [E+4]), RET 4 every exit; asm
// 0x004b4d4c-0x004b4e22 via sed THIS session + Ghidra C via fnctx.py THIS session;
// callees __ftol 0x005283d0 and CFortress_SelectBestEnemyComponentTarget 0x004bdba0
// (Ghidra decompile THIS session: per-component loop with rand() over
// [fort+0x3d8c]/+0x3d90; count <= 0 -> returns 0 with NO rand call, which keeps the
// case deterministic - the count is pinned 0 whenever regByte == 0x18).
//
// Arms (BYTE): 0 -> vm+0x108; 1 -> vm+0x10c; 2..0x11 -> signed (reg-2) < vm+0xe0
// (nRegsD) then vm+0xdc (pRegsD)[reg-2]; 0x12..0x1a -> vm+0xfc (fort) guard:
// rb = [fort+0x1b34] DEREFERENCED UNGUARDED (asm 004b4d58 etc. - fixture makes it
// valid): 0x12 -> rb+0x108, 0x13 -> **[[rb]+0xdc] = arrDC[0], 0x14..0x16 ->
// arrDC[1..3], 0x17 -> rb+0x10c; 0x18 (asm 004b4da1-004b4db7) -> FLD dword
// [vm+0xb4] (pRegsA[0], +0xb4 deref UNGUARDED), CALL __ftol, PUSH result,
// CALL 0x004bdba0 with ECX = fort; 0x19 -> per-component loop storing i at
// [wp[i]+0x1a8] (wp = [fort+0x3d90], count [fort+0x3d8c], bounds re-read each
// iteration 004b4dd1) then returns wp[0] when count > 0; 0x1a -> vm+0x108 (comp)
// guard, n = [comp+0x1a8]+1, n < count -> [wp[n]] else 0; 0x1b (outside the fort
// guard: 004b4e07) -> comp guard, [comp+0x160]; default -> 0.
// Fixture: fort 0x3e00 (+0x1b34 -> 0x1284 rb with rb+0xdc -> 4-dword arrDC;
// +0x3d8c count 0..4, +0x3d90 -> 4 weapon ptrs into 0x200 buffers);
// pRegsD -> 16 RANDOM dwords, nRegsD 0..16 (M145-41); pRegsA -> comp+0x300 float
// slot; comp also the +0x1a8/+0x160 reader, NULL in 1/4, +0x1a8 pinned 0..3 so the
// caseD_1a next<count leg can return wpArr[next] (M145-41). Return compared as EAX
// dword (st.ret).
RE_SELFTEST(0x004b4cc0, "CScriptVM_GetComponentRegister", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x3e00);
    st.fill(fort, 0x3e00);
    uint8_t *rb = (uint8_t *)st.buf(2, 0x1284);       // nested fortress VM (fort+0x1b34)
    st.fill(rb, 0x1284);
    uint32_t *arrDC = (uint32_t *)st.buf(3, 16);      // rb->pRegsD target
    st.fill(arrDC, 16);
    uint32_t *wpArr = (uint32_t *)st.buf(4, 16);      // [fort+0x3d90] weapon ptrs
    uint8_t *wbuf = (uint8_t *)st.buf(5, 4 * 0x200);
    // M145-41 (row t3_s0312_scriptvm): claim TRUE - regD was an unfilled st.buf (zeroed
    // slot), so the 0x02..0x11 leg 004b4cfb MOV ECX,[ECX+0xdc] / 004b4d01 MOV EAX,
    // [ECX+EAX*4] returned 0 exactly like the bounds exit 004b4cf5 JGE 0x004b4e47 and
    // the default XOR EAX. Now 16 RANDOM dwords (idx = reg-2 <= 0x15 - 2 stays inside
    // even with the largest nRegsD arm below).
    int32_t *regD = (int32_t *)st.buf(6, 64);         // vm->pRegsD target
    st.fill(regD, 64);
    uint8_t *comp = (uint8_t *)st.buf(7, 0x400);      // vm->pCurComponent
    st.fill(comp, 0x400);
    // M145-41: caseD_1a (004b4e11 MOV EAX,[ECX+0x1a8] / 004b4e1d INC EAX / 004b4e1e
    // CMP EAX,[ESI+0x3d8c] / JGE 004b4e47) could never succeed: powerTimer1a8 was a
    // random 32-bit fill value and count <= 4, so next < count had ~2^-30 chance.
    // Pin it to 0..3 so with count == 4 the next = 1..3 leg 004b4e22-28 returns wpArr[n].
    *(uint32_t *)(comp + 0x1a8) = (uint32_t)st.range(0, 3);
    for (int k = 0; k < 4; ++k) {
        uint8_t *w = wbuf + k * 0x200;
        st.fill(w, 0x200);
        wpArr[k] = (uint32_t)(uintptr_t)w;
    }

    uint32_t reg = (st.range(0, 1) ? st.range(0, 0x1b) : st.range(0, 0xff));
    if (st.range(0, 2) == 0) reg |= (st.rand() << 8); // high bytes ignored (byte cmp)

    *(void **)(fort + 0x1b34) = rb;
    *(void **)(rb + 0xdc) = arrDC;
    *(int32_t *)(fort + 0x3d8c) =
        (reg & 0xff) == 0x18 ? 0 : (int32_t)st.range(0, 4);  // 0x18: keep rand() out
    *(void **)(fort + 0x3d90) = wpArr;
    vm->pRegsD = regD;
    // M145-41: nRegsD was pinned 4 (always bounds-OK for the drawn idx <= 3..15); now
    // 0..16 so the signed CMP/JGE exit at 004b4cf3-4cf5 runs both ways per case.
    vm->nRegsD = (int32_t)st.range(0, 16);
    vm->pRegsA = (int32_t *)(comp + 0x300);          // FLD dword [vm+0xb4] slot
    vm->pCurFortress = (st.range(0, 3) != 0) ? (CFortress *)fort : NULL;
    vm->pCurComponent = (st.range(0, 3) != 0) ? (CFortressComponent *)comp : NULL;

    st.ret(st.call<uint32_t (__attribute__((thiscall)) *)(CScriptVM *, uint32_t)>(
        vm, reg));
}

// M138e (session 453): differential self-tests for the cutscene trio
// ScriptVM_EnterCutsceneMode 0x004bdc90 / ScriptVM_ExitCutsceneMode 0x004bdde0 /
// ScriptVM_CheckAndExitCutsceneIfBuildClosed 0x004bdf20 (all cdecl, RET 0; Ghidra C
// of all three plus callees CCameraController_SnapToTargetFortress 0x004adf50 and
// CCameraController_UpdateAndApplyMatrices 0x004ae220 decompiled THIS session;
// rebuilds at scriptvm.cpp:5777/5838/5854).
//
// Enter: g_bSkipTerrainRender_5b7888 = 1; ivar1 = cam[0x00] (viewed fortress);
// IF ivar1 != 0 the nine camera fields +0x1fc..+0x244 are saved to globals
// 0x005b788c..0x005b78ac and
// overwritten (10000.0f = 0x461c4000 at +0x1fc/+0x200, +0x10 = 0x3fd7ef01, +0x2a4=1)
// with CALL 0x00433550 (CFortress_RefreshActiveStateFlags: only [fort+0x14] from
// [fort+0x10], Ghidra THIS session) in the middle; THEN cam[2]/[3]/[4] (+8/+0xc/
// +0x10) -> 0x005b78b8/8b0/8b4, 0x005b6f58/50 -> 0x005b78bc/8c0, word 1 at
// [g_HudState_5b6dfc]+0x13e6, cam[2] = 0, CALL 0x004adf50 (SnapTo: EVERYTHING is
// gated by *cam != 0; that body then runs the ~2.5 KB input/sound/matrix monster
// 0x004ae220 - untestable headless), 0x005b6f58 = -1, cam[0xe] (+0x38) = 1,
// 0x005b6f50 = 1.
// Exit mirrors: 0x005b7888=0, restore fort fields + 0x00433550 when cam[0] != 0,
// cam[0xe]=0, cam[2]/[3]/[4]/[7]/[9] from the 0x005b78b0-8b8 saves, SnapTo,
// 0x005b6f58/50 restored from 0x005b78bc/8c0, word 1 at HudState+0x13e6,
// 0x005b6ed8 = 0, 0x005b89bc = 0, 0x005bde68/6c = the .rdata defaults 0x00589a70/74.
// Check: if 0x005b7888 != 0 AND [cam+0x38] == 0 -> CALL Exit (0x004bdde0) else RET.
//
// The viewed-fortress arm (cam[0] != 0) is exercised in 1/4 of the cases since
// M135h: the gate also lets SnapTo into the matrix/keyboard/sound body
// 0x004ae220, identical 1998 code on both sides that faults headless inside it;
// the cutscene body blocks are counted before that fault (minority of cases).
// The other cases pin cam[0] = 0 (st buffer
// 0x100 for the +8/+0xc/+0x10/+0x38 traffic, random elsewhere), HudState = 0x1400
// st buffer, and randomizes g_nCurHudTab_5b6f50 / g_nHudScriptIndex_5b6f58, the
// 0x005b78b0-8c0 save globals and (for Check) g_bSkipTerrainRender_5b7888 and
// cam+0x38. All state changes land in .data/.bss or st buffers, which the harness
// resets and compares per side.
RE_SELFTEST(0x004bdc90, "ScriptVM_EnterCutsceneMode", 120)
{
    uint8_t *cam = (uint8_t *)st.buf(0, 0x100);
    st.fill(cam, 0x100);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x2b00);      // M135h: viewed fortress
    st.fill(fort, 0x2b00);                             // (body block coverage)
    // M135h/M145-19 (session 594): the viewed-fortress gate now runs in 2/5 of
    // the cases (was 1/4; the review row's blind leg was exactly the 3/4 of
    // cases skipping the whole fort != 0 body): the save/overwrite block
    // 0x004bdcaf..0x004bdd62 (incl. CALL 0x00433550, which only copies
    // [fort+0x10]->[fort+0x14]), the cam[2]/[3]/[4] + 0x005b6f58/50 save block
    // (raw dword MOVs, asm THIS session - the rebuild memcpy-copies them since
    // case 98 caught the sNaN quieting in a float assignment), the
    // [g_HudState_5b6dfc]+0x13e6 word and cam[2] = 0 all run, then SnapTo
    // 0x004adf50 enters its *cam-gated body, copies four [fort+0x20c] dwords
    // into cam+0x50..+0x5c (Ghidra THIS session) and its
    // UpdateAndApplyMatrices(0) 0x004ae220 faults at 0x004ae236 in its own
    // prologue - the same 1998 code on both sides (self-test installs no
    // hooks), so the faults pair and everything before them is compared.
    // 3/4 of the gate was tried first and made the test WEAK (94/120 paired
    // faults, over half); 2/5 = 48 faults is the cap that keeps PASS while
    // still doubling the body arm count. The cam[0] = 0 minority stays: only
    // those cases reach the stores AFTER SnapTo (0x005b6f58 = -1, cam+0x38 = 1,
    // 0x005b6f50 = 1, never re-checked at the 0x004bdf20 gate).
    *(uint32_t *)(cam + 0x00) =
        (st.range(0, 4) < 2) ? (uint32_t)(uintptr_t)fort : 0u;
    uint8_t *hud = (uint8_t *)st.buf(1, 0x1400);
    st.fill(hud, 0x1400);
    g_pCameraController_5bde80 = (CCameraController *)cam;
    g_HudState_5b6dfc = hud;
    g_nCurHudTab_5b6f50 = (int32_t)st.rand();
    g_nHudScriptIndex_5b6f58 = (int32_t)st.rand();
    g_fSavedCamDist_5b78b0 = (float)st.rand();
    g_fSavedCamPitch_5b78b4 = (float)st.rand();
    g_fSavedCamYawOff_5b78b8 = (float)st.rand();
    st.call<void (*)(void)>();
}

RE_SELFTEST(0x004bdde0, "ScriptVM_ExitCutsceneMode", 120)
{
    uint8_t *cam = (uint8_t *)st.buf(0, 0x100);
    st.fill(cam, 0x100);
    uint8_t *fort = (uint8_t *)st.buf(2, 0x2b00);      // M135h: see the Enter note
    st.fill(fort, 0x2b00);
    *(uint32_t *)(cam + 0x00) =
        (st.range(0, 3) == 0) ? (uint32_t)(uintptr_t)fort : 0u;
    uint8_t *hud = (uint8_t *)st.buf(1, 0x1400);
    st.fill(hud, 0x1400);
    g_pCameraController_5bde80 = (CCameraController *)cam;
    g_HudState_5b6dfc = hud;
    g_nCurHudTab_5b6f50 = (int32_t)st.rand();
    g_nHudScriptIndex_5b6f58 = (int32_t)st.rand();
    g_fSavedFortPosX_5b788c = (float)st.rand();        // restored when cam[0] != 0
    g_fSavedCamDist_5b78b0 = (float)st.rand();         // (not applied here: cam[0]=0,
    g_fSavedCamPitch_5b78b4 = (float)st.rand();        //  but still observable via
    g_fSavedCamYawOff_5b78b8 = (float)st.rand();       //  the cam[2..9] stores)
    g_nSavedHudTab_5b78bc = (int32_t)st.rand();
    g_nSavedHudMode_5b78c0 = (int32_t)st.rand();
    g_bSkipTerrainRender_5b7888 = (uint8_t)st.rand();
    st.call<void (*)(void)>();
}

RE_SELFTEST(0x004bdf20, "ScriptVM_CheckAndExitCutsceneIfBuildClosed", 120)
{
    uint8_t *cam = (uint8_t *)st.buf(0, 0x100);
    st.fill(cam, 0x100);
    *(uint32_t *)(cam + 0x00) = 0;                     // no viewed fortress
    uint8_t *hud = (uint8_t *)st.buf(1, 0x1400);
    st.fill(hud, 0x1400);
    g_pCameraController_5bde80 = (CCameraController *)cam;
    g_HudState_5b6dfc = hud;
    g_nCurHudTab_5b6f50 = (int32_t)st.rand();
    g_nHudScriptIndex_5b6f58 = (int32_t)st.rand();
    g_fSavedCamDist_5b78b0 = (float)st.rand();
    g_fSavedCamPitch_5b78b4 = (float)st.rand();
    g_fSavedCamYawOff_5b78b8 = (float)st.rand();
    g_nSavedHudTab_5b78bc = (int32_t)st.rand();
    g_nSavedHudMode_5b78c0 = (int32_t)st.rand();
    g_bSkipTerrainRender_5b7888 = (uint8_t)st.range(0, 3);   // 0 keeps Exit un-called
    *(uint32_t *)(cam + 0x38) = (st.range(0, 3) == 0) ? 0u : (uint32_t)st.rand();
    st.call<void (*)(void)>();
}

// M138e (session 453): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_SetTutorialCursorTarget (0x004badb0,
// __thiscall(CScriptVM*, int32_t targetId, int32_t unused), RET 8 at 0x004bb228;
// the ENTIRE function was read through Ghidra C via fnctx.py THIS session, and its
// rebuild (scriptvm.cpp:5096-5275, verified against the asm in session 164 and the
// 127i-14 fix) documents every call site; callees: CUiTreeNode_BoxSelectTreeNodes
// RE_FUNC 0x004818f0 (unbuilt, same machine code both sides; tree globals
// g_pUiScrollBarNode1_5b6eb0/2 left NULL -> cases 0-2 fault there EQUAL on both
// sides), Mat4_Multiply RE_FUNC 0x00427560 and CMatrix4x4_ProjectPointToScreen
// 0x004a6cd0 (case 41 only, pure math on st-buffer/.data inputs), __ftol 0x005283d0
// for the pRegsA[0..1] float reads).
//
// Flow: btnIdx = MOVSX word [0x00566078 + 2*id] BEFORE the CMP id,0x29/JA gate
// (volatile-pinned in the rebuild; a random huge id faults that read both sides,
// kept in 1/8 of cases); pBtn = g_pUiLayoutData_5b1a5c + btnIdx*28 (28-byte button
// records, table words max 0xF5 -> 0x1B00 buffer); the button/HUD cases (3-0x25)
// write the two int16 globals g_DemoCursorTargetX_5eefb4/Y_5eefb0 from pBtn words,
// from g_pHudLayout_5b6e10 +0xe0/+0xe8/+0xea/+0xf0 (case 7/8) or from the clip
// rects g_ClipLeft_5b6d50..g_ClipBottom_5b6d5c (case 40); cases 26-28 add the
// pRegsA float pair to g_CursorX_5b7874/g_CursorY_5b7878 or to the globals
// themselves; case 41 projects a hex cell: gate [vm+0xfc] != 0 (NULL in 1/4),
// pRegsA[0..1] floats -> hexX/hexY, Mat4_Multiply(fort->matrix +0x2c, viewproj at
// 0x005b7598 = zero at reset), 80-bit point math with the zeroed hex-grid globals
// 0x005bdeb0/5bde88/5bdee8, ProjectPointToScreen through the zero viewport params
// 0x005b71a8, store only when out[2] > 0. x87 FTOL edge semantics (NaN/huge
// pRegsA floats) are exactly what the differential comparison is for here.
RE_SELFTEST(0x004badb0, "CScriptVM_SetTutorialCursorTarget", 250)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    // M145-18: 0x1B00 was too small. read_memory of the index table 0x00566078 THIS
    // session gives words 0,0,0,0,8,a,8,a,0,0,44,46,4a,4e,f2,76,7c,80,82,86,8a,8e,92,
    // 96,9a,9e,a2,a6,aa,ae,b0,b4,b5,b6,f5,f6,f1,f4,0... -> the largest index is 0xF6
    // (ids 34/35), and 0x004badd4 LEA EAX,[EBX+ECX*4] with ECX = idx*28 lands at
    // ui + 0x1B28; the record reads reach +0x0a (004badec/004bae09). So ids 14,34..37
    // used to fault past the st.buf guard page instead of comparing. 0x1C00 covers it.
    uint8_t *ui = (uint8_t *)st.buf(1, 0x1C00);        // UI button-record table
    st.fill(ui, 0x1C00);
    uint8_t *hud = (uint8_t *)st.buf(2, 0x100);        // g_pHudLayout_5b6e10
    st.fill(hud, 0x100);
    uint8_t *cam = (uint8_t *)st.buf(3, 0x100);        // g_pCameraController_5bde80
    st.fill(cam, 0x100);
    float *regsF = (float *)st.buf(4, 32);             // pRegsA (floats 0/1 read)
    st.fill(regsF, 32);
    uint8_t *fort = (uint8_t *)st.buf(5, 0x1000);      // pCurFortress (case 41)
    st.fill(fort, 0x1000);
    // M145-18 part 2 (asm 0x004baf04..0x004baf64 read THIS session): cases 0/1/2 first
    // __ftol() pRegsA[0] (004baf04 MOV EAX,[ESI+0xb4] / FLD [EAX] / CALL 0x005283d0),
    // then take the UI "this" from [0x005b70dc] when [cam+0x38] == 0 (004baf22) or from
    // [0x005b6f5c] when it is not (004baf72), and CALL CUiTreeNode_BoxSelectTreeNodes
    // 0x004818f0. That callee (Ghidra THIS session) reads g_pHudLayout_5b6e10 +0x48 /
    // +0x4c, the scroll-node globals 0x005b6eb0 / 0x005b6eb8 (DEREFERENCED at +0x10,
    // no guard) and the this' [+0xc] chain; all four were NULL in the old fixture, so
    // every case with id 0..2 died inside the callee ("faults EQUAL" in the old note)
    // and the CMP [ESP+0xc],0x3e8 / JLE gate at 004baf40 was never evaluated. Pinning
    // them (chain head [this+0xc] = 0 -> the callee returns 0 without the vtable +0x1c
    // walk) and keeping pRegsA[0] <= 1000 for ids 0..2 makes the whole leg compare.
    // STILL OPEN: the > 1000 store leg 004baf46..57 - the 1998 code reads the callee's
    // OUT words only after the vtable slot +0x1c callback wrote them, so arming it
    // needs a recording stub in a mock node vtable.
    uint8_t *uiThis = (uint8_t *)st.buf(6, 0x40);      // [0x005b70dc] / [0x005b6f5c]
    st.fill(uiThis, 0x40);
    uint8_t *scrNode = (uint8_t *)st.buf(7, 0x40);     // 0x005b6eb0 / 0x005b6eb8
    st.fill(scrNode, 0x40);
    *(uint32_t *)(uiThis + 0x0c) = 0;                  // no node chain -> return 0
    *(volatile uint32_t *)(uintptr_t)0x005b6eb0 = (uint32_t)(uintptr_t)scrNode;
    *(volatile uint32_t *)(uintptr_t)0x005b6eb8 = (uint32_t)(uintptr_t)scrNode;
    *(volatile uint32_t *)(uintptr_t)0x005b70dc = (uint32_t)(uintptr_t)uiThis;
    *(volatile uint32_t *)(uintptr_t)0x005b6f5c = (uint32_t)(uintptr_t)uiThis;

    g_pUiLayoutData_5b1a5c = ui;
    g_pHudLayout_5b6e10 = hud;
    g_pCameraController_5bde80 = (CCameraController *)cam;
    vm->pRegsA = (int32_t *)regsF;
    vm->pCurFortress = (st.range(0, 3) == 0) ? NULL : (CFortress *)fort;
    g_ClipLeft_5b6d50 = (int32_t)st.range(0, 200);
    g_ClipTop_5b6d54 = (int32_t)st.range(0, 200);
    g_ClipRight_5b6d58 = g_ClipLeft_5b6d50 + (int32_t)st.range(0, 800);
    g_ClipBottom_5b6d5c = g_ClipTop_5b6d54 + (int32_t)st.range(0, 600);
    g_CursorX_5b7874 = (int32_t)st.rand();
    g_CursorY_5b7878 = (int32_t)st.rand();

    // M145-18 (row t3_s0494_scriptvm): the case-41 legs really were uncontrolled (asm
    // 0x004bb148..0x004bb21b read THIS session). 004bb148 MOV EDI,[ESI+0xfc] / JZ is
    // the pCurFortress gate (NULL 1/4, kept); 004bb156 reads pRegsA at vm+0xb4 twice
    // and __ftol-s it into the two hex indices; 004bb171-81 calls Mat4_Multiply 0x00427560
    // with the fort matrix at fort+0x2c and the VIEW-PROJECTION global 0x005b7598, and
    // 004bb196-1f5 builds the 3-float point from the hex constants 0x005bdeb0 (half
    // width), 0x005bde88 (grid extent), 0x005bdee8 (row step) and the ints (hexY & 1 at
    // 004bb186 AND ESI,1). CMatrix4x4_ProjectPointToScreen 0x004a6cd0 (Ghidra THIS
    // session) compares `1.0 <= m[0xc]*x + m[0x1c]*y + m[0x2c]*z + m[0x3c]`: on false it
    // stores out[2] = -1 and 004bb208 JLE skips the store 004bb214/21b. With the
    // harness-zeroed viewproj that compare was ALWAYS false, so the word stores at
    // 0x005eefb4 / 0x005eefb0 - the whole point of the case - never ran. Pin the
    // viewproj to the identity matrix (so the product is the fort's own st.fill noise
    // and the compare goes both ways), the viewport offsets (0x005b71a8 +4/+8 ints,
    // added to the two ftol results), and the three hex floats (never 0 so the point
    // cannot collapse).
    float *mVp = (float *)(uintptr_t)0x005b7598;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) mVp[r * 4 + c] = (r == c) ? 1.0f : 0.0f;
    *(volatile int32_t *)(uintptr_t)(0x005b71a8 + 0x04) = (int32_t)st.range(0, 300);
    *(volatile int32_t *)(uintptr_t)(0x005b71a8 + 0x08) = (int32_t)st.range(0, 200);
    *(volatile uint32_t *)(uintptr_t)0x005bdeb0 = (st.rand() & 0x807fffffu) | 0x3f800000u;
    *(volatile uint32_t *)(uintptr_t)0x005bde88 = (st.rand() & 0x807fffffu) | 0x3f800000u;
    *(volatile uint32_t *)(uintptr_t)0x005bdee8 = (st.rand() & 0x807fffffu) | 0x3f800000u;

    int32_t id = (st.range(0, 7) == 0) ? (int32_t)st.rand() : (int32_t)st.range(0, 0x2c);
    if (id >= 0 && id <= 2)                 // the 004baf40 gate: keep JLE (OUT words stay
        regsF[0] = (float)st.range(0, 1000);   // unread by the 1998 code on that path)
    st.call<void (__attribute__((thiscall)) *)(CScriptVM *, int32_t, int32_t)>(
        vm, id, (int32_t)st.rand());
}

// M138e (session 453): differential self-test for
// src/game/scriptvm.cpp:AI_ComputeWaypointPathDistance (0x004bb2b0, thiscall-style:
// ECX = self but the body NEVER reads it (re-read via fnctx Ghidra C THIS session,
// and the rebuild header at scriptvm.cpp:5305 documents the prologue: SUB ESP,0x158
// + FLD of the six PUSHed float args, RET 0x18 at 0x004bbe4e/5f, float result in
// ST(0) re-FLD from a rounded float slot).
// Flow: directDist = sqrt(80-bit ddz^2 + ddx*float(ddx)) kept at [ESP+0x34];
// if g_NavNextHop_58a018 == 0 return it; else scan the obstacle CDynArray at
// g_pObstacleList_5b7540: each element -> world-object*, +0x28 collision mesh
// (vtable[6] +0x18 raycast thiscall, RET 0xc; the two dummies below XOR the
// transformed endpoints into outHit, the SAME idiom as st_LosSeg_Pass/Hit in
// st_fortress.cpp:1617 which pins the +0xb0..0xe8 inverse-transform bit-exact),
// hit -> Matrix4x4_TransformPoint_Duplicate 0x00494080 (rebuilt, result DEAD) and
// break; NO hit -> plain directDist. On hit: 9 nearest waypoints by squared dx/dz
// to each endpoint (objects at g_NavWaypointObjs_58a028, x=+0x14 z=+0x1c, count
// g_NavCount_58be1c), endpoint->waypoint visibility through the SAME obstacle list
// (waypoint y = g_DefaultWeatherCamY_589a84), then the 4-shape merge over the
// g_NavNextHop_58a018 byte matrix (nWp*nWp) and g_NavDistMatrix_58a0cc float
// matrix, min-selection; returns best total or directDist.
// Fixture: nWp 1..9 with a 9-entry object pointer array (0x20 objects, random
// coords -400..400), random next-hop bytes, dist floats 0..500; obstacle
// list NULL or 0..3 records (nodes 0x100 with random +-4 matrix floats at
// +0x70..0xa8 and +0xb0..0xe8, mesh NULL in 1/4 else vtable[6] = Pass/Hit stub);
// endpoints +-150. Result compared as ST(0) via st.ret_ld.
// M143i (review 1126 #25, BLIND_SELFTEST finding): this test used to draw
// INTEGER-valued floats everywhere (stsv_randF), which made every transformed ls/le
// component exact, so none of the 24 FADDP association orders the row fixes could
// produce a different float32 result. stsv_randFx adds a non-dyadic fraction, and a
// NaN arm drives the endDist scan's !(a > b) polarity (0x004bb64b TEST AH,0x41).
static float stsv_randF(re_st_ctx &st, int lo, int hi)
{
    return (float)lo + (float)(st.rand() % (uint32_t)(hi - lo + 1));
}

// k/7 + k/13 is not a binary fraction: the products and the 4-term sums of the matrix
// transforms are no longer exact, so an association-order difference shows up as a
// 1-ULP change (guaranteed under the gate's -ControlWord 007f, where every x87 add
// rounds to float32; in 80-bit only when the products' exponents spread far enough).
static float stsv_randFx(re_st_ctx &st, int lo, int hi)
{
    uint32_t r = st.rand();
    float frac = (float)(int32_t)(r % 7u) / 7.0f + (float)(int32_t)((r >> 8) % 13u) / 13.0f;
    if ((r >> 16) & 1u) frac = -frac;
    return stsv_randF(st, lo, hi) + frac;
}

static int32_t __attribute__((thiscall)) st_wpRay_Pass(void *mesh, const float *s,
                                                       const float *e, float *o)
{
    (void)mesh;
    o[0] = ((const uint32_t *)s)[0] ^ ((const uint32_t *)e)[0];
    o[1] = ((const uint32_t *)s)[1] ^ ((const uint32_t *)e)[1];
    o[2] = ((const uint32_t *)s)[2] ^ ((const uint32_t *)e)[2];
    return 0;
}

static int32_t __attribute__((thiscall)) st_wpRay_Hit(void *mesh, const float *s,
                                                      const float *e, float *o)
{
    (void)mesh;
    o[0] = ((const uint32_t *)s)[0] ^ ((const uint32_t *)e)[0];
    o[1] = ((const uint32_t *)s)[1] ^ ((const uint32_t *)e)[1];
    o[2] = ((const uint32_t *)s)[2] ^ ((const uint32_t *)e)[2];
    return 1;
}

// M135h: geometry-dependent third stub. Fixtures keep every matrix/coordinate
// an integer-valued float, so the transformed ls/le are exact integers and
// these conversions are bit-identical on both sides. Start-ray and end-ray
// segments to the same waypoint DIFFER, so a visibility ray can pass while its
// counterpart hits -> bAnyStartVis (0x004bb9a4) and bAnyEndVis (0x004bbc3a)
// decouple and the merge shapes 0x004bbc89 (both), 0x004bbd2e (start-only)
// and 0x004bbd8a (end-only) become reachable; with constant Pass/Hit they are
// not (all rays meet the same stubs in the same j order).
static int32_t __attribute__((thiscall)) st_wpRay_Geo(void *mesh, const float *s,
                                                      const float *e, float *o)
{
    (void)mesh;
    o[0] = ((const uint32_t *)s)[0] ^ ((const uint32_t *)e)[0];
    o[1] = ((const uint32_t *)s)[1] ^ ((const uint32_t *)e)[1];
    o[2] = ((const uint32_t *)s)[2] ^ ((const uint32_t *)e)[2];
    int32_t v = (int32_t)s[0] + 3 * (int32_t)s[1] + 5 * (int32_t)s[2]
              + (int32_t)e[0] + 7 * (int32_t)e[1] + 11 * (int32_t)e[2];
    return v & 1;
}

RE_SELFTEST(0x004bb2b0, "AI_ComputeWaypointPathDistance", 200)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    void **wpPtrs = (void **)st.buf(1, 0x40);
    uint8_t *wpObjs = (uint8_t *)st.buf(2, 12 * 0x20);   // M135h: nWp up to 12
    uint8_t *nextHop = (uint8_t *)st.buf(3, 0x100);      // 12*12 bytes
    float *distMat = (float *)st.buf(4, 12 * 12 * 4);    // 12*12 floats
    uint8_t *arrHdr = (uint8_t *)st.buf(5, 0x20);
    void **slots = (void **)st.buf(6, 0x10);
    uint8_t *nodes = (uint8_t *)st.buf(7, 3 * 0x100 + 3 * 0x40);   // then the shapes

    // M135h: nWp up to 12 (1/6 of the cases) so the fixed 9-slot nearest tables
    // fill and the exhaustion arms fire: 0x004bb5e9 CMP EDX,9/JL falls through
    // to 0x004bb5ee FSTP ST0 (start side), 0x004bb651/JL to 0x004bb656 JMP
    // (end side). nWp 0 gains nothing (the TEST/JLE at 0x004bb542 joins an
    // already-covered block).
    int32_t nWp = (st.range(0, 5) == 0) ? (int32_t)st.range(10, 12)
                                        : (int32_t)st.range(1, 9);
    for (int k = 0; k < nWp; ++k) {
        uint8_t *o = wpObjs + k * 0x20;
        if (nWp >= 10 && k == nWp - 1) {
            // M135h: in every nWp>9 case park the LAST waypoint far away
            // (endpoints +-150, other wps +-400 keep every other distance
            // <= ~570; this one is >= ~3850): both nearest-9 scans then run
            // their slot walk to EDX=9 and fall through 0x004bb5e9's JL to
            // 0x004bb5ee FSTP ST0 (start side) and 0x004bb651's JL to
            // 0x004bb656 JMP 0x004bb69d (end side). Random draws alone did
            // not make the end side exhaust in 200 cases.
            *(float *)(o + 0x14) = (k & 2) ? -4000.0f : 4000.0f;
            *(float *)(o + 0x1c) = (k & 2) ? 4000.0f : -4000.0f;
        } else {
            *(float *)(o + 0x14) = stsv_randFx(st, -400, 400);   // x (M143i: fractional)
            *(float *)(o + 0x1c) = stsv_randFx(st, -400, 400);   // z
        }
        wpPtrs[k] = o;
    }
    if (nWp >= 3 && st.range(0, 5) == 0) {
        // M143i (K3 NaN polarity): NaN wpX of waypoint 0 makes dE32 (and dS) NaN.
        // Start side (0x004bb5da FCOM with ST0 = dS; 0x004bb5e3 TEST AH,0x1 / JNZ
        // 0x004bb5f2): unordered sets C0 -> the scan stops at that slot and the NaN is
        // overwritten by the next waypoint - C's `startDist[slot2] <= dS` is identical.
        // End side (0x004bb63e FLD endDist[slot]; 0x004bb645 FCOMP dE32; 0x004bb64b
        // TEST AH,0x41 / JZ 0x004bb658): unordered does NOT stop it, so every later
        // waypoint is inserted BEHIND the NaN (and with 9 filled slots the insert is
        // skipped at 0x004bb656) where `endDist[slot2] <= dE32` stopped at slot 0 and
        // replaced it. The tables then feed different (u,v) pairs; the min-search itself
        // is polarity-free (0x004bbd11/0x004bbd5a/0x004bbdee FCOMP + TEST AH,0x41 / JNZ
        // skip = update only on ordered sum < best, same as C's `d < bestDist`), and the
        // first candidate is stored on bestWp == -1 (0x004bbcfa CMP EBP,-1 / JZ) both ways.
        *(float *)(wpObjs + 0x14) = (float)__builtin_nanf("");
    }
    st.fill(nextHop, 0x100);
    for (int k = 0; k < 12 * 12; ++k) distMat[k] = stsv_randFx(st, 0, 500);

    int32_t nObs = (int32_t)st.range(0, 3);
    if (st.range(0, 3) == 0) nObs = 0;                       // plain-segment half-ish
    if (st.range(0, 5) == 0) {
        // M135h: NULL obstacle list covers the nObs-ternary XOR arm
        // 0x004bb345 (TEST/JZ at 0x004bb33e); scan skipped, i==nObs==0 ->
        // directDist. The inlined ObstacleArray_Slot arms 0x004bb357/0x004bb363
        // (header-NULL / idx<0) and their copies 0x004bb737..0x004bb75e,
        // 0x004bb9ec..0x004bba11 and the shared tail 0x004bbe62-6b are DEAD:
        // the loops only run with a non-NULL header and their bounds j<nObs
        // keep the index in [0,count).
        g_pObstacleList_5b7540 = NULL;
    } else {
        for (int k = 0; k < nObs; ++k) {
            uint8_t *nd = nodes + k * 0x100;
            slots[k] = nd;
            if (st.range(0, 3) == 0) {
                *(void **)(nd + 0x28) = NULL;
            } else {
                uint8_t *sh = nodes + 3 * 0x100 + k * 0x40;
                *(void **)(sh + 0x00) = sh + 0x08;           // vtable inside the shape
                void *stub = (st.range(0, 2) == 0) ? (void *)&st_wpRay_Pass
                                 : ((st.range(0, 1) != 0) ? (void *)&st_wpRay_Hit
                                                          : (void *)&st_wpRay_Geo);
                *(void **)(sh + 0x08 + 0x18) = stub;         // vtable[6] (slot +0x18)
                *(void **)(nd + 0x28) = sh;
            }
            for (int m = 0; m < 11; ++m)                     // forward matrix +0x70..
                *(float *)(nd + 0x70 + m * 4) = stsv_randFx(st, -4, 4);
            for (int m = 0; m < 15; ++m)                     // inverse +0xb0..0xe8
                *(float *)(nd + 0xb0 + m * 4) = stsv_randFx(st, -4, 4);
        }
        *(void **)(arrHdr + 0x00) = slots;                   // CDynArray {data,count,stride}
        *(int32_t *)(arrHdr + 0x04) = nObs;
        *(int32_t *)(arrHdr + 0x08) = 4;
        g_pObstacleList_5b7540 = (CDynArray *)arrHdr;
    }

    g_NavCount_58be1c = nWp;
    g_NavNextHop_58a018 = nextHop;
    g_NavWaypointObjs_58a028 = (CEditorPlacedObject **)wpPtrs;
    g_NavDistMatrix_58a0cc = distMat;
    g_DefaultWeatherCamY_589a84 = stsv_randFx(st, -50, 150);

    st.ret_ld(st.call<float (__attribute__((thiscall)) *)(
                  CScriptVM *, float, float, float, float, float, float)>(
        vm, stsv_randFx(st, -150, 150), stsv_randFx(st, -50, 50), stsv_randFx(st, -150, 150),
            stsv_randFx(st, -150, 150), stsv_randFx(st, -50, 50), stsv_randFx(st, -150, 150)));
}

// M138e (session 453): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_SpawnFortressFromScript (0x004babb0,
// __thiscall(CScriptVM*, const char *f01Name, uint32_t spawnType, int32_t team,
// void *pSpawnObj, uint32_t dstReg, const char *aiScript), RET 0x18 at 0x004bac7c;
// Ghidra C via fnctx.py THIS session + the rebuild header at scriptvm.cpp:4934-4945,
// whose asm sites (0x004bac2b-7c) it documents). team > 3 -> 0xff (byte-normalized);
// playerSlot byte = spawnType & 0x1000000 ? byte[g_GameStats_5bc4a8 + 2] : team|0x10
// (both globals st buffers); pSpawnObj NULL -> coords 0 else +0x14/+0x1c/+0x24 into
// the parameter block (which only feeds the Init call below). self+0xfc = head of
// g_FortressFreeList, THEN CScriptVM_SetFortressRegister(self, dstReg, that value)
// (callee 0x004b3e70 - verified by its own test above), then the test RE-READS
// self+0xfc (0x004bac5b): with the free-list head NULL (2/3 of the cases; the armed
// third is described under the body) CFortress_InitFromSpawn 0x0042cf50 (full fortress
// creation incl. heap and mission state) never runs - past the unlink the Init arm
// belongs to the runtime lane (see the 0x0042cf50 skip note).
RE_SELFTEST(0x004babb0, "CScriptVM_SpawnFortressFromScript", 200)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *fort = (uint8_t *)st.buf(1, 0x1b68);
    st.fill(fort, 0x1b68);
    uint8_t *comp = (uint8_t *)st.buf(2, 0x400);
    st.fill(comp, 0x400);
    int32_t *regB = (int32_t *)st.buf(3, 32);   // dstReg 3..0x12 target: vm+0xcc pRegsB
    st.fill(regB, 32);
    uint8_t *sobj = (uint8_t *)st.buf(4, 0x30);
    st.fill(sobj, 0x30);
    uint8_t *ptab = (uint8_t *)st.buf(5, 8);
    st.fill(ptab, 8);

    vm->pOwnerFortress = (CFortress *)fort;
    vm->pCurComponent = (CFortressComponent *)comp;
    // M145-18: dstReg 3..0x12 goes to vm+0xcc/+0xd0 = pRegsB/nRegsB (004b3ed7/004b3eed/
    // 004b3ef7), not pRegsC; the old pin left that leg through st.fill noise.
    vm->pRegsB = regB;
    vm->nRegsB = (int32_t)st.range(0, 7);
    g_pCameraController_5bde80 = NULL;
    g_GameStats_5bc4a8 = ptab;
    // M145-18 (row t3_s0493_scriptvm): the claim is TRUE (004bac41 MOV EAX,[0x00574cc0]
    // / 004bac4c MOV [ESI+0xfc],EAX / 004bac52-56 PUSH ECX,PUSH EDX,CALL 0x004b3e70 /
    // 004bac5b RE-READ / 004bac61 TEST/JZ / 004bac65-72 CALL 0x0042cf50 read THIS
    // session) and the free-list head was NULL in EVERY case, so the setter only ever
    // saw value 0 and the if-test only ever took the JZ side. 1/3 of the cases now pin
    // the head to the st.buf fake fort (an st.buf address is the SAME on both sides, so
    // the pointer cells stay comparable) with the free-list link trio +0x00/+0x04/+0x08
    // zeroed: the callee's unlink 0x0042cf76-a7 then reads [0] at 0042cf92 and faults
    // there identically on both sides, which is the deepest point this leg can reach.
    // Deeper is a documented cap, not a fixture gap: RE_SELFTEST_SKIP(0x0042cf50) at
    // src/selftest/st_fortress.cpp:3688 lists why (heap new results stored into the
    // compared buffer - CScriptVM_ctor new 0x1284 at 0042d04b -> +0x1b34, shadow
    // renderer 0x74 at 0042d555 -> +0x467c; an UNGUARDED deref of the live camera
    // controller [0x005bde80] at 0042d629; game-state globals; and the tail into
    // Fortress_LoadFortFile 0x0042a610 (VFS), the UiTree calls 0x00489c60/0x0047f820 and
    // BroadcastSpawn 0x00406540). The SmartHeap window is ignored in case an earlier
    // allocation (0x00406190 / 0x00406450 run before the unlink) leaks.
    const bool freeListArm = (st.index % 3 == 0);
    if (freeListArm) {
        *(volatile uint32_t *)(fort + 0x00) = 0u;
        *(volatile uint32_t *)(fort + 0x04) = 0u;
        *(volatile uint32_t *)(fort + 0x08) = 0u;
        *(uint32_t *)(fort + 0x1b34) = 0;            // keep 0x004b3e70's 0x13..0x18 arm off
        g_FortressFreeList = (CFortress *)fort;      // 0x00574cc0
        st.ignore(0x0056f920, 0x400);
    } else {
        g_FortressFreeList = NULL;                   // keeps 0x0042cf50 out
    }

    uint32_t spawnType = (st.range(0, 1) ? (uint32_t)st.rand()
                                         : ((st.range(0, 1) ? 0x1000000u : 0u)
                                            | (uint32_t)st.rand()));
    int32_t team = (int32_t)st.range(0, 5);
    void *pSpawnObj = (st.range(0, 2) == 0) ? NULL : (void *)sobj;
    uint32_t dstReg = (st.range(0, 1) ? st.range(0, 0x1b) : st.range(0, 0xff));
    st.call<void (__attribute__((thiscall)) *)(
                  CScriptVM *, const char *, uint32_t, int32_t, void *, uint32_t,
                  const char *)>(
        vm, (const char *)(uintptr_t)st.buf(6, 8), spawnType, team, pSpawnObj, dstReg,
        (const char *)(uintptr_t)st.buf(7, 8));
}

// M138e (session 453): differential self-test for
// src/game/scriptvm.cpp:CScriptVM_RenderConsoleLines (0x004ba290,
// __thiscall(CScriptVM*, int16_t x, int16_t y), RET 0x8 at 0x004ba30b; Ghidra C via
// fnctx.py THIS session + the rebuild's asm map at scriptvm.cpp:4512-4519, session
// 162). fnctx lists NO direct callees; the draws go through the data slot
// g_pfnDrawText_5b3fb0 (CALL [0x005b3fb0] at 0x004ba2f2/0x004ba34f): GCC fastcall
// fontIdx ECX, colour EDX, then PUSH x/y/text/clipRect with callee pop (no ADD ESP,
// comment at scriptvm.cpp:4507-4510; the clip is always the STATIC .data rect
// 0x005b3f98). The test installs a DLL stub in the slot: C __stdcall of the four
// stack args (GCC emits RET 0x10) accumulating call count / (x,y) / text bytes
// into three .data counters the harness resets and compares - so the loop shape
// (maxLines, row height, index wrap, colour/text SOURCES as pointers) is pinned.
// The fontIdx and colour BYTES travel in ECX/EDX and cannot be read from a C stub,
// so a wrong colour byte or font index at a site is NOT caught by this test.
// HUD arm (bGlobalVM != 0): g_pHudLayout_5b6e10 +0x3f maxLines (can be <= 0 ->
// nothing drawn), +0x3e row height, +0x0b font idx, lineIdx = consoleWriteIdx with
// the 0x004ba2be negative-wrap; non-HUD arm: 16 rows from consoleWriteIdx+1 with
// the signed 0x10 wrap. consoleLines/consoleLineColors inside the vm buffer.
// The stub accumulates into three .data counters the harness resets before and
// compares after EACH side (a DLL static would leak side A's state into side B):
// call count, geometry hash, text-byte hash.
static void __attribute__((stdcall)) st_rc_DrawTextStub(int x, int y,
                                                        const char *szText,
                                                        const void *pClip)
{
    (void)pClip;
    g_FramePitch2_5b3f88 = g_FramePitch2_5b3f88 + 1;
    g_FrameWidth_5b3f90 = (int32_t)((uint32_t)g_FrameWidth_5b3f90 * 33u
                                   + (uint32_t)x * 7u + (uint32_t)y);
    g_surfDescPitch_5b5ff0 = (int32_t)((uint32_t)g_surfDescPitch_5b5ff0 * 17u
                                       + (uint32_t)(uint8_t)szText[0] * 3u
                                       + (uint32_t)(uint8_t)szText[1]);
}

RE_SELFTEST(0x004ba290, "CScriptVM_RenderConsoleLines", 150)
{
    CScriptVM *vm = (CScriptVM *)st.buf(0, sizeof(CScriptVM));
    st.fill(vm, sizeof(CScriptVM));
    uint8_t *hud = (uint8_t *)st.buf(1, 0x60);
    st.fill(hud, 0x60);
    g_pHudLayout_5b6e10 = hud;
    g_pfnDrawText_5b3fb0 = (DrawText2DFn)&st_rc_DrawTextStub;
    g_FramePitch2_5b3f88 = 0;
    g_FrameWidth_5b3f90 = 0;
    g_surfDescPitch_5b5ff0 = 0;
    // M135h: pin bGlobalVM (the 0x004ba2a4 HUD gate) to 0 in 1/4 of the cases:
    // the st.fill almost never gives 0, so the non-HUD ring
    // (LAB_004ba30e..0x004ba35a, 4 blocks) was never reached. In the non-HUD
    // arm there is NO negative-index fixup (the HUD arm's LEA ESI,[ECX-0x1]),
    // so keep consoleWriteIdx >= 0 there.
    bool hudMode = st.range(0, 3) != 0;
    vm->bGlobalVM = hudMode ? (uint32_t)st.range(1, 0xffffffffu) : 0u;
    // keep the index inside the 16-slot ring (+ the negative HUD wrap arm):
    // a random int32 would index consoleLines[] far outside the vm buffer and
    // fault ~half the cases (INT_MIN+1 stays negative past the >=0x10 clamp).
    vm->consoleWriteIdx = (hudMode && st.range(0, 3) == 0)
                            ? -(int32_t)st.range(1, 3)
                            : (int32_t)st.range(0, 17);
    // maxLines = MOVSX byte [hud+0x3f]: >16 rows would address consoleLines[]
    // past the vm struct and fault the stub's text read; keep 0..16 plus a
    // few <= 0 ("nothing drawn") values.
    hud[0x3f] = (uint8_t)(char)(int)(st.range(0, 5) == 0 ? -st.range(1, 4)
                                                        : st.range(0, 16));
    st.call<void (__attribute__((thiscall)) *)(CScriptVM *, int16_t, int16_t)>(
        vm, (int16_t)st.rand(), (int16_t)st.rand());
}

// RE_SELFTEST_SKIP(0x004ba370): ScriptVM_SendNetworkScriptVars (fnctx callee list
// THIS session: 5 callees 0x00407520 / 0x00410660 / 0x00410fb0 / 0x0041c9b0 /
// 0x0040df10 - the net_sync.cpp:5194 transport send (fastcall pTransport ECX);
// single caller is ExecuteSlice 0x004b1404) needs a live multiplayer session:
// the transport objects come from g_NetSession_574644, sends are NONDET (socket
// timestamps). Self-test rule: no sockets, no heap.
// RE_SELFTEST_SKIP(0x004ba480): Mission_LoadMissionScriptFile (fnctx THIS session:
// source string C:\strat\strat\asource\mission.cpp, error strings "Couldn't load
// mission script data file - %s." etc.; callees 0x004dbcf0/0x004de290/0x004dbd80
// VFS file open/read, 0x00528320 sprintf, 0x00425cb0/0x00425b00 fatal-error boxes,
// 0x00523420/0x00523220 Mem_Alloc/Mem_Free, 0x004578f0/0x00457930) - file I/O plus
// fatal dialog: needs the real VFS and exits the process on missing data.
// RE_SELFTEST_SKIP(0x004ba830): Mission_LoadAIScriptFile (fnctx THIS session: same
// fingerprint - ".\aiscript\ai_fort\" string, the four "ai script data file" error
// strings, and the identical 10-callee set 0x004dbcf0/0x004de290/0x00528320/
// 0x00425cb0/0x00425b00/0x00523220/0x00523420/0x004dbd80/0x004578f0/0x00457930) -
// file I/O plus fatal dialog, same reason as 0x004ba480.
