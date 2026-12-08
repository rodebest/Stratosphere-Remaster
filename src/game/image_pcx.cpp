// Rebuilt from strat.exe v1.00: PCX image loader (0x00539350) and helper decoders
// (0x00539150, 0x00539270). Original source file: C:\strat\strat\image\pcx.cpp.
//
// File layout and decoding notes:
//   - PCX 3.0 256-color paletted images with standard 128-byte header and RLE scanlines.
//   - 0x00539350 (PCX_Load): Opens stream, reads header, allocates pixel/palette memory via
//     Mem_Alloc (0x00523420), decodes scanlines via 0x00539270, and reads the 768-byte 256-color
//     palette located at EOF - 768 (preceded by marker 0x0C).
//   - 0x00539150 (PCX_ReadHeader): Reads the 128-byte PCX header field by field.
//   - 0x00539270 (PCX_DecodeScanline): Decodes one scanline of byte RLE runs. RLE state is kept in
//     globals 0x005f070c (count) and 0x005f0710 (value) to allow runs crossing scanline boundaries.
#include "../core/re.h"
#include "../data/globals.h"
#include "strat.h"
#include <string.h>

#pragma pack(push, 1)
struct PCXHeader {
    uint8_t  manufacturer;   // 0x00: constant 0x0A (10)
    uint8_t  version;        // 0x01: 5 = PCX 3.0 with palette
    uint8_t  encoding;       // 0x02: 1 = RLE
    uint8_t  bits_per_pixel; // 0x03: bits per pixel per plane (8)
    uint16_t xmin;           // 0x04
    uint16_t ymin;           // 0x06
    uint16_t xmax;           // 0x08
    uint16_t ymax;           // 0x0A
    uint16_t hdpi;           // 0x0C
    uint16_t vdpi;           // 0x0E
    uint8_t  colormap[48];   // 0x10..0x3F (16 RGB colors)
    uint8_t  reserved;       // 0x40
    uint8_t  nplanes;        // 0x41: number of color planes
    uint16_t bytes_per_line; // 0x42: bytes per scanline per plane
    uint16_t palette_info;   // 0x44: 1 = color, 2 = grayscale
    uint16_t h_screen_size;  // 0x46
    uint16_t v_screen_size;  // 0x48
    uint8_t  filler[54];     // 0x4A..0x7F
};
#pragma pack(pop)
static_assert(sizeof(PCXHeader) == 128, "PCXHeader must be 128 bytes");

namespace {

// Original stream helper functions
typedef uint8_t(__cdecl *ReadByteFn)(void *stream);
#define Stream_ReadByte RE_FUNC(ReadByteFn, 0x005395f0)

typedef uint16_t(__cdecl *ReadWordFn)(void *stream);
#define ImageStream_ReadUInt16LE RE_FUNC(ReadWordFn, 0x00539540)

// File stream vtable helpers
inline int Stream_CheckError(void *stream)
{
    void **vtable = *(void ***)stream;
    typedef int(__thiscall *CheckErrorFn)(void *this_ptr);
    return ((CheckErrorFn)vtable[0x34 / 4])(stream);
}

inline int Stream_Seek(void *stream, int32_t offset, int origin)
{
    void **vtable = *(void ***)stream;
    typedef int(__thiscall *SeekFn)(void *this_ptr, int32_t offset, int origin);
    return ((SeekFn)vtable[0x10 / 4])(stream, offset, origin);
}

inline int Stream_Read(void *stream, void *buf, uint32_t size, uint32_t count)
{
    void **vtable = *(void ***)stream;
    typedef int(__thiscall *ReadFn)(void *this_ptr, void *buf, uint32_t size, uint32_t count);
    int res = ((ReadFn)vtable[0x20 / 4])(stream, buf, size, count);
    typedef void(__fastcall *ReadCallbackFn)(void *stream, int bytes_read);
    RE_FUNC(ReadCallbackFn, 0x004de290)(stream, res);
    return res;
}

// FileSystem Open & Close helpers
inline void *FileSystem_Open(const char *filename, const char *mode, const char *src_file, int line)
{
    void *fs = g_pFileManager_5eaec0;
    typedef void *(__thiscall *OpenFn)(void *this_ptr, const char *filename, const char *mode,
                                       const char *src_file, int line);
    return RE_FUNC(OpenFn, 0x004dbcf0)(fs, filename, mode, src_file, line);
}

inline void FileSystem_Close(void *stream)
{
    if (!stream)
        return;
    void *fs = g_pFileManager_5eaec0;
    void *stream_ptr = stream;
    typedef void(__thiscall *CloseFn)(void *this_ptr, void **p_stream);
    RE_FUNC(CloseFn, 0x004dbd80)(fs, &stream_ptr);
}

} // namespace

// 0x00539150: Reads the 128-byte PCX header from the file stream.
void __cdecl PCX_ReadHeader(PCXHeader *header, void *stream)
{
    g_PcxIndirectCallFn_5f0704 = (uint32_t)(uintptr_t)RE_FUNC(void *, 0x00539540);

    header->manufacturer   = Stream_ReadByte(stream);
    header->version        = Stream_ReadByte(stream);
    header->encoding       = Stream_ReadByte(stream);
    header->bits_per_pixel = Stream_ReadByte(stream);
    header->xmin           = ImageStream_ReadUInt16LE(stream);
    header->ymin           = ImageStream_ReadUInt16LE(stream);
    header->xmax           = ImageStream_ReadUInt16LE(stream);
    header->ymax           = ImageStream_ReadUInt16LE(stream);
    header->hdpi           = ImageStream_ReadUInt16LE(stream);
    header->vdpi           = ImageStream_ReadUInt16LE(stream);

    for (int i = 0; i < 48; ++i) {
        header->colormap[i] = Stream_ReadByte(stream);
    }

    header->reserved       = Stream_ReadByte(stream);
    header->nplanes        = Stream_ReadByte(stream);
    header->bytes_per_line = ImageStream_ReadUInt16LE(stream);
    header->palette_info   = ImageStream_ReadUInt16LE(stream);
    header->h_screen_size  = ImageStream_ReadUInt16LE(stream);
    header->v_screen_size  = ImageStream_ReadUInt16LE(stream);

    for (int i = 0; i < 54; ++i) {
        header->filler[i] = Stream_ReadByte(stream);
    }
}
RE_REPLACE(0x00539150, PCX_ReadHeader, "image/pcx.cpp");

// 0x00539270: Decodes a scanline using standard PCX byte run-length encoding (RLE).
// Preserves leftover runs in original static variables 0x005f070c (count) and 0x005f0710 (value).
short __cdecl PCX_DecodeScanline(uint8_t *dst, uint16_t bytes_per_line, void *stream)
{
    uint8_t &rle_count = g_PcxRleCount;
    uint8_t &rle_value = g_PcxRleValue;

    uint16_t x = 0;
    int32_t total_written = 0;

    while (true) {
        total_written += (uint16_t)rle_count;

        if (rle_count != 0) {
            while (x < bytes_per_line) {
                dst[x++] = rle_value;
                rle_count--;
                if (rle_count == 0) {
                    break;
                }
            }

            if (rle_count != 0) {
                return (short)(total_written - (uint16_t)rle_count);
            }
        }

        uint8_t b = Stream_ReadByte(stream);
        if ((b & 0xC0) == 0xC0) {
            rle_count = b & 0x3F;
            rle_value = Stream_ReadByte(stream);
        } else {
            rle_count = 1;
            rle_value = b;
        }

        if (x >= bytes_per_line) {
            if (Stream_CheckError(stream) != 0) {
                return -1;
            }
            return (short)total_written;
        }
    }
}
RE_REPLACE(0x00539270, PCX_DecodeScanline, "image/pcx.cpp");

// 0x00539350: PCX Image Loader.
// Loads a PCX file into allocated pixel and palette buffers, and returns image dimensions.
// Returns 0 on success, or negative error codes:
//   -1: Failed to open file
//   -2: Stream error while reading header
//   -3: Invalid PCX manufacturer ID (not 10)
//   -4: Memory allocation failed for pixel buffer
//   -6: Memory allocation failed for palette buffer
int __cdecl PCX_Load(const char *filename, uint8_t **out_pixels, uint8_t **out_palette,
                     uint32_t *out_width, uint32_t *out_height)
{
    void *stream = FileSystem_Open(filename, "rb", "C:\\strat\\strat\\image\\pcx.cpp", 145);
    if (!stream) {
        return -1;
    }

    PCXHeader header;
    PCX_ReadHeader(&header, stream);

    // M143-C2 (owner ruling 2026-11-27: exact 1998): the error paths -2/-3/-4/-6 return
    // WITHOUT closing the stream (0x005393aa / 0x005393c1 / 0x0053944a / 0x005394e5 go
    // straight to POP/ADD ESP,0x84/RET); only the success tail closes it (0x00539528).
    if (Stream_CheckError(stream) != 0) {
        return -2;
    }

    if (header.manufacturer != 10) {
        return -3;
    }

    uint32_t width = (uint32_t)(header.xmax - header.xmin + 1) & 0xFFFF;
    uint32_t height = (uint32_t)(header.ymax - header.ymin + 1) & 0xFFFF;

    // A916a: no null checks on the output pointers - 0x00539400 MOV [ECX],EAX and
    // 0x00539412 MOV [EDX],EAX dereference them unconditionally; 0x0053941b MOV EAX,[EAX]
    // dereferences *out_pixels and the TEST at 0x0053941d only tests its VALUE.
    *out_width = width;
    *out_height = height;

    int16_t scanline_bytes = (int16_t)(header.nplanes * header.bytes_per_line);

    if (*out_pixels) {
        Mem_Free(*out_pixels); // the original stores no nullptr back (0x00539421-22 only frees)
    }

    int32_t total_size = (int32_t)scanline_bytes * (int32_t)height;
    uint8_t *pixels = (uint8_t *)Mem_Alloc(total_size);
    *out_pixels = pixels; // 0x00539446: the store PRECEDES the TEST/JZ at 0x00539444/48

    if (!pixels) {
        return -4;   // stream left open, as 0x0053944a
    }

    memset(pixels, 0, total_size);

    // M143-C2: no reset of g_PcxRleCount / g_PcxRleValue (0x005f070c/710) here - nothing
    // between 0x00539465 and the scanline loop 0x00539479 writes them. Leftover read-ahead
    // state from the previous load (the 0x0C palette marker as count=1) gives the 1998 stray
    // pixel at x=0 on every PCX load after the first. PCX is not used by the retail data.

    if (height > 0) {
        int32_t row_offset = 0;
        for (uint32_t y = 0; y < height; ++y) {
            PCX_DecodeScanline(*out_pixels + row_offset, scanline_bytes, stream);
            row_offset += scanline_bytes;
        }
    }

    // Version 5 indicates PCX 3.0 with a 256-color palette appended at EOF - 768
    if (header.version == 5) {
        Stream_Seek(stream, -769, 2 /* SEEK_END */);
        uint8_t marker = Stream_ReadByte(stream);
        if (marker == 12 /* 0x0C */) {
            if (*out_palette) { // 0x005394c1 MOV EAX,[ESI]: test on the VALUE, not the slot
                Mem_Free(*out_palette); // no nullptr store in the original
            }

            uint8_t *palette = (uint8_t *)Mem_Alloc(768 /* 0x300 */);
            *out_palette = palette; // 0x005394e1: store precedes the 0x005394df TEST/JNZ

            if (!palette) {
                return -6;   // stream left open, as 0x005394e5
            }

            memset(palette, 0, 768);
            Stream_Read(stream, *out_palette, 768, 1);
        }
    }

    FileSystem_Close(stream);
    return 0;
}
RE_REPLACE(0x00539350, PCX_Load, "image/pcx.cpp");
