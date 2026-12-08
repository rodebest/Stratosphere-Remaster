// Self-tests for I58 (smack_player.cpp): loading-bar pixel conversion, the Smack player
// constructor, and dirty-rect coalescing. M136ad (session 532) added the DirectDraw
// vtable-mock tests for 0x0051ce50 / 0x0051cf50 / 0x0051d740 / 0x0051dc10, the real
// system-probe test for 0x00522e80 (same class as 0x00522b20), the Bresenham scaler
// 0x00537be0 and the locale bridge 0x00537720; the remaining 7 hooks carry concrete
// RE_SELFTEST_SKIP notes at the end of this file.
#include "../core/selftest.h"
#include "../game/strat.h"
#include "../data/globals.h"


// CLoadingProgressBar_ConvertRgbToSurfacePixel (0x0051ced0, fastcall ECX=rgb, RET 0):
// paletted path (fastcall call to 0x004d67e0 FindClosestPaletteIndexRGB: CL = low byte of
// rgb, DL = green, stack byte = rgb>>16; MOVSX AL) plus 16-bit 5-6-5 (g_PixelFormatGreenMask
// == 0x7e0, 0x0051cf05) and 15-bit 5-5-5 (0x0051cf26) paths.
RE_SELFTEST(0x0051ced0, "CLoadingProgressBar_ConvertRgbToSurfacePixel", 300)
{
    typedef uint32_t (__attribute__((fastcall)) *Fn)(uint32_t);
    uint32_t mode = st.range(0, 2);
    g_IsPalettizedMode = (mode == 0) ? (int)st.range(1, 255) : 0;
    g_GreenBitMask_574ae4 = (mode == 1) ? 0x7E0u : st.rand();
    uint32_t rgb = st.rand();
    st.ret(st.call<Fn>(rgb));
}

// CSmackMoviePlayer_Constructor (0x0051d2f0, thiscall ECX=self, RET 0):
// writes +0x04 (pDD=0), +0x00 (hWnd=0), +0x4b0 (isSubclassed=0), +0x4a8 (isCleanedUp=1)
// and returns self in EAX.
RE_SELFTEST(0x0051d2f0, "CSmackMoviePlayer_Constructor", 100)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x4b4);
    st.fill(self, 0x4b4);
    st.ret(st.call<Fn>(self));
}

// CSmackMoviePlayer_CoalesceDirtyRects (0x0051e3d0, thiscall + 6 stack args, RET 0x18):
// coalesces dirty rectangles from pOldRects and pCurRects into self->mergedRects (+0x24b4,
// inside the buffer-0 "self"). Every side effect is compared by the harness: buffer 0 holds
// the merged output, buffers 1/2 the two rect lists (the width negation/restore is visible
// there) and buffers 3/4 the out pointers/count. Positive dimensions (widths/heights
// 1..160 / 1..120, coords <= 320/240) keep wasted < 0x1000000 so the unsigned merge
// threshold DIV at 0x0051e7ec is exercised, and the 0 fast paths of both counts are hit.
typedef void (__attribute__((thiscall)) *CoalesceFn)(
    void *self,
    RECT *pOldRects, uint32_t numOldRects,
    RECT *pCurRects, uint32_t numCurRects,
    RECT **ppOutRects, uint32_t *pOutNumRects);

RE_SELFTEST(0x0051e3d0, "CSmackMoviePlayer_CoalesceDirtyRects", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x34c0);
    st.fill(self, 0x34c0);

    RECT *oldRects = (RECT *)st.buf(1, 8 * sizeof(RECT));
    RECT *curRects = (RECT *)st.buf(2, 8 * sizeof(RECT));
    RECT **ppOut = (RECT **)st.buf(3, sizeof(RECT *));
    uint32_t *pOutNum = (uint32_t *)st.buf(4, sizeof(uint32_t));

    uint32_t numOld = st.range(0, 6);
    uint32_t numCur = st.range(0, 6);

    for (uint32_t i = 0; i < 8; ++i) {
        oldRects[i].left = (LONG)st.range(0, 320);
        oldRects[i].top = (LONG)st.range(0, 240);
        oldRects[i].right = (LONG)st.range(1, 160);
        oldRects[i].bottom = (LONG)st.range(1, 120);

        curRects[i].left = (LONG)st.range(0, 320);
        curRects[i].top = (LONG)st.range(0, 240);
        curRects[i].right = (LONG)st.range(1, 160);
        curRects[i].bottom = (LONG)st.range(1, 120);
    }

    st.call<CoalesceFn>(self, oldRects, numOld, curRects, numCur, ppOut, pOutNum);
}

// CDRom_FindNextCDDriveLetter (0x00522b20, fastcall CL=startLetter, RET 0):
// tests all 8-bit char values (including 0, negative signed chars, lowercase and
// uppercase letters). Deterministic: probes the real system's drives via GetDriveTypeA.
typedef char (__attribute__((fastcall)) *CDRom_FindNextCDDriveLetter_t)(char);
RE_SELFTEST(0x00522b20, "CDRom_FindNextCDDriveLetter", 256)
{
    char startLetter = (char)st.range(0, 255);
    st.ret(st.call<CDRom_FindNextCDDriveLetter_t>(startLetter));
}

// ===== M136ad (session 532): DirectDraw vtable mocks + the remaining candidates =====
// Every surface/palette here is an st.buf whose +0x00 is a static (DLL .rdata) vtable
// of stdcall stubs - the same CALL [EAX+0xNN] slot ids the 1998 code uses, so BOTH
// sides call the same stubs with the same args; the stubs record into the buffers the
// harness compares and count down a failure budget (+0x04) that drives the
// DDERR_SURFACELOST retry loops. DDERR_SURFACELOST = 0x887601c2 (smack_player.cpp:312).
// Cell layout per object buffer: +0x00 vtable, +0x04 fail-budget, +0x08.. records.

static uint8_t *s_attached;                  // secondary surface handed out by GetAttached

static int32_t __attribute__((stdcall)) st_ddBlt(void *surf, void *drect, void *srcS,
                                                 void *srect, uint32_t flags, void *fx) {
    (void)srcS; (void)srect;
    uint8_t *o = (uint8_t *)surf;
    *(uint32_t *)(o + 0x08) = flags;
    *(uint32_t *)(o + 0x0c) = (uint32_t)(uintptr_t)drect;    // st.buf RECT, same both sides
    if (fx) {
        *(uint32_t *)(o + 0x10) = *(const uint32_t *)fx;                 // DDBLTFX.dwSize
        *(uint32_t *)(o + 0x14) = *(const uint32_t *)((const uint8_t *)fx + 0x50); // dwFillColor
    }
    if (*(int32_t *)(o + 0x04) != 0) {
        (*(int32_t *)(o + 0x04))--;
        return (int32_t)0x887601c2u;         // LOST -> the caller Sleeps(8) and retries
    }
    return 0;                                // DD_OK
}
static void *const st_surfVtbl[6] = { 0, 0, 0, 0, 0, (void *)&st_ddBlt };   // +0x14 = slot 5

static int32_t __attribute__((stdcall)) st_getAttached(void *surf, void *caps, void **out) {
    *(uint32_t *)((uint8_t *)surf + 0x18) = *(const uint32_t *)caps;   // DDSCAPS_BACKBUFFER=4
    int32_t lost = *(int32_t *)((uint8_t *)surf + 0x04);
    if (lost > 0) {
        *(int32_t *)((uint8_t *)surf + 0x04) = lost - 1;
        return (int32_t)0x887601c2u;
    }
    if (lost < 0)
        return (int32_t)0x88760123u;         // neither OK nor LOST -> attached stays unused
    *out = s_attached;
    return 0;
}
static int32_t __attribute__((stdcall)) st_restore(void *surf) {
    return *(int32_t *)((uint8_t *)surf + 0x1c);
}
static int32_t __attribute__((stdcall)) st_setPalette(void *surf, void *pal) {
    *(uint32_t *)((uint8_t *)surf + 0x20) = (uint32_t)(uintptr_t)pal;
    return 0;
}
static int32_t __attribute__((stdcall)) st_isLost(void *surf) {
    return *(int32_t *)((uint8_t *)surf + 0x24);
}
static void *const st_primaryVtbl[32] = {    // +0x30 slot12 GetAttached, +0x6c slot27 Restore,
                                             // +0x7c slot31 SetPalette (disassembly 0051d761/771/782)
    0,0,0,0,0,0,0,0,0,0,0,0, (void *)&st_getAttached,   // idx 0..11, 12
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,                        // idx 13..26 (14 zeros)
    (void *)&st_restore,                                // idx 27
    0,0,0,                                              // idx 28..30
    (void *)&st_setPalette,                             // idx 31
};
static void *const st_backVtbl[28] = {       // +0x60 slot24 IsLost (0051d845), +0x6c slot27 Restore
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,     // idx 0..23
    (void *)&st_isLost,                                  // idx 24
    0,0,                                                 // idx 25,26
    (void *)&st_restore,                                 // idx 27
};
static int32_t __attribute__((stdcall)) st_bltFast(void *surf, int32_t x, int32_t y,
                                                   void *srcS, const void *rect, uint32_t flags) {
    uint8_t *o = (uint8_t *)surf;
    *(int32_t *)(o + 0x08) = x;  *(int32_t *)(o + 0x0c) = y;
    *(uint32_t *)(o + 0x10) = (uint32_t)(uintptr_t)srcS;
    *(uint32_t *)(o + 0x14) = *(const uint32_t *)rect;      // srcRect.left (stack rect: NOT
                                                            // fully recorded - slot differs)
    *(uint32_t *)(o + 0x18) = flags;
    if (*(int32_t *)(o + 0x04) != 0) {
        (*(int32_t *)(o + 0x04))--;
        return (int32_t)0x887601c2u;
    }
    return 0;
}
static void *const st_attachedVtbl[8] = {    // +0x1c slot7 BltFast
    0,0,0,0,0,0,0, (void *)&st_bltFast,
};
static int32_t __attribute__((stdcall)) st_setEntries(void *pal, uint32_t flags,
                                                      uint32_t r1, uint32_t r2, void *entries) {
    uint8_t *o = (uint8_t *)pal;
    *(uint32_t *)(o + 0x08) = flags; *(uint32_t *)(o + 0x0c) = r1; *(uint32_t *)(o + 0x10) = r2;
    *(uint32_t *)(o + 0x14) = (uint32_t)(uintptr_t)entries;  // self+0x9c, same both sides
    return 0;
}
static void *const st_palVtbl[7] = { 0,0,0,0,0,0, (void *)&st_setEntries };  // +0x18 slot6

// CLoadingProgressBar_FillSurfaceRect (0x0051ce50, stdcall(RECT*, DWORD) RET 8; body
// read this session at src 222-252): zeroes the 0x64-byte DDBLTFX, dwSize, dwFillColor
// at +0x50, the left>=right / top>=bottom guards (0051ce7a/8a JGE), then Blt
// (slot +0x14, DDBLT_COLORFILL|DDBLT_WAIT = 0x1000400) on g_pBackBuffer_5fe230 with
// up to 100 tries and Sleep(8) between failures - the fail budget in the mock drives
// 0/1/2 sleeps.
RE_SELFTEST(0x0051ce50, "CLoadingProgressBar_FillSurfaceRect", 200)
{
    uint8_t *surf = (uint8_t *)st.buf(0, 0x28);
    *(void **)surf = (void *)st_surfVtbl;
    surf[4] = 0; *(int32_t *)(surf + 4) = (int32_t)st.range(0, 2);
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)(uintptr_t)surf;
    RECT *rc = (RECT *)st.buf(1, 16);
    rc->left = (LONG)st.range(0, 40);  rc->top = (LONG)st.range(0, 40);
    int degenerate = (int)(st.range(0, 3));        // 1/4 of the cases skip via the guards
    rc->right  = degenerate == 0 ? rc->left  : rc->left + (LONG)st.range(1, 100);
    rc->bottom = degenerate == 1 ? rc->top   : rc->top + (LONG)st.range(1, 60);
    st.call<void (__attribute__((stdcall)) *)(RECT *, uint32_t)>(rc, st.rand());
}

// CLoadingProgressBar_SafeBltWithRetry (0x0051cf50, stdcall(dest, dRect, src, sRect,
// flags, fx) RET 0x18; banner at src 276-299): same retry shape, returns (hr==DD_OK).
// dest = the slot-5 mock; src pointer and rects are st.buf addresses recorded by the
// stub (drect only recorded via the +0x0c cell for 51ce50 - here pass NULLs half the
// time to cover the raw pass-through).
RE_SELFTEST(0x0051cf50, "CLoadingProgressBar_SafeBltWithRetry", 200)
{
    uint8_t *dest = (uint8_t *)st.buf(0, 0x28);
    *(void **)dest = (void *)st_surfVtbl;
    *(int32_t *)(dest + 4) = (int32_t)st.range(0, 2);
    uint8_t *src = (uint8_t *)st.buf(1, 0x28);
    *(void **)src = (void *)st_surfVtbl;
    RECT *dr = (st.rand() & 1) ? (RECT *)st.buf(2, 16) : NULL;
    RECT *sr = (st.rand() & 1) ? (RECT *)st.buf(3, 16) : NULL;
    uint8_t *fx = (uint8_t *)st.buf(4, 0x64);
    st.fill(fx, 0x64);
    if (st.rand() & 1) fx = NULL;
    st.ret((uint32_t)st.call<BOOL (__attribute__((stdcall)) *)(void *, void *, void *,
                                                              void *, uint32_t, void *)>(
        dest, dr, src, sr, st.rand(), fx));
}

// The player-object arms shared by the two surface methods. CSmackMoviePlayer offsets
// (local struct in smack_player.cpp:31-55, static_asserts there): pSmack +0x08,
// xOffset/yOffset +0x1C/0x20, pPrimary +0x24, pBack +0x28, pPalette +0x2C,
// palEntries +0x9C. Fixture: self + primary + attached + back + palette + smack header
// in slots 0..5.
static void st_smackFixture(re_st_ctx &st, uint8_t **selfOut, int lostPrimary,
                            int restoreFail, int withSmack) {
    uint8_t *self = (uint8_t *)st.buf(0, 0x4a0);
    st.fill(self, 0x9c);                        // header fields; palEntries stay zeroed
    uint8_t *p1 = (uint8_t *)st.buf(1, 0x28);   // primary
    uint8_t *p2 = (uint8_t *)st.buf(2, 0x28);   // attached
    uint8_t *p3 = (uint8_t *)st.buf(3, 0x28);   // pBack
    uint8_t *p4 = (uint8_t *)st.buf(4, 0x28);   // pPalette
    *(void **)p1 = (void *)st_primaryVtbl;
    *(void **)p2 = (void *)st_attachedVtbl;
    *(void **)p3 = (void *)st_backVtbl;
    *(void **)p4 = (void *)st_palVtbl;
    *(int32_t *)(p1 + 0x04) = lostPrimary;                    // GetAttached LOST count
    *(int32_t *)(p1 + 0x1c) = restoreFail ? (int32_t)0x88760123 : 0;  // primary Restore hr
    *(int32_t *)(p2 + 0x04) = (int32_t)(st.range(0, 2));      // BltFast LOST count
    *(int32_t *)(p3 + 0x24) = (st.rand() & 1) ? (int32_t)0x887601c2 : 0; // pBack IsLost
    *(int32_t *)(p3 + 0x1c) = 0;                              // pBack Restore hr
    s_attached = p2;
    *(uint8_t **)(self + 0x24) = p1;
    *(uint8_t **)(self + 0x28) = p3;
    *(uint8_t **)(self + 0x2c) = p4;
    if (withSmack) {
        uint8_t *sm = (uint8_t *)st.buf(5, 0x390);
        st.fill(sm, 0x390);
        *(uint8_t **)(self + 0x08) = sm;
    } else {
        *(uint32_t *)(self + 0x08) = 0;
    }
    *(int32_t *)(self + 0x1c) = (int32_t)st.range(0, 50);     // xOffset / yOffset
    *(int32_t *)(self + 0x20) = (int32_t)st.range(0, 50);
    *selfOut = self;
}

// CSmackMoviePlayer_BltOffscreenRectToPrimary (0x0051d740, thiscall(self,x,y,w,h)
// RET 0x10; body read this session at src 601-657): GetAttached(+0x30) with the
// SURFACELOST -> primary Restore(+0x6c)/SetPalette(+0x7c)/[pSmack palette copy +
// pPalette SetEntries(+0x18)] ladder, then attached->BltFast(+0x1c, DDBLTFAST_WAIT);
// on LOST: pBack->IsLost(+0x60) must STILL be LOST (else exit) and pBack->Restore
// must succeed, else BltFast retries (0051d848..). x/y/w/h small so every touched
// cell stays inside the fixture.
RE_SELFTEST(0x0051d740, "CSmackMoviePlayer_BltOffscreenRectToPrimary", 200)
{
    uint8_t *self;
    int lost = (int)(st.rand() % 3) - 1;        // -1 no OK?? -> use explicit arms:
    lost = (int)(st.rand() % 3);                // 0 direct OK, 1 LOST->ok, 2 LOST->Restore fail
    if (lost == 2) { st_smackFixture(st, &self, 5, 1, (int)(st.rand() & 1)); }
    else           { st_smackFixture(st, &self, lost, 0, (int)(st.rand() & 1)); }
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, int32_t, int32_t, int32_t)>(
        self, (int32_t)st.range(0, 60), (int32_t)st.range(0, 40),
        (int32_t)st.range(1, 60), (int32_t)st.range(1, 40));
}

// CSmackMoviePlayer_AcquirePrimarySurface (0x0051dc10, thiscall(self) RET with the
// banner's ADD ESP,8 - 2 hidden stack slots, ECX-only args; src banner 682-701 read
// this session): same GetAttached/Restore/SetPalette ladder plus the INLINED palette
// copy when pSmack != 0 (0051dc5f..80: 0xec iterations from pSmack+0x8a into
// palEntries, then pPalette->SetEntries(0,0,256,self+0x9c) at 0051dc98) and the
// retry loop; returns the attached surface (or NULL). st.ret compares the returned
// pointer (an st.buf address -> equal on both sides).
RE_SELFTEST(0x0051dc10, "CSmackMoviePlayer_AcquirePrimarySurface", 200)
{
    typedef void *(__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self;
    int mode = (int)(st.rand() % 3);            // 0 direct OK, 1 LOST->ok, 2 never OK
    if (mode == 0)      st_smackFixture(st, &self, 0, 0, (int)(st.rand() & 1));
    else if (mode == 1) st_smackFixture(st, &self, 1, 0, (int)(st.rand() & 1));
    else                st_smackFixture(st, &self, -1, 0, 0);   // neither OK nor LOST -> NULL
    st.ret(st.call<Fn>(self));
}

// CGameStatsScreen... no - CDRom_ReverifySetupFiles (0x00522e80, cdecl RET 0): the
// whole path is REAL system state but the SAME for both sides (the lesson of the
// passing 0x00522b20 probe test): guard byte 0x005f00bc (00522e80..91 read in the
// src banner THIS session), then for i<20: CRT_sprintf("%c:\\setup\\%s" @0x00567d28),
// OpenFile(OF_EXIST) via IAT [0x0060054c] -> on a nonexistent drive (letter 'Q') the
// FIRST entry sets g_cdRomDriveReady_5f00bc = 1 and returns (00522f3d). Arms: guard 0
// (clean return) / guard 1 with letter 'Q' (fail-out), and one probe letter that is
// guaranteed absent for the CreateFileA leg. The .zpr size ladder behind a REAL CD is
// never entered on this machine -> the deep arms stay original-only, not covered here.
RE_SELFTEST(0x00522e80, "CDRom_ReverifySetupFiles", 60)
{
    st.ignore(0x0056f920, 0x400);
    g_cdRomDriveReady_5f00bc = (uint8_t)(st.rand() & 1);
    g_CdDriveLetter = (uint8_t)'Q';                       // never a real drive
    st.call<void (__attribute__((cdecl)) *)(void)>();
    st.ret((uint32_t)g_cdRomDriveReady_5f00bc);
}

// CBitmapImage_ScaleNearestNeighbor (0x00537be0, thiscall(self,newW,newH) RET 8):
// fields +0x00 w, +0x04 h, +0x10 m_pPixels; tail = Strat_Printf 0x0053ab30(0x5737ec)
// + Mem_Free(old pixels)/store new (00537c9b..bd).
// M143s (asm read THIS session, whole function 0x00537be0-0x00537cc7): arg1 = newW
// (slot E+0x4 -> EBX, 00537bf7), arg2 = newH (E+0x8 -> EBP, 00537bf3); guards
// self != 0 (00537beb) and newW*newH > 0 SIGNED (00537bfd IMUL / 00537c02 JLE);
// alloc 0x00523420(newW*newH) into [E-0x4]. oldH = [ESI+4] <= 0 -> 00537c22 JLE
// goes straight to the tail: NO pixel write, then printf + Mem_Free([ESI+0x10])
// (the free at 00537cab is UNCONDITIONAL, so +0x10 must be a real heap block) +
// store new + write back newW/newH.
// Copy arms: EDI is the global dest index, one INC per store (00537c4a, store
// 00537c4e); the row accumulator [E-0xc] starts newH, += newH per outer step
// (00537c83) and -= oldH per emitted row (00537c6f) -> exactly newH rows; the
// column accumulator EAX starts newW, -= oldW per store (00537c54) and += newW per
// source column (00537c60; the loop 00537c3f..66 runs oldW times) -> exactly newW
// stores per row. So the writes fit newW*newH EXACTLY for any newW,newH >= 1 and a
// DOWNSCALE is in bounds - armed now (the old "downscale overruns the fresh
// allocation" note was a miscount of those two accumulators). Input pixels are a
// filled pattern, not raw malloc garbage, and the fresh buffer is copied into
// st.buf 1 so the harness compares newBuf wholesale: that is the scaler's oracle.
RE_SELFTEST(0x00537be0, "CBitmapImage_ScaleNearestNeighbor", 120)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x14);
    int oldW = (int)st.range(1, 6), oldH = (int)st.range(1, 6);
    int arm = (int)(st.rand() % 4);
    if (arm == 0) {   // self NULL guard (00537beb)
        st.call<void (__attribute__((thiscall)) *)(void *, int32_t, int32_t)>(
            (void *)0, (int32_t)st.range(1, 8), (int32_t)st.range(1, 8));
        return;
    }
    *(int32_t *)(self + 0x00) = oldW;
    *(int32_t *)(self + 0x04) = oldH;
    *(void **)(self + 0x10) = Mem_Alloc((size_t)oldW * (size_t)oldH);
    if (arm == 1) {   // newW*newH <= 0 guard (00537bfd/00537c02): block NOT freed
        st.call<void (__attribute__((thiscall)) *)(void *, int32_t, int32_t)>(
            self, ((int32_t)st.range(0, 8) - 8), (int32_t)st.range(1, 8));
        *(void **)(self + 0x10) = NULL;   // original also left the block; normalize for free
        return;
    }
    uint8_t *pix = (uint8_t *)(*(void **)(self + 0x10));
    for (int i = 0; i < oldW * oldH; i++) pix[i] = (uint8_t)(i * 7 + 3);  // filled input
    if (arm == 2) {   // M143s: oldHeight <= 0 -> 00537c22 tail arm (no pixel writes)
        *(int32_t *)(self + 0x04) = ((int32_t)st.range(0, 6) - 6);
        st.call<void (__attribute__((thiscall)) *)(void *, int32_t, int32_t)>(
            self, (int32_t)st.range(1, 8), (int32_t)st.range(1, 8));
        // +0x10 now holds the fresh but UNWRITTEN buffer (malloc garbage on both
        // sides): free it and collapse the cell, no comparison possible.
        Mem_Free(*(void **)(self + 0x10));
        *(uint32_t *)(self + 0x10) = 0;
        return;
    }
    // arm 3: newW/newH over the full 1..8 ladder -> downscale, equal AND upscale
    int newW = (int)st.range(1, 8), newH = (int)st.range(1, 8);
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, int32_t)>(
        self, (int32_t)newW, (int32_t)newH);
    uint8_t *newBuf = *(uint8_t **)(self + 0x10);
    uint8_t *obs = (uint8_t *)st.buf(1, 64);       // st.buf slots arrive zeroed
    for (int i = 0; i < 64; i++) obs[i] = 0xEE;    // untouched tail, equal both sides
    if (newBuf)
        for (int i = 0; i < newW * newH; i++) obs[i] = newBuf[i];   // compare newBuf
    if (newBuf) Mem_Free(newBuf);                  // freed on both sides: heap equal
    *(uint32_t *)(self + 0x10) = 0;                // collapse the per-side heap value
}

// crtGetLocaleInfoA (0x00537720, cdecl(LCID, LCTYPE, LPSTR, int, UINT), Ghidra C read
// THIS session): selector DAT_005f0700 (.data, reset per side) probes
// GetLocaleInfoW/GetLocaleInfoA(0,LOCALE_ICOUNTRY? 1) once; 2 -> direct A, 1 -> W +
// crt_malloc + WideCharToMultiByte(cp 0 -> DAT_005f0440). All results are the SAME
// system locale on both sides of one case (like the 0x00522b20 GetDriveTypeA probe).
RE_SELFTEST(0x00537720, "crtGetLocaleInfoA", 40)
{
    st.ignore(0x0056f920, 0x400);
    *(int32_t *)0x005f0700u = (int32_t)st.range(0, 3);      // 0 probe, 1 W-path, 2 A-path, 3 early
    *(uint32_t *)0x005f0440u = 0u;                          // default codepage = CP_ACP
    char *buf = (char *)st.buf(0, 80);
    int32_t cch = (st.rand() & 1) ? 0 : 80;                 // size-query vs fill
    st.ret(st.call<int (__attribute__((cdecl)) *)(uint32_t, uint32_t, char *, int32_t, uint32_t)>(
        0x00000409u, 0x0000000Cu, buf, cch, 0u));           // LOCALE_SLANGUAGE-ish, user default
    st.ret_bytes(buf, 80);
}

// ---------------------------------------------------------------------------
// M136ad concrete skips (7 of the 14 blind smack_player.cpp hooks):
//
// RE_SELFTEST_SKIP(0x0051d310): CSmackMoviePlayer_Destructor is a one-line
// wrapper PUSH 1 / CALL 0x0051dcd0 / RET (src body read this session,
// smack_player.cpp:673-678) and 0x0051dcd0 is not self-testable (next row),
// so nothing is gained by arming the wrapper alone.
//
// RE_SELFTEST_SKIP(0x0051dcd0): CSmackMoviePlayer_Cleanup - four unidentified
// COMPUTED_CALL sites (Ghidra THIS session: 0x0051dcf0/dd00/dd10/dd26 = the
// SMACKW32 library close/destroy imports), USER32 SetWindowLongA window
// UNsubclassing (0051dd3f) and ShowCursor (0051dd6d) - real window/cursor
// side effects; the same window class as the armed SmackWindowProc note at
// smack_player.cpp:303.
//
// RE_SELFTEST_SKIP(0x0051d320): InitDisplayAndSurfaces - 31 calls incl. USER32
// ShowCursor/SetCursor/GetWindowLongA/SetWindowLongA (subclass!) /SetWindowPos/
// SetRect/GetDC/ReleaseDC and GDI32 GetSystemPaletteEntries (Ghidra call sites
// 0051d34b..0051d46d THIS session) against a live HWND and DC.
//
// RE_SELFTEST_SKIP(0x0051dd90): UpdatePaletteFromSmack - its single callee is
// a COMPUTED_CALL at 0x0051ddd5 (Ghidra THIS session; the pPalette SetEntries
// vtable); the body block (smack_player.cpp:740..797) was not re-read this
// session, so the palette-source guards could not be seeded honestly. The
// inline copy + SetEntries ladder around it IS now covered by the 0x0051d740
// and 0x0051dc10 tests above.
//
// RE_SELFTEST_SKIP(0x0051dde0): RenderNextFrame - SMACKW32._SmackToBuffer
// (0051de9c) / _SmackDoFrame (0051dea6) / USER32 GetFocus (0051dde9) + 14 more
// COMPUTED_CALLs into the Smack decoder (Ghidra THIS session) - needs the real
// movie handle and focus state.
//
// RE_SELFTEST_SKIP(0x0051d880): PlayMovieFile - SMACKW32 SmackSoundUseDirectSound/
// SmackUseMMX/SmackOpen/SmackWait (0051d8e3..d98a), the PeekMessage/Translate/
// Dispatch message pump (0051d969..d982) and RenderNextFrame (0051d999) - a
// whole movie-playback session with a window message loop.
//
// RE_SELFTEST_SKIP(0x00522bd0): CDRom_InitAndVerifyGameDisc - the drive scan
// reuses the already-self-tested 0x00522b20 (call at 0x00522c61), then a
// KERNEL32 OpenFile/GetDriveTypeA/CreateFileA ladder (00522cc5/2d24/2d61/2dc1/
// 2df0 THIS session) over the disc layout; the pure-letter probe is gated
// separately, and the disc-file legs need the shipped CD.
// ---------------------------------------------------------------------------
