// src/game/font.cpp - the DAVE (.DAV) archive reader and its font-chunk helpers.
//
// Milestone I27 chunks 2+3: the 13 archive functions 0x004fd500..0x004fe620 from
// decomp/aistudio_chunks/rebuild_replies/M042_reply.txt (its names/briefs are
// hypotheses; every body below was re-checked against live Ghidra 12 disassembly
// on 2026-10-29, and the struct/global facts live in vfs.h).
//
// Deviations from the reply are listed in RE_NOTES.md under "I27 chunk 2".
// Status: builds + asm-checked; NOT yet run in game.

#include <string.h>
#include <stdint.h>
#include <stddef.h>

#include "strat.h"
#include "vfs.h"
#include "sky.h"
#include "shared_structs.h" // H2 (session 186): StratSfcDesc - one definition there
#include "../core/config.h"

// CRT allocation pair used by the archive loader.  malloc's macro form follows
// vfs.cpp (guarded, because several TUs define it); calloc 0x00523160 is called
// PUSH-count / PUSH-size / CALL / ADD ESP,8 at 0x004fd99a-0x004fd9a0 (cdecl).
#ifndef CRT_malloc
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#endif
#define CRT_calloc crt_calloc  // M124i bridge (was RE_FUNC at 0x00523160)

// Little-endian field loads from a raw on-file header (the original uses
// MOV reg,dword ptr [ESI+n] / MOV r16,[ESP+n] on already little-endian data).
static inline int16_t daveRd16(const uint8_t *p) {
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static inline int32_t daveRd32(const uint8_t *p) {
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                     ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

// ===========================================================================
// 0x004fd500  CDaveArchive_CloseGlobalFile
// No arguments, plain RET (cdecl).  It closes the shared .DAV file through the
// file manager but leaves g_daveFileHandle itself pointing at the destroyed
// object: 0x004fd501 loads the global, 0x004fd511 stores it into the LOCAL slot
// whose address is passed, 0x004fd515 CALL 0x004dbd80
// (VFS_CloseFile, thiscall RET 4, sky.h:457 - it only nulls
// the slot it is given).  Kept exactly that way.
// ===========================================================================
void CDaveArchive_CloseGlobalFile(void) {
    CVirtualFile *file = g_daveFileHandle;                        // 0x004fd501
    VFS_CloseFile(g_pFileManager, (void **)&file); // 0x004fd511/0x004fd515
}
RE_REPLACE_SIG(0x004fd500, CDaveArchive_CloseGlobalFile, "dave", "51a134fa5e");

// ===========================================================================
// 0x004fd520  CDaveArchive_GetHeaderSizeByChunkType
// __fastcall with the single argument in CL (the first three bytes read this
// session are 0F BE C1 = MOVSX EAX,CL, so only the low byte is trusted), plain
// RET (RET 0).  DEC EAX / CMP 6 / JA -> 0 for anything outside 1..7; the jump
// table slots give 1->12, 2->6, 3->20, 4->10, 5->46, 6->22, 7->18.
// Note the asymmetry with UnpackChunkHeader (0x004fd580), whose table maps type 0
// to the same handler as type 1: this function returns 0 for type 0 while the
// unpacker still parses it as an image header.  See RE_NOTES "I27 chunk 2".
// ===========================================================================
int __attribute__((fastcall)) CDaveArchive_GetHeaderSizeByChunkType(signed char chunkType) {
    static const int kHeaderSizes[7] = {12, 6, 20, 10, 46, 22, 18};
    int idx = (int)chunkType - 1;          // 0x004fd523 DEC EAX
    if ((unsigned)idx > 6u) return 0;      // 0x004fd524 CMP EAX,6 / 0x004fd527 JA
    return kHeaderSizes[idx];
}
RE_REPLACE_SIG(0x004fd520, CDaveArchive_GetHeaderSizeByChunkType, "dave", "0fbec14883");

// ===========================================================================
// 0x004fd580  CDaveArchive_UnpackChunkHeader
// __fastcall: CL = chunk type, EDX = pointer to the raw on-file header (saved to
// ESI at 0x004fd58b), one stack argument = destination CDaveChunkHeader (loaded
// into EBX at 0x004fd586 from [ESP+0x50] after SUB ESP,0x48 and 4 pushes) ->
// RET 4.
// 0x004fd58d `MOV DL,CL` copies the argument byte into DL and DL drives the rest
// of the function: the switch input (0x004fd59b MOVSX EAX,DL; CMP 7; JA ->
// 0x004fd804) and dst->chunkType (0x004fd5c9 `MOV [EBX+1],DL` in the image case,
// and the same store in every other handler) are both the ARGUMENT, not src[1].
// Every call site passes block[1] there, so the two are always equal in practice.
// The destination is first zero-filled for exactly 0x56 bytes (0x004fd590 MOV
// ECX,0x15 / REP STOSD / STOSW), so fields a handler does not touch stay 0.  A
// negative or >7 type jumps to 0x004fd804 and leaves the whole struct zero
// (chunkType 0, redirectIndex 0 - NOT -1).
// Jump table at 0x004fd810: [0] = [1] -> 0x004fd5ae image12, [2] -> 0x004fd603
// palette6, [3] -> 0x004fd638 sprite20, [4] -> 0x004fd804 (all zero),
// [5] -> 0x004fd6a3 named46, [6] -> 0x004fd707 array22, [7] -> 0x004fd78f font18.
// src[0] is the record kind and src[1] the chunk type byte in every layout below.
// ===========================================================================
void __attribute__((fastcall)) CDaveArchive_UnpackChunkHeader(
        signed char chunkType, const uint8_t *src, CDaveChunkHeader *dst) {
    memset(dst, 0, sizeof(*dst));                        // 0x004fd590-0x004fd599
    if ((int)chunkType > 7) return;                      // 0x004fd59b-0x004fd5a1
    switch (chunkType) {
    case 0:   // fall through: table slot [0] == slot [1]
    case 1: {                                           // 0x004fd5ae (12-byte header)
        dst->type            = src[0];                   // 0x004fd5c3 MOV [EBX],AL
        dst->chunkType       = (uint8_t)chunkType;       // 0x004fd5c9 MOV [EBX+1],DL
        dst->flags           = src[6];                   // 0x004fd5c5/0x004fd5cc
        dst->bpp             = src[8];
        dst->width           = daveRd16(src + 2);        // 0x004fd5ba
        dst->height          = daveRd16(src + 4);
        dst->paletteChunkIdx = daveRd16(src + 0x0a);
        dst->dataSize        = (uint32_t)((int)dst->height * (int)dst->width);
        dst->redirectIndex   = -1;
        break;
    }
    case 2:                                             // 0x004fd603 (6-byte header)
        dst->type            = src[0];
        dst->chunkType       = (uint8_t)chunkType;
        dst->width           = 0xff;                     // 256 palette entries
        dst->dataSize        = 0x2fd;
        dst->redirectIndex   = -1;
        // The original also loads src+4 into AX (0x004fd605/0x004fd611) and never
        // uses it; the load is dropped here, it has no visible effect.
        break;
    case 3:                                             // 0x004fd638 (20-byte header)
        dst->type            = src[0];
        dst->chunkType       = (uint8_t)chunkType;
        dst->redirectIndex   = daveRd32(src + 2);        // the one case that is not -1
        dst->width           = daveRd16(src + 6);        // 0x004fd679 MOV AX,[ESP+0x12] (copy at ESP+0xc)
        dst->height          = daveRd16(src + 8);
        dst->offsetX         = daveRd16(src + 0x0e);
        dst->offsetY         = daveRd16(src + 0x10);
        dst->flags           = src[0x0a];
        dst->bpp             = src[0x0c];
        dst->paletteChunkIdx = daveRd16(src + 0x12);
        dst->dataSize        = (uint32_t)((int)dst->height * (int)dst->width);
        break;
    case 4:
        // 0x004fd804 is the default target too: a 10-byte header (GetHeaderSize
        // returns 10) that unpacks to the all-zero struct, redirectIndex 0.
        break;
    case 5: {                                           // 0x004fd6a3 (46-byte header)
        // 0x004fd6a3-ae: MOV ECX,0xb / LEA EDI,[ESP+0x24] / REP MOVSD / MOVSW - the raw
        // 46 header bytes are copied to the frame FIRST, and every field store below
        // reads that copy, not src: [ESP+0x48]=copy+0x24, [ESP+0x4c]=copy+0x28,
        // [ESP+0x50]=copy+0x2c, [ESP+0x24]=copy+0x00, [ESP+0x46]=copy+0x22.
        uint8_t hdr[48];                                 // 46 copied bytes + 2 pad (below)
        memset(hdr, 0, sizeof(hdr));
        memcpy(hdr, src, 46);
        dst->dataSize        = (uint32_t)daveRd32(hdr + 0x24);  // 0x004fd6b0 -> [EBX+0x38]
        dst->type            = hdr[0];                          // 0x004fd6b4 -> [EBX]
        dst->flags           = hdr[0x22];                       // 0x004fd6c2 -> [EBX+0x2e]
        dst->paletteChunkIdx = daveRd16(hdr + 0x2c);            // 0x004fd6bb -> [EBX+0x40]
        dst->redirectIndex   = -1;                              // 0x004fd6cd/0x004fd6d6 [EBX+0x22]
        dst->chunkType       = (uint8_t)chunkType;              // 0x004fd6db [EBX+0x1] (DL = arg)
        dst->unk_3c          = (uint32_t)daveRd32(hdr + 0x28);  // 0x004fd6de/0x004fd6e6 [EBX+0x3c]
        // 0x004fd6d0-d9: LEA EDI,[ESP+0x26] / XOR EAX,EAX / OR ECX,-1 / REPNE SCASB - the
        // name is scanned for its NUL INSIDE the 46-byte frame copy (starting at +2);
        // 0x004fd6e2-e4: NOT ECX = bytes scanned (name length + 1), SUB EDI,ECX = back to
        // the name start; 0x004fd6e9-fc: LEA EDX,[EBX+0x2], REP MOVSD + REP MOVSB of that
        // count into dst->name, so the NUL IS copied and a name of >= 32 characters runs
        // over +0x22 redirectIndex and the fields after it (they are stored before the
        // copy, so the copy wins). Reproduced: the memcpy below is the last store.
        // DEVIATION (not mimickable, AGENTS.md "never read uninitialised stack"): with no
        // NUL in hdr[2..45] the 1998 scan runs PAST the frame copy into bytes it never
        // wrote (its own return address and the caller's frame, terminated by the 0x00 top
        // byte of a 0x004xxxxx pointer) and copies THOSE bytes into dst->name. Here the 48
        // -byte buffer's zero pad ends the scan instead: nameLen is capped at 44. The
        // previous C (strlen(src+2)) read the CALLER's buffer past the 46-byte header -
        // the same unbounded over-read in a different place.
        size_t nameLen = 0;
        while (hdr[2 + nameLen] != 0) ++nameLen;                // pad zeros guarantee a stop
        memcpy(dst->name, hdr + 2, nameLen + 1);
        break;
    }
    case 6:                                             // 0x004fd707 (22-byte header)
        dst->type            = src[0];
        dst->chunkType       = (uint8_t)chunkType;
        dst->flags           = src[6];
        dst->bpp             = src[8];
        dst->width           = daveRd16(src + 2);
        dst->height          = daveRd16(src + 4);
        dst->paletteChunkIdx = daveRd16(src + 0x0a);
        dst->unk_46          = daveRd16(src + 0x0c);
        dst->unk_48          = daveRd16(src + 0x0e);
        dst->unk_4a          = daveRd16(src + 0x10);
        dst->unk_4c          = daveRd16(src + 0x12);
        dst->unk_4e          = daveRd16(src + 0x14);     // sub-chunk descriptor count
        dst->dataSize        = (uint32_t)((int)dst->height * (int)dst->width);
        dst->redirectIndex   = -1;
        break;
    case 7:                                             // 0x004fd78f (18-byte header)
        dst->type            = src[0];
        dst->chunkType       = (uint8_t)chunkType;
        dst->offsetX         = daveRd16(src + 2);
        dst->offsetY         = daveRd16(src + 4);
        dst->width           = daveRd16(src + 6);
        dst->height          = daveRd16(src + 8);
        dst->unk_52          = daveRd16(src + 0x0a);
        dst->unk_54          = daveRd16(src + 0x0c);
        dst->paletteChunkIdx = daveRd16(src + 0x10);
        dst->dataSize        = (uint32_t)((int)dst->height * (int)dst->width);
        dst->redirectIndex   = -1;
        break;
    default:                                            // 0x004fd804
        return;
    }
}
RE_REPLACE_SIG(0x004fd580, CDaveArchive_UnpackChunkHeader, "dave", "83ec4833c0");

// ---------------------------------------------------------------------------
// Shared "get the one .DAV read file" block.  The original duplicates it verbatim
// inside CDaveArchive_OpenAndReadDirectory (0x004fd862-0x004fd96f) and again
// inside CDaveArchive_LoadChunkFromDisk (0x004fdbda-0x004fdce4); one helper here
// covers both.  Behaviour:
//  * if the archive path and the mode "rb" already match the globals, the file is
//    just rewound - Seek(handle,0,0) through vtable+0x10 with NO NULL check on
//    g_daveFileHandle (0x004fd8d3-0x004fd8df), then the global handle is returned;
//  * otherwise a live handle is closed first (CloseAndDestroyFile on a LOCAL copy
//    of the handle, so the global still dangles until it is overwritten two
//    instructions later - 0x004fd8f5-0x004fd904);
//  * the path is copied into the global path buffer as strlen(path)+1 bytes
//    INCLUDING the NUL (0x004fd90b-0x004fd914: OR ECX,-1 / REPNE SCASB / NOT ECX,
//    no cap; the PUSH 0x24 at 0x004fd910 is the line-number argument of
//    OpenFileAuto, pushed before the scan but popped by the RET 0x10), the
//    mode "rb"+NUL into the global mode buffer, and OpenFileAuto
//    (thiscall RET 0x10: path, mode, source file, line - sky.h:456) opens it and
//    its result becomes the new global handle (0x004fd95f-0x004fd96a).
// ---------------------------------------------------------------------------
static CVirtualFile *daveGetSharedFile(CDaveArchive *self) {
    if (strcmp(self->path, g_daveGlobalPath) == 0 &&
        strcmp(g_StrModeRb_5414a4, g_daveGlobalMode) == 0) {
        CVirtualFile *h = g_daveFileHandle;
        h->vtable->Seek(h, 0, 0);                      // 0x004fd8d3-0x004fd8df
        return g_daveFileHandle;
    }
    if (g_daveFileHandle) {
        CVirtualFile *stale = g_daveFileHandle;        // 0x004fd8f5
        VFS_CloseFile(g_pFileManager, (void **)&stale); // 0x004fd901
    }
    memcpy(g_daveGlobalPath, self->path, strlen(self->path) + 1); // 0x004fd90b-0x004fd93a, NUL included
    memcpy(g_daveGlobalMode, g_StrModeRb_5414a4, strlen(g_StrModeRb_5414a4) + 1);
    CVirtualFile *file = (CVirtualFile *)VFS_Open(
        g_pFileManager, g_daveGlobalPath, g_daveGlobalMode, g_daveSrcFile, kDaveSrcLine);
    g_daveFileHandle = file;
    return file;
}

// ===========================================================================
// 0x004fd830  CDaveArchive_OpenAndReadDirectory
// __fastcall: ECX = path string, EDX = archive, plain RET (RET 0); returns 1 on
// success, 0 when the file could not be opened.
// The path is memcpy'd into self->path as strlen(path)+1 bytes INCLUDING the NUL
// (0x004fd839-0x004fd860: OR ECX,-1 / REPNE SCASB / NOT ECX = strlen+1, then
// REP MOVSD/MOVSB).  Then the shared file is obtained, 10 bytes land at self+0x80
// (Read(handle, self+0x80, 0xa, 1) at 0x004fd983-0x004fd98e, followed by
// NotifyReadCallbacks), the count DWORD at self+0x86 sizes a calloc(count,0x1e)
// (0x004fd99a-0x004fd9ac) which becomes both entries and currentEntry, and the
// loop reads the 0x12-byte on-disk records one at a time into successive entries
// (0x004fda04-0x004fda64): the on-disk bytes are the entry's first 0x12 bytes
// verbatim, after which dataBlock/payloadPtr = 0 and freeGate = -1 are written and
// currentEntry is bumped by one entry (0x1e).  The loop bound is re-read from
// self+0x86 (signed) every iteration, as in the original.
// ===========================================================================
uint8_t __attribute__((fastcall)) CDaveArchive_OpenAndReadDirectory(char *path, CDaveArchive *self) {
    memcpy(self->path, path, strlen(path) + 1);        // 0x004fd852-0x004fd860, NUL included
    CVirtualFile *file = daveGetSharedFile(self);      // 0x004fd862-0x004fd96f
    if (!file) return 0;

    int32_t res = file->vtable->Read(file, &self->magic, 0xa, 1);
    CVirtualFile_NotifyReadCallbacks(file, res);

    CDaveDirEntry *table = (CDaveDirEntry *)CRT_calloc((size_t)DAVE_COUNT_DWORD(self), 0x1e);
    self->entries = table;
    self->currentEntry = table;
    for (int16_t i = 0; (int32_t)i < DAVE_COUNT_DWORD(self); ++i) { // counter MOVSX ECX,DI 0x004fda64, bound re-read 0x004fda55
        uint8_t raw[0x12];
        int32_t rr = file->vtable->Read(file, raw, 0x12, 1);
        CVirtualFile_NotifyReadCallbacks(file, rr);
        CDaveDirEntry *e = self->currentEntry;
        memcpy(e, raw, sizeof(raw));                   // 0x004fda0e-0x004fda2a
        e->dataBlock = 0;                              // 0x004fda36
        e->payloadPtr = 0;                             // 0x004fda3f
        e->freeGate = -1;                              // 0x004fda48
        self->currentEntry = e + 1;                    // 0x004fda5c (+0x1e)
    }
    return 1;
}
RE_REPLACE_SIG(0x004fd830, CDaveArchive_OpenAndReadDirectory, "dave", "83ec185355");

// ===========================================================================
// 0x004fda80  CDaveArchive_LoadCachedChunkHeader
// thiscall ECX = archive, plain RET (RET 0); returns 1 in AL (0x004fdb02), whose
// upper EAX bytes still hold the header size - no caller in this chunk uses them.
// No NULL check on currentEntry (0x004fda90) or on dataBlock: the caller has
// already tested dataBlock (see daveLoadOrUnpackCached).  The raw header bytes are
// re-read from the front of the cached data block (which LoadChunkFromDisk filled
// with exactly hdrSize header bytes, 0x004fdec4), copied into a frame buffer
// (0x100 bytes, only hdrSize of them used) and unpacked over self->chunkHeader.
// ===========================================================================
uint8_t __attribute__((thiscall)) CDaveArchive_LoadCachedChunkHeader(CDaveArchive *self) {
    CDaveDirEntry *entry = self->currentEntry;
    const uint8_t *block = (const uint8_t *)entry->dataBlock;
    int hdrSize = CDaveArchive_GetHeaderSizeByChunkType((signed char)block[1]);
    uint8_t raw[0x100];
    memcpy(raw, block, (size_t)hdrSize);
    CDaveArchive_UnpackChunkHeader((signed char)block[1], raw, &self->chunkHeader);
    return 1;
}
RE_REPLACE_SIG(0x004fda80, CDaveArchive_LoadCachedChunkHeader, "dave", "8bd181ec00");

// ---------------------------------------------------------------------------
// "Load it, or if it is already loaded just unpack its cached header" - the same
// five-instruction shape appears four times in this chunk: 0x004fddf3-0x004fde43
// (LoadChunkFromDisk redirect), 0x004fdfb5-0x004fe049 (LoadFontDescriptorChunk),
// 0x004fe0e5-0x004fe16e (LoadPaletteChunk) and 0x004fe4a1-0x004fe537
// (GetOrLoadChunkData).  The currentEntry slot is RE-READ after the recursive
// LoadChunkFromDisk (0x004fddfc/0x004fe4af) because that call can move the cursor
// (sub-chunk or redirect following), and the pointer it returned is stored into
// the entry the cursor now points at (0x004fdb7d).
// ---------------------------------------------------------------------------
static void daveLoadOrUnpackCached(CDaveArchive *self) {
    if (!self->currentEntry->dataBlock) {
        // The store target must be resolved from the cursor AFTER the call
        // (0x004fdb77 MOV EDX,[EBP+0xe4]; 0x004fdb7d MOV [EDX+0x16],EAX, and
        // likewise 0x004fe4af-0x004fe4b5): the load can move currentEntry to a
        // sub-chunk parent or redirect target.  A single compound assignment
        // lets GCC bind self->currentEntry BEFORE the call (found by the
        // M138d differential self-test of 0x004fe480, session 452: the rebuilt
        // side wrote the returned pointer into the OLD entry).  Keep two
        // statements.
        void *loaded = CDaveArchive_LoadChunkFromDisk(self);
        self->currentEntry->payloadPtr = loaded;
    } else {
        CDaveArchive_LoadCachedChunkHeader(self);
    }
}

// ===========================================================================
// 0x004fdb30  CDaveArchive_LoadChunkFromDisk
// thiscall ECX = archive, plain RET (RET 0); returns the payload pointer of the
// entry the cursor ends on, or NULL if the file could not be opened.
// 1) type 0x000a entry = a "sub-chunk": the entry is only a pointer into another
//    entry's payload.  The parent index is the SIGNED low word of fileOffset
//    (0x004fdb56) and the sub-descriptor index is the word at +0x0e
//    (0x004fdb4c MOV DI,[EAX+0xe]).  The parent is loaded/unpacked first, then the
//    18-byte sub-descriptor is taken from the END of the parent payload:
//    payload + (payloadSize - 18*hdrCount) + 18*subIdx, where hdrCount is the
//    parent header's +0x4e word (archive+0xd8, 0x004fdb87).  That descriptor is
//    unpacked into self->subChunkHeader (0x004fdbb6 LEA ECX,[EBP+0xe8]), NOT into
//    chunkHeader, and the parent payload is returned.
//    (The original also calls GetHeaderSizeByChunkType and discards the result at
//    0x004fdbac-0x004fdbb1; dropped here - that function has no side effects.)
// 2) normal entry: seek to baseDataOffset + fileOffset (0x004fdd00/0x004fdd08),
//    read the first 2 bytes (so the chunk type can be looked up before the header
//    size is known), seek back, then read hdrSize bytes into a 0x100 frame buffer
//    (the original inlines the size table at 0x004fdd3d-0x004fdd7d instead of
//    calling 0x004fd520) and unpack them over self->chunkHeader.
// 3) chunkHeader.redirectIndex != -1 (0x004fddb6): the entry's own payload does
//    not exist.  freeGate gets the redirect index (0x004fddcf, which also marks
//    the entry as not independently freeable), the cursor moves to
//    entries[redirectIndex] (signed word), that entry is loaded-or-unpacked, and
//    the ORIGINAL entry is made to share the target's dataBlock/payloadPtr.
// 4) otherwise one block is allocated for header+payload (0x004fde73-0x004fdf09):
//    CRT_malloc(payloadSize + hdrSize), the raw header bytes are copied from the
//    frame buffer at 0x004fdeb5/0x004fdec4 (source = the buffer start, NOT
//    buffer+0x0c as the M042 reply claimed - see RE_NOTES), the payload is read
//    straight after it, and payloadPtr = block + hdrSize.  A load tag from the
//    global counter 0x005efb54 is stamped into entry+0x0e as a DWORD
//    (0x004fde9d), which also overwrites the +0x0e sub-chunk word.
// ===========================================================================
void *__attribute__((thiscall)) CDaveArchive_LoadChunkFromDisk(CDaveArchive *self) {
    CDaveDirEntry *entry = self->currentEntry;

    if (entry->chunkType == 0x000a) {                    // 0x004fdb42
        int32_t subIdx  = (int32_t)(int16_t)entry->tag.s.subChunkIndex; // 0x004fdb4c
        int32_t parentId = (int32_t)(int16_t)entry->fileOffset;         // 0x004fdb56
        self->currentEntry = &self->entries[parentId];
        daveLoadOrUnpackCached(self);
        int16_t hdrCount = self->chunkHeader.unk_4e;     // 0x004fdb87
        const uint8_t *payload = (const uint8_t *)self->currentEntry->payloadPtr;
        const uint8_t *desc = payload
            + ((int32_t)self->currentEntry->payloadSize - 18 * (int32_t)hdrCount)
            + 18 * subIdx;
        CDaveArchive_UnpackChunkHeader((signed char)desc[1], desc, &self->subChunkHeader);
        return self->currentEntry->payloadPtr;
    }

    CVirtualFile *file = daveGetSharedFile(self);        // 0x004fdbda-0x004fdce4
    if (!file) return 0;

    int32_t seekAbs = self->baseDataOffset + (int32_t)entry->fileOffset; // 0x004fdd00/0x004fdd08
    file->vtable->Seek(file, seekAbs, 0);
    uint8_t mini[2];
    int32_t res = file->vtable->Read(file, mini, 2, 1);  // type byte only
    CVirtualFile_NotifyReadCallbacks(file, res);
    file->vtable->Seek(file, seekAbs, 0);                // back to the header
    signed char chunkType = (signed char)mini[1];
    int hdrSize = CDaveArchive_GetHeaderSizeByChunkType(chunkType);
    // M140g-4 (140g deep replay, build/snaprec/v2_greyvale1 snapshot 1209 of
    // 0x004ea5b0): hdrBuf is the 1998 stack buffer at E-0x400 (PUSH ECX of the
    // LEA [ESP+0x120] at 0x004fdd8c/0x004fdd1f). For a chunk whose type byte is
    // 0 the inlined header-size switch takes the default arm (0x004fdd7b XOR
    // EAX -> hdrSize 0), so the Read at 0x004fdd93 transfers ZERO bytes - yet
    // UnpackChunkHeader's jump-table entry for type 0 (block 0x004fd5ae, table
    // 0x004fd810) then reads src[0..0xb] back and stores them into the header
    // (width at +0x26, height at +0x28, ...). The original therefore consumes
    // never-written stack residue. In the replay the 1998 side runs on a fresh
    // (all-zero) stack, so the residue is 0: header all zero, malloc(16) at
    // 0x00500f99 and a calloc(72)+calloc(614400) ddraw pair per border image.
    // The rebuild's frame residue was NOT zero (hdr+0x28 = 0x00004000 ->
    // CreateSurface desc height 16384, ddraw skipped its backing calloc, and
    // SpriteSheet_Load3 then looped 16384 zero-length row copies to the
    // instruction limit). Per the "never leave a local uninitialised" rule we
    // pin the buffer to zero and say why; the 0x004fdb30 self-test (st_font.cpp
    // :582/:786) only feeds types 1..7 and >=8, where the unpack handler does
    // not read this buffer, so the pin cannot change a self-test arm.
    uint8_t hdrBuf[0x100];
    memset(hdrBuf, 0, sizeof(hdrBuf));
    res = file->vtable->Read(file, hdrBuf, hdrSize, 1);
    CVirtualFile_NotifyReadCallbacks(file, res);
    CDaveArchive_UnpackChunkHeader(chunkType, hdrBuf, &self->chunkHeader);

    if (self->chunkHeader.redirectIndex != -1) {         // 0x004fddb6
        CDaveDirEntry *orig = self->currentEntry;
        orig->freeGate = self->chunkHeader.redirectIndex;                 // 0x004fddcf
        self->currentEntry =
            &self->entries[(int32_t)(int16_t)self->chunkHeader.redirectIndex];
        daveLoadOrUnpackCached(self);
        orig->dataBlock  = self->currentEntry->dataBlock;
        orig->payloadPtr = self->currentEntry->payloadPtr;
        return self->currentEntry->payloadPtr;
    }

    void *block = CRT_malloc((size_t)(entry->payloadSize + (uint32_t)hdrSize));
    entry->dataBlock = block;
    entry->tag.loadTag = (uint32_t)g_daveLoadCounter;    // 0x004fde9d
    g_daveLoadCounter += 1;
    memcpy(block, hdrBuf, (size_t)hdrSize);              // 0x004fdeb5/0x004fdec4
    res = file->vtable->Read(file, (uint8_t *)block + hdrSize,
                             (int32_t)entry->payloadSize, 1);
    CVirtualFile_NotifyReadCallbacks(file, res);
    entry->payloadPtr = (uint8_t *)entry->dataBlock + hdrSize;
    return entry->payloadPtr;
}
RE_REPLACE_SIG(0x004fdb30, CDaveArchive_LoadChunkFromDisk, "dave", "81ec0c0500");

// ===========================================================================
// 0x004fdf30  CDaveFont_LoadFontDescriptorChunk
// __fastcall with the font object in ECX, plain RET (RET 0); returns the atlas
// chunk's payload pointer.
// The 0x22c-byte font descriptor chunk is copied straight over the front of the
// CDaveFont object (0x004fdf80 MOV ECX,0x8b + REP MOVSD = 0x22c bytes, stopping
// exactly at fontChunkIdx, so name[] and atlasChunkIdx ARE descriptor bytes).  The
// cursor is then moved to the atlas chunk, saved, loaded-or-unpacked, its payload
// returned, and the cursor restored (0x004fdfb5-0x004fe049).
// DEVIATION (documented in RE_NOTES "I27 chunk 2"): when the font chunk is ALREADY
// loaded the original takes 0x004fdf6c JNZ 0x004fe05c, which skips the loading
// block and lands on a read of frame slot [S] that this path has never written;
// that uninitialized stack value is stored into archive->currentEntry
// (0x004fe066) and dereferenced for the return value, i.e. the 1998 code returns
// stack garbage (and usually crashes) on a second call.  Rebuilding that faithfully
// would copy a crash, so this build keeps currentEntry where the top of the
// function set it and returns that cached entry's payload instead.
// ===========================================================================
void *__attribute__((fastcall)) CDaveFont_LoadFontDescriptorChunk(CDaveFont *self) {
    CDaveArchive *ar = self->archive;                        // 0x004fdf40
    ar->currentEntry = &ar->entries[self->fontChunkIdx];     // 0x004fdf39
    if (ar->currentEntry->dataBlock)
        return ar->currentEntry->payloadPtr;                 // see DEVIATION above

    CDaveArchive_LoadChunkFromDisk(ar);
    memcpy(self, ar->currentEntry->payloadPtr, 0x22c);       // 0x004fdf80

    CDaveDirEntry *saved = ar->currentEntry;
    ar->currentEntry = &ar->entries[self->atlasChunkIdx];    // 0x004fdf92
    daveLoadOrUnpackCached(ar);                              // 0x004fdfb5-0x004fe049
    void *result = ar->currentEntry->payloadPtr;
    ar->currentEntry = saved;
    return result;
}
RE_REPLACE_SIG(0x004fdf30, CDaveFont_LoadFontDescriptorChunk, "dave", "81ec040100");

// ===========================================================================
// 0x004fe0a0  CDaveArchive_LoadPaletteChunk
// __fastcall: ECX = destination RGB24 buffer, EDX = (short) entry index, one stack
// argument = archive -> RET 4.
// The live chunkHeader is saved to a 0x56-byte frame slot first
// (0x004fe0c6/0x004fe0ea) and restored at the end (0x004fe1fe-0x004fe20d), because
// loading the palette chunk overwrites it.  The palette entry is loaded-or-unpacked
// (0x004fe0e5-0x004fe16e), then 256 quads starting at payload+0 are compacted
// into 256 RGB triples (0x004fe173-0x004fe19c): EAX = payload+2 at 0x004fe181,
// but the reads are [EAX-2], then after ADD EAX,4 [EAX-5] and [EAX-4], i.e.
// payload[4i+0..2]; the 4th byte is skipped.
// The palette chunk is then released straight away: the free loop is entered with a
// count of 1, so its dedup half (0x004fe...  CMP DI,1 / JGE, DI = 1) is skipped and
// its body runs exactly once (CMP CX,0 / JL), freeing the CURRENT entry's block if
// dataBlock != 0 && freeGate == -1 and clearing only dataBlock.  That makes the
// entry a dangling-but-nonzero payloadPtr; the original relies on the palette chunk
// never being touched again.
// ===========================================================================
void __attribute__((fastcall)) CDaveArchive_LoadPaletteChunk(
        uint8_t *outRgb, int16_t chunkIdx, CDaveArchive *self) {
    uint8_t savedHeader[sizeof(CDaveChunkHeader)];           // 0x56 frame slot
    memcpy(savedHeader, &self->chunkHeader, sizeof(savedHeader));

    self->currentEntry = &self->entries[(int32_t)chunkIdx];
    daveLoadOrUnpackCached(self);

    const uint8_t *src = (const uint8_t *)self->currentEntry->payloadPtr; // [EAX-2] with EAX = payload+2
    for (int i = 0; i < 256; ++i) {
        outRgb[i * 3 + 0] = src[i * 4 + 0];
        outRgb[i * 3 + 1] = src[i * 4 + 1];
        outRgb[i * 3 + 2] = src[i * 4 + 2];
    }

    CDaveDirEntry *e = self->currentEntry;                   // count-1 free loop
    if (e->dataBlock && e->freeGate == -1) {
        Mem_Free(e->dataBlock);
        e->dataBlock = 0;
    }
    memcpy(&self->chunkHeader, savedHeader, sizeof(savedHeader)); // 0x004fe1fe-0x004fe20d
}
RE_REPLACE_SIG(0x004fe0a0, CDaveArchive_LoadPaletteChunk, "dave", "81ec600100");

// ===========================================================================
// 0x004fe240  CDaveFont_ReleaseFontChunks
// thiscall ECX = font, plain RET (RET 0); always returns 0.
// Points the cursor at the font chunk and bails out if that chunk was never loaded
// (0x004fe258 JZ); otherwise it runs the same count-1 gated free twice: first on
// entries[atlasChunkIdx] (0x004fe27c-0x004fe2e8), then on currentEntry - the font
// chunk itself (0x004fe2ec-0x004fe34b).  Each free needs dataBlock != 0 and
// freeGate == -1, and clears only dataBlock, so a redirected entry (freeGate set by
// LoadChunkFromDisk) or one shared with another entry is left alone here.
// ===========================================================================
int __attribute__((thiscall)) CDaveFont_ReleaseFontChunks(CDaveFont *self) {
    CDaveArchive *ar = self->archive;
    ar->currentEntry = &ar->entries[self->fontChunkIdx];
    if (!ar->currentEntry->dataBlock) return 0;

    CDaveDirEntry *atlas = &ar->entries[self->atlasChunkIdx];   // 0x004fe264
    if (atlas->dataBlock && atlas->freeGate == -1) {
        Mem_Free(atlas->dataBlock);
        atlas->dataBlock = 0;
    }
    CDaveDirEntry *font = ar->currentEntry;
    if (font->dataBlock && font->freeGate == -1) {
        Mem_Free(font->dataBlock);
        font->dataBlock = 0;
    }
    return 0;
}
RE_REPLACE_SIG(0x004fe240, CDaveFont_ReleaseFontChunks, "dave", "538bd90fbf");

// ===========================================================================
// 0x004fe360  CDaveFont_FindFontEntryByNameOrIndex
// __fastcall: ECX = name string, EDX = (short) chunk index, stack = font object
// then archive -> RET 8; returns 1 (AL).
// The name is copied over the front of the font object INCLUDING the terminator
// (0x004fe384-0x004fe39c strlen+1) and the length is not capped at sizeof(name), so
// a name longer than 0x2a bytes runs into atlasChunkIdx and beyond exactly as in the
// original.  fontChunkIdx and archive are stored (0x004fe3d1/0x004fe3c9); a
// non-negative index points the cursor straight at that entry.
// A negative index instead hashes the stored name with the table at 0x0056de50
// (0x004fe3d5-0x004fe409: crc starts at 0xFFFFFFFF, crc = (crc>>8) ^
// table[(crc ^ byte) & 0xff] over strlen bytes, NO final inversion) and linearly
// scans entries[] for a matching nameHash (0x004fe40b count DWORD at +0x86,
// 0x004fe41f CMP EDX,[EAX+0x2]).  Both "no match" outcomes land on entries[-1]:
// scan exhaustion falls off 0x004fe43d (JL not taken) into 0x004fe43f
// OR ECX,0xffffffff (i = -1, index re-derived at 0x004fe447-0x004fe454), and
// count <= 0 jumps straight there (0x004fe421 JLE 0x004fe43f).
// Finally fontDirEntry gets whatever currentEntry ended up being.
// ===========================================================================
uint8_t __attribute__((fastcall)) CDaveFont_FindFontEntryByNameOrIndex(
        char *fontName, int16_t chunkIdx, CDaveFont *self, CDaveArchive *archive) {
    memcpy(self, fontName, strlen(fontName) + 1);
    self->fontChunkIdx = chunkIdx;
    self->archive = archive;
    if (chunkIdx >= 0) {
        archive->currentEntry = &archive->entries[(int32_t)chunkIdx];
    } else {
        uint32_t crc = 0xFFFFFFFF;
        for (const unsigned char *p = (const unsigned char *)self->name; *p; ++p)
            crc = (crc >> 8) ^ g_daveCrc32Table[(uint8_t)((crc ^ *p) & 0xff)];
        int32_t count = DAVE_COUNT_DWORD(archive);
        // M144-3: INC ECX is 32-bit but EVERY read of the counter sign-extends its
        // low 16 bits: 0x004fe438 MOVSX EAX,CX + 0x004fe43b CMP EAX,EDI + 0x004fe43d
        // JL, 0x004fe442 TEST CX,CX, 0x004fe447 MOVSX EAX,CX. So with count > 32767
        // the scan runs on with a NEGATIVE observed index (past the array) instead
        // of falling off the bound; the mirror keeps the same 16-bit observation.
        uint16_t i = 0;                                        // ECX low half only
        archive->currentEntry = archive->entries;              // 0x004fe419
        if (count > 0) {                                       // 0x004fe41f/0x004fe421
            for (;;) {
                if (crc == archive->currentEntry->nameHash) break;  // 0x004fe429/0x004fe42c
                archive->currentEntry =
                    (CDaveDirEntry *)((char *)archive->currentEntry + 0x1e);
                i = (uint16_t)(i + 1);                         // 0x004fe431 INC ECX
                if ((int32_t)(int16_t)i < count) continue;     // 0x004fe438-0x004fe43d
                i = 0xFFFF; break;                             // 0x004fe43f OR ECX,0xffffffff
            }
        } else {
            i = 0xFFFF;                                        // 0x004fe43f (same target)
        }
        if (i != 0) archive->currentEntry = &archive->entries[(int32_t)(int16_t)i]; // 0x004fe442-0x004fe454
    }
    self->fontDirEntry = archive->currentEntry;
    return 1;
}
RE_REPLACE_SIG(0x004fe360, CDaveFont_FindFontEntryByNameOrIndex, "dave", "5356578bf9");

// ===========================================================================
// 0x004fe480  CDaveArchive_GetOrLoadChunkData
// __fastcall: CX = (short) entry index, EDX = archive, plain RET (RET 0).
// Sets the cursor (0x004fe49b), runs the load-or-unpack-cached shape
// (0x004fe4a1-0x004fe537) and returns currentEntry->payloadPtr with the cursor
// re-read after the load (0x004fe53c), so a sub-chunk or redirect chain returns the
// payload of the entry the chain ended on.
// ===========================================================================
void *__attribute__((fastcall)) CDaveArchive_GetOrLoadChunkData(
        int16_t chunkIdx, CDaveArchive *self) {
    self->currentEntry = &self->entries[(int32_t)chunkIdx];
    daveLoadOrUnpackCached(self);
    return self->currentEntry->payloadPtr;
}
RE_REPLACE_SIG(0x004fe480, CDaveArchive_GetOrLoadChunkData, "dave", "0fbfc181ec");

// ===========================================================================
// 0x004fe570  CDaveArchive_FreeAllLoadedChunks
// thiscall ECX = archive, plain RET (RET 0).
// With entries == NULL the original jumps to 0x004fe60f and frees NOTHING (not even
// the table), so an archive whose directory was never built keeps its globals.
// Otherwise BX = the WORD count at +0x86 (0x004fe587) and entries[0..count-1] are
// walked (0x004fe5e3 LEA ECX,[EDI-1] / CMP CX,BX / JL).  For each entry with
// dataBlock != 0 && freeGate == -1 (0x004fe5a5 CMP [ESI+8],EBP where EBP = -1) a
// scan runs FIRST (only when di < count, 0x004fe5ad JGE): EAX starts at ESI itself
// (0x004fe5b5 MOV EAX,ESI), i.e. at entries[di-1] = the current entry, for count-di
// steps (0x004fe5af-0x004fe5b7 MOVSX + SUB) covering entries[di-1..count-2]; every
// step re-reads the compare value [ESI] (0x004fe5b9 MOV EDX,[ESI]).  The FIRST step
// therefore matches e against ITSELF: e->dataBlock is zeroed and its freeGate set
// to -1 (0x004fe5bf-0x004fe5c5); the remaining steps compare against 0, so entries
// sharing the block are never detached, and the release at 0x004fe5ce-0x004fe5d6
// calls the game allocator (0x523220, PUSH/ADD ESP,4) with 0 - in the shipped game
// the loaded blocks are LEAKED (0x004fe5d9 then clears [ESI] again).  This is a
// genuine 1998 bug; reproduced bit for bit, see the k-1 loop below.
// The directory table itself is then released and both pointers are cleared
// (0x004fe5f1-0x004fe608); the shared file handle in g_daveFileHandle is NOT
// touched (that is CDaveArchive_CloseGlobalFile 0x004fd500).
// ===========================================================================
void __attribute__((thiscall)) CDaveArchive_FreeAllLoadedChunks(CDaveArchive *self) {
    if (!self->entries) return;                        // 0x004fe580 JZ 0x004fe60f
    int16_t count = DAVE_COUNT_WORD(self);
    if (count > 0) {
        for (int32_t di = 1; di <= count; ++di) {
            CDaveDirEntry *e = &self->entries[di - 1];
            if (e->dataBlock && e->freeGate == -1) {
                // 0x004fe5b5 MOV EAX,ESI: the scan starts AT e (entries[di-1]),
                // not at the entry after it.  e->dataBlock is re-read every step,
                // exactly like the MOV EDX,[ESI] at 0x004fe5b9, so after the first
                // step (which matches e against itself) the compares are against 0
                // and the Mem_Free below runs with 0 (AAX=[ESI] at 0x004fe5ce) -
                // the shipped original never frees the block.  Reproduced as-is.
                for (int32_t k = di; k < count; ++k) {
                    if (self->entries[k - 1].dataBlock == e->dataBlock) {
                        self->entries[k - 1].dataBlock = 0;
                        self->entries[k - 1].freeGate = -1;
                    }
                }
                Mem_Free(e->dataBlock);
                e->dataBlock = 0;
            }
        }
    }
    Mem_Free(self->entries);
    self->entries = 0;
    self->currentEntry = 0;
}
RE_REPLACE_SIG(0x004fe570, CDaveArchive_FreeAllLoadedChunks, "dave", "51568bf189");

// ===========================================================================
// 0x004fe620  CDaveDirEntry_FreeChunk
// thiscall ECX = a CDaveDirEntry* (plain RET, RET 0).  Both call sites build ECX
// as (archive+0xe0) + idx*0x1e - 0x00500f0b MOV EDX,[ESI+0xe0] plus the LEA chain
// at 0x00500f11-0x00500f17, and 0x00500fb7-0x00500fc3 - so the argument is a
// directory entry of the archive, NOT the archive itself (the reply's
// CDaveArchive_FreeCurrentChunk is mis-titled).  Gate at 0x004fe62f-0x004fe637:
// ESI = ECX+0x12 (dataBlock) != 0 and [ESI+8] (freeGate, +0x1a) == -1; the block
// goes to the game allocator (0x004fe665 CALL 0x00523220, PUSH/ADD ESP,4) and
// only +0x12 is cleared (0x004fe66d) - payloadPtr (+0x16) keeps the stale
// pointer, as in CDaveArchive_LoadPaletteChunk.
// The 1998 body also carries FreeAllLoadedChunks' alias-dedup scan (the loop at
// 0x004fe63f-0x004fe660 walking LATER entries at +0x1e and detaching copies of
// the same block) but it is UNREACHABLE dead code: EDI starts at 1 (0x004fe627
// MOV EDI,1), the scan branch needs DI < 1 (0x004fe639 CMP DI,1 / 0x004fe63d
// JGE 0x004fe662), and the loop tail 0x004fe673-0x004fe67e (ADD ESI,0x1e; INC
// EDI; LEA ECX,[EDI-1]; CMP CX,1; JL) admits exactly one iteration.  So the
// function releases exactly the one entry it is handed, with no dedup.
// ===========================================================================
void __attribute__((thiscall)) CDaveDirEntry_FreeChunk(CDaveDirEntry *self) {
    if (self->dataBlock && self->freeGate == -1) {  // 0x004fe62f-0x004fe637
        Mem_Free(self->dataBlock);                // 0x004fe665 CALL 0x00523220
        self->dataBlock = 0;                        // 0x004fe66d
    }
}
RE_REPLACE_SIG(0x004fe620, CDaveDirEntry_FreeChunk, "dave", "535556578d");

// ===========================================================================
// I28 chunk 1 (M043_reply.txt, 12 fns): image-chunk decompressers, the dirty
// rectangle tracker and the font manager's ctor/dtor.
// Every body below re-checked instruction-by-instruction against
// decomp/strat_all.asm lines 329020-329889 on 2026-10-29; the reply's names and
// conventions kept, its invented checks dropped (listed in RE_NOTES "I28 c1").
// ===========================================================================

// Globals used below come from src/data/globals.h (D8 task; g_bSoftwareBlit_5b7fe4
// renamed g_bSoftwareBlit_5b7fe4).

// 0x004ad770: __fastcall ECX = message string, tail-jumps to 0x00425b00
// (fatal error exit, never returns); RET 0 at call site.
#define Explore_FatalErrorExit RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x004ad770)
// 0x00502220: MS-fastcall surface blit (ECX = src surface, EDX = src RECT),
// stack (dst surface, dst RECT, flag), RET 0xC (0x00502555 `c20c00`; the call
// at 0x004feecf pushes nothing for ECX/EDX and has no ADD ESP).
#define Surface_SoftwareBlit RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, const RECT *, void *, const RECT *, int32_t), 0x00502220) // H1 body normalized; EAX 1/0; rebuilt at image_util.cpp 0x00502220

// forward: defined after the caller below
uint32_t __attribute__((fastcall)) LZSS_DecompressBuffer(uint8_t *dst, const uint8_t *src, uint32_t outSize);

// ===========================================================================
// 0x004fe690  CDaveArchive_DecompressImageChunk
// __fastcall ECX = CDaveChunkHeader* (ESI), EDX = dst (EBX), one stack arg =
// src, RET 4 (0x004fe6f7 c20400; call site 0x004ff649 PUSHes src last).
// 0x004fe69b-0x004fe6aa: bytes-per-pixel = MOVSX bpp; CDQ; AND EDX,7; ADD;
// SAR 3 - for bpp >= 0 CDQ zeroes EDX so this is bpp>>3 (8->1, 16->2, 24->3);
// a negative bpp would add 7 before the shift (kept via the ternary below).
// total = dataSize (dword +0x38) * (int32)(int8)bytesPerPix (0x004fe6aa MOVSX
// EDX,AL then 0x004fe6b0 IMUL: bppBytes is SIGN-extended, so a negative bpp
// (e.g. -8 -> bppBytes -1) gives a negative total, not a 0xff-multiplied one).
// Compression
// mode = MOVSX byte +0x2e; `CMP EDX,4; JA` (0x004fe6b7-0x004fe6ba) sends
// negative and >4 modes to 0x004fe8a3, which returns total - NOT 0 as the
// reply claimed.  Jump table at 0x004fe8b0 (read_memory): case 1 and the
// fall-through default simply return total.
// case 0 (raw): bpp 8/16/24 memcpy's exactly total bytes and returns total;
//   any other bpp returns total without copying (0x004fe6d4 JNZ 0x4fe8a3).
// case 2 (RLE): 8bpp only; token = count(7 bits) | literal-flag(0x80).
//   0x10/0x18 bpp return 0 (0x004fe711/0x004fe7d0 XOR EAX); other bpp total.
//   Returns SRC CONSUMED (0x004fe7a1 SUB EDX,[ESP+0x24]).
// case 3 (Skip-RLE): 8bpp only, returns src consumed (0x004fe878).
// case 4 (LZSS): bpp 8/16/24 -> PUSH total; CALL 0x004fe8d0, whose RET 4 pops
//   it; returns the LZSS value (src consumed).  Other bpp -> total.
// ===========================================================================
uint32_t __attribute__((fastcall)) CDaveArchive_DecompressImageChunk(
        CDaveChunkHeader *header, uint8_t *dst, const uint8_t *src) {
    int32_t bpp = (int8_t)header->bpp;                        // 0x004fe69b MOVSX CL (sign-extended)
    int32_t bppBytes = (bpp + (bpp < 0 ? 7 : 0)) >> 3;        // 0x004fe6a1-0x004fe6a7
    uint32_t total = header->dataSize * (uint32_t)(int32_t)(int8_t)bppBytes; // 0x004fe6aa MOVSX EDX,AL + 0x004fe6b0 IMUL (sign-extended)
    int32_t mode = (int32_t)header->flags;                    // 0x004fe6b3 MOVSX +0x2e

    if ((uint32_t)mode > 4u) return total;                    // 0x004fe6b7-0x004fe6ba JA 0x4fe8a3

    switch (mode) {                                           // 0x004fe6c0 jump table 0x004fe8b0
    case 0:
        if (bpp == 8 || bpp == 16 || bpp == 24) {             // 0x004fe6c7-0x004fe6d4
            memcpy(dst, src, total);                          // 0x004fe6da-0x004fe6ee MOVSD/MOVSB
        }
        return total;                                         // falls through 0x004fe6f0 (reply: returns 0 on bad bpp - wrong)
    case 2:
        if (bpp == 8) {                                       // 0x004fe6fa
            uint8_t *d = dst, *end = dst + total;             // 0x004fe721-0x004fe72d (JNC skip if dst >= end)
            const uint8_t *s = src;
            while (d < end) {                                 // 0x004fe799/0x004fe79f CMP/JC (unsigned)
                uint8_t ctl = *s++;                           // 0x004fe72f MOV AL,[EDX] / 0x004fe742/0x004fe765 INC EDX
                uint32_t count = ctl & 0x7f;
                if (ctl & 0x80) {                             // 0x004fe736 TEST AL,0x80 / 0x004fe73c JZ
                    memcpy(d, s, count);                      // 0x004fe749-0x004fe75d
                    s += count;
                } else {
                    memset(d, *s, count);                     // 0x004fe768-0x004fe791 STOSD/STOSB of broadcast byte
                    s += 1;
                }
                d += count;                                   // 0x004fe797 ADD EBX,EBP
            }
            return (uint32_t)(s - src);                       // 0x004fe7a1-0x004fe7a5
        }
        if (bpp == 16 || bpp == 24) return 0;                 // 0x004fe702 JZ 0x4fe7d0 / 0x004fe70b JNZ -> total
        return total;
    case 3:
        if (bpp == 8) {                                       // 0x004fe7b1
            uint8_t *d = dst, *end = dst + total;             // 0x004fe7e0-0x004fe7e8
            const uint8_t *s = src;
            while (d < end) {                                 // 0x004fe870/0x004fe872 JC (unsigned)
                uint32_t count = s[0] & 0x7f;                 // 0x004fe7ee-0x004fe7fc
                uint32_t skip  = s[1];                        // 0x004fe7f1 DL,[EBP+1]
                s += 2 + skip;                                // 0x004fe7f7 INC / 0x004fe80f LEA EBP,[EBP+EAX+1]
                d += skip;                                    // 0x004fe80d ADD EBX,EAX
                uint8_t val = *s;                             // 0x004fe817 MOV AL,[EBP]
                if (val & 0x80) {                             // 0x004fe81a TEST / 0x004fe81c JZ
                    memcpy(d, s, count);                      // 0x004fe824-0x004fe838
                    s += count;
                } else {
                    memset(d, val, count);                    // 0x004fe841-0x004fe868
                    s += 1;
                }
                d += count;                                   // 0x004fe86e ADD EBX,EDX
            }
            return (uint32_t)(s - src);                       // 0x004fe878-0x004fe87c
        }
        if (bpp == 16 || bpp == 24) return 0;                 // 0x004fe7b9 JZ 0x4fe7d0 / 0x004fe7be -> total
        return total;
    case 4:
        if (bpp == 8 || bpp == 16 || bpp == 24)               // 0x004fe888-0x004fe895
            return LZSS_DecompressBuffer(dst, src, total);    // 0x004fe897-0x004fe89e (PUSH total; RET 4 pops it)
        return total;
    case 1:
    default:
        return total;                                         // 0x004fe8a3 (caseD_1 fall-through)
    }
}
RE_REPLACE_SIG(0x004fe690, CDaveArchive_DecompressImageChunk, "font", "83ec105355");

// ===========================================================================
// 0x004fe8d0  LZSS_DecompressBuffer
// __fastcall ECX = dst (ESI), EDX = src (EBP), one stack arg = output size
// (0x004fe8d3 MOV EAX,[ESP+0x14] before the pushes), RET 4 (0x004fe9db).
// Ring buffer: CRT_malloc(0x7d00) at 0x004fe8df/0x004fe8ee with NO null check
// (the reply's `if (!ring) return 0` is invented and dropped).  0x3fb STOSD of
// 0x20202020 plus one STOSW at 0x004fe8f5-0x004fe90a = 0xfee bytes of spaces;
// the write cursor starts at 0xfee.  Indices are taken mod 0x1000 (0x4fe955 /
// 0x4fe993 / 0x4fe9a9 `AND reg,0xfff`), so the ring window is 4096 bytes even
// though 32000 were allocated.
// Flag handling (0x004fe921-0x004fe938): `SHR word flags,1`; a REFILL happens
// when bit 8 of the shifted word is CLEAR (`TEST CH,1 / JNZ` skips it): the
// new flag byte lands in bits 0..7 and the 0xff00 sentinel marks it; the first
// iteration (flags = 0) therefore starts with a refill.  bit 0 = literal,
// 0 = back-reference pair.
// Pair (0x004fe95f): offset = b1 | ((b2 & 0xf0) << 4), length = (b2 & 0xf) + 2;
// the copy loop runs k = 0..length INCLUSIVE (`JBE` at 0x004fe9b7, 16-bit CX),
// so each token emits length+1 bytes.  Loop while dst < dstEnd (unsigned JC).
// Returns SRC CONSUMED (0x004fe9d0-0x004fe9d5 SUB EAX,ECX).
// ===========================================================================
uint32_t __attribute__((fastcall)) LZSS_DecompressBuffer(
        uint8_t *dst, const uint8_t *src, uint32_t outSize) {
    uint8_t *ring = (uint8_t *)CRT_malloc(0x7d00);            // 0x004fe8df PUSH 0x7d00
    const uint8_t *srcStart = src;                            // [ESP+0x20] saved src (0x004fe9c9)
    uint32_t i;
    for (i = 0; i < 0x3fb * 4; i += 4) memset(ring + i, 0x20, 4); // 0x004fe8f5-0x004fe901
    memset(ring + i, 0x20, 2);                                // 0x004fe90a STOSW
    const uint8_t *dstEnd = dst + outSize;                    // 0x004fe8dd ADD EAX,ESI
    uint32_t ringPos = 0xfee;                                 // 0x004fe90e MOV EAX,0xfee
    uint32_t flags = 0;                                       // 0x004fe913 (only low word meaningful)

    while (dst < dstEnd) {                                    // 0x004fe90c/0x004fe91b JNC / 0x004fe9b9 JC
        uint32_t count;
        flags >>= 1;                                          // 0x004fe921 SHR word,1
        if (!(flags & 0x100)) {                               // 0x004fe92a TEST CH,1 / JNZ
            flags = 0xff00u | (uint32_t)*src++;               // 0x004fe92f-0x004fe938 (high byte of word is 0 here)
        }
        if (flags & 1) {                                      // 0x004fe93c TEST byte flags,1
            uint8_t b = *src++;                               // literal
            ring[ringPos] = b;                                // 0x004fe948-0x004fe95a (ringPos < 0x1000 always)
            ringPos = (ringPos + 1) & 0xfff;
            *dst++ = b;
        } else {
            const uint8_t *s = src;                           // 0x004fe95f-0x004fe97d
            uint32_t offset = s[0] | ((uint32_t)(s[1] & 0xf0) << 4);
            count = (s[1] & 0xf) + 2;                         // emitted count = count+1 (INCLUSIVE loop)
            src += 2;
            {
                uint32_t k;
                for (k = 0; k <= count; ++k) {                // 0x004fe98e-0x004fe9b7 JBE (CX <= count)
                    uint8_t b = ring[(k + offset) & 0xfff];   // 0x004fe98e-0x004fe9a1
                    ring[ringPos] = b;                        // 0x004fe991-0x004fe9af
                    ringPos = (ringPos + 1) & 0xfff;
                    *dst++ = b;
                }
            }
        }
    }
    Mem_Free(ring);                                         // 0x004fe9c3-0x004fe9cd
    return (uint32_t)(src - srcStart);                        // 0x004fe9d0-0x004fe9d5 SUB EAX,ECX
}
RE_REPLACE_SIG(0x004fe8d0, LZSS_DecompressBuffer, "font", "83ec108b44");

// ===========================================================================
// CDirtyRectTracker - 0x10-byte header, one slot per display page
// (page count byte at 0x005b7bd4).  Layout asm-checked in ctor/dtor below:
// +0x00 maxRects per page, +0x04 counts (int32[pages]), +0x08 srcRects
// (RECT*[pages]), +0x0c dstRects (RECT*[pages]); each per-page array holds
// maxRects RECTs (0x10 stride).
// ===========================================================================
typedef struct CDirtyRectTracker {
    int32_t  maxRects;                    // +0x00 (0x004feb8a)
    int32_t *counts;                      // +0x04 (0x004feb9d)
    RECT   **srcRects;                    // +0x08 (0x004febb2)
    RECT   **dstRects;                    // +0x0c (0x004febc8)
} CDirtyRectTracker;
static_assert(sizeof(CDirtyRectTracker) == 0x10, "CDirtyRectTracker");

// ===========================================================================
// 0x004feb80  CDirtyRectTracker_Construct
// __thiscall ECX = self (ESI), one stack arg maxRects (0x004feb80 MOV EAX,
// [ESP+4] BEFORE the pushes), RET 4 (0x004fec47).  Returns self (0x004fec43
// MOV EAX,ESI).  All three tables and every per-page rect array come from the
// game allocator 0x00523420 (NOT CRT_malloc - the reply used malloc).  Page
// count is zero-extended everywhere: the sizes use `XOR ECX,ECX / MOV CL /
// SHL ECX,2` (0x004feb88-0x004feb95) and the loop guards are `TEST CL,CL /
// JBE` - TEST clears CF, so the JBE skips ONLY when the byte is exactly 0;
// a byte >= 0x80 RUNS the loops with the zero-extended bound (`XOR EAX,EAX /
// MOV AL,CL / CMP EDI,EAX / JL`, 0x004febf4-0x004febfb).  (The old "JBE taken
// on negative -> loops skipped" note was wrong; the 127i-15 repro with byte
// 0x81 proved orig runs 2*129 loop mallocs while the signed guard skipped.)
// counts[i] zeroed at 0x004fec2c-0x004fec41.
// ===========================================================================
CDirtyRectTracker * __attribute__((thiscall)) CDirtyRectTracker_Construct(
        CDirtyRectTracker *self, int32_t maxRects) {
    self->maxRects = maxRects;                                 // 0x004feb8a
    uint32_t pagesU = (uint8_t)g_nDrawPage_5b7bd4;             // 0x004feb8c MOV CL,byte (ECX pre-zeroed)
    self->counts   = (int32_t *)Mem_Alloc((size_t)(pagesU << 2)); // 0x004feb8c-0x004feb9d
    self->srcRects = (RECT   **)Mem_Alloc((size_t)(pagesU << 2)); // 0x004feba0-0x004febb2
    self->dstRects = (RECT   **)Mem_Alloc((size_t)(pagesU << 2)); // 0x004febb5-0x004febc8
    if (pagesU != 0) {                                         // 0x004febd6 TEST CL,CL / 0x004febd8 JBE (zero only)
        for (uint32_t i = 0; i < pagesU; ++i)                  // 0x004febf9 CMP EDI,EAX(zero-ext) / JL
            self->srcRects[i] = (RECT *)Mem_Alloc((size_t)((uint32_t)maxRects << 4)); // 0x004febda MOV ECX,[ESI]/SHL ECX,4
    }
    if (pagesU != 0) {                                         // 0x004fec01 TEST/JBE (CL reloaded 0x004febcb)
        for (uint32_t i = 0; i < pagesU; ++i)
            self->dstRects[i] = (RECT *)Mem_Alloc((size_t)((uint32_t)maxRects << 4)); // 0x004fec03-0x004fec24
    }
    if (pagesU != 0) {                                         // 0x004fec28 TEST/JBE
        for (uint32_t i = 0; i < pagesU; ++i)                  // 0x004fec3f CMP EAX,EDX(zero-ext byte) / JL
            self->counts[i] = 0;
    }
    return self;                                               // 0x004fec43
}
RE_REPLACE_SIG(0x004feb80, CDirtyRectTracker_Construct, "dirty_rect", "8b44240456");

// ===========================================================================
// 0x004fec50  CDirtyRectTracker_Destruct
// __thiscall ECX = self (EDI), plain RET (RET 0, 0x004fed05).
// Page count: `TEST CL,CL / JBE` (0x004fec5d-5f, 0x004fec8e-90) - TEST clears
// CF, so the JBE skips ONLY on byte == 0; a byte >= 0x80 runs both element
// loops with the zero-extended bound (`XOR EDX,EDX / MOV DL,CL / CMP EBP,EDX
// / JL`, 0x004fec83-8a; the old "SIGNED byte" note was wrong, 127i-15 repro).
// The tables themselves are freed WITHOUT a null check before the element
// loops (the reply's `&& self->srcRects` guard is invented and dropped - the
// original would fault on a half-built tracker, so we keep that behaviour).
// Per page: free srcRects[i] and dstRects[i] (each behind its own TEST/JZ,
// 0x004fec6a/0x004fec9b) and store 0 into the slot (0x004fec74/0x004feca5);
// then free + NULL srcRects, dstRects, counts (0x004fecbd-0x004fecfb).
// ===========================================================================
void __attribute__((thiscall)) CDirtyRectTracker_Destruct(CDirtyRectTracker *self) {
    uint32_t pagesU = (uint8_t)g_nDrawPage_5b7bd4;            // 0x004fec55 MOV CL,byte
    if (pagesU != 0) {                                        // 0x004fec5d TEST CL,CL / JBE (zero only)
        for (uint32_t i = 0; i < pagesU; ++i) {               // 0x004fec86 CMP EBP,EDX(zero-ext) / JL
            if (self->srcRects[i]) {                          // 0x004fec6a TEST/JZ
                Mem_Free(self->srcRects[i]);                // 0x004fec6f
                self->srcRects[i] = 0;                        // 0x004fec74
            }
        }
    }
    if (pagesU != 0) {                                        // 0x004fec8e TEST CL,CL / JBE
        for (uint32_t i = 0; i < pagesU; ++i) {               // 0x004fecb9 CMP EBP,EDX / JL
            if (self->dstRects[i]) {                          // 0x004fec9b
                Mem_Free(self->dstRects[i]);                // 0x004feca0
                self->dstRects[i] = 0;                        // 0x004feca5
            }
        }
    }
    if (self->srcRects) {                                     // 0x004fecbd-0x004feccd
        Mem_Free(self->srcRects);
        self->srcRects = 0;
    }
    if (self->dstRects) {                                     // 0x004fecd4-0x004fece4
        Mem_Free(self->dstRects);
        self->dstRects = 0;
    }
    if (self->counts) {                                       // 0x004feceb-0x004fecfb
        Mem_Free(self->counts);
        self->counts = 0;
    }
}
RE_REPLACE_SIG(0x004fec50, CDirtyRectTracker_Destruct, "dirty_rect", "5556578bf9");

// ===========================================================================
// 0x004fed10  CDirtyRectTracker_AddDirtyRect
// __thiscall ECX = self (ESI), RET 0xC (0x004fee69/0x004fee72).  Stack args
// (after 3 pushes): [ESP+0x10] = dstRect (0x004fed2f), [ESP+0x14] (slot E+0x8, arg2) = page BYTE
// (MOVSX into EDI, 0x004fed15 [ESP+0x14]), [ESP+0x18] = srcRect (0x004fed98).
// Page check 0x004fed21 `CMP EDI(sign-extended),EAX(zero-extended byte count)
// / JL` -> a NEGATIVE page number passes the check and indexes out of range
// (1998 quirk kept; the reply added an `>= 0` test that the asm does not
// have).  Failure calls the fatal error with 0x0056e298 (ECX), which never
// returns, then RET 0xC (dead code, kept).
// dstRect == NULL -> JZ 0x004fee6f RET 0xC with EAX = the ZERO-EXTENDED count
// byte loaded at 0x004fed1a (`XOR EAX,EAX; MOV AL,[0x005b7bd4]`) - NOT 0: the
// 127i-15 repro showed orig EAX 0x84 with count byte 0x84 (the old "XOR EAX
// still live" note was wrong).  idx = counts[page]; dstRect's four dwords go to
// dstRects[page][idx] (0x004fed3b-0x004fed94); srcRects[page][idx] gets
// srcRect's dwords when non-NULL (0x004fed9e taken) ELSE a copy of dstRect
// (0x004fedf8-0x004fee4a).  Then counts[page] (== maxRects-1) fatal-errors
// with 0x0056e27c (0x004fee53-0x004fee61 - capacity off-by-one: the last
// slot maxRects-1 is never used), else counts[page]++ and EAX = the address
// of counts[page] is returned (0x004fee51 ADD EAX,EDX / RET - kept).
// ===========================================================================
void * __attribute__((thiscall)) CDirtyRectTracker_AddDirtyRect(
        CDirtyRectTracker *self, const RECT *dstRect, int8_t page, const RECT *srcRect) {
    int32_t pg = (int32_t)page;                               // 0x004fed15 MOVSX EDI,byte [ESP+0x14]
    uint32_t pagesU = (uint8_t)g_nDrawPage_5b7bd4;            // 0x004fed13 XOR EAX + 0x004fed1a MOV AL
    if (pg >= (int32_t)pagesU)                                // 0x004fed21 CMP EDI,EAX / 0x004fed23 JL
        Explore_FatalErrorExit(kStrBadDirtyTablePage_56e298);  // 0x004fed25-0x004fed2a (asm falls
                                                               // through to 0x004fed2f if it returned)
    if (!dstRect) return (void *)(uintptr_t)pagesU;            // 0x004fed35 JZ 0x004fee6f: RET with
                                                               // EAX = zero-extended count byte (orig 0x84)
    int32_t idx = self->counts[pg];                           // 0x004fed3b-0x004fed4b
    {
        RECT *slot = &self->dstRects[pg][idx];                // 0x004fed48-0x004fed51 SHL 4
        slot->left   = dstRect->left;                         // 0x004fed69 ([0]) written second, [4] first
        slot->top    = dstRect->top;                          // 0x004fed54
        slot->right  = dstRect->right;                        // 0x004fed7e
        slot->bottom = dstRect->bottom;                       // 0x004fed94
        RECT *sslot = &self->srcRects[pg][idx];               // 0x004feda0-0x004feda6
        if (srcRect) {                                        // 0x004fed98-0x004fed9e
            sslot->left   = srcRect->left;                    // 0x004fedc7 ([0]) written third
            sslot->top    = srcRect->top;                     // 0x004fedb2
            sslot->right  = srcRect->right;                   // 0x004feddc
            sslot->bottom = srcRect->bottom;                  // 0x004fedf2
        } else {                                              // 0x004fedf8-0x004fee4a: copies dstRect
            sslot->left   = dstRect->left;
            sslot->top    = dstRect->top;
            sslot->right  = dstRect->right;
            sslot->bottom = dstRect->bottom;
        }
    }
    if (self->counts[pg] == self->maxRects - 1) {             // 0x004fee53-0x004fee5a
        Explore_FatalErrorExit(kStrDirtyTableOverflow_56e27c);                 // 0x004fee5c-0x004fee61
        return 0;                                             // dead code after the tail-call (0x004fee66)
    }
    self->counts[pg] += 1;                                    // 0x004fee6c-0x004fee6d
    return &self->counts[pg];                                 // 0x004fee51 EAX = &counts[page]
}
RE_REPLACE_SIG(0x004fed10, CDirtyRectTracker_AddDirtyRect, "dirty_rect", "53565733c0");

// ===========================================================================
// 0x004fee80  CDirtyRectTracker_RestoreDirtyRectsFromSurface
// __thiscall ECX = self (EBX), stack: [ESP+0x10] = page BYTE (MOVSX, SHL 2),
// [ESP+0x14] = clean background surface (EBP after the loop prologue pushes);
// RET 8 (0x004fef17).  No page bounds check (a negative page indexes before
// the tables).  count = counts[page]; if 0 or 1 the element loop is skipped
// (0x004fee92 TEST/JZ, then 0x004fee96 DEC / TEST / JL) and only the count is
// cleared; otherwise iterate idx = count-1 DOWN TO 0 (rect walk ESI = idx<<4,
// SUB ESI,0x10 / JNZ, 0x004feeab-0x004fef07).
// Software path (byte [0x005b7fe4] != 0, 0x004feeab-0x004feeb2):
// Surface_SoftwareBlit(ECX = clean background, EDX = srcRect, stack: back
// buffer [0x005fe230], dstRect, 1) via 0x00502220.
// Hardware path: back buffer Blt (vtable slot 5, this PUSHed) =
// IDirectDrawSurface::Blt(dstRect, cleanBg, srcRect, 0x01008000 =
// DDBLT_WAIT|DDBLT_KEYSRC, NULL): push order 0 / 0x01008000 / srcRect
// ([EBX+8]) / cleanBg (EBP) / dstRect ([EBX+0xc]) / this (0x004feede-0x004feef8).
// (Count 1 runs the loop once: DEC / TEST / JL only skips count 0.)
// ===========================================================================
typedef int (__stdcall *DDSurfaceBltFn)(
        void *self, const RECT *dstRect, void *srcSurface,
        const RECT *srcRect, uint32_t bltFlags, void *pBltFx);

void __attribute__((thiscall)) CDirtyRectTracker_RestoreDirtyRectsFromSurface(
        CDirtyRectTracker *self, void *cleanBgSurface, int8_t page) {
    uint32_t pg = (uint32_t)((int32_t)page << 2);             // 0x004fee82 MOVSX / 0x004fee87 SHL 2
    int32_t count = self->counts[pg >> 2];                    // 0x004fee8c-0x004fee8f
    typedef int32_t (__stdcall *SfcIsLostFn)(void *);
    const int safeSurf = !Config_Strict1998();
    if (count != 0 && count - 1 >= 0) {                       // 0x004fee92 TEST / 0x004fee97 JL
        int32_t walk = (count - 1) << 4;                      // 0x004fee96-0x004feea1
        int32_t n = count;
        do {
            RECT *srcRect = (RECT *)((uint8_t *)self->srcRects[pg >> 2] + walk); // 0x004feec7/0x004feecb
            RECT *dstRect = (RECT *)((uint8_t *)self->dstRects[pg >> 2] + walk); // 0x004feebe/0x004feec4
            if (g_bSoftwareBlit_5b7fe4) {                      // 0x004feeab-0x004feeb2
                Surface_SoftwareBlit(cleanBgSurface, srcRect,
                                     g_pBackBuffer_5fe230, dstRect, 1); // 0x004feeb4-0x004feecf
            } else {
                void *backBuf = g_pBackBuffer_5fe230;         // 0x004feed9
                if (safeSurf && (backBuf == 0 || cleanBgSurface == 0 ||
                                 ((SfcIsLostFn)(*(void ***)backBuf)[0x60 / 4])(backBuf) != 0 ||
                                 ((SfcIsLostFn)(*(void ***)cleanBgSurface)[0x60 / 4])(cleanBgSurface) != 0)) {
                    break;
                }
                ((DDSurfaceBltFn)(*(void ***)backBuf)[5])(    // 0x004feee8/0x004feef8 [EDX+0x14]
                        backBuf, dstRect, cleanBgSurface,
                        srcRect, 0x01008000u, 0);             // 0x004feede-0x004feef7 push order
            }
            walk -= 0x10;                                     // 0x004feeff
            --n;                                              // 0x004fef02
        } while (n != 0);                                     // 0x004fef07
    }
    self->counts[pg >> 2] = 0;                                // 0x004fef0b-0x004fef0e
}
RE_REPLACE_SIG(0x004fee80, CDirtyRectTracker_RestoreDirtyRectsFromSurface, "dirty_rect", "53570fbe7c");

// ===========================================================================
// CFontManager - the manager at 0x005b7e50.  24 font slots of stride 0x220
// start at +0x00; per slot (offsets relative to slot base B = this + id*0x220,
// all asm-checked in the two functions below): B+0x0c loaded byte,
// B+0x10 metrics array pointer, B+0x14 surface pointer.  The manager's own
// +0x01/+0x02 bytes are set by the ctor; +0x3310/+0x3314 are the last draw
// position pair.  (B+0x08 doubles as the manager's +0x08 pointer - it is the
// FIRST slot's field and SelectAndLoadFont stores the active slot there.)
// ===========================================================================
#define FONTSLOT_COUNT  0x18
#define FONTSLOT_STRIDE 0x220
#define FONTSLOT_LOADED 0x0c
#define FONTSLOT_METRICS 0x10
#define FONTSLOT_SURFACE 0x14

// ===========================================================================
// 0x004ff0c0  CFontManager_Construct
// __thiscall ECX = self (EAX), plain RET (RET 0, 0x004ff0f4); returns self
// (EAX survives the loop).  For all 24 slots: byte +0x0c = 0, dwords +0x10
// and +0x14 = 0 (0x004ff0ce-0x004ff0dd, EDX starts at this+0x10, step 0x220);
// then [this+0x3310] = [this+0x3314] = 0, byte [this+0x02] = 0 and byte
// [this+0x01] = 0x20 (0x004ff0df-0x004ff0ef).
// ===========================================================================
// The manager is walked by raw offsets below (RE_NOTES "I28 c1": slot stride is
// 0x220 - the ctor/dtor loops' ADD reg,0x220 - not the reply's implied 0x22c).

void * __attribute__((thiscall)) CFontManager_Construct(void *self) {
    uint8_t *p = (uint8_t *)self;
    for (int i = 0; i < FONTSLOT_COUNT; ++i) {
        p[i * FONTSLOT_STRIDE + FONTSLOT_LOADED]  = 0;        // 0x004ff0ce MOV [EDX-4],BL
        *(void **)(p + i * FONTSLOT_STRIDE + FONTSLOT_METRICS) = 0; // 0x004ff0d1
        *(void **)(p + i * FONTSLOT_STRIDE + FONTSLOT_SURFACE) = 0; // 0x004ff0d3
    }
    *(int32_t *)(p + 0x3310) = 0;                             // 0x004ff0df
    *(int32_t *)(p + 0x3314) = 0;                             // 0x004ff0e5
    p[0x02] = 0;                                              // 0x004ff0eb
    p[0x01] = 0x20;                                           // 0x004ff0ef
    return self;                                              // 0x004ff0c0 MOV EAX,ECX
}
RE_REPLACE_SIG(0x004ff0c0, CFontManager_Construct, "font", "8bc15356be");

// ===========================================================================
// 0x004ff100  CFontManager_Destruct
// __thiscall ECX = self, plain RET (RET 0, 0x004ff13d).  Per slot (ESI starts
// at this+0x14, step 0x220): byte at ESI-8 (= B+0x0c) = 0; metrics pointer at
// ESI-4 (= B+0x10): if non-NULL free via Mem_Free (0x004ff118 CALL
// 0x00523220) and store 0; surface at ESI (= B+0x14): if non-NULL Release it
// through vtable slot 2 (0x004ff129-0x004ff12c `MOV ECX,[EAX]; PUSH EAX;
// CALL [ECX+0x8]` = this PUSHed, RET 0) and store 0.  No return value.
// ===========================================================================
void __attribute__((thiscall)) CFontManager_Destruct(void *self) {
    uint8_t *p = (uint8_t *)self;
    for (int i = 0; i < FONTSLOT_COUNT; ++i) {
        uint8_t *b = p + i * FONTSLOT_STRIDE;
        b[FONTSLOT_LOADED] = 0;                               // 0x004ff10d MOV [ESI-8],BL
        void *metrics = *(void **)(b + FONTSLOT_METRICS);     // 0x004ff110
        if (metrics) {
            Mem_Free(metrics);                              // 0x004ff118
            *(void **)(b + FONTSLOT_METRICS) = 0;             // 0x004ff120
        }
        void *surface = *(void **)(b + FONTSLOT_SURFACE);     // 0x004ff123
        if (surface) {
            ((int (__stdcall *)(void *))((*(void ***)surface)[2]))(surface); // 0x004ff129-0x004ff12c Release
            *(void **)(b + FONTSLOT_SURFACE) = 0;             // 0x004ff12f
        }
    }
}
RE_REPLACE_SIG(0x004ff100, CFontManager_Destruct, "font", "5356578d71");

// ===========================================================================
// Shared layout for the three draw entry points below (0x004ffc10, 0x004fff50,
// 0x005000b0).  "rec" = *(void **)(self + 0x08): Font_Load (0x004ff140, defined
// at the end of this file) stores self + id*0x220 + 0x0c there, so rec+0xNN is slot field
// B+0x(NN+0x0c) with B the slot base used by Construct/Destruct:
//   rec+0x04  metrics array pointer (= B+0x10, freed by Destruct)
//   rec+0x08  glyph-atlas surface   (= B+0x14)
//   rec+0x18  glyph count, WORD sign-extended (MOVSX, B+0x24)
//   rec+0x21a first character, BYTE           (B+0x226)
//   rec+0x21b per-glyph x advance, SIGNED BYTE (B+0x227)
//   rec+0x21c space x advance, SIGNED BYTE     (B+0x228)
//   rec+0x21d space y advance, SIGNED BYTE     (B+0x229)
//   rec+0x21e per-glyph y advance, SIGNED BYTE (B+0x22a)
// (0x004ffdfc, 0x004ffe12, 0x004ffe20, 0x004ffef4, 0x00500102, 0x00500118,
// 0x00500126, 0x005001e9 - all read from decomp/strat_all.asm this session.)
// ===========================================================================
// Metric records are stride 0x1c; the original computes the byte offset as
// (i<<3)-i then scales by 4 (0x004ffe31-0x004ffe3e, 0x00500137-0x00500144).
// +0x00 is written by Font_Load (the 0..255 slot index as a byte) and is never
// read by these three functions.
typedef struct CGlyphMetric {
    int32_t slotIndex;                 // +0x00
    int32_t srcX;                      // +0x04
    int32_t srcY;                      // +0x08
    int32_t width;                     // +0x0c
    int32_t height;                    // +0x10
    int32_t offsetX;                   // +0x14
    int32_t offsetY;                   // +0x18
} CGlyphMetric;
static_assert(sizeof(CGlyphMetric) == 0x1c, "CGlyphMetric");

// The surface objects handed to these functions use the game's own wrapper
// vtable, not IDirectDrawSurface's: slot +0x58 (GetSurfaceDesc-style) is called
// with the object PUSHed as the first stack argument and RET 8 pops both pushes
// (0x004ffc44-0x004ffc4e, 0x005000da-0x005000e7), and slot +0x1c (BltFast-style)
// pushes this, x, y, srcSurface, srcRect, flags with RET 0x18
// (0x004ffed0-0x004ffeee, 0x005001c7-0x005001df).
//
// StratSfcDesc (the description block: size 0x6c at +0x00, HEIGHT at +0x08,
// WIDTH at +0x0c, pixel pointer at +0x24, caps 0x840 at +0x68 - the pinning
// addresses moved with it): ONE definition in src/game/shared_structs.h
// (H2, session 186). The DrawTextLine desc+0x10 asymmetry (0x004ffc46) stays
// original behaviour (RE_NOTES "I28 c2"); this TU writes that dword itself.

// The rest of the wrapper vtable slots used by the font/atlas code, with the RET
// sizes read from the push sites (the object is always PUSHed, so RET n covers it):
//   +0x00 QueryInterface(self, riid, ppv)     3 pushes, RET 0xc (0x00500c39-0x00500c42)
//   +0x08 Release(self)                       1 push,   RET 0x4 (0x00500c4d-0x00500c50)
//   +0x18 CreateSurface(self, desc, ppOut,0)  4 pushes, RET 0x10 (0x00500bfe-0x00500c00)
//   +0x58 GetSurfaceDesc(self, desc)          2 pushes, RET 0x8  (0x004ffc44, 0x005000d5)
//   +0x64 Lock(self, 0, desc, 1, 0)           5 pushes, RET 0x14 (0x00500b50-0x00500b59,
//                                                               0x00500b92-0x00500b93)
//   +0x74 SetColorKey(self, 8, &key)          3 pushes, RET 0xc  (0x00500c8b-0x00500c8e)
//   +0x80 Unlock(self, 0)                     2 pushes, RET 0x8  (0x004ff913, 0x004ffa72)
typedef int32_t (__stdcall *SfcGetDescFn)(void *self, void *desc);           // RET 8
typedef int32_t (__stdcall *SfcBltFastFn)(void *self, int32_t x, int32_t y,  // RET 0x18
        void *srcSurf, const RECT *srcRect, uint32_t flags);
typedef int32_t (__stdcall *SfcQueryInterfaceFn)(void *self, const void *riid,
        void **ppvOut);                                                      // RET 0xc
typedef int32_t (__stdcall *SfcReleaseFn)(void *self);                       // RET 4
typedef int32_t (__stdcall *SfcCreateSurfaceFn)(void *self, void *desc,
        void **ppOut, void *outer);                                          // RET 0x10
typedef int32_t (__stdcall *SfcLockFn)(void *self, void *dst, void *desc,
        uint32_t flags, void *hEvent);                                       // RET 0x14
typedef int32_t (__stdcall *SfcSetColorKeyFn)(void *self, uint32_t flags,
        const void *key);                                                    // RET 0xc

// Globals the surface helpers touch: all in src/data/globals.h (D8 task).
#ifndef NullSub_00403f60
#define NullSub_00403f60 RE_FUNC(void (__attribute__((fastcall)) *)(const char *), 0x00403f60)
#endif

static inline uint8_t *fontRec(void *self) {
    return *(uint8_t **)((uint8_t *)self + 0x08);
}

// rec+0x18 is the glyph count as a SIGNED WORD: every original loads it with
// MOVSX reg,word ptr [rec+0x18] (0x00500591, 0x005005fb, 0x00500663, 0x005006ea).
// `(int16_t)rec[0x18]` through the uint8_t * would read ONE byte and zero-extend
// it (gcc emits movzbl), turning a -1 count into +255; memcpy keeps the 16-bit
// signed read the asm shows.
static inline int32_t fontRecCount(const uint8_t *rec) {
    int16_t v;
    memcpy(&v, rec + 0x18, sizeof(v));
    return v;
}

// 0x00500550, rebuilt below (chunk 1c): __thiscall ECX = self, arg = string, RET 4
// (0x005005c4).  Prototype needed here because DrawTextLine/DrawFormattedIntOrTime
// call it earlier in this file.  Same name as the externs in menu_widgets.h:509 and
// screens.cpp:488, which stay #ifndef-guarded against this definition.
int32_t __attribute__((thiscall)) CFontManager_GetStringWidth(void *self, const char *text);
// 0x00528320: cdecl sprintf, callers pop their own arguments (ADD ESP,0xc at
// 0x004fffb4, 0x004fffe0, 0x00500029, 0x0050006b).  Same function as
// CRT_sprintf in menu_widgets.h:543.
#ifndef CRT_sprintf
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)
#endif
// 0x005b7e58: the shared static sprintf scratch — in src/data/globals.h (D8 task).

// ===========================================================================
// 0x004ffc10  CFontManager_DrawTextLine
// __thiscall ECX = self (EBX, kept in [F+0x14]); F = ESP after SUB ESP,0x94 and
// PUSH EBX,EBP,ESI,EDI (0x004ffc10-0x004ffc22), so the six stack arguments are
// [F+0xa8] text (the argument slot doubles as the walking cursor: 0x004ffc93,
// 0x004fff08), [F+0xac] destination surface, [F+0xb0] x, [F+0xb4] y,
// [F+0xb8] flag BYTE and [F+0xbc] max width; RET 0x18 (0x004fff47).  A NULL text
// jumps straight to the epilogue (0x004ffc23/0x004ffc31).
// Other local slots: [F+0x10] the trimmed COPY of the text (NULL unless the
// 0x80-and-not-8 path runs), [F+0x18] source RECT, [F+0x28] destination RECT,
// [F+0x38] the description block.
// Flags (byte arg5):
//   0x80 = fit the string into maxWidth.  With 0x8 also set, leading characters
//     are dropped from the ORIGINAL text until the rest fits or the string runs
//     out (0x004ffc60-0x004ffc9f); with 0x8 clear, the text is copied
//     (Mem_Alloc, 0x00523420, no NULL check - 0x004ffcb0) and characters are
//     chopped off the END until it fits, and it is the COPY that is drawn
//     (0x004ffca4-0x004ffd22, cursor slot rewritten at 0x004ffccb).
//   0x8 = x -= GetStringWidth(text) (right align, 0x004ffd24-0x004ffd46)
//   0x1 = x -= GetStringWidth(text) >> 1 (signed SAR, 0x004ffd56-0x004ffd6a)
//   0x2 = y -= (max over the string of metric.height + metric.offsetY) >> 1
//       (0x004ffd6c-0x004ffddd; out-of-range characters contribute nothing, and
//       the running maximum starts at 0, so a short/empty string shifts nothing)
// Per character: ' ' advances x by the SIGNED space advance rec+0x21c
// (0x004ffdf9-0x004ffe05); a character outside [rec+0x21a, rec+0x21a + count) is
// skipped without advancing x at all (0x004ffe1a / 0x004ffe28).  A glyph is only
// blitted when (x + width) < desc.width AND (y + offsetY + height) < desc.height,
// both unsigned (CMP/JNC 0x004ffe76, 0x004ffe8b).  x then advances by the SIGNED
// per-glyph advance rec+0x21b plus the glyph width (0x004ffef1-0x004ffefe).
// On exit: self+0x3310 = the advanced x, self+0x3314 = (possibly shifted) y
// (0x004fff19-0x004fff26), then the copy is freed with Mem_Free (0x00523220,
// 0x004fff2c-0x004fff3a).
// ===========================================================================
void __attribute__((thiscall)) CFontManager_DrawTextLine(
        void *self, const char *text, void *surface,
        int32_t x, int32_t y, uint8_t flags, int32_t maxWidth) {
    if (text == 0) return;                                       // 0x004ffc23/0x004ffc31
    typedef int32_t (__stdcall *SfcIsLostFn)(void *);            // IDirectDrawSurface2::IsLost vtable +0x60
    const int safeSurf = !Config_Strict1998();
    if (safeSurf) {
        if (surface == 0 || ((SfcIsLostFn)((*(void ***)surface)[0x60 / 4]))(surface) != 0)
            return;
    }

    StratSfcDesc desc;                                           // [F+0x38], not zeroed
    desc.size00 = 0x6c;                                          // 0x004ffc46: [ESP+0x40] after the 2 pushes (0x004ffc42/43) = desc+0x00
    ((SfcGetDescFn)((*(void ***)surface)[0x58 / 4]))(surface, &desc); // 0x004ffc44-0x004ffc4e

    char *copy = 0;                                              // [F+0x10]
    const char *cursor = text;                                   // [F+0xa8]

    if (flags & 0x80) {                                          // 0x004ffc58
        if (flags & 8) {                                         // 0x004ffc60
            if (cursor[0] != '\0') {                             // 0x004ffc64
                while (CFontManager_GetStringWidth(self, cursor) > maxWidth) { // 0x004ffc83
                    ++cursor;                                    // 0x004ffc92
                    if (cursor[0] == '\0') break;                // 0x004ffc9a
                }
            }
        } else {
            size_t n = strlen(cursor) + 1;                       // 0x004ffca6-0x004ffcad
            copy = (char *)Mem_Alloc(n);                       // 0x004ffcb0
            strcpy(copy, cursor);                                // 0x004ffcb7-0x004ffcf9
            if (copy[0] != '\0') {                               // 0x004ffcfb
                char *tail = copy + strlen(copy) - 1;            // 0x004ffce2-0x004ffcf9
                while (CFontManager_GetStringWidth(self, copy) > maxWidth) { // 0x004ffd13
                    *tail = '\0';                                // 0x004ffd1b
                    --tail;                                      // 0x004ffd1e
                    if (copy[0] == '\0') break;                  // 0x004ffd1f
                }
            }
            cursor = copy;                                       // 0x004ffccb
        }
    }

    if (flags & 8) x -= CFontManager_GetStringWidth(self, cursor);       // 0x004ffd38
    if (flags & 1) x -= CFontManager_GetStringWidth(self, cursor) >> 1;  // 0x004ffd63

    if (flags & 2) {                                             // 0x004ffd6c
        int32_t hmax = 0;                                        // ESI
        if (cursor != 0 && cursor[0] != '\0') {                  // 0x004ffd76/0x004ffd89
            uint8_t *rec = fontRec(self);                        // 0x004ffd8d
            int32_t count = (int32_t)*(int16_t *)(rec + 0x18);   // 0x004ffd9f
            int32_t first = (int32_t)rec[0x21a];                 // 0x004ffd92
            const CGlyphMetric *metrics = *(const CGlyphMetric **)(rec + 0x04); // 0x004ffdb2
            const char *p = cursor;
            for (;;) {
                int32_t ci = (int32_t)(int8_t)*p;                // 0x004ffd98 MOVSX EAX,AL (signed: 0x80..0xff < first)
                if (ci >= first && ci < first + count) {         // 0x004ffd9b/0x004ffda7
                    const CGlyphMetric *m = &metrics[ci - first];
                    int32_t v = m->height + m->offsetY;          // 0x004ffdb8-0x004ffdbe
                    if (v > hmax) hmax = v;                      // 0x004ffdc0
                }
                ++p;                                             // 0x004ffdcd
                if (*p == '\0') break;                           // 0x004ffdd0
            }
        }
        y -= hmax >> 1;                                          // 0x004ffdd9-0x004ffddd
    }

    // 142-fix-6 (asm.py 2026-12-02): the 1998 code reads [EBX+8] and every record
    // field ONLY inside the per-character loop (0x004ffdf9 space / 0x004ffe0a glyph,
    // re-read at 0x004ffef1), after the NUL test at 0x004ffdef `JZ 0x004fff19` - so
    // an empty string (or one the 0x80 trim emptied) never touches the font record.
    // The loads therefore live per character below, not hoisted before the loop.
    for (;;) {
        uint8_t ch = (uint8_t)*cursor;                           // 0x004ffde4-0x004ffdeb
        if (ch == 0) break;                                      // 0x004ffdef
        do {
            if (ch == ' ') {                                     // 0x004ffdf5
                x += (int8_t)fontRec(self)[0x21c];               // 0x004ffdf9/0x004ffdfc-0x004ffe03
                break;
            }
            uint8_t *rec = fontRec(self);                        // 0x004ffe0a MOV EDI,[EBX+8]
            int32_t ci = (int32_t)(int8_t)ch;                    // 0x004ffe0f MOVSX EAX,AL (signed)
            int32_t first = (int32_t)rec[0x21a];                 // 0x004ffe12
            if (ci < first || ci >= first + (int32_t)*(int16_t *)(rec + 0x18))
                break;                                           // 0x004ffe1a/0x004ffe20-0x004ffe28
            const CGlyphMetric *m =
                    &(*(const CGlyphMetric **)(rec + 0x04))[ci - first]; // 0x004ffe2e
            RECT srcRect;
            srcRect.left   = m->srcX;                            // 0x004ffe45
            srcRect.top    = m->srcY;                            // 0x004ffe3e
            srcRect.right  = m->srcX + m->width;                 // 0x004ffe50
            srcRect.bottom = m->srcY + m->height;                // 0x004ffe60
            int32_t dstY = m->offsetY + y;                       // 0x004ffe6c
            if ((uint32_t)(x + m->width) >= desc.width) break;   // 0x004ffe76 JNC
            if ((uint32_t)(dstY + m->height) >= desc.height) break;  // 0x004ffe8b JNC
            void *atlas = *(void **)(rec + 0x08);                // 0x004ffec0/0x004ffee0 MOV [EDI+8]
            if (safeSurf && (atlas == 0 || ((SfcIsLostFn)((*(void ***)atlas)[0x60 / 4]))(atlas) != 0))
                break;
            if (g_bSoftwareBlit_5b7fe4) {                         // 0x004ffe8d-0x004ffe95
                RECT dstRect;
                dstRect.left   = x;                              // 0x004ffe9b
                dstRect.top    = dstY;                           // 0x004ffe97
                dstRect.right  = x + m->width;                   // 0x004ffea8
                dstRect.bottom = dstY + m->height;               // 0x004ffeb5
                Surface_SoftwareBlit(atlas, &srcRect, surface, &dstRect, 1); // 0x004ffec9
            } else {
                ((SfcBltFastFn)((*(void ***)surface)[0x1c / 4]))(
                        surface, x, dstY, atlas, &srcRect, 0x11);    // 0x004ffed0-0x004ffeee
            }
            x += (int32_t)(int8_t)fontRec(self)[0x21b] + m->width; // 0x004ffef1 MOV ECX,[EBX+8]
                                                                   // (re-read!)/0x004ffef4-0x004ffefe
        } while (0);
        ++cursor;                                                // 0x004fff00-0x004fff0f
    }

    *(int32_t *)((uint8_t *)self + 0x3310) = x;                  // 0x004fff20
    *(int32_t *)((uint8_t *)self + 0x3314) = y;                  // 0x004fff26
    if (copy) Mem_Free(copy);                                  // 0x004fff2c-0x004fff3a
}
RE_REPLACE_SIG(0x004ffc10, CFontManager_DrawTextLine, "font", "81ec940000");

// ===========================================================================
// 0x004fff50  CFontManager_DrawFormattedIntOrTime
// __thiscall ECX = self (EBX).  The flag byte is read BEFORE the frame is set up
// (0x004fff50 MOV AL,[ESP+0x14]), then SUB ESP,0x100 (0x004fff54) and PUSH
// EBX,EDI,ESI,EBP - but the 0x40 test branches away at 0x004fff5f/0x004fff65
// before EDI/ESI/EBP are pushed, so both paths see the same six stack slots
// relative to G = ESP after the SUB: arg1 [G+0x104] the value, arg2 [G+0x108]
// surface, arg3 [G+0x10c] x, arg4 [G+0x110] y, arg5 [G+0x114] the flag BYTE,
// arg6 [G+0x118] never read anywhere in the function; RET 0x18 (0x005000a3).
// flags & 0x40 (0x004fff5a): format the value (milliseconds) as HH : MM : SS.
// q = value / 1000 (signed magic 0x10624dd3 = ceil(2^38/1000) + SAR 6,
// 0x004fff6c-0x004fff80), then into the static scratch g_SoundErrBuf (0x005b7e58):
//   sprintf(buf,  "%02d : ", q / 3600)              0x004fff82-0x004fffa0, fmt 0x0056e368
//   sprintf(tmp,  "%02d : ", (q % 3600) / 60)       0x004fffad-0x004fffd2
//   strcat(buf, tmp)                                 0x004fffdb-0x00500006
//   sprintf(tmp,  "%02d",     q % 60)                0x00500001-0x0050001b, fmt 0x0056e360
//   strcat(buf, tmp)                                 0x00500020-0x0050004e
// The first sprintf writes at the START of the shared buffer, the two later ones
// go through the 0x100-byte local and are appended by the inlined strcat
// (SCASB/MOVSD/MOVSB that copies the temp INCLUDING its NUL).  A909d fix, magic
// multipliers re-read in asm session 193: q/3600 at 0x004fff82-0x004fff93 (MOV EAX,
// 0x91a2b3c5 = ceil(2^43/3600), IMUL EBP, ADD EDX,EBP, SAR EDX,0xb, then SHR 0x1f/
// ADD round-toward-zero fixup) - NOT /100000; q%3600 is a real IDIV with
// ECX=0xe10 at 0x004fffa5-0x004fffad; (q%3600)/60 at 0x004fffaf-0x004fffc9 (MOV EAX,
// 0x88888889, IMUL ECX, ADD EDX,ECX, SAR EDX,5, fixup) - NOT /10; q%60 is IDIV
// with ECX=0x3c at 0x00500008-0x0050000e.  An earlier reply's /100000 and /10
// were wrong; the "%02d : " x2 + "%02d" fmts (0x0056e368/0x0056e360) are HH:MM:SS.
// Without bit 0x40: sprintf(buf, "%d", value) (0x00500054-0x00500066, fmt
// 0x0054a758 = "%d", read from the image this session).
// Tail: DrawTextLine(self, buf, surface, x, y, flags, maxWidth = 0) - the push
// order at 0x00500083-0x00500097 is 0 / arg5 / arg4 / arg3 / arg2 / buf, so the
// flag byte reaches DrawTextLine unchanged (its bit 0x40 is ignored there).
// ===========================================================================
void __attribute__((thiscall)) CFontManager_DrawFormattedIntOrTime(
        void *self, int32_t value, void *surface,
        int32_t x, int32_t y, uint8_t flags, int32_t arg6NotRead) {
    (void)arg6NotRead;
    char *buf = g_SoundErrBuf;                                   // 0x005b7e58
    if (flags & 0x40) {                                          // 0x004fff5a
        char tmp[0x100];                                         // SUB ESP,0x100 local
        int32_t q = value / 1000;                                // 0x004fff6c-0x004fff80
        CRT_sprintf(buf, "%02d : ", q / 3600);                   // 0x004fff82-0x004fffa0 (magic 0x91a2b3c5, SAR 0xb)
        CRT_sprintf(tmp, "%02d : ", (q % 3600) / 60);            // 0x004fffad-0x004fffd2 (IDIV 0xe10, magic 0x88888889 SAR 5)
        strcat(buf, tmp);                                        // 0x004fffdb-0x00500006
        CRT_sprintf(tmp, "%02d", q % 60);                        // 0x00500001-0x0050001b
        strcat(buf, tmp);                                        // 0x00500020-0x0050004e
    } else {
        CRT_sprintf(buf, "%d", value);                           // 0x00500054-0x00500066
    }
    CFontManager_DrawTextLine(self, buf, surface, x, y, flags, 0);   // 0x00500097
}
RE_REPLACE_SIG(0x004fff50, CFontManager_DrawFormattedIntOrTime, "font", "8a44241481");

// ===========================================================================
// 0x005000b0  CFontManager_DrawVerticalTextCentered
// __thiscall ECX = self (ESI, saved at [G+0x00] by 0x005000c3); G = ESP after
// SUB ESP,0x90 (0x005000b0).  PUSH ESI,EDI (0x005000b6-0x005000b7), and only
// after the string is found non-NULL PUSH EBP,EBX (0x005000cd, 0x005000d9); four
// stack arguments: arg1 [G+0x94] text (its slot is also the walking cursor,
// 0x005001f9-0x00500208), arg2 [G+0x98] destination surface (EBP), arg3 [G+0x9c]
// the centred x, arg4 [G+0xa0] the starting y (EBX); RET 0x10 (0x0050022f).
// Locals: description block at G+0x24 with the size 0x6c written at desc+0x00
// (0x005000df), source RECT at G+0x04 (0x00500140-0x00500161) and destination
// RECT at G+0x14 (0x00500197-0x005001b7).
// Each character is drawn centred on arg3 - dstX = arg3 - (width >> 1) with a
// signed SAR (0x0050016f-0x00500173) - and the y cursor starts at arg4 and grows
// downwards: ' ' adds the SIGNED space-y advance rec+0x21d (0x00500102-0x00500109)
// and a drawn glyph adds the SIGNED per-glyph y advance rec+0x21e plus its height
// (0x005001e2-0x005001f3).  A character outside [rec+0x21a, rec+0x21a + count),
// or one whose (dstX + width) >= desc.width or (dstY + height) >= desc.height
// (unsigned CMP/JNC at 0x00500180 / 0x0050018b, dstY = offsetY + y from
// 0x00500175-0x0050017a), is skipped without advancing y.
// On exit self+0x3314 = the y cursor and self+0x3310 = arg3
// (0x00500212-0x00500220); an empty string still stores both (0x005000f5).
// ===========================================================================
void __attribute__((thiscall)) CFontManager_DrawVerticalTextCentered(
        void *self, const char *text, void *surface, int32_t centerX, int32_t startY) {
    if (text == 0) return;                                       // 0x005000c1/0x005000c7

    StratSfcDesc desc;                                           // G+0x24, not zeroed
    desc.size00 = 0x6c;                                          // 0x005000df
    ((SfcGetDescFn)((*(void ***)surface)[0x58 / 4]))(surface, &desc); // 0x005000d5-0x005000e7

    const char *cursor = text;
    int32_t y = startY;                                          // EBX
    // 142-fix-6 (asm.py 2026-12-02): [ESI+8] is read ONLY per character
    // (0x005000ff space / 0x00500110 glyph, re-read from the saved self slot at
    // 0x005001e2-0x005001e6), after the NUL test at 0x005000f5 `JZ 0x00500212` -
    // an empty string still stores self+0x3310/0x3314 (0x00500212-0x00500220)
    // without ever dereferencing the font record. Do not hoist these loads.
    for (;;) {
        uint8_t ch = (uint8_t)*cursor;                           // 0x005000ea
        if (ch == 0) break;                                      // 0x005000f5
        do {
            if (ch == ' ') {                                     // 0x005000fb
                y += (int8_t)fontRec(self)[0x21d];               // 0x005000ff/0x00500102-0x00500109
                break;
            }
            uint8_t *rec = fontRec(self);                        // 0x00500110 MOV EDI,[ESI+8]
            // 0x00500115 MOVSX EAX,AL (A909d fix, session 193): bytes 0x80..0xff
            // sign-extend to negative ci and take the JL at 0x00500120, skipped
            // without advancing y, exactly as in 0x004ffc10 (chunk 6).
            int32_t ci = (int32_t)(int8_t)ch;                    // 0x00500115
            int32_t first = (int32_t)rec[0x21a];                 // 0x00500118
            if (ci < first || ci >= first + (int32_t)*(int16_t *)(rec + 0x18))
                break;                                           // 0x00500120/0x00500126-0x0050012e
            const CGlyphMetric *m =
                    &(*(const CGlyphMetric **)(rec + 0x04))[ci - first]; // 0x00500134
            RECT srcRect;
            srcRect.left   = m->srcX;                            // 0x0050014b
            srcRect.top    = m->srcY;                            // 0x00500140
            srcRect.right  = m->srcX + m->width;                 // 0x00500156
            srcRect.bottom = m->srcY + m->height;                // 0x0050015f
            int32_t dstX = centerX - (m->width >> 1);             // 0x0050016f-0x00500173
            int32_t dstY = m->offsetY + y;                       // 0x0050017a
            if ((uint32_t)(dstX + m->width) >= desc.width) break;    // 0x00500180 JNC
            if ((uint32_t)(dstY + m->height) >= desc.height) break;  // 0x0050018b JNC
            void *atlas = *(void **)(rec + 0x08);                // 0x005001bb/0x005001ca MOV [EDI+8]
            if (g_bSoftwareBlit_5b7fe4) {                         // 0x0050018d-0x00500195
                RECT dstRect;
                dstRect.left   = dstX;                           // 0x0050019b
                dstRect.top    = dstY;                           // 0x00500197
                dstRect.right  = dstX + m->width;                // 0x005001aa
                dstRect.bottom = dstY + m->height;               // 0x005001b7
                Surface_SoftwareBlit(atlas, &srcRect, surface, &dstRect, 1); // 0x005001c0
            } else {
                ((SfcBltFastFn)((*(void ***)surface)[0x1c / 4]))(
                        surface, dstX, dstY, atlas, &srcRect, 0x11);    // 0x005001c7-0x005001df
            }
            y += (int32_t)(int8_t)fontRec(self)[0x21e] + m->height; // 0x005001e2-0x005001e9
                                                                   // reload self,[+8]/0x005001e9-0x005001f3
        } while (0);
        ++cursor;                                                // 0x005001f9-0x00500208
    }
    *(int32_t *)((uint8_t *)self + 0x3314) = y;                  // 0x00500219
    *(int32_t *)((uint8_t *)self + 0x3310) = centerX;            // 0x00500220
}
RE_REPLACE_SIG(0x005000b0, CFontManager_DrawVerticalTextCentered, "font", "81ec900000");

// ===========================================================================
// I28 chunk 1c (M043): the four string-measurement entry points that every text
// widget calls, plus the surface helpers the font loader uses.  All bodies were
// re-read from decomp/strat_all.asm on 2026-10-29.
// ===========================================================================

// ===========================================================================
// 0x00500550  CFontManager_GetStringWidth
// __thiscall ECX = self (kept in EBP, 0x00500551), [ESP+4] = string, RET 4
// (0x005005c4).  A NULL string returns 0 (0x00500557-0x0050055e).  Per character:
// ' ' contributes (int8) rec+0x21c (0x0050056c-0x0050057b); any other character
// inside [(uint8) rec+0x21a, (int16) rec+0x18 + first) contributes
// metrics[ci-first].width read as a DWORD (0x005005b1) plus (int8) rec+0x21b
// (0x005005a7); an out-of-range character contributes nothing (0x0050058f,
// 0x00500597 -> 0x005005b8).  The character index is sign-extended (MOVSX EDX,DL,
// 0x00500582) while `first` is zero-extended (XOR EBX,EBX + MOV BL,[ESI+0x21a],
// 0x00500580-0x00500585), so bytes >= 0x80 are always out of range.
// rec/metrics/first/last are re-loaded per character exactly as the original does
// them inside the loop (0x00500571, 0x0050057d), so an empty string never touches
// rec (0x00500565/0x00500567).
// ===========================================================================
int32_t __attribute__((thiscall)) CFontManager_GetStringWidth(void *self, const char *text) {
    if (text == 0) return 0;                                   // 0x00500557 / 0x0050055b
    int32_t total = 0;                                         // 0x00500563 XOR EAX,EAX
    uint8_t ch = (uint8_t)*text;                               // 0x00500561 MOV DL,[ECX]
    while (ch != 0) {                                          // 0x00500565, 0x005005bc
        uint8_t *rec = fontRec(self);                          // 0x00500571 / 0x0050057d
        if (ch == ' ') {                                       // 0x0050056c CMP DL,0x20
            total += (int8_t)rec[0x21c];                       // 0x00500574 MOVSX EDX,byte
        } else {
            int32_t ci = (int8_t)ch;                           // 0x00500582 MOVSX EDX,DL
            int32_t first = (uint8_t)rec[0x21a];               // 0x00500580/0x00500585
            if (ci >= first                                    // 0x0050058d JL -> skip
                    && ci < fontRecCount(rec) + first) {       // 0x00500591-0x00500599
                const CGlyphMetric *metrics = *(const CGlyphMetric **)(rec + 0x04);
                total += metrics[ci - first].width + (int8_t)rec[0x21b]; // 0x005005a7-0x005005b6
            }
        }
        ch = (uint8_t)*++text;                                 // 0x005005b8-0x005005bb
    }
    return total;
}
RE_REPLACE_SIG(0x00500550, CFontManager_GetStringWidth, "font", "558be98b4c");

// ===========================================================================
// 0x005005d0  CFontManager_GetStringMaxHeight
// __thiscall ECX = self, [ESP+4] = string, RET 4 (0x0050062d).  NULL -> 0
// (0x005005d5-0x005005dc).  Unlike GetStringWidth there is NO space special case
// and no 32-bit sum: for every in-range character it computes
// metrics[ci-first].height + metrics[...].offsetY (0x00500614-0x0050061a, both as
// DWORDs) and keeps it only if strictly greater than the running best
// (CMP ECX,EAX / JLE, 0x0050061c), so a string whose glyphs all measure <= 0
// returns 0 (the initial best, 0x005005e2).  Characters are sign-extended here too
// (MOV BL,[EDI] then MOVSX ECX,BL, 0x005005e0/0x005005f4) and `first` is
// zero-extended (0x005005ec/0x005005ee).
// ===========================================================================
int32_t __attribute__((thiscall)) CFontManager_GetStringMaxHeight(void *self, const char *text) {
    if (text == 0) return 0;                                   // 0x005005d5-0x005005dc
    int32_t best = 0;                                          // 0x005005e2
    int8_t ch = (int8_t)*text;                                 // 0x005005e0 MOV BL,[EDI]
    while (ch != 0) {                                          // 0x005005e4, 0x00500626
        uint8_t *rec = fontRec(self);                          // 0x005005e9
        int32_t ci = (int32_t)ch;                              // 0x005005f4 MOVSX ECX,BL
        int32_t first = (uint8_t)rec[0x21a];                   // 0x005005ec/0x005005ee
        if (ci >= first                                        // 0x005005f7 JL -> next char
                && ci < fontRecCount(rec) + first) {           // 0x005005fb-0x00500603
            const CGlyphMetric *m =
                    &(*(const CGlyphMetric **)(rec + 0x04))[ci - first]; // 0x0050060e-0x00500611
            int32_t v = m->height + m->offsetY;                // 0x00500614-0x0050061a
            if (v > best) best = v;                            // 0x0050061c JLE keeps best
        }
        ch = (int8_t)*++text;                                  // 0x00500622-0x00500625
    }
    return best;
}
RE_REPLACE_SIG(0x005005d0, CFontManager_GetStringMaxHeight, "font", "578b7c2408");

// ===========================================================================
// 0x00500630  CFontManager_GetCharWidth
// __thiscall ECX = self, [ESP+4] = POINTER to the character (the caller passes the
// address; 0x00500630 MOV EAX,[ESP+4], the byte is read at 0x0050063d), RET 4.
// NULL pointer -> 0 (0x00500635-0x00500639).  ' ' -> (int8) rec+0x21c
// (0x0050063f-0x0050064e); an out-of-range character also -> (int8) rec+0x21c,
// i.e. the space width (0x00500683 path), which is the visible difference from
// GetStringWidth (which adds nothing for those).  In-range ->
// metrics[ci-first].width (DWORD, 0x0050067c).  Character sign-extended
// (MOVSX EAX,AL, 0x00500656), first zero-extended (XOR EDX,EDX +
// MOV DL,[ECX+0x21a], 0x00500654-0x00500659).
// ===========================================================================
int32_t __attribute__((thiscall)) CFontManager_GetCharWidth(void *self, const char *chPtr) {
    if (chPtr == 0) return 0;                                  // 0x00500635-0x00500639
    uint8_t *rec = fontRec(self);                              // 0x00500643 / 0x00500651
    int8_t ch = (int8_t)*chPtr;                                // 0x0050063d MOV AL,[EAX]
    if (ch == ' ') return (int8_t)rec[0x21c];                  // 0x0050063f-0x0050064e
    int32_t ci = (int32_t)ch;                                  // 0x00500656 MOVSX EAX,AL
    int32_t first = (uint8_t)rec[0x21a];                       // 0x00500654 / 0x00500659
    if (ci < first || ci >= fontRecCount(rec) + first)         // 0x0050065f/0x00500669
        return (int8_t)rec[0x21c];                             // 0x00500661/0x0050066b -> 0x00500683
    const CGlyphMetric *metrics = *(const CGlyphMetric **)(rec + 0x04); // 0x00500676
    return metrics[ci - first].width;                          // 0x00500679-0x0050067c
}
RE_REPLACE_SIG(0x00500630, CFontManager_GetCharWidth, "font", "8b44240456");

// ===========================================================================
// 0x00500690  CFontManager_GetSubstringWidth
// __thiscall ECX = self; three stack arguments, RET 0xc (0x00500729):
// [ESP+4] text, [ESP+0xc] (slot E+0x8, arg2) base offset (read as a DWORD at 0x005006a5),
// E+0xc (arg3) max character count (read as a WORD at [ESP+0x1c] at 0x005006bd).  Ghidra types the
// last two `short`; the loads here are 0x005006a5 (32-bit) and 0x005006bd
// (16-bit), so base is a DWORD and the count a WORD.
// A NULL text returns the base (0x00500699 MOV AX,[ESP+0xc] after PUSH EBP): note
// the original writes only AX, leaving EAX's upper half as the caller left it - a
// rebuild cannot reproduce that garbage, and the callers (menu_widgets.h:483) use
// the value as an int offset, so the full base is returned. M144-3: the only 1998
// caller truncates the return anyway - 0x004ee2e4 CALL then 0x004ee2ec MOVSX EAX,AX
// - so the residue never reaches game logic; keep the deviation (fixlog row
// CODE_REVIEW_2026-11-28_fixlog.md M144-3).
// The count is compared against the low 16 bits of the counter (the counter is a
// DWORD local at [ESP+0x14] incremented as a DWORD but compared as a WORD,
// 0x005006b8-0x005006c2), and both contributions are 16-bit sums (MOV DX,[+0xc] /
// ADD DX,SI at 0x0050070b-0x0050070f, MOVSX DX,byte at 0x005006cc) that are then
// added to EAX with ADD EAX,EDX (0x00500712). EDX's upper half there is NEVER
// cleared: it is the rec pointer (0x005006c9-0x005006cc leaves the upper half of
// the loaded pointer) resp. the metrics element address from the LEA at
// 0x00500708, so the original sums base + (16-bit width contributions) +
// (pointer & 0xFFFF0000) per contributing character. The rebuild reproduces that
// exactly (session 86: the self-test 0x00500690 pins it; the old "keep the 16-bit
// value" form deviated from the asm).
// ' ' -> rec+0x21c byte (sign-extended, 0x005006cc); an in-range glyph ->
// width (16-bit load) + (int8) rec+0x21b (MOVSX SI,byte, 0x00500700); out of range
// -> nothing (0x005006e8 / 0x005006f2 -> 0x00500714).
// ===========================================================================
int32_t __attribute__((thiscall)) CFontManager_GetSubstringWidth(
        void *self, const char *text, int32_t base, int32_t maxChars) {
    if (text == 0) return base;                                // 0x00500695-0x0050069f
    int32_t acc = base;                                        // 0x005006a5
    int32_t n = 0;                                             // 0x005006ae
    int8_t ch = (int8_t)*text;                                 // 0x005006a2
    for (;;) {
        if (ch == 0) break;                                    // 0x005006ab/0x005006b6, 0x0050071d
        if ((int16_t)n == (int16_t)maxChars) break;            // 0x005006b8-0x005006c2
        uint8_t *rec = fontRec(self);                          // 0x005006c9 / 0x005006d6
        if (ch == ' ') {                                       // 0x005006c4
            uint32_t edx = (uint32_t)(uintptr_t)rec;           // 0x005006c9 MOV EDX,[ECX+8]
            edx = (edx & 0xFFFF0000u)                          // MOVSX DX keeps upper half
                  | (uint32_t)(uint16_t)(int16_t)(int8_t)rec[0x21c];
            acc += (int32_t)edx;                               // 0x00500712 ADD EAX,EDX
        } else {
            int32_t ci = (int32_t)ch;                          // 0x005006db MOVSX EDX,DL
            int32_t first = (uint8_t)rec[0x21a];               // 0x005006d9-0x005006de
            if (ci >= first                                    // 0x005006e6 JL -> 0x00500714
                    && ci < fontRecCount(rec) + first) {       // 0x005006ea-0x005006f2
                const CGlyphMetric *metrics = *(const CGlyphMetric **)(rec + 0x04); // 0x005006fd
                const CGlyphMetric *m = &metrics[ci - first];  // 0x00500708 LEA EDX,[EDX+EDI*4]
                uint32_t edx = (uint32_t)(uintptr_t)m;
                edx = (edx & 0xFFFF0000u)                      // MOV DX,[EDX+0xc] (0x0050070b)
                      | (uint32_t)(uint16_t)(
                            (uint16_t)(int16_t)m->width
                            + (uint16_t)(int16_t)(int8_t)rec[0x21b]); // ADD DX,SI 0x0050070f
                acc += (int32_t)edx;                           // 0x00500712
            }
        }
        ch = (int8_t)*++text;                                  // 0x00500718-0x0050071b
        ++n;                                                   // 0x0050071c/0x0050071f
    }
    return acc;
}
RE_REPLACE_SIG(0x00500690, CFontManager_GetSubstringWidth, "font", "558b6c2408");

// ===========================================================================
// 0x00500b00  AdvanceBackbufferPageIndex
// __cdecl, no arguments, plain RET (0x00500b32).  It walks the byte page counter
// g_nBlitPage_5bc4d4 modulo g_nDrawPage_5b7bd4, but only while two globals are
// non-zero: [0x005fe240] (0x00500b00-0x00500b0a) and [0x005fe364]
// (0x00500b0c-0x00500b12) - either one zero stores 0.  Both byte counters are
// read through zeroed registers (0x00500b14-0x00500b1e), the last page is
// `pages-1` in 32-bit arithmetic (DEC ECX, 0x00500b24 - with pages == 0 that is
// 0xffffffff, which a 0..255 page value can never equal), and the increment is an
// 8-bit INC (0x00500b2b), so it wraps at 256.
// ===========================================================================
void AdvanceBackbufferPageIndex(void) {
    uint8_t next = 0;                                          // 0x00500b06 XOR EAX,EAX
    if (g_unk_5fe240 != 0 && g_unk_5fe364 != 0) {              // 0x00500b00-0x00500b12
        uint32_t pages = g_nDrawPage_5b7bd4;                   // 0x00500b18 MOV CL,...
        uint32_t cur = g_nBlitPage_5bc4d4;                     // 0x00500b1e MOV DL,...
        if (cur != pages - 1)                                  // 0x00500b24-0x00500b27 JZ keeps 0
            next = (uint8_t)(cur + 1);                         // 0x00500b29/0x00500b2b
    }
    g_nBlitPage_5bc4d4 = next;                                 // 0x00500b2d MOV [0x5bc4d4],AL
}
RE_REPLACE_SIG(0x00500b00, AdvanceBackbufferPageIndex, "font", "8b0d40e25f");

// ===========================================================================
// 0x00500b40  LockSurfaceAndGetBits
// __fastcall ECX = surface, no stack arguments, plain RET (0x00500b7d); same name
// as the screens.cpp:554 extern.  The desc is a stack StratSfcDesc (SUB ESP,0x6c,
// 0x00500b40) that is NOT zeroed: only its size field is written, at 0x00500b51
// (base = ESP+0x14 after the five pushes at 0x00500b45-0x00500b50).  The vtable
// call is slot +0x64 with the arguments (self, 0, &desc, 1, 0) - pushes 0, 1,
// &desc, 0, self in that order - and RET 0x14 pops five dwords, which also
// removes the first PUSH 0x0 and leaves ESP on the desc base (0x00500b76 then
// reads desc+0x24).  The HRESULT is stored in g_lastBlitResult_5b3a50
// (0x00500b5e); on failure the code goes to NullSub_00403f60 in ECX with no push
// (0x00500b65-0x00500b67) and then Explore_FatalErrorExit(0x0056e4a8)
// (0x00500b6c-0x00500b71), after which the original STILL falls through to
// 0x00500b76 and returns desc+0x24 - the rebuild does the same.
// ===========================================================================
void *__attribute__((fastcall)) LockSurfaceAndGetBits(void *surface) {
    StratSfcDesc desc;                    // SUB ESP,0x6c: only +0x00 written (0x00500b51)
    desc.size00 = 0x6c;
    int32_t hr = ((SfcLockFn)((*(void ***)surface)[0x64 / 4]))(
            surface, 0, &desc, 1, 0);                         // 0x00500b43/0x00500b59
    g_lastBlitResult_5b3a50 = hr;                             // 0x00500b5e
    if (hr != 0) {                                            // 0x00500b5c/0x00500b63
        NullSub_00403f60((const char *)(uintptr_t)hr);        // 0x00500b65-0x00500b67 (ECX = code)
        Explore_FatalErrorExit(kStrCannotSafeLock);                 // 0x00500b6c-0x00500b71
    }
    return (void *)desc.lpSurface;                            // 0x00500b76 MOV EAX,[ESP+0x24]
}
RE_REPLACE_SIG(0x00500b40, LockSurfaceAndGetBits, "font", "83ec6c8b01");

// ===========================================================================
// 0x00500b80  LockSurfaceAndGetPixelsWithDesc
// __fastcall ECX = surface, EDX = the CALLER's StratSfcDesc (kept in ESI,
// 0x00500b81), plain RET (0x00500bb4).  It writes 0x6c into desc+0x00 for the
// caller (0x00500b87), makes the same slot-+0x64 Lock(self, 0, desc, 1, 0) call
// (pushes 0, 1, desc, 0, self: 0x00500b83-0x00500b92, RET 0x14) and returns
// desc+0x24 (0x00500bb0).  Error handling is identical to 0x00500b40 (same
// 0x0056e4a8 message), again without an early return.
// ===========================================================================
void *__attribute__((fastcall)) LockSurfaceAndGetPixelsWithDesc(
        void *surface, StratSfcDesc *desc) {
    desc->size00 = 0x6c;                                      // 0x00500b87 MOV [ESI],0x6c
    int32_t hr = ((SfcLockFn)((*(void ***)surface)[0x64 / 4]))(
            surface, 0, desc, 1, 0);                          // 0x00500b8d/0x00500b93
    g_lastBlitResult_5b3a50 = hr;                             // 0x00500b98
    if (hr != 0) {                                            // 0x00500b96/0x00500b9d
        NullSub_00403f60((const char *)(uintptr_t)hr);        // 0x00500b9f-0x00500ba1
        Explore_FatalErrorExit(kStrCannotSafeLock);                 // 0x00500ba6-0x00500bab
    }
    return (void *)desc->lpSurface;                           // 0x00500bb0 MOV EAX,[ESI+0x24]
}
RE_REPLACE_SIG(0x00500b80, LockSurfaceAndGetPixelsWithDesc, "font", "568bf26a00");

// ===========================================================================
// 0x00500bc0  QuickSurfaceCreate
// __fastcall ECX = width (-> EDI, 0x00500bd2), EDX = height (-> ESI, 0x00500bc9),
// plain RET (0x00500cc8); same name as the menu.cpp:2247 / screens.cpp:489
// externs.  Frame: SUB ESP,0x74 (0x00500bc0) with the desc at local+8 (the LEA at
// 0x00500bd5), the CreateSurface output at local+0 (LEA at 0x00500bcc) and the
// QueryInterface output at local+4 (LEA at 0x00500c35).  Only five desc fields are
// written: +0x00 = 0x6c (0x00500bd9), +0x04 = 7 (0x00500be1), +0x68 = 0x840
// ([ESP+0x80] at 0x00500be9, which pins the +0x68 offset), +0x0c = width
// (0x00500bf4) and +0x08 = height (0x00500bf8) - the original never initialises
// the rest of the 0x6c-byte struct nor the two output slots; the rebuild zeroes
// the two pointers only (they are read back at 0x00500c31/0x00500c80 even when
// the call failed, because none of the error paths returns early).
// Sequence: CreateSurface via [0x005fe224] slot +0x18 (4 pushes, RET 0x10),
// QueryInterface(&0x0053b7f0) on the result at slot +0x00, Release of the temporary
// at slot +0x08, then SetColorKey(out, 8, &0x005b7a88) at slot +0x74; each HRESULT
// goes to g_lastBlitResult_5b3a50.  The QueryInterface failure test re-reads that
// global AFTER the Release (0x00500c53), so the rebuild reads it again too.  The
// three error paths all do NullSub_00403f60(code in ECX), then
// CRT_sprintf(g_SoundErrBuf, fmt, width, height) (cdecl, ADD ESP,0x10) and
// Explore_FatalErrorExit(g_SoundErrBuf); the formats are 0x0056e518 for the first two
// and 0x0056e4c0 for the SetColorKey one.  No GetSurfaceDesc call, and the return
// value is the QueryInterface output (0x00500cbf), not the temporary.
// ===========================================================================
void *__attribute__((fastcall)) QuickSurfaceCreate(int32_t width, int32_t height) {
    void *factory = g_pSfcFactory_5fe224;                     // 0x00500bc3
    StratSfcDesc desc;              // SUB ESP,0x74; the original leaves it uninitialised
    void *temp = 0;                                           // local+0 output slot
    void *surf = 0;                                           // local+4 output slot
    desc.size00 = 0x6c;                                       // 0x00500bd9
    desc.flags04 = 7;                                         // 0x00500be1
    desc.caps68 = 0x840;                                      // 0x00500be9 ([ESP+0x80])
    desc.width = (uint32_t)width;                             // 0x00500bf4
    desc.height = (uint32_t)height;                           // 0x00500bf8
    int32_t hr = ((SfcCreateSurfaceFn)((*(void ***)factory)[0x18 / 4]))(
            factory, &desc, &temp, 0);                        // 0x00500bfc-0x00500c00
    g_lastBlitResult_5b3a50 = hr;                             // 0x00500c05
    if (hr != 0) {                                            // 0x00500c03/0x00500c0a
        NullSub_00403f60((const char *)(uintptr_t)hr);        // 0x00500c0c-0x00500c0e
        CRT_sprintf(g_SoundErrBuf, kStrQuickSurfCreate_56e518, width, height); // 0x00500c13-0x00500c24
        Explore_FatalErrorExit(g_SoundErrBuf);                      // 0x00500c27-0x00500c2c
    }
    hr = ((SfcQueryInterfaceFn)((*(void ***)temp)[0]))(temp, g_iid_53b7f0, &surf);
                                                              // 0x00500c39-0x00500c42
    g_lastBlitResult_5b3a50 = hr;                             // 0x00500c44
    ((SfcReleaseFn)((*(void ***)temp)[0x8 / 4]))(temp);       // 0x00500c4e-0x00500c50
    if (g_lastBlitResult_5b3a50 != 0) {                       // 0x00500c53-0x00500c5b
        NullSub_00403f60((const char *)(uintptr_t)g_lastBlitResult_5b3a50); // 0x00500c5d
        CRT_sprintf(g_SoundErrBuf, kStrQuickSurfCreate_56e518, width, height); // 0x00500c62-0x00500c73
        Explore_FatalErrorExit(g_SoundErrBuf);                      // 0x00500c76-0x00500c7b
    }
    hr = ((SfcSetColorKeyFn)((*(void ***)surf)[0x74 / 4]))(
            surf, 8, g_colorKey_5b7a88);                      // 0x00500c8c-0x00500c8e
    g_lastBlitResult_5b3a50 = hr;                             // 0x00500c93
    if (hr != 0) {                                            // 0x00500c91/0x00500c98
        NullSub_00403f60((const char *)(uintptr_t)hr);        // 0x00500c9a-0x00500c9c
        CRT_sprintf(g_SoundErrBuf, kStrQuickSurfColorKey_56e4c0, width, height); // 0x00500ca1-0x00500cb2
        Explore_FatalErrorExit(g_SoundErrBuf);                      // 0x00500cb5-0x00500cba
    }
    return surf;                                              // 0x00500cbf MOV EAX,[ESP+0xc]
}
RE_REPLACE_SIG(0x00500bc0, QuickSurfaceCreate, "font", "83ec74a124");

// ===========================================================================
// 0x00500cd0  ConvertSurface1555To565_R6
// __fastcall ECX = pixel buffer (in place), EDX = columns, [ESP+4] = rows,
// RET 4 (0x00500d07).  rows <= 0 returns immediately (0x00500cd4-0x00500cd6); the
// column guard is re-evaluated for EVERY row (TEST EDX,EDX / JLE inside the outer
// loop at 0x00500cdd), and a non-positive column count therefore advances nothing
// at all - the buffer cursor lives only in ECX, and there is no per-row stride
// recompute.  Per pixel: (v & 0x3ff) | ((v & 0xfc00) << 1) truncated to 16 bits,
// i.e. X1R5G5B5 -> R5G6B5 where the red field moves one bit up (0x00500ce9-
// 0x00500cfb); the 16-bit load/truncation (MOV AX / MOV word [ECX-2],AX) makes
// bit 15 fall out, exactly like the uint16_t cast below.
// ===========================================================================
void __attribute__((fastcall)) ConvertSurface1555To565_R6(
        uint16_t *pixels, int32_t columns, int32_t rows) {
    if (rows <= 0) return;                                    // 0x00500cd4-0x00500cd6
    for (int32_t r = rows; r > 0; --r) {                      // 0x00500cdb, 0x00500d01-0x00500d02
        if (columns > 0) {                                    // 0x00500cdd-0x00500cdf
            for (int32_t c = columns; c > 0; --c) {           // 0x00500ce1, 0x00500cfa/0x00500cff
                uint16_t v = *pixels;                         // 0x00500ce3 MOV AX,[ECX]
                *pixels = (uint16_t)((uint32_t)(v & 0x3ff)
                        | (uint32_t)((v & 0xfc00) << 1));     // 0x00500ceb-0x00500cfb
                ++pixels;                                     // 0x00500ce6 ADD ECX,0x2
            }
        }
    }
}
RE_REPLACE_SIG(0x00500cd0, ConvertSurface1555To565_R6, "font", "8b44240485");

// ===========================================================================
// I28 chunk 1d: the two vertical/wrap draw helpers and the word-wrap pair.
// Prototypes first: DrawWrappedTextBox (0x00500370) calls WrapStringIntoLines
// (0x00500730) and GetWrappedTextHeight (0x005008e0) also calls it, so both are
// declared before their use.  Same names as the RE_FUNC externs now in
// dialogs.cpp:118 and screens.cpp:533 (renamed from CFontManager_DrawWrappedText,
// which was this file's 0x00500370 under a non-canonical name).
// ===========================================================================
char **__attribute__((thiscall)) CFontManager_WrapStringIntoLines(
        void *self, const char *str, int32_t width, int32_t height,
        int32_t *outLineCount);
int32_t __attribute__((thiscall)) CFontManager_GetWrappedTextHeight(
        void *self, const char *str, int32_t width);

// The screen height WORD (g_nScreenHeight_5b7834 in src/data/globals.h; read with
// MOVSX at 0x005008e8 as the wrap height of GetWrappedTextHeight).

// ===========================================================================
// 0x00500240  CFontManager_DrawVerticalTextCentered's bottom-aligned sibling
// __thiscall ECX = self (saved in [F+0x10] at 0x00500252 because the loops
// clobber EBX); F = ESP after SUB ESP,0x70 and PUSH EBX,EBP,ESI,EDI
// (0x00500240-0x00500246), so the four stack arguments are [F+0x84] text,
// [F+0x88] destination surface, [F+0x8c] x centre, [F+0x90] bottom y;
// RET 0x10 (0x00500367).  NULL text jumps to the epilogue (0x00500250/0x00500256).
// The surface's GetSurfaceDesc (wrapper vtable slot +0x58, object PUSHed, RET 8)
// is called with a 0x6c-sized block at [F+0x14] whose only initialised field is
// the size (0x0050026b) and whose result and contents are then NEVER read
// (0x00500276 goes straight to the string scan) - side effect only, kept.
// Pass 1 (0x00500280-0x005002d5) sums the vertical extent: ' ' adds the SIGNED
// space y advance rec+0x21d, any other character adds (int16)(glyph height +
// SIGNED per-glyph y advance rec+0x21e) when it lies in
// [rec+0x21a, rec+0x21a + (int16)rec+0x18) - the character index is MOVSX-ed
// (0x00500298), so 0x80..0xff never matches - and adds nothing otherwise.
// Pass 2 (0x005002ee-0x0050033c) walks the string from the start again with NO
// space case at all and subtracts the same per-glyph amount while the text still
// hangs above the bottom.  The accumulator (ESI) is only ever read back through
// MOVSX SI (0x005002e5, 0x00500334, 0x00500350), so its upper half - garbage in
// the original: 0x00500287 is a 16-bit MOVSX into CX, keeping the stale surface
// vtable high half from 0x00500269, and 0x005002cd adds all of EDX, whose high
// half is the (index*7) bits - does not matter; the rebuild keeps the running
// total in an int16_t (RE_NOTES "I28 d1").
// The tail guard tests the POINTER (0x0050033e TEST EDI,EDI), not the character,
// so the DrawVerticalTextCentered call always runs once the text is non-NULL.
// ===========================================================================
void __attribute__((thiscall)) CFontManager_DrawVerticalTextBottomAligned(
        void *self, const char *text, void *surface,
        int32_t centerX, int32_t bottomY) {
    if (text == 0) return;                                       // 0x00500250/0x00500256

    StratSfcDesc desc;                                           // [F+0x14], not zeroed
    desc.size00 = 0x6c;                                          // 0x0050026b
    ((SfcGetDescFn)((*(void ***)surface)[0x58 / 4]))(surface, &desc); // 0x00500263-0x00500273

    // 142-fix-6 (asm.py 2026-12-02): pass 1 NUL-tests FIRST (0x0050027a/0x0050027e
    // `JZ 0x005002de`) and only then dereferences [EBX+8], per character
    // (0x00500284 space / 0x00500293 glyph); pass 2 re-reads it per character at
    // 0x005002f4, inside the y-guard AND after the loop-entry NUL test at
    // 0x005002f0-0x005002f2. So an empty string never touches the record: it falls
    // through to the tail (0x0050033e-0x0050035b) and calls 0x005000b0 with
    // total = 0. The loads below are per character exactly as in the asm.
    int16_t total = 0;                                           // ESI, low half only
    for (const char *p = text; p[0] != '\0'; ++p) {              // 0x00500276-0x005002d5
        int32_t c = (int32_t)(signed char)p[0];                  // 0x00500298 MOVSX EAX,AL
        if (p[0] == ' ') {                                       // 0x00500280 CMP AL,0x20
            total += (int8_t)fontRec(self)[0x21d];               // 0x00500284/0x00500287-0x0050028f
        } else {
            uint8_t *rec = fontRec(self);                        // 0x00500293 MOV ECX,[EBX+8]
            int32_t firstChar = (int32_t)rec[0x21a];             // 0x0050029b
            if (c >= firstChar
                && c < (int32_t)*(int16_t *)(rec + 0x18) + firstChar) { // 0x005002a1-0x005002ad
                int32_t i = c - firstChar;
                total += (int16_t)((int16_t)(*(CGlyphMetric **)(rec + 0x04))[i].height
                        + (int8_t)rec[0x21e]);                   // 0x005002b8/0x005002bb/0x005002c6-0x005002cd
            }
        }
    }

    const char *p = text;                                        // 0x005002d7 reloads EDI = text
    while (bottomY - (int32_t)total < 0 && p[0] != '\0') {        // 0x005002e5-0x005002f2, 0x00500334-0x0050033c
        int32_t c = (int32_t)(signed char)p[0];                  // 0x005002f9
        uint8_t *rec = fontRec(self);                            // 0x005002f4 MOV ECX,[EBX+8]
        int32_t firstChar = (int32_t)rec[0x21a];                 // 0x005002fc
        if (c >= firstChar
            && c < (int32_t)*(int16_t *)(rec + 0x18) + firstChar) { // 0x00500302-0x0050030e
            int32_t i = c - firstChar;
            total -= (int16_t)((int16_t)(*(CGlyphMetric **)(rec + 0x04))[i].height
                    + (int8_t)rec[0x21e]);                       // 0x00500319/0x0050031c/0x00500327-0x0050032e
        }
        ++p;                                                     // 0x00500339
    }

    if (p != 0) {                                                // 0x0050033e TEST EDI,EDI
        CFontManager_DrawVerticalTextCentered(self, p, surface, centerX,
                bottomY - (int32_t)total);                       // 0x00500342-0x0050035b
    }
}
RE_REPLACE_SIG(0x00500240, CFontManager_DrawVerticalTextBottomAligned, "font", "83ec705355");

// ===========================================================================
// 0x00500370  CFontManager_DrawWrappedTextBox
// __thiscall ECX = self; F = ESP after SUB ESP,0x1c and PUSH EBX (0x00500370-
// 0x00500377), seven stack arguments [F+0x28] string, [F+0x2c] destination
// surface, [F+0x30] left, [F+0x34] top, [F+0x38] right, [F+0x3c] bottom,
// [F+0x40] flags BYTE-as-DWORD; RET 0x1c.  Call sites push a RECT by value
// (dialogs.cpp:201/0x004fcc9b, screens.cpp:2770/0x004faae8), which is exactly
// those four DWORDs.  EBX = the line array, [F+0x00]..[F+0x10] the locals (line
// count, width, current line, line pointer, cursor, per-line max, flags&8); the
// top-argument slot is reused as the running y cursor and the bottom-argument
// slot keeps the rect bottom.
// The wrap gets width = right - left and height = bottom - top (0x005003a0/
// 0x005003ac); NULL lines returns (0x005003b5).  total = (int8)rec+0x21d *
// lineCount; flags 0x20 puts the first line at bottom - total, else flags 0x02
// puts it at top + ((height - total) >> 1) (signed SAR, 0x005003fb).
// Per line: flags 8 -> x = left + width - GetStringWidth(line), else flags 1 ->
// x = left + ((width - GetStringWidth(line)) >> 1) (0x0050041a-0x0050044d); the
// original inlines here the same "max over the string of height + offsetY,
// starting at 0, out-of-range characters contribute nothing" that
// GetStringMaxHeight (0x005005d0) computes (0x00500460-0x005004c1), and the
// rebuild calls that function instead (same value, RE_NOTES "I28 d2").
// The line is NOT drawn when bottom < maxY + y: the loop breaks (0x005004c9),
// but the free-up below still runs for every line, however many were drawn, and
// y then advances by (int8)rec+0x21d.  DrawTextLine gets flags 0 and maxWidth 0
// (0x005004e0-0x005004f2).  All line buffers and the array are freed with
// Mem_Free, each pointer zeroed as it goes (0x00500500-0x00500540).
// ===========================================================================
void __attribute__((thiscall)) CFontManager_DrawWrappedTextBox(
        void *self, const char *str, void *surface,
        int32_t left, int32_t top, int32_t right, int32_t bottom, uint32_t flags) {
    int32_t width = right - left;                                // 0x005003a0
    int32_t lineCount = 0;
    char **lines = CFontManager_WrapStringIntoLines(self, str, width,
            bottom - top, &lineCount);                           // 0x005003b0
    if (lines == 0) return;                                      // 0x005003b5

    int32_t lineHeight = (int32_t)(int8_t)fontRec(self)[0x21d];
    int32_t total = lineHeight * lineCount;
    int32_t y = top;
    if (flags & 0x20) {                                          // 0x005003d5
        y = bottom - total;
    } else if (flags & 0x02) {                                   // 0x005003e5
        y = top + (((bottom - top) - total) >> 1);
    }

    for (int32_t i = 0; i < lineCount; ++i) {                    // 0x00500411-0x005004f9
        char *line = lines[i];
        int32_t x = left;
        if (flags & 0x08) {
            x = (left + width) - CFontManager_GetStringWidth(self, line);
        } else if (flags & 0x01) {
            x = left + ((width - CFontManager_GetStringWidth(self, line)) >> 1);
        }
        int32_t maxY = CFontManager_GetStringMaxHeight(self, line);
        if (bottom < maxY + y) break;                            // 0x005004c9
        CFontManager_DrawTextLine(self, line, surface, x, y, 0, 0); // 0x005004e0-0x005004f2
        y += lineHeight;                                         // 0x005004f7
    }

    for (int32_t i = 0; i < lineCount; ++i) {                    // 0x00500500-0x00500536
        if (lines[i]) { Mem_Free(lines[i]); lines[i] = 0; }
    }
    Mem_Free(lines);                                           // 0x0050053d-0x00500540
}
RE_REPLACE_SIG(0x00500370, CFontManager_DrawWrappedTextBox, "font", "83ec1c8b44");

// ===========================================================================
// 0x00500730  CFontManager_WrapStringIntoLines
// __thiscall ECX = self (saved at [F+0x1c], reloaded for the GetStringWidth call
// at 0x005007f1); F = ESP after SUB ESP,0x10 and PUSH EDI,ESI,EBP,EBX
// (0x00500730-0x0050075f): [F+0x24] string (the argument slot doubles as the
// walking cursor: 0x00500878), [F+0x28] wrap width, [F+0x2c] height - DESTROYED
// and reused as the current-line counter (0x005007c1), [F+0x30] out line-count
// pointer; RET 0x10 (0x005008d6).  NULL string returns NULL (0x0050073b-
// 0x00500744).  Locals: [F+0x10] the line index written so far, [F+0x14] the
// line array, [F+0x18] maxLines.
// maxLines = height / (int8)rec+0x21d by IDIV (0x00500750-0x0050075d) - there is
// NO lineHeight<=0 or maxLines<=0 guard anywhere in this function, and a zero
// line height faults in the original too (the reply's two early returns are
// wrong; RE_NOTES "I28 d3").  bufSize = width >> 1, SIGNED SAR (0x00500760).
// The array is Mem_Alloc(maxLines*4) with no NULL check (0x00500768-0x00500778)
// and every line is Mem_Alloc(bufSize) + zeroed by STOSD/STOSB (0x00500782-
// 0x005007a5); with maxLines <= 0 the alloc loop simply does not run, and the
// terminator write at the end then dereferences uninitialised heap - original
// behaviour, not papered over.
// Per source character (EBP = the current line's SLOT pointer, ESI a cached copy
// of it across calls, EDI = position, EBX = break position): the character is
// stored unconditionally, with no bound against bufSize (0x005007cb-0x005007d1).
// For ' ' or '\t' the break position becomes the position just written and
// nothing else happens (0x005007d6-0x005007e0 -> 0x00500871); otherwise, when
// the byte at the break position is <= ' ' SIGNED (0x005007e9 CMP byte,0x20/JG),
// the break position is re-based to the current position, and then
// GetStringWidth of the whole current line is compared against the wrap width
// (signed, 0x005007f8-0x00500801).  On overflow, if current-line == maxLines the
// loop stops (0x00500803-0x0050080d); otherwise the current line gets a NUL at
// position+1 (0x00500815), everything from the break position - that NUL
// included, SCASB + MOVSD/MOVSB at 0x0050081a-0x00500841 - is copied to the
// START of the next line, the position becomes strlen(line + break) - 1 of the
// still-unterminated break (0x00500843-0x0050085a: the second SCASB runs BEFORE
// the break byte is cleared at 0x00500861, which is what makes it the length of
// the moved tail rather than 0), the line index and the line counter advance,
// line[break] = 0 and the break position resets to 0 (0x0050085c-0x0050086d).
// At the end lines[index][position] = 0, the returned count is index+1, and the
// unused tail of the array is freed and zeroed (0x00500887-0x005008cf).
// ===========================================================================
char **__attribute__((thiscall)) CFontManager_WrapStringIntoLines(
        void *self, const char *str, int32_t width, int32_t height,
        int32_t *outLineCount) {
    if (str == 0) return 0;                                      // 0x0050073b-0x00500744

    int32_t maxLines = height / (int32_t)(int8_t)fontRec(self)[0x21d]; // 0x00500750-0x0050075d
    uint32_t bufSize = (uint32_t)(width >> 1);                   // 0x00500760 SAR
    char **lines = (char **)Mem_Alloc((size_t)(maxLines * 4)); // 0x00500768-0x00500770
    int32_t w = 0;
    for (int32_t n = maxLines; n > 0; --n) {                     // 0x0050077c-0x005007a5
        char *buf = (char *)Mem_Alloc(bufSize);                 // 0x00500783
        memset(buf, 0, bufSize);                                  // 0x00500788-0x005007a3
        lines[w] = buf;
        ++w;
    }

    int32_t index = 0;                                           // [F+0x10]
    int32_t pos = 0;                                             // EDI
    int32_t brk = 0;                                             // EBX
    int32_t curLine = 1;                                         // [F+0x2c] (was height)
    const char *cursor = str;                                    // [F+0x24]
    char **slot = lines;                                         // EBP/ESI

    if (cursor[0] != '\0') {                                     // 0x005007b3-0x005007b7
        for (;;) {
            char c = cursor[0];
            slot[0][pos] = c;                                    // 0x005007cb-0x005007d1
            if (c != ' ' && c != '\t') {                         // 0x005007d6-0x005007e0
                if ((int8_t)slot[0][brk] <= 0x20) brk = pos;     // 0x005007e6-0x005007ef
                if (CFontManager_GetStringWidth(self, slot[0]) > width) { // 0x005007f1-0x00500801
                    if (curLine == maxLines) break;              // 0x00500803-0x0050080d
                    ++slot;                                      // 0x0050080f-0x00500812
                    slot[-1][pos + 1] = '\0';                    // 0x00500815
                    memcpy(slot[0], slot[-1] + brk,
                           strlen(slot[-1] + brk) + 1);          // 0x0050081a-0x00500841
                    pos = (int32_t)strlen(slot[-1] + brk) - 1;   // 0x00500843-0x0050085a
                    ++index;                                     // 0x00500859/0x00500865
                    ++curLine;                                   // 0x0050085c-0x00500869
                    slot[-1][brk] = '\0';                        // 0x00500861
                    brk = 0;                                     // 0x0050086d
                }
            } else {
                brk = pos;                                       // 0x00500871
            }
            ++pos;                                               // 0x00500877
            ++cursor;                                            // 0x00500878
            if (cursor[0] == '\0') break;                        // 0x0050087d-0x00500881
        }
    }

    lines[index][pos] = '\0';                                    // 0x00500887-0x00500892
    index += 1;                                                  // 0x00500896
    if (index < maxLines) {                                      // 0x00500899-0x0050089f
        for (char **q = lines + index; q < lines + maxLines; ++q) { // 0x005008a8-0x005008c1
            if (*q) { Mem_Free(*q); *q = 0; }
        }
    }
    *outLineCount = index;                                       // 0x005008c7-0x005008cf
    return lines;
}
RE_REPLACE_SIG(0x00500730, CFontManager_WrapStringIntoLines, "font", "83ec108b44");

// ===========================================================================
// 0x005008e0  CFontManager_GetWrappedTextHeight
// __thiscall ECX = self (EBP, saved at 0x005008e6); no frame of its own - after
// PUSH EBX,EBP the two arguments sit at [ESP+0x8] (width, EDX) and [ESP+0xc]
// (string); the wrap's line-count out-pointer is the LEA of the CALLER's own
// arg-2 slot (0x005008ef LEA EAX,[ESP+0x10]) and the same slot is read back for
// the free loop bound (0x0050090d) and the multiply (0x00500950); RET 0x8
// (0x0050090a, 0x00500958).  The wrap height is the screen-height WORD
// 0x005b7834 read with MOVSX (0x005008e8) - the text is wrapped into the whole
// screen, not into any caller-supplied box.  NULL line array returns 0
// (0x00500904); otherwise every line buffer is freed and zeroed and the array
// itself is freed (0x0050091b-0x00500943), and the answer is
// (int8)rec+0x21d * lineCount (0x00500949-0x00500950) - computed from the count
// even when the count is zero or negative.
// ===========================================================================
int32_t __attribute__((thiscall)) CFontManager_GetWrappedTextHeight(
        void *self, const char *str, int32_t width) {
    // M144-3 (uninit-slot claim): the 1998 passes the CALLER's arg-2 slot as the
    // wrap's out-pointer uninitialised, but that is unobservable: callee 0x00500730
    // writes *arg4 at 0x005008cf on its ONLY non-NULL return (0x005008d6) before
    // 0x005008e0 reads the slot (0x0050090d/0x00500930/0x00500950), and its NULL
    // return (0x0050073f-0x00500744) is answered by the caller at 0x00500904 with
    // `return 0` - no read. The 0 init is the project-rule fixed value (never
    // mimic an uninit local).
    int32_t lineCount = 0;
    char **lines = CFontManager_WrapStringIntoLines(self, str, width,
            (int32_t)g_nScreenHeight_5b7834, &lineCount);        // 0x005008e8-0x005008fd
    if (lines == 0) return 0;                                    // 0x00500904-0x0050090a
    for (int32_t i = 0; i < lineCount; ++i) {                    // 0x00500914-0x0050093a
        if (lines[i]) { Mem_Free(lines[i]); lines[i] = 0; }
    }
    Mem_Free(lines);                                           // 0x0050093d-0x00500943
    return (int32_t)(int8_t)fontRec(self)[0x21d] * lineCount;    // 0x00500949-0x00500950
}
RE_REPLACE_SIG(0x005008e0, CFontManager_GetWrappedTextHeight, "font", "8b54240853");

// The wrapper vtable slot +0x80 (Unlock), the last one these functions use:
// object PUSHed + one PUSH, RET 8 (0x004ff90c-0x004ff913, 0x004ffa6d-0x004ffa72).
typedef int32_t (__stdcall *SfcUnlockFn)(void *self, void *reserved);           // RET 8

// Globals read by the low-resolution remap gate and the 16bpp branch (addresses
// from the asm of 0x004ff140 read this session).
// g_GameMode_5ba2dc, g_ViewportWidth_5749a8, g_unk_5fe354, g_wPixelBpp_5bb3fc and
// the three g_fmtSel_* bit-count bytes are in src/data/globals.h (D8 task).

// Siblings of ConvertSurface1555To565_R6 (chunk 1c) with the identical calling
// shape (ECX = pixel buffer, EDX = columns, [ESP+4] = rows, RET 4 - both
// disassembled this session).  0x00500d10 keeps the low 5 bits and shifts the
// upper 11 up one: (v & 0x1f) | ((v & 0xffe0) << 1), 16-bit truncated
// (0x00500d23-0x00500d39); 0x00500d50 shifts every WORD up one (SHL word
// ptr [ECX],0x1 at 0x00500d61); both test rows once (JLE, 0x00500d16/0x00500d56)
// and re-test columns per row (0x00500d1d/0x00500d5b) like 0x00500cd0.
#ifndef ConvertSurfaceKeepLow5_00500d10
#define ConvertSurfaceKeepLow5_00500d10 \
    RE_FUNC(void (__attribute__((fastcall)) *)(uint16_t *, int32_t, int32_t), 0x00500d10)
#endif
#ifndef ConvertSurfaceShiftAll_00500d50
#define ConvertSurfaceShiftAll_00500d50 \
    RE_FUNC(void (__attribute__((fastcall)) *)(uint16_t *, int32_t, int32_t), 0x00500d50)
#endif
// 0x00500de0: ECX = 8bpp atlas index bytes, EDX = RGB24 palette, stack args
// (columns, rows, destination) with RET 0xc - callee cleans (0x004ff79b-
// 0x004ff7a6).  Completely linear, no row stride: for each of columns*rows
// pixels, dst = ((pal[3*idx] & 0xf8) << 5 | (pal[3*idx+1] & 0xf8)) << 2
// | (pal[3*idx+2] >> 3), the row/column loop counters truncated to 16 bits
// (decompile read this session).
#ifndef Atlas8To16bpp_00500de0
#define Atlas8To16bpp_00500de0 \
    RE_FUNC(void (__attribute__((fastcall)) *)(const uint8_t *, const uint8_t *, \
            int32_t, int32_t, uint16_t *), 0x00500de0)
#endif

// sprite_restore.cpp keeps a pixel snapshot of every static 2D surface the
// game creates, so it can refill them after a display loss.  The RE_WRAP of
// 0x004ff140 (Hook_Font) is removed because the rebuilt function below owns
// that address now and calls the tracker directly.  The old wrap read the
// surface at fontRec(self)+0x14 = B+0x20, which is NOT a surface pointer
// (B+0x20 is the WORD copied from archive+0xd4), so it never tracked a font
// surface; the QueryInterface ppv out-parameter is B+0x14 = fontRec(self)+0x08
// (0x004ff856 LEA ECX,[ESI+0x14]), which is what this call feeds (RE_NOTES
// "I28 d5").
void Sprites_TrackFontSurface(void *surface);

// The low-resolution font remap jump table 0x004ffb54 (write-back cases at
// 0x004ff195-0x004ff1e4; identity entries and ids > 0x16 jump to 0x004ff1ec
// without writing).  Every value re-verified against its case body this
// session; ids 0x09, 0x10..0x15 map to themselves.
static const uint8_t kLowResFontRemap[0x17] = {
    0x05, 0x06, 0x05, 0x05, 0x16, 0x0a, 0x0b, 0x0a, 0x0b, 0x09, 0x0d, 0x0e,
    0x0d, 0x10, 0x11, 0x10, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x0a,
};

// What the id switch at 0x004ffbb0 sets up (case bodies 0x004ff252-0x004ff616,
// all read this session): which .data CDaveArchive the font comes from, the
// chunk index passed in EDX, and the three flag bytes left in [F+0x11..0x13]
// (per-glyph x advance, space x advance, y-advance base - rec+0x21b/0x21c/
// 0x21d/0x21e per the layout comment above; ids 0x10-0x12 take the y-advance
// base 5 from BL, set unconditionally at 0x004ff14c and preserved through the
// calls).  archive == 0 marks the undefined ids 0x02, 0x03 and 0x09.  The two
// archive values are the CDaveArchive OBJECT addresses themselves (stored into
// self+4 and pushed as a pointer; they are .data objects, not pointer slots).
struct FontSlotSource {
    CDaveArchive *archive;
    int16_t chunkIdx;
    uint8_t xAdvance, spaceX, yBase;      // [F+0x12], [F+0x13], [F+0x11]
};
static const FontSlotSource kFontSources[0x18] = {
    { g_daveArchive_5b9b80, 0x05f, 0, 0x0c, 1 },  // 0x00
    { g_daveArchive_5b9b80, 0x0bf, 0, 0x0c, 1 },  // 0x01
    { 0, 0, 0, 0, 0 },                                             // 0x02 undefined
    { 0, 0, 0, 0, 0 },                                             // 0x03 undefined
    { g_daveArchive_5b9b80, 0x11f, 0, 0x0c, 1 },  // 0x04
    { g_daveArchive_5b9b80, 0x17f, 0, 0x08, 1 },  // 0x05
    { g_daveArchive_5b9b80, 0x1df, 0, 0x08, 1 },  // 0x06
    { g_daveArchive_5b9b80, 0x23f, 0, 0x06, 1 },  // 0x07
    { g_daveArchive_5b9a40, 0x25f, 0, 0x06, 1 },  // 0x08
    { 0, 0, 0, 0, 0 },                                             // 0x09 undefined
    { g_daveArchive_5b9b80, 0x3c7, 1, 0x07, 2 },  // 0x0a
    { g_daveArchive_5b9b80, 0x429, 1, 0x07, 2 },  // 0x0b
    { g_daveArchive_5b9b80, 0x48b, 1, 0x07, 2 },  // 0x0c
    { g_daveArchive_5b9b80, 0x2a1, 1, 0x06, 2 },  // 0x0d
    { g_daveArchive_5b9b80, 0x303, 1, 0x06, 2 },  // 0x0e
    { g_daveArchive_5b9b80, 0x365, 1, 0x06, 2 },  // 0x0f
    { g_daveArchive_5b9a40, 0x061, 1, 0x05, 1 },  // 0x10 (yBase = BL = 5)
    { g_daveArchive_5b9a40, 0x0c3, 1, 0x05, 1 },  // 0x11
    { g_daveArchive_5b9a40, 0x125, 1, 0x05, 1 },  // 0x12
    { g_daveArchive_5b9a40, 0x13d, 1, 0x06, 1 },  // 0x13
    { g_daveArchive_5b9a40, 0x19f, 0, 0x0a, 0 },  // 0x14
    { g_daveArchive_5b9a40, 0x1ff, 0, 0x06, 1 },  // 0x15
    { g_daveArchive_5b9a40, 0x2bf, 0, 0x08, 1 },  // 0x16
    { g_daveArchive_5b9a40, 0x31f, 0, 0x06, 1 },  // 0x17
};

// ===========================================================================
// 0x004ff140  CFontManager_SelectAndLoadFont  (the "font loader" Hook_Font used
// to wrap).  __thiscall ECX = self (EBP), ONE byte argument, RET 4 (0x004ffb22,
// 0x004ffb4e); return 0 on success, 0xff for a bad id (callers test AL==0,
// menu.cpp:3860).  Frame: MOV AL,[g_GameMode] BEFORE SUB ESP,0x2cc (0x004ff140/
// :145), PUSH EBX,EBP,ESI,EDI (:14b-:152), so F = ESP after the pushes = entry
// ESP - 0x2dc and the argument sits at [F+0x2e0].  Locals: [F+0x11..0x13] the
// per-id flag bytes, [F+0x14] id DWORD (reused as the blit source cursor from
// 0x004ff8b8), [F+0x18] the QueryInterface ppv ADDRESS, [F+0x1c] the slot base
// B = self + id*0x220, [F+0x20] the 16bpp pixel buffer (else-path: row
// counter), [F+0x24] the atlas payload pointer (16bpp-path row counter),
// [F+0x28] the CreateSurface output, [F+0x2c] the 0x300-byte RGB24 palette,
// [F+0x30] atlas height, [F+0x34] rec = B+0x0c, [F+0x38] a StratSfcDesc later
// REUSED by GetSurfaceDesc (pitch then read at [F+0x48] = desc+0x10),
// [F+0xa4] a CDaveFont (never zeroed) with its glyph charMap at [F+0xd0] =
// fontLocal+0x2c, its palette gate WORD at fontLocal+0x20 and the archive
// argument at [F+0x2d6] = fontLocal+0x232 (stored there by FindFontEntry).
// Low-res remap gate (0x004ff140-0x004ff1e4): skipped entirely when the game
// mode byte is 5; when 0x005fe364 is 0 the trigger is 0x005749a8 < 0x280, else
// 0x005fe354 < 0x280 (the second TEST EAX,EAX at 0x004ff171 is always true,
// so the non-< branch there is dead); ids > 0x16 are left alone; otherwise the
// table above is written back into the CALLER'S argument slot
// (MOV byte [ESP+0x2e0],… at 0x004ff195-0x004ff1e4) and re-read at 0x004ff17d
// and 0x004ffb06.  The rebuild keeps the remapped id in a local: the argument
// dies in RET 4 and every read of the slot is inside this function, so nothing
// observable changes (RE_NOTES "I28 d4").  Guard (0x004ff1ec): id >= 0x18 ->
// NullSub_00403f60("Requested FontId #%d exceeds MAX…") and return 0xff.
// If rec[0] != 0 the slot is already loaded: jump straight to activate
// (0x004ff23c JNZ 0x004ffb06).  Otherwise the per-id switch stores
// self+4 = archive and calls CDaveFont_FindFontEntryByNameOrIndex("" at
// 0x00574bf8, EDX = chunk index, &fontLocal, archive) ignoring the result
// (0x004ff252-0x004ff616), then LoadFontDescriptorChunk (0x004ff616 CALL
// 0x004fdf30) returns the atlas payload.  ids 0x02/0x03/0x09 have no case:
// 0x004ffb25 sprintf("Undefined font id %d", id) into g_SoundErrBuf,
// NullSub_00403f60, return 0xff.  The charMap scan (0x004ff626-0x004ff654)
// counts non-(-1) entries into the WORD B+0x24 and stores the FIRST such
// index at B+0x226.  B+0x10 = CRT_malloc((int16)count * 0x1c) CGlyphMetric
// array with no NULL check (0x004ff656-0x004ff66d); the fill loop
// (0x004ff686-0x004ff709) copies the charMap WORD into the slot's own
// B+0x26 WORD array BEFORE testing -1, and for non-(-1) entries calls
// GetOrLoadChunkData (result ignored; the loader refreshes
// archive->subChunkHeader) and writes one metrics record: slotIndex gets
// only its LOW byte i (MOV byte [ESI],BL at 0x004ff6a1 - the upper 3 bytes
// stay malloc garbage, kept as a byte store), then srcX/srcY/width/height/
// offsetX/offsetY = MOVSX WORDs of archive+0x13a/0x13c/0x10e/0x110/0x112/
// 0x114 (= subChunkHeader+0x52/0x54/0x26/0x28/0x2a/0x2c).  The metrics array
// is PACKED: -1 holes consume no record (ADD ESI,0x1c is inside the branch),
// and each record stores the character index it belongs to.  Atlas size =
// MOVSX of archive+0xb0/0xb2 (= chunkHeader+0x26/0x28).  If the pixel
// format WORD 0x005bb3fc is 0x10 (0x004ff712/0x004ff72c): pixels =
// CRT_malloc(h*w*2) (32-bit MUL/SHL, no check) and a 0x300 palette; if
// fontLocal+0x20 == -1 the original prints "Font #%d does not have an
// attached palette chunk…" with TWO pushes only - the %d argument is missing
// in the 1998 code (0x004ff764-0x004ff773); kept as-is, no argument added.
// Then LoadPaletteChunk(palette, subChunkHeader.paletteChunkIdx,
// fontLocal.archive) (0x004ff780-0x004ff796), Atlas8To16bpp_00500de0
// (0x004ff7a6), and one of three format fixups chosen by the first byte
// equal to 6 among 0x005b78c4 / 0x005b9a28 / 0x005ba2e0:
// ConvertSurface1555To565_R6 / ConvertSurfaceKeepLow5_00500d10 /
// ConvertSurfaceShiftAll_00500d50 (0x004ff7ab-0x004ff7e3).  The surface
// block is then IDENTICAL in both paths (the original duplicates it:
// 0x004ff7e8-0x004ff929 for 16bpp, 0x004ff957-0x004ffa84 for the other,
// instruction for instruction the same except which buffer feeds the copy
// and which slot counts rows): CreateSurface on [0x005fe224] slot +0x18 with
// a desc whose only initialised fields are +0x00=0x6c, +0x04=7, +0x68=0x840,
// +0x0c=w, +0x08=h; on failure sprintf("Can't create a Font Surface for
// FONT #%d", id) and Strat_FatalError - note these error paths have NO
// NullSub_00403f60, unlike QuickSurfaceCreate.  QueryInterface(&g_iid_53b7f0,
// &B[0x14]) at slot +0x00 RET 0xc writes the final surface DIRECTLY into the
// slot field; the temporary is Released at slot +0x08 and the QI HRESULT is
// re-read from 0x005b3a50 AFTER the Release (0x004ff875).  GetSurfaceDesc
// (slot +0x58, RET 8) reuses the same desc buffer, so the pitch is at
// desc+0x10; LockSurfaceAndGetBits (0x00500b40, which never returns early on
// its own errors) gives the destination.  The copy runs while h > 0
// (TEST/JLE 0x004ff8c3): per row a dword pass of rowBytes>>2 (SHR) plus a
// byte pass of rowBytes&3 (REP MOVSD/MOVSB - the rebuild uses memcpy, same
// bytes), source advanced by rowBytes, destination by the pitch re-read per
// row.  rowBytes = w+w in the 16bpp path (LEA ECX,[EBX+EBX*1] 0x004ff8c5)
// and w in the other; source = pixels vs payload.  Then Unlock slot +0x80
// (surf,0) RET 8, SetColorKey slot +0x74 (surf,8,&g_colorKey_5b7a88)
// RET 0xc, ReleaseFontChunks(&fontLocal); the 16bpp path additionally frees
// palette then pixels with Mem_Free (0x00523220 - the pixels/palette were
// allocated with CRT_malloc 0x005230f0: matching the original's mixed
// allocator, and the same pairing Destruct uses for the metrics array).  The
// tail (0x004ffa97-0x004ffb05, ESI = B) writes B+0x18 = (WORD)w, B+0x1a =
// (WORD)h, B+0x1c..0x22 = WORD copies of archive+0xd0/0xd2/0xd4/0xd6
// (= chunkHeader+0x46/0x48/0x4a/0x4c), B+0x227 = xAdvance, B+0x228 = spaceX,
// B+0x229 = (uint8)(yBase + (uint8)B+0x1e) (8-bit ADD 0x004ffaf2-0x004ffaf6),
// B+0x22a = yBase.  Activate (0x004ffb06): rec[0] = 1, self+0 = id,
// self+8 = rec, return 0.
// ===========================================================================
uint8_t __attribute__((thiscall)) CFontManager_SelectAndLoadFont(void *self, uint8_t argId) {
    uint8_t id = argId;                                       // [F+0x2e0] AND 0xff
    if (g_GameMode_5ba2dc != 5) {                             // 0x004ff150-0x004ff155
        bool remap = (g_unk_5fe364 == 0)                      // 0x004ff15b-0x004ff17b
                ? (g_ViewportWidth_5749a8 < 0x280)
                : (*(int32_t *)&g_CurrentMode_5fe354 < 0x280);
        if (remap && id <= 0x16) id = kLowResFontRemap[id];   // 0x004ff17d-0x004ff1e4
    }
    if (id >= 0x18) {                                         // 0x004ff1ec-0x004ff1f4
        NullSub_00403f60(kStrFontIdExceeds_56e334);           // "Requested FontId #%d exceeds MAX…"
        return 0xff;                                          // 0x004ff200 OR AL,0xff
    }
    uint8_t *B = (uint8_t *)self + (uint32_t)id * 0x220;      // 0x004ff221-0x004ff22c
    uint8_t *rec = B + 0x0c;                                  // [F+0x34]
    if (rec[0] == 0) {                                        // 0x004ff230-0x004ff23c
        const FontSlotSource &fs = kFontSources[id];
        if (fs.archive == 0) {                                // ids 0x02, 0x03, 0x09
            CRT_sprintf(g_SoundErrBuf, kStrUndefinedFontId_56e2c4, (int32_t)id);
            NullSub_00403f60(g_SoundErrBuf);                  // 0x004ffb3d
            return 0xff;                                      // 0x004ffb45 OR AL,0xff
        }
        *(CDaveArchive **)((uint8_t *)self + 4) = fs.archive; // MOV [EBP+4],0x5b9b80/40
        CDaveFont fontLocal;                                  // [F+0xa4], never zeroed
        CDaveFont_FindFontEntryByNameOrIndex(
                (char *)ADDR_EmptyStr, fs.chunkIdx, &fontLocal, fs.archive);
                                                              // 0x004ff252-0x004ff616
        uint8_t *payload =                                    // [F+0x24]
            (uint8_t *)CDaveFont_LoadFontDescriptorChunk(&fontLocal);  // 0x004ff61d

        // charMap scan 0x004ff626-0x004ff654
        const int16_t *charMap = (const int16_t *)fontLocal.descriptor;  // [F+0xd0]
        uint16_t count = 0;                                   // WORD [B+0x24]
        uint8_t firstSet = 0;
        for (uint32_t i = 0; i < 0x100; ++i) {
            if (charMap[i] != -1) {
                ++count;
                if (firstSet == 0) { B[0x226] = (uint8_t)i; firstSet = 1; }
            }
        }
        *(uint16_t *)(B + 0x24) = count;

        CGlyphMetric *metrics = (CGlyphMetric *)CRT_malloc(   // 0x004ff656-0x004ff66d
                (size_t)((int32_t)(int16_t)count * 0x1c));    // no NULL check (original)
        *(CGlyphMetric **)(B + 0x10) = metrics;
        CDaveArchive *arch = fs.archive;                      // read as [EBP+4] in the loop
        CGlyphMetric *m = metrics;
        uint16_t *slotMap = (uint16_t *)(B + 0x26);           // [F+0x18] cursor = B+0x26
        for (uint32_t i = 0; i < 0x100; ++i) {                // 0x004ff686-0x004ff709
            int16_t e = charMap[i];
            slotMap[i] = e;                                   // stored BEFORE the -1 test
            if (e == -1) continue;                            // the array stays PACKED
            CDaveArchive_GetOrLoadChunkData(e, arch);         // 0x004ff69c, result ignored
            *(uint8_t *)m = (uint8_t)i;                       // 0x004ff6a1 byte-only store
            m->srcX = arch->subChunkHeader.unk_52;            // 0x004ff6a9 (archive+0x13a)
            m->srcY = arch->subChunkHeader.unk_54;            // 0x004ff6b6 (+0x13c)
            m->width = arch->subChunkHeader.width;            // 0x004ff6c3 (+0x10e)
            m->height = arch->subChunkHeader.height;          // 0x004ff6d0 (+0x110)
            m->offsetX = arch->subChunkHeader.offsetX;        // 0x004ff6dd (+0x112)
            m->offsetY = arch->subChunkHeader.offsetY;        // 0x004ff6ea (+0x114)
            ++m;                                              // ADD ESI,0x1c at 0x004ff6a6
        }
        int32_t h = arch->chunkHeader.height;                 // archive+0xb2, MOVSX (:71a)
        int32_t w = arch->chunkHeader.width;                  // archive+0xb0, MOVSX (:721)
        bool is16bpp = ((int16_t)g_wPixelBpp_5bb3fc == 0x10); // 0x004ff712/0x004ff72c
        uint8_t *pixels = 0;                                  // [F+0x20]
        uint8_t *palette = 0;                                 // [F+0x2c]
        if (is16bpp) {
            pixels = (uint8_t *)CRT_malloc((size_t)(h * w * 2));  // 0x004ff732-0x004ff744
            palette = (uint8_t *)CRT_malloc(0x300);               // 0x004ff748-0x004ff75e
            if (*(const int16_t *)((char *)&fontLocal + 0x20) == -1) {  // 0x004ff755
                CRT_sprintf(g_SoundErrBuf, kStrNoAttachedPalette_56e308);   // 0x004ff764:
                // the format contains a %d but the original pushes only
                // buf+fmt - the id argument is missing in the shipped code;
                // kept exactly (a literal cast suppresses the compiler check).
                NullSub_00403f60(g_SoundErrBuf);                    // 0x004ff776-0x004ff77b
            }
            CDaveArchive_LoadPaletteChunk(palette,                  // 0x004ff780-0x004ff796
                    arch->subChunkHeader.paletteChunkIdx, fontLocal.archive);
                    // stack arg = [F+0x2d6] = fontLocal.archive (stored there by
                    // FindFontEntry at 0x004fe3c9), ECX = palette, EDX = sub+0x40
            Atlas8To16bpp_00500de0(payload, palette, w, h, (uint16_t *)pixels);
                                                                    // 0x004ff79b-0x004ff7a6
            if (g_fmtSel_5b78c4 == 6) {
                ConvertSurface1555To565_R6((uint16_t *)pixels, w, h);       // 0x004ff7b9
            } else if (g_fmtSel_5b9a28 == 6) {
                ConvertSurfaceKeepLow5_00500d10((uint16_t *)pixels, w, h);  // 0x004ff7ce
            } else if (g_fmtSel_5ba2e0 == 6) {
                ConvertSurfaceShiftAll_00500d50((uint16_t *)pixels, w, h);  // 0x004ff7e3
            }
        }
        // --- surface create / QI / GetSurfaceDesc / Lock / copy / Unlock /
        // SetColorKey, shared by both bpp paths (see the header comment) ---
        void *factory = g_pSfcFactory_5fe224;                 // 0x004ff7e8/0x004ff957
        StratSfcDesc desc;                                    // [F+0x38], never zeroed
        void *temp = 0;                                       // [F+0x28]
        void **ppv = (void **)(B + 0x14);                     // 0x004ff856/0x004ff9c5
        desc.size00 = 0x6c;                                   // 0x004ff7f8/0x004ff967
        desc.flags04 = 7;                                     // 0x004ff800/0x004ff96f
        desc.caps68 = 0x840;                                  // 0x004ff808/0x004ff977
        desc.width = (uint32_t)w;                             // +0x0c, 0x004ff813/0x004ff982
        desc.height = (uint32_t)h;                            // +0x08, 0x004ff817/0x004ff986
        int32_t hr = ((SfcCreateSurfaceFn)((*(void ***)factory)[0x18 / 4]))(
                factory, &desc, &temp, 0);                    // 0x004ff81f, RET 0x10
        g_lastBlitResult_5b3a50 = hr;                         // 0x004ff824/0x004ff993
        if (hr != 0) {                                        // 0x004ff822/0x004ff829
            CRT_sprintf(g_SoundErrBuf, kStrNoFontSurface_56e2dc, (int32_t)id);
            Explore_FatalErrorExit(g_SoundErrBuf);                  // 0x004ff847 (no NullSub here)
        }
        hr = ((SfcQueryInterfaceFn)((*(void ***)temp)[0]))(temp, g_iid_53b7f0, ppv);
                                                              // 0x004ff864, RET 0xc
        g_lastBlitResult_5b3a50 = hr;                         // 0x004ff866/0x004ff9d5
        ((SfcReleaseFn)((*(void ***)temp)[0x8 / 4]))(temp);   // 0x004ff872, RET 4
        if (g_lastBlitResult_5b3a50 != 0) {                   // 0x004ff875-0x004ff87c:
            // the QI HRESULT is re-read AFTER the Release (same as chunk 1c's
            // QuickSurfaceCreate at 0x00500c53)
            CRT_sprintf(g_SoundErrBuf, kStrNoFontSurface_56e2dc, (int32_t)id);
            Explore_FatalErrorExit(g_SoundErrBuf);                  // 0x004ff89a
        }
        Sprites_TrackFontSurface(*ppv);                       // replaces the old Hook_Font
        void *surf = *ppv;                                    // 0x004ff8a8 / 0x004ffa0e
        ((SfcGetDescFn)((*(void ***)surf)[0x58 / 4]))(surf, &desc);
                                                              // 0x004ff8ad; desc+0x10 = pitch
        uint8_t *dst = (uint8_t *)LockSurfaceAndGetBits(surf);// 0x004ff8be / 0x004ffa25
        const uint8_t *cpSrc = is16bpp ? pixels : payload;    // cursor init 0x004ff8b8/:a21
        uint32_t rowBytes = is16bpp ? (uint32_t)(w + w) : (uint32_t)w;
                                                              // :8c5 LEA / :a36 MOV ECX,EBX
        if (h > 0) {                                          // 0x004ff8c3 / 0x004ffa2a
            for (int32_t row = h; row != 0; --row) {          // DEC/JNZ [F+0x24] / [F+0x20]
                memcpy(dst, cpSrc, rowBytes);                 // REP MOVSD + MOVSB tail
                dst += desc.size10;                           // +0x10: pitch from GetSurfaceDesc
                cpSrc += rowBytes;
            }
        }
        ((SfcUnlockFn)((*(void ***)surf)[0x80 / 4]))(surf, 0);// 0x004ff913 / 0x004ffa72, RET 8
        ((SfcSetColorKeyFn)((*(void ***)surf)[0x74 / 4]))(
                surf, 8, g_colorKey_5b7a88);                  // 0x004ff929 / 0x004ffa84
        CDaveFont_ReleaseFontChunks(&fontLocal);              // 0x004ff933 / 0x004ffa8e
        if (is16bpp) {                                        // 0x004ff938-0x004ff94f
            Mem_Free(palette);                              // (CRT_malloc'd blocks, like
            Mem_Free(pixels);                               //  the original's mixed pair)
        }
        // tail 0x004ffa97-0x004ffb05
        *(uint16_t *)(B + 0x18) = (uint16_t)w;                // 0x004ffa97/0x004ffa9b
        *(uint16_t *)(B + 0x1a) = (uint16_t)h;
        *(uint16_t *)(B + 0x1c) = arch->chunkHeader.unk_46;   // archive+0xd0 (:aa2)
        *(uint16_t *)(B + 0x1e) = arch->chunkHeader.unk_48;   // +0xd2 (:ab0)
        *(uint16_t *)(B + 0x20) = arch->chunkHeader.unk_4a;   // +0xd4 (:abe)
        *(uint16_t *)(B + 0x22) = arch->chunkHeader.unk_4c;   // +0xd6 (:acc)
        B[0x227] = fs.xAdvance;                               // 0x004ffadf
        B[0x228] = fs.spaceX;                                 // 0x004ffae5
        B[0x229] = (uint8_t)(fs.yBase + B[0x1e]);             // 0x004ffaf2-0x004ffaf6 (8-bit)
        B[0x22a] = fs.yBase;                                  // 0x004ffb00
    }
    // LAB_004ffb06-0x004ffb16
    rec[0] = 1;
    *(uint8_t *)self = id;                                    // 0x004ffb10 MOV DL,[F+0x2e0]
    *(uint8_t **)((uint8_t *)self + 8) = rec;                 // 0x004ffb13
    return 0;                                                 // 0x004ffb16 XOR AL,AL
}
RE_REPLACE_SIG(0x004ff140, CFontManager_SelectAndLoadFont, "font", "a0dca25b00");
