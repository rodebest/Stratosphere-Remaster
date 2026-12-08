// Rebuilt from strat.exe v1.00: GIF image loader subsystem (0x005395a0..0x00539a10).
// Original source file: C:\strat\strat\image\Gif.cpp.
//
// File layout and decoding notes:
//   - GIF87a and GIF89a 256-color paletted image formats.
//   - 0x005395a0 (Gif_SkipSubblocks): Skips sub-blocks until 0-length terminator block.
//   - 0x005395f0 (Stream_ReadByte): Reads single byte from file stream via vtable[0x20/4].
//   - 0x00539620 (Gif_ReadScreenDescriptor): Reads Logical Screen Descriptor and optional global palette.
//   - 0x005396e0 (Gif_ReadImageDescriptor): Reads Image Descriptor and optional local palette.
//   - 0x00539790 (Gif_ReadPlainTextExtension): Parses Plain Text Extension header (0x21, 0x01) and skips subblocks.
//   - 0x00539840 (Gif_ReadApplicationExtension): Parses Application Extension header (0x21, 0xFF) and skips subblocks.
//   - 0x00539910 (Gif_GetBit): Reads single bits across sub-block boundaries from stream.
//   - 0x005399c0 (Gif_GetCode): Reads variable-width bit codes (LSB first) and flushes stdout.
//   - 0x00539a10 (Gif_Load): Main GIF parser, LZW raster decoder, and 4-pass de-interlacer.
#include "image_gif.h"
#include "../data/globals.h"
#include "strat.h"
#include <string.h>

namespace {

// Original stream helper functions
typedef uint16_t (__cdecl *ReadWordFn)(void *stream);
#define ImageStream_ReadUInt16LE RE_FUNC(ReadWordFn, 0x00539540)

typedef void (__cdecl *ReadBytesFn)(void *buf, uint32_t count, void *stream);
#define ImageStream_ReadBytes RE_FUNC(ReadBytesFn, 0x00539570)

// File stream vtable helpers
inline int Stream_CheckError(void *stream)
{
    void **vtable = *(void ***)stream;
    typedef int (__thiscall *CheckErrorFn)(void *this_ptr);
    return ((CheckErrorFn)vtable[0x34 / 4])(stream);
}

inline int Stream_Seek(void *stream, int32_t offset, int origin)
{
    void **vtable = *(void ***)stream;
    typedef int (__thiscall *SeekFn)(void *this_ptr, int32_t offset, int origin);
    return ((SeekFn)vtable[0x10 / 4])(stream, offset, origin);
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
    typedef void (__thiscall *CloseFn)(void *this_ptr, void **p_stream);
    RE_FUNC(CloseFn, 0x004dbd80)(fs, &stream_ptr);
}

// CRT stream and logging helpers in strat.exe (Strat_Stderr/Strat_Stdout and the GIF
// state globals and tables are in src/data/globals.h)
#define Strat_Fprintf crt_fprintf  // M124i bridge (was RE_FUNC at 0x0053ab90)
#define Strat_Fflush crt_fflush  // M124i bridge (was RE_FUNC at 0x0052fab0)

} // namespace

// 0x005395f0: Reads a single byte from the file stream.
uint8_t __cdecl Stream_ReadByte(void *stream)
{
    void **vtable = *(void ***)stream;
    typedef int (__thiscall *ReadFn)(void *this_ptr, void *buf, uint32_t size, uint32_t count);
    // Asm 0x005395f0: the 1-byte Read buffer IS the incoming arg1 slot itself - 0x005395f7
    // `LEA ECX,[ESP + 0xc]` (after PUSH 0x1, that is E+0x4) and 0x0053960e `MOV AL,[ESP + 0x8]`
    // read the same slot back. On a successful Read the byte lands there; on a SHORT read the
    // slot still holds the `stream` pointer and the original returns that pointer's low byte
    // (selftest FAIL 0x005395f0 case 2, 2026-11-19: original f8, a 0-initialized local 00).
    // Mirror the shared slot with one uint32_t view (arg slot first, never pre-zeroed).
    uint32_t slot = (uint32_t)(uintptr_t)stream; // what the original slot holds before the Read
    int res = ((ReadFn)vtable[0x20 / 4])(stream, &slot, 1, 1);
    typedef void (__fastcall *ReadCallbackFn)(void *stream, int bytes_read);
    RE_FUNC(ReadCallbackFn, 0x004de290)(stream, res);
    return (uint8_t)slot;
}
RE_REPLACE(0x005395f0, Stream_ReadByte, "image/Gif.cpp");

// 0x005395a0: Skips GIF sub-blocks until a 0-length terminator block is encountered.
int __cdecl Gif_SkipSubblocks(void *stream)
{
    uint8_t count = Stream_ReadByte(stream);
    while (count != 0) {
        Stream_Seek(stream, (int32_t)count, 1 /* SEEK_CUR */);
        count = Stream_ReadByte(stream);
    }
    return -(int)(Stream_CheckError(stream) != 0);
}
RE_REPLACE(0x005395a0, Gif_SkipSubblocks, "image/Gif.cpp");

// 0x00539620: Reads GIF Logical Screen Descriptor and optional global color table.
int __cdecl Gif_ReadScreenDescriptor(GifScreenHeader *hdr, void *stream)
{
    ImageStream_ReadBytes(hdr->signature, 3, stream);
    ImageStream_ReadBytes(hdr->version, 3, stream);
    hdr->screen_width = ImageStream_ReadUInt16LE(stream);
    hdr->screen_height = ImageStream_ReadUInt16LE(stream);
    hdr->packed = Stream_ReadByte(stream);
    hdr->bg_color_index = Stream_ReadByte(stream);
    hdr->pixel_aspect_ratio = Stream_ReadByte(stream);

    if (hdr->packed & 0x80) {
        int num_colors = 1 << ((hdr->packed & 7) + 1);
        if (num_colors > 0) {
            for (int i = 0; i < num_colors; ++i) {
                hdr->palette[i * 3 + 0] = Stream_ReadByte(stream);
                hdr->palette[i * 3 + 1] = Stream_ReadByte(stream);
                hdr->palette[i * 3 + 2] = Stream_ReadByte(stream);
            }
        }
    }

    return -(int)(Stream_CheckError(stream) != 0);
}
RE_REPLACE(0x00539620, Gif_ReadScreenDescriptor, "image/Gif.cpp");

// 0x005396e0: Reads GIF Image Descriptor and optional local color table.
int __cdecl Gif_ReadImageDescriptor(GifImageDescriptor *desc, void *stream)
{
    desc->left = ImageStream_ReadUInt16LE(stream);
    desc->top = ImageStream_ReadUInt16LE(stream);
    desc->width = ImageStream_ReadUInt16LE(stream);
    desc->height = ImageStream_ReadUInt16LE(stream);
    uint8_t flags_byte = Stream_ReadByte(stream);
    desc->flags = (uint16_t)flags_byte;

    if (flags_byte & 0x80) {
        int num_colors = 1 << ((flags_byte & 7) + 1);
        if (num_colors > 0) {
            for (int i = 0; i < num_colors; ++i) {
                desc->local_palette[i * 3 + 0] = Stream_ReadByte(stream);
                desc->local_palette[i * 3 + 1] = Stream_ReadByte(stream);
                desc->local_palette[i * 3 + 2] = Stream_ReadByte(stream);
            }
        }
    }

    return -(int)(Stream_CheckError(stream) != 0);
}
RE_REPLACE(0x005396e0, Gif_ReadImageDescriptor, "image/Gif.cpp");

// 0x00539790: Reads Plain Text Extension and skips its sub-blocks.
int __cdecl Gif_ReadPlainTextExtension(GifPlainTextExtension *ext, void *stream)
{
    ext->block_size = Stream_ReadByte(stream);
    ext->text_grid_left = ImageStream_ReadUInt16LE(stream);
    ext->text_grid_top = ImageStream_ReadUInt16LE(stream);
    ext->text_grid_width = ImageStream_ReadUInt16LE(stream);
    ext->text_grid_height = ImageStream_ReadUInt16LE(stream);
    ext->cell_width = Stream_ReadByte(stream);
    ext->cell_height = Stream_ReadByte(stream);
    ext->fg_color_index = Stream_ReadByte(stream);
    ext->bg_color_index = Stream_ReadByte(stream);

    int res = Gif_SkipSubblocks(stream);
    if (res == 0) {
        return 1;
    }

    ext->term = 0;
    return -(int)(Stream_CheckError(stream) != 0);
}
RE_REPLACE(0x00539790, Gif_ReadPlainTextExtension, "image/Gif.cpp");

// 0x00539840: Reads Application Extension and skips its sub-blocks.
int __cdecl Gif_ReadApplicationExtension(GifApplicationExtension *ext, void *stream)
{
    ext->block_size = Stream_ReadByte(stream);
    for (int i = 0; i < 8; ++i) {
        ext->app_id[i] = (char)Stream_ReadByte(stream);
    }
    for (int i = 0; i < 3; ++i) {
        ext->auth_code[i] = (char)Stream_ReadByte(stream);
    }

    int res = Gif_SkipSubblocks(stream);
    if (res == 0) {
        return 1;
    }

    ext->term = 0;
    return -(int)(Stream_CheckError(stream) != 0);
}
RE_REPLACE(0x00539840, Gif_ReadApplicationExtension, "image/Gif.cpp");

// 0x00539910: Reads single bit from GIF data stream (LSB first).
int __cdecl Gif_GetBit(void *stream)
{
    g_GifBitCount++;
    if (g_GifBitCount == 9) {
        void **vtable = *(void ***)stream;
        typedef int (__thiscall *ReadByteFn)(void *this_ptr);
        int b = ((ReadByteFn)vtable[0x1c / 4])(stream);
        if (b != -1) {
            typedef void (__fastcall *NotifyReadFn)(void *s, int n);
            RE_FUNC(NotifyReadFn, 0x004de290)(stream, 1);
        }
        g_GifByteIndex++;
        g_GifBitCount = 1;
        g_GifCurrentByte = (uint32_t)b;
        if (g_GifByteIndex == g_GifBlockLen) {
            g_GifBlockLen = (uint32_t)b + 1;
            b = ((ReadByteFn)vtable[0x1c / 4])(stream);
            if (b != -1) {
                typedef void (__fastcall *NotifyReadFn)(void *s, int n);
                RE_FUNC(NotifyReadFn, 0x004de290)(stream, 1);
            }
            g_GifCurrentByte = (uint32_t)b;
            g_GifByteIndex = 1;
        }
    }
    return (g_GifCurrentByte & (1 << (g_GifBitCount - 1))) ? 1 : 0;
}
RE_REPLACE(0x00539910, Gif_GetBit, "image/Gif.cpp");

// 0x005399c0: Reads variable-width bit code from stream (LSB first) and flushes stdout.
int __cdecl Gif_GetCode(int num_bits, void *stream)
{
    int code = 0;
    for (int i = 0; i < num_bits; ++i) {
        int bit = Gif_GetBit(stream);
        code += bit * (1 << i);
    }
    Strat_Fflush(Strat_Stdout);
    return code;
}
RE_REPLACE(0x005399c0, Gif_GetCode, "image/Gif.cpp");

// 0x00539a10: Main GIF loader.
// Loads a GIF file into allocated pixel and palette buffers, returning dimensions.
int __cdecl Gif_Load(const char *filename, uint8_t **out_pixels, uint8_t **out_palette,
                     uint32_t *out_width, uint32_t *out_height)
{
    void *stream = FileSystem_Open(filename, "rb", "C:\\strat\\strat\\image\\Gif.cpp", 293);
    if (!stream) {
        Strat_Fprintf(Strat_Stderr, "Cannot open file %s  \n", filename);
        return -2;
    }

    GifScreenHeader screen_hdr;
    Gif_ReadScreenDescriptor(&screen_hdr, stream);      // 0x00539a72: return value IGNORED (EAX not tested)
    if (Stream_CheckError(stream) != 0) {               // 0x00539a7e CALL [vtable+0x34] runs unconditionally
        Strat_Fprintf(Strat_Stderr, "Error reading header information!\n");
        FileSystem_Close(stream);
        return -3;
    }

    if (strncmp(screen_hdr.signature, "GIF", 3) != 0) {
        Strat_Fprintf(Strat_Stderr, "Error, %s is not a GIF file.\n", filename);
        FileSystem_Close(stream);
        return -4;
    }

    if (strncmp(screen_hdr.version, "87a", 3) != 0 && strncmp(screen_hdr.version, "89a", 3) != 0) {
        Strat_Fprintf(Strat_Stderr, "Error, must be either GIF87a or GIF89a file.\n");
        FileSystem_Close(stream);
        return -4;
    }

    int image_count = 0;
    while (true) {
        uint8_t block_type;
        while (true) {
            block_type = Stream_ReadByte(stream);
            if (block_type != '!') {
                break;
            }
            uint8_t ext_type = Stream_ReadByte(stream);
            switch (ext_type) {
            case 0x01: {
                GifPlainTextExtension ext;
                ext.introducer = '!';
                ext.label = ext_type;
                if (Gif_ReadPlainTextExtension(&ext, stream) != 0) {
                    Strat_Fprintf(Strat_Stderr, "Error reading text information.\n");
                }
                break;
            }
            case 0xF9: {
                Stream_Seek(stream, 6, 1 /* SEEK_CUR */);
                break;
            }
            case 0xFE: {
                Gif_SkipSubblocks(stream);
                break;
            }
            case 0xFF: {
                GifApplicationExtension ext;
                ext.introducer = '!';
                ext.label = ext_type;
                if (Gif_ReadApplicationExtension(&ext, stream) != 0) {
                    Strat_Fprintf(Strat_Stderr, "Error reading application information\n");
                }
                break;
            }
            default:
                break;
            }
        }

        if (block_type != ',') {
            if (block_type != ';') {
                Strat_Fprintf(Strat_Stderr, "Error, unrecognized data in .gif file.\n");
                Strat_Fprintf(Strat_Stderr, "     %02x\n", (uint32_t)block_type);
                FileSystem_Close(stream);
                return -1;
            }
            FileSystem_Close(stream);
            if (image_count == 0) {
                Strat_Fprintf(Strat_Stderr, "No gif image read\n");
                return -3;
            }
            return 0;
        }

        GifImageDescriptor img_desc;
        img_desc.separator = ',';
        if (Gif_ReadImageDescriptor(&img_desc, stream) == -1) {
            Strat_Fprintf(Strat_Stderr, "Error reading Image Descriptor information\n");
        }

        image_count++;
        *out_width = (uint32_t)img_desc.width;
        *out_height = (uint32_t)img_desc.height;

        uint32_t palette_size = 0;
        if (img_desc.flags & 0x80) {
            palette_size = 1 << ((img_desc.flags & 7) + 1);
            *out_palette = (uint8_t *)Mem_Alloc(0x30c);
            if (!*out_palette) {
                Strat_Fprintf(Strat_Stderr, "Memory allocation error");
                FileSystem_Close(stream);
                return 8;
            }
            for (uint32_t i = 0; i < palette_size; ++i) {
                (*out_palette)[i * 3 + 0] = img_desc.local_palette[i * 3 + 0];
                (*out_palette)[i * 3 + 1] = img_desc.local_palette[i * 3 + 1];
                (*out_palette)[i * 3 + 2] = img_desc.local_palette[i * 3 + 2];
            }
        } else {
            if ((screen_hdr.packed & 0x80) == 0) {
                Strat_Fprintf(Strat_Stderr, "Error, no palette information available.\n");
                FileSystem_Close(stream);
                return -10; // 0xfffffff6
            }
            palette_size = 1 << ((screen_hdr.packed & 7) + 1);
            *out_palette = (uint8_t *)Mem_Alloc(0x30c);
            if (!*out_palette) {
                Strat_Fprintf(Strat_Stderr, "Memory allocation error");
                FileSystem_Close(stream);
                return 8;
            }
            for (uint32_t i = 0; i < palette_size; ++i) {
                (*out_palette)[i * 3 + 0] = screen_hdr.palette[i * 3 + 0];
                (*out_palette)[i * 3 + 1] = screen_hdr.palette[i * 3 + 1];
                (*out_palette)[i * 3 + 2] = screen_hdr.palette[i * 3 + 2];
            }
        }

        uint32_t total_pixels = *out_width * *out_height;
        *out_pixels = (uint8_t *)Mem_Alloc(total_pixels + 0x100);
        if (!*out_pixels) {
            Strat_Fprintf(Strat_Stderr, "Memory allocation error");
            FileSystem_Close(stream);
            return 8;
        }

        memset(g_GifPixelStack, 0, 0x200 * 4 + 2);
        memset(g_GifPrefixTable, 0, 0x800 * 4);
        memset(g_GifSuffixTable, 0, 0x800 * 4);

        uint8_t min_code_size = Stream_ReadByte(stream);
        int clear_code = 1 << min_code_size;
        int end_code = clear_code + 1;
        int initial_code_size = min_code_size + 1;
        int curr_code_size = initial_code_size;
        int max_code = 1 << curr_code_size;
        int next_code = clear_code + 2;
        int palette_mask = (int)palette_size - 1;

        g_GifByteIndex = 0;
        g_GifBitCount = 8;
        uint8_t first_block_len = Stream_ReadByte(stream);
        g_GifBlockLen = (uint32_t)first_block_len + 1;

        int old_code = 0;
        int first_char = 0;
        uint8_t *dst = *out_pixels;

        while (true) {
            int code = Gif_GetCode(curr_code_size, stream);
            if (code == end_code) {
                break;
            }

            if (code == clear_code) {
                next_code = clear_code + 2;
                curr_code_size = initial_code_size;
                max_code = 1 << initial_code_size;
                code = Gif_GetCode(initial_code_size, stream);
                first_char = code & palette_mask;
                *dst++ = (uint8_t)first_char;
                old_code = code;
                if (code == end_code) {
                    break;
                }
                continue;
            }

            int in_code = code;
            int stack_idx = 0;

            if (code >= next_code) {
                g_GifPixelStack[0] = (uint16_t)first_char;
                stack_idx = 1;
                code = old_code;
            }

            while (code > palette_mask) {
                g_GifPixelStack[stack_idx++] = g_GifSuffixTable[code];
                code = (int16_t)g_GifPrefixTable[code];
            }

            first_char = code & palette_mask;
            g_GifPixelStack[stack_idx++] = (uint16_t)first_char;

            while (stack_idx > 0) {
                *dst++ = (uint8_t)g_GifPixelStack[--stack_idx];
            }

            g_GifPrefixTable[next_code] = (uint16_t)old_code;
            g_GifSuffixTable[next_code] = (uint16_t)first_char;
            next_code++;
            old_code = in_code;

            if (next_code >= max_code && curr_code_size < 12) {
                curr_code_size++;
                max_code <<= 1;
            }
        }

        Stream_ReadByte(stream);

        if (img_desc.flags & 0x40) {
            uint32_t width = *out_width;
            uint32_t height = *out_height;
            uint32_t total = width * height;
            uint8_t *temp = (uint8_t *)Mem_Alloc(total + 0x100);
            if (!temp) {
                Strat_Fprintf(Strat_Stderr, "Memory allocation error");
                FileSystem_Close(stream);
                return 8;
            }
            memcpy(temp, *out_pixels, total);

            uint32_t src_offset = 0;
            // Pass 1: lines 0, 8, 16, ...
            for (uint32_t y = 0; y < height; y += 8) {
                for (uint32_t x = 0; x < width; ++x) {
                    (*out_pixels)[y * width + x] = temp[src_offset++];
                }
            }
            // Pass 2: lines 4, 12, 20, ...
            for (uint32_t y = 4; y < height; y += 8) {
                for (uint32_t x = 0; x < width; ++x) {
                    (*out_pixels)[y * width + x] = temp[src_offset++];
                }
            }
            // Pass 3: lines 2, 6, 10, ...
            for (uint32_t y = 2; y < height; y += 4) {
                for (uint32_t x = 0; x < width; ++x) {
                    (*out_pixels)[y * width + x] = temp[src_offset++];
                }
            }
            // Pass 4: lines 1, 3, 5, ...
            for (uint32_t y = 1; y < height; y += 2) {
                for (uint32_t x = 0; x < width; ++x) {
                    (*out_pixels)[y * width + x] = temp[src_offset++];
                }
            }
            Mem_Free(temp);
        }
    }
}
RE_REPLACE(0x00539a10, Gif_Load, "image/Gif.cpp");
