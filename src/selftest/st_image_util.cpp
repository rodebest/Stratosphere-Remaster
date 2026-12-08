// Differential self-tests for the 16-bit surface conversion/blit code
// (src/game/image_util.cpp). See src/core/selftest.h. T10 chunk 1 (session 123).
#include <windows.h>                  // RECT (4x int32) used by the blit test
#include <string.h>                   // memset (mock vtable setup)
#include "../core/selftest.h"
#include "../game/sprite.h"           // CSpriteSurface (0x3c)
#include "../game/vfs.h"

typedef void (__attribute__((fastcall)) *KeepLow5_t)(uint16_t *, int32_t, int32_t);
// 0x00500d10: ECX=pixels, EDX=columns, [ESP+4]=rows, RET 4. rows<=0 returns
// (0x00500d16 JLE); columns re-tested per row (0x00500d1d TEST EDX); per WORD
// (v & 0x1f) | ((v & 0xffe0) << 1) (0x00500d23-0x00500d39). In-place, forward.
RE_SELFTEST(0x00500d10, "ConvertSurfaceKeepLow5_00500d10", 400)
{
    int32_t cols = (int32_t)st.range(0, 66) - 2; // includes 0 and negative
    int32_t rows = (int32_t)st.range(0, 10) - 2;
    uint16_t *pixels = (uint16_t *)st.buf(0, 64 * 8 * 2);
    st.fill(pixels, 64 * 8 * 2);
    st.call<KeepLow5_t>(pixels, cols, rows);
}

typedef void (__attribute__((fastcall)) *ShiftAll_t)(uint16_t *, int32_t, int32_t);
// 0x00500d50: same prologue/loops as 0x00500d10 (RET 4) but per WORD
// *p = (uint16_t)(*p << 1) (SHL word ptr [ECX],0x1 at 0x00500d61).
RE_SELFTEST(0x00500d50, "ConvertSurfaceShiftAll_00500d50", 400)
{
    int32_t cols = (int32_t)st.range(0, 66) - 2;
    int32_t rows = (int32_t)st.range(0, 10) - 2;
    uint16_t *pixels = (uint16_t *)st.buf(0, 64 * 8 * 2);
    st.fill(pixels, 64 * 8 * 2);
    st.call<ShiftAll_t>(pixels, cols, rows);
}

typedef uint32_t (__attribute__((fastcall)) *Color1555_t)(uint32_t);
// 0x00500d80: fastcall CX=colour1555 (PUSH ECX; MOV [ESP],CX at 0x00500d80-81 keeps
// ECX's high 16 bits), plain RET (c3 at 0x00500dd5). Dispatcher on three fmtSel
// BYTES == 6: [0x005b78c4] (CMP 0x00500d88) -> EAX=(v&0x3ff)|((ECX&0xfffffc00)<<1);
// else [0x005b9a28] (0x00500da7) -> EAX=(v&0x1f)|((ECX&0xffffffe0)<<1) (upper ECX
// bits matter, AND EAX,0x1f at 0x00500dba clears stale EAX bits first); else
// [0x005ba2e0] (0x00500dc3) -> SHL dword [ESP],1, return AX; else return AX of
// the stored word. Bytes are set in the body (reset between sides) so both sides
// take the same branch.
RE_SELFTEST(0x00500d80, "ConvertColor1555ToNative16Bit", 500)
{
    *(volatile uint8_t *)0x005b78c4 = (uint8_t)(st.range(0, 2) ? 6 : st.range(0, 255));
    *(volatile uint8_t *)0x005b9a28 = (uint8_t)(st.range(0, 2) ? 6 : st.range(0, 255));
    *(volatile uint8_t *)0x005ba2e0 = (uint8_t)(st.range(0, 2) ? 6 : st.range(0, 255));
    // Only AX is contractual (rebuild returns uint16_t; every call site does
    // "& 0xffff" or MOV AX) - EAX bits 16..31 are ABI garbage on both sides.
    st.ret((uint16_t)st.call<Color1555_t>(st.rand()));
}

typedef void (__attribute__((fastcall)) *Atlas8_t)(const uint8_t *, const uint8_t *,
                                                  int32_t, int32_t, uint16_t *);
// 0x00500de0: fastcall ECX=index bytes, EDX=RGB24 palette; stack = columns, rows,
// dst (RET 0xc, 0x00500e71). columns/rows are read as WORD via MOVSX
// (0x00500de1 rows-slot [ESP+0xc] first -> that is the 2nd stack arg = rows;
// 0x00500dfe [..+0x10] = columns). dst (3rd stack arg) is loaded into EDI
// (0x00500de8) then its stack slot is zeroed and used as the row counter
// (0x00500df4, 0x00500e52-0x00500e6a: (counter & 0xffff) < (word rows)). Inner:
// 3*idx into palette, dst = ((r&0xf8)<<7)|((g&0xf8)<<2)|(b>>3)
// (0x00500e1c-0x00500e41), column counter wrapped to 0xffff (0x00500e48).
RE_SELFTEST(0x00500de0, "Atlas8To16bpp_00500de0", 400)
{
    int32_t cols = (int32_t)st.range(0, 66) - 2;   // MOVSX'd word
    int32_t rows = (int32_t)st.range(0, 10) - 2;
    uint8_t *idx = (uint8_t *)st.buf(0, 64 * 8);   // read per pixel (0x00500e11)
    st.fill(idx, 64 * 8);
    uint8_t *pal = (uint8_t *)st.buf(1, 768);      // 3 bytes per index 0..255
    st.fill(pal, 768);
    uint16_t *dst = (uint16_t *)st.buf(2, 64 * 8 * 2);
    st.fill(dst, 64 * 8 * 2);
    st.call<Atlas8_t>(idx, pal, cols, rows, dst);
}

// Number of dst elements the 0x00501170/0x00501230 nearest-neighbor walk writes
// (dst[0..nwr-1 CONSECUTIVELY - dstIdx/EBX only ever does INC after a store):
// the model is a line-by-line copy of the loop structure I read from the
// 0x00501170 asm dump (outer gate 0x005011a7, row do-while 0x005011bb/0x00501203,
// srcW-step for-loop with accumX 0x005011c6-0x00501203). The malloc block's
// tail BEYOND nwr is never written (uninitialised SmartHeap garbage -> the
// NONDET of the first run), so the tests compare only this prefix.
static uint32_t st_scale_nwr(int32_t dx, int32_t p1, int32_t p2, int32_t p3)
{
    uint32_t nwr = 0;
    int32_t accy = p3, outer = p1;
    if (outer > 0) {
        do {
            if (accy >= p1) {
                do {
                    int32_t accx = p2;
                    if (dx > 0)
                        for (int32_t i = dx; i > 0; --i) {
                            while (accx >= dx) { ++nwr; accx -= dx; }
                            accx += p2;
                        }
                    accy -= p1;
                } while (accy >= p1);
            }
            accy += p3;
        } while (--outer != 0);
    }
    return nwr;
}

typedef uint8_t *(__attribute__((fastcall)) *Scale8_t)(const uint8_t *,
        int16_t, int16_t, int16_t, int16_t);
// 0x00501170 Scale8BitImageNearest: fastcall ECX=src bytes, DX=srcW (stored as
// WORD at 0x00501188, MOVSX'd back at 0x005011ab), stack srcH (gate 0x005011a7
// JLE -> alloc+return only), dstW, dstH; RET 0xc. dst = SmartHeap malloc
// dstW*dstH (IMUL 0x00501185, CALL 0x005230f0 0x0050118e - the size is NOT
// guarded). Nearest-neighbor walk: outer srcH times (0x005011b4), row emitted
// while accumY >= srcH (0x005011bb/0x00501203), inner loop srcW iterations
// (E-0xc counter 0x005011ca/0x005011f0) accumulating accumX by dstW per step
// (0x005011e4) and copying while accumX >= srcW (0x005011ce-0x005011dd).
// Fixture bound (verified by simulating the asm over the whole range in
// scratch/tmp.py this session): for srcW,srcH in [-1..20] and dstW,dstH in
// [0..19] the copy count never exceeds the malloc size, and every read stays
// inside src[0..srcW*srcH-1]. dstW/dstH are kept NON-negative: a negative word
// makes the IMUL a ~4 GB malloc (huge-fixture hang). The returned pointer is
// heap-valued (different block per side), so only its content is compared
// (st.ret_bytes through it), then it is freed with the shared SmartHeap free
// thunk so the heap is left as found (st_font.cpp:582 pattern).
RE_SELFTEST(0x00501170, "Scale8BitImageNearest", 300)
{
    st.ignore(0x0056f920u, 0x400);                      // heap-residue cell (memory rule)
    uint8_t *src = (uint8_t *)st.buf(0, 21 * 20 + 4);   // covers srcW*srcH <= 400
    st.fill(src, 21 * 20 + 4);
    int16_t srcW = (int16_t)st.range(0, 21) - 1;        // -1..20
    int16_t srcH = (int16_t)st.range(0, 21) - 1;        // -1..20
    int16_t dstW = (int16_t)st.range(0, 20);            // 0..19 (neg = huge malloc)
    int16_t dstH = (int16_t)st.range(0, 20);            // 0..19
    uint8_t *out = st.call<Scale8_t>(src, srcW, srcH, dstW, dstH);
    uint32_t nwr = st_scale_nwr(srcW, srcH, dstW, dstH);  // written prefix (<= 361)
    if (out && nwr > 0)
        st.ret_bytes(out, nwr);                         // the scaled bytes themselves
    if (out) crt_free(out);                             // 0x00523220 bridge, same heap both sides
}

typedef uint16_t *(__attribute__((fastcall)) *Scale16_t)(const uint16_t *,
        int16_t, int16_t, int16_t, int16_t);
// 0x00501230 Scale16BitImageNearest: asm dump read this session - same
// nearest-neighbor walk as 0x00501170 (outer srcH gate 0x0050126b, row loop
// 0x00501276/0x005012d1, inner srcW-step loop with accumX 0x00501294-0x005012be)
// but every load/store is a WORD (MOV BP,[EDI] / MOV [ESI],BP at 0x0050129f-
// 0x005012a4) and the malloc size is dstW*dstH*2 (IMUL 0x0050124a, SHL 1
// 0x0050124d). The per-WORD write bound is the same as the byte bound proven
// by the scratch/tmp.py simulation of 0x00501170 (identical counter arithmetic),
// so the same ranges are memory-safe. src/dst walked with *2 (LEA [EAX+ESI*2]).
RE_SELFTEST(0x00501230, "Scale16BitImageNearest", 300)
{
    st.ignore(0x0056f920u, 0x400);                      // heap-residue cell (memory rule)
    uint8_t *src = (uint8_t *)st.buf(0, 2 * (21 * 20 + 4));
    st.fill(src, 2 * (21 * 20 + 4));
    int16_t srcW = (int16_t)st.range(0, 21) - 1;        // -1..20
    int16_t srcH = (int16_t)st.range(0, 21) - 1;        // -1..20
    int16_t dstW = (int16_t)st.range(0, 16);            // 0..15: 2*nwr <= 450 (ret_bytes cap)
    int16_t dstH = (int16_t)st.range(0, 16);
    uint16_t *out = st.call<Scale16_t>((const uint16_t *)src, srcW, srcH, dstW, dstH);
    uint32_t nwr = st_scale_nwr(srcW, srcH, dstW, dstH);  // WORDS written (consecutive)
    if (out && nwr > 0)
        st.ret_bytes(out, (size_t)(2 * nwr));
    if (out) crt_free(out);
}

// --- 0x00501dd0 DimSurfaceRect50Percent: mock DirectDrawSurface -----------
static uint32_t g_stImgPitch = 32;        // desc +0x10 written by GetDesc/Lock
static uint32_t g_stImgW = 12, g_stImgH = 12;   // DDSURFACEDESC +0xc width / +0x8 height
static uint32_t g_stImgBpp = 16;          // desc +0x54 (added for 0x00502220)
static void *g_stImgPixels = nullptr;     // desc2 +0x24 written by Lock
int32_t __attribute__((stdcall)) StImgSfc_GetDesc(void *, void *desc)
{
    *(uint32_t *)((uint8_t *)desc + 0x08) = g_stImgH;
    *(uint32_t *)((uint8_t *)desc + 0x0c) = g_stImgW;
    *(uint32_t *)((uint8_t *)desc + 0x10) = g_stImgPitch;
    if (*(uint32_t *)desc == 0x6cu)               // 0x00502296 sets size 0x6c;
        *(uint32_t *)((uint8_t *)desc + 0x54) = g_stImgBpp;  // only then is
        // +0x54 inside the caller's desc block (older callers pass smaller)
    return 0;
}
static uint8_t *g_stImgSurfD = nullptr;    // second mock surface (0x00501300)
static void *g_stImgPixelsD = nullptr;     // its pixel buffer; else g_stImgPixels
int32_t __attribute__((stdcall)) StImgSfc_Lock(void *surf, uint32_t, void *desc2,
        uint32_t, uint32_t)
{
    *(uint32_t *)((uint8_t *)desc2 + 0x10) = g_stImgPitch;
    *(void **)((uint8_t *)desc2 + 0x24) =
        (surf == g_stImgSurfD && g_stImgPixelsD) ? g_stImgPixelsD : g_stImgPixels;
    return 0;
}
int32_t __attribute__((stdcall)) StImgSfc_Unlock(void *, uint32_t) { return 0; }

typedef void (__attribute__((fastcall)) *Dim50_t)(void *, RECT *);
// 0x00501dd0: fastcall ECX=surface (vtable at +0), EDX=RECT*, RET 0 (asm dump
// this session). GetSurfaceDesc vtable+0x58 (0x00501df0, stack desc E-0xd8
// with +0x10 = pitch); Lock vtable+0x64 (0x00501e43, stdcall 5 args, stack
// desc E-0x6c: +0x10 pitch, +0x24 lpSurface; [ESP+0x98]=0x6c desc size per
// A917b); Unlock vtable+0x80 (0x00501ea9). Lock's HRESULT is stored to
// [0x005b3a50] unconditionally (0x00501e48); if != 0 the code calls
// NullSub 0x00403f60 then Explore_FatalErrorExit 0x004ad770 (rebuild:
// explore.cpp:3428, fatal) -> the Lock-fail arm would KILL the self-test
// process, so the mock always returns 0 (concrete uncovered arm).
// Dim loop (0x00501e7c-0x00501e9e): height = bottom-top, width = right-left;
// start pixel = lpSurface + ((pitch*top)>>1 + left)*2 bytes (0x00501e60-77),
// row step = (pitch>>1)*2 (0x00501e96-9b); per WORD: v = (v>>1) & mask
// (0x00501e84-90, SI SHR 1 / AND ESI,EBP). mask: byte [0x005b9a28]==6 ->
// 0x7def else 0x7bef (MOV AL 0x00501e0a, SUB AL 6, NEG/SBB/AND/ADD 0x00501e0f-
// 0x00501e25). Fixture pins pitch > 0 and left/top >= 0 so every write stays
// inside the pixel slot; negative width/height take the JLE skips (0x00501e75/
// 0x00501e80) safely. st.buf slots are compared by the harness (pixels change
// in place); the HRESULT global is checked via st.ret.
RE_SELFTEST(0x00501dd0, "DimSurfaceRect50Percent", 300)
{
    // M144-17: 5 and 17 are ODD on purpose. The START pixel is
    // ((pitch*rc->top)>>1 + left)*2 (0x00501e66 IMUL, 0x00501e71 SAR 1) while the
    // ROW STEP is (pitch>>1)*2 (0x00501dff/0x00501e01 pre-shift, 0x00501e96/9b
    // reload), so only an odd pitch paired with an odd top (rc->top is 0..6 here)
    // separates the two - a whole WORD of start offset, visible in the compared
    // pixel slot from row 0 on.
    static const uint32_t kPitches[] = {5, 8, 17, 32, 64};
    g_stImgPitch = kPitches[st.range(0, 4)];
    uint8_t *pixels = (uint8_t *)st.buf(2, 4096);
    st.fill(pixels, 4096);
    g_stImgPixels = pixels;
    uint8_t *vt = (uint8_t *)st.buf(0, 0x84);
    memset(vt, 0, 0x84);
    *(void **)(vt + 0x58) = (void *)&StImgSfc_GetDesc;
    *(void **)(vt + 0x64) = (void *)&StImgSfc_Lock;
    *(void **)(vt + 0x80) = (void *)&StImgSfc_Unlock;
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    *(void **)(surf + 0) = vt;
    RECT *rc = (RECT *)st.buf(3, sizeof(RECT));
    rc->left   = (int32_t)st.range(0, 8);
    rc->top    = (int32_t)st.range(0, 6);
    rc->right  = rc->left   + (int32_t)st.range(0, 42) - 2;   // width -2..40
    rc->bottom = rc->top    + (int32_t)st.range(0, 42) - 2;   // height -2..40
    *(volatile uint8_t *)0x005b9a28 = (uint8_t)(st.range(0, 2) ? 6 : st.range(0, 255));
    *(volatile uint32_t *)0x005b3a50 = 0xDEADBEEF;
    st.call<Dim50_t>(surf, rc);
    st.ret((uint32_t)*(volatile uint32_t *)0x005b3a50);       // 0x00501e48 store
}

typedef void (__attribute__((fastcall)) *Rect16_t)(void *, int32_t, int32_t,
        int32_t, int32_t, uint16_t);
// 0x00502a40 Draw16BitSolidRectClipped: fastcall ECX=surface, EDX=x, stack
// y,w,h,color(WORD), RET 0x10 (asm dump this session). Same DDS mock trio as
// 0x00501dd0: GetDesc 0x58 (0x00502a64; desc1 +0x8 height -> [E-0xdc]? no:
// 0x00502a6a reads desc1+0xc WIDTH -> [E-0xe8], 0x00502a6e reads desc1+0x8
// HEIGHT -> [E-0xdc], 0x00502afe reads desc1+0x10 PITCH), Lock 0x64
// (0x00502a90, lpSurface desc2+0x24 -> EBX at 0x00502abb), Unlock 0x80
// (0x00502b29); hr -> [0x005b3a50] (0x00502a95), fatal arm on hr != 0 NOT
// armed (Explore_FatalErrorExit 0x004ad770). Skip whole draw when h <= 0
// (0x00502ac4 CMP y,y+h JGE -> 0x00502b23) or w <= 0 (0x00502ae4 JGE).
// Per-pixel clip (0x00502aea-afc): 0 < col < width AND 0 < row < height
// (col vs desc+0xc, row vs desc+0x8 - the pair the archive sessions called a
// quirk in the marker fns; here the offsets match the standard ddsd fields).
// Store: WORD [lpSurface + ((pitch>>1)*row + col)*2] = color (0x00502b02-
// 0x00502b09). Fixture pins width/height <= 14 and pitch <= 16 so the index
// stays < 120 WORDs inside the 4096-byte pixel slot.
RE_SELFTEST(0x00502a40, "Draw16BitSolidRectClipped", 300)
{
    static const uint32_t kPitches[] = {2, 4, 8, 16};
    g_stImgPitch = kPitches[st.range(0, 3)];
    g_stImgW = (uint32_t)st.range(0, 14);
    g_stImgH = (uint32_t)st.range(0, 14);
    uint8_t *pixels = (uint8_t *)st.buf(2, 4096);
    st.fill(pixels, 4096);
    g_stImgPixels = pixels;
    uint8_t *vt = (uint8_t *)st.buf(0, 0x84);
    memset(vt, 0, 0x84);
    *(void **)(vt + 0x58) = (void *)&StImgSfc_GetDesc;
    *(void **)(vt + 0x64) = (void *)&StImgSfc_Lock;
    *(void **)(vt + 0x80) = (void *)&StImgSfc_Unlock;
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    *(void **)(surf + 0) = vt;
    int32_t x = (int32_t)st.range(0, 33) - 16;
    int32_t y = (int32_t)st.range(0, 33) - 16;
    int32_t w = (int32_t)st.range(0, 33) - 16;
    int32_t h = (int32_t)st.range(0, 33) - 16;
    uint16_t color = (uint16_t)st.rand();
    *(volatile uint32_t *)0x005b3a50 = 0xDEADBEEF;
    st.call<Rect16_t>(surf, x, y, w, h, color);
    st.ret((uint32_t)*(volatile uint32_t *)0x005b3a50);       // 0x00502a95 store
}

typedef void (__attribute__((fastcall)) *Rect8_t)(void *, int32_t, int32_t,
        int32_t, int32_t, uint32_t);
// 0x00502b40 Draw8BitSolidRectClipped: asm dump this session - byte-for-byte
// the 0x00502a40 shape at 8bpp: color read as a BYTE (MOV BL,[ESP+0x10c] at
// 0x00502bd3), store byte [lpSurface + pitch*row + col] (IMUL 0x00502bfe,
// ADD EBP=desc1+0x10 pitch - NO SAR - MOV [EDX+EAX] at 0x00502c03). Same clip
// 0 < col < desc+0xc, 0 < row < desc+0x8 (0x00502be6-bf8), same h<=0 / w<=0
// skips, same hr global + unarmable fatal arm. pitch <= 16, w/h <= 14 keeps
// the byte index < 222 inside the pixel slot.
RE_SELFTEST(0x00502b40, "Draw8BitSolidRectClipped", 300)
{
    static const uint32_t kPitches[] = {1, 2, 4, 16};
    g_stImgPitch = kPitches[st.range(0, 3)];
    g_stImgW = (uint32_t)st.range(0, 14);
    g_stImgH = (uint32_t)st.range(0, 14);
    uint8_t *pixels = (uint8_t *)st.buf(2, 4096);
    st.fill(pixels, 4096);
    g_stImgPixels = pixels;
    uint8_t *vt = (uint8_t *)st.buf(0, 0x84);
    memset(vt, 0, 0x84);
    *(void **)(vt + 0x58) = (void *)&StImgSfc_GetDesc;
    *(void **)(vt + 0x64) = (void *)&StImgSfc_Lock;
    *(void **)(vt + 0x80) = (void *)&StImgSfc_Unlock;
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    *(void **)(surf + 0) = vt;
    int32_t x = (int32_t)st.range(0, 33) - 16;
    int32_t y = (int32_t)st.range(0, 33) - 16;
    int32_t w = (int32_t)st.range(0, 33) - 16;
    int32_t h = (int32_t)st.range(0, 33) - 16;
    uint32_t color = st.rand();                       // only BL is used
    *(volatile uint32_t *)0x005b3a50 = 0xDEADBEEF;
    st.call<Rect8_t>(surf, x, y, w, h, color);
    st.ret((uint32_t)*(volatile uint32_t *)0x005b3a50);       // 0x00502b93 store
}

typedef void (__attribute__((thiscall)) *ClearDirPtrs_t)(CDaveArchive *);
// 0x005019f0: thiscall, plain RET. XOR EAX,EAX then MOV [ECX+0xe0],EAX and
// MOV [ECX+0xe4],EAX (0x005019f2/0x005019f8) - archive->entries and
// ->currentEntry (same offsets as CDaveArchive in vfs.h) are zeroed; nothing
// else is touched. The buffer comparison checks the whole archive object.
RE_SELFTEST(0x005019f0, "CDaveArchive_ClearDirectoryPointers", 200)
{
    CDaveArchive *ar = (CDaveArchive *)st.buf(0, sizeof(CDaveArchive));
    st.fill(ar, sizeof(CDaveArchive));
    st.call<ClearDirPtrs_t>(ar);
}

typedef void (__attribute__((fastcall)) *Blit16_t)(const RECT *, const uint16_t *,
        uint16_t *, uint16_t, uint32_t, int32_t, int32_t, const void *);
// 0x00502c40: fastcall ECX=RECT*, EDX=src WORDs; stack RET 0x18 (0x00502cda/
// 0x00502d41): [S+4] dst, [S+8] colorKey WORD (CMP CX 0x00502c88/0x00502ca4),
// [S+0xc] flags byte bit0 (TEST CL,1 0x00502c58) = keyed path, [S+0x10] stepX
// (>0 forward, <=0 reverse: 0x00502c77/0x00502c7d), [S+0x14] stepSrcRow (byte
// delta, ADD EDX 0x00502cc3/0x00502d2e), [S+0x18] desc (pitch = dword [desc+0x10],
// 0x00502cc5/0x00502d30). width=right-left, height=bottom-top (0x00502c41-
// 0x00502c56); height<=0 skips everything. Non-keyed stepX>0 = REP MOVSD/MOVSB
// of 2*width bytes (0x00502cf1-0x00502d05). src points mid-buffer so the reverse
// walk (pSrc--, 0x00502cb1/0x00502d16) stays inside slot 1. Non-keyed +
// stepX>0 + width<=0 makes LEA ECX,[EBP+EBP] negative, SHR -> a ~1G-byte
// REP MOVSD (0x00502cf1-0x00502cfe): the original has no width guard there
// and faults; the rebuild's memcpy((size_t)width*2) faults the same way, so
// those cases report "faulted the same way" (6 of 500 seen) and PASS.
RE_SELFTEST(0x00502c40, "Surface_SoftwareBlitScanlines16Bit", 500)
{
    RECT *rc = (RECT *)st.buf(0, sizeof(RECT));
    st.fill(rc, sizeof(RECT));
    rc->right  = rc->left  + (int32_t)st.range(0, 34) - 2;   // width -2..32
    rc->bottom = rc->top   + (int32_t)st.range(0, 10) - 2;   // height -2..8
    uint8_t *srcBase = (uint8_t *)st.buf(1, 2048);
    st.fill(srcBase, 2048);
    uint16_t *src = (uint16_t *)(srcBase + 1024);
    uint16_t *dst = (uint16_t *)st.buf(2, 2048);
    st.fill(dst, 2048);
    uint8_t *descBuf = (uint8_t *)st.buf(3, 0x14);           // stub desc; only +0x10 read
    st.fill(descBuf, 0x14);
    *(int32_t *)(descBuf + 0x10) = (int32_t)st.range(0, 128); // dst pitch bytes
    uint16_t key = (uint16_t)st.range(0, 0xffff);
    if (st.range(0, 1)) key = *src;                          // hit the skip path
    int32_t stepX = st.range(0, 1) ? (int32_t)st.range(1, 64)
                                   : -(int32_t)st.range(0, 64);
    int32_t stepSrcRow = (int32_t)st.range(0, 228) - 100;    // worst stays in slot 1
    st.call<Blit16_t>(rc, src, dst, key, st.rand(), stepX, stepSrcRow, descBuf);
}

typedef CSpriteSurface *(__attribute__((thiscall)) *SprSurfCtor_t)(CSpriteSurface *);
// 0x00502ef0: thiscall, plain RET (c3 at 0x00502f20). MOV EAX,ECX (return self),
// then zero all 15 dwords +0x00..+0x38 (0x00502ef4-0x00502f1d). Object size 0x3c
// (sprite.h). Buffer comparison checks the zeroing; st.ret checks EAX = self.
RE_SELFTEST(0x00502ef0, "CSpriteSurface_Ctor", 200)
{
    CSpriteSurface *self = (CSpriteSurface *)st.buf(0, sizeof(CSpriteSurface));
    st.fill(self, sizeof(CSpriteSurface));
    st.ret(st.call<SprSurfCtor_t>(self));
}

// ---- fake surface for 0x00502580 / 0x005027b0 (session 197, F1 chunk 11) ----
// Both functions take a surface object in ECX and call through its vtable:
// GetDesc CALL [EAX+0x58] (surface, desc, RET 8 at 0x005025a4/0x005027d3),
// Lock CALL [ECX+0x64] (surface, 0, desc, 1, 0, RET 0x14 at 0x0050268b/0x005027fe),
// Unlock CALL [ECX+0x80] (surface, 0, RET 8 at 0x00502776/0x00502909).
// selftest.h lets the body set up what the function reads, so a 4-byte object
// pointing at a static vtable of stdcall stubs is enough: both sides see the
// same stubs at the same addresses, the stubs write identical desc values, and
// the pixel buffer comparison checks what the function drew.
static uint8_t *g_stPix;              // lpSurface returned by the fake Lock
static uint32_t g_stDescH, g_stDescW, g_stDescPitch;   // desc +0x08 / +0x0c / +0x10
static uint32_t g_stDescBpp;                          // desc +0x54 (fill only)

static uint32_t __attribute__((stdcall)) stFakeGetDesc(void *, void *desc)
{
    uint8_t *d = (uint8_t *)desc;                     // caller's local desc, 0x6c
    *(uint32_t *)(d + 0x08) = g_stDescH;
    *(uint32_t *)(d + 0x0c) = g_stDescW;
    *(uint32_t *)(d + 0x10) = g_stDescPitch;
    *(uint32_t *)(d + 0x54) = g_stDescBpp;
    return 0;
}
static uint32_t __attribute__((stdcall)) stFakeLock(void *, uint32_t, void *desc,
                                                    uint32_t, uint32_t)
{
    *(uint8_t **)((uint8_t *)desc + 0x24) = g_stPix;  // lpSurface (0x005026bc/0x0050281b)
    return 0;                                         // success: 0x00502695 JZ skips the error call
}
static uint32_t __attribute__((stdcall)) stFakeUnlock(void *, uint32_t) { return 0; }

// vtable byte offsets: GetDesc +0x58 = index 0x16, Lock +0x64 = index 0x19,
// Unlock +0x80 = index 0x20 (0x58/4 = 22, 0x64/4 = 25, 0x80/4 = 32).
static void *g_stSfcVt[0x21] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    (void *)&stFakeGetDesc, 0,0,
    (void *)&stFakeLock, 0,0,0,0,0,0,
    (void *)&stFakeUnlock,
};

typedef int32_t (__attribute__((fastcall)) *FillRect_t)(void *, const RECT *, uint32_t, uint32_t);
// 0x00502580: fastcall ECX=surface, EDX=rc, [S+4]=color, [S+8]=unused, RET 8.
// bpp slot [ESP+0x10] is only ever 2 or 1 (0x00502650/0x00502663) so `CMP EAX,8`
// at 0x005026ac keeps the byte-replicate branch DEAD and every fill goes through
// the WORD branch with row base lpSurface + top*pitch + left*bytesPerPixel
// (0x00502716-0x0050272b) - A917c fixed src here (was `== 1` live branch with
// left*2). Clamp quirk: top>bottom sets top:=bottom (0x005025c5), no swap.
// Geometry bounded so writes stay inside the 4096-byte buffer: width<=48 ->
// pitch<=96, height<=16 -> top*pitch + width*2 <= 15*96 + 96 < 4096.
// bpp 16 and 8 (and the 0x0050278e bad-bpp path) all take the same WORD branch.
RE_SELFTEST(0x00502580, "SoftwareFillSurfaceRect", 400)
{
    void **obj = (void **)st.buf(0, 4);
    *obj = g_stSfcVt;                                 // stub body below loads the table
    RECT *rc = (RECT *)st.buf(1, sizeof(RECT));
    uint8_t *pix = (uint8_t *)st.buf(2, 4096);
    st.fill(pix, 4096);
    g_stPix = pix;
    g_stDescW = (uint32_t)st.range(1, 48);
    g_stDescH = (uint32_t)st.range(1, 16);
    g_stDescPitch = g_stDescW * 2;
    uint32_t bppPick = st.range(0, 2);
    g_stDescBpp = bppPick == 0 ? 16 : (bppPick == 1 ? 8 : 15);  // 15 -> 0x0050278e path
    rc->left   = (int32_t)st.range(0, 56) - 4;        // crosses 0 and width
    rc->top    = (int32_t)st.range(0, 20) - 4;
    rc->right  = (int32_t)st.range(0, 56) - 4;
    rc->bottom = (int32_t)st.range(0, 20) - 4;
    uint32_t color = st.rand();
    st.ret(st.call<FillRect_t>(obj, rc, color, st.rand()));
}

typedef void (__attribute__((fastcall)) *MarkerFn_t)(void *, int32_t, int32_t, int32_t, uint16_t);
// 0x005027b0: fastcall ECX=surface, EDX=x; [S+4]=y, [S+8]=iconIdx, [S+0xc]=color
// WORD, RET 0xc. Bounds on the ORIGIN: x<width, y<HEIGHT - 0x005027dc reads
// desc+0x08 (height), 0x005027f3 keeps it in a slot that becomes [ESP+0x18]
// after Lock's RET 0x14; A917c fixed src here (it tested y < lPitch10 and an
// in-file comment claimed a pitch-slot quirk - the 0x005027e0 copy of width
// goes into a local slot E0-0xe0, not desc+0x08). White mask from the three
// fmtSel bytes == 6 (0x00502822-0x00502860), randomised here like the
// 0x00500d80 test does. Pass 1 = g_IconDef0 0x56e380, pass 2 = the table at
// 0x56e498: read_memory this session shows entries 0..3 = 0x56e418/38/58/78
// with dx,dy in [-6,6] and mode 0..2 (0x00 entry +0, 0xff ends the run), so
// x,y in [8, w/h+11] and pitchWords>=40 keep every dst inside the 4096 buffer:
// max = (19+6)*50 + (40+6) = 1296 WORDs.
RE_SELFTEST(0x005027b0, "Draw16BitMapMarkerIcon", 400)
{
    void **obj = (void **)st.buf(0, 4);
    *obj = g_stSfcVt;
    uint8_t *pix = (uint8_t *)st.buf(2, 4096);
    st.fill(pix, 4096);
    g_stPix = pix;
    int32_t w = (int32_t)st.range(12, 40), h = (int32_t)st.range(12, 20);
    g_stDescW = (uint32_t)w;
    g_stDescH = (uint32_t)h;                          // the y bound AND the stride slot
    g_stDescPitch = (uint32_t)st.range(80, 100);      // [ESP+0x38] read by neither side
    g_stDescBpp = 16;
    *(volatile uint8_t *)0x005b78c4 = (uint8_t)(st.range(0, 2) ? 6 : st.range(0, 255));
    *(volatile uint8_t *)0x005b9a28 = (uint8_t)(st.range(0, 2) ? 6 : st.range(0, 255));
    *(volatile uint8_t *)0x005ba2e0 = (uint8_t)(st.range(0, 2) ? 6 : st.range(0, 255));
    int32_t x = (int32_t)st.range(8, w + 11);         // in and out of the x<width test
    int32_t y = (int32_t)st.range(8, h + 11);         // in and out of the y<height test
    int32_t idx = (int32_t)st.range(0, 3);
    uint16_t color = (uint16_t)st.rand();
    st.call<MarkerFn_t>(obj, x, y, idx, color);
    st.ret(*(uint16_t *)(g_stPix + 0x800));           // inside the 4096-byte buffer
}


typedef void (__attribute__((fastcall)) *Marker8_t)(void *, int32_t, int32_t, int32_t, uint32_t);
// 0x00502920 Draw8BitMapMarkerIcon: the 8bpp twin of 0x005027b0 (asm dump this
// session). fastcall ECX=surface, EDX=x (ESI); stack y ([E+4]->EDI), iconIdx
// ([E+8]), color BYTE ([E+0xc], MOV CL at 0x005029f6); RET 0xc (0x00502a3c).
// Same DDS mock trio; hr -> [0x005b3a50] at 0x00502973 (fatal arm unarmable,
// CALL 0x004ad770 at 0x00502986). Clip is the ORDINARY one here: 0 < x <
// desc1+0xc width (0x005029b2-4, slot E-0xdc from desc1+0xc at 0x00502948)
// and 0 < y < desc1+0x8 height (0x005029bc-58, slot E-0xe0 from desc1+0x8 at
// 0x0050294c). Per record (3-byte stride, ADD EDX,3 at 0x00502a02): dst BYTE
// [lpSurface + desc1+0x10 pitch*(y+dy) + x + dx] (IMUL 0x005029d4, MOVSX
// dx,dy at 0x005029d5/0x005029c6); style [EDX+2]: 0 -> arg3 color (0x005029f6/
// 8808), 1 -> 1 (0x005029f1), 2 -> 0xff (0x005029ec), >2 -> no write (JNZ
// 0x005029ff at 0x005029eb). Pass 1 walks the built-in run at 0x0056e380
// (MOV EDX,0x56e380 at 0x0050299d), pass 2 reloads EDX = dword[idx*4+0x56e498]
// (MOV EDX,[EDX*4+0x56e498] at 0x00502a1a; Ghidra read_memory THIS session:
// 4 entries 0x56e418/38/58/78 then the "Cannot SafeLock" string at 0x56e4a8,
// record dx,dy in [-6,+3], style 0/1/2, 0xff ends a run). Bounds: x,y in
// [8, w/h+10] => 2 <= x+dx <= 52, 2 <= y+dy <= 32; pitch in [80,99] keeps
// every byte index < 3300 inside the 4096 buffer.
RE_SELFTEST(0x00502920, "Draw8BitMapMarkerIcon", 300)
{
    void **obj = (void **)st.buf(0, 4);
    *obj = g_stSfcVt;
    uint8_t *pix = (uint8_t *)st.buf(2, 4096);
    st.fill(pix, 4096);
    g_stPix = pix;
    int32_t w = (int32_t)st.range(12, 40), h = (int32_t)st.range(12, 20);
    g_stDescW = (uint32_t)w;
    g_stDescH = (uint32_t)h;
    g_stDescPitch = (uint32_t)st.range(80, 99);
    g_stDescBpp = 8;
    int32_t x = (int32_t)st.range(8, w + 11);
    int32_t y = (int32_t)st.range(8, h + 11);
    int32_t idx = (int32_t)st.range(0, 3);
    uint32_t color = st.rand();                       // only CL is used
    *(volatile uint32_t *)0x005b3a50 = 0xDEADBEEF;
    st.call<Marker8_t>(obj, x, y, idx, color);
    st.ret((uint32_t)*(volatile uint32_t *)0x005b3a50);
}

typedef void (__attribute__((fastcall)) *Outline16_t)(void *, int32_t, int32_t,
        int32_t, int32_t, int32_t, uint16_t);
// 0x00501a00 Draw16BitOutlineBox: fastcall ECX=surface, DX=color WORD (SI at
// 0x00501a0b), stack x1([E+4]), y1([E+8]), x2([E+0xc]), y2([E+0x10]),
// thickness WORD([E+0x14] MOVSX 0x00501af8), RET 0x14 (0x00501be5). GetDesc
// 0x58, Lock 0x64 (lpSurface desc2+0x24 at 0x00501add; hr global 0x005b3a50
// 0x00501ac1, unarmable fatal arm CALL 0x004ad770 at 0x00501ad4), Unlock 0x80
// (0x00501bd5). Clamps: x1<0 -> 0 (0x00501a2b-2f), y1<0 -> 0 AND the arg slot
// (0x00501a3a-3e), x2 > desc+0xc -> desc+0xc (0x00501a50-56), y2 > desc+0x8 ->
// that (0x00501a6a-6e), then swap pairs so x1<=x2, y1<=y2 (0x00501a75-0x1a95).
// Draws thick horizontal runs from the top row down and the (y2-thick) row
// (0x00501b16-0x00501b52, run length x2-x1 at 0x00501b2c-2f: BOTH edge
// pointers written per step) and (y2-y1) rows of thick-pixel vertical runs
// at cols x1 and x2-thick (0x00501b92-0x00501bca). Word index =
// (pitch>>1)*row + col (SAR/IMUL/LEA *2 at 0x00501aea-0x00501b07). Fixture:
// descW,H <= 8, x1,y1 can be negative (the two clamp arms), x2,y2 NON-negative
// (a negative x2/y2 would swap the negative value INTO x1/y1 and walk the run
// left of the pixel slot), pitch <= 32 -> max WORD index 16*8+7 = 135 < 4096/2.
RE_SELFTEST(0x00501a00, "Draw16BitOutlineBox", 300)
{
    static const uint32_t kPitches[] = {4, 8, 16, 32};
    g_stImgPitch = kPitches[st.range(0, 3)];
    g_stImgW = (uint32_t)st.range(1, 8);
    g_stImgH = (uint32_t)st.range(1, 8);
    uint8_t *pixels = (uint8_t *)st.buf(2, 4096);
    st.fill(pixels, 4096);
    g_stImgPixels = pixels;
    uint8_t *vt = (uint8_t *)st.buf(0, 0x84);
    memset(vt, 0, 0x84);
    *(void **)(vt + 0x58) = (void *)&StImgSfc_GetDesc;
    *(void **)(vt + 0x64) = (void *)&StImgSfc_Lock;
    *(void **)(vt + 0x80) = (void *)&StImgSfc_Unlock;
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    *(void **)(surf + 0) = vt;
    int32_t x1 = (int32_t)st.range(0, 17) - 4;
    int32_t y1 = (int32_t)st.range(0, 17) - 4;
    int32_t x2 = (int32_t)st.range(0, 13);
    int32_t y2 = (int32_t)st.range(0, 13);
    int32_t thick = (int32_t)st.range(0, 5);
    uint16_t color = (uint16_t)st.rand();
    *(volatile uint32_t *)0x005b3a50 = 0xDEADBEEF;
    st.call<Outline16_t>(surf, x1, y1, x2, y2, thick, color);
    st.ret((uint32_t)*(volatile uint32_t *)0x005b3a50);
}

typedef void (__attribute__((fastcall)) *Outline8_t)(void *, uint8_t, int32_t,
        int32_t, int32_t, int32_t, int32_t);
// 0x00501bf0 Draw8BitOutlineBox: 8bpp twin (asm dump this session). BYTE color
// DL -> stack slot E-0xe5 (0x00501c04, re-read at 0x00501d28 after BL is used
// as a loop counter), byte stores [ptr + col] with pitch = desc1+0x10 straight
// (IMUL 0x00501ce4/0x00501cff, no SAR/LEA*2). Same clamps (x1 0x00501c1e, y1
// writes the ARG SLOT at 0x00501c2f, x2<=desc+0xc 0x00501c4c, y2<=desc+0x8
// 0x00501c64, swaps 0x00501c71-0x1c94), same thick top/bottom runs of
// x2-x1 bytes + (y2-y1) rows of thick-byte vertical runs at cols x1 and
// x2-thick (0x00501d76). hr global + unarmable fatal arm identical.
// M145-33 (review t3_s0737): the fixture used to pass (surf, x1->EDX, stack
// y1,x2,y2,thick,color) - x1 landed in the COLOR byte slot and the random color
// byte (0..255) landed in the THICKNESS stack slot (0x00501d76's vertical-run
// bound), which is what produced the review's "selftest faults" note (negative
// x2-thick up to -255 ran off the pixel slot's guard). Both engines saw the
// same nonsense, so the test passed - but it drew nothing like an outline box.
// Corrected prototype = sprite.cpp:103 RE_FUNC + the RET 0x14 epilogue:
// ECX=surf, EDX=color BYTE, stack x1,y1,x2,y2,thickness. pixels+512 headroom:
// worst offsets are row y2-thick = -5 (pitch 32 -> -165 with col -5) and row
// y1+thick-1 = 12 (384 + 8 col); 4096-512 covers both sides of the slot.
RE_SELFTEST(0x00501bf0, "Draw8BitOutlineBox", 300)
{
    static const uint32_t kPitches[] = {4, 8, 16, 32};
    g_stImgPitch = kPitches[st.range(0, 3)];
    g_stImgW = (uint32_t)st.range(1, 8);
    g_stImgH = (uint32_t)st.range(1, 8);
    uint8_t *pixels = (uint8_t *)st.buf(2, 4096);
    st.fill(pixels, 4096);
    g_stImgPixels = pixels + 512;         // guard headroom for negative offsets
    uint8_t *vt = (uint8_t *)st.buf(0, 0x84);
    memset(vt, 0, 0x84);
    *(void **)(vt + 0x58) = (void *)&StImgSfc_GetDesc;
    *(void **)(vt + 0x64) = (void *)&StImgSfc_Lock;
    *(void **)(vt + 0x80) = (void *)&StImgSfc_Unlock;
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    *(void **)(surf + 0) = vt;
    int32_t x1 = (int32_t)st.range(0, 17) - 4;
    int32_t y1 = (int32_t)st.range(0, 17) - 4;
    int32_t x2 = (int32_t)st.range(0, 13);
    int32_t y2 = (int32_t)st.range(0, 13);
    int32_t thick = (int32_t)st.range(0, 5);
    uint8_t color = (uint8_t)st.rand();
    *(volatile uint32_t *)0x005b3a50 = 0xDEADBEEF;
    st.call<Outline8_t>(surf, color, x1, y1, x2, y2, thick);
    st.ret((uint32_t)*(volatile uint32_t *)0x005b3a50);
}

typedef void (__attribute__((fastcall)) *TintFeather_t)(void *, const RECT *, float);
// 0x00501750 TintSurfaceRectWithFeather (asm dump this session; the rebuild
// at image_util.cpp:640 was H3-rewritten to keep the ramps in 80-bit x87):
// fastcall ECX=surface, EDX=RECT*, stack float maxTint ([E+4], FCOM at
// 0x00501835/0x00501893), RET 4 (0x005019dd). Lock/Unlock via the same mock
// (hr global 0x005b3a50 store 0x005017cf, fatal arm unarmable at 0x005017e2).
// Row start = lpSurface + ((desc+0x10 pitch SAR1)*top + left)*2 (0x005017e7-
// 0x0050180c), row step = (pitch SAR1) SHL 1 = pitch & ~1 (0x005019a1-ac).
// width/height are UNSIGNED loop bounds from right-left / bottom-top (JBE
// gates 0x00501817/0x00501879) -> fixture keeps right>=left, bottom>=top.
// Per pixel: skip when the WORD == 0x3e0 (0x005018c6-8ca), else unpack with
// the engine format globals ([0x005bc4c0] R mask SHR (5ba2e0+5b9a28) bytes,
// [0x005bc4c4] G SHR [0x005ba2e0], blue = low byte AND [0x005bc4c8] BYTE at
// 0x00501907-0c), each truncated to a BYTE before FILD, multiply by the
// 80-bit factor (1.0f - maxTint) (FLD [0x0053da98]/FSUB [E+4] 0x005018f6-0x005018fc),
// three CALL 0x005283d0 __ftol (truncating; same CRT thunk on both sides),
// repack ((((r<<5b9a28)|g)<<5ba2e0)|b) (SHL 0x00501960/0x00501984). Fixture
// pins both fmtSel bytes to 0..5 (SHL counts >= 32 are UB in C vs x86 &31)
// and a fixed mask triple; ramp/clamp arms come from maxTint in
// {0.0, 0.35, 1.0, 1.5} and 0..12-wide rects around the half-ramp.
RE_SELFTEST(0x00501750, "TintSurfaceRectWithFeather", 200)
{
    // M144-17: 7 and 65 are ODD on purpose - the row step is (pitch>>1)*2 =
    // pitch & ~1 (0x005019a9 SAR + 0x005019ac LEA *2), so an odd pitch is the only
    // input that separates that from adding lPitch10 raw; height goes to 12 rows,
    // so a wrong step shows up as a one-byte-per-row drift in the compared pixels.
    static const uint32_t kPitches[] = {4, 7, 16, 65};
    static const float kTints[] = {0.0f, 0.35f, 1.0f, 1.5f};
    g_stImgPitch = kPitches[st.range(0, 3)];
    g_stImgW = 0x7c00u; g_stImgH = 0x03e8u;               // ddsd fields (unused here beyond locks)
    uint8_t *pixels = (uint8_t *)st.buf(2, 4096);
    st.fill(pixels, 4096);
    if (st.range(0, 1)) *(uint16_t *)(pixels + 4) = 0x3e0;  // hit the key-skip arm
    g_stImgPixels = pixels;
    uint8_t *vt = (uint8_t *)st.buf(0, 0x84);
    memset(vt, 0, 0x84);
    *(void **)(vt + 0x58) = (void *)&StImgSfc_GetDesc;
    *(void **)(vt + 0x64) = (void *)&StImgSfc_Lock;
    *(void **)(vt + 0x80) = (void *)&StImgSfc_Unlock;
    uint8_t *surf = (uint8_t *)st.buf(1, 8);
    *(void **)(surf + 0) = vt;
    *(volatile uint32_t *)0x005bc4c0 = 0x7c00u;             // R mask
    *(volatile uint32_t *)0x005bc4c4 = 0x03e0u;             // G mask
    *(volatile uint8_t *)0x005bc4c8 = 0x1f;                 // B mask byte
    *(volatile uint8_t *)0x005b9a28 = (uint8_t)st.range(0, 6);
    *(volatile uint8_t *)0x005ba2e0 = (uint8_t)st.range(0, 6);
    RECT *rc = (RECT *)st.buf(3, sizeof(RECT));
    rc->left   = (int32_t)st.range(0, 4);
    rc->top    = (int32_t)st.range(0, 5);
    rc->right  = rc->left   + (int32_t)st.range(0, 13);     // width 0..12
    rc->bottom = rc->top    + (int32_t)st.range(0, 13);     // height 0..12
    *(volatile uint32_t *)0x005b3a50 = 0xDEADBEEF;
    st.call<TintFeather_t>(surf, rc, kTints[st.range(0, 3)]);
    st.ret((uint32_t)*(volatile uint32_t *)0x005b3a50);
}

typedef void (__attribute__((fastcall)) *BlendFeather_t)(void *, void *,
        const RECT *, float);
// 0x00501300 BlendImageFeatherEdgesOntoSurface (asm dump this session; the
// rebuild at image_util.cpp:474 already carries the H3/A917a corrections, and
// the asm I read matches them: two mock DDS surfaces - GetDesc(dst) 0x00501347,
// GetDesc(src) 0x00501355, Lock(dst) 0x0050139d -> desc E-0x6c (+0x24 dst pix
// via 0x00501420), Lock(src) 0x005013d6 -> desc E-0xd8 (+0x24 via 0x0050140b);
// hr global 0x005b3a50 written by BOTH Locks (0x005013a2/0x005013db, the src
// result wins), fatal arms unarmable (CALL 0x004ad770 0x005013b5/0x005013ee);
// Unlock(dst) 0x00501729 then Unlock(src) 0x00501738. Geometry UNSIGNED from
// the RECT (JBE/JNC/CMP-JC gates quoted in the rebuild comment); alpha ramps
// in x87 registers with 0.02f steps, effAlpha = MAX(alphaX,alphaY) at
// 0x005014f4-0x00501501, blend only when effAlpha > 0 (0x00501512, skip
// otherwise) and dstPx != 0x3e0 (0x00501507 on [EBP] = DEST pixel).
// Channel blend = byte-truncated ftol products summed byte-wide then SHR 1
// (0x005015f2/0x00501646/0x005016ad) - all three CALL 0x005283d0 __ftol.
// Fixture: pitch <= 64, rect left/top >= 0 with width/height 0..13 -> max
// pixel index 32*(5+12)+4+12 = 552 WORDs; alpha ladder {0.0,0.05,0.3,1.0,2.0}
// covers no-blend, one-side, clamped (ramp crosses 0 mid-rect) and full-blend
// (invAlpha < 0) arms; the dst top-left pixel is forced to 0x3e0 when the
// rect is non-empty (key-skip arm).
RE_SELFTEST(0x00501300, "BlendImageFeatherEdgesOntoSurface", 200)
{
    static const uint32_t kPitches[] = {4, 8, 16, 64};
    static const float kAlpha[] = {0.0f, 0.05f, 0.3f, 1.0f, 2.0f};
    g_stImgPitch = kPitches[st.range(0, 3)];
    g_stImgW = 64; g_stImgH = 64;
    uint8_t *pixS = (uint8_t *)st.buf(2, 4096);          // src pixels
    st.fill(pixS, 4096);
    uint8_t *pixD = (uint8_t *)st.buf(5, 4096);          // dst pixels (written)
    st.fill(pixD, 4096);
    uint8_t *vt = (uint8_t *)st.buf(0, 0x84);
    memset(vt, 0, 0x84);
    *(void **)(vt + 0x58) = (void *)&StImgSfc_GetDesc;
    *(void **)(vt + 0x64) = (void *)&StImgSfc_Lock;
    *(void **)(vt + 0x80) = (void *)&StImgSfc_Unlock;
    uint8_t *surfs = (uint8_t *)st.buf(1, 16);
    *(void **)(surfs + 0)  = vt;                          // dst surface (ECX)
    *(void **)(surfs + 8)  = vt;                          // src surface (EDX)
    g_stImgPixels = pixS;                                 // default Lock result (src)
    g_stImgSurfD = surfs;                                 // dst surface (locked first,
    g_stImgPixelsD = pixD;                                // walked/written via [EBP])
    *(volatile uint32_t *)0x005bc4c0 = 0x7c00u;
    *(volatile uint32_t *)0x005bc4c4 = 0x03e0u;
    *(volatile uint8_t *)0x005bc4c8 = 0x1f;
    *(volatile uint8_t *)0x005b9a28 = (uint8_t)st.range(0, 6);
    *(volatile uint8_t *)0x005ba2e0 = (uint8_t)st.range(0, 6);
    RECT *rc = (RECT *)st.buf(3, sizeof(RECT));
    rc->left   = (int32_t)st.range(0, 5);
    rc->top    = (int32_t)st.range(0, 6);
    rc->right  = rc->left   + (int32_t)st.range(0, 14);
    rc->bottom = rc->top    + (int32_t)st.range(0, 14);
    uint32_t widx = (uint32_t)(g_stImgPitch >> 1) * (uint32_t)rc->top
                    + (uint32_t)rc->left;
    if (rc->right > rc->left && rc->bottom > rc->top)
        *(uint16_t *)(pixD + 2 * widx) = 0x3e0;           // first walked pixel
    *(volatile uint32_t *)0x005b3a50 = 0xDEADBEEF;
    st.call<BlendFeather_t>(surfs, surfs + 8, rc, kAlpha[st.range(0, 4)]);
    st.ret((uint32_t)*(volatile uint32_t *)0x005b3a50);
}

typedef int32_t (__attribute__((fastcall)) *BlitSurf_t)(void *, const RECT *,
        void *, const RECT *, uint32_t);
// 0x00502220 Surface_SoftwareBlit (rebuild header read + CALL-site grep this
// session: 0x00502250/0x0050227d NullSub 0x00403f60 mismatch arms, GetDesc
// CALL [EAX+0x58]/[EDX+0x58] at 0x005022ac/0x005022bf, Lock CALL [ECX+0x64]/
// [EAX+0x64] at 0x00502303/0x0050233d (Lock-FAIL arms CALL 0x004ad770 at
// 0x0050231b/0x00502355 = process kill, never armed - mock always returns 0),
// scanline callee CALL 0x00502c40 at 0x00502520 (its own armed test above),
// Unlock CALL [ECX+0x80]/[EDX+0x80] at 0x0050252e/0x00502540). fastcall
// ECX = SOURCE surface, EDX = SOURCE rect, stack dst/dstRect/flags, RET 0xc.
// Arms here: width mismatch -> return 0 (0x00502250, no locks), height
// mismatch -> return 0 (0x0050227d), bad bpp -> return 0 (bpp read at
// 0x005022c2 from the SOURCE GetDesc desc +0x54), then bpp 16 (bytesPerPixel
// 2) and bpp 8 (bytesPerPixel 1 - the original's 8-bit byte path at
// 0x0050240e is DEAD per the rebuild header/Ghidra "unreachable block", so
// both bpp values walk the 16-bit scanline routine). flags bits 1/2/4 feed
// key/mirror/flip (0x005023b1-0x005023e7); the two mock surfaces share one
// pitch via g_stImgPitch, src pixels g_stImgPixels, dst g_stImgPixelsD
// (surf == g_stImgSurfD branch in StImgSfc_Lock). Geometry bounded by
// top/left <= 4, w/h <= 6, pitch 16 -> worst row end 4*16 + 6*16 = 160
// bytes inside the 4096-byte slots. ColorKey 0x3e0 vs 0x7c0 decided by the
// three format-selector bytes (0x005b78c4/0x005b9a28/0x005ba2e0 pinned
// 0..6). Pixel slots are harness-compared after the walk.
RE_SELFTEST(0x00502220, "Surface_SoftwareBlit", 300)
{
    static const uint32_t kPitches[] = {16, 16, 16, 32};
    g_stImgPitch = kPitches[st.range(0, 3)];
    g_stImgW = 12; g_stImgH = 12;
    g_stImgBpp = (st.range(0, 4) == 4) ? 99u : (st.range(0, 1) ? 16u : 8u);
    uint8_t *vt = (uint8_t *)st.buf(0, 0x84);
    memset(vt, 0, 0x84);
    *(void **)(vt + 0x58) = (void *)&StImgSfc_GetDesc;
    *(void **)(vt + 0x64) = (void *)&StImgSfc_Lock;
    *(void **)(vt + 0x80) = (void *)&StImgSfc_Unlock;
    uint8_t *surfs = (uint8_t *)st.buf(1, 16);        // src / dst pair
    *(uint32_t *)(surfs + 0x00) = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)(surfs + 0x08) = (uint32_t)(uintptr_t)vt;
    uint8_t *pixS = (uint8_t *)st.buf(2, 4096);
    uint8_t *pixD = (uint8_t *)st.buf(3, 4096);
    st.fill(pixS, 4096);
    st.fill(pixD, 4096);
    g_stImgPixels = pixS; g_stImgSurfD = surfs + 8; g_stImgPixelsD = pixD;
    RECT *rcS = (RECT *)st.buf(4, sizeof(RECT));
    RECT *rcD = (RECT *)st.buf(5, sizeof(RECT));
    int32_t left = (int32_t)st.range(0, 4), top = (int32_t)st.range(0, 4);
    int32_t w = (int32_t)st.range(0, 6), h = (int32_t)st.range(0, 6);
    rcS->left = left; rcS->top = top; rcS->right = left + w; rcS->bottom = top + h;
    rcD->left = (int32_t)st.range(0, 4); rcD->top = (int32_t)st.range(0, 4);
    uint32_t mism = st.range(0, 3);                   // 0 equal, 1 W, 2 H, 3 both
    rcD->right  = rcD->left + w + ((mism == 1 || mism == 3) ? 1 : 0);
    rcD->bottom = rcD->top  + h + ((mism == 2 || mism == 3) ? 1 : 0);
    *(volatile uint8_t *)0x005b78c4 = (uint8_t)st.range(0, 6);
    *(volatile uint8_t *)0x005b9a28 = (uint8_t)st.range(0, 6);
    *(volatile uint8_t *)0x005ba2e0 = (uint8_t)st.range(0, 6);
    int32_t r = st.call<BlitSurf_t>(surfs, rcS, surfs + 8, rcD, st.rand() & 0xFu);
    st.ret(r == ((mism != 0 || g_stImgBpp == 99u) ? 0 : 1));
}
