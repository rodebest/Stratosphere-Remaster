// Differential self-tests for the file-dialog screen (src/game/dialogs.cpp).
// See src/core/selftest.h. T10 chunk 1 (session 123).
#include "../core/selftest.h"
#include <cstring>

typedef void (__attribute__((thiscall)) *HitTest_t)(void *);
// 0x005063c0 (thiscall ECX=self, plain RET): self+0x7d = self+0x7c
// (0x005063c0/0x005063cb, hitCode prev/cur). Cursor Y = [0x005b7874]
// (0x005063ce), X = [0x005b7878] (0x005063e9). Rect from self: top +0x94,
// left +0x98, bottom +0x9c, right +0xa0 (dwords, inclusive bounds: JL/JG
// reject at 0x005063d7-0x005063f8). Inside: idx = (X-left)*(bottom-top) +
// (Y-top), mask byte = byte[[self+0x80] + 0x10 + idx] (0x005063fa-0x0050640b),
// stored to self+0x7c (0x0050640e); outside: self+0x7c = 0 (0x00506417).
RE_SELFTEST(0x005063c0, "CFileDialogScreen_HitTestMaskAtCursor", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xa8);
    st.fill(self, 0xa8);                       // +0x7c/+0x7d keep random bytes
    uint8_t *mask = (uint8_t *)st.buf(1, 512);
    st.fill(mask, 512);
    int32_t top  = (int32_t)st.range(0, 100);
    int32_t left = (int32_t)st.range(0, 100);
    int32_t w    = (int32_t)st.range(1, 16);
    int32_t h    = (int32_t)st.range(1, 16);
    *(int32_t *)(self + 0x94) = top;
    *(int32_t *)(self + 0x98) = left;
    *(int32_t *)(self + 0x9c) = top + h;
    *(int32_t *)(self + 0xa0) = left + w;
    *(uint32_t *)(self + 0x80) = (uint32_t)(uintptr_t)mask;
    int32_t x, y;
    if (st.range(0, 1)) {                      // inside the rect (inclusive)
        x = left + (int32_t)st.range(0, (uint32_t)w - 1);
        y = top  + (int32_t)st.range(0, (uint32_t)h - 1);
    } else {                                   // anywhere (inside by luck too)
        x = (int32_t)st.range(0, 300) - 100;
        y = (int32_t)st.range(0, 300) - 100;
    }
    *(volatile int32_t *)0x005b7874 = y;
    *(volatile int32_t *)0x005b7878 = x;
    st.call<HitTest_t>(self);
}

// ---------------------------------------------------------------------------
// M136l chunk 1 (session 435): the modal-dialog classes in dialogs.cpp
// (CModalDialogBase 0x44, COkModalDialog 0x88, COkCancelModalDialog 0x13c;
// struct layouts at dialogs.cpp:41-85). Field offsets below come from the asm
// of these eight functions (context pack, read this session).
// CSpriteSurface: surface +0x00, rcDest +0x04..+0x10, offsetX/offsetY +0x2c/+0x30.
// CSpriteSurface_Dtor (0x00502f30, Ghidra head this session): `if (*p) Release;
// *p = 0; p[1..0xd] = 0` - a sprite with surface == 0 is a pure field clear, so
// a zeroed st.buf is safe for the three scalar-deleting destructors.
// FM_GetLeftPress (0x004e1760, Ghidra head this session): returns
// word[0x005ee710] & 1 (plus writes to the three out params, all NULL here).
// The FastMouse state is .data, reset before each side, so it is deterministic.
// ---------------------------------------------------------------------------

typedef void *(__attribute__((thiscall)) *ScalarDtor_t)(void *, uint8_t);

// 0x004fcab0: MOV [ESI],0x53da30 (0x004fcab6), Dtor(self+0x8) (0x004fcabc),
// TEST byte [ESP+0x8],1 -> Mem_Free(self) (0x004fcac9 CALL 0x00523220),
// MOV EAX,ESI; RET 0x4.
// M145-15 arm (review row TRUE: the old body forced flags & ~1u and kept the
// bgSprite surface +0x08 zero, so both the deleting leg and the surface
// release were blind):
//  - 1/3 heapSelf (crt_malloc 0x005230f0, the st_vfs.cpp:1205 chunk-2 recipe):
//    flags bit 0 SET -> the Mem_Free(self) leg runs on both engines (a real
//    heap block, never the st.buf pool); st.ret(r == self) pins MOV ESI->EAX;
//    the Dtor leg still sees surface +0x08 = 0 (a random heap dword there
//    would deref through garbage inside 0x00502f30).
//  - the other 2/3 stay st.buf with bit0 CLEAR (Mem_Free of an st.buf address
//    faults the harness pool), and 1/2 of those give the surface +0x08 a mock
//    object: CSpriteSurface_Dtor 0x00502f30 (Ghidra THIS session) does
//    `p=*param; if (p) CALL [*p+8](p); p[0..0xe] = 0` - the vtable slot 2
//    stub bumps a counter INSIDE the mock st.buf (compared), which proves the
//    release leg ran on each side; the field clear 0x08..0x3c is compared too.
static int32_t __attribute__((stdcall)) StubRel_Fcb(void *surf)
{
    ((uint32_t *)surf)[1]++;          // release count in the compared st.buf
    return 1;
}
RE_SELFTEST(0x004fcab0, "CModalDialogBase_ScalarDeletingDestructor", 200)
{
    st.ignore(0x0056f920, 0x400);     // heap control block churn (session recipe)
    bool heapSelf = (st.range(0, 2) == 0);
    bool surfArm = false;
    uint8_t *self;
    if (heapSelf) {
        self = (uint8_t *)crt_malloc(0x44);
        st.ret(self != 0);
        st.fill(self, 0x44);
        *(uint32_t *)(self + 0x08) = 0;   // Dtor leg: surface stays NULL here
    } else {
        self = (uint8_t *)st.buf(0, 0x44);   // zeroed buffer
        st.fill(self + 0x00, 0x08);          // vtable + frameCount random
        st.fill(self + 0x0c, 0x38);          // bgSprite payload past its surface
        surfArm = (st.range(0, 1) != 0);
        if (surfArm) {
            uint8_t *surf = (uint8_t *)st.buf(1, 0x24);     // zeroed: [0] vtbl, [1] count
            void **vtbl = (void **)st.buf(2, 0x24);
            vtbl[2] = (void *)&StubRel_Fcb;                 // CSpriteSurface_Dtor [*[p]+8]
            *(uint32_t *)(surf + 0x00) = (uint32_t)(uintptr_t)vtbl;
            *(uint32_t *)(self + 0x08) = (uint32_t)(uintptr_t)surf;
        }
    }
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    void *r = st.call<ScalarDtor_t>(self, (uint8_t)flags);
    st.ret(r == self);
}

// 0x004fcae0 (M142l-7): MOV EAX,[ECX+4] / INC EAX / MOV [ECX+4],EAX
// (0x004fcae0-4), MOV AL,1 (0x004fcae7), RET 4 - the base vtable 0x0053da30
// Render slot (+8). The target argument is never read; frameCount (+0x04) and
// the returned 1 are both observable.
typedef uint8_t (__attribute__((thiscall)) *BaseRender_t)(void *, void *);
RE_SELFTEST(0x004fcae0, "CModalDialogBase_Render", 100)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x44);   // CModalDialogBase
    st.fill(self, 0x44);
    st.ret(st.call<BaseRender_t>(self, (void *)(uintptr_t)0x11223344));
}

// 0x004fccb0: vt OK (0x004fccb6), Dtor(+0x4c) (0x004fccbc), vt base (0x004fccc4),
// Dtor(+0x8) (0x004fccca), flags test at 0x004fcccf, RET 0x4.
// 140z-V5b (session 543): the 3rd block was never reached - the deleting leg
// `PUSH ESI; CALL 0x00523220; ADD ESP,4` (0x004fccd6..0x004fccdc). 1/3 of the cases now put
// `self` on the CRT heap with flags bit 0 SET, the 0x004fcab0 recipe above (Mem_Free of an
// st.buf address faults the harness pool, so that stays bit0-clear). The sub-object heads
// +0x08/+0x4c are zeroed in the heap arm as well: CSpriteSurface_Dtor 0x00502f30 reads
// `p = *param` and would deref heap garbage before the free leg. 3 of 3 blocks.
RE_SELFTEST(0x004fccb0, "COkModalDialog_ScalarDeletingDestructor", 200)
{
    st.ignore(0x0056f920, 0x400);             // heap control block churn (0x004fcab0 recipe)
    bool heapSelf = (st.range(0, 2) == 0);
    uint8_t *self;
    if (heapSelf) {
        self = (uint8_t *)crt_malloc(0x88);
        st.ret(self != 0);
        st.fill(self, 0x88);
        *(uint32_t *)(self + 0x08) = 0;       // Dtor legs see NULL
        *(uint32_t *)(self + 0x4c) = 0;
    } else {
        self = (uint8_t *)st.buf(0, 0x88);    // surfaces +0x08/+0x4c stay 0
        st.fill(self + 0x00, 0x08);
        st.fill(self + 0x0c, 0x38);           // bgSprite
        st.fill(self + 0x44, 0x08);           // okHovered/unk/callback (cb stays 0)
        *(uint32_t *)(self + 0x48) = 0;
        st.fill(self + 0x50, 0x38);           // okSprite
    }
    uint8_t flags = (uint8_t)(heapSelf ? (st.rand() | 1u) : (st.rand() & ~1u));
    st.ret(st.call<ScalarDtor_t>(self, flags));
}

// 0x004fd150: vt OKCancel (0x004fd159), Dtor +0x100/+0xc4/+0x88/+0x4c (0x004fd15f
// ..0x004fd17d), vt base (0x004fd185), Dtor +0x8 (0x004fd18b), RET 0x4.
// 140z-V5b (session 543): 3rd block = the deleting leg 0x004fd197..0x004fd19d
// (PUSH ESI; CALL 0x00523220; ADD ESP,4). Same heapSelf arm as 0x004fccb0 above; the five
// sub-object heads (+0x08/+0x4c/+0x88/+0xc4/+0x100, the LEA ECX operands the asm feeds to
// 0x00502f30) are NULL in the heap arm too. 3 of 3 blocks.
RE_SELFTEST(0x004fd150, "COkCancelModalDialog_ScalarDeletingDestructor", 200)
{
    st.ignore(0x0056f920, 0x400);             // heap control block churn (0x004fcab0 recipe)
    bool heapSelf = (st.range(0, 2) == 0);
    uint8_t *self;
    if (heapSelf) {
        self = (uint8_t *)crt_malloc(0x13c);
        st.ret(self != 0);
        st.fill(self, 0x13c);
        *(uint32_t *)(self + 0x008) = 0;      // the five Dtor legs see NULL
        *(uint32_t *)(self + 0x04c) = 0;
        *(uint32_t *)(self + 0x088) = 0;
        *(uint32_t *)(self + 0x0c4) = 0;
        *(uint32_t *)(self + 0x100) = 0;
    } else {
        self = (uint8_t *)st.buf(0, 0x13c);   // surfaces +0x08/4c/88/c4/100 stay 0
        st.fill(self + 0x00, 0x08);
        st.fill(self + 0x0c, 0x38);
        st.fill(self + 0x44, 0x08);
        *(uint32_t *)(self + 0x48) = 0;       // callback
        st.fill(self + 0x50, 0x38);
        st.fill(self + 0x8c, 0x38);
        st.fill(self + 0xc8, 0x38);
        st.fill(self + 0x104, 0x38);
    }
    uint8_t flags = (uint8_t)(heapSelf ? (st.rand() | 1u) : (st.rand() & ~1u));
    st.ret(st.call<ScalarDtor_t>(self, flags));
}

typedef uint8_t (__attribute__((thiscall)) *OkProcessInput_t)(void *, int32_t, int32_t);

// 0x004fccf0 RET 0x8. frameCount <= 1 -> 5 (0x004fcd02). Enter (0x004fcd0b-2e:
// (!b5ee5db || b5ee4d3) && b5ee1bb) and Escape (0x004fcd63-84: same shape on
// 5ee5cd/5ee4c5/5ee1ad) are pinned off through 0x005ee1bb/0x005ee1ad = 0: both
// arms call SoundPlayChannel (0x004fcd48 / 0x004fcdf8, ECX = g_SoundMgr_5b78c8,
// 0 at image start). bg test INCLUSIVE (JL/JG -> 6 at 0x004fce1d), OK-rect test
// STRICT (JLE/JGE -> 5 at 0x004fce16); inside: +0x44=1 (0x004fcdd4) then
// FM_GetLeftPress(0x005b9cdc,0,0,0) at 0x004fcdcf forced to 0 (word 0x005ee710
// = 0) -> 3 (0x004fce0f).
RE_SELFTEST(0x004fccf0, "COkModalDialog_ProcessInput", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x88);   // sprites' surfaces stay 0
    *(volatile uint8_t *)0x005ee1bb = 0;          // Enter pressed flag
    *(volatile uint8_t *)0x005ee1ad = 0;          // Escape pressed flag
    *(volatile uint8_t *)0x005ee5db = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee4d3 = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee5cd = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee4c5 = (uint8_t)st.range(0, 1);
    *(volatile uint16_t *)0x005ee710 = 0;         // FM_GetLeftPress -> 0

    *(int32_t *)(self + 0x04) =                  // frameCount
        st.range(0, 2) == 0 ? (int32_t)st.range(0, 1) : (int32_t)st.range(2, 9);
    int32_t bl = (int32_t)st.range(0, 30), bt = (int32_t)st.range(0, 30);
    int32_t br = bl + (int32_t)st.range(20, 120), bb = bt + (int32_t)st.range(20, 120);
    int32_t ol = bl + (int32_t)st.range(1, 10), ot = bt + (int32_t)st.range(1, 10);
    int32_t orr = ol + (int32_t)st.range(4, 30), ob = ot + (int32_t)st.range(4, 30);
    *(int32_t *)(self + 0x0c) = bl;  *(int32_t *)(self + 0x10) = bt;
    *(int32_t *)(self + 0x14) = br;  *(int32_t *)(self + 0x18) = bb;
    *(int32_t *)(self + 0x50) = ol;  *(int32_t *)(self + 0x54) = ot;
    *(int32_t *)(self + 0x58) = orr; *(int32_t *)(self + 0x5c) = ob;
    *(uint8_t *)(self + 0x44) = (uint8_t)st.range(0, 1);
    *(void **)(self + 0x48) = (void *)0;          // callback NULL (not reached anyway)

    int32_t x, y;
    switch (st.range(0, 3)) {
        case 0: x = bl + (int32_t)st.range(0, (uint32_t)(br - bl));       // in bg
                y = bt + (int32_t)st.range(0, (uint32_t)(bb - bt)); break;
        case 1: x = ol + (int32_t)st.range(1, (uint32_t)(orr - ol - 1));  // in OK (strict)
                y = ot + (int32_t)st.range(1, (uint32_t)(ob - ot - 1)); break;
        case 2: x = ol;                                                   // OK boundary -> 5
                y = ot + (int32_t)st.range(0, (uint32_t)(ob - ot)); break;
        default: x = bl - 1 - (int32_t)st.range(0, 9);                    // left of bg -> 6
                y = (int32_t)st.range(0, 255); break;
    }
    st.ret(st.call<OkProcessInput_t>(self, x, y));
}

typedef uint8_t (__attribute__((thiscall)) *OkCancelProcessInput_t)(void *, int32_t, int32_t);

// 0x004fd1b0 RET 0x8. frameCount <= 1 -> 5 (0x004fd1c5). bg INCLUSIVE (-> 6 at
// 0x004fd331); OK hover STRICT on the +0x88 sprite rcDest +0x8c/+0x90/+0x94/
// +0x98 -> +0x44=1 (0x004fd27e); cancel hover STRICT on +0x100 sprite rcDest
// +0x104/+0x108/+0x10c/+0x110 -> +0x45=1 (0x004fd2ea); else 5.
// M145-15 arm (review row TRUE: the old body pinned 0x005ee1bb = 0 and the
// callback NULL, so the Enter gate 0x004fd1cd-ed, the SoundPlayChannel calls
// and all three callback sites were blind). asm.py dump of 0x004fd1b0 THIS
// session:
//  Enter gate: (5ee5db==0 || 5ee4d3!=0) && 5ee1bb!=0.
//  004fd1f1-209 (same shape at 004fd28b/004fd2f7): CMP byte [0x005ba2dc],5 ->
//    PUSH 0 / PUSH 0x9c; MOV ECX,[0x005b78c8]; CALL 0x005220f0. Ghidra THIS
//    session: SoundPlayChannel has NO ECX guard - it reads *(int*)(mgr+0x394)
//    and indexes (short)table[id*0x1c]; the mock's table holds -1 in the first
//    short of slots 0 and 0x9c, so the callee bails at its second guard and
//    returns (identical on both engines, no writes).
//  004fd20e-21b: ESI = [self+0x48]; TEST; JZ 0x004fd31f (return 0); MOV CL,4;
//    CALL ESI with NO stack args (CL=2 at 004fd2af after an OK click, CL=1 at
//    004fd31b after a cancel click). The stub writes its tag through
//    [0x005b9a18] = self (a .data cell the body pins, same both sides) into
//    the compared scratch dword self+0x140.
//  click sites 004fd273-82/004fd2df-ee: PUSH 0,0,0 / MOV ECX,0x5b9cdc / CALL
//    0x004e1760. FM_GetLeftPress (Ghidra THIS session): all three out-writes
//    are NULL-guarded (params 2/3 are 0), param1 = the cell 0x005b9cdc itself,
//    *0x005b9cdc = [0x005ee710] & 0xE0 (compared .data store), EAX = bit 0.
// Modes by st.index % 4: 0 = Enter leg, 1 = OK click, 2 = cancel click,
// 3 = the old shape (no Enter, no press, callback NULL). Press bit randomised
// in modes 1/2 keeps the return-2/return-1 legs; callback NULL in 1/4 of the
// arm modes keeps the JZ-to-004fd31f leg alive.
static void __attribute__((cdecl)) StubCb_Fd1(void)
{
    uint8_t *s = (uint8_t *)(uintptr_t)*(volatile uint32_t *)0x005b9a18;
    *(uint32_t *)(s + 0x140) = 0x0BEE7003u;      // tag in the compared st.buf
}
RE_SELFTEST(0x004fd1b0, "COkCancelModalDialog_ProcessInput", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x148);  // +0x140 = callback tag scratch
    int mode = (int)(st.index % 4);
    *(volatile uint8_t *)0x005ee1bb = (mode == 0) ? 1 : 0;
    *(volatile uint8_t *)0x005ee5db = (mode == 0) ? 0 : (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee4d3 = (uint8_t)st.range(0, 1);
    bool press = (mode == 1 || mode == 2) ? (st.range(0, 3) != 0) : false;
    *(volatile uint32_t *)0x005ee710 = press ? (st.rand() | 1u) : (st.rand() & ~1u);
    bool armSound = (mode != 3);
    if (armSound) {                               // SoundPlayChannel mgr mock
        uint8_t *mgr = (uint8_t *)st.buf(1, 0x3a0);
        uint8_t *tab = (uint8_t *)st.buf(2, 0x9c * 0x1c + 0x1c);
        *(uint16_t *)(tab + 0x00) = 0xFFFF;       // slot id 0   (gamede 5)
        *(uint16_t *)(tab + 0x9c * 0x1c) = 0xFFFF; // slot id 0x9c
        *(uint32_t *)(mgr + 0x394) = (uint32_t)(uintptr_t)tab;
        *(volatile uint32_t *)0x005b78c8 = (uint32_t)(uintptr_t)mgr;
        *(volatile uint8_t *)0x005ba2dc = (uint8_t)st.range(0, 1)
                                         ? 5 : (uint8_t)st.range(0, 255);
        if (st.range(0, 3) != 0)                  // callback set in 3/4
            *(void **)(self + 0x48) = (void *)&StubCb_Fd1;
        *(volatile uint32_t *)0x005b9a18 = (uint32_t)(uintptr_t)self;
    }

    *(int32_t *)(self + 0x04) = (mode == 0)
        ? (int32_t)st.range(2, 9)
        : (st.range(0, 2) == 0 ? (int32_t)st.range(0, 1) : (int32_t)st.range(2, 9));
    int32_t bl = (int32_t)st.range(0, 20), bt = (int32_t)st.range(0, 20);
    int32_t br = bl + (int32_t)st.range(80, 200), bb = bt + (int32_t)st.range(60, 120);
    int32_t ol = bl + (int32_t)st.range(5, 20), ot = bt + (int32_t)st.range(20, 40);
    int32_t orr = ol + (int32_t)st.range(10, 30), ob = ot + (int32_t)st.range(10, 20);
    int32_t cl = orr + (int32_t)st.range(5, 20), ct = ot;
    int32_t crr = cl + (int32_t)st.range(10, 30), cb = ob;   // cancel rect right of OK,
                                                            // still inside bg
    *(int32_t *)(self + 0x0c) = bl;  *(int32_t *)(self + 0x10) = bt;
    *(int32_t *)(self + 0x14) = br;  *(int32_t *)(self + 0x18) = bb;
    *(int32_t *)(self + 0x8c) = ol;  *(int32_t *)(self + 0x90) = ot;
    *(int32_t *)(self + 0x94) = orr; *(int32_t *)(self + 0x98) = ob;
    *(int32_t *)(self + 0x104) = cl; *(int32_t *)(self + 0x108) = ct;
    *(int32_t *)(self + 0x10c) = crr; *(int32_t *)(self + 0x110) = cb;
    *(uint8_t *)(self + 0x44) = (uint8_t)st.range(0, 1);
    *(uint8_t *)(self + 0x45) = (uint8_t)st.range(0, 1);
    *(void **)(self + 0x48) = (void *)0;

    // keep crr inside bg so the "in bg" zones stay meaningful
    if (crr >= br) br = crr + 4, *(int32_t *)(self + 0x14) = br;

    int32_t x, y;
    // modes 1/2 put the cursor strictly inside OK / cancel so the click legs
    // (004fd253-82 / 004fd2bf-ee) run; mode 0 (Enter) ignores the args, mode
    // 3 keeps the old random ladder.
    int pick = (mode == 1) ? 1 : (mode == 2) ? 2 : (int)st.range(0, 4);
    switch (pick) {
        case 0: x = bl + (int32_t)st.range(0, (uint32_t)(br - bl));       // in bg
                y = bt + (int32_t)st.range(0, (uint32_t)(bb - bt)); break;
        case 1: x = ol + (int32_t)st.range(1, (uint32_t)(orr - ol - 1));  // OK hover -> 2
                y = ot + (int32_t)st.range(1, (uint32_t)(ob - ot - 1)); break;
        case 2: x = cl + (int32_t)st.range(1, (uint32_t)(crr - cl - 1));  // cancel -> 1
                y = ct + (int32_t)st.range(1, (uint32_t)(cb - ct - 1)); break;
        case 3: x = cl;                                                   // cancel boundary -> 5
                y = ct + (int32_t)st.range(0, (uint32_t)(cb - ct)); break;
        default: y = bb + 1 + (int32_t)st.range(0, 9);                    // below bg -> 6
                x = (int32_t)st.range(0, 255); break;
    }
    st.ret(st.call<OkCancelProcessInput_t>(self, x, y));
    if (mode != 3 && *(volatile uint32_t *)(self + 0x140) == 0x0BEE7003u)
        st.ret(1);   // the callback stub ran on THIS side (proved per engine)
    else
        st.ret(0);
}

typedef uint8_t (__attribute__((thiscall)) *Render_t)(void *, void *);

// 0x004fce30 RET 0x4: frameCount = [ESI+4]+1 stored back (0x004fce38/40),
// BlitTransparentTo(+0x8, target) (0x004fce43), +0x44 test -> second blit of
// +0x4c (0x004fce53), MOV AL,1 (0x004fce59). CSpriteSurface_BlitTransparentTo
// (0x00503550, Ghidra head this session) returns at once when the sprite's
// surface (+0) is 0, before touching g_bSoftwareBlit_5b7fe4 or the target
// vtable, so the zeroed sprites make this a bookkeeping-only test.
RE_SELFTEST(0x004fce30, "COkModalDialog_Render", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x88);
    st.fill(self + 0x00, 0x08);                   // vtable + frameCount random
    st.fill(self + 0x0c, 0x38);                   // bgSprite (surface +0x08 stays 0)
    *(uint8_t *)(self + 0x44) = (uint8_t)st.range(0, 1);   // okHovered picks blit #2
    st.fill(self + 0x50, 0x38);                   // okSprite (surface +0x4c stays 0)
    void *target = st.buf(1, 8);
    st.fill(target, 8);                           // never dereferenced (surface == 0)
    *(volatile uint8_t *)0x005b7fe4 = 0;          // g_bSoftwareBlit_5b7fe4
    st.ret(st.call<Render_t>(self, target));
}

// ---------------------------------------------------------------------------
// M136l chunk 2 (session 436): 0x004fd340 / 0x004fd490 / 0x00505770 / 0x00506130.
// Raw byte offsets; the CSpriteSurface_Dtor/BlitTransparentTo/SetCursorStyle/
// FM_ClearMouse/CDaveArchive heads were re-read in Ghidra THIS session.

// 0x004fd340 RET 0x4 (arg at E+0x4): frameCount [ESI+4]+1 stored back
// (0x004fd348/50), blit bg +0x8 (0x004fd353), [ESI+0x44] okHovered -> blit
// +0x88 (0x004fd358-66), [ESI+0x45] cancelHovered -> blit +0x100
// (0x004fd36b-79), MOV AL,1 (0x004fd37f). CSpriteSurface_BlitTransparentTo
// (0x00503550, Ghidra THIS session) returns when the sprite's surface (+0) is
// 0, BEFORE testing g_bSoftwareBlit_5b7fe4 or touching the target vtable, so
// zeroing each sprite's surface dword makes this testable - Q0089's SKIP was wrong
// (same reason as 0x004fce30 above).
RE_SELFTEST(0x004fd340, "COkCancelModalDialog_Render", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x13c);
    st.fill(self, 0x13c);                              // all fields random...
    *(uint32_t *)(self + 0x008) = 0;                   // ...except the 3 surfaces
    *(uint32_t *)(self + 0x088) = 0;
    *(uint32_t *)(self + 0x100) = 0;
    *(uint8_t  *)(self + 0x044) = (uint8_t)st.range(0, 1);  // okHovered
    *(uint8_t  *)(self + 0x045) = (uint8_t)st.range(0, 1);  // cancelHovered
    void *target = st.buf(1, 8);
    st.fill(target, 8);                                // never dereferenced
    *(volatile uint8_t *)0x005b7fe4 = 0;
    st.ret(st.call<Render_t>(self, target));
}

// 0x004fd490 (cdecl, no value): ProcessInput = vtable slot 1 with the cursor
// pair [0x005b7874]/[0x005b7878] pushed in that order (0x004fd49d-4a7), BL = AL
// (0x004fd4aa); style arg = 1 iff signed byte res in [1,3] (TEST BL,BL + JLE
// 0x004fd4ae, CMP 3 + JG 0x004fd4b3); SetCursorStyle(g_pCursorGallery_5b78dc)
// (0x004fd4c1); reload [0x005b9a18] at 0x004fd4c6 (the stub can drop it);
// res==0 -> vtable slot 0 dtor + clear global (0x004fd4d4-4da) then
// FM_ClearMouse (CALL 0x004e19e0 at 0x004fd4e9: Ghidra THIS session only writes
// constants into 0x005ee6d8..0x005ee774, ECX unused, terminates because the
// byte loop increments one side until equal - deterministic), res!=0 ->
// vtable slot 2 render with [0x005fe230] (0x004fd4f0-4f8). The fake gallery
// (Ghidra head of 0x004e7030 THIS session: NULL-guarded,
// g_pSoftwareCursorManager == 0 takes the index walk, entry = idx*0x60 + [g+24],
// needs [entry+4] != 0)
// records the style argument, which pins the SIGNED res window (0x81 -> 0).
static uint8_t __attribute__((thiscall))
Stub490_ProcessInput(void *self, int a, int b)
{
    uint8_t *s = (uint8_t *)self;
    *(int32_t *)(s + 0x200) = a;                // [0x005b7874] first (0x004fd49d)
    *(int32_t *)(s + 0x204) = b;                // [0x005b7878] second (0x004fd49e-4a6)
    if (s[0x208]) *(volatile uint32_t *)0x005b9a18 = 0;  // dialog drops itself
    return s[0x20c];
}
static void __attribute__((thiscall)) Stub490_Dtor(void *self, int delFlag)
{
    uint8_t *s = (uint8_t *)self;
    s[0x210] = (uint8_t)delFlag;                // PUSH 0x1 (0x004fd4d6)
    *(int32_t *)(s + 0x214) = 0x0BEE7001;
}
static void __attribute__((thiscall)) Stub490_Render(void *self, void *backBuffer)
{
    uint8_t *s = (uint8_t *)self;
    *(int32_t *)(s + 0x218) = 0x0BEE7002;
    *(int32_t *)(s + 0x21c) = (int32_t)(uintptr_t)backBuffer;  // pinned 0
}
typedef void (__attribute__((cdecl)) *UpdateModalFn_t)(void);
RE_SELFTEST(0x004fd490, "UpdateAndRenderActiveModalDialog", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x220);
    st.fill(self, 0x220);
    void **vtbl = (void **)st.buf(1, 4 * sizeof(void *));
    vtbl[0] = (void *)&Stub490_Dtor;
    vtbl[1] = (void *)&Stub490_ProcessInput;
    vtbl[2] = (void *)&Stub490_Render;
    vtbl[3] = 0;
    *(uint32_t *)(self + 0x00) = (uint32_t)(uintptr_t)vtbl;

    static const uint8_t kRes[5] = { 0, 1, 3, 4, 0x81 };
    self[0x20c] = kRes[st.range(0, 4)];
    self[0x208] = (self[0x20c] == 0) ? (uint8_t)st.range(0, 1) : 0; // else fault in render
    *(volatile int32_t *)0x005b7874 = ((int32_t)st.range(0, 708) - 8);
    *(volatile int32_t *)0x005b7878 = ((int32_t)st.range(0, 708) - 8);
    *(volatile uint32_t *)0x005b9a18 = (uint32_t)(uintptr_t)self;
    // M145-15: the row's st.range(-8,700) wrap claim is STALE - the two lines
    // above already use the M143t pattern st.range(0,708)-8 (-8..700 signed).
    // What is TRUE: g_pBackBuffer_5fe230 was pinned NULL, so the render leg
    // (vtable slot 2, 0x004fd4f0-4f8) always folded the same 0 into self+0x21c
    // and the argument identity was never pinned. Now half the cases pass a
    // mock cell. g_pSoftwareCursorManager (0x00574be0) stays NULL on purpose:
    // the manager leg of 0x004e7030 (Ghidra THIS session) calls
    // CSoftwareCursorManager_SetActiveCursorSprite 0x004e2530, which
    // EnterCriticalSections mgr+0x140 on the mock and reads winmm timeGetTime
    // - kernel-CS-on-zeroed-memory + the Q115a timeGetTime nondet cap;
    // headless-unarmable, recorded in the fixlog.
    *(volatile uint32_t *)0x005fe230 =
        (st.range(0, 1) ? (uint32_t)(uintptr_t)st.buf(4, 0x10) : 0);

    // fake gallery: count short +0 = 8, style out +2, bases +4/+8,
    // entry array ptr dword +24, style dword out +28 (per the Ghidra head).
    uint8_t *g = (uint8_t *)st.buf(2, 0x20);
    st.fill(g, 0x20);
    uint8_t *ent = (uint8_t *)st.buf(3, 8 * 0x60);
    for (int i = 0; i < 8; ++i) *(uint32_t *)(ent + i * 0x60 + 4) = 0x1234000u + (uint32_t)i;
    *(uint16_t *)(g + 0x00) = 8;
    *(uint32_t *)(g + 0x18) = (uint32_t)(uintptr_t)ent;
    *(volatile uint32_t *)0x005b78dc = (uint32_t)(uintptr_t)g;  // g_pCursorGallery
    *(volatile uint32_t *)0x00574be0 = 0;       // g_pSoftwareCursorManager NULL
    st.call<UpdateModalFn_t>();
}

// 0x00505770 (thiscall, no value; pack asm 0x00505770-0x00505991): head
// walk [EDI+0xf4] freeing nodes (CALL 0x00523220 at 0x0050578e), drive list
// [EDI+0x108] with FreePointerIfNonNull(0x00508ce0) on node+8/+0xc,
// CDaveArchive_FreeAllLoadedChunks (MOV ECX,0x5bb2b8 + CALL 0x004fe570 at
// 0x005057fb - Ghidra THIS session: returns when [ecx+0xe0] == 0), conditional
// frees +0x4c/+0x54/+0x80, dtor+free +0x104/+0x114, COM_Release (+0x528/
// +0x52c, vtable +8), cursor pair on [0x00574be0] when game mode is 2/8
// (0x005058ab-0x005058cc), then 17 inline CSpriteSurface_Dtor (CALL 0x00502f30):
// +0x4ec FIRST (0x005058d3), then 0x49c..0x118 stride -0x3c (0x005058de-89).
// CSpriteSurface_Dtor (Ghidra THIS session) releases only *p != 0, then zeroes
// dwords [0..0xe] = the whole 0x3c block, so NULL-ing each surface dword makes
// the run a pure field clear that pins the block order and the 0x3c stride.
// M145-15 arm (review row TRUE: the old body zeroed EVERY member pointer, so
// both teardown loops and all conditional cleanup legs were skipped). Ghidra
// heads read THIS session: 0x00508ce0 FreePointerIfNonNull (free + store 0
// when the ECX slot != 0), 0x00405330 CSingleLineTextEdit_Dtor (vtable store,
// conditional free of +0x18, then a block guarded by DAT_005b9cd4), 0x004fec50
// CDirtyRectTracker_Destruct (free each entry of the page arrays at +8/+0xc
// up to (uint)g_nDrawPage_5b7bd4, then free the arrays and +4).
// All freed members are crt_malloc 0x005230f0 blocks (chunk-2 heap-dtor
// recipe, st_vfs.cpp:1204) - Mem_Free never touches an st.buf address. The
// gamede 2/8 leg runs on a mock cursor manager at [0x00574be0] (the two
// stores land in compared memory). One mock surface serves the +0x118 sprite
// block AND the +0x528/+0x52c COM legs: the vtable +8 stub bumps relN in the
// compared mock (== 3 per side proves all three release legs ran on BOTH
// engines, memory rule "a PASS does not prove an arm ran").
// Stay pinned off (recorded, honest caps):
//  - [0x005bb2b8+0xe0] chunk list: CDaveArchive_FreeAllLoadedChunks 0x004fe570
//    walks untested CDaveArchive chunk-node shapes (the Q64 archive lane);
//  - DAT_005b9cd4 stays 0: the CTextInputBuffer_SetChar/KeyCallback legs need
//    the FastMouse input-buffer object (0x00507080's same family).
typedef void (__attribute__((thiscall)) *FileDlgDestruct_t)(void *);
RE_SELFTEST(0x00505770, "CFileDialogScreen_Destruct", 200)
{
    st.ignore(0x0056f920, 0x400);     // SmartHeap churn (Q52 window)
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);
    int arm = (int)(st.index % 3);    // 0 = old all-NULL shape, 1 = single
                                      // members, 2 = chains + sub-pointers
    for (int32_t off = 0x118; off <= 0x49c; off += 0x3c)
        *(uint32_t *)(self + off) = 0;         // sprite surfaces
    *(uint32_t *)(self + 0x4ec) = 0;
    *(volatile uint32_t *)(0x005bb2b8 + 0xe0) = 0;  // archive chunk list NULL
    *(volatile uint32_t *)0x005b9cd4 = 0;           // 0x00405330 guard pinned off
    uint32_t *relN = 0;
    if (arm == 0) {
        *(uint32_t *)(self + 0x0f4) = 0;   // pFileList  -> no Mem_Free loop
        *(uint32_t *)(self + 0x108) = 0;   // pDriveList
        *(uint32_t *)(self + 0x04c) = 0;   // ext
        *(uint32_t *)(self + 0x054) = 0;   // unk_54
        *(uint32_t *)(self + 0x104) = 0;   // pTextEdit
        *(uint32_t *)(self + 0x114) = 0;   // pDirtyRectTracker
        *(uint32_t *)(self + 0x080) = 0;   // pMaskImage
        *(uint32_t *)(self + 0x528) = 0;   // pSurface_528
        *(uint32_t *)(self + 0x52c) = 0;   // pSurface_52c
        *(volatile uint32_t *)0x00574be0 = 0;           // cursor manager NULL
    } else {
        // file-list chain at +0xf4 (node +0x30c = next), freed node-by-node
        uint8_t *fl2 = 0;
        if (arm == 2) {
            fl2 = (uint8_t *)crt_malloc(0x310);
            st.ret(fl2 != 0);
            *(uint32_t *)(fl2 + 0x30c) = 0;
        }
        uint8_t *fl1 = (uint8_t *)crt_malloc(0x310);
        st.ret(fl1 != 0);
        *(uint32_t *)(fl1 + 0x30c) = (uint32_t)(uintptr_t)fl2;
        *(uint32_t *)(self + 0x0f4) = (uint32_t)(uintptr_t)fl1;
        // drive list at +0x108: node +0 prev / +4 next / +8 +0xc string slots
        uint8_t *dA = (uint8_t *)crt_malloc(0x14), *dB = 0;
        st.ret(dA != 0);
        *(uint32_t *)(dA + 0x00) = 0;
        *(uint32_t *)(dA + 0x04) = 0;
        *(uint32_t *)(dA + 0x08) = 0;
        *(uint32_t *)(dA + 0x0c) = 0;
        if (arm == 2) {
            dB = (uint8_t *)crt_malloc(0x14);
            st.ret(dB != 0);
            *(uint32_t *)(dB + 0x00) = (uint32_t)(uintptr_t)dA;
            *(uint32_t *)(dB + 0x04) = 0;
            char *s1 = (char *)crt_malloc(4);
            char *s2 = (char *)crt_malloc(4);
            st.ret(s1 != 0); st.ret(s2 != 0);
            *(void **)(dA + 0x08) = s1;        // FreePointerIfNonNull legs
            *(void **)(dA + 0x0c) = s2;
            *(uint32_t *)(dB + 0x08) = (uint32_t)(uintptr_t)crt_malloc(4);
            *(uint32_t *)(dB + 0x0c) = 0;      // dB's slots get freed too
            *(uint32_t *)(dA + 0x04) = (uint32_t)(uintptr_t)dB;   // walk -> dA then dB
        }
        *(uint32_t *)(self + 0x108) = (uint32_t)(uintptr_t)dA;
        *(void **)(self + 0x04c) = crt_malloc(4);   // ext / unk_54 / pMaskImage
        *(void **)(self + 0x054) = crt_malloc(4);
        *(void **)(self + 0x080) = crt_malloc(4);
        st.ret(((*(uint32_t **)(self + 0x04c)) != 0) &&
               ((*(uint32_t **)(self + 0x054)) != 0) &&
               ((*(uint32_t **)(self + 0x080)) != 0));
        // pTextEdit -> CSingleLineTextEdit_Dtor 0x00405330 then free
        uint8_t *te = (uint8_t *)crt_malloc(0x40);
        st.ret(te != 0);
        *(uint32_t *)(te + 0x18) = (arm == 2) ? (uint32_t)(uintptr_t)crt_malloc(4) : 0;
        *(uint32_t *)(te + 0x34) = 0;          // read only under the pinned guard
        *(uint32_t *)(te + 0x38) = 0;
        *(uint32_t *)(self + 0x104) = (uint32_t)(uintptr_t)te;
        // pDirtyRectTracker -> CDirtyRectTracker_Destruct 0x004fec50 then free
        uint8_t *tr = (uint8_t *)crt_malloc(0x10);
        st.ret(tr != 0);
        uint32_t *pa = (uint32_t *)crt_malloc(0x10), *pb = (uint32_t *)crt_malloc(0x10);
        uint32_t *pc = (uint32_t *)crt_malloc(0x10);
        st.ret(pa != 0 && pb != 0 && pc != 0);
        for (int i = 0; i < 4; i++) { pa[i] = 0; pc[i] = 0; pb[i] = 0; }
        if (arm == 2) {
            pc[0] = (uint32_t)(uintptr_t)crt_malloc(0x10);   // [+8] page arrays
            pc[1] = (uint32_t)(uintptr_t)crt_malloc(0x10);
            pb[2] = (uint32_t)(uintptr_t)crt_malloc(0x10);   // [+0xc] page arrays
        }
        *(uint32_t *)(tr + 0x04) = (uint32_t)(uintptr_t)pa;
        *(uint32_t *)(tr + 0x08) = (uint32_t)(uintptr_t)pc;
        *(uint32_t *)(tr + 0x0c) = (uint32_t)(uintptr_t)pb;
        *(uint32_t *)(self + 0x114) = (uint32_t)(uintptr_t)tr;
        *(volatile uint8_t *)0x005b7bd4 = (uint8_t)st.range(0, 4);  // g_nDrawPage
        // mock surface for +0x118 block + the two COM_Release legs
        uint8_t *surf = (uint8_t *)st.buf(1, 0x28);   // [0] vtbl, [1] relN
        void **vtbl = (void **)st.buf(2, 0x24);
        vtbl[2] = (void *)&StubRel_Fcb;               // CALL [*[p]+8](p)
        *(uint32_t *)(surf + 0x00) = (uint32_t)(uintptr_t)vtbl;
        relN = (uint32_t *)(surf + 0x04);
        *(uint32_t *)(self + 0x118) = (uint32_t)(uintptr_t)surf;
        *(uint32_t *)(self + 0x528) = (uint32_t)(uintptr_t)surf;
        *(uint32_t *)(self + 0x52c) = (uint32_t)(uintptr_t)surf;
        // cursor pair stores when (gamede == 2 || 8) && [0x00574be0] != 0
        int gm = (int)st.range(0, 2);                 // 0=off, 1=mode2, 2=mode8
        *(volatile uint8_t *)0x005ba2dc = (uint8_t)(gm == 0 ? 4 : (gm == 1 ? 2 : 8));
        if (gm != 0) {
            uint8_t *cm = (uint8_t *)st.buf(3, 0xa0);
            st.fill(cm, 0xa0);
            *(volatile uint32_t *)0x00574be0 = (uint32_t)(uintptr_t)cm;
        } else
            *(volatile uint32_t *)0x00574be0 = 0;
    }
    st.call<FileDlgDestruct_t>(self);
    st.ret(relN ? *relN : 0u);          // 3 = all release legs ran on this side
}

// 0x00506130 (thiscall, plain RET; pack asm 0x00506130-0x0050624e):
// rect_84(+0x84..+0x90) = (int)iris(+0x60/+0x68/+0x70/+0x78 via __ftol CALL
// 0x005283d0) clamped into sprite_118.rcDest(+0x11c..+0x128); openTransitionStep
// (+0x00) ++ and JL 1 test at 0x005061b2 picks the branch; BOTH branches Blt
// through [g_pBackBuffer_5fe230 vtable +0x14] with (rect_84, surface +0x118,
// rcSrc +0x12c, 0x1000000, 0). Step >= 0: rect := rcDest (0x005061c9-4fd4),
// state +0x40 = 3, redrawCount +0x4 = 0, AL = 1. Step <= -1: iris +/- dx/dy
// (FSTP dwords: 0x00506224-48), AL = 0. Fractional iris/dx values exercise the
// __ftol truncation and the single x87 rounding of each add/sub.
struct MockBltTarget {
    void **vtbl;
    uint32_t calls;
    int32_t dst[4];
    void *srcSurf;
    int32_t src[4];
    uint32_t flags;
    void *fx;
};
static int32_t __attribute__((stdcall)) Mock_FdlgBlt(void *surf, int32_t *dst, void *srcSurf,
                                                     int32_t *src, uint32_t flags, void *fx)
{
    MockBltTarget *m = (MockBltTarget *)surf;
    m->calls++;
    for (int i = 0; i < 4; ++i) { m->dst[i] = dst[i]; m->src[i] = src[i]; }
    m->srcSurf = srcSurf; m->flags = flags; m->fx = fx;
    return 0;
}
typedef uint8_t (__attribute__((thiscall)) *StepOpen_t)(void *);
RE_SELFTEST(0x00506130, "CFileDialogScreen_StepOpenTransition", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);
    *(int32_t *)(self + 0x00) = (int32_t)st.range(0, 4) - 2;   // -2..1: both branches
    *(float *)(self + 0x5c) = (float)st.range(1, 20) + 0.25f;  // iris_dxLeft
    *(float *)(self + 0x60) = (float)((int32_t)st.range(0, 400) - 100);  // iris_left
    *(float *)(self + 0x64) = (float)st.range(1, 20) + 0.25f;  // iris_dxRight
    *(float *)(self + 0x68) = (float)((int32_t)st.range(0, 400) - 100);  // iris_right
    *(float *)(self + 0x6c) = (float)st.range(1, 20) + 0.25f;  // iris_dyTop
    *(float *)(self + 0x70) = (float)((int32_t)st.range(0, 300) - 50);   // iris_top
    *(float *)(self + 0x74) = (float)st.range(1, 20) + 0.25f;  // iris_dyBottom
    *(float *)(self + 0x78) = (float)((int32_t)st.range(0, 300) - 50);   // iris_bottom
    *(uint32_t *)(self + 0x118) = (uint32_t)(uintptr_t)st.buf(4, 8);  // surface, only passed
    int32_t dl = (int32_t)st.range(0, 50), dt = (int32_t)st.range(0, 50);
    *(int32_t *)(self + 0x11c) = dl;                            // rcDest.left
    *(int32_t *)(self + 0x120) = dt;                            // rcDest.top
    *(int32_t *)(self + 0x124) = dl + (int32_t)st.range(50, 400);  // .right
    *(int32_t *)(self + 0x128) = dt + (int32_t)st.range(50, 400);  // .bottom
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(self + 0x12c + i * 4) = (int32_t)st.range(0, 64);  // rcSrc

    MockBltTarget *bb = (MockBltTarget *)st.buf(1, sizeof(MockBltTarget));
    st.fill((uint8_t *)bb, sizeof(MockBltTarget));
    void **vtbl = (void **)st.buf(2, 8 * sizeof(void *));
    for (int i = 0; i < 8; ++i) vtbl[i] = 0;
    vtbl[5] = (void *)&Mock_FdlgBlt;            // vtable +0x14 = Blt
    bb->vtbl = vtbl;
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)bb;
    st.ret(st.call<StepOpen_t>(self));
}

// ---------------------------------------------------------------------------
// M136l chunk 3 (session 437): 0x00506250 / 0x00506420 / 0x00507080 /
// 0x00507490 / 0x00507660. Target asm from the pack; callee heads 0x00503550,
// 0x004e7030, 0x00507c60, 0x004fee80, 0x004fed10, 0x004e1760, 0x004e1730 were
// re-read in Ghidra THIS session. Fixture facts:
//  - 0x00503550 BlitTransparentTo: `if (*sprite != 0)` FIRST -> a zero surface
//    dword (+0 of the 0x3c sprite block) makes every hover/list blit a no-op,
//    the target argument is never touched. DD path = target vtable +0x1c:
//    (target, sprite[+4], sprite[+8], *sprite, sprite+0x14, 0x11).
//  - 0x004e7030 SetCursorStyle: `if (gallery != 0)`; writes
//    g_bCursorStyleTouched_5bb404 = 1; g_pSoftwareCursorManager == 0 -> index
//    walk: entry = style*0x60 + [g+0x18], needs [entry+4] != 0, then g[+2]=style,
//    [g+0x1c]=entry, [g+0xc]/[g+0x10] = [g+4]/[g+8] + 2*style.
//  - 0x004e1760 FM_GetLeftPress = g_SnapPressMods_5ee710 & 1 (writes
//    *0x005b9cdc = g_SnapPressMods_5ee710 & 0xe0; the three stack args are 0);
//    0x004e1730 FM_IsLeftDown = g_MouseLive & 0x10. Bit0 of [0x005ee710]
//    pinned 0 ->
//    no press anywhere and CRT_clock (0x0052a020 at 0x00506575/0x005065cd)
//    is never reached ([self+0x58] pinned 0 as well).
//  - 0x004fee80 RestoreDirtyRects(tracker,surf,page): count at [[T+4]+page*4]
//    (page is a SIGNED byte -> pin 0..3); loops i=count-1..0 over
//    [[T+0xc]+page*4]+i*0x10 (dst) / [[T+8]+page*4]+i*0x10 (src), Blt via
//    backbuffer vtable +0x14 when g_bSoftwareBlit == 0 (flags 0x1008000,
//    fx NULL, surf = arg2), then ALWAYS writes count = 0.
//  - 0x004fed10 AddDirtyRect(tracker, rect1, page, rect2): FATAL
//    (Explore_FatalErrorExit) if (int)(uint)g_nDrawPage_5b7bd4 <= page -> pin
//    drawPage = 4, page 0..3; rect1 -> [[T+0xc]+page*4]+count*0x10,
//    rect2 (copy of rect1 when NULL) -> [[T+8]+page*4]+count*0x10; FATAL if
//    count == [T+0]-1 -> capacity 16, counts 0..3; then count++.

struct MockSurfC3 {
    void **vtbl;
    uint32_t bltN, bltfN, relN;
    RECT d, s;
    void *src;
    uint32_t flags;
    uint32_t x, y;
    uint32_t fx0, fx1;
};
static int32_t __attribute__((stdcall)) StubBlt_C3(
        void *self, RECT *dst, void *src, RECT *srcrc, uint32_t f, void *fx)
{
    MockSurfC3 *m = (MockSurfC3 *)self;
    m->bltN++; if (dst) m->d = *dst; m->src = src;
    if (srcrc) m->s = *srcrc; m->flags = f;
    m->fx0 = fx ? *(uint32_t *)fx : 0;
    m->fx1 = fx ? *(uint32_t *)((uint8_t *)fx + 4) : 0;
    return 0;
}
static int32_t __attribute__((stdcall)) StubBltFast_C3(
        void *self, uint32_t x, uint32_t y, void *src, RECT *srcrc, uint32_t f)
{
    MockSurfC3 *m = (MockSurfC3 *)self;
    m->bltfN++; m->x = x; m->y = y; m->src = src;
    if (srcrc) m->s = *srcrc; m->flags = f;
    return 0;
}
// 0x00506378 CALL [ECX+8] with PUSH EAX: slot 2 = stdcall(this=obj), pops 1.
static int32_t __attribute__((stdcall)) StubRelease_C3(void *obj)
{
    ((MockSurfC3 *)obj)->relN++;
    return 1;
}
// Mock CDirtyRectTracker for 0x004fee80/0x004fed10 (Ghidra heads above):
// +0 capacity, +4 -> per-page counts, +8 -> per-page rect-array A, +0xc -> array B.
// +4/+8/+0xc are POINTERS to the arrays (004fee8c MOV EAX,[EBX+4]; 004fee8f
// MOV EAX,[EAX+EDI]; 004fed3b/48 the same for +4/+0xc), set by tracker_link_c3.
// Rects are 0x10 bytes (004fee9e SHL ESI,4); counts 0..4 + one AddDirtyRect -> 5 per page.
struct TrackerC3 {
    uint8_t  hdr[0x10];
    uint32_t counts[4];
    uint8_t *pa[4];
    uint8_t *pb[4];
    uint32_t rectsA[4][5][4];
    uint32_t rectsB[4][5][4];
};
static void tracker_link_c3(TrackerC3 *t)
{
    *(uint32_t *)(t->hdr + 0x4) = (uint32_t)(uintptr_t)t->counts;
    *(uint32_t *)(t->hdr + 0x8) = (uint32_t)(uintptr_t)t->pa;
    *(uint32_t *)(t->hdr + 0xc) = (uint32_t)(uintptr_t)t->pb;
}

// M145-15 arm (review row TRUE: g_bSoftwareBlit_5b7fe4 was pinned 0, so both
// software fill legs were blind). asm.py dump of 0x00506250 THIS session:
// leg1 00506263-005062c0: (byte [0x005b7bd4]==2 ? [[0x005b78dc]+0x24] :
// [[0x005b78dc]+0x20]) = RECTS base, bail if 0; EDI = base + (CL+1)<<4 with
// CL = byte [0x005bc4d4]; colour = bpp word [0x005bb3fc]==0x10 -> CALL
// 0x00500d80 (ConvertColor1555ToNative16Bit, ECX=0) & 0xffff : 1; PUSH colour
// / PUSH 0; MOV ECX,[0x005fe230]; MOV EDX,EDI; CALL 0x00502580; [ESI+4]=0.
// leg2 00506309-0x00506336: same colour compute, EDX = self+0xb4, ECX =
// backbuffer; [ESI+4]=0. SoftwareFillSurfaceRect 0x00502580 (Ghidra THIS
// session): GetDesc +0x58 (desc +0x08 H, +0x0c W, +0x10 pitch, +0x54 bpp),
// bpp must be 16 or 8, Lock +0x64 result goes to DAT_005b3a50 and a NON-zero
// value would run Explore_FatalErrorExit (0x0050261f-26 - never armed, the
// Q116 modal-box class), the scanline fill writes the colour into
// lpSurface(desc+0x24) row by row (pitch stride), Unlock +0x80, returns 1.
// The fixture shape (st_fs_getdesc/lock/unlock, 64x64 bpp-16 pitch-128 pix,
// fill rects pinned 0..40) is the proven one from st_menu.cpp:1177-1206
// (read THIS session), already used successfully for this same callee in
// the 0x004eb9a0 test. With the flag set, the fill BODY runs and writes the
// shared pix st.buf identically on both engines - the proof the legs took.
static uint8_t *st6250_pix;
static uint32_t __attribute__((stdcall)) st6250_getdesc(void *, void *desc)
{
    uint8_t *d = (uint8_t *)desc;
    *(uint32_t *)(d + 0x08) = 64;  *(uint32_t *)(d + 0x0c) = 64;
    *(uint32_t *)(d + 0x10) = 128; *(uint32_t *)(d + 0x54) = 16;
    return 0;
}
static uint32_t __attribute__((stdcall)) st6250_lock(void *, uint32_t, void *desc,
        uint32_t, uint32_t)
{
    *(uint8_t **)((uint8_t *)desc + 0x24) = st6250_pix;   // lpSurface
    return 0;
}
static uint32_t __attribute__((stdcall)) st6250_unlock(void *, uint32_t) { return 0; }
typedef void (__attribute__((thiscall)) *RenderBgList_t)(void *);
RE_SELFTEST(0x00506250, "CFileDialogScreen_RenderBackgroundAndList", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);
    bool sw = (st.index % 4 == 0);                        // M145-15 SW legs
    *(volatile uint8_t *)0x005b7fe4 = sw ? 1 : 0;         // 0 = vtable (DD) path
    *(volatile uint8_t *)0x005b7bd4 = (uint8_t)st.range(0, 3);  // g_nDrawPage
    *(volatile uint8_t *)0x005bc4d4 = (uint8_t)st.range(0, 3);  // g_nBlitPage
    TrackerC3 *t = (TrackerC3 *)st.buf(1, sizeof(TrackerC3));
    st.fill((uint8_t *)t, 0x10);                          // +0 capacity only
    for (int p = 0; p < 4; ++p) {
        t->counts[p] = (uint32_t)st.range(0, 4);
        t->pa[p] = (uint8_t *)&t->rectsA[p][0][0];
        t->pb[p] = (uint8_t *)&t->rectsB[p][0][0];
    }
    tracker_link_c3(t);
    st.fill((uint8_t *)t->rectsA, sizeof(t->rectsA));
    st.fill((uint8_t *)t->rectsB, sizeof(t->rectsB));
    *(uint32_t *)(self + 0x114) = (uint32_t)(uintptr_t)t;
    *(uint32_t *)(self + 0x118) = 0;                      // sprite surface 0
    *(uint32_t *)(self + 0xf4)  = 0;                      // file list NULL
    if (st.range(0, 1)) {                                 // +0x10/+0x52c pair
        *(uint32_t *)(self + 0x10) = (uint32_t)st.range(1, 3);
        MockSurfC3 *sc = (MockSurfC3 *)st.buf(2, sizeof(MockSurfC3));
        st.fill((uint8_t *)sc, sizeof(MockSurfC3));
        void **vt = (void **)st.buf(3, 8 * sizeof(void *));
        for (int i = 0; i < 8; ++i) vt[i] = 0;
        vt[2] = (void *)&StubRelease_C3;                  // COM slot +0x8
        sc->vtbl = vt;
        *(uint32_t *)(self + 0x52c) = (uint32_t)(uintptr_t)sc;
    } else {
        *(uint32_t *)(self + 0x10) = 0;
        *(uint32_t *)(self + 0x52c) = 0;
    }
    MockSurfC3 *bb = (MockSurfC3 *)st.buf(4, sizeof(MockSurfC3));
    st.fill((uint8_t *)bb, sizeof(MockSurfC3));
    void **vtbl = (void **)st.buf(5, 0x21 * sizeof(void *));
    for (int i = 0; i < 0x21; ++i) vtbl[i] = 0;
    vtbl[5] = (void *)&StubBlt_C3;                        // +0x14 (restore)
    vtbl[7] = (void *)&StubBltFast_C3;                    // +0x1c (BltFast)
    vtbl[22] = (void *)&st6250_getdesc;                   // +0x58 (SW fill)
    vtbl[25] = (void *)&st6250_lock;                      // +0x64
    vtbl[32] = (void *)&st6250_unlock;                    // +0x80
    bb->vtbl = vtbl;
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)bb;
    if (sw) {
        // gallery: RECTS base arrays at +0x20 (leg when drawPage != 2) and
        // +0x24 (== 2); index (blitPage+1)*0x10, blitPage 0..3 -> 5 entries.
        uint8_t *g = (uint8_t *)st.buf(6, 0x148);         // hdr | rectA@0x28 | rectB@0x88
        *(uint32_t *)(g + 0x20) = (uint32_t)(uintptr_t)(g + 0x28);
        *(uint32_t *)(g + 0x24) = (uint32_t)(uintptr_t)(g + 0x88);
        for (int r = 0; r < 5; ++r) {
            int32_t l = (int32_t)st.range(0, 20), t = (int32_t)st.range(0, 20);
            int32_t *ra = (int32_t *)(g + 0x28 + r * 0x10);
            int32_t *rb = (int32_t *)(g + 0x88 + r * 0x10);
            ra[0] = rb[0] = l;
            ra[1] = rb[1] = t;
            ra[2] = rb[2] = l + (int32_t)st.range(1, 20);
            ra[3] = rb[3] = t + (int32_t)st.range(1, 20);
        }
        *(volatile uint32_t *)0x005b78dc = (uint32_t)(uintptr_t)g;
        uint8_t *pix = (uint8_t *)st.buf(7, 0x4000);      // 64x64 bpp-16 pitch-128
        st.fill(pix, 0x4000);
        st6250_pix = pix;
        *(volatile uint16_t *)0x005bb3fc = (uint16_t)(st.range(0, 1) ? 0x10 : 0x20);
        int32_t l2 = (int32_t)st.range(0, 20), t2 = (int32_t)st.range(0, 20);
        *(int32_t *)(self + 0xb4) = l2;                   // leg2 RECT (0..40 range)
        *(int32_t *)(self + 0xb8) = t2;
        *(int32_t *)(self + 0xbc) = l2 + (int32_t)st.range(1, 20);
        *(int32_t *)(self + 0xc0) = t2 + (int32_t)st.range(1, 20);
    }
    st.call<RenderBgList_t>(self);
}

// 0x00506420 (thiscall ECX=self, RET 0x8; pack asm 0x00506420-0x00506926):
// head stores: +0x4d8=0, +0x4dc/+0x4e0=&+0x460, +0x28=-1, +0x43=0,
// g_bCursorStyleTouched_5bb404=0; press/down from the FM globals (Ghidra).
// Pin bit0 [0x005ee710]=0 AND [self+0x58]=0 -> CRT_clock (0x0052a020) never
// runs; [0x005ee1ad]=0 -> SyncSelectionWithEditBox/OnConfirm (0x005064a8/af,
// 0x00507d40 untested) skipped. Hit code [self+0x7c]: NEVER 5 (0x00507880 has
// no test yet); 0..4/6..0x0c/0xff all safe with +0x104 -> mock edit (the
// UN-guarded byte read at +0x20, 0x0050674b), surfaces +0x190/+0x1cc/
// +0x244/+0x280 = 0 (Ghidra 0x00503550 guard -> hover blit no-ops),
// +0x4e4=0, +0x4e8=0, +0x42 != 0x0b (g_pObj_5b7cec write gate at 0x005067ec).
// g_bSoftwareBlit=1: head reads fake gallery +0x20/+0x24 (pinned 0 -> skip)
// and 0x005068b0 JNZ skips AddDirtyRect; SetCursorStyle(fake, 0/1) records.
// +0x528 random: when != 0 -> 0x00507080 (walk +0x108==0 -> RET) then tail.
static const uint8_t kHitCodes_C3[] = {0,1,2,3,4,6,7,8,9,0x0a,0x0b,0x0c,0xff};
typedef void (__attribute__((thiscall)) *MainDialogInput_t)(void *, int32_t *, int32_t *);
RE_SELFTEST(0x00506420, "CFileDialogScreen_ProcessMainDialogInput", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);
    *(volatile uint8_t *)0x005b7fe4 = 1;                  // skip AddDirtyRect
    *(volatile uint8_t *)0x005b7bd4 = (uint8_t)st.range(0, 3);
    *(volatile uint8_t *)0x005bc4d4 = (uint8_t)st.range(0, 3);
    *(volatile uint32_t *)0x005ee710 = st.rand() & ~1u;   // press = 0
    *(volatile uint32_t *)0x005ee770 = st.rand();         // down random: safe
    *(uint8_t *)(self + 0x58) = 0;                        // mouseHeld
    *(volatile uint8_t *)0x005ee1ad = 0;                  // Sync gate OFF
    *(volatile uint8_t *)0x005ee5cd = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee4c5 = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee5db = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee4d3 = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee1bb = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee0c6 = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee0c1 = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee0c8 = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee0c2 = (uint8_t)st.range(0, 1);
    *(uint8_t *)(self + 0x7c) = kHitCodes_C3[st.range(0, 12)];
    *(uint8_t *)(self + 0x42) = (uint8_t)st.range(0, 10); // kind != 0x0b
    uint8_t *edit = (uint8_t *)st.buf(1, 0x28);
    st.fill(edit, 0x28);
    *(uint32_t *)(self + 0x104) = (uint32_t)(uintptr_t)edit;
    *(uint32_t *)(self + 0x108) = 0;                      // pDriveList NULL
    for (int off = 0x190; off <= 0x280; off += 0x3c)
        *(uint32_t *)(self + off) = 0;   // 0x190/1cc/208/244/280 surfaces
    *(uint32_t *)(self + 0x4e4) = 0;
    *(uint32_t *)(self + 0x4e8) = 0;
    *(volatile uint32_t *)0x005fe230 = 0;                 // never deref'd
    uint8_t *g = (uint8_t *)st.buf(2, 0x28);
    st.fill(g, 0x28);
    *(uint32_t *)(g + 0x20) = 0; *(uint32_t *)(g + 0x24) = 0;
    *(uint16_t *)(g + 0x00) = 8;
    uint8_t *ent = (uint8_t *)st.buf(3, 8 * 0x60);
    st.fill(ent, 8 * 0x60);
    for (int i = 0; i < 8; ++i) *(uint32_t *)(ent + i * 0x60 + 4) = 0x1234000u + (uint32_t)i;
    *(uint32_t *)(g + 0x18) = (uint32_t)(uintptr_t)ent;
    *(volatile uint32_t *)0x005b78dc = (uint32_t)(uintptr_t)g;
    *(volatile uint32_t *)0x00574be0 = 0;                 // index-walk branch
    *(volatile uint32_t *)0x005b7874 = st.range(0, 400);
    *(volatile uint32_t *)0x005b7878 = st.range(0, 400);
    int32_t *tt = (int32_t *)st.buf(4, 4);
    int32_t *sid = (int32_t *)st.buf(5, 4);
    *tt = (int32_t)st.rand(); *sid = (int32_t)st.rand();
    st.call<MainDialogInput_t>(self, tt, sid);
}

// 0x00507080 (thiscall, plain RET; asm.py dump of 0x00507080-0x0050731a THIS
// session): FM_GetLeftPress(0x004e1760, PUSH 0,0,0 / ECX=0x005b9cdc) at
// 0x0050708b-98; press != 0 branch 0x005070a0-0x00507178 = SoundPlayChannel
// (0x005220f0, ECX=[0x005b78c8], gamede byte 0x005ba2dc==5 ? 0 : 0x9c),
// COM_Release of [self+0x528] (CALL [ECX+8] with PUSH EAX, store 0), then
// MOVSX [**[self+0x110]+8] -> CALL 0x0052a2e0 (CRT toupper) -> -0x40 -> CALL
// 0x00528b90 (_getdcwd(drive, self+0x48, 0x104)) -> '\\' test at 0x0050711b
// (self+0x48 buffer, append 0x54527c) -> CALL 0x005077d0 (refresh dir list =
// file-system/runtime) + 0x00507c60, tail stores +0x4=0/+0x10=[0x005b7bd4].
// press == 0: rect test [0x005b7874]/[0x005b7878] vs +0xb4..+0xc0 ->
// SetCursorStyle(gallery,1) + row scan 0x005071f6..0x00507217 (node +4 walk,
// rowH [self+0xc]); found == hovered -> RET; found != hovered -> the redraw
// walk calls CFontManager_SelectAndLoadFont 0x004ff140 + DrawTextLine
// 0x004ffc10 with ECX = [0x005b7e50] - the Q59 font-fixture ceiling (also
// documented on the 0x00507490 test): the redraw/pHoveredDrive-store family
// stays runtime-only, so pHoveredDrive is kept EQUAL-only here.
// M145-15 (row TRUE: press was forced 0 AND pDriveList NULL):
//  mode 1 (st.index%3==1): 3-node st.buf chain with the cursor on node 1 and
//    hovered = node 1 -> the WALK runs (2 iterations), found == hovered
//    -> no redraw. A wrong step/stride in the rebuild walks into st.buf
//    garbage or faults one-sided (harness "faults differ" FAIL).
//  mode 2 (==2): press SET, pHoveredDrive (+0x110) -> node with +8 = "C" ->
//    sound mgr mock (table slot -1 bail, as in the 0x004fd1b0 test above),
//    +0x528 mock surface (relN in compared memory), getdcwd into self+0x48.
//    The branch then faults INSIDE the 1998 bytes of 0x005077d0 (file-list
//    refresh needs the dialog's live state) - IDENTICALLY on both engines
//    (same bytes, same inputs), paired, <= 1/3 of cases. relN pins that the
//    release leg ran on each side before the fault.
//  mode 0: the old shape (press 0, list NULL).
typedef void (__attribute__((thiscall)) *DriveDropInput_t)(void *);
RE_SELFTEST(0x00507080, "CFileDialogScreen_ProcessDriveDropdownInput", 300)
{
    st.ignore(0x0056f920, 0x400);     // SmartHeap churn (Q52 window): the mode-2
                                      // _getdcwd 0x00528b90 leg allocates a
                                      // differently-sized CRT block on each side;
                                      // in-chunk runs then differ 1 byte at
                                      // 0x0056f974 BEFORE the paired fault
                                      // (sessions: targeted run PASSES, chunked
                                      // run fails on varying case numbers).
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);
    int mode = (int)(st.index % 3);
    *(volatile uint32_t *)0x005ee710 = (mode == 2) ? (st.rand() | 1u)
                                                   : (st.rand() & ~1u);
    uint8_t *g = (uint8_t *)st.buf(1, 0x28);
    st.fill(g, 0x28);
    *(uint16_t *)(g + 0x00) = 8;
    uint8_t *ent = (uint8_t *)st.buf(2, 8 * 0x60);
    st.fill(ent, 8 * 0x60);
    for (int i = 0; i < 8; ++i) *(uint32_t *)(ent + i * 0x60 + 4) = 0x1234000u + (uint32_t)i;
    *(uint32_t *)(g + 0x18) = (uint32_t)(uintptr_t)ent;
    *(volatile uint32_t *)0x005b78dc = (uint32_t)(uintptr_t)g;
    *(volatile uint32_t *)0x00574be0 = 0;                  // SetCursorStyle index walk
    uint32_t *relN = 0;
    if (mode == 1) {
        uint8_t *nd = (uint8_t *)st.buf(3, 0x30);          // n0 -> n1 -> n2
        *(uint32_t *)(nd + 0x04) = (uint32_t)(uintptr_t)(nd + 0x10);
        *(uint32_t *)(nd + 0x14) = (uint32_t)(uintptr_t)(nd + 0x20);
        *(uint32_t *)(nd + 0x24) = 0;
        *(uint32_t *)(self + 0x108) = (uint32_t)(uintptr_t)nd;
        *(uint32_t *)(self + 0x110) = (uint32_t)(uintptr_t)(nd + 0x10);  // hovered = n1
        *(int32_t *)(self + 0x00c) = 40;                   // rowH
        *(int32_t *)(self + 0x0b4) = 0;   *(int32_t *)(self + 0x0bc) = 100;
        *(int32_t *)(self + 0x0b8) = 100;  *(int32_t *)(self + 0x0c0) = 300;
        *(volatile uint32_t *)0x005b7874 = 50;             // x inside
        *(volatile uint32_t *)0x005b7878 = 160;            // y in n1's band [150,190)
    } else if (mode == 2) {
        uint8_t *nd = (uint8_t *)st.buf(3, 0x60);          // node at +0, its
                                                          // surface vtable at +0x40
        *(uint32_t *)(nd + 0x04) = 0;
        char *s = (char *)st.buf(4, 0x120);                // [0..7]="C", [+0x10..+0x114]=pathBuf
        s[0] = 'C'; s[1] = 0;                              // toupper('C')-0x40 = 3
        *(uint32_t *)(nd + 0x08) = (uint32_t)(uintptr_t)s;
        *(uint32_t *)(nd + 0x0c) = 0;
        *(uint32_t *)(self + 0x48) = (uint32_t)(uintptr_t)(s + 0x10); // Q125: valid _getdcwd buffer
        *(uint32_t *)(self + 0xf4) = 4u;                   // Q125: deterministic paired fault at 0x005077de
        *(uint32_t *)(self + 0x108) = 0;
        *(uint32_t *)(self + 0x110) = (uint32_t)(uintptr_t)nd;
        uint8_t *mgr = (uint8_t *)st.buf(5, 0x3a0);        // SoundPlayChannel mgr
        uint8_t *tab = (uint8_t *)st.buf(6, 0x9c * 0x1c + 0x1c);
        *(uint16_t *)(tab + 0x00) = 0xFFFF;                // slot id 0
        *(uint16_t *)(tab + 0x9c * 0x1c) = 0xFFFF;         // slot id 0x9c
        *(uint32_t *)(mgr + 0x394) = (uint32_t)(uintptr_t)tab;
        *(volatile uint32_t *)0x005b78c8 = (uint32_t)(uintptr_t)mgr;
        *(volatile uint8_t *)0x005ba2dc = (uint8_t)st.range(0, 1)
                                         ? 5 : (uint8_t)st.range(0, 255);
        uint8_t *surf = (uint8_t *)st.buf(7, 0x28);        // +0x528 COM mock
        void **vtbl = (void **)(nd + 0x40);
        vtbl[0] = 0; vtbl[1] = 0;
        vtbl[2] = (void *)&StubRel_Fcb;                    // CALL [ECX+8], PUSH EAX
        *(uint32_t *)(surf + 0x00) = (uint32_t)(uintptr_t)vtbl;
        relN = (uint32_t *)(surf + 0x04);
        *(uint32_t *)(self + 0x528) = (uint32_t)(uintptr_t)surf;
        *(volatile uint32_t *)0x005b7874 = st.range(0, 400);
        *(volatile uint32_t *)0x005b7878 = st.range(0, 400);
    } else {
        *(uint32_t *)(self + 0x108) = 0;                   // pDriveList NULL
        *(volatile uint32_t *)0x005b7874 = st.range(0, 400);
        *(volatile uint32_t *)0x005b7878 = st.range(0, 400);
    }
    st.call<DriveDropInput_t>(self);
    st.ret(relN ? *relN : 0u);
}

// M145-21 recording stubs for the dialogs font legs - mirror of
// st_menu_widgets.cpp mwf_* (proven by st_font.cpp RecSfc_GetDesc/RecSfc_BltFast
// and the smp_pin_font chain, M145-19 fixlog rows): the bpp-0 GetDesc keeps
// Surface_SoftwareBlit 0x00502220 inside its pixel-format bail (through the
// empty NullSub_0x00403f60, st_font.cpp:1298-1302), and the BltFast/putc logs
// give the harness a call-argument oracle for DrawTextLine 0x004ffc10 and
// CSingleLineTextEdit_SetText 0x004058a0.
static uint32_t g_dlg_log[120];                   // 480 B payload + st.ret(n) <= RET_MAX
static int g_dlg_n;
static void dlg_log(uint32_t v) { if (g_dlg_n < 120) g_dlg_log[g_dlg_n++] = v; }
static int32_t __attribute__((stdcall)) dlg_getdesc(void *self, void *desc)
{
    dlg_log(0x005580u); dlg_log((uint32_t)(uintptr_t)self);
    *(uint32_t *)((uint8_t *)desc + 0x08) = 480;   // height (0x004ffe76 bounds)
    *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;   // width
    *(uint32_t *)((uint8_t *)desc + 0x54) = 0;     // bpp 0 -> 0x00502220 bail
    return 0;
}
static int32_t __attribute__((stdcall)) dlg_bltfast(void *self, int32_t x, int32_t y,
                                                    void *srcSfc, const int32_t *rc,
                                                    uint32_t flags)
{
    dlg_log(0x00511Cu); dlg_log((uint32_t)(uintptr_t)self); dlg_log((uint32_t)x);
    dlg_log((uint32_t)y); dlg_log((uint32_t)(uintptr_t)srcSfc);
    if (rc) { dlg_log(rc[0]); dlg_log(rc[1]); dlg_log(rc[2]); dlg_log(rc[3]); }
    dlg_log(flags); return 0;
}
static int32_t __attribute__((thiscall)) dlg_putc_stub(void *edit, int c)
{
    (void)edit; dlg_log((uint32_t)(uint8_t)c); return 0;
}

// 0x00507490 (thiscall ECX=self + 1 pushed arg (target surface), RET 0x4;
// pack asm 0x00507490-0x00507654): [self+0xf4] == 0 -> +0x45 = +0x46 = 0 and
// RET 0x4 (0x005074a7-0x005074b6). M145-21: the old test pinned the list NULL
// every case (row TRUE); the core body 0x005074b9-0x00507654 now runs on the
// 0x004eef20 st_font fixture (records 7/8/13/14 flag +0x0c = 1 -> fast path
// writes mgr+0x00=id, mgr+0x08=&rec+0xc; g_GameMode 0x005ba2dc=5 closes the
// remap): the scroll flags, the skip-walk over node+0x30c (SELF-LINKED node so
// any scroll stays in-bounds), the per-line SelectAndLoadFont(14/8 selected vs
// 13/7) ladder across the g_nScreenWidth_5b75e0 0x280 gate, GetStringWidth
// 0x00500550 + the clipW calc (metrics rec+0x228/+0x229, y-advance signed-char
// rowH at [mgr+8]+0x21d), and both DrawTextLine 0x004ffc10 legs (flags 8 and
// 0x80) recorded through the mock vtable. node+0x104 desc / +0x204 name are
// embedded char arrays (0x00507c60 pattern).
typedef void (__attribute__((thiscall)) *RenderListItems_t)(void *, void *);
RE_SELFTEST(0x00507490, "CFileDialogScreen_RenderFileListItems", 200)
{
    st.ignore(0x0056f920u, 0x400);   // heap control block stats (Q52 window; every heap-body test
                                     // carries this - st_cursor.cpp:211, st_component.cpp:1488; the
                                     // 2-byte diff at 0x0056f974 is alloc/free counts, the body's own
                                     // g_dlg_log oracle matched)
    g_dlg_n = 0;
    memset(g_dlg_log, 0, sizeof g_dlg_log);
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);
    uint8_t *mgr = (uint8_t *)st.buf(1, 0x3320);        // g_pFontManager_5b7e50
    memset(mgr, 0, 0x3320);
    uint8_t *metrics = mgr + 0x2400;                    // 96 glyph records
    for (int i = 0; i < 96; ++i) {
        uint32_t *m = (uint32_t *)(metrics + i * 0x1c);
        m[0] = 0;
        m[1] = (uint32_t)st.range(0, 100);              // +0x04 xoff
        m[2] = (uint32_t)st.range(0, 100);              // +0x08 yoff
        m[3] = (uint32_t)st.range(2, 12);               // +0x0c adv
        m[4] = (uint32_t)st.range(4, 14);               // +0x10 h
        m[5] = 0;
        m[6] = (uint32_t)((int32_t)st.range(0, 6) - 2); // +0x18
    }
    void **vtbl = (void **)st.buf(4, 0x90);             // zeroed; +0x80 readable
    vtbl[0x1c / 4] = (void *)&dlg_bltfast;              // DrawTextLine glyphs
    vtbl[0x58 / 4] = (void *)&dlg_getdesc;              // GetSurfaceDesc pair
    uint8_t *target = (uint8_t *)st.buf(3, 8);
    *(void **)target = vtbl;
    static const int kFontIds[4] = { 7, 8, 13, 14 };    // "loaded" records
    for (int f = 0; f < 4; ++f) {
        uint8_t *rec = mgr + kFontIds[f] * 0x220;
        rec[0x0c] = 1;                                  // 0x004ff236 JNZ cached
        *(uint32_t *)(rec + 0x10) = (uint32_t)(uintptr_t)metrics;
        *(uint32_t *)(rec + 0x14) = (uint32_t)(uintptr_t)target; // atlas (src only logged)
        *(int16_t *)(rec + 0x24) = (int16_t)st.range(1, 96);
        rec[0x226] = 32;                                // first char
        rec[0x227] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);
        rec[0x228] = (uint8_t)(int8_t)st.range(2, 8);
        rec[0x229] = (uint8_t)(int8_t)st.range(8, 14);  // y-advance rowH (signed)
        rec[0x22A] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);
    }
    *(volatile uint32_t *)0x005b7e50 = (uint32_t)(uintptr_t)mgr;
    *(volatile uint8_t *)0x005ba2dc = 5;                // no font-id remap
    *(volatile int16_t *)0x005b75e0 = (int16_t)(st.range(0, 1)
        ? (int32_t)st.range(10, 0x27f) : (int32_t)st.range(0x281, 900));
    uint8_t *node = (uint8_t *)st.buf(2, 0x320);        // one file node, self-linked
    *(uint32_t *)(node + 0x30c) = (uint32_t)(uintptr_t)node;
    { int32_t n = (int32_t)st.range(1, 12);
      for (int32_t k = 0; k < n; ++k) node[0x104 + k] = (char)('p' + st.range(0, 3)); }
    if (st.range(0, 1)) {                               // 1/2 non-empty name -> GetStringWidth leg
        int32_t n = (int32_t)st.range(1, 12);
        for (int32_t k = 0; k < n; ++k) node[0x204 + k] = (char)('a' + st.range(0, 3));
    }
    *(uint32_t *)(self + 0xf4) = (uint32_t)(uintptr_t)node;
    int32_t numFiles = (int32_t)st.range(2, 6);
    *(int32_t *)(self + 0x18) = numFiles;               // numFiles
    *(int32_t *)(self + 0x1c) = (int32_t)st.range(1, 3);// visibleLines
    int32_t scroll = (int32_t)st.range(0, 3);           // scrollOffset
    *(int32_t *)(self + 0x20) = scroll;
    *(int32_t *)(self + 0x24) = st.range(0, 1) ? scroll : (int32_t)st.range(0, 9);
    *(int32_t *)(self + 0x28) = st.range(0, 1) ? scroll + (int32_t)st.range(0, 2)
                                               : (int32_t)st.range(0, 9);
    st.call<RenderListItems_t>(self, target);
    st.ret((uint32_t)g_dlg_n);
    st.ret_bytes(g_dlg_log, sizeof g_dlg_log);
}

// 0x00507660 (thiscall ECX=self + 1 pushed arg (target), RET 0x4; pack asm
// 0x00507660-0x005077be): for each arrow flag (+0x45 up / +0x46 down):
// rel = [self+0xd4(+0xe4)] - [self+0x144/0x148], + sprite(+0x4dc/+0x4e0)
// [0x24]/[0x28] into stack RECT at ESP+0xc; with g_bSoftwareBlit_5b7fe4 == 0:
// AddDirtyRect([self+0x114], &[self+0xd4/0xe4], blitPage, &rel) (Ghidra
// 0x004fed10: drawPage=4 > page, capacity 16 > count -> no fatal), then
// target vtable +0x14 Blt(target, &rect, [sprite+0], sprite+0x14,
// 0x1008000 (up, fx NULL) / 0x1008800 with fx stack {0x64, 4} (down)) -
// StubBlt_C3 copies the fx dwords so the fx writes at 0x00507759/61 are
// pinned. M145-21: the row's two claims TRUE - [0x005b7fe4] was pinned 0
// every case and +0x45/+0x46 came only from st.fill. Now an explicit flag
// ladder and an hwArm half setting [0x005b7fe4] = 1: the Surface_SoftwareBlit
// 0x00502220 legs (up flag 1 at 0x005076c2-76d0, down flag 5 at
// 0x0050776b-777f with the early RET) run on the mock target and bail in the
// GetSurfaceDesc pair at bpp 0 through the empty NullSub_0x00403f60 (proven
// st_font.cpp:1298-1302, M145-19 0x004eef20 arm 4) - the g_dlg_n GetDesc
// entries (2 per call) prove the legs RAN; the hw arm logs 0.
typedef void (__attribute__((thiscall)) *ScrollArrows_t)(void *, void *);
RE_SELFTEST(0x00507660, "CFileDialogScreen_RenderScrollArrows", 300)
{
    g_dlg_n = 0;
    memset(g_dlg_log, 0, sizeof g_dlg_log);
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);
    int hwArm = (int)(st.index % 2);            // 0 = HW Blt leg, 1 = 0x00502220 leg
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)(hwArm ? 1 : 0);
    *(volatile uint8_t *)0x005b7bd4 = 4;                  // AddDirtyRect gate
    *(volatile uint8_t *)0x005bc4d4 = (uint8_t)st.range(0, 3);
    TrackerC3 *t = (TrackerC3 *)st.buf(1, sizeof(TrackerC3));
    st.fill((uint8_t *)t, 0x10);
    *(uint32_t *)t->hdr = 16;                             // capacity [T+0]
    for (int p = 0; p < 4; ++p) {
        t->counts[p] = (uint32_t)st.range(0, 4);
        t->pa[p] = (uint8_t *)&t->rectsA[p][0][0];
        t->pb[p] = (uint8_t *)&t->rectsB[p][0][0];
    }
    tracker_link_c3(t);
    st.fill((uint8_t *)t->rectsA, sizeof(t->rectsA));
    st.fill((uint8_t *)t->rectsB, sizeof(t->rectsB));
    *(uint32_t *)(self + 0x114) = (uint32_t)(uintptr_t)t;
    self[0x45] = (uint8_t)st.range(0, 1);                 // canScrollUp explicit
    self[0x46] = (uint8_t)st.range(0, 1);                 // canScrollDown explicit
    uint8_t *up = (uint8_t *)st.buf(2, 0x30); st.fill(up, 0x30);
    uint8_t *dn = (uint8_t *)st.buf(3, 0x30); st.fill(dn, 0x30);
    *(uint32_t *)(self + 0x4dc) = (uint32_t)(uintptr_t)up;
    *(uint32_t *)(self + 0x4e0) = (uint32_t)(uintptr_t)dn;
    MockSurfC3 *bb = (MockSurfC3 *)st.buf(4, sizeof(MockSurfC3));
    st.fill((uint8_t *)bb, sizeof(MockSurfC3));
    void **vtbl = (void **)st.buf(5, 0x90);               // 0x90: slot +0x80 readable
    vtbl[0x14 / 4] = (void *)&StubBlt_C3;                 // +0x14 (HW arm)
    vtbl[0x58 / 4] = (void *)&dlg_getdesc;                // +0x58 (SW arm bpp-0 bail)
    bb->vtbl = vtbl;
    st.call<ScrollArrows_t>(self, bb);
    st.ret((uint32_t)g_dlg_n);                            // GetDesc count: 0 vs >0
}

// ---------------------------------------------------------------------------
// M136l chunk 4 / LAST (session 438): 0x00507880 / 0x00507c60 / 0x00507d40
// tested; 0x005077d0 / 0x00507b60 / 0x00507f40 / 0x00508370 skipped. Target
// asm from the pack (read this session). Callee heads re-read in Ghidra THIS
// session:
//  - 0x004e7030 SetCursorStyle: FIRST inst `if (gallery != 0)` -> gallery 0
//    (g_pCursorGallery_5b78dc) is a pure no-op, returns 0.
//  - 0x004e1760 FM_GetLeftPress(this=p0+0x5b9cdc arg slots 0): writes
//    *[0x5b9cdc] = g_SnapPressMods_5ee710 & 0xe0 (and +4/+8 from
//    g_SnapPressX_5ee712 / g_SnapPressY_5ee714), returns
//    (byte)g_SnapPressMods_5ee710 & 1 -> bit0 of [0x005ee710] pinned 0 kills
//    every press branch (no SoundPlayChannel 0x00507977/0x00507a8b/0x00507b3f).
//  - 0x00405410 CSingleLineTextEdit_Render: font manager comes from the edit
//    object field [edit+4]; body ALWAYS calls CFontManager_SelectAndLoadFont,
//    and CFontManager_DrawTextLine unless [edit+0x1c]==0 (then GetStringWidth
//    x2 + a [0x005b7e50]+8 short read run too) -> needs the open Q59 font
//    fixture -> 0x00507b60 stays SKIP (its focus branch adds CRT_clock at
//    0x00507c33/0x00507c42 = 0x0052a020, wall-clock dependent).
//  - 0x005220f0 SoundPlayChannel (msound.cpp:2419, thiscall RET 4):
//    idx==-1 return; then ONLY ce = &self->channelTable[idx] is deref'd and
//    ce->soundIdx == -1 returns (msound.h: channelTable at mgr+0x394,
//    soundIdx = entry+0 int16) -> mgr = zeroed 0x3a0 buf with +0x394 -> a
//    0x3000-byte 0xFF-filled table makes every channel (0,1,0x9c,0x9d) a
//    safe no-op on both sides.
//  - ExecuteFileLoad 0x00507f40 kind(+0x42)==1 -> switch caseD_1/0x0050833c
//    RET (pack asm 0x00507f58-0x00507f60 + caseD_1 label); ExecuteFileSave
//    0x00508370 kind==1 -> JNZ 0x00508696 RET (pack asm 0x00508380-0x00508395).
//    So OnConfirm's CALL 0x00507f40 (0x00507f27) / CALL 0x00508370
//    (0x00507e73) are no-ops with +0x42 pinned 1.

// 0x00507880 (thiscall ECX=self, RET; pack asm 0x00507880-0x00507b55):
// hover block runs when X < [self+0xd4] (0x00507890 JGE skips to the scroll
// chain). Scroll-up chain: +0x45 != 0 && left < X < right && top < Y <
// bottom (0x00507a02-0x00507a29, all strict) -> +0x4dc = &+0x49c,
// SetCursorStyle(gallery 0 -> no-op), FM 0 then [self+0x43] decides the
// 2nd-FM arm (0x00507a5d) -> sound, redrawCount(+4)=0, scrollOffset(+0x20)--.
// Mirror for +0x46 / +0xe4..0xf0 / +0x4e0 (0x00507a9e-0x00507b51).
// M145-21: the row TRUE - the old test pinned +0xf4 NULL and press bit 0
// every case. Four arms (index%4): 0 = baseline (old coverage, press off);
// 1 = hover calc (list + X < Lu): SelectAndLoadFont(13/7) on flagged recs
// 7/13 (mgr st.buf), the rowH-advance computing +0x28 (rowH = [mgr+8]+0x21d
// = rec+0x229 pinned POSITIVE - a negative rowH under the `iVar2 < Y` guard
// 0x005078d0-005078e6 is the 1998 infinite-loop trap), both +0x28 fixups
// (0x005078f1-00507909) and SetCursorStyle(1) no-op; 2 = hover + click:
// press bit set (0x005ee710 bit 0), +0x28 != -1 (numFiles 5..30), the sound
// at 0x00507968/6c (MOV ECX,[0x005b78c8] / CALL 0x005220f0 - mode 5 ->
// param 0) on the proven 0x00507d40 SoundMgr fixture (zeroed 0x3a0 +
// 0x3000 0xFF channelTable -> every channel soundIdx -1 -> return), the
// +0x30c walk (0x0050798c, self-linked node), CMP node[0] vs -2
// (0x0050799b-9d) with type pinned != -2 so the CSingleLineTextEdit_SetText
// 0x004058a0 leg runs (asm 0x005079d2: ECX = [self+0x104] mock edit, vtable
// slot0 = dlg_putc_stub logging every desc char; PUSH node+0x104), then
// self+4 = 0. The node[0] == -2 leg stays CAPPED: it calls RefreshDirectory-
// FileList 0x005077d0 (SKIP'd: heap-list free + FindFirstFile, see the
// RE_SELFTEST_SKIP note below); 3 = scroll-button press (X/Y forced into the
// up or down arrow span, +0x45/+0x46 forced 1, press bit): the mode ladder
// 5 vs 6..200 gives the sound param 0 vs 0x9c (0x00507a73-8b /
// 0x00507b15-2f), and X > Lu there so no font call sees mode != 5.
typedef void (__attribute__((thiscall)) *FileListScrollInput_t)(void *);
RE_SELFTEST(0x00507880, "CFileDialogScreen_ProcessFileListAndScrollInput", 400)
{
    g_dlg_n = 0;
    memset(g_dlg_log, 0, sizeof g_dlg_log);
    int arm = (int)(st.index % 4);
    int hasList = (arm == 1 || arm == 2);
    int press = (arm == 2 || arm == 3);
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);

    int32_t Lu = (int32_t)st.range(100, 200), Tu = (int32_t)st.range(100, 200);
    int32_t Ld = (int32_t)st.range(400, 500), Td = (int32_t)st.range(100, 200);
    *(int32_t *)(self + 0xd4) = Lu; *(int32_t *)(self + 0xd8) = Tu;
    *(int32_t *)(self + 0xdc) = Lu + (int32_t)st.range(10, 60);
    *(int32_t *)(self + 0xe0) = Tu + (int32_t)st.range(10, 60);
    *(int32_t *)(self + 0xe4) = Ld; *(int32_t *)(self + 0xe8) = Td;
    *(int32_t *)(self + 0xec) = Ld + (int32_t)st.range(10, 60);
    *(int32_t *)(self + 0xf0) = Td + (int32_t)st.range(10, 60);

    // font manager: records 7/13 flagged -> SelectAndLoadFont fast path only
    // writes mgr+0x00 = id and mgr+0x08 = &rec+0xc; hover reads rowH.
    uint8_t *mgr = (uint8_t *)st.buf(1, 0x3320);
    memset(mgr, 0, 0x3320);
    static const int kIds[2] = { 7, 13 };
    for (int f = 0; f < 2; ++f) {
        uint8_t *rec = mgr + kIds[f] * 0x220;
        rec[0x0c] = 1;
        rec[0x229] = (uint8_t)(int8_t)st.range(4, 16);      // POSITIVE rowH
    }
    *(volatile uint32_t *)0x005b7e50 = (uint32_t)(uintptr_t)mgr;
    *(volatile int16_t *)0x005b75e0 = (int16_t)(st.range(0, 1)
        ? (int32_t)st.range(10, 0x27f) : (int32_t)st.range(0x281, 900));

    // file node (self-linked; +0x104 desc is an embedded char array)
    uint8_t *node = (uint8_t *)st.buf(2, 0x320);
    *(uint32_t *)(node + 0x00) = (uint32_t)st.range(0, 5);  // type != -2
    *(uint32_t *)(node + 0x30c) = (uint32_t)(uintptr_t)node;
    { int32_t n = (int32_t)st.range(1, 12);
      for (int32_t k = 0; k < n; ++k) node[0x104 + k] = (char)('p' + st.range(0, 3)); }
    *(uint32_t *)(self + 0xf4) = hasList ? (uint32_t)(uintptr_t)node : 0;
    if (hasList) {
        *(int32_t *)(self + 0x18) = (int32_t)st.range(5, 30);   // numFiles
        *(int32_t *)(self + 0x1c) = (int32_t)st.range(1, 4);    // visibleLines
        *(int32_t *)(self + 0x20) = (int32_t)st.range(0, 3);    // scrollOffset
        *(int32_t *)(self + 0xc8) = (int32_t)st.range(300, 400);// hover scan base
    }

    // edit mock for the SetText leg + SoundMgr fixture (0x00507d40 pattern)
    uint8_t *edit = (uint8_t *)st.buf(4, 0x80);
    uint8_t *evtbl = (uint8_t *)st.buf(5, 0x10);
    *(uint32_t *)evtbl = (uint32_t)(uintptr_t)&dlg_putc_stub;  // vtable slot 0
    *(uint32_t *)(edit + 0x00) = (uint32_t)(uintptr_t)evtbl;
    *(uint32_t *)(edit + 0x18) = (uint32_t)(uintptr_t)(edit + 0x40);
    *(uint32_t *)(self + 0x104) = (uint32_t)(uintptr_t)edit;
    uint8_t *smgr = (uint8_t *)st.buf(3, 0x3a0 + 0x3000);
    uint8_t *chT = smgr + 0x3a0;
    memset(chT, 0xFF, 0x3000);                 // every soundIdx = -1 -> return
    *(uint32_t *)(smgr + 0x394) = (uint32_t)(uintptr_t)chT;
    *(volatile uint32_t *)0x005b78c8 = (uint32_t)(uintptr_t)smgr;

    if (arm == 3) {
        if (st.range(0, 1)) {                  // up arrow span (chain 0x005079ea)
            *(volatile int32_t *)0x005b7874 = Lu + (int32_t)st.range(1, 59);
            *(volatile int32_t *)0x005b7878 = Tu + (int32_t)st.range(1, 59);
            self[0x45] = 1;
        } else {                               // down arrow span (chain 0x00507a9e)
            *(volatile int32_t *)0x005b7874 = Ld + (int32_t)st.range(1, 59);
            *(volatile int32_t *)0x005b7878 = Td + (int32_t)st.range(1, 59);
            self[0x46] = 1;
        }
    } else if (hasList) {                      // hover arm: X left of the list
        *(volatile int32_t *)0x005b7874 = Lu - (int32_t)st.range(1, 50);
        *(volatile int32_t *)0x005b7878 = (int32_t)st.range(0, 500);
    } else {                                   // baseline ladder (as before)
        switch (st.range(0, 3)) {         // X vs the two horizontal spans
            case 0: *(volatile int32_t *)0x005b7874 = Lu + (int32_t)st.range(1, 59); break;
            case 1: *(volatile int32_t *)0x005b7874 = Lu - (int32_t)st.range(1, 50); break;
            case 2: *(volatile int32_t *)0x005b7874 = Ld + (int32_t)st.range(1, 59); break;
            default: *(volatile int32_t *)0x005b7874 = (int32_t)st.range(0, 900); break;
        }
        switch (st.range(0, 3)) {         // Y vs the two vertical spans
            case 0: *(volatile int32_t *)0x005b7878 = Tu + (int32_t)st.range(1, 59); break;
            case 1: *(volatile int32_t *)0x005b7878 = Tu - (int32_t)st.range(1, 50); break;
            case 2: *(volatile int32_t *)0x005b7878 = Td + (int32_t)st.range(1, 59); break;
            default: *(volatile int32_t *)0x005b7878 = (int32_t)st.range(0, 900); break;
        }
    }
    *(volatile uint32_t *)0x005ee710 = press ? ((uint32_t)st.rand() | 1u)
                                             : ((uint32_t)st.rand() & ~1u);
    *(volatile uint32_t *)0x005b78dc = 0;                          // gallery NULL
    *(volatile uint8_t *)0x005ba2dc = (arm == 3 && st.range(0, 1))
                                          ? (uint8_t)st.range(6, 200) : 5;
    st.call<FileListScrollInput_t>(self);
    st.ret((uint32_t)g_dlg_n);
    st.ret_bytes(g_dlg_log, sizeof g_dlg_log);
}

// 0x00507c60 (thiscall ECX=self, RET; pack asm 0x00507c60-0x00507d3f):
// head: +4 = 0, +0x24 = -1 (0x00507c72/0x00507c75). Pass 1 (0x00507c7e) walks
// [self+0xf4], stricmp(node+0x104, [[self+0x104]+0x18]) (0x0052a470); on match
// +0x24 = idx, +0xfc = node, then scroll(+0x20): if idx >= +0x20 + visible
// (+0x1c): +0x20 = (idx + visible > numFiles(+0x18)) ? numFiles - visible : idx
// (0x00507cbd-0x00507cd1), and if idx < +0x20 then +0x20 = idx (0x00507cd1).
// Pass 2 (0x00507cee) repeats the SAME predicate (no numFiles clamp) so it can
// never match a list pass 1 missed - faithful quirk, kept untested-deeper.
// pFileList NULL -> pTextEdit never deref'd (0x00507c70 JZ 0x00507cde).
// st.buf slots are 0..7 (selftest.h:72): slot 1 = edit object (0x24) + edit
// string arena at +0x40; slots 2..6 = up to FIVE 0x320 file nodes.
typedef void (__attribute__((thiscall)) *SyncSelEdit_t)(void *);
RE_SELFTEST(0x00507c60, "CFileDialogScreen_SyncSelectionWithEditBox", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);
    uint8_t *edit = (uint8_t *)st.buf(1, 0x80);              // 0x40 obj + 0x40 str
    char *es = (char *)(edit + 0x40);
    int32_t elen = (int32_t)st.range(1, 12);
    for (int32_t k = 0; k < elen; ++k) es[k] = (char)('a' + st.range(0, 3));
    es[elen] = 0;                                            // slot starts zeroed
    *(uint32_t *)(edit + 0x18) = (uint32_t)(uintptr_t)es;
    *(uint32_t *)(self + 0x104) = (uint32_t)(uintptr_t)edit;

    int32_t numFiles = (int32_t)st.range(0, 5);
    *(int32_t *)(self + 0x18) = numFiles;                    // numFiles
    *(int32_t *)(self + 0x1c) = (int32_t)st.range(1, 6);     // visibleLines
    *(int32_t *)(self + 0x20) = (int32_t)st.range(0, numFiles + 2); // scrollOff

    if (st.range(0, 3)) {                                    // build a list
        int32_t matchIdx = st.range(0, 2) ? (int32_t)st.range(0, numFiles > 0 ? numFiles - 1 : 0) : -1;
        uint8_t *head = 0, *prev = 0;
        for (int32_t i = 0; i < numFiles; ++i) {
            uint8_t *node = (uint8_t *)st.buf(2 + i, 0x320);
            char *nm = (char *)(node + 0x104);               // zeroed -> NUL end
            if (i == matchIdx) {
                for (int32_t k = 0; k < elen; ++k)
                    nm[k] = (st.range(0, 1) && es[k] <= 'z')
                          ? (char)(es[k] - ('a' - 'A')) : es[k];  // stricmp match
            } else {
                int32_t nlen = (int32_t)st.range(1, 10);
                for (int32_t k = 0; k < nlen; ++k) nm[k] = (char)('e' + st.range(0, 3));
            }                                            // 'e'..'h' never == 'a'..'d'
            if (!head) head = node;
            if (prev) *(uint32_t *)(prev + 0x30c) = (uint32_t)(uintptr_t)node;
            prev = node;
        }
        *(uint32_t *)(self + 0xf4) = (uint32_t)(uintptr_t)head;
    } else {
        *(uint32_t *)(self + 0xf4) = 0;
        if (st.range(0, 1)) {                 // M144-10: pTextEdit never-read arm -
            *(uint32_t *)(self + 0x104) = 0;  // 00507c70 JZ 00507cde / 00507cec JZ
        }                                     // skip [ESI+0x104]+0x18 entirely
    }
    st.call<SyncSelEdit_t>(self);
}

// 0x00507d40 (thiscall ECX=self, RET; pack asm 0x00507d40-0x00507f34):
// editText = [[self+0x104]+0x18] (0x00507d45-4c, always deref'd). Empty ->
// sound(5?1:0x9d)+RET (0x00507d52/0x00507eb8). mode(+0x41, MOVSX): 0 ->
// 0x00507eab (selectedIndex(+0x24) == -1 -> sound 1/0x9d+RET, else sound
// 0/0x9c, optional memcpy(+0xf8 <- +0xfc, 0xc5 dwords), ALWAYS memcpy
// (+0x100 <- +0xfc) 0x00507f12, CALL 0x00507f40, +0x40 = 8); 1 -> sound at
// 0x00507d8a then +0x24 != -1: memcpy(+0x100 <- +0xfc), g_ScrubStringTable0
// chain [0x5b7cf0]->+0x1c ->+4 into +0x50, +0x40=4 (0x00507e81-0x00507ea3),
// else strcpy(+0x100+0x104, editText)/strcpy(+4, [self+0x48] path)/strcat
// editText/strcat [self+0x4c] ext, optional memcpy(+0xf8 <- +0x100), CALL
// 0x00508370, +0x40 = 8); other mode -> RET (0x00507d6c). kind(+0x42)=1 pins
// both Execute callees to their RET arms; the SoundMgr fixture (header above)
// makes all four SoundPlayChannel sites no-ops.
// st.buf slots 0..7 (selftest.h:72), buffers start ZEROED: slot 1 = edit + edit
// string, slot 2 = path + ext, slot 6 = SoundMgr (0x3a0) + channel table at
// +0x3a0, slot 7 = scrub table + linked record at +0x40.
typedef void (__attribute__((thiscall)) *ConfirmLoadSave_t)(void *);
RE_SELFTEST(0x00507d40, "CFileDialogScreen_OnConfirmLoadOrSave", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x530);
    st.fill(self, 0x530);

    uint8_t *edit = (uint8_t *)st.buf(1, 0x80);              // 0x40 obj + 0x40 str
    char *es = (char *)(edit + 0x40);
    if (st.range(0, 3)) {                        // 3/4 non-empty edit string
        int32_t elen = (int32_t)st.range(1, 12);
        for (int32_t k = 0; k < elen; ++k) es[k] = (char)('a' + st.range(0, 3));
        es[elen] = 0;
    }                                              // else es[0]=0 (zeroed) -> RET path
    *(uint32_t *)(edit + 0x18) = (uint32_t)(uintptr_t)es;
    *(uint32_t *)(self + 0x104) = (uint32_t)(uintptr_t)edit;

    char *pathS = (char *)st.buf(2, 0x80);        // strcat sources (mode-1 arm)
    { int32_t n = (int32_t)st.range(1, 8);
      for (int32_t k = 0; k < n; ++k) pathS[k] = (char)('e' + st.range(0, 3));
      pathS[n] = 0; }
    char *extS = pathS + 0x40;                   // in the same slot
    extS[0] = '.'; extS[1] = (char)('a' + st.range(0, 3)); extS[2] = 0;
    *(uint32_t *)(self + 0x48) = (uint32_t)(uintptr_t)pathS;
    *(uint32_t *)(self + 0x4c) = (uint32_t)(uintptr_t)extS;

    uint8_t *active = (uint8_t *)st.buf(3, 0x340); // memcpy/strcpy/strcat dest
    st.fill(active, 0x340);
    uint8_t *tgt = (uint8_t *)st.buf(4, 0x340);
    st.fill(tgt, 0x340);
    uint8_t *node = (uint8_t *)st.buf(5, 0x320);  // memcpy source (0xc5 dwords)
    st.fill(node, 0x320);
    *(uint32_t *)(self + 0x100) = (uint32_t)(uintptr_t)active;
    *(uint32_t *)(self + 0xf8) = st.range(0, 1) ? (uint32_t)(uintptr_t)tgt : 0;
    *(uint32_t *)(self + 0xfc) = (uint32_t)(uintptr_t)node;

    self[0x41] = (uint8_t)(st.range(0, 2) == 0 ? 0 : (st.range(0, 1) ? 1 : st.range(2, 200)));
    self[0x42] = 1;                              // Execute callees -> RET arms
    *(int32_t *)(self + 0x24) = st.range(0, 1) ? -1 : (int32_t)st.range(0, 50);

    uint8_t *mgr = (uint8_t *)st.buf(6, 0x3a0 + 0x3000); // SoundMgr + channelTable
    uint8_t *chT = mgr + 0x3a0;
    std::memset(chT, 0xFF, 0x3000);              // every soundIdx = -1 -> return
    *(uint32_t *)(mgr + 0x394) = (uint32_t)(uintptr_t)chT;
    uint8_t *scrubA = (uint8_t *)st.buf(7, 0x80);     // scrub chain + record
    uint8_t *scrubB = scrubA + 0x40;
    st.fill(scrubA, 0x40);
    st.fill(scrubB, 0x40);
    *(uint32_t *)(scrubA + 0x1c) = (uint32_t)(uintptr_t)scrubB;

    *(volatile uint32_t *)0x005b78c8 = (uint32_t)(uintptr_t)mgr;
    *(volatile uint32_t *)0x005b7cf0 = (uint32_t)(uintptr_t)scrubA;
    *(volatile uint8_t *)0x005ba2dc = (uint8_t)st.range(0, 20);  // game mode byte

    st.call<ConfirmLoadSave_t>(self);
}

// RE_SELFTEST_SKIP(0x005077d0): unconditionally frees the heap node list through
// CRT Mem_Free (0x005077eb/0x00507840 CALL 0x00523220) and rebuilds it with
// ScanDirectoryAndBuildSortedFileList (0x00507807 CALL 0x004f3090: Win32
// FindFirstFile/FindNextFile + Mem_Alloc'd nodes into self+0xf4); st.buf nodes
// cannot be passed to the CRT free, and fresh heap pointers differ per run.

// RE_SELFTEST_SKIP(0x00507b60): unconditionally calls CSingleLineTextEdit_Render
// (0x00507bc9-0x00507bd5 CALL 0x00405410), which itself always runs
// CFontManager_SelectAndLoadFont (mgr = [pTextEdit+4]) and CFontManager_DrawTextLine
// (Ghidra head this session; needs the open Q59 font fixture). The focus arm
// ([pTextEdit+0x20] != 0) adds SelectAndLoadFont 0x00507c05, DrawTextLine
// 0x00507c2e and wall-clock CRT_clock 0x00507c33/0x00507c42 (CALL 0x0052a020).

// RE_SELFTEST_SKIP(0x00507f40): switch arms (pack asm 0x00507f4b-0x00508345) all
// hit file I/O or the heap once the ext gates pass: FortFile_Check 0x0042a7c0
// (0x00508088/0x0050812d), Mem_Alloc 0x00523420 (0x00507f82/0x00507fef),
// Mem_Free 0x00523220 (0x00508067), SaveGame_CheckSaveFileValid 0x004c6780
// (0x005081fd/0x005082f8), Options_Load 0x004f4870 (0x00508277),
// CFortYardScreen_LoadFortressFileIntoYard 0x004f8200 (0x005081d0) and the
// ShowOk/ShowOkCancel modal dialogs (0x0050805c/0x005081b6/0x005082cb/...).

// RE_SELFTEST_SKIP(0x00508370): kind 2/4/0xe arms (pack asm 0x0050837c-0x005086a0)
// run FortFile_Check-of-save Fortress_SaveFortFile 0x0042a520 (0x005083fd/
// 0x0050855d, after deref [[0x005bde80]]+0x2ed strcpy 0x005083b4-0x005083e9),
// Savegame_Save 0x004be140 with Mem_Alloc/Mem_Free 0x0050845a/0x00508464/
// 0x00508608, Hook_Options_Save 0x004f4740 (0x00508663), and the ShowOk modal
// dialogs (0x0050842f/0x005084a5/0x005085fd/0x00508691) -> all real file I/O.
