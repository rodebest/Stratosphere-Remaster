// Rebuilt from strat.exe v1.00: .unt material chunk + embedded-texture-asset loaders.
// Packet: decomp/aistudio_chunks/rebuild_packets/M059_explore_world_init.txt (M059 chunk 4).
// Addresses cited below were read from decomp/strat_all.asm (258883..259492,
// 260223..260623) this session; every [ESP+disp] was re-derived at the instruction,
// because the original interleaves pushes with local writes.
//
// Rebuilt here:
//   0x004c8c20 UnitFile_LoadMaterial      ('MT' chunk -> material list 0x005bdd78)
//   0x004c9b10 UnitFile_LoadTextureAsset  (multi-frame embedded texture -> asset object)
//
// Objects (from the stores/loads cited below):
//   material node (0x14): {0: chunk name (heap str, owned), 4: texture asset/node ptr,
//       8: texture2 iface, 0xc: IDirect3DMaterial*, 0x10: next}; head 0x005bdd78.
//   texture asset (0x10): {0: name ptr, 4: frame count (= success count on return,
//       0x004c9f30), 8: entry base, 0xc: next}. entry base = new block + 4: header dword
//       at [base-4] = count (full DWORD here, 0x004c9bcf), 12-byte entries
//       {0: surf, 4: tex, 8: D3DTEXTUREHANDLE}. Insertion at 0x005bdd7c is done by the
//       caller (0x004c9121..0x004c912e), NOT here.
//   0x00574ad0: 8-dword caps block copied into the upload desc (0x004c9d9a REP MOVSD);
//   0x00574b10: hardware-TnL flag (0x004c8f5d); 0x005fdc74: vidmem-upgrade flag
//   (0x004c9d41); 0x00574b44: 16-bit-texture-path flag; 0x005fd488/0x005fd48c: device
//   and D3D use-zone; 0x00574984: global RGB24 palette pointer (guard 0x004c9b33).
//
// Faithful bugs / quirks (NOT fixed):
//   - 'NT' (0x004c8fcd JZ 0x004c9273) jumps straight to node creation: node[4] = EBP = 0;
//     the embedded-name read at 0x004c8fd5 never happens.
//   - duplicate-material path reads 12 bytes but seeks 0x2c (0x004c8c67 / 0x004c8c7b).
//   - found-branch first frame-descriptor seek is b*a (0x004c90a0 IMUL EAX,[ESP+0x18]),
//     the last one b*cnt (0x004c90f1, medium confidence: not re-seen this session);
//     (the 0x004c9194 skip branch ends with a*b too: 0x004c9245/0x004c924b, re-read 2026-11-08).
//   - 0x004c8c20 returns raw EAX (ftol/callee leftovers), never a clean status.
//   - 0x004c9b10: UploadToVid failure releases tex+surf but leaves the entry slots
//     pointing at the released interfaces (0x004c9dd1 / 0x004c9ddd); the interface QI'd
//     from the surface at 0x004c9e12 lands only in the dead local [E'+0x30] - leaked.
//   - the FSTP pairing of the color copies at 0x004c8f25..0x004c8f59 is dead code in
//     practice (all six slots rewritten or unused); flagged medium confidence.
#include "unit_texture2.h"
#include "unit_texture.h"
#include "../data/globals.h"
#include "dx_raw.h" // SurfDesc (HC3)
#include "strat.h"
#include "x87.h" // H3 2026-11-14: x87_ftol for Ftol255 (CALL __ftol 0x005283d0 truncates)
#include <string.h>

namespace {

// CRT inside strat.exe: new 0x00523420 (0x004c9b4c, 0x004c9bbd), free 0x00523220
// (0x004c9025), __ftol 0x005283d0 (ST(0) -> EAX truncation).
// H1: the old `void *(*const crt_new)(unsigned)` variable is dropped; the call sites
// below use the Mem_Alloc macro (strat.h:30, 0x00523420).

void **VT(void *o) { return *(void ***)o; }
// FLD float / FMUL [0x0053d1a0] (255.0f) / CALL __ftol 0x005283d0 / store AL. The x87
// product is extended precision and __ftol truncates; calling crt_ftol() from C left
// the x87 stack empty (the product was dead), so every material colour came out 0.
// H3 2026-11-14 (x87expr 0x004c8c20): the six `slot * g_0053d1a0:float` values left on the
// x87 stack are exactly the CALL 0x005283d0 sites (0x004c8c88/8c9c/8cb0 and
// 0x004c8e72/8e86/8e9a) - nothing is spilled to a dword in between. The bare (int) cast
// FISTs with the CURRENT control word (nearest-even, see x87.h), so a colour of 0.5 came
// out 128 here where the original's truncating __ftol gives 127. x87_ftol does the
// FSTCW/OR AH,0x0c/FLDCW dance and matches.
inline unsigned char Ftol255(float x) { return (unsigned char)x87_ftol((ld)x * k_Scale255); }
void ComRelease(void *o) // vtable +8 (0x004c9d31 etc.)
{
    typedef unsigned long(__stdcall *Fn)(void *);
    ((Fn)VT(o)[8 / 4])(o);
}

// Stream object vtable (thiscall, callee pops): Seek +0x10 (offset, origin),
// Read +0x20 (dest, elemSize, count). VFS_NotifyRead 0x004de290 follows EVERY Read
// (0x004c8fc0, 0x004c9051, 0x004c9080, 0x004c9ba0 ...).
void StreamSeek(void *stream, int offset, int origin)
{
    typedef int(__attribute__((thiscall)) *Fn)(void *, int, int);
    ((Fn)VT(stream)[0x10 / 4])(stream, offset, origin);
}
// 0x004de290 VFS_NotifyRead is __fastcall(ECX = stream, EDX = items read): the original
// moves the Read result straight into EDX (0x004c94b6 MOV EDX,EAX; MOV ECX,ESI; CALL
// 0x004de290) and the listeners get it as their count. Declared thiscall(stream) until
// 2026-11-08, so EDX was whatever the compiler left there (W11 mission-load corruption).
int g_lastStreamRead; // EAX of the latest StreamRead in this TU
typedef void(__attribute__((fastcall)) *NotifyReadFn)(void *self, int count);
inline void StreamNotifyRead(void *stream)
{
    RE_FUNC(NotifyReadFn, 0x004de290)(stream, g_lastStreamRead);
}
void StreamRead(void *stream, void *dest, int elemSize, int count)
{
    typedef int(__attribute__((thiscall)) *Fn)(void *, void *, int, int);
    g_lastStreamRead = ((Fn)VT(stream)[0x20 / 4])(stream, dest, elemSize, count);
}

// 0x00409c10 VFile_ReadWithProgressCallback: fastcall(ECX = dest, EDX = elemSize) +
// stack (count, stream), RET 8 (call sites 0x004c9091/0x004c90bd/0x004c90ce carry no
// following ADD ESP). It performs the Read and the NotifyRead itself.
typedef int(__attribute__((fastcall)) *VReadCbFn)(void *dest, int elemSize, int count,
                                                  void *stream);
#define VReadCb RE_FUNC(VReadCbFn, 0x00409c10)

// Globals (D4: all in src/data/globals.h now; the site notes stay here):
// g_pDDPalette_574984 = the created DirectDraw palette slot - the ASM at 0x004212e9/
//   0x00421359 PUSHes 0x00574984 as the CreatePalette out-parameter and calls through
//   [0x00574984]'s vtable at 0x0042138b..; the old "g_PaletteRGB24Ptr" name only ever
//   guarded it (0x004c9b33 CMP [0x00574984],EDI).
// g_HardwareTnL (0x004c8f5d CMP), g_IsSoftwareRenderer_5fdc74 = the vidmem-upgrade
//   read (0x004c9d41 CMP), g_bWindowedMode_574b44 = the 16-bit-texture-path read,
//   g_EmbedDegrade1/2 (0x004c8fdc load / 0x004c8ffd CMP), g_pMaterialAssetList_5bdd78
//   (0x004c9328 store), g_pTextureAssetList_5bdd7c (0x004c9009 load),
//   g_pD3DContext_5fd488, g_pD3DDevice_5fd48c (0x004c9e25 load), g_MatR/G/B,
//   k_Scale255/k_Inv255 (0x0053d1a0 = 255.0f, 0x0053d1a4 = 1/255.0f, Ghidra reads),
//   g_iidTex2_53b8c0 (IID as PUSH imm32, 0x004c9d1c), g_SurfaceCapsBlock_574ad0
//   (8-dword caps block, REP MOVSD 0x004c9d9a) and the current-material state rings
//   g_CurMatTex/Handle/Flag 0..2 (0x005be0c8..0x005be0f0).

// 0x004c9930 TextureEntry_UploadToVideoMemory (texture_asset.cpp, RE_REPLACE):
// fastcall ECX = &entry.surf, EDX = &entry.tex, 0x6c-byte desc by value on the stack,
// RET 0x6c (0x004c9d9f SUB ESP,0x6c + 0x004c9dba CALL - callee pops the desc only).
// SurfDesc (0x6c): ONE definition in src/game/dx_raw.h (HC3).
typedef int(__attribute__((fastcall)) *UpgradeFn)(void *surfSlot, void *texSlot, SurfDesc desc);
#define UploadToVid RE_FUNC(UpgradeFn, 0x004c9930)

// 0x004c93a0 UnitFile_SkipTextureFrames (unit_texture.cpp): thiscall ECX = stream, RET 0
// (0x004c8cef MOV ECX,ESI / CALL).
typedef void(__attribute__((thiscall)) *SkipFramesFn)(void *stream);

// 0x004d4480 stream read null-terminated string: fastcall(ECX = stream) -> heap char*.
// 0x004d43c0 material-find / 0x004d4420 texture-find:
// fastcall(ECX = name, EDX = list head) -> node or 0.
typedef char *(*__attribute__((fastcall)) ReadNameFn)(void *stream);
typedef void *(*__attribute__((fastcall)) FindFn)(char *name, void *list);

} // anonymous namespace

// ============================================================================
// 0x004c8c20 'MT' material chunk. fastcall(ECX = stream, EDX = caller out slot
// (saved [E+0x14], only TESTed at 0x004c8ff3)); stack (argA, colorKey, argC),
// RET 0xc. The prologue is SUB ESP,0x7c (0x004c8c20) then PUSH EBX,EBP,ESI,EDI;
// frame base E = final ESP, so [E+0x90] etc. reach the stack args (0x004c8f65
// MOV EAX,[ESP+0x90] with ESP=E) and locals run from [E+0x14].
// Registers the node at 0x005bdd78 (0x004c9328) and rotates the current-material
// state globals 0x005be0c8..0x005be0f0 (0x004c9336..0x004c9387).
// ============================================================================
void __attribute__((fastcall)) UnitFile_LoadMaterial(void *stream, void *outMatSlot,
                                                     void *argA, void *colorKey, void *argC)
{
    unsigned desc[20];  // [E+0x3c..E+0x8b]: zeroed by STOSD x20 (0x004c8cfe..0x004c8d0b)
    unsigned l24 = 0;   // [E+0x24]: 15th 4-byte read; TESTed at 0x004c8fed
    unsigned l2c = 0;   // [E+0x2c]: 14th 4-byte read; never read afterwards
    unsigned mode;      // [E+0x18] / [E+0x1c]: 2-byte chunk tags
    float color[3];     // duplicate-path: Read(&[E+0x30], 3, 4) - consumed as FLOATS (FLD 0x004c8c7e)
    char *name;
    void *texVal;       // EBP: 0 / name / found node / new asset - becomes node[1] (0x004c92a1)
    // desc[18] = [E+0x84] D3DMATERIAL.hTexture: [[node+8]+8] (found 0x004c902a/9036, new 0x004c9142/9145)
    // desc[19] = [E+0x88] D3DMATERIAL.dwRampSize: 1 or argA (0x004c8f6c..0x004c8f77)
                        // (both live inside the 0x50-byte material SetMaterial gets; 0x004c9387 stores the node ESI)
    int cnt = 0, a, b, i;

    name = RE_FUNC(ReadNameFn, 0x004d4480)(stream); // 0x004c8c2e; saved [E+0x28] (0x004c8c40)
    if (RE_FUNC(FindFn, 0x004d43c0)(name, g_pMaterialAssetList_5bdd78)) { // 0x004c8c43 material find
        // Duplicate material (0x004c8c51..0x004c8cef): free the fresh name (0x004c8c52,
        // PUSH EDI), skip this chunk. BUG KEPT: 12 bytes read, 0x2c seeked.
        crt_free(name);
        StreamRead(stream, color, 3, 4); // 0x004c8c67 Read(&[E+0x30], elem 3, 4)
        StreamNotifyRead(stream);
        StreamSeek(stream, 0x2c, 1); // 0x004c8c7b (BUG: should be 12)
        g_MatR = Ftol255(color[0]); // FLD [ESP+0x30] 0x004c8c7e: the stream holds FLOATS; 0x004c8c8d store, ftol 0x004c8c88
        g_MatG = Ftol255(color[1]); // 0x004c8c97 store
        g_MatB = Ftol255(color[2]); // 0x004c8cab store
        mode = 0;                           // 0x004c8cc6 (dest [E+0x18])
        VReadCb(&mode, 2, 1, stream);       // 0x004c8cca
        if (mode != 0x4454)                 // 'DT'
            return;
        crt_free(RE_FUNC(ReadNameFn, 0x004d4480)(stream)); // 0x004c8cd4..0x004c8ce2
        RE_FUNC(SkipFramesFn, 0x004c93a0)(stream); // 0x004c8cef
        return;
    }

    // ---- material not found: read its definition (0x004c8d05..) ----
    memset(desc, 0, sizeof(desc));
    desc[0] = 0x50; // D3DMATERIAL.dwSize: 0x004c8d1c MOV [ESP+0x48],0x50 at ESP=E-0xc
                    // (three pushes in flight) -> [E+0x3c]. No Read touches it.
    // Twelve single-dword reads (0x004c8d24..0x004c8e2c), each +NotifyRead, then the two
    // tail reads 0x004c8e44 -> [E+0x2c], 0x004c8e5c -> [E+0x24]. Only the FIRST LEA runs
    // after its PUSH EDI (0x004c8d12 PUSH, 0x004c8d13 LEA [ESP+0x54] at ESP=E-4 ->
    // [E+0x50]); every later LEA precedes its PUSH (e.g. 0x004c8d32 LEA [ESP+0x54] at
    // ESP=E -> [E+0x54]). Destinations: E+0x50,54,58,5c (ambient), 40,44,48,4c (diffuse),
    // 60,64,68,6c (specular) = desc slots 5,6,7,8,1,2,3,4,9,10,11,12.
    // (Before 2026-11-08 the slots were 5..8,0..3,9..12: the reads clobbered dwSize and
    // SetMaterial got a float as its size - W11 mission-load heap corruption.)
    {
        static const int slot[12] = {5, 6, 7, 8, 1, 2, 3, 4, 9, 10, 11, 12};
        for (int k = 0; k < 12; k++) {
            StreamRead(stream, &desc[slot[k]], 4, 1);
            StreamNotifyRead(stream);
        }
    }
    StreamRead(stream, &l2c, 4, 1);
    StreamNotifyRead(stream);
    StreamRead(stream, &l24, 4, 1);
    StreamNotifyRead(stream);
    // 0x004c8e68..0x004c8e9f: FLD of desc[1..3] (FLOAT bits from the stream) x255 ->
    // ftol -> material color. NOT (float) casts.
    g_MatR = Ftol255(*(const float *)&desc[1]); // FLD [ESP+0x40] 0x004c8e68 // ftol 0x004c8e72, store 0x004c8e81
    g_MatG = Ftol255(*(const float *)&desc[2]); // FLD [ESP+0x44] 0x004c8e77
    g_MatB = Ftol255(*(const float *)&desc[3]); // FLD [ESP+0x48] 0x004c8e8b
    desc[18] = 0;               // 0x004c8eab MOV [E+0x84],EBX
    desc[19] = 1;               // 0x004c8eb2 MOV [E+0x88],EDI (EDI=1 from 0x004c8d0d)
    if ((uintptr_t)colorKey) {
        // 0x004c8ec1..0x004c8f59: the gate TESTs colorKey ([E+0x94], 0x004c8ea4) but the
        // bytes come from argC: MOV EAX,[ESP+0x98] = [E+0x98] at 0x004c8ec1. argC's three
        // bytes x(1/255) -> floats at [E+0x60/64/68]; FLD/FST/FSTP juggling
        // (0x004c8f25..0x004c8f59) mirrors them into the six desc dwords
        // [E+0x40/44/48/50/54/58] (pairing per store order).
        float r = (float)(((uintptr_t)argC >> 16) & 0xff) * k_Inv255; // 0x004c8ed0 SHR 0x10
        float g = (float)(((uintptr_t)argC >> 8) & 0xff) * k_Inv255;  // 0x004c8ed3 SHR 8
        float b2 = (float)((uintptr_t)argC & 0xff) * k_Inv255;        // 0x004c8ee6 AND 0xff
        unsigned ur, ug, ub;
        memcpy(&ur, &r, 4);
        memcpy(&ug, &g, 4);
        memcpy(&ub, &b2, 4);
        desc[(0x60 - 0x3c) / 4] = ur;
        desc[(0x64 - 0x3c) / 4] = ug;
        desc[(0x68 - 0x3c) / 4] = ub;
        desc[(0x40 - 0x3c) / 4] = desc[(0x60 - 0x3c) / 4]; // FSTP [E+0x40] 0x004c8f3f
        desc[(0x50 - 0x3c) / 4] = desc[(0x60 - 0x3c) / 4]; // FSTP [E+0x50] 0x004c8f45
        desc[(0x44 - 0x3c) / 4] = desc[(0x64 - 0x3c) / 4]; // FSTP [E+0x44] 0x004c8f49
        desc[(0x54 - 0x3c) / 4] = desc[(0x64 - 0x3c) / 4]; // FSTP [E+0x54] 0x004c8f4f
        desc[(0x48 - 0x3c) / 4] = desc[(0x68 - 0x3c) / 4]; // FSTP [E+0x48] 0x004c8f55
        desc[(0x58 - 0x3c) / 4] = desc[(0x68 - 0x3c) / 4]; // FSTP [E+0x58] 0x004c8f59
    }
    if (g_HardwareTnL) {
        // 0x004c8f5d..0x004c8fa9: [E+0x88] = EDI (=1, 0x004c8f6c), replaced by argA when
        // argA != 0 (0x004c8f65 / 0x004c8f77); constants 0x3f40c0c1 (0.75f) at
        // [E+0x60/64/68], 0x3f800000 at [E+0x6c], 0x40a00000 (5.0f) at [E+0x80].
        desc[19] = argA ? (unsigned)(uintptr_t)argA : 1u;
        desc[(0x60 - 0x3c) / 4] = 0x3f40c0c1;
        desc[(0x64 - 0x3c) / 4] = 0x3f40c0c1;
        desc[(0x68 - 0x3c) / 4] = 0x3f40c0c1;
        desc[(0x6c - 0x3c) / 4] = 0x3f800000;
        desc[(0x80 - 0x3c) / 4] = 0x40a00000;
    }

    texVal = 0;
    mode = 0; // 0x004c8fb5 (ESP=E-0xc: [ESP+0x28] -> [E+0x1c])
    StreamRead(stream, &mode, 2, 1); // 0x004c8fb9 LEA ECX,[ESP+0x20]@E-8 -> [E+0x1c]
    StreamNotifyRead(stream);        // 0x004c8fc0
    if (mode != 0x544e) {            // NOT 'NT' (0x004c8fcd JZ 0x004c9273 = skip all below)
        // Embedded-texture block (0x004c8fd3..0x004c926f).
        texVal = RE_FUNC(ReadNameFn, 0x004d4480)(stream); // 0x004c8fd5 -> EBP; [E+0x18]
        if (!g_EmbedDegrade1 &&      // 0x004c8fdc load, 0x004c8fe7 JNZ -> skip path
            (l24 || (outMatSlot && !g_EmbedDegrade2))) {
            // 0x004c8fed CMP [E+0x24] / 0x004c8ff3 CMP [E+0x14] / 0x004c8ffd CMP [0x5bdfcc]
            void *t = RE_FUNC(FindFn, 0x004d4420)((char *)texVal, g_pTextureAssetList_5bdd7c);
            // 0x004c9009 MOV EDX,[0x5bdd7c] / 0x004c900f MOV ECX,EBP / 0x004c9011 CALL
            if (t) {
                // In the list (0x004c9020..0x004c90ff): free the fresh name (0x004c9025
                // PUSH [E+0x18]), desc[18] = [[t+8]+8]: 0x004c902a MOV EAX,[EBP+8], 0x004c9036
                // MOV ECX,[EAX+8], 0x004c903e MOV [E+0x84],ECX (at ESP=E-4 -> [E+0x84]).
                // Then skip cnt descriptors. a-slot [E+0x14], b-slot [E+0x10], cnt
                // [E+0x18] (0x004c9039 LEA -> 0x004c904a Read(2,1)).
                crt_free((char *)texVal); // (name; texVal is overwritten with t below)
                desc[18] = (unsigned)(((int **)t)[2])[2]; // [[t+8]+8]
                texVal = t;
                cnt = 0;
                StreamRead(stream, &cnt, 2, 1);
                StreamNotifyRead(stream);
                if (cnt > 0) { // 0x004c905c CMP EAX,EBX / 0x004c905e JLE 0x004c9273
                    for (i = 0; i < cnt; i++) { // EDI counter, bound re-read 0x004c9056-ish
                        a = 0;
                        b = 0;
                        StreamRead(stream, &a, 2, 1); // 0x004c9079 dest [E+0x14]
                        StreamNotifyRead(stream);     // 0x004c9080
                        VReadCb(&b, 2, 1, stream);    // 0x004c9091 dest [E+0x10]
                        StreamSeek(stream, b * a, 1); // 0x004c90a0: EAX=[E+0x10], IMUL [ESP+0x18]=[E+0x14]
                        a = 0;
                        b = 0;
                        VReadCb(&a, 2, 1, stream);      // 0x004c90bd dest [E+0x14]
                        VReadCb(&b, 2, 1, stream);      // 0x004c90ce dest [E+0x10]
                        StreamSeek(stream, 0x300, 1);   // 0x004c90de
                        StreamSeek(stream, b * a, 1); // 0x004c90f1: ECX=[E+0x10], IMUL [ESP+0x18]=[E+0x14] (b*a)
                    }
                }
            } else {
                // New embedded texture (0x004c9104..0x004c911d): SA1 = [E+0x24] (l24),
                // SA2 = (g_bWindowedMode_574b44 == 0) (SETZ 0x004c9112); 0x004c9116 MOV
                // EDX,[ESP+0x1c] with ESP=E-8 reads the name at [E+0x18]. The asset is
                // inserted at 0x005bdd7c here (0x004c9139/0x004c913c: [E+0x10]=head,
                // head=asset), desc[18] = [[asset+8]+8] (0x004c9142 MOV EDX,[EBP+8] /
                // 0x004c9145 MOV EAX,[EDX+8] / 0x004c9150 MOV [E+0x84],EAX at ESP=E-4).
                texVal = UnitFile_LoadTextureAsset(stream, (const char *)texVal, (int)l24,
                                                   g_bWindowedMode_574b44 == 0);
                if (texVal) {
                    ((int *)texVal)[3] = (int)(uintptr_t)g_pTextureAssetList_5bdd7c;
                    g_pTextureAssetList_5bdd7c = (CTextureAssetRe *)texVal;
                    desc[18] = (unsigned)(((int **)texVal)[2])[2]; // [[asset+8]+8]
                    // 0x004c9148..0x004c9187: a fresh embedded texture overrides the
                    // material colour: desc dwords 1..8 ([E+0x40..0x5c]) = 1.0f.
                    for (int k = 1; k <= 8; k++)
                        desc[k] = 0x3f800000;
                }
            }
        } else {
            // Skip branch (0x004c9194..0x004c926f): walk cnt descriptors, then free the
            // name (0x004c9261 PUSH EBP). a-slot [E+0x10], b-slot [E+0x14]: both seeks
            // are b*a (0x004c91fe IMUL [ESP+0x10]=[E+0x10], 0x004c924b IMUL
            // [ESP+0x14]=[E+0x10] after PUSH 1).
            cnt = 0;
            StreamRead(stream, &cnt, 2, 1); // 0x004c91a4-ish dest [E+0x18]
            StreamNotifyRead(stream);
            for (i = 0; i < cnt; i++) {
                a = 0;
                b = 0;
                StreamRead(stream, &a, 2, 1); // 0x004c91d3 dest [E+0x10]
                StreamNotifyRead(stream);
                StreamRead(stream, &b, 2, 1); // 0x004c91ec dest [E+0x14]
                StreamNotifyRead(stream);
                StreamSeek(stream, b * a, 1); // 0x004c9208
                a = 0;
                b = 0;
                VReadCb(&a, 2, 1, stream);  // 0x004c921f-ish dest [E+0x10]
                VReadCb(&b, 2, 1, stream);  // 0x004c9230-ish dest [E+0x14]
                StreamSeek(stream, 0x300, 1); // 0x004c9240
                StreamSeek(stream, b * a, 1); // 0x004c9245 ECX=[E+0x14] (b), 0x004c924b IMUL [ESP+0x14]@E-4 = [E+0x10] (a)
            }
            crt_free((char *)texVal);
            texVal = 0;
            desc[18] = 0;
        }
    }

    {
        // Create the material node (0x004c9273..0x004c9387).
        void *p = Mem_Alloc(0x14);
        p = p ? p : 0; // 0x004c927d..0x004c9293 (field zeros only when non-null)
        if (!p)
            return;
        int *nd = (int *)p;
        nd[0] = nd[1] = nd[2] = nd[3] = nd[4] = 0;
        nd[0] = (int)(uintptr_t)name; // 0x004c929d [ESP+0x28] -> [E+0x28] chunk name
        nd[1] = (int)(uintptr_t)texVal;
        // CreateMaterial: device vtable +0x18 (&node.mat, 0) - 0x004c92a6..0x004c92b6.
        typedef int(__stdcall *CreateMatFn)(void *, void **, int);
        if (((CreateMatFn)VT(g_pD3DContext_5fd488)[0x18 / 4])(g_pD3DContext_5fd488, (void **)&nd[3], 0) != 0) {
            // Failure teardown (0x004c92ba..0x004c92f5): free name, release the
            // material, free the node.
            crt_free(name);
            if (nd[0])
                crt_free((void *)(uintptr_t)nd[0]);
            if (nd[3])
                ComRelease((void *)nd[3]);
            nd[1] = nd[2] = nd[4] = 0;
            nd[3] = 0;
            nd[0] = 0;
            crt_free(p);
            return;
        }
        // No QueryInterface and no texture iface here (A941a row, asm-checked): the
        // MATERIAL object's own vtable is used. 0x004c9302 MOV EAX,[EDI]=nd[3],
        // 0x004c930a MOV EDX,[EAX] (material vtable), pushes &desc ([E+0x3c]) then the
        // material, CALL [EDX+0x10] -> SetMaterial(material, desc). 0x004c930f MOV
        // EDI,[EDI] reloads the material, 0x004c9316 LEA EBX,[ESI+8] = &nd[2],
        // 0x004c931e CALL [EDX+0x18] -> (material, [0x005fd48c], &nd[2]).
        void *mat = (void *)nd[3];
        typedef int(__stdcall *SetMatFn)(void *, void *);
        ((SetMatFn)VT(mat)[0x10 / 4])(mat, desc);
        mat = (void *)nd[3]; // 0x004c930f MOV EDI,[EDI]
        typedef int(__stdcall *GetMatFn)(void *, void *, void *);
        ((GetMatFn)VT(mat)[0x18 / 4])(mat, g_pD3DDevice_5fd48c, &nd[2]);
        // Push the node and rotate the current-material state (0x004c9321..0x004c9387).
        nd[4] = (int)(uintptr_t)g_pMaterialAssetList_5bdd78;
        g_pMaterialAssetList_5bdd78 = (CMaterialAssetRe *)p;
        g_CurMatTex2_5be0d0 = g_CurMatTex1_5be0cc;
        g_CurMatTex1_5be0cc = g_CurMatTex0_5be0c8;
        g_CurMatTex0_5be0c8 = (void *)nd[2];
        g_CurMatHandle2_5be0e0 = g_CurMatHandle1_5be0dc;
        g_CurMatHandle1_5be0dc = g_CurMatHandle0_5be0d8;
        g_CurMatHandle0_5be0d8 = (void *)(uintptr_t)desc[18]; // 0x004c9359 [E+0x84]
        g_CurMatFlag2_5be0f0 = g_CurMatFlag1_5be0ec;
        g_CurMatFlag1_5be0ec = g_CurMatFlag0_5be0e8;
        g_CurMatFlag0_5be0e8 = p; // 0x004c9387 MOV [0x005be0e8],ESI = the NODE, not desc[19]
        return; // EAX = GetMat hr leftover (callers do not test it - BUG KEPT)
    }
}

// ============================================================================
// 0x004c9b10 embedded multi-frame texture. fastcall(ECX = stream -> EBX,
// EDX = name -> ESI); stack (SA1 [E'+0xa8] color-key value, SA2 [E'+0xac] mode:
// nonzero when the 16-bit-texture-path global is 0), RET 0x8. Prologue: SUB
// ESP,0x94 (0x004c9b10) then PUSH EBX,EBP,ESI,EDI; frame base E' = final ESP
// (0x004c9b16 MOV EAX,[ESP+0x9c] runs BEFORE the pushes, reading SA2 at
// ESP0-0x94+0x9c = ESP0+8 = SA2 - consistent with SA1 = [E'+0xa8], SA2 =
// [E'+0xac] after the pushes). Returns the asset (never inserted here) or 0.
// ============================================================================
int *__attribute__((fastcall)) UnitFile_LoadTextureAsset(void *stream, const char *name,
                                                         int colorKey, int mode8)
{
    if (mode8) {
        // 0x004c9b31: JZ 0x004c9b4a when SA2 == 0; 0x004c9b33 CMP [0x00574984],EDI:
        // no global palette -> nothing can be built (0x004c9b3b..47 return 0).
        if (!g_pDDPalette_574984)
            return 0;
    }
    int *asset = (int *)Mem_Alloc(0x10); // 0x004c9b4c
    if (!asset)
        return 0;                      // 0x004c9b67 XOR EBP,EBP / 0x004c9b6b JZ
    asset[0] = (int)(uintptr_t)name;   // 0x004c9b82 MOV [EBP],ESI
    asset[1] = asset[2] = asset[3] = 0; // 0x004c9b85-8b
    // 0x004c9b7c-95: Read(dest [E'+0x20] via 0x004c9b7e LEA trap, elem 2, count 1),
    // NotifyRead (0x004c9ba0), [EBP+4] = frame count (0x004c9ba9).
    int n = 0;
    StreamRead(stream, &n, 2, 1);
    StreamNotifyRead(stream);
    asset[1] = n;
    // Entry block (0x004c9bb0-ee): new(n*0xc + 4); header dword [block] = n (0x004c9bcf
    // full DWORD), asset[2] = block + 4 (0x004c9bee MOV EAX,EDX=block+4), then n entries
    // zeroed (0x004c9bd8 loop).
    int *base = (int *)Mem_Alloc((unsigned)n * 0xc + 4); // 0x004c9bbd
    if (base) {
        int *entries = base + 1;
        base[0] = n;
        for (int k = 0; k < n; k++) { // 0x004c9bd8 (ECX = n-1, INC'd first)
            entries[k * 3] = 0;
            entries[k * 3 + 1] = 0;
            entries[k * 3 + 2] = 0;
        }
        asset[2] = (int)(uintptr_t)entries;
    } else {
        // Allocation failure (0x004c9bf7..): free the name (0x004c9bff CALL 0x00523220);
        // the entry-release loop (0x004c9c07..) is dead (asset[2] is 0 here); then the
        // asset is zeroed and freed (0x004c9c58..):
        if (asset[0])
            crt_free((void *)(uintptr_t)asset[0]);
        asset[0] = asset[1] = asset[2] = asset[3] = 0;
        crt_free(asset);
        return 0;
    }

    // 0x004c9c7c loop init: bound [E'+0x18] = n, counter [E'+0x20] = 0, entry offset
    // [E'+0x10] = 0, failed [E'+0x14] = 0, ok [E'+0x24] = 0; a redundant second zero
    // pass over the entries at 0x004c9c88 (no-op - kept as a comment, it changes nothing).
    int failed = 0, ok = 0, i, off;
    int dim1 = 0, dim2 = 0; // loader outputs: [E'+0x2c] dim1(w), [E'+0x28] dim2(h)
    unsigned qOut = 0, qOut2 = 0; // [E'+0x30]/[E'+0x34] zeroed 0x004c9b29-2d (LEAKED)
    int a, b;
    for (i = 0, off = 0; i < n; i++, off += 0xc) { // loop tail 0x004c9f0a-0x004c9f20
        int *entry = (int *)((char *)(void *)(uintptr_t)asset[2] + off);
        if (!failed) {
            // 0x004c9cc2 dispatch: SA2 != 0 -> 0x004c9490 (8-bit), else 0x004c96b0
            // (16-bit); both take fastcall(ECX = stream, EDX = &dim1) + stack
            // (&dim2, colorKey SA1) RET 8 and RETURN the QI'ed interface in EAX: the
            // shared path 0x004c9cf6-0x004c9cf9 stores EAX into entry[0] for BOTH calls
            // (0x004c9490 returns 'a' at 0x004c9689 MOV EAX,[ESP+0x10] + JZ 0x004c968d,
            // 0 on failure; the earlier "always EAX = 0" note was wrong per asm).
            void *surf;
            if (mode8)
                surf = UnitFile_LoadTextureFrame8(stream, &dim1, &dim2, colorKey);
            else
                surf = UnitFile_LoadTextureFrame16(stream, &dim1, &dim2, colorKey);
            entry[0] = (int)(uintptr_t)surf; // 0x004c9cf9 MOV [ESI+..],EAX
            if (!surf) {
                failed = 1; // (0x004c9d05 CMP EAX,EDI branch)
                continue;
            }
            // QI the surface for texture2 (0x004c9d16: vtable[0], IID 0x0053b8c0 at
            // 0x004c9d1c, out = entry+4). Failure -> Release(surface) only
            // (0x004c9d2b-31), entry slots left set - BUG KEPT.
            typedef int(__stdcall *QIfn)(void *, const void *, void **);
            if (((QIfn)VT((void *)entry[0])[0])((void *)entry[0], g_iidTex2_53b8c0,
                                                (void **)&entry[1]) != 0) {
                ComRelease((void *)entry[0]);
                failed = 1;
                continue;
            }
            if (g_IsSoftwareRenderer_5fdc74) { // 0x004c9d41 CMP [0x005fdc74] ("vidmem upgrade" view)
                // Upload desc
                // (0x004c9d51-9a): 0x1b dwords at [E'+0x38] zeroed, then
                // d0=0x6c (0x004c9d73), d1=0x1007 (0x004c9d7b), d2=dim2 (0x004c9d4d/8e),
                // d3=dim1 (0x004c9d5e/96), d18..d25 <- 0x00574ad0 (0x004c9d67-6c +
                // REP MOVSD 0x004c9d9a), d26=0x04001000 (0x004c9d83). Then SUB
                // ESP,0x6c + copy (0x004c9d9f-9da9) + fastcall call: ECX = &entry.surf,
                // EDX = &entry.tex (0x004c9db5-b8), CALL 0x004c9930 (0x004c9dba).
                SurfDesc desc;
                memset(&desc, 0, sizeof(desc));
                desc.d[0] = 0x6c;
                desc.d[1] = 0x1007;
                desc.d[2] = (unsigned)dim2;
                desc.d[3] = (unsigned)dim1;
                memcpy(&desc.d[18], g_SurfaceCapsBlock_574ad0, 8 * 4);
                desc.d[26] = 0x04001000;
                if (!UploadToVid(&entry[0], &entry[1], desc)) {
                    // 0x004c9dc3-e6: Release(texture) then Release(surface); the entry
                    // slots keep the stale pointers (0x004c9dd1/0x004c9ddd) - BUG KEPT.
                    ComRelease((void *)entry[1]);
                    ComRelease((void *)entry[0]);
                    failed = 1;
                    continue;
                }
                // 0x004c9df3: fallthrough into the SA1 test below (no ++ok here).
            }
            if (colorKey) {
                // 0x004c9df9 CMP [ESP+0xa8] (SA1), JZ 0x004c9e15: surface vtable +0x74
                // with (self pushed, flags 8, out &[E'+0x30]). The resulting object is
                // never stored - leaked (BUG KEPT, [E'+0x30] is dead).
                ((int(__stdcall *)(void *, int, unsigned *))VT((void *)entry[0])[0x74 / 4])(
                    (void *)entry[0], 8, &qOut);
            }
            (void)qOut2;
            // GetTexture handle (0x004c9e15-2c): texture vtable +0x10, pushes
            // &entry.handle / [0x005fd48c] zone / self -> cdecl(self, zone, &handle).
            typedef int(__stdcall *GetTexFn)(void *, void *, unsigned *);
            if (((GetTexFn)VT((void *)entry[1])[0x10 / 4])((void *)entry[1], g_pD3DDevice_5fd48c,
                                                           (unsigned *)&entry[2]) != 0) {
                // 0x004c9e2f-4c: Release(texture), Release(surface), failed = 1.
                ComRelease((void *)entry[1]);
                ComRelease((void *)entry[0]);
                failed = 1;
                continue;
            }
            ok++; // INC [E'+0x24] (0x004c9e59)
        } else {
            // Skip branch (0x004c9e62-0x004c9f07, seen this session): descriptor walk of
            // one frame; a-slot [E'+0x10], b-slot [E'+0x1c], both zeroed at 0x004c9e6f-73
            // (ESP=E'-0xc traps), Read(a) 0x004c9e77, Read(b)+Notify 0x004c9e90/97,
            // Seek(b*a) 0x004c9eac (IMUL 0x004c9ea2), second Read PAIR 0x004c9ec4/9ed9
            // (NOT VReadCb - A941a row, asm-checked: CALL [EDX+0x20] + CALL 0x004de290
            // at 0x004c9ec4,0x004c9ecb,0x004c9edd,0x004c9ee4; zero stores 0x004c9ebc/c0
            // at ESP=E-4 -> [E'+0x1c]/[E'+0x10]), Seek(0x300), Seek(b*a).
            a = 0;
            b = 0;
            StreamRead(stream, &a, 2, 1);
            StreamNotifyRead(stream);
            StreamRead(stream, &b, 2, 1);
            StreamNotifyRead(stream);
            StreamSeek(stream, b * a, 1);
            a = 0;
            b = 0;
            StreamRead(stream, &a, 2, 1); // 0x004c9ec4 CALL [EDX+0x20]
            StreamNotifyRead(stream);     // 0x004c9ecb CALL 0x004de290
            StreamRead(stream, &b, 2, 1); // 0x004c9edd
            StreamNotifyRead(stream);     // 0x004c9ee4
            StreamSeek(stream, 0x300, 1);
            StreamSeek(stream, b * a, 1);
        }
    }
    // 0x004c9f26-3f: [EBP+4] = ok; when failed, mark both degrade globals.
    asset[1] = ok;
    if (failed) {
        g_EmbedDegrade1 = 1; // 0x004c9f3a MOV [0x005bdfc8],1
        g_EmbedDegrade2 = 1; // 0x004c9f3f MOV [0x005bdfcc],1
    }
    return asset; // 0x004c9f45 MOV EAX,EBP; RET 0x8 (0x004c9f50)
}

// Hooks (M059 Section A suggested bytes).
RE_REPLACE_SIG(0x004c8c20, UnitFile_LoadMaterial, "asource/explore_world.cpp", "83ec7c5355");
RE_REPLACE_SIG(0x004c9b10, UnitFile_LoadTextureAsset, "asource/explore_world.cpp", "81ec940000");
