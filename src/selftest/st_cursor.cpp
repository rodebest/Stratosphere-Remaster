// Differential self-tests for the cursor manager (src/game/cursor.cpp). See src/core/selftest.h.
#include "../core/selftest.h"

typedef void (__attribute__((thiscall)) *SetSuffix_t)(void *, const char *);
// 0x004e2240: thiscall(self, suffix), RET 4. NULL suffix -> byte 0 at self+0x24
// (0x004e224b MOV byte [ESI+0x24],AL with AL=0); else CRT_strncpy(self+0x24, suffix,
// 0x1f) (0x004e2259, zero-pads up to 0x1f bytes) and NUL at self+0x43 (0x004e2261).
// self buffer 0x44 bytes covers the last write (+0x43).
RE_SELFTEST(0x004e2240, "CSoftwareCursorManager_SetCursorFilenameSuffix", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x44);
    st.fill(self, 0x44);
    char *sfx = (char *)st.buf(1, 0x24);
    st.fill(sfx, 0x24);
    const char *arg;
    if (st.range(0, 3) == 0) {
        arg = NULL;
    } else {
        sfx[st.range(0, 0x1e)] = 0;  // NUL-terminate within 0x1f chars
        arg = sfx;
    }
    st.call<SetSuffix_t>(self, arg);
}

#include <windows.h>
typedef int (__attribute__((thiscall)) *ClipRects_t)(void *, int, int, RECT *, RECT *);
// 0x004e2b60: thiscall(self, x, y, pSrcRect, pDstRect), RET 0x10. Frame rect at
// self+0x60 (left/top/right/bottom, 0x004e2b60-0x004e2b81) shifted by x/y; bounds
// at self+0x10/0x14/0x18/0x1c. Four Jcc fails (0x004e2b85/8c/91/96) return 0 with
// no writes; else dst = max/min clip (0x004e2b98-0x004e2bcd) and src = dst minus
// x/y (0x004e2bd0-0x004e2bed), EAX=1.
// All rect fields drawn from -50..50 so both the fail and the clip path hit often.
// 140v (mutation sweep): every other case draws from -3..3 instead, so the exact ties of the
// four reject tests (a 1998 tie still clips: 0x004e2b85 JL, 0x004e2b8c JG, ...) and of the
// four max/min clamps come up many times per run; with -50..50 alone a "<" -> "<=" swap
// of the first reject test survived.
RE_SELFTEST(0x004e2b60, "CSoftwareCursorManager_ClipCursorRects", 800)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x70);
    const int offs[8] = {0x10, 0x14, 0x18, 0x1c, 0x60, 0x64, 0x68, 0x6c};
    const uint32_t span = st.range(0, 1) ? 6 : 100;
    const int half = (int)span / 2;
    for (int i = 0; i < 8; i++)
        *(int *)(self + offs[i]) = (int)st.range(0, span) - half;
    int x = (int)st.range(0, span) - half;
    int y = (int)st.range(0, span) - half;
    RECT *src = (RECT *)st.buf(1, sizeof(RECT));
    RECT *dst = (RECT *)st.buf(2, sizeof(RECT));
    st.fill(src, sizeof(RECT));
    st.fill(dst, sizeof(RECT));
    st.ret(st.call<ClipRects_t>(self, x, y, src, dst));
}

typedef void (__attribute__((thiscall)) *OffsetPt_t)(void *, int32_t *);
// 0x004e32e0 CCursorSprite_OffsetByHotspot (thiscall ECX=sprite, pPoint [E+4],
// RET 0x4, 004e32e0-0x004e32fa): [pPoint] -= [ECX+0x14], [pPoint+4] -= [ECX+0x18].
// The PUSH/POP ESI (004e32e7/0x004e32f6) is register save only.
RE_SELFTEST(0x004e32e0, "CCursorSprite_OffsetByHotspot", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x20); // +0x14/+0x18 hotspot x,y
    st.fill(self, 0x20);
    int32_t *pt = (int32_t *)st.buf(1, 8);
    st.fill(pt, 8);
    st.call<OffsetPt_t>(self, pt);
}

// --- CSoftwareCursorManager shutdown chain (0x004e1f00 / 0x004e1c00) ---------
// 0x004e1f00 Shutdown (thiscall ECX=self, RET 0; asm 004e1f00..0x004e1fe6 this
// session): PUSH 0 / CALL 0x004e2530 SetActiveCursorSprite(self, NULL) - with
// self+0x5c==0 (no current sprite) and self+0x58==1 the extractor path inside
// 0x004e2530 is a CS + [0x88]=-1 + SetEvent([0x130]) + CS sequence, no blit.
// Then: [self+0x98] != 0 -> vt[+8] Release (004e1f14-1b); store 0 to +0x98/+0x94;
// [self+0xd4] != 0 -> vt[+8] (004e1f34-37). [self+0x134] == -1 skips the worker
// join (004e1f46-49); else timeGetTime ([0x006007b0]) + SetEvent([self+0x130])
// ([0x00600580]) + [self+0x13c]=1, and the spin at 004e1f7a is skipped by
// [self+0x138] != 0 (004e1f72) - never let it run: it is a 1500 ms deadline loop
// on real time. [self+0x130] != 0 -> CloseHandle (invalid handle ok, result
// unchecked) and store 0 (004e1f88-99). [self+0x128] save-under count: loop
// vt[+0x20] on [self+0x48] count times (004e1fa7-0xc0); then [self+0x48] ->
// vt[+8] + clear (004e1fc2-cf); same for [self+0x44] (0x004e1fd2-df). All
// Release/UnLock targets are one mock object (st.buf vtable -> stubs).
// CRITICAL_SECTION self+0x140 is initialized by the body (repo pattern:
// st_menu.cpp:389) so 0x004e2530's Enter/Leave run on a live CS.
static int32_t __attribute__((stdcall)) Stub_cRel(void *self) { return 0; } // vt+8, 1 push -> RET 4
static int32_t __attribute__((stdcall)) Stub_cUnlock(void *self) { return 0; } // vt+0x20, 1 push -> RET 4

static void cursorShutdownFixture(re_st_ctx &st, uint8_t *self, uint32_t *relObj,
                                  uint32_t *relVt)
{
    relVt[0x08 / 4] = (uint32_t)(uintptr_t)&Stub_cRel;
    relVt[0x20 / 4] = (uint32_t)(uintptr_t)&Stub_cUnlock;
    relObj[0] = (uint32_t)(uintptr_t)relVt;
    st.fill(self, 0x160);
    // Every pointer slot MUST be explicitly zeroed: st.fill leaves random junk
    // there, and the 1998 code faults on the "NULL arm" values (first run:
    // MOV ECX,[EAX] AV at 004e1f18 for 56 of 60 cases).
    for (uint32_t off = 0x08; off <= 0xe4; off += 4) *(uint32_t *)(self + off) = 0;
    for (uint32_t off = 0x108; off <= 0x138; off += 4) *(uint32_t *)(self + off) = 0;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    *(uint32_t *)(self + 0x58) = 1; // SetActiveCursorSprite(NULL): skip blit
    const bool mock = st.range(0, 1) != 0; // ~50% each Release site mocked vs NULL
    *(uint32_t *)(self + 0x44) = mock ? (uint32_t)(uintptr_t)relObj : 0;
    if (st.range(0, 1)) *(uint32_t *)(self + 0x48) = (uint32_t)(uintptr_t)relObj;
    if (st.range(0, 1)) *(uint32_t *)(self + 0x98) = (uint32_t)(uintptr_t)relObj;
    if (st.range(0, 1)) *(uint32_t *)(self + 0xd4) = (uint32_t)(uintptr_t)relObj;
    // save-under count: the DEC at 004e1fb4 only runs when [self+0x48] != 0 -
    // count > 0 with a NULL surface SPINS FOREVER (004e1f9f..0x004e1fc0), the
    // 1998 state never pairs those; mirror that pairing here.
    *(int32_t *)(self + 0x128) = *(uint32_t *)(self + 0x48)
                                     ? (int32_t)st.range(0, 3) : 0;
    *(int32_t *)(self + 0x134) = st.range(0, 2) == 0 ? -1 : 0; // join skip / taken
    *(uint32_t *)(self + 0x130) = st.range(0, 1) ? 0x1234u : 0u; // (Set|Close)Handle invalid
    *(uint32_t *)(self + 0x138) = 1; // join loop always exits at first check
}

typedef void (__attribute__((thiscall)) *Shutdown_t)(void *);
RE_SELFTEST(0x004e1f00, "CSoftwareCursorManager_Shutdown", 60)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x160);
    uint32_t *relObj = (uint32_t *)st.buf(1, 8);
    uint32_t *relVt = (uint32_t *)st.buf(2, 0x28);
    cursorShutdownFixture(st, self, relObj, relVt);
    st.call<Shutdown_t>(self);
}

typedef void (__attribute__((thiscall)) *MgrDtor_t)(void *);
// 0x004e1c00 Dtor (thiscall, RET 0; 23 bytes): CALL 0x004e1f00, then
// DeleteCriticalSection([self+0x140]) via IAT [0x00600578] (004e1c08-0f). The CS
// is InitializeCriticalSection'ed by the body first (else RtlpWait on a zeroed
// CS), and DeleteCriticalSection on the live CS is symmetric on both sides.
RE_SELFTEST(0x004e1c00, "CSoftwareCursorManager_Dtor", 30)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x160);
    uint32_t *relObj = (uint32_t *)st.buf(1, 8);
    uint32_t *relVt = (uint32_t *)st.buf(2, 0x28);
    cursorShutdownFixture(st, self, relObj, relVt);
    st.call<MgrDtor_t>(self);
    // DeleteCriticalSection left poisoned dwords in the CS: zero it so the
    // buffer compare cannot see kernel-allocated event state.
    st.ignore((uintptr_t)(self + 0x140), 24);
}

typedef void (__attribute__((cdecl)) *CursorVoid_t)();
// 0x00427830 Cursor_Hide (cdecl RET 0; asm 00427830..0x004278c9 this session):
// SetCursor(NULL) via IAT [0x006006dc]; ShowCursor(0)/ShowCursor(1) via
// [0x00600734] until the show-count is exactly -1 (the loops converge to -1 no
// matter the count the previous side left behind - self-synchronizing across
// sides). Then if [0x00574bdc]==0 && [0x005fe364]!=0: three
// LoadCursorA([0x005749c0], "BLANK"@0x005455d0) + SetSystemCursor(OEM/OCER
// ids 0x7f00/0x7f02/0x7f8a) and set [0x00574bdc]=1. [0x005749c0] (hInst) is 0
// under selftest (WinMain never ran) -> LoadCursorA(NULL,"BLANK") is
// module-agnostic (OCR/OEM constants valid with NULL) - same result both sides.
// DELIBERATE DIVERGENCE (cursor.cpp header: "FIX: never change system
// cursors"): the rebuild omits the SetSystemCursor block entirely, so the
// differential can only pair the SetCursor/ShowCursor part. The fixture pins
// the ORIGINAL's own skip gate (flag != 0 OR option [0x005fe364] == 0), so
// neither side touches system cursors and [0x00574bdc] ends as pinned on both.
RE_SELFTEST(0x00427830, "Cursor_Hide", 20)
{
    if (st.range(0, 1)) {
        *(uint32_t *)0x00574bdc = 1; // already-replaced flag
    } else {
        *(uint32_t *)0x00574bdc = 0;
        *(uint32_t *)0x005fe364 = 0; // blank-cursor option off
    }
    st.call<CursorVoid_t>();
}

// 0x004278d0 Cursor_Restore (cdecl RET 0; asm 004278d0..0x00427946): if
// [0x00574bdc]!=0: three LoadCursorA(NULL, MAKEINTRESOURCE(id)) +
// SetSystemCursor(id, id) (restores the stock cursors over the BLANK ones,
// 004278e1..0x00427918) then [0x00574bdc]=0 (0042791a). Then ShowCursor(1) and
// converge the show-count to exactly 0 (JLE/JG/JL/JGE loops 0042792e-0x00427942).
// Same cross-side self-synchronization as Cursor_Hide.
RE_SELFTEST(0x004278d0, "Cursor_Restore", 40)
{
    *(uint32_t *)0x00574bdc = st.range(0, 1);
    st.call<CursorVoid_t>();
}

typedef uint32_t (__attribute__((thiscall)) *SetShift_t)(void *, int32_t);
// 0x004e1e80 CSoftwareCursorManager_SetCoordinateShiftScale (thiscall, shift
// [E+4], RET 4; asm 004e1e80..0x004e1ef6): EnterCriticalSection(self+0x140) via
// IAT [0x0060058c]; [self+0x4c]=shift; [self+0x118]=[self+0x11c]=0; then
// [self+0x120] = [self+0x110] shifted by shift (SAR when shift<0, SHL when >0,
// copy when 0; 004e1eb4-0x004e1ec4) and [self+0x124] = same on [self+0x114]
// (004e1ed0-0x004e1ee3); LeaveCriticalSection [0x00600618]; RET 1.
RE_SELFTEST(0x004e1e80, "CSoftwareCursorManager_SetCoordinateShiftScale", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x160);
    st.fill(self, 0x160);
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    *(uint32_t *)(self + 0x110) = st.rand();
    *(uint32_t *)(self + 0x114) = st.rand();
    const int32_t shift = ((int32_t)st.range(0, 62) - 31); // stay below the x86 32-mask
    st.ret(st.call<SetShift_t>(self, shift));
}

typedef uint32_t (__attribute__((thiscall)) *DestroySprite_t)(void *, void *);
// 0x004e24f0 CSoftwareCursorManager_DestroyCursorSprite (thiscall ECX=mgr,
// sprite [E+4], RET 4; asm 004e24f0..0x004e2520 this session): sprite==NULL ->
// RET 1 (004e24f7). If sprite == [mgr+0x5c] (active): CALL 0x004e2530(mgr,
// PUSH 0) - the extractor's NULL path needs the CS live and [mgr+0x58]=1
// (blit skip), clears [0x5c] and stores constants to +0x88/+0x8c/+0x90.
// Then surface = [sprite]: != 0 -> CALL surface->vt[+8] Release (004e250b-0e,
// RET 4 via Stub_cRel). free(sprite) via 0x00523220 (004e2512) - the sprite is
// crt_malloc'ed BY THIS RUN and freed BY THIS RUN (never carry heap across
// runs: the .data-reset heap re-init poisons old blocks, see st_scenevis.cpp
// 0x004dac60 notes). Always returns 1.
RE_SELFTEST(0x004e24f0, "CSoftwareCursorManager_DestroyCursorSprite", 40)
{
    // M136ad 2026-11-24: the sprite is crt_malloc'ed and freed inside each
    // run, so the SmartHeap control block at 0x0056f920.. (the 0x0056f974
    // residue cell) differs between two identical runs once the chunk's heap
    // usage grows (new 0x004d3f50/0x00537be0 tests). Ignore it, as the
    // st_vfs.cpp heap tests do; nothing in this test reads .data heap state.
    st.ignore(0x0056f920, 0x400);
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x160);
    st.fill(mgr, 0x160);
    for (uint32_t off = 0x08; off <= 0xe4; off += 4) *(uint32_t *)(mgr + off) = 0;
    InitializeCriticalSection((CRITICAL_SECTION *)(mgr + 0x140));
    *(uint32_t *)(mgr + 0x58) = 1;
    uint32_t *relObj = (uint32_t *)st.buf(1, 8);
    uint32_t *relVt = (uint32_t *)st.buf(2, 0x28);
    relVt[0x08 / 4] = (uint32_t)(uintptr_t)&Stub_cRel;
    relObj[0] = (uint32_t)(uintptr_t)relVt;
    void *sprite = NULL;
    switch (st.index % 4) {
    case 1: break;                                  // NULL sprite
    case 2:                                         // active sprite + live surface
        sprite = crt_malloc(8);
        *(uint32_t *)(mgr + 0x5c) = (uint32_t)(uintptr_t)sprite;
        *(uint32_t *)((uint8_t *)sprite) = (uint32_t)(uintptr_t)relObj;
        break;
    case 3:                                         // inactive + live surface
        sprite = crt_malloc(8);
        *(uint32_t *)((uint8_t *)sprite) = (uint32_t)(uintptr_t)relObj;
        break;
    default:                                        // inactive, surface NULL
        sprite = crt_malloc(8);
        *(uint32_t *)((uint8_t *)sprite) = 0;
        break;
    }
    st.ret(st.call<DestroySprite_t>(mgr, sprite));
    st.ret(*(uint32_t *)(mgr + 0x5c) == (uint32_t)(uintptr_t)sprite); // active cleared
}

static int32_t s_bltFails;
static int32_t __attribute__((stdcall)) Stub_blt6(
        void *self, void *a, void *b, void *c, void *d, void *e)
{ // surface->vt[+0x14] (IDirectDrawSurface::Blt): 6 pushes -> RET 0x18
    if (s_bltFails > 0) { s_bltFails--; return 1; } // DDERR_GENERIC stand-in
    return 0;
}
typedef void (__attribute__((stdcall)) *Blt6_t)(
        void *, void *, void *, void *, uint32_t, uint32_t);
// 0x004e2c10 CSoftwareCursorManager_RetryBltSurface (asm 004e2c10..0x004e2c56
// this session; the entry ECX is only PUSH'ed as scratch, never read):
// ESI=arg1 pDst; loop at 004e2c2d: CALL pDst->vt[+0x14](pDst, pDstRect, pSrc,
// pSrcRect, flags, fx) with 6 pushes (callee pops 0x18); EAX==0 -> done; else
// counter slot (starts 0x10, 004e2c25) DEC, loop while > 0 -> max 16 attempts;
// RET 0x18 (6 stack args). Pure COM mock; the stub's fail counter is a DLL
// static re-pinned by the body per side, so both sides see the same sequence.
RE_SELFTEST(0x004e2c10, "CSoftwareCursorManager_RetryBltSurface", 60)
{
    uint32_t *surf = (uint32_t *)st.buf(0, 8);
    uint32_t *vt = (uint32_t *)st.buf(1, 0x28);
    surf[0] = (uint32_t)(uintptr_t)vt;
    vt[0x14 / 4] = (uint32_t)(uintptr_t)&Stub_blt6;
    s_bltFails = (int32_t)st.range(0, 20); // >16: exhaust the 16 attempts
    void *r1 = st.buf(2, 0x10), *r2 = st.buf(3, 0x10);
    st.call<Blt6_t>(surf, st.range(0, 1) ? r1 : NULL,
                    st.range(0, 1) ? r2 : NULL,
                    st.range(0, 1) ? surf : NULL, st.rand(), st.rand());
    s_bltFails = 0;
}

typedef uint32_t (__attribute__((thiscall)) *SetClip_t)(void *, void *);
// 0x004e2c60 CSoftwareCursorManager_SetClipWindow (thiscall ECX=self, hWnd
// [E+4], RET 4; asm 004e2c60..0x004e2d40 this session): [self+0xfc]=hWnd
// (004e2c6e). hWnd==0 (004e2c74->): [self+0x104]=[self+0x100]=0 and the rect
// self+0x10..0x1c is copied to self+0x108..0x114 (004e2c76-0x9e). hWnd!=0:
// GetClientRect(hWnd, &self+0x108) via IAT [0x0060075c] (result UNCHECKED -
// a bogus HWND leaves the fill-garbage in place, identical on both sides),
// then y-slot [self+0x104] := old [self+0x10c] (!), x-slot [self+0x100] :=
// [self+0x108] (004e2cb1-0xcc6) and ClientToScreen([self+0xfc], &self+0x100)
// via [0x00600738] (again unchecked). Tail 004e2cd5: EDI=[self+0x4c] shift,
// CS [self+0x140] enter, [self+0x118]=[self+0x11c]=0, [self+0x120] =
// [self+0x110] and [self+0x124] = [self+0x114] shifted SAR/SHL by EDI (like
// 0x004e1e80), CS leave, RET 1.
RE_SELFTEST(0x004e2c60, "CSoftwareCursorManager_SetClipWindow", 30)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x160);
    st.fill(self, 0x160);
    for (uint32_t off = 0xfc; off <= 0x138; off += 4) *(uint32_t *)(self + off) = 0;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    void *hwnd = st.index % 3 == 0 ? NULL : (void *)(uintptr_t)0x1234u;
    for (uint32_t off = 0x10; off <= 0x1c; off += 4)
        *(uint32_t *)(self + off) = st.rand();
    *(uint32_t *)(self + 0x110) = st.rand();
    *(uint32_t *)(self + 0x114) = st.rand();
    *(int32_t *)(self + 0x4c) = ((int32_t)st.range(0, 62) - 31);
    st.ret(st.call<SetClip_t>(self, hwnd));
    // M145-43 (review 1126 row 0x004e2c60): the row's "st.range(-31, 31) wraps
    // unsigned" is STALE (the draw above is already the [-31,31] domain via
    // range(0,62)-31). Its other half is real: the InitializeCriticalSection
    // above was never closed - delete it so the body leaves no kernel CS blob
    // behind (balanced Enter/Leave inside the function, so this is safe).
    DeleteCriticalSection((CRITICAL_SECTION *)(self + 0x140));
}

static int32_t s_gdi60Fail;
static int32_t __attribute__((stdcall)) Stub_gdi60(void *self)
{ return s_gdi60Fail; } // save->vt[+0x60], 1 push -> RET 4
static int32_t __attribute__((stdcall)) Stub_rel6c(void *self)
{ return 0; }           // save->vt[+0x6c], 1 push -> RET 4
typedef void (__attribute__((thiscall)) *SaveBg_t)(void *, void *, void *, void *);
// 0x004e2a90 CSoftwareCursorManager_SaveBackgroundUnderCursor (thiscall ECX=self,
// surf [E+4], saveRect [E+8], screenRect [E+0xc], RET 0xc; asm 004e2a90..0x004e2b5d
// this session): save = [self+0x98]; NULL -> straight RET (004e2aa2).
// save->vt[+0x60]() (GetDDInterface, RET 4): nonzero -> save->vt[+0x6c]()
// (004e2ab5-0xbd). Then the Blt retry loop (004e2adb-0x004e2af8, max 16):
// save->vt[+0x14] with 6 pushes (save, rectA, surf, rectB, 0x01000000, 0) ->
// RET 0x18 = Stub_blt6; on failure DEC counter JG. After the Blt (success OR
// exhausted): copy RECT arg2 -> MANAGER[+0xac..0xb8], RECT arg3 ->
// MANAGER[+0xbc..0xc8], manager[+0x94]=1, manager[+0xcc]=manager[+0xf8]
// (004e2af0-0x004e2b53: EAX=[ESP+0x14] is SELF, pushed at 004e2a96 - first
// version wrote past a 0xb0-byte self buffer and AVed at 004e2b11).
RE_SELFTEST(0x004e2a90, "CSoftwareCursorManager_SaveBackgroundUnderCursor", 30)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x180);
    st.fill(self, 0x180);
    for (uint32_t off = 0x08; off <= 0x138; off += 4) *(uint32_t *)(self + off) = 0;
    uint32_t *save = (uint32_t *)st.buf(1, 8); // save-surface COM object
    uint32_t *saveVt = (uint32_t *)st.buf(2, 0x80);
    save[0] = (uint32_t)(uintptr_t)saveVt;
    saveVt[0x14 / 4] = (uint32_t)(uintptr_t)&Stub_blt6;
    saveVt[0x60 / 4] = (uint32_t)(uintptr_t)&Stub_gdi60;
    saveVt[0x6c / 4] = (uint32_t)(uintptr_t)&Stub_rel6c;
    *(uint32_t *)(self + 0x98) =
        st.range(0, 3) == 0 ? 0u : (uint32_t)(uintptr_t)save;
    s_gdi60Fail = st.range(0, 1);
    s_bltFails = (int32_t)st.range(0, 18);
    void *surf = st.buf(3, 8); // Blt source surface (arg not read past the stub)
    void *rSave = st.buf(4, 0x10);   // RECT read at 004e2b00-0x1f
    void *rScreen = st.buf(5, 0x10); // RECT read at 004e2b22-0x4a
    st.fill(rSave, 0x10);
    st.fill(rScreen, 0x10);
    st.call<SaveBg_t>(self, surf, rSave, rScreen);
    s_bltFails = 0; s_gdi60Fail = 0;
}

static uint32_t *s_cbCap;
static void __attribute__((fastcall)) Stub_mouseCb(void *uMsg, void *pPt)
{ // 004e35e5 CALL EDI fastcall: ECX = uMsg, EDX = &stack POINT(x,y)
    if (s_cbCap) {
        s_cbCap[0] = (uint32_t)(uintptr_t)uMsg;
        s_cbCap[1] = *(uint32_t *)pPt;
        s_cbCap[2] = ((uint32_t *)pPt)[1];
    }
}
typedef void (__attribute__((thiscall)) *PostMouse_t)(void *, uint32_t);
// 0x004e3580 CSoftwareCursorManager_PostMouseEventToWindow (thiscall ECX=self,
// uMsg [E+4], RET 0x4; asm 004e3580..0x004e3685 this session): cb=[self+0x174];
// cb != 0 -> scaled point: [self+0x70]/[self+0x74] shifted SAR/SHL by
// [self+0x4c] (same idiom as 0x004e1e80) into a stack POINT, then CALL cb
// fastcall(ECX=uMsg, EDX=&POINT) (captured by Stub_mouseCb into s_cbCap).
// Then GetAsyncKeyState(0x11/0x10) ([0x0060074c]) -> EBP bits 8/4 (real key
// state of the harness process - NOT observable: EBP is only a PostMessageA
// parameter), button bytes [self+0x158/0x159/0x15a] -> bits 1/2/0x10; re-scales
// x,y, packs (y&0xffff)<<16|(x&0xffff) as lParam and PostMessageA([self+0],
// uMsg, EBP, lParam) via [0x006006bc] - [self+0] pinned NULL (thread-post,
// return unchecked, queue not compared). RET 0x4.
RE_SELFTEST(0x004e3580, "CSoftwareCursorManager_PostMouseEventToWindow", 40)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x180);
    st.fill(self, 0x180);
    for (uint32_t off = 0; off <= 0x84; off += 4) *(uint32_t *)(self + off) = 0;
    *(uint32_t *)(self + 0x70) = st.rand();
    *(uint32_t *)(self + 0x74) = st.rand();
    *(int32_t *)(self + 0x4c) = ((int32_t)st.range(0, 62) - 31);
    self[0x158] = (uint8_t)st.range(0, 1);
    self[0x159] = (uint8_t)st.range(0, 1);
    self[0x15a] = (uint8_t)st.range(0, 1);
    uint32_t *cap = (uint32_t *)st.buf(1, 0x0c);
    s_cbCap = cap;
    *(uint32_t *)(self + 0x174) =
        st.range(0, 2) == 0 ? 0u : (uint32_t)(uintptr_t)&Stub_mouseCb;
    st.call<PostMouse_t>(self, st.range(0x200, 0x20a)); // WM_LBUTTONDOWN..
    s_cbCap = NULL;
}

typedef void (__attribute__((thiscall)) *MgrCtor_t)(void *);
// 0x004e1a50 CSoftwareCursorManager_Ctor (thiscall ECX=self, RET 0; asm
// 004e1a50..0x004e1bf3 this session): constant field init ([+4..+c]=0,
// +0x130=0, +0x134=-1, +0x138=1, +0x88/0x8c=-1/0, +0x78/0x7c=-1, +0x50=0x258,
// +0x58=1, ...); SetRect(self+0x10, 0,0,0,0) via IAT [0x00600730] (004e1a69,
// 5 pushes) and SetRect(self+0x9c,0,0,0,0) (004e1af9); InitializeCriticalSection
// (self+0x140) via [0x00600588] (004e1aa7 - contents compare equal: both sides
// run on one thread); RegisterWindowMessageA("FastMouseSyncAcquire"@0x0056bbec)
// via [0x006006d8] (004e1b1c) stored to [self+0x12c] - the SAME id is returned
// once the name is registered, so sides agree; rect self+0x10 -> self+0x108
// copy (004e1b22-0x5d); the 0x004e1e80-style shift block with EDI=[self+0x4c]=0
// (identity); zeroing of +0x158..+0x174 fields; returns EAX=self (not checked).
// No heap, no thread: 0x004e1c20 InitializeDirectInputAndThread is the thread
// creator, NOT the ctor.
RE_SELFTEST(0x004e1a50, "CSoftwareCursorManager_Ctor", 10)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x180);
    st.fill(self, 0x180);
    st.call<MgrCtor_t>(self);
}

// RE_SELFTEST_SKIP(0x004e1c20): CSoftwareCursorManager_InitializeDirectInputAnd
// Thread (Ghidra decompile read 2026-11-24): success path calls
// DirectInputCreateA(5,0x500,&self[0x11]) then the device vtable chain
// CreateDevice(+0xc, &c_dfDIMouse), SetDataFormat(+0x2c), SetProperty(+0x34),
// SetEventNotification(+0x30, CreateEventA handle) and Acquire(+0x1c), a
// SetEvent + 1500 ms timeGetTime wait loop on self[0x4e], and finally
// Sys_ThreadCreate(LAB_004e3300) + SetThreadPriority: a REAL input-poll worker
// thread that keeps writing manager fields after the test body returns
// (corrupts the compared state of the next case), and DI acquire depends on
// window focus / device presence - nondeterministic across side-runs by
// construction. The deterministic head (SetRect / GetClientRect+ClientToScreen
// gate / SetCoordinateShiftScale) is covered by the 0x004e1e80 and 0x004e2c60
// tests.

static uint32_t __attribute__((stdcall)) Stub_m1c(void *obj)
{ ((uint32_t *)obj)[1]++; return 0; }    // vt[+0x1c]: PUSH obj -> RET 4
static uint32_t __attribute__((stdcall)) Stub_m20(void *obj)
{ ((uint32_t *)obj)[2]++; return 0; }    // vt[+0x20]: PUSH obj -> RET 4
typedef uint32_t (__attribute__((thiscall)) *HandleWinMsg_t)(
    void *, uint32_t, uint32_t, uint32_t, int32_t);
// 0x004e1ff0 CSoftwareCursorManager_HandleWindowMessage (thiscall ECX=self,
// args hwnd/msg/wp/lp, RET 0x10; asm 004e1ff0..0x004e21fc fully disassembled
// 2026-11-24): [self+4]==0 -> RET. msg == [self+0x12c] (registered
// FastMouseSync id): [self+0x48] NULL -> RET; lp!=0 -> PUSH obj; CALL
// [vt+0x1c], INC [self+0x128] (004e2180); lp==0 -> CALL [vt+0x20], DEC
// (004e21c4). msg 3/5 (WM_MOVE/WM_SIZE): if [self+0xfc]==0 copy self+0x10..0x1c
// -> self+0x108..0x114 with 0x100/0x104 zeroed, else GetClientRect(self+0xfc,
// self+0x108) (bogus hwnd: rect keeps pinned values) + ClientToScreen; then
// EnterCriticalSection(self+0x140), 0x118/0x11c=0, SAR/SHL self+0x110/0x114 by
// [self+0x4c] (SAR both arms when negative: 004e212e NEG;SAR) -> 0x120/0x124,
// LeaveCS. msg 6 (WM_ACTIVATE): (wp&0xffff)==1|2 -> INC arm else DEC
// (004e204b-0x004e2077); obj NULL -> RET. msg 0x112: IsWindow(arg1) twice
// (bogus hwnd FALSE): FALSE && count!=0 -> DEC arm; else RET.
// 0x211/0x231 -> DEC arm; 0x212/0x232 -> GetActiveWindow +
// PostMessageA(arg1, [self+0x12c], 0, active==arg1) (bogus hwnd: FALSE,
// unchecked; same child state both sides). Other msgs -> RET unchanged.
// Mock obj: st.buf(5): obj[0]=vt (st.buf 6, slots 7/8 = stubs), obj[1]/obj[2]
// = INC/DEC call counters (buffer-compared).
RE_SELFTEST(0x004e1ff0, "HandleWindowMessage", 24)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x158);
    st.fill(self, 0x100);
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    uint32_t *obj = (uint32_t *)st.buf(5, 0x10);
    uint32_t *vt = (uint32_t *)st.buf(6, 0x30);
    obj[0] = (uint32_t)(uintptr_t)vt; obj[1] = 0; obj[2] = 0;
    vt[7] = (uint32_t)(uintptr_t)&Stub_m1c;
    vt[8] = (uint32_t)(uintptr_t)&Stub_m20;
    *(uint32_t *)(self + 0x100) = 0; // output rect slots (0x100..0x124)
    for (uint32_t off = 0x104; off <= 0x124; off += 4)
        *(uint32_t *)(self + off) = 0;
    *(uint32_t *)(self + 0x12c) = 0x4020;
    *(int32_t *)(self + 0x4c) = -3 + (int32_t)(st.index % 7); // shift -3..3
    const uint32_t haveObj = st.index % 4 != 3;
    *(uint32_t *)(self + 0x48) = haveObj ? (uint32_t)(uintptr_t)obj : 0;
    *(int32_t *)(self + 0x128) = (int32_t)st.range(0, 5);
    const int32_t arm = st.index % 12;
    *(uint32_t *)(self + 4) = arm == 0 ? 0 : 1;
    uint32_t msg = 0x111; // default: unmatched
    int32_t wp = 0, lp = 0;
    switch (arm) {
    case 1: case 2: case 3: msg = 0x4020; lp = arm == 1; break;
    case 4: case 5:         msg = 0x112; break;
    case 6:                 msg = 3; *(uint32_t *)(self + 0xfc) = 0; break;
    case 7:                 msg = 5; *(uint32_t *)(self + 0xfc) = 0x1234; break;
    case 8:                 msg = 6; wp = 1; break;
    case 9:                 msg = 6; wp = 3; break;
    case 10:                msg = (st.index % 2) ? 0x211u : 0x231u; break;
    case 11:                msg = (st.index % 2) ? 0x212u : 0x232u; break;
    default: *(uint32_t *)(self + 0xfc) = 0x1234; break; // arm 0-5 hwnd gate
    }
    if (arm != 6 && arm != 7) *(uint32_t *)(self + 0xfc) =
        (arm % 2) ? 0x1234u : 0u;
    st.call<HandleWinMsg_t>(self, 0x1234u, msg, (uint32_t)wp, lp);
    DeleteCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    st.ret(obj[1]); st.ret(obj[2]); // INC/DEC stub call counts
}

// RE_SELFTEST_SKIP(0x004e2270): CSoftwareCursorManager_LoadAnimatedCursor
// (Ghidra decompile read 2026-11-24): after building local_80 = name +
// extension [self+0x24] it does crt_operator_new(0xb0) then
// DDrawUtil_LoadBitmapSurface (real DirectDraw surface creation - the selftest
// child installs no hooks, so this executes the original 1998 loader against
// uninitialized DDraw globals) and stores timeGetTime()+param_4 at sprite
// +0xac (piVar2[0x2b]) - nondeterministic content even if the surface mock
// worked; the return value is a fresh heap block. The only deterministic path
// is the [self+4]==0 early return, which the 0x004e1ff0 gate arm already
// covers at dispatcher level.

static int32_t s_flipFails;
static uint32_t __attribute__((stdcall)) Stub_flip2(void *o, uint32_t f, uint32_t p)
{ if (s_flipFails > 0) { s_flipFails--; return 1; } return 0; } // RET 8
static uint32_t __attribute__((stdcall)) Stub_f58(void *o, int32_t a, int32_t b)
{ return 0; }                                                    // RET 8
// Shared COM-shaped manager fixture for the three blit-path tests
// (0x004e2880/0x004e2d50/0x004e3080, Ghidra decompiles read 2026-11-24):
// self = st.buf(0,0x158) (+0x140 CS initialized in-body), one SHARED vtable
// vt (st.buf 1, 0x80) with +0x14 Stub_blt6, +0x2c Stub_flip2, +0x58 Stub_f58,
// +0x60 Stub_gdi60, +0x6c Stub_rel6c and vt[0]=vt (the 0x00428070 chain
// *surf -> vt; *vt -> the +0x60 target resolves through it); obj st.buf(2)
// serves as [self+4]/[8]/[0xc]/[0x98]/[0xd4]. sprite = st.buf(3,0xc0):
// hotspot +0x14/+0x18 filled, anim +0x9c pinned 1..2, +0xac = 0xFFFFFFFF so
// the timeGetTime frame-advance loop (004e28aa-0x004e28d5, inherently
// wall-clock dependent) never iterates; its body stays unarmable - noted.
// Clip rect [self+0x10..0x1c]=(0,0,640,480); extents +0x60/0x64=0,
// +0x68=24, +0x6c=32; position +0x100/+0x104 random inside (hit) or far out.
struct CBlitPins {
    int32_t shift; int32_t fx, fy; int hit; int32_t posX, posY;
    uint32_t f54, f94, f1f8, fcc; int nframes; int haveSprite;
    int bltF, flipF, gdiF;
};
static void cursorBlitFixture(uint8_t *self, uint32_t *vt, uint32_t *obj,
                              uint8_t *sprite, const CBlitPins &p)
{
    for (uint32_t off = 0; off < 0x140; off += 4) *(uint32_t *)(self + off) = 0;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    vt[0x00 / 4] = (uint32_t)(uintptr_t)vt;
    vt[0x14 / 4] = (uint32_t)(uintptr_t)&Stub_blt6;
    vt[0x2c / 4] = (uint32_t)(uintptr_t)&Stub_flip2;
    vt[0x58 / 4] = (uint32_t)(uintptr_t)&Stub_f58;
    vt[0x60 / 4] = (uint32_t)(uintptr_t)&Stub_gdi60;
    vt[0x6c / 4] = (uint32_t)(uintptr_t)&Stub_rel6c;
    obj[0] = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)(self + 0x18) = 640; *(uint32_t *)(self + 0x1c) = 480;
    *(uint32_t *)(self + 0x68) = 24;  *(uint32_t *)(self + 0x6c) = 32;
    *(uint32_t *)(self + 4) = (uint32_t)(uintptr_t)obj;
    *(uint32_t *)(self + 8) = (uint32_t)(uintptr_t)obj;
    *(uint32_t *)(self + 0xc) = (uint32_t)(uintptr_t)obj;
    *(uint32_t *)(self + 0x98) = (uint32_t)(uintptr_t)obj;
    *(uint32_t *)(self + 0xd4) = (uint32_t)(uintptr_t)obj;
    *(int32_t *)(self + 0x4c) = p.shift;
    *(int32_t *)(self + 0x70) = p.fx;
    *(int32_t *)(self + 0x74) = p.fy;
    *(int32_t *)(self + 0x100) = p.posX;
    *(int32_t *)(self + 0x104) = p.posY;
    *(uint32_t *)(self + 0x54) = p.f54;
    *(uint32_t *)(self + 0x94) = p.f94;
    *(uint32_t *)(self + 0xf8) = p.f1f8;
    *(uint32_t *)(self + 0xcc) = p.fcc;
    memset(sprite, 0xA5, 0xc0); // fixed pattern (st.fill is body-local)
    *(int32_t *)(sprite + 0x9c) = p.nframes;
    *(int32_t *)(sprite + 0xa0) = 0;
    *(int32_t *)(sprite + 0xa8) = 0;
    *(uint32_t *)(sprite + 0xac) = 0xFFFFFFFFu; // timeGetTime loop: never fires
    *(uint32_t *)(self + 0x5c) =
        p.haveSprite ? (uint32_t)(uintptr_t)sprite : 0u;
    s_bltFails = p.bltF;
    s_flipFails = p.flipF; // >0: 16 Sleep(0x14) retries (~0.3 s)
    s_gdi60Fail = p.gdiF;  // ReLoadBitmapSurface risk: 0 whenever hit!=0
}
// Body-side pin sampler (st.* is RE_SELFTEST-body-local):
#define BLIT_PINS(p)                                                        \
    CBlitPins p;                                                            \
    p.shift  = -3 + (int32_t)(st.index % 7);                                \
    p.fx     = ((int32_t)st.range(0, 2000) - 1000);                              \
    p.fy     = ((int32_t)st.range(0, 2000) - 1000);                              \
    p.hit    = (int)st.range(0, 1);                                         \
    p.posX   = p.hit ? (int32_t)st.range(0, 600) : 5000;                    \
    p.posY   = p.hit ? (int32_t)st.range(0, 440) : 5000;                    \
    p.f54    = st.range(0, 2); p.f94 = st.range(0, 2);                      \
    p.f1f8   = st.range(0, 2) ? 1u : 0u; p.fcc = st.range(0, 1);            \
    p.nframes = 1 + (int)st.range(0, 1); p.haveSprite = (int)st.range(0, 2);\
    p.bltF   = (int)st.range(0, 3); p.flipF = (int)st.range(0, 2);          \
    p.gdiF   = p.hit ? 0 : (int)st.range(0, 1)
// NOTE: #define continuation lines must carry NO trailing // comment (a
// backslash-continued line comment eats the macro body).

typedef int (__attribute__((thiscall)) *FlipSw_t)(void *, void *, uint32_t);
// 0x004e2d50 FlipWithSoftwareCursor (thiscall, RET 8 = 2 stack args; Ghidra
// 2026-11-24): [self+8]==0 -> RET 0. EnterCS(self+0x140).
// [self+0x54]!=0 && [self+0x20]==0: [self+0xd0]=[self+0x94]; if 0x94!=0 copy
// +0xac..0xc8 -> +0xd8..0xf4, d4->vt[+0x60] (fail -> +0x6c else 16x vt[+0x14]
// Blt retry, no Sleep), then sprite+clip arm via ClipCursorRects(FixedToPixel
// (0x74)+...) with SaveBg+BltToSurface on hit. Flip loop: [self+8]->vt[+0x2c]
// (surf,flags) x<=16 with Sleep(0x14) between; RET result iVar4.
// Success path: [self+0xf8] = ([self+0xf8]==0); 0x54!=0: 0x20==0 -> d4 restore
// (RetryBltSurface 0x004e2c10 armed separately), else [self+0x98] lock/Blt
// chain then 0x94=0 then 0x94=1; [self+0xcc]=[self+0xf8]; LeaveCS.
RE_SELFTEST(0x004e2d50, "FlipWithSoftwareCursor", 30)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x158);
    uint32_t *vt = (uint32_t *)st.buf(1, 0x80);
    uint32_t *obj = (uint32_t *)st.buf(2, 8);
    uint8_t *spr = (uint8_t *)st.buf(3, 0xc0);
    (void)st.buf(4, 8); (void)st.buf(5, 8);
    BLIT_PINS(pins);
    cursorBlitFixture(self, vt, obj, spr, pins);
    if (st.index % 6 == 5) *(uint32_t *)(self + 8) = 0; // gate arm
    const int rv = st.call<FlipSw_t>(self,
        st.range(0, 2) ? (void *)obj : (void *)0, st.range(0, 3));
    st.ret(rv);
    DeleteCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    s_bltFails = 0; s_gdi60Fail = 0; s_flipFails = 0;
}

typedef void (__attribute__((thiscall)) *UpdBlit_t)(void *, void *, uint32_t,
                                                    uint32_t);
// 0x004e2880 UpdateAndBlitCursor (thiscall, RET 0xc = 3 stack args, RET void;
// Ghidra 2026-11-24): scaled pos from [self+0x70]/[0x74] by [self+0x4c]
// (<< when NEGATIVE - opposite of HandleWindowMessage; mirrored); sprite anim
// loop (timeGetTime-gated, see fixture note: [spr+0xac] pinned high so the
// loop never runs); early RET when param3==0 && [self+0x78]==scaled; else
// param2!=0: param4!=0 -> [self+4]->vt[+0x58](1,0); [self+0x94]!=0 -> save
// chain (0x98 vt[+0x60] fail->+0x6c else RetryBltSurface([8]/[0xc], +0xbc..)),
// 0x94=0; sprite arm: ClipCursorRects([self+0x100]+scaled - [spr+0x14], ...)
// hit -> SaveBg + BltToSurface; finally [self+0x78]/[0x7c] = scaled.
RE_SELFTEST(0x004e2880, "UpdateAndBlitCursor", 30)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x158);
    uint32_t *vt = (uint32_t *)st.buf(1, 0x80);
    uint32_t *obj = (uint32_t *)st.buf(2, 8);
    uint8_t *spr = (uint8_t *)st.buf(3, 0xc0);
    (void)st.buf(4, 8); (void)st.buf(5, 8);
    BLIT_PINS(pins);
    cursorBlitFixture(self, vt, obj, spr, pins);
    if (st.index % 6 == 5) { // early-return arm: force prev == scaled, param3=0
        *(int32_t *)(self + 0x4c) = 0;
        *(int32_t *)(self + 0x78) = *(int32_t *)(self + 0x70);
        *(int32_t *)(self + 0x7c) = *(int32_t *)(self + 0x74);
    }
    st.call<UpdBlit_t>(self, st.range(0, 3) ? (void *)obj : (void *)0,
                       st.range(0, 2), st.range(0, 2));
    DeleteCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    s_bltFails = 0; s_gdi60Fail = 0; s_flipFails = 0;
}

typedef uint32_t (__attribute__((thiscall)) *BlitDirty_t)(
    void *, uint32_t, uint32_t, uint32_t, uint32_t);
// 0x004e3080 BlitDirtyRectsWithSoftwareCursor (thiscall, RET 0x10 = 4 stack
// args, RET 0; Ghidra 2026-11-24): EnterCS(0x140); [self+0x94]!=0 restore
// chain (0x98 lock -> +0x6c or 16x [self+8]->vt[+0x14] Blt with rect pairs
// +0xbc/+0xac), then 0x94=0. Dirty loop: count param_5>0, per-rect
// [self+8]->vt[+0x14](surf, param_2+k*0x10, param_3, param_4+k*0x10, ...) x<=16
// (pointers never dereferenced - stub args only). Then [self+0xf8]==0 toggle;
// [self+8]!=0: [self+4]->vt[+0x58](1,0); 0x94 chain again; sprite arm
// FixedToPixel + OffsetByHotspot (0x004e32e0) + ClipCursorRects -> SaveBg +
// BltToSurface; LeaveCS.
RE_SELFTEST(0x004e3080, "BlitDirtyRectsWithSoftwareCursor", 24)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x158);
    uint32_t *vt = (uint32_t *)st.buf(1, 0x80);
    uint32_t *obj = (uint32_t *)st.buf(2, 8);
    uint8_t *spr = (uint8_t *)st.buf(3, 0xc0);
    uint32_t *dA = (uint32_t *)st.buf(4, 0x10);
    uint32_t *dB = (uint32_t *)st.buf(5, 0x10);
    (void)st.buf(6, 8); (void)st.buf(7, 8);
    BLIT_PINS(pins);
    cursorBlitFixture(self, vt, obj, spr, pins);
    const uint32_t rv = st.call<BlitDirty_t>(self, (uint32_t)(uintptr_t)dA,
        (uint32_t)(uintptr_t)dB, (uint32_t)(uintptr_t)(dA + 0x40),
        st.range(0, 3));
    st.ret(rv);
    DeleteCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    s_bltFails = 0; s_gdi60Fail = 0; s_flipFails = 0;
}

static uint32_t __attribute__((stdcall)) Stub_rel8(void *o)
{ return 1; }                                                    // RET 4
typedef bool (__attribute__((thiscall)) *SetActive_t)(void *, void *);
// 0x004e2530 SetActiveCursorSprite (thiscall ECX=self, sprite [E+4], RET 4,
// RET bool [self+0x98]!=0; Ghidra decompile read 2026-11-24): EnterCS(+0x140).
// old=[self+0x5c]: old==new -> SetHidden(0), RET 1. old!=0 && [self+0x58]!=1
// -> 0x58=1 + UpdateAndBlCursor([self+8],0,1). new==NULL -> +0x88=-1,
// SetEvent([self+0x130]), maybe hide again, RET 1. Else: new->vt[+0x60] lock
// (fail -> DDrawUtil_ReLoadBitmapSurface: pin gdi60=0), [spr+0xA0]=0,
// [spr+0xAC]=timeGetTime()+[spr+0xA8] (NORMALIZED post-call - wall-clock;
// Ghidra int* indices 0x28/0x2a/0x2b are byte offsets +0xA0/+0xA8/+0xAC),
// [self+0x88] from [spr+0x9c]/[spr+0xa8] (==1 -> -1; else
// (a&~1)<0x43 -> 0x21 else a>>1), rect [spr+4,8,0xc,0x10] -> self+0x60..0x6c.
// Create/Release block (vt[+8] Stub_rel8 + DDrawUtil_CreateOffscreenSurface
// 0x00421dc0 fastcall ECX = DDraw interface global -> CreateSurface twice,
// needs live DirectDraw) is SKIPPED by arming [self+0x98]!=0 with
// [self+0x9c..0xa8] == the sprite rect (EqualRect true). Tail redraw guarded
// by [self+0x58]: arm both 0 (skip) and 1 (GetPixelPosition +
// AdvanceAnimation - no tick with [spr+0xac]=0xFFFFFFFF - + pos-change check;
// SaveUnderAndDraw runs on the st.buf COM mocks either way). +0x8c=0,+0x90=1,
// SetEvent; self+0x130 (a per-run CreateEventA handle) zeroed post-call.
RE_SELFTEST(0x004e2530, "SetActiveCursorSprite", 25)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x158);
    for (uint32_t off = 0; off < 0x140; off += 4) *(uint32_t *)(self + off) = 0;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    uint32_t *vSpr = (uint32_t *)st.buf(1, 0x80);
    vSpr[0x00 / 4] = (uint32_t)(uintptr_t)vSpr;
    vSpr[0x08 / 4] = (uint32_t)(uintptr_t)&Stub_rel8;
    vSpr[0x14 / 4] = (uint32_t)(uintptr_t)&Stub_blt6;
    vSpr[0x2c / 4] = (uint32_t)(uintptr_t)&Stub_flip2;
    vSpr[0x58 / 4] = (uint32_t)(uintptr_t)&Stub_f58;
    vSpr[0x60 / 4] = (uint32_t)(uintptr_t)&Stub_gdi60;
    vSpr[0x6c / 4] = (uint32_t)(uintptr_t)&Stub_rel6c;
    uint32_t *obj = (uint32_t *)st.buf(2, 8);
    obj[0] = (uint32_t)(uintptr_t)vSpr;
    uint8_t *sprA = (uint8_t *)st.buf(3, 0xc0);
    uint8_t *sprB = (uint8_t *)st.buf(4, 0xc0);
    (void)st.buf(5, 0x10); (void)st.buf(6, 0x10); (void)st.buf(7, 0x10);
    memset(sprA, 0, 0xc0); memset(sprB, 0, 0xc0);
    *(uint32_t *)sprA = (uint32_t)(uintptr_t)vSpr; // NOT sprA[0]: uint8_t* would
    *(uint32_t *)sprB = *(uint32_t *)sprA;         // store one byte (fault 004e2612)
    for (int k = 0; k < 2; k++) {
        uint8_t *sp = k ? sprB : sprA;
        const int w = 16 + 8 * k;
        *(int32_t *)(sp + 0x04) = 0; *(int32_t *)(sp + 0x08) = 0;
        *(int32_t *)(sp + 0x0c) = w; *(int32_t *)(sp + 0x10) = w + 8;
        // Ghidra "param_2[0x28]/[0x2a]/[0x2b]" are BYTE offsets +0xA0/+0xA8/+0xAC:
        // +0xA0 frame idx (callee zeroes it), +0xA8 period, +0xAC = timeGetTime
        // + period (written at 004e2632-0x38, NORMALIZED post-call; 0x100 ms
        // ahead keeps AdvanceAnimation in arm 4 from ticking)
        *(int32_t *)(sp + 0x9c) = 1 + k + (int32_t)(st.index % 2);
        *(int32_t *)(sp + 0xa0) = 0;
        // M136ad 2026-11-24: with +0xac pre-set 0 the UpdateAndBlitCursor tick
        // loop (004e2905-0x2930: while nNumFrames>1 && deadline <= now,
        // deadline += period) ran floor(uptime_ms / 0x100)+1 times, so the
        // frame index left at +0xa0 was the PARITY OF MACHINE UPTIME - case 21
        // (arm 1, new sprite NULL, +0xa0 never re-zeroed at 0x004e2626) flaked
        // 01 vs 00 between the original's two runs. Period 0x7FFFFFF0 (~24.8
        // d, uint32 like the rebuild's dwFrameDelayMs) gives EXACTLY one tick
        // for any uptime below that: +0xa0 deterministic, loop still armed.
        *(int32_t *)(sp + 0xa8) = (int32_t)0x7FFFFFF0u;
        *(uint32_t *)(sp + 0xac) = 0u;
    }
    *(uint32_t *)(self + 4) = (uint32_t)(uintptr_t)obj;
    *(uint32_t *)(self + 8) = (uint32_t)(uintptr_t)obj;
    *(uint32_t *)(self + 0xc) = (uint32_t)(uintptr_t)obj;
    *(uint32_t *)(self + 0x98) = (uint32_t)(uintptr_t)obj; // skip-create arm
    *(uint32_t *)(self + 0xd4) = (uint32_t)(uintptr_t)obj;
    // rect self+0x9c.. == sprite rect after the +0x60.. copy (EqualRect true)
    *(uint32_t *)(self + 0x130) = 0x1234u; // SetEvent(bogus): FALSE, unchecked
    const int32_t arm = st.index % 5;
    const int w = arm >= 3 ? 24 : 16;      // incoming sprite width pair
    *(int32_t *)(self + 0x9c) = 0; *(int32_t *)(self + 0xa0) = 0;
    *(int32_t *)(self + 0xa4) = w; *(int32_t *)(self + 0xa8) = w + 8;
    void *newspr = arm == 0 ? (void *)sprA
                            : (arm <= 2 ? (void *)0 : (void *)sprB);
    *(uint32_t *)(self + 0x5c) =
        (arm == 0 || arm == 1) ? (uint32_t)(uintptr_t)sprA : 0u;
    *(uint32_t *)(self + 0x58) = (arm == 4 && st.index % 2) ? 1u : 0u;
    *(int32_t *)(self + 0x78) = ((int32_t)st.range(0, 100) - 50);
    *(int32_t *)(self + 0x7c) = ((int32_t)st.range(0, 100) - 50);
    *(int32_t *)(self + 0x100) = (int32_t)st.range(0, 0x10000);
    *(int32_t *)(self + 0x104) = (int32_t)st.range(0, 0x10000);
    *(int32_t *)(self + 0x4c) = -1 - (int32_t)(st.index % 3);
    *(int32_t *)(self + 0x70) = ((int32_t)st.range(0, 200) - 100);
    *(int32_t *)(self + 0x74) = ((int32_t)st.range(0, 200) - 100);
    s_bltFails = (int32_t)st.range(0, 2); s_gdi60Fail = 0; s_flipFails = 0;
    const bool rv = st.call<SetActive_t>(self, newspr);
    st.ret(rv ? 1u : 0u);
    *(uint32_t *)(self + 0x130) = 0; // bogus-handle normalization
    *(uint32_t *)(sprA + 0xac) = 0x11223344u; // timeGetTime deadline: normalize
    *(uint32_t *)(sprB + 0xac) = 0x11223344u;
    DeleteCriticalSection((CRITICAL_SECTION *)(self + 0x140));
    s_bltFails = 0;
}
