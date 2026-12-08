// Differential self-tests for the fort-yard screen code (src/game/screens.cpp). See src/core/selftest.h.
// T8 chunk 1 (session 232). CFortYardScreen is 0xa68 bytes (screens.cpp:27-111 static_asserts);
// the struct is file-local there, so these tests drive it as a raw byte buffer at the offsets
// the functions actually read. Globals come from src/data/globals.h; the runner resets
// .data/.bss to start-up values before each side and compares them after both.
#include "../core/selftest.h"
#include "../data/globals.h"

// Defined in the M136k-chunk-5 section (fake CFontManager); needed earlier by the
// M145-25 arms of the 0x004fb150 test.
static void make_chron_font_mgr(re_st_ctx &st, int bufIdx, int lh, int spaceW);

// Shared fixture for the two hit-test functions.
// Masks: header [0]=width [1]=height [2]=left [3]=top, pixels at +0x10
// (screens.cpp:620-624). The mask2 read at 0x004f5d7c is NOT bounds-checked by the
// original, so the headers are pinned (w=h=8, left=2, top=1), the screen globals
// are set to 320x320, and x,y are drawn in -8..375: the largest mask2 pixel index
// is then (319-1)*8 + (319-2) + 0x10 = 2877 and the smallest is +9 (the guard only
// rejects x<0/y<0, and x>2 there), both inside the 0x1000-byte buffers; mask1 is
// only read under its own y<h && left<x<left+w guard.
static void make_yard_hit_fixture(re_st_ctx &st, uint8_t **selfOut, uint8_t **m1Out, uint8_t **m2Out)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xa68);
    st.fill(self, 0xa68);
    uint8_t *m1 = (uint8_t *)st.buf(1, 0x1000);
    uint8_t *m2 = (uint8_t *)st.buf(2, 0x1000);
    st.fill(m1, 0x1000);
    st.fill(m2, 0x1000);
    *(int32_t *)(m1 + 0x00) = 8;  *(int32_t *)(m1 + 0x04) = 8;
    *(int32_t *)(m1 + 0x08) = 2;  *(int32_t *)(m1 + 0x0c) = 1;
    *(int32_t *)(m2 + 0x00) = 8;  *(int32_t *)(m2 + 0x04) = 8;
    *(int32_t *)(m2 + 0x08) = 2;  *(int32_t *)(m2 + 0x0c) = 1;
    *(uint32_t *)(self + 0x124) = (uint32_t)(uintptr_t)m1;   // m_hitMask1 (screens.cpp:48)
    *(uint32_t *)(self + 0x128) = (uint32_t)(uintptr_t)m2;   // m_hitMask2 (screens.cpp:49)
    g_nScreenWidth_5b75e0  = 320;   // int16 globals.h:689 (sig 0fbf05e075 = MOVSX word)
    g_nScreenHeight_5b7834 = 320;   // int16 globals.h:692
    *selfOut = self; *m1Out = m1; *m2Out = m2;
}

// 0x004f5d40: CFortYardScreen_HitTestMaskAtCursor: thiscall(self, int x, int y), RET 8.
// Writes only self+0x121; samples mask2 first (unbounded index), falls back to mask1
// (guarded) when the mask2 pixel is 0, else the y<0x3e / sprite-3-rcDest.top zones
// (screens.cpp:626-663).
typedef void (__attribute__((thiscall)) *YardHitMask_t)(void *, int, int);
RE_SELFTEST(0x004f5d40, "CFortYardScreen_HitTestMaskAtCursor", 400)
{
    uint8_t *self, *m1, *m2;
    make_yard_hit_fixture(st, &self, &m1, &m2);
    int x = (int)st.range(0, 0x17f) - 8;   // spans x<0, in-range, x>=320
    int y = (int)st.range(0, 0x17f) - 8;
    st.call<YardHitMask_t>(self, x, y);
}

// 0x004f8070: CFortYardScreen_HitTestUIZone: thiscall(self, int x, int y), RET 8, int result.
// Clears g_MenuEngineFlag_5b7be0, runs the mask hit test, then: if self+0x16 (m_isTestDriving)
// is 0, a non-NULL g_pModalDialog_5b9a18 returns 3, else the switch over the control id
// {6..0x15, 0x20, 0x21, 0xff} sets the flag and returns 3 (screens.cpp:1524-1542).
typedef int (__attribute__((thiscall)) *YardHitZone_t)(void *, int, int);
RE_SELFTEST(0x004f8070, "CFortYardScreen_HitTestUIZone", 400)
{
    uint8_t *self, *m1, *m2;
    make_yard_hit_fixture(st, &self, &m1, &m2);
    if (st.range(0, 1))
        g_pModalDialog_5b9a18 = m1;   // non-NULL pointer for the modal gate
    int x = (int)st.range(0, 0x17f) - 8;
    int y = (int)st.range(0, 0x17f) - 8;
    st.ret(st.call<YardHitZone_t>(self, x, y));
}

// 0x004f81f0: CFortYardScreen_NoOp: thiscall(self, int a, int b), RET 8.
// Three-byte stub "c2 08 00" + pad (screens.cpp:1546-1554): touches nothing.
typedef void (__attribute__((thiscall)) *YardNoOp_t)(void *, int, int);
RE_SELFTEST(0x004f81f0, "CFortYardScreen_NoOp", 50)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xa68);
    st.fill(self, 0xa68);
    st.call<YardNoOp_t>(self, (int)st.rand(), (int)st.rand());
}

// 0x004f84e0: CFortYardScreen_RecalculateResourceAllocations: thiscall(self), RET 0.
// Clamps crystal/energy into [0,1] (x87 FCOM order per asm 0x004f84e6..0x004f857d),
// ore = 1 - energy - crystal clamped, then quantities from (float)m_fortPointsCurrent
// with 1/9 (0x0053d9dc) and 1/4 (0x0053d9bc) (screens.cpp:1658-1670). Random ratios
// cover NaN/inf (both comparisons false -> value stored unchanged, same x87 both sides).
typedef void (__attribute__((thiscall)) *YardRecalcRes_t)(void *);
RE_SELFTEST(0x004f84e0, "CFortYardScreen_RecalculateResourceAllocations", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xa68);
    st.fill(self, 0xa68);
    st.call<YardRecalcRes_t>(self);
}

// ---------------------------------------------------------------------------
// T8 chunk 2 (session 233): the encyclopedia screen (CEncyclopediaScreen is
// 0x140c bytes, screens.cpp:126-189). Offsets re-read from the asm this session.
// ---------------------------------------------------------------------------

// 0x004f9910: CEncyclopediaScreen_HitTestMaskAtCursor: thiscall(self), RET 0.
// Rejects (store 0 at self+0x8d, 0x004f99b3) unless 0 <= g_CursorX_5b7874 <
// MOVSX(word g_nScreenWidth_5b75e0) and same for Y (MOVSX at 0x004f9910/9929,
// guards 0x004f9920..0x004f993f). Strict category-button rect self+0x1308/+0x130c
// (left/top) vs +0x1310/+0x1314 (right/bottom): left<x<right && top<y<bottom
// sets +0x8d=9 (0x004f9961). Else the mask header at self+0x11c
// ([0]=w,[1]=h,[2]=xoff,[3]=yoff, 0x004f996d-0x004f9991) bounds-checks BOTH axes,
// then stores byte[self+0xb8 + 0x10 + (y-yoff)*w + (x-xoff)] into +0x8d
// (0x004f9993-0x004f99a5). +0xb8 and +0x11c are the same image buffer: pinned
// w=h=8 xoff=2 yoff=1 keep the max pixel index 0x10+7*8+7=0x4f inside 0x1000;
// cursor drawn -8..375 vs screen 320x320 covers reject/hover/mask paths.
typedef void (__attribute__((thiscall)) *EncHitMask_t)(void *);
RE_SELFTEST(0x004f9910, "CEncyclopediaScreen_HitTestMaskAtCursor", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x140c);
    st.fill(self, 0x140c);
    uint8_t *m = (uint8_t *)st.buf(1, 0x1000);
    st.fill(m, 0x1000);
    *(int32_t *)(m + 0x00) = 8;  *(int32_t *)(m + 0x04) = 8;
    *(int32_t *)(m + 0x08) = 2;  *(int32_t *)(m + 0x0c) = 1;
    *(uint32_t *)(self + 0x0b8) = (uint32_t)(uintptr_t)m;   // pixel base (+0x10)
    *(uint32_t *)(self + 0x11c) = (uint32_t)(uintptr_t)m;   // header (same buffer)
    g_nScreenWidth_5b75e0  = 320;   // MOVSX'd words (as in the yard fixture)
    g_nScreenHeight_5b7834 = 320;
    g_CursorX_5b7874 = (int32_t)st.range(0, 0x17f) - 8;
    g_CursorY_5b7878 = (int32_t)st.range(0, 0x17f) - 8;
    st.call<EncHitMask_t>(self);
}

// 0x004fac00: ClearByteAtOffset3C: thiscall(self), RET 0. Bytes "8b c1 c6 40 3c
// 00 c3": MOV EAX,ECX; MOV byte [EAX+0x3c],0; RET (0x004fac00..0x004fac06).
// Writes that single byte, nothing else.
typedef void *(__attribute__((thiscall)) *Clear3C_t)(void *);   // EAX = this
RE_SELFTEST(0x004fac00, "ClearByteAtOffset3C", 50)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x40);   // last write byte: +0x3c
    st.fill(self, 0x40);
    st.ret(st.call<Clear3C_t>(self));
}

// 0x004fa1f0: CEncyclopediaScreen_PopulateUnitCategoryLists: thiscall(self), RET 0.
// For c = 0..6 (loop 0x004fa209/0x004fa4d6) it resets 7 category write pointers to
// self+0x124 + k*0x1FC (0x004fa20f-0x004fa244) and walks the exe's own unit-record
// table in .data: 126 records of 0x268 bytes, EDX 0x005769c6 .. 0x005898f6
// (g_unitTypeScanStart / g_unitTypeScanEnd). Per record, asm order:
//  - mode==1 only: FCOMP [3*biome*8 + 0x56d680] (= biomeTech[biome*6+6] float),
//    JZ on AH&0x41==0 (ST0 > nextCap strictly, 0x004fa257-0x004fa269) -> drop;
//  - FCOMP qword [0x0053d9f8] (= 11.0), TEST AH,0x1 (C0), JZ 0x004fa49c: drops
//    only ordered tech >= 11.0 - C0 is ALSO set for unordered, so a NaN tech
//    record CONTINUES (this is why the plain C++ 'tech >= 11.0' is right; a
//    '!(tech < 11.0)' rewrite dropped one record, original 8 vs rebuilt 7);
//  - drop if word[rec+0xa] in {0x78,0x79,0x7a,0x7c,0x7d} (0x004fa283-0x004fa2b3);
//  - switch c (jump table 0x004fa4e4): c=0 wants (rec[0]&7)==1, 1:==4, 2:==2,
//    3:==3, 4:==5, 5: wants t not in {6,7}; c=6 only when mode==1 and
//    FCOMP [3*biome*8 + 0x56d668] (= biomeTech[biome*6]) with JNZ on AH&0x41
//    (drop unless tech > newCap strictly, 0x004fa439-0x004fa452) and ++self+0x88
//    (0x004fa48f-0x004fa496).
// On a match store rec-0x3e into cat c's slot, then ALL 7 pointers and the count
// advance together (0x004fa305.. etc; equivalent to one n shared per pass).
// After the table: NULL terminator at self+0x124 + (c*127 + n)*4 (0x004fa4c7)
// and n at self+0x5c + (c+1)*4, i.e. m_listCounts[c] (0x004fa4d2).
// The table is zero in the image (the archive loader fills it at game start), so
// the fixture random-fills all 126 records via st.fill (identical byte stream on
// both sides; .data is reset before each side): drives every category filter, the
// id skips and the three float gates including NaN/inf tech values. m_mode is
// biased 0/1 so the mode==1 gate and case6 run; g_wCurrentBiomeId stays 0..6 so
// the biome-table reads of the initialized .data rows stay in range.
typedef void (__attribute__((thiscall)) *EncPopulate_t)(void *);
RE_SELFTEST(0x004fa1f0, "CEncyclopediaScreen_PopulateUnitCategoryLists", 60)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x140c);
    st.fill(self, 0x140c);
    *(int32_t *)(self + 0x08) = (int32_t)st.range(0, 1);        // m_mode
    st.fill(g_unitTypeScanStart, 126 * 0x268);                  // 0x005769c6..0x005898f6
    g_wCurrentBiomeId = (int16_t)st.range(0, 6);
    st.call<EncPopulate_t>(self);
}

// Diagnostic (session 233): fully deterministic inputs to find WHICH record
// class diverges. biome=1: nextCap=[0x56d698]=0.11f, newCap=[0x56d680]=0.01f.
// Case 0 runs mode=1, case 1 mode=0 (gate2 is only reachable in mode 0 with
// tech near 11.0, since gate1 already drops tech > 0.11 in mode 1).
// All 126 records neutralized to t=7/tech=+inf/id=0, then 26 crafted (indices
// 0..25): +inf, -inf, QNaN, SNaN, 11.0f, 11.0f-1ulp, 11.0f+1ulp, nextCap exact,
// nextCap+1ulp, +denormal, -0.0, +inf/QNaN/SNaN, -denormal, min normal, 0.01
// exact, 0.01+1ulp, then t4@0.01+ulp, t2@0.05, t3@min-normal, t5@QNaN, t6@0.05,
// t7@0.083, t0@11.0+id0x78, t1@0.25, and ids 0x78/0x7c/0x7d on three nextCap
// records. Hand-simulated from the asm:
//   mode=1: counts {10,1,1,1,1,14,6}, newUnitsCount=6
//   mode=0: counts {13,1,1,1,1,17,0}, newUnitsCount=0
RE_SELFTEST(0x004fa1f0, "PopulateDiag", 2)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x140c);
    st.fill(self, 0x140c);
    *(int32_t *)(self + 0x08) = (st.index == 0) ? 1 : 0;        // m_mode
    uint8_t *T = g_unitTypeScanStart;
    for (int i = 0; i < 126; i++) {
        uint8_t *tb = T + i * 0x268;
        tb[0] = 7;
        *(uint16_t *)(tb + 0x0a) = 0;
        *(uint32_t *)(tb - 0x32) = 0x7f800000u;                 // +inf tech
    }
    static const uint32_t bits[26] = {
        0x7f800000u, 0xff800000u, 0x7fc00000u, 0x7f800001u, 0x41300000u,
        0x412ffffeu, 0x41300001u, 0x3de147aeu, 0x3de147afu, 0x00000001u,
        0x80000000u, 0x3de147aeu, 0x3de147aeu, 0x3de147aeu, 0x80000001u,
        0x00400000u, 0x3c23d70au, 0x3c23d70bu, 0x3c23d70bu, 0x3d4ccccdu,
        0x00400000u, 0x7fc00000u, 0x3d4ccccdu, 0x3daaaaabu, 0x41300000u,
        0x3e800000u };
    static const uint8_t tp[26] = { 1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1, 4, 2, 3, 5, 6, 7, 0, 1 };
    static const uint16_t idp[26] = { 0,0,0,0,0,0,0,0,0,0,0,0x78,0x7c,0x7d,0,0,0,0,0,0,0,0,0,0,0x78,0 };
    for (int i = 0; i < 26; i++) {
        uint8_t *tb = T + i * 0x268;
        tb[0] = tp[i];
        *(uint16_t *)(tb + 0x0a) = idp[i];
        *(uint32_t *)(tb - 0x32) = bits[i];
    }
    g_wCurrentBiomeId = 1;
    st.call<EncPopulate_t>(self);
}

// ---------------------------------------------------------------------------
// M136k (session 430): the yard-screen Ctor pair (0x004f5830 Dtor), the background
// init (0x004f5b10) and the HUD render (0x004f75e0). The sprite/animated callees
// were re-read in this session (asm.py):
//   0x00503500 ReleaseSurface: CMP [ESI],0 / JZ guards the vtable+0x8 Release
//     (0x00503508-0f), then zeroes fields +0..+0x38, RET 0.
//   0x00502f30 CSpriteSurface_Dtor: identical shape (0x00502f36-42).
//   0x005038f0 CAnimatedSprite_ReleaseAllFrames (and the 0x00503610 thunk): guarded
//     Release at +8/+c, frees frames[i] via 0x00523220 only while [EBP]!=0 and
//     word[EBP+0x5c] > 0 (0x00503913-1a), frees+NULLs [EBP] at 0x0050398a-97.
// So zeroing the 0x1ec..0xa68 sprite/animated array makes every sprite callee a
// no-op (the guard is the sprite's +0 pointer: 0x00503554 TEST/JZ in the blit, the
// CMP lines above in the others) while the scalar 0x00..0x1ec area stays random.
// ---------------------------------------------------------------------------

static int __stdcall yard_dd_release(void *pThis) { (void)pThis; return 0; }

// 0x004f5830: CFortYardScreen_Dtor: thiscall(self), RET 0 (SUB ESP,8 / ADD ESP,8).
// 18 ReleaseSurface calls (sprites 0,1,2 and 4..18; sprite 3 is skipped), then the
// vtable+0x8 Release on self+0x1e8 when non-NULL (0x004f5907-17, stores 0 at +0x1e8),
// 7x 0x005038f0 on the animated sprites (+0x7c8..+0xa08), the hit-mask frees at
// self+0x124/+0x128 (0x004f597b/0x004f5998 CALL 0x00523220, guarded) with 0 stored
// back, 7x the 0x00503610 (0x005038f0) thunk in reverse frame order, then 25
// 0x00502f30 dtors for sprites 24..0 (0x004f5a01-0x4f5b07). Hit masks are
// crt_malloc'd per side so the function's own CRT free releases its own block
// (session-429 rule); the mock surface object is never freed.
typedef void (__attribute__((thiscall)) *YardDtor_t)(void *);
RE_SELFTEST(0x004f5830, "CFortYardScreen_Dtor", 150)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xa68);
    st.fill(self, 0xa68);
    memset(self + 0x1ec, 0, 0xa68 - 0x1ec);          // zeroed sprite/animated arrays
    *(uint32_t *)(self + 0x124) = 0;                 // pin all three callee-used fields:
    *(uint32_t *)(self + 0x128) = 0;                 // a random st.fill value here would
    *(uint32_t *)(self + 0x1e8) = 0;                 // free() / Release() garbage
    if (st.range(0, 1))
        *(uint32_t *)(self + 0x124) = (uint32_t)(uintptr_t)crt_malloc(0x100);  // freed 0x4f597b
    if (st.range(0, 1))
        *(uint32_t *)(self + 0x128) = (uint32_t)(uintptr_t)crt_malloc(0x100);  // freed 0x4f5998
    if (st.range(0, 1)) {
        uintptr_t *vtbl = (uintptr_t *)st.buf(1, 0x20);
        memset(vtbl, 0, 0x20);
        vtbl[2] = (uintptr_t)&yard_dd_release;       // slot +0x8 (0x4f5914 CALL [ECX+8])
        void **surf = (void **)st.buf(2, 0x10);
        surf[0] = vtbl;
        *(void **)(self + 0x1e8) = surf;
    }
    st.ignore(0x0056f920, 0x400);   // SmartHeap control block (Q52 precedent: the
                                    // CRT malloc/free pair dirties it nondeterministically)
    st.call<YardDtor_t>(self);
}

static int __stdcall yard_dd_blt(void *pThis, void *pDestRect, void *pSrcSurf,
                                 void *pSrcRect, uint32_t dwFX, void *pBltFx)
{
    (void)pThis; (void)pDestRect; (void)pSrcSurf; (void)pSrcRect; (void)dwFX; (void)pBltFx;
    return 0;
}

// 0x004f5b10: CFortYardScreen_InitBackgroundSurfaceAndState: thiscall(self), RET 0.
// UNGUARDED vtable call at 0x004f5b3f CALL [ECX+0x14] (IDirectDrawSurface2::Blt on
// self+0x1e8, args destRect=0x005b9e60, src 0, srcRect 0, dwFX 0x01000400 colour-fill,
// DDBLTFX block on the stack: dwSize 100 at 0x004f5b2a) - the fixture always links a
// mock surface there. Then four int32 /10 fields via IMUL 0x66666667 + SAR 2
// (= C++ signed /10) fed through FILD/FSTP dword to +0x178/+0x180/+0x188/+0x190
// (0x004f5b42-0x4f5bde), and four FILD(global) FSUB/FADD dword + FSTP to
// +0x17c/+0x184/+0x18c/+0x194 (0x004f5be4-0x4f5c3b) - one 32-bit round per store.
// Clears +0x12c/+0x170 and bytes +0x16/+0x119/+0x11a/+0x11b/+0x11e/+0x11f/+0x120,
// sets +0x164/+0x168 = g_budgetTierCap, +0x16c = 0, and the globals
// g_MeshDetailFlag_558e88=0, g_dword_558e8c=4, g_dword_5bdd80=0 (0x004f5c76-86).
// The six 0x00503550 blits (sprites +0x264,+0x228,+0x1ec,+0x2a0, then +0x660+60*state
// and +0x714+60*state2 via the *3/*5/*4 LEA at 0x004f5cdb-0x4f5d08) are no-ops on the
// zeroed sprites; states pinned 0..3 so both indices stay inside the struct.
typedef void (__attribute__((thiscall)) *YardInitBg_t)(void *);
RE_SELFTEST(0x004f5b10, "CFortYardScreen_InitBackgroundSurfaceAndState", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xa68);
    st.fill(self, 0xa68);
    memset(self + 0x1ec, 0, 0xa68 - 0x1ec);
    uintptr_t *vtbl = (uintptr_t *)st.buf(1, 0x20);
    memset(vtbl, 0, 0x20);
    vtbl[5] = (uintptr_t)&yard_dd_blt;               // slot +0x14 (0x4f5b3f)
    void **surf = (void **)st.buf(2, 0x10);
    surf[0] = vtbl;
    *(void **)(self + 0x1e8) = surf;                 // unguarded callee slot
    self[0x11a] = (uint8_t)st.range(0, 3);           // m_classBtnState  (sprite 19..22)
    self[0x11b] = (uint8_t)st.range(0, 3);           // m_classBtnState2 (sprite 22..25)
    g_CursorX_5b7874 = (int32_t)st.range(0, 1300) - 50;   // signed /10 at 0x004f5b42
    g_CursorY_5b7878 = (int32_t)st.range(0, 1100) - 50;
    g_nScreenWidth_5b75e0  = (int16_t)st.range(320, 1280);  // MOVSX words 0x004f5b6c/0x004f5bbd
    g_nScreenHeight_5b7834 = (int16_t)st.range(240, 1024);
    st.call<YardInitBg_t>(self);
}

// 0x004f75e0: CFortYardScreen_RenderHUDAndResourceMeters: thiscall(self), RET 0
// (PUSH ECX entry, POP ECX exit). Covered: the four entry blits on sprites
// 2,0,1,3 (all no-ops via the 0x00503554 guard), the point clamp at 0x004f762d-3c
// (CMP [0x164],[0x00546354]; store cap when strictly above) and the m_stateStep <= 1
// arm (0x004f7642 CMP [0x170],1 / JBE) with its two indexed blits at 0x004f7c2d-0x4f7c67.
// The stateStep > 1 arm is NOT covered: it reads [animatedSprite+4] as a live frame
// record (0x004f768f MOV ESI,[EBX+4] then unbounded RECT math at +0x8/+0x18), walks
// g_pCameraController_5bde80->[fort] unguarded and ends in the font manager
// (SelectAndLoadFont/DrawTextLine, the open Q59 fixture).
typedef void (__attribute__((thiscall)) *YardRenderHud_t)(void *);
RE_SELFTEST(0x004f75e0, "CFortYardScreen_RenderHUDAndResourceMeters", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xa68);
    st.fill(self, 0xa68);
    memset(self + 0x1ec, 0, 0xa68 - 0x1ec);
    *(int32_t *)(self + 0x170) = (int32_t)st.range(0, 1);   // m_stateStep: pin the <=1 arm
    self[0x11a] = (uint8_t)st.range(0, 3);                  // sprite 19..22
    self[0x11b] = (uint8_t)st.range(0, 3);                  // sprite 22..25 (+0x7c8, zeroed)
    st.call<YardRenderHud_t>(self);
}

// 0x004f7f60: CFortYardScreen_AnimateFortPointBalanceChange: thiscall(self), RET 0
// (pack asm 0x004f7f60..0x004f8062 read this session). Pure int state machine:
// sign of delta [self+0x16c] branches at 0x004f7f67 (JGE up). DOWN arm 0x004f7f6f..:
// byte [0x120] gates SoundPlayChannel(0x9f) at 0x004f7f82; CMP EAX,0xffffd8f0 at
// 0x004f7f93 - JLE arm (delta <= -10000) does cur += 0xffffd8f0 / delta += 0x2710
// (0x004f7fba-0x004f7fcb), else cur += delta, delta = 0 (0x004f7fa7-0x004f7faf);
// [0x120] := 0, [0x11b] := 2. UP arm 0x004f7fd3..: byte [0x11f] gates sound 0x9e
// (0x004f7fe6); CMP EAX,0x2710 at 0x004f7ff7 - JGE arm (delta >= 10000) cur += 10000
// / delta += 0xffffd8f0 (0x004f801b-0x004f802c), else cur += delta, delta = 0
// (0x004f800b-0x004f8013); [0x11f] := 0, [0x11a] := 2; then the UP arm calls
// 0x00503ae0 and 0x00503d90 with this = self+0xa08 (LEA 0x004f8037). Tail clamp
// 0x004f8051-0x004f8059: cur < 0 -> cur = 0 (both arms).
// Fixture: pin 0x11f/0x120 to 0 so no SoundPlayChannel path runs (g_SoundMgr_5b78c8:
// directsound, skip class of session 430). The animated entry at self+0xa08 must be
// LIVE for the UP arm (fnctx asm of both callees THIS session): 0x00503ae0
// BlitCurrentFrame derefs [[entry+4]] at 0x00503ae5 and returns at 0x00503ae9 when it
// is 0 - rec[0]=0 means [0x005fe230] and the byte [0x005b7fe4] are never touched;
// 0x00503d90 AdvanceFrameFixedPoint IDIVs frameCount<<8 at 0x00503dae (word +0x5c==0
// faults) and indexes the frame table at [entry+0] at 0x00503df4/0x00503e06. With
// +0x5c in 1..4 and +0x58 in 0..0x400 the table index stays <= 5 (0x00503ddf subtracts
// only one period 0x5c<<8 per call - original quirk), inside the 8-slot table.
typedef void (__attribute__((thiscall)) *YardAnimPts_t)(void *);
RE_SELFTEST(0x004f7f60, "CFortYardScreen_AnimateFortPointBalanceChange", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xa68);
    st.fill(self, 0xa68);
    self[0x11f] = 0;                                   // m_pointAnimUp   (0x004f7fd3 gate)
    self[0x120] = 0;                                   // m_pointAnimDown (0x004f7f6f gate)
    *(int32_t *)(self + 0x164) = (int32_t)st.rand();   // m_fortPointsCurrent
    *(int32_t *)(self + 0x16c) = (int32_t)st.rand();   // m_fortPointsDelta: spans both signs and both +-10000 arms
    uint8_t *entry = self + 0xa08;                     // the entry 0x004f8037 addresses
    uint32_t *rec = (uint32_t *)st.buf(1, 0x20);
    memset(rec, 0, 0x20);                              // rec[0]=0 -> 0x00503ae9 JZ early-return
    uint32_t *table = (uint32_t *)st.buf(2, 8 * 4);
    for (int i = 0; i < 8; i++) table[i] = (uint32_t)(uintptr_t)rec;
    *(uint32_t *)(entry + 0x00) = (uint32_t)(uintptr_t)table;   // frame table (0x00503dec)
    *(uint32_t *)(entry + 0x04) = (uint32_t)(uintptr_t)rec;     // current frame record
    *(int32_t *)(entry + 0x58) = (int32_t)st.range(0, 0x400);   // fixed-point frame pos
    *(uint16_t *)(entry + 0x5c) = (uint16_t)st.range(1, 4);     // frameCount word
    st.call<YardAnimPts_t>(self);
}

// 0x004f8b70: OpenEncyclopediaScreen: fastcall(int category) in ECX (MOV ESI,ECX at
// 0x004f8b78), RET 0 at 0x004f8bb1 (asm 0x004f8b70..0x004f8bb1 read THIS session).
// 0x004f8b7a stores g_mainMenuSel_5bd504 = 8 BEFORE the existence test; [0x005b7870]
// is loaded at 0x004f8b70 and TEST/JNZ 0x004f8b76/0x004f8b84 early-returns when
// non-NULL. M145-25 (session 532): the row was TRUE (the old fixture pinned the
// global non-NULL unconditionally, only the early path ran). Now ARMED: half the
// cases pin g_pEncyclopediaScreen = 0, which takes the alloc path (PUSH 0x140c /
// CALL Mem_Alloc 0x00523420 at 0x004f8b8b, then PUSH ESI + CALL
// CEncyclopediaScreen_Ctor 0x004f8bc0 with ECX = the new block at 0x004f8b97-9a,
// result stored to [0x005b7870] at 0x004f8b9f). The ctor walks its 21x
// CSpriteSurface_Ctor 0x00502ef0 block (0x004f8bcc..) and reaches QuickSurfaceCreate
// 0x00500bc0 at 0x004f8cfd: the selftest child has [0x005fe224] = 0 (no DDraw
// device, same start-up fact as Q118), so those cases fault the SAME way on both
// sides (the 1998 ctor runs identically on both sides - selftest installs no hooks)
// and never reach the 0x004f8b9f store: [0x005b7870] stays 0 and the only compared
// global change is the 0x8 store at 0x004f8b7a. st.ignore covers the SmartHeap
// control block (each alloc case leaks its 0x140c block; Dtor precedent above).
// The alloc-failure arm (TEST/JZ at 0x004f8b93/95 -> store 0 at 0x004f8ba6) cannot
// be armed from the body: the 1998 Mem_Alloc cannot be made to return 0 headless
// (permanent cap, recorded in the fixlog row).
typedef void (__attribute__((fastcall)) *OpenEnc_t)(int);
RE_SELFTEST(0x004f8b70, "OpenEncyclopediaScreen", 100)
{
    if (st.range(0, 1)) {
        uint8_t *enc = (uint8_t *)st.buf(0, 0x140c);
        st.fill(enc, 0x140c);
        g_pEncyclopediaScreen = enc;                   // non-NULL -> 0x004f8b84 JNZ return
    } else {
        g_pEncyclopediaScreen = 0;                     // alloc + Ctor to the DD fault leg
    }
    g_mainMenuSel_5bd504 = (int32_t)st.rand();         // must end 0x8 (0x004f8b7a)
    st.ignore(0x0056f920, 0x400);                      // SmartHeap control block (Q52)
    st.call<OpenEnc_t>((int)st.rand());               // category (ESI, ctor's stack arg)
}

// 0x004f91f0: CEncyclopediaScreen_Cleanup: thiscall(self), RET 0 (pack asm
// 0x004f91f0..0x004f9383 read this session). Order: 0x004f91fb FreeStringTableResource
// 0x004f2370 (fastcall ECX=[self+0x94]; DEREFERENCES [ECX] at 0x004f2373 - no NULL
// guard; when *[ECX]==0 it jumps to 0x004f23be and Mem_Free()s ECX itself, fnctx asm
// this session); guarded frees of g_pUnitStringBlock_576948 / g_pUnitSoundTable_576980
// (CMP/JZ at 0x004f9207/0x004f9221, both fields NULL at startup per Ghidra read_memory
// this session); three CDaveArchive_FreeAllLoadedChunks 0x004fe570 on the static
// archives 0x005bb410/0x005bbf70/0x005bc0b0 - those read [this+0xe0], TEST EAX,EAX,
// JZ 0x004fe60f (fnctx asm) and the archives are zero at startup (Ghidra: 0x005bb4f0
// = 0x005bb410+0xe0 and 0x005bc190 = 0x005bc0b0+0xe0 read zero) -> no-op; the chunk-
// walk arm needs a loaded archive, NOT covered. Then [self+0xb8] mask free + zero
// (guard 0x004f9256), [self+0x120] tracker Dtor 0x004fec50 + free (guard 0x004f926f;
// pinned 0, a live tracker needs the 0x004feb80 ctor), [self+0x1408] IUnknown Release
// via CALL [ECX+8] at 0x004f9296 (guard 0x004f9291; field NOT zeroed), then 21x
// CSpriteSurface_Dtor 0x00502f30 over self+0xf08..0x13f4 (0x3c-stride records; callee
// guards verified session 430 -> zeroed records are no-ops).
// The 0x00523220 frees act on crt_malloc blocks owned by the function (Dtor precedent
// at the top of this file); st.ignore covers the SmartHeap control block (Q52).
typedef void (__attribute__((thiscall)) *EncCleanup_t)(void *);
RE_SELFTEST(0x004f91f0, "CEncyclopediaScreen_Cleanup", 150)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x140c);
    st.fill(self, 0x140c);
    memset(self + 0xf08, 0, 0x4ec);                   // 21 sprite records -> no-op dtors
    uint8_t *tab = (uint8_t *)crt_malloc(8);          // freed by 0x004f23bf (RET at 0x004f23c8)
    *(uint32_t *)tab = 0;                             // *[ECX]==0 -> 0x004f2377 JZ
    *(uint32_t *)(self + 0x94) = (uint32_t)(uintptr_t)tab;
    *(uint32_t *)(self + 0xb8) = (uint32_t)(uintptr_t)crt_malloc(0x40); // free 0x004f925b, zero 0x004f9263
    *(uint32_t *)(self + 0x120) = 0;                  // tracker path skipped (0x004fec50)
    g_pUnitStringBlock_576948 = crt_malloc(0x10);     // free 0x004f920c + NULL 0x004f9214
    g_pUnitSoundTable_576980  = crt_malloc(0x10);     // free 0x004f9224 + NULL 0x004f922c
    if (st.range(0, 1)) {
        uintptr_t *vtbl = (uintptr_t *)st.buf(1, 0x20);
        memset(vtbl, 0, 0x20);
        vtbl[2] = (uintptr_t)&yard_dd_release;        // slot +0x8 = 0x004f9296 CALL [ECX+8]
        void **surf = (void **)st.buf(2, 0x10);
        surf[0] = vtbl;
        *(void **)(self + 0x1408) = surf;             // +0x1408 keeps the value (not nulled)
    } else {
        *(void **)(self + 0x1408) = 0;                // 0x004f9291 JZ skip
    }
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    st.call<EncCleanup_t>(self);
    // 0x004f2370 never writes through [self+0x94] (RET at 0x004f23c8 after Mem_Free),
    // so the raw crt_malloc address of the table stays in buffer 0 and differs per
    // side (case 0 NONDET at buffer0+0x96 first run). The heap block itself is not
    // semantic state; zero the dangling field so both sides compare.
    *(uint32_t *)(self + 0x94) = 0;
}

// ---------------------------------------------------------------------------
// Session 432 (M136k chunk 3): the encyclopedia update/input quartet.
// Shared pins, all verified in asm THIS session:
//  - CSpriteSurface_BlitTransparentTo 0x00503550 returns at 0x00503554-58
//    (MOV ECX,[EAX]; TEST ECX,ECX; JZ 0x00503595) when the sprite record's +0x00
//    surface is 0, so a zeroed sprite block (+0xf08..+0x137b, 21 x 0x3c records)
//    makes every blit in these functions a no-op, whatever the target is.
//  - CursorGallery_SetCursorStyle 0x004e7030 returns at 0x004e7035-37
//    (TEST EAX,EAX; JZ 0x004e7124) with g_pCursorGallery_5b78dc = 0, and it is the
//    only writer of g_bCursorStyleTouched_5bb404 (0x004e7047, past that guard).
//  - FM_GetLeftPress 0x004e1760 is a pure read of g_SnapPressMods_5ee710..14 with
//    nullable outs (0x004e1760-0x004e17a2, RET 0xc); FM_IsLeftDown 0x004e1730 is
//    MOV AL,[0x005ee770]; AND EAX,0x10; RET. Pinning both to 0 keeps the
//    timeGetTime 0x0052a020 sites (0x004f9b5b/0x004f9b84) out of the test.
//  - Tooltip_DestroyHover 0x004e90a0 no-ops on the 0 at [0x005ef324]
//    (0x004e90a7-0x004e90ab, RET at 0x004e90c6 after clearing the global).
//  - Tooltip_UpdateHover 0x004e90d0 cannot run headless at all (session 432): its
//    first call is CALL 0x00504710 at 0x004e90f2 (MeasureTooltipDimensions), which
//    does MOV ECX,[0x005b7e50]; CALL 0x004ff140 at 0x0050475d-64 and faults on the
//    NULL font manager inside SelectAndLoadFont (selftest fault PC 0x004ff230).
//    That is why 0x004f99c0 carries a RE_SELFTEST_SKIP marker in screens.cpp.
//  - g_pFontManager_5b7e50 is 0 at image start (Ghidra read_memory 0x005b7e50,
//    session 432), which is why the four font-driven functions carry
//    RE_SELFTEST_SKIP markers in screens.cpp instead of tests (Q59 fixture open).

// 0x004f9580: CEncyclopediaScreen_InitTransitionAndCategoryTab: thiscall(self), RET.
// Blits sprites[0] (+0xf08) and sprites[18] (+0x1340) to [self+0x1408] (0x004f9591/
// 0x004f95a3, both no-ops under the pin above), then writes the transition fields:
// signed /10 by IMUL 0x66666667 + SAR 2 (0x004f95ba/0x004f95e6/0x004f960b/0x004f9637)
// -> FILD + FSTP into +0x98/+0xa0/+0xa8/+0xb0, and +0x9c/+0xa4/+0xac/+0xb4 =
// FILD [cursor] +/- that slot (0x004f9657-0x004f969f); [self] = 0 (0x004f9693),
// [self+4] = 0 (0x004f95a8); then the tab jump table 0x004f96ab (table 0x004f9778:
// 0..6 -> sprites 4,6,13,8,15,2,11 by +0xff8/0x1070/0x1214/0x10e8/0x128c/0xf80/
// 0x119c; JA 0x004f9761 default -> +0x13f8 = 0) and +0x13fc = 0 everywhere.
typedef void (__attribute__((thiscall)) *EncInitTab_t)(void *);
RE_SELFTEST(0x004f9580, "CEncyclopediaScreen_InitTransitionAndCategoryTab", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x140c);
    st.fill(self, 0x140c);
    memset(self + 0xf08, 0, 0x4ec);                        // 21 sprite records
    *(uint32_t *)(self + 0x1408) = 0;                      // target never deref'd
    *(int32_t *)(self + 0x7c) = (int32_t)st.range(0, 9) - 2;   // tab -2..7 (default at >6/<0)
    g_CursorX_5b7874 = (int32_t)st.range(0, 1500);
    g_CursorY_5b7878 = (int32_t)st.range(0, 1200);
    g_nScreenWidth_5b75e0 = (int16_t)st.range(320, 1024);
    g_nScreenHeight_5b7834 = (int16_t)st.range(240, 768);
    st.call<EncInitTab_t>(self);
}

// 0x004f97a0: CEncyclopediaScreen_StepOpenTransition: thiscall(self), RET, AL != 0
// when the transition finished (0x004f9887 MOV AL,1 / 0x004f98ec XOR AL,AL). Only
// callees: the CRT float->int helper 0x005283d0 (0x004f97aa/0x004f97c7/0x004f97e9/
// 0x004f9808, fed by FLD +0x9c/+0xa4/+0xac/+0xb4) and one DirectDraw Blt
// CALL [EDX+0x14] with pThis = g_pBackBuffer_5fe230 (0x004f9876 finished path /
// 0x004f98a8 stepping path), answered by yard_dd_blt. x87expr.py 0x004f97a0
// --from 0x004f98ab --to 0x004f9903 (session 432) prints exactly
//   004f98e5 [+0x9c] = ([+0x9c] - [+0x98]); 004f98ee [+0xa4] = ([+0xa0] + [+0xa4]);
//   004f98f6 [+0xac] = ([+0xac] - [+0xa8]); 004f98fc [+0xb4] = ([+0xb0] + [+0xb4]).
// The float slots are pinned to whole numbers so the 0x005283d0 conversions cannot
// see NaN/Inf (garbage from st.fill) and the RECT clamps 0x004f97b9-0x004f981c
// (TEST/JGE, CMP/MOVSX screen globals) stay in range.
typedef int (__attribute__((thiscall)) *EncStepOpen_t)(void *);
RE_SELFTEST(0x004f97a0, "CEncyclopediaScreen_StepOpenTransition", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x140c);
    st.fill(self, 0x140c);
    for (int i = 0; i < 8; i++)
        *(float *)(self + 0x98 + i * 4) = (float)((int)st.range(0, 1260) - 160);
    *(int32_t *)(self + 0x00) = (int32_t)st.range(0, 12);  // m_transitionStep
    *(uint32_t *)(self + 0x1408) = st.range(0, 1) ? 0u : (uint32_t)(uintptr_t)self;
    g_nScreenWidth_5b75e0 = (int16_t)st.range(320, 1024);
    g_nScreenHeight_5b7834 = (int16_t)st.range(240, 768);
    uintptr_t *vtbl = (uintptr_t *)st.buf(1, 0x20);
    memset(vtbl, 0, 0x20);
    vtbl[5] = (uintptr_t)&yard_dd_blt;                     // slot +0x14
    void **bb = (void **)st.buf(2, 0x10);
    bb[0] = vtbl;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)bb;
    st.ret(st.call<EncStepOpen_t>(self) & 0xff);
}

// 0x004f9390: CEncyclopediaScreen_UpdateAndRender: thiscall(self), RET. Switch
// 0x004f939d-0x004f93a6 (MOVSX byte [ESI+0x8c], CMP 4 / JA 0x004f955e, table
// 0x004f9564). M145-25 (session 532): the row was TRUE (state 3 remapped to the
// default, m_mode pinned 2/3, g_pEncyclopediaScreen pinned 0). Now ARMED - whole
// function asm 0x004f9390..0x004f9562 read THIS session:
//  - state 1 0x004f93af -> 0x004f9580, state 2 0x004f93c2 -> 0x004f97a0 (AL gate
//    writes state 3 at 0x004f93cf), state 4 0x004f944d, >4 default: old pins kept;
//  - state 3 (caseD_3 0x004f93db): 0x004fee80 this = [self+0x120] (0x004f93ee),
//    pushes sprite0.surface [self+0xf08] and blitPage byte [0x005bc4d4]; the head
//    reads counts[page] = [[trk+4] + page*4] (0x004fee8c-92) and JZ-exits on 0 -
//    the st.buf(4) tracker (layout = the session-531 st_tacmap.cpp:1085-1095 mock)
//    keeps counts[0] = 0 so the restore loop / surface-vtable legs stay cold;
//    0x004f9910 runs with the mask pin of the 0x004f9910 test (buffer 5, header
//    8/8/2/1, +0xb8 = +0x11c); if [self+4] < g_nDrawPage_5b7bd4 (0x004f9400-0d)
//    the sprite0 blit 0x00503550 (+0 = 0 -> no-op) and 0x004fa9c0/0x004faa90 run -
//    all three return immediately at 0x004fa9c8/0x004faa9d when [self+0x7c] == -1
//    (pinned for state-3 cases), so the unit-record/font legs (0x00477980/
//    0x004ff140/0x004ffc10 - the Q59 fixture) stay uncovered; [self+4] INC
//    (0x004f942a-2e); [0x005b9a18] pinned non-0 skips 0x004f99c0 (0x004f9436-38);
//    0x004fa500 also returns early on [self+0x7c] == -1 (0x004fa509);
//  - state 0: mode 0 (0x004f94d4) AddDirtyRect 0x004fed10 with this = [0x005bbd5c]
//    pinned to the same st.buf(4) tracker and the .data rect-quad 0x005b9e60 pushed
//    at 0x004f94e2 (page = blit 0, arg 0): counts[0] 0 -> 1 and the pool rect writes
//    land in the compared st.buf; the FatalError guards hold via cap 4 +
//    drawPage >= 1 in this arm. ResetAllMainMenuButtons 0x00509f80 +
//    RenderMainMenuScreen 0x00509350 (this = [0x005fe230] backbuffer mock, 0x004f94ec-
//    f7) are not mapped headless: those cases fault PAIRED inside, what was written
//    before is compared. [0x005bc4ac] = 0 skips 0x00508fb0 (0x004f9502);
//    [0x005bd504] := 0. Mode 1 (0x004f9473): four 0-stores at 0x00574b3c/34/38/88,
//    0x005b9a1c := 1, then [0x005bb3f8] != 0 (st.buf(4) pin) -> byte [+0x22]=1 +
//    0x005bd504=1 clean; == 0 -> alloc 0x3e4 + CChronicleScreen_Ctor 0x004fadb0 to
//    the DirectDraw leg, paired fault before the 0x004f94b2 store; the alloc-fail JZ
//    0x004f94a9 unarmable. Modes 2/3 -> tail only (old behaviour);
//  - tail LAB_004f9511 (every case-0 mode): yard st.buf(1,0x40) via [0x005b78d8]
//    (unguarded 0x004f9521 MOV byte [EDI+0x3c],BL), 7+7 dword copy from self+0xc
//    into [EDI+0x00/+0x1c], self+0x7c -> [EDI+0x38]; g_pEncyclopediaScreen =
//    crt_malloc(0x140c) on half of the case-0 cases, initialised like the 0x004f91f0
//    test (heap +0x94 tab with *tab=0 so 0x004f2370 frees the block itself, +0xb8
//    heap mask, +0x120 = 0 tracker skip, +0x1408 = 0, sprites zeroed): the
//    0x004f91f0 Cleanup + Mem_Free 0x00523220 (0x004f954f) + [0x005b7870] := 0 tail
//    the row wanted now runs. st.ignore covers the SmartHeap control block (Q52).
typedef void (__attribute__((thiscall)) *EncUpdate_t)(void *);
RE_SELFTEST(0x004f9390, "CEncyclopediaScreen_UpdateAndRender", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x140c);
    st.fill(self, 0x140c);
    memset(self + 0xf08, 0, 0x4ec);
    int sel = (int)st.range(0, 7);
    int state = (sel < 2) ? 0 : (sel == 2 ? 1 : (sel == 3 ? 2 : (sel < 6 ? 3 : 7)));
    int mode = (state == 0) ? (int)(st.range(0, 3) == 3 ? 2 : st.range(0, 2)) : 2;
    self[0x8c] = (uint8_t)state;
    self[0x8d] = 0;                                            // ProcessInput pin
    *(int32_t *)(self + 0x8) = (int32_t)mode;                  // m_mode
    for (int i = 0; i < 8; i++)
        *(float *)(self + 0x98 + i * 4) = (float)((int)st.range(0, 1260) - 160);
    *(int32_t *)(self + 0x7c) = (state == 3) ? -1 : ((int32_t)st.range(0, 7) - 1);
    *(uint32_t *)(self + 0x13f4) = 0;
    *(uint32_t *)(self + 0x13f8) = st.range(0, 1)
        ? 0u : (uint32_t)(uintptr_t)(self + 0xf08 + 0x3c * st.range(0, 20));
    uint8_t *yard = (uint8_t *)st.buf(1, 0x40);                // 0x004f9511 tail target
    st.fill(yard, 0x40);
    g_pFortYardScreenOld = yard;
    uint8_t *trk = (uint8_t *)st.buf(4, 0x100);                // CDirtyRectTracker mock
    memset(trk, 0, 0x100);
    *(int32_t *)(trk + 0x00) = 4;                              // capacity
    *(void **)(trk + 0x04) = trk + 0x10;                       // counts per page
    *(void **)(trk + 0x08) = trk + 0x20;                       // pool-B page bases
    *(void **)(trk + 0x0c) = trk + 0x30;                       // pool-A page bases
    *(void **)(trk + 0x20) = trk + 0x90;                       // page 0 pool B
    *(void **)(trk + 0x30) = trk + 0x50;                       // page 0 pool A
    *(uint32_t *)(self + 0x120) = (uint32_t)(uintptr_t)trk;    // this at 0x004f93ee
    *(uint32_t *)(uintptr_t)0x005bbd5c = (uint32_t)(uintptr_t)trk;  // this at 0x004f94dc
    g_nBlitPage_5bc4d4 = 0;                                    // page arg in both legs
    g_nDrawPage_5b7bd4 = (mode == 0 && state == 0)
        ? (uint8_t)st.range(1, 3) : (uint8_t)st.range(0, 3);    // AddDirtyRect guard
    if (state == 3) {
        uint8_t *m = (uint8_t *)st.buf(5, 0x1000);             // 0x004f9910 mask pin
        memset(m, 0, 0x1000);
        *(int32_t *)(m + 0x00) = 8;  *(int32_t *)(m + 0x04) = 8;
        *(int32_t *)(m + 0x08) = 2;  *(int32_t *)(m + 0x0c) = 1;
        *(uint32_t *)(self + 0x0b8) = (uint32_t)(uintptr_t)m;
        *(uint32_t *)(self + 0x11c) = (uint32_t)(uintptr_t)m;
        *(int32_t *)(self + 0x04) = (int32_t)st.range(0, 6);   // vs drawPage, then INC
        *(uint32_t *)(uintptr_t)0x005b9a18 = 1;                // 0x004f9438 skips 0x004f99c0
    }
    if (state == 0 && mode == 1)                               // 0x004f9473/0x004f94c9
        *(uint32_t *)(uintptr_t)0x005bb3f8 =
            st.range(0, 1) ? (uint32_t)(uintptr_t)trk : 0u;    // !=0: byte[trk+0x22]=1...
    g_pEncyclopediaScreen = 0;
    if (state == 0 && st.range(0, 1)) {                        // Cleanup+Mem_Free tail
        uint8_t *enc = (uint8_t *)crt_malloc(0x140c);
        if (enc) {
            memset(enc, 0, 0x140c);
            uint8_t *tab = (uint8_t *)crt_malloc(8);           // freed by 0x004f23bf
            if (tab) *(uint32_t *)tab = 0;                     // *[ECX]==0 -> 0x004f2377
            *(uint32_t *)(enc + 0x94)   = (uint32_t)(uintptr_t)tab;
            *(uint32_t *)(enc + 0xb8)   = (uint32_t)(uintptr_t)crt_malloc(0x40);
            *(uint32_t *)(enc + 0x120)  = 0;                   // 0x004fec50 skipped
            *(uint32_t *)(enc + 0x1408) = 0;                   // 0x004f9291 skip
            memset(enc + 0xf08, 0, 0x4ec);                     // 21 sprite dtors no-op
            g_pEncyclopediaScreen = enc;
        }
    }
    *(uint32_t *)(uintptr_t)0x005bc4ac = 0;                    // 0x004f9502 skips 0x00508fb0
    g_CursorX_5b7874 = (int32_t)st.range(0, 1500);
    g_CursorY_5b7878 = (int32_t)st.range(0, 1200);
    g_nScreenWidth_5b75e0 = (int16_t)st.range(320, 1024);
    g_nScreenHeight_5b7834 = (int16_t)st.range(240, 768);
    uintptr_t *vtbl = (uintptr_t *)st.buf(2, 0x20);
    memset(vtbl, 0, 0x20);
    vtbl[5] = (uintptr_t)&yard_dd_blt;                         // 0x004f97a0/0x00509350 Blt
    void **bb = (void **)st.buf(3, 0x10);
    bb[0] = vtbl;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)bb;
    st.ignore(0x0056f920, 0x400);                              // SmartHeap control (Q52)
    st.call<EncUpdate_t>(self);
}

// ---- 136k chunk 4 (session 433): the CChronicleScreen group, size 0x3e4
// (screens.cpp:207 static_assert). ----

// 0x004fafa0: CChronicleScreen_Dtor: thiscall(self), RET. M145-25 (session 532): the
// row was TRUE (old body pinned every freeable field 0, so the four guarded Mem_Free
// paths and all 22 sprite calls were no-ops). Now ARMED (asm 0x004fafa0..0x004fb140
// re-read THIS session):
//  - guarded frees: +0x140 hitMask (MOV/TEST/JZ/CALL 0x00523220 at 0x004fafa9-b4,
//    store 0 at 0x004fafbc), +0x138 scriptBuf (0x004fb089-94, zero 0x004fb09c),
//    +0x124 obstacles (0x004fb0a6-b1, zero 0x004fb0b9), +0x13c p13c
//    (0x004fb0c3-ce, zero 0x004fb0d6): each independently a crt_malloc block (the
//    1998 Mem_Free releases it; heap itself is not compared) or 0 (JZ
//    0x004fafc6/0x004fb0a6/0x004fb0c3/0x004fb0e0). st.ignore covers the SmartHeap
//    control block (Q52, the 0x004f5830 Dtor precedent above).
//  - the three COM Releases at +0x144/+0x148/+0x14c ARE unconditional
//    (0x004fafd3-f4: MOV EAX,[ESI+0x14x]; PUSH EAX; MOV ECX,[EAX]; CALL [ECX+8],
//    no TEST - re-verified THIS session): all three keep the shared mock with
//    yard_dd_release at vtbl[2].
//  - the 11 sprite records sit at +0x150 + k*0x3c (LEA sites THIS session:
//    0x004fafc6 = +0x150, then 0x004faff7/0x004fb004/0x004fb011/0x004fb020/
//    0x004fb02f/0x004fb03e/0x004fb04d/0x004fb05c/0x004fb06b/0x004fb07a =
//    +0x18c..+0x3a8): pass one is 11x CALL 0x00503500 (0x004fafce..0x004fb084),
//    pass two 11x CALL 0x00502f30 in reverse record order (0x004fb0e0..0x004fb138,
//    the last three from the saved EBP/EBX/EDI). Both callees guard on the record's
//    +0 surface dword and then zero fields +0..+0x38 (session-430 note at the top
//    of this file), so pinning each +0 independently to the mock (Release stub runs,
//    the 0x00503500 pass zeroes the record, the 0x00502f30 pass then no-ops) or 0
//    arms 0..22 Release calls per case.
typedef void (__attribute__((thiscall)) *ChronDtor_t)(void *);
RE_SELFTEST(0x004fafa0, "CChronicleScreen_Dtor", 100)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3e4);
    st.fill(self, 0x3e4);
    memset(self + 0x150, 0, 0x3e4 - 0x150);           // sprite records, armed via +0
    uintptr_t *vtbl = (uintptr_t *)st.buf(1, 0x20);
    memset(vtbl, 0, 0x20);
    vtbl[2] = (uintptr_t)&yard_dd_release;            // CALL [ECX+8] at 0x004fafdc/e8/f4
    void **surf = (void **)st.buf(2, 4);
    surf[0] = vtbl;
    *(void **)(self + 0x144) = surf;                  // unconditional COM Releases
    *(void **)(self + 0x148) = surf;
    *(void **)(self + 0x14c) = surf;
    for (int k = 0; k < 11; k++)                      // 22 guarded sprite calls
        *(uint32_t *)(self + 0x150 + k * 0x3c) =
            st.range(0, 1) ? (uint32_t)(uintptr_t)surf : 0u;
    *(uint32_t *)(self + 0x124) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)crt_malloc(0x100) : 0u;   // freed 0x004fb0b1
    *(uint32_t *)(self + 0x138) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)crt_malloc(0x400) : 0u;   // freed 0x004fb094
    *(uint32_t *)(self + 0x13c) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)crt_malloc(0x40)  : 0u;   // freed 0x004fb0ce
    *(uint32_t *)(self + 0x140) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)crt_malloc(0x1000): 0u;   // freed 0x004fafb4
    st.ignore(0x0056f920, 0x400);                     // SmartHeap control block (Q52)
    st.call<ChronDtor_t>(self);
}

// 0x004fbaf0: CChronicleScreen_StepOpenTransition: thiscall(self), RET, returns AL
// (1 when openTick reaches 10 at 0x004fbb7d, 0 while the iris still moves). Only AL
// is meaningful (TEST AL,AL at the caller 0x004fb17b) so st.ret masks 0xff, as in
// the 0x004f97a0 test. The four _ftol 0x005283d0 conversions (0x004fbafa, 0x004fbb17,
// 0x004fbb39, 0x004fbb58) read the floats +0xc8/+0xd0/+0xd8/+0xe0; all eight floats
// +0xc4..+0xe0 are set integer-valued so the conversions and the tail x87 stay equal
// under -ControlWord 007f. DD_BLT goes through [0x005fe230] vtbl[5] (+0x14) at
// 0x004fbbc8 / 0x004fbbf4 -> yard_dd_blt; surf14c (+0x14c) is only passed (pinned 0)
// and the 0x5b9e60 srcRect is passed by address, never read. openTick (+0x10) runs
// 0..12 so both the complete arm (0x004fbb82: openRect = full screen, state +0x22 =
// 3, b1c +0x1c = 0, AL 1) and the animate arm run. x87expr.py 0x004fbaf0 --from
// 0x004fbbf7 --to 0x004fbc4e (run this session) gives exactly the rebuilt C:
//   +0xc8 = +0xc8 - +0xc4, +0xd0 = +0xcc + +0xd0, +0xd8 = +0xd8 - +0xd4,
//   +0xe0 = +0xdc + +0xe0  (all four read the pre-store values).
typedef int (__attribute__((thiscall)) *ChronStep_t)(void *);
RE_SELFTEST(0x004fbaf0, "CChronicleScreen_StepOpenTransition", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3e4);
    st.fill(self, 0x3e4);
    *(uint32_t *)(self + 0x14c) = 0;
    *(int32_t *)(self + 0x10) = (int32_t)st.range(0, 12);         // openTick
    for (int i = 0; i < 8; i++)
        *(float *)(self + 0xc4 + i * 4) = (float)(((int32_t)st.range(0, 1400) - 200));
    g_nScreenWidth_5b75e0 = (int16_t)st.range(320, 1024);
    g_nScreenHeight_5b7834 = (int16_t)st.range(240, 768);
    uintptr_t *vtbl = (uintptr_t *)st.buf(1, 0x20);
    memset(vtbl, 0, 0x20);
    vtbl[5] = (uintptr_t)&yard_dd_blt;                            // 0x004fbbc8/0x004fbbf4
    void **bb = (void **)st.buf(2, 0x10);
    bb[0] = vtbl;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)bb;
    st.ret(st.call<ChronStep_t>(self) & 0xff);
}

// 0x004fbc50: CChronicleScreen_AnimateShutterAndRenderOverlay: thiscall(self, dst),
// RET 4 (0x004fbdb3). dst = mock surface: both shutter blits are dst's vtbl[5]
// CALL [ECX+0x14] (0x004fbca7 / 0x004fbcd3) with 6 args; the rect/surface operands
// ([ESI+0x27c], [ESI+0x280], [ESI+0x290]) are only pushed, never read by yard_dd_blt.
// The tail always runs four CSpriteSurface_BlitTransparentTo 0x00503550 on
// sprites[7..10] (0x004fbd87..0x004fbdab): Ghidra 0x00503554-0x00503558 (this
// session) shows it returns straight to the RET 0x4 when the sprite surface dword
// (sprite+0) is 0, so 0x150..0x3e4 is memset 0. The rest of self is random: the
// body only reads shutterActive 0x26, shutterDir 0x27 (int8, NEG AL at 0x004fbd18),
// counters b1c 0x1c / b1d 0x1d (MOVSX bytes vs g_nDrawPage_5b7bd4), shutterPos 0xac
// (CMP CX,0x186 at 0x004fbceb / CMP word,0xfffffff1 at 0x004fbd02) and sprite5's
// height at +0x2a4 (0x004fbd6a SAR ECX,1 signed), and writes openRect-adjacent
// +0x100/+0x108 and the sprite5 rects.
typedef void (__attribute__((thiscall)) *ChronShutter_t)(void *, void *);
RE_SELFTEST(0x004fbc50, "CChronicleScreen_AnimateShutterAndRenderOverlay", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3e4);
    st.fill(self, 0x3e4);
    memset(self + 0x150, 0, 0x3e4 - 0x150);          // sprites: 0x00503550 no-ops
    self[0x26] = (uint8_t)st.range(0, 1);            // shutterActive
    self[0x27] = (uint8_t)((int32_t)st.range(0, 120) - 60);         // shutterDir int8
    self[0x1c] = (uint8_t)st.range(0, 3);            // b1c
    self[0x1d] = (uint8_t)st.range(0, 3);            // b1d
    g_nDrawPage_5b7bd4 = (uint8_t)st.range(0, 3);
    *(int16_t *)(self + 0xac) = (int16_t)((int32_t)st.range(0, 800) - 400);   // shutterPos
    // M138i: signed height so the 0x004fbd6a SAR ECX,0x1 (floor) site is reached
    // with negatives (a C `/ 2` truncates: -3 differs, -2 vs -1).
    *(int32_t *)(self + 0x2a4) = ((int32_t)st.range(0, 400) - 200); // sprites[5].height
    uintptr_t *vtbl = (uintptr_t *)st.buf(1, 0x20);
    memset(vtbl, 0, 0x20);
    vtbl[5] = (uintptr_t)&yard_dd_blt;               // 0x004fbca7 / 0x004fbcd3
    void **dst = (void **)st.buf(2, 0x10);
    dst[0] = vtbl;
    st.call<ChronShutter_t>(self, dst);
}

// 0x004fb150: CChronicleScreen_UpdateAndRender: thiscall(self), RET. State switch
// 0x004fb155-0x004fb162 (MOVSX byte [ESI+0x22], CMP 4, JA 0x004fb3a2, table
// 0x004fb3a8). M145-25 (session 532): the row was TRUE (kStates omitted 1 and 3 and
// exitTo was pinned 9..13). Whole function asm 0x004fb150..0x004fb3ad read THIS
// session; now ARMED:
//  - state 3 (caseD_3 0x004fb18b): per-page byte legs +0x1c/+0x1e/+0x1d vs
//    g_nDrawPage_5b7bd4 -> sprite0/1/2 blits (0x00503550 at 0x004fb1a7/
//    0x004fb275/0x004fb295 on zeroed records = no-op) and three backbuffer
//    CALL [ECX+0x1c] sites (0x004fb1dc/0x004fb215/0x004fb235): six PUSHes each
//    (this, [self+0x114], [self+0x118]/[0xf8]+[0x108], [self+0x150]/[0x144]/[0x148],
//    &self+0x114/&0xf4/&0x104, 0x10/0x11) -> same stdcall shape as yard_dd_blt,
//    answered at vtbl[7]; the operands are loaded FROM self only (st.buf values,
//    never deref'd by the stub). clock 0x0052a020 (0x004fb246): SUB [self+0x14],
//    CMP 0x1f4, JL 0x004fb29d - [self+0x14] pinned 0x7FFFFFF0 makes the wrapped diff
//    negative, so the tick never reaches [self+0x14] (0x004fb25e) and no per-run
//    value lands in compared state (the second 0x0052a020 at 0x004fb259 is behind
//    that branch). Hover block 0x004fb29d-2f4: cursor vs MOVSX word screen w/h,
//    [self+0xaa] pinned 0 so y >= pos takes the SUB leg, then
//    MOV DL,[[self+0x140] + (y-pos)*w + x + 0x10] - [self+0x140] pinned to the
//    0x1000 hover-mask buffer and w/h drawn 1..39 in state-3 cases keep the index
//    < 0x1000; the +0x24/+0x25 latch + +0x1e reset are pure self writes. Then
//    ProcessButtonsAndNavigation 0x004fb3c0 (0x004fb2f9, the tail Tooltip_UpdateHover
//    0x004e90d0 leg that used to fault: a font-manager mock over records 0..18
//    answers SelectAndLoadFont 0x004ff140 via the fast path and [0x005ef324] is
//    pinned 0 - see the pins below, and the 0x004ff20f-30 OOB-id note there) and the
//    [0x00574b28] == 0 pin skips 0x004fc570 (0x004fb304); remaining faults inside
//    0x004fb3c0 pair on both sides.
//  - state 1 (0x004fb16b -> InitMissionPage 0x004fb790, skip marker in screens.cpp
//    because of the font NULL at 0x004ff140): now pinned like the passing 0x004fbed0
//    test (script table + mission/page ids 0, obstacles/voiceName 0, font fixture,
//    backbuffer vtbl[5]) so the 0x004fbed0 call inside (0x004fb8e0) and the
//    0x004fbc50 shutter call (0x004fb9ca) run; 0x004fb790's own preamble/mission
//    legs are not mapped headless and fault PAIRED (minority of the 300 cases).
//  - state 0 exitTo arms (0x004fb347-0x004fb386): exitTo 8 -> OpenEncyclopediaScreen
//    0x004f8b70 with g_pEncyclopediaScreen pinned to buffer 4 (non-NULL -> the
//    0x004f8b84 early return runs through, state -> +0x18 store chain);
//    exitTo 0/6 -> the menu renderers / world map (0x00509f80+0x00509350, 0x0050cae0)
//    fault paired after their first stores; exitTo 9..13 keeps the old default.
//    State 4 with exitTo 0 also takes the menu arm (0x004fb315-31); otherwise
//    state 4 writes state=0 and states 5..7 take the JA default; state 2 unchanged
//    (drives the whole 0x004fbaf0 body; AL decides the state=3 store at 0x004fb183).
typedef void (__attribute__((thiscall)) *ChronUpdate_t)(void *);
RE_SELFTEST(0x004fb150, "CChronicleScreen_UpdateAndRender", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3e4);
    st.fill(self, 0x3e4);
    memset(self + 0x150, 0, 0x3e4 - 0x150);
    // M145-25 weights: state 3 x2/12, state 0 x2/12, state 2 / 1 / 4 x1/12 each,
    // default 5..7 x5/12 - the states whose tail faults paired inside the unmapped
    // tooltip/menu legs stay under half of all cases (WEAK guard).
    int sel = (int)st.range(0, 11);
    int state = (sel < 2) ? 3 : (sel < 4 ? 0 : (sel == 4 ? 2 : (sel == 5 ? 1 : (sel == 6 ? 4 : (int)st.range(5, 7)))));
    self[0x22] = (uint8_t)state;
    int e = (int)st.range(0, 3);                                 // exitTo arm selector
    int exitTo = (e == 0) ? 8 : (e == 1) ? 0 : (e == 2) ? 6 : (int)st.range(9, 13);
    *(int32_t *)(self + 0x18) = exitTo;
    *(uint32_t *)(self + 0x14c) = 0;                             // surf14c for state 2
    *(int32_t *)(self + 0x10) = (int32_t)st.range(0, 12);        // openTick
    for (int i = 0; i < 8; i++)
        *(float *)(self + 0xc4 + i * 4) = (float)(((int32_t)st.range(0, 1400) - 200));
    self[0x26] = (uint8_t)st.range(0, 1);                        // shutterActive
    self[0x27] = (uint8_t)((int32_t)st.range(0, 120) - 60);      // shutterDir (0x004fbc50)
    *(int16_t *)(self + 0xaa) = 0;                               // shutterPos (hover leg)
    uintptr_t *vtbl = (uintptr_t *)st.buf(1, 0x20);
    memset(vtbl, 0, 0x20);
    vtbl[5] = (uintptr_t)&yard_dd_blt;                           // Blt sites (+0x14)
    vtbl[7] = (uintptr_t)&yard_dd_blt;                           // +0x1c sites (6 pushes)
    void **bb = (void **)st.buf(2, 0x10);
    bb[0] = vtbl;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)bb;
    make_chron_font_mgr(st, 5, (int)st.range(6, 40), (int)st.range(1, 12));
    // NOTE (session 532): MeasureTooltipDimensions 0x00504710 pushes font id 3 (when
    // g_nScreenWidth == 0x140) or 0x12 = 18 (0x00504734/0x0050474a), and
    // SelectAndLoadFont indexes mgr + (id&0xff)*0x220 at 0x004ff21b-30 - past the 11
    // records this fixture pins -> the state-3 / menu-render cases fault PAIRED at
    // 0x004ff230 (the legs before it still run and their state is compared). A wider
    // (19-record, all-fast-path) pin was tried and turned the test BAD (all 300 cases
    // paired-faulted, last PC = dinput.dll+0x576f - see FABLE_QUEUE Q119); until that
    // is understood the 11-record fixture stands and the tooltip/menu text legs stay
    // a cap.
    *(void **)(uintptr_t)0x005ef324 = 0;                         // Tooltip_* no-op pins
    *(uint32_t *)(uintptr_t)0x00574b28 = 0;                      // 0x004fb304 skips 0x004fc570
    // Gate FAIL 2026-11-30: a fault-paired case (random: case 12 in the full-suite
    // run, case 101 targeted) differed ONLY at 0x0056f974 - the SmartHeap pool
    // bookkeeping cell (the same residue class as st_savegame.cpp:1234,
    // st_projectile.cpp:3050, st_mpsetup.cpp:1241; the 1998-side CRT allocs made
    // before the fault shift that counter per run/side, not game state).
    st.ignore(0x0056f974, 8);
    if (state == 3) {
        *(uint32_t *)(self + 0x14) = 0x7ffffff0u;                // clock diff never taken
        uint8_t *hm = (uint8_t *)st.buf(3, 0x1000);              // [self+0x140] hover mask
        st.fill(hm, 0x1000);
        *(uint32_t *)(self + 0x140) = (uint32_t)(uintptr_t)hm;
        g_nScreenWidth_5b75e0 = (int16_t)st.range(1, 39);
        g_nScreenHeight_5b7834 = (int16_t)st.range(1, 39);
        g_CursorX_5b7874 = (int32_t)st.range(0, 50);
        g_CursorY_5b7878 = (int32_t)st.range(0, 50);
        g_nDrawPage_5b7bd4 = (uint8_t)st.range(0, 3);
        self[0x1c] = (uint8_t)st.range(0, 4);
        self[0x1d] = (uint8_t)st.range(0, 4);
        self[0x1e] = (uint8_t)st.range(0, 4);
        *(int32_t *)(self + 0x08) = (int32_t)st.range(0, 4);     // 0x004fb264/284 legs
        *(int32_t *)(self + 0x0c) = (int32_t)st.range(0, 4);
    } else {
        g_nScreenWidth_5b75e0 = (int16_t)st.range(320, 1024);
        g_nScreenHeight_5b7834 = (int16_t)st.range(240, 768);
    }
    if (state == 0) {
        if (exitTo == 8)
            g_pEncyclopediaScreen = (uint8_t *)st.buf(4, 0x140c);  // 0x004f8b84 early ret
    }
    if (state == 1) {                                           // fbed0-style pins
        uint8_t *script = (uint8_t *)st.buf(6, 0x400);
        memset(script, 0, 0x400);
        *(int32_t *)(script + 0x004) = 0x100;
        *(int32_t *)(script + 0x104) = 0x110;
        script[0x110] = 0;                                      // empty page: type 0
        *(uint32_t *)(self + 0x000) = 0;                        // missionId
        *(uint32_t *)(self + 0x008) = 0;                        // pageIdx
        *(uint32_t *)(self + 0x124) = 0;                        // obstacles
        memset(self + 0x02a, 0, 1);                             // voiceName[0]
        *(void **)(self + 0x138) = script;
    }
    st.call<ChronUpdate_t>(self);
}

// ---------------------------------------------------------------------------
// M136k chunk 5 (session 434): the Chronicle text-flow trio 0x004fc2b0 /
// 0x004fc3c0 / 0x004fbed0. Fake CFontManager first - the real one is built by
// game start-up and [0x005b7e50] is 0 at image start (Ghidra read_memory, this
// session):
//   CFontManager_SelectAndLoadFont 0x004ff140(mgr, 5): the font record is
//   mgr + id*0x220, id = 5 or (after the remap switch in its Ghidra C) 10; the
//   fast path at 0x004ffb06-0x004ffb13 runs when rec[0xC] != 0 and writes only
//   rec[0xC] = 1, mgr[0] = id and mgr+0x08 = rec+0x0C (the "font object").
//   Pin both candidate records so the fixture is independent of the entry gate
//   on g_GameMode_5ba2dc / g_ViewportWidth_5749a8. Font object fields the trio reads:
//   +0x12 line height (0x004fc443 MOVSX word) and +0x21c space width
//   (0x004fc321 MOVSX byte). CFontManager_GetStringWidth 0x00500550 with glyph
//   count +0x18 = 0 fails its range test (0x00500585 reads the first-glyph bound
//   fontObj+0x21a, then CMP against fontObj+0x18), so the glyph table at
//   fontObj+0x04 is never dereferenced: ' ' adds (signed char) +0x21c, every
//   other char adds 0 (word text has no spaces).
//   (With rec[0xC] = 1 the slow path - CDaveFont entry lookup, chunk loads and
//   a DirectDraw font surface via [0x005fe224] - is never entered.)
static void make_chron_font_mgr(re_st_ctx &st, int bufIdx, int lh, int spaceW)
{
    uint8_t *mgr = (uint8_t *)st.buf(bufIdx, 0x17ac);   // record 10 ends at +0x17ab
    memset(mgr, 0, 0x17ac);
    static const int kRecIds[2] = { 5, 10 };            // 10 = the SelectAndLoadFont 5 -> 10 remap
    for (int i = 0; i < 2; i++) {
        uint8_t *rec = mgr + kRecIds[i] * 0x220;
        rec[0xc] = 1;                                   // fast-path gate before 0x004ffb06
        uint8_t *fobj = rec + 0xc;
        *(int16_t *)(fobj + 0x12)  = (int16_t)lh;
        *(int8_t  *)(fobj + 0x21c) = (int8_t)spaceW;
    }
    // The FONT-OBJECT SLOT the text-flow code reads, session 476 (this is what made
    // the 0x004fc2b0 / 0x004fc3c0 tests fault identically on both sides):
    //   004fc305 MOV ECX,dword ptr [0x005b7e50]; 004fc31c MOV EDX,dword ptr [ECX + 0x8];
    //   004fc321 MOVSX EBP,byte ptr [EDX + 0x21c]   (entry read: runs even for nSp == 0)
    //   0050057d MOV ESI,dword ptr [EBP + 0x8];  00500585 MOV BL,byte ptr [ESI + 0x21a]
    // CFontManager_SelectAndLoadFont 0x004ff140 is the code that normally writes
    // [mgr + 0x08] = rec + 0x0c; 0x004fc2b0 and 0x004fc3c0 do NOT call it, so the
    // fixture has to pin it (record 5: both candidate records hold the same lh and
    // space width, so the id cannot change any observed value).
    *(uint32_t *)(mgr + 0x08) = (uint32_t)(uintptr_t)(mgr + kRecIds[0] * 0x220 + 0x0c);
    g_pFontManager_5b7e50 = mgr;
}

// 0x004fc2b0: CChronicleScreen_RenderPageWrappedTextBlock: thiscall(self,
// pageSurface, rec, pConsumed), RET 0xc (0x004fc3b6). Record {2,x,y,w,h}: the header
// stores 1/5/9/0xd/0x11 (0x004fc2c4..0x004fc2fb) leave *pConsumed = 0x11, the space
// loop 0x004fc32d-0x004fc338 runs nSp times (curX += (signed char)fontObj[0x21c], INC
// *pConsumed), then the word loop 0x004fc34c-0x004fc3a8: each word CALLs
// 0x004fc365 (RenderWordAroundImageBoxes 0x004fc3c0) with bounds = {x, y, x+w, y+h}
// (the four contiguous locals E-0x10..E-0x04), skips the word and the following
// spaces (INC per char), and the tail INC 0x004fc3aa consumes the NUL.
// M145-26 (review row t3_s0572): the old body wrote only spaces then NUL, so
// 0x004fc344 saw the NUL at once, CALL 0x004fc365 was skipped ENTIRELY and the
// word loop was never entered. Now 0..3 words of 1..19 A-Z (the 20th char arms the
// 0x004fc3c0 sprintf+Explore_FatalErrorExit arm, kept out) after the leading spaces.
// Bounds are set so the 0x004fc3c0 call returns WITHOUT reaching its
// CFontManager_DrawTextLine 0x004ffc10 draw leg in most cases: glyph count +0x18 = 0
// (fixture) makes textW = 0, so rightEdge == penX: leg 0 = no wrap with
// bounds[3] < penY+lh (pageFull pass 1, obstacle walk JZ at 0x004fc491 with
// self+0x124 pinned 0 - it was randomised by st.fill), leg 1 = pass-1 wrap
// (nSp*spaceW > w) with pageFull pass 2 (h < 2*lh+5), leg 2 (1 of 8) = both tests
// false -> the draw faults IDENTICALLY on both sides at 0x004ffc44 (pageSurface 0).
// st.ret(*pConsumed) is the oracle for the whole walk.
typedef void (__attribute__((thiscall)) *ChronTextBlock_t)(void *, void *, uint8_t *, int32_t *);
RE_SELFTEST(0x004fc2b0, "CChronicleScreen_RenderPageWrappedTextBlock", 240)
{
    int lh = (int)st.range(6, 40), spaceW = (int)st.range(1, 12);
    make_chron_font_mgr(st, 0, lh, spaceW);
    uint8_t *self = (uint8_t *)st.buf(1, 0x3e4);
    st.fill(self, 0x3e4);
    *(uint32_t *)(self + 0x124) = 0;                 // obstacle list: walk JZ 0x004fc491
    uint8_t *rec = (uint8_t *)st.buf(2, 96);
    st.fill(rec, 96);
    rec[0] = 2;
    *(int32_t *)(rec + 0x01) = ((int32_t)st.range(0, 800) - 100);   // x 0x004fc2ca
    *(int32_t *)(rec + 0x05) = ((int32_t)st.range(0, 600) - 100);   // y 0x004fc2d7
    int nSp = (int)st.range(0, 16);
    int leg = (int)st.range(0, 7);                   // 7/8 clean, 1/8 draw-fault leg
    int w, h;
    if (leg < 6) {                                    // pageFull before any draw
        w = (int)st.range(0, 400);
        h = (int)st.range(0, lh - 1);
    } else if (leg == 6) {                            // wrap pass 1, pageFull pass 2
        w = (int)st.range(0, nSp * spaceW);
        h = (int)st.range(0, 2 * lh + 4);
    } else {                                          // draw leg: faults identically
        w = (int)st.range(1, 400);
        h = (int)st.range(lh, 300);
    }
    *(int32_t *)(rec + 0x09) = w;                    // w 0x004fc2e6
    *(int32_t *)(rec + 0x0d) = h;                    // h 0x004fc2f3
    static const char kAlnum[] = "ABCDEFGHIJKLMNOPQR"; // 18 letters, index by st.range(0,17)
    int p = 0x11;
    for (int i = 0; i < nSp; i++) rec[p++] = ' ';
    int nWords = (int)st.range(0, 3);
    for (int wi = 0; wi < nWords; wi++) {
        int wl = (int)st.range(1, 19);
        for (int c = 0; c < wl; c++) rec[p++] = kAlnum[(int)st.range(0, 17)];
        rec[p++] = ' ';                              // word separator (skipped at 0x004fc388)
    }
    rec[p] = 0;
    int32_t *pCons = (int32_t *)st.buf(3, 4);
    *pCons = (int32_t)st.rand();
    st.call<ChronTextBlock_t>(self, (void *)0, rec, pCons);
    st.ret(*pCons);
}

// 0x004fc3c0: CChronicleScreen_RenderWordAroundImageBoxes: thiscall(self, word,
// pCurX, pCurY, bounds, pageSurface), RET 0x14 (0x004fc563). Word 1..19 chars: the
// 20th arms the fatal arm 0x004fc3e1-0x004fc407 (CRT_sprintf 0x00528320 +
// Explore_FatalErrorExit 0x004ad770) and is kept out. Glyph count 0 (fixture) makes
// textW (CALL 0x00500550 at 0x004fc422) exactly 0, so rightEdge == penX on every
// pass. Three case shapes aimed at the pageFull break 0x004fc45a-0x004fc460. The
// DrawTextLine site 0x004fc54b (CFontManager_DrawTextLine 0x004ffc10) is reached by
// 1 of 200 random cases and faults IDENTICALLY on both sides there - session 476 saw
//   004ffc37 MOV EAX,dword ptr [ESP + 0xac]; 004ffc44 MOV ECX,dword ptr [EAX]
// (the surface argument the fixture pins 0), so the harness reports it as an alike
// fault, not a difference. Shapes:
//   0: bounds[2] < penX forces the wrap arm 0x004fc471-0x004fc481 on pass 1;
//      bounds[3] = penY+lh+r (r 0..4, lh 6..40) fires pageFull 0x004fc485-0x004fc48c
//      only on pass 2 (bottomEdge = penY+2lh+5 > bounds[3] because lh+5 > r);
//      obstacles (self+0x124) pinned 0 -> walk JZ 0x004fc491.
//   1: pen strictly inside the obstacle node -> corner reject 0x004fc4a5-0x004fc4b8,
//      nextX = node->right 0x004fc4fd-0x004fc500; pass 2 wraps (R > penX =
//      bounds[2]), pass 3 hits pageFull.
//   2: bounds[3] < penY+lh -> pageFull on pass 1 with ok=0: the walk is entered and
//      breaks at the guard 0x004fc49f (CMP AL,1 / JNZ 0x004fc50d).
// Node layout from 0x004fc4a3-0x004fc506: +0x00 left, +0x04 right, +0x08 top,
// +0x0c bottom, +0x14 next (pinned 0). pageSurface (arg5) is only pushed for the
// never-taken draw (0x004fc535): pinned 0.
// M143r-7 (review 1126 blind row, "signed ranges"): the old fixture measured
// textW == 0 in EVERY case (the word has no space and the font record keeps
// glyph count +0x18 = 0, so 0x00500550 adds nothing), i.e. rightEdge == penX and
// bottomEdge/topEdge collapsed onto one point: the wrap test 0x004fc469
// (rightEdge > bounds[2]), the pageFull test 0x004fc485 (bottomEdge > bounds[3])
// and the four-corner obstacle reject 0x004fc4a5-0x004fc4b8 could all have mixed
// up pen/right or top/bottom and passed. 1 of 4 cases now installs a 96-entry
// glyph table (fontObj +0x04/+0x18/+0x21a, advance at metric +0x0c, the field
// the x-advance of 0x004ffef1 also reads) so textW = sum of the word's advances
// != 0 and rightEdge = penX + textW; the wrap-then-pageFull sequence stays
// intact, so the 0x004ffc10 draw leg (pageSurface pinned 0) is still not taken.
// New arms: exact TIES at each comparison (rightEdge == bounds[2], bottomEdge ==
// bounds[3], right/bottom edge == a node edge) and X coordinates far from 0 in
// the signed sense (+-0x40000000, 0x7ffffff0), where a signed/unsigned mix in
// the > / < tests changes the outcome; Y stays near penY so the wrap loop cannot
// run the (bounds[3]-penY)/(lh+5) iterations dry.
typedef void (__attribute__((thiscall)) *ChronWord_t)(void *, const char *, int32_t *,
                                                      int32_t *, int32_t *, void *);
RE_SELFTEST(0x004fc3c0, "CChronicleScreen_RenderWordAroundImageBoxes", 240)
{
    int lh = (int)st.range(6, 40);
    int spaceW = (int)st.range(1, 12);
    make_chron_font_mgr(st, 0, lh, spaceW);
    // Take the fixture from the pinned global: st.buf(0, ...) a SECOND time
    // would ZERO it (re_st_ctx::buf zeroes the slot on every request) and every
    // case then faults in GetStringWidth at 0x00500585.
    uint8_t *mgr = (uint8_t *)(uintptr_t)*(volatile uint32_t *)0x005b7e50;
    uint8_t *fobj = mgr + 5 * 0x220 + 0x0c;            // the pinned font object
    uint8_t *self = (uint8_t *)st.buf(1, 0x3e4);
    st.fill(self, 0x3e4);
    int shape = (int)st.range(0, 2);
    int wide  = (int)st.range(0, 3);                   // 1 of 4: textW != 0
    int tie   = (int)st.range(0, 4);                   // exact comparison tie
    int signX = (int)st.range(0, 3);                   // signed-extreme X legs
    int32_t L = ((int32_t)st.range(0, 400) - 200);
    int32_t R = L + (int32_t)st.range(2, 200);
    int32_t T = ((int32_t)st.range(0, 400) - 200);
    int32_t B = T + (int32_t)st.range(2, 200);
    uint8_t *node = (uint8_t *)st.buf(2, 0x18);
    st.fill(node, 0x18);
    *(int32_t *)(node + 0x00) = L;
    *(int32_t *)(node + 0x04) = R;
    *(int32_t *)(node + 0x08) = T;
    *(int32_t *)(node + 0x0c) = B;
    *(int32_t *)(node + 0x14) = 0;
    int32_t penX, penY;
    if (shape == 1) {
        penX = L + (int32_t)st.range(1, R - L - 2);              // strictly inside
        penY = T + (int32_t)st.range(1, B - T - 2);
        *(uint32_t *)(self + 0x124) = (uint32_t)(uintptr_t)node;
    } else if (shape == 2) {
        penX = ((int32_t)st.range(0, 800) - 300);
        penY = ((int32_t)st.range(0, 600) - 300);
        *(uint32_t *)(self + 0x124) = (uint32_t)(uintptr_t)node; // guard break 0x004fc49f
    } else {
        penX = ((int32_t)st.range(0, 800) - 300);
        penY = ((int32_t)st.range(0, 600) - 300);
        *(uint32_t *)(self + 0x124) = 0;                        // walk skipped 0x004fc491
    }
    // Signed-extreme X leg: move the node and the pen together to a far-from-zero
    // X so every `>` / `<` there is done on values whose sign bit matters.
    if (signX) {
        static const int32_t kX[3] = { 0x40000000, -0x40000000, 0x7ffffff0 };
        int32_t base = kX[signX - 1] + ((int32_t)st.range(0, 600) - 300);
        penX = base;
        *(int32_t *)(node + 0x00) = base - 100;
        *(int32_t *)(node + 0x04) = base + 100;
    }
    uint8_t *word = (uint8_t *)st.buf(4, 32);
    st.fill(word, 32);
    int nW = (int)st.range(1, 19);
    for (int i = 0; i < nW; i++) word[i] = (uint8_t)(33 + (int)st.range(0, 90)); // no 0x20, no 0
    word[nW] = 0;
    // textW: 0 in the old shape, or the sum of the WORD's glyph advances (wide
    // arm). 0x00500550 adds metric+0x0c PLUS (char)fontObj+0x21b per in-range
    // char (Ghidra this session); the chron fixture keeps +0x21b at 0, so the
    // oracle below is exact: chars 33..123 map to index char-32 of a 96-entry
    // table (first char 32), and the function measures the same 1..19 chars.
    static int32_t adv[96];
    int32_t textW = 0;
    if (wide) {
        uint8_t *metrics = (uint8_t *)st.buf(6, 96 * 0x1c);
        st.fill(metrics, 96 * 0x1c);
        for (int i = 0; i < 96; ++i) {
            adv[i] = (int32_t)st.range(0, 9);
            *(int32_t *)(metrics + i * 0x1c + 0x0c) = adv[i];
        }
        *(uint32_t *)(fobj + 0x04) = (uint32_t)(uintptr_t)metrics;
        *(int16_t *)(fobj + 0x18) = 96;                   // glyph count
        fobj[0x21a] = 32;                                 // first char
        for (int i = 0; i < nW; ++i)
            textW += adv[(int)word[i] - 32];
    }
    int32_t *bnd = (int32_t *)st.buf(3, 0x10);
    bnd[0] = ((int32_t)st.range(0, 800) - 400);                      // bounds left (nextX on wrap)
    bnd[1] = ((int32_t)st.range(0, 800) - 400);                      // bounds top (never read)
    bnd[2] = (shape == 0) ? penX - (int32_t)st.range(1, 100) : penX;
    bnd[3] = (shape == 2) ? penY + lh - 1 - (int32_t)st.range(0, 50)
                          : penY + lh + (int32_t)st.range(0, 4);
    if (tie == 1)
        bnd[2] = penX + textW;                                 // rightEdge == bounds[2]
    else if (tie == 2)
        bnd[3] = penY + lh;                                    // bottomEdge == bounds[3]
    else if (tie == 3 || tie == 4) {
        // right edge (tie 3) or bottom edge (tie 4) exactly ON a node edge, with
        // the other corners still inside so only that one test flips.
        *(int32_t *)(node + 0x00) = penX - 10;
        *(int32_t *)(node + 0x08) = penY - 10;
        if (tie == 3) {
            *(int32_t *)(node + 0x04) = penX + textW;
            *(int32_t *)(node + 0x0c) = penY + lh + 10;
        } else {
            *(int32_t *)(node + 0x04) = penX + textW + 10;
            *(int32_t *)(node + 0x0c) = penY + lh;
        }
        if (shape == 0)
            *(uint32_t *)(self + 0x124) = (uint32_t)(uintptr_t)node;
    }
    int32_t *pCurX = (int32_t *)st.buf(5, 8);
    int32_t *pCurY = pCurX + 1;
    *pCurX = penX;
    *pCurY = penY;
    st.call<ChronWord_t>(self, (const char *)word, pCurX, pCurY, bnd, (void *)0);
    // The two outputs of the function (0x004fc558 / 0x004fc55d store *pCurX and
    // *pCurY): state which corner the walk left the pen at.
    st.ret(*pCurX);
    st.ret(*pCurY);
    st.ret(bnd[0]);
    st.ret(*(int32_t *)(self + 0x124));      // the walk head (0 or the node)
}

// WAV file helpers for the voiceName arm (same recipe as the 0x00521e90
// SoundWavLength test in st_msound.cpp:1612-1649: mmioOpenA of a non-existent file
// ends in Explore_FatalErrorExit 0x004ad770 = CRT exit, which KILLS the runner, so
// the file must really exist with an exact RIFF size).
static void sch532_put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void sch532_tempPath(char *out, const char *leaf)
{
    char dir[MAX_PATH];
    if (!GetTempPathA(MAX_PATH, dir))
        dir[0] = '.', dir[1] = 0;
    wsprintfA(out, "%s%s_%u%s", dir, "st_scr532", (unsigned)GetCurrentProcessId(), leaf);
}
static void sch532_writeFile(const char *path, const void *bytes, unsigned n)
{
    HANDLE hf = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf != (HANDLE)(intptr_t)-1) {
        DWORD wr = 0;
        WriteFile(hf, bytes, n, &wr, 0);
        CloseHandle(hf);
    }
}

// 0x004fbed0: CChronicleScreen_RenderPageContent: thiscall(self, pageSurface),
// RET 4 (0x004fc095). Entry SelectAndLoadFont 0x004fbee1 runs on the pinned font
// manager (fast path, see make_chron_font_mgr); the fill Blt 0x004fbf1d is
// pageSurface's vtbl[5] CALL [ECX+0x14] (yard_dd_blt; the two g_pScreenRect_5b9e60
// operands and the stack DDBLTFX are passed by address, never read by the mock).
// M145-25 (session 532): the row was TRUE (missionId/pageIdx 0, obstacles 0,
// voiceName[0] 0). Now ARMED (tail asm 0x004fc01a-0x004fc095 re-read THIS session):
//  - script walk 0x004fbf20-36: script = [self+0x138]; the two index loads use
//    [script + 4 + 4*missionId] then [script + off + 4 + 4*pageIdx]: missionId is
//    drawn 0..1 (both table slots -> page-table base 0x100) and pageIdx 0..2 with
//    the three slots at 0x104/0x108/0x10c pointing to record areas 0x110/0x210/0x310
//    of the 0x400 script buffer (records written at the SELECTED base only, the
//    other slots stay 0 but are never read for the drawn ids);
//  - obstacles: crt_malloc chain of 0..2 nodes ({L,R,T,B ints, next at +0x14}) fed
//    both to the 0x004fc3c0 corner walk during type-2 record rendering AND to the
//    free walk at 0x004fc029-4f (MOV ESI,[node+0x14]; CALL 0x00523220;
//    [EBX+0x124] = ESI; loop while non-0 THIS session): the function frees its own
//    blocks (body does NOT free them again) and leaves 0 at +0x124, compared equal.
//    Heap block contents are not compared; the walk decisions are byte-identical;
//  - voiceName (+0x2a): on 2 of 3 cases the body writes a real temp WAV path into
//    the field (the region +0x2a..+0x120 is zeroed first - nothing else in it is
//    read here), then the tail at 0x004fc057-88 runs: MOV ECX,[0x005b78c8] (sound
//    manager - SoundWavLength 0x00521e90 never derefs its ECX, st_msound:1598),
//    CALL 0x00521e90, then the magic IMUL 0x2f8df18f/SAR 0xe divide = ms/2205 and
//    FILD; FDIVR dword [0x0053da14]; FSTP dword [self+0xb8] THIS session. dataLen
//    is drawn < 2205 (scaled 0 -> FDIVR by 0.0f -> inf stored) or 2205..30000
//    (finite), both deterministic x87 on both sides; our rebuild screens.cpp:3155-
//    3161 mirrors the same magic-divide/FDIVR.
// NOT fed (unchanged caps): type 1 (0x004fc015 -> the skipped 0x004fc0a0 DAVE
// archive), type 3 (0x004fbfb7 File_ResolveAssetPath + the >13-char fatal
// 0x004fbfdb) and the unknown-type fatal arm 0x004fbf5b - both fatals reach
// Explore_FatalErrorExit 0x004ad770 (MessageBox/CRT-exit class, Q116: hangs the
// child headless). Fed records stay type 2 (the c2b0 walk), 0..8 spaces plus a
// 0..12-char word, h < lh pinning the c3c0 pageFull break so its DrawTextLine site
// stays cold. st.ignore covers the SmartHeap control block (Q52).
typedef void (__attribute__((thiscall)) *ChronRender_t)(void *, void *);
RE_SELFTEST(0x004fbed0, "CChronicleScreen_RenderPageContent", 240)
{
    int lh = (int)st.range(20, 40);
    make_chron_font_mgr(st, 0, lh, (int)st.range(1, 12));
    uint8_t *self = (uint8_t *)st.buf(1, 0x3e4);
    st.fill(self, 0x3e4);
    int mid = (int)st.range(0, 1);       // missionId  (0x004fbf26: [script+4+4*mid])
    int pid = (int)st.range(0, 2);       // pageIdx    (0x004fbf33: [+off+4+4*pid])
    *(int32_t *)(self + 0x000) = mid;
    *(int32_t *)(self + 0x008) = pid;
    uint8_t *ob1 = 0, *ob2 = 0;
    if (st.range(0, 2)) {                // obstacles head (0x004fc029)
        ob1 = (uint8_t *)crt_malloc(0x18);
        if (ob1) {
            st.fill(ob1, 0x18);          // corners random on both sides, node heap
            *(uint32_t *)(ob1 + 0x14) = 0;
        }
        if (st.range(0, 1)) {            // two-node chain (next at +0x14)
            ob2 = (uint8_t *)crt_malloc(0x18);
            if (ob2) {
                st.fill(ob2, 0x18);
                *(uint32_t *)(ob2 + 0x14) = 0;
                if (ob1) *(uint32_t *)(ob1 + 0x14) = (uint32_t)(uintptr_t)ob2;
            }
        }
        *(uint32_t *)(self + 0x124) = (uint32_t)(uintptr_t)(ob1 ? ob1 : ob2);
    } else {
        *(uint32_t *)(self + 0x124) = 0;
    }
    st.ignore(0x0056f920, 0x400);        // SmartHeap control block (Q52)
    memset(self + 0x02a, 0, 0xf6);       // voiceName field region (+0x2a..+0x120)
    if (st.range(0, 2)) {                // voiceName != 0 -> SoundWavLength tail
        uint32_t dataLen = st.range(0, 1)
            ? (uint32_t)st.range(2205, 30000)      // ms/2205 = 1..13 (finite)
            : (uint32_t)st.range(0, 2204);         // scaled 0 -> 180/0.0f = inf
        uint32_t total = 4 + (8 + 16) + 8 + dataLen;
        static uint8_t wav[8 + 8 + 16 + 8 + 30000];
        memcpy(wav, "RIFF", 4); sch532_put32(wav + 4, total);
        memcpy(wav + 8, "WAVE", 4);
        memcpy(wav + 12, "fmt ", 4); sch532_put32(wav + 16, 16);
        wav[20] = 1; wav[21] = 0;                 // wFormatTag = PCM
        wav[22] = 2; wav[23] = 0;                 // channels
        sch532_put32(wav + 24, 11025);            // samples/sec
        sch532_put32(wav + 28, 44100);            // avg bytes/sec
        wav[32] = 4; wav[33] = 0;                 // block align
        wav[34] = 16; wav[35] = 0;                // bits/sample
        memcpy(wav + 36, "data", 4); sch532_put32(wav + 40, dataLen);
        memset(wav + 44, 0x5a, dataLen);
        char *path = (char *)(self + 0x2a);       // voiceName holds the full path
        sch532_tempPath(path, ".wav");
        sch532_writeFile(path, wav, 44 + dataLen);
    }
    uint8_t *script = (uint8_t *)st.buf(2, 0x400);
    memset(script, 0, 0x400);
    *(int32_t *)(script + 0x004) = 0x100;         // missionId 0 page-table base
    *(int32_t *)(script + 0x008) = 0x100;         // missionId 1 -> same table
    *(int32_t *)(script + 0x104) = 0x110;         // pageIdx 0/1/2 record areas
    *(int32_t *)(script + 0x108) = 0x210;
    *(int32_t *)(script + 0x10c) = 0x310;
    static const int kRecBase[3] = { 0x110, 0x210, 0x310 };
    uint8_t *p = script + kRecBase[pid];
    int nRec = (int)st.range(0, 2);
    for (int i = 0; i < nRec; i++) {
        p[0] = 2;
        *(int32_t *)(p + 0x01) = (int32_t)st.range(0, 400);       // x
        *(int32_t *)(p + 0x05) = (int32_t)st.range(0, 300);       // y
        *(int32_t *)(p + 0x09) = (int32_t)st.range(1, 400);       // w
        *(int32_t *)(p + 0x0d) = (int32_t)st.range(0, lh - 1);    // h < lh: pageFull pins the c3c0 break
        p += 0x11;
        int nSp = (int)st.range(0, 8), nW = (int)st.range(0, 12);
        for (int j = 0; j < nSp; j++) *p++ = ' ';
        for (int j = 0; j < nW; j++) *p++ = (uint8_t)(33 + (int)st.range(0, 90));
        *p++ = 0;                              // text NUL: the c2b0 consumed walk ends here
    }
    *p = 0;                                    // terminating record type (0x004fbf3b/0x004fc021)
    *(void **)(self + 0x138) = script;         // scriptBuf (0x004fbf20 MOV EAX,[EBX+0x138])
    uintptr_t *vtbl = (uintptr_t *)st.buf(3, 0x20);
    memset(vtbl, 0, 0x20);
    vtbl[5] = (uintptr_t)&yard_dd_blt;         // 0x004fbf1d CALL [ECX+0x14]
    void **surf = (void **)st.buf(4, 0x10);
    surf[0] = vtbl;
    st.call<ChronRender_t>(self, surf);
    st.ret(*(float *)(self + 0xb8));           // the FDIVR result (inf or finite)
}
