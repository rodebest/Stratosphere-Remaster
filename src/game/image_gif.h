// GIF (Graphics Interchange Format) image loader subsystem.
// Rebuilt from strat.exe v1.00: C:\strat\strat\image\Gif.cpp.
#pragma once
#include "../core/re.h"
#include <stdint.h>

#pragma pack(push, 1)

// Standard GIF Logical Screen Descriptor + header (13 bytes) + 256-color palette (768 bytes) = 781 bytes
struct GifScreenHeader {
    char     signature[3];       // 0x00: "GIF"
    char     version[3];         // 0x03: "87a" or "89a"
    uint16_t screen_width;       // 0x06: Logical screen width
    uint16_t screen_height;      // 0x08: Logical screen height
    uint8_t  packed;             // 0x0A: 0x80 = global color table present, bits 0..2 = size
    uint8_t  bg_color_index;     // 0x0B: Background color index
    uint8_t  pixel_aspect_ratio; // 0x0C: Pixel aspect ratio
    uint8_t  palette[768];       // 0x0D..0x30C: Global RGB palette (up to 256 * 3 bytes)
};
static_assert(sizeof(GifScreenHeader) == 781, "GifScreenHeader must be 781 bytes");

// GIF Image Descriptor (12 bytes) + 256-color local palette (768 bytes) = 780 bytes
struct GifImageDescriptor {
    uint8_t  separator;          // 0x00: ',' (0x2C)
    uint8_t  pad;                // 0x01
    uint16_t left;               // 0x02: Image left position
    uint16_t top;                // 0x04: Image top position
    uint16_t width;              // 0x06: Image width
    uint16_t height;             // 0x08: Image height
    uint16_t flags;              // 0x0A: Packed fields (0x80 = local palette, 0x40 = interlace, etc.)
    uint8_t  local_palette[768]; // 0x0C..0x30B: Local RGB palette (up to 256 * 3 bytes)
};
static_assert(sizeof(GifImageDescriptor) == 780, "GifImageDescriptor must be 780 bytes");

// GIF Plain Text Extension block (0x01)
struct GifPlainTextExtension {
    uint8_t  introducer;        // 0x00: '!' (0x21)
    uint8_t  label;             // 0x01: 0x01
    uint8_t  block_size;        // 0x02: 12
    uint8_t  pad;               // 0x03
    uint16_t text_grid_left;    // 0x04
    uint16_t text_grid_top;     // 0x06
    uint16_t text_grid_width;   // 0x08
    uint16_t text_grid_height;  // 0x0A
    uint8_t  cell_width;        // 0x0C
    uint8_t  cell_height;       // 0x0D
    uint8_t  fg_color_index;    // 0x0E
    uint8_t  bg_color_index;    // 0x0F
    uint32_t reserved;          // 0x10..0x13
    uint8_t  term;              // 0x14
};

// GIF Application Extension block (0xFF)
struct GifApplicationExtension {
    uint8_t  introducer;        // 0x00: '!' (0x21)
    uint8_t  label;             // 0x01: 0xFF
    uint8_t  block_size;        // 0x02: 11
    char     app_id[8];         // 0x03..0x0A: Application identifier
    char     auth_code[3];      // 0x0B..0x0D: Application authentication code
    uint8_t  pad[6];            // 0x0E..0x13
    uint8_t  term;              // 0x14
};

#pragma pack(pop)

// 0x005395a0: Skips sub-blocks terminated by zero-length block. Returns -1 on error, 0 on success.
int __cdecl Gif_SkipSubblocks(void *stream);

// 0x005395f0: Reads a single byte from stream via vtable[0x20/4] and notifies system via 0x004de290.
uint8_t __cdecl Stream_ReadByte(void *stream);

// 0x00539620: Reads GIF Logical Screen Descriptor and optional global color table. Returns 0 on success, -1 on error.
int __cdecl Gif_ReadScreenDescriptor(GifScreenHeader *hdr, void *stream);

// 0x005396e0: Reads GIF Image Descriptor and optional local color table. Returns 0 on success, -1 on error.
int __cdecl Gif_ReadImageDescriptor(GifImageDescriptor *desc, void *stream);

// 0x00539790: Reads Plain Text Extension and skips its subblocks.
int __cdecl Gif_ReadPlainTextExtension(GifPlainTextExtension *ext, void *stream);

// 0x00539840: Reads Application Extension and skips its subblocks.
int __cdecl Gif_ReadApplicationExtension(GifApplicationExtension *ext, void *stream);

// 0x00539910: Reads single bit from GIF data sub-blocks (LSB first).
int __cdecl Gif_GetBit(void *stream);

// 0x005399c0: Reads variable-width bit code from stream (LSB first). Flushes stdout.
int __cdecl Gif_GetCode(int num_bits, void *stream);

// 0x00539a10: Loads a GIF image file into allocated pixel and palette buffers.
// Returns 0 on success, or negative/positive error codes.
int __cdecl Gif_Load(const char *filename, uint8_t **out_pixels, uint8_t **out_palette,
                     uint32_t *out_width, uint32_t *out_height);
