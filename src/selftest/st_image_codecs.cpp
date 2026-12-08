// Differential self-tests for the image codec loaders (M138c):
//   src/game/image_lbm.cpp  (LBM_UnpackByteRun1, LBM_PackByteRun1, LBM_FindChunk)
//   src/game/image_pcx.cpp, src/game/image_gif.cpp, src/game/image_flic.cpp
//
// The stream objects are the CVirtualFile-like streams returned by VFS_Open. Their vtable
// methods are GCC thiscall: ECX = stream, stack args CLEANED BY THE CALLEE (every original
// call site seen this session - 0x005395f0, 0x00539570, 0x00538d10, 0x00539040, and
// 0x00538dd0 per the audit pack - has NO ADD ESP after `CALL [reg + slot]`).
// Vtable slots used (offsets from the CALL sites in the asm of the functions under test):
//   +0x10 Seek(offset, origin), +0x1c ReadByte(), +0x20 Read(buf, size, count),
//   +0x2c Write(buf, size, count), +0x34 CheckError().
// After every Read/ReadByte the original caller invokes CVirtualFile_NotifyReadCallbacks
// (0x004de290) with ECX = stream, and after every Write CVirtualFile_NotifyWrite (0x004de2c0);
// both walk an observer chain stored in the stream object - the 0xf0 zeroed bytes below keep
// them walking nothing but null pointers (same layout as the passing st_image_dispatch mock).
#include "../core/selftest.h"
#include <string.h>

namespace {

struct MockImageStream {
    void **vtable;               // +0x00
    uint8_t zeroedFields[0xf0];  // +0x04..0xf3: NotifyRead/NotifyWrite walk only nulls
    uint8_t *data;               // +0xf4: stream byte buffer (in st.buf)
    uint32_t pos;                // +0xf8
    uint32_t len;                // +0xfc bytes readable
    uint32_t cap;                // +0x100 bytes writable
    uint32_t err;                // +0x104 sticky error (CheckError returns it)
};

int __attribute__((thiscall)) Mock_Seek(MockImageStream *self, int offset, int origin)
{
    unsigned int next;
    if (origin == 0) {
        next = (unsigned int)offset;
    } else if (origin == 1) {
        next = self->pos + (unsigned int)offset;
    } else {
        next = self->len + (unsigned int)offset;
    }
    if (next > self->len) {
        next = self->len;
        self->err = 1;
    }
    self->pos = next;
    return 0;
}

int __attribute__((thiscall)) Mock_ReadByte(MockImageStream *self)
{
    if (self->pos < self->len) {
        return (int)(unsigned char)self->data[self->pos++];
    }
    self->err = 1;
    return -1;
}

size_t __attribute__((thiscall)) Mock_Read(MockImageStream *self, void *buf, size_t size, size_t count)
{
    if (size == 0 || count == 0) {
        return 0;
    }
    size_t total = size * count;
    if (self->pos + total <= self->len) {
        memcpy(buf, self->data + self->pos, total);
        self->pos += (unsigned int)total;
        return count;
    }
    unsigned int avail = (self->pos < self->len) ? (self->len - self->pos) : 0;
    if (avail > 0) {
        memcpy(buf, self->data + self->pos, avail);
        self->pos += avail;
    }
    self->err = 1;
    return avail / size;
}

size_t __attribute__((thiscall)) Mock_Write(MockImageStream *self, const void *buf, size_t size, size_t count)
{
    if (size == 0 || count == 0) {
        return 0;
    }
    size_t total = size * count;
    if (self->pos + total <= self->cap) {
        memcpy(self->data + self->pos, buf, total);
        self->pos += (unsigned int)total;
        if (self->pos > self->len) {
            self->len = self->pos;
        }
        return count;
    }
    self->err = 1;
    return 0;
}

int __attribute__((thiscall)) Mock_CheckError(MockImageStream *self)
{
    return (int)self->err;
}

// Build the mock at buf slot `slot_stream`, vtable in `slot_vt`; data buffer supplied by the caller.
MockImageStream *MakeMockStream(re_st_ctx &st, int slot_stream, int slot_vt,
                                uint8_t *data, unsigned int len, unsigned int cap)
{
    void **vtbl = (void **)st.buf(slot_vt, 16 * sizeof(void *));
    vtbl[4]  = (void *)&Mock_Seek;
    vtbl[7]  = (void *)&Mock_ReadByte;
    vtbl[8]  = (void *)&Mock_Read;
    vtbl[11] = (void *)&Mock_Write;
    vtbl[13] = (void *)&Mock_CheckError;

    MockImageStream *s = (MockImageStream *)st.buf(slot_stream, sizeof(MockImageStream));
    s->vtable = vtbl;
    s->data = data;
    s->pos = 0;
    s->len = len;
    s->cap = cap;
    s->err = 0;
    return s;
}

} // namespace

// ---------------------------------------------------------------------------
// image_lbm.cpp
// ---------------------------------------------------------------------------

// RE_SELFTEST_SKIP(0x00538340): LBM_Load opens the file through VFS_Open (0x004dbcf0, thiscall on
// g_pFileManager_5eaec0) and allocates the pixel buffer via Mem_Alloc (0x00523420) - needs the real
// file manager / heap; headless test not possible (Ghidra callee list of 0x00538340).

// RE_SELFTEST_SKIP(0x00538930): LBM_Save opens the file through VFS_Open (0x004dbcf0) and writes via
// LBM_PackByteRun1 (0x00538dd0, covered below); needs the real file manager (Ghidra callee list).

// ---------------------------------------------------------------------------
// image_pcx.cpp
// ---------------------------------------------------------------------------

typedef void (__cdecl *PCX_ReadHeader_t)(void *header, void *stream);
// Asm 0x00539150: cdecl(header,stream); writes [0x005f0704]=0x00539540, then 128 single bytes into
// the header: 4 bytes 0..3, words at 4,6,8,a,c,e (via CALL [0x005f0704] = ImageStream_ReadUInt16LE),
// 48 bytes at 0x10, bytes 0x40/0x41, words 0x42..0x48, 54 bytes at 0x4a. No return value.
RE_SELFTEST(0x00539150, "PCX_ReadHeader", 200)
{
    uint8_t *raw = (uint8_t *)st.buf(2, 128);
    st.fill(raw, 128);
    uint8_t *hdr = (uint8_t *)st.buf(3, 128);
    st.fill(hdr, 128);
    MockImageStream *stream = MakeMockStream(st, 0, 1, raw, 128, 128);
    st.call<PCX_ReadHeader_t>(hdr, stream);
}

typedef short (__cdecl *PCX_DecodeScanline_t)(uint8_t *dst, uint16_t bytes_per_line, void *stream);
// Asm 0x00539270: cdecl(dst,bpl,stream); 16-bit BP=bpl, SI=output index, [E-0x4]=total written.
// Carry-over RLE state from globals 0x005f070c (count) / 0x005f0710 (value) drives the first loop;
// new headers via Stream_ReadByte (0x005395f0); marker (AL&0xc0)==0xc0 -> run of AL&0x3f, else a
// 1-byte literal. Returns AX = total, or AX|=0xffff (-1) when stream CheckError slot +0x34 != 0
// (0x00539326..0x0053933b), or (total - leftover CL) at 0x00539315 when bpl fills mid-run.
RE_SELFTEST(0x00539270, "PCX_DecodeScanline", 300)
{
    RE_GLOBAL(uint8_t, 0x005f070c) = 0; // g_PcxRleCount  (src/data/globals.h:3593)
    RE_GLOBAL(uint8_t, 0x005f0710) = 0; // g_PcxRleValue  (src/data/globals.h:3594)
    uint16_t bpl = (uint16_t)st.range(1, 32);
    uint8_t *rle = (uint8_t *)st.buf(2, 128);
    uint32_t sp = 0;
    // Seed a carry-over RLE state 15% of the time (the function reads the globals first).
    if (st.range(0, 6) == 0) {
        RE_GLOBAL(uint8_t, 0x005f070c) = (uint8_t)st.range(1, 8);
        RE_GLOBAL(uint8_t, 0x005f0710) = (uint8_t)st.rand();
    }
    int16_t left = (int16_t)bpl;
    while (left > 0 && sp + 2 < 120) {
        if (st.range(0, 1) == 0 || left == 1) {
            rle[sp++] = (uint8_t)(st.rand() & 0x3f); // literal (AL&0xc0 != 0xc0)
            left -= 1;
        } else {
            uint32_t run = st.range(1, (uint32_t)((left < 8) ? left : 8));
            rle[sp++] = (uint8_t)(0xc0 | run);
            rle[sp++] = (uint8_t)st.rand();
            left -= (int16_t)run;
        }
    }
    while (sp < 120) {
        rle[sp++] = 0x00; // more literals to fill/over-run the scanline
    }
    uint8_t *dst = (uint8_t *)st.buf(3, 64);
    st.fill(dst, 64);
    // Full stream (len 120) -> Read always succeeds; err sticky flag only set on over-read.
    MockImageStream *stream = MakeMockStream(st, 0, 1, rle, 120, 120);
    st.ret(st.call<PCX_DecodeScanline_t>(dst, bpl, stream));
}

// RE_SELFTEST_SKIP(0x00539350): PCX_Load calls VFS_Open (0x00539377 CALL 0x004dbcf0 on
// g_pFileManager_5eaec0), the CRT heap (0x00539433/0x005394d5 CALL 0x00523420 operator new,
// 0x00539422/0x005394c8 CALL 0x00523220 free) and VFS_Close (0x00539528 CALL 0x004dbd80)
// (Ghidra callee list) - needs the real file manager singleton and CRT heap; the heap pointers it
// returns through out_pixels/out_palette cannot be compared between the two sides headless.

// ---------------------------------------------------------------------------
// image_gif.cpp
// ---------------------------------------------------------------------------

typedef uint8_t (__cdecl *Stream_ReadByte_t)(void *stream);
// Asm 0x005395f0: cdecl(stream); vtable Read +0x20 (buf,1,1) with buf = its own arg1 slot
// (0x005395ff LEA/PUSH), then CALL 0x004de290 (NotifyRead); returns AL. On short Read the slot
// keeps the low byte of the stream pointer (never written) - same address on both sides.
RE_SELFTEST(0x005395f0, "Stream_ReadByte", 200)
{
    uint8_t *data = (uint8_t *)st.buf(2, 16);
    st.fill(data, 16);
    unsigned int len = st.range(0, 4) ? 16 : 0; // 20% EOF: Read short-circuits
    MockImageStream *stream = MakeMockStream(st, 0, 1, data, len, 16);
    st.ret(st.call<Stream_ReadByte_t>(stream));
}

typedef int (__cdecl *Gif_SkipSubblocks_t)(void *stream);
// Asm 0x005395a0: cdecl(stream); length via CALL 0x005395f0 (Stream_ReadByte); while len != 0:
// Seek +0x10 (PUSH 1, PUSH len -> Seek(len, 1=SEEK_CUR)), next length; terminator 0 ends the loop;
// CheckError +0x34 -> NEG/SBB -> 0 = clean, -1 = stream error.
RE_SELFTEST(0x005395a0, "Gif_SkipSubblocks", 250)
{
    uint8_t *data = (uint8_t *)st.buf(2, 128);
    uint32_t p = 0;
    uint32_t nblocks = st.range(0, 4);
    for (uint32_t b = 0; b < nblocks && p + 20 < 120; b++) {
        uint8_t sz = (uint8_t)st.range(1, 16);
        data[p++] = sz;
        for (uint8_t i = 0; i < sz; i++) {
            data[p++] = (uint8_t)st.rand();
        }
    }
    // The terminator MUST be inside len: a truncated stream makes the original's
    // Stream_ReadByte return the stale low byte of its own stream-pointer arg slot
    // (asm 0x0053960e), which is non-zero, and the skip loop at 0x005395b6 then spins
    // forever (selftest timeout seen 2026-11-19). The err/-1 arm is unreachable
    // headless for the same reason: every over-Seek re-reads that stale byte.
    data[p++] = 0;
    MockImageStream *stream = MakeMockStream(st, 0, 1, data, p, 128);
    st.ret(st.call<Gif_SkipSubblocks_t>(stream));
}

typedef int (__cdecl *Gif_ReadScreenDescriptor_t)(void *hdr, void *stream);
// Asm 0x00539620: cdecl(hdr,stream); ReadBytes (0x00539570) 3 bytes at hdr+0 and 3 at hdr+3;
// ReadUInt16LE (0x00539540) words at hdr+6,hdr+8; Stream_ReadByte at hdr+0xa (packed), +0xb, +0xc.
// If packed&0x80: ncolors = 1<<((packed&7)+1) colours, 3 bytes each at hdr+0xe (loop 0x005396a2).
// CheckError +0x34 -> 0 / -1.
RE_SELFTEST(0x00539620, "Gif_ReadScreenDescriptor", 200)
{
    uint8_t *data = (uint8_t *)st.buf(2, 1024);
    st.fill(data, 1024);
    uint8_t has_gct = st.range(0, 1) ? 0x80 : 0x00;
    uint8_t gct_bits = (uint8_t)st.range(0, 3); // (bits&7)+1 -> 2..16 colours
    data[10] = has_gct | gct_bits;
    uint32_t total = 13 + (has_gct ? (3u * (1u << (gct_bits + 1))) : 0u);
    uint8_t *hdr = (uint8_t *)st.buf(3, 1024);
    st.fill(hdr, 1024);
    MockImageStream *stream = MakeMockStream(st, 0, 1, data, total, 1024);
    st.ret(st.call<Gif_ReadScreenDescriptor_t>(hdr, stream));
}

typedef int (__cdecl *Gif_ReadImageDescriptor_t)(void *desc, void *stream);
// Asm 0x005396e0: cdecl(desc,stream); four ReadUInt16LE at desc+0x2,0x4,0x6,0x8 (desc+0x0 NEVER
// written); one Stream_ReadByte: CX = byte zero-extended stored as word at desc+0xa (0x0053972a-
// 0x0053972f); if byte&0x80: 3*(1<<((byte&7)+1)) palette bytes at desc+0xd (loop 0x0053974c).
// CheckError +0x34 -> 0 / -1.
RE_SELFTEST(0x005396e0, "Gif_ReadImageDescriptor", 200)
{
    uint8_t *data = (uint8_t *)st.buf(2, 1024);
    st.fill(data, 1024);
    uint8_t has_lct = st.range(0, 1) ? 0x80 : 0x00;
    uint8_t lct_bits = (uint8_t)st.range(0, 3);
    data[8] = has_lct | lct_bits; // the flag byte is the 9th byte read (4 words + 1 byte)
    uint32_t total = 9 + (has_lct ? (3u * (1u << (lct_bits + 1))) : 0u);
    uint8_t *desc = (uint8_t *)st.buf(3, 1024);
    st.fill(desc, 1024);
    MockImageStream *stream = MakeMockStream(st, 0, 1, data, total, 1024);
    st.ret(st.call<Gif_ReadImageDescriptor_t>(desc, stream));
}

typedef int (__cdecl *Gif_ReadPlainTextExtension_t)(void *ext, void *stream);
// Asm 0x00539790: cdecl(ext,stream); Stream_ReadByte -> ext+0x2 (block size); four ReadUInt16LE
// 0x00539540 -> words ext+0x4,6,8,a; four Stream_ReadByte -> ext+0xc..0xf; then CALL 0x005395a0
// Gif_SkipSubblocks: 0x00539813 TEST EAX,EAX - return 1 when it returned 0, and on a non-zero
// result write ext+0x14=0 and return CheckError ? -1 : 0 (0x00539827-0x0053982e).
RE_SELFTEST(0x00539790, "Gif_ReadPlainTextExtension", 200)
{
    uint8_t *data = (uint8_t *)st.buf(2, 128);
    st.fill(data, 128);
    uint32_t p = 13; // 1 block-size byte + 4 words (8) + 4 bytes = 13 field bytes
    uint32_t nblocks = st.range(0, 3);
    for (uint32_t b = 0; b < nblocks && p + 20 < 120; b++) {
        uint8_t sz = (uint8_t)st.range(1, 16);
        data[p++] = sz;
        for (uint8_t i = 0; i < sz; i++) {
            data[p++] = (uint8_t)st.rand();
        }
    }
    data[p++] = 0; // terminator inside len (see Gif_SkipSubblocks note: truncated -> stale-byte spin)
    uint8_t *ext = (uint8_t *)st.buf(3, 64);
    st.fill(ext, 64);
    MockImageStream *stream = MakeMockStream(st, 0, 1, data, p, 128);
    // 140z-V5b (session 543): the unreached 3rd block was the error tail 0x0053981f..
    // 0x00539830 (MOV byte [EDI+0x14],0 after `TEST EAX,EAX / JNZ 0x0053981f`, then the
    // second CheckError CALL [EAX+0x34] and NEG/SBB). M143s recipe, same as the sibling
    // 0x00539840 test below: the terminator stays present (no truncated-stream spin) and
    // the stream carries a sticky error, so Gif_SkipSubblocks returns non-zero at
    // 0x005395e2. 3 of 3 blocks.
    if (st.range(0, 1)) {
        stream->err = 1;
    }
    st.ret(st.call<Gif_ReadPlainTextExtension_t>(ext, stream));
}

typedef int (__cdecl *Gif_ReadApplicationExtension_t)(void *ext, void *stream);
// Asm 0x00539840: cdecl(ext,stream); TWELVE Stream_ReadByte -> ext+0x2 (block size) and
// ext+0x3..0xd (11 id/auth bytes, 0x00539847-0x005398cf); CALL 0x005395a0
// Gif_SkipSubblocks with the same return-1-if-clean logic (0x005398e3 TEST EAX,EAX /
// 0x005398e5 JNZ -> MOV byte [EDI+0x14],0 at 0x005398ef, CALL [stream vt +0x34]
// CheckError at 0x005398f7, NEG EAX / SBB EAX,EAX -> return -1 or 0).
// M143s (asm read THIS session: 0x00539840 whole, callee 0x005395a0 and 0x005395f0):
// the error branch needs Gif_SkipSubblocks to return NON-ZERO, and that only happens
// at 0x005395df when the stream's CheckError (vtable +0x34) reports a sticky error -
// the loop itself exits ONLY on a zero length byte (0x005395b2 TEST AL,AL /
// 0x005395b4 JZ). A stream with the terminator MISSING cannot be armed:
// 0x005395f0 reads into its caller's byte holder ([ESP+0xc] = the caller's [E+0x4]
// slot) and returns that stale byte unchanged when the mock Read hits EOF, so the
// skip loop re-reads the same non-zero value, Seek(+count) clamps at len and sets
// err, and both sides spin forever (the same stale-byte spin the 0x00539790 note
// names - a real malformed GIF hangs the 1998 decoder too). Arming it would hang
// the suite, so the error branch is reached the faithful way instead: the stream
// carries the sticky error a short read leaves behind (stream->err = 1), the
// terminator is present, and the 0x005398ef tail (ext+0x14 = 0 store + second
// CheckError + return -1) runs on ~half the cases. ext is st.buf 3: the +0x14 store
// is compared wholesale.
RE_SELFTEST(0x00539840, "Gif_ReadApplicationExtension", 200)
{
    uint8_t *data = (uint8_t *)st.buf(2, 128);
    st.fill(data, 128);
    memcpy(data + 1, "NETSCAPE2.0", 11); // hit the id bytes with recognizable content
    uint32_t p = 12; // 12 field bytes: ext+0x2 block size + 11 id/auth (asm 0x00539847-0x005398cf)
    uint32_t nblocks = st.range(0, 3);
    for (uint32_t b = 0; b < nblocks && p + 20 < 120; b++) {
        uint8_t sz = (uint8_t)st.range(1, 16);
        data[p++] = sz;
        for (uint8_t i = 0; i < sz; i++) {
            data[p++] = (uint8_t)st.rand();
        }
    }
    data[p++] = 0; // terminator inside len (see Gif_SkipSubblocks note)
    uint8_t *ext = (uint8_t *)st.buf(3, 64);
    st.fill(ext, 64);
    MockImageStream *stream = MakeMockStream(st, 0, 1, data, p, 128);
    if (st.range(0, 1)) {
        stream->err = 1;   // M143s: sticky error -> Gif_SkipSubblocks returns -1 (005395e2)
    }
    st.ret(st.call<Gif_ReadApplicationExtension_t>(ext, stream));
}

typedef int (__cdecl *Gif_GetBit_t)(void *stream);
// Asm 0x00539910: cdecl(stream); bit counter 0x005fc720 (1-based) is INC'd first; when it reaches
// 9: ReadByte vtable +0x1c -> EDI (NotifyRead 0x004de290 with EDX=1 unless EDI==-1), byte index
// 0x005fc718 INC'd, current byte -> 0x005fc724 (dword), bit counter := 1; when the new byte index
// == block len 0x005fc71c (0x00539952 JNZ not taken): read ANOTHER length byte (EDI++ ->
// 0x005fc71c at 0x00539968), one more ReadByte, index := 1. Result bit = (0x005fc724 >> (counter-1))
// & 1 via SHL/AND/NEG/SBB/NEG.
RE_SELFTEST(0x00539910, "Gif_GetBit", 200)
{
    uint32_t blockLen = st.range(1, 8);
    RE_GLOBAL(uint32_t, 0x005fc718) = st.range(0, blockLen); // g_GifByteIndex   (globals.h:3600)
    RE_GLOBAL(uint32_t, 0x005fc71c) = blockLen;               // g_GifBlockLen    (globals.h:3601)
    RE_GLOBAL(uint32_t, 0x005fc720) = st.range(0, 8);         // g_GifBitCount    (globals.h:3602)
    RE_GLOBAL(uint32_t, 0x005fc724) = st.rand() & 0xffu;      // g_GifCurrentByte (globals.h:3603)
    uint8_t *data = (uint8_t *)st.buf(2, 32);
    st.fill(data, 32);
    data[0] = 4; // plausible next sub-block length if a new block is pulled in
    // len 1..2: when a block pull happens, the first or second ReadByte returns -1 (EOF) and
    // covers the 0x0053992f / 0x00539975 JZ arms (notify skipped, 0x005fc724 = 0xffffffff).
    uint32_t slen = st.range(1, 2);
    MockImageStream *stream = MakeMockStream(st, 0, 1, data, slen, 32);
    st.ret(st.call<Gif_GetBit_t>(stream));
}

// RE_SELFTEST_SKIP(0x005399c0): Gif_GetCode reaches CRT fflush - 0x005399f6 CALL 0x0052fab0
// (fflush(stdout); stdout block 0x0056fd60) (Ghidra callee list of 0x005399c0) - CRT stdio is not
// initialised in the headless self-test process.

// RE_SELFTEST_SKIP(0x00539a10): Gif_Load calls VFS_Open (0x00539a37 CALL 0x004dbcf0) and
// VFS_Close (0x00539aa6/0x00539b4a CALL 0x004dbd80) on g_pFileManager_5eaec0 (Ghidra callee list).

// ---------------------------------------------------------------------------
// image_flic.cpp
// ---------------------------------------------------------------------------

// Asm 0x0053a4f0 read this session: Flic_Close is `PUSH &pFile; MOV ECX,[0x005eaec0];
// CALL 0x004dbd80 (RET 0x4); XOR EAX,EAX; RET` - the work is all in VFS_CloseFile.
// Asm 0x004dbd80 (VFS_CloseFile) read this session: it walks the manager's open-file registry
// (nodes at manager+0x04/0x0C, iterator vtables 0x0053d558/0x0053d580), calls operator new
// 0x00523420 for a registry node, invokes the stream's real CVirtualFile Close/dtor vtable slots
// (+0x4/+0x8/+0x20 and vtable slot 0 with arg 1 at 0x004dbe4f-0x004dbe59), then unlinks and frees
// nodes via 0x00523220. A st.buf mock cannot satisfy that protocol without reproducing the whole
// VFS registry; all-cases-fault is BAD, not a PASS.
// RE_SELFTEST_SKIP(0x0053a4f0): Flic_Close unconditionally calls VFS_CloseFile (0x0053a4f9 reads
// g_pFileManager 0x005eaec0; 0x0053a503 CALL 0x004dbd80) - needs the real file manager singleton
// with its open-file registry (asm above).

// RE_SELFTEST_SKIP(0x0053a400): Flic_Open calls VFS_Open (0x0053a41d CALL 0x004dbcf0) and
// VFS_Close (0x0053a48b CALL 0x004dbd80) on g_pFileManager_5eaec0 (Ghidra callee list of 0x0053a400).

// RE_SELFTEST_SKIP(0x0053a510): Flic_ReadFrame allocates its frame buffers with the CRT heap on
// every non-null path (0x0053a54f/0x0053a5a5/0x0053a60f CALL 0x00523420, free 0x0053a873 CALL
// 0x00523220 - Ghidra callee list) and keeps them in the caller-owned FlicStream record that only
// Flic_Open (0x0053a400, itself VFS-bound) builds; a headless test would have to reproduce that
// record layout. Deferred - see FABLE_QUEUE row for M138c.

typedef int (__cdecl *LBM_UnpackByteRun1_t)(void *stream, uint8_t *dst, int target_count);
// Asm 0x00538d10: cdecl(stream,dst,target); Read slot +0x20 for the header byte and the run payload;
// returns EBX = unpacked count. target <= 0 -> JLE 0x00538dbd returns 0 without pushing EDI/ESI/EBP.
RE_SELFTEST(0x00538d10, "LBM_UnpackByteRun1", 300)
{
    int target = (int)st.range(0, 66) - 2; // -2..64, includes <= 0
    uint8_t *src = (uint8_t *)st.buf(2, 256);
    uint32_t sp = 0;
    int want = (target > 0) ? target : 0;
    int produced = 0;
    // M143-C2: truncated streams (about 1 case in 3). The original reads both one-byte Reads
    // into the dst arg slot and keeps its stale byte at EOF (low byte of dst, then the last
    // header or ~hdr); the rebuild now does the same. The cut is placed after the header of a
    // literal or replicate run (never right after a 0x80 NOP header): the stale byte is then a
    // literal header or ~hdr (both < 0x80), so the EOF iterations always advance. A stale
    // 0x80 would spin forever on both sides (as Gif_SkipSubblocks above).
    bool truncate = st.range(0, 2) == 0 && want > 0;
    uint32_t cutLo = 0, cutHi = 0;   // cut range of the chosen run: [header+1, run end]
    bool haveCut = false;
    while (produced < want + 4 && sp + 34 < 256) {
        int kind = (int)st.range(0, 2);
        uint32_t hdrPos = sp;
        if (kind == 0) {
            src[sp++] = 0x80; // NOP header: consumed, no output (0x00538d4b CMP AL,0x80 JZ)
            produced += 0;
            continue;
        } else if (kind == 1) {
            uint32_t run = st.range(1, 8); // literal run: hdr 0x00..0x7f, hdr+1 bytes follow
            src[sp++] = (uint8_t)(run - 1);
            for (uint32_t i = 0; i < run; ++i) {
                src[sp++] = (uint8_t)st.rand();
            }
            produced += (int)run;
        } else {
            uint32_t run = st.range(2, 9); // replicate run: hdr 0x81..0xff -> (~hdr)+2 repeats
            src[sp++] = (uint8_t)(0x100 - (int)run);
            src[sp++] = (uint8_t)st.rand();
            produced += (int)run;
        }
        if (truncate && !haveCut && produced >= want / 2) {
            cutLo = hdrPos + 1;
            // replicate: cut before its run byte (a read run byte may be 0x80 and stay in the slot)
            cutHi = (kind == 1) ? sp : hdrPos + 1;
            haveCut = true;
        }
    }
    while (sp < 256) {
        src[sp++] = 0x00; // literal hdr 0 = 1 byte follows if the loop still needs data
    }
    uint32_t len = 256;
    if (haveCut) {
        len = st.range(cutLo, cutHi); // EOF inside or right after the chosen run
    }
    MockImageStream *stream = MakeMockStream(st, 0, 1, src, len, 256);
    uint8_t *dst = (uint8_t *)st.buf(3, 256);
    st.fill(dst, 256);
    st.ret(st.call<LBM_UnpackByteRun1_t>(stream, dst, target));
}

typedef uint32_t (__cdecl *LBM_PackByteRun1_t)(void *stream, const uint8_t *src, uint32_t count);
// Asm 0x00538dd0 (audit pack): cdecl(stream,src,count); every byte via Write slot +0x2c then
// CALL 0x004de2c0 (NotifyWrite); returns EBX = bytes written. Odd src count -> 2 zero pad bytes
// (0x00538fc9 TEST byte [E+0xc],1); odd total -> one 0x80 NOP (0x0053900a TEST BL,1).
RE_SELFTEST(0x00538dd0, "LBM_PackByteRun1", 300)
{
    uint32_t len = st.range(0, 64); // 0..64; the odd-pad branch needs odd values below
    if (st.range(0, 1)) {
        len |= 1;
    }
    uint8_t *pixels = (uint8_t *)st.buf(2, 128);
    st.fill(pixels, 128);
    if (len >= 6 && st.range(0, 1)) { // inject a replicate run of 4 to hit the 0x81..0xff encoder arm
        unsigned int off = st.range(0, len - 5);
        uint8_t v = (uint8_t)st.rand();
        for (int i = 0; i < 4; i++) {
            pixels[off + i] = v;
        }
    }
    uint8_t *out = (uint8_t *)st.buf(3, 512);
    MockImageStream *stream = MakeMockStream(st, 0, 1, out, 0, 512);
    st.ret(st.call<LBM_PackByteRun1_t>(stream, pixels, len));
}

typedef int (__cdecl *LBM_FindChunk_t)(void *stream, const char *chunk_name, uint32_t *out_size);
// Asm 0x00539040: cdecl(stream,name,out_size); Seek +0x10 to 0; strlen(name)!=4 -> 2; ReadByte
// +0x1c scan loop (-1 -> 1); on match copies 4 bytes from name+1 into out_size (MOVSD at 0x005390f0)
// then Read +0x20 (out_size+4,4,1) and byte-swaps that dword (0x00539120..0x00539147); 0 = found.
RE_SELFTEST(0x00539040, "LBM_FindChunk", 300)
{
    uint8_t *file_buf = (uint8_t *)st.buf(2, 64);
    st.fill(file_buf, 64);
    char *chunk_name = (char *)st.buf(3, 8);
    memset(chunk_name, 0, 8);
    if (st.range(0, 4) == 0) {
        memcpy(chunk_name, "BAD", 3); // strlen != 4 -> 2
    } else {
        memcpy(chunk_name, "BMHD", 4);
        if (st.range(0, 3) != 0) { // plant the id + a 4-byte big-endian size at a random offset
            unsigned int pos = st.range(0, 48);
            file_buf[pos + 0] = 'B';
            file_buf[pos + 1] = 'M';
            file_buf[pos + 2] = 'H';
            file_buf[pos + 3] = 'D';
            file_buf[pos + 4] = 0x00;
            file_buf[pos + 5] = 0x00;
            file_buf[pos + 6] = 0x00;
            file_buf[pos + 7] = 0x14;
        }
    }
    uint32_t *out_size = (uint32_t *)st.buf(4, 8);
    st.fill(out_size, 8);
    MockImageStream *stream = MakeMockStream(st, 0, 1, file_buf, 64, 64);
    st.ret(st.call<LBM_FindChunk_t>(stream, chunk_name, out_size));
}
