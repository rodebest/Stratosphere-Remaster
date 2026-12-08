// Differential self-tests for the DAVE archive / font code (src/game/font.cpp). See src/core/selftest.h.
#include "../core/selftest.h"
#include "../game/vfs.h"
#include "../data/globals.h"

typedef int(__attribute__((fastcall)) * GetHeaderSize_t)(signed char);
RE_SELFTEST(0x004fd520, "CDaveArchive_GetHeaderSizeByChunkType", 300)
{
    signed char type = (signed char)st.range(0, 255);
    st.ret(st.call<GetHeaderSize_t>(type));
}

typedef void(__attribute__((fastcall)) * UnpackChunkHeader_t)(signed char, const uint8_t *, CDaveChunkHeader *);
RE_SELFTEST(0x004fd580, "CDaveArchive_UnpackChunkHeader", 500)
{
    uint8_t *src = (uint8_t *)st.buf(0, 64);
    st.fill(src, 64);
    src[63] = 0;
    if (st.range(0, 1)) {
        // M144-2 arm (fixlog 0x004fd580): a LONG name - no NUL in src[2..45] except one
        // placed at 34..45, so nameLen >= 32 and the asm's name copy
        // (0x004fd6e9-fc: LEA EDX,[EBX+0x2] + REP MOVSD/MOVSB of nameLen+1 bytes) runs
        // over +0x22 redirectIndex and the fields after it. The name is never
        // unterminated: the 1998 scan (0x004fd6d9 REPNE SCASB over its 46-byte frame
        // copy) would then read its own unwritten stack - see the DEVIATION note in
        // font.cpp case 5, not differentially comparable.
        for (int i = 2; i < 46; i++)
            if (src[i] == 0) src[i] = 0x41;
        src[(int)st.range(34, 45)] = 0;
    } else {
        src[st.range(2, 40)] = 0; // type 5 copies a NUL-terminated name from src+2
    }
    CDaveChunkHeader *dst = (CDaveChunkHeader *)st.buf(1, sizeof(CDaveChunkHeader));
    st.fill(dst, sizeof(CDaveChunkHeader)); // the function must zero it first
    signed char type = (signed char)(st.range(0, 3) ? st.range(0, 8) : st.range(0, 255));
    st.call<UnpackChunkHeader_t>(type, src, dst);
}

typedef void(__attribute__((fastcall)) * Convert1555_t)(uint16_t *, int32_t, int32_t);
RE_SELFTEST(0x00500cd0, "ConvertSurface1555To565_R6", 300)
{
    int32_t cols = (int32_t)st.range(0, 66) - 2; // includes 0 and negative counts
    int32_t rows = (int32_t)st.range(0, 10) - 2;
    uint16_t *pixels = (uint16_t *)st.buf(0, 64 * 8 * 2);
    st.fill(pixels, 64 * 8 * 2);
    st.call<Convert1555_t>(pixels, cols, rows);
}

// ---------------------------------------------------------------------------
// T1a (session 86): the DAVE chunk-header cache loader and the font manager.
// ---------------------------------------------------------------------------

typedef uint8_t (__attribute__((thiscall)) *LoadCachedHdr_t)(CDaveArchive *);
// 0x004fda80: currentEntry(+0xe4)->dataBlock(+0x12) is the raw header; [block+1]
// picks the copy size (0x004fda94-0x004fdad8, jump table 0x004fdb10), the bytes go
// to a 0x100-byte frame buffer (SUB ESP,0x100, LEA EDI,[ESP+0xc] 0x004fdae3) and
// UnpackChunkHeader(type=[block+1], that buffer, self+0x8a) runs (PUSH EDX+0x8a +
// CALL 0x004fd580 at 0x004fdaf0-0x004fdafd). AL = 1 on exit (0x004fdb02).
// Only chunkType 1..7: type 0/default copies 0 bytes and the unpack handler would
// then read uninitialised stack, which differs between the two sides. block[2]=0
// terminates the type-5 name copy inside the copied region.
RE_SELFTEST(0x004fda80, "CDaveArchive_LoadCachedChunkHeader", 300)
{
    CDaveArchive *self = (CDaveArchive *)st.buf(0, sizeof(CDaveArchive));
    st.fill(self, sizeof(CDaveArchive));
    CDaveDirEntry *entry = (CDaveDirEntry *)st.buf(1, 0x20);
    st.fill(entry, 0x20);
    uint8_t *block = (uint8_t *)st.buf(2, 0x40);
    st.fill(block, 0x40);
    block[1] = (uint8_t)st.range(1, 7);
    block[2] = 0;                       // name starts at +2 (chunkType 5)
    entry->dataBlock = block;           // +0x12 (0x004fda91 MOV EBX,[EAX+0x12])
    self->currentEntry = entry;         // +0xe4 (0x004fda88)
    st.ret(st.call<LoadCachedHdr_t>(self));
    // self->chunkHeader (+0x8a, ends +0xe0) is compared by the buffer check
}

typedef uint8_t (__attribute__((fastcall)) *FindFontEntry_t)(
        char *, int16_t, CDaveFont *, CDaveArchive *);
// 0x004fe360: ECX = name, DX = (short) index, stack = font then archive, RET 8.
// Name+terminator copied over the front of the font object (0x004fe36c-0x004fe386);
// DX stored as WORD at font+0x22c (0x004fe38a), archive at font+0x232 (0x004fe394).
// DX >= 0: currentEntry = entries[idx] (0x004fe39c-0x004fe3ae). DX < 0: CRC-32 of
// the stored name (table 0x0056de50, no final inversion, 0x004fe3e8-0x004fe409),
// linear scan of count DWORD @archive+0x86 (0x004fe40b) comparing nameHash at
// entry+0x2 (0x004fe429); no-match leaves i = -1 or one-past-count (0x004fe43f).
// fontDirEntry = currentEntry at font+0x22e (0x004fe46b). AL = 1.
// M144-3: the scan counter is only ever OBSERVED through its low 16 bits
// (0x004fe438 MOVSX EAX,CX + CMP/JL, 0x004fe442 TEST CX,CX, 0x004fe447 MOVSX), so
// count 32768 keeps scanning with a NEGATIVE index. One arm in six builds a
// 32769-entry table, count = 32768 and a hash match at entry 32768: the scan
// walks past the 32767 bound, matches at 32768, and re-derives
// currentEntry = entries[(int16)0x8000] = entries - 32768*0x1e (0x004fe442-54,
// stored into fontDirEntry, never dereferenced). Only reachable with the
// mirrored 16-bit observation; the old int32 counter stopped at the bound.
RE_SELFTEST(0x004fe360, "CDaveFont_FindFontEntryByNameOrIndex", 300)
{
    char *name = (char *)st.buf(0, 0x28);
    st.fill(name, 0x28);
    name[st.range(0, 0x1f)] = 0;        // NUL-terminate, strlen <= 0x1f < 0x2a
    CDaveFont *font = (CDaveFont *)st.buf(1, sizeof(CDaveFont));
    st.fill(font, sizeof(CDaveFont));
    CDaveArchive *ar = (CDaveArchive *)st.buf(2, sizeof(CDaveArchive));
    st.fill(ar, sizeof(CDaveArchive));
    uint32_t wrapArm = st.range(0, 5);  // 0 = the 16-bit-wrap arm (M144-3)
    uint32_t tblSize = (wrapArm == 0) ? 32769u * 0x1eu : 8u * 0x1eu;
    CDaveDirEntry *tbl = (CDaveDirEntry *)st.buf(3, tblSize);
    st.fill(tbl, tblSize);
    DAVE_COUNT_DWORD(ar) = (wrapArm == 0) ? 32768 : (int32_t)st.range(0, 6); // DWORD at 0x004fe40b
    ar->entries = tbl;                  // +0xe0 (0x004fe39f / 0x004fe411)
    { // the scan compares against the CRC of the COPIED name (self->name), but
      // the copy is verbatim, so hashing `name` here gives the same value.
        uint32_t crc = 0xFFFFFFFF;
        for (const unsigned char *p = (const unsigned char *)name; *p; ++p)
            crc = (crc >> 8) ^ g_daveCrc32Table[(uint8_t)((crc ^ *p) & 0xff)];
        if (wrapArm == 0) tbl[32768].nameHash = crc;   // first match at index 32768
        else if (st.range(0, 1)) {                     // make one entry hash-match (50%)
            int32_t cnt = DAVE_COUNT_DWORD(ar);
            if (cnt > 0) tbl[(int32_t)st.range(0, (uint32_t)cnt - 1)].nameHash = crc;
        }
    }
    int16_t idx = (wrapArm == 0) ? (int16_t)-1
            : (int16_t)(st.range(0, 2) ? (int16_t)st.range(0, 7) : (int16_t)-1);
    st.ret(st.call<FindFontEntry_t>(name, idx, font, ar));
}

typedef void *(__attribute__((thiscall)) *FontMgrCtor_t)(void *);
// 0x004ff0c0: thiscall, returns self (MOV EAX,ECX 0x004ff0c0). 24 slots at
// self+0x10 step 0x220 zero byte -4/+0/+4 (0x004ff0ce-0x004ff0d3, LEA EDX,[EAX+0x10]
// + ADD EDX,0x220); dwords +0x3310/+0x3314, byte +0x2 = 0, byte +0x1 = 0x20
// (0x004ff0df-0x004ff0ef). Everything else keeps its (random) bytes.
RE_SELFTEST(0x004ff0c0, "CFontManager_Construct", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3318); // last write byte: +0x3317
    st.fill(self, 0x3318);
    st.ret(st.call<FontMgrCtor_t>(self));
}

// Build a fake font manager: self+0x08 -> the 0x220-byte font record (rec),
// rec+0x04 -> 64 stride-0x1c glyph metrics, text at slot 3 (terminated within
// 0x20 bytes). Offsets as read by 0x00500550/0x005005d0/0x00500630/0x00500690:
// rec+0x04 metrics ptr, rec+0x18 count (int16), rec+0x21a first (uint8),
// rec+0x21b tracking (int8), rec+0x21c space width (int8). count in -1..39 so
// (int8)ch is at most 39 entries into the array; first/count are random bytes
// except rec+0x18.
static void make_font_mgr(re_st_ctx &st, void **selfOut, void **textOut)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x10);
    st.fill(self, 0x10);
    uint8_t *rec = (uint8_t *)st.buf(1, 0x220);
    st.fill(rec, 0x220);
    uint8_t *metrics = (uint8_t *)st.buf(2, 64 * 0x1c);
    st.fill(metrics, 64 * 0x1c);
    uint8_t *text = (uint8_t *)st.buf(3, 0x40);
    st.fill(text, 0x40);
    *(uint32_t *)(self + 0x08) = (uint32_t)(uintptr_t)rec;     // fontRec()
    *(uint32_t *)(rec + 0x04) = (uint32_t)(uintptr_t)metrics;  // 0x005005a4 [ESI+4]
    *(int16_t *)(rec + 0x18) = (int16_t)((int32_t)st.range(0, 40) - 1); // 0x00500591
    text[st.range(0, 0x1f)] = 0;
    text[0x3f] = 0;
    *selfOut = self;
    *textOut = text;
}

typedef int32_t (__attribute__((thiscall)) *StrWidth_t)(void *, const char *);
// 0x00500550: ECX = self, stack string, RET 4; NULL -> 0 (0x00500557). ' ' ->
// (int8)rec+0x21c; in-range -> metrics[ci-first].width as DWORD + (int8)rec+0x21b;
// out of range -> nothing. ch sign-extended, first zero-extended (0x00500582/80).
RE_SELFTEST(0x00500550, "CFontManager_GetStringWidth", 300)
{
    void *self; const char *text;
    make_font_mgr(st, &self, (void **)&text);
    st.ret(st.call<StrWidth_t>(self, text));
}

// 0x005005d0: same object; NULL -> 0; NO space case; keeps max of
// metrics[...].height + metrics[...].offsetY (both DWORD, 0x00500614-0x0050061a),
// strictly-greater update only (JLE 0x0050061e), so all-negative glyphs -> 0.
RE_SELFTEST(0x005005d0, "CFontManager_GetStringMaxHeight", 300)
{
    void *self; const char *text;
    make_font_mgr(st, &self, (void **)&text);
    st.ret(st.call<StrWidth_t>(self, text));
}

typedef int32_t (__attribute__((thiscall)) *CharWidth_t)(void *, const char *);
// 0x00500630: ECX = self, stack = POINTER to the character (0x00500630 MOV
// EAX,[ESP+4], byte read 0x0050063d), RET 4. NULL -> returns the NULL argument.
// ' ' or out-of-range -> (int8)rec+0x21c (0x00500643-0x0050064e / 0x00500683);
// in-range -> metrics[ci-first].width DWORD (0x0050067c).
RE_SELFTEST(0x00500630, "CFontManager_GetCharWidth", 300)
{
    void *self; const char *text;
    make_font_mgr(st, &self, (void **)&text);
    st.ret(st.call<CharWidth_t>(self, text));
}

typedef int32_t (__attribute__((thiscall)) *SubstrWidth_t)(
        void *, const char *, int32_t, int32_t);
// 0x00500690: ECX = self; stack: text, base DWORD (0x005006a5), maxChars WORD
// (0x005006bd), RET 0xc. Contributions are 16-bit sums added to EAX with the
// rec/metrics pointer kept in EDX's upper half - the rebuild reproduces this
// (see font.cpp comment), so the full int32 return is compared. NULL text is
// avoided: the original leaves EAX's upper half as the caller left it (0x00500699
// writes only AX), which a C rebuild cannot reproduce.
RE_SELFTEST(0x00500690, "CFontManager_GetSubstringWidth", 300)
{
    void *self; const char *text;
    make_font_mgr(st, &self, (void **)&text);
    int32_t base = (int32_t)st.rand();
    int32_t maxChars = (int32_t)st.range(0, 0x30);
    st.ret(st.call<SubstrWidth_t>(self, text, base, maxChars));
}

// Globals read/written by 0x00500b00 (font.cpp #defines the same addresses):
// gates [0x005fe240] and [0x005fe364] (0x00500b00-0x00500b12), page count byte
// [0x005b7bd4] (0x00500b18) and the page counter byte [0x005bc4d4] (read
// 0x00500b1e, written 0x00500b2d). Not in globals.h yet (font D task pending).
#ifndef g_unk_5fe240
#endif
#ifndef g_unk_5fe364
#endif
#ifndef g_nDrawPage_5b7bd4
#endif
#ifndef g_nBlitPage_5bc4d4
#endif
// 0x00500b00: __cdecl, no args. next = 0 unless both gates are non-zero and
// cur != (pages-1 in 32-bit: pages==0 -> 0xffffffff, never equal); then next =
// 8-bit INC of cur (0x00500b29/0x00500b2b wraps at 256). Plain RET.
RE_SELFTEST(0x00500b00, "AdvanceBackbufferPageIndex", 600)
{
    g_unk_5fe240 = st.range(0, 3) ? (int32_t)(0x400000 + st.rand()) : 0;
    g_unk_5fe364 = st.range(0, 3) ? (int32_t)st.rand() : 0;
    g_nDrawPage_5b7bd4 = (uint8_t)st.rand();
    g_nBlitPage_5bc4d4 = (uint8_t)st.rand();
    st.call<void (__cdecl *)(void)>();
    st.ret(g_nBlitPage_5bc4d4); // also covered by the .data compare
}

// ---------------------------------------------------------------------------
// F1 chunk 6 (session 192): 0x004fe690 CDaveArchive_DecompressImageChunk.
// fastcall ECX = header, EDX = dst, one stack arg = src, RET 4 (0x004fe6f7
// c20400).  bppBytes = (MOVSX bpp + (bpp<0?7:0)) SAR 3 and total = dataSize *
// (int32)(int8)bppBytes (0x004fe69b-0x004fe6b0: MOVSX/CDQ/AND 7/ADD/SAR/MOVSX
// EDX,AL/IMUL - negative bpp gives a NEGATIVE total).  bpp 8/16/24 are the
// only modes that copy (mode 0 total <= 1800 bytes); the RLE streams cover
// >= 700 dst bytes (dataSize <= 600), so the loops terminate inside the
// buffers.  dst/src buffers are compared automatically.
// M145-13 (session 592), row t3_s0167 TRUE: mode/bpp were sampled uniformly
// 0..255 (mode 4 forced to 1), so case 0's memcpy hit ~1.8% of the 400 cases
// and cases 2/3's RLE loops ~0.6% each, case 4 (LZSS) never. Now mode is a
// ladder {0,1,2,3,4} in 5/6 of the cases (1/6 stays random 0..255 for the
// default arm's odd bytes) and bpp is {8,16,24,random} evenly - so memcpy,
// both RLE loops, the bpp-16/24 "return 0" legs and the LZSS CALL 0x004fe8d0
// (rebuilt + hooked, font.cpp:857; its own 400-case green test proves random
// streams stay in the 0xfff-masked ring, st_font.cpp:899-914) all run in
// ~1/6..1/2 of the cases. The LZSS ring malloc needs the session-340
// SmartHeap ignore (as in the 0x004fe8d0 body).
// ---------------------------------------------------------------------------
typedef uint32_t (__attribute__((fastcall)) *DecompressImage_t)(
        CDaveChunkHeader *, uint8_t *, const uint8_t *);
RE_SELFTEST(0x004fe690, "CDaveArchive_DecompressImageChunk", 400)
{
    CDaveChunkHeader *hdr = (CDaveChunkHeader *)st.buf(0, 0x60);
    st.fill(hdr, 0x60);
    uint32_t mm = st.range(0, 5);
    uint8_t mode = (uint8_t)(mm < 5 ? mm : st.range(0, 255));   // 0..4 ladder + random
    hdr->flags = mode;
    uint32_t bb = st.range(0, 3);
    hdr->bpp = (uint8_t)(bb == 3 ? st.range(0, 255) : 8 * (bb + 1));
    hdr->dataSize = (uint32_t)st.range(0, 600);
    uint8_t *dst = (uint8_t *)st.buf(1, 0x800);
    uint8_t *src = (uint8_t *)st.buf(2, 0x800);
    if (mode == 2 || mode == 3) {
        uint8_t *s = src;
        int covered = 0;
        while (covered < 700) {
            uint32_t k = st.range(1, 64);
            if (mode == 2) {                        // [ctl] (payload|1 byte)
                if (st.range(0, 1)) {
                    *s++ = (uint8_t)(0x80 | k);     // literal run of k bytes
                    for (uint32_t j = 0; j < k; ++j) *s++ = (uint8_t)st.rand();
                } else {
                    *s++ = (uint8_t)k;              // repeat next byte k times
                    *s++ = (uint8_t)st.rand();
                }
                covered += (int)k;
            } else {                                // [count][skip] skipbytes [val]
                uint32_t skip = st.range(0, 4);
                *s++ = (uint8_t)k;
                *s++ = (uint8_t)skip;
                for (uint32_t j = 0; j < skip; ++j) *s++ = (uint8_t)st.rand();
                if (st.range(0, 1)) {
                    *s++ = 0x80;                    // literal run
                    for (uint32_t j = 0; j < k; ++j) *s++ = (uint8_t)st.rand();
                } else {
                    *s++ = (uint8_t)st.rand();      // repeat run
                }
                covered += (int)(skip + k);
            }
        }
    }
    if (mode == 4)
        st.ignore(0x0056f930, 0x500);   // LZSS ring malloc/frees (session-340 recipe)
    st.ret(st.call<DecompressImage_t>(hdr, dst, src));
}

// ---------------------------------------------------------------------------
// M138d (session 452): the DAVE chunk loaders. Every offset below was read from
// the asm THIS session (asm.py dumps of 0x004fe480, 0x004fdb30, 0x004fdf30,
// 0x004fe0a0, 0x004fe620, 0x004fe240, 0x004fe8d0). The raw on-disk header blocks
// used for the cached entries are always chunkType 1..7 with a NUL at byte +2:
// type 0 / default copies ZERO bytes into a stack frame and UnpackChunkHeader
// would then parse uninitialized stack (same rule the passing 0x004fda80 test
// follows); type 5 strlen-scans its 0x2e-byte stack copy (NUL at +2 ends it).
// ---------------------------------------------------------------------------

// Mock for 0x004fe480/0x004fdb30: entries[0] is either a direct cached entry
// (dataBlock != 0, GetOrLoad unpacks dataBlock+0x01.. into archive+0x8a and
// returns entry+0x16) or a 0x0a sub-chunk entry: +0x00 WORD == 0xa, +0x06
// (int16) parent index, +0xe (WORD) sub-chunk index (0x004fdb4c MOV DI,[EAX+0xe]).
// The parent must be cached (dataBlock != 0, else 0x004fdb72 recurses to the
// disk path); its header block type 6 puts the sub-chunk count at block+0x14 ->
// archive+0xd8 (chunkHeader.unk_4e, read at 0x004fdb87), and the descriptor
// table sits at parent.payloadPtr + payloadSize - count*18 + subIdx*18
// (0x004fdb97-0x004fdbaa). LoadChunkFromDisk returns parent.payloadPtr
// (0x004fdbc6-0x004fdbc1).
static void setup_dave_sub(re_st_ctx &st, int tblSlot, uint8_t *archRaw,
                           int subCount, uint32_t payloadSize)
{
    uint8_t *table = (uint8_t *)st.buf(tblSlot, 3 * 0x1e);
    memset(table, 0, 3 * 0x1e);
    ((CDaveArchive *)archRaw)->entries = (CDaveDirEntry *)table;
    uint8_t *e0 = table;
    uint8_t *e1 = table + 0x1e;
    *(uint16_t *)(e0 + 0x00) = 0x0a;
    *(int16_t *)(e0 + 0x06) = 1;                     // parent index
    uint8_t *parHdr = (uint8_t *)st.buf(tblSlot + 1, 0x40);
    st.fill(parHdr, 0x40);
    parHdr[0] = (uint8_t)st.range(0, 255);
    parHdr[1] = 6;                                   // type 6 -> subCount at +0x14
    parHdr[0x14] = (uint8_t)subCount;
    parHdr[0x15] = 0;
    *(uint32_t *)(e1 + 0x0a) = payloadSize;
    *(void **)(e1 + 0x12) = parHdr;
    uint8_t *parPayload = (uint8_t *)st.buf(tblSlot + 2, 0x280);
    st.fill(parPayload, 0x280);
    *(void **)(e1 + 0x16) = parPayload;
    *(int32_t *)(e1 + 0x1a) = (int32_t)st.range(0, 5); // freeGate != -1
}

typedef void *(__attribute__((fastcall)) *GetOrLoadChunkData_t)(
        int16_t, CDaveArchive *);
// 0x004fe480: fastcall CX = chunkIdx, EDX = self, RET 0. self+0xe4 =
// entries + idx*0x1e (0x004fe48f-0x004fe49b); dataBlock(+0x12) != 0 -> unpack
// copy path (0x004fe4c9-0x004fe537), == 0 -> CALL 0x004fdb30 and store EAX to
// +0x16 (0x004fe4af-0x004fe4b5); returns entry->payloadPtr (0x004fe544).
RE_SELFTEST(0x004fe480, "CDaveArchive_GetOrLoadChunkData", 300)
{
    uint8_t *archRaw = (uint8_t *)st.buf(0, 0x140);
    memset(archRaw, 0, 0x140);
    CDaveArchive *ar = (CDaveArchive *)archRaw;
    uint8_t *table = (uint8_t *)st.buf(1, 3 * 0x1e);
    memset(table, 0, 3 * 0x1e);
    ar->entries = (CDaveDirEntry *)table;

    int subCount = (int)st.range(1, 2);
    uint32_t payloadSize = 0x242;
    if (st.range(0, 1)) {
        // direct cached entry: header block type 1..7, NUL at +2 (type 5 scan)
        uint8_t *blk = (uint8_t *)st.buf(2, 0x40);
        st.fill(blk, 0x40);
        blk[1] = (uint8_t)st.range(1, 7);
        blk[2] = 0;
        *(void **)(table + 0x12) = blk;
        *(void **)(table + 0x16) = st.buf(3, 0x100);
    } else {
        // 0x0a sub-chunk with cached type-6 parent (path of 0x004fdb30 below)
        setup_dave_sub(st, 1, archRaw, subCount, payloadSize);
        uint8_t *parPayload = *(uint8_t **)(table + 0x1e + 0x16);
        int subIdx = (int)st.range(0, (uint32_t)subCount - 1);
        *(uint16_t *)(table + 0x0e) = (uint16_t)subIdx;
        uint32_t desc = payloadSize - (uint32_t)subCount * 18 + (uint32_t)subIdx * 18;
        parPayload[desc + 2] = 0;                    // end any type-5 name scan
    }
    st.ret(st.call<GetOrLoadChunkData_t>((int16_t)0, ar));
}

// ---------------------------------------------------------------------------
// M135i (session 510): the 0x004fdb30 DISK arm needs no real file, only the
// shared .DAV globals. daveGetSharedFile (0x004fdbda-0x004fdce4) compares the
// archive path (+0x00) with g_daveGlobalPath (0x005efa38) and g_daveGlobalMode
// (0x005efb40) with "rb" (g_StrModeRb_5414a4); when both match it takes
// 0x004fdc4d (PUSH 0, PUSH 0, CALL [vtable+0x10] on g_daveFileHandle 0x005efa34
// with NO NULL check) and returns that handle, so VFS_Open is never reached.
// The handle only ever needs two vtable slots, both proven from the 0x004fdb30
// dump: Seek = +0x10 (ECX = this, two pushed args, callee pops = RET 8) and
// Read = +0x20 (ECX = this, three pushed args buf/count/size, RET 0xc).
// VFS_NotifyRead 0x004de290 walks g_VFSReadListeners_5e94d8 - 4 slots, all zero
// at image start-up (Ghidra read_memory THIS session) - so it is a no-op.
// For the strings-differ arm g_pFileManager_5eaec0 is 0 at start-up (same
// read_memory), which would fault inside VFS_Open; a mock manager supplies
// vtable slot +0x14 = openFile4 (0x004dbcf0 dump THIS session: ECX = this, four
// pushed args, RET 0x10) and returns 0, and 0x004dbd14 JZ skips the observer
// list when the open fails, so the whole 0x004fdc66-0x004fdcef chain (ending in
// the NULL return) runs without faulting. The close arm 0x004fdc6f is left
// alone: VFS_Close 0x004dbd80 walks the manager's embedded observer list at
// manager+0x04 (0x004dbd87 LEA EAX,[ECX+0x4]), which is not mockable with
// st.buf (Q64).
// Heap rule for the arms that DO allocate (0x004fde7f CALL 0x005230f0, the same
// crt_malloc): the block is recorded through derived values only (content, the
// payload-dataBlock delta, "ret == payloadPtr"), then the body frees it and
// zeroes both entries' fields, so every case leaves the heap as it found it and
// both sides see one identical allocation sequence.
// ---------------------------------------------------------------------------
namespace {

struct MockVfsFile { void *vtable; const uint8_t *data; int32_t len; int32_t pos; };

int32_t __attribute__((thiscall)) MockVfs_Seek(void *self, int32_t off, int32_t whence)
{
    MockVfsFile *f = (MockVfsFile *)self;
    int32_t p = (whence == 1) ? f->pos + off : ((whence == 2) ? f->len + off : off);
    f->pos = (p < 0) ? 0 : p;
    return 0;
}
int32_t __attribute__((thiscall)) MockVfs_Read(void *self, uint8_t *dst, int32_t count, int32_t size)
{
    MockVfsFile *f = (MockVfsFile *)self;
    int32_t n = count * size;
    for (int32_t i = 0; i < n; ++i)
        dst[i] = (f->pos + i < f->len) ? f->data[f->pos + i] : (uint8_t)0;
    f->pos += n;
    return size;
}
void * __attribute__((thiscall)) MockMgr_OpenFile4(void *, void *, void *, void *, void *)
{
    return nullptr;                                   // the open always fails
}

void putz(char *d, const char *s) { while ((*d++ = *s++) != 0) {} }

// slots 2 (object) and 3 (vtable) are reserved for the mock file
MockVfsFile *make_mock_vfs(re_st_ctx &st, const uint8_t *data, int32_t len)
{
    void **vt = (void **)st.buf(3, 0x28);
    memset(vt, 0, 0x28);
    vt[0x10 / 4] = (void *)&MockVfs_Seek;
    vt[0x20 / 4] = (void *)&MockVfs_Read;
    MockVfsFile *f = (MockVfsFile *)st.buf(2, sizeof(MockVfsFile));
    memset(f, 0, sizeof(MockVfsFile));
    f->vtable = vt; f->data = data; f->len = len; f->pos = -1;
    return f;
}

// the on-file chunk header for type t at file offset F: byte +0 = record kind,
// byte +1 = chunk type (0x004fdd38 reads it back as the type byte). Type 5 needs
// a NUL at +2 (its name strlen runs on the stack copy) and type 6 carries the
// sub-chunk descriptor count at +0x14 (archive+0xd8, 0x004fdb87).
void dave_put_hdr(uint8_t *mfile, uint32_t F, uint8_t t, int subCount)
{
    mfile[F] = 0x11;
    mfile[F + 1] = t;
    if (t == 5) mfile[F + 2] = 0;
    if (t == 6) { mfile[F + 0x14] = (uint8_t)subCount; mfile[F + 0x15] = 0; }
}

} // namespace

typedef void *(__attribute__((thiscall)) *LoadChunkFromDisk_t)(CDaveArchive *);
// 0x004fdb30: thiscall ECX = self, RET 0; returns the payloadPtr of the entry
// the cursor ENDS on (the sub-chunk parent or the redirect target, not the entry
// it started from). Arms covered (all addresses from the 0x004fdb30 dump in this
// session's pack):
//  0 sub-chunk (WORD [entry] == 0x0a, 0x004fdb42) on a CACHED parent ->
//    CALL 0x004fda80 at 0x004fdb82, descriptor at parent.payloadPtr +
//    payloadSize - 18*hdrCount + 18*subIdx (0x004fdb97-0x004fdbaa);
//  1 sub-chunk on an UNCACHED parent -> the recursion CALL 0x004fdb30 at
//    0x004fdb72, which takes the disk path and mallocs the parent block;
//  2 a plain entry whose header unpacks with redirectIndex == -1 (types 1, 2, 5,
//    6, 7) -> the 0x004fde73 block: malloc(payloadSize + hdrSize), loadTag =
//    g_daveLoadCounter (0x004fde9d, which also overwrites the +0x0e sub-chunk
//    word), the header copied from the frame, then the payload read;
//  3 a type-3 header (redirectIndex = the dword at hdr+2, font.cpp:121) with a
//    CACHED target -> 0x004fde07 unpacks the target's dataBlock into the frame at
//    E-0x500 and 0x004fde47 copies dataBlock/payloadPtr into the original entry;
//  4 the same with an UNCACHED target -> the recursion CALL 0x004fdb30 at
//    0x004fddf5 (which mallocs);
//  5 a header type >= 8 -> the GetHeaderSize default 0x004fdd7b (hdrSize 0) and
//    UnpackChunkHeader's 0x004fd804 arm, whose all-zero header leaves
//    redirectIndex 0 (NOT -1) -> the redirect chain with a cached target;
//  6 path or mode differing from the globals -> 0x004fdc09/0x004fdc44,
//    0x004fdc66 (handle 0, so no close), the path/mode copy 0x004fdc83 and the
//    failing mock open -> 0x004fdce4 -> 0x004fdcef (return NULL).
RE_SELFTEST(0x004fdb30, "CDaveArchive_LoadChunkFromDisk", 300)
{
    uint8_t *archRaw = (uint8_t *)st.buf(0, 0x140);
    uint8_t *table   = (uint8_t *)st.buf(1, 4 * 0x1e);
    uint8_t *mfile   = (uint8_t *)st.buf(4, 0x600);   // the mock .DAV file content
    uint8_t *cache   = (uint8_t *)st.buf(5, 0x160);   // cached hdr block + payload
    uint8_t *cache2  = (uint8_t *)st.buf(6, 0x40);    // cached hdr block for a target
    memset(archRaw, 0, 0x140);
    memset(table, 0, 4 * 0x1e);
    memset(cache, 0, 0x160);
    st.fill(mfile, 0x600);
    st.fill(cache2, 0x40);
    CDaveArchive *ar = (CDaveArchive *)archRaw;
    ar->entries = (CDaveDirEntry *)table;
    st.ignore(0x0056f930, 0x500);                     // SmartHeap internals

    const uint32_t F_A = 0x100, F_P = 0x300, F_B = 0x480, PAY = 0x100;

    putz((char *)archRaw, "a.dav");                   // CDaveArchive::path +0x00
    putz(g_daveGlobalPath, "a.dav");
    putz(g_daveGlobalMode, "rb");                     // == g_StrModeRb_5414a4
    g_daveFileHandle = (CVirtualFile *)make_mock_vfs(st, mfile, 0x600);
    *(uint32_t *)(archRaw + 0x82) = 0;                // baseDataOffset (0x004fdd00)
    g_daveLoadCounter = ((int32_t)st.range(0, 8) - 4);     // the loadTag source

    int subCount = (int)st.range(1, 3);
    int subIdx   = (int)st.range(0, (uint32_t)subCount - 1);
    int curIdx = 0, heapIdx = -1, dupIdx = -1;
    static const uint8_t kNoRedir[5] = { 1, 2, 5, 6, 7 };
    uint32_t arm = st.range(0, 6);

    if (arm == 0) {
        *(uint16_t *)(table + 0x00) = 0x0a;
        *(int16_t *)(table + 0x06) = 1;               // parent = entries[1]
        *(uint16_t *)(table + 0x0e) = (uint16_t)subIdx;
        uint8_t *e1 = table + 0x1e;
        *(uint32_t *)(e1 + 0x0a) = PAY;
        cache[1] = 6; cache[0x14] = (uint8_t)subCount; cache[0x15] = 0;
        *(void **)(e1 + 0x12) = cache;
        *(void **)(e1 + 0x16) = cache + 0x40;
        cache[0x40 + PAY - (uint32_t)subCount * 18 + (uint32_t)subIdx * 18 + 1] = 8;
    } else if (arm == 1) {
        curIdx = 0;
        *(uint16_t *)(table + 0x00) = 0x0a;
        *(int16_t *)(table + 0x06) = 1;
        *(uint16_t *)(table + 0x0e) = (uint16_t)subIdx;
        uint8_t *e1 = table + 0x1e;                   // uncached parent
        *(uint16_t *)(e1 + 0x00) = 6;
        *(uint32_t *)(e1 + 0x06) = F_P;
        *(uint32_t *)(e1 + 0x0a) = PAY;
        dave_put_hdr(mfile, F_P, 6, subCount);
        mfile[F_P + 0x16 + PAY - (uint32_t)subCount * 18 + (uint32_t)subIdx * 18 + 1] = 8;
        heapIdx = 1;
    } else if (arm == 2) {
        *(uint16_t *)(table + 0x00) = 1;
        *(uint32_t *)(table + 0x06) = F_A;
        *(uint32_t *)(table + 0x0a) = PAY;
        dave_put_hdr(mfile, F_A, kNoRedir[st.range(0, 4)], 0);
        heapIdx = 0;
    } else if (arm == 3) {
        *(uint16_t *)(table + 0x00) = 3;
        *(uint32_t *)(table + 0x06) = F_A;
        *(uint32_t *)(table + 0x0a) = PAY;
        dave_put_hdr(mfile, F_A, 3, 0);
        *(uint32_t *)(mfile + F_A + 2) = 2;           // redirectIndex -> entries[2]
        cache2[1] = (uint8_t)st.range(1, 7);
        cache2[2] = 0;
        *(void **)(table + 2 * 0x1e + 0x12) = cache2;
        *(void **)(table + 2 * 0x1e + 0x16) = cache + 0x40;
    } else if (arm == 4) {
        *(uint16_t *)(table + 0x00) = 3;
        *(uint32_t *)(table + 0x06) = F_A;
        *(uint32_t *)(table + 0x0a) = PAY;
        dave_put_hdr(mfile, F_A, 3, 0);
        *(uint32_t *)(mfile + F_A + 2) = 1;           // -> the uncached entries[1]
        uint8_t *e1 = table + 0x1e;
        *(uint16_t *)(e1 + 0x00) = 6;
        *(uint32_t *)(e1 + 0x06) = F_B;
        *(uint32_t *)(e1 + 0x0a) = PAY;
        dave_put_hdr(mfile, F_B, 6, 1);
        heapIdx = 1; dupIdx = 0;
    } else if (arm == 5) {
        curIdx = 2;                                   // entries[0] is the target
        *(uint16_t *)(table + 2 * 0x1e + 0x00) = 1;
        *(uint32_t *)(table + 2 * 0x1e + 0x06) = F_A;
        *(uint32_t *)(table + 2 * 0x1e + 0x0a) = PAY;
        mfile[F_A] = 0x11;
        mfile[F_A + 1] = (uint8_t)st.range(0x08, 0xff);  // hdrSize 0, all-zero hdr
        cache2[1] = (uint8_t)st.range(1, 7);
        cache2[2] = 0;
        *(void **)(table + 0x12) = cache2;
        *(void **)(table + 0x16) = cache + 0x40;
    } else {
        *(uint16_t *)(table + 0x00) = 1;
        *(uint32_t *)(table + 0x06) = F_A;
        *(uint32_t *)(table + 0x0a) = PAY;
        dave_put_hdr(mfile, F_A, 6, 1);
        if (st.range(0, 1)) putz(g_daveGlobalPath, "b.dav");   // 0x004fdc09
        else putz(g_daveGlobalMode, "wb");                     // 0x004fdc44
        g_daveFileHandle = nullptr;                            // 0x004fdc66 JZ
        uint8_t *mgr = (uint8_t *)st.buf(7, 0x30);             // mock CFileManager
        memset(mgr, 0, 0x30);                                 // (object at +0x00,
        void **mvt = (void **)(mgr + 0x10);                    //  its vtable at +0x10)
        mvt[0x14 / 4] = (void *)&MockMgr_OpenFile4;
        *(void **)mgr = mvt;
        g_pFileManager_5eaec0 = mgr;
    }

    ar->currentEntry = ar->entries + curIdx;
    void *ret = st.call<LoadChunkFromDisk_t>(ar);

    if (heapIdx < 0) {
        st.ret(ret);                                  // st.buf-derived: same address
        return;
    }
    uint8_t *e = table + heapIdx * 0x1e;
    void *blk = *(void **)(e + 0x12);
    uint8_t *pl = *(uint8_t **)(e + 0x16);
    st.ret(blk != nullptr);
    st.ret(ret == (void *)pl);
    if (blk) {
        st.ret((uint32_t)*(const uint32_t *)blk);              // header from the file
        st.ret(pl ? (uint32_t)(pl - (const uint8_t *)blk) : 0u); // == hdrSize
        st.ret(pl ? (uint32_t)*(const uint32_t *)pl : 0u);       // payload from the file
    }
    crt_free(blk);                                   // leave the heap as found
    *(void **)(e + 0x12) = nullptr;
    *(void **)(e + 0x16) = nullptr;
    if (dupIdx >= 0) {                               // 0x004fde50/0x004fde5c copies
        *(void **)(table + dupIdx * 0x1e + 0x12) = nullptr;
        *(void **)(table + dupIdx * 0x1e + 0x16) = nullptr;
    }
}

typedef void *(__attribute__((fastcall)) *LoadFontDesc_t)(CDaveFont *);
// 0x004fdf30: fastcall ECX = font, RET 0. entries[[font+0x22c]] must be UNCACHED
// (dataBlock == 0 at 0x004fdf6a; the cached arm jumps to 0x004fe05c which loads
// the never-written stack slot E-0x104 -> genuine uninit read, both arms that
// stash the entry at 0x004fdf9f are deterministic). fontEntry is a 0x0a
// sub-chunk with a cached type-6 parent, so 0x004fdb30 resolves it in memory;
// the 0x22c-byte font descriptor is copied from parent.payloadPtr (REP MOVSD
// 0x8b at 0x004fdf90), atlasChunkIdx = payloadPtr+0x2a read back after the copy
// (0x004fdf92), and the atlas entry (cached, dataBlock != 0 at 0x004fdfba) is
// unpacked through the 0x100 stack frame into archive+0x8a (0x004fdfdd-0x004fe049).
// Returns atlas entry->payloadPtr (0x004fe056); archive+0xe4 = the stashed
// PARENT entry (0x004fdf9f/0x004fe06b).
// M135i (session 510) arms the two missing reachable blocks (asm re-read THIS
// session): 0x004fdfbc = the ATLAS entry uncached arm (dataBlock == 0 at
// 0x004fdfb8 -> CALL 0x004fdb30 at 0x004fdfbe, then MOV [currentEntry+0x16],EAX
// at 0x004fdfc9 and the return through 0x004fdfd4); armed as another 0x0a
// sub-chunk on the same cached parent, so it resolves in memory and the function
// returns the PARENT payload (0x004fdfcc re-reads currentEntry, which 0x004fdb30
// moved to the parent). 0x004fe022 = the header-size default arm of the atlas
// switch (0x004fdfe0 MOVSX [block+1]; DEC; CMP 6; JA), reachable with block[1]
// >= 8 because UnpackChunkHeader then takes 0x004fd804 and only zeroes the 0x56
// destination (no read of the 0x100 frame the 0-byte copy leaves uninitialised;
// type 0 would fall into the image-12 handler and read that stack -> UNINIT).
// The third block 0x004fe05c is the already-loaded arm: 0x004fe05c MOV EAX,[ESP+4]
// and 0x004fe066 MOV EDX,[ESP+4] read frame slot E-0x104, which only the
// not-loaded path ever writes (the store is 0x004fdf9f, inside the block the JNZ
// skips) - the 1998 code returns stack garbage there (the documented DEVIATION).
// Arming it makes the ORIGINAL differ between the a5 and 5a stack patterns, so
// the case ends UNINIT; the block is left unreached and 7/8 = the ceiling.
RE_SELFTEST(0x004fdf30, "CDaveFont_LoadFontDescriptorChunk", 200)
{
    uint8_t *fontRaw = (uint8_t *)st.buf(0, 0x236);
    memset(fontRaw, 0, 0x236);
    uint8_t *archRaw = (uint8_t *)st.buf(1, 0x140);
    memset(archRaw, 0, 0x140);
    CDaveArchive *ar = (CDaveArchive *)archRaw;
    int subCount = (int)st.range(1, 2);
    uint32_t payloadSize = 0x242;
    setup_dave_sub(st, 2, archRaw, subCount, payloadSize);   // table slots 2/3/4
    uint8_t *table = (uint8_t *)ar->entries;
    uint8_t *parPayload = *(uint8_t **)(table + 0x1e + 0x16);
    int subIdx = (int)st.range(0, (uint32_t)subCount - 1);
    *(uint16_t *)(table + 0x0e) = (uint16_t)subIdx;
    uint32_t desc = payloadSize - (uint32_t)subCount * 18 + (uint32_t)subIdx * 18;
    parPayload[desc + 2] = 0;
    parPayload[0x2a] = 2;                            // atlasChunkIdx (copied into font+0x2a)
    parPayload[0x2b] = 0;

    uint8_t *atlasBlk = (uint8_t *)st.buf(5, 0x40);
    st.fill(atlasBlk, 0x40);
    atlasBlk[2] = 0;
    uint8_t *e2 = table + 2 * 0x1e;
    uint32_t arm = st.range(0, 2);                   // 0 cached 1..7, 1 cached >=8, 2 uncached
    if (arm == 2) {
        int subIdx2 = (int)st.range(0, (uint32_t)subCount - 1);
        *(uint16_t *)(e2 + 0x00) = 0x0a;             // 0x004fdfb8 JZ -> 0x004fdfbc
        *(int16_t *)(e2 + 0x06) = 1;                 // same cached parent
        *(uint16_t *)(e2 + 0x0e) = (uint16_t)subIdx2;
        *(uint32_t *)(e2 + 0x0a) = payloadSize;
        *(void **)(e2 + 0x12) = nullptr;
        uint32_t desc2 = payloadSize - (uint32_t)subCount * 18 + (uint32_t)subIdx2 * 18;
        parPayload[desc2 + 1] = 8;                   // all-zero unpack, no src read
        parPayload[desc2 + 2] = 0;
    } else {
        atlasBlk[1] = (uint8_t)(arm == 0 ? st.range(1, 7) : st.range(0x08, 0xff));
        *(void **)(e2 + 0x12) = atlasBlk;
        *(void **)(e2 + 0x16) = st.buf(6, 0x40);
    }

    CDaveFont *font = (CDaveFont *)fontRaw;
    font->fontChunkIdx = 0;                          // entries[0] = sub-chunk
    font->archive = ar;
    st.ret(st.call<LoadFontDesc_t>(font));
}

typedef void (__attribute__((fastcall)) *LoadPaletteChunk_t)(
        uint8_t *, int16_t, CDaveArchive *);
// 0x004fe0a0: fastcall ECX = outRgb, DX = chunkIdx, stack = self, RET 4.
// entry = entries + idx*0x1e (self+0xe4 at 0x004fe0df); cached dataBlock path
// (0x004fe100, header frame copy at 0x004fe152-0x004fe16e, type 1..7 rule as
// above); then the 256-entry RGBA->RGB drop from entry->payloadPtr+2 (loop
// 0x004fe184-0x004fe19a reads 4k..4k+2, writes EBX++ three bytes at a time, so
// the payload must be >= 1024 bytes). archive+0x8a is restored from the 0x56-byte
// stack copy at 0x004fe1fe-0x004fe20d (the header itself is unchanged; only
// self+0xe4 stays moved).
// M135i (session 510) arms the three blocks that were still missed (asm re-read
// THIS session): 0x004fe0ee = the UNCACHED arm, CALL 0x004fdb30 at 0x004fe0f0 +
// MOV [currentEntry+0x16],EAX at 0x004fe0fb; armed with a 0x0a sub-chunk entry
// whose parent is cached, so 0x004fdb30 resolves it purely in memory and moves
// currentEntry to the PARENT - the palette then comes from the parent payload
// (0x004fe173-0x004fe19a reads payloadPtr+2 for 256 RGBA quads) and the tail
// loop runs on the parent. 0x004fe149 = the GetHeaderSize default arm (hdrSize
// 0): reachable with block[1] >= 8 or negative, because UnpackChunkHeader
// (font.cpp:94, jump table 0x004fd810 read THIS session) returns at 0x004fd804
// for those types WITHOUT reading the never-filled stack frame - the type 0 case
// would fall into the image-12 handler and read uninitialised stack (UNINIT), so
// the fixture uses 0x08..0xff only. 0x004fe1e0-0x004fe1eb = the free arm, with a
// real SmartHeap block (crt_malloc; see the 0x004fe620 note) freed and zeroed.
// The dedup scan 0x004fe1b7-0x004fe1de stays dead (DI = 1 from 0x004fe1a2).
RE_SELFTEST(0x004fe0a0, "CDaveArchive_LoadPaletteChunk", 300)
{
    uint8_t *out = (uint8_t *)st.buf(0, 256 * 3);
    memset(out, 0, 256 * 3);
    uint8_t *archRaw = (uint8_t *)st.buf(1, 0x140);
    st.fill(archRaw, 0x140);                         // header contents random (restored)
    uint8_t *table = (uint8_t *)st.buf(2, 4 * 0x1e); // e0/e1 palette, e2 parent, e3 e2+1
    memset(table, 0, 4 * 0x1e);
    ((CDaveArchive *)archRaw)->entries = (CDaveDirEntry *)table;
    st.ignore(0x0056f930, 0x500);                    // SmartHeap internals

    uint8_t *blk = (uint8_t *)st.buf(3, 0x40);       // st.buf header block (never freed)
    st.fill(blk, 0x40);
    uint8_t *pal = (uint8_t *)st.buf(4, 0x420);      // payload: >= 1024+2 bytes
    st.fill(pal, 0x420);
    int16_t idx = (int16_t)st.range(0, 1);
    uint8_t *e = table + idx * 0x1e;
    uint32_t arm = st.range(0, 2);

    if (arm == 2) {
        // 0x004fe0ee: uncached 0x0a sub-chunk; parent e2 is cached (dataBlock !=
        // 0 at 0x004fdb6c -> CALL 0x004fda80), type 6 so the sub-chunk count lands
        // at archive+0xd8 (0x004fdb87), gate == -1 so the tail frees it.
        *(uint16_t *)(e + 0x00) = 0x0a;
        *(int16_t *)(e + 0x06) = 2;                  // parent index (signed low word)
        int subCount = (int)st.range(1, 4);
        *(uint16_t *)(e + 0x0e) = (uint16_t)st.range(0, (uint32_t)subCount - 1);
        uint8_t *par = table + 2 * 0x1e;
        *(uint32_t *)(par + 0x0a) = 0x400;           // payloadSize (0x004fdb9a)
        *(void **)(par + 0x16) = pal;
        void *parHdr = crt_malloc(0x40);             // freed by 0x004fe1e3
        *(void **)(par + 0x12) = parHdr;
        *(int32_t *)(par + 0x1a) = parHdr ? -1 : 0;
        if (parHdr) {
            uint8_t *h = (uint8_t *)parHdr;
            for (int i = 0; i < 0x40; ++i) h[i] = (uint8_t)st.rand();
            h[1] = 6;
            h[0x14] = (uint8_t)subCount; h[0x15] = 0;
            int subIdx = (int)*(uint16_t *)(e + 0x0e);
            uint32_t desc = 0x400 - (uint32_t)subCount * 18 + (uint32_t)subIdx * 18;
            pal[desc + 1] = 8;                       // type >= 8: all-zero unpack, no read
        }
        *(void **)(e + 0x12) = nullptr;
    } else {
        // cached entry (0x004fe0e5 JNZ 0x004fe100)
        if (arm == 0) {
            st.fill(blk, 0x40);
            blk[1] = (uint8_t)st.range(1, 7);
            blk[2] = 0;                              // ends a type-5 name scan
            *(void **)(e + 0x12) = blk;
            *(int32_t *)(e + 0x1a) = (int32_t)st.range(0, 5); // gate != -1 -> no free
        } else {                                     // 0x004fe149 + 0x004fe1e0
            void *heap = crt_malloc(0x40);
            *(void **)(e + 0x12) = heap;             // NULL on both sides if it fails
            *(int32_t *)(e + 0x1a) = heap ? -1 : 0;
            if (heap) {
                uint8_t *h = (uint8_t *)heap;
                for (int i = 0; i < 0x40; ++i) h[i] = (uint8_t)st.rand();
                h[1] = (uint8_t)st.range(0x08, 0xff); // hdrSize 0 + all-zero unpack
            }
        }
        *(void **)(e + 0x16) = pal;
        *(uint32_t *)(e + 0x0a) = 0x400;
    }
    // the entry the tail loop's SECOND iteration sees (parent/entry at +0x1e)
    uint8_t *nx = table + 3 * 0x1e;
    *(void **)(nx + 0x12) = st.range(0, 1) ? (void *)blk : nullptr;
    *(int32_t *)(nx + 0x1a) = (int32_t)st.range(0, 5);

    st.call<LoadPaletteChunk_t>(out, idx, (CDaveArchive *)archRaw);
}

typedef void (__attribute__((thiscall)) *FreeChunk_t)(CDaveDirEntry *);
// 0x004fe620: thiscall ECX = entry, RET 0. ASM RE-READ THIS SESSION (M135i):
// ESI = ECX+0x12 (dataBlock), EDI = 1 (0x004fe627), EBX = -1 (0x004fe62c OR
// EBX,0xffffffff). Gate 0x004fe62f/0x004fe637: dataBlock != 0 && freeGate(+0x1a)
// == -1 -> free arm 0x004fe662-0x004fe66d (CALL 0x00523220, then MOV [ESI],0 -
// only dataBlock is cleared). The loop tail 0x004fe673-0x004fe67e (ADD ESI,0x1e;
// INC EDI; LEA ECX,[EDI-1]; CMP CX,1; JL) admits exactly TWO gate evaluations,
// so the entry at +0x1e is processed too - both are armed independently here.
// The dedup scan 0x004fe63f-0x004fe660 needs DI < 1 (0x004fe639 CMP DI,1 /
// 0x004fe63d JGE) while DI starts at 1 and only INCs: genuinely unreachable, so
// 7/11 blocks is the ceiling = 4/4 reachable arms (100% of what the code can do).
// M135i: the free arm IS coverable - crt_malloc/crt_free are strat.exe's own
// SmartHeap (src/core/crt_compat.h:92-96: crt_malloc = 0x005230f0, crt_free =
// 0x00523220, the very CALL at 0x004fe665; font.cpp's Mem_Free is that same
// crt_free), and both sides of a case run in the same process. Rule used in this
// and the sibling tests: a heap pointer may sit in a COMPARED buffer only when
// the arm always frees it, because both sides then leave 0 in that field; a block
// that survives the call would be a different address per side. The 0x0056f930
// SmartHeap stats block is ignored (session 340 recipe, as in 0x004fe8d0).
RE_SELFTEST(0x004fe620, "CDaveDirEntry_FreeChunk", 200)
{
    uint8_t *entryRaw = (uint8_t *)st.buf(0, 2 * 0x1e);
    st.fill(entryRaw, 2 * 0x1e);
    uint8_t *dummy = (uint8_t *)st.buf(1, 16);
    st.ignore(0x0056f930, 0x500);                  // SmartHeap internals
    for (int i = 0; i < 2; ++i) {                  // arg entry and the +0x1e one
        uint8_t *e = entryRaw + i * 0x1e;
        uint32_t arm = st.range(0, 2);
        if (arm == 0) {                            // 0x004fe62f CMP [ESI],0 JZ
            *(void **)(e + 0x12) = nullptr;
        } else if (arm == 1) {                     // dataBlock set, gate != -1
            *(void **)(e + 0x12) = dummy;
            *(int32_t *)(e + 0x1a) = (int32_t)st.range(0, 5);
        } else {                                   // 0x004fe662 free arm
            void *heap = crt_malloc(0x20);         // NULL on both sides if it fails
            *(void **)(e + 0x12) = heap;
            *(int32_t *)(e + 0x1a) = heap ? -1 : 0;
        }
    }
    st.call<FreeChunk_t>((CDaveDirEntry *)entryRaw);
}

typedef int (__attribute__((thiscall)) *ReleaseFontChunks_t)(CDaveFont *);
// 0x004fe240: thiscall ECX = font, RET 0. currentEntry = entries[[font+0x22c]]
// (0x004fe243-0x004fe25f); dataBlock == 0 -> straight to 0x004fe354 (returns
// EAX = 0, nothing freed); else the atlas entry [font+0x2a] gets the FreeChunk
// treatment (0x004fe29d loop) and then the FONT entry the same (0x004fe300).
// EAX is always 0 (0x004fe354 XOR EAX,EAX).
// M135i (session 510) re-read of the asm: each of the two loops runs its gate
// TWICE (loop tail 0x004fe2df-0x004fe2ea / 0x004fe344-0x004fe34f, EDI reset to 1
// at 0x004fe28c and 0x004fe2f2), so the entries visited are {fi, fi+1} and
// {ai, ai+1} (fi = fontChunkIdx, ai = atlasChunkIdx) - the old fixture's 3-entry
// table let fi/ai = 2 read past the buffer into the guard page. Table is 5 deep
// and both indices stay <= 3 now. The free arms 0x004fe2ce/0x004fe336 and their
// gates are armed with REAL SmartHeap blocks (crt_malloc 0x005230f0; see the
// 0x004fe620 note above for why that is safe and what the ordering rule is): an
// entry gets a heap block only when the case guarantees the loops run, and a
// heap block only ever pairs with freeGate == -1 so it is always freed and its
// address never survives in the compared table. The dedup scans 0x004fe2ad-
// 0x004fe2cc and 0x004fe310-0x004fe331 need DI < 1 while DI starts at 1: dead,
// so 15/23 blocks = 11/11 reachable arms (100%).
RE_SELFTEST(0x004fe240, "CDaveFont_ReleaseFontChunks", 200)
{
    uint8_t *fontRaw = (uint8_t *)st.buf(0, 0x236);
    memset(fontRaw, 0, 0x236);
    uint8_t *archRaw = (uint8_t *)st.buf(1, 0x140);
    memset(archRaw, 0, 0x140);
    uint8_t *table = (uint8_t *)st.buf(2, 5 * 0x1e);
    memset(table, 0, 5 * 0x1e);
    ((CDaveArchive *)archRaw)->entries = (CDaveDirEntry *)table;
    uint8_t *dummy = (uint8_t *)st.buf(3, 16);
    st.ignore(0x0056f930, 0x500);                  // SmartHeap internals

    CDaveFont *font = (CDaveFont *)fontRaw;
    font->archive = (CDaveArchive *)archRaw;
    int fi = (int)st.range(0, 3);                  // fontChunkIdx  +0x22c
    int ai = (int)st.range(0, 3);                  // atlasChunkIdx +0x02a
    font->fontChunkIdx = (int16_t)fi;
    font->atlasChunkIdx = (int16_t)ai;

    // The 0x004fe271 gate on the FONT entry decides whether either loop runs.
    // Only in the "loops run" case may a heap block be armed, and then on all
    // four visited indices, so every block armed is also freed.
    int runs = st.range(0, 2) != 0;
    int visited[5] = {0, 0, 0, 0, 0};
    if (runs) { visited[fi] = visited[fi + 1] = visited[ai] = visited[ai + 1] = 1; }
    for (int i = 0; i < 5; ++i) {
        uint8_t *e = table + i * 0x1e;
        if (!visited[i]) {                         // never read: 0 or dummy only
            *(void **)(e + 0x12) = st.range(0, 1) ? (void *)dummy : nullptr;
            *(int32_t *)(e + 0x1a) = (int32_t)st.range(0, 5);
            continue;
        }
        uint32_t arm = st.range(0, 2);
        if (i == fi && arm == 0) arm = 1;          // keep the gate arm reachable
        if (arm == 2) {                            // free arm 0x004fe2ce/0x004fe333
            void *heap = crt_malloc(0x20);
            *(void **)(e + 0x12) = heap;           // NULL on both sides if it fails
            *(int32_t *)(e + 0x1a) = heap ? -1 : 0;
        } else if (arm == 1) {
            *(void **)(e + 0x12) = dummy;
            *(int32_t *)(e + 0x1a) = (int32_t)st.range(0, 5); // != -1 -> no free
        } else {
            *(void **)(e + 0x12) = nullptr;
        }
    }
    st.ret(st.call<ReleaseFontChunks_t>(font));
}

typedef int32_t (__attribute__((fastcall)) *LZSS_Decompress_t)(
        uint8_t *, const uint8_t *, int32_t);
// 0x004fe8d0: fastcall ECX = dst, EDX = src, stack = dst_len, RET 4. Internal
// 0x7d00 ring buffer malloc'ed (0x005230f0 at 0x004fe8ee) and freed
// (0x00523220 at 0x004fe9c4) without escaping; ring pre-set to 0x2020.. and the
// copy index ANDs 0xfff, so random src streams stay inside (0x004fe921-0x004fe9bd).
// dst_len 0 exits immediately (JNC at 0x004fe91b). Return = src bytes consumed
// (0x004fe9d0-0x004fe9d5 SUB EAX,ECX).
RE_SELFTEST(0x004fe8d0, "LZSS_DecompressBuffer", 400)
{
    uint8_t *dst = (uint8_t *)st.buf(0, 128);
    memset(dst, 0, 128);
    uint8_t *src = (uint8_t *)st.buf(1, 256);
    st.fill(src, 256);
    int32_t dst_len = (int32_t)st.range(0, 64);
    st.ignore(0x0056f930, 0x500);                    // SmartHeap stats (session 340 recipe)
    st.ret(st.call<LZSS_Decompress_t>(dst, src, dst_len));
}

// RE_SELFTEST_SKIP(0x004fd500): CDaveArchive_CloseGlobalFile is MOV ECX,[0x005eaec0]; LEA EDX,local; MOV [local],[0x005efa34]; CALL 0x004dbd80 (font.cpp rebuild comment + the 0x004dbd80 registry walk read in session 451/Q64: CFileManager open-file registry walk, not mockable with st.buf); only observable effect is nulling the local copy - global g_daveFileHandle (0x005efa34) is left dangling BY DESIGN.
// RE_SELFTEST_SKIP(0x004fd830): CDaveArchive_OpenAndReadDirectory reaches VFS_Open 0x004dbcf0 and CRT calloc 0x004fd99a.. (Q0079; the path-compare block 0x004fdbe1-0x004fdc03 of the sibling 0x004fdb30 dump THIS session shows the same shared .DAV globals 0x005efa34/0x005efa38/0x005efb40 drive it) - real file registry + heap-allocated directory table.
// RE_SELFTEST_SKIP(0x004fe570): CDaveArchive_FreeAllLoadedChunks calls Mem_Free 0x00523220 on the heap-allocated entries table whenever entries != 0 (Q0079); st.buf fixtures would be freed into SmartHeap.
// RE_SELFTEST_SKIP(0x004feb80): CDirtyRectTracker_Construct Mem_Allocs three page arrays (0x00523420 at 0x004feb96/0x004febad/0x004febc3 per Q0079) and stores the heap pointers into self+4/+8/+0xc compared buffers (Q63 SmartHeap fragility).
// RE_SELFTEST_SKIP(0x004fec50): CDirtyRectTracker_Destruct Mem_Frees self's internal heap arrays (0x004fec6f/9b/c5/dc/f3 per Q0079) - same blocker.
// RE_SELFTEST_SKIP(0x00500730): CFontManager_WrapStringIntoLines returns caller-owned heap char** lines (Mem_Alloc 0x00523420 at 0x00500770/0x00500783 per Q0080); the pointers would differ between the two sides.

// ---------------------------------------------------------------------------
// M138d part 2 (session 452): CDirtyRectTracker + the CFontManager draw code.
// All conventions/offsets from asm.py dumps THIS session (0x004fed10, 0x004fee80,
// 0x004ff100, 0x004ff140, 0x004ffc10, 0x004fff50, 0x005000b0, 0x00500240,
// 0x00500370, 0x005008e0, 0x00500b40, 0x00500b80, 0x00500bc0).
// Font manager object: 24 records at self + i*0x220 with flag byte +0x0c,
// metrics ptr +0x10, glyph-surface ptr +0x14 (0x004ff103-0x004ff138 loop;
// 0x004ff229 record = self + id*0x220). The "rec" the draws read is
// self+0x08 = &record+0x0c (0x004ffb13 in the SelectAndLoadFont tail), so the
// draw-visible fields are rec+0x04 metrics, rec+0x08 surface, rec+0x18 count
// (WORD), rec+0x21a first, rec+0x21b tracking, rec+0x21c space width,
// rec+0x21d line height, rec+0x21e vertical tracking (bytes, all read MOVSX);
// draws end by writing self+0x3310 = final x and self+0x3314 = final y.
// Glyph metric stride 0x1c; draws read dwords +0x04/+0x08/+0x0c/+0x10/+0x18
// (0x004ffe3a-0x004ffe6e).
// Surface mocks are COM vtables (stdcall, this on the stack, callee-clean):
// GetSurfaceDesc slot +0x58 (frame +0x00=0x6c size preset, mock writes
// +0x08 height/+0x0c width bounds checked at 0x004ffe72-0x004ffe8b), BltFast
// slot +0x1c (this = arg2 destination surface; src = rec+0x08 passed only),
// Lock slot +0x64 (mock writes desc+0x24), Release slot +0x8, QI slot 0,
// CreateSurface on factory g_pSfcFactory_5fe224 slot +0x18, slot +0x74
// (QuickSurfaceCreate palette call). The software-blit arm (g_bSoftwareBlit
// _5b7fe4 != 0 -> CALL 0x00502220) and every Explore_FatalErrorExit 0x004ad770
// arm are kept OFF by the fixtures.
// ---------------------------------------------------------------------------
namespace {

void *g_mockLocked = nullptr;    // written by MockSfc_Lock into desc+0x24
void *g_mockTempSfc = nullptr;   // CreateSurface out
void *g_mockFinalSfc = nullptr;  // QueryInterface out

int32_t __attribute__((stdcall)) MockSfc_QueryInterface(void *self, const void *, void **out)
{
    (void)self;
    if (out) *out = g_mockFinalSfc;
    return 0;
}
uint32_t __attribute__((stdcall)) MockSfc_Release(void *self) { (void)self; return 0; }
int32_t __attribute__((stdcall)) MockSfc_Blt(void *self, void *, void *, void *, uint32_t, void *)
{ (void)self; return 0; }
int32_t __attribute__((stdcall)) MockSfc_BltFast(void *self, int32_t, int32_t, void *, void *, uint32_t)
{ (void)self; return 0; }
int32_t __attribute__((stdcall)) MockSfc_GetSurfaceDesc(void *self, void *desc)
{
    (void)self;
    *(uint32_t *)((uint8_t *)desc + 0x08) = 480;
    *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;
    return 0;
}
int32_t __attribute__((stdcall)) MockSfc_Lock(void *self, void *, void *desc, uint32_t, void *)
{
    (void)self;
    *(uint32_t *)((uint8_t *)desc + 0x24) = (uint32_t)(uintptr_t)g_mockLocked;
    return 0;
}
int32_t __attribute__((stdcall)) MockSfc_Palette(void *self, void *, uint32_t)
{ (void)self; return 0; }
int32_t __attribute__((stdcall)) MockFactory_CreateSurface(void *self, void *, void **out, void *)
{
    (void)self;
    if (out) *out = g_mockTempSfc;
    return 0;
}

void **MakeSfcVtbl(re_st_ctx &st, int slot, bool createSurface)
{
    void **vt = (void **)st.buf(slot, 0x80);
    memset(vt, 0, 0x80);
    if (createSurface) {
        vt[0x18 / 4] = (void *)&MockFactory_CreateSurface;
    } else {
        vt[0] = (void *)&MockSfc_QueryInterface;
        vt[0x08 / 4] = (void *)&MockSfc_Release;
        vt[0x14 / 4] = (void *)&MockSfc_Blt;
        vt[0x1c / 4] = (void *)&MockSfc_BltFast;
        vt[0x58 / 4] = (void *)&MockSfc_GetSurfaceDesc;
        vt[0x64 / 4] = (void *)&MockSfc_Lock;
        vt[0x74 / 4] = (void *)&MockSfc_Palette;
    }
    return vt;
}

// One font-manager fixture: self(0x3320) + record 0 fields, metrics 96*0x1c.
// Returns self; *recOut = self + 0x0c (the record the draws read).
static uint8_t *make_mgr(re_st_ctx &st, void *glyphSfc, uint8_t **recOut)
{
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x3320);
    memset(mgr, 0, 0x3320);
    uint8_t *rec = mgr + 0x0c;
    *(void **)(mgr + 0x08) = rec;
    uint8_t *metrics = (uint8_t *)st.buf(1, 96 * 0x1c);
    for (int i = 0; i < 96; ++i) {
        uint32_t *m = (uint32_t *)(metrics + i * 0x1c);
        m[0] = 0;
        m[1] = (uint32_t)st.range(0, 100);          // +0x04
        m[2] = (uint32_t)st.range(0, 100);          // +0x08
        m[3] = (uint32_t)st.range(2, 12);           // +0x0c
        m[4] = (uint32_t)st.range(4, 14);           // +0x10
        m[5] = 0;
        m[6] = (uint32_t)((int32_t)st.range(0, 6) - 2);  // +0x18
    }
    *(void **)(rec + 0x04) = metrics;
    *(void **)(rec + 0x08) = glyphSfc;
    *(int16_t *)(rec + 0x18) = (int16_t)st.range(1, 96);
    rec[0x21a] = 32;                                 // first char
    rec[0x21b] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);   // h tracking
    rec[0x21c] = (uint8_t)(int8_t)st.range(2, 8);    // space width
    rec[0x21d] = (uint8_t)(int8_t)st.range(8, 14);   // line height
    rec[0x21e] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);   // v tracking
    *recOut = rec;
    return mgr;
}

} // namespace

typedef void (__attribute__((thiscall)) *FontMgrDestruct_t)(void *);
// 0x004ff100: thiscall ECX=self, RET 0. 24 records (asm.py THIS session: LEA ESI,
// [ECX+0x14] 004ff103, MOV EDI,0x18, loop 004ff10d-004ff138 step 0x220): flag BYTE
// record+0x0c zeroed (MOV byte [ESI-8],BL 004ff10d); metrics ptr record+0x10 != 0 ->
// PUSH EAX / CALL 0x00523220 / ADD ESP,4 (004ff117-004ff11d) and MOV [ESI-4],0
// (004ff120); surface record+0x14 != 0 -> CALL [vtbl+0x8] with this pushed
// (004ff129-004ff12c) and zeroed (004ff12f). M145-14 arms the Mem_Free leg with
// REAL heap blocks: crt_malloc 0x005230f0 / crt_free 0x00523220 are the same
// SmartHeap (M135i rule at 0x004fe620 above), and the asm clears the field right
// after freeing, so a heap address never survives into the compared buffer.
// st.buf pointers are still NOT armed (pool rule).
RE_SELFTEST(0x004ff100, "CFontManager_Destruct", 150)
{
    st.ignore(0x0056f930, 0x500);                  // SmartHeap internals (M135i)
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x3320);
    st.fill(mgr, 0x3320);
    void **vt = MakeSfcVtbl(st, 1, false);
    uint8_t *sfc = (uint8_t *)st.buf(2, 8);
    *(void **)sfc = vt;
    for (int i = 0; i < 24; ++i) {
        if (st.range(0, 2) == 0) {                 // 004ff115 JZ not taken
            void *m = crt_malloc(8);
            st.ret(m != nullptr);
            *(void **)(mgr + i * 0x220 + 0x10) = m;  // freed 004ff118, zeroed 004ff120
        } else {
            *(uint32_t *)(mgr + i * 0x220 + 0x10) = 0;
        }
        *(void **)(mgr + i * 0x220 + 0x14) = st.range(0, 1) ? (void *)sfc : nullptr;
    }
    st.call<FontMgrDestruct_t>(mgr);
}

typedef int8_t (__attribute__((thiscall)) *SelectAndLoadFont_t)(void *, uint8_t);
// 0x004ff140: thiscall ECX=self + 1 stack byte arg (RET 0x4). Gates seen:
// mode byte [0x005ba2dc]==5 skips the id remap switch (0x004ff150 CMP AL,5 /
// 0x004ff155 JZ); otherwise [0x005fe364]/[0x005fe354] vs 0x280 and [0x005749a8]
// vs 0x280 decide (0x004ff15b-0x004ff17b); the remap switch 0x004ff18e covers
// ids 0,1,4,5,6,0xa,0xb,0xd,0xe only -> 5,6,0x16,0xa,0xb,0xd,0xe,0x10,0x11, all
// < 0x18, and ids 2/3/7/8/9/f.. fall through UNCHANGED (caseD_9 lands on
// 0x004ff1ec); ids > 0x16 jump past the switch (0x004ff18c JA).
// M135i (session 510) arms the three still-missing blocks, all SAFE because
// 0x00403f60 - the "report" callee of both error arms - is an EMPTY stub
// (Ghidra decompile THIS session: NullSub_00403f60 { return; }):
//  * 0x004ff1f6: 0x004ff1ec CMP byte,0x18 / 0x004ff1f4 JC not taken, i.e. the
//    final id >= 0x18; armed with mode == 5 and arg >= 0x18. Returns 0xff
//    (0x004ff200 OR AL,0xff).
//  * 0x004ff242 + 0x004ff24b: record flag byte [record+0x0c] == 0 at 0x004ff236
//    (JNZ 0x004ffb06 not taken) with id <= 0x17 (0x004ff245 JA not taken) -> the
//    per-id load switch (table 0x004ffbb0).
//  * 0x004ffb25: only the table entries of ids 2/3/9 point there ("Undefined
//    font id %d" sprintf 0x00528320 into the .data scratch g_SoundErrBuf
//    0x005b7e58, then the empty 0x00403f60, then OR AL,0xff / RET 4).
// M145-45 (row 931: "the entire font-loading body 0x004ff252-0x004ffb05 is
// cold"): TRUE, and the LOAD-ENTRY legs are now armed (arm 3): a valid id
// (not 2/3/9) with record+0x0c == 0 runs the per-id table leg (JMP [id*4 +
// 0x004ffbb0]): record+0x04 = 0x005b9b80/0x005b9a40 (MOV [EBP+4]), then CALL
// 0x004fe360 (NOT rebuilt - identical 1998 bytes both sides - DX = block id
// 0x5f/0x1df/0x23f/0x25f/0x3c7... per id, ECX = 0x00574bf8: empty string scan
// on the fresh g_daveArchive bytes, then [0x005b9b80+0xe0]=0 -> entry address
// = DX*0x1e is written to [0x005b9b80+0xe4] (.data, compared)). The body
// itself ends at 0x004ff611 -> CALL 0x004fdf30, which reads [entry+0x12] at a
// low unmapped address -> PAIRED fault (e.g. access 0xB28) BEFORE any malloc
// (0x005230f0 glyph block -> record+0x10, Q63 heap-pointer class) or DDraw
// factory [0x005fe224] use. What IS compared on those cases: the id switch,
// the 21 distinct table legs, the record+0x04 store and the block-address
// arithmetic in .data. The REST of the load body (charMap copy 0x004fdb30,
// palette/16bpp conversion 0x00500cd0/d10/d50, CreateSurface/QI/Lock, the
// row-ptr copy) stays skip-test: it needs a real DAVE archive block for those
// ids plus the DDraw factory - the wall M135i documented, unchanged since.
// Fault share 1/4 of cases (arm 3), paired, below the WEAK threshold.
RE_SELFTEST(0x004ff140, "CFontManager_SelectAndLoadFont", 300)
{
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x3320);
    st.fill(mgr, 0x3320);
    for (int i = 0; i < 24; ++i) mgr[i * 0x220 + 0x0c] = 1;   // all cached

    g_GameMode_5ba2dc = (uint8_t)st.range(0, 5);
    *(int32_t *)(uintptr_t)0x005fe364 = st.range(0, 1) ? (int32_t)st.rand() : 0;
    *(int32_t *)(uintptr_t)0x005fe354 = (int32_t)st.range(0, 1024);
    *(int32_t *)(uintptr_t)0x005749a8 = (int32_t)st.range(0, 1024);

    int id;
    uint32_t arm = st.range(0, 3);
    if (arm == 0) {                                   // cached 0x004ffb06 arm
        id = (int)st.range(0, 0x17);
    } else if (arm == 1) {                            // 0x004ff1f6 bad-id arm
        g_GameMode_5ba2dc = 5;                        // 0x004ff155 JZ: no remap
        id = (int)st.range(0x18, 0xff);
    } else if (arm == 2) {                            // 0x004ff242 -> 0x004ffb25
        int k = (int)st.range(0, 2);
        id = (k == 0) ? 2 : (k == 1 ? 3 : 9);         // the three table-less ids
        mgr[id * 0x220 + 0x0c] = 0;                   // record not loaded
    } else {                                          // M145-45: load-entry legs
        id = (int)st.range(0, 0x17);                  // 0x004ff24b table legs
        if (id == 2 || id == 3 || id == 9) id = 4;    // those go to 0x004ffb25
        // The resolution remap (004ff18e) may map id elsewhere; none of its
        // targets is 2/3/9, so the POST-remap id always lands on a load-table
        // leg. Clear every record flag so the uncached path is taken however
        // the remap goes; the loader (0x004fe360, not rebuilt, same bytes both
        // sides) walks the zero .data block table [0x005b9b80+0xe0] = 0 and
        // 0x004fdf30 then faults reading [entry+0x12] at 0x0B28-style low
        // addresses - paired on both sides, BEFORE the glyph malloc
        // (0x005230f0 at LAB_004ff616+ runs after 0x004fdf30 returns).
        for (int i = 0; i < 24; ++i) mgr[i * 0x220 + 0x0c] = 0;
    }
    st.ret(st.call<SelectAndLoadFont_t>(mgr, (uint8_t)id));
}

typedef void (__attribute__((thiscall)) *AddDirtyRect_t)(
        void *, const RECT *, uint8_t, const RECT *);
// 0x004fed10: thiscall ECX=tracker + (RECT*, uint8_t page, RECT*), RET 0xc
// (dialogs.cpp:778 twin). Layout (asm THIS session): self+0x00 capacity,
// self+0x04 counts[], self+0x08 srcRects[], self+0x0c dstRects[] (per-page
// RECT arrays, 0x10 bytes per rect, index page*4). page byte is MOVSX-ed and
// compared with g_nDrawPage [0x005b7bd4]; page >= pages calls the fatal
// 0x004ad770 (0x0056e298) - fixture pins pages = 2 and page in 0..1. arg1 NULL
// skips everything (0x004fed35). Rect written at counts[page]*0x10 in
// dstRects[page] = arg1, in srcRects[page] = arg3 or arg1 when arg3 NULL
// (0x004fedf8). If counts[page] == capacity-1 the fatal 0x004ad770 (0x0056e27c)
// runs AFTER the write (0x004fee5c) - fixture keeps count <= cap-2. Else
// counts[page]++ (0x004fee6c).
RE_SELFTEST(0x004fed10, "CDirtyRectTracker_AddDirtyRect", 300)
{
    uint8_t *tr = (uint8_t *)st.buf(0, 0x10);
    int32_t cap = (int32_t)st.range(2, 8);
    int32_t *counts = (int32_t *)st.buf(1, 4 * 4);
    RECT **srcPtrs = (RECT **)st.buf(2, 4 * 4);
    RECT **dstPtrs = (RECT **)st.buf(3, 4 * 4);
    RECT *srcRects = (RECT *)st.buf(4, 8 * 16);
    RECT *dstRects = (RECT *)st.buf(5, 8 * 16);
    RECT *args = (RECT *)st.buf(6, 2 * 16);
    st.fill((uint8_t *)srcRects, 8 * 16);
    st.fill((uint8_t *)dstRects, 8 * 16);
    st.fill((uint8_t *)args, 2 * 16);
    for (int i = 0; i < 4; ++i) {
        counts[i] = (int32_t)st.range(0, cap - 2);
        srcPtrs[i] = srcRects;
        dstPtrs[i] = dstRects;
    }
    *(int32_t *)(tr + 0x00) = cap;
    *(int32_t **)(tr + 0x04) = counts;
    *(RECT ***)(tr + 0x08) = srcPtrs;
    *(RECT ***)(tr + 0x0c) = dstPtrs;
    g_nDrawPage_5b7bd4 = 2;

    uint8_t page = (uint8_t)st.range(0, 1);
    const RECT *p1 = st.range(0, 3) ? &args[0] : nullptr;   // NULL -> whole skip
    const RECT *p2 = st.range(0, 1) ? &args[1] : nullptr;   // NULL -> arg1 twice
    st.call<AddDirtyRect_t>(tr, p1, page, p2);
}

// Recording slots for 0x004fee80 (M145-13): the old shared MakeSfcVtbl mock
// ignored every Blt argument, so a swapped arg3 (the clean-bg source surface,
// pushed at 0x004feef0) vs arg6 (NULL fx, 0x004feede) or a wrong page index in
// [T+8]/[T+0xc] could not be seen. DrBlt logs self + dstRect (POINTER and the
// four values) + srcSurf + srcRect POINTER + flags + fx; DrGetDesc logs the
// 0x00502220 GetSurfaceDesc pair (+0x58) with the 480x640 bounds and leaves
// dwRGBBitCount at 0 in both engines (emulated side reads the a5 pattern, native
// side a zeroed page - neither is 8 or 16 -> NullSub_00403f60 + return 0, the
// M143r-8 bail proven green by 0x004ffc10).
static uint32_t g_drLog[96];                         // 11 entries x 8 rects max
static int g_drN;
static void drLog(uint32_t v) { if (g_drN < 96) g_drLog[g_drN++] = v; }
static int32_t __attribute__((stdcall)) DrBlt(void *self, void *dstRect, void *srcSfc,
        void *srcRect, uint32_t flags, void *fx)
{
    drLog(0x00ee14u); drLog((uint32_t)(uintptr_t)self); drLog((uint32_t)(uintptr_t)dstRect);
    if (dstRect)
        for (int i = 0; i < 4; i++) drLog((uint32_t)((int32_t *)dstRect)[i]);
    drLog((uint32_t)(uintptr_t)srcSfc);
    drLog((uint32_t)(uintptr_t)srcRect);
    drLog(flags); drLog((uint32_t)(uintptr_t)fx); return 0;
}
static int32_t __attribute__((stdcall)) DrGetDesc(void *self, void *desc)
{
    drLog(0x00ee58u); drLog((uint32_t)(uintptr_t)self);
    *(uint32_t *)((uint8_t *)desc + 0x08) = 480;
    *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;
    // PIN the bpp, do not leave it to the desc buffer's prior contents: the
    // emulated 0x00502220 reads desc+0x54 (0x005022c2) and the harness refills
    // untouched stack with a5 vs 5a BETWEEN the two original attempts - the
    // first run of this test went NONDET on exactly that (session 592). 0 is
    // neither 8 nor 16, so both sides take the NullSub_00403f60 bail.
    *(uint32_t *)((uint8_t *)desc + 0x54) = 0;
    return 0;
}

typedef void (__attribute__((thiscall)) *RestoreDirtyRects_t)(
        void *, void *, uint8_t);
// 0x004fee80: thiscall ECX=tracker + (void *srcSurface, uint8_t page), RET 8
// (dialogs.cpp:779 twin). Blits counts[page] rects BACKWARDS from index
// count-1 to 0 (0x004fee96-0x004fef07); g_bSoftwareBlit [0x005b7fe4] == 0 ->
// destination = g_pBackBuffer_5fe230 vtable slot +0x14 (stdcall Blt with the
// source surface arg pushed); counts[page] reset to 0 at 0x004fef0e.
// M145-13 (session 592), row t3_s0173 TRUE on all three points: (a) 1/4 of the
// cases set g_bSoftwareBlit_5b7fe4 = 1, running the software leg
// (0x004feeb4-0x004feed4, CALL 0x00502220 with ECX=arg2 src surface, EDX=
// srcRect, stack back/dstRect/flags 1) - the src/dst RECT pairs are pinned to
// EQUAL sizes per entry so the callee's width/height guards (0x0050222c) pass
// and both GetSurfaceDesc calls run (the log proves it), then the bpp gate
// bails (see DrGetDesc above); with the software flag the arg2 surface must be
// non-NULL (0x0050229d derefs its vtable), so the NULL-src arm is kept for
// hardware cases only; (b) arg2 is a real mock surface in 3/4 of the hardware
// cases and its pointer is logged next to the NULL fx arg, so a swap at
// 0x004feef0/0x004feede is caught; (c) each page now has its OWN rect arrays
// (distinct base pointers hashed through DrBlt), so indexing [T+8]/[T+0xc] with
// the wrong page is caught.
RE_SELFTEST(0x004fee80, "CDirtyRectTracker_RestoreDirtyRectsFromSurface", 300)
{
    uint8_t *tr = (uint8_t *)st.buf(0, 0x10);
    int32_t *counts = (int32_t *)st.buf(1, 4 * 4);
    void **vt = (void **)st.buf(2, 0x90);            // recording vtable (ffc10 size)
    memset(vt, 0, 0x90);
    vt[0x14 / 4] = (void *)&DrBlt;
    vt[0x58 / 4] = (void *)&DrGetDesc;
    RECT **srcPtrs = (RECT **)st.buf(3, 4 * 4);
    RECT **dstPtrs = (RECT **)st.buf(4, 4 * 4);
    RECT *srcRects = (RECT *)st.buf(5, 4 * 8 * 16);  // 4 pages x 8 rects
    RECT *dstRects = (RECT *)st.buf(6, 4 * 8 * 16);
    memset(srcRects, 0, 4 * 8 * 16);
    memset(dstRects, 0, 4 * 8 * 16);
    g_drN = 0;
    memset(g_drLog, 0, sizeof g_drLog);
    for (int i = 0; i < 4; ++i) {
        counts[i] = (int32_t)st.range(0, 8);
        srcPtrs[i] = srcRects + i * 8;               // DISTINCT base per page
        dstPtrs[i] = dstRects + i * 8;
        for (int j = 0; j < 8; ++j) {                // equal src/dst sizes (SW guards)
            RECT *r1 = srcPtrs[i] + j, *r2 = dstPtrs[i] + j;
            r1->left = r2->left = 10 + j;
            r1->top = r2->top = 20 + j;
            r1->right = r2->right = 30 + j;          // w = 20
            r1->bottom = r2->bottom = 40 + j;        // h = 20
        }
    }
    *(void **)(tr + 0x04) = counts;
    *(void **)(tr + 0x08) = srcPtrs;
    *(void **)(tr + 0x0c) = dstPtrs;

    void *back = st.buf(7, 0x10);                    // back buffer + src surface (8 each)
    void *srcf = (uint8_t *)back + 8;
    *(void **)back = vt;
    *(void **)srcf = vt;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)back;

    int isSw = (st.range(0, 3) == 0);                // (a) software leg 1/4
    g_bSoftwareBlit_5b7fe4 = (uint8_t)(isSw ? 1 : 0);
    void *srcArg = (!isSw && st.range(0, 3) == 0) ? nullptr : srcf;  // (b)
    st.call<RestoreDirtyRects_t>(tr, srcArg, (uint8_t)st.range(0, 3));
    st.ret(g_drN);
    st.ret_bytes(g_drLog, sizeof g_drLog);
}

typedef void (__attribute__((thiscall)) *DrawTextLine_t)(
        void *, const char *, void *, int32_t, int32_t, uint8_t, int32_t);
// 0x004ffc10: thiscall ECX=self + (text, sfc, x, y, flags byte, maxw), RET 0x18.
// GetSurfaceDesc (arg2 vtable +0x58) into the 0x6c frame; flags & 0x80 pre-trim
// block: with bit 0x8 also set it heap-copies the string (Mem_Alloc 0x00523420
// 0x004ffcb0, freed at 0x004fff35) and truncates it to maxw (via 0x00500550);
// with only 0x80 it stops at the first char wider than maxw. flags & 0x8 right
// align, 0x1 center x, 0x2 center y (via max glyph width+height at
// 0x004ffd7e-0x004ffddd). Blit arm per char (0x004ffe8d): g_bSoftwareBlit == 0
// -> arg2 vtable +0x1c BltFast with src rect from glyph +0x04/+0x08/+0x0c/+0x10
// and rec+0x08 as the source surface; x advance = glyph+0x0c + tracking
// (int8)rec+0x21b (0x004ffef1); space char advances by (int8)rec+0x21c only.
// Bounds vs desc +0xc/+0x08 gates the blit (0x004ffe76/0x004ffe89). Tail:
// self+0x3310 = final x, self+0x3314 = y (0x004fff19-0x004fff26).
// M143r-8 (review 1126 blind row): the old test threw away the blit payload (the
// shared mock slots ignored every argument) and never ran the software-blit arm
// (g_bSoftwareBlit_5b7fe4 = 0 in the clean image), so a wrong src RECT
// (m->srcY/srcX/width/height at 0x004ffe3e-0x004ffe60), a wrong dst x/y
// (0x004ffed0-0x004ffee9), a wrong BltFast flag (imm 0x11) or the two legs
// swapped would all have passed. The slots below RECORD what the call site
// pushed (stdcall, RET matches the 1998 COM sites: +0x1c RET 0x18, +0x58 RET 8),
// and 1 case in 4 sets g_bSoftwareBlit_5b7fe4 = 1 so the 0x004ffe8d leg runs:
// Surface_SoftwareBlit 0x00502220 GetSurfaceDescs BOTH surfaces (the atlas at
// rec+0x08 and the target) and bails at the pixel-format test because the mock
// leaves dwRGBBitCount 0 -> NullSub_00403f60 (Ghidra this session: an empty
// function, no fault) and return 0. The log then shows the two +0x58 calls and
// no BltFast - the proof that the software leg's rect build and call ran.
static uint32_t g_blitLog[48];
static int g_blitN;
static void blitLog(uint32_t v)
{
    if (g_blitN < 48)
        g_blitLog[g_blitN++] = v;
}

static int32_t __attribute__((stdcall)) RecSfc_QueryInterface(void *self, const void *riid, void **out)
{ blitLog(0x005100u); blitLog((uint32_t)(uintptr_t)self); blitLog((uint32_t)(uintptr_t)riid);
  if (out) *out = nullptr;
  return 0; }
static uint32_t __attribute__((stdcall)) RecSfc_Release(void *self)
{ blitLog(0x005200u); blitLog((uint32_t)(uintptr_t)self); return 0; }
static int32_t __attribute__((stdcall)) RecSfc_Blt(void *self, void *dst, void *srcSfc, void *fx,
                                                   uint32_t flags, void *cb)
{ blitLog(0x005114u); blitLog((uint32_t)(uintptr_t)self); blitLog((uint32_t)(uintptr_t)dst);
  blitLog((uint32_t)(uintptr_t)srcSfc); blitLog(flags); blitLog((uint32_t)(uintptr_t)cb); return 0; }
static int32_t __attribute__((stdcall)) RecSfc_BltFast(void *self, int32_t x, int32_t y, void *srcSfc,
                                                       const int32_t *rc, uint32_t flags)
{ blitLog(0x00511Cu); blitLog((uint32_t)(uintptr_t)self); blitLog((uint32_t)x); blitLog((uint32_t)y);
  blitLog((uint32_t)(uintptr_t)srcSfc);
  if (rc) { blitLog((uint32_t)rc[0]); blitLog((uint32_t)rc[1]); blitLog((uint32_t)rc[2]); blitLog((uint32_t)rc[3]); }
  blitLog(flags); return 0; }
static int32_t __attribute__((stdcall)) RecSfc_GetDesc(void *self, void *desc)
{ blitLog(0x005580u); blitLog((uint32_t)(uintptr_t)self);
  *(uint32_t *)((uint8_t *)desc + 0x08) = 480;      // height (the 0x004ffe76/89 bounds)
  *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;      // width
  return 0; }
static int32_t __attribute__((stdcall)) RecSfc_Lock(void *self, void *r, void *desc, uint32_t f, void *unused)
{ blitLog(0x005640u); blitLog((uint32_t)(uintptr_t)self); blitLog(f);
  if (desc) *(uint32_t *)((uint8_t *)desc + 0x24) = (uint32_t)(uintptr_t)g_mockLocked;
  return 0; }
static int32_t __attribute__((stdcall)) RecSfc_Unlock(void *self, void *unused)
{ blitLog(0x005800u); blitLog((uint32_t)(uintptr_t)self); return 0; }

RE_SELFTEST(0x004ffc10, "CFontManager_DrawTextLine", 300)
{
    uint8_t *rec;
    g_blitN = 0;
    memset(g_blitLog, 0, sizeof g_blitLog);
    // 0x90, not 0x80: slot +0x80 (Unlock) lives at byte offset 0x80, and an
    // 0x80-byte buffer there runs into the harness's guard page (the first run
    // of this test faulted in every case for exactly that reason).
    void **vt = (void **)st.buf(2, 0x90);           // recording mock (old MakeSfcVtbl)
    memset(vt, 0, 0x90);
    vt[0]                = (void *)&RecSfc_QueryInterface;
    vt[0x08 / 4]         = (void *)&RecSfc_Release;
    vt[0x14 / 4]         = (void *)&RecSfc_Blt;
    vt[0x1c / 4]         = (void *)&RecSfc_BltFast;
    vt[0x58 / 4]         = (void *)&RecSfc_GetDesc;
    vt[0x64 / 4]         = (void *)&RecSfc_Lock;
    vt[0x74 / 4]         = (void *)&MockSfc_Palette;   // shared mock (unused by this fn)
    vt[0x80 / 4]         = (void *)&RecSfc_Unlock;
    uint8_t *sfc = (uint8_t *)st.buf(3, 8);
    *(void **)sfc = vt;
    uint8_t *atlas = (uint8_t *)st.buf(6, 8);       // the glyph atlas (rec+0x08)
    *(void **)atlas = vt;
    uint8_t *mgr = make_mgr(st, atlas, &rec);

    char *text = (char *)st.buf(4, 32);
    int len = (int)st.range(0, 24);
    for (int i = 0; i < len; ++i) text[i] = (char)st.range(32, 122);
    text[len] = 0;
    const char *argStr = (st.range(0, 7) == 0) ? nullptr : text;
    int v80 = (int)st.range(0, 3);                       // the existing 0x80-bit draw
    uint8_t flags = (uint8_t)((v80 == 0 ? 0x80 : 0) | st.range(0, 0xf));
    // 142-fix-6 arm (1 case in 4: the v80==3 cases, NO extra st.range draw so the
    // per-case input stream stays identical to the old test - chunk processes share
    // the heap and later tests' fixtures depend on it; an extra draw here made the
    // st_dialogs 00507080 NONDET flake fire in the same chunk):
    // EMPTY text with the record slot self+8 = NULL. The 1998 code NUL-tests before
    // ever dereferencing [EBX+8] (0x004ffdeb TEST AL,AL / JZ 0x004fff19; the 0x80/0x8
    // trim guard 0x004ffc64 and the 0x2 guard 0x004ffd89 likewise; GetStringWidth("")
    // returns at 0x00500565-0x00500567 without touching rec), so the original RETURNS
    // (storing self+0x3310/0x3314 plus the copy alloc/free leg when bit 0x8 is set...
    // v80==3 keeps 0x80 clear, so no copy leg) while the pre-fix rebuild faulted on
    // the hoisted rec+0x18 load.
    if (v80 == 3) {
        text[0] = 0;
        argStr = text;
        *(uint32_t *)(mgr + 0x08) = 0;
    }
    st.ignore(0x0056f930, 0x500);   // heap copy at 0x004ffcb0 (stats only)
    // 1 case in 4 takes the software-blit leg (0x004ffe8d TEST [0x005b7fe4]).
    // Raw store: g_bSoftwareBlit_5b7fe4 is a RE_GLOBAL macro (globals.h:2982).
    *(uint8_t *)(uintptr_t)0x005b7fe4 = (uint8_t)(st.range(0, 3) == 0 ? 1 : 0);

    st.call<DrawTextLine_t>(mgr, argStr, sfc,
                            ((int32_t)st.range(0, 660) - 20), ((int32_t)st.range(0, 500) - 20),
                            flags, (int32_t)st.range(0, 400));
    st.ret(g_blitN);                                 // how many slot calls ran
    st.ret_bytes(g_blitLog, sizeof g_blitLog);       // and their arguments
}

typedef void (__attribute__((thiscall)) *DrawFormattedInt_t)(
        void *, int32_t, void *, int32_t, int32_t, uint8_t, int32_t);
// 0x004fff50: thiscall ECX=self + (value, sfc, x, y, flags byte, extra), RET
// 0x18. flags & 0x40 -> HH:MM:SS via magic IMUL divisions (0x10624dd3/0x91a2b3c5,
// /3600 IDIV, /100, /60 - 0x004fff65-0x0050004e), "%d:%02d" (0x0056e368) and
// "%d:"? (0x0056e360) through CRT 0x00528320 into the .data scratch
// g_SoundErrBuf 0x005b7e58; else plain "%d" (0x0054a758). Then CALL 0x004ffc10
// (0x00500097) with that text, sfc/x/y/flags from args, maxw 0.
RE_SELFTEST(0x004fff50, "CFontManager_DrawFormattedIntOrTime", 300)
{
    uint8_t *rec;
    void **vt = MakeSfcVtbl(st, 2, false);
    uint8_t *sfc = (uint8_t *)st.buf(3, 8);
    *(void **)sfc = vt;
    uint8_t *mgr = make_mgr(st, nullptr, &rec);
    uint8_t flags = (uint8_t)((st.range(0, 1) ? 0x40 : 0) | st.range(0, 3));

    st.call<DrawFormattedInt_t>(mgr, (int32_t)st.range(0, 10000000), sfc,
                                (int32_t)st.range(0, 400), (int32_t)st.range(0, 400),
                                flags, 0);
}

typedef void (__attribute__((thiscall)) *DrawVert_t)(
        void *, const char *, void *, int32_t, int32_t);
// 0x005000b0: thiscall ECX=self + (text, sfc, x, y), RET 0x10. Per char: space
// -> y += (int8)rec+0x21d; else glyph centered x = x - glyphWidth/2
// (0x0050016f SAR 1), gate vs desc +0xc/+0x08, BltFast this=arg2 (slot +0x1c)
// src rec+0x08; y advance = (int8)rec+0x21e + glyph+0x10 (0x005001e2). NULL
// text skips everything. Tail writes self+0x3310/+0x3314 (0x00500212-0x00500220).
RE_SELFTEST(0x005000b0, "CFontManager_DrawVerticalTextCentered", 300)
{
    uint8_t *rec;
    void **vt = MakeSfcVtbl(st, 2, false);
    uint8_t *sfc = (uint8_t *)st.buf(3, 8);
    *(void **)sfc = vt;
    uint8_t *mgr = make_mgr(st, nullptr, &rec);
    char *text = (char *)st.buf(4, 28);
    int len = (int)st.range(0, 20);
    for (int i = 0; i < len; ++i) text[i] = (char)st.range(32, 122);
    text[len] = 0;
    int a7 = (int)st.range(0, 7);                        // the existing NULL-arg draw
    const char *argStr = (a7 == 0) ? nullptr : text;
    // 142-fix-6 arm (1 case in 8: the a7==3 cases, NO extra st.range draw - the
    // chunk process shares the heap and later fixtures depend on the draw stream):
    // empty text + record slot self+8 = NULL. The 1998 NUL test 0x005000f3-
    // 0x005000f5 `JZ 0x00500212` runs BEFORE the first [ESI+8] read (0x005000ff/
    // 0x00500110), so the original stores self+0x3310/0x3314 and returns; the
    // pre-fix rebuild faulted on the hoisted rec[0x18]/rec[0x21a] loads.
    if (a7 == 3) {
        text[0] = 0;
        argStr = text;
        *(uint32_t *)(mgr + 0x08) = 0;
    }
    st.call<DrawVert_t>(mgr, argStr, sfc,
                        (int32_t)st.range(0, 640), (int32_t)st.range(0, 480));
}

// 0x00500240: thiscall ECX=self + (text, sfc, x, y), RET 0x10. First pass sums
// the string height into SI (16-bit accumulation, glyph+0x10 WORD + tracking
// rec+0x21e, space = (int8)rec+0x21d), then walks the string from the tail while
// y-height < arg4 (0x005002de-0x0050033c) and calls 0x005000b0 (0x0050035b)
// with the remaining substring pointer, arg2, arg3 and the adjusted y.
RE_SELFTEST(0x00500240, "CFontManager_DrawVerticalTextBottomAligned", 300)
{
    uint8_t *rec;
    void **vt = MakeSfcVtbl(st, 2, false);
    uint8_t *sfc = (uint8_t *)st.buf(3, 8);
    *(void **)sfc = vt;
    uint8_t *mgr = make_mgr(st, nullptr, &rec);
    char *text = (char *)st.buf(4, 28);
    int len = (int)st.range(0, 20);
    for (int i = 0; i < len; ++i) text[i] = (char)st.range(32, 122);
    text[len] = 0;
    int a7 = (int)st.range(0, 7);                        // the existing NULL-arg draw
    const char *argStr = (a7 == 0) ? nullptr : text;
    // 142-fix-6 arm (1 case in 8: the a7==3 cases, NO extra st.range draw - see
    // the 0x005000b0 note): empty text + record slot self+8 = NULL. Pass 1
    // NUL-tests at 0x0050027a-0x0050027e before its first [EBX+8] read (0x00500284),
    // pass 2 is guarded by the y-test/NUL-test at 0x005002e5-0x005002f2, so the
    // original reaches the tail and calls 0x005000b0 (which is itself rec-clean
    // for ""; see its test) - the pre-fix rebuild faulted on the hoisted
    // rec[0x21d]/rec[0x18] loads (sweep: new READ_UNMAPPED at +0x66).
    if (a7 == 3) {
        text[0] = 0;
        argStr = text;
        *(uint32_t *)(mgr + 0x08) = 0;
    }
    st.call<DrawVert_t>(mgr, argStr, sfc,
                        (int32_t)st.range(0, 640), ((int32_t)st.range(0, 680) - 200));
}

typedef void (__attribute__((thiscall)) *DrawWrappedBox_t)(
        void *, const char *, void *, int32_t, int32_t, int32_t, int32_t, uint32_t);
// 0x00500370: thiscall ECX=self + (text, sfc, left, top, right, bottom, flags),
// RET 0x1c. Calls WrapString 0x00500730 (width right-left, height bottom-top)
// -> heap line array (balanced: every line + the array freed at 0x00500506-
// 0x0050053b; stats ignored). Vertical anchor: flags 0x20 bottom (box bottom -=
// lines*lineHeight), 0x2 middle, else top; per line: 0x8 right-align, 0x1 center
// via 0x00500550; per-line max glyph height scan stops when past bottom
// (0x005004b5-0x005004bd); each line goes through 0x004ffc10 with flags 0
// (0x005004cf).
RE_SELFTEST(0x00500370, "CFontManager_DrawWrappedTextBox", 200)
{
    uint8_t *rec;
    void **vt = MakeSfcVtbl(st, 2, false);
    uint8_t *sfc = (uint8_t *)st.buf(3, 8);
    *(void **)sfc = vt;
    uint8_t *mgr = make_mgr(st, nullptr, &rec);
    char *text = (char *)st.buf(4, 64);
    int len = (int)st.range(0, 48);
    for (int i = 0; i < len; ++i) text[i] = (st.range(0, 4) == 0) ? ' ' : (char)st.range(65, 90);
    text[len] = 0;
    st.ignore(0x0056f930, 0x500);

    int32_t left = (int32_t)st.range(0, 100);
    int32_t top = (int32_t)st.range(0, 100);
    st.call<DrawWrappedBox_t>(mgr, text, sfc, left, top,
                              left + (int32_t)st.range(40, 200),
                              top + (int32_t)st.range(0, 200),
                              (uint32_t)st.range(0, 0x2b));
}

typedef int32_t (__attribute__((thiscall)) *WrappedTextHeight_t)(
        void *, const char *, int32_t);
// 0x005008e0: thiscall ECX=self + (text, width), RET 8. Calls 0x00500730 with
// (int16 MOVSX)[0x005b7834] as the height cap and a stack out-count; frees
// every line + the array (0x0050090d-0x00500943, balanced -> stats ignored);
// returns (int8)rec+0x21d * count (0x00500949-0x00500950). NULL lines array ->
// return 0 (0x00500904).
RE_SELFTEST(0x005008e0, "CFontManager_GetWrappedTextHeight", 200)
{
    uint8_t *rec;
    uint8_t *mgr = make_mgr(st, nullptr, &rec);
    char *text = (char *)st.buf(2, 64);
    int len = (int)st.range(0, 48);
    for (int i = 0; i < len; ++i) text[i] = (st.range(0, 4) == 0) ? ' ' : (char)st.range(65, 90);
    text[len] = 0;
    const char *argStr = (st.range(0, 7) == 0) ? nullptr : text;
    g_nScreenHeight_5b7834 = 480;
    st.ignore(0x0056f930, 0x500);
    st.ret(st.call<WrappedTextHeight_t>(mgr, argStr, (int32_t)st.range(20, 300)));
}

typedef uint8_t *(__attribute__((thiscall)) *LockBits_t)(void *);
// 0x00500b40: thiscall ECX=surface, RET 0. Lock slot +0x64 (rect NULL, flags 1)
// on a 0x6c stack desc; hr written to [0x005b3a50]; hr != 0 -> fatal
// (0x00403f60 + 0x004ad770) - mock returns 0. Returns desc+0x24 (0x00500b76).
RE_SELFTEST(0x00500b40, "LockSurfaceAndGetBits", 100)
{
    void **vt = MakeSfcVtbl(st, 0, false);
    uint8_t *sfc = (uint8_t *)st.buf(1, 8);
    *(void **)sfc = vt;
    g_mockLocked = st.buf(2, 64);
    st.ret(st.call<LockBits_t>(sfc));
}

typedef uint8_t *(__attribute__((fastcall)) *LockWithDesc_t)(void *, void *);
// 0x00500b80: fastcall ECX=surface, EDX=caller desc; desc[0] := 0x6c (0x00500b87)
// then the same Lock; returns desc+0x24 (0x00500bb0).
RE_SELFTEST(0x00500b80, "LockSurfaceAndGetPixelsWithDesc", 100)
{
    void **vt = MakeSfcVtbl(st, 0, false);
    uint8_t *sfc = (uint8_t *)st.buf(1, 8);
    *(void **)sfc = vt;
    uint8_t *desc = (uint8_t *)st.buf(2, 0x6c);
    st.fill(desc, 0x6c);
    g_mockLocked = st.buf(3, 64);
    st.ret(st.call<LockWithDesc_t>(sfc, desc));
}

typedef uint8_t *(__attribute__((fastcall)) *QuickSurfaceCreate_t)(int32_t, int32_t);
// 0x00500bc0: fastcall ECX = width, EDX = height, RET 0. factory
// g_pSfcFactory_5fe224 slot +0x18 CreateSurface(desc, &temp, 0) -> hr to
// [0x005b3a50]; temp slot 0 QueryInterface(riid 0x0053b7f0, &final) -> temp
// Release (+0x8, return ignored); hr again; final slot +0x74 palette call
// ([0x005b7a88], 8); returns final (0x00500c80). Every error/fatal arm needs a
// non-zero hr - mocks always return 0 (DD_OK).
RE_SELFTEST(0x00500bc0, "QuickSurfaceCreate", 100)
{
    void **facVtbl = (void **)st.buf(0, 0x80);
    memset(facVtbl, 0, 0x80);
    facVtbl[0x18 / 4] = (void *)&MockFactory_CreateSurface;
    uint8_t *factory = (uint8_t *)st.buf(1, 8);
    *(void **)factory = facVtbl;
    void **sfcVtbl = MakeSfcVtbl(st, 2, false);
    g_mockTempSfc = st.buf(3, 8);
    *(void **)g_mockTempSfc = sfcVtbl;
    g_mockFinalSfc = st.buf(4, 8);
    *(void **)g_mockFinalSfc = sfcVtbl;
    g_pSfcFactory_5fe224 = factory;
    st.ret(st.call<QuickSurfaceCreate_t>((int32_t)st.range(1, 512),
                                         (int32_t)st.range(1, 512)));
}
