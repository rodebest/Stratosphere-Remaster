// Differential self-tests for the menu/input-manager code (src/game/menu.cpp).
// See src/core/selftest.h. T10 chunk 1 (session 123).
#include "../core/selftest.h"
#include "../data/globals.h"

// Fill one .data byte table (256 entries) with a case-chosen pattern. The whole
// .data/.bss is reset before each side and compared after, so writing these
// globals from the body is symmetric and needs no ignore().
static void fill_keytable(re_st_ctx &st, uintptr_t base)
{
    int mode = (int)st.range(0, 2); // 0 = all clear, 1 = all set, 2 = random
    for (int i = 0; i < 256; i++) {
        uint8_t v = mode == 0 ? 0 : mode == 1 ? 1 : (uint8_t)st.range(0, 255);
        *(volatile uint8_t *)(base + i) = v;
    }
}

typedef int (__attribute__((thiscall)) *IsRawKey_t)(void *, unsigned int);
// 0x004e6350: thiscall(self,key) RET 4; every call site passes self=0x005eefc8
// but ECX is never read (menu.cpp:1119). key & 0xff (0x004e6354) indexes three
// byte tables: if t1[k] && t2[k] (0x004e6359/0x004e6363, tables 0x5ee5c0 and
// 0x5ee4b8) OR t3[k] (0x004e636d, 0x5ee1a0) -> EAX=1, else 0.
RE_SELFTEST(0x004e6350, "Input_IsRawKeyPressed", 400)
{
    fill_keytable(st, 0x005ee1a0);
    fill_keytable(st, 0x005ee4b8);
    fill_keytable(st, 0x005ee5c0);
    unsigned int key = st.range(0, 2) ? st.range(0, 255) : st.rand();
    st.ret(st.call<IsRawKey_t>(g_pKeyHookMgr_5eefc8, key));
}

typedef int (__attribute__((thiscall)) *ClearRawKey_t)(void *, unsigned int);
// 0x004e6390: thiscall-style (self never read), RET 4. CL=0 (XOR CL,CL
// 0x004e6394), k = [ESP+4] & 0xff (0x004e6396), store 0 at five table slots
// k+[0x5ee4b8], k+[0x5ee5c0], k+[0x5ee0a0], k+[0x5ee1a0], k+[0x5ee3b8]
// (0x004e639b-0x004e63b3). EAX = k (returned, menu.cpp:165). Tables are filled
// with non-zero bytes first so a missed store shows in the .data comparison.
RE_SELFTEST(0x004e6390, "Input_ClearRawKeyState", 300)
{
    fill_keytable(st, 0x005ee0a0);
    fill_keytable(st, 0x005ee1a0);
    fill_keytable(st, 0x005ee3b8);
    fill_keytable(st, 0x005ee4b8);
    fill_keytable(st, 0x005ee5c0);
    unsigned int key = st.range(0, 2) ? st.range(0, 255) : st.rand();
    st.ret(st.call<ClearRawKey_t>(g_pKeyHookMgr_5eefc8, key));
}

// ---------------------------------------------------------------------------
// T10 chunk 2 (session 124): the 10 menu.cpp candidates in address order.
// ---------------------------------------------------------------------------

typedef int (__attribute__((thiscall)) *SyncMouse_t)(void *, void *);
// 0x004e63c0: thiscall(ECX=mgr, [ESP+4]=keyTable), RET 4, EAX=1 on return
// (MOV EAX,1 0x004e63fd). Reads three button bytes mgr+0x158/0x159/0x15a
// (0x004e63c0/0x004e63d7/0x004e63ea), turns each into 0x80 when non-zero else
// 0 (NEG DL / SBB EDX,EDX / AND EDX,0x80 at 0x004e63ca-0x004e63d1, same pattern
// for the third into ECX) and stores keyTable+0x1/+0x2/+0x4
// (0x004e63d4/0x004e63e7/0x004e63fa). The third read uses CL, destroying the
// ECX this pointer after its last use. Table filled first so a missed store
// shows in the buffer comparison.
RE_SELFTEST(0x004e63c0, "CursorMgr_SyncMouseButtonsToKeyTable", 300)
{
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x160);
    st.fill(mgr, 0x160);
    uint8_t *tbl = (uint8_t *)st.buf(1, 8);
    st.fill(tbl, 8);
    st.ret(st.call<SyncMouse_t>(mgr, tbl));
}

typedef uint32_t (__attribute__((thiscall)) *DerefFirst_t)(void *);
// 0x004e6940: 3 bytes, MOV EAX,[ECX] / RET (0x004e6940/0x004e6942). thiscall
// self in ECX, no stack args; returns the first DWORD of the object.
RE_SELFTEST(0x004e6940, "Deref_GetFirstDword", 200)
{
    uint8_t *obj = (uint8_t *)st.buf(0, 16);
    st.fill(obj, 16);
    st.ret(st.call<DerefFirst_t>(obj));
}

typedef int (__attribute__((cdecl)) *DemoCursor_t)(void);
// 0x004e6c70: cdecl(void), RET. MOVSX EAX,word [0x005eefb4] (0x004e6c70) compared
// with dword [0x005b7874] (0x004e6c77), JNZ -> 0; MOVSX ECX,word [0x005eefb0]
// (0x004e6c7f) compared with dword [0x005b7878] (0x004e6c86); both equal -> 1
// (0x004e6c8e), else 0 (0x004e6c94). 0x5eefb0/b4 are the net demo-cursor target
// WORDs, 0x5b7874/78 the walked cursor DWORDs (same globals as the dialogs test).
RE_SELFTEST(0x004e6c70, "HasDemoCursorReachedTarget", 400)
{
    int16_t tx = (int16_t)st.rand();
    int16_t ty = (int16_t)st.rand();
    *(volatile int16_t *)0x005eefb4 = tx;
    *(volatile int16_t *)0x005eefb0 = ty;
    *(volatile int32_t *)0x005b7874 = st.range(0, 2) ? (int32_t)st.rand() : (int32_t)tx;
    *(volatile int32_t *)0x005b7878 = st.range(0, 2) ? (int32_t)st.rand() : (int32_t)ty;
    st.ret(st.call<DemoCursor_t>());
}

typedef int (__attribute__((cdecl)) *CapturingKey_t)(void);
// 0x004e9090: cdecl(void), RET (11 bytes). MOV EAX,[0x005ef31c] (0x004e9090),
// TEST EAX,EAX (0x004e9095), SETNZ AL (0x004e9097) - SETNZ writes only AL, so
// the returned EAX keeps the top 3 bytes of [0x005ef31c] with low byte
// (value != 0). Random DWORD input; result compared in full.
RE_SELFTEST(0x004e9090, "OptionsMenu_IsCapturingKeybind", 400)
{
    // M145-12 (session 591): row TRUE - st.rand() hits 0 with p ~ 1e-7, so the
    // zero leg of TEST EAX,EAX / SETNZ AL (0x004e9095) was untested. Pick ladder:
    // 0 (AL stays 0), low-byte-clear but non-zero (SETNZ AL = 1 while AL stays 0:
    // pins that SETNZ writes ONLY AL, top 3 bytes pass through), odd (AL=1 leg),
    // and any non-zero random.
    uint32_t v;
    int32_t pick = (int32_t)st.range(0, 3);
    if (pick == 0)      v = 0;
    else if (pick == 1) v = st.rand() & 0xFFFFFF00u;
    else if (pick == 2) v = st.rand() | 1u;
    else                do { v = st.rand(); } while (v == 0);
    *(volatile uint32_t *)0x005ef31c = v;
    st.ret(st.call<CapturingKey_t>());
}

typedef void (__attribute__((thiscall)) *ResetDoors_t)(void *);
// 0x004eaf40: thiscall(self=MenuEngine), RET 0, no stack args. W=(int16)[self+8]
// and H=(int16)[self+0xa] (0x004eaf40/0x004eaf56), halves Wh=(int16)W>>1 and
// Hh=(int16)H>>1 via SAR then MOVSX (0x004eaf4a+51, 0x004eaf72+7f). Eight panel
// pointers [self+0x38c],+0x3ec,+0x44c,+0x4ac,+0x50c,+0x56c,+0x5cc,+0x62c; each
// panel has rect fields +0x4/+0x8/+0xc/+0x10 and size fields +0x24 (w) /+0x28
// (h) read in the body (0x004eaf4e-0x004eb063). Every panel field written is
// distinct from those read, so a filled panel shows missed stores. Return value
// not observable (rebuild is void).
RE_SELFTEST(0x004eaf40, "MenuEngine_ResetSlidingDoorPositions", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x630); // last read: +0x62c DWORD
    st.fill(self, 0x630);
    uint8_t *panels = (uint8_t *)st.buf(1, 8 * 0x40);
    st.fill(panels, 8 * 0x40);
    static const int po[8] = {0x38c, 0x3ec, 0x44c, 0x4ac, 0x50c, 0x56c, 0x5cc, 0x62c};
    for (int i = 0; i < 8; i++)
        *(uint32_t *)(self + po[i]) = (uint32_t)(uintptr_t)(panels + i * 0x40);
    st.call<ResetDoors_t>(self);
}

typedef void (__attribute__((thiscall)) *InitBars_t)(void *);
// 0x004eb3f0: thiscall(self), RET 0. Four bar objects at [self+0x68c],+0x6ec,
// +0x74c,+0x7ac are placed from the panels (asm 0x004eb3f0-0x004eb5b4; all SAR
// are 32-bit arithmetic shifts):
//   bar0x68c: +0x4 = (P38c+0x24 >>1) + P38c+0x4 - (bar+0x24 >>1) (0x004eb3fe-
//     0x004eb410), +0xc = +0x4 + bar+0x24, +0x8 = P38c+0x10, +0x10 = P56c+0x8,
//     +0x18 = 0 (XOR ESI,ESI 0x004eb419), +0x20 = +0x10 - +0x8
//   bar0x6ec: same shape with P3ec and P50c (0x004eb464-0x004eb4d0)
//   bar0x74c: +0x4 = P62c+0xc, +0xc = P44c+0x4, +0x8 = (P62c+0x28 >>1) -
//     (bar+0x28 >>1) + P62c+0x8, +0x10 = +0x8 + bar+0x28, +0x14 = 0,
//     +0x1c = +0xc - +0x4 (0x004eb4d3-0x004eb53f)
//   bar0x7ac: +0x4 = P5cc+0xc, +0xc = P4ac+0x4, +0x8 = P5cc+0x8 - (bar+0x28 >>1)
//     + (P5cc+0x28 >>1), +0x10 = +0x8 + bar+0x28, +0x14 = 0, +0x1c = +0xc - +0x4
//     (0x004eb542-0x004eb5b1)
RE_SELFTEST(0x004eb3f0, "MenuEngine_InitInnerDoorFrameRects", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x7b0); // last read: +0x7ac DWORD
    st.fill(self, 0x7b0);
    uint8_t *obj = (uint8_t *)st.buf(1, 12 * 0x40); // 8 panels + 4 bars
    st.fill(obj, 12 * 0x40);
    static const int po[12] = {0x38c, 0x3ec, 0x44c, 0x4ac, 0x50c, 0x56c, 0x5cc, 0x62c,
                               0x68c, 0x6ec, 0x74c, 0x7ac};
    for (int i = 0; i < 12; i++)
        *(uint32_t *)(self + po[i]) = (uint32_t)(uintptr_t)(obj + i * 0x40);
    st.call<InitBars_t>(self);
}

typedef void (__attribute__((thiscall)) *UpdateBars_t)(void *);
// 0x004eb5c0: thiscall(self), RET 0 (asm 0x004eb5c0-0x004eb6f4). Re-centres the
// four bars on the (moved) panels, then copies bar edges into the engine:
//   bar0x68c: +0x4 = (P38c+0x24 >>1) - (bar+0x24 >>1) + P38c+0x4,
//     +0xc = +0x4 + bar+0x24 (0x004eb5c0-0x004eb5f2)
//   bar0x6ec: same shape with P3ec (0x004eb5f5-0x004eb623)
//   bar0x74c: +0x8 = (P62c+0x28 >>1) - (bar+0x28 >>1) + P62c+0x8,
//     +0x10 = +0x8 + bar+0x28 (0x004eb626-0x004eb654)
//   bar0x7ac: +0x8 = P5cc+0x8 + (P5cc+0x28 >>1) - (bar+0x28 >>1),
//     +0x10 = +0x8 + bar+0x28 (0x004eb657-0x004eb685)
//   [self+0x8c] = [self+0x5c] + bar74c+0x10 (0x004eb68e-0x004eb69e);
//   [self+0x88] = [self+0x58] + bar68c+0xc; [self+0x90] = [self+0x58] +
//   bar6ec+0x4; [self+0x94] = [self+0x5c] + bar7ac+0x8; [self+0x7c] =
//   bar74c+0x10; [self+0x78] = bar68c+0xc; [self+0x80] = bar6ec+0x4;
//   [self+0x84] = bar7ac+0x8 (0x004eb6a4-0x004eb6ed). All shifts 32-bit SAR.
RE_SELFTEST(0x004eb5c0, "MenuEngine_UpdateInnerDoorFrameRects", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x7b0); // reads +0x58/+0x5c, writes to +0x94
    st.fill(self, 0x7b0);
    uint8_t *obj = (uint8_t *)st.buf(1, 12 * 0x40);
    st.fill(obj, 12 * 0x40);
    static const int po[12] = {0x38c, 0x3ec, 0x44c, 0x4ac, 0x50c, 0x56c, 0x5cc, 0x62c,
                               0x68c, 0x6ec, 0x74c, 0x7ac};
    for (int i = 0; i < 12; i++)
        *(uint32_t *)(self + po[i]) = (uint32_t)(uintptr_t)(obj + i * 0x40);
    st.call<UpdateBars_t>(self);
}

typedef void (__attribute__((fastcall)) *SelMatch_t)(void *, void *);
// 0x004f3cf0: fastcall(ECX=self widget, EDX=page), no stack args, ADD ESP,8;RET
// (0x004f3e16/0x004f3e42). EBP = [page+0x20] widget chain (next +0x3c, script
// type byte +5, JZ exits untouched 0x004f3cf9-0x004f3d16); walk to first node
// with type 0xc. Strip a '.' in the LAST FOUR bytes of the [self+0xc] string
// (0x004f3d2f-0x004f3d47, negative indices for short strings - original quirk,
// string placed 32 bytes into its buffer so both sides read/write str[-4] in
// bounds). Then walk entries [node+0x7c], next [entry+0x30c], name [entry+0x104],
// inline strcmp vs the caller text (0x004f3d59-0x004f3d86). Hit i: node+0x64=i,
// node+0x80=entry, node+0x60 clamped (0x004f3e1a-0x004f3e35, reads node+0x5c),
// [0x005bc200]=entry. Miss: node+0x60=0,+0x64=-3,+0x80=0,[0x005bc200]=0 and
// strcpy self-text then strcat node name (the 1998 code copies extName's NUL
// PLUS len more bytes past it, 0x004f3dc6-0x004f3e10; name NUL forced <=11 so
// reads stay inside the 0x90-byte widget) into global 0x005bd820.
RE_SELFTEST(0x004f3cf0, "MenuWidget_SelectMatchingItemInFileListBox", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x10);
    st.fill(self, 0x10);
    uint8_t *arena = (uint8_t *)st.buf(1, 0x80);   // caller text at +32
    st.fill(arena, 0x80);
    uint8_t *text = arena + 32;
    int tlen = (int)st.range(0, 24);
    text[tlen] = 0;
    *(uint32_t *)(self + 0xc) = (uint32_t)(uintptr_t)text;
    uint8_t *page = (uint8_t *)st.buf(2, 0x24);
    st.fill(page, 0x24);
    uint8_t *w = (uint8_t *)st.buf(3, 3 * 0x90);   // widget chain
    st.fill(w, 3 * 0x90);
    for (int i = 0; i < 3; i++) {
        *(uint32_t *)(w + i * 0x90 + 0x3c) =
            i == 2 ? 0 : (uint32_t)(uintptr_t)(w + (i + 1) * 0x90);
        w[i * 0x90 + 0x4a + (int)st.range(0, 11)] = 0;   // name NUL (extName)
    }
    *(w + (int)st.range(0, 2) * 0x90 + 5) = 0xc;         // a type-12 node exists
    uint8_t *ent = (uint8_t *)st.buf(4, 3 * 0x320);      // entries: name +0x104, next +0x30c
    st.fill(ent, 3 * 0x320);
    for (int i = 0; i < 3; i++) {
        *(uint32_t *)(ent + i * 0x320 + 0x30c) =
            i == 2 ? 0 : (uint32_t)(uintptr_t)(ent + (i + 1) * 0x320);
        ent[i * 0x320 + 0x104 + (int)st.range(0, 15)] = 0;
    }
    for (int i = 0; i < 3; i++)                          // all nodes point at ent0
        *(uint32_t *)(w + i * 0x90 + 0x7c) = st.range(0, 4) ? (uint32_t)(uintptr_t)ent : 0;
    if (st.range(0, 1))                                  // force a hit on entry 0
        for (int i = 0; i <= tlen; i++) ent[0x104 + i] = text[i];
    if (st.range(0, 7) == 0) *(uint32_t *)(page + 0x20) = 0; // early return
    else *(uint32_t *)(page + 0x20) = (uint32_t)(uintptr_t)w;
    st.call<SelMatch_t>(self, page);
}

typedef void (__attribute__((thiscall)) *SnapCloud_t)(void *);
// 0x00508fd0: thiscall(self=CMainMenuBackground), RET 0. EAX = [self+0xac]
// (surface height), stored to [self+0x24] and [self+0x34] (0x00508fd6/0x00508fd9),
// and EAX+0x2a to [self+0x44] (0x00508fdc-0x00508fdf).
RE_SELFTEST(0x00508fd0, "CMainMenuBackground_SnapCloudToBottom", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xb0);
    st.fill(self, 0xb0);
    st.call<SnapCloud_t>(self);
}

typedef void (__attribute__((thiscall)) *SetCloudY_t)(void *, int16_t);
// 0x00508ff0: thiscall(self,pos), RET 4. ARG READ AS WORD: MOV AX,[ESP+4] then
// 16-bit signed CMP AX,0x2a (0x00508ff0/0x00508ff5). Below: [self+0x44]=0x2a,
// [self+0x24]=[self+0x34]=0 (0x00508ffb-0x00508fe2... at 0x00508ffd-0x00509007).
// Else MOVSX EAX,AX; EDX=[self+0xac]: EAX > EDX -> all three = EDX, +0x44 =
// EDX+0x2a (0x0050901a-0x00509023); else +0x44 = EAX, +0x24/+0x34 = EAX-0x2a
// (0x00509029-0x00509032).
RE_SELFTEST(0x00508ff0, "CMainMenuBackground_SetCloudY", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xb0);
    st.fill(self, 0xb0);
    st.call<SetCloudY_t>(self, (int16_t)st.rand());
}

typedef void (__attribute__((thiscall)) *RenderClouds_t)(void *, void *);
// 0x00509040 (F1 chunk 15, audit A920o; clouds block ARMED by M145-14):
// thiscall(self,dst), RET 4 (c20400 0x00509115). Head 0x00509045-53:
// FLD [self+0x14] / CALL 0x005283d0 (__ftol) / store EAX to +0x20 and +0x28.
// Cloud gate 0x00509055-5d: TEST byte [0x005b8720], JZ 0x005090e8. The OLD test
// pinned it 0 + dst NULL, blind to 0x00509063-0x005090e3; now clouds ON with a
// real dst surface for 3/4 of the cases:
//  * overflow leg 0x0050906d-77: ADD EAX,0xb6 / MOV [ESI+0x30],EAX /
//    CMP EAX,[ESI+0xa8] / JLE 0x005090b9. Taken leg (scroll+0xb6 > w):
//    MOV [0x005efd10],EAX-ECX (0050907d), +0x30 := [+0xa8],
//    +0x20 := DAT + [ESI+0x18] (0050908b-9e), FIRST CALL [EDI vtbl +0x1c]
//    (005090b6) = (this, 0x19a-DAT, 0x2a, [ESI+0x84], ESI+0x18, 0x10);
//    the SECOND at 005090cd ALWAYS runs = (this, 0xe4, 0x2a, [ESI+0x84],
//    ESI+0x28, 0x10). Six pushes per call (005090b5/005090cc PUSH EDI) -> the
//    slot +0x1c stub is stdcall with 6 args (RET 0x18, callee-popped like
//    st_stub_draw16 at :443). It folds self+all 5 args into the compared dword
//    [0x005efd10] (st_DemoCursorMoveCb trick at :367) so a swapped/stale Blt
//    argument shows in the .data diff.
//  * 0x005090d0-e3 CALL 0x004fed10 CDirtyRectTracker_AddDirtyRect: thiscall
//    ECX = GLOBAL [0x005bbd5c] (MOV 005090dc), arg1 = LEA [ESI+0x38] (the RECT
//    lives at self+0x38..0x48, compared), arg2 = byte [0x005bc4d4] (MOVSX by
//    the callee: PUSH ECX at 005090db carries stale upper bits, but the callee
//    only sign-extends the LOW byte), arg3 = 0 -> arg1 copied into BOTH rect
//    arrays (st_font.cpp:1118 layout). Pin pages=4 ([0x005b7bd4] byte),
//    page 0..3, cap 8, counts 0: the fatal 0x004ad770 legs never run.
// Tail 0x005090e8-0x0050910b unchanged: [self+0xc]==5 (CMP 0x005090e8),
// ns = scroll - [0x0053db38] (FSUB 0x005090f1), FSTP +0x14 (0x00509101), and
// the clear at 0x0050910b runs ONLY when FCOMPP (0x005090ff, ST0=ns vs
// ST1=(float)[self+0xa8] from FILD 0x005090f7) gives ns > w (TEST AH,0x41/JNZ
// skips clear on ns<w, ==, NaN). Now mixed 5/non-5 as a third arm. Buffer 0xb0:
// highest field +0xa8..0xab; the src surface at +0x84 is only passed as an arg.
static uint32_t __attribute__((stdcall)) st_cloud_stub_zero(void *s) { (void)s; return 0; }
static uint32_t __attribute__((stdcall)) st_cloud_stub_blt1c(
        void *self, uint32_t x, uint32_t y, void *surf, void *rect, uint32_t fx)
{
    volatile uint32_t *acc = (volatile uint32_t *)(uintptr_t)0x005efd10;
    *acc = *acc ^ (uint32_t)(uintptr_t)self ^ x ^ y
               ^ (uint32_t)(uintptr_t)surf ^ (uint32_t)(uintptr_t)rect ^ fx;
    return 0;
}
static void *st_cloud_dst_vtbl[8] = {      // +0x1c = index 7 = recording blit stub
    (void *)&st_cloud_stub_zero, (void *)&st_cloud_stub_zero,
    (void *)&st_cloud_stub_zero, (void *)&st_cloud_stub_zero,
    (void *)&st_cloud_stub_zero, (void *)&st_cloud_stub_zero,
    (void *)&st_cloud_stub_zero, (void *)&st_cloud_stub_blt1c,
};
RE_SELFTEST(0x00509040, "CMainMenuBackground_RenderScrollingClouds", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xb0);
    st.fill(self, 0xb0);
    uint8_t *dst = (uint8_t *)st.buf(1, 8);            // Blt receiver (arg1)
    *(uint32_t *)dst = (uint32_t)(uintptr_t)st_cloud_dst_vtbl;
    uint8_t *src = (uint8_t *)st.buf(2, 8);            // cloud strip at self+0x84
    st.fill(src, 8);
    *(int32_t *)(self + 0x84) = (int32_t)(uintptr_t)src;
    int onArm = (int)st.range(0, 3);                   // 0 = clouds off (old arm)
    g_bCloudsOn_5b8720 = (uint8_t)(onArm ? (int)st.range(1, 0xff) : 0);
    *(volatile uint32_t *)(uintptr_t)0x005efd10 = st.rand();   // fold accumulator seed
    if (st.range(0, 2))   // pinned scroll: overflow arm tellable; else fill float
        *(float *)(self + 0x14) = (float)((int32_t)st.range(0, 600) - 100);
    *(int32_t *)(self + 0xa8) = (int32_t)st.range(0, 900);      // wrap bound (CMP/JLE)
    *(int32_t *)(self + 0x0c) = (st.range(0, 2) == 0) ? 5 : (int32_t)st.range(0, 9);
    // AddDirtyRect mock: [0x005bbd5c] tracker, header + arrays + rect slots in cell 3.
    *(volatile uint8_t *)0x005b7bd4 = 4;                        // g_nDrawPage
    uint32_t page = st.range(0, 3);
    *(volatile uint8_t *)0x005bc4d4 = (uint8_t)page;            // page byte (MOVSX)
    uint8_t *trk = (uint8_t *)st.buf(3, 0x300);
    st.fill(trk, 0x300);
    *(uint32_t *)(trk + 0x00) = 8;                              // capacity
    *(uint32_t *)(trk + 0x04) = (uint32_t)(uintptr_t)(trk + 0x10);  // counts[4]
    *(uint32_t *)(trk + 0x08) = (uint32_t)(uintptr_t)(trk + 0x20);  // pa[4] (arg3 slot)
    *(uint32_t *)(trk + 0x0c) = (uint32_t)(uintptr_t)(trk + 0x30);  // pb[4] (arg1 slot)
    for (int i = 0; i < 4; i++) {
        *(uint32_t *)(trk + 0x10 + i * 4) = 0;                    // counts[page]
        *(uint32_t *)(trk + 0x20 + i * 4) = (uint32_t)(uintptr_t)(trk + 0x40 + i * 0x50);
        *(uint32_t *)(trk + 0x30 + i * 4) = (uint32_t)(uintptr_t)(trk + 0x180 + i * 0x50);
    }
    *(volatile uint32_t *)(uintptr_t)0x005bbd5c = (uint32_t)(uintptr_t)trk;
    st.call<RenderClouds_t>(self, onArm ? (void *)dst : (void *)0);
    // ARM-RAN evidence without a probe: the clouds-ON inputs fully determine the
    // 1998 path (gate byte nonzero -> no JZ 0x005090e8; inside 0x00509063-0x005090e3
    // the only branch is the CMP/JLE 0x00509077 between the two stub-completed Blt
    // calls, and the AddDirtyRect fatals are pinned off: page < 4 = pages, counts
    // start 0 < cap-1). So the ORIGINAL side ends every onArm case with CALL
    // 0x004fed10 at 0x005090e3 -> counts[page] := 1 plus the two rect copies in
    // cell 3. Cell 3 is compared wholesale: an engine that skipped the block or
    // took the wrong JLE shows a counts/rects DIFF (one-sided FAIL), and the
    // Blt-argument fold in [0x005efd10] catches swapped/stale call args.
}

// ---------------------------------------------------------------------------
// T10 chunk 3 (session 125): menu.cpp tail candidates.
// ---------------------------------------------------------------------------

typedef void (__attribute__((thiscall)) *AdvLogoClick_t)(void *);
// 0x00509320: thiscall(self), RET 0. EAX=[self+0xc] (0x00509320);
// CMP EAX,0x3 / JA 0x0050933e (0x00509323-0x00509326): state >3 unsigned
// (negatives included) jumps straight to RET. Else indirect JMP [EAX*4+0x509340]
// (table bytes verified this session: 2f935000 2f935000 37935000 37935000):
// state 0/1 -> 0x0050932f stores 0 at [self+0xc]; state 2/3 -> 0x00509337
// stores 4 at [self+0xc] and falls through to the RET at 0x0050933e.
RE_SELFTEST(0x00509320, "CMainMenuBackground_AdvanceLogoStateOnClick", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x10);
    st.fill(self, 0x10);
    int32_t s = st.range(0, 1) ? (int32_t)st.range(0, 6)
                               : -(int32_t)st.range(1, 0x7fffffff);
    *(int32_t *)(self + 0xc) = s;
    st.call<AdvLogoClick_t>(self);
}

typedef void *(__attribute__((thiscall)) *MenuButtonCtor_t)(void *);
// 0x00509610: thiscall(self), PUSH ESI / MOV ESI,ECX (0x00509610-0x00509611),
// RET 0 (c3 0x0050964d), returns EAX = self (MOV EAX,ESI 0x0050964a). Calls
// CAnimatedSprite_Init 0x005035f0 with ECX = self+0x30 (LEA ECX,[ESI+0x30]
// 0x00509613) and CSpriteSurface_Ctor 0x00502ef0 with ECX = self+0x90
// (LEA ECX,[ESI+0x90] 0x0050961b); both are rebuilt and self-tested, so the
// buffer compare checks what the sub-objects end up holding. Then zeroes
// dwords +0xcc/+0xd0 (0x00509628/0x0050962e), WORD +0x4 (0x00509634), bytes
// +1/+2/+3 (0x00509638-0x0050963e), dwords +0x14/+0x1c (0x00509641/0x00509644)
// and byte +0x18 (0x00509647). Sub-objects: anim +0x30..0x8f (Init touches up
// to +0x5b), surface +0x90..0xcb (0x3c, st_image_util.cpp); last own write
// ends +0xd4 -> buffer 0xd4.
RE_SELFTEST(0x00509610, "CMainMenuButton_Construct", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xd4);
    st.fill(self, 0xd4);
    st.ret(st.call<MenuButtonCtor_t>(self));
}

// ---------------------------------------------------------------------------
// F1 chunk 12 (session 198): CursorMgr_UpdateDemoPlaybackCursor (A920c fix).
// ---------------------------------------------------------------------------

// 0x004e6950: __cdecl(void), RET. Gate [0x005eeffc] != 0 (0x004e6950/0x004e695d
// JZ 0x004e6b97); target words MOVSX'd from [0x005eefb4]/[0x005eefb0]
// (0x004e6966/0x004e696d); current pos dwords [0x005b7874]/[0x005b7878]. Step
// branch (FCOMP [0x0053d770] 0x004e69b2 pops len; FNSTSW/TEST AH,0x41 JZ
// 0x004e69cd 0x004e69ba-bd, NaN and below snap): nx = cx + (int16)ftol((80-bit
// dx)/float(len) * 6.0f) - FCOMP pops len so the FDIV [ESP+0x14] 0x004e69cd
// divides the FILD of dx left under it (FST [ESP+0x14] 0x004e69ae overwrote the
// int slot with float lenf); ny = cy + (int16)ftol(float(dy)/float(len) * 6.0f)
// (FLD [ESP+0x10] 0x004e69dc: FST [ESP+0x10] 0x004e699c overwrote the int dy
// slot with float dyf). Snap branch: nx,ny = target, FSTP ST0 0x004e69c3 pops
// the leftover ldx. With the cursor manager [0x00574be0] == 0 the function
// stores [0x005b7878] and returns (0x004e6a0b/0d JZ 0x004e6b97) without
// touching anything else, so the .data compare covers both cursor globals.
// Globals are set in the body (reset between sides), so both sides take the
// same branch.
// 135e: keep the [0x00574be0] == NULL early-return shape for 1/4 of the cases;
// 3/4 run the full manager tail 0x004e69ff..0x004e6b9e on a synthetic
// CSoftwareCursorManager (0x178, the layout the 0x004281e0/220/260/4d0 tests in
// st_d3dapp.cpp use): CS at +0x140 re-initialized by the body every case (the
// faulted side may not reach LeaveCriticalSection; Enter/Leave are symmetric
// otherwise), nCoordShift +0x4c both signs (shift blocks 0x004e6a2b/33 and
// 0x004e6a40/48), clamp bounds +0x120/+0x124 drawn around the position so both
// clamp arms run, the +0x174 move callback (fastcall sink, same convention as
// st_d3dapp.cpp:1612 - GetPixelPosition fills the stack event first),
// InterlockedExchange into +0x80/+0x84, the +0x08 != 0 surface gate with a fake
// +0x04 object whose vtable slot +0x58 answers WaitForVerticalBlank (stdcall
// pops this,1,0 - st_surface_vtbl58 pattern), CursorMgr_RestoreSavedBackground
// with +0x94 = 0 (immediate return), and the +0x5c cursor-entry block (hidden
// flag +0x58 must be 0; hotspots from cur+0x14/+0x18, ClipCursorRects inputs
// are the frame rect +0x60..6c and bounds +0x10..1c): big-bounds shape returns
// 1 (the 0x004e6b67 save-under/Blk block is reached; the callees 0x004e2a90
// and 0x00428070 then fault on the fake surface IDENTICALLY on both sides -
// ~20% of cases, clear of the 50% WEAK threshold), degenerate bounds return 0.
static void __attribute__((fastcall)) st_DemoCursorMoveCb(int32_t msg, void *pEvent)
{
    int32_t *ev = (int32_t *)pEvent;
    *(int32_t *)&g_pCursorSpriteDefault_5b78d4 =
        msg ^ ev[0] ^ (ev[1] << 1) ^ ev[2] ^ (uint32_t)ev[3] ^ (uint32_t)ev[4];
}
static uint32_t __attribute__((stdcall)) st_stub_vvb(void *self, int a, int b)
{
    (void)self; (void)a; (void)b;
    return 0;
}
static void *st_dd_vtbl58[23];   // +0x58 = index 22; filled in the body
RE_SELFTEST(0x004e6950, "CursorMgr_UpdateDemoPlaybackCursor", 400)
{
    *(volatile uint32_t *)0x005eeffc = 1;             // pass the net/replay gate
    *(volatile int16_t *)0x005eefb4 = (int16_t)st.range(0, 0xffff);  // target x (MOVSX word)
    *(volatile int16_t *)0x005eefb0 = (int16_t)st.range(0, 0xffff);  // target y
    *(volatile int32_t *)0x005b7874 = (int32_t)st.range(0, 1400) - 200;
    *(volatile int32_t *)0x005b7878 = (int32_t)st.range(0, 1100) - 200;

    if (st.range(0, 3) == 0) {
        *(volatile uint32_t *)0x00574be0 = 0;         // NULL-mgr early return
    } else {
        uint8_t *mgr = (uint8_t *)st.buf(0, 0x178);
        uint8_t *dd  = (uint8_t *)st.buf(1, 0x10);
        uint8_t *cur = (uint8_t *)st.buf(2, 0x20);
        LONG *shared = (LONG *)st.buf(3, 2 * sizeof(LONG));
        st.fill(mgr, 0x178);
        st.fill(cur, 0x20);
        st.fill(shared, 2 * sizeof(LONG));
        for (int i = 0; i < 23; i++)
            st_dd_vtbl58[i] = (void *)&st_stub_vvb;
        *(void **)dd = st_dd_vtbl58;
        InitializeCriticalSection((CRITICAL_SECTION *)(mgr + 0x140));
        *(void **)(mgr + 0x04) = dd;                  // WaitForVerticalBlank object
        *(void **)(mgr + 0x08) = (void *)0x1111;      // pPrimarySurface gate (fake)
        *(int32_t *)(mgr + 0x4c) = (int32_t)st.range(0, 30) - 15;   // nCoordShift
        *(int32_t *)(mgr + 0x58) = (int32_t)(st.range(0, 3) == 0);  // hidden gate (0x004e6b17)
        *(void **)(mgr + 0x5c) = (st.range(0, 3) == 0) ? NULL : (void *)cur;
        *(int32_t *)(cur + 0x14) = (int32_t)st.range(0, 20) - 10;   // hotspot x
        *(int32_t *)(cur + 0x18) = (int32_t)st.range(0, 20) - 10;   // hotspot y
        *(void **)(mgr + 0x80) = st.range(0, 1) ? &shared[0] : NULL;
        *(void **)(mgr + 0x84) = st.range(0, 1) ? &shared[1] : NULL;
        *(void **)(mgr + 0x174) = st.range(0, 1) ? (void *)&st_DemoCursorMoveCb : NULL;
        *(int32_t *)(mgr + 0x94) = 0;                 // no pending save-under
        *(int32_t *)(mgr + 0x120) = (int32_t)st.range(0, 1200);     // rcScaledBounds
        *(int32_t *)(mgr + 0x124) = (int32_t)st.range(0, 1000);
        for (int i = 0; i < 4; i++)
            *(int32_t *)(mgr + 0x60 + i * 4) = (int32_t)st.range(0, 20) - 10;  // frame rect
        if (st.range(0, 1)) {                          // clip bounds: succeed shape
            *(int32_t *)(mgr + 0x10) = -200;
            *(int32_t *)(mgr + 0x14) = -200;
            *(int32_t *)(mgr + 0x18) = 1200;
            *(int32_t *)(mgr + 0x1c) = 1000;
        } else {                                       // degenerate: four Jcc fails
            *(int32_t *)(mgr + 0x10) = 0;
            *(int32_t *)(mgr + 0x14) = 0;
            *(int32_t *)(mgr + 0x18) = 0;
            *(int32_t *)(mgr + 0x1c) = 0;
        }
        *(int32_t *)(mgr + 0x100) = (int32_t)st.range(0, 40) - 20;  // ptClientScreenOrigin
        *(int32_t *)(mgr + 0x104) = (int32_t)st.range(0, 40) - 20;
        *(volatile uint32_t *)0x00574be0 = (uint32_t)(uintptr_t)mgr;
    }
    st.call<void (*)()>();
}

// ---------------------------------------------------------------------------
// 136i chunk 1 (session 386): blind-function audit of menu.cpp, batch A.
// Fake surface objects: buffer dword 0 = vtable pointer. The SURFACE vtable
// family used by menu.cpp is the game's own wrapper convention (cursor.h:262
// DDSurf_Blt, verified there earlier): __stdcall with the OBJECT pushed as
// arg 0, ECX left as junk by the caller (seen at every site: PUSH surf first,
// no ECX load, no ADD ESP after the CALL). Slots entered (offset/4):
//   +0x14 = 5  Blt(surf, dstRect, srcSurf, srcRect, dwFlags, dwFX) RET 0x18
//   +0x60 = 24 IsLost(surf) RET 4     +0x6c = 27 Restore(surf) RET 4
//   +0x1c = 7  tooltip render draw call (surf, x, y, w, ptr, k) RET 0x18
// Stubs return constants, so both sides take the same branch through the body.
// (NOT this family: CMenuPage widgets at 0x004f3ee0 - real MSVC thiscall, ECX
// = widget, zero stack args, RET 0 - see the OptionsMenu test's stub.)
// ---------------------------------------------------------------------------
static uint32_t __attribute__((stdcall)) st_stub_zero(void *s)
{ (void)s; return 0; }                                  // unused-slot placeholder
static uint32_t __attribute__((stdcall)) st_stub_islost_no(void *s)
{ (void)s; return 0; }
static uint32_t __attribute__((stdcall)) st_stub_islost_yes(void *s)
{ (void)s; return 1; }
static uint32_t __attribute__((stdcall)) st_stub_restore(void *s)
{ (void)s; return 0; }
static uint32_t __attribute__((stdcall)) st_stub_blt_ok(void *s, void *a, void *b, void *c,
        uint32_t d, uint32_t e)
{ (void)s; (void)a; (void)b; (void)c; (void)d; (void)e; return 0; }
static uint32_t __attribute__((stdcall)) st_stub_blt_fail(void *s, void *a, void *b, void *c,
        uint32_t d, uint32_t e)
{ (void)s; (void)a; (void)b; (void)c; (void)d; (void)e; return 1; }
static uint32_t __attribute__((stdcall)) st_stub_draw16(void *s, uint32_t a, uint32_t b,
        uint32_t c, void *d, uint32_t e)
{ (void)s; (void)a; (void)b; (void)c; (void)d; (void)e; return 0; }
// vtable row: +0x14=slot 5 Blt, +0x1c=slot 7 tooltip draw, +0x60=slot 24 IsLost,
// +0x6c=slot 27 Restore; every other slot holds the zero stub (never entered).
#define ST_VTBL_ROW(blt, lost) \
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,         \
    (void *)&st_stub_zero, (void *)&(blt),      (void *)&st_stub_zero, (void *)&st_stub_draw16,         \
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,         \
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,         \
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,         \
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,         \
    (void *)&(lost),       (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_restore
static void *st_surf_vtbl_ok[28]      = { ST_VTBL_ROW(st_stub_blt_ok,   st_stub_islost_no)  };
static void *st_surf_vtbl_lost[28]    = { ST_VTBL_ROW(st_stub_blt_ok,   st_stub_islost_yes) };
static void *st_surf_vtbl_bltfail[28] = { ST_VTBL_ROW(st_stub_blt_fail, st_stub_islost_no)  };

// 0x004e6ba0: thiscall(self=CSoftwareCursorManager), RET 0 (asm 0x004e6ba0-0x004e6c68).
// [+0x94]==0 -> return (0x004e6bb5). eq = ([+0xf8] == [+0xcc]) (0x004e6bc7);
// !eq && [+0x54]==0 -> only clear +0x94 (0x004e6bd0). [+0x98] (save surface) NULL ->
// clear (0x004e6bde). save->vtbl+0x60 IsLost != 0 -> call vtbl+0x6c Restore, clear
// +0x94 and RETURN early (0x004e6bf2-0x004e6c02: the retry loop and final clear are
// skipped). dst = eq ? [+0x8] : [+0xc] (0x004e6be0-e9); dst NULL -> clear (0x004e6c16).
// Else dst->vtbl+0x14 Blt(dst, &mgr[0xbc], save, &mgr[0xac], 0x1000000, 0): loop with
// tries 16 (0x004e6c24), retry while EAX!=0 and --tries > 0 (DEC/TEST/JG 0x004e6c46-51,
// so 16 calls on persistent failure), then clear +0x94. Arms: invalid, eq/uneq x both
// flag, save NULL, lost (Restore early-return), dst NULL, blt ok, blt always fail
// (16-iteration loop).
typedef void (__attribute__((thiscall)) *RestoreSUnder_t)(void *);
RE_SELFTEST(0x004e6ba0, "CursorMgr_RestoreSavedBackground", 300)
{
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x178);
    st.fill(mgr, 0x178);
    uint8_t *save = (uint8_t *)st.buf(1, 0x10);
    uint8_t *dst  = (uint8_t *)st.buf(2, 0x10);
    int eq = (int)st.range(0, 1);
    *(int32_t *)(mgr + 0xf8) = 100;
    *(int32_t *)(mgr + 0xcc) = eq ? 100 : (int32_t)(st.range(0, 1) + 101);
    *(uint32_t *)save = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_lost : st_surf_vtbl_ok);
    *(uint32_t *)dst  = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                             : st_surf_vtbl_ok);
    *(uint32_t *)(mgr + 0x94) = st.range(0, 1);                     // bSaveUnder1Valid
    *(uint32_t *)(mgr + 0x54) = st.range(0, 1);                     // bSaveUnderBothBuffers
    *(void **)(mgr + 0x98) = st.range(0, 3) ? (void *)save : 0;     // pSaveUnderSurface1
    *(void **)(mgr + 0x08) = st.range(0, 1) ? (void *)dst : 0;      // pPrimarySurface
    *(void **)(mgr + 0x0c) = st.range(0, 1) ? (void *)dst : 0;      // pBackBuffer
    st.call<RestoreSUnder_t>(mgr);
}

// 0x004eaa60: thiscall(self=MenuEngine, [ESP+4]=dst surface), RET 4 (c20400
// 0x004eabd4/0x004eabf1). EAX=(int16)[self+8]=menuW, EDX=(int16)[self+0xa]=menuH
// via MOVSX (0x004eaa66/0x004eaae1/0x004eab30/0x004eab9d). Four border blts; with
// g_bSoftwareBlit (0x005b7fe4) = 0 each is dst->vtbl+0x14 Blt(dst, &drawRect,
// [self+0x130]/[self+0x16c], &rcSrc, 0x1008000, 0); the return values are ignored.
// Observable stores (all dword): s0: +0x98=2,+0x9c=2,+0xa0=menuW-2,+0xa4=[+0x158]+2,
// sprites[0]+0x1c(+0x14c)=menuW-4 (0x004eaa9b); bottom s0: +0x9c=menuH-[+0x158]-2,
// +0xa4=(menuH-h0-2)+h0 (0x004eaaf0/18); s1: +0x98=2,+0x9c=2,+0xa0=[+0x190]+2,
// +0xa4=menuH-2, sprites[1]+0x20(+0x18c)=menuH-4 (0x004eab5f); right s1: +0x98=
// menuW-[+0x190]-2, +0xa0=+0x98+[+0x190] (0x004eabac/eb). rcSrc +0x144/+0x180 and
// the surface fields +0x158/+0x190 stay as filled (read, not written).
typedef void (__attribute__((thiscall)) *DrawBorders_t)(void *, void *);
RE_SELFTEST(0x004eaa60, "MenuEngine_DrawOuterFrameBorders", 200)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x1a0);   // highest field read: sprites[1]+0x24 @+0x190
    st.fill(e, 0x1a0);
    *(int16_t *)(e + 0x08) = (int16_t)st.range(0, 0xffff);   // menuW (MOVSX at 0x004eaa66)
    *(int16_t *)(e + 0x0a) = (int16_t)st.range(0, 0xffff);   // menuH
    uint8_t *dstf = (uint8_t *)st.buf(1, 0x10);
    *(uint32_t *)dstf = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                             : st_surf_vtbl_ok);
    *(volatile uint8_t *)0x005b7fe4 = 0;        // hardware path: only dst vtable entered
    st.call<DrawBorders_t>(e, dstf);
}

// 0x004ea8f0: thiscall(self=MenuEngine), RET 0, returns AL. g_GameMode (byte
// 0x005ba2dc) == 8 or 2 -> MOV AL,1, RET (0x004eaa4c; upper EAX keeps the mode byte,
// not observable through AL). Else four __ftol (CALL 0x005283d0) chops of the iris
// floats into irisRect +0x48..+0x54: left clamped >=0 (store then 0-overwrite,
// 0x004ea914-1c), right clamped <= MOVSX word [0x005b75e0] (0x004ea92b-36), top >=0
// (0x004ea941-48), bottom <= MOVSX word [0x005b7834] (0x004ea95a-65). Then
// ++[+0x14]; (post-INC value) >= 10 -> copy frameRect +0x58 into +0x48, ONE blt
// (dst = [0x005fe230] backbuffer vtbl+0x14, src = [+0x128], srcRect = frameSrcRect
// +0x68) and RET 1 (0x004ea976-0x004ea9d5); else the same blt through irisRect then
// (x87expr THIS session) +0x2c = +0x2c - +0x28; +0x34 = +0x30 + +0x34; +0x3c =
// +0x3c - +0x38; +0x44 = +0x40 + +0x44 (each a single FSTP dword) and AL=0.
// 1/4 of the iris/step float slots get a RAW random dword (often NaN/inf/huge):
// the rebuild was fixed (session 386) to x87_ftol, whose FISTP-qword-low-dword
// contract makes NaN/inf chop to 0 exactly like the original 0x005283d0 (the old
// bare C (int) cast gave 0x80000000 - case 1 of the first run showed it).
typedef uint8_t (__attribute__((thiscall)) *IrisOpen_t)(void *);
RE_SELFTEST(0x004ea8f0, "MenuEngine_AnimateMenuIrisOpen", 300)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x140);   // highest field: +0x128 work surface
    st.fill(e, 0x140);
    uint8_t *bb = (uint8_t *)st.buf(1, 0x10);   // fake back buffer (dst of the Blt)
    *(uint32_t *)bb = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                           : st_surf_vtbl_ok);
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)bb;
    // M145-12 (session 591), row TRUE both halves:
    // (1) g_bSoftwareBlit_5b7fe4 was pinned 0 - the two CALL 0x00502220 legs
    // (0x004ea996-0x004ea9b2 in the >=10 frame leg, 0x004ea9df-0x004ea9f7 in the
    // <10 step leg) never ran. Now 1/4 of the cases take them. ASM re-read THIS
    // session: both sites hand Surface_SoftwareBlit ECX=[self+0x128] (work
    // surface), EDX=self+0x68 (rect A) and PUSH (backbuffer, self+0x48 = irisRect,
    // 1). Its FIRST guard (0x00502220 prologue: param_2[2]-param_2[0] vs
    // param_4[2]-param_4[0], then the height pair) returns 0 through the empty
    // NullSub_0x00403f60 (Ghidra: bare RET) BEFORE any vtable use - so pinning
    // +0x68..0x74 (rect A) to sizes the clamped irisRect can never equal
    // (width/height <= 32767 after the >=0 / <=MOVSX-word clamps at
    // 0x004ea918/34/46/63) arms the call-site legs with zero surface-state risk.
    // The interior of Surface_SoftwareBlit stays undriven (GetSurfaceDesc chain ->
    // Explore_FatalErrorExit on any failure: same cap as st_font.cpp:944).
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)(st.range(0, 3) == 0 ? 1 : 0);
    *(int32_t *)(e + 0x68) = 0;                 // rect A left/top
    *(int32_t *)(e + 0x6c) = 0;
    *(int32_t *)(e + 0x70) = 0x7FFFFFFF;        // width  no clamped iris can reach
    *(int32_t *)(e + 0x74) = 0x7FFFFFFE;        // height  (also never equal)
    *(volatile uint8_t *)0x005ba2dc = (uint8_t)(st.range(0, 3) ? st.range(0, 7)
                                         : (st.range(0, 1) ? 2 : 8));
    *(volatile int16_t *)0x005b75e0 = (int16_t)st.range(0, 0xffff);  // screen w (MOVSX word)
    *(volatile int16_t *)0x005b7834 = (int16_t)st.range(0, 0xffff);  // screen h
    // (2) the old body stored the INT s/v as raw bits ((uint32_t)s), so the
    // step/iris floats were denormal garbage and only the NaN/inf chop leg met
    // the x87_ftol contract. Now the fields hold REAL floats (one uint32_t store
    // view, bits via memcpy - no type-punned lvalues), and 1/4 keep the raw
    // random pattern on purpose (x87_ftol FISTP-qword-low-dword == original
    // 0x005283d0, session-386 fix; the bare (int) cast gave 0x80000000 there).
    // steps at +0x28/0x30/0x38/0x40, iris at +0x2c/0x34/0x3c/0x44 (stride 8 pairs)
    for (int i = 0; i < 4; i++) {
        float fs = (float)((int32_t)st.range(0, 800) - 400);
        float fv = (float)((int32_t)st.range(0, 4000) - 1500);
        uint32_t sb, vb;
        memcpy(&sb, &fs, 4); memcpy(&vb, &fv, 4);
        if (st.range(0, 3) == 0) sb = st.rand();   // raw pattern arm
        if (st.range(0, 3) == 0) vb = st.rand();
        *(uint32_t *)(e + 0x28 + i * 8) = sb;
        *(uint32_t *)(e + 0x2c + i * 8) = vb;
    }
    *(int32_t *)(e + 0x14) = (int32_t)st.range(0, 12) - 1;   // irisCounter (pre-incremented)
    st.ret(st.call<IrisOpen_t>(e));
}

// ---------------------------------------------------------------------------
// 136i chunk 1, batch B: the projectile chain and the options key-capture.
// ---------------------------------------------------------------------------

// 0x004e4920: fastcall-style (first chain node in ECX, 004e4920 TEST ECX,ECX /
// JZ RET), RET 0. Loop 0x004e4924: PUSH 0 / CALL Proj_DeactivateAndReturnToPool
// 0x00466590 / ECX=EAX / repeat while EAX!=0 (0x004e492b-2f). The callee (runs
// as ORIGINAL code on both sides, its own rebuild is not hooked in the harness)
// walks [0x00574c80] fortress list (set 0), calls CScriptVM_ClearProjectile-
// References 0x004bad50 with ECX = [0x005bdeac] (NO NULL guard: reads +0x110/
// +0x114 vs self, then array [VM+0xe4] with count [VM+0xe8] > 0 - faked), walks
// [0x005acc40] (set 0), and Proj_NetUnregister 0x00419f80 returns at once when
// g_NetSession_574644 == 0. Then the pool move (0x004665ea ff): EAX = old
// [node+0] (next, the loop's walk value), prev=[node+4] unlink, node+0xc =
// free-head POINTER: *freeHead becomes node, node prev = freeHead, next->prev
// = node. Head slots live in st.buf (stable addresses, content compared).
typedef void (__attribute__((fastcall)) *DestroyChain_t)(void *);
RE_SELFTEST(0x004e4920, "Projectile_DestroyChain", 150)
{
    uint8_t *vm = (uint8_t *)st.buf(0, 0x120);
    st.fill(vm, 0x120);
    uint32_t *refArr = (uint32_t *)st.buf(1, 8 * 4);
    st.fill(refArr, 8 * 4);
    uint8_t *nodes = (uint8_t *)st.buf(2, 3 * 0x28);
    st.fill(nodes, 3 * 0x28);
    uint32_t *pool = (uint32_t *)st.buf(3, 2 * 4);
    pool[0] = pool[1] = 0;
    int n = (int)st.range(0, 3);                       // chain length 0..3
    for (int i = 0; i < 3; i++) {
        uint8_t *nd = nodes + i * 0x28;
        *(uint32_t *)(nd + 0x00) =                     // next
            (i < n - 1) ? (uint32_t)(uintptr_t)(nodes + (i + 1) * 0x28) : 0;
        *(uint32_t *)(nd + 0x04) =                     // prev
            (i && i < n) ? (uint32_t)(uintptr_t)(nodes + (i - 1) * 0x28) : 0;
        *(uint32_t *)(nd + 0x0c) = (uint32_t)(uintptr_t)&pool[i ? 1 : 0]; // freeHead
    }
    int cnt = (int)st.range(0, 4);
    *(int32_t *)(vm + 0xe8) = cnt;                     // ClearProjectileReferences count
    *(uint32_t *)(vm + 0xe4) = (uint32_t)(uintptr_t)refArr;
    for (int i = 0; i < 8; i++)
        if (st.range(0, 3) == 0)
            refArr[i] = (uint32_t)(uintptr_t)(nodes + (int)st.range(0, 2) * 0x28);
    *(uint32_t *)(vm + 0x110) = st.range(0, 3) ? 0 : (uint32_t)(uintptr_t)(nodes + 0x28);
    *(uint32_t *)(vm + 0x114) = st.range(0, 3) ? 0 : (uint32_t)(uintptr_t)(nodes + 0x50);
    *(volatile uint32_t *)0x00574c80 = 0;              // fortress list
    *(volatile uint32_t *)0x005acc40 = 0;              // projectile active list A
    *(volatile uint32_t *)0x00574644 = 0;              // net session -> unregister no-op
    *(volatile uint32_t *)0x005bdeac = (uint32_t)(uintptr_t)vm;
    if (n == 0)
        st.call<DestroyChain_t>((void *)0);
    else
        st.call<DestroyChain_t>(nodes);
}

// 0x004e8eb0: cdecl(void), RET, EAX 0/1 (0x004e907d / 0x004e9089). Gates in asm
// order: [0x005ef31c]==0 -> 0 (0x004e8ebf); [0x005ef320]==0 -> new 0x28 +
// CTooltipBox_Ctor 0x005047d0 (NOT driven: the ctor needs a live font manager
// 0x005b7e50 + QuickSurfaceCreate; the body pre-arms the tooltip instead);
// CTooltipBox_Render 0x00504b40 with g_bSoftwareBlit=0 goes through the
// [0x005fe230] vtable slot +0x1c only (0x00504b52 call, result ignored);
// FK_PopKey 0x004e0a80 pops (key,flags) pairs from the 0x5ee2a8 ring driven by
// the 0x5ee090/0x5ee094 byte indices; valid==0 -> RET 0 (0x004e8f2d). Modifier
// re-pops: key 0x10 (0x004e8f3a), 0x12 (0x004e8f57), 0x11 (0x004e8f74), and
// 0x0d re-pops then forces 0x0d unless the popped key is 0x5f (0x004e8fab-0x00
// 4e8fb2). key==0x1b skips bind+cue (0x004e8fb9 JZ 0x004e904c). Else
// bindable = byte[g_KeyNames_56bc4c + (key&0xff)*8] (.rdata, 0x004e8fc8):
// bindable -> mapIdx = byte[g_KeySlotToMapIdx_56bbce + [wgt+0x60]],
// byte[mapIdx+0x005ef1d8] = key stored BEFORE the dedupe walk of the 27-entry
// .rdata list at 0x56bc28 that zeroes every OTHER list slot holding the same
// key (0x004e8ff9-0x004e901a); cue = gamede==5 ? 0 : 0x9c, unbindable ->
// gamede==5 ? 1 : 0x9d (0x004e901c-0x004e903e); SoundPlayChannel 0x005220f0
// (early-returns on the all-0xFFFF channel table). Then MenuPage_InvokeAll-
// CallbacksRecursive 0x004f3ee0 (NO NULL guard on [0x005ef318]: fake page
// chain +0x18 next, widget head +0x20 whose vtable slot +0x18 callback is the
// stub clearing 0x5ef320, so the fake tooltip is never Mem_Free-ed); the tail
// clears 0x005ef31c, and with a REAL heap tooltip (allocated in the body via
// the original operator new 0x00523420, freed by the original 0x00523220 after
// CTooltipBox_Destruct 0x00504b20 - tip+0x24=0 skips its surface Release) the
// dtor+free path runs too. Final [0x005ef320] = 0 either way (0x004e9077).
static void __attribute__((thiscall)) st_stub_pagecb_clear_tip(void *w)
{ (void)w; *(volatile uint32_t *)0x005ef320 = 0; }
static void *st_wgt_vtbl_clear[8] = { (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_pagecb_clear_tip, (void *)&st_stub_zero };
typedef int (__attribute__((cdecl)) *OptKeyCap_t)(void);
RE_SELFTEST(0x004e8eb0, "OptionsMenu_UpdateKeybindCapture", 36)
{
    uint8_t *wgt = (uint8_t *)st.buf(0, 0x64);   // key-capture widget (+0x60 keySlot)
    st.fill(wgt, 0x64);
    uint8_t *tip = (uint8_t *)st.buf(1, 0x28);   // fake tooltip (only arms without free)
    uint8_t *pages = (uint8_t *)st.buf(2, 2 * 0x30);
    st.fill(pages, 2 * 0x30);
    uint8_t *snd = (uint8_t *)st.buf(3, 0x398);
    uint8_t *chan = (uint8_t *)st.buf(4, 0x1200);  // channel table, 0x1c/entry
    uint8_t *bb = (uint8_t *)st.buf(5, 0x10);      // fake back buffer surface
    uint8_t *cbw = (uint8_t *)st.buf(6, 0x10);     // page widget whose callback clears tip
    st.fill(snd, 0x398);
    for (int i = 0; i < 0x1200; i += 2) *(uint16_t *)(chan + i) = 0xFFFF;  // *psVar1 == -1 exit
    *(uint32_t *)bb = (uint32_t)(uintptr_t)st_surf_vtbl_ok;                // +0x1c draw stub
    *(uint32_t *)cbw = (uint32_t)(uintptr_t)st_wgt_vtbl_clear;             // +0x18 slot 6
    *(uint32_t *)(snd + 0x394) = (uint32_t)(uintptr_t)chan;

    int arm = (int)st.range(0, 3);               // 0 widget-null, 1 invalid key,
                                                 // 2 full path + fake tip (callback clears
                                                 // 0x5ef320 so the tail skips dtor+free),
                                                 // 3 full path + REAL heap tooltip (dtor+free runs)
    // queue pairs (key,flags); up to 4 pops. Arm 3 always has valid != 0 (else the heap
    // pointer survives in the compared global 0x005ef320 across runs).
    static const uint8_t keys[] = { 0x1b, 0x10, 0x11, 0x12, 0x0d, 0x5f, 0x41, 0x20 };
    uint8_t *q = (uint8_t *)&g_KeyQueue_5ee2a8;
    st.fill(q, 0x100);
    int npop = arm == 3 ? (int)st.range(1, 4) : (int)st.range(0, 4);
    for (int i = 0; i < npop; i++) {
        q[i * 2] = st.range(0, 1) ? keys[(int)st.range(0, 7)] : (uint8_t)st.rand();
        q[i * 2 + 1] = (uint8_t)(arm == 1 && i == 0 ? 0 : 1);
    }
    g_KeyQueueRead_5ee090 = 0;
    g_KeyQueueWrite_5ee094 = (uint8_t)(npop * 2);

    for (int i = 0; i < 0x40; i++)               // editable keymap (pre-pollute)
        *(volatile uint8_t *)(0x005ef1d8 + i) = (uint8_t)st.range(0, 0xff);
    *(volatile uint8_t *)0x005ba2dc = (uint8_t)(st.range(0, 1) ? 5 : st.range(0, 8));
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)bb;
    g_bSoftwareBlit_5b7fe4 = 0;
    g_SoundMgr_5b78c8 = (SoundManager *)snd;

    int tipOnHeap = 0;
    if (arm == 3) {                              // real heap block: new/original, free/original
        typedef void *(__attribute__((cdecl)) *NewFn_t)(int);
        void *hp = ((NewFn_t)(void *)0x00523420)(0x28);
        if (hp != 0) {
            *(uint32_t *)((uint8_t *)hp + 0x14) = (uint32_t)st.range(0, 1200);
            *(uint32_t *)((uint8_t *)hp + 0x18) = (uint32_t)st.range(0, 900);
            *(uint32_t *)((uint8_t *)hp + 0x24) = 0;   // dtor skips surface Release
            g_TooltipBox = (CTooltipBox *)hp;
            tipOnHeap = 1;
        } else {
            arm = 2;                             // out of heap: degrade to the fake arm
        }
    }
    if (arm != 3) g_TooltipBox = (CTooltipBox *)tip;   // st.buf tip: stable in the .data compare

    // Page chain for 0x004f3ee0 (no NULL guard): +0x18 next, +0x20 widget head.
    // With a FAKE tip on a full path the callback stub must clear 0x005ef320 first,
    // or the tail would Mem_Free an st.buf pointer (heap-inconsistent on both sides).
    *(volatile uint32_t *)(pages + 0x18) = st.range(0, 1) ? (uint32_t)(uintptr_t)(pages + 0x30) : 0;
    *(volatile uint32_t *)(pages + 0x30 + 0x18) = 0;
    if (arm == 2) {
        *(volatile uint32_t *)(pages + 0x20) = (uint32_t)(uintptr_t)cbw;
        *(volatile uint32_t *)(pages + 0x30 + 0x20) = (uint32_t)(uintptr_t)cbw;
    } else {
        *(volatile uint32_t *)(pages + 0x20) = 0;
        *(volatile uint32_t *)(pages + 0x30 + 0x20) = 0;
    }
    g_pOptionsPage_5ef318 = (void *)pages;

    g_pKeyCaptureWidget_5ef31c = arm == 0 ? (KeyBindWidget *)0 : (KeyBindWidget *)wgt;
    (void)tipOnHeap;
    st.ignore(0x0056f920, 0x400);   // SmartHeap control block (arm 3 new/free pair, Q52)
    st.ret(st.call<OptKeyCap_t>());
}

// ---------------------------------------------------------------------------
// 136i chunk 2 (session 387): edge/corner ornaments and the sliding-door steps.
// ---------------------------------------------------------------------------

// 0x004eac00: thiscall(self=MenuEngine, [ESP+4]=dst surface), RET 4 (c20400 at
// 0x004ead81/0x004ead9f - the RET 4 form, no EAX of interest). sprites[4]
// (w +0x244, h +0x248, src surface +0x220, rcSrc +0x234) blted left then
// mirrored right (fx.dwDDFX +0xac = 2, flags 0x1008800); sprites[3] (w +0x208,
// h +0x20c, +0x1e4, +0x1f8) top then bottom (fx +0xac = 4). All rect math into
// drawRect +0x98..0xa4 (left/top/right/bottom dwords), menuW/H = MOVSX words
// +0x8/+0xa (0x004eac12, 0x004eac7e, 0x004eace5, 0x004ead3f). With
// g_bSoftwareBlit (0x005b7fe4) = 0 each blt is dst->vtbl+0x14 Blt(dst, +0x98,
// srcSurf, rcSrc, 0x1008000 or 0x1008800, 0 or &fx +0xa8); returns ignored.
// The software path (0x00502220 Surface_SoftwareBlit, a real blit) is driven to
// its FIRST guard only (M145-13 below); its interior stays the headless cap.
typedef void (__attribute__((thiscall)) *DrawEdgeOrn_t)(void *, void *);
RE_SELFTEST(0x004eac00, "MenuEngine_DrawCenterEdgeOrnaments", 200)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x24c);   // highest field read: sprites[4].h @+0x248
    st.fill(e, 0x24c);
    uint8_t *dstf = (uint8_t *)st.buf(1, 0x10);
    *(uint32_t *)dstf = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                             : st_surf_vtbl_ok);
    // M145-13 (session 592), row TRUE: g_bSoftwareBlit_5b7fe4 was pinned 0, so the
    // four CALL 0x00502220 legs (0x004eac5d, 0x004eacb3, 0x004ead22, 0x004ead78)
    // never ran. 1/4 of the cases now take them, session-591 recipe: the pin below
    // makes Surface_SoftwareBlit's FIRST guard (dstW != srcW, prologue 0x0050222c;
    // rebuild image_util.cpp:1211 seen THIS session) return 0 through
    // NullSub_00403f60 BEFORE any surface vtable use. The drawRect (+0x98) width
    // each blt computes is exactly the sprite w (+0x244 sprites[4], +0x208
    // sprites[3]; Ghidra/asm +0xa0 = +0x98 + w), so pinning rcSrc one pixel
    // narrower (right 63 vs w 64; 51 vs 52) guarantees the width mismatch on all
    // four legs for every random menuW/H. The 0x00502220 interior (GetSurfaceDesc
    // chain) stays a documented cap (st_menu.cpp:572, st_font.cpp:944 precedent).
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)(st.range(0, 3) == 0 ? 1 : 0);
    *(int32_t *)(e + 0x244) = 64;  *(int32_t *)(e + 0x248) = 48;   // sprites[4] w/h
    *(int32_t *)(e + 0x234) = 0;   *(int32_t *)(e + 0x238) = 0;    // rcSrc +0x234
    *(int32_t *)(e + 0x23c) = 63;  *(int32_t *)(e + 0x240) = 47;
    *(int32_t *)(e + 0x208) = 52;  *(int32_t *)(e + 0x20c) = 36;   // sprites[3] w/h
    *(int32_t *)(e + 0x1f8) = 0;   *(int32_t *)(e + 0x1fc) = 0;    // rcSrc +0x1f8
    *(int32_t *)(e + 0x200) = 51;  *(int32_t *)(e + 0x204) = 35;
    st.call<DrawEdgeOrn_t>(e, dstf);
}

// 0x004eadb0: thiscall(self, [ESP+4]=dst), RET 4 (c20400 at 0x004eaf10/0x004eaf32).
// Four corners from sprites[2] (w +0x1cc, h +0x1d0, src surface +0x1a8, rcSrc
// +0x1bc): TL rect (0,0,w,h) with fx not written yet; TR: +0x98 = menuW - w,
// +0xa0 = menuW, fx +0xac = 2; BR: +0x9c = menuH - h, +0xa4 = menuH, fx +0xac = 6;
// BL: +0x98 = 0, +0xa0 = w, fx +0xac = 4 (0x004eae24-0x004eaee8). Same dst-vtable
// Blt shape, flags 0x1008000 (TL) / 0x1008800 + &fx (+0xa8) for the mirrors.
typedef void (__attribute__((thiscall)) *DrawCornerOrn_t)(void *, void *);
RE_SELFTEST(0x004eadb0, "MenuEngine_DrawOuterCornerOrnaments", 200)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x1d4);   // highest field read: sprites[2].h @+0x1d0
    st.fill(e, 0x1d4);
    uint8_t *dstf = (uint8_t *)st.buf(1, 0x10);
    *(uint32_t *)dstf = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                             : st_surf_vtbl_ok);
    *(volatile uint8_t *)0x005b7fe4 = 0;        // hardware path
    st.call<DrawCornerOrn_t>(e, dstf);
}

// 0x004eb070: thiscall(self=MenuEngine), RET 0, returns AL (0x004eb237 MOV AL,
// [ESP-0x5]; RET is plain c3 0x004eb245 with ADD ESP,8 - no stack args).
// (uint16)[self+0xc] != 10: x87expr THIS session - 004eb09d [+0x20] = [+0x18] +
// [+0x20], 004eb0a0 [+0x24] = [+0x1c] + [+0x24] (one FSTP rounding each, FXCH
// chains decoded), ++doorStep (MOV word [+0xc],AX 0x004eb099), AL=0. Step==10
// (0x004eb0a5): snap 004eb0dc [+0x24] = (menuH>>1) - int[+0x1cc] and 004eb0e5
// [+0x20] = (menuW>>1) - THE SAME width word [+0x1cc] (one FILD 0x004eb0ad
// feeds both subtractions, FSUB ST0,ST1), 4x CAnimatedSprite_RestoreBackground
// 0x00503cb0 on the bars (this = self+0x688/0x6e8/0x748/0x7a8 in place, target
// = [self+0x128], page 0; original callee, guards read bar fields inside the
// buffer, HW path = target vtable +0x14 stub), doorStep = 0, AL=1. BOTH arms
// then FLD dword +0x20/+0x24 and chop them with __ftol 0x005283d0 (0x004eb124
// label), and place the 8 panels (0x004eb136-0x004eb237): doors[0]/[1]/[4]/[5]
// rect +0x4/+0xc from panel +0x24, doors[2]/[3]/[6]/[7] rect +0x8/+0x10 from
// +0x28, hw/hh = 16-bit SAR+MOVSX halves of menuW/H. Speed/offset float slots
// (one uint32 view, union-built values) get a raw dword pattern 1/4: |off| >=
// 2^31 is where a bare (int)float (CVTTSS2SI -> 0x80000000) and __ftol (low
// dword of the int64 chop) differ, which forced the x87_ftol body fix.
typedef uint8_t (__attribute__((thiscall)) *StepDoors_t)(void *);
RE_SELFTEST(0x004eb070, "MenuEngine_StepSlidingDoorsOpen", 200)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x808);   // bars end at +0x688 + 4*0x60
    st.fill(e, 0x808);
    uint8_t *panels = (uint8_t *)st.buf(1, 8 * 0x40);
    st.fill(panels, 8 * 0x40);
    static const int po[8] = {0x38c, 0x3ec, 0x44c, 0x4ac, 0x50c, 0x56c, 0x5cc, 0x62c};
    for (int i = 0; i < 8; i++)
        *(uint32_t *)(e + po[i]) = (uint32_t)(uintptr_t)(panels + i * 0x40);
    uint8_t *ws = (uint8_t *)st.buf(2, 0x10);   // fake work surface [self+0x128]
    *(uint32_t *)ws = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                           : st_surf_vtbl_ok);
    *(uint32_t *)(e + 0x128) = (uint32_t)(uintptr_t)ws;
    *(volatile uint8_t *)0x005b7fe4 = 0;        // bar restores: HW Blt stub
    *(uint16_t *)(e + 0x0c) = st.range(0, 3) ? (uint16_t)st.range(0, 9) : 10;
    union { float f; uint32_t u; } fc;          // speeds +0x18/+0x1c, offs +0x20/+0x24
    for (int i = 0; i < 4; i++) {
        if (st.range(0, 3) == 0) fc.u = (uint32_t)st.rand();   // NaN/inf/huge arm
        else { fc.f = (float)((int32_t)st.range(0, 40000) - 20000); }
        *(uint32_t *)(e + 0x18 + i * 4) = fc.u;
    }
    st.ret(st.call<StepDoors_t>(e));
}

// 0x004eb250: thiscall(self), RET 0 (c3 0x004eb39d sliding / 0x004eb3ee done),
// returns AL. step != 10: x87expr THIS session - 004eb270 [+0x20] = ([+0x20] -
// [+0x18]) FST (the real80 difference STAYS in the register), 004eb279 slot =
// ([+0x24] - [+0x1c]) FST (rounded spill), 004eb27d [+0x24] = same value FSTP.
// First __ftol 0x004eb280 chops the UNROUNDED x difference from the FPU stack;
// second 0x004eb285 FLD dword [ESP-0x4] (the rounded spill) then chops. ++step
// (0x004eb26c), same panel placement tail (0x004eb290-0x004eb395), AL=0.
// step == 10 (0x004eb39e): MenuEngine_ResetSlidingDoorPositions 0x004eaf40
// (original callee, writes the same 8 panels), 4x 0x00503cb0 on the bars,
// step=0 (0x004eb3e3), AL=1 (0x004eb3ea). Same float-slot arms as the Open
// test; the body models the register/spill split with `ld xd` + `float
// ydSpill` + x87_ftol on both chops (fixed this session).
typedef uint8_t (__attribute__((thiscall)) *StepDoorsClose_t)(void *);
RE_SELFTEST(0x004eb250, "MenuEngine_StepSlidingDoorsClose", 200)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x808);
    st.fill(e, 0x808);
    uint8_t *panels = (uint8_t *)st.buf(1, 8 * 0x40);
    st.fill(panels, 8 * 0x40);
    static const int po[8] = {0x38c, 0x3ec, 0x44c, 0x4ac, 0x50c, 0x56c, 0x5cc, 0x62c};
    for (int i = 0; i < 8; i++)
        *(uint32_t *)(e + po[i]) = (uint32_t)(uintptr_t)(panels + i * 0x40);
    uint8_t *ws = (uint8_t *)st.buf(2, 0x10);
    *(uint32_t *)ws = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                           : st_surf_vtbl_ok);
    *(uint32_t *)(e + 0x128) = (uint32_t)(uintptr_t)ws;
    *(volatile uint8_t *)0x005b7fe4 = 0;
    *(uint16_t *)(e + 0x0c) = st.range(0, 3) ? (uint16_t)st.range(0, 9) : 10;
    union { float f; uint32_t u; } fc;
    for (int i = 0; i < 4; i++) {
        if (st.range(0, 3) == 0) fc.u = (uint32_t)st.rand();
        else { fc.f = (float)((int32_t)st.range(0, 40000) - 20000); }
        *(uint32_t *)(e + 0x18 + i * 4) = fc.u;
    }
    st.ret(st.call<StepDoorsClose_t>(e));
}

// 0x004eb700: thiscall(self, [ESP+4]=dst surface), RET 4 (c20400 0x004eb997).
// PARTIAL test (see the undrivable arms below). Driven, in asm order:
//  box-head free loop +0x120 skipped by setting [self+0x120] = 0 (freeing st.buf
//  nodes is heap-inconsistent);
//  +0x004eb755 [self+0xa8] = 0x64 (fx.dwSize) and the bpp arm: word [0x005bb3fc]
//  == 0x10 -> [self+0xf8] = ConvertColor1555ToNative16Bit(0x3e0) & 0xffff via
//  original 0x00500d80, else [self+0xf8] = 0 (0x004eb75b-0x004eb77c);
//  g_bSoftwareBlit = 0 -> fill = dst->vtbl+0x14 Blt(dst, 0x5b9e60, 0, 0,
//  0x1000400, &fx +0xa8) stub (0x004eb7a3-0x004eb7b7);
//  page walk: [self+0x10c] = g_MenuPageRoot (0x005b7bd8), [0x005b783c] = 0, then
//  (signed byte [self+3]) walks of +0x18 (0x004eb7cc-0x004eb7f3; chain is 6
//  nodes so reopenFlag <= 4 never walks into NULL);
//  widget walk: EDI = [page+0x20], per widget CALL [EDX] slot 0 (PUSH dst, ECX =
//  widget: MSVC thiscall, callee pops 4 - stub is stdcall(dst)), type byte +5
//  forced OUTSIDE 3..10, next +0x3c (0x004eb806-0x004eb8ef).
// (M145-42: the event loop 0x004eb8f5-0x004eb98e is NOW driven with ONE
// popup - arm comment above the stub; with a second popup the 1998 loop faults
// at 0x004eb92a (MOV [0+0x34]), that arm stays for the in-game A/B.)
// M143r-5 (review 1126 blind row): the two other big legs are NOW driven.
//  (1) the box-head free loop 0x004eb70b-0x004eb74d - asm read this session:
//      MOV EAX,[ESI+0x120]; while (EAX) { ECX=[EAX+0x10]; [ESI+0x120]=ECX;
//      if (ECX) [ECX+0x14]=[EAX+0x14]; if ([EAX+0x14]) [[EAX+0x14]+0x10]=ECX;
//      PUSH EAX; CALL 0x00523220; ADD ESP,4 } -> nodes are 0x18 bytes with
//      +0x10 next / +0x14 prev. They must be HEAP (0x005230f0): freeing an
//      st.buf address corrupts the pool. e+0x124 stays 0 so no heap pointer
//      survives in the compared buffer (the loop never writes +0x124).
//  (2) the box-alloc block 0x004eb838-0x004eb8e8: widget type byte +5 in
//      3..10 -> operator new 0x00523420 0x18 B, rect from widget +0x28/+0x2c/
//      +0x30/+0x34 (x-2, y-2, x+2+w, y+2+h), head [e+0x120] / tail [e+0x124].
//      The node pointer is copied out (rect dwords observed) and both list
//      cells zeroed before the buffers are compared (Q52 heap-pointer class);
//      the leaked nodes need the documented CRT-stdio ignore (0x0056f920).
//  (3) g_bSoftwareBlit_5b7fe4 != 0 (0x004eb782-0x004eb79c): the fill goes
//      through SoftwareFillSurfaceRect 0x00502580 with ECX = dst, EAX =
//      [self+0xf8] color, EDX = 0x005b9e60 instead of dst->vtbl+0x14 Blt.
//      The dst surface now uses a RECORDING mock (the shared st_surf_vtbl_*
//      row puts st_stub_zero - one-arg, RET 4 - in every other slot, so a
//      GetSurfaceDesc call through +0x58 (two args, RET 8) would have
//      unbalanced the stack: the W11-class fixture bug). Its GetSurfaceDesc
//      fills the 0x6c descriptor with 0xAA and only dwSize/height/width/pitch,
//      so the 1998 helper fails its pixel-format test (neither 8 nor 0x10),
//      calls the empty NullSub_0x00403f60 and returns 0 - a clean leg whose
//      +0x58 call the log records.
#define ST_MNU_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0) // crt_malloc thunk
static uint32_t g_fillLog[24];
static int g_fillN;
static void fillLog(uint32_t v)
{
    if (g_fillN < 24)
        g_fillLog[g_fillN++] = v;
}
static uint32_t __attribute__((stdcall)) st4eb_Blt(void *s, void *ck, void *a, void *b,
                                                   uint32_t flags, void *fx)
{ fillLog(0x0014u); fillLog((uint32_t)(uintptr_t)ck); fillLog((uint32_t)(uintptr_t)fx);
  fillLog(flags); return 0; }
static uint32_t __attribute__((stdcall)) st4eb_GetDesc(void *s, void *desc)
{
    fillLog(0x0058u);
    memset(desc, 0xAA, 0x6c);
    *(uint32_t *)((uint8_t *)desc + 0x00) = 0x6c;   // dwSize
    *(uint32_t *)((uint8_t *)desc + 0x08) = 480;    // height
    *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;    // width
    *(uint32_t *)((uint8_t *)desc + 0x10) = 1280;   // pitch
    return 0;
}
static void *st4eb_vtbl[0x60 / 4];                  // +0x14 Blt, +0x58 GetSurfaceDesc
static void __attribute__((stdcall)) st_stub_wgt_slot0(void *dst) { (void)dst; }
static void *st_wgt_vtbl0[1] = { (void *)&st_stub_wgt_slot0 };
// M145-42 (review row 698, last claim): the popup event loop 0x004eb8f5-0x004eb98e.
// The loop is drivable for ONE popup ([popup+0x34] = 0): the walk 0x004eb910-0x004eb92f
// stops at once, the node is malloc'ed (0x005230f0, 0xc B: word 0xfffc, word 0,
// word 1, dword 0), stored at [popup+0x28] (chain empty), and 0x004eb97d CALL
// [vtbl+0xc] thiscall(popup, [e+0x12c]) with NO ADD ESP after -> the stub is
// stdcall(void *), RET 4. The tail CMP [e+0x80c] vs [e+0x808] (0x004eb98c) then
// exits. A SECOND popup faults at 0x004eb92a (MOV [0+0x34]: the loop's 1998 bug,
// the M036 reply kept it verbatim) - not armed; the draw log + event node bytes
// are the oracle.
static void __attribute__((stdcall)) st4eb_popDraw(void *surf)
{ fillLog(0x000Cu); fillLog((uint32_t)(uintptr_t)surf); }
static void *st4eb_popvtbl[4] = { 0, 0, 0, (void *)&st4eb_popDraw };  // slot +0x0c only
static uint8_t g_evtNode[12];
typedef void (__attribute__((thiscall)) *RenderWidgets_t)(void *, void *);
RE_SELFTEST(0x004eb700, "MenuEngine_RenderCurrentMenuPageWidgets", 200)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x810);   // +0x808/+0x80c event chain
    st.fill(e, 0x810);
    st.ignore(0x0056f920, 0x400);               // leaked box nodes (Q92 class)
    g_fillN = 0;
    memset(g_fillLog, 0, sizeof g_fillLog);
    memset(g_evtNode, 0, sizeof g_evtNode);
    st4eb_vtbl[0x14 / 4] = (void *)&st4eb_Blt;
    st4eb_vtbl[0x58 / 4] = (void *)&st4eb_GetDesc;
    *(uint32_t *)(e + 0x808) = 0;               // event list empty (no heap malloc)
    *(uint32_t *)(e + 0x124) = 0;               // box tail: no stale heap pointer
    e[3] = (uint8_t)(unsigned int)st.range(0, 4);          // reopenFlag (signed)
    // M145-42: the popup arm reuses the reopenFlag draw (e[3] == 4, 1 case in 5)
    // instead of a new st.range draw - an extra draw shifts the per-case stream and
    // drifts the shared chunk heap for later tests (142-fix-6 lesson).
    uint8_t *pop = 0;
    if (e[3] == 4) {
        pop = (uint8_t *)st.buf(4, 0x40);
        st.fill(pop, 0x40);
        *(uint32_t *)(pop + 0x00) = (uint32_t)(uintptr_t)st4eb_popvtbl;
        *(uint32_t *)(pop + 0x28) = 0;          // empty event chain (store arm)
        *(uint32_t *)(pop + 0x34) = 0;          // single popup: loop runs once
        *(uint32_t *)(e + 0x808) = (uint32_t)(uintptr_t)pop;
    }
    // (1) pre-seeded heap box list, unlinked and freed by the head loop
    int boxSeed = (int)st.range(0, 1);
    *(uint32_t *)(e + 0x120) = 0;
    if (boxSeed) {
        uint8_t *n1 = (uint8_t *)ST_MNU_MALLOC(0x18), *n2 = (uint8_t *)ST_MNU_MALLOC(0x18);
        memset(n1, 0, 0x18); memset(n2, 0, 0x18);
        *(uint32_t *)(n1 + 0x10) = (uint32_t)(uintptr_t)n2;   // n1 next = n2
        *(uint32_t *)(n2 + 0x14) = (uint32_t)(uintptr_t)n1;   // n2 prev = n1
        *(uint32_t *)(e + 0x120) = (uint32_t)(uintptr_t)n1;
    }
    // (3) software-blit fill leg 1 case in 3
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)(st.range(0, 2) == 0 ? 1 : 0);
    uint8_t *dstf = (uint8_t *)st.buf(1, 0x10);
    *(uint32_t *)dstf = (uint32_t)(uintptr_t)st4eb_vtbl;
    uint8_t *pages = (uint8_t *)st.buf(2, 6 * 0x28);       // +0x18 next, +0x20 head
    st.fill(pages, 6 * 0x28);
    for (int i = 0; i < 6; i++)
        *(uint32_t *)(pages + i * 0x28 + 0x18) =
            (i == 5) ? 0 : (uint32_t)(uintptr_t)(pages + (i + 1) * 0x28);
    uint8_t *wgts = (uint8_t *)st.buf(3, 3 * 0x40);        // +0 vtbl, +5 type, +0x3c next
    st.fill(wgts, 3 * 0x40);
    int n = (int)st.range(0, 3);                          // 0..3 widgets
    int boxAlloc = (int)st.range(0, 2);                   // 1 in 3 arms a box type
    for (int i = 0; i < 3; i++) {
        *(uint32_t *)(wgts + i * 0x40) = (uint32_t)(uintptr_t)st_wgt_vtbl0;
        *(uint32_t *)(wgts + i * 0x40 + 0x3c) =
            (i < n - 1) ? (uint32_t)(uintptr_t)(wgts + (i + 1) * 0x40) : 0;
        uint8_t t;
        if (boxAlloc == 0 && i == 0)
            t = (uint8_t)st.range(3, 10);                 // the box-alloc leg runs
        else
            t = st.range(0, 1) ? (uint8_t)st.range(0, 2) : (uint8_t)st.range(0xb, 0xff);
        *(uint8_t *)(wgts + i * 0x40 + 5) = t;
    }
    for (int i = 0; i < 6; i++)
        *(uint32_t *)(pages + i * 0x28 + 0x20) =
            st.range(0, 3) ? (uint32_t)(uintptr_t)wgts : 0;
    *(volatile uint16_t *)0x005bb3fc = (uint16_t)(st.range(0, 1) ? 0x10 : st.range(0, 0xffff));
    *(volatile uint32_t *)0x005b7bd8 = (uint32_t)(uintptr_t)pages;   // g_MenuPageRoot
    st.call<RenderWidgets_t>(e, dstf);
    // The box nodes the alloc block made (0x18 B each: 4 rect dwords then the
    // two link dwords). Copied out, then both list cells zeroed: a heap address
    // in a compared st.buf is the Q52 drift class, not a difference in the code.
    uint32_t nodeRec[16];
    memset(nodeRec, 0, sizeof nodeRec);
    uint8_t *nb = (uint8_t *)(uintptr_t)*(volatile uint32_t *)(e + 0x120);
    for (int i = 0; i < 4 && nb != 0; ++i) {
        uint8_t *nx = (uint8_t *)(uintptr_t)*(const uint32_t *)(nb + 0x10);
        memcpy(nodeRec + i * 6, nb, 0x18);
        nb = nx;
    }
    *(volatile uint32_t *)(e + 0x120) = 0;
    *(volatile uint32_t *)(e + 0x124) = 0;
    // M145-42: the popup run malloc'ed one 0xc event node into pop+0x28 (heap value,
    // Q52 class). The node content is fixed by 0x004eb93c-0x004eb949 (0xfffc / 0 / 1
    // / next = EBP = 0), so copy it out and zero the cell.
    if (pop) {
        uint8_t *nd = (uint8_t *)(uintptr_t)*(volatile uint32_t *)(pop + 0x28);
        if (nd)
            memcpy(g_evtNode, nd, 0xc);
        *(volatile uint32_t *)(pop + 0x28) = 0;
    }
    st.ret((uint32_t)*(volatile uint32_t *)(e + 0xa8));   // fx.dwSize = 0x64 (0x004eb755)
    st.ret((uint32_t)*(volatile uint32_t *)(e + 0xf8));   // native fill colour
    st.ret((uint32_t)*(volatile uint32_t *)(e + 0x10c));  // page walk end pointer
    st.ret((uint32_t)*(volatile uint32_t *)0x005b783c);   // walk counter [0x005b783c]
    st.ret(g_fillN);                                 // which fill leg called what
    st.ret_bytes(nodeRec, sizeof nodeRec);           // the new box nodes' rects
    st.ret_bytes(g_evtNode, sizeof g_evtNode);       // the popup event node (M145-42)
    st.ret_bytes(g_fillLog, sizeof g_fillLog);
    return;
}

// ---------------------------------------------------------------------------
// 136i chunk 3 (session 388): sound cue, clear-menu-background, force-redraw,
// input/popup processing.
// ---------------------------------------------------------------------------

// Fake sound manager for SoundPlayChannel 0x005220f0. Gates (asm 0x005220f0 read
// THIS session): arg==-1 (DI) -> return; channelTable [ESI+0x394] entry
// (stride 0x1c, soundIdx word at +0) == -1 -> return; g_SoundSfxVolIdx (dword
// 0x005ef064) == 0 -> return; g_SoundEnabled (dword 0x00544eac) == 0 -> return;
// entry byte +0x2 bit 0x10 set -> .rdata vol table [volIdx*4 + 0x56e988], FILD/
// FSUB/FMUL qword constants, pow chain 0x0052a540/0x0052a562 (pure x87: FYL2X
// helpers on .rdata/.bss state, NO clock/TLS -> deterministic), then
// SoundAccumulate 0x00522990 appends row (WORD id, left, right) at self+0x7b8 +
// count*0x18 and stores count+1 at +0x878 (both inside this buffer). The row id
// WORD makes WHICH channel id was actually passed observable.
static void st_arm_soundmgr(re_st_ctx &st, uint8_t *snd)
{
    uint8_t *chan = (uint8_t *)st.buf(7, 0x1200);          // 0x9c*0x1c = 0x11c0 fits
    for (int i = 0; i < 0x1200; i += 0x1c) {
        *(uint16_t *)(chan + i) = 0x1234;                  // soundIdx != -1
        chan[i + 2] = 0x10;                                // "played here" bit
    }
    *(uint32_t *)(snd + 0x394) = (uint32_t)(uintptr_t)chan;
    *(int32_t *)(snd + 0x878) = (int32_t)st.range(0, 4);   // append index
    g_SoundEnabled = 1;
    g_SoundSfxVolIdx = (int32_t)st.range(1, 12);           // .rdata vol table row
}

typedef void (__attribute__((thiscall)) *PlayCue_t)(void *, int, int);
// 0x004ec220: thiscall (ECX NEVER read, menu.cpp:5110), RET 8 (c20800 at
// 0x004ec239/257/26a/27d). g_GameMode (byte 0x005ba2dc) == 5 -> SoundPlayChannel
// (0x005220f0) with arg1 raw and RET (0x004ec22d-34); else SUB EAX,0 / JZ ->
// 0x9c (0x004ec273), DEC / JZ -> 0x9d (0x004ec260), DEC / JZ -> 0xa0 (0x004ec24d),
// else no call (JNZ 0x004ec27d). arg1 loaded from E+0x4 BEFORE the mode test
// (0x004ec227). Arm the manager fully (above) so the chosen id shows up as the
// row WORD at snd+0x7b8: mapping arms 0/1/2 -> 0x9c/0x9d/0xa0, other ids -> no
// row, mode-5 -> row = raw arg (0..0x7f or -1/-2, whose DI check bails with no
// row). ECX=0 is safe (never read on either side).
RE_SELFTEST(0x004ec220, "MenuEngine_PlayMenuSoundEffect", 240)
{
    uint8_t *snd = (uint8_t *)st.buf(0, 0x9A0);            // rows 0x7b8+4*0x18, count +0x878
    st.fill(snd, 0x9A0);
    st_arm_soundmgr(st, snd);
    g_SoundMgr_5b78c8 = (SoundManager *)snd;
    int mode5 = (int)st.range(0, 1);
    *(volatile uint8_t *)0x005ba2dc = (uint8_t)(mode5 ? 5 : (int)st.range(0, 3));
    int cue = (int)st.range(0, 5);
    int sound = cue == 0 ? 0 : cue == 1 ? 1 : cue == 2 ? 2
              : cue == 3 ? (int)st.range(3, 0x7f)
              : cue == 4 ? -1 : -2;
    st.call<PlayCue_t>((void *)0, sound, (int)st.rand());
}

// ---- fake surface for the software-fill arms (0x00502580) -----------------
// GetDesc +0x58 / Lock +0x64 / Unlock +0x80; desc +0x08=H, +0x0c=W, +0x10=pitch,
// +0x24=lpSurface, +0x54=bpp (same shape as the 0x00502580 test in
// st_image_util.cpp:144-172; the original fill returns 1 on that path and 0 only
// for bottom/right < 0 or bad desc bpp - a 0 makes 0x004eb9a0 call
// Explore_FatalErrorExit 0x004ad770, so every arm keeps the fill successful).
static uint8_t *st_fsPix;
static uint32_t st_fsH, st_fsW, st_fsPitch, st_fsBpp;
static uint32_t __attribute__((stdcall)) st_fs_getdesc(void *, void *desc)
{
    uint8_t *d = (uint8_t *)desc;
    *(uint32_t *)(d + 0x08) = st_fsH;
    *(uint32_t *)(d + 0x0c) = st_fsW;
    *(uint32_t *)(d + 0x10) = st_fsPitch;
    *(uint32_t *)(d + 0x54) = st_fsBpp;
    return 0;
}
static uint32_t __attribute__((stdcall)) st_fs_lock(void *, uint32_t, void *desc,
        uint32_t, uint32_t)
{
    *(uint8_t **)((uint8_t *)desc + 0x24) = st_fsPix;      // lpSurface
    return 0;
}
static uint32_t __attribute__((stdcall)) st_fs_unlock(void *, uint32_t) { return 0; }
static void *st_fs_vt[0x21] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    (void *)&st_fs_getdesc, 0,0,
    (void *)&st_fs_lock, 0,0,0,0,0,0,
    (void *)&st_fs_unlock,
};

typedef void (__attribute__((thiscall)) *ClearBorder_t)(void *);
// 0x004eb9a0: thiscall(self), plain RET (0x004ebaf7/0x004ebc01), no stack args,
// return value never used. g_bSoftwareBlit (0x005b7fe4) != 0 (0x004eb9af
// JZ->hw): five SoftwareFillSurfaceRect 0x00502580 fastcall(ECX=[self+0x128]
// workSurface, EDX=rect, PUSH colour, PUSH 0, RET 8); TEST EAX,EAX -> JZ
// Explore_FatalErrorExit 0x004ad770 on 0 (NEVER armed - see fixture note).
// First fill (0x004eb9e7) takes EDX=EBX=self+0x68 (frameSrcRect) - the screen
// w/h stores into the stack frame at 0x004eb9ce-e3 are DEAD stores (the pushed
// args are colour [ESI+0xe] and 0; the RECT arg is EDX). Colour: bpp word
// 0x005bb3fc == 0x10 -> ConvertColor1555ToNative16Bit(0) 0x00500d80 & 0xffff
// (0x004eb9fa-0x004eba14), else 1. Edge rects from frameSrcRect: left {l, t,
// l+2, b} (0x004eba1b-43), right {r-2, t, r, b} (0x004eba56-71), top {l, t,
// r, t+2} (0x004eba84-aa), bottom {l, b-2, r, b} (0x004ebabf-da): armed with
// right/bottom >= 4 so right-2 >= 2 > -1 (fill would return 0 and reach the
// fatal call). Hardware path (0x004ebaf8): workSurface vtable +0x14 Blt with
// fx = self+0xa8 (dwSize 0x64, +0xf8 = WORD [self+0xe] for the frame fill,
// then +0xf8 = SETNZ of bpp!=0x10, i.e. 1 or 0 - NO 0x00500d80 call), flags
// 0x1000400, four edge rects on the stack; returns ignored.
RE_SELFTEST(0x004eb9a0, "MenuEngine_ClearMenuBackgroundAndDrawBorder", 240)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x130);              // fx +0xa8/+0xf8, workSurface +0x128
    st.fill(e, 0x130);
    *(int32_t *)(e + 0x68) = 0;                           // frameSrcRect left/top
    *(int32_t *)(e + 0x6c) = 0;
    *(int32_t *)(e + 0x70) = (int32_t)st.range(4, 40);     // right
    *(int32_t *)(e + 0x74) = (int32_t)st.range(4, 40);     // bottom
    *(uint16_t *)(e + 0x0e) = (uint16_t)st.rand();         // fill colour word
    int sw = (int)st.range(0, 1);
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)sw;
    uint16_t bpp = (uint16_t)(st.range(0, 1) ? 0x10 : (st.range(0, 1) ? 0 : (int)st.range(0x11, 0xffff)));
    *(volatile uint16_t *)0x005bb3fc = bpp;
    uint8_t *ws = (uint8_t *)st.buf(1, 0x10);
    uint8_t *pix = (uint8_t *)st.buf(2, 0x4000);           // fill target (sw arm)
    st.fill(pix, 0x4000);
    if (sw) {
        st_fsPix = pix;
        st_fsW = 48; st_fsH = 48; st_fsPitch = 96; st_fsBpp = 16;
        *(uint32_t *)ws = (uint32_t)(uintptr_t)st_fs_vt;
    } else {
        *(uint32_t *)ws = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                               : st_surf_vtbl_ok);
    }
    *(uint32_t *)(e + 0x128) = (uint32_t)(uintptr_t)ws;
    st.call<ClearBorder_t>(e);
}

typedef void (__attribute__((thiscall)) *ForceRedraw_t)(void *);
// 0x004ec280: thiscall(self), plain RET (0x004ec440 sw / 0x004ec46a), no args.
// Composition (asm 0x004ec280-0x004ec46a THIS session): 0x004eb9a0 clear;
// 0x004eaa60 + 0x004eadb0 borders/corners onto [self+0x128]; 8x
// 0x00503b30 CAnimatedSprite_RestoreSaveNewAndBlit (this = self+0x388+i*0x60
// INLINE sprite, target [self+0x128], page 0, RET 8): door+0x50 bgSaveMode
// pinned 0 -> signed JLE straight to 0x00503c5d (no restore/save/heap - the
// 0x004e9fd0 skip's heap arms stay un-driven); currentFrame (door+0x04) is
// DEREFERENCED with no NULL guard (0x00503c5d), so every door points at a panel
// object; panel+0x00 surface == 0 skips the frame BltFast, non-zero blts
// through the target vtable +0x1c stub; 0x004eac00 ornaments; 0x004eb700 with
// dst [self+0x12c] (g_MenuPageRoot single page, [self+3]=0 walk, +0x20 head = 0
// like the 0x004eb700 test, box list [self+0x120] and event chain +0x808 = 0);
// text->work blit (+0x78 src rects, +0x88 dst; hw vtable +0x1c); the 8 doors and
// 0x004eac00 run a SECOND time; [self+0x10] = 0 then g_nDrawPage (byte
// 0x005b7bd4) != 0 -> [self+0x10] = 1 and work->g_pBackBuffer_5fe230 blit
// (frameSrcRect +0x68 src, frameRect +0x58 dst), hw result EAX -> 0x005b3a50.
// M145-13 (session 592): 1/4 of the cases now run the two software legs
// (0x004ec34d..65 text->work, 0x004ec421..40 work->front incl its early return);
// every Surface_SoftwareBlit rect pair is pinned to a width mismatch so the callee
// bails at its first guard (body comment below). The clear leg uses the st_fs_vt
// fill fixture (that callee is covered fully by the 0x004eb9a0 test).
RE_SELFTEST(0x004ec280, "MenuEngine_ForceRedrawCurrentMenuPage", 200)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x810);              // +0x80c written by 0x004eb700 (004eb8ff)
    st.fill(e, 0x810);
    *(uint32_t *)(e + 0x120) = 0;                         // box list (0x004eb700 arm)
    *(uint32_t *)(e + 0x808) = 0;                         // event/popup chain
    e[3] = 0;                                             // page walk count 0
    // M145-13 software arm: 1/4 of the cases take the two CALL 0x00502220 legs.
    // Session-591 recipe: pin each rect pair so the width guard at the
    // 0x00502220 prologue (first compare 0x0050222c; rebuild image_util.cpp:1211
    // seen THIS session) returns 0 through NullSub_0x00403f60 before ANY vtable
    // use (the interior stays the documented cap, st_menu.cpp:572 /
    // st_font.cpp:944). frameRect(+0x58) w=100 vs frameSrcRect(+0x68) w<=40 bails
    // the 0x004ec421 leg (flags 0, menu.cpp:5213); textSrcRect(+0x78) w=1000 vs
    // innerRect(+0x88) w=999 bails the 0x004ec34d leg (menu.cpp:5200). The
    // 0x004eaa60 legs bail at the HEIGHT guard: that function writes
    // s0->rcSrc.right = mw-4 = exactly the drawRect width (menu.cpp:4478 seen
    // THIS session), so guard 1 passes and the random rcSrc height vs s0->height
    // matches only with p=2^-32 per blt. The ornaments (0x004eac00 twice) are
    // pinned to mismatch like the dedicated test. The clear leg (0x004eb9a0)
    // enters its SoftwareFillSurfaceRect 0x00502580 path with the st_fs_vt
    // fixture and frameSrcRect (its fill rect, edge rects derived from it)
    // pinned right/bottom 4..40 - exactly the 0x004eb9a0 test arm - so the fill
    // returns 1 and TEST EAX/JZ Explore_FatalErrorExit stays unreachable.
    int sw = (int)st.range(0, 3) == 0;
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)sw;
    uint8_t *ws = (uint8_t *)st.buf(1, 0x10);              // workSurface [self+0x128]
    if (sw) {
        uint8_t *pix = (uint8_t *)st.buf(6, 0x4000);       // fill target
        st.fill(pix, 0x4000);
        st_fsPix = pix;
        st_fsW = 48; st_fsH = 48; st_fsPitch = 96; st_fsBpp = 16;
        *(uint32_t *)ws = (uint32_t)(uintptr_t)st_fs_vt;
    } else {
        *(uint32_t *)ws = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                               : st_surf_vtbl_ok);
    }
    *(uint32_t *)(e + 0x128) = (uint32_t)(uintptr_t)ws;
    *(int32_t *)(e + 0x58) = 200;  *(int32_t *)(e + 0x5c) = 0;   // frameRect  100 wide
    *(int32_t *)(e + 0x60) = 300;  *(int32_t *)(e + 0x64) = 100;
    *(int32_t *)(e + 0x68) = 0;    *(int32_t *)(e + 0x6c) = 0;   // frameSrcRect fill-sized
    *(int32_t *)(e + 0x70) = (int32_t)st.range(4, 40);
    *(int32_t *)(e + 0x74) = (int32_t)st.range(4, 40);
    *(int32_t *)(e + 0x78) = 0;    *(int32_t *)(e + 0x7c) = 0;   // textSrcRect 1000 wide
    *(int32_t *)(e + 0x80) = 1000; *(int32_t *)(e + 0x84) = 600;
    *(int32_t *)(e + 0x88) = 0;    *(int32_t *)(e + 0x8c) = 0;   // innerRect 999 wide
    *(int32_t *)(e + 0x90) = 999;  *(int32_t *)(e + 0x94) = 599;
    *(int32_t *)(e + 0x244) = 64;  *(int32_t *)(e + 0x248) = 48; // sprites[4] w/h
    *(int32_t *)(e + 0x234) = 0;   *(int32_t *)(e + 0x238) = 0;
    *(int32_t *)(e + 0x23c) = 63;  *(int32_t *)(e + 0x240) = 47;
    *(int32_t *)(e + 0x208) = 52;  *(int32_t *)(e + 0x20c) = 36; // sprites[3] w/h
    *(int32_t *)(e + 0x1f8) = 0;   *(int32_t *)(e + 0x1fc) = 0;
    *(int32_t *)(e + 0x200) = 51;  *(int32_t *)(e + 0x204) = 35;
    uint8_t *ts = (uint8_t *)st.buf(2, 0x10);              // textSurface [self+0x12c]
    *(uint32_t *)ts = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(uint32_t *)(e + 0x12c) = (uint32_t)(uintptr_t)ts;
    uint8_t *bb = (uint8_t *)st.buf(3, 0x10);              // g_pBackBuffer_5fe230
    *(uint32_t *)bb = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)bb;
    uint8_t *panels = (uint8_t *)st.buf(4, 8 * 0x40);      // currentFrame objects
    st.fill(panels, 8 * 0x40);
    for (int i = 0; i < 8; i++) {
        uint8_t *dr = e + 0x388 + i * 0x60;                // inline door sprite
        *(uint32_t *)(dr + 0x04) = (uint32_t)(uintptr_t)(panels + i * 0x40);
        dr[0x50] = 0;                                      // bgSaveMode <= 0
        *(uint32_t *)(panels + i * 0x40) =
            st.range(0, 1) ? (uint32_t)(uintptr_t)ws : 0;  // frame->surface
    }
    uint8_t *page = (uint8_t *)st.buf(5, 0x28);
    st.fill(page, 0x28);
    *(uint32_t *)(page + 0x18) = 0;                        // single page
    *(uint32_t *)(page + 0x20) = 0;                        // no widgets
    *(volatile uint32_t *)0x005b7bd8 = (uint32_t)(uintptr_t)page;   // g_MenuPageRoot
    *(volatile uint16_t *)0x005bb3fc = (uint16_t)(st.range(0, 1) ? 0x10 : (int)st.range(0, 0xffff));
    *(volatile uint8_t *)0x005b7bd4 = (uint8_t)(st.range(0, 2) ? 0 : (int)st.range(1, 8));
    st.call<ForceRedraw_t>(e);
}

// --- stubs for the widget/popup vtables driven by 0x004ebc10 ----------------
// Popup vtable (0x004ebc10 calls +0x8 poll (RET 0, WORD result), +0xc draw
// (arg surface, RET 4) and +0x0 dtor (PUSH 1, RET 4) = scalar deleting dtor -
// the stub frees NOTHING because the popup sits in a compared st.buf).
static uint16_t st_popRet;
static uint32_t st_clickRet, st_clickOut;
static uint16_t __attribute__((thiscall)) st_stub_pop_poll(void *p)
{ (void)p; return st_popRet; }
static void __attribute__((thiscall)) st_stub_pop_draw(void *p, void *s)
{ (void)p; (void)s; }
static void __attribute__((thiscall)) st_stub_pop_dtor(void *p, uint32_t del)
{ (void)p; (void)del; }
static void *st_pop_vtbl[4] = { (void *)&st_stub_pop_dtor, (void *)&st_stub_zero,
                                (void *)&st_stub_pop_poll, (void *)&st_stub_pop_draw };
// Widget vtable slots used: +0x8 click (arg = &self->reopenFlag, RET 4, result
// AL -> self+0x4), +0xc hover (RET 0, ECX = widget). The hover stub marks
// widget+0x38 (never read in this body) so "hover was called" is observable.
static uint32_t __attribute__((thiscall)) st_stub_wgt_click(void *w, void *outp)
{ (void)w; *(uint8_t *)outp = (uint8_t)st_clickOut; return st_clickRet; }
static void __attribute__((thiscall)) st_stub_wgt_hover(void *w)
{ *(uint32_t *)((uint8_t *)w + 0x38) = 0x4F484F56u; }      // "HOV" marker
static void *st_wgt_vtbl_act[4] = { (void *)&st_stub_zero, (void *)&st_stub_zero,
                                    (void *)&st_stub_wgt_click, (void *)&st_stub_wgt_hover };

typedef void (__attribute__((thiscall)) *ProcInput_t)(void *);
// 0x004ebc10: thiscall(self), plain RET (0x004ec1e5/0x004ec206), no stack args.
// activePopup [self+0x808] != 0 (0x004ebc19): popupWasActive byte, poll vtbl
// +0x8 -> [0x005bc34c] WORD (0x004ebc35); result 0xffff -> draw(bb)+draw(ts)
// then tail (0x004ebd40); else draw(bb)+draw(ts), UNLINK [p+0x34] BEFORE any
// test (0x004ebc70 MOV EDX,[ECX+0x34] + store, then JZ), dtor vtbl +0x0 with
// PUSH 1, [self+0x4]=0, RedrawInnerArea = 0x004eb700(ts) + 0x004eb9a0-style
// fill of [self+0x128] (fx +0xa8 = 0x64, +0xf8 = WORD [self+0xe]) + work->text
// blit (vtable +0x1c), [self+0x10] = 0, tail (0x004ebc81-0x004ebd3b).
// popup == 0 (0x004ebd63): hover chain shift (+0x11c = old +0x118, +0x118 =
// old +0x114, +0x114 = 0; font-draw tails at 0x004ebf96/0x004ebfdd NOT driven:
// +0x114/+0x118 pinned 0 so the shifted hover1/hover2 are NULL - needs a font
// manager fixture); widget walk from [[self+0x10c]+0x20] (+0x3c next): hit =
// first with cursorX >= +0x28, cursorY >= +0x2c, cursorX <= +0x30 + +0x28,
// cursorY <= +0x34 + +0x2c (0x004ebd9a-0x004ebdbe); [self+0x110] = hit; if hit
// && type +0x05 in 3..0x13 && enabled byte +0x11 != 0 -> SetCursorStyle(gallery,
// 1) + hover vtbl +0xc, else SetCursorStyle(gallery, 0).
// press OR chain (0x004ebe0b): FM_IsLeftDown [0x005ee770] & 0x10, FM_GetLeftPress
// press.mods WORD 0x005ee710, FM_GetRightPress WORD 0x005ee730, FM_IsRightDown
// & 0x20 - all original callees on the .data arms below. If pressed && hit
// passes the same type/enabled gates: click vtbl +0x8 with &self->reopenFlag,
// AL -> [self+0x4]; g_GameActive (dword 0x005bb2b0) == 0 -> RET; FM_GetLeftPress
// again -> SoundPlayChannel(g_SoundMgr, mode5 ? 0 : 0x9c) (table entries 0xFFFF
// -> gate return); [self+0x4] == 0xfe -> RedrawInnerArea, == 0xff -> nothing,
// else [self+0x1] = 6 && [self+0x6] = 1 (0x004ebf7e-86).
// Tail 0x004ec02d: GameActive == 0 -> RET; keyHit = (A==0 || B!=0) && C!=0 with
// bytes 0x005ee5db / 0x005ee4d3 / 0x005ee1bb; keyHit && !0x005ef31c &&
// popupWasActive == 0 -> [self+0x1] = 7, [self+0x4] = 4, g_pMenuBg pinned 0 so
// the cloud snap is skipped; 0x004e8eb0 returns 0 on its first gate
// ([0x005ef31c] == 0, 0x004e8ebf); [self+0x2] != 0 -> clear it + RedrawInnerArea
// (0x004eb700(ts) with the page list armed exactly like the 0x004eb700 test).
RE_SELFTEST(0x004ebc10, "MenuEngine_ProcessInputAndActivePopups", 300)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x810);              // +0x80c written by 0x004eb700 (004eb8ff)
    st.fill(e, 0x810);
    *(uint32_t *)(e + 0x120) = 0;                          // box list
    e[3] = 0;                                              // page walk 0 (also click outp)
    *(uint32_t *)(e + 0x114) = 0; *(uint32_t *)(e + 0x118) = 0;  // hover chain srcs (font tail off)
    uint8_t *surf = (uint8_t *)st.buf(1, 0x30);            // ws / ts / bb trio, one buffer
    *(uint32_t *)(surf + 0x00) = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                                      : st_surf_vtbl_ok);
    *(uint32_t *)(surf + 0x10) = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(uint32_t *)(surf + 0x20) = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(uint32_t *)(e + 0x128) = (uint32_t)(uintptr_t)(surf + 0x00);   // workSurface
    *(uint32_t *)(e + 0x12c) = (uint32_t)(uintptr_t)(surf + 0x10);   // textSurface
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)(surf + 0x20);
    uint8_t *wg = (uint8_t *)st.buf(2, 4 * 0x40);          // widget list (4 slots)
    st.fill(wg, 4 * 0x40);
    int nW = (int)st.range(0, 4);
    for (int i = 0; i < 4; i++) {
        uint8_t *p = wg + i * 0x40;
        *(uint32_t *)(p + 0x00) = (uint32_t)(uintptr_t)st_wgt_vtbl_act;
        *(uint32_t *)(p + 0x3c) = (i < nW - 1) ? (uint32_t)(uintptr_t)(p + 0x40) : 0;
        // never 3..0x0a: those types make 0x004eb700 (RedrawInnerArea) alloc a
        // box through 0x00523420 whose pointer lands at compared +0x120/124 (Q52
        // NONDET, s387); 0x0b..0x13 passes the 3..0x13 click/hover gates without it
        int ta = (int)st.range(0, 2);
        *(uint8_t *)(p + 0x05) = (uint8_t)(ta == 0 ? (int)st.range(0x0b, 0x13)
                                     : ta == 1 ? (int)st.range(0, 2) : (int)st.range(0x14, 0xff));
        *(uint8_t *)(p + 0x11) = (uint8_t)st.range(0, 1);  // enabled
        *(int32_t *)(p + 0x28) = (int32_t)st.range(0, 200);
        *(int32_t *)(p + 0x2c) = (int32_t)st.range(0, 200);
        *(int32_t *)(p + 0x30) = (int32_t)st.range(0, 100);
        *(int32_t *)(p + 0x34) = (int32_t)st.range(0, 100);
    }
    uint8_t *page = (uint8_t *)st.buf(4, 0x28);
    st.fill(page, 0x28);
    *(uint32_t *)(page + 0x18) = 0;
    *(uint32_t *)(page + 0x20) = (uint32_t)(uintptr_t)wg;  // hit-test walk head
    *(uint32_t *)(e + 0x10c) = (uint32_t)(uintptr_t)page;
    *(volatile uint32_t *)0x005b7bd8 = (uint32_t)(uintptr_t)page;    // g_MenuPageRoot
    uint8_t *pop = (uint8_t *)st.buf(3, 0x80);             // popup p0 @+0
    st.fill(pop, 0x80);
    // The 0xffff ("alive") arm never reaches RedrawInnerArea in this body; the
    // closed arm UNLINKS [e+0x808] = p0->next = 0 BEFORE the redraw (0x004ebc73),
    // so 0x004eb700's event queue at 004eb910 (whose malloc 0x005230f0 node
    // pointer lands in the compared buffer at +0x28/+0x80c, Q52) is never
    // entered - same constraint as the 0x004e9fd0 skip. needRedraw [self+0x2]
    // is therefore pinned 0 on the alive arm.
    int popArm = (int)st.range(0, 3);                      // 0 none, 1 closed, 2 alive
    *(uint32_t *)(e + 0x808) = popArm ? (uint32_t)(uintptr_t)pop : 0;
    *(uint32_t *)(pop + 0x00) = (uint32_t)(uintptr_t)st_pop_vtbl;
    *(uint32_t *)(pop + 0x28) = 0;                         // popup event head
    *(uint32_t *)(pop + 0x34) = 0;                         // chain terminates on unlink
    e[0x02] = (popArm == 2) ? 0 : (uint8_t)st.range(0, 2);  // needRedraw
    st_popRet = (popArm == 2) ? 0xffff
                : (uint16_t)(st.range(0, 3) ? 0 : (int)st.range(1, 0xfffe));
    uint8_t *gal = (uint8_t *)st.buf(5, 0x90);             // gallery @+0, 1 sprite @+0x30
    st.fill(gal, 0x90);
    *(int16_t *)(gal + 0x00) = 1;                          // nCount -> style 1 out of range
    *(uint32_t *)(gal + 0x18) = (uint32_t)(uintptr_t)(gal + 0x30);   // pSprites
    *(uint32_t *)(gal + 0x30 + 0x04) = 0;                  // slot 0 currentFrame = 0
    *(volatile uint32_t *)0x005b78dc = (uint32_t)(uintptr_t)gal;     // g_pCursorGallery
    *(volatile uint32_t *)0x00574be0 = 0;                  // no software cursor manager
    uint8_t *snd = (uint8_t *)st.buf(6, 0x4000);           // sound mgr; chan table = itself
    st.fill(snd, 0x4000);
    for (int i = 0; i < 0x1100; i += 2) *(uint16_t *)(snd + i) = 0xFFFF;  // table gate
    *(uint32_t *)(snd + 0x394) = (uint32_t)(uintptr_t)snd;
    g_SoundMgr_5b78c8 = (SoundManager *)snd;
    *(volatile uint32_t *)0x005bb2b0 = st.range(0, 1) ? st.range(1, 9) : 0;
    st_clickRet = st.range(0, 3) ? (uint32_t)st.range(0, 0xff)
                      : (uint32_t)(st.range(0, 1) ? 0xfe : 0xff);
    st_clickOut = (uint32_t)st.rand();
    *(volatile uint8_t *)0x005ee5db = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee4d3 = (uint8_t)st.range(0, 1);
    *(volatile uint8_t *)0x005ee1bb = (uint8_t)st.range(0, 1);
    *(volatile uint32_t *)0x005ef31c = 0;                  // no capture -> Esc path live
    *(volatile uint8_t *)0x005ee770 = (uint8_t)st.rand();   // live.type (&0x10 left down)
    *(volatile uint16_t *)0x005ee710 = (uint16_t)(st.range(0, 1) ? 0 : (int)st.range(1, 0xffff));
    *(volatile uint16_t *)0x005ee730 = (uint16_t)(st.range(0, 1) ? 0 : (int)st.range(1, 0xffff));
    *(volatile int32_t *)0x005b7874 = (int32_t)st.range(0, 260);   // cursor X
    *(volatile int32_t *)0x005b7878 = (int32_t)st.range(0, 260);   // cursor Y
    *(volatile uint8_t *)0x005b7fe4 = 0;                   // hardware paths
    *(volatile uint16_t *)0x005bb3fc = (uint16_t)(st.range(0, 1) ? 0x10 : (int)st.range(0, 0xffff));
    *(volatile uint8_t *)0x005b7bd4 = (uint8_t)(st.range(0, 1) ? 2 : (int)st.range(0, 1));
    *(volatile uint32_t *)0x005bc4ac = 0;                  // g_pMenuBg (cloud snap off)
    *(volatile uint8_t *)0x005ba2dc = (uint8_t)(st.range(0, 1) ? 5 : (int)st.range(0, 8));
    st.call<ProcInput_t>(e);
}

// ---------------------------------------------------------------------------
// 136i chunk 4 (session 389): popup base dtor + popup frame-border drawing.
// ---------------------------------------------------------------------------

// 0x004ec5a0: thiscall(self, flags), RET 4, returns this (asm 0x004ec5a0-0x004ec621).
// Writes [self]=0x53d808 (0x004ec5a6), then the +0x28 event chain: nx=[cur+8],
// [self+0x28]=nx (0x004ec5b5); nx==cur -> free (0x004ec5db); else scan from nx, splice
// + free if some e->next==cur (0x004ec5d5-0x004ec5db); a NULL-terminated chain finds no
// back-pointer (0x004ec5c4 JZ / 0x004ec5d3 JMP) -> NO free, node just unlinked (leak) -
// that is the whole arm driven here with nodes in st.buf. Then surf != 0 -> CALL
// [surf_vtbl+0x08] (0x004ec5f5, ECX=vtbl, PUSH surf, RET 4), surf=0 (0x004ec5f8);
// +0x30/+0x34 zeroed (0x004ec603/0x004ec60c); flags byte TEST AL,1 -> Mem_Free(self)
// (0x004ec613 JZ skips). Arms NOT driven (fault/NONDET): self-loop and circular chains
// call Mem_Free 0x00523220 on a list node (st.buf pointer -> heap corruption; heap nodes
// leave their pointer in compared [self+0x28] -> Q52 NONDET); flags&1 frees self.
// Surf arm: st_vtbl_release_obs records the call at 0x005bc34c=0xA5 + surf cookie at
// 0x005b3a50 (both .data, reset and compared per side).
static uint32_t __attribute__((stdcall)) st_stub_release_obs(void *s)
{
    *(volatile uint32_t *)0x005bc34c = 0xA5u;
    *(volatile uint32_t *)0x005b3a50 = *(const uint32_t *)((uint8_t *)s + 0x0c);
    return 1;
}
static void *st_vtbl_release_obs[3] = { (void *)&st_stub_zero, (void *)&st_stub_zero,
                                        (void *)&st_stub_release_obs };  // slot +0x08
typedef void (__attribute__((thiscall)) *PopupDtor_t)(void *, uint32_t);
RE_SELFTEST(0x004ec5a0, "MenuPopupBase_ScalarDeletingDestructor", 300)
{
    uint8_t *p = (uint8_t *)st.buf(0, 0x40);
    st.fill(p, 0x40);
    *(uint32_t *)(p + 0x30) = st.rand();                   // pre-filled, must become 0
    *(uint32_t *)(p + 0x34) = st.rand();
    int n = (int)st.range(0, 3);                           // 0..3 NULL-terminated nodes
    uint8_t *nd = (uint8_t *)st.buf(1, 0x40);              // 4 slots x 0x10 (only +8 read)
    st.fill(nd, 0x40);
    for (int i = 0; i < 3; i++)
        *(uint32_t *)(nd + i * 0x10 + 0x08) = (i + 1 < n) ? (uint32_t)(uintptr_t)(nd + (i + 1) * 0x10)
                                                          : 0u;
    *(uint32_t *)(p + 0x28) = n ? (uint32_t)(uintptr_t)nd : 0;
    if (st.range(0, 2)) {                                  // surf arm
        uint8_t *sf = (uint8_t *)st.buf(2, 0x10);
        st.fill(sf, 0x10);
        *(uint32_t *)sf = (uint32_t)(uintptr_t)st_vtbl_release_obs;
        *(uint32_t *)(p + 0x2c) = (uint32_t)(uintptr_t)sf;
    } else {
        *(uint32_t *)(p + 0x2c) = 0;
    }
    uint32_t flags = (uint32_t)st.rand() & ~1u;            // bit0 (free self) excluded
    st.call<PopupDtor_t>(p, flags);
}

// 0x004ec630: thiscall(self), RET 0 (asm 0x004ec630-0x004eca05). Draws the popup frame on
// self->surf(+0x2c) from the MenuEngine skin sprites [5]/[6]/[7] (+0x25c surface,
// +0x270 rcSrc, +0x280 w, +0x284 h / +0x298, +0x2bc / +0x2d4, +0x2fc), self w/h at +0x10/+0x14.
// Eight blits: hw = CALL [surf+0x14] Blt(surf, &dst, srcSurf, lpSrcRect, flags, fx) with
// dst RECT on the stack and lpSrcRect = &sprites[5].rcSrc for blocks 1..4, the stack src RECT
// for 5..8 (built at 0x004ec823-43 / 0x004ec921-3d); flags 0x1000000+fx=0 for blocks 1/5/7,
// 0x1000800 + &fx (dwSize=0x64, dwDDFX 2/6/4/2/4) for 2/3/4/6/8. No engine/popup store is
// observable, so st_stub_blt_hash rolls (dstSurf, *dstRect, srcSurf, *srcRect, flags,
// fx dwSize+dwDDFX or 0xdeadbeef) into 0x005b3a50 and counts calls into 0x005bc34c:
// a wrong rect, flag, mirror fx, sprite slot or order changes acc or count.
// M145-13 (session 592), row TRUE: 0x005b7fe4 was pinned 0, so all eight software
// legs (0x004ec687/6f3/763/7cc/865/8c8/95f/9c7) never ran. 1/4 of the cases now
// run them, INCLUDING the 0x00502220 interior: unlike the 0x004ea8f0/0x004eac00
// arms, blocks 5-8 build their src RECT from the same skin w/h fields
// (menu.cpp:5425-43/5458-61 seen THIS session), so the width/height guards at the
// 0x00502220 prologue always pass and the interior runs by construction. The
// corner legs are pinned rcSrc == w/h for the same reason. Fixtures: s5/s6/s7 and
// popup->surf all use st_pf_vt (hash Blt +0x14 for HW plus the st_fs
// GetDesc/Lock/Unlock shape for SW) on one 64x64 bpp-16 pitch-128 surface
// (self 64x48, s5 16x16, s6 w 8, s7 h 6 -> every src/dst pixel range stays inside
// the 0x4000 pix buffer, mirror/flip start offsets included). 0x00502220's own
// 300-case selftest (st_image_util.cpp:741) proves emulated-1998 == rebuilt on the
// scanline body, so writing the shared pix buffer from both sides compares clean.
// fx fields past dwDDFX are stack garbage in the original; the stub only reads the
// two written dwords.
static uint32_t __attribute__((stdcall)) st_stub_blt_hash(void *s, void *a, void *b, void *c,
        uint32_t d, void *e)
{
    volatile uint32_t *acc = (volatile uint32_t *)0x005b3a50;
    const int32_t *r1 = (const int32_t *)a, *r2 = (const int32_t *)c;
    uint32_t v = *acc;
    v = v * 0x01000193u + (uint32_t)(uintptr_t)s;
    for (int i = 0; i < 4; i++) v = v * 0x01000193u + (uint32_t)r1[i];
    v = v * 0x01000193u + (uint32_t)(uintptr_t)b;
    for (int i = 0; i < 4; i++) v = v * 0x01000193u + (uint32_t)r2[i];
    v = v * 0x01000193u + d;
    if (e) { v = v * 0x01000193u + ((const uint32_t *)e)[0]; v = v * 0x01000193u + ((const uint32_t *)e)[1]; }
    else     v = v * 0x01000193u + 0xdeadbeefu;
    *acc = v;
    (*(volatile uint32_t *)0x005bc34c)++;
    return 0;
}
static void *st_surf_vtbl_hash[28] = { ST_VTBL_ROW(st_stub_blt_hash, st_stub_islost_no) };
// Combined surface vtable for the M145-13 software arm: the hashing Blt slot at
// +0x14 (HW) plus the st_fs GetDesc/Lock/Unlock shape at +0x58/+0x64/+0x80 (SW,
// 0x00502220 0x0050229d/0x00502303/0x00502340/0x0050252e, rebuild image_util.cpp
// seen THIS session). Same slot layout as st_fs_vt above.
static void *st_pf_vt[0x21] = {
    0,0,0,0,0,
    (void *)&st_stub_blt_hash,                             // +0x14
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    (void *)&st_fs_getdesc,                                // +0x58
    0,0,
    (void *)&st_fs_lock,                                   // +0x64
    0,0,0,0,0,0,
    (void *)&st_fs_unlock,                                 // +0x80
};
typedef void (__attribute__((thiscall)) *DrawFrameBord_t)(void *);
RE_SELFTEST(0x004ec630, "MenuPopupBase_DrawPopupFrameBorders", 240)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x810);              // MenuEngine skin = g_pMenuEngine
    st.fill(e, 0x810);
    *(volatile uint32_t *)0x005bda78 = (uint32_t)(uintptr_t)e;
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)(st.range(0, 3) == 0 ? 1 : 0);
    uint8_t *p = (uint8_t *)st.buf(1, 0x40);               // popup base
    st.fill(p, 0x40);
    *(int32_t *)(p + 0x10) = 64;                           // popup w/h (every rect leg)
    *(int32_t *)(p + 0x14) = 48;
    uint8_t *dstf = (uint8_t *)st.buf(2, 0x10);            // popup->surf (+0x2c)
    st.fill(dstf, 0x10);
    uint8_t *pix = (uint8_t *)st.buf(6, 0x4000);           // shared 64x64 bpp16 surface
    st.fill(pix, 0x4000);
    st_fsPix = pix;
    st_fsW = 64; st_fsH = 64; st_fsPitch = 128; st_fsBpp = 16;
    *(uint32_t *)dstf = (uint32_t)(uintptr_t)st_pf_vt;
    *(uint32_t *)(p + 0x2c) = (uint32_t)(uintptr_t)dstf;
    uint8_t *s5 = (uint8_t *)st.buf(3, 0x10);              // sprite surfaces: hashed as
    uint8_t *s6 = (uint8_t *)st.buf(4, 0x10);              // srcSurf args (HW) or
    uint8_t *s7 = (uint8_t *)st.buf(5, 0x10);              // GetDesc/Lock targets (SW)
    st.fill(s5, 0x10); st.fill(s6, 0x10); st.fill(s7, 0x10);
    *(uint32_t *)s5 = (uint32_t)(uintptr_t)st_pf_vt;
    *(uint32_t *)s6 = (uint32_t)(uintptr_t)st_pf_vt;
    *(uint32_t *)s7 = (uint32_t)(uintptr_t)st_pf_vt;
    *(uint32_t *)(e + 0x25c) = (uint32_t)(uintptr_t)s5;    // sprites[5].surface
    *(uint32_t *)(e + 0x298) = (uint32_t)(uintptr_t)s6;    // sprites[6].surface
    *(uint32_t *)(e + 0x2d4) = (uint32_t)(uintptr_t)s7;    // sprites[7].surface
    // skin pins (SW interior fits the fixture; HW path unaffected):
    // sprites[5] rcSrc +0x270 == w/h +0x280/+0x284, sprites[6].w +0x2bc,
    // sprites[7].h +0x2fc (menu.cpp:5382/5429/5457 field reads).
    *(int32_t *)(e + 0x270) = 0;   *(int32_t *)(e + 0x274) = 0;
    *(int32_t *)(e + 0x278) = 16;  *(int32_t *)(e + 0x27c) = 16;
    *(int32_t *)(e + 0x280) = 16;  *(int32_t *)(e + 0x284) = 16;
    *(int32_t *)(e + 0x2bc) = 8;
    *(int32_t *)(e + 0x2fc) = 6;
    st.call<DrawFrameBord_t>(p);
}

// ---------------------------------------------------------------------------
// 136i batch 5 (session 421): popup create trio, dropdown scalar deleting
// destructor and MenuEngine_OpenMenuPage self-tests (the create trio and
// OpenMenuPage had stale s386/s388/s389 skip notes in menu.cpp - replaced by
// audit notes there), plus a new skip note for the fort-selector scan.
//
// Heap note: the game's operator new 0x00523420 / free 0x00523220 ARE live in
// the self-test child (same arm as the 0x004e8eb0 body above), SmartHeap
// control block 0x0056f920..+0x400 ignored per Q52. Heap block addresses
// differ per side, so every value stored into a fresh heap block is hashed
// into st.ret, and a heap pointer landing in a compared st.buf is restored by
// the body after the call. Padding the create asm never stores is
// uninitialised heap garbage and is never read.
// ---------------------------------------------------------------------------

static uint32_t st_h32(uint32_t v, uint32_t x) { return v * 0x01000193u + x; }
typedef void *(__attribute__((cdecl)) *st_new_t)(int);

typedef void *(__attribute__((thiscall)) *CreatePop_t)(void *);
// 0x004ec470: thiscall(self=MenuEngine), plain RET (0x004ec4c0/0x004ec4d3).
// PUSH 0x54 + CALL 0x00523420 (0x004ec473-79); success path 0x004ec483-0x004ec4ad
// stores vtbl 0x0053d7c0 [+0], zeroed WORD +0x04, dwords +0x28/+0x2c/+0x30/+0x34,
// dwords +0x38/+0x3c, bytes +0x40/+0x41, WORDs +0x46/+0x4a, dword +0x50; then
// +0x34 = old [self+0x808] (0x004ec4b0/b6) and [self+0x808] = new node
// (0x004ec4b9). The fail arm XOR EAX,EAX + MOV [EAX+0x34],ECX faults on purpose
// (0x004ec4c7-cc, rebuild Strat_Fault(0x004ec4c9)); the heap succeeds in this
// child so that arm is not driven.
RE_SELFTEST(0x004ec470, "MenuEngine_CreateDropdownListPopup", 300)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x810);              // +0x808 popup chain head
    st.fill(e, 0x810);
    uint8_t *old = (uint8_t *)st.buf(1, 0x40);             // fake previous popup
    st.fill(old, 0x40);
    uint32_t planted = st.range(0, 1) ? (uint32_t)(uintptr_t)old : 0;
    *(uint32_t *)(e + 0x808) = planted;
    st.ignore(0x0056f920, 0x400);
    st.call<CreatePop_t>(e);
    uint32_t n = *(const uint32_t *)(e + 0x808);
    uint32_t v = st_h32(0x811c9dc5u, n != 0 ? 1u : 0u);
    if (n != 0) {
        uint8_t *p = (uint8_t *)(uintptr_t)n;
        static const uint32_t doff[] = {0x00, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x3c, 0x50};
        for (int i = 0; i < 8; i++) v = st_h32(v, *(const uint32_t *)(p + doff[i]));
        v = st_h32(v, *(const uint16_t *)(p + 0x04));
        v = st_h32(v, *(const uint16_t *)(p + 0x46));
        v = st_h32(v, *(const uint16_t *)(p + 0x4a));
        v = st_h32(v, p[0x40]);
        v = st_h32(v, p[0x41]);
    }
    st.ret(v);
    *(uint32_t *)(e + 0x808) = planted;                    // node address differs per side
}

// 0x004ec4e0: same shape, PUSH 0x5c (0x004ec4e3). vtbl 0x0053d7d8 (0x004ec4f3),
// dwords +0x28/+0x2c/+0x30, WORD +0x04, dwords +0x38/+0x3c/+0x40, WORD +0x46,
// bytes +0x44/+0x45 (0x004ec4f9-0x004ec516), dword +0x34 = 0 (0x004ec519) then
// = old [self+0x808] (0x004ec51c/22), [self+0x808] = new (0x004ec525); fail arm
// faults at 0x004ec535 (Strat_Fault).
RE_SELFTEST(0x004ec4e0, "MenuEngine_CreateSliderPopup", 300)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x810);
    st.fill(e, 0x810);
    uint8_t *old = (uint8_t *)st.buf(1, 0x40);
    st.fill(old, 0x40);
    uint32_t planted = st.range(0, 1) ? (uint32_t)(uintptr_t)old : 0;
    *(uint32_t *)(e + 0x808) = planted;
    st.ignore(0x0056f920, 0x400);
    st.call<CreatePop_t>(e);
    uint32_t n = *(const uint32_t *)(e + 0x808);
    uint32_t v = st_h32(0x811c9dc5u, n != 0 ? 1u : 0u);
    if (n != 0) {
        uint8_t *p = (uint8_t *)(uintptr_t)n;
        static const uint32_t doff[] = {0x00, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x3c, 0x40};
        for (int i = 0; i < 8; i++) v = st_h32(v, *(const uint32_t *)(p + doff[i]));
        v = st_h32(v, *(const uint16_t *)(p + 0x04));
        v = st_h32(v, *(const uint16_t *)(p + 0x46));
        v = st_h32(v, p[0x44]);
        v = st_h32(v, p[0x45]);
    }
    st.ret(v);
    *(uint32_t *)(e + 0x808) = planted;
}

// 0x004ec540: same shape, PUSH 0x6c (0x004ec543). vtbl 0x0053d7f0 (0x004ec553),
// dwords +0x28/+0x2c/+0x30, WORD +0x04, dwords +0x3c/+0x40, bytes +0x44/+0x45
// (0x004ec559-0x004ec56f), dword +0x34 = 0 (0x004ec572) then = old head
// (0x004ec575/7b), [self+0x808] = new (0x004ec57e); +0x38 is NEVER written
// (original quirk, kept) and never hashed; fail arm faults at 0x004ec58e.
RE_SELFTEST(0x004ec540, "MenuEngine_CreateConfirmPopup", 300)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x810);
    st.fill(e, 0x810);
    uint8_t *old = (uint8_t *)st.buf(1, 0x40);
    st.fill(old, 0x40);
    uint32_t planted = st.range(0, 1) ? (uint32_t)(uintptr_t)old : 0;
    *(uint32_t *)(e + 0x808) = planted;
    st.ignore(0x0056f920, 0x400);
    st.call<CreatePop_t>(e);
    uint32_t n = *(const uint32_t *)(e + 0x808);
    uint32_t v = st_h32(0x811c9dc5u, n != 0 ? 1u : 0u);
    if (n != 0) {
        uint8_t *p = (uint8_t *)(uintptr_t)n;
        static const uint32_t doff[] = {0x00, 0x28, 0x2c, 0x30, 0x34, 0x3c, 0x40};
        for (int i = 0; i < 7; i++) v = st_h32(v, *(const uint32_t *)(p + doff[i]));
        v = st_h32(v, *(const uint16_t *)(p + 0x04));
        v = st_h32(v, p[0x44]);
        v = st_h32(v, p[0x45]);
    }
    st.ret(v);
    *(uint32_t *)(e + 0x808) = planted;
}

typedef void (__attribute__((thiscall)) *ScalDtor_t)(void *, uint32_t);
// 0x004eca10: thiscall(self, [ESP+4]=flags), RET 4 (c20400 at 0x004eca2b),
// EAX = self (0x004eca28). CALL 0x004eca30 (0x004eca13), TEST byte [ESP+8],1
// (0x004eca18) -> Mem_Free(self) 0x00523220 (0x004eca20). CMenuDropdownPopup_Dtor
// 0x004eca30 (asm read THIS session, 0x004eca30-0x004ecb17): [ESI]=0x0053d7c0
// (0x004eca3a); arrays +0x38 and +0x3c freed slot-wise to the SIGNED WORD count
// [ESI+0x46] (JLE guards 0x004eca46/0x004eca78, slot zeroed only after a free
// 0x004eca62/0x004eca94), then the array pointers cleared (0x004eca6e/0x004ecaa0);
// [ESI+0x50] freed + cleared (0x004ecab0-0x004ecab3); vtbl switched to
// 0x0053d808 (0x004ecab9); event chain [ESI+0x28]: a NULL-terminated chain is
// only unlinked, nodes never freed (0x004ecad5 JZ -> 0x004ecaf7; a free needs a
// following node pointing back, 0x004ecae8-0x004ecaee) - self-loop/circular
// chains re-loop onto the freed node (0x004ecaf7 JNZ) and are not driven; +0x2c
// surf != 0 -> CALL [surf vtbl +0x08] (0x004ecb08) then cleared; +0x30/+0x34
// cleared (0x004ecb0e/0x004ecb11). self is a REAL heap block so the flags&1 free
// is drivable; after that free the block is not read again, so the node-field
// hash only covers the flags&1 == 0 arm (expect vtbl 0x0053d808 and all list
// slots 0). The item arrays sit in compared st.bufs: slots at i < count hold
// heap blocks this body planted and the dtor frees+zeroes, slots at i >= count
// are planted 0, so the final buffers match on both sides. The +0x2c Release arm
// is observed through st_stub_release_obs (globals 0x005bc34c / 0x005b3a50,
// .data compare) like the 0x004ec5a0 test.
RE_SELFTEST(0x004eca10, "MenuDropdownPopup_ScalarDeletingDestructor", 300)
{
    uint8_t *nd = (uint8_t *)((st_new_t)(void *)0x00523420)(0x54);
    if (nd == 0) { st.ret(0); return; }
    st.fill(nd, 0x54);
    uint8_t *arrA = (uint8_t *)st.buf(0, 0x10);
    uint8_t *arrB = (uint8_t *)st.buf(1, 0x10);
    int cnt = st.range(0, 2) == 0 ? -(int)st.range(1, 3) : (int)st.range(0, 4);
    *(int16_t *)(nd + 0x46) = (int16_t)cnt;
    for (int i = 0; i < 4; i++) {
        uint32_t a = 0, b = 0;
        if (i < cnt) {
            void *p = st.range(0, 1) ? ((st_new_t)(void *)0x00523420)(0x20) : 0;
            if (p) a = (uint32_t)(uintptr_t)p;
            p = st.range(0, 1) ? ((st_new_t)(void *)0x00523420)(0x20) : 0;
            if (p) b = (uint32_t)(uintptr_t)p;
        }
        *(uint32_t *)(arrA + i * 4) = a;
        *(uint32_t *)(arrB + i * 4) = b;
    }
    *(uint32_t *)(nd + 0x38) = (uint32_t)(uintptr_t)arrA;
    *(uint32_t *)(nd + 0x3c) = (uint32_t)(uintptr_t)arrB;
    *(uint32_t *)(nd + 0x50) = st.range(0, 1)
            ? (uint32_t)(uintptr_t)((st_new_t)(void *)0x00523420)(0x20) : 0;
    int evArm = (int)st.range(0, 2);                       // 0 none, 1 one node, 2 chain
    uint32_t evHead = 0;
    if (evArm) {
        uint8_t *e1 = (uint8_t *)((st_new_t)(void *)0x00523420)(0x10);
        if (e1) {
            *(uint32_t *)(e1 + 0x08) = 0;
            evHead = (uint32_t)(uintptr_t)e1;
            if (evArm == 2) {
                uint8_t *e2 = (uint8_t *)((st_new_t)(void *)0x00523420)(0x10);
                if (e2) { *(uint32_t *)(e2 + 0x08) = 0; *(uint32_t *)(e1 + 0x08) = (uint32_t)(uintptr_t)e2; }
            }
        }
    }
    *(uint32_t *)(nd + 0x28) = evHead;
    uint8_t *sf = (uint8_t *)st.buf(2, 0x10);              // surf -> CALL [vtbl+0x08]
    st.fill(sf, 0x10);
    *(uint32_t *)sf = (uint32_t)(uintptr_t)st_vtbl_release_obs;
    *(uint32_t *)(nd + 0x2c) = (uint32_t)(uintptr_t)sf;
    uint32_t flags = (uint32_t)st.range(0, 3);
    st.ignore(0x0056f920, 0x400);
    st.call<ScalDtor_t>(nd, flags);
    uint32_t v = 0x811c9dc5u;
    if (!(flags & 1)) {                                   // block still valid: post-state
        static const uint32_t doff[] = {0x00, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x3c, 0x50};
        for (int i = 0; i < 8; i++) v = st_h32(v, *(const uint32_t *)(nd + doff[i]));
    }
    st.ret(v);
}

// RE_SELFTEST_SKIP(0x004f2540): FortSelector_ScanFortsDirectoryAndBuildList -
// the scan loop enters the in-image MSVC6 _findfirst 0x00529bf0 (0x004f25d2),
// which the no-CRT-startup self-test child cannot run: a test driving it
// (old-list arm on REAL heap nodes 0x314, never-matching ext "forts\\*.qqz" so
// the file arms stay cold, walk hashed into st.ret, heap links zeroed before
// compare) made the self-test process die inside 0x00529bf0 (observed THIS
// session: "the process died before the end (exit code -1); the test running
// then: 004f2540"). The body was checked against the pack asm this session
// (free walk 0x004f254e-6e with Mem_Free 0x00523220 on heap nodes, count/list
// clear 0x004f2554/7a, spec "forts\\*." 0x0056c9b4 + [self+0x6c], _findclose
// 0x00529e40 unconditional incl. handle -1 at 0x004f27a7/0x004f2b27, six
// special nodes 0x004f27cb-0x004f2af3 with classId 0..5, names from
// 0x56c950..0x56c9a4 into +0x104, +0x30c/+0x308/+0x310 links and the uninit
// +0x304 sortKey quirk, splice + fortCount += 6 at 0x004f2af3-0x004f2b24).
// In-game A/B: open the fort selector in the mission setup (forts\\*.ftf list
// must show Mystery Ship + 5 Random entries first, sorted file forts after).

typedef void (__attribute__((thiscall)) *OpenPage_t)(void *);
// 0x004e9fd0: thiscall(self=MenuEngine), plain RET (0x004ea3f8-0x004ea3fd, the
// PUSH ECX of 0x004e9fd0 is the thiscall frame, no stack args). Arms skipped by
// fixture (each needs the game/DDraw, note for the next line): [self+0x00]
// (bordersLoaded) != 0 -> MenuEngine_LoadBorderSpritesAndCreateSurfaces 0x004ea5b0
// not entered (0x004e9fd9); g_nDrawPage (byte 0x005b7bd4) != 2 -> the
// primary->back Blt retry loop with Sleep 8 / IAT [0x00600570], the Present
// 0x00425530 and both SoftwareFillSurfaceRect arms (0x004e9fe2-0x004ea0b3) not
// entered; g_GameMode (byte 0x005ba2dc) = 7 -> workSurface = g_pSurface_5fe238
// (0x004ea1d7 JZ / 0x004ea1fe), the COM Release [vtable+0x08] and
// QuickSurfaceCreate 0x00500bc0 arms not entered; cursor-manager tail gated on
// mode 2/8 (0x004ea3d0-0x004ea3f6) not entered. Driven: page list head
// [0x005b7bd8] -> [self+0x10c] and (signed byte [self+3]) walks via +0x18
// (0x004ea0b3-0x004ea0e1); menuW = (WORD)[self+0x1cc]<<1 + (WORD)[[self+0x44c]+0x24]
// + (WORD)[page+0xc] and menuH = (WORD)[self+0x1d0]<<1 + (WORD)[[self+0x38c]+0x24]
// + (WORD)[page+0x10], all 16-bit ADDs then signed WORD clamp to the screen
// WORD globals 0x005b75e0/0x005b7834 (0x004ea0e1-0x004ea147); page x/y =
// ((int16 menuW/H) - (int32)[page+0xc/0x10]) >> 1 SAR (0x004ea14b-0x004ea16c);
// frameRect +0x58/+0x5c/+0x60/+0x64 and frameSrcRect +0x68/+0x6c/+0x70/+0x74
// (0x004ea16f-0x004ea1b2, +0x74 = menuH per the A920h fix); hover +0x114/
// +0x118/+0x11c and popup head +0x808 zeroed; 0x004eb700(self, [self+0x12c])
// with the page armed no-widget ([page+0x20]=0) and box list [self+0x120]=0
// exactly like the 0x004eb700 test (its alloc arms would put heap pointers in
// the compared buffer, Q52); 0x004eb9a0 clear; doorSpeedY/X = float of
// ((int16 menuH/2 SAR) - FLOAT [self+0x1d0]) * 0x0053d7b4 and the same with
// menuW/2 and [self+0x1cc] - FISUB reads those two floats (the WORD size math
// above reads the SAME bytes as low words, 004ea210-0x004ea25e); +0x20/+0x24=0;
// 0x004eaa60/0x004eadb0 borders with dst = pushed [self+0x128]; 0x004eaf40/
// 0x004eb3f0 door init (panels like the 0x004eaf40 test; 0x004eb3f0 writes the
// bar RECT objects through the pointer fields [self+0x68c]/0x6ec/0x74c/0x7ac
// (Ghidra decompile THIS session: (*(int *)(param_1 + 0x68c) + 4) = ...), so
// those four fields must point at objects, not the inline bar area);
// [self+0xc] WORD = 0
// (0x004ea290); 8x 0x00503b30 with door+0x50 (bgSaveMode) pinned 0 and
// panel+0x00 surface = ws-or-0 like the 0x004ec280 test; 0x004eac00 ornaments;
// iris steps from the cursor: (cursor - frameRect side) signed /10 via IMUL
// 0x66666667 (0x004ea302-0x004ea397, rebuild C division), FILD -> +0x28/+0x30/
// +0x38/+0x40, then FILD cursor FSUB/FADD those floats -> +0x2c/+0x34/+0x3c/
// +0x44; [self+0x14]=0, byte [self+0x6]=0 (0x004ea3c4/c7). All surfaces are
// fake vtable stubs, g_bSoftwareBlit = 0. No allocation happens on these arms,
// so no SmartHeap ignore is needed here.
RE_SELFTEST(0x004e9fd0, "MenuEngine_OpenMenuPage", 150)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x810);              // bars end at +0x808
    st.fill(e, 0x810);
    e[0x00] = 1;                                           // bordersLoaded
    e[0x03] = (uint8_t)(unsigned int)st.range(0, 3);       // reopenFlag walk (chain has 6)
    *(uint32_t *)(e + 0x120) = 0;                          // box list (0x004eb700 arm)
    *(uint32_t *)(e + 0x808) = st.rand();                  // popup head: fn stores 0 (004ea1c7)
    uint8_t *ws = (uint8_t *)st.buf(1, 0x10);              // workSurface via g_pSurface_5fe238
    *(uint32_t *)ws = (uint32_t)(uintptr_t)(st.range(0, 1) ? st_surf_vtbl_bltfail
                                                           : st_surf_vtbl_ok);
    *(volatile uint32_t *)0x005fe238 = (uint32_t)(uintptr_t)ws;
    uint8_t *ts = (uint8_t *)st.buf(2, 0x10);              // textSurface (dst of 0x004eb700)
    *(uint32_t *)ts = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(uint32_t *)(e + 0x12c) = (uint32_t)(uintptr_t)ts;
    uint8_t *panels = (uint8_t *)st.buf(3, 8 * 0x40);      // door currentFrame objects
    st.fill(panels, 8 * 0x40);
    for (int i = 0; i < 8; i++) {
        uint8_t *dr = e + 0x388 + i * 0x60;
        *(uint32_t *)(dr + 0x04) = (uint32_t)(uintptr_t)(panels + i * 0x40);
        dr[0x50] = 0;                                      // bgSaveMode <= 0 (no heap)
        *(uint32_t *)(panels + i * 0x40) =
            st.range(0, 1) ? (uint32_t)(uintptr_t)ws : 0;  // frame->surface BltFast arm
    }
    uint8_t *barObj = (uint8_t *)st.buf(6, 4 * 0x40);      // 0x004eb3f0 bar rect objects
    st.fill(barObj, 4 * 0x40);
    for (int i = 0; i < 4; i++)                            // [self+0x68c],+0x6ec,+0x74c,+0x7ac
        *(uint32_t *)(e + 0x68c + i * 0x60) = (uint32_t)(uintptr_t)(barObj + i * 0x40);
    uint8_t *pages = (uint8_t *)st.buf(4, 6 * 0x28);       // page chain (+0x18 next)
    st.fill(pages, 6 * 0x28);
    for (int i = 0; i < 6; i++) {
        *(uint32_t *)(pages + i * 0x28 + 0x18) =
            (i == 5) ? 0 : (uint32_t)(uintptr_t)(pages + (i + 1) * 0x28);
        *(uint32_t *)(pages + i * 0x28 + 0x20) = 0;        // no widgets
    }
    *(volatile uint32_t *)0x005b7bd8 = (uint32_t)(uintptr_t)pages;   // g_MenuPageRoot
    *(volatile uint8_t *)0x005b7bd4 = (uint8_t)(st.range(0, 1) ? (int)st.range(0, 1) : (int)st.range(3, 8));
    *(volatile uint8_t *)0x005b7fe4 = 0;                   // hardware blt/fill stubs
    *(volatile uint16_t *)0x005bb3fc = (uint16_t)(st.range(0, 1) ? 0x10 : (int)st.range(0, 0xffff));
    // M145-12 (session 591): the row names the cursor-manager tail
    // (gamede 2/8 && DAT_00574be0 != 0 -> store +0x94 = 0, +0x54 = 1). gamede 8
    // ALSO skips the work-surface release block (condition !=7 && !=8, so no
    // FUN_00500bc0 call) exactly like the old pinned 7 - only the tail changes.
    // A fake cursor object (st.buf slot 5, zeroed both sides) lets the two
    // stores land in compared .data-adjacent memory. gamede 2 stays unpinned:
    // it enters the mode-2 block whose blt-retry loop ends in ShowCursor
    // 0x00502580 + Hook_Present 0x00425530 on live DDraw state (Q116 class;
    // runtime cap - the retry loop legs stay un-driven).
    int gd = (int)(st.range(0, 1) ? 7 : 8);
    *(volatile uint8_t *)0x005ba2dc = (uint8_t)gd;         // workSurface = g_pSurface_5fe238
    *(volatile int16_t *)0x005b75e0 = (int16_t)st.range(1, 1024);   // g_nScreenWidth WORD
    *(volatile int16_t *)0x005b7834 = (int16_t)st.range(1, 1024);   // g_nScreenHeight WORD
    *(volatile int32_t *)0x005b7874 = ((int32_t)st.range(0, 1800) - 400);  // cursor X
    *(volatile int32_t *)0x005b7878 = ((int32_t)st.range(0, 1800) - 400);  // cursor Y
    *(volatile uint32_t *)0x00574be0 = (gd == 8) ? (uint32_t)(uintptr_t)st.buf(5, 0x98)
                                                 : 0u;     // software cursor mgr (tail arm)
    st.call<OpenPage_t>(e);
}

// ---------------------------------------------------------------------------
// 136i batch 5 notes: 0x004e4940 Mission_Restart and 0x004e9550
// MenuEngine_UpdateAndRender keep their RE_SELFTEST_SKIP notes from 136i s386
// IN menu.cpp (lines 411/3983; pack header "no skip yet" was stale - the
// reasons there were re-verified against this session's pack asm and stand).
// The stale RE_SELFTEST_SKIP markers for 0x004e9fd0 and the create trio in
// menu.cpp were replaced by audit notes this session: the four now have REAL
// RE_SELFTESTs above (the Q52 heap objection is met by hashing the heap node
// and restoring the pointer that lands in the compared engine buffer).
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// 136i batch 6 (session 422): the FileListBox cluster. All bodies from the
// pack's asm.py dumps read THIS session.
// ---------------------------------------------------------------------------

// 0x004f2b40: fastcall(ECX = const RECT *pRect, EDX = pDst surface), plain RET
// (0x004f2dd2-7dc: POPx4, ADD ESP,0x84, RET; no stack args). Skin =
// g_pMenuEngine_5bda78 (menu.cpp reads it, never self): sprites[5] = +0x25c
// surface/+0x270 rcSrc/+0x280 w/+0x284 h, sprites[6] = +0x298/+0x2bc w,
// sprites[7] = +0x2d4/+0x2fc h. Eight pDst->vtbl+0x14 Blt calls (the hashed
// stub family): 1 TL (0x4f2b9e: flags 0x1000000, fx NULL), 2 TR (0x4f2be5:
// 0x1000800, fx dwDDFX=2), 3 BR (0x4f2c29: 6), 4 BL (0x4f2c6c: 4), 5 left edge
// (0x4f2cde: 0x1000000, fx NULL, STACK src RECT: 0,0,w6,bottom-2*h5 built at
// 0x4f2ca6-0x4f2cc4), 6 right edge (0x4f2d1c: 0x1000800, DDFX 2, same stack
// src RECT), 7 top edge (0x4f2d8c: 0x1000000, fx NULL, src RECT 0,0,right-2*w5,
// h7 at 0x4f2d4e-0x4f2d70), 8 bottom edge (0x4f2dcf: 0x1000800, DDFX 4, same
// stack src RECT). fx struct at [ESP+0x30]: dwSize 0x64 written once
// (0x4f2b53), dwDDFX per blit; fx+0x50 dwFillColor never written (garbage, the
// stub only reads the two written dwords - like 0x004ec630 above). Dst RECTs
// and both src RECTs live on the callee stack, so st_stub_blt_hash into
// 0x005b3a50/0x005bc34c is the only observation (no observable store in this
// body). Quirks kept: left/right edge src bottom = h(bottom-2h5) with w6, top/
// bottom edge src right = w-2w5 (menu.cpp comment "quirk kept").
typedef void (__attribute__((fastcall)) *FblBorders_t)(void *, void *);
RE_SELFTEST(0x004f2b40, "FileListBox_DrawListBoxBorders", 240)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x300);              // skin; last field +0x2fc
    st.fill(e, 0x300);
    *(volatile uint32_t *)0x005bda78 = (uint32_t)(uintptr_t)e;
    uint8_t *r = (uint8_t *)st.buf(1, 0x10);               // input RECT
    st.fill(r, 0x10);
    uint8_t *dstf = (uint8_t *)st.buf(2, 0x10);            // pDst (hashed self)
    st.fill(dstf, 0x10);
    *(uint32_t *)dstf = (uint32_t)(uintptr_t)st_surf_vtbl_hash;
    uint8_t *s5 = (uint8_t *)st.buf(3, 0x10);              // sprite surfaces: hashed
    uint8_t *s6 = (uint8_t *)st.buf(4, 0x10);              // as srcSurf args only
    uint8_t *s7 = (uint8_t *)st.buf(5, 0x10);
    st.fill(s5, 0x10); st.fill(s6, 0x10); st.fill(s7, 0x10);
    *(uint32_t *)s5 = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(uint32_t *)s6 = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(uint32_t *)s7 = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(uint32_t *)(e + 0x25c) = (uint32_t)(uintptr_t)s5;
    *(uint32_t *)(e + 0x298) = (uint32_t)(uintptr_t)s6;
    *(uint32_t *)(e + 0x2d4) = (uint32_t)(uintptr_t)s7;
    st.call<FblBorders_t>(r, dstf);
}

// 0x004f2de0: fastcall(ECX = const char *dirPath, EDX = const char *extName) +
// a 0x118-byte FortFindData BY VALUE on the stack, RET 0x118 (0x004f2f28/0x004f307f).
// FortFindData slots (asm, slot comments from the pack dump): +0x00 attrib
// ([ESP+0xec], TEST AL,0x10), +0x0c timeWrite dword ([ESP+0xf8] -> entry+0x304),
// +0x14 name ([ESP+0x100]). Entry = Mem_Alloc(0x314) 0x00523420 (live here, Q52
// SmartHeap block ignored); zeroed fields +0x30c/+0x308/+0x310, bytes +0x204/
// +0x104/+0x04 (0x004f2e03-0x004f2e21 - the guard is on the zeroing only, the
// original then uses EBX = 0 if the alloc failed, which does not happen here).
// Then strcpy entry+0x04 = dirPath, strcat entry+0x04 = name, strcpy entry+0x104
// = name (0x004f2e26-0x004f2ea1), entry+0x304 = timeWrite.
// DIRECTORY ARM: inlined strcat of the two-byte "\\" 0x0054527c onto fileName
// (0x004f2ec4-0x004f2ee6) and onto path (0x004f2ee8-0x004f2f0e), className[0] =
// AL = 0 (0x004f2f10), classId = -2 (0x004f2f16), return entry (RET 0x118).
// M145-13 (session 592), row t3_s0141 TRUE: bit 0x10 was forced in EVERY case,
// so the non-directory leg 0x004f2f2b-0x004f2f6e (extension strip
// fileName[n-4]=0 for n>=5, then VFS_Open 0x004dbcf0 on g_pFileManager_5eaec0)
// never ran. It is armed now with the proven M135i mock (st_font.cpp:424
// MockMgr_OpenFile4, reused below): a mock manager whose vtable slot +0x14
// (openFile4, ECX + 4 stack args, RET 0x10 per the 0x004dbcf0 dump in session
// 510) returns 0, so VFS_Open fails cleanly (0x004dbd14 JZ skips the observer
// list) and 0x004f2fbb JZ returns with classId/className untouched - the same
// arm the green 0x004fdb30 test runs. The OPEN-SUCCESS chain stays cold: magic
// read + x87_c3(magic, FLT_FORTFILE_VER_53d83c) (0x004f2fb6-0x004f2fd6), the
// 0x36/0x98 record classId arms, the g_ScrubStringTable0 lookup and
// VFS_CloseFile 0x004dbd80 all need a real CFileManager open-file registry,
// which the owner closed as unfunded headless scope in Q64 (2026-11-20,
// "VFS-registry paths are covered by the headless simulation and game runs").
// Fresh-heap rule (batch 5): the block address differs per side, so every field
// the create stores is hashed into st.ret; on the open-fail arm +0x00 (classId)
// is NEVER stored (menu.cpp:5786-89 "quirk kept") - the body must not read it
// there, or the two sides hash fresh-heap garbage.
struct StFortFindData { uint8_t b[0x118]; };
static void * __attribute__((thiscall)) st_fm_openfail(void *, void *, void *, void *, void *)
{
    return nullptr;                                       // openFile4 always fails
}
typedef void *(__attribute__((fastcall)) *CreateEntry_t)(const char *, const char *,
                                                         StFortFindData);
RE_SELFTEST(0x004f2de0, "FileListEntry_CreateFromFindData", 200)
{
    uint8_t *dir = (uint8_t *)st.buf(0, 0x40);              // dirPath
    st.fill(dir, 0x40);
    dir[st.range(0, 0x1f)] = 0; dir[0x3f] = 0;
    uint8_t *ext = (uint8_t *)st.buf(1, 0x10);              // extName
    st.fill(ext, 0x10);
    ext[st.range(0, 6)] = 0; ext[0xf] = 0;
    // mock manager + openFile4 (st_font.cpp MockMgr_OpenFile4 shape, M135i)
    void **mgrvt = (void **)st.buf(4, 0x18);
    memset(mgrvt, 0, 0x18);
    mgrvt[0x14 / 4] = (void *)&st_fm_openfail;
    uint8_t *mgr = (uint8_t *)st.buf(5, 0x10);
    st.fill(mgr, 0x10);
    *(uint32_t *)mgr = (uint32_t)(uintptr_t)mgrvt;
    *(volatile uint32_t *)0x005eaec0 = (uint32_t)(uintptr_t)mgr;   // g_pFileManager
    StFortFindData fd{};                                    // zero, then st.fill
    st.fill(fd.b, 0x118);
    int isDir = (int)st.range(0, 1);
    uint8_t at = (uint8_t)st.range(0, 0xff);
    fd.b[0] = isDir ? (uint8_t)(at | 0x10) : (uint8_t)(at & ~0x10u);
    fd.b[0x14 + (int)st.range(0, 0x1f)] = 0;                // name NUL within 0x20
    st.ignore(0x0056f920, 0x400);                           // SmartHeap control block
    void *e = st.call<CreateEntry_t>((const char *)dir, (const char *)ext, fd);
    uint32_t v = st_h32(0x811c9dc5u, e != 0 ? 1u : 0u);
    if (e) {
        uint8_t *p = (uint8_t *)e;
        static const uint32_t doff[] = {0x00, 0x304, 0x308, 0x30c, 0x310};
        for (int i = 0; i < 5; i++)
            if (isDir || doff[i] != 0x00)                   // +0x00 unset on open-fail
                v = st_h32(v, *(const uint32_t *)(p + doff[i]));
        v = st_h32(v, p[0x204]);                            // className[0]
        for (uint32_t o = 0x04; o < 0x304; o += 0x100)      // path and fileName
            for (uint32_t i2 = 0; i2 <= 0x100; i2++) {      // bytes up to NUL (incl.)
                v = st_h32(v, p[o + i2]);
                if (p[o + i2] == 0) break;
            }
    }
    st.ret(v);
}

// 0x004f3b50: thiscall(ECX = MenuWidgetFileListBox *self, [ESP+4] = text),
// RET 4 (c20400 at 0x004f3ce3). L = [self+0x84] label widget: L+0x28 rectX,
// L+0x2c rectY, L+0x30 renderedWidth, L+0x34 renderedHeight, L+0x0c text-buffer
// pointer, L+0x40 sub-object, L+0x00 vtable. Rect1 (textSurface fill,
// 0x004f3bb5-0x004f3bcb on [skin+0x12c]->vtbl+0x14, flags 0x1000400, fx NULL
// srcs): dst = {L+0x28, L+0x2c, L+0x28+L+0x30, L+0x2c+L+0x34+6}. Rect2 (same on
// [skin+0x128] workSurface): dst shifted by -skin+0x58/-skin+0x5c (0x004f3bd3-
// 0x004f3c0a). fx at [ESP+0x1c]: dwSize 0x64 (0x004f3b84) and dwFillColor at
// fx+0x50 = [ESP+0x6c], written ONLY when g_wPixelBpp_5bb3fc == 0x10 (0x004f3b94
// /0x004f3bf8: ConvertColor1555ToNative16Bit(0x3e0)/(0x405) then AND 0xffff);
// the bpp!=0x10 arm leaves fx+0x50 stack garbage, so this test pins bpp = 0x10
// (st_stub_fill_hash may only read written fx fields; that arm stays undriven).
// Then inline strlen+1 copy of text into [L+0x0c] (0x004f3c47-0x004f3c70,
// observable in a planted buffer), four slot-0 attach calls in the order
// sub(L+0x40)->vtbl[0](textSurf), L->vtbl[0](textSurf), sub(workSurf), L-
// >vtbl[0](workSurf) (0x004f3c72-0x004f3cce), and skin+0x10 = 0 (0x004f3cd9).
// Attach calls hash (self, surf) + count; blt calls hash dst RECT + both NULL
// args + flags + fx dwSize/dwFillColor.
static uint32_t __attribute__((stdcall)) st_stub_fill_hash(void *s, void *a, void *b,
        void *c, uint32_t d, void *e)
{
    volatile uint32_t *acc = (volatile uint32_t *)0x005b3a50;
    const int32_t *r1 = (const int32_t *)a;
    uint32_t v = *acc;
    v = v * 0x01000193u + (uint32_t)(uintptr_t)s;
    for (int i = 0; i < 4; i++) v = v * 0x01000193u + (uint32_t)r1[i];
    v = v * 0x01000193u + (uint32_t)(uintptr_t)b;      // NULL src surf (hashed, no deref)
    v = v * 0x01000193u + (uint32_t)(uintptr_t)c;      // NULL src RECT
    v = v * 0x01000193u + d;
    if (e) {   // only fx fields this body writes (dwSize +0, dwFillColor +0x50)
        v = v * 0x01000193u + ((const uint32_t *)e)[0];
        v = v * 0x01000193u + ((const uint32_t *)e)[0x14];
    } else v = v * 0x01000193u + 0xdeadbeefu;
    *acc = v;
    (*(volatile uint32_t *)0x005bc34c)++;
    return 0;
}
static uint32_t __attribute__((thiscall)) st_stub_attach_hash(void *self, void *surf)
{
    volatile uint32_t *acc = (volatile uint32_t *)0x005b3a50;
    uint32_t v = *acc;
    v = v * 0x01000193u + (uint32_t)(uintptr_t)self;
    v = v * 0x01000193u + (uint32_t)(uintptr_t)surf;
    *acc = v;
    (*(volatile uint32_t *)0x005bc34c)++;
    return 0;
}
static void *st_surf_vtbl_fill[28] = {
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_fill_hash, (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero };
static void *st_wgt_vtbl_attach[8] = { (void *)&st_stub_attach_hash, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_zero };
typedef void (__attribute__((thiscall)) *UpdSelFile_t)(void *, const char *);
RE_SELFTEST(0x004f3b50, "FileListBox_UpdateSelectedFileLabelWidget", 200)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x130);              // skin: +0x10 w, +0x58/5c
    st.fill(e, 0x130);                                     // frameRect, +0x128/12c
    *(volatile uint32_t *)0x005bda78 = (uint32_t)(uintptr_t)e;
    *(volatile uint16_t *)0x005bb3fc = 0x10;               // fx+0x50 always written
    uint8_t *self = (uint8_t *)st.buf(1, 0x88);            // the FileListBox widget
    st.fill(self, 0x88);
    uint8_t *lbl = (uint8_t *)st.buf(2, 0x44);             // label widget (fields to +0x40)
    st.fill(lbl, 0x44);
    uint8_t *ltext = (uint8_t *)st.buf(3, 0x100);          // [lbl+0xc] copy destination
    st.fill(ltext, 0x100);
    uint8_t *arg = (uint8_t *)st.buf(4, 0x40);             // text argument
    st.fill(arg, 0x40);
    arg[st.range(0, 0x1f)] = 0;                            // NUL within 0x20
    arg[0x3f] = 0;
    uint8_t *sub = (uint8_t *)st.buf(5, 0x10);             // lbl+0x40 sub-object
    st.fill(sub, 0x10);
    uint8_t *tsurf = (uint8_t *)st.buf(6, 0x10);           // skin+0x12c text surface
    st.fill(tsurf, 0x10);
    uint8_t *wsurf = (uint8_t *)st.buf(7, 0x10);           // skin+0x128 work surface
    st.fill(wsurf, 0x10);
    *(uint32_t *)tsurf = (uint32_t)(uintptr_t)st_surf_vtbl_fill;
    *(uint32_t *)wsurf = (uint32_t)(uintptr_t)st_surf_vtbl_fill;
    *(uint32_t *)sub   = (uint32_t)(uintptr_t)st_wgt_vtbl_attach;   // slot 0 attach
    *(uint32_t *)lbl   = (uint32_t)(uintptr_t)st_wgt_vtbl_attach;
    *(uint32_t *)(e + 0x128) = (uint32_t)(uintptr_t)wsurf;
    *(uint32_t *)(e + 0x12c) = (uint32_t)(uintptr_t)tsurf;
    *(uint32_t *)(lbl + 0x0c) = (uint32_t)(uintptr_t)ltext;
    *(uint32_t *)(lbl + 0x40) = (uint32_t)(uintptr_t)sub;
    *(uint32_t *)(self + 0x84) = (uint32_t)(uintptr_t)lbl;
    st.call<UpdSelFile_t>(self, (const char *)arg);
}

// ---------------------------------------------------------------------------
// 136i chunk 7 (session 423): the page-callback walk and the yard-screen
// dispatch arms.
// ---------------------------------------------------------------------------

// 0x004f3ee0: MenuPage_InvokeAllCallbacksRecursive - thiscall(ECX = page), RET 0
// (0x004f3ee0-0x004f3efb; the original is iterative, not recursive). Per page:
// MOV ECX,[ESI+0x20] (widget head), TEST ECX,ECX / JZ 0x004f3eef skips the call,
// else MOV EAX,[ECX] + CALL [EAX+0x18] - widget vtable slot 6, ECX still the
// WIDGET (0x004f3eea-0x004f3eec). Chain step: MOV EAX,[ESI+0x18] (page->next),
// TEST/JZ at 0x004f3ef2. Fixture: a 1..4 page chain in st.buf 0 (+0x18 next,
// +0x20 widgets, rest random noise), each widget head NULL or a fake widget in
// st.buf 1 whose +0x00 is st_wgt_vtbl_cb (slot index 6 = +0x18). The stub
// rolls the widget pointer and widget dwords +0x04..+0x0c into the .data acc
// 0x005b3a50 and counts calls into 0x005bc34c, so a wrong slot offset, swapped
// +0x18/+0x20 reads, a missing widgets guard, passing the page instead of the
// widget in ECX, or a walk that continues past the NULL next all change acc or
// count. page == NULL IS driven since M144-5: the original reads [0+0x20] at
// 0x004f3ee3 and faults at 0x20; the rebuild was changed to the same do-while
// (no entry guard), so both sides fault alike.
static uint32_t __attribute__((thiscall)) st_stub_pagecb_hash(void *w)
{
    volatile uint32_t *acc = (volatile uint32_t *)0x005b3a50;
    const uint32_t *p = (const uint32_t *)w;
    uint32_t v = *acc;
    v = v * 0x01000193u + (uint32_t)(uintptr_t)w;
    for (int i = 1; i < 4; i++) v = v * 0x01000193u + p[i];
    *acc = v;
    (*(volatile uint32_t *)0x005bc34c)++;
    return 0;
}
static void *st_wgt_vtbl_cb[8] = { (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero, (void *)&st_stub_zero,
    (void *)&st_stub_pagecb_hash, (void *)&st_stub_zero };
typedef void (__attribute__((thiscall)) *PageCbAll_t)(void *);
RE_SELFTEST(0x004f3ee0, "MenuPage_InvokeAllCallbacksRecursive", 240)
{
    int npages = (int)st.range(1, 4);
    uint8_t *pages = (uint8_t *)st.buf(0, 4 * 0x24);
    uint8_t *wgts  = (uint8_t *)st.buf(1, 4 * 0x20);
    st.fill(pages, 4 * 0x24);
    st.fill(wgts, 4 * 0x20);
    for (int i = 0; i < npages; i++) {
        uint8_t *pg = pages + i * 0x24;
        *(volatile uint32_t *)(pg + 0x18) =
            (i + 1 < npages) ? (uint32_t)(uintptr_t)(pg + 0x24) : 0u;
        if (st.range(0, 2) == 0) {                     // widgets guard arm 0x004f3ee8
            *(volatile uint32_t *)(pg + 0x20) = 0;
        } else {
            uint8_t *w = wgts + i * 0x20;
            *(uint32_t *)w = (uint32_t)(uintptr_t)st_wgt_vtbl_cb;
            *(volatile uint32_t *)(pg + 0x20) = (uint32_t)(uintptr_t)w;
        }
    }
    // M144-5 (review row, CONTROL_FLOW): drive the entry page == NULL arm. The
    // 1998 do-while reads [ESI+0x20] at 0x004f3ee3 with NO entry guard and faults
    // at address 0x20; the rebuild (menu.cpp, do-while mirror) now faults the same
    // way. Before the fix the C loop guard returned silently - a real divergence.
    if (st.range(0, 5) == 0)
        st.call<PageCbAll_t>((void *)0);
    else
        st.call<PageCbAll_t>(pages);
}

// 0x004f5220: FortYardScreen_UpdateAndRender - thiscall(ECX = CFortYardScreen *),
// RET 0 (0x004f5220-0x004f530b). Dispatch read THIS session from the pack asm:
// MOVSX EAX,byte [ESI+0x14] (int8_t m_activeState), CMP EAX,3 / JA 0x004f530a,
// then JMP dword [EAX*4+0x004f530c]. So EVERY state >= 4 and every negative
// state byte (0x80..0xff -> negative after MOVSX, above 3 as unsigned) takes
// the no-op arm 0x004f530a (POP ESI / RET), and case 3 (0x004f52cd) writes only
// byte 0 at +0x14 then RETs at 0x004f52d2 - it does NOT fall into case 0 (the
// table entry for 0 points at 0x004f52d3).
// M143r-6 (review 1126 blind row): states 0, 1 and 2 are now driven as well.
// The case bodies, straight from the disassembly read this session:
//  case 0 (0x004f52d3): CALL 0x004e90a0 (Tooltip_DestroyHover, works on the
//    global 0x005ef324) / CALL 0x004267f0 (Stratosphere_ClearScreenBuffers:
//    `if (DAT_005fe230 != 0)` then vtable +0x14 x8 + D3D_Present - NULL back
//    buffer = no-op) / PUSH 0x56c66c("winss"); CALL 0x005287b0 = CRT remove()
//    -> unlink("winss") / MOV byte [0x00558e88],1 / MOV [0x005b89b0],0x00426e60
//    / MOV [0x005bd504],0 / CALL 0x00509f80 (ResetAllMainMenuButtons).
//    The unlink is the reason the arm chdirs to the temp dir around the call:
//    the run marker file "winss" (game\winss and every build run dir has one)
//    must not be eaten by a test run; it is restored right after.
//  case 1 (0x004f5237): [ESI+0x170] counter, 0 -> CALL 0x004f7c80(ECX=ESI);
//    INC/store +0x170; byte [ESI+0x16]==0 -> CALL 0x004f75e0(ESI),
//    0x004f84e0(ESI), then PUSH [0x005b7878]; PUSH [0x005b7874];
//    CALL 0x004f5d40(ESI,...); if ([0x005b9a18]==0 && [ESI+0x170] > 6)
//    CALL 0x004f5e60; then CMP [ESI+0x164],[ESI+0x168] -> MOV byte
//    [ESI+0x11e],1 and MOV [ESI+0x168],[ESI+0x164]. The counter is pinned
//    non-zero (0x004f7c80 builds the proto-fortress render graph - that leg
//    stays for the in-game A/B) and 0x005b9a18 non-zero skips the input
//    handler 0x004f5e60 (live mouse + sound manager). One arm keeps byte
//    +0x16 = 0 so the 0x004f75e0/0x004f84e0/0x004f5d40 leg RUNS (paired
//    faults on the unfurnished fort yard are the honest outcome there).
//  case 2 (0x004f52b6): MOV ECX,[0x005b7a80] (the dialog object is a GLOBAL,
//    not a member) / CALL 0x005059a0 (CFileDialogScreen_UpdateAndRender) /
//    MOV dword [0x005b7be0],1. With DAT_005ba2dc (mode) not 2/8, the dialog's
//    +0x42 != 0xb (no net pump), +0x40 = 0 and DAT_00574b3c != 0, that body
//    runs FM_ClearMouse + Tooltip_DestroyHover, stores [0x005bd504] = 5, then
//    FUN_00505770 (archive/sprite cleanup, all-guarded on a zeroed object) and
//    crt_free([0x005b7a80]) - so the block must be HEAP, never an st.buf.
typedef void (__attribute__((thiscall)) *FysUpd_t)(void *);
RE_SELFTEST(0x004f5220, "FortYardScreen_UpdateAndRender", 160)
{
    // CRT/SmartHeap control block: the case-0 arm reaches CRT remove() 0x005287b0
    // ("winss") and the other arms touch CRT file state, which leaves blocks in the
    // allocator chain; 0x0056f974 is that chain head, so the cell differs between two
    // identical runs -> "global data differs: first at 0056f974" (FAIL 2026-12-02 full
    // suite: case 61, re-run: case 82 - never the same case, the Q52/Q92 recipe).
    st.ignore(0x0056f920, 0x400);
    uint8_t *s = (uint8_t *)st.buf(0, 0xa68);          // sizeof(CFortYardScreen)
    st.fill(s, 0xa68);
    int arm = (int)st.range(0, 6);
    // Pins for the three new arms (all values the case bodies READ).
    *(volatile uint32_t *)0x005ef324 = 0;             // Tooltip_DestroyHover target
    *(volatile uint32_t *)0x005fe230 = 0;             // back buffer: NULL -> 0x004267f0 no-op
    *(volatile uint32_t *)0x005b7fec = 0;             // 0x00509f80 button array: NULL -> skip
    *(volatile uint8_t  *)0x005ba2dc = 0;             // not 2/8 -> no cursor restore
    *(volatile uint32_t *)0x00574644 = 0;             // g_NetSession -> no net pump
    *(volatile uint32_t *)0x005b7cec = 0;
    *(volatile uint32_t *)0x005b7a80 = 0;             // the file-dialog object
    *(volatile uint32_t *)0x005b9a18 = 1;             // != 0: 0x004f5e60 and the dialog switch off
    *(volatile uint8_t  *)0x005bc4d0 = 0x5A;          // 0x00509f80 must clear it
    *(volatile uint32_t *)0x005bd504 = 0x5A5A5A5Au;   // case 0 -> 0, case 2 -> 5
    *(volatile uint32_t *)0x005b7be0 = 0;             // case 2 -> 1
    *(volatile uint32_t *)0x00574b3c = 1;             // the "[0x005bd504] = 5" leg
    int32_t v;
    if (arm == 0)      v = 3;                          // case 3: zeroes the byte
    else if (arm == 1) v = (int32_t)st.range(4, 8);     // JA default arm
    else if (arm == 2) v = (int32_t)st.range(0x80, 0xff); // MOVSX -> negative -> JA
    else if (arm == 3) v = 0;                          // teardown arm
    else if (arm <= 5) v = 1;                          // fort page update (skip / enter legs)
    else               v = 2;                          // file-dialog arm
    *(volatile int8_t *)(s + 0x14) = (int8_t)v;
    if (v == 1) {
        *(volatile uint32_t *)(s + 0x170) = 1;         // non-zero -> skip 0x004f7c80
        s[0x16] = (arm == 4) ? 1 : (uint8_t)st.range(0, 1);
        uint32_t a = st.rand(), b = st.range(0, 1) ? a : st.rand();
        *(volatile uint32_t *)(s + 0x164) = a;         // CMP +0x164 / +0x168
        *(volatile uint32_t *)(s + 0x168) = b;
        s[0x11e] = 0;
    }
    if (v == 2) {
        uint8_t *dlg = (uint8_t *)ST_MNU_MALLOC(0x560);   // freed by 0x005059a0's tail
        memset(dlg, 0, 0x560);
        *(volatile uint32_t *)0x005b9a18 = 0;             // the dialog switch runs
        *(volatile uint32_t *)0x005b7a80 = (uint32_t)(uintptr_t)dlg;
    }
    // remove("winss") must not eat the run marker of the folder we run in.
    char oldDir[260], tmpDir[260];
    int moved = 0;
    if (v == 0 && GetCurrentDirectoryA(sizeof oldDir, oldDir) != 0 &&
        GetTempPathA(sizeof tmpDir, tmpDir) != 0 && SetCurrentDirectoryA(tmpDir))
        moved = 1;
    st.call<FysUpd_t>(s);
    if (moved)
        SetCurrentDirectoryA(oldDir);
    st.ret((uint32_t)*(volatile uint32_t *)(s + 0x170));  // case-1 counter
    st.ret(s[0x11e]);                                     // case-1 change flag
    st.ret((uint32_t)*(volatile uint32_t *)0x005bd504);   // 0 / 5 / the pinned sentinel
}

// RE_SELFTEST_SKIP(0x004f5e60): CFortYardScreen_ProcessInputAndActions reads the live mouse
// hook manager (FM_GetLeftPress on 0x005b9cdc), plays sounds through the sound manager
// [0x005b78c8] (0x004f673b CALL 0x005220f0) and, in case 12, walks the proto fortress of the
// camera controller [0x005bde80] (+0x3d8c/+0x3d90 component list, +0x1d74 tech) and rebuilds
// the build trees - needs the fort yard running (M143-C2 removed the case-12 NULL tests,
// asm-read 0x004f674b..0x004f6795).

// ---------------------------------------------------------------------------
// 136i chunk 9 / last (session 424): the file-dialog overwrite-confirm step and
// input handlers, and the main-menu button reset pair.
// ---------------------------------------------------------------------------

// Shared button-array fixture for 0x00509f80 and 0x00508fb0. The global
// 0x005b7fec holds a POINTER to a 4-entry array (0x00509f9b MOV ESI,[EAX+EDI],
// EDI = 0,4,8,0xc), each entry a CMainMenuButton (menu.cpp:7392) whose embedded
// CAnimatedSprite sits at btn+0x30 (sprite.h:137): frames ptr btn+0x30,
// frameAccum btn+0x88 (sprite+0x58), frameCount WORD btn+0x8c (sprite+0x5c),
// frameChangedCount btn+0x84 (0x00509fa6 MOV [ESI+0x84],EBX).
// SetFrameIndex 0x00503e30 with idx 0 (the only argument here): WORD [sprite+0x5c]
// TEST/JZ 0x00503e34 -> no writes; else n = MOVSX, IDIV only when 0 > n-1
// (n <= 0), 0 % n = 0 either way, so sprite+0x58 = 0 and sprite+0x04 = frames[0]
// (the frames pointer must be live).
static void st_menu_btns(re_st_ctx &st, uint8_t *arr, uint8_t *btns, uint8_t *frams)
{
    st.fill(btns, 4 * 0x90);
    st.fill(frams, 0x40);
    for (int i = 0; i < 4; i++) {
        uint8_t *b = btns + i * 0x90;
        int on = (int)st.range(0, 3) != 0;                  // 3/4 of the slots live
        *(volatile uint32_t *)(arr + i * 4) = on ? (uint32_t)(uintptr_t)b : 0;
        *(uint32_t *)(b + 0x30) = (uint32_t)(uintptr_t)(frams + 0x20); // frames[]
        int mode = (int)st.range(0, 2);
        int fc = mode == 0 ? 0 : (int)st.range(0, 23) - 12; // 0 = no writes, else -12..11
        if (mode != 0 && fc == 0) fc = 7;
        *(int16_t *)(b + 0x8c) = (int16_t)fc;
    }
}

// 0x00509f80: ResetAllMainMenuButtons, cdecl RET 0 (0x00509f80-0x00509fc6).
// 0x00509f8a MOV byte [0x005bc4d0],BL clears g_bMainMenuChoice FIRST (before the
// 0x005b7fec NULL test 0x00509f8e-90), then loops EDI = 0,4,8,0xc (CMP 0x10 JL at
// 0x00509fbe-c1): per live button frameChangedCount 0, SetFrameIndex(0), byte +2
// and +3 = 0, WORD +4 = 0 (0x00509fb1-5f: MOV word [ESI+4],BX).
typedef void (__attribute__((cdecl)) *ResetBtns_t)(void);
RE_SELFTEST(0x00509f80, "ResetAllMainMenuButtons", 240)
{
    uint8_t *arr = (uint8_t *)st.buf(0, 0x10);
    uint8_t *btns = (uint8_t *)st.buf(1, 4 * 0x90);
    uint8_t *frams = (uint8_t *)st.buf(2, 0x40);
    int live = (int)st.range(0, 3) != 0;                    // 3/4: array present
    *(volatile uint32_t *)0x005b7fec = live ? (uint32_t)(uintptr_t)arr : 0;
    st_menu_btns(st, arr, btns, frams);
    *(volatile uint8_t *)0x005bc4d0 = (uint8_t)st.rand();   // must end 0 on every arm
    st.call<ResetBtns_t>();
}

// 0x00508fb0: CMainMenuBackground_ResetState, thiscall(ECX = bg) with a TAIL
// JMP 0x004e19e0 (FM_ClearMouse), so the frame is net RET 0 (0x00508fb0-0x00508fc5).
// Own stores: MOV byte [ECX+0x10],1 (visible flag) and MOV dword [ECX+4],0
// (redrawCount); then ResetAllMainMenuButtons 0x00509f80 (no args; the buttons
// fixture is the same as the test above) and the mouse-queue flush through the tail.
typedef void (__attribute__((thiscall)) *BgReset_t)(void *);
RE_SELFTEST(0x00508fb0, "CMainMenuBackground_ResetState", 200)
{
    uint8_t *bg = (uint8_t *)st.buf(0, 0x40);
    st.fill(bg, 0x40);
    uint8_t *arr = (uint8_t *)st.buf(1, 0x10);
    uint8_t *btns = (uint8_t *)st.buf(2, 4 * 0x90);
    uint8_t *frams = (uint8_t *)st.buf(3, 0x40);
    int live = (int)st.range(0, 3) != 0;
    *(volatile uint32_t *)0x005b7fec = live ? (uint32_t)(uintptr_t)arr : 0;
    st_menu_btns(st, arr, btns, frams);
    *(volatile uint8_t *)0x005bc4d0 = (uint8_t)st.rand();
    st.call<BgReset_t>(bg);
}

// 0x00508830: CFileDialogOverwriteConfirm_StepTransition, thiscall(ECX = self),
// RET 0, returns AL 1/0 (0x00508830-0x0050894e, object layout: step dword +0x00,
// state byte +0x40, iris floats +0x5c..+0x78, draw rect +0x84..+0x90, the
// CSpriteSurface (sprite.h:109) at +0x154: surface +0x154, rcDest +0x158..+0x164,
// rcSrc +0x168..+0x174).
// Four __ftol conversions through the original 0x005283d0 (0x00508836-0x005088a6)
// clamp iris60/68/70/78 against rcDest left/right/top/bottom into rect +0x84..0x90
// (JGE/JLE pairs seen at 0x0050884e/0x00508868/0x00508886/0x005088a4).
// Arm select 0x005088ac-0x005088b4: MOV EAX,[ESI]; INC; CMP 1; store; JL 0x00508903
// -> step <= -1 takes the CLAMPED-rect arm, step >= 0 the FULL-rect arm (0x005088b6:
// rect := rcDest verbatim, then state byte +0x40 = 6 and redrawCount +4 = 0, RET 1).
// The clamped arm ends with the four exact x87 updates 0x00508924-0x00508948:
//   [ESI+0x60] = [ESI+0x60] - [ESI+0x5c]   (FLD 0x00508924 / FSUB 0x00508927 / FSTP 0x0050892d)
//   [ESI+0x68] = [ESI+0x68] + [ESI+0x64]   (0x00508930/0x00508933/0x00508936)
//   [ESI+0x70] = [ESI+0x70] - [ESI+0x6c]   (0x00508939/0x0050893c/0x0050893f)
//   [ESI+0x78] = [ESI+0x78] + [ESI+0x74]   (0x00508942/0x00508945/0x00508948)
// no FXCH anywhere, so C float ops in that order mirror the asm. All inputs are
// exact small integers, so -ControlWord 007f (24-bit) cannot diverge.
// Both arms end in the surface-vtable call `CALL [ECX+0x14]` (0x005088ee / 0x00508921):
// the back buffer is the fake st_surf_vtbl_ok (slot +0x14 = st_stub_blt_ok, RET 0x18).
typedef char (__attribute__((thiscall)) *FdoStep_t)(void *);
RE_SELFTEST(0x00508830, "CFileDialogOverwriteConfirm_StepTransition", 240)
{
    uint8_t *s = (uint8_t *)st.buf(0, 0x500);
    st.fill(s, 0x500);
    uint8_t *bb = (uint8_t *)st.buf(1, 0x10);       // fake back-buffer surface
    *(uint32_t *)bb = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)bb;
    *(volatile uint32_t *)(s + 0x154) = 0;          // sprite surface (Blt arg, never read)
    // Iris floats as exact integers: +0x5c/+0x64/+0x6c/+0x74 are the per-frame
    // steps, +0x60/68/70/78 the current edges.
    int32_t iv = (int32_t)st.range(1, 64);
    *(float *)(s + 0x5c) = (float)iv;
    *(float *)(s + 0x64) = (float)iv;
    *(float *)(s + 0x6c) = (float)iv;
    *(float *)(s + 0x74) = (float)iv;
    *(float *)(s + 0x60) = (float)((int32_t)st.range(0, 6000) - 3000);
    *(float *)(s + 0x68) = (float)((int32_t)st.range(0, 6000) - 3000);
    *(float *)(s + 0x70) = (float)((int32_t)st.range(0, 6000) - 3000);
    *(float *)(s + 0x78) = (float)((int32_t)st.range(0, 6000) - 3000);
    for (int i = 0; i < 4; i++)
        *(int32_t *)(s + 0x158 + i * 4) = ((int32_t)st.range(0, 1200) - 600);  // rcDest
    for (int i = 0; i < 4; i++)
        *(int32_t *)(s + 0x168 + i * 4) = ((int32_t)st.range(0, 1200) - 600);  // rcSrc
    int32_t step = (int32_t)st.range(0, 4) - 2;     // -2..2: both JL arms
    *(int32_t *)(s + 0x00) = step;
    st.ret(st.call<FdoStep_t>(s));
}

// 0x00508ac0: CFileDialogOverwriteConfirm_ProcessInput, thiscall(ECX = self), RET 0
// (0x00508ac0-0x00508c66). Layout used: state byte +0x40, mode byte +0x41, hit code
// byte +0x7c, CSpriteSurface sprite_154 +0x154 (offsetX/offsetY +0x180/+0x184),
// the Cancel sprite +0x190, hover ptr +0x4d8, pOkNormal +0x4e4, pOkHover +0x4e8.
// 0x00508ac3 clears g_bCursorStyleTouched (0x005bb404) and 0x00508acd clears +0x4d8.
// Escape arm 0x00508ad7-0x00508b03: (!5ee5db || 5ee4d3) && 5ee1bb -> byte +0x40 = 8.
// Hit switch 0x00508b03-0x00508b17: 0 -> hover block; 7 -> OK arm; 8 -> Cancel arm;
// other -> hover block.
// Cancel arm (0x00508b1d): FM_GetLeftPress 0x004e1760 (stdcall, three NULL outs,
// ECX = 0x5b9cdc; returns g_SnapPressMods_5ee710 & 1 per fastmouse.cpp:262) ->
// SoundPlayChannel 0x005220f0 (cue 0x9c unless game mode byte 0x005ba2dc == 5),
// redrawCount +4 = 0, state byte = 3; then ALWAYS +0x4d8 = self+0x190 (0x00508b59).
// OK arm (0x00508b67): same press gate AND MOVSX byte +0x41 == 1 -> SoundPlayChannel,
// CFileDialogScreen_ExecuteFileSave 0x00508370 and state 8; that save arm is NOT
// driven here (mode +0x41 is never 1 when press && hit == 7), so ExecuteFileSave
// (file I/O + the live dialog) stays untested -> in-game A/B.
// Then ALWAYS +0x4d8 = pOkHover (0x00508baa).
// Hover block 0x00508bb6: sprite rc from hover +4/+8/+0x24/+0x28 minus the
// sprite_154 offsets (stack-local RECT, never compared), CSpriteSurface_BlitTransparentTo
// 0x00503550 (returns on self->surface == 0 - all hover sprites here have surface 0),
// CursorGallery_SetCursorStyle 0x004e7030 style 1 (gallery nCount 1 -> out of range,
// recipe st_menu.cpp:1210), and AddDirtyRect 0x004fed10 ONLY when g_bSoftwareBlit
// (0x005b7fe4) == 0 -> M143s arms BOTH ways with the tracker mock (see below).
// pOkNormal blit 0x00508c30 unless hit == 7 or pOkNormal NULL (pinned NULL).
// Finally SetCursorStyle(0) when 0x005bb404 still 0 (0x00508c4c-55).
// M143s (this session, asm read 0x00508ac0-0x00508c66 + callee 0x004fed10):
// g_bSoftwareBlit (0x005b7fe4) now varies both ways. AddDirtyRect leg 0x00508c0f-
// 0x00508c2b: ECX = [ESI + 0x114] (0x00508c23) = the CFileDialogScreen dirty-rect
// TRACKER inside self; PUSH &local_10 (stack RECT, 0x00508c1b LEA ECX,[ESP+4]),
// PUSH byte [0x005bc4d4] (page, 0x00508c15 MOV DL), PUSH hover+4 (arg1 RECT),
// CALL 0x004fed10 RET 0xc; +0x114 is a POINTER to the tracker (0x004fed3b faults
// when the capacity dword is stored there instead). Tracker layout per st_dialogs.cpp:489 mock and the
// callee asm: +0x00 capacity, +0x04 counts[page] array, +0x08 pa[page] (rect
// buffer for arg3 = &local_10), +0x0c pb[page] (buffer for arg1); rects 0x10 B
// (004fed51 SHL EDX,4), count++ at 0x004fee6c, FATAL 0x004ad770 if
// (s8)page >= [0x005b7bd4] (0x004fed21-25) or counts[page] == capacity
// (0x004fee53-5c) -> pin g_nDrawPage (0x005b7bd4) = 4, page 0..3, counts 0, cap 8.
// The hover (+0x4d8) RECT reads +4/+8/+0x24/+0x28 minus self+0x180/+0x184; the
// tracker and rect buffers are st.buf cell 4, compared wholesale both sides.
typedef void (__attribute__((thiscall)) *FdoInput_t)(void *);
RE_SELFTEST(0x00508ac0, "CFileDialogOverwriteConfirm_ProcessInput", 240)
{
    uint8_t *s = (uint8_t *)st.buf(0, 0x500);
    st.fill(s, 0x500);
    uint8_t *gal = (uint8_t *)st.buf(1, 0xa0);      // cursor gallery + fake bb, one slot
    st.fill(gal, 0xa0);
    *(int16_t *)(gal + 0x00) = 1;                   // nCount -> style 1 out of range
    *(uint32_t *)(gal + 0x18) = (uint32_t)(uintptr_t)(gal + 0x30);   // pSprites
    *(uint32_t *)(gal + 0x30 + 0x04) = 0;           // slot 0 currentFrame = 0
    uint8_t *bb = gal + 0x90;
    *(uint32_t *)bb = (uint32_t)(uintptr_t)st_surf_vtbl_ok;
    *(volatile uint32_t *)0x005b78dc = (uint32_t)(uintptr_t)gal;
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)bb;
    uint8_t *snd = (uint8_t *)st.buf(2, 0x398);     // sound mgr + channel table
    uint8_t *chan = (uint8_t *)st.buf(3, 0x1200);   // 0x1c/entry; *psVar1 == -1 exit
    st.fill(snd, 0x398);
    for (int i = 0; i < 0x1200; i += 2) *(uint16_t *)(chan + i) = 0xFFFF;
    *(uint32_t *)(snd + 0x394) = (uint32_t)(uintptr_t)chan;
    *(volatile uint32_t *)0x005b78c8 = (uint32_t)(uintptr_t)snd;

    // Escape gate bytes (0x005ee5db / 0x005ee4d3 / 0x005ee1bb).
    *(volatile uint8_t *)0x005ee5db = (uint8_t)(st.range(0, 1) ? 0 : (int)st.range(1, 0xff));
    *(volatile uint8_t *)0x005ee4d3 = (uint8_t)(st.range(0, 1) ? 0 : (int)st.range(1, 0xff));
    *(volatile uint8_t *)0x005ee1bb = (uint8_t)(st.range(0, 1) ? 0 : (int)st.range(1, 0xff));
    int press = (int)st.range(0, 1);                // FM_GetLeftPress mods & 1
    *(volatile uint8_t *)0x005ee710 = (uint8_t)(press ? 1 : 0);
    *(volatile uint8_t *)0x005ba2dc = (uint8_t)(st.range(0, 1) ? 5 : (int)st.range(0, 8));
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)st.range(0, 1);  // M143s: both ways
    *(volatile uint8_t *)0x005bb404 = (uint8_t)st.rand();   // cleared at entry

    int hitArm = (int)st.range(0, 3);               // 0 none, 1 OK(7), 2 Cancel(8), 3 other
    uint8_t hit = hitArm == 0 ? 0 : hitArm == 1 ? 7 : hitArm == 2 ? 8
                                                 : (uint8_t)(st.range(0, 6) + 9);
    s[0x7c] = hit;
    // mode byte: never 1 on the OK+press arm (0x00508370 ExecuteFileSave would run)
    int mode = (hit == 7 && press) ? (int)st.range(2, 0xff) : (int)st.range(0, 0xff);
    s[0x41] = (uint8_t)mode;
    *(uint32_t *)(s + 0x154) = 0;                   // sprite_154 surface (never read)
    *(uint32_t *)(s + 0x190) = 0;                   // Cancel sprite surface -> blit no-op
    *(uint32_t *)(s + 0x4e4) = 0;                   // pOkNormal NULL -> 0x00508c30 skipped
    uint32_t okH = st.range(0, 1) ? (uint32_t)(uintptr_t)(s + 0x1cc) : 0;
    *(uint32_t *)(s + 0x4e8) = okH;
    if (okH) *(uint32_t *)(s + 0x1cc) = 0;          // its surface too
    // M143s dirty-rect arm: 0x00508c23 `MOV ECX,[ESI+0x114]` -> self+0x114 holds a
    // POINTER to the CDirtyRectTracker object (header +0x00 capacity, +0x04
    // counts[page], +0x08 pa[page] ptr array for arg3, +0x0c pb[page] for arg1;
    // rects 0x10 B, 004fed51 SHL EDX,4). Tracker + arrays + rect slots all in
    // cell 4 (compared like every other st.buf). cap 8 -> the 0x004fee58 fatal
    // needs counts[page]==7, never reached (one AddDirtyRect per call).
    *(volatile uint8_t *)0x005b7bd4 = 4;                          // g_nDrawPage
    *(volatile uint8_t *)0x005bc4d4 = (uint8_t)st.range(0, 3);    // g_nBlitPage = arg2
    uint8_t *trk = (uint8_t *)st.buf(4, 0x300);
    st.fill(trk, 0x300);
    *(uint32_t *)(trk + 0x00) = 8;                                // capacity
    *(uint32_t *)(trk + 0x04) = (uint32_t)(uintptr_t)(trk + 0x10); // counts[4]
    *(uint32_t *)(trk + 0x08) = (uint32_t)(uintptr_t)(trk + 0x20); // pa[4]
    *(uint32_t *)(trk + 0x0c) = (uint32_t)(uintptr_t)(trk + 0x30); // pb[4]
    for (int i = 0; i < 4; i++) {
        *(uint32_t *)(trk + 0x10 + i * 4) = 0;                    // counts[page] = 0
        *(uint32_t *)(trk + 0x20 + i * 4) = (uint32_t)(uintptr_t)(trk + 0x40 + i * 0x50);
        *(uint32_t *)(trk + 0x30 + i * 4) = (uint32_t)(uintptr_t)(trk + 0x180 + i * 0x50);
    }
    *(uint32_t *)(s + 0x114) = (uint32_t)(uintptr_t)trk;          // tracker pointer
    st.call<FdoInput_t>(s);
}

// RE_SELFTEST_SKIP(0x005096a0): CMainMenuButton_ProcessHoverAndClick - the lazy
// tooltip arm (0x005097c6 CALL 0x00523420 Mem_Alloc(0x28), ctor 0x005047d0, freed
// via 0x00504b20 + 0x00523220 Mem_Free) stores malloc pointers into the compared
// self buffer (heap Q63 class); the click arm chains
// CMainMenuBackground_AdvanceLogoStateOnClick 0x00509320 (live g_pMenuBg_5bc4ac
// animation state) and SoundQueueChannel 0x005221e0 (sound-manager object, voice
// volume table). M138i audited the signedness sites against the pack asm dump
// instead: id_00/sound_count_01 are int8_t (menu.cpp:7440-7441), matching MOVSX
// byte [ESI] 0x005097dd (tooltip string index - 1) and MOVSX byte [ESI+1]
// 0x00509775 (CDQ/IDIV divisor; C % truncates toward zero like IDIV) - asmc-ok.
