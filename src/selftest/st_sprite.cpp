// Differential self-tests for the sprite / animated-sprite code
// (src/game/sprite.cpp). See src/core/selftest.h. T10 chunk 3 (session 125).
#include "../core/selftest.h"
#include <string.h>     // memcpy for the fog-of-war serialize mock (session 451)

typedef void (__attribute__((thiscall)) *AnimSpriteInit_t)(void *);
// 0x005035f0: thiscall(self), RET 0 (c3 0x0050360f). MOV EAX,ECX / XOR ECX,ECX
// (0x005035f0-0x005035f2) then zeroes dwords +0x00/+0x04/+0x08/+0x0c
// (0x005035f4-0x005035fc), dword +0x58, WORD +0x5c, bytes +0x51/+0x52 and
// dword +0x54 (0x005035ff-0x0050360c; the Ghidra C "0x54/0x5c" dwords come
// from that dword+word split). EAX = self on return but RET is plain and every
// call site uses it as void; only the buffer compare is needed. Largest
// touched offset +0x5b; CAnimatedSprite is 0x60 bytes (sprite.h).
RE_SELFTEST(0x005035f0, "CAnimatedSprite_Init", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x60);
    st.fill(self, 0x60);
    st.call<AnimSpriteInit_t>(self);
}

typedef void (__attribute__((thiscall)) *SprSurfOffset_t)(void *, int16_t, int16_t);
// 0x005035a0: thiscall(self,[ESP+4]=dx,[ESP+8]=dy), RET 8 (c20800 0x005035e2).
// Stack args read as SIGNED WORDs (MOVSX EAX,[ESP+8] 0x005035a0 and
// MOVSX EDX,[ESP+4] 0x005035a5 - EAX=dy, EDX=dx). Order per asm: +0x08 += dy
// (0x005035b3-0x005035b5), +0x04 += dx (0x005035bd-0x005035bf),
// +0x0c = [self+0x24] + new+0x04 (0x005035ba-0x005035c7), +0x10 =
// [self+0x28] + new+0x08 (0x005035c4-0x005035d4), +0x2c += dx
// (0x005035cc-0x005035d7), +0x30 += dy (0x005035d1-0x005035de). CSpriteSurface
// is 0x3c bytes (st_image_util.cpp); rebuilt decl takes int16_t dx, dy
// (sprite.cpp:445).
RE_SELFTEST(0x005035a0, "CSpriteSurface_OffsetPosition", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3c);
    st.fill(self, 0x3c);
    int16_t dx = (int16_t)st.rand();
    int16_t dy = (int16_t)st.rand();
    st.call<SprSurfOffset_t>(self, dx, dy);
}

typedef uint8_t (__attribute__((thiscall)) *AnimAdvance_t)(void *, int32_t);
// 0x00503d90: thiscall(self,[ESP+4]=delta), RET 4 (c20400 0x00503e1b).
// n = (int16)[self+0x5c] (MOVSX 0x00503d98), total = n*0x100 (SHL 0x00503d9e).
// Modulo only when delta > total OR -delta > total (JG 0x00503da3; then
// MOV EDX,EAX/NEG EDX/CMP EDX,EBX/JLE skip 0x00503da5-0x00503dab — strict
// '>', RE_NOTES 6467), CDQ/IDIV EBX at 0x00503dae.
// a = delta' + [self+0x58] (0x00503db2-0x00503db5). If (a ^ old)>>8 high byte
// clear (XOR + TEST 0xffffff00 0x00503dba-0x00503dbc) -> [self+0x54]++
// (0x00503dc4) else [self+0x54] = 0 (0x00503dc9). [self+0x58] = a (0x00503ddd).
// idx = SAR a,8 (0x00503dd5) vs EBP = n-1 (0x00503dd2): idx > n-1 -> a -=
// total (0x00503ddf); idx <= n-1 && a >= 0 -> JGE 0x00503dfa (keep a);
// idx <= n-1 && a < 0 -> a += n<<8 (0x00503de7-0x00503dea). On an adjusted a:
// [self+0x58] = a and [self+0x04] = frames[SAR a,8] (0x00503dec-0x00503df7).
// 0x00503dfa always runs: a = [self+0x58]; [self+0x04] = frames[a>>8] again
// (0x00503e06-0x00503e09); AL = 1 if SAR(delta+a,8) > n-1 (JLE taken ->
// TEST EAX / SETL 0x00503e1e-0x00503e24, else MOV AL,1 0x00503e15). Only AL
// is defined on return (upper EAX leftovers), so compare a uint8_t.
// Test inputs: n in 1..12 (total > 0, no IDIV-by-zero), accum in 0..total-1,
// delta in -4096..4096: the folded index always lands in [0, n) so the
// frames[] reads stay inside the 16-dword buffer.
RE_SELFTEST(0x00503d90, "CAnimatedSprite_AdvanceFrameFixedPoint", 500)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x60);
    st.fill(self, 0x60);
    uint32_t *frames = (uint32_t *)st.buf(1, 16 * 4);
    st.fill(frames, 16 * 4);
    int n = (int)st.range(1, 12);
    int total = n * 0x100;
    *(int16_t *)(self + 0x5c) = (int16_t)n;
    *(uint32_t *)(self + 0x00) = (uint32_t)(uintptr_t)frames;
    *(int32_t *)(self + 0x58) = (int32_t)st.range(0, (uint32_t)total - 1);
    int32_t delta = (int32_t)st.range(0, 8192) - 4096;
    st.ret(st.call<AnimAdvance_t>(self, delta));
}

typedef void (__attribute__((thiscall)) *AnimSetFrame_t)(void *, int32_t);
// 0x00503e30: thiscall(self,[ESP+4]=idx), RET 4 (c20400 0x00503e5f).
// AX = WORD [self+0x5c] (0x00503e30 `66 8b 41 5c`), TEST AX,AX / JZ return
// with NO writes (0x00503e34-0x00503e37) - a WORD test, so fc 0x8000-style
// negatives pass the guard. ESI = MOVSX AX = signed n (0x00503e3a);
// if idx > n-1 (LEA/CMP/JLE 0x00503e41-0x00503e46) CDQ/IDIV ESI (0x00503e48-
// 0x00503e49) -> remainder (sign of dividend); never IDIV when n == 0 (JZ
// above). [self+0x58] = idx'<<8 (0x00503e50-0x00503e53), then [self+0x04] =
// frames[SAR(idx'<<8,8)] = frames[idx'] (0x00503e56-0x00503e5c) - negative
// idx' reads frames[] BELOW the pointer, so the test points frames at the
// middle of a padded buffer. n kept in -12..12, idx in -32..32 -> |idx'| < 32;
// INT_MIN is never drawn so IDIV never overflows.
RE_SELFTEST(0x00503e30, "CAnimatedSprite_SetFrameIndex", 500)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x60);
    st.fill(self, 0x60);
    uint8_t *fbuf = (uint8_t *)st.buf(1, 64 * 4);
    st.fill(fbuf, 64 * 4);
    uint32_t *frames = (uint32_t *)(fbuf + 32 * 4);   // allows idx' >= -32
    int mode = (int)st.range(0, 2);                   // 1/3 of cases: fc WORD 0
    int fc = mode == 0 ? 0 : (int)st.range(0, 23) - 12;
    if (mode != 0 && fc == 0) fc = 7;
    // HC4 (2026-11-12): the pointer was stored through an int16_t lvalue (low
    // WORD only, the high WORD stayed random) and fc was never stored, so
    // [self+0x5c] was random and 467 of 500 cases faulted on `MOV EAX,[EDX+EAX*4]`
    // (0x00503e59). Both fields are written in full now.
    *(uint32_t *)(self + 0x00) = (uint32_t)(uintptr_t)frames;   // 0x00503e4d MOV EDX,[ECX]
    *(int16_t *)(self + 0x5c) = (int16_t)fc;                    // 0x00503e30 MOV AX,[ECX+0x5c]
    int32_t idx = (int32_t)st.range(0, 63) - 31;      // -31..32
    st.call<AnimSetFrame_t>(self, idx);
}

// ===========================================================================
// CFogOfWarSpanMap 0x00504010 / 0x00504340 (F2 chunk 11, session 451).
// Game-heap pattern of st_world.cpp:1521: st.ignore the SmartHeap control
// block, record chain CONTENT as checksums/pointer deltas via st.ret, then
// NULL the fresh heap pointers in the st buffer before the compare.
// Layout per sprite.h:269-287 (asm 0x00504010/0x00504340 read session 451):
//   self +0x00 totalSpanCount, +0x04 spanWidth, +0x08 rowCount (WORD),
//        +0x0a unk_0a, +0x0c prevNode, +0x10 nextNode, +0x14 curNode, +0x18 rows;
//   node { +0x00 x1 WORD, +0x02 x2 WORD, +0x04 next DWORD }, sentinel x1=0xffff.
// Chain walks stop at the sentinel (x1 == 0xffff). prevNode/curNode may be
// FREED nodes after a deserialize (phase 1/4 walk through them - 0x0050436a/
// 0x00504523 store them mid-walk); the blocks stay inside the committed arena
// and SmartHeap scribbles them identically on both sides, so reading one
// field triple is deterministic.
// ===========================================================================

// Walk every rows[r] chain (r = the WORD rowCount at +0x08) and record it.
// Only for maps whose lists are LIVE and fully written (never a freed block:
// SmartHeap scribbles freed payloads with arena-relative free-list links, and
// the arena base itself differs between the two sides of a case).
static void st_fog_walk_rows(re_st_ctx &st, uint8_t *self)
{
    const int rc = (int16_t)*(uint16_t *)(self + 0x08);
    uint32_t *rows = *(uint32_t **)(self + 0x18);
    const int walk = rc < 24 ? rc : 24;   // st.ret record cap is 512 bytes
    for (int r = 0; r < walk; ++r) {
        uint32_t head = 0, cnt = 0, sum = 0, dsum = 0;
        uint8_t *n = rows ? (uint8_t *)rows[r] : 0;
        if (n) head = 1;
        for (int g = 0; g < 64 && n; ++g) {
            ++cnt;
            sum += *(uint16_t *)n + 0x9e3779b9u * (uint32_t)*(uint16_t *)(n + 2);
            uint8_t *nx = (uint8_t *)*(uint32_t *)(n + 4);
            if (nx) dsum += (uint32_t)(uintptr_t)(nx - n);
            if (*(uint16_t *)n == 0xffff) break;
            n = nx;
        }
        st.ret(head); st.ret(cnt); st.ret(sum); st.ret(dsum);
    }
}

// Record whether the member pointer at `off` is NULL, then NULL it (heap
// address, side-dependent). Do NOT dereference: after a deserialize the walk
// members may sit on FREED blocks (0x0050436a/0x00504523 store mid-walk).
static void st_fog_null_member(re_st_ctx &st, uint8_t *self, int off)
{
    uint8_t *p = *(uint8_t **)(self + off);
    st.ret(p ? 1u : 0u);
    *(uint8_t **)(self + off) = 0;
}

typedef void *(__attribute__((thiscall)) *FogCtor_t)(void *, uint16_t, uint16_t, uint16_t);
// 0x00504010: thiscall ECX=self, RET 0xc, args (rowCount, seedX1, spanWidth) -
// all read as WORDs/slots per asm session 451. Allocates rows[] (rowCount*4),
// the sentinel {0xffff,0xffff,0}, then rowCount nodes {x1=seedX1, x2=spanWidth,
// next=sentinel}; tail: unk_0a=0, prevNode=curNode=rows[0] (read with NO guard,
// 0x005040b2), totalSpanCount = ZERO-EXTENDED rowCount << 1 in 32-bit
// (XOR EDX + MOV DX,[ESI+8] 0x005040a6/08, SHL EDX,1 0x005040ba, MOV [ESI],EDX
// - the F2 chunk-11 fix: NOT truncated to 16 bits), spanWidth field =
// spanWidth & 0xffff. Returns self (0x005040c7).
// NOT covered (side-dependent garbage, unlike fresh zero-filled VirtualAlloc
// pages): rowCount == 0 here (rows[0] would be read from an uninitialized /
// SmartHeap-reused block). mode draw: 50% rows 1..8, 45% rows 9..64 (live
// chain walks), 5% rows 0x7ffc..0x8004 - THAT window is where the fixed
// 32-bit zero-extended shift differs from (uint16)rowCount<<1: totalSpanCount
// lives at +0x00 of the compared buffer, so a regression to the truncated
// form fails those cases (e.g. rowCount 0x8000: fixed 0x10000, truncated 0).
// Chain walks are capped at 24 rows inside the helper.
RE_SELFTEST(0x00504010, "CFogOfWarSpanMap_Construct", 120)
{
    st.ignore(0x0056f920, 0x400);          // SmartHeap control block (st_world.cpp:1527 idiom)
    uint8_t *self = (uint8_t *)st.buf(0, 0x1c);
    st.fill(self, 0x1c);
    uint32_t mode = st.range(0, 99);
    uint16_t rowCount = mode < 50 ? (uint16_t)st.range(1, 8)
                    : mode < 95 ? (uint16_t)st.range(9, 64)
                    : (uint16_t)st.range(0x7ffc, 0x8004);   // shift-fix window
    uint16_t seedX1 = (uint16_t)st.range(0, 0xfffe);
    uint16_t spanWidth = (uint16_t)st.range(1, 0x8000);
    st.ret((uint32_t)(uintptr_t)st.call<FogCtor_t>(self, rowCount, seedX1, spanWidth));
    st_fog_walk_rows(st, self);
    st_fog_null_member(st, self, 0x0c);           // prevNode
    st_fog_null_member(st, self, 0x14);           // curNode
    *(uint8_t **)(self + 0x18) = 0;               // rows (heap pointer)
}

// 0x00504340: thiscall ECX=self, stack: const CFogOfWarSerializedSpans *src,
// RET 4, AL = 1 success / 0 at either fail exit (0x00504423/0x005044dc ->
// 0x0050455e). Phases (asm session 451): free old lists keeping the shared
// sentinel; rebuild the file's rows into a tmp array with tail tracking in the
// MEMBER self->curNode ([ESI+0x14], 0x005043bd/0x00504413 - F2 chunk-11 fix);
// resample onto the map's rows (totalSpanCount restarts at rowCount,
// 0x00504459, then INC per node, 0x005044d3); phase 4 frees the tmp lists
// through self->curNode/self->prevNode (0x00504519/0x00504523) and leaks the
// tmp ARRAY. Row pair values = ftol(spanWidth * float): spanWidth is a POWER
// OF TWO >= 256 and the floats are k/spanWidth (exact dyadic), so __ftol and
// the C (int32_t) cast agree bit-exactly. scale = srcRows/(a power-of-two
// rowCount) is exact dyadic too, so frac accumulation has no x87-vs-float32
// boundary risk. Rows with 0 pairs FAIL (empty tmp row).
// NOT covered: maps with rowCount == 0 - the SENTINEL local ([ESP+0x18]) is
// only written inside the phase-1 walk (0x0050437a; there is NO init at
// 0x00504349-0x0050434b, the src header claim was wrong), so with rowCount==0
// (or old lists with no 0xffff node) the original links the tmp/output rows to
// UNINITIALIZED STACK GARBAGE at 0x00504436/0x005044f0 and phase 4 then walks
// (and faults on) it - case 7 of the first version faulted exactly there
// (AV at 0x00504526) while the rebuilt sentinel=0 walk did not. The rebuilt
// keeps the deterministic 0; such cases are excluded from the draw.
typedef uint8_t (__attribute__((thiscall)) *FogDeser_t)(void *, const void *);
typedef void (__attribute__((thiscall)) *FogCtorRaw_t)(void *, uint16_t, uint16_t, uint16_t);
RE_SELFTEST(0x00504340, "CFogOfWarSpanMap_DeserializeFromNormalizedSpans", 200)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x1c);
    st.fill(self, 0x1c);
    uint16_t rowCount = (uint16_t)(1u << st.range(0, 3));               // 1,2,4,8
    uint16_t spanWidth = (uint16_t)(1u << st.range(8, 14));               // 256..16384
    // setup map through the ORIGINAL ctor (selftest mode installs no hooks)
    RE_FUNC(FogCtorRaw_t, 0x00504010)(self, rowCount, 0, spanWidth);
    uint8_t *hdr = (uint8_t *)st.buf(1, 0x10);
    st.fill(hdr, 0x10);
    uint32_t *fdata = (uint32_t *)st.buf(2, 512);
    // M144-13 signed-guard arm (1 in 10): the +0x08 DWORD is fed as (int32)-1.
    // The original skips phases 2/4 (0x005043b5/0x005043b7 TEST EAX,EAX / JLE)
    // after Mem_Alloc((uint32)-1 << 2) = 0xfffffffc FAILS (0x0050439b-0x005043a9,
    // tmp slot [ESP+0x14] = 0), so phase 3 faults reading tmp[0] (0x0050447b
    // region) PAIRED on both sides; the old unsigned `row < srcRows` loop entered
    // phase 2 instead. rowCount > 0xffff is NOT armable (masked-counter JL makes
    // the original loop forever - both sides would hang).
    uint32_t genRows = st.range(1, 8);
    uint32_t srcRows = st.range(0, 9) == 9 ? 0xFFFFFFFFu : genRows;
    uint32_t fi = 0;
    for (uint32_t r = 0; r < genRows; ++r) {
        uint32_t np = r == 0 ? st.range(1, 4) : st.range(0, 4);   // np==0 at r>0 -> fail exit
        for (uint32_t k = 0; k < np; ++k) {
            float v0 = (float)st.range(0, 0xfffe) / (float)spanWidth;
            float v1 = (float)st.range(0, 0xfffe) / (float)spanWidth;
            memcpy(&fdata[fi++], &v0, 4);
            memcpy(&fdata[fi++], &v1, 4);
        }
        float t0 = 0.0f, t1 = -1.0f;                               // terminator pair
        memcpy(&fdata[fi++], &t0, 4);
        memcpy(&fdata[fi++], &t1, 4);
    }
    *(void **)(hdr + 0x00) = fdata;
    *(uint32_t *)(hdr + 0x08) = srcRows;
    uint8_t al = st.call<FogDeser_t>(self, hdr);
    st.ret((uint32_t)al);
    if (al == 1) st_fog_walk_rows(st, self);    // success: the new lists are live
    // member state after the call (chunk-11 fix): flags only - prevNode/
    // curNode may sit on FREED nodes (SmartHeap scribble differs per side).
    st_fog_null_member(st, self, 0x0c);         // prevNode
    st_fog_null_member(st, self, 0x14);         // curNode
    *(uint8_t **)(self + 0x18) = 0;             // rows
}

// ===========================================================================
// M136ab chunk A (session 567): CSpriteSurface family.
// 0x00502f30 CSpriteSurface_Dtor and 0x00503500 CSpriteSurface_ReleaseSurface
// (asm.py this session): BYTE-IDENTICAL bodies —
//   00502f30/00503500 PUSH ESI; MOV ESI,ECX; PUSH EDI; XOR EDI,EDI;
//   MOV EAX,[ESI]; CMP EAX,EDI; JZ skip; MOV ECX,[EAX]; PUSH EAX;
//   CALL [ECX+0x8]                                   (COM Release, stdcall RET 4)
//   skip: MOV [ESI],EDI then [ESI+4..0x38]=EDI      (all 15 dwords of 0x3c)
//   POP EDI; POP ESI; RET (plain). thiscall, no return value used.
// ===========================================================================
static uint32_t s_relCalls;
static void *s_relSelf;
static int32_t __attribute__((stdcall)) Stub_release4(void *self)
{   // vtable slot +0x08: PUSH EAX(this); CALL [ECX+8] -> callee pops 1 (RET 4)
    ++s_relCalls; s_relSelf = self; return 0;
}
typedef void (__attribute__((thiscall)) *SprSurfRelease_t)(void *);
RE_SELFTEST(0x00502f30, "CSpriteSurface_Dtor", 120)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3c);
    st.fill(self, 0x3c);
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    void **vtbl = (void **)st.buf(2, 4 * sizeof(void *));
    vtbl[0] = 0; vtbl[1] = 0; vtbl[2] = (void *)&Stub_release4; vtbl[3] = 0;
    *(void **)(surf + 0x00) = vtbl;
    *(void **)(self + 0x00) = st.range(0, 1) ? (void *)surf : 0;  // JZ arm 0x00502f3a
    s_relCalls = 0; s_relSelf = 0;
    st.call<SprSurfRelease_t>(self);
    st.ret(s_relCalls);
    st.ret(s_relSelf == (void *)surf ? 1u : (s_relSelf ? 2u : 0u));
    // after the call [self] and +0x04..+0x38 must all be zero (buffer compare)
}
RE_SELFTEST(0x00503500, "CSpriteSurface_ReleaseSurface", 120)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3c);
    st.fill(self, 0x3c);
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    void **vtbl = (void **)st.buf(2, 4 * sizeof(void *));
    vtbl[0] = 0; vtbl[1] = 0; vtbl[2] = (void *)&Stub_release4; vtbl[3] = 0;
    *(void **)(surf + 0x00) = vtbl;
    *(void **)(self + 0x00) = st.range(0, 1) ? (void *)surf : 0;  // JZ arm 0x0050350a
    s_relCalls = 0; s_relSelf = 0;
    st.call<SprSurfRelease_t>(self);
    st.ret(s_relCalls);
    st.ret(s_relSelf == (void *)surf ? 1u : (s_relSelf ? 2u : 0u));
}

// ===========================================================================
// M145-28 (session 538): the software-blit mock, used by the
// g_bSoftwareBlit_5b7fe4 != 0 arms of 0x00503550 / 0x00503ae0 / 0x00503cb0
// (the review rows said those legs were cold because the test pinned
// [0x005b7fe4]=0 "0x00502220 unbuilt / not mockable" - wrong on both counts:
// 0x00502220 has an RE_REPLACE_SIG hook (image_util.cpp:1315) AND it already
// has its own 300-case differential test (st_image_util.cpp:741) that blits
// real scanlines through mock surfaces. The selftest child installs NO hooks,
// so from the sprite functions the RE_FUNC call lands on the SAME 1998 bytes
// on both sides: the leg is pairable by construction, it only needs the mock.
// Call sites (asm.py dumps THIS session):
//   0x00503550 0x00503564-0x00503572: EDX=[self+0x04] pushed as the DEST rect,
//     EDX=self+0x14 (rcSrc) as the fastcall SRC rect, ECX=[self+0x00] surface,
//     PUSH 0x1 flags, then CALL 0x00502220.
//   0x00503ae0 0x00503af5-0x00503b03: identical shape on the FRAME record
//     (EAX=[self+0x04]): src surface=[frame+0x00], src rect=frame+0x14,
//     dst=target, dst rect=frame+0x04, flags=1.
//   0x00503cb0 0x00503ced-0x00503d09: ECX=[self+page*4+0x08] (bgSurfaces[page])
//     = SRC surface, EDX=self+(page+3)*0x10 = SRC rect, PUSH 0 flags,
//     PUSH self+(page+1)*0x10 = DEST rect, PUSH target = DEST surface.
// fastcall ECX=src surf, EDX=src RECT, stack dst surf, dst RECT, flags; RET 0xc
// (menu_widgets.h:543). Requirements proven by the 0x00502220 test:
//   equal rect w/h (guards 0x00502250/0x0050227d), GetDesc vtable+0x58,
//   bytes-per-pixel from the SOURCE desc +0x54 = 8 or 16, Lock vtable+0x64
//   (its HRESULT!=0 branch reaches Explore_FatalErrorExit 0x004ad770 = process
//   kill, so the stub returns 0 - the one arm that stays runtime-only),
//   scanline callee 0x00502c40, Unlock +0x80.
// ===========================================================================
static uint32_t s_sfcPitch = 16, s_sfcW = 12, s_sfcH = 12, s_sfcBpp = 16;
static void *s_sfcPixSrc = nullptr;
static void *s_sfcPixDst = nullptr;
static const void *s_sfcDstSurf = nullptr;      // the surface whose Lock -> PixDst
int32_t __attribute__((stdcall)) Sfc_GetDesc(void *, void *desc)
{
    *(uint32_t *)((uint8_t *)desc + 0x08) = s_sfcH;
    *(uint32_t *)((uint8_t *)desc + 0x0c) = s_sfcW;
    *(uint32_t *)((uint8_t *)desc + 0x10) = s_sfcPitch;
    if (*(uint32_t *)desc == 0x6cu)             // 0x00502296 sets size 0x6c; only
        *(uint32_t *)((uint8_t *)desc + 0x54) = s_sfcBpp;   // then +0x54 is inside
    return 0;
}
static int32_t __attribute__((stdcall)) Sfc_Lock(void *surf, uint32_t, void *desc2,
                                                 uint32_t, uint32_t)
{
    *(uint32_t *)((uint8_t *)desc2 + 0x10) = s_sfcPitch;
    *(void **)((uint8_t *)desc2 + 0x24) =
        (surf == s_sfcDstSurf) ? s_sfcPixDst : s_sfcPixSrc;
    return 0;
}
static int32_t __attribute__((stdcall)) Sfc_Unlock(void *, uint32_t) { return 0; }
// The surface vtable used by every mock here: DD slots plus the three the
// software blitter needs. Slot 0x1c/0x14 stubs may be 0 (that arm not taken).
static void Sfc_MockVtbl(void **vt)
{
    for (int i = 0; i < 0x88 / 4; ++i) vt[i] = 0;
    vt[0x58 / 4] = (void *)&Sfc_GetDesc;
    vt[0x64 / 4] = (void *)&Sfc_Lock;
    vt[0x80 / 4] = (void *)&Sfc_Unlock;
}
// Fresh pixel slots + desc values for one case (both sides get the same
// sequence: the body re-runs per side with the same st index).
static void Sfc_Setup(re_st_ctx &st, void *dstSurf, uint8_t *pixS, uint8_t *pixD)
{
    static const uint32_t kPitch[] = {16, 16, 32};
    s_sfcPitch = kPitch[st.range(0, 2)];
    s_sfcW = 12; s_sfcH = 12;
    s_sfcBpp = (st.range(0, 3) == 3) ? 8u : 16u;    // always a supported bpp here
    st.fill(pixS, 4096);
    st.fill(pixD, 4096);
    s_sfcPixSrc = pixS; s_sfcDstSurf = dstSurf; s_sfcPixDst = pixD;
}
// SRC rect at self+oS, DEST rect at self+oD, EQUAL w/h (else 0x00502220 takes
// its 0x00502250/0x0050227d bail). Geometry as in the 0x00502220 test:
// left/top <= 4, w/h 1..6 -> worst row end 4*32 + 6*32 = 200 bytes, inside the
// 4096-byte slots (a write past an st.buf size hits the arena guard page).
static void Sfc_EqualRects(re_st_ctx &st, uint8_t *self, int oS, int oD)
{
    int32_t w = (int32_t)st.range(1, 6), h = (int32_t)st.range(1, 6);
    int32_t sl = (int32_t)st.range(0, 4), stop = (int32_t)st.range(0, 4);
    int32_t dl = (int32_t)st.range(0, 4), dtop = (int32_t)st.range(0, 4);
    *(int32_t *)(self + oS + 0x00) = sl;
    *(int32_t *)(self + oS + 0x04) = stop;
    *(int32_t *)(self + oS + 0x08) = sl + w;
    *(int32_t *)(self + oS + 0x0c) = stop + h;
    *(int32_t *)(self + oD + 0x00) = dl;
    *(int32_t *)(self + oD + 0x04) = dtop;
    *(int32_t *)(self + oD + 0x08) = dl + w;
    *(int32_t *)(self + oD + 0x0c) = dtop + h;
}

// 0x00503550 CSpriteSurface_BlitTransparentTo (asm re-read this session):
// thiscall(self,[ESP+4]=target), RET 4 (c20400 0x00503597).
//   MOV ECX,[EAX]; TEST/JZ 0x00503595 -> surface==0: NO touch of target.
//   MOV DL,[0x005b7fe4]; TEST DL / JNZ -> 0x00503572 CALL 0x00502220:
//   SOFTWARE blit, ECX=[self+0] surface, EDX(self+0x14)=SRC rect, pushed
//   (1, self+0x04=DEST rect, target) -> ARMED by M145-28 (see the mock above).
//   DD path 0x0050357c: ESI=[target]; CALL [ESI+0x1c] with pushes
//   (0x11, &self[0x14]=rcSrc, ECX=surface, [self+0x8]=rcDest.top,
//    [self+0x4]=rcDest.left, target)  -> stdcall RET 0x18, args
//   (target, left, top, surface, rcSrc, 0x11) — matches sprite.cpp:404.
struct MockBltFastTarget {
    void **vtbl;      // +0x00
    uint32_t calls;   // +0x04
    int32_t left, top;
    void *srcSurf;
    int32_t src[4];
    uint32_t flags;
};
static int32_t __attribute__((stdcall)) Stub_bltfast6(
    void *target, int32_t left, int32_t top, void *srcSurf, int32_t *srcRect, uint32_t flags)
{
    MockBltFastTarget *m = (MockBltFastTarget *)target;
    ++m->calls;
    m->left = left; m->top = top; m->srcSurf = srcSurf; m->flags = flags;
    for (int i = 0; i < 4; ++i) m->src[i] = srcRect[i];
    return 0;
}
typedef void (__attribute__((thiscall)) *SprSurfBltTo_t)(void *, void *);
RE_SELFTEST(0x00503550, "CSpriteSurface_BlitTransparentTo", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3c);
    st.fill(self, 0x3c);
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    MockBltFastTarget *m = (MockBltFastTarget *)st.buf(2, sizeof(MockBltFastTarget));
    st.fill((uint8_t *)m, sizeof(MockBltFastTarget));
    void **vtbl = (void **)st.buf(3, 0x88);   // DD + software-mock slots
    Sfc_MockVtbl(vtbl);
    vtbl[0x1c / 4] = (void *)&Stub_bltfast6;
    m->vtbl = vtbl;
    *(void **)surf = vtbl;
    uint32_t arm = st.range(0, 3);    // 0: 0x00502220 SOFTWARE leg, 1: surface==0, 2-3: DD leg
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)(arm == 0 ? 1 : 0);
    *(void **)(self + 0x00) = (arm == 1) ? 0 : (void *)surf;   // TEST/JZ arm 0x00503558
    if (arm == 0) {   // 0x00503564-0x00503579: real scanline blit into st.buf pixD
        Sfc_Setup(st, m, (uint8_t *)st.buf(4, 4096), (uint8_t *)st.buf(5, 4096));
        Sfc_EqualRects(st, self, 0x14, 0x04);   // SRC rect self+0x14, DEST rect self+0x04
    }
    st.call<SprSurfBltTo_t>(self, m);  // DD arm records into m; software arm writes pixD
    *(volatile uint8_t *)0x005b7fe4 = 0;   // leave g_bSoftwareBlit as the suite expects
}

// ===========================================================================
// M136ab chunk A (session 567): the two archive loaders — arms WITHOUT the
// archive (early returns) plus a fault-paired frame-loop arm; the success path
// is skipped in sprite.cpp at the functions themselves (0x00500f40 needs a
// live archive, see the RE_SELFTEST_SKIP notes there).
// 0x00503620 CAnimatedSprite_LoadFramesFromArchive (asm this session):
// thiscall(self), RET 0x18, args [E+4]=chunkId0, [E+8]=archive,
// [E+c]=frameCount WORD, [E+10]=chunkIdStep BYTE (MOVSX at 0x00503714),
// [E+14]=bgSaveMode BYTE, [E+18]=scale arg6 (pushed to Load3 as arg3).
//   [self]!=0 -> AL=0xff at 0x00503635 (OR AL,0xff, RET 0x18, NO writes);
//   (int16)count < 1 -> same 0xff at 0x0050364c;
//   else malloc(count*4)->[self+0x00], [self+0x5c]=count WORD, then per frame
//   new 0x3c (zeroed 15 dwords), CALL 0x00502f80 (0x005036dc) with
//   (chunkId0+i*step, archive, arg6).
// ONLY THE TWO 0xff GUARD ARMS ARE ARMED. Any count>=1 case enters the loop
// and diverges by CLASS: side 0 faults inside the original 1998 0x00500f40 /
// Load3 bytes (AV or illegal-instruction in the stack-pattern region), side 1
// runs the REBUILT C++ SpriteSheet_Load3 body (direct same-TU call) and faults
// with a different exception code (observed c0000005 vs c000001d / c0000096).
// The quick-surface block 0x00500bc0 (0x00503740/0x00503757) and the success
// tail ([self+0x04]=frames[0], +0x50=mode, +0x58=0, AL=0) need a real archive:
// see the RE_SELFTEST_SKIP note at 0x00502f80.
// M145-28 (rows t3_s0635/t3_s0638: "the main body is never exercised") =
// skip-test, confirmed against the callee notes THIS session: sprite.cpp:216-221
// RE_SELFTEST_SKIP(0x00502f80) and sprite.cpp:319-321 RE_SELFTEST_SKIP(0x00503280)
// - the loop body's FIRST call is Load3/Load4, which needs (a) a live CArchiveFile
// stream (its CALL 0x00500f40 Load16BitImageFromArchive seeks/reads the FILE* and a
// synthesised LZH stream hits the open Q77 model gap) and (b) the real IDirectDraw2
// chain on [0x005fe224] vtable +0x18 CreateSurface (0x00503121) + QI +0x00
// (0x00503162) - NULL in the selftest child, which starts before strat.exe creates
// the device (same start-up fact as Q117/Q118). No arm between the two guards and
// that call: the count store at +0x5c and the malloc(count*4) happen, then the
// first iteration faults (side 0 in the 1998 Load3/0x00500f40 bytes, side 1 in the
// same-TU rebuilt C++ SpriteSheet_Load3) with different exception CODES.
// ===========================================================================
typedef uint8_t (__attribute__((thiscall)) *LoadFrames6_t)(void *, int32_t, void *,
                                                           int32_t, int32_t, int32_t, int32_t);
RE_SELFTEST(0x00503620, "CAnimatedSprite_LoadFramesFromArchive", 120)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x60);
    st.fill(self, 0x60);
    uint32_t mode = st.range(0, 1);       // 0: frames!=0 -> ff, 1: count<1 -> ff
    if (mode == 0) {
        *(uint32_t *)(self + 0x00) |= 1;  // non-zero frames -> 0xff, no writes
    } else {
        *(uint32_t *)(self + 0x00) = 0;
    }
    int16_t count = mode == 1 ? (st.range(0, 1) ? (int16_t)0 : (int16_t)(-(int32_t)st.range(1, 5)))
                              : (int16_t)st.range(1, 4);   // loop arm returns before it
    void *arch = st.buf(1, 0x40);
    st.ret(st.call<LoadFrames6_t>(self, (int32_t)st.range(0, 0xffff), arch,
                                  (int32_t)count, (int32_t)st.range(0, 0xff),
                                  (int32_t)st.range(0, 2), (int32_t)st.range(0, 1)));
}
// 0x00503780 CAnimatedSprite_LoadScaledFramesFromArchive (asm this session):
// the twin, RET 0x1c, 7 args: [E+c]=frameCount WORD, [E+10]=chunkIdStep BYTE,
// [E+14]=bgSaveMode BYTE, [E+18]/[E+1c]=two scale dwords (Load4 arg pair via
// 0x0050382e-0x00503843); identical guard shape (0x00503796 / 0x005037ad both
// `OR AL,0xff`). Loop CALL 0x00503280 diverges the same way; same two arms.
typedef uint8_t (__attribute__((thiscall)) *LoadFrames7_t)(void *, int32_t, void *,
                                                           int32_t, int32_t, int32_t,
                                                           int32_t, int32_t);
RE_SELFTEST(0x00503780, "CAnimatedSprite_LoadScaledFramesFromArchive", 120)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x60);
    st.fill(self, 0x60);
    uint32_t mode = st.range(0, 1);
    if (mode == 0) *(uint32_t *)(self + 0x00) |= 1;
    else           *(uint32_t *)(self + 0x00) = 0;
    int16_t count = mode == 1 ? (st.range(0, 1) ? (int16_t)0 : (int16_t)(-(int32_t)st.range(1, 5)))
                              : (int16_t)st.range(1, 4);
    void *arch = st.buf(1, 0x40);
    st.ret(st.call<LoadFrames7_t>(self, (int32_t)st.range(0, 0xffff), arch,
                                  (int32_t)count, (int32_t)st.range(0, 0xff),
                                  (int32_t)st.range(0, 2), (int32_t)st.rand(), (int32_t)st.rand()));
}

// 0x005038f0 CAnimatedSprite_ReleaseAllFrames (asm this session): thiscall, RET 0.
//   [self+0x08] bg0 and [self+0x0c] bg1: if != 0, Release vtbl+0x08 (0x00503903/
//   0x00503910, PUSH this -> stdcall RET 4).
//   [self+0x00] frames: skip loop when 0 (JZ 0x0050398a) OR (int16)[self+0x5c] <= 0
//   (CMP word/BX + JLE 0x0050391e-22). Per i: ESI = frames[MOVSX(i)<<2] (0x0050392d);
//   ESI==0 skip; EAX=[ESI] surface, != 0 -> Release +0x08 (0x0050393d); then zero
//   [ESI+0x00..0x38] (15 dwords, 0x00503941-6a) and PUSH ESI / CALL 0x00523220
//   (operator delete; heap block! st.buf frames would fault the pool), frames[i]=0.
//   Loop JL while (WORD)i < [self+0x5c] (0x00503980-84). Then the ARRAY itself:
//   PUSH [EBP] / CALL 0x00523220 (0x00503991-92). Tail: self +0x00..+0x0c, +0x58
//   = 0, WORD +0x5c = 0, bytes +0x51/+0x52 = 0 (0x0050399b-b1).
// Fixture: array + frames on the GAME heap (crt_malloc; the function frees them
// with 0x00523220, so no leak); bg/frame COM surfaces may be st.buf (only the
// Release stub, no free). All 4 arms (frames==0, count<=0, frame==0, surface
// ==0) exercised.
typedef void (__attribute__((thiscall)) *RelAllFrames_t)(void *);
RE_SELFTEST(0x005038f0, "CAnimatedSprite_ReleaseAllFrames", 150)
{
    st.ignore(0x0056f920, 0x400);          // SmartHeap control (alloc/free churn)
    uint8_t *self = (uint8_t *)st.buf(0, 0x60);
    st.fill(self, 0x60);
    void **vtbl = (void **)st.buf(1, 4 * sizeof(void *));
    vtbl[0] = 0; vtbl[1] = 0; vtbl[2] = (void *)&Stub_release4; vtbl[3] = 0;
    uint8_t *bg0 = (uint8_t *)st.buf(2, 8), *bg1 = (uint8_t *)st.buf(3, 8);
    *(void **)bg0 = vtbl; *(void **)bg1 = vtbl;
    *(void **)(self + 0x08) = st.range(0, 1) ? bg0 : 0;
    *(void **)(self + 0x0c) = st.range(0, 1) ? bg1 : 0;
    uint32_t mode = st.range(0, 3);       // 0: frames==0 (JZ 0x00503916), 1: n<=0, 2-3: loop
    int n = mode < 2 ? -(int)st.range(0, 3) : (int)st.range(1, 3);
    if (mode == 0) *(uint32_t *)(self + 0x00) = 0;   // never walk a fill-garbage array
    else {
        void **arr = (void **)crt_malloc((size_t)(n < 1 ? 4 : n) * 4);
        *(void **)(self + 0x00) = arr;
        for (int i = 0; i < (n > 0 ? n : 0); ++i) {
            if (st.range(0, 3) == 0) { arr[i] = 0; continue; }   // frame==0 arm 0x00503932
            uint8_t *fr = (uint8_t *)crt_malloc(0x3c);
            st.fill(fr, 0x3c);
            *(void **)(fr + 0x00) = st.range(0, 1) ? bg0 : 0;    // surface release arm
            arr[i] = fr;
        }
    }
    *(int16_t *)(self + 0x5c) = (int16_t)n;
    s_relCalls = 0; s_relSelf = 0;
    st.call<RelAllFrames_t>(self);
    st.ret(s_relCalls);
    // frames (heap array) and n live in st buffer: after the call +0x00..0x0c/
    // +0x58/+0x5c/+0x51/+0x52 are zeroed by the function itself (compared).
}

// ===========================================================================
// 0x005039c0 CAnimatedSprite_BlitWithBackground (asm this session):
// thiscall(self,[E+4]=target,[E+8]=page BYTE), RET 8, AL: 0xff on the two
// early exits, 0 otherwise.
//   page BL > 1 (signed CMP 0x005039c7) -> AL=0xff.
//   EDI = page sign-extended (NEGATIVE pages allowed): writes
//   [self+page*0x10+0x34]=0 (top of bgSrcRect), [self+(page+3)*0x10]=0 (left),
//   +0x38 = frame[0xc]-frame[0x4], +0x3c = frame[0x10]-frame[0x8],
//   +0x14..0x1c = frame[0x8],[0x4],... (bgDestRect = frame rcDest, 0x00503a10-
//   0x00503a3c). self is placed at +0x60 inside a 0x120 buffer so the
//   negative-page writes stay in the compared buffer.
//   [self+0x50] mode > 0: if page==1 && mode==1 -> AL=0xff (0x00503a4f);
//   else DD bgBlt: EAX=[self+EDI*4+0x08] (negative page -> pinned slots at
//   self-4 for page -3 and the CURRENT FRAME itself for page -1: frame+0x00
//   is the mock bg surface too), CALL [EAX vtbl +0x14] with 6 pushes
//   (bg, &bgSrcRect, target, frame+0x4, 0x1000000, 0) -> stub RET 0x18;
//   then byte [self+EDI+0x51] = 1 (0x00503a92, negative index in-window).
//   Final: ESI=[self+0x04] frame, ECX=[frame] surface; ==0 -> AL=0; DD path
//   ([0x5b7fe4] pinned 0, 0x00502220 unbuilt): target vtbl+0x1c BltFast
//   (target,[f+4],[f+8],surface,&f+0x14,0x11) = Stub_bltfast6 (0x00503ac1-95).
// ===========================================================================
struct MockBgBltTarget {
    void **vtbl;         // +0x00
    uint32_t calls;      // +0x04
    uint32_t a1, a2, a3, a4, a5;   // recorded push values
};
static uint32_t __attribute__((stdcall)) Stub_bgblt6(void *a, uint32_t b, uint32_t c,
                                                     uint32_t d, uint32_t e, uint32_t f)
{
    MockBgBltTarget *m = (MockBgBltTarget *)a;
    ++m->calls;
    m->a1 = b; m->a2 = c; m->a3 = d; m->a4 = e; m->a5 = f;
    return 0;
}
typedef uint8_t (__attribute__((thiscall)) *BlitBg_t)(void *, void *, int32_t);
RE_SELFTEST(0x005039c0, "CAnimatedSprite_BlitWithBackground", 240)
{
    *(volatile uint8_t *)0x005b7fe4 = 0;   // DD paths (0x00502220 software blitter unbuilt)
    uint8_t *base = (uint8_t *)st.buf(0, 0x120);
    uint8_t *self = base + 0x60;
    st.fill(self, 0x60);
    // target for the final frame blit
    MockBltFastTarget *tg = (MockBltFastTarget *)st.buf(1, sizeof(MockBltFastTarget));
    st.fill((uint8_t *)tg, sizeof(MockBltFastTarget));
    void **tvt = (void **)st.buf(2, 8 * sizeof(void *));
    for (int i = 0; i < 8; ++i) tvt[i] = 0;
    tvt[0x1c / 4] = (void *)&Stub_bltfast6;
    tg->vtbl = tvt;
    // bg-mock surfaces (slot +0x14) incl. the page==-1 alias == frame+0x00
    MockBgBltTarget *bg0 = (MockBgBltTarget *)st.buf(3, sizeof(MockBgBltTarget));
    MockBgBltTarget *bg1 = (MockBgBltTarget *)st.buf(4, sizeof(MockBgBltTarget));
    MockBgBltTarget *bgm = (MockBgBltTarget *)st.buf(5, sizeof(MockBgBltTarget));
    st.fill((uint8_t *)bg0, sizeof(MockBgBltTarget));
    st.fill((uint8_t *)bg1, sizeof(MockBgBltTarget));
    st.fill((uint8_t *)bgm, sizeof(MockBgBltTarget));
    void **bvt = (void **)st.buf(6, 8 * sizeof(void *));
    for (int i = 0; i < 8; ++i) bvt[i] = 0;
    bvt[0x14 / 4] = (void *)&Stub_bgblt6;
    bg0->vtbl = bvt; bg1->vtbl = bvt; bgm->vtbl = bvt;
    // current frame (0x3c) — never NULL (deref at 0x005039f8 has no guard)
    uint8_t *fr = (uint8_t *)st.buf(7, 0x3c);
    st.fill(fr, 0x3c);
    for (int i = 0; i < 4; ++i)          // rcDest extents small so w/h fit
        *(int32_t *)(fr + 0x04 + i * 4) = (int32_t)st.range(0, 40);
    uint32_t mode = st.range(0, 9);
    int page = 0; uint8_t saveMode = 0; int nosurf = 0;
    switch (mode) {
        case 0: case 1: page = (int)st.range(2, 5);   saveMode = 0; break; // AL=0xff exit
        case 2: case 4: page = (int)st.range(0, 1);   saveMode = 0; break; // no save, final blit
        case 3:         page = 1;                     saveMode = 1; break; // AL=0xff (0x00503a4f)
        case 5: case 6: page = (int)st.range(0, 1);   saveMode = (uint8_t)st.range(1, 2); break;
        case 7:         page = (int)st.range(0, 1);   saveMode = (uint8_t)st.range(1, 2);
                        nosurf = 1; break;                                 // frame surface 0 -> AL=0
        case 8: case 9: page = -2;                    saveMode = (uint8_t)(mode - 8);
                        nosurf = mode == 9; break;  // negative rect writes (self-0x20 window)
        // NOT armed: page -1/-3 with the save block — the ORIGINAL re-reads
        // [self+0x04] between the rect stores and faults on the aliased value
        // the 0x00503a19/0x005039eb stores just wrote there; the rebuilt C++
        // keeps the frame pointer in a register and does not fault. The game
        // never passes negative pages (0/1 only).
    }
    *(uint32_t *)(self + 0x00) = 0;                      // frames (unused here, kept clean)
    *(uint32_t *)(self + 0x04) = (uint32_t)(uintptr_t)fr;
    *(uint32_t *)(self + 0x08) = (uint32_t)(uintptr_t)bg0;
    *(uint32_t *)(self + 0x0c) = (uint32_t)(uintptr_t)bg1;
    // case 8: page -2 + save -> bgSurfaces[-2] aliases [self+0x00] == 0: BOTH
    // sides fault reading the vtable of address 0 after the (equal) rect stores.
    *(uint32_t *)(fr + 0x00) = nosurf ? 0u : (uint32_t)(uintptr_t)bgm;  // final blit src
    *(uint8_t *)(self + 0x50) = saveMode;
    st.ret(st.call<BlitBg_t>(self, tg, page));
}

// 0x00503ae0 CAnimatedSprite_BlitCurrentFrame (asm re-read this session):
// thiscall(self,[E+4]=target), RET 4 (c20400 0x00503b2c, after the POP tail).
//   EAX=[self+0x04] frame (NO guard: frame==0 faults at 0x00503ae5 both sides);
//   ECX=[frame] surface; TEST/JZ -> 0x00503b28 XOR AL,AL (AL=0).
//   [0x5b7fe4]!=0 -> 0x00503af5-0x00503b03 CALL 0x00502220: fastcall
//   ECX=[frame+0x00] (SRC surface), EDX=frame+0x14 (SRC rect), pushed
//   (1, frame+0x04 = DEST rect, target). ARMED by M145-28 (modes 8-11).
//   DD 0x00503b0f: same shape as 0x00503550: target vtbl+0x1c
//   (target,[f+4],[f+8],surface,&f+0x14,0x11), returns AL=0 (0x00503b29).
typedef uint8_t (__attribute__((thiscall)) *BlitCur_t)(void *, void *);
RE_SELFTEST(0x00503ae0, "CAnimatedSprite_BlitCurrentFrame", 150)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x60);
    st.fill(self, 0x60);
    MockBltFastTarget *tg = (MockBltFastTarget *)st.buf(1, sizeof(MockBltFastTarget));
    st.fill((uint8_t *)tg, sizeof(MockBltFastTarget));
    void **tvt = (void **)st.buf(2, 0x88);
    Sfc_MockVtbl(tvt);
    tvt[0x1c / 4] = (void *)&Stub_bltfast6;
    tg->vtbl = tvt;
    uint8_t *fr = (uint8_t *)st.buf(3, 0x3c);
    st.fill(fr, 0x3c);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(fr + 0x04 + i * 4) = (int32_t)st.range(0, 40);
    uint8_t *surf = (uint8_t *)st.buf(4, 8);       // the frame's own surface record
    *(void **)surf = tvt;
    uint32_t mode = st.range(0, 11);   // 0: frame==0 (paired fault), 1-3: surf==0,
                                       // 4-7: DD leg, 8-11: 0x00502220 software leg
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)(mode >= 8 ? 1 : 0);
    *(uint32_t *)(self + 0x04) = mode == 0 ? 0u : (uint32_t)(uintptr_t)fr;
    *(uint32_t *)(fr + 0x00) = mode >= 4 ? (uint32_t)(uintptr_t)surf : 0u;
    if (mode >= 8) {
        Sfc_Setup(st, tg, (uint8_t *)st.buf(5, 4096), (uint8_t *)st.buf(6, 4096));
        Sfc_EqualRects(st, fr, 0x14, 0x04);        // SRC frame+0x14, DEST frame+0x04
    }
    st.ret(st.call<BlitCur_t>(self, tg));
    *(volatile uint8_t *)0x005b7fe4 = 0;   // leave g_bSoftwareBlit as the suite expects
}

// ===========================================================================
// 0x00503b30 CAnimatedSprite_RestoreSaveNewAndBlit (asm this session):
// thiscall(self,[E+4]=target,[E+8]=page BYTE), RET 8.
//   page==1 && [self+0x50]==1 -> AL=0xff (0x00503b3e-41); page>1 -> 0xff.
//   mode=[self+0x50]; <=0 -> straight to the final frame blit (0x00503c5d).
//   EDI=page; bgSaved[page]=[self+EDI+0x51] != 0 -> RESTORE:
//   target->vtbl+0x14 Blt(target, &bgSrcRect[page], bgSurfaces[page],
//   &bgDestRect[page], 0x1000000, 0) (0x00503b9b-0x00503bbd, 6 pushes RET 0x18).
//   Then the save block (0x00503bc0-0x00503c1b): recomputes bgSrcRect[page]
//   (left/top=0, right/bottom = frame extents) and bgDestRect[page] = frame
//   rcDest (same expressions as 0x005039c0), then bgSurfaces[page]->vtbl+0x14
//   Blt(bg, &bgSrcRect, target, frame+0x4, 0x1000000, 0) (0x00503c3e-55), and
//   bgSaved[page]=1 (0x00503c58).
//   Final: frame=[self+0x04], ECX=[frame] surface; ==0 -> AL=0; else
//   target->vtbl+0x1c BltFast(target,[f+4],[f+8],surf,&f+0x14,0x11) (0x00503c87-9a).
// page=-2 is clean (no alias with [self+0x04]); bgSurfaces[-2] aliases
// [self+0x00]=0 so the SAVE blt faults reading its vtable at 0x00503c4a after
// the (equal) rect stores -> paired fault arm. page -1/-3 with the save block
// alias [self+0x04] and are unpairable (C++ keeps the frame pointer) like in
// 0x005039c0.
// ===========================================================================
typedef uint8_t (__attribute__((thiscall)) *RestoreBlit_t)(void *, void *, int32_t);
RE_SELFTEST(0x00503b30, "CAnimatedSprite_RestoreSaveNewAndBlit", 240)
{
    *(volatile uint8_t *)0x005b7fe4 = 0;   // DD paths (0x00502220 unbuilt)
    uint8_t *base = (uint8_t *)st.buf(0, 0x120);
    uint8_t *self = base + 0x60;
    st.fill(self, 0x60);
    MockBltFastTarget *tg = (MockBltFastTarget *)st.buf(1, sizeof(MockBltFastTarget));
    st.fill((uint8_t *)tg, sizeof(MockBltFastTarget));
    void **tvt = (void **)st.buf(2, 8 * sizeof(void *));
    for (int i = 0; i < 8; ++i) tvt[i] = 0;
    tvt[0x14 / 4] = (void *)&Stub_bgblt6;   // restore blt (raw 6-dword record)
    tvt[0x1c / 4] = (void *)&Stub_bltfast6; // final BltFast
    tg->vtbl = tvt;
    MockBgBltTarget *bg0 = (MockBgBltTarget *)st.buf(3, sizeof(MockBgBltTarget));
    MockBgBltTarget *bg1 = (MockBgBltTarget *)st.buf(4, sizeof(MockBgBltTarget));
    st.fill((uint8_t *)bg0, sizeof(MockBgBltTarget));
    st.fill((uint8_t *)bg1, sizeof(MockBgBltTarget));
    void **bvt = (void **)st.buf(5, 8 * sizeof(void *));
    for (int i = 0; i < 8; ++i) bvt[i] = 0;
    bvt[0x14 / 4] = (void *)&Stub_bgblt6;
    bg0->vtbl = bvt; bg1->vtbl = bvt;
    uint8_t *fr = (uint8_t *)st.buf(6, 0x3c);
    st.fill(fr, 0x3c);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(fr + 0x04 + i * 4) = (int32_t)st.range(0, 40);
    uint32_t mode = st.range(0, 9);
    int page = 0; uint8_t saveMode = 0; uint8_t saved = 0; int nosurf = 0;
    switch (mode) {
        case 0: case 1: page = (int)st.range(2, 5); saveMode = 0; saved = 0; break; // 0xff
        case 2:         page = 1; saveMode = 1; saved = 0; break;                   // 0xff
        case 3: case 4: page = (int)st.range(0, 1); saveMode = 0; saved = 0; break; // final only
        case 5:         page = (int)st.range(0, 1); saveMode = (uint8_t)st.range(1, 2);
                        saved = 0; break;                                           // save only
        case 6: case 7: page = (int)st.range(0, 1); saveMode = (uint8_t)st.range(1, 2);
                        saved = 1; break;                                           // restore+save
        case 8:         page = -2; saveMode = (uint8_t)st.range(1, 2);
                        saved = (uint8_t)st.range(0, 1); nosurf = 1; break; // paired fault
        default:        page = -2; saveMode = 0; saved = 0; nosurf = (int)st.range(0, 1); break;
    }
    *(uint32_t *)(self + 0x00) = 0;                      // frames (page -2 save fault anchor)
    *(uint32_t *)(self + 0x04) = (uint32_t)(uintptr_t)fr;
    *(uint32_t *)(self + 0x08) = (uint32_t)(uintptr_t)bg0;
    *(uint32_t *)(self + 0x0c) = (uint32_t)(uintptr_t)bg1;
    *(uint8_t *)(self + 0x50) = saveMode;
    if (page >= 0) *(uint8_t *)(self + 0x51 + page) = saved;
    else           *(uint8_t *)(self + 0x51 + page) = saved;   // -2 -> +0x4f (still in self)
    *(uint32_t *)(fr + 0x00) = nosurf ? 0u : (uint32_t)(uintptr_t)st.buf(7, 8);
    st.ret(st.call<RestoreBlit_t>(self, tg, page));
}

// 0x00503cb0 CAnimatedSprite_RestoreBackground (asm re-read this session):
// thiscall(self,[E+4]=target,[E+8]=page BYTE), RET 8. Reads ONLY (no self
// writes): 0xff exits same as above (0x00503cbf / 0x00503cca);
// mode=[self+0x50]<=0 -> AL=0; bgSaved[page]=[self+EAX+0x51]==0 -> AL=0;
//   [0x005b7fe4]!=0 -> 0x00503ced-0x00503d12 CALL 0x00502220: fastcall
//   ECX=[self+page*4+0x08] (bgSurfaces[page] = SRC surface),
//   EDX=self+(page+3)*0x10 (SRC rect), PUSH 0 flags, PUSH self+(page+1)*0x10
//   (DEST rect), PUSH target (DEST surface); AL=0 (XOR AL,AL 0x00503d0e).
//   ARMED by M145-28 (modes 10-11, pages 0/1 only: a negative page would make
//   the two rect blocks alias [self+0x00..0x0c] (the surface pointers) and
//   bgSurfaces[-1] == [self+0x04], which is not a surface).
// DD: target->vtbl+0x14 Blt(target, &bgDestRect[page], bgSurfaces[page],
// &bgSrcRect[page], 0x1000000, 0); the returned hr -> [0x005b3a50] (0x00503d3b,
// compared via .data; stub returns 0 both sides). AL=0.
// Negative pages are CLEAN here (no aliased stores): bgSaved[-1] == mode byte
// (non-zero), bgSurfaces[-1] == [self+0x04] passed through, -3/-4 read the
// pinned window before self.
typedef uint8_t (__attribute__((thiscall)) *RestoreBg_t)(void *, void *, int32_t);
RE_SELFTEST(0x00503cb0, "CAnimatedSprite_RestoreBackground", 200)
{
    uint8_t *base = (uint8_t *)st.buf(0, 0x120);
    uint8_t *self = base + 0x60;
    st.fill(self, 0x60);
    MockBltFastTarget *tg = (MockBltFastTarget *)st.buf(1, sizeof(MockBltFastTarget));
    st.fill((uint8_t *)tg, sizeof(MockBltFastTarget));
    void **tvt = (void **)st.buf(2, 0x88);
    Sfc_MockVtbl(tvt);
    tvt[0x14 / 4] = (void *)&Stub_bgblt6;
    tg->vtbl = tvt;
    MockBgBltTarget *bg0 = (MockBgBltTarget *)st.buf(3, sizeof(MockBgBltTarget));
    MockBgBltTarget *bg1 = (MockBgBltTarget *)st.buf(4, sizeof(MockBgBltTarget));
    st.fill((uint8_t *)bg0, sizeof(MockBgBltTarget));
    st.fill((uint8_t *)bg1, sizeof(MockBgBltTarget));
    void **bvt = (void **)st.buf(5, 0x88);
    Sfc_MockVtbl(bvt);
    bvt[0x14 / 4] = (void *)&Stub_bgblt6;
    bg0->vtbl = bvt; bg1->vtbl = bvt;
    uint32_t mode = st.range(0, 11);
    int page = 0; uint8_t saveMode = 0; uint8_t saved = 0;
    switch (mode) {
        case 0: case 1: page = (int)st.range(2, 5); saveMode = 0; saved = 0; break;  // 0xff
        case 2:         page = 1; saveMode = 1; saved = 1; break;                    // 0xff
        case 3: case 4: page = (int)st.range(0, 1); saveMode = 0; saved = 1; break;  // mode<=0
        case 5: case 6: page = (int)st.range(0, 1); saveMode = (uint8_t)st.range(1, 2);
                        saved = 0; break;                                            // bgSaved==0
        case 7: case 8: page = (int)st.range(0, 1); saveMode = (uint8_t)st.range(1, 2);
                        saved = 1; break;                                            // Blt
        case 9:         page = -(int)st.range(1, 4); saveMode = (uint8_t)st.range(1, 2);
                        saved = 1; break;   // negative page: read-only, pinned slots
        default:        page = (int)st.range(0, 1); saveMode = (uint8_t)st.range(1, 2);
                        saved = 1; break;   // 10-11: 0x00502220 SOFTWARE restore leg
    }
    *(volatile uint8_t *)0x005b7fe4 = (uint8_t)(mode >= 10 ? 1 : 0);
    *(uint32_t *)(self + 0x08) = (uint32_t)(uintptr_t)bg0;
    *(uint32_t *)(self + 0x0c) = (uint32_t)(uintptr_t)bg1;
    for (int p = -4; p <= 3; ++p)
        *(uint8_t *)(self + 0x51 + p) = (uint8_t)(p == page ? saved
                                     : (p == 0 ? (saveMode >= 1 ? 1 : 0) : 0));
    // careful: [self+0x51-1] == the mode byte cell (+0x50): write mode AFTER
    *(uint8_t *)(self + 0x50) = saveMode;
    if (mode >= 10) {   // bg surface -> target pixels through the 1998 blitter
        Sfc_Setup(st, tg, (uint8_t *)st.buf(6, 4096), (uint8_t *)st.buf(7, 4096));
        // rects LAST: they may clobber bgSaved[-4..-2] (0x4d-0x4f), never the
        // mode byte (0x50) nor bgSaved[page] (0x51/0x52).
        Sfc_EqualRects(st, self, (page + 3) * 0x10, (page + 1) * 0x10);
    }
    st.ret(st.call<RestoreBg_t>(self, tg, page));
    *(volatile uint8_t *)0x005b7fe4 = 0;   // leave g_bSoftwareBlit as the suite expects
}

// 0x00503d50 CAnimatedSprite_BlitIfFrameChanged (asm this session):
// thiscall(self,[E+4]=target,[E+8]=page BYTE,[E+c]=threshold DWORD), RET 0xc.
//   if (int32)[self+0x54] >= threshold+1 -> AL..EAX = 0 (0x00503d7d, NO call).
//   else CALL 0x005039c0 (ECX=self, push page, push target) — BlitWithBackground,
//   arms as its own test; then return self + (MOVSX(page)+1)*0x10
//   (&bgDestRect[page+1], 0x00503d6f-77). Return compared as a self-delta.
typedef uint32_t (__attribute__((thiscall)) *BlitIfChanged_t)(void *, void *, int32_t, int32_t);
RE_SELFTEST(0x00503d50, "CAnimatedSprite_BlitIfFrameChanged", 200)
{
    *(volatile uint8_t *)0x005b7fe4 = 0;
    uint8_t *base = (uint8_t *)st.buf(0, 0x120);
    uint8_t *self = base + 0x60;
    st.fill(self, 0x60);
    MockBltFastTarget *tg = (MockBltFastTarget *)st.buf(1, sizeof(MockBltFastTarget));
    st.fill((uint8_t *)tg, sizeof(MockBltFastTarget));
    void **tvt = (void **)st.buf(2, 8 * sizeof(void *));
    for (int i = 0; i < 8; ++i) tvt[i] = 0;
    tvt[0x1c / 4] = (void *)&Stub_bltfast6;
    tg->vtbl = tvt;
    MockBgBltTarget *bg0 = (MockBgBltTarget *)st.buf(3, sizeof(MockBgBltTarget));
    MockBgBltTarget *bg1 = (MockBgBltTarget *)st.buf(4, sizeof(MockBgBltTarget));
    st.fill((uint8_t *)bg0, sizeof(MockBgBltTarget));
    st.fill((uint8_t *)bg1, sizeof(MockBgBltTarget));
    void **bvt = (void **)st.buf(5, 8 * sizeof(void *));
    for (int i = 0; i < 8; ++i) bvt[i] = 0;
    bvt[0x14 / 4] = (void *)&Stub_bgblt6;
    bg0->vtbl = bvt; bg1->vtbl = bvt;
    uint8_t *fr = (uint8_t *)st.buf(6, 0x3c);
    st.fill(fr, 0x3c);
    for (int i = 0; i < 4; ++i)
        *(int32_t *)(fr + 0x04 + i * 4) = (int32_t)st.range(0, 40);
    uint32_t mode = st.range(0, 7);
    int page = 0; uint8_t saveMode = 0; int nosurf = 0; uint8_t skip = 0;
    switch (mode) {
        case 0: case 1: skip = 1; page = 0; saveMode = 0; nosurf = 0; break;     // count >= thr+1
        case 2: case 3: skip = 0; page = (int)st.range(0, 1); saveMode = 0;
                        nosurf = mode - 2; break;                                 // final off
        case 4: case 5: skip = 0; page = (int)st.range(0, 1); saveMode = (uint8_t)st.range(1, 2);
                        nosurf = 0; break;                                        // save + final
        default:        skip = 0; page = (int)st.range(0, 1); saveMode = (uint8_t)st.range(1, 2);
                        nosurf = (int)st.range(0, 1); break;
    }
    *(uint32_t *)(self + 0x00) = 0;
    *(uint32_t *)(self + 0x04) = (uint32_t)(uintptr_t)fr;
    *(uint32_t *)(self + 0x08) = (uint32_t)(uintptr_t)bg0;
    *(uint32_t *)(self + 0x0c) = (uint32_t)(uintptr_t)bg1;
    *(uint8_t *)(self + 0x50) = saveMode;
    *(uint8_t *)(self + 0x51) = 0; *(uint8_t *)(self + 0x52) = 0;
    *(int32_t *)(self + 0x54) = skip ? (int32_t)st.range(0x7ffffff0, 0x7fffffff)
                                     : (int32_t)st.range(0, 3);
    *(uint32_t *)(fr + 0x00) = nosurf ? 0u : (uint32_t)(uintptr_t)st.buf(7, 8);
    int32_t thr = skip ? (int32_t)st.range(0, 0x7ffffff0) - (int32_t)st.range(0, 3)
                       : (int32_t)st.range(0, 0x7ffffffe);
    if (skip) thr = (int32_t)st.range(0, 0x7ffffff0);   // [self+0x54] big -> JGE taken
    else      thr = (int32_t)st.range(4, 0x7ffffffe);   // small count, big thr -> call
    uint32_t r = st.call<BlitIfChanged_t>(self, tg, page, thr);
    st.ret(r);   // self-based buffers are at equal addrs both sides
}

// ===========================================================================
// M136ab chunk B (session 567): CFogOfWarSpanMap Destruct / Reveal / Serialize.
// 0x005040d0 CFogOfWarSpanMap_Destruct (asm this session): thiscall, RET 0.
//   PUSH ECX; MOV EBX,[ESP+4] (0x005040d2) -> EBX starts as SELF (the
//   deleting-dtor quirk: sprite.cpp:932). If (WORD)[ESI+8] rowCount != 0, for
//   each row walk rows[r]: [ESI+0x14]=cur; per node [ESI+0xc]=cur, next=cur+4;
//   x1==0xffff -> EBX=THAT node (not freed, 0x0050410b), else free (0x00504110).
//   Row loop is UNSIGNED (CMP DI,word / JC). Tail: free(EBX), free([ESI+0x18]
//   rows). So the SELF block is freed exactly when no row contained a 0xffff
//   sentinel; otherwise the LAST sentinel seen is freed instead.
//   Fixture entirely on the game heap (free()s st.buf addresses, and self may
//   itself be freed): no buffer/post-read comparison possible (SmartHeap
//   scribble differs per side); the test pins the ABI (pops/regs/globals,
//   same arm mix both sides) and the heap-churn control block is ignored.
// ===========================================================================
typedef void (__attribute__((thiscall)) *FogDestruct_t)(void *);
RE_SELFTEST(0x005040d0, "CFogOfWarSpanMap_Destruct", 100)
{
    st.ignore(0x0056f920, 0x400);          // SmartHeap control (heavy churn + leaks)
    uint8_t *self = (uint8_t *)crt_malloc(0x1c);
    memset(self, 0, 0x1c);
    uint32_t mode = st.range(0, 3);
    int rc;
    if (mode == 0) {                      // rowCount 0 -> EBX stays self: free(self)+free(rows)
        rc = 0;
        *(uint32_t *)(self + 0x18) = (uint32_t)(uintptr_t)crt_malloc(4);
        *(uint16_t *)(self + 0x08) = 0;
    } else if (mode == 1) {               // ctor lists: sentinel found -> free(sentinel)
        rc = (int)st.range(1, 4);
        RE_FUNC(FogCtorRaw_t, 0x00504010)(self, (uint16_t)rc, (uint16_t)st.range(0, 0xfffe),
                                          (uint16_t)st.range(1, 0xfffe));
    } else if (mode == 2) {               // all rows NULL head -> walk skipped, free(self)
        rc = (int)st.range(1, 4);
        uint32_t *rows = (uint32_t *)crt_malloc((size_t)rc * 4);
        for (int i = 0; i < rc; ++i) rows[i] = 0;
        *(uint32_t *)(self + 0x18) = (uint32_t)(uintptr_t)rows;
        *(uint16_t *)(self + 0x08) = (uint16_t)rc;
    } else {                              // lists WITHOUT sentinel (x1!=0xffff) -> free(self)
        rc = (int)st.range(1, 3);
        uint32_t *rows = (uint32_t *)crt_malloc((size_t)rc * 4);
        for (int i = 0; i < rc; ++i) {
            uint8_t *n = (uint8_t *)crt_malloc(8);
            *(uint16_t *)(n + 0) = (uint16_t)st.range(0, 0xfffe);
            *(uint16_t *)(n + 2) = (uint16_t)st.range(0, 0xfffe);
            *(uint32_t *)(n + 4) = 0;
            rows[i] = (uint32_t)(uintptr_t)n;
        }
        *(uint32_t *)(self + 0x18) = (uint32_t)(uintptr_t)rows;
        *(uint16_t *)(self + 0x08) = (uint16_t)rc;
    }
    st.call<FogDestruct_t>(self);
}

// 0x00504140 CFogOfWarSpanMap_RevealScanlineSpan (asm this session):
// thiscall(self,[E+4]=row,[E+8]=xa,[E+c]=xb), RET 0xc.
//   (uint16)row >= (uint16)rowCount -> return (0x0050414e JNC);
//   unsigned swap so xLo=min, xHi=max (0x0050415c); CMP AX,0x77/MOV EAX,0x77
//   no-op; r=(row&0xffff)*4; cur=[ESI+0x14]=rows[r>>...] wait rows[r]:
//   MOV EAX,[EBP+EAX] with EBP=r*4 -> [ESI+0x14]=rows[r]; NULL -> return.
//   Per node: [ESI+0x10]=node->next; if x1 > xHi (unsigned JA) -> RETURN;
//   if x2 < xLo (JC) -> next; if x1 >= xLo: if x2 > xHi -> node.x1 = xHi+1,
//   RETURN (0x0050425e/0x00504261); else UNLINK (rows[r] head or
//   prev->next walk from the head, 0x005041c2-0x005041eb), free(node),
//   totalSpanCount-- (DEC [ESI] 0x005041fc). Else (x1 < xLo <= x2 <= xHi):
//   node.x2 = xLo-1 (0x00504206). Else (x1 < xLo && x2 > xHi, 0x00504222):
//   new node {xHi+1, old.x2, old.next}; old.x2 = xLo-1; old.next = new;
//   totalSpanCount++ -> then walk continues to the (updated) next.
//   Loop tail: cur = [ESI+0x10].
// Fixture: original ctor (rows+nodes on the game heap) with node {20,100} +
// shared sentinel per row; five overlap arms + swap + row>=rc + NULL head.
// After the call the walk members +0x0c/+0x10/+0x14 can hold FREED/heap ptrs:
// flag-null all three; live chains compared with st_fog_walk_rows.
typedef uint8_t (__attribute__((thiscall)) *FogReveal_t)(void *, int32_t, int32_t, int32_t);
RE_SELFTEST(0x00504140, "CFogOfWarSpanMap_RevealScanlineSpan", 240)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x1c);
    st.fill(self, 0x1c);
    uint16_t rowCount = (uint16_t)st.range(1, 6);
    RE_FUNC(FogCtorRaw_t, 0x00504010)(self, rowCount, 20, 100);   // nodes {20,100}+sentinel
    uint32_t mode = st.range(0, 6);
    int32_t row = 0, xa, xb;
    switch (mode) {
        case 0: row = (int32_t)rowCount + (int32_t)st.range(0, 2); xa = 30; xb = 50; break; // row>=rc
        case 1: xa = 30; xb = 50; break;                          // cut middle -> split right
        case 2: xa = 50; xb = 30; break;                          // swap -> same as case 1
        case 3: xa = 20; xb = 100; break;                         // node fully inside -> remove
        case 4: xa = 10; xb = 150; break;                         // covers all incl sentinel x2? sentinel x1 0xffff > xHi -> return
        case 5: xa = 40; xb = 150; break;                         // shrink right (x2 = xLo-1)
        default: xa = 10; xb = 50; break;                         // x1 = xHi+1 shrink left
    }
    if (mode == 5) { /* handled above */ }
    if (st.range(0, 7) == 0) {            // NULL-head arm: rows[r] = 0
        uint32_t *rows = *(uint32_t **)(self + 0x18);
        if (rows && row < rowCount) row = 0, rows[0] = 0;
    }
    st.call<FogReveal_t>(self, row, xa, xb);
    st_fog_walk_rows(st, self);
    st_fog_null_member(st, self, 0x0c);
    st_fog_null_member(st, self, 0x10);
    st_fog_null_member(st, self, 0x14);
    *(uint8_t **)(self + 0x18) = 0;       // rows (heap pointer)
}

// 0x00504270 CFogOfWarSpanMap_SerializeToNormalizedSpans (asm this session):
// thiscall, RET 0, EAX = the new 0x10 header (heap).
//   floats = new(totalSpanCount*8) (0x0050427c); rows loop is SIGNED against
//   zero-extended AX (0x00504303-0x00504309). Per node pair:
//   sentinel (x1==0xffff) -> -1.0f,-1.0f (0xbf800000 pair, 0x005042b6);
//   else x1/x2 zero-extended WORD -> FILD/FIDIV DWORD [ESI+0x4] (INTEGER
//   divisor, long double) -> one FSTP dword (0x005042cd-0x005042ec;
//   x87expr not needed: no FXCH, straight FILD/FIDIV/FSTP pairs).
//   idx counts EVERY node walked (INC at 0x005042f2), row heads NULL -> skip.
//   Header: new 0x10; [0]=floats ptr, [4]=spanWidth DWORD, [8]=rowCount
//   zero-extended WORD, [0xc]=totalSpanCount (0x00504323-39).
// Comparison: header fields + the float array contents (deterministic, both
// sides) via st.ret; the heap header/data pointers themselves are not
// compared. Fixture via the ORIGINAL ctor.
typedef void *(__attribute__((thiscall)) *FogSerialize_t)(void *);
RE_SELFTEST(0x00504270, "CFogOfWarSpanMap_SerializeToNormalizedSpans", 150)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x1c);
    st.fill(self, 0x1c);
    uint16_t rowCount = (uint16_t)st.range(1, 8);
    uint16_t spanWidth = (uint16_t)st.range(1, 0xfffe);
    RE_FUNC(FogCtorRaw_t, 0x00504010)(self, rowCount, (uint16_t)st.range(0, 0xfffe), spanWidth);
    void *hdr = st.call<FogSerialize_t>(self);
    st.ret((uint32_t)(hdr ? 1u : 0u));
    if (hdr) {
        uint8_t *h = (uint8_t *)hdr;
        uint32_t *data = *(uint32_t **)(h + 0x00);
        st.ret(*(uint32_t *)(h + 0x04));                 // spanWidth DWORD
        st.ret(*(uint32_t *)(h + 0x08));                 // rowCount zero-extended
        uint32_t cnt = *(uint32_t *)(h + 0x0c);
        st.ret(cnt);
        // The float array holds cnt entries of 2 floats (8 B each) = cnt*2 uint32.
        // cnt = totalSpanCount = rowCount*2 here, so cnt*2 <= 32 uint32 = 128 B.
        uint32_t nfloats = cnt * 2u;                     // uint32 words to record
        if (nfloats > 120) nfloats = 120;                // st.ret cap guard
        for (uint32_t i = 0; i < nfloats; ++i) st.ret(data[i]);
    }
}

// ===========================================================================
// M136ab chunk C (session 567): CTooltipBox family.
// 0x00504b20 CTooltipBox_Destruct (asm this session): thiscall, RET 0.
//   EAX=[ESI+0x24]; TEST/JZ 0x00504b37 -> surface==0: NOTHING written (the
//   zeroing at 0x00504b30 is INSIDE the non-zero branch).
//   else MOV ECX,[EAX]; PUSH EAX; CALL [ECX+0x8] (COM Release, RET 4) then
//   [ESI+0x24] = 0. Buffer compared; no free.
// ===========================================================================
typedef void (__attribute__((thiscall)) *TipDestruct_t)(void *);
RE_SELFTEST(0x00504b20, "CTooltipBox_Destruct", 100)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x28);
    st.fill(self, 0x28);
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    void **vtbl = (void **)st.buf(2, 4 * sizeof(void *));
    vtbl[0] = 0; vtbl[1] = 0; vtbl[2] = (void *)&Stub_release4; vtbl[3] = 0;
    *(void **)(surf + 0x00) = vtbl;
    *(void **)(self + 0x24) = st.range(0, 1) ? (void *)surf : 0;  // JZ arm 0x00504b28
    s_relCalls = 0;
    st.call<TipDestruct_t>(self);
    st.ret(s_relCalls);
    if (*(uint32_t *)(self + 0x24) == (uint32_t)(uintptr_t)surf)
        *(uint32_t *)(self + 0x24) = 0;   // arm where surface was 0: fill byte stays,
                                          // both sides identical anyway (no write)
}

// 0x00504710 MeasureTooltipDimensions (asm this session):
// __fastcall-style ECX = text (EBP), EDX = out*1 (saved slot E-0x4),
// [E+4] = out*2, RET 4. The hook body (sprite.cpp:1240) carries the same
// convention, verified by the harness ESP/regs check.
//   EDI/EBX margin = 3 + fontId 0x12 when (WORD)[0x005b75e0] == 0x140,
//   else 5 + 0xc (0x0050471b-0x00504755); maxW ESI = 0x140 - 2*margin.
//   CALL 0x004ff140 (ECX=[0x005b7e50] mgr, PUSH fontId BYTE-in-dword-slot):
//   pinned g_GameMode_5ba2dc=5 skips the id remap; ALL 24 record loaded-flag
//   bytes set to 1 -> cached arm 0x004ffb06 (per st_font.cpp:1032-1077).
//   CALL 0x005008e0 (mgr, PUSH text, PUSH maxW) EAX = wrapped height -> EBP.
//   CMP BP, MOVSX byte [[mgr+0x08]+0x21d]: equal -> CALL 0x00500550 (mgr,
//   text) AX vs maxW: JLE keep AX else EAX=maxW; not equal -> EAX=maxW.
//   Outputs: WORD [EDX] = margin*2 + EAX; WORD [[E+4]] = 2*margin + EBP + (0x005047ae-bf).
// Font-manager fixture = st_font.cpp make_font_mgr (mgr+0x08 -> rec, rec+0x04
// -> 64 stride-0x1c metrics, rec+0x18 (int16)count -1..39) PLUS the 24
// record flag bytes at +0x0c = 1 so SelectAndLoadFont stays cache-only.
// Empty text (text[0]=0) makes the wrapped height 0; rec+0x21d = 0 arms the
// equal branch (0x00500550 call), rec+0x21d != 0 the skip branch.
typedef void (__attribute__((fastcall)) *MeasureTip_t)(void *, void *, void *);
RE_SELFTEST(0x00504710, "MeasureTooltipDimensions", 120)
{
    // SelectAndLoadFont (0x004ffb13 tail) REWRITES mgr+0x08 to
    // mgr + id*0x220 + 0x0c (the selected record), so ALL 24 records must be
    // loaded-flag = 1 AND carry the draw-visible fields (metrics ptr at
    // record+0x10 = rec+0x04, count WORD at record+0x24 = rec+0x18, byte
    // fields record+0x22a..0x22e = rec+0x21a..0x21e per st_font.cpp:902-908).
    // 0x3400: the 24th record's byte fields reach mgr + 23*0x220 + 0x22e =
    // +0x33EE; the st_font 0x3320 size only fits when JUST the +0x0c flags
    // are written for all 24 (their full-field fixture is record 0 only).
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x3400);
    memset(mgr, 0, 0x3400);
    uint8_t *metrics = (uint8_t *)st.buf(1, 96 * 0x1c);
    for (int i = 0; i < 96; ++i) {
        uint32_t *m = (uint32_t *)(metrics + i * 0x1c);
        m[0] = 0;
        m[1] = st.range(0, 100); m[2] = st.range(0, 100);
        m[3] = st.range(2, 12);  m[4] = st.range(4, 14);
        m[5] = 0; m[6] = (uint32_t)((int32_t)st.range(0, 6) - 2);
    }
    int16_t glyphCount = (int16_t)st.range(1, 96);
    int8_t lineH = (int8_t)st.range(8, 14);
    for (int i = 0; i < 24; ++i) {
        uint8_t *r = mgr + i * 0x220;           // record base; rec = r + 0x0c
        r[0x0c] = 1;                            // "loaded" flag (cached arm)
        *(uint32_t *)(r + 0x10) = (uint32_t)(uintptr_t)metrics;  // rec+0x04
        *(int16_t *)(r + 0x24) = glyphCount;    // rec+0x18
        r[0x226] = 32;                          // rec+0x21a first
        r[0x227] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);   // rec+0x21b tracking
        r[0x228] = (uint8_t)(int8_t)st.range(2, 8);    // rec+0x21c space
        r[0x229] = (uint8_t)lineH;              // rec+0x21d line height
        r[0x22a] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);   // rec+0x21e vtracking
    }
    *(uint32_t *)(mgr + 0x08) = (uint32_t)(uintptr_t)(mgr + 0x0c);
    uint8_t *text = (uint8_t *)st.buf(2, 0x40);
    uint32_t mode = st.range(0, 3);             // 0: 1-line (EQUAL arm,
                                                // height=lineH=(int8)rec+0x21d),
                                                // 1: long text (multi-line, NOT
                                                // equal), 2: empty (height 0),
                                                // 3: random fill + terminator
    if (mode == 0)      { text[0] = (uint8_t)st.range(65, 90); text[1] = 0; }
    else if (mode == 1) { for (int i = 0; i < 39; ++i)
                              text[i] = (st.range(0, 3) == 0) ? ' ' : (uint8_t)st.range(65, 90);
                          text[39] = 0; }
    else if (mode == 2) { text[0] = 0; }
    else                { st.fill(text, 0x40); text[st.range(0, 0x1f)] = 0; text[0x3f] = 0; }
    *(volatile uint32_t *)0x005b7e50 = (uint32_t)(uintptr_t)mgr;   // g_pFontManager
    *(volatile uint8_t *)0x005ba2dc = 5;        // SelectAndLoadFont remap skip
    *(volatile uint16_t *)0x005b75e0 = st.range(0, 1) ? 0x140 : 0x1c0; // margins 3/5
    *(volatile uint16_t *)0x005b7834 = 0x1e0;   // height cap for 0x005008e0's wrap
    uint8_t *o1 = (uint8_t *)st.buf(4, 8); st.fill(o1, 8);
    uint8_t *o2 = (uint8_t *)st.buf(5, 8); st.fill(o2, 8);
    // 0x005008e0 (the wrap-height callee) heap-allocates line blocks: the CRT residue
    // cell at 0x0056f920.. takes different values per side (caught under
    // -ControlWord 007f, session 567: "global data differs first at 0056f974
    // (original 1c02000000000000, rebuilt 0801000000000000)"). Documented remedy:
    // ignore that region, never blame the code (the same ignore is used by the sprite
    // heap tests and by st_font.cpp:1187).
    st.ignore(0x0056f920u, 0x400);
    st.call<MeasureTip_t>(text, o1, o2);
}

// RE_SELFTEST_SKIP for CTooltipBox_Ctor 0x005047d0 lives at its body in
// src/game/sprite.cpp: the QuickSurfaceCreate 0x00500bc0 factory chain and the
// rcSurface Blt (surface vtable +0x14) are mockable exactly like st_font.cpp,
// but BOTH depth branches then run an UNBUILT outline-box original that locks
// the surface and writes its frame through the desc pitch + a row-count read
// from the Ctor's own stack slot (E-0x14, filled with the surface pitch by the
// 1998 compiler). Draw8BitOutlineBox 0x00501bf0 stores at bits + pitch*row and
// AVs past any bounded mock bits buffer (fault at 0x00501d2c); 0x00501a00
// (depth != 8) reads its row count from an E+0x14 slot the Ctor does not
// push. These outline-box primitives need a dedicated locked-bits/pitch
// fixture (the font/surface batch owns 0x00501bf0/0x00501a00), so the Ctor is
// not self-testable here. See the RE_SELFTEST_SKIP note in sprite.cpp.
