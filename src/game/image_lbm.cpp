// Rebuilt from strat.exe v1.00: LBM/ILBM/PBM image loader and saver (C:\strat\strat\image\Lbm.cpp)
//
// Functions rebuilt:
// - 0x00538340 (size 1513): LBM_Load - parser for IFF FORM / ILBM / PBM files,
//   reads BMHD (BitMapHeader), CMAP (256-color palette), and BODY (scanlines). Supports both
//   chunky PBM scanlines and Amiga planar ILBM (8 interleaved bitplanes, decoded to chunky 8-bit).
// - 0x00538930 (size 981):  LBM_Save - writer for Deluxe Paint IFF PBM files
//   (e.g., radar screenshots like radar.lbm) with ByteRun1 RLE compression.
// - 0x00538d10 (size 177):  LBM_UnpackByteRun1 - Amiga ByteRun1 RLE decompression.
// - 0x00538dd0 (size 616):  LBM_PackByteRun1 - Amiga ByteRun1 RLE compression.
// - 0x00539040 (size 271):  LBM_FindChunk - scans file from offset 0 for 4-byte IFF chunk ID.

#include "../core/re.h"
#include "../data/globals.h"
#include "strat.h"
#include <cstring>
#include <cstdint>

namespace {

// Stratosphere virtual file system functions (the singleton itself is
// g_pFileManager_5eaec0, from src/data/globals.h):
typedef void *(__thiscall *FS_OpenFileFn)(void *this_ptr, const char *path, const char *mode, const char *src_file, int line);
typedef void (__thiscall *FS_CloseFileFn)(void *this_ptr, void **pFile);

#define VFS_Open     RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was FS_OpenFile
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)

typedef void (__fastcall *FS_NotifyReadFn)(void *stream, int bytes_read);
typedef void (__fastcall *FS_NotifyWriteFn)(void *stream, int bytes_written);

#define FS_NotifyRead  RE_FUNC(FS_NotifyReadFn, 0x004de290)
#define FS_NotifyWrite RE_FUNC(FS_NotifyWriteFn, 0x004de2c0)

// CRT error stream and fprintf in strat.exe:
typedef int (__cdecl *Strat_FprintfFn)(void *stream, const char *fmt, ...);
#define Strat_Fprintf crt_fprintf  // M124i bridge (was RE_FUNC at 0x0053ab90)
// Strat_Stderr comes from src/data/globals.h: 0x0056fd80 is the CRT stderr FILE object
// itself, so the ADDRESS is the fprintf argument (PUSH 0x0056fd80 in the asm).

// Virtual file stream interface implemented by Stratosphere file objects
struct IFileStream {
    struct VTable {
        void (__thiscall *destructor)(IFileStream *this_ptr, int flags);
        void *unknown_04;
        void *unknown_08;
        void *unknown_0c;
        int (__thiscall *Seek)(IFileStream *this_ptr, int offset, int origin);
        void *unknown_14;
        void *unknown_18;
        int (__thiscall *ReadByte)(IFileStream *this_ptr);
        size_t (__thiscall *Read)(IFileStream *this_ptr, void *buffer, size_t size, size_t count);
        void *unknown_24;
        void *unknown_28;
        size_t (__thiscall *Write)(IFileStream *this_ptr, const void *buffer, size_t size, size_t count);
    };

    VTable *vtable;

    int Seek(int offset, int origin) {
        return vtable->Seek(this, offset, origin);
    }

    int ReadByte() {
        int b = vtable->ReadByte(this);
        if (b != -1) {
            FS_NotifyRead(this, 1);
        }
        return b;
    }

    size_t Read(void *buffer, size_t size, size_t count) {
        size_t ret = vtable->Read(this, buffer, size, count);
        FS_NotifyRead(this, (int)ret); // asm 0x538d3a/0x5383a3: EAX (item count) passed straight to 0x4de290
        return ret;
    }

    size_t Write(const void *buffer, size_t size, size_t count) {
        size_t ret = vtable->Write(this, buffer, size, count);
        FS_NotifyWrite(this, (int)ret); // asm 0x538fe5: EAX (item count) passed straight to 0x4de2c0
        return ret;
    }
};

#pragma pack(push, 1)
// Standard Amiga IFF BitMapHeader chunk payload (20 bytes)
struct IFF_BMHD {
    uint16_t w;                 // Width in pixels (Big Endian)
    uint16_t h;                 // Height in pixels (Big Endian)
    int16_t  x;                 // X origin (Big Endian)
    int16_t  y;                 // Y origin (Big Endian)
    uint8_t  nPlanes;           // Number of bitplanes (8 for 256 colors)
    uint8_t  masking;           // 0=none, 1=hasMask, 2=transparentColor, 3=lasso
    uint8_t  compression;       // 0=uncompressed, 1=ByteRun1
    uint8_t  pad1;              // Unused/padding
    uint16_t transparentColor;  // Transparent color register (Big Endian)
    uint8_t  xAspect;           // Pixel aspect ratio X
    uint8_t  yAspect;           // Pixel aspect ratio Y
    int16_t  pageWidth;         // Source screen width (Big Endian)
    int16_t  pageHeight;        // Source screen height (Big Endian)
};
#pragma pack(pop)
static_assert(sizeof(IFF_BMHD) == 20, "IFF_BMHD size must be 20 bytes");

static inline uint16_t swap16(uint16_t v) {
    return (uint16_t)((v >> 8) | (v << 8));
}

static inline uint32_t swap32(uint32_t v) {
    return ((v >> 24) & 0x000000ff) |
           ((v >> 8)  & 0x0000ff00) |
           ((v << 8)  & 0x00ff0000) |
           ((v << 24) & 0xff000000);
}

} // namespace

// ============================================================================
// 0x00539040 (size 271): LBM_FindChunk
// Scans the file from offset 0 until the specified 4-byte chunk ID is found,
// then reads the 4-byte big-endian chunk payload length.
// Returns:
//   0: Found, *out_size contains decoded payload length in host byte order.
//   1: EOF or read error.
//   2: Invalid chunk_name length (!= 4).
// ============================================================================
int __cdecl LBM_FindChunk(IFileStream *stream, const char *chunk_name, uint32_t *out_size)
{
    // No null guards (A915b): 0x0053904b MOV EAX,[EBP] dereferences stream and
    // 0x00539062 SCASB dereferences chunk_name before any test.
    stream->Seek(0, 0); // 0 = SEEK_SET; asm 0x539056 seeks BEFORE the strlen check
    if (strlen(chunk_name) != 4) return 2;

    int match_len = 0;
    while (true) {
        int b = stream->ReadByte();
        if (b == -1) return 1;

        // 0x0053909f MOVSX ECX,byte ptr [EBX+EAX*1] + 0x005390a3 CMP ESI,ECX: chunk_name
        // bytes are SIGN-extended; b is compared as a full int, no (uint8_t) casts (A915b).
        if (b == (int)chunk_name[match_len]) {
            match_len++;
            if (match_len == 4) {
                break;
            }
        } else {
            match_len = (b == (int)chunk_name[0]) ? 1 : 0; // 0x005390ba MOVSX
        }
    }

    // 0x005390d0-0x005390f7: memcpy(out_size, chunk_name, strlen+1) - the 4-char name AND
    // its NUL land in out_size[0]; 0x005390f9 LEA EDI,[EAX+0x4] then 0x00539102
    // CALL [EAX+0x20] reads the length straight into out_size[1], and 0x00539120-0x00539147
    // byte-swaps it in place there. No if(out_size) test (A915b).
    memcpy(out_size, chunk_name, strlen(chunk_name) + 1);
    if (stream->Read(out_size + 1, 4, 1) != 1) {
        return 1;
    }

    out_size[1] = swap32(out_size[1]);
    return 0;
}
RE_REPLACE(0x00539040, LBM_FindChunk, "image/Lbm.cpp");

// ============================================================================
// 0x00538d10 (size 177): LBM_UnpackByteRun1
// Decompresses standard Amiga/Deluxe Paint IFF ByteRun1 RLE byte stream:
// - Byte [0..127]: Literal run: copy (byte + 1) bytes verbatim.
// - Byte [-1..-127]: Replicate run: repeat next byte (-byte + 1) times.
// - Byte -128 (0x80): NOP, skipped.
// Returns total number of decompressed bytes written to dst.
// ============================================================================
int __cdecl LBM_UnpackByteRun1(IFileStream *stream, uint8_t *dst, int target_count)
{
    if (target_count <= 0) return 0; // 0x00538d17 TEST/JLE: only target_count is checked

    // M143-C2 (owner ruling 2026-11-27: exact 1998): both one-byte Reads go into ONE stack
    // slot, the dead arg-2 (dst) slot E+0x8 (0x00538d2e LEA ECX,[ESP+0x1c] / 0x00538d5d LEA
    // EAX,[ESP+0x1c]). A Read that returns 0 bytes (EOF) leaves the slot as it was: the low
    // byte of dst on the first header, later the previous header or ~hdr. Not uninitialised:
    // the slot holds the dst argument, so start from its low byte.
    uint8_t slot = (uint8_t)(uintptr_t)dst;
    int unpacked = 0;
    while (unpacked < target_count) {
        // Read's return is never branched on (0x00538d37 CALL [EAX+0x20], then
        // 0x00538d3a MOV EDX,EAX just feeds the observer-loop helper 0x004de290)
        stream->Read(&slot, 1, 1);
        uint8_t hdr = slot;                    // 0x00538d43 MOV AL,[ESP+0x18]

        if ((hdr & 0x80) == 0) {
            // Literal run: 0 <= hdr <= 127: (hdr + 1) bytes follow
            int len = (int)hdr + 1;
            stream->Read(dst + unpacked, len, 1);
            unpacked += len;
        } else if (hdr != 0x80) {
            // Replicate run: 0x81..0xff: NOT AL stored into the slot (0x00538d55) BEFORE the
            // run-byte Read, count = (~hdr & 0xff) + 2 from that store (0x00538d59..6c); at
            // EOF the run byte is therefore ~hdr.
            slot = (uint8_t)~hdr;
            int count = (int)slot + 2;
            stream->Read(&slot, 1, 1);
            for (int i = 0; i < count; i++) {
                dst[unpacked++] = slot;        // 0x00538d7f MOV CL,[ESP+0x18]
            }
        }
        // hdr == 0x80: NOP; the slot keeps 0x80 (a 0x80 at EOF spins forever, as in 1998)
    }
    return unpacked;
}
RE_REPLACE(0x00538d10, LBM_UnpackByteRun1, "image/Lbm.cpp");

// ============================================================================
// 0x00538dd0 (size 616): LBM_PackByteRun1
// Compresses an 8-bit scanline using standard ByteRun1 RLE:
// - Runs of 3 or more identical bytes are encoded as replicate runs (up to 128 bytes).
// - Other bytes are accumulated into literal runs (up to 128 bytes).
// - If count is odd, writes a 2-byte pad run.
// - If total bytes written is odd, pads with 0x80 (ByteRun1 NOP) for word alignment.
// Returns total compressed bytes written to stream.
// ============================================================================
uint32_t __cdecl LBM_PackByteRun1(IFileStream *stream, const uint8_t *src, uint32_t count)
{
    uint32_t total_written = 0;
    int cur_idx = 0;
    int rep_count = 0;
    int lit_count = 0;
    int lit_start = 0;

    if ((int)count > 0) {
        do {
            uint8_t c = src[cur_idx];
            rep_count = 0;
            while (cur_idx < (int)count && src[cur_idx] == c) {
                rep_count++;
                cur_idx++;
            }

            if (rep_count < 3) {
                lit_count += rep_count;
                rep_count = 0;
            }

            if (rep_count != 0) {
                // Flush accumulated literals
                while (lit_count != 0) {
                    int chunk = (lit_count < 129) ? lit_count : 128;
                    uint8_t hdr = (uint8_t)(chunk - 1);
                    stream->Write(&hdr, 1, 1);
                    total_written++;

                    for (int i = 0; i < chunk; i++) {
                        stream->Write(&src[lit_start + i], 1, 1);
                        total_written++;
                    }
                    lit_start += chunk;
                    lit_count -= chunk;
                }

                // Write replicate run: hdr = ~((chunk - 2)) = -(chunk - 1)
                while (rep_count != 0) {
                    int chunk = (rep_count < 129) ? rep_count : 128;
                    uint8_t hdr = (uint8_t)(~((uint8_t)(chunk - 2)));
                    stream->Write(&hdr, 1, 1);
                    stream->Write(&c, 1, 1);
                    total_written += 2;
                    lit_start += chunk;
                    rep_count -= chunk;
                }
            }
        } while (cur_idx < (int)count);
    }

    // Flush remaining literals
    while (lit_count != 0) {
        int chunk = (lit_count < 129) ? lit_count : 128;
        uint8_t hdr = (uint8_t)(chunk - 1);
        stream->Write(&hdr, 1, 1);
        total_written++;

        for (int i = 0; i < chunk; i++) {
            stream->Write(&src[lit_start + i], 1, 1);
            total_written++;
        }
        lit_start += chunk;
        lit_count -= chunk;
    }

    // Pad if count is odd (row boundary)
    if (count & 1) {
        uint8_t zero = 0;
        stream->Write(&zero, 1, 1);
        stream->Write(&zero, 1, 1); // asm 0x538fd2/0x538ff0: both writes use the same zeroed byte
        total_written += 2;
    }

    // Pad if total_written is odd (chunk word-alignment)
    if (total_written & 1) {
        uint8_t nop_pad = 0x80;
        stream->Write(&nop_pad, 1, 1);
        total_written++;
    }

    return total_written;
}
RE_REPLACE(0x00538dd0, LBM_PackByteRun1, "image/Lbm.cpp");

// ============================================================================
// 0x00538340 (size 1513): LBM_Load// Loads an LBM/ILBM/PBM image:
// - Validates FORM / LIST / CAT container header and "ILBM" / "PBM " format ID.
// - Reads 20-byte BMHD BitMapHeader chunk (must be 8 planes / 256 colors).
// - Reads 768-byte CMAP palette chunk (256 * RGB888).
// - Allocates output pixel buffer (width * height) via Mem_Alloc (0x00523420).
// - Unpacks BODY scanlines:
//     * PBM chunky: direct row read / ByteRun1 unpack.
//     * ILBM planar: unpacks 8 interleaved bitplanes and converts to chunky bytes.
// Returns:
//   0: Success.
//   1: File open failure.
//   2: Header read failure.
//   3: Not an LBM file.
//   4: BMHD chunk not found.
//   5: BMHD read failure.
//   6: Unsupported bit depth (nPlanes != 8).
//   7: CMAP chunk not found.
//   8: Memory allocation error.
//   9: BODY chunk not found.
// ============================================================================
int __cdecl LBM_Load(const char *filename, uint8_t **out_pixels, uint8_t **out_palette, int *out_width, int *out_height)
{
    // 0x0053834b/0x0053835d: filename (EBP) goes straight to FS_OpenFile; no NULL check.
    IFileStream *stream = (IFileStream *)VFS_Open(g_pFileManager_5eaec0, filename, "rb", "C:\\strat\\strat\\image\\Lbm.cpp", 37);
    if (!stream) {
        Strat_Fprintf(Strat_Stderr, "Error opening file: %s\n", filename);
        return 1;
    }

    // Read 12-byte IFF header: [0..3]=FORM/LIST/CAT, [4..7]=BE length, [8..11]=ILBM/PBM
    uint8_t iff_header[12];
    if (stream->Read(iff_header, 12, 1) != 1) {
        Strat_Fprintf(Strat_Stderr, "Error reading file: %s\n", filename);
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 2;
    }

    // Validate IFF container type
    if (memcmp(iff_header, "FORM", 4) != 0 &&
        memcmp(iff_header, "LIST", 4) != 0 &&
        memcmp(iff_header, "CAT ", 4) != 0) {
        Strat_Fprintf(Strat_Stderr, "Error:  %s is not an LBM file.\n", filename);
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 3;
    }

    // Find BMHD chunk. The original passes the SAME frame slot [ESP+0x14] at all three
    // calls (0x00538451/0x00538556/0x00538608): LBM_FindChunk writes name+NUL at +0 and
    // the swapped size at +4, and LBM_Load never reads either back (no [ESP+0x18] read
    // exists in the whole body) - so this is one shared 8-byte scratch buffer.
    uint32_t find_chunk_buf[2] = {0, 0};
    if (LBM_FindChunk(stream, "BMHD", find_chunk_buf) != 0) {
        Strat_Fprintf(Strat_Stderr, "Error reading file: %s\n", filename);
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 4;
    }

    // Read 20-byte BMHD
    IFF_BMHD bmhd;
    if (stream->Read(&bmhd, 20, 1) != 1) {
        Strat_Fprintf(Strat_Stderr, "Error reading file: %s\n", filename);
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 5;
    }

    uint16_t width = swap16(bmhd.w);
    uint16_t height = swap16(bmhd.h);
    uint8_t masking = (bmhd.masking == 1) ? 1 : 0;

    if (bmhd.nPlanes != 8) {
        Strat_Fprintf(Strat_Stderr, "Error reading file: %s\n", filename);
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 6;
    }

    // Find CMAP chunk (same shared scratch slot as BMHD above)
    if (LBM_FindChunk(stream, "CMAP", find_chunk_buf) != 0) {
        Strat_Fprintf(Strat_Stderr, "Error reading file: %s\n", filename);
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 7;
    }

    // Allocate 768 bytes for 256-color palette (caller frees via 0x00523220)
    uint8_t *palette = (uint8_t *)Mem_Alloc(0x300);
    *out_palette = palette; // asm 0x5385b4: stored before the NULL test
    if (!palette) {
        Strat_Fprintf(Strat_Stderr, "Memory allocation error"); // 0x00573834: no trailing newline
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 8;
    }

    // Read palette bytes one-by-one matching original ReadByte loop
    for (int i = 0; i < 0x300; i++) {
        int c = stream->ReadByte();
        palette[i] = (uint8_t)c;
    }

    // Find BODY chunk (same shared scratch slot)
    if (LBM_FindChunk(stream, "BODY", find_chunk_buf) != 0) {
        Strat_Fprintf(Strat_Stderr, "Error reading file: %s\n", filename);
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 9;
    }

    *out_width = width;
    // 0x00538669-6b: TEST AL,0x1 / INC word ptr [ESP+0x28] - padded width lives in a 16-bit
    // slot and wraps at 0x10000; consumers zero-extend with AND 0xffff.
    uint16_t padded_width = width;
    if (padded_width & 1) {
        padded_width++;
    }
    *out_height = height;

    // Allocate output chunky pixel buffer (caller frees via 0x00523220)
    uint8_t *pixels = (uint8_t *)Mem_Alloc((size_t)(*out_width) * (*out_height));
    *out_pixels = pixels; // asm 0x538693: stored before the NULL test
    if (!pixels) {
        Strat_Fprintf(Strat_Stderr, "Memory allocation error"); // 0x00573834: no trailing newline
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 8;
    }

    bool is_pbm = (memcmp(&iff_header[8], "PBM ", 4) == 0);

    if (is_pbm) {
        // Deluxe Paint Chunky PBM format: each scanline is stored chunky
        uint8_t *temp_line = (uint8_t *)Mem_Alloc(*out_width + 2);
        // 0x005386db-e9: ESI = alloc result, never tested; the original goes straight to the
        // *out_height loop test (0x005386f7 TEST EAX,EAX / JLE). No null check here.

        for (int y = 0; y < *out_height; y++) {
            if (bmhd.compression == 0) {
                stream->Read(temp_line, padded_width, 1);
            } else {
                LBM_UnpackByteRun1(stream, temp_line, padded_width);
            }
            memcpy(pixels + y * (*out_width), temp_line, *out_width);
        }

        Mem_Free(temp_line);
    } else {
        // Amiga Planar ILBM format: interleaved 8 bitplanes per scanline
        // 0x00538777-8a: CDQ/AND 7/ADD/SAR 3 = SIGNED *out_width/8 (truncating toward zero),
        // masking MOVSX'd from a byte, NOT ceiling (w+7)>>3.
        size_t temp_buf_size = (size_t)((*out_width / 8) * (int)(int8_t)masking + 0x10 + *out_width);
        uint8_t *temp_line = (uint8_t *)Mem_Alloc(temp_buf_size);
        if (!temp_line) {
            Strat_Fprintf(Strat_Stderr, "Memory allocation error"); // 0x00573834: no trailing newline
            VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
            return 8;
        }

        size_t row_unpack_bytes = ((size_t)padded_width >> 3) * masking + padded_width;
        // asm 0x538885-0x5388c4: plane stride hard-coded to 0x28 for all widths
        const int plane_stride = 40;
        // asm 0x538816-0x538833: uncompressed read uses the UNPADDED width
        // 0x0053881a-2f: same signed *out_width/8 pattern, no +0x10.
        size_t row_raw_bytes = (size_t)((*out_width / 8) * (int)(int8_t)masking + *out_width);

        for (int y = 0; y < *out_height; y++) {
            if (bmhd.compression == 0) {
                stream->Read(temp_line, row_raw_bytes, 1);
            } else {
                LBM_UnpackByteRun1(stream, temp_line, (int)row_unpack_bytes);
            }

            uint8_t *dst_row = pixels + y * (*out_width);
            for (int x = 0; x < *out_width; x++) {
                uint8_t bit_mask = (uint8_t)(0x80 >> (x & 7));
                const uint8_t *p = temp_line + (x >> 3);
                uint8_t px = 0;
                if (p[0 * plane_stride] & bit_mask) px |= 0x01;
                if (p[1 * plane_stride] & bit_mask) px |= 0x02;
                if (p[2 * plane_stride] & bit_mask) px |= 0x04;
                if (p[3 * plane_stride] & bit_mask) px |= 0x08;
                if (p[4 * plane_stride] & bit_mask) px |= 0x10;
                if (p[5 * plane_stride] & bit_mask) px |= 0x20;
                if (p[6 * plane_stride] & bit_mask) px |= 0x40;
                if (p[7 * plane_stride] & bit_mask) px |= 0x80;
                dst_row[x] = px;
            }
        }

        Mem_Free(temp_line);
    }

    VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
    return 0;
}
RE_REPLACE(0x00538340, LBM_Load, "image/Lbm.cpp");

// ============================================================================
// 0x00538930 (size 981): LBM_Save// Saves an 8-bit chunky image as Deluxe Paint IFF PBM format with ByteRun1 RLE:
// - Writes 12-byte FORM header ("FORM", placeholder length, "PBM ").
// - Writes 28-byte BMHD chunk (8 planes, ByteRun1 compression, aspect 5:6, page 320x200).
// - Writes 776-byte CMAP chunk (768 bytes palette).
// - Writes 8-byte BODY chunk header (placeholder length).
// - Compresses scanlines with LBM_PackByteRun1 and accumulates total BODY length.
// - Seeks back to offset 0x330 (816) to write the final BODY length.
// - Seeks back to offset 0 to write the final FORM length (total_body_bytes + 0x330).
// Returns:
//   0: Success.
//   1: Invalid arguments (null pointers / zero dimensions) or initial write error.
//   2: Payload write or file update error.
// ============================================================================
int __cdecl LBM_Save(const char *filename, const uint8_t *pixelData, const uint8_t *palette, int width, int height)
{
    if (!pixelData || !palette) {
        Strat_Fprintf(Strat_Stderr, "Error, no valid picture data available\n");
        return 1;
    }
    if (width == 0 || height == 0) {
        Strat_Fprintf(Strat_Stderr, "Error, can't save a picture with a size of 0.\n");
        return 1;
    }

    IFileStream *stream = (IFileStream *)VFS_Open(g_pFileManager_5eaec0, filename, "wb", "C:\\strat\\strat\\image\\Lbm.cpp", 221);
    if (!stream) {
        return 1;
    }

    // 1. Placeholder FORM header: "FORM", 0, "PBM "
    uint8_t form_hdr[12] = {
        'F', 'O', 'R', 'M',
        0, 0, 0, 0,
        'P', 'B', 'M', ' '
    };
    if (stream->Write(form_hdr, 1, 12) != 12) {
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 1;
    }

    // 2. BMHD chunk header: "BMHD", size 20 (big endian)
    uint8_t bmhd_hdr[8] = {
        'B', 'M', 'H', 'D',
        0x00, 0x00, 0x00, 0x14
    };
    if (stream->Write(bmhd_hdr, 1, 8) != 8) {
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 1;
    }

    // 3. BMHD payload (20 bytes)
    IFF_BMHD bmhd;
    memset(&bmhd, 0, sizeof(bmhd));
    bmhd.w = swap16((uint16_t)width);
    bmhd.h = swap16((uint16_t)height);
    bmhd.x = 0;
    bmhd.y = 0;
    bmhd.nPlanes = 8;
    bmhd.masking = 0;
    bmhd.compression = 1; // cmpByteRun1
    bmhd.pad1 = 0;
    bmhd.transparentColor = 0;
    bmhd.xAspect = 5;
    bmhd.yAspect = 6;
    bmhd.pageWidth = swap16(320);   // 0x0140 (BE)
    bmhd.pageHeight = swap16(200);  // 0x00c8 (BE)

    if (stream->Write(&bmhd, 1, 20) != 20) {
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 1;
    }

    // 4. CMAP chunk header: "CMAP", size 768 (0x0300, big endian)
    uint8_t cmap_hdr[8] = {
        'C', 'M', 'A', 'P',
        0x00, 0x00, 0x03, 0x00
    };
    if (stream->Write(cmap_hdr, 1, 8) != 8) {
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 2;
    }

    // 5. CMAP palette payload (768 bytes)
    if (stream->Write(palette, 1, 768) != 768) {
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 2;
    }

    // 6. BODY chunk header: "BODY", size 0 (placeholder)
    uint8_t body_hdr[8] = {
        'B', 'O', 'D', 'Y',
        0, 0, 0, 0
    };
    if (stream->Write(body_hdr, 1, 8) != 8) {
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 2;
    }

    // 7. Compress each scanline using ByteRun1
    uint32_t total_body_bytes = 0;
    for (int y = 0; y < height; y++) {
        uint32_t written = LBM_PackByteRun1(stream, pixelData + y * width, (uint32_t)width);
        total_body_bytes += written;
    }

    // 8. Seek to offset 0x330 (816) and write final BODY length
    stream->Seek(0x330, 0); // 0 = SEEK_SET
    uint8_t body_update[8];
    memcpy(&body_update[0], "BODY", 4);
    uint32_t be_body_len = swap32(total_body_bytes);
    memcpy(&body_update[4], &be_body_len, 4);
    if (stream->Write(body_update, 1, 8) != 8) {
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 2;
    }

    // 9. Seek to offset 0 and write final FORM length (total_body_bytes + 0x330)
    stream->Seek(0, 0); // 0 = SEEK_SET
    uint8_t form_update[12];
    memcpy(&form_update[0], "FORM", 4);
    uint32_t be_form_len = swap32(total_body_bytes + 0x330);
    memcpy(&form_update[4], &be_form_len, 4);
    memcpy(&form_update[8], "PBM ", 4);
    if (stream->Write(form_update, 1, 12) != 12) {
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
        return 2;
    }

    VFS_CloseFile(g_pFileManager_5eaec0, (void **)&stream);
    return 0;
}
RE_REPLACE(0x00538930, LBM_Save, "image/Lbm.cpp");
