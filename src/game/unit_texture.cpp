// Rebuilt from strat.exe v1.00: embedded-texture stream helpers used while loading unit
// (.unt) files. Packet: decomp/aistudio_chunks/rebuild_packets/M059_explore_world_init.txt.
// All asm in this file was read from that packet this session.
//
// Rebuilt here:
//   0x004c93a0 UnitFile_SkipTextureFrames
//   0x004c9490 UnitFile_LoadTextureFrame8
//   0x004c96b0 UnitFile_LoadTextureFrame16   (calls Palette_Convert24To16 at 0x004c9a60)
//
// The stream object (ECX) has a vtable with Seek at +0x10 (offset, origin) and Read at
// +0x20 (dest, elemSize, count), called C++-style (ECX = this, callee pops; the original
// returns the item count, ignored at these call sites). VFS_NotifyRead (0x004de290, thiscall
// on the stream) runs after every Read, exactly like the original call sites.
#include "unit_texture.h"
#include "../data/globals.h"
#include "strat.h"
#include <string.h>

namespace {

// CRT inside strat.exe (cdecl): free = 0x00523220 (call sites 0x004c965f / 0x004c98fa).

// g_pDDPalette_574984 (globals.h, D4): the DirectDraw palette OBJECT (created by
// CreatePalette writing through PUSH 0x00574984 at 0x004212e9/0x00421359) - passed
// straight to the surface's SetPalette-style slot +0x7c (MOV ECX,[0x00574984] at
// 0x004c9676), not a pixel array.

void **VT(void *o) { return *(void ***)o; }
void ComRelease(void *o)
{
    typedef unsigned long(__stdcall *Fn)(void *);
    ((Fn)(*(void ***)o)[2])(o);
}

// Stream members: Seek vtable index 4 (0x10/4), Read vtable index 8 (0x20/4).
typedef int(__attribute__((thiscall)) *StreamSeekFn)(void *self, int offset, int origin);
typedef int(__attribute__((thiscall)) *StreamReadFn)(void *self, void *dest, int elemSize,
                                                     int count);
void StreamSeek(void *stream, int offset, int origin)
{
    ((StreamSeekFn)VT(stream)[0x10 / 4])(stream, offset, origin);
}
int g_lastStreamRead;
void StreamRead(void *stream, void *dest, int elemSize, int count)
{
    g_lastStreamRead = ((StreamReadFn)VT(stream)[0x20 / 4])(stream, dest, elemSize, count);
}

// VFS_NotifyRead(stream) - thiscall, ECX = stream; hooked RE_BUILD address, original code
// when hooks are off. Called after each Read in 0x004c93a0/0x004c9490/0x004c96b0 asm.
// 0x004de290 VFS_NotifyRead is __fastcall(ECX = stream, EDX = items read): the original
// moves the Read result straight into EDX (0x004c94b6 MOV EDX,EAX; MOV ECX,ESI; CALL
// 0x004de290) and the listeners get it as their count. Declared thiscall(stream) until
// 2026-11-08, so EDX was whatever the compiler left there (W11 mission-load corruption).
typedef void(__attribute__((fastcall)) *NotifyReadFn)(void *self, int count);
inline void StreamNotifyRead(void *stream)
{
    RE_FUNC(NotifyReadFn, 0x004de290)(stream, g_lastStreamRead);
}


// 0x004c9a60 Palette_Convert24To16 (rebuilt in src/game/texture_asset.cpp; via the VA so it
// works with and without hooks). fastcall(ECX = 768-byte RGB src, EDX = 256 ushort dst).
typedef void(__attribute__((fastcall)) *PalCvtFn)(const unsigned char *, unsigned short *);
#define Palette_Convert24To16 RE_FUNC(PalCvtFn, 0x004c9a60)

// IDirectDraw::CreateSurface: vtable index 6 (+0x18), C-style stdcall (this, &desc, &out, 0).
#define DD_CreateSurface(dd, desc, out)                                                    \
    ((unsigned long(__stdcall *)(void *, void *, void **, void *))VT(dd)[0x18 / 4])(dd,     \
                                                                                    desc, out, 0)
// QI for the surface-side interface (g_iid_53b7f0, same GUID as 0x004c9930).
const void *const s_iidSurf = g_iid_53b7f0;
// Interface calls made on the QI'ed object 'a' in these loaders:
//   vtable +0x64 (index 25): a(0, &desc2, 0) - fills desc2 with pitch (+0x10) and buffer (+0x24)
//   vtable +0x80 (index 32): a(0)            - unlock/commit
//   vtable +0x7c (index 31): a(palette)      - set palette (8-bit path only)
// Slots are reproduced by index, not by name: the interface behind IID@0x0053b7f0 is not
// otherwise identified in this session's asm.

} // anonymous namespace

// ============================================================================
// 0x004c93a0: thiscall(ECX = stream), RET 0.
// Reads a frame count (WORD), then per frame: two WORD fields (a,b; slots zeroed before each
// read), Seek(b*a), re-read a, re-read b, Seek(0x300), Seek(b*a). Every Read is followed by
// VFS_NotifyRead. No surfaces are created: this is the skip path for frames we don't use.
// ============================================================================
void __attribute__((thiscall)) UnitFile_SkipTextureFrames(void *stream)
{
    int cnt = 0;
    StreamRead(stream, &cnt, 2, 1);
    StreamNotifyRead(stream);
    for (int i = 0; i < cnt; i++) { // bound re-read from the same local every iteration
        int a = 0, b = 0;
        StreamRead(stream, &a, 2, 1); // first field (a)
        StreamNotifyRead(stream);
        StreamRead(stream, &b, 2, 1); // second field (b)
        StreamNotifyRead(stream);
        StreamSeek(stream, b * a, 1);
        a = 0;
        b = 0;
        StreamRead(stream, &a, 2, 1);
        StreamNotifyRead(stream);
        StreamRead(stream, &b, 2, 1);
        StreamNotifyRead(stream);
        StreamSeek(stream, 0x300, 1);
        StreamSeek(stream, b * a, 1);
    }
}

// ============================================================================
// 0x004c9490: fastcall(ECX = stream, EDX = pW, stack: pH, unused), RET 8. RETURNS the QI'ed
// interface 'a' on success (0x004c9689 MOV EAX,[ESP+0x10]; the JZ at 0x004c968d skips the
// Release+XOR at 0x004c968f-95) and 0 on every failure path; caller 0x004c9b10 stores EAX
// into entry[0] at 0x004c9cf9.
// Reads w (*pW) and h (*pH) as WORDs, mallocs w*h, reads the 8-bit texels, seeks past the
// palette (0x300) and a w*h skip, creates a video surface (0x6c desc at 0x004c956d LEA:
// flags 0x1007, h at d2 (0x004c9576), w at d3 (0x004c957e), d19=0x60 (0x004c95aa),
// d21=8 (0x004c95b2, desc+0x54 - the old d23 note was wrong), d26=0x1800 (0x004c959f)),
// QIs it (IID@0x0053b7f0), releases the raw surface, locks it via slot-25 with 5 stack
// values (0x004c95fe-0x004c9616: a,0,&desc2,0,0; desc2: d0=0x6c, pitch at d4, buffer at
// d9), copies the texels row by row (skip inner rows when <=0), frees the texel buffer,
// slot-32 commit and slot-31 SetPalette([0x00574984] = g_pDDPalette_574984, 0x004c9676).
// SetPalette failure releases 'a' and returns 0; success keeps the reference and returns
// 'a' (original leak, reproduced). Any earlier failure releases only what the asm releases.
// ============================================================================
void *__attribute__((fastcall)) UnitFile_LoadTextureFrame8(void *stream, int *pW, int *pH,
                                                           int unused)
{
    (void)unused;
    unsigned desc[27], desc2[27];
    *pW = 0;
    *pH = 0;

    StreamRead(stream, pW, 2, 1); // w (slot pre-zeroed via *pW = 0)
    StreamNotifyRead(stream);
    StreamRead(stream, pH, 2, 1); // h
    StreamNotifyRead(stream);

    unsigned char *buf = (unsigned char *)Mem_Alloc((unsigned)(*pW * *pH));
    if (!buf)
        return 0; // 0x004c94e9 JZ -> 0x004c9695 XOR EAX,EAX
    StreamRead(stream, buf, *pW * *pH, 1);
    StreamNotifyRead(stream);

    int la = 0, lb = 0;
    StreamRead(stream, &la, 2, 1);
    StreamNotifyRead(stream);
    StreamRead(stream, &lb, 2, 1);
    StreamNotifyRead(stream);
    StreamSeek(stream, 0x300, 1); // skip the 8-bit palette
    StreamSeek(stream, lb * la, 1);

    memset(desc, 0, sizeof(desc));
    desc[0] = 0x6c;
    desc[1] = 0x1007;
    desc[2] = (unsigned)*pH;   // 0x004c9576 (EDX = [EBX] at 0x004c9564)
    desc[3] = (unsigned)*pW;   // 0x004c957e (EAX = [EBP] at 0x004c9573)
    desc[19] = 0x60;  // +0x4c (0x004c95aa)
    desc[21] = 8;     // +0x54 (0x004c95b2 MOV [ESP+0x80],0x8; desc base = [ESP+0x24] at 0x004c956d)
    desc[26] = 0x1800; // +0x68 (0x004c959f)
    void *surf = 0;
    void *dd = g_pSfcFactory_5fe224;
    if (DD_CreateSurface(dd, desc, &surf) != 0) // 0x004c95c1 failure -> return 0 (buf leaked)
        return 0;

    void *a = 0;
    unsigned long hrQI = ((unsigned long(__stdcall *)(void *, const void *, void **))VT(surf)[0])(
        surf, s_iidSurf, &a);
    ComRelease(surf);
    if (hrQI != 0)
        return 0; // 0x004c95eb TEST EDI,EDI; JNZ 0x004c9695

    memset(desc2, 0, sizeof(desc2));
    desc2[0] = 0x6c;
    // Lock: 5 stack values (a, 0, &desc2, 0, 0) pushed at 0x004c95fe-0x004c9615, CALL
    // [EDX+0x64] at 0x004c9616 (stdcall pops 20 bytes).
    if (((unsigned long(__stdcall *)(void *, void *, void *, unsigned, void *))VT(a)[0x64 / 4])(
            a, 0, desc2, 0, 0) != 0) {
        ComRelease(a); // 0x004c961d only path that releases 'a' here
        return 0;
    }

    const unsigned char *src = buf;
    for (int r = 0; r < *pH; r++) {
        unsigned char *dst = (unsigned char *)(uintptr_t)desc2[9] + (unsigned)r * desc2[4];
        for (int c = 0; c < *pW; c++)
            dst[c] = *src++;
    }

    crt_free(buf);
    // Slot +0x80(a, 0) then +0x7c(a, [0x00574984]); SetPalette failure releases 'a' and
    // returns 0 (0x004c968f-95: CALL [EDX+0x8], XOR EAX,EAX); the success branch skips both
    // (TEST/JZ at 0x004c9687-8d) and returns 'a' - EAX = [ESP+0x10] loaded at 0x004c9689.
    ((unsigned long(__stdcall *)(void *, int))VT(a)[0x80 / 4])(a, 0);
    if (((unsigned long(__stdcall *)(void *, void *))VT(a)[0x7c / 4])(
            a, g_pDDPalette_574984) != 0) {
        ComRelease(a);
        return 0;
    }
    return a;
}

// ============================================================================
// 0x004c96b0: fastcall(ECX = stream, EDX = pW, stack: pH, colorkey0), RET 8.
// Skips one embedded frame (two WORDs + b*a seek), then reads w,h; mallocs w*h+0x300 and
// reads the 768-byte palette followed by the 8-bit texels into the SAME buffer (the palette
// area is consumed by Palette_Convert24To16 first). colorkey0 != 0 forces palette16[0] = 0.
// Creates the surface from the 16-bit template at 0x00574ad0 (8 dwords into desc d18..d25),
// QIs + releases the raw surface, locks via slot 25, converts each texel byte through
// palette16, frees the buffer, commits via slot 32. Returns the QI'ed interface 'a' (not
// released) on success, 0 on any failure (buffer leaked on the early returns, as original).
// ============================================================================
void *__attribute__((fastcall)) UnitFile_LoadTextureFrame16(void *stream, int *pW, int *pH,
                                                            int colorkey0)
{
    unsigned desc[27], desc2[27];
    unsigned short pal16[256];

    int f1 = 0, f2 = 0; // skipped frame header (0x004c96c4-0x004c970a)
    StreamRead(stream, &f1, 2, 1);
    StreamNotifyRead(stream);
    StreamRead(stream, &f2, 2, 1);
    StreamNotifyRead(stream);
    StreamSeek(stream, f2 * f1, 1);

    *pW = 0;
    *pH = 0;
    StreamRead(stream, pW, 2, 1);
    StreamNotifyRead(stream);
    StreamRead(stream, pH, 2, 1);
    StreamNotifyRead(stream);

    unsigned px = (unsigned)(*pW * *pH);
    unsigned char *buf = (unsigned char *)Mem_Alloc(px + 0x300);
    if (!buf)
        return 0;

    StreamRead(stream, buf, 1, 0x300); // RGB palette at buf[0..0x2ff]
    StreamNotifyRead(stream);
    Palette_Convert24To16(buf, pal16);
    if (colorkey0)
        pal16[0] = 0;
    StreamRead(stream, buf, (int)px, 1); // pixels overwrite the palette area (already used)
    StreamNotifyRead(stream);

    memset(desc, 0, sizeof(desc));
    desc[0] = 0x6c;
    desc[1] = 0x1007;
    desc[2] = (unsigned)*pH;
    desc[3] = (unsigned)*pW;
    memcpy(&desc[18], g_SurfaceCapsBlock_574ad0, 8 * sizeof(unsigned)); // +0x48
    desc[26] = 0x1800;
    void *surf = 0;
    void *dd = g_pSfcFactory_5fe224;
    if (DD_CreateSurface(dd, desc, &surf) != 0)
        return 0;

    void *a = 0;
    unsigned long hrQI = ((unsigned long(__stdcall *)(void *, const void *, void **))VT(surf)[0])(
        surf, s_iidSurf, &a);
    ComRelease(surf);
    if (hrQI != 0)
        return 0;

    memset(desc2, 0, sizeof(desc2));
    desc2[0] = 0x6c;
    // Lock: 5 stack values (a, 0, &desc2, 0, 0) pushed at 0x004c9870-0x004c988b, CALL
    // [EDX+0x64] at 0x004c988c (stdcall pops 20 bytes).
    if (((unsigned long(__stdcall *)(void *, void *, void *, unsigned, void *))VT(a)[0x64 / 4])(
            a, 0, desc2, 0, 0) != 0) {
        ComRelease(a); // 0x004c9893 only release path
        return 0;
    }

    const unsigned char *src = buf;
    for (int r = 0; r < *pH; r++) {
        unsigned short *dst = (unsigned short *)((unsigned char *)(uintptr_t)desc2[9] +
                                                 (unsigned)r * desc2[4]);
        for (int c = 0; c < *pW * 2; c += 2) // one ushort per source byte
            dst[c / 2] = pal16[*src++];
    }

    crt_free(buf);
    ((unsigned long(__stdcall *)(void *, int))VT(a)[0x80 / 4])(a, 0);
    return a; // 0x004c9911: MOV EAX,[ESP+0x10] - the interface, reference kept
}

// ============================================================================
// Registration. Signatures are the exact first bytes of original/strat.exe (Section A of the
// packet; 5 bytes, matching the patch length).
// ============================================================================
RE_REPLACE_SIG(0x004c93a0, UnitFile_SkipTextureFrames, "asource/explore_world.cpp", "83ec0c5356");
RE_REPLACE_SIG(0x004c9490, UnitFile_LoadTextureFrame8, "asource/explore_world.cpp", "81ec800000");
RE_REPLACE_SIG(0x004c96b0, UnitFile_LoadTextureFrame16, "asource/explore_world.cpp", "81ec800200");
