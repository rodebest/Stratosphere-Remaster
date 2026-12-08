// Differential self-tests for the palette/texture code (src/game/texture_asset.cpp).
// See src/core/selftest.h.
#include "../core/selftest.h"
#include <string.h>

typedef void (__attribute__((fastcall)) *PalCvt_t)(uint8_t *, uint16_t *);
// 0x004c9a60: fastcall(ECX = 768-byte 24-bit RGB palette, EDX = 256 ushort out),
// plain RET. Branch on the pixel-format global [0x00574ae4] == 0x7e0
// (0x004c9a60-0x004c9a6c):
//  565 path (0x004c9a70-0x004c9ab2): out = ((r&0xf8)<<5 | g&0xfc)<<3 | b>>3;
//      stored value 0 -> forced 0x821 (0x004c9aa6).
//  555 path (0x004c9ab7-0x004c9b01): out = ((r&0xf8)<<5 | g&0xf8)<<2 | b>>3;
//      value 0 -> 0x421 (0x004c9aed), else OR AH,0x80 sets the high bit
//      (0x004c9af4). The selector global is written with the SAME value on both
//      sides before the call (.data/.bss is reset per side), so both branches
//      get exercised across cases. Zero-ish palette entries hit the force paths.
RE_SELFTEST(0x004c9a60, "Palette_Convert24To16", 100)
{
    uint8_t *pal = (uint8_t *)st.buf(0, 768);
    st.fill(pal, 768);
    uint16_t *out = (uint16_t *)st.buf(1, 256 * 2);
    st.fill(out, 512);
    for (int i = 0; i < 6; i++) {          // force entries that convert to 0
        int e = (int)st.range(0, 255);
        if (st.range(0, 1)) {
            pal[e * 3] = 0; pal[e * 3 + 1] = 0; pal[e * 3 + 2] = 0;
        } else {                            // low nibbles only: zero after the masks
            pal[e * 3] = (uint8_t)st.range(0, 7);
            pal[e * 3 + 1] = (uint8_t)st.range(0, 3);
            pal[e * 3 + 2] = (uint8_t)st.range(0, 7);
        }
    }
    *(uint32_t *)0x00574ae4 = st.range(0, 1) ? 0x7e0u : st.rand();
    st.call<PalCvt_t>(pal, out);
}

// ---- M136ae final chunk (session 534): the 9 blind texture_asset fns -------------------------
// Heap fixture via the 1998 CRT malloc thunk 0x005230f0 (st_terrain.cpp:801 recipe): the dtor
// frees through 0x00523220 (crt_free) on the original side and crt_free on the rebuilt side, so
// the blocks must come from the same 1998 allocator. Heap-valued buffer fields are side-local:
// zero them after the call before the raw buffers are compared (st_terrain pattern).
#define ST_TA_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0)

// 0x004c85a0 CD3DExecuteBufferTriangleExtractor_Destruct: thiscall(ECX = this), plain RET
// (asm 0x004c85a0..0x004c85d1 this session): dyn = [this+8]; if dyn: free([dyn]) when [dyn]!=0
// (0x004c85b2), free(dyn) (0x004c85bb); then eb = [this+0]: CALL [[eb]+8] with PUSH eb and NO
// ADD ESP -> the Release's this is the VTABLE, eb travels as the pushed arg, callee pops (the
// st_terrain.cpp:2316-2322 note for the identical call in 0x004c8090/0x004c85a0).
static void __attribute__((thiscall)) st_ta_release_stub(void *vt, void *obj)
{
    (void)vt;                                   // this = the vtable (see above)
    ((uint32_t *)obj)[1] = 0x52454C35u;         // 'REL5' marker in the mock object (st.buf)
}
typedef void (__attribute__((thiscall)) *ExtDtor_t)(void *);
RE_SELFTEST(0x004c85a0, "CD3DExecuteBufferTriangleExtractor_Destruct", 32)
{
    st.ignore(0x0056f920, 0x400);               // 1998-heap control block churns every case
    uint32_t *e = (uint32_t *)st.buf(0, 0x10);  // extractor self (+0 eb, +8 dyn)
    st.fill(e, 0x10);
    uint32_t *mb = (uint32_t *)st.buf(1, 0x30); // mock eb obj(+0) + vtable(+0x10, 6 slots)
    st.fill(mb, 0x30);
    uint32_t *mbvt = mb + 0x10 / 4;
    mb[0] = (uint32_t)(uintptr_t)mbvt;
    for (int s = 0; s < 6; s++)
        mbvt[s] = (uint32_t)(uintptr_t)&st_ta_release_stub; // only slot +8 is reached
    uint32_t arm = st.range(0, 2);              // 0 no dyn, 1 header only, 2 data + header
    uint32_t *dyn = 0;
    if (arm) {
        dyn = (uint32_t *)ST_TA_MALLOC(0x10);
        st.ret(dyn != 0);
        if (arm == 2) {
            uint32_t *data = (uint32_t *)ST_TA_MALLOC(0x10);
            st.ret(data != 0);
            dyn[0] = (uint32_t)(uintptr_t)data; // freed FIRST (0x004c85b2), then the header
        }
    }
    e[0] = (uint32_t)(uintptr_t)mb;             // st.buf address: same on both sides
    e[2] = (uint32_t)(uintptr_t)dyn;            // heap: the dtor frees it on both sides
    st.call<ExtDtor_t>(e);
    e[2] = 0;                                   // side-local heap pointer -> blank it
}

// 0x004c8920 STextureFrame_Destroy (asm 0x004c8920..0x004c89b6 THIS session): thiscall
// (ECX = entry, EBP), flags = BYTE at E+0x4 (MOV BL, TEST BL,0x2 / TEST BL,0x1 - high bytes
// ignored), RET 0x4, returns EAX = EBP.
//  flags&2 (0x004c892f-0x004c8974): ARRAY mode: cnt = [EBP-4]; walk cnt entries of 12 from
//      the END (ESI = EBP+cnt*12, [ESI-8] = entry+4 first, then [ESI] = entry+0; SUB ESI,0xc);
//      each non-null -> CALL [[p]+8] PUSH p, callee pops (this = vtable); zero entry[0],[1],[2]
//      (0x004c895e-0x004c8963); cnt<=0 -> JS skips the walk (0x004c893a); then ALWAYS
//      free(EBP-4) (PUSH LEA [EBP-4] / CALL 0x00523220 at 0x004c896b) -> the array MUST be a
//      1998-CRT block whose base is EBP-4.
//  flags&2 == 0 (0x004c897d-0x004c89b6): Release [EBP+4] then [EBP+0] (same vtable+8 form);
//      zero +0/+4/+8; if flags&1: free(EBP) (0x004c89a8).
// Mock objects are st.buf (same address both sides): the Release stub writes the 'REL5'
// marker at obj+4, and with flags==0 the zeroed entry stays in st.buf -> raw-compared.
typedef void *(__attribute__((thiscall)) *SFrameDestroy_t)(void *entry, uint32_t flags);
static void *st_ta_mock(re_st_ctx &st, int slot)   // {obj, vtable}: all slots = release stub
{
    // obj 0x10 + 6 vtable slots (0x18) = 0x28: the 0x20 first tried overran the st.buf slot
    uint32_t *mb = (uint32_t *)st.buf(slot, 0x30);
    st.fill(mb, 0x30);
    uint32_t *vt = mb + 4;
    for (int s = 0; s < 6; s++)
        vt[s] = (uint32_t)(uintptr_t)&st_ta_release_stub;
    mb[0] = (uint32_t)(uintptr_t)vt;
    return mb;
}
RE_SELFTEST(0x004c8920, "STextureFrame_Destroy", 48)
{
    st.ignore(0x0056f920, 0x400);
    void *surfObj = st_ta_mock(st, 1);            // entry[0] release target
    void *texObj = st_ta_mock(st, 2);             // entry[1] release target
    uint32_t arm = st.range(0, 3);                // 0/1 scalar (bit0 = free), 2/3 array
    bool noSurf = st.range(0, 3) == 0, noTex = st.range(0, 3) == 0;
    uint32_t *e;
    if (arm < 2) {
        if (arm == 1) {
            e = (uint32_t *)ST_TA_MALLOC(0xC);    // freed by the dtor at 0x004c89a8
            st.ret(e != 0);
        } else {
            e = (uint32_t *)st.buf(3, 0xC);       // NOT freed: raw-compared zeroed
        }
        e[0] = noSurf ? 0 : (uint32_t)(uintptr_t)surfObj;
        e[1] = noTex ? 0 : (uint32_t)(uintptr_t)texObj;
        e[2] = st.rand();                         // handle field: zeroed, never read
    } else {
        uint32_t cnt = st.range(0, 4);            // cnt==0 -> JS at 0x004c893a, free only
        uint32_t *blk = (uint32_t *)ST_TA_MALLOC(4 + cnt * 0xC);
        st.ret(blk != 0);
        blk[0] = cnt;                             // count header at [EBP-4]
        e = blk + 1;
        for (uint32_t i = 0; i < cnt; i++) {
            e[i * 3 + 0] = (noSurf && i == 0) ? 0 : (uint32_t)(uintptr_t)surfObj;
            e[i * 3 + 1] = (noTex && i == 0) ? 0 : (uint32_t)(uintptr_t)texObj;
            e[i * 3 + 2] = st.rand();
        }
    }
    st.ret(st.call<SFrameDestroy_t>(e, arm) == e);
}

// 0x004cadd0 STextureFrame_ReleaseInterfaces (asm 0x004cadd0..0x004cae01 THIS session):
// thiscall(ECX = entry {surf, tex, handle}), plain RET (no RET 4, no return value):
// Release [entry+4] then [entry+0] (CALL [[p]+8] PUSH p, callee pops: this = vtable),
// then zero entry[0],[1],[2] unconditionally (0x004cadec-0x004cadf9). The entry lives in
// st.buf: the zeroed fields and both 'REL5' markers are all raw-compared.
typedef void (__attribute__((thiscall)) *RelIfaces_t)(void *entry);
RE_SELFTEST(0x004cadd0, "STextureFrame_ReleaseInterfaces", 32)
{
    void *surfObj = st_ta_mock(st, 1);
    void *texObj = st_ta_mock(st, 2);
    uint32_t *e = (uint32_t *)st.buf(3, 0xC);
    st.fill(e, 0xC);
    e[0] = st.range(0, 3) == 0 ? 0 : (uint32_t)(uintptr_t)surfObj;
    e[1] = st.range(0, 3) == 0 ? 0 : (uint32_t)(uintptr_t)texObj;
    e[2] = st.rand();                             // handle: never read, only zeroed
    st.call<RelIfaces_t>(e);
}

// 0x004cae10 CImageFrame_DestroyChain (asm 0x004cae10..0x004cae87 THIS session): thiscall
// (ECX = node, ESI), plain RET, recursive; node fields +0/+4 dwords, +0xc/+0x10 pixel
// buffers, +0x14/+0x18 chain links (0x1C bytes):
//   free [node+0x10] (0x004cae1f) then free [node+0xc] (0x004cae2f);
//   zero +0x10,+0xc,+4,+0 (0x004cae3a-0x004cae45; +8 and the links are NOT zeroed);
//   fwd = [node+0x14]: if set: fwd[+0x18] = 0 (0x004cae49), re-read -> recurse(EDI) then
//     free(EDI) (0x004cae55/0x004cae5b). Same for [node+0x18] with o[+0x14] = 0
//     (0x004cae6a-0x004cae7c). The SELF node is never freed -> the head can live in st.buf,
//     every linked node MUST be a 1998-CRT heap block. Back-links are armed non-null so the
//     neighbour clear stores run; they get zeroed before any walk can cycle.
typedef void (__attribute__((thiscall)) *ChainDestroy_t)(void *node);
static uint32_t *st_ta_heap_node(re_st_ctx &st)
{
    uint32_t *n = (uint32_t *)ST_TA_MALLOC(0x1C);
    st.ret(n != 0);
    memset(n, 0, 0x1C);                          // links 0: the chain terminates
    if (st.range(0, 2))                          // buffers for the recursive frame to free
        n[3] = (uint32_t)(uintptr_t)ST_TA_MALLOC(0x10);
    if (st.range(0, 2))
        n[4] = (uint32_t)(uintptr_t)ST_TA_MALLOC(0x10);
    return n;
}
RE_SELFTEST(0x004cae10, "CImageFrame_DestroyChain", 32)
{
    st.ignore(0x0056f920, 0x400);
    uint32_t *h = (uint32_t *)st.buf(0, 0x1C);   // head: never freed by this function
    st.fill(h, 0x1C);
    h[3] = st.range(0, 2) ? 0 : (uint32_t)(uintptr_t)ST_TA_MALLOC(0x10);  // +0xc
    h[4] = st.range(0, 2) ? 0 : (uint32_t)(uintptr_t)ST_TA_MALLOC(0x10);  // +0x10
    int fwdArm = (int)st.range(0, 2);            // 0 none, 1 F1, 2 F1 -> F2
    if (fwdArm) {
        uint32_t *f1 = st_ta_heap_node(st);
        f1[6] = (uint32_t)(uintptr_t)h;          // back-link cleared at 0x004cae49
        if (fwdArm == 2) {
            uint32_t *f2 = st_ta_heap_node(st);
            f1[5] = (uint32_t)(uintptr_t)f2;
            f2[6] = (uint32_t)(uintptr_t)f1;     // cleared by F1's frame
        }
        h[5] = (uint32_t)(uintptr_t)f1;
    } else
        h[5] = 0;
    if (st.range(0, 1)) {                        // +0x18 side: single node
        uint32_t *o1 = st_ta_heap_node(st);
        o1[5] = (uint32_t)(uintptr_t)h;          // cleared at 0x004cae6a
        h[6] = (uint32_t)(uintptr_t)o1;
    } else
        h[6] = 0;
    st.call<ChainDestroy_t>(h);
    h[5] = h[6] = 0;                            // dangling heap links -> blank before compare
    // raw-compared on the head: +0/+4/+0xc/+0x10 zeroed by the function, +8 untouched,
    // links blanked by us; every heap node was freed on both sides (fault pairing only).
}

// 0x004c89c0 CMaterialAsset_DestroyList (asm 0x004c89c0..0x004c8a97 THIS session): thiscall
// (ECX = EBP = the LIST-HEAD SLOT address; the only caller 0x004ace6d passes &0x005bdd78),
// plain RET. Nodes (0x14): +0 name string (crt_free 0x004c89dc, skipped when 0),
// +0xc IDirect3DMaterial (Release at 0x004c89f6: CALL [[p]+8] PUSH p, callee pops ->
// this = vtable), +0x10 next. The destroy loop (0x004c89d1-0x004c8a0f) walks one step
// BEHIND: it destroys the previous node after reading next, and a second copy at
// 0x004c8a11 destroys the final node. Each node: zero +0/+4/+8/+0xc/+0x10, free(node).
// Tail: [EBP] = 0 (0x004c8a49), BYTES [0x005be0b8],[0x005be0bc],[0x005be0c0] = 0
// (MOV byte,BL - one byte each!) and dwords 0x005be0c8/cc/d0, d8/dc/e0, e8/ec/f0 = 0;
// the slots c4/d4/e4 are NEVER touched (they were randomised -> stay randomised-equal).
typedef void (__attribute__((thiscall)) *MatListDtor_t)(void *headSlot);
RE_SELFTEST(0x004c89c0, "CMaterialAsset_DestroyList", 40)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t b3[3] = {0xb8, 0xbc, 0xc0};          // randomise the material-state globals so
    for (int g = 0; g < 3; g++)                  // the byte stores are visible in the compare
        *(uint8_t *)(uintptr_t)(0x005be0b0u + b3[g]) = (uint8_t)st.rand();
    for (int g = 0; g < 9; g++)                  // c8..f0 in three groups of three (gaps c4/d4/e4)
        *(uint32_t *)(uintptr_t)(0x005be0c8u + (uint32_t)(g / 3) * 0x10u + (uint32_t)(g % 3) * 4u) =
            st.rand();
    *(uint32_t *)(uintptr_t)0x005be0c4u = st.rand();   // untouched neighbours: must stay
    *(uint32_t *)(uintptr_t)0x005be0d4u = st.rand();
    *(uint32_t *)(uintptr_t)0x005be0e4u = st.rand();
    uint32_t *headSlot = (uint32_t *)st.buf(0, 4);
    void *matObj = st_ta_mock(st, 1);            // shared mock material; 'REL5' marker compared
    uint32_t cnt = st.range(0, 3);
    uint32_t *last = 0;
    for (uint32_t i = 0; i < cnt; i++) {
        uint32_t *n = (uint32_t *)ST_TA_MALLOC(0x14);
        st.ret(n != 0);
        memset(n, 0, 0x14);
        n[0] = (i == 0 && st.range(0, 3) == 0) ? 0
                                               : (uint32_t)(uintptr_t)ST_TA_MALLOC(8);
        n[3] = (i == 0 && st.range(0, 3) == 0) ? 0 : (uint32_t)(uintptr_t)matObj;
        n[1] = st.rand();                        // zeroed by the dtor, never read
        n[2] = st.rand();
        if (last) last[4] = (uint32_t)(uintptr_t)n;
        else headSlot[0] = (uint32_t)(uintptr_t)n;
        last = n;
    }
    if (cnt == 0)
        headSlot[0] = 0;
    st.call<MatListDtor_t>(headSlot);
    // compared raw: headSlot -> 0 by the function; matObj marker; the 15 global slots.
}

// 0x004c8aa0 CTextureAsset_DestroyList (asm 0x004c8aa0..0x004c8c1d THIS session): thiscall
// (ECX = head-slot pointer, saved to E-0x4; the only caller 0x004ace77 passes &0x005bdd7c),
// plain RET. Node (0x10): +0 name (free 0x004c8ace), +8 FRAMES array: count = [arr-4]
// (0x004c8add), walk count 12-byte entries FROM THE END: release [entry+4] (0x004c8b00),
// release [entry+0] (0x004c8b0c) (both CALL [[p]+8], this = vtable, callee pops), zero the
// three dwords, loop; count<=0 -> JS 0x004c8b22 skips the walk only; then ALWAYS
// free(arr-4) (0x004c8b23) -> the frames block base is arr-4. +0xc next. One-behind walk
// (0x004c8abf..0x004c8b4a) + the second copy at 0x004c8b50 for the final node; each node
// zeroed +0/+4/+8/+0xc then free(node) (0x004c8b37). Tail identical to 0x004c89c0
// (head=0, bytes b8/bc/c0, dwords c8..f0, gaps c4/d4/e4 NOT written).
typedef void (__attribute__((thiscall)) *TexListDtor_t)(void *headSlot);
RE_SELFTEST(0x004c8aa0, "CTextureAsset_DestroyList", 40)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t b3[3] = {0xb8, 0xbc, 0xc0};          // same global randomiser as the 0x004c89c0 test
    for (int g = 0; g < 3; g++)
        *(uint8_t *)(uintptr_t)(0x005be0b0u + b3[g]) = (uint8_t)st.rand();
    for (int g = 0; g < 9; g++)
        *(uint32_t *)(uintptr_t)(0x005be0c8u + (uint32_t)(g / 3) * 0x10u + (uint32_t)(g % 3) * 4u) =
            st.rand();
    *(uint32_t *)(uintptr_t)0x005be0c4u = st.rand();
    *(uint32_t *)(uintptr_t)0x005be0d4u = st.rand();
    *(uint32_t *)(uintptr_t)0x005be0e4u = st.rand();
    uint32_t *headSlot = (uint32_t *)st.buf(0, 4);
    void *surfObj = st_ta_mock(st, 1);
    void *texObj = st_ta_mock(st, 2);
    uint32_t cnt = st.range(0, 3);
    uint32_t *last = 0;
    for (uint32_t i = 0; i < cnt; i++) {
        uint32_t *n = (uint32_t *)ST_TA_MALLOC(0x10);
        st.ret(n != 0);
        n[0] = (i == 0 && st.range(0, 3) == 0) ? 0
                                               : (uint32_t)(uintptr_t)ST_TA_MALLOC(8);
        if (i != 0 || st.range(0, 3)) {          // frames==0 arm only on the first node
            uint32_t fcnt = st.range(0, 3);      // 0 -> JS walk skip, free still runs
            uint32_t *blk = (uint32_t *)ST_TA_MALLOC(4 + fcnt * 0xC);
            st.ret(blk != 0);
            blk[0] = fcnt;                       // count at [arr-4]
            uint32_t *f = blk + 1;
            for (uint32_t k = 0; k < fcnt; k++) {
                f[k * 3 + 0] = (k == 0 && st.range(0, 3) == 0) ? 0
                                                                : (uint32_t)(uintptr_t)surfObj;
                f[k * 3 + 1] = (k == 0 && st.range(0, 3) == 0) ? 0
                                                                : (uint32_t)(uintptr_t)texObj;
                f[k * 3 + 2] = st.rand();
            }
            n[2] = (uint32_t)(uintptr_t)f;
        } else
            n[2] = 0;
        n[1] = st.rand();                        // zeroed, never read
        n[3] = 0;
        if (last) last[3] = (uint32_t)(uintptr_t)n;
        else headSlot[0] = (uint32_t)(uintptr_t)n;
        last = n;
    }
    if (cnt == 0)
        headSlot[0] = 0;
    st.call<TexListDtor_t>(headSlot);
}

// 0x004c83a0 CD3DExecuteBufferTriangleExtractor_Construct (asm 0x004c83a0..0x004c8597 THIS
// session): thiscall(ECX = self ESI, stack = pEB), RET 4, returns EAX = self.
//   self+0 = pEB, self+4 = 0; CALL [[pEB]+4] PUSH pEB (result IGNORED, no Jcc after 0x004c83b9);
//   stack desc1 0x30 B: desc1[0]=0x30 -> CALL [[pEB]+0x1c] PUSH desc1,PUSH pEB = Lock-style;
//     TEST EAX / JNZ 0x004c8590 (0x004c83d1-0x004c83d3) -> on failure: return self, NO Unlock,
//     self+8/+c/+0x10 keep their entry bytes.
//   stack desc2 0x14 B: desc2[0]=0x14, desc2[1..4]=0 -> CALL [[pEB]+0x10] (GetInfo); TEST/JNZ
//     same exit.
//   malloc(0x18) header + malloc(0x40) data (0x005230f0): header {data, count=0, elem=8,
//     cap=8, grow=8, zeroInit=0}; self+8 = header (0x004c8465).
//   Walk base = pEBobj? no: EBP = desc2[4] + desc1[3], end = EBP + desc1[4] (0x004c8453-5f);
//     JNC (base>=end) skips to unlock. Record: [0]=0xb -> exit (0x004c847b); [0]==3 -> append
//     entry {WORD[EBP+2] as dword at data+count*8, (EBP-base)+4 second dword} (0x004c8494/0xa3
//     staging at E-0x4c, MOVSD copy 0x004c8536-49), self+4 += WORD count (0x004c8557); grow at
//     count==cap: realloc(data,(cap+grow)*elem) 0x005231c0; other types: only skip.
//     step = WORD[EBP+2]*BYTE[EBP+1]+4 (0x004c8564-72), loop while EBP<end.
//   Exit 0x004c857e: CALL [[pEB]+0x14] PUSH pEB (Unlock), self+0xc = self+0x10 = 0.
// Mock pEB: st.buf obj + 8-slot vtable; stubs are thiscall with this = VTABLE (all four call
// sites PUSH the object first and there is no ADD ESP at the caller -> callee pops).
static int __attribute__((thiscall)) st_ta_addref_stub(void *vt, void *obj)
{ (void)vt; ((uint32_t *)obj)[1]++; return 0; }                 // slot +4, result ignored
static int __attribute__((thiscall)) st_ta_lock_stub(void *vt, void *obj, uint32_t *desc)
{
    (void)vt; uint32_t *o = (uint32_t *)obj;
    o[2] += (desc[0] == 0x30) ? 1u : 0x100u;   // desc size check -> both sides differ alike
    desc[3] = o[7];                            // command stream (st.buf: same address both sides)
    desc[4] = o[8];                            // stream size
    return (int)o[5];                          // arm: non-zero -> early return
}
static int __attribute__((thiscall)) st_ta_ginfo_stub(void *vt, void *obj, uint32_t *desc)
{
    (void)vt; uint32_t *o = (uint32_t *)obj;
    uint32_t ok = (desc[0] == 0x14) && !desc[1] && !desc[2] && !desc[3] && !desc[4];
    o[3] += ok ? 1u : 0x100u;                  // GetInfo saw the zeroed desc2
    desc[4] = o[9];                            // walk-start offset within the stream
    return (int)o[6];
}
static int __attribute__((thiscall)) st_ta_unlock_stub(void *vt, void *obj)
{ (void)vt; ((uint32_t *)obj)[4]++; return 0; }                 // slot +0x14, result ignored
typedef void *(__attribute__((thiscall)) *ExtractCtor_t)(void *self, void *pEB);
RE_SELFTEST(0x004c83a0, "CD3DExecuteBufferTriangleExtractor_Construct", 48)
{
    st.ignore(0x0056f920, 0x400);               // header/data malloc + realloc churn
    uint32_t *o = (uint32_t *)st.buf(1, 0x100); // obj(+0) + vtable(+0x20)
    st.fill(o, 0x100);
    uint32_t *vt = o + 0x30 / 4;               // obj fields are o[0..9] (0x00-0x27): the vtable
    // must sit BEYOND them - at +0x20 it overlapped o[8]/o[9] and the walkExtra store zeroed
    // vt[1], making 0x004c83b9 CALL 0
    o[0] = (uint32_t)(uintptr_t)vt;            // obj vtable slot (0x004c83b3 MOV ECX,[EAX])
    for (int i = 0; i < 8; i++)
        vt[i] = (uint32_t)(uintptr_t)&st_ta_addref_stub;
    vt[1] = (uint32_t)(uintptr_t)&st_ta_addref_stub;   // +0x04
    vt[4] = (uint32_t)(uintptr_t)&st_ta_ginfo_stub;    // +0x10
    vt[5] = (uint32_t)(uintptr_t)&st_ta_unlock_stub;   // +0x14
    vt[7] = (uint32_t)(uintptr_t)&st_ta_lock_stub;     // +0x1c
    uint8_t *s = (uint8_t *)st.buf(2, 0x200);   // command stream
    st.fill(s, 0x200);
    uint32_t *self = (uint32_t *)st.buf(0, 0x14);
    st.fill(self, 0x14);
    // o: 0 vtable, 1 addRef ct, 2 lock ct+sizeok, 3 gi ct+sizeok, 4 unlock ct,
    //    5 lockRet, 6 giRet, 7 stream, 8 size, 9 walkExtra
    uint32_t walkExtra = st.range(0, 1) ? 4u : 0u;
    int nrec = (int)st.range(1, 12);
    uint32_t pos = walkExtra, total = 0, k3 = 0, capExp = 8, growAt = 9;
    uint32_t offs[16], cnts[16];
    (void)growAt;
    for (int j = 0; j < nrec; j++) {
        uint32_t type;
        if (st.range(0, 5) == 0) type = 0xb;                     // end record
        else if (st.range(0, 3) != 0 || j == 0) type = 3;        // span record
        else type = st.range(4, 10);                             // skip record (5..0xa != 3/0xb)
        uint32_t n = st.range(1, 2), cnt = st.range(0, 3);
        s[pos] = (uint8_t)type; s[pos + 1] = (uint8_t)n;
        s[pos + 2] = (uint8_t)(cnt & 0xff); s[pos + 3] = (uint8_t)(cnt >> 8);
        if (type == 0xb) { pos += 4; break; }                    // 0xb exits, advance unused
        if (type == 3) {
            offs[k3] = pos - walkExtra + 4; cnts[k3] = cnt; k3++;
            total += cnt;
            if (k3 == growAt) capExp = 16;                       // grow at count==cap==8
        }
        pos += cnt * n + 4;
        if (pos > 0x1C0) break;
    }
    o[5] = st.range(0, 5) == 0 ? st.range(1, 0x7fffffff) : 0;    // lock-fail arm
    o[6] = (!o[5] && st.range(0, 5) == 0) ? st.range(1, 0x7fffffff) : 0;  // gi-fail arm
    o[7] = (uint32_t)(uintptr_t)(s + walkExtra);                 // desc1[3] = walk base ptr
    o[8] = (pos > walkExtra) ? pos - walkExtra : 0u;             // desc1[4]: full or empty
    o[9] = 0;                                // desc2[4] extra already folded into the ptr
    st.ret(st.call<ExtractCtor_t>(self, o) == self);
    bool full = !o[5] && !o[6];
    st.ret(self[1] == (full ? total : 0));                       // raw-compared anyway; belt
    if (full && k3) {                                            // and explicit header check
        uint32_t *h = (uint32_t *)self[2];                       // self+8 = dyn header (heap)
        st.ret(h != 0 && h[1] == k3 && h[2] == 8 && h[3] == capExp);
        uint32_t *d = (h && h[0]) ? (uint32_t *)h[0] : 0;        // data: {count,offset} pairs
        for (uint32_t i = 0; d && i < k3; i++) {
            st.ret(d[i * 2] == cnts[i]);
            st.ret(d[i * 2 + 1] == offs[i]);
        }
        if (h) { crt_free((void *)h[0]); crt_free(h); }          // the ctor leaves them live
    }
    self[2] = 0;                                               // side-local heap ptr -> blank
    // compared raw: obj counters/markers (addRef/lock/gi/unlock counts + desc-size checks),
    // self+0 = o, self+1 = total, self+0xc/+0x10 = 0 on the full path.
}

// ---- 0x004c9930 TextureEntry_UploadToVideoMemory ---------------------------------------------
// asm 0x004c9930..0x004c9a55 THIS session. fastcall(ECX = EDI = &entry.surface slot,
// EDX = ESI = &entry.texture slot, stack = 0x6c = 27-dword surface desc BY VALUE, RET 0x6c):
//  dev = [0x005fe224]; CALL [[dev]+0x18] PUSH 0,PUSH &out(=0),PUSH &desc,PUSH dev
//    (0x004c995d; this = vtable; arg1 = dev, then desc, out, outer - last PUSH = first arg)
//    -> fail: return 0 (no calls at all).
//  CALL [[out]+0x00] PUSH &out2, PUSH 0x53b7f0, PUSH out (0x004c997f QI #1);
//    fail -> Release(out) (0x004c998c) -> 0. Success -> Release(out) (0x004c999c, the raw
//    surface is dropped; the QI'ed pair is kept).
//  CALL [[out2]+0x00] PUSH &out4, PUSH 0x53b8c0, PUSH out2 (0x004c99b0 QI #2);
//    fail -> Release(out2) -> 0.
//  CALL [[out4]+0x18] PUSH out4, PUSH [ESI]=oldTex (0x004c99d4 - the pair-transfer call);
//    fail -> Release(out4) (0x004c99e2... order: out2 first at 0x004c99e0? no: 0x004c99db
//    loads E-0xc=out2, releases it, then E-0x4=out4 at 0x004c99e9) -> 0.
//  Success: Release([ESI] oldTex) (0x004c99fe) and Release([EDI] oldSurf) (0x004c9a06);
//  [ESI] = out4, [EDI] = out2 (0x004c9a14/0x004c9a1a - the ENTRY SLOTS are swapped);
//  the stack desc is ZEROED (STOSD 0x1B dwords, 0x004c9a1c-20), desc[0] = 0x6c,
//  CALL [[out2]+0x58] PUSH out2? no: PUSH &desc, PUSH out2 (0x004c9a32 GetSurfaceDesc);
//    fail -> return 0 (entry STAYS swapped);
//    success -> return (desc[26] >> 0xe) & 1 (0x004c9a43 reads E+0x6c = desc dword 26).
// Mock COM objects + their vtables live in st.buf (same addresses both sides); stubs are
// thiscall with this = the vtable (every site loads [obj] into ECX and pushes the object,
// no ADD ESP at the caller). IID identity is not verified (0x53b7f0/0x53b8c0 are .rdata).
static int __attribute__((thiscall)) st_ta_rel_stub(void *vt, void *obj)
{ (void)vt; ((uint32_t *)obj)[1]++; return 0; }                // vtable +8 "Release"
static int __attribute__((thiscall)) st_ta_noop_stub(void *vt, void *obj)
{ (void)vt; (void)obj; return 0; }
static int __attribute__((thiscall)) st_ta_createsurf_stub(void *vt, void *dev,
                                                            const uint32_t *desc, void **out,
                                                            uint32_t outer)
{
    (void)vt; (void)desc; (void)outer;
    uint32_t *d = (uint32_t *)dev;                              // d[2] ret, d[3] object to give
    if (!d[2] && out)
        *out = (void *)(uintptr_t)d[3];
    return (int)d[2];
}
static int __attribute__((thiscall)) st_ta_qi_stub(void *vt, void *obj, const void *iid,
                                                   void **out)
{
    (void)vt; (void)iid;
    uint32_t *d = (uint32_t *)obj;                              // d[2] ret, d[3] object to give
    if (!d[2] && out)
        *out = (void *)(uintptr_t)d[3];
    return (int)d[2];
}
static int __attribute__((thiscall)) st_ta_swap_stub(void *vt, void *obj, void *oldTex)
{
    (void)vt;
    uint32_t *d = (uint32_t *)obj;                              // texIface: d[2] ret, d[3] rec
    d[3] = (uint32_t)(uintptr_t)oldTex;                         // recorded -> raw-compared
    return (int)d[2];
}
static int __attribute__((thiscall)) st_ta_g58_stub(void *vt, void *obj, uint32_t *desc)
{
    (void)vt;
    uint32_t *d = (uint32_t *)obj;                              // surfIface: d[4] ret, d[5] flags
    d[6] = (desc[0] == 0x6c) ? 0x5C00u : 0x4700u;               // desc size seen by GetSurfaceDesc
    desc[26] = d[5];
    return (int)d[4];
}
typedef uint32_t (__attribute__((fastcall)) *UploadVid_t)(void *, void *,
    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
RE_SELFTEST(0x004c9930, "TextureEntry_UploadToVideoMemory", 40)
{
    uint32_t *a = (uint32_t *)st.buf(0, 0x100);   // obj blocks: dev +0, surf +0x10, surfI +0x20,
    memset(a, 0, 0x100);                          // texI +0x30, oldTex +0x40, oldSurf +0x50:
    // counters/ret fields must be DETERMINISTIC (zero), not st.fill random: the ==N release
    // asserts below and the "stub never ran -> stays 0" checks read them raw.
    uint32_t *vta = (uint32_t *)st.buf(1, 0x240); // 6 vtables at +0,+0x60,+0xC0,+0x120,+0x180,+0x1E0
    memset(vta, 0, 0x240);                        // every slot the fn can reach gets set below
    uint32_t *vtDev = vta, *vtSurf = vta + 0x60 / 4, *vtSurfI = vta + 0xC0 / 4,
             *vtTexI = vta + 0x120 / 4, *vtOldT = vta + 0x180 / 4, *vtOldS = vta + 0x1E0 / 4;
    for (int i = 0; i < 23; i++) {               // safe defaults: wrong slot -> rel counter
        if (i < 8) vtDev[i] = (uint32_t)(uintptr_t)&st_ta_rel_stub;
        vtSurfI[i] = (uint32_t)(uintptr_t)&st_ta_rel_stub;
    }
    for (int i = 0; i < 8; i++) {
        vtSurf[i] = (uint32_t)(uintptr_t)&st_ta_rel_stub;
        vtTexI[i] = (uint32_t)(uintptr_t)&st_ta_rel_stub;
        // the OLD system pair (entry slots on entry): the REBUILD diverges from 1998 HERE BY
        // DESIGN - texture_asset.cpp:398-401 AddRefs both, releases them on ret==0 /
        // fail_refs (448-452, 456-461), and keeps the refs in TextureFix_RecordBackup on
        // ret != 0; RecordBackup only touches the DLL static g_bk table (texture_restore.cpp
        // :519-540, not part of the compared game image). Counting those COM calls could
        // never be differential, so the old-pair vtable is a NO-OP on both sides.
        vtOldT[i] = (uint32_t)(uintptr_t)&st_ta_noop_stub;
        vtOldS[i] = (uint32_t)(uintptr_t)&st_ta_noop_stub;
    }
    vtDev[0x18 / 4] = (uint32_t)(uintptr_t)&st_ta_createsurf_stub;
    vtSurf[0] = (uint32_t)(uintptr_t)&st_ta_qi_stub;            // +0x00 QI, +0x08 already rel
    vtSurfI[0] = (uint32_t)(uintptr_t)&st_ta_qi_stub;
    vtSurfI[0x58 / 4] = (uint32_t)(uintptr_t)&st_ta_g58_stub;
    vtTexI[0x18 / 4] = (uint32_t)(uintptr_t)&st_ta_swap_stub;
    uint32_t *dev = a + 0x00 / 4, *srf = a + 0x10 / 4, *sI = a + 0x20 / 4,
             *tI = a + 0x30 / 4, *oT = a + 0x40 / 4, *oS = a + 0x50 / 4;
    dev[0] = (uint32_t)(uintptr_t)vtDev;  srf[0] = (uint32_t)(uintptr_t)vtSurf;
    sI[0] = (uint32_t)(uintptr_t)vtSurfI; tI[0] = (uint32_t)(uintptr_t)vtTexI;
    oT[0] = (uint32_t)(uintptr_t)vtOldT;  oS[0] = (uint32_t)(uintptr_t)vtOldS;
    dev[3] = (uint32_t)(uintptr_t)srf;    srf[3] = (uint32_t)(uintptr_t)sI;
    sI[3] = (uint32_t)(uintptr_t)tI;
    *(uint32_t *)(uintptr_t)0x005fe224u = (uint32_t)(uintptr_t)dev;  // the D3D device global
    uint32_t *e = (uint32_t *)st.buf(2, 8);
    e[0] = (uint32_t)(uintptr_t)oS;      // entry.surface (EDI)
    e[1] = (uint32_t)(uintptr_t)oT;      // entry.texture  (ESI)
    uint32_t failArm = st.range(0, 5);   // 0 none,1 CreateSurface,2 QI1,3 QI2,4 swap,5 Get58
    if (failArm >= 1) dev[2] = st.range(1, 0x7fffffff);
    if (failArm == 2) srf[2] = st.range(1, 0x7fffffff);
    if (failArm == 3) sI[2] = st.range(1, 0x7fffffff);
    if (failArm == 4) tI[2] = st.range(1, 0x7fffffff);
    if (failArm == 5) sI[4] = st.range(1, 0x7fffffff);
    sI[5] = st.rand();                   // Get58 writes desc[26] = this; return = bit 14
    uint32_t r = st.call<UploadVid_t>(e, e + 1,
        st.rand(), st.rand(), st.rand(), st.rand(), st.rand(), st.rand(), st.rand(), st.rand(),
        st.rand(), st.rand(), st.rand(), st.rand(), st.rand(), st.rand(), st.rand(), st.rand(),
        st.rand(), st.rand(), st.rand(), st.rand(), st.rand(), st.rand(), st.rand(), st.rand(),
        st.rand(), st.rand(), st.rand());          // 27 stack dwords = the 0x6c desc
    uint32_t exp = failArm ? 0u : ((sI[5] >> 0xe) & 1u);
    st.ret(r == exp);
    // the g58 stub ran (desc[26] fed + size marker) exactly on arms 0 and 5:
    st.ret(sI[6] == (failArm == 0 || failArm == 5 ? 0x5C00u : 0u));
    // entry swap happens only after the pair-transfer succeeded: arms 0 and 5.
    st.ret(e[0] == (failArm == 0 || failArm == 5 ? (uint32_t)(uintptr_t)sI
                                                : (uint32_t)(uintptr_t)oS));
    st.ret(e[1] == (failArm == 0 || failArm == 5 ? (uint32_t)(uintptr_t)tI
                                                : (uint32_t)(uintptr_t)oT));
    // release counters: raw surface srf released at 0x004c998c (QI1 fail) or 0x004c999c (ok):
    st.ret(srf[1] == (failArm >= 2 ? 1u : 0u));
    // (no oT/oS counter asserts: the old-pair COM traffic is the by-design fix divergence,
    //  stubbed no-op above; the entry-slot swap below still proves the success path)
    st.ret(sI[1] == (failArm == 3 || failArm == 4 ? 1u : 0u));   // 0x004c99bb / 0x004c99e2
    st.ret(tI[1] == (failArm == 4 ? 1u : 0u));                   // 0x004c99ec
    st.ret(tI[3] == (failArm >= 4 ? (uint32_t)(uintptr_t)oT : 0u)); // swap call ran (arm 4 too)
}

// RE_SELFTEST_SKIP(0x004cb9c0): Texture_CreateAssetFromFile is a 19-byte tail-JMP thunk
// (asm 0x004cb9c0..0x004cb9d6 THIS session: MOV EAX,[0x00574b44]; TEST EAX,EAX; JZ 0x004cb9ce;
// JMP 0x004cae90 else JMP 0x004ca100; fastcall ECX=name EDX=flag, the loaders RET 0 with no
// caller cleanup at 0x004a789d). The selftest installs no hooks, so BOTH arms tail-run the
// un-rebuilt 1998 texture loaders 0x004cae90 (16-bit) / 0x004ca100 (8-bit) as the same machine
// code on both sides: no arm terminates cleanly. The file-fail path ends in MessageBoxA and
// hangs the headless harness (recorded while testing the caller 0x004a7840,
// st_explore.cpp:1461-1462), and the file-success path needs a real archive holding the named
// texture (the Q77 fixture class). The rebuild also integrates the name->flag restore fix
// (texture_asset.cpp:479-481 -> TextureFix_OnCreate/RecordName - a DLL-static table only, not
// in the compared game image), so the differential could at best re-check the branch choice of
// a jump. Coverage belongs to the loaders' own audit (M059 remainder) or a game run.
