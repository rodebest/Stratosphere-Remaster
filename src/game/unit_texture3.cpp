// Rebuilt from strat.exe v1.00: 0x004ca100 - external 8-bit texture asset loader.
// Packet: decomp/aistudio_chunks/rebuild_packets/M059_explore_world_init.txt (M059 chunk 5).
// The full listing was read from that packet this session; the vidmem/palette/tail windows
// (0x004ca504..0x004cadf6) were additionally re-checked instruction-by-instruction against
// the live Ghidra disassembly, which agrees with the packet everywhere (0x004ca534 =
// 8d542420 LEA EDX,[ESP+0x20]: the vidmem CreateSurface out slot is [E+0x1C]).
//
// Frame (SUB ESP,0x5a0 at 0x004ca100, then PUSH EBX,EBP,ESI,EDI at 0x004ca10b..0x004ca110;
// E = final ESP):
//   E+0x10 image chain head      E+0x14 frame index (loop counter, also error-handler base)
//   E+0x18 current node          E+0x1C row counter / (later) vidmem surf out slot
//   E+0x20 h2 (pow2 height)      E+0x24 w2 (pow2 width)
//   E+0x28 vidTex (IID@0x53b7f0) E+0x2C vidTex2 (IID@0x53b8c0)
//   E+0x30 colorKey flag (EDX arg)  E+0x34 palette object (out of IDD vtbl+0x14 call)
//   E+0x38 sysmem surf out slot  E+0x3C color-key call out (never read - dead, BUG KEPT)
//   E+0x40 zeroed, never used    E+0x44 desc/desc2 (27 dwords, 0x6c each)
//   E+0xB0 resolved path buffer (0x100 bytes, up to E+0x1AF)
//   E+0x1B0 1024-byte PALETTEENTRY array (bytes 4i+3 never written - BUG KEPT)
//
// Faithful bugs / quirks (NOT fixed):
//   - (corrected 2026-11-06, F2 chunk 14 / A942a): the pow2 h exponent IS log2(h)+0.001.
//     __ftol (0x005283d0) POPS ST(0) - FISTP qword [EBP-0xc] at 0x005283e9 - so the FDIV
//     at 0x004ca1c9 divides ln(h) by the ln2 re-pushed at 0x004ca1b5 (FLDLN2), NOT by the
//     width chain. The old "divides by (log2(w)+0.001)" claim is refuted.
//   - 0x0053d1d8 = -0.001: FSUB ADDS 0.001 before each truncation.
//   - every node is scaled to w2 x h2 before its surface is filled; the copy loop runs
//     h2 rows x w2 bytes from node+0x10 with NO per-row src re-sync (streamed src).
//   - vidmem swap releases the sysmem pair (entry[0],entry[1]) and re-stores the vidmem
//     pair; entry slots are zeroed only for the locals, not for ownership bookkeeping.
//   - the Commit call (vtable +0x80 at 0x004ca464) is NEVER tested: execution falls straight
//     through to the palette code at 0x004ca46a; the original has no commit failure handler.
//   - the three late vidmem failures (0x004caca7 Load, 0x004cacc1 GetSurfaceDesc-style,
//     0x004cacdb caps test) show a box and return 0 WITHOUT freeing anything (asset,
//     entries, chain, interfaces all leak).
//   - many teardown tails run the manual per-entry release loop, free the block at
//     arr-4, and THEN call STextureFrame_Destroy(entries, 3), which releases/zeroes and
//     frees the same block again (double free of the entry block) - kept.
//   - 0x004cab97 (vidmem QI failure) stores the block pointer into [E+0x30], clobbering
//     the colorKey flag local, and restores it after the destroy loop.
//   - error-handler frame-index reads use [E+0x14] AFTER box pushes with ADD ESP,8 not yet
//     executed (0x004cab1f/0x004caba9 read [ESP+0x1C] == [E+0x14]); reproduced by using idx.
//   - success tail frees ONLY the head node (its buffers, its neighbours' back-pointers,
//     dtor+free of both neighbours) and then the head itself; other chain nodes leak.
#include "unit_texture3.h"
#include "x87.h" // H3 2026-11-14: x87_ftol for the log2+0.001 truncations (CALL 0x005283d0)
#include "../data/globals.h"
#include "shared_structs.h" // ImgNode (HC3)
#include "strat.h"
#include <math.h>
#include <string.h>

namespace {

// CRT inside strat.exe (cdecl): new 0x00523420, free 0x00523220 (call sites per listing).
// H1: the old `void *(*const crt_new)(unsigned)` variable is dropped; the call sites
// below use the Mem_Alloc macro (strat.h:30, 0x00523420).

void **VT(void *o) { return *(void ***)o; }
void ComRelease(void *o) // vtable +8 (0x004ca3d3 etc.)
{
    typedef unsigned long(__stdcall *Fn)(void *);
    ((Fn)VT(o)[8 / 4])(o);
}

// Globals (D4 -> src/data/globals.h), each by the instruction that touches it:
// g_pDDPalette_574984 (0x004ca106 guard - the created DDraw palette object, not a byte
// table), g_pSfcFactory_5fe224 (0x004ca35b/0x004ca53c/0x004ca4a8 - the CreateSurface
// factory slot), g_IsSoftwareRenderer_5fdc74 (0x004ca504 gate, the "vidmem upgrade"
// read), g_pD3DDevice_5fd48c (0x004ca680), g_SystemPalette_5fcb80 (the 1KB PALETTEENTRY
// scratch zeroed by the REP STOSD loop at 0x004ca475), g_TexSearchPaths_566eb8 and
// g_TexExtList_566ec0 (dir/ext list HEADS pushed as immediates at 0x004ca142/0x004ca13d
// and 0x004caea7/0x004caea2 - the old local defines dereferenced these slots, which is
// not what the PUSH sites do).

// IIDs (PUSH imm32): surface-side 0x0053b7f0 (0x004ca3c2/0x004ca58c), texture2-side
// 0x0053b8c0 (0x004ca4f2/0x004cab5). 0x00574ad0: 8-dword caps block copied into the vidmem
// desc d18..d25 (0x004ca546 + REP MOVSD).
const void *const s_iidSurf = g_iid_53b7f0;
const void *const s_iidTex2 = g_iidTex2_53b8c0;

// Original callees by VA (works with hooks on or off):
typedef void(__attribute__((fastcall)) *ResolvePathFn)(char *out, const char *name,
                                                       const void *dirs, const void *exts);
#define File_ResolveAssetPath RE_FUNC(ResolvePathFn, 0x004d3f90) // RET 8
// ImgNode (0x1c): ONE definition in src/game/shared_structs.h (HC3).
typedef ImgNode *(__attribute__((thiscall)) *ImageLoadFn)(ImgNode *self, const char *path);
#define Image_Load RE_FUNC(ImageLoadFn, 0x00537cd0) // RET 4
typedef void(__attribute__((thiscall)) *ScaleFn)(ImgNode *self, int32_t w, int32_t h);
#define CBitmapImage_ScaleNearestNeighbor RE_FUNC(ScaleFn, 0x00537be0) // RET 8
typedef void *(__attribute__((thiscall)) *NodeDtorFn)(void *self, int flags);
#define Node_Dtor RE_FUNC(NodeDtorFn, 0x00476f70) // RET 4
typedef void(__attribute__((thiscall)) *ChainDtorFn)(void *self);
#define CImageFrame_DestroyChain RE_FUNC(ChainDtorFn, 0x004cae10) // RET 0 (texture_asset.cpp rebuild)
#define STextureFrame_ReleaseInterfaces RE_FUNC(ChainDtorFn, 0x004cadd0) // entry dtor, RET 0
typedef void *(__attribute__((thiscall)) *EntryDestroyFn)(void *entry, unsigned flags);
#define Entry_Destroy RE_FUNC(EntryDestroyFn, 0x004c8920) // RET 4
// Ehvec array destroy 0x004011a0 (net_sync.cpp:225): stdcall (arr, elemSize, count, per-element
// dtor), RET 0x10. 0x004caad5..: PUSH 0x4cadd0 / PUSH ECX=count / PUSH 0xc / PUSH EAX=arr.
// (Until 2026-11-08: __cdecl with count and stride swapped.)
#define Ehvec_Dtor \
    RE_FUNC(void(__attribute__((stdcall)) *)(void *arr, size_t elemSize, int count, void(__attribute__((thiscall)) *)(void *)), 0x004011a0)
#define Stratosphere_FatalErrorBox RE_FUNC(void(__cdecl *)(const char *, ...), 0x00425cb0)
// 0x00422d60: ECX = hresult (or 0) -> error message string for the box.
#define DD_ErrorString \
    RE_FUNC(const char *(__fastcall *)(HRESULT), 0x00422d60)

const void *const s_dtor4cadd0 = RE_FUNC(const void *, 0x004cadd0); // &STextureFrame_ReleaseInterfaces

// Shared teardown piece (repeated verbatim at 0x004ca764, 0x004ca7a0, 0x004ca837,
// 0x004ca8f6, 0x004ca978, 0x004caa8b, 0x004cab4e, 0x004cabe0, 0x004cac3b, 0x004cad49):
// per-entry interface release in reverse, then free the block allocated at arr-4.
void DestroyAllEntriesAndFree(void *entries)
{
    int *arr = (int *)entries;
    int n = arr[-1]; // block header (0x004ca287 wrote the full count here)
    for (int i = n; i > 0; i--)
        STextureFrame_ReleaseInterfaces(arr + (i - 1) * 3);
    crt_free(arr - 1); // even when n <= 0 the free still runs (JS skip -> 0x004ca7bf)
}

// Release the pair stored in entry[idx] (0x004cab29-42 / 0x004cabb0-cc / 0x004cacad-16):
// texture first, then surface.
void ReleaseEntryPair(void *entries, int idx)
{
    int *e = (int *)entries + idx * 3;
    ComRelease((void *)(uintptr_t)e[1]);
    ComRelease((void *)(uintptr_t)e[0]);
}

} // anonymous namespace

// ============================================================================
// 0x004ca100: fastcall(ECX = name -> EDI, EDX = colorKey -> [E+0x30]), RET 0.
// ============================================================================
void *__attribute__((fastcall)) Texture_Create8BitAssetFromFile(char *name, int colorKey)
{
    unsigned desc[27];    // [E+0x44] (desc and desc2 reuse the same slots)
    char path[0x100];     // [E+0xB0]
    unsigned char pe[0x400]; // [E+0x1B0]; byte 4i+3 never written by the palette loop
    // [E+0x3C] + [E+0x40]: the 1998 prologue zeros TWO dwords (004ca119 and 004ca11d,
    // EBP=0) and 004ca663 passes LEA EDX,[ESP+0x3c] - an 8-byte DDCOLORKEY pair - to
    // entry[0] vtable +0x74, which the callee reads (and may write) as 8 bytes. The
    // old 4-byte local left bytes +4..+7 outside the object (M144-56). Output value
    // itself stays unread (original behaviour kept).
    unsigned ckOut[2] = { 0u, 0u };

    // Frame locals the failure handlers (0x004ca734..0x004cadf6) still read after the loop;
    // in the original these live at fixed frame offsets and stay valid for the handlers.
    int hr = 0;             // CreateSurface / palette-create / texture-handle results
    unsigned long hrQI = 0; // QI results (sysmem side 0x004ca3c2, vidmem side 0x004ca594)
    int *entry = 0;         // entries + idx*3 for the current frame
    void *palObj = 0;       // [E+0x34] palette object

    // 0x004ca106-0x004ca13c: no global 24-bit palette -> nothing can be palettized.
    if (!g_pDDPalette_574984) {
        Stratosphere_FatalErrorBox(kStrErrNoPalette8Bit); // "Error: No palette, can't load 8 bit textures."
        return 0;
    }

    // 0x004ca13d-0x004ca16c: resolve '\textures\<name>' against the .gif/.lbm list, then
    // load the whole image chain (ECX = 0: new chain).
    File_ResolveAssetPath(path, name, g_TexSearchPaths_566eb8, g_TexExtList_566ec0); // ECX/EDX fastcall, RET 8
    ImgNode *head = Image_Load(0, path);
    if (!head) {
        Stratosphere_FatalErrorBox(kStrCantLoadImageFmt, path); // "Couldn't load image file %s.\n"
        return 0;
    }

    // 0x004ca190-0x004ca1f8: pow2 dimensions of the FIRST node (0x0053d1d0=2.0,
    // 0x0053d1d8=-0.001; __ftol 0x005283d0 truncates AND pops via FISTP 0x005283e9 -
    // FLDLN2 at 0x004ca1b5 re-pushes ln2 for the h chain: FDIV 0x004ca1c9 = log2(h)).
    int w2, h2;
    {
        // H3 2026-11-14 (asm read this session, decomp lines 260742-260762): the chain is
        // 80-bit throughout - FLD qword [0x0053d1d0] (2.0) / FLDLN2 / FILD [EBX] (w) /
        // FLDLN2 + three FXCH + FYL2X (0x004ca1a2) / FXCH ST2 / FYL2X (0x004ca1a6) =
        // ln2*log2(2.0)=ln2 and ln2*log2(w)=ln(w); FDIV ST0,ST1 (0x004ca1a8) -> log2(w);
        // FSUB qword [0x0053d1d8] = -0.001 (0x004ca1aa) -> +0.001; CALL 0x005283d0 (0x004ca1b0)
        // TRUNCATES. The (h) chain re-pushes ln2 (FLDLN2 0x004ca1b5, __ftol popped the width
        // value), FILD [EBX+4], FYL2X 0x004ca1c3, FDIV ST0,ST1 0x004ca1c9, FSUB 0x004ca1cb,
        // __ftol 0x004ca1d1; the leftover ln2 is dropped by FSTP ST0 at 0x004ca1e6.
        // The bare (int) cast FISTs nearest-even (x87.h), so a non-pow2 width picked the
        // ROUNDED power (w=100: 1<<7=128 here vs the original's 1<<6=64). x87_ftol truncates.
        // M142f: the exponent is the HARDWARE FYL2X chain (opcodes 0x004ca1a2/a6/c3),
        // not libm log2(): FYL2X#1 folds the FLDLN2 constant against 2.0 into a
        // control-word-rounded ln2 (Lc); #2/#3 compute ln(dim) with the exact pushed
        // ln2; FDIV ST0,ST1 divides by Lc (the pushed constant stays one slot below).
        // Under CW=0x007f Lc is 24-bit rounded - a libm log2 (correctly rounded, CW
        // -ignorant) gives different exponents at .999/.000 boundaries.
        ld Lc  = x87_fyl2x(x87_fldln2(), (ld)RE_GLOBAL(const double, 0x0053d1d0)); // FLD qword+FLDLN2+FYL2X 004ca190-a2
        ld lnw = x87_fyl2x(x87_fldln2(), (ld)head->width);  // FILD [EBX] 004ca198, FYL2X 004ca1a6
        int ew = x87_ftol(lnw / Lc - (ld)RE_GLOBAL(const double, 0x0053d1d8)); // FDIV 0x004ca1a8, FSUB qword (=-0.001) 004ca1aa, ftol 0x004ca1b0
        ld lnh = x87_fyl2x(x87_fldln2(), (ld)head->height); // FLDLN2 004ca1b5, FILD [EBX+4] 004ca1c0, FYL2X
        int eh = x87_ftol(lnh / Lc - (ld)RE_GLOBAL(const double, 0x0053d1d8)); // FDIV 0x004ca1c9, FSUB 004ca1cb, ftol 0x004ca1d1
        w2 = (int)(1u << (ew & 31));                       // 0x004ca1be SHL ESI,CL
        h2 = (int)(1u << (eh & 31));                       // 0x004ca1dd SHL EDX,CL
        if (w2 < 8) w2 = 8;                                // 0x004ca1e4-0x004ca1ee
        if (h2 < 8) h2 = 8;                                // 0x004ca1f2-0x004ca1f6
    }

    // 0x004ca1fa-0x004ca20c: frame count = chain length.
    int cnt = 0;
    for (ImgNode *n = head; n; n = n->next)
        cnt++;

    // 0x004ca20e-0x004ca22b: asset object.
    int *asset = (int *)Mem_Alloc(0x10);
    if (!asset) {
        Stratosphere_FatalErrorBox(kStrOutOfMemory); // "Out of memory.\n"
        CImageFrame_DestroyChain(head);
        crt_free(head);
        return 0;
    }

    // 0x004ca25f-0x004ca2a9: entry block: new(cnt*0xc + 4), [block] = cnt, entries = block+4.
    asset[0] = (int)(uintptr_t)name; // 0x004ca262
    asset[2] = asset[3] = 0;         // 0x004ca264-67
    asset[1] = cnt;                  // 0x004ca271
    int *block = (int *)Mem_Alloc((unsigned)cnt * 0xc + 4);
    if (!block) {
        Stratosphere_FatalErrorBox(kStrOutOfMemory); // 0x004ca2ab PUSH 0x566830 / 0x004ca2b0
        // A942a row 2 (asm-checked): the image chain is destroyed and freed FIRST -
        // 0x004ca2b5 MOV ESI,[E+0x14] (head), 0x004ca2bc MOV ECX,ESI, 0x004ca2be CALL
        // 0x004cae10 (CImageFrame_DestroyChain), 0x004ca2c3/0x004ca2c4 crt_free(head).
        CImageFrame_DestroyChain(head);
        crt_free(head);
        if (asset[0])
            crt_free((void *)(uintptr_t)asset[0]);
        // entries guard (0x004ca2db): dead here (asset[2] == 0), kept for fidelity.
        if (asset[2])
            Entry_Destroy((void *)(uintptr_t)asset[2], 3);
        asset[0] = asset[1] = asset[2] = asset[3] = 0;
        crt_free(asset);
        return 0;
    }
    block[0] = cnt;
    int *entries = block + 1;
    asset[2] = (int)(uintptr_t)entries;
    // 0x004ca28f-0x004ca29c zeroed the entries; 0x004ca30a-0x004ca329 zeroes them a SECOND
    // time (redundant in the original - kept as a no-op loop below destroys nothing).
    for (int i = 0; i < cnt; i++) {
        entries[i * 3] = entries[i * 3 + 1] = entries[i * 3 + 2] = 0;
    }

    // ---- per-frame loop, 0x004ca337..0x004ca6b7 (EBP = entry byte offset, [E+0x18] node) ----
    ImgNode *node = head;
    int idx = 0;
    for (;; idx++) {
        // 0x004ca345: resize this frame to w2 x h2 (reallocates node->pixels / node->palette).
        CBitmapImage_ScaleNearestNeighbor(node, w2, h2); // thiscall ECX = node

        // 0x004ca34a-0x004ca3ac: sysmem surface, 8-bit: desc = {0x6c, 0x1007, h2, w2,
        // d19=0x60, d21=8, d26=0x1800} (only 27 dwords zeroed).
        memset(desc, 0, sizeof(desc));
        desc[2] = (unsigned)h2;
        desc[3] = (unsigned)w2;
        desc[0] = 0x6c;
        desc[1] = 0x1007;
        desc[26] = 0x1800; // 0x004ca384 [E+0xAC]
        desc[19] = 0x60;   // 0x004ca38f [E+0x90]
        desc[21] = 8;      // 0x004ca39a [E+0x98]
        ImgNode *sysSurf = 0; // [E+0x38] (not pre-zeroed in the original; zero here matches
                              // the only read paths after a SUCCESSFUL CreateSurface)
        void *dd = g_pSfcFactory_5fe224;
        hr = ((int(__stdcall *)(void *, void *, void **, void *))VT(dd)[0x18 / 4])(
            dd, desc, (void **)&sysSurf, 0);
        if (hr != 0)
            goto fail_sys_create;

        // 0x004ca3b4-0x004ca3d8: QI the surface for the surface-side iface, store DIRECTLY
        // in entry[idx][0], then release the raw surface.
        entry = entries + idx * 3;
        hrQI =
            ((int(__stdcall *)(void *, const void *, void **))VT((void *)sysSurf)[0])(
                (void *)sysSurf, s_iidSurf, (void **)&entry[0]);
        ComRelease((void *)sysSurf);
        if (hrQI != 0)
            goto fail_sys_qi;

        // 0x004ca3de-0x004ca40a: desc2 = {0x6c, ...} via vtable +0x64 (Lock-style; pitch at
        // d4, buffer at d9). A942a row 3 (asm-checked): FIVE pushed values - PUSH ESI(0)
        // at 0x004ca3e9 BEFORE the REP STOSD, then PUSH ESI(0) 0x004ca3fb, PUSH EDX(&desc2)
        // 0x004ca400, PUSH ESI(0) 0x004ca401, PUSH EAX(self) 0x004ca402 -> (self,0,desc,0,0);
        // the 4-arg form under-popped the RET 0x14 callee (stack corruption).
        memset(desc, 0, sizeof(desc));
        desc[0] = 0x6c;
        if (((int(__stdcall *)(void *, int, void *, int, int))VT((void *)(uintptr_t)entry[0])[0x64 / 4])(
                (void *)(uintptr_t)entry[0], 0, desc, 0, 0) != 0)
            goto fail_lock;

        // 0x004ca410-0x004ca456: copy h2 rows of w2 bytes from the (resized) pixels; the
        // src pointer is NOT re-synced per row. Rows/cols <= 0 skip only the inner copy.
        unsigned char *src = node->pixels;
        for (int row = 0; row < h2; row++) {
            if (w2 > 0) {
                unsigned char *dst = (unsigned char *)(uintptr_t)desc[9] +
                                     (unsigned)row * desc[4];
                for (int col = 0; col < w2; col++)
                    dst[col] = *src++;
            }
        }

        // 0x004ca458-0x004ca46a: commit (vtable +0x80, arg 0). BUG KEPT: the result is NEVER
        // tested (fall-through to the palette code at 0x004ca46a); no commit handler exists.
        ((int(__stdcall *)(void *, int))VT((void *)(uintptr_t)entry[0])[0x80 / 4])(
            (void *)(uintptr_t)entry[0], 0);

        // 0x004ca46a-0x004ca4a6: zero the 1KB palette scratch global, then build a
        // PALETTEENTRY array from the (resized) node palette. BUG KEPT: pe[4i+3] is left
        // whatever the stack held; only 3 of every 4 bytes are written.
        memset(g_SystemPalette_5fcb80, 0, 0x400); // REP STOSD x 0x100 dwords, EDI = 0x005fcb80
        const unsigned char *pal = node->palette;
        for (int i = 0; i < 256; i++) {
            pe[i * 4 + 0] = pal[i * 3 + 0];
            pe[i * 4 + 1] = pal[i * 3 + 1];
            pe[i * 4 + 2] = pal[i * 3 + 2];
        }

        // 0x004ca4a8-0x004ca4e1: create the palette on the device (vtable +0x14, five args,
        // out -> [E+0x34]) and SetPalette it onto the surface (vtable +0x7c).
        palObj = 0; // [E+0x34]
        hr = ((int(__stdcall *)(void *, int, void *, void **, int))VT(dd)[0x14 / 4])(
            dd, 0x4c, pe, &palObj, 0);
        if (hr != 0)
            goto fail_pal;
        if (((int(__stdcall *)(void *, void *))VT((void *)(uintptr_t)entry[0])[0x7c / 4])(
                (void *)(uintptr_t)entry[0], palObj) != 0)
            goto fail_setpal;

        // 0x004ca4e7-0x004ca4fe: QI entry[idx][0] for the texture2 iface -> entry[idx][1].
        if (((int(__stdcall *)(void *, const void *, void **))
                 VT((void *)(uintptr_t)entry[0])[0])((void *)(uintptr_t)entry[0], s_iidTex2,
                                                     (void **)&entry[1]) != 0)
            goto fail_qi_tex2;

        // 0x004ca504: vidmem upgrade, gated by [0x005fdc74].
        if (g_IsSoftwareRenderer_5fdc74) {
            // vidmem desc: {0x6c, 0x1007, h2, w2, d18..d25 <- 0x00574ad0 (8 dwords),
            // d26=0x04001000}.
            memset(desc, 0, sizeof(desc));
            void *vidSurf = 0; // out slot reused at [E+0x1C]
            desc[2] = (unsigned)h2;
            desc[3] = (unsigned)w2;
            memcpy(&desc[18], g_SurfaceCapsBlock_574ad0, 8 * 4); // REP MOVSD x8
            desc[0] = 0x6c;
            desc[1] = 0x1007;
            desc[26] = 0x04001000;
            hr = ((int(__stdcall *)(void *, void *, void **, void *))VT(dd)[0x18 / 4])(
                dd, desc, &vidSurf, 0);
            if (hr != 0)
                goto fail_vid_create;

            // QI(vidSurf, surf-iface) -> vidTex; Release(vidSurf); hr checked AFTER the
            // release (same quirk as unit_texture.cpp).
            void *vidTex = 0, *vidTex2 = 0;
            hrQI = ((int(__stdcall *)(void *, const void *, void **))VT(vidSurf)[0])(
                vidSurf, s_iidSurf, &vidTex);
            ComRelease(vidSurf);
            if (hrQI != 0)
                goto fail_vid_qi;

            if (((int(__stdcall *)(void *, const void *, void **))VT(vidTex)[0])(
                    vidTex, s_iidTex2, &vidTex2) != 0)
                goto fail_vid_qi2;

            // vidTex2->Load(entry[1]) (vtable +0x18); then release the sysmem pair stored
            // in the entry and REPLACE it with the vidmem pair (locals zeroed after).
            if (((int(__stdcall *)(void *, void *))VT(vidTex2)[0x18 / 4])(vidTex2,
                                                                          (void *)(uintptr_t)entry[1]) != 0)
                goto fail_vid_load;
            ComRelease((void *)(uintptr_t)entry[1]);
            ComRelease((void *)(uintptr_t)entry[0]);
            entry[1] = (int)(uintptr_t)vidTex2;
            entry[0] = (int)(uintptr_t)vidTex;
            vidTex2 = 0;
            vidTex = 0;

            // 0x004ca61b-0x004ca652: zero a fresh desc {0x6c,...}, GetSurfaceDesc-style
            // call (entry[0] vtable +0x58), then require bit 0x4000 (AH&0x40) of d26 back.
            memset(desc, 0, sizeof(desc));
            desc[0] = 0x6c;
            if (((int(__stdcall *)(void *, void *))VT((void *)(uintptr_t)entry[0])[0x58 / 4])(
                    (void *)(uintptr_t)entry[0], desc) != 0)
                goto fail_vid_gsd;
            if ((desc[26] & 0x4000) == 0)
                goto fail_vid_caps;
        }

        // 0x004ca65a-0x004ca671: color key (arg 8, 8-byte out buffer at [E+0x3C]/
        // [E+0x40], value never read) on entry[idx][0].
        if (colorKey) {
            ((int(__stdcall *)(void *, int, unsigned *))VT((void *)(uintptr_t)entry[0])[0x74 / 4])(
                (void *)(uintptr_t)entry[0], 8, &ckOut[0]);
            ckOut[0] = ckOut[0]; // output never read - BUG KEPT
        }

        // 0x004ca674-0x004ca690: D3DTEXTUREHANDLE via entry[idx][1] vtable +0x10
        // (use-zone 0x005fd48c, out &entry[idx][2]).
        hr = ((int(__stdcall *)(void *, void *, unsigned *))VT((void *)(uintptr_t)entry[1])[0x10 / 4])(
            (void *)(uintptr_t)entry[1], g_pD3DDevice_5fd48c, (unsigned *)&entry[2]);
        if (hr != 0)
            goto fail_handle;

        // 0x004ca696-0x004ca6b7: advance chain node and entry offset.
        {
            ImgNode *nextn = node ? node->next : 0;
            node = nextn;
            // EBP (entry byte offset) += 0xc in the original; nothing here reads it.
            if (!nextn)
                break;
        }
    }

    // ---- success tail, 0x004ca6bd-0x004ca733: free ONLY the head node ----
    {
        ImgNode *h = head;
        if (h->pixels)
            crt_free(h->pixels);
        if (h->palette)
            crt_free(h->palette);
        ImgNode *nextn = h->next, *prevn = h->prev;
        h->pixels = 0;
        h->palette = 0;
        h->height = 0;
        h->width = 0;
        if (nextn) {
            nextn->prev = 0;
            if (h->next) // re-read: still nextn (not zeroed above)
                Node_Dtor(nextn, 1);
        }
        if (prevn) {
            prevn->next = 0;
            if (h->prev)
                Node_Dtor(prevn, 1);
        }
        crt_free(h);
    }
    return asset; // 0x004ca727 MOV EAX,EBX

    // ================= failure tails (each exactly as in the listing) =================
fail_sys_create: // 0x004ca734 (sysmem CreateSurface hr != 0)
    Stratosphere_FatalErrorBox(kStrCreateSurfFailedFmt, DD_ErrorString(hr));
    CImageFrame_DestroyChain(head);
    crt_free(head);
    DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2])
        Entry_Destroy((void *)(uintptr_t)asset[2], 3); // double-handling - BUG KEPT
    goto tail_destroy_asset;

fail_sys_qi: // 0x004ca785 (QI to surface-side iface failed: NO box, entry[0] not written)
    CImageFrame_DestroyChain(head);
    crt_free(head);
    DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2])
        Entry_Destroy((void *)(uintptr_t)asset[2], 3);
    goto tail_destroy_asset;

fail_lock: // 0x004ca808 (desc2 fill vtbl+0x64 failed): Release entry[idx][0], msg ECX=0.
    // Quirk kept: here the chain is destroyed AFTER the asset was zeroed and freed
    // (0x004ca87e-0x004ca89d; head re-read from [E+0x10] with the pushed EBX live).
    ComRelease((void *)(uintptr_t)entry[0]);
    Stratosphere_FatalErrorBox(kStrLockSurfFailedFmt, DD_ErrorString(0));
    DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2])
        Entry_Destroy((void *)(uintptr_t)asset[2], 3);
    asset[0] = asset[1] = asset[2] = asset[3] = 0; // 0x004ca87f-0x004ca887
    crt_free(asset);                               // 0x004ca88a
    CImageFrame_DestroyChain(head);                            // 0x004ca898
    crt_free(head);                                // 0x004ca89e
    return 0;

fail_pal: // 0x004ca8b3 (palette-create vtbl+0x14 failed): Release entry[idx][0], ECX=0
    ComRelease((void *)(uintptr_t)entry[0]);
    Stratosphere_FatalErrorBox(kStrCreatePaletteFailedFmt, DD_ErrorString(0));
    CImageFrame_DestroyChain(head);
    crt_free(head);
    DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2])
        goto tail_entry_destroy3; // 0x004cac7f
    goto tail_destroy_asset;      // 0x004cada6

fail_setpal: // 0x004ca93f (SetPalette vtbl+0x7c failed): Release([E+0x34]) then entry[idx][0]
    ComRelease(palObj);
    ComRelease((void *)(uintptr_t)entry[0]);
    Stratosphere_FatalErrorBox(kStrSetPaletteFailedFmt, DD_ErrorString(0));
    DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2])
        Entry_Destroy((void *)(uintptr_t)asset[2], 3);
    asset[0] = asset[1] = asset[2] = asset[3] = 0; // zeroed BEFORE the chain destroy (0x004ca9c0)
    crt_free(asset);
    CImageFrame_DestroyChain(head);
    crt_free(head);
    return 0;

fail_qi_tex2: // 0x004ca9f4 (QI entry[0] -> entry[1] failed): Release entry[idx][0]; chain is
              // freed with the success-tail unlink, NOT the recursive destroyer.
    ComRelease((void *)(uintptr_t)entry[0]);
    Stratosphere_FatalErrorBox(kStrCreateTexObjFailedFmt, DD_ErrorString(0));
    { // 0x004caa20-0x004caa7b: unlink-and-free head (same shape as the success tail)
        ImgNode *h = head;
        if (h->pixels)
            crt_free(h->pixels);
        if (h->palette)
            crt_free(h->palette);
        ImgNode *nextn = h->next, *prevn = h->prev;
        h->pixels = h->palette = 0;
        h->height = h->width = 0;
        if (nextn) {
            nextn->prev = 0;
            if (h->next)
                Node_Dtor(nextn, 1);
        }
        if (prevn) {
            prevn->next = 0;
            if (h->prev)
                Node_Dtor(prevn, 1);
        }
        crt_free(h);
    }
    DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2]) { // 0x004caac4/0x004caad5: Ehvec_Dtor(entries, 0xc, cnt, &0x4cadd0) + free
        Ehvec_Dtor((void *)(uintptr_t)asset[2], 0xc, ((int *)(uintptr_t)asset[2])[-1],
                   (ChainDtorFn)s_dtor4cadd0);
        crt_free((void *)((int *)(uintptr_t)asset[2] - 1));
    }
    goto tail_destroy_asset;

fail_vid_create: // 0x004cab0d: box first, then Release the sysmem pair in entry[idx]
    Stratosphere_FatalErrorBox(kStrCreateSurfFailedFmt, DD_ErrorString(hr));
    ReleaseEntryPair((void *)(uintptr_t)asset[2], idx);
    DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2])
        goto tail_entry_destroy3;
    goto tail_destroy_asset;

fail_vid_qi: // 0x004cab97 (hr checked after Release): Release the pair; the block pointer is
             // stashed in [E+0x30] across the destroy loop, clobbering the colorKey local.
    Stratosphere_FatalErrorBox(kStrQISurfFailedFmt, DD_ErrorString(hrQI));
    ReleaseEntryPair((void *)(uintptr_t)asset[2], idx);
    if (asset[2])
        DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2])
        goto tail_entry_destroy3;
    goto tail_destroy_asset;

fail_vid_qi2: // 0x004cac0c: Release entry[idx][0] ONLY (entry[1] may hold the failed QI's
              // leftovers untouched); box; destroy; tail.
    ComRelease((void *)(uintptr_t)entry[0]);
    Stratosphere_FatalErrorBox(kStrCreateTexObjFailedFmt, DD_ErrorString(0));
    DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2])
        goto tail_entry_destroy3;
    goto tail_destroy_asset;

fail_vid_load: // 0x004caca7: box and return WITHOUT freeing anything - BUG KEPT.
    Stratosphere_FatalErrorBox(kStrNoHwTextureLoad);
    return 0;

fail_vid_gsd: // 0x004cacc1: same leak.
    Stratosphere_FatalErrorBox(kStrNoSurfDescription);
    return 0;

fail_vid_caps: // 0x004cacdb: same leak.
    Stratosphere_FatalErrorBox(kStrOutOfVideoMemory);
    return 0;

fail_handle: // 0x004cacf5: Release the pair (ECX = handle hr for the message), chain destroy,
             // entries destroy + Ehvec_Dtor, then asset.
    ReleaseEntryPair((void *)(uintptr_t)asset[2], idx);
    Stratosphere_FatalErrorBox(kStrGetTexHandleFailedFmt, DD_ErrorString(hr));
    CImageFrame_DestroyChain(head);
    crt_free(head);
    DestroyAllEntriesAndFree((void *)(uintptr_t)asset[2]);
    if (asset[0])
        crt_free((void *)(uintptr_t)asset[0]);
    if (asset[2]) {
        Ehvec_Dtor((void *)(uintptr_t)asset[2], 0xc, ((int *)(uintptr_t)asset[2])[-1],
                   (ChainDtorFn)s_dtor4cadd0);
        crt_free((void *)((int *)(uintptr_t)asset[2] - 1));
    }
    goto tail_destroy_asset;

tail_entry_destroy3: // 0x004cac7f
    Entry_Destroy((void *)(uintptr_t)asset[2], 3);
tail_destroy_asset: // 0x004cada6
    asset[0] = asset[1] = asset[2] = asset[3] = 0;
    crt_free(asset);
    return 0;
}

// Hook registration. Signature: the first 5 bytes of original/strat.exe at 0x004ca100
// ("SUB ESP,0x5a0", packet Section A line 143: 81eca0050000).
RE_REPLACE_SIG(0x004ca100, Texture_Create8BitAssetFromFile, "asource/explore_world.cpp",
               "81eca00500");
