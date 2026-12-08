// Rebuilt from strat.exe v1.00: Autodesk FLIC animation subsystem (0x0053a400,
// 0x0053a4f0, 0x0053a510). Original source file: C:\strat\strat\image\Flic.cpp.
//
// File layout and decoding notes:
//   - FLI (0xAF11) and FLC (0xAF12) 8-bit paletted animation formats.
//   - 0x0053a400 (Flic_Open): Opens stream, reads 128-byte header, checks magic and depth (8),
//     and skips optional prefix chunk (0xF100) if present.
//   - 0x0053a4f0 (Flic_Close): Closes stream via FileSystem_Close (0x004dbd80).
//   - 0x0053a510 (Flic_ReadFrame): Allocates frame buffer and palette buffer via Mem_Alloc (0x00523420),
//     copies previous frame contents if present, reads frame header (0xF1FA), and decodes
//     animation chunks: COLOR256 (4), SS2 (7), COLOR (11), LC (12), BLACK (13), BRUN (15),
//     COPY (16), and PSTAMP (18).
#include "image_flic.h"
#include "../data/globals.h"
#include "strat.h"
#include <string.h>

namespace {

// File stream vtable helpers
inline int32_t Stream_Tell(void *stream)
{
    void **vtable = *(void ***)stream;
    typedef int32_t(__thiscall *TellFn)(void *this_ptr);
    return ((TellFn)vtable[0x0C / 4])(stream);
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

// 0x0053a400: Opens a FLIC (FLI/FLC) file stream, reads and validates header, skips prefix chunk.
// Returns 0 on success, 1 on failure.
int __cdecl Flic_Open(const char *filename, void **out_stream, FlicHeader *out_header)
{
    void *stream = FileSystem_Open(filename, "rb", "C:\\strat\\strat\\image\\Flic.cpp", 24);
    *out_stream = stream;
    if (!stream) {
        return 1;
    }

    Stream_Read(stream, out_header, 128, 1);

    if (out_header->type != 0xAF11 && out_header->type != 0xAF12) {
        FileSystem_Close(*out_stream);
        *out_stream = nullptr;
        return 1;
    }

    if (out_header->depth != 8) {
        FileSystem_Close(*out_stream);
        *out_stream = nullptr;
        return 1;
    }

    int32_t offset = Stream_Tell(stream);

    FlicChunkHeader prefix_chunk;
    Stream_Read(stream, &prefix_chunk, sizeof(prefix_chunk), 1);

    if (prefix_chunk.type == FLIC_CHUNK_PREFIX) {
        offset += prefix_chunk.size;
    }

    Stream_Seek(stream, offset, 0 /* SEEK_SET */);
    return 0;
}
RE_REPLACE(0x0053a400, Flic_Open, "image/Flic.cpp");

// 0x0053a4f0: Closes a FLIC file stream.
// Returns 0.
int __cdecl Flic_Close(void *stream)
{
    FileSystem_Close(stream);
    return 0;
}
RE_REPLACE(0x0053a4f0, Flic_Close, "image/Flic.cpp");

// 0x0053a510: Reads and decodes a single FLIC animation frame into allocated pixel and palette buffers.
// Returns 0 on success, -1 on bad frame type, 1 on allocation failure.
int __cdecl Flic_ReadFrame(void *stream, FlicHeader header, const uint8_t *prev_pixels,
                           const uint8_t *prev_palette, uint8_t **out_pixels,
                           uint8_t **out_palette)
{
    if (!stream) {
        return 1;
    }

    uint32_t width = header.width;
    uint32_t height = header.height;
    uint32_t num_pixels = width * height;

    uint8_t *pixels = (uint8_t *)Mem_Alloc(num_pixels);
    *out_pixels = pixels;
    // Null check on the pixels allocation only; the palette/chunk_data allocations below are
    // NOT checked in the original (asm 0x0053a5a5-cc / 0x0053a60f-2d).
    if (!pixels) {
        return 1;
    }

    if (prev_pixels) {
        memcpy(pixels, prev_pixels, num_pixels);
    } else {
        memset(pixels, 0, num_pixels);
    }

    uint8_t *palette = (uint8_t *)Mem_Alloc(768);
    *out_palette = palette;                                 // 0x0053a5bf MOV [EBX],EDI: stored, never tested

    if (prev_palette) {
        memcpy(palette, prev_palette, 768);
    } else {
        memset(palette, 0, 768);
    }

    FlicFrameHeader frame_hdr;
    Stream_Read(stream, &frame_hdr, sizeof(frame_hdr), 1);

    if (frame_hdr.type != FLIC_CHUNK_FRAME) {
        return -1;
    }

    if (frame_hdr.chunks == 0) {
        return 0;
    }

    uint8_t *chunk_data = (uint8_t *)Mem_Alloc(frame_hdr.size);
    // 0x0053a61e-2d: the alloc result goes straight into the stream read; no null test.

    Stream_Read(stream, chunk_data, frame_hdr.size - sizeof(FlicFrameHeader), 1);

    const uint8_t *p = chunk_data;

    for (uint16_t chunk_idx = 0; chunk_idx < frame_hdr.chunks; chunk_idx++) {
        const FlicChunkHeader *chunk_hdr = (const FlicChunkHeader *)p;
        uint32_t chunk_size = chunk_hdr->size;              // 0x0053a654 MOV ESI,[EDX]
        uint16_t chunk_type = chunk_hdr->type;              // 0x0053a656 MOV DI,[EDX+4]
        // Loop tail 0x0053a853 only bumps chunk_idx; p is NEVER resynced to the chunk end.
        // Only case 18 (0x0053aae1 LEA EBP,[EBP+ESI-6]) skips ahead; every other case leaves
        // p where its decoder left it (default: just past the 6-byte header, 0x0053a651).
        p += sizeof(FlicChunkHeader);

        switch (chunk_type) {
        case FLIC_CHUNK_COLOR256: // 4: 256-level RGB palette
        case FLIC_CHUNK_COLOR:    // 11: 64-level RGB palette (shifted << 2)
        {
            int16_t npackets = *(const int16_t *)p;
            p += 2;
            uint32_t color_idx = 0;
            while (npackets > 0) {
                uint8_t skip = *p++;
                color_idx += skip;                          // 0x0053a6a6 ADD EDX,EAX: NOT masked
                uint8_t count = *p++;
                int32_t ncolors = (count == 0) ? 256 : count;
                while (ncolors > 0) {
                    uint8_t r = *p++;
                    uint8_t g = *p++;
                    uint8_t b = *p++;
                    if (chunk_type == FLIC_CHUNK_COLOR) {
                        r <<= 2;
                        g <<= 2;
                        b <<= 2;
                    }
                    // 0x0053a6ca MOVSX EAX,DX + 0x0053a6ce LEA EAX,[EAX+EAX*2]: offset is
                    // (int16_t)color_idx * 3 with the unmasked index, so a malformed packet
                    // (color_idx+skip > 255) writes past the 768-byte palette. Original bug, kept.
                    int32_t pal_offset = (int32_t)(int16_t)(uint16_t)color_idx * 3;
                    (*out_palette)[pal_offset + 0] = r;
                    (*out_palette)[pal_offset + 1] = g;
                    (*out_palette)[pal_offset + 2] = b;
                    color_idx = (color_idx + 1) & 0xFF;     // 0x0053a70e-710 INC DL; AND EDX,0xff
                    ncolors--;
                }
                npackets--;
            }
            break;
        }

        case FLIC_CHUNK_SS2: // 7: Word-oriented delta compression
        {
            int16_t line_count = *(const int16_t *)p;
            p += 2;
            uint8_t *line_ptr = *out_pixels;
            int32_t lines_remaining = line_count;

            while (lines_remaining > 0) {
                int16_t word_val = *(const int16_t *)p;
                p += 2;

                if ((word_val & 0xC000) == 0xC000) {
                    // Line skip count (stored as negative value)
                    int32_t skip_lines = -(int16_t)word_val;
                    line_ptr += skip_lines * width;
                } else if ((word_val & 0xC000) == 0x8000) {
                    // Last pixel on line for odd width
                    line_ptr[width - 1] = (uint8_t)(word_val & 0xFF);
                } else {
                    // Packet count for this line
                    int16_t npackets = word_val;
                    int32_t x = 0;

                    for (int16_t pkt = 0; pkt < npackets; pkt++) {
                        uint8_t skip = *p++;
                        int8_t count = *(const int8_t *)p++;
                        x += skip;

                        if (count < 0) {
                            uint8_t b1 = *p++;
                            uint8_t b2 = *p++;
                            int32_t word_count = -count;
                            for (int32_t i = 0; i < word_count; i++) {
                                line_ptr[x++] = b1;
                                line_ptr[x++] = b2;
                            }
                        } else if (count > 0) {
                            int32_t byte_count = count * 2;
                            memcpy(line_ptr + x, p, byte_count);
                            p += byte_count;
                            x += byte_count;
                        }
                    }

                    line_ptr += width;
                    lines_remaining--;
                }
            }
            break;
        }

        case FLIC_CHUNK_LC: // 12: Byte-oriented delta compression
        {
            int16_t y = *(const int16_t *)p;
            p += 2;
            int16_t line_count = *(const int16_t *)p;
            p += 2;
            uint8_t *line_ptr = *out_pixels + (uint32_t)y * width;

            for (int16_t l = 0; l < line_count; l++) {
                uint8_t npackets = *p++;
                int32_t x = 0;

                for (uint8_t pkt = 0; pkt < npackets; pkt++) {
                    uint8_t skip = *p++;
                    int8_t count = *(const int8_t *)p++;
                    x += skip;

                    if (count > 0) {
                        memcpy(line_ptr + x, p, count);
                        p += count;
                        x += count;
                    } else if (count < 0) {
                        uint8_t val = *p++;
                        memset(line_ptr + x, val, (uint32_t)(-count));
                        x += (-count);
                    }
                }

                line_ptr += width;
            }
            break;
        }

        case FLIC_CHUNK_BLACK: // 13: Clear whole frame to color 0
        {
            memset(*out_pixels, 0, num_pixels);
            break;
        }

        case FLIC_CHUNK_BRUN: // 15: Byte run length compression
        {
            uint8_t *line_ptr = *out_pixels;

            for (uint32_t y = 0; y < height; y++) {
                uint8_t npackets = *p++;
                int32_t x = 0;

                for (uint8_t pkt = 0; pkt < npackets; pkt++) {
                    int8_t count = *(const int8_t *)p++;

                    if (count < 0) {
                        memcpy(line_ptr + x, p, (uint32_t)(-count));
                        p += (-count);
                        x += (-count);
                    } else if (count > 0) {
                        uint8_t val = *p++;
                        memset(line_ptr + x, val, (uint32_t)count);
                        x += count;
                    }
                }

                line_ptr += width;
            }
            break;
        }

        case FLIC_CHUNK_COPY: // 16: Uncompressed frame
        {
            memcpy(*out_pixels, p, num_pixels);
            p += num_pixels;
            break;
        }

        case FLIC_CHUNK_PSTAMP: // 18: Postage stamp thumbnail: skip the whole chunk data
            p += chunk_size - sizeof(FlicChunkHeader);      // 0x0053aae1 LEA EBP,[EBP+ESI-6]
            break;

        default:
            break;                                          // 0x0053a66e JA 0x0053a853: p stays at header+6
        }
        // No "p = chunk_end" resync: the loop tail 0x0053a853 only bumps chunk_idx.
    }

    Mem_Free(chunk_data);
    return 0;
}
RE_REPLACE(0x0053a510, Flic_ReadFrame, "image/Flic.cpp");
