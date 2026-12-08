// Rebuilt from strat.exe v1.00: texture/material asset lists and the video-memory texture
// upgrade. Packet: decomp/aistudio_chunks/rebuild_packets/M059_explore_world_init.txt.
// All asm in this file was read from that packet (or decomp/strat_all.asm) this session.
//
// Rebuilt here:
//   0x004c83a0 CD3DExecuteBufferTriangleExtractor_Construct
//   0x004c85a0 CD3DExecuteBufferTriangleExtractor_Destruct
//   0x004c8920 STextureFrame_Destroy            (12-byte {surf, texture, handle} entry dtor)
//   0x004c89c0 CMaterialAsset_DestroyList
//   0x004c8aa0 CTextureAsset_DestroyList
//   0x004c9930 TextureEntry_UploadToVideoMemory (+ display-loss backup, see texture_restore.cpp)
//   0x004c9a60 Palette_Convert24To16
//   0x004cadd0 STextureFrame_ReleaseInterfaces
//   0x004cae10 CImageFrame_DestroyChain
//   0x004cb9c0 Texture_CreateAssetFromFile      (dispatcher + name-record fix)
//
// Layouts (all verified from the asm cited above):
//   texture asset object (0x10): {0: name (heap string, owned), 4: dword, 8: entry array, 0xc: next}
//       entry array block: [arr-4] = entry count, 12-byte entries {0:IDirectDrawSurface,
//       4:IDirect3DTexture, 8:handle}; the block is allocated at arr-4 and free()d there.
//   material asset node (0x14): {0: name (heap string), 4/8: dwords, 0xc: IDirect3DMaterial,
//       0x10: next}
//   list heads: 0x005bdd78 materials, 0x005bdd7c textures. After either DestroyList the
//   current-material state (0x005be0b8..0x005be0f0) is reset.
//   image frame node (0x4cae10): {0,4: dwords, 0xc/0x10: heap buffers, 0x14/0x18: chain links}
#include "texture_asset.h"
#include "../data/globals.h"
#include "strat.h"
#include <string.h>

namespace {

// CRT inside strat.exe (cdecl). free = 0x00523220 (every free() call site in this packet's asm).
// malloc / realloc / memmove: call sites 0x004c8410 (PUSH n, ADD ESP,4), 0x004c84d1
// (PUSH ptr,n, ADD ESP,8) and 0x004c8533 (3 args, ADD ESP,0xc).

// COM helpers: vtable slot calls as C-style COM (this pushed as first arg, stdcall pops).
// Same pattern as src/game/texture_restore.cpp.
void ComAddRef(void *o)
{
    typedef unsigned long(__stdcall *Fn)(void *);
    ((Fn)(*(void ***)o)[1])(o);
}
void ComRelease(void *o)
{
    typedef unsigned long(__stdcall *Fn)(void *);
    ((Fn)(*(void ***)o)[2])(o);
}
void **VT(void *o) { return *(void ***)o; }

// GUIDs used by TextureEntry_UploadToVideoMemory (PUSH imm at 0x004c9977 / 0x004c99a8).
const void *const s_iidSurf = g_iid_53b7f0;     // QI of the new video surface
const void *const s_iidTex  = g_iidTex2_53b8c0; // QI of the IDirect3DTexture

// g_GreenBitMask_574ae4 (globals.h): green-channel mask of the active 16-bit format;
// 0x7e0 selects RGB565, else ARGB1555. g_bWindowedMode_574b44: nonzero = the 16-bit
// texture path is active (test at 0x004cb9c2). (D task: both now in globals.h.)

// Reset the current-material state globals after a material/texture list destroy
// (identical tail in 0x004c89c0 at 0x004c8a4d and 0x004c8aa0 at 0x004c8bd1).
void ResetCurrentMaterialState()
{
    g_MatR = 0;
    g_MatG = 0;
    g_MatB = 0;
    g_CurMatTex0_5be0c8 = 0;
    g_CurMatTex1_5be0cc = 0;
    g_CurMatTex2_5be0d0 = 0;
    g_CurMatHandle0_5be0d8 = 0;
    g_CurMatHandle1_5be0dc = 0;
    g_CurMatHandle2_5be0e0 = 0;
    g_CurMatFlag0_5be0e8 = 0;
    g_CurMatFlag1_5be0ec = 0;
    g_CurMatFlag2_5be0f0 = 0;
}

} // anonymous namespace

// ============================================================================
// 0x004c8920: thiscall(ECX = entry {surf, tex, handle}), stack = flags (RET 4), returns ECX.
// flags&2: ECX = first entry of an array whose count is at [ECX-4]; releases entry.texture then
// entry.surface for every entry (last to first), zeroes each entry and frees the block at ECX-4.
// flags&1: also free() the single object. Otherwise only the interfaces are released/zeroed.
// ============================================================================
void *__attribute__((thiscall)) STextureFrame_Destroy(void *self, unsigned flags)
{
    uint32_t *e = (uint32_t *)self;
    if (flags & 2) {
        int n = (int)((int *)self)[-1]; // entry count, stored in the block header at arr-4
        for (int i = n; i > 0; i--) {
            uint32_t *en = e + (i - 1) * 3;
            if (en[1])
                ComRelease((void *)en[1]);
            if (en[0])
                ComRelease((void *)en[0]);
            en[0] = en[1] = en[2] = 0;
        }
        crt_free((int *)self - 1); // free the block at arr-4
        return self;
    }
    if (e[1])
        ComRelease((void *)e[1]);
    if (e[0])
        ComRelease((void *)e[0]);
    e[0] = e[1] = e[2] = 0;
    if (flags & 1)
        crt_free(self);
    return self;
}

// ============================================================================
// 0x004cadd0: thiscall(ECX = entry {surf, tex, handle}), RET 0.
// Releases the texture then the surface and zeroes the entry (no free).
// ============================================================================
void __attribute__((thiscall)) STextureFrame_ReleaseInterfaces(void *self)
{
    uint32_t *e = (uint32_t *)self;
    if (e[1])
        ComRelease((void *)e[1]);
    if (e[0])
        ComRelease((void *)e[0]);
    e[0] = e[1] = e[2] = 0;
}

// ============================================================================
// 0x004c83a0: thiscall(ECX = this, stack = IDirect3DExecuteBuffer*), RET 4, returns this.
// Stores the (AddRef'ed) execute buffer at this+0, GetExecuteData (vtable +0x1c) and Lock
// (+0x10); scans the locked opcode list (0x0b = end, 3 = triangle) recording
// {vertexCount, offset} 8-byte spans into a freshly malloc'ed CDynArray at this+8
// (elem 8, capacity 8, growBy 8, bZeroInit 0); accumulates the vertex total at this+4
// even when the array write fails; Unlock (+0x14); zeroes this+0xc/this+0x10. Any COM
// failure short-circuits to `return this` (no Unlock if Lock failed).
// ============================================================================
void *__attribute__((thiscall)) CD3DExecuteBufferTriangleExtractor_Construct(void *self, void *eb)
{
    uint32_t *v = (uint32_t *)self;
    unsigned desc[12]; // D3DEXECUTEBUFFERDESC; only dwSize initialized, like the original
    unsigned lockv[5]; // {0x14,0,0,0,0}; d4 = locked data after Lock

    v[0] = (uint32_t)eb;
    v[1] = 0; // vertex total (this+4)
    ComAddRef(eb); // 0x004c83b9: [vtable+0x04], object pushed first

    desc[0] = 0x30;
    // GetExecuteData: [vtable+0x1c](eb, &desc); failure -> return this (0x004c83d3).
    if (((unsigned long(__stdcall *)(void *, void *))VT(eb)[0x1c / 4])(eb, desc) != 0)
        return self;

    lockv[0] = 0x14;
    lockv[1] = lockv[2] = lockv[3] = lockv[4] = 0;
    // Lock: [vtable+0x10](eb, &lockv); failure -> return this, no Unlock (0x004c8406).
    if (((unsigned long(__stdcall *)(void *, void *))VT(eb)[0x10 / 4])(eb, lockv) != 0)
        return self;

    // CDynArray header (0x18) + one 0x40-byte block: {data,count=0,elem=8,cap=8,growBy=8,zero=0}.
    uint32_t *dyn = (uint32_t *)crt_malloc(0x18);
    if (dyn) {
        uint32_t *db = (uint32_t *)crt_malloc(0x40);
        dyn[0] = (uint32_t)db; // 0x004c842e stores even the null
        if (!db) {
            crt_free(dyn);
            dyn = 0;
        } else {
            dyn[1] = 0;
            dyn[2] = 8;
            dyn[3] = 8;
            dyn[4] = 8;
            dyn[5] = 0; // bZeroInit: keeps the grow path's zero-tail from running
        }
    }
    v[2] = (uint32_t)dyn;

    unsigned char *start = (unsigned char *)(uintptr_t)lockv[4] + desc[3];
    unsigned char *end = start + desc[4];
    unsigned char *p = start;
    if (p < end) { // JNC at 0x004c8470 skips the scan when start >= end (unsigned)
        for (;;) {
            unsigned char op = p[0];
            if (op == 0x0b) // end-of-opcodes
                break;
            if (op == 3) { // D3DOP_TRIANGLE
                unsigned entry[2];
                entry[0] = *(uint16_t *)(p + 2);            // vertex count (WORD at +2)
                // 0x004c8498..9e: MOV EDX,[ESP+0x14] = the RAW locked pointer
                // lockv[4] (saved at 0x004c845f BEFORE desc[3] was added), so the
                // span offset is measured from the execute-buffer base, not from
                // start = lockv[4]+desc[3]. +4 skips the TRIANGLEOP_dwStartIndex...
                entry[1] = (unsigned)(p - (const unsigned char *)(uintptr_t)lockv[4]) + 4;
                if (dyn) {
                    unsigned saved = dyn[1]; // count (also live count: grow leaves it alone)
                    if (dyn[1] == dyn[3]) { // count == capacity: realloc(data, (cap+growBy)*elem)
                        unsigned grow = dyn[4];
                        unsigned elem = dyn[2];
                        uint32_t *nb = (uint32_t *)crt_realloc((void *)dyn[0], (dyn[3] + grow) * elem);
                        if (!nb) { // realloc failed: entry dropped, total still accumulates
                            goto add_total;
                        }
                        dyn[0] = (uint32_t)nb;
                        dyn[3] += grow;
                        if (dyn[5]) // bZeroInit: zero the new tail (0x004c84f3-0x004c8508);
                            memset((char *)nb + (dyn[3] - grow) * elem, 0, grow * elem); // never runs here
                    }
                    // make-room shuffle at 0x004c852e: length (count-saved)*elem is always 0
                    crt_memmove((char *)dyn[0] + (saved + 1) * dyn[2],
                                (char *)dyn[0] + saved * dyn[2],
                                (dyn[1] - saved) * dyn[2]);
                    memcpy((char *)dyn[0] + dyn[1] * dyn[2], entry, dyn[2]); // 8-byte entry
                    dyn[1]++;
                }
            add_total:
                v[1] += *(uint16_t *)(p + 2); // vertex total (this+4), 0x004c8552
            }
            // step: +2 WORD count * +1 BYTE + 4
            p += *(uint16_t *)(p + 2) * (unsigned)p[1] + 4;
            if (p >= end)
                break;
        }
    }

    // Unlock: [vtable+0x14](eb) (0x004c857e), then this+0xc / this+0x10 = 0.
    ((unsigned long(__stdcall *)(void *))VT(eb)[0x14 / 4])(eb);
    v[3] = 0;
    v[4] = 0;
    return self;
}

// ============================================================================
// 0x004c85a0: thiscall(ECX = this), RET 0.
// Destroys the triangle-span CDynArray at this+8 (free data ptr, then the header) and
// Releases the IDirect3DExecuteBuffer at this+0.
// ============================================================================
void __attribute__((thiscall)) CD3DExecuteBufferTriangleExtractor_Destruct(void *self)
{
    uint32_t *v = (uint32_t *)self;
    uint32_t *dyn = (uint32_t *)v[2]; // this + 0x8
    if (dyn) {
        if (dyn[0])
            crt_free((void *)dyn[0]);
        crt_free(dyn);
    }
    void *eb = (void *)v[0];
    if (eb)
        ComRelease(eb);
}

// ============================================================================
// 0x004cae10: thiscall(ECX = image frame node), RET 0, recursive.
// Frees the two pixel buffers (+0xc, +0x10), zeroes the node's own fields, then walks both
// chain links: clears the neighbour's back-pointer, destroys the neighbour's sub-chain and
// frees the neighbour node itself.
// ============================================================================
void __attribute__((thiscall)) CImageFrame_DestroyChain(void *self)
{
    uint32_t *n = (uint32_t *)self;
    if (n[4])
        crt_free((void *)n[4]); // +0x10
    if (n[3])
        crt_free((void *)n[3]); // +0xc
    n[4] = n[3] = n[1] = n[0] = 0;
    if (n[5]) { // +0x14 -> forward node
        uint32_t *fwd = (uint32_t *)n[5];
        fwd[6] = 0; // clear forward node's back-pointer (+0x18)
        CImageFrame_DestroyChain(fwd);
        crt_free(fwd);
    }
    if (n[6]) { // +0x18 -> other-side node
        uint32_t *o = (uint32_t *)n[6];
        o[5] = 0; // clear its back-pointer (+0x14)
        CImageFrame_DestroyChain(o);
        crt_free(o);
    }
}

// Destroy one material asset node: free name, Release material, zero node, free node.
// (Body shared by the two blocks of 0x004c89c0 at 0x004c89d1 / 0x004c8a11.)
void MaterialNode_Destroy(uint32_t *node)
{
    uint32_t *v = node;
    if (v[0])
        crt_free((void *)v[0]);
    void *mat = (void *)v[3]; // +0xc
    v[0] = 0;
    v[1] = 0;
    v[2] = 0;
    if (mat)
        ComRelease(mat);
    v[3] = 0;
    v[4] = 0;
    crt_free(node);
}

// ============================================================================
// 0x004c89c0: thiscall(ECX = &material list head, i.e. 0x005bdd78), RET 0.
// Frees every CMaterialAsset node (0x14): name string, IDirect3DMaterial Release, node itself;
// clears the head and resets the current-material state globals.
// ============================================================================
void __attribute__((thiscall)) CMaterialAsset_DestroyList(void **head)
{
    uint32_t *node = (uint32_t *)*head;
    while (node) {
        uint32_t *next = (uint32_t *)node[4]; // +0x10
        MaterialNode_Destroy(node);
        node = next;
    }
    *head = 0;
    ResetCurrentMaterialState();
}

// Destroy one texture asset node: free name, release+zero every entry of the array
// (block at arr-4), zero node, free node. (Body of the two blocks of 0x004c8aa0.)
void TextureNode_Destroy(uint32_t *node)
{
    uint32_t *v = node;
    if (v[0])
        crt_free((void *)v[0]);
    uint32_t *arr = (uint32_t *)v[2]; // +8
    if (arr) {
        int n = (int)arr[-1];
        for (int i = n; i > 0; i--) {
            uint32_t *en = arr + (i - 1) * 3;
            if (en[1])
                ComRelease((void *)en[1]);
            if (en[0])
                ComRelease((void *)en[0]);
            en[0] = en[1] = en[2] = 0;
        }
        crt_free(arr - 1);
    }
    v[0] = 0;
    v[1] = 0;
    v[2] = 0;
    v[3] = 0;
    crt_free(node);
}

// ============================================================================
// 0x004c8aa0: thiscall(ECX = &texture list head, i.e. 0x005bdd7c), RET 0.
// Frees every texture asset object and its 12-byte entry arrays (interfaces released
// texture-first per entry), clears the head and resets the current-material state globals.
// ============================================================================
void __attribute__((thiscall)) CTextureAsset_DestroyList(void **head)
{
    uint32_t *node = (uint32_t *)*head;
    while (node) {
        uint32_t *next = (uint32_t *)node[3]; // +0xc
        TextureNode_Destroy(node);
        node = next;
    }
    *head = 0;
    ResetCurrentMaterialState();
}

// ============================================================================
// 0x004c9a60: fastcall(ECX = 768-byte RGB palette, EDX = 256 ushort out), RET 0.
// g_GreenChannelMask == 0x7e0: RGB565 ((r&0xf8)<<5 | g&0xfc)<<3 | b>>3, zero -> 0x821.
// Otherwise ARGB1555 ((r&0xf8)<<5 | g&0xf8)<<2 | b>>3, zero -> 0x421, nonzero gets bit 15.
// ============================================================================
void __attribute__((fastcall)) Palette_Convert24To16(const unsigned char *pal, unsigned short *out)
{
    if (g_GreenBitMask_574ae4 == 0x7e0) {
        for (int i = 0; i < 256; i++) {
            unsigned v = (((unsigned)(pal[i * 3] & 0xf8) << 5) | (unsigned)(pal[i * 3 + 1] & 0xfc)) << 3 |
                         (unsigned)(pal[i * 3 + 2] >> 3);
            out[i] = (unsigned short)(v ? v : 0x821);
        }
    } else {
        for (int i = 0; i < 256; i++) {
            unsigned v = (((unsigned)(pal[i * 3] & 0xf8) << 5) | (unsigned)(pal[i * 3 + 1] & 0xf8)) << 2 |
                         (unsigned)(pal[i * 3 + 2] >> 3);
            if (v == 0)
                out[i] = 0x421;
            else
                out[i] = (unsigned short)(v | 0x8000);
        }
    }
}

// 0x004c9930 stack parameter: the surface desc passed by value (RET 0x6c pops it).
struct SurfDesc6c {
    unsigned d[27];
};

// ============================================================================
// 0x004c9930: fastcall(ECX = &entry.surface, EDX = &entry.texture, stack = 0x6c desc by value),
// RET 0x6c. entry = 12-byte {surf, texture, handle}; both slots hold the SYSTEM-memory pair.
// CreateSurface(g_pSfcFactory_5fe224, &desc) -> QI(IID @0x53b7f0) -> QI(IID @0x53b8c0) ->
// texture.Load(texture, old sys texture) -> Release both old sys interfaces -> store the new
// video pair -> GetSurfaceDesc on the new surface; returns (desc.dwCaps4 >> 14) & 1 (0 on any
// failure). Called only from 0x004c9b10 at 0x004c9dba. Adds the display-loss backup
// (keep the sys pair alive) that RE_WRAP Hook_Upgrade used to provide.
// ============================================================================
int __attribute__((fastcall)) TextureEntry_UploadToVideoMemory(void **surfSlot, void **texSlot, SurfDesc6c desc)
{
    void *oldSurf = surfSlot ? *surfSlot : 0;
    void *oldTex = texSlot ? *texSlot : 0;
    // Display-loss fix: keep a reference to the system-memory pair - these textures' pixels
    // come from an already-closed stream, so they can only be re-uploaded from a backup.
    if (oldSurf)
        ComAddRef(oldSurf);
    if (oldTex)
        ComAddRef(oldTex);

    void *dd = g_pSfcFactory_5fe224; // 0x005fe224
    void *surf = 0, *a = 0, *tex = 0;
    unsigned long hr;
    int ret = 0;
    // IDirectDraw::CreateSurface (vtable +0x18 as used by the game): (this, desc, &surf, 0)
    hr = ((unsigned long(__stdcall *)(void *, void *, void **, void *))VT(dd)[0x18 / 4])(dd, &desc, &surf, 0);
    if (hr != 0)
        goto fail_refs;

    hr = ((unsigned long(__stdcall *)(void *, const void *, void **))VT(surf)[0])(surf, s_iidSurf, &a);
    if (hr != 0) {
        ComRelease(surf);
        goto fail_refs;
    }
    ComRelease(surf); // the CreateSurface reference; 'a' owns the slot pair now

    hr = ((unsigned long(__stdcall *)(void *, const void *, void **))VT(a)[0])(a, s_iidTex, &tex);
    if (hr != 0) {
        ComRelease(a);
        goto fail_refs;
    }

    // IDirect3DTexture::Load (vtable +0x18): upload from the system-memory texture.
    hr = ((unsigned long(__stdcall *)(void *, void *))VT(tex)[0x18 / 4])(tex, oldTex);
    if (hr != 0) {
        ComRelease(a);
        ComRelease(tex);
        goto fail_refs;
    }

    // Success: drop the caller's references on the old system pair and store the video pair.
    ComRelease(oldTex);
    ComRelease(oldSurf);
    *texSlot = tex;
    *surfSlot = a;

    memset(&desc, 0, sizeof(desc));
    desc.d[0] = 0x6c;
    // GetSurfaceDesc (IDirectDrawSurface vtable +0x58) on the new surface.
    hr = ((unsigned long(__stdcall *)(void *, SurfDesc6c *))VT(a)[0x58 / 4])(a, &desc);
    ret = hr == 0 ? (int)((desc.d[26] >> 14) & 1) : 0; // dword at desc + 0x68, read at 0x004c9a43
    // Backup exactly like the old Hook_Upgrade wrapper: keep the sys pair only when the
    // original returns nonzero (so a caps-bit-0 result also drops the pair).
    if (ret)
        TextureFix_RecordBackup(surfSlot, oldSurf, oldTex); // takes over the AddRefs above
    else if (oldTex || oldSurf) {
        if (oldTex)
            ComRelease(oldTex);
        if (oldSurf)
            ComRelease(oldSurf);
    }
    return ret;

fail_refs:
    if (oldTex)
        ComRelease(oldTex);
    if (oldSurf)
        ComRelease(oldSurf);
    return 0;
}

// 0x004cae90 (16-bit path) / 0x004ca100 (8-bit path): the original texture asset loaders,
// rebuilt in a later M059 chunk; still callable as original machine code (RET 0, verified at
// the call site 0x004a789d which performs no stack cleanup).
typedef void *(*__attribute__((fastcall)) TexLoaderFn)(char *name, int flag);
#define Texture_LoadAsset16 RE_FUNC(TexLoaderFn, 0x004cae90)
#define Texture_LoadAsset8  RE_FUNC(TexLoaderFn, 0x004ca100)

// ============================================================================
// 0x004cb9c0: fastcall(ECX = name, EDX = flag), RET 0 (tail JMP dispatch).
// Jumps to 0x004cae90 when g_Texture16BitPath != 0, else to 0x004ca100. The rebuild calls
// the loader and then records name->flag for the display-loss restore path (the logic the
// RE_WRAP Hook_TexCreate used to add; trace under STRAT_RE_TRACE_SURFACE=1).
// ============================================================================
void *__attribute__((fastcall)) Texture_CreateAssetFromFile(char *name, int flag)
{
    void *r = g_bWindowedMode_574b44 ? Texture_LoadAsset16(name, flag) : Texture_LoadAsset8(name, flag);
    TextureFix_OnCreate(r, name, flag);
    return r;
}

// ============================================================================
// Registration. Signatures are the exact first bytes of original/strat.exe (packet Section A);
// check_hooks.py verifies them at build time and re_install_all re-checks at patch time.
// 0x004c9930/0x004cb9c0 previously ran under RE_WRAP in texture_restore.cpp; the fix logic now
// lives inside these rebuilds.
// ============================================================================
RE_REPLACE_SIG(0x004c83a0, CD3DExecuteBufferTriangleExtractor_Construct, "asource/explore_world.cpp", "83ec588b44");
RE_REPLACE_SIG(0x004c85a0, CD3DExecuteBufferTriangleExtractor_Destruct, "asource/explore_world.cpp", "56578bf98b");
RE_REPLACE_SIG(0x004c8920, STextureFrame_Destroy, "asource/explore_world.cpp", "538a5c2408");
RE_REPLACE_SIG(0x004c89c0, CMaterialAsset_DestroyList, "asource/explore_world.cpp", "53558be956");
RE_REPLACE_SIG(0x004c8aa0, CTextureAsset_DestroyList, "asource/explore_world.cpp", "83ec0c5355");
RE_REPLACE_SIG(0x004c9930, TextureEntry_UploadToVideoMemory, "asource/explore_world.cpp", "83ec0ca124");
RE_REPLACE_SIG(0x004c9a60, Palette_Convert24To16, "asource/explore_world.cpp", "a1e44a5700");
RE_REPLACE_SIG(0x004cadd0, STextureFrame_ReleaseInterfaces, "asource/explore_world.cpp", "568bf18b46");
RE_REPLACE_SIG(0x004cae10, CImageFrame_DestroyChain, "asource/explore_world.cpp", "53568bf133");
RE_REPLACE_SIG(0x004cb9c0, Texture_CreateAssetFromFile, "asource/explore_world.cpp", "a1444b5700");
