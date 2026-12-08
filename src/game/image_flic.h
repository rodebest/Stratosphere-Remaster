// Autodesk FLIC (FLI/FLC) animation player subsystem.
// Rebuilt from strat.exe v1.00: C:\strat\strat\image\Flic.cpp.
#pragma once
#include "../core/re.h"
#include <stdint.h>

#pragma pack(push, 1)

// Standard Autodesk Animator FLIC 128-byte header padded to 132 bytes by compiler.
struct FlicHeader {
    uint32_t size;          // 0x00: size of FLIC file
    uint16_t type;          // 0x04: 0xAF11 (FLI) or 0xAF12 (FLC)
    uint16_t frames;        // 0x06: frame count
    uint16_t width;         // 0x08: width in pixels
    uint16_t height;        // 0x0A: height in pixels
    uint16_t depth;         // 0x0C: bits per pixel (must be 8)
    uint16_t flags;         // 0x0E: flags
    uint32_t speed;         // 0x10: delay between frames (ms in FLC, 1/70s in FLI)
    uint16_t reserved1;     // 0x14
    uint32_t created;       // 0x16: creation date
    uint32_t creator;       // 0x1A: creator ID
    uint32_t updated;       // 0x1E: update date
    uint32_t updater;       // 0x22: updater ID
    uint16_t aspect_dx;     // 0x26: aspect ratio x
    uint16_t aspect_dy;     // 0x28: aspect ratio y
    uint8_t  ext_flags;     // 0x2A
    uint8_t  keyframes;     // 0x2B
    uint8_t  totalframes;   // 0x2C
    uint8_t  req_depth;     // 0x2D
    uint16_t max_regions;   // 0x2E
    uint16_t trans_num;     // 0x30
    uint8_t  reserved2[30]; // 0x32..0x4F
    uint32_t oframe1;       // 0x50: offset to frame 1
    uint32_t oframe2;       // 0x54: offset to frame 2
    uint8_t  reserved3[44]; // 0x58..0x83 (132 bytes total)
};
static_assert(sizeof(FlicHeader) == 132, "FlicHeader must be 132 bytes");

struct FlicFrameHeader {
    uint32_t size;          // 0x00: size of frame chunk including header
    uint16_t type;          // 0x04: frame chunk type (0xF1FA)
    uint16_t chunks;        // 0x06: number of sub-chunks in frame
    uint8_t  reserved[8];   // 0x08..0x0F
};
static_assert(sizeof(FlicFrameHeader) == 16, "FlicFrameHeader must be 16 bytes");

struct FlicChunkHeader {
    uint32_t size;          // 0x00: size of chunk including header
    uint16_t type;          // 0x04: sub-chunk type
};
static_assert(sizeof(FlicChunkHeader) == 6, "FlicChunkHeader must be 6 bytes");

#pragma pack(pop)

// Standard FLIC chunk types
enum FlicChunkType : uint16_t {
    FLIC_CHUNK_COLOR256 = 4,      // 256-level RGB palette
    FLIC_CHUNK_SS2      = 7,      // Word-oriented delta compression
    FLIC_CHUNK_COLOR    = 11,     // 64-level RGB palette (shifted << 2)
    FLIC_CHUNK_LC       = 12,     // Byte-oriented delta compression
    FLIC_CHUNK_BLACK    = 13,     // Clear entire frame to color 0
    FLIC_CHUNK_BRUN     = 15,     // Byte run length compression
    FLIC_CHUNK_COPY     = 16,     // Uncompressed frame
    FLIC_CHUNK_PSTAMP   = 18,     // Postage stamp thumbnail (skipped)
    FLIC_CHUNK_PREFIX   = 0xF100, // Prefix chunk
    FLIC_CHUNK_FRAME    = 0xF1FA  // Frame chunk
};

// 0x0053a400: Opens a FLIC file stream, reads and validates header, skips prefix chunk.
// Returns 0 on success, 1 on failure.
int __cdecl Flic_Open(const char *filename, void **out_stream, FlicHeader *out_header);

// 0x0053a4f0: Closes a FLIC file stream.
// Returns 0.
int __cdecl Flic_Close(void *stream);

// 0x0053a510: Reads and decodes a single FLIC animation frame.
// Returns 0 on success, -1 on bad frame type, 1 on allocation failure.
int __cdecl Flic_ReadFrame(void *stream, FlicHeader header, const uint8_t *prev_pixels,
                           const uint8_t *prev_palette, uint8_t **out_pixels,
                           uint8_t **out_palette);
