// Differential self-tests for the menu widget classes
// (src/game/menu_widgets.cpp). See src/core/selftest.h. T10 chunk 3 (session 125).
#include "../core/selftest.h"

typedef void (__attribute__((thiscall)) *CondGroupParse_t)(void *, void *);
// 0x004efb80: thiscall(self,[ESP+4]=rec), RET 4 (c20400 0x004efbdc).
// self+0x5 = rec[0] (0x004efb89-0x004efb8c). EDX = [0x005bd4f8] (widget
// manager, 0x004efb8f), CL = rec[1] (0x004efb95), walk the list at [EDX+0x20]
// (0x004efb99): if [w+5] == 5 (0x004efb9f) or 6 (0x004efba4) AND
// [w+0x60] == CL (0x004efba9) then self+0x48 = w+8 and BL = 1
// (0x004efbae-0x004efbb3); next = [w+0x3c] (0x004efbb6), loop while BL == 0
// (0x004efbb9-0x004efbbb); no NULL check, so the test guarantees a hit
// (digest line "matches widgets of type 5 OR 6 ... crash if not found").
// Then self+0x4c = unaligned DWORD at rec+2 (MOV EAX,[EDI+1] after EDI=rec+1,
// 0x004efbbd-0x004efbc4), self+0x50 = DWORD rec+6 (0x004efbc7), self+0x54 =
// DWORD rec+10 (0x004efbcc), self+0x0c = 0 (0x004efbd2).
RE_SELFTEST(0x004efb80, "CMenuConditionalGroupWidget_ParseScriptData", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x58);   // last write +0x54..+0x57
    st.fill(self, 0x58);
    uint8_t *rec = (uint8_t *)st.buf(1, 0x10);
    st.fill(rec, 0x10);
    uint8_t *w = (uint8_t *)st.buf(2, 3 * 0x68);  // widgets: +5 type, +0x3c next, +0x60 id
    st.fill(w, 3 * 0x68);
    uint8_t *mgr = (uint8_t *)st.buf(3, 0x28);
    st.fill(mgr, 0x28);
    int hit = (int)st.range(0, 2);                // walk must find widget `hit`
    for (int i = 0; i < 3; i++) {
        *(uint32_t *)(w + i * 0x68 + 0x3c) =
            i == 2 ? 0 : (uint32_t)(uintptr_t)(w + (i + 1) * 0x68);
        if (i < hit) w[i * 0x68 + 5] = 0;         // type 0: can never match
        else {
            w[i * 0x68 + 5] = st.range(0, 1) ? 5 : 6;
            w[i * 0x68 + 0x60] = rec[1];          // id matches rec[1]
        }
    }
    *(uint32_t *)(mgr + 0x20) = (uint32_t)(uintptr_t)w;
    *(volatile uint32_t *)0x005bd4f8 = (uint32_t)(uintptr_t)mgr;
    st.call<CondGroupParse_t>(self, rec);
}

typedef void (__attribute__((thiscall)) *PosPopup_t)(void *, void *);
// 0x004f2010: thiscall(self=ECX, [ESP+4]=popup widget), RET 4 (c20400
// 0x004f20c0). Reads self+0x28/+0x2c/+0x30/+0x34, popup+0x10 (x0) / +0x14 (h)
// and the screen-bounds object at [0x005bda78] (menu_widgets.h: boundsY1 +0x8c,
// +0x88/+0x90/+0x94): all comparisons signed (JL/JGE/JLE).
// yA = self+0x34 + self+0x2c (0x004f2010-0x004f2020). If yA+h < [b+0x94]
// (CMP/JL 0x004f2030-0x004f2035) branch A, else try yB = self+0x2c - h
// (0x004f2037-0x004f203f): yB > [b+0x8c] -> A with ESI=yB, else branch B
// (JLE 0x004f2047).
// A (0x004f2049): popup+0x1c = ESI; w = self+0x28; if x0+w < [b+0x90]
// (JGE 0x004f2063) popup+0x18 = w (0x004f2065) else [b+0x90] - x0 (0x004f206a).
// B (0x004f2071): popup+0x1c = [b+0x94] - h; s = self+0x30 + self+0x28;
// if x0+s < [b+0x90] (JGE 0x004f2091) popup+0x18 = s (0x004f2093); else
// v = w - x0 vs [b+0x88]: JLE -> popup+0x18 = [b+0x88] (0x004f20a9), else v
// (0x004f20a4).
// Tail (0x004f20ac-0x004f20bc, ECX = x0 from 0x004f204f/0x004f2085):
// popup+0x20 = popup+0x18 + x0, popup+0x24 = popup+0x1c + h.
RE_SELFTEST(0x004f2010, "CMenuWidget_PositionPopupNearWidget", 500)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x38);    // reads up to +0x37
    st.fill(self, 0x38);
    uint8_t *p = (uint8_t *)st.buf(1, 0x28);       // reads +0x10/+0x14, writes +0x18..+0x27
    st.fill(p, 0x28);
    uint8_t *b = (uint8_t *)st.buf(2, 0x98);       // bounds: +0x88/+0x8c/+0x90/+0x94
    st.fill(b, 0x98);
    *(volatile uint32_t *)0x005bda78 = (uint32_t)(uintptr_t)b;
    st.call<PosPopup_t>(self, p);
}

// ===========================================================================
// M136j batch 1 (session 425): popup destructors, the item-flag copy and the
// confirm-popup render walk (0x004eca30..0x004ef7d0).
// ===========================================================================

// Mock COM surfaces for the popup dtors/blt arms. The slot choice follows the
// CALL sites: [ECX+0x8] (PUSH self; stdcall 1 arg, RET 4) at 0x004ecb08,
// 0x004edc77, 0x004ee3aa; [ECX+0x14] (6-arg stdcall blt, RET 0x18) at
// 0x004eef7e. Each stub updates a field inside the mock object, so the call
// itself is part of the compared state.
static uint32_t __attribute__((stdcall)) mwp_release_stub(void *obj) {
    ((uint32_t *)obj)[1] += 1;
    return 0;
}
static uint32_t __attribute__((stdcall)) mwp_blt_stub(void *obj, void *d, void *s,
                                                      void *r, uint32_t f, void *x) {
    (void)d; (void)s; (void)r; (void)x;
    ((uint32_t *)obj)[1] ^= f ^ 0x13579bdfu;
    return 0;
}

typedef void (__attribute__((thiscall)) *PopupDtor0_t)(void *);
// 0x004eca30: thiscall(self=ECX), plain RET (0x004ecb17). [ESI]=0x53d7c0
// (0x004eca3a). +0x38: when non-NULL (0x004eca40) the element loop runs only
// if word [ESI+0x46] > 0 (CMP/BX, JLE 0x004eca46-4a); each non-NULL element is
// freed (CALL 0x00523220 at 0x004eca57) and zeroed; +0x38 = 0 on BOTH arms
// (0x004eca6e) - with count <= 0 the garbage pointer is never dereferenced.
// +0x3c loop identical (0x004eca71-a0). +0x50 freed when non-NULL
// (0x004ecaa3-b3). Base part (0x004ecab6-11): [ESI]=0x53d808, node free loop
// over the +0x28 list (free at 0x004ecaef - NULL here), Release
// CALL [ECX+0x8] on +0x2c (0x004ecb05-08), then +0x2c/+0x30/+0x34 = 0.
// M145-19 (asm dump THIS session): the two element loops now RUN - array at
// 0x004eca4c..6c / 0x004eca7e..9c, count = MOVSX word [ESI+0x46] (0x004eca65),
// per-element free 0x004eca57 + zero 0x004eca62 (and 0x004eca89/94); +0x38/+0x3c
// are zeroed on the array!=NULL entry (0x004eca6e/0x004ecaa0) and +0x50 freed+
// zeroed (0x004ecaa3-ab3), so every fresh heap address leaves the compared
// window as 0 (136d recipe, st.ignore(0x0056f920)). The +0x28 drain loop
// (0x004ecac3-afc) runs over 1..3 acyclic crt_malloc'd nodes: the walk at
// 0x004ecad9 hits NULL (0x004ecae2 JZ -> 0x004ecaf7) and SKIPS the node free at
// 0x004ecaef - the 1998 leak the review row SUSPECTs; the rebuild matching this
// drain is the point of the arm. The free at 0x004ecaef is only reached when a
// node already left the list or in a cycle, and every such shape either frees
// an st.buf address (harness pool) or re-loops on the just-freed node
// (0x004ecacd-d3 self-loop: head = the node again, free, then 0x004ecac3
// re-reads it) -> not armable headlessly; recorded in the M145-19 fixlog row.
RE_SELFTEST(0x004eca30, "CMenuDropdownPopup_Dtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    uint8_t *self = (uint8_t *)st.buf(0, 0x58); // last touched field +0x50..+0x53
    st.fill(self, 0x58);
    int arm = (int)(st.index % 3);
    int16_t c = (int16_t)(st.range(0, 12) - 4); // -4..8: JLE-skip + NULL-array arms
    *(int16_t *)(self + 0x46) = c;
    *(uint32_t *)(self + 0x38) = 0;
    *(uint32_t *)(self + 0x3c) = 0;
    *(uint32_t *)(self + 0x50) = 0;
    *(uint32_t *)(self + 0x28) = 0;
    if (arm == 1 && c <= 0) c = (int16_t)(1 + st.range(0, 4));
    if (arm == 1) {                             // element loops + +0x50 free
        *(int16_t *)(self + 0x46) = c;
        uint32_t *a = (uint32_t *)crt_malloc((uint32_t)c * 4u);   // leaked: the
        for (int i = 0; i < c; i++)                               // 1998 dtor
            a[i] = st.range(0, 1) ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;
        *(uint32_t *)(self + 0x38) = (uint32_t)(uintptr_t)a;      // leaks arrays
        uint32_t *b = (uint32_t *)crt_malloc((uint32_t)c * 4u);
        for (int i = 0; i < c; i++) b[i] = 0;   // element-NULL path JZ 0x004eca86
        *(uint32_t *)(self + 0x3c) = (uint32_t)(uintptr_t)b;
        *(uint32_t *)(self + 0x50) = st.range(0, 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;   // 0x004ecaa8 both ways
    } else if (arm == 2) {                      // +0x28 acyclic heap-node drain
        uint8_t *nd[3];
        int n = (int)(1 + st.range(0, 2));
        for (int i = 0; i < n; i++) {           // all nodes before any link
            nd[i] = (uint8_t *)crt_malloc(12);
            memset(nd[i], 0, 12);
        }
        for (int i = 0; i + 1 < n; i++)
            *(uint32_t *)(nd[i] + 8) = (uint32_t)(uintptr_t)nd[i + 1];
        *(uint32_t *)(self + 0x28) = (uint32_t)(uintptr_t)nd[0];
    }
    uint32_t *vtbl = (uint32_t *)st.buf(1, 16);
    st.fill(vtbl, 16);
    vtbl[2] = (uint32_t)(uintptr_t)&mwp_release_stub;    // [ECX+0x8] at 0x004ecb08
    uint32_t *surf = (uint32_t *)st.buf(2, 16);
    st.fill(surf, 16);
    surf[0] = (uint32_t)(uintptr_t)vtbl;
    *(uint32_t *)(self + 0x2c) = st.range(0, 1) ? (uint32_t)(uintptr_t)surf : 0u;
    st.call<PopupDtor0_t>(self);
}

typedef int (__attribute__((thiscall)) *SetFlags_t)(void *, const uint8_t *);
// 0x004ecb20: thiscall + RET 4 (c20400 0x004ecb3f); arg1 at [ESP+0x8] after
// PUSH ESI/PUSH EDI (MOV ESI,[ESP+8] at 0x004ecb23). n = MOVSX word
// [EAX+0x46] (0x004ecb28), dst = [EAX+0x50] (0x004ecb2c), EAX = n saved at
// 0x004ecb2f before SHR ECX,2 + REP MOVSD (0x004ecb31-34) and AND ECX,3 +
// REP MOVSB (0x004ecb36-3b): the return value is the ORIGINAL sign-extended n.
RE_SELFTEST(0x004ecb20, "CMenuDropdownPopup_SetItemEnabledFlags", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x58);
    st.fill(self, 0x58);
    uint8_t *dst = (uint8_t *)st.buf(1, 64);
    st.fill(dst, 64);
    uint8_t *src = (uint8_t *)st.buf(2, 64);
    st.fill(src, 64);
    // n >= 0 only: a negative count would make SHR ECX,2 copy ~4 GB (0x004ecb31).
    *(int16_t *)(self + 0x46) = (int16_t)st.range(0, 64);
    *(uint32_t *)(self + 0x50) = (uint32_t)(uintptr_t)dst;
    st.ret(st.call<SetFlags_t>(self, src));
}

typedef void *(__attribute__((thiscall)) *ScalarDtor_t)(void *, uint32_t);
// 0x004edbe0: thiscall(self, flags; low byte read at MOV AL,[ESP+0xc] after
// 2 pushes = E+4, TEST AL,1 at 0x004edc84), RET 4. [ESI]=0x53d7d8
// (0x004edbe9); +0x38/+0x3c/+0x40 freed when non-NULL (0x00523220 at
// 0x004edbf4/0x004edc07/0x004edc1a) and the slot zeroed. Base tail:
// [ESI]=0x53d808 (0x004edc28); the +0x28 node loop frees each node
// (0x004edc5e) - NULL here; Release CALL [ECX+0x8] on +0x2c (0x004edc74-77),
// then +0x2c/+0x30/+0x34 = 0; flags bit0 = 0 skips free(self) (0x004edc8c);
// returns EAX = self (0x004edc94).
// M145-19 (asm dump THIS session): the three owned-buffer free+zero sites
// 0x004edbf4/bfc, 0x004edc07/c0f, 0x004edc1a/c22 run on crt_malloc'd buffers
// (slots end 0 = comparable); the +0x28 drain 0x004edc32..0x004edc6b runs over
// 1..3 acyclic heap nodes (walk NULL at 0x004edc51 jumps to 0x004edc66, the
// node free 0x004edc5e is skipped - the same 1998 leak as 0x004ecaef above,
// cycle-only and then walking a freed node: not armable, fixlog row); and
// free(self) 0x004edc8c runs with a crt_malloc'd self (flags bit 0). The
// return MOV EAX,ESI (0x004edc94) is compared derived (r == self): a heap self
// address differs per side. st.buf self keeps every free target NULL/0.
RE_SELFTEST(0x004edbe0, "CMenuTextInputPopup_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *self;
    uint32_t flags;
    if (arm <= 1) {                             // st.buf self: free(self) off
        self = (uint8_t *)st.buf(0, 0x48);      // reads up to +0x43
        st.fill(self, 0x48);
        *(uint32_t *)(self + 0x28) = 0;
        if (arm == 1) {                         // free+zero sites (slots end 0)
            *(uint32_t *)(self + 0x38) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x3c) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x40) = (uint32_t)(uintptr_t)crt_malloc(8);
        } else {
            *(uint32_t *)(self + 0x38) = 0;
            *(uint32_t *)(self + 0x3c) = 0;
            *(uint32_t *)(self + 0x40) = 0;
        }
        if (arm == 1) {                         // node drain: 1..2 heap nodes
            uint8_t *nd[2] = { 0, 0 };   // init: GCC cannot see range() >= 1
            int n = (int)(1 + st.range(0, 1));
            for (int i = 0; i < n; i++) {
                nd[i] = (uint8_t *)crt_malloc(12);
                memset(nd[i], 0, 12);
            }
            if (n == 2)
                *(uint32_t *)(nd[0] + 8) = (uint32_t)(uintptr_t)nd[1];
            *(uint32_t *)(self + 0x28) = (uint32_t)(uintptr_t)nd[0];
        }
        flags = st.rand() & ~1u;                // JZ 0x004edc94
    } else {                                    // heap self: free(self) 0x004edc8c
        self = (uint8_t *)crt_malloc(0x48);
        memset(self, 0, 0x48);
        if (arm == 2) {                         // all three owned slots freed
            *(uint32_t *)(self + 0x38) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x3c) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x40) = (uint32_t)(uintptr_t)crt_malloc(8);
            uint8_t *nd = (uint8_t *)crt_malloc(12);   // single node: walk NULL
            memset(nd, 0, 12);                  // 0x004edc46, free skipped, head
            *(uint32_t *)(self + 0x28) = (uint32_t)(uintptr_t)nd;   // drains to 0
        }
        flags = 1u + 2u * st.range(0, 1);
    }
    uint32_t *vtbl = (uint32_t *)st.buf(1, 16);
    st.fill(vtbl, 16);
    vtbl[2] = (uint32_t)(uintptr_t)&mwp_release_stub;    // [ECX+0x8] at 0x004edc77
    uint32_t *surf = (uint32_t *)st.buf(2, 16);
    st.fill(surf, 16);
    surf[0] = (uint32_t)(uintptr_t)vtbl;
    *(uint32_t *)(self + 0x2c) = st.range(0, 1) ? (uint32_t)(uintptr_t)surf : 0u;
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(self, flags);
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)self);   // MOV EAX,ESI 0x004edc94
}

// 0x004ee300: identical shape to 0x004edbe0 for the confirm popup:
// [ESI]=0x53d7f0 (0x004ee306), owned slots +0x3c/+0x40/+0x48/+0x4c
// (0x00523220 at 0x004ee314/0x004ee327/0x004ee33a/0x004ee34d), [ESI]=0x53d808
// (0x004ee35b), +0x28 node loop (free at 0x004ee391 - NULL here), Release
// [ECX+0x8] (0x004ee3aa), +0x30/+0x34 = 0, TEST AL,1 at 0x004ee3b7, RET 4
// with EAX = self (0x004ee3c7). The +0x44/+0x45 font bytes are not owned.
// M145-19 (asm dump THIS session): four owned-buffer free+zero sites
// 0x004ee314/31c, 0x004ee327/32f, 0x004ee33a/342, 0x004ee34d/355 armed with
// crt_malloc'd buffers on an st.buf self (slots end 0); the +0x28 drain
// 0x004ee365..0x004ee39e over 1..2 acyclic heap nodes (walk NULL 0x004ee386
// -> 0x004ee399 skips the node free 0x004ee391 - cycle-only, same cap as the
// 0x004eca30 row); free(self) 0x004ee3bf on a crt_malloc'd self with flags bit
// 0. The +0x44/+0x45 font bytes stay random fill (never freed). MOV EAX,ESI
// (0x004ee3c7) compared derived. Same arm ladder as the 0x004edbe0 body above.
RE_SELFTEST(0x004ee300, "CMenuConfirmPopup_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *self;
    uint32_t flags;
    if (arm <= 1) {                             // st.buf self: free(self) off
        self = (uint8_t *)st.buf(0, 0x54);      // reads up to +0x4f
        st.fill(self, 0x54);
        *(uint32_t *)(self + 0x28) = 0;
        if (arm == 1) {                         // free+zero sites (slots end 0)
            *(uint32_t *)(self + 0x3c) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x40) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x48) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x4c) = (uint32_t)(uintptr_t)crt_malloc(8);
            uint8_t *nd[2] = { 0, 0 };   // init: GCC cannot see range() >= 1                     // +0x28 drain, acyclic
            int n = (int)(1 + st.range(0, 1));
            for (int i = 0; i < n; i++) {
                nd[i] = (uint8_t *)crt_malloc(12);
                memset(nd[i], 0, 12);
            }
            if (n == 2)
                *(uint32_t *)(nd[0] + 8) = (uint32_t)(uintptr_t)nd[1];
            *(uint32_t *)(self + 0x28) = (uint32_t)(uintptr_t)nd[0];
        } else {
            *(uint32_t *)(self + 0x3c) = 0;
            *(uint32_t *)(self + 0x40) = 0;
            *(uint32_t *)(self + 0x48) = 0;
            *(uint32_t *)(self + 0x4c) = 0;
        }
        flags = st.rand() & ~1u;                // JZ 0x004ee3c7
    } else {                                    // heap self: free(self) 0x004ee3bf
        self = (uint8_t *)crt_malloc(0x58);
        memset(self, 0, 0x58);
        if (arm == 2) {                         // all four slots + one node
            *(uint32_t *)(self + 0x3c) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x40) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x48) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(self + 0x4c) = (uint32_t)(uintptr_t)crt_malloc(8);
            uint8_t *nd = (uint8_t *)crt_malloc(12);
            memset(nd, 0, 12);
            *(uint32_t *)(self + 0x28) = (uint32_t)(uintptr_t)nd;
        }
        flags = 1u + 2u * st.range(0, 1);
    }
    uint32_t *vtbl = (uint32_t *)st.buf(1, 16);
    st.fill(vtbl, 16);
    vtbl[2] = (uint32_t)(uintptr_t)&mwp_release_stub;    // [ECX+0x8] at 0x004ee3aa
    uint32_t *surf = (uint32_t *)st.buf(2, 16);
    st.fill(surf, 16);
    surf[0] = (uint32_t)(uintptr_t)vtbl;
    *(uint32_t *)(self + 0x2c) = st.range(0, 1) ? (uint32_t)(uintptr_t)surf : 0u;
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(self, flags);
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)self);   // MOV EAX,ESI 0x004ee3c7
}

typedef void (__attribute__((thiscall)) *ConfirmRender_t)(void *, void *);
// M145-19 recording helpers (stubs proven by st_font.cpp RecSfc_GetDesc/
// RecSfc_BltFast and the st_mpsetup.cpp smp_pin_font chain, both read THIS
// session). mwf_getdesc pins the 480x640 bounds AND dwRGBBitCount = 0 at
// desc+0x54: 0x00502220 then does its two GetSurfaceDesc calls and bails at
// the pixel-format test through the empty NullSub_0x00403f60 (st_font.cpp:
// 1298-1302; leaving bpp to the stack fill went NONDET in session 592).
static uint32_t g_mwf_log[64];
static int g_mwf_n;
static void mwf_log(uint32_t v) { if (g_mwf_n < 64) g_mwf_log[g_mwf_n++] = v; }
static int32_t __attribute__((stdcall)) mwf_getdesc(void *self, void *desc)
{
    mwf_log(0x005580u); mwf_log((uint32_t)(uintptr_t)self);
    *(uint32_t *)((uint8_t *)desc + 0x08) = 480;   // height (0x004ffe76 bounds)
    *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;   // width
    *(uint32_t *)((uint8_t *)desc + 0x54) = 0;     // bpp 0 -> 0x00502220 bail
    return 0;
}
static int32_t __attribute__((stdcall)) mwf_bltfast(void *self, int32_t x, int32_t y,
                                                    void *srcSfc, const int32_t *rc,
                                                    uint32_t flags)
{
    mwf_log(0x00511Cu); mwf_log((uint32_t)(uintptr_t)self); mwf_log((uint32_t)x);
    mwf_log((uint32_t)y); mwf_log((uint32_t)(uintptr_t)srcSfc);
    if (rc) { mwf_log((uint32_t)rc[0]); mwf_log((uint32_t)rc[1]);
              mwf_log((uint32_t)rc[2]); mwf_log((uint32_t)rc[3]); }
    mwf_log(flags); return 0;
}
static int32_t __attribute__((stdcall)) mwf_lock_stub(void *self, void *r, void *desc,
                                                      uint32_t f, void *u)
{
    mwf_log(0x005640u); (void)self; (void)r; (void)desc; (void)f; (void)u; return 0;
}
static int32_t __attribute__((stdcall)) mwf_unlock_stub(void *self, void *u)
{
    mwf_log(0x005800u); (void)self; (void)u; return 0;
}

// 0x004eef20: thiscall(self, dstSurf; [ESP+0x14] after 4 pushes 0x004eef31 ->
// EBX), RET 4 (0x004ef097). MOVSX word [EDI] (0x004eef35), CMP 4 / JA tail
// (0x004eef3b -> 0x004ef049) is the "opcode > 4" no-op arm (NEGATIVE indices
// take it too: 0xFFFFFFxx unsigned above 4); switch table at 0x004ef09c.
// case 0 with byte [0x005b7fe4] == 0 (0x004eef48-4f): CALL [dstSurf+0x14]
// (0x004eef7e). Tail 0x004ef049: DEC word [EDI+4]; EBP = [EDI+8] is read at
// 0x004ef051 BEFORE the free at 0x004ef081, so the walk continues on a live
// pointer.
// M145-19 (asm dump THIS session; the review row's claims all TRUE) five arms:
//  arm 0 tail-only nodes with index 5..20 AND -20..-5 (the negative class);
//  arm 1/2 counter reaches 0 -> unlink + Mem_Free at 0x004ef081: arm 1 the
//      single node is head (0x004ef05c JZ -> 0x004ef060 head := next), arm 2 a
//      second node unlinks through the prev-walk 0x004ef06b-7d; nodes are
//      crt_malloc'd (Mem_Free(st.buf) would take harness memory) and the final
//      self+0x28 is a heap address -> record-then-null with the derived head
//      code in st.ret;
//  arm 3 switch cases 1..4 (0x004eef86..0x004ef044): SelectAndLoadFont
//      0x004ff140 (byte self+0x44/+0x45, g_GameMode 0x005ba2dc = 5 skips the
//      remap) then DrawTextLine 0x004ffc10 (text = self+0x48/+0x4c, x/y =
//      MOVSX self+0x5a..+0x60 + self+0x18/+0x1c) on the smp_pin_font cached
//      manager fixture (0x005b7e50; records flag +0x0c = 1, metrics at
//      mgr+0x2400); BltFast/GetDesc are recorded through the mock vtable;
//  arm 4 case-0 SOFTWARE leg 0x004eef51-5e: [0x005b7fe4] = 1 -> Surface_
//      SoftwareBlit 0x00502220 with ECX = self+0x2c mock and the RECT
//      self+0x18..+0x24 pinned positive; the bpp-0 bail keeps the interior
//      out (0x00502220's own 300-case test covers the scanlines), the two
//      GetDesc log entries prove the leg ran.
RE_SELFTEST(0x004eef20, "CMenuConfirmPopup_ExecuteRenderCommands", 250)
{
    st.ignore(0x0056f920, 0x510);               // SmartHeap window (Q52 + M135i)
    g_mwf_n = 0;
    memset(g_mwf_log, 0, sizeof g_mwf_log);
    uint8_t *self = (uint8_t *)st.buf(0, 0x64); // reads up to +0x60
    st.fill(self, 0x64);
    *(int32_t *)(self + 0x18) = 10;             // popup x (0x004eefa0/eefd0)
    *(int32_t *)(self + 0x1c) = 20;             // popup y
    *(int32_t *)(self + 0x20) = 14;             // RECT w/h for 0x00502220 (arm 4)
    *(int32_t *)(self + 0x24) = 28;
    *(int16_t *)(self + 0x5a) = (int16_t)st.range(0, 40);
    *(int16_t *)(self + 0x5c) = (int16_t)st.range(0, 40);
    *(int16_t *)(self + 0x5e) = (int16_t)st.range(0, 40);
    *(int16_t *)(self + 0x60) = (int16_t)st.range(0, 40);
    uint32_t *vtbl = (uint32_t *)st.buf(2, 0x90); // 0x90 not 0x80: slot +0x80
    st.fill(vtbl, 0x90);                          // is the guard page (st_font:1344)
    vtbl[0x14 / 4] = (uint32_t)(uintptr_t)&mwp_blt_stub;   // case 0 HW blt
    vtbl[0x1c / 4] = (uint32_t)(uintptr_t)&mwf_bltfast;    // DrawTextLine glyphs
    vtbl[0x58 / 4] = (uint32_t)(uintptr_t)&mwf_getdesc;    // 0x004ffc10 / 0x00502220
    vtbl[0x64 / 4] = (uint32_t)(uintptr_t)&mwf_lock_stub;  // never taken at bpp 0
    vtbl[0x80 / 4] = (uint32_t)(uintptr_t)&mwf_unlock_stub;
    uint8_t *dstSurf = (uint8_t *)st.buf(3, 8);  // arg1 surface (EBX)
    *(uint32_t *)dstSurf = (uint32_t)(uintptr_t)vtbl;
    uint8_t *srcSurf = (uint8_t *)st.buf(7, 8);  // self+0x2c surface (0x004eef51)
    *(uint32_t *)srcSurf = (uint32_t)(uintptr_t)vtbl;
    *(uint32_t *)(self + 0x2c) = (uint32_t)(uintptr_t)srcSurf;
    *(uint8_t *)(uintptr_t)0x005b7fe4 = 0;       // g_bSoftwareBlit_5b7fe4 (arm 4 =1)
    *(uint8_t *)(uintptr_t)0x005ba2dc = 5;       // g_GameMode: no font-id remap
    int arm = (int)(st.index % 5);
    uint8_t *nd[3] = { 0, 0, 0 };
    int n = 0;
    if (arm == 0) {                             // tail-only, index >=5 or <0
        n = (int)st.range(0, 3);
        for (int i = 0; i < n; i++) {
            nd[i] = (uint8_t *)crt_malloc(12);
            memset(nd[i], 0, 12);
            *(int16_t *)(nd[i] + 0) = st.range(0, 1)
                ? (int16_t)st.range(5, 20) : (int16_t)(0 - (int32_t)st.range(5, 20));
            *(int16_t *)(nd[i] + 4) = (int16_t)st.range(2, 100);
            *(uint32_t *)(nd[i] + 8) = (i + 1 < n)
                ? (uint32_t)(uintptr_t)nd[i + 1] : 0u;
        }
    } else if (arm == 1 || arm == 2) {          // counter==1: unlink + free node
        n = (arm == 1) ? 1 : 2;
        for (int i = 0; i < n; i++) {
            nd[i] = (uint8_t *)crt_malloc(12);
            memset(nd[i], 0, 12);
            *(int16_t *)(nd[i] + 0) = (int16_t)st.range(5, 20);
            *(int16_t *)(nd[i] + 4) = (i + 1 == n) ? 1 : (int16_t)st.range(2, 5);
            *(uint32_t *)(nd[i] + 8) = (i + 1 < n)
                ? (uint32_t)(uintptr_t)nd[i + 1] : 0u;
        }
    } else if (arm == 3) {                      // cases 1..4: the font legs
        uint8_t *mgr = (uint8_t *)st.buf(4, 0x3320);   // g_pFontManager_5b7e50
        memset(mgr, 0, 0x3320);
        uint8_t *metrics = mgr + 0x2400;        // 96 glyph records (smp_pin_font)
        for (int i = 0; i < 96; ++i) {
            uint32_t *m = (uint32_t *)(metrics + i * 0x1c);
            m[0] = 0;
            m[1] = (uint32_t)st.range(0, 100);  // +0x04 xoff
            m[2] = (uint32_t)st.range(0, 100);  // +0x08 yoff
            m[3] = (uint32_t)st.range(2, 12);   // +0x0c adv
            m[4] = (uint32_t)st.range(4, 14);   // +0x10 h
            m[5] = 0;
            m[6] = (uint32_t)((int32_t)st.range(0, 6) - 2);   // +0x18
        }
        int fontId = (int)st.range(0, 2);
        for (int id = 0; id <= fontId; ++id) {  // records 0..fontId "loaded"
            uint8_t *rec = mgr + id * 0x220;
            rec[0x0c] = 1;                      // 0x004ff236 JNZ -> cached
            *(uint32_t *)(rec + 0x10) = (uint32_t)(uintptr_t)metrics;
            *(uint32_t *)(rec + 0x14) = (uint32_t)(uintptr_t)srcSurf;  // atlas
            *(int16_t *)(rec + 0x24) = (int16_t)st.range(1, 96);
            rec[0x226] = 32;                    // rec+0x21a first char
            rec[0x227] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);
            rec[0x228] = (uint8_t)(int8_t)st.range(2, 8);
            rec[0x229] = (uint8_t)(int8_t)st.range(8, 14);
            rec[0x22A] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);
        }
        *(uint32_t *)(uintptr_t)0x005b7e50 = (uint32_t)(uintptr_t)mgr;
        self[0x44] = (uint8_t)fontId;           // case 2/4 byte (0x004eefb6/f012)
        self[0x45] = (uint8_t)fontId;           // case 1/3 byte (0x004eef86/eefe4)
        uint8_t *text = (uint8_t *)st.buf(6, 32);
        int len = (int)st.range(0, 24);
        for (int i = 0; i < len; ++i) text[i] = (uint8_t)st.range(32, 122);
        text[len] = 0;
        *(uint32_t *)(self + 0x48) = (uint32_t)(uintptr_t)text;   // case 1/2 text
        *(uint32_t *)(self + 0x4c) = (uint32_t)(uintptr_t)text;   // case 3/4 text
        n = 1;
        nd[0] = (uint8_t *)crt_malloc(12);
        memset(nd[0], 0, 12);
        *(int16_t *)(nd[0] + 0) = (int16_t)(1 + st.range(0, 3));  // cases 1..4
        *(int16_t *)(nd[0] + 4) = (int16_t)st.range(2, 100);
    } else {                                    // arm 4: software blit, case 0
        *(uint8_t *)(uintptr_t)0x005b7fe4 = 1;
        n = 1;
        nd[0] = (uint8_t *)crt_malloc(12);
        memset(nd[0], 0, 12);
        *(int16_t *)(nd[0] + 0) = 0;
        *(int16_t *)(nd[0] + 4) = (int16_t)st.range(2, 100);
    }
    *(uint32_t *)(self + 0x28) = n ? (uint32_t)(uintptr_t)nd[0] : 0u;
    st.call<ConfirmRender_t>(self, dstSurf);
    // record-then-null: after an unlink self+0x28 can hold a per-side heap
    // address; encode it derived, then clear the slot for the memcmp.
    uint32_t h = *(uint32_t *)(self + 0x28);
    st.ret(h == 0 ? 0u : (h == (uint32_t)(uintptr_t)nd[0] ? 1u :
           (h == (uint32_t)(uintptr_t)nd[1] ? 2u : 3u)));
    *(uint32_t *)(self + 0x28) = 0;
    st.ret((uint32_t)g_mwf_n);                  // mock-vtable call count
    st.ret_bytes(g_mwf_log, sizeof g_mwf_log);  // and their arguments
}

// 0x004ef790: thiscall(self, flags; low byte MOV AL,[ESP+0x8] after PUSH ESI
// = E+4, TEST AL,1 at 0x004ef7b3), RET 4. [ESI]=0x53d940 (0x004ef796); free
// [ESI+0xc] when non-NULL (0x00523220 at 0x004ef7a1) WITHOUT nulling the slot
// (the original reuse hazard the rebuild keeps); [ESI]=0x53d840 (0x004ef7ad);
// flags bit0 set frees self (0x004ef7b8); returns EAX = self (0x004ef7c0).
// M145-19 (asm dump THIS session: sites 0x004ef793/79c-7e/a1 / 0x004ef7b3-
// 7b8): both free arms are now driven. free(text) leaves the heap address in
// +0x0c, so that arm cannot run with an st.buf self (st.bufs are memcmp'd raw
// and the fresh address differs per side) -> text free + free(self) run on a
// crt_malloc'd self (136d recipe: st.ignore(0x0056f920), no read-back of any
// freed block, derived st.ret only; the return EAX=self becomes r == w).
RE_SELFTEST(0x004ef790, "CMenuActionWidget_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *w;
    uint32_t flags;
    if (arm == 0) {                             // st.buf self: no frees at all
        w = (uint8_t *)st.buf(0, 0x68);
        st.fill(w, 0x68);
        *(uint32_t *)(w + 0x0c) = 0;            // JZ 0x004ef7a9
        flags = st.rand() & ~1u;                // JZ 0x004ef7c0
    } else {
        w = (uint8_t *)crt_malloc(0x68);        // free(self) needs a heap self
        memset(w, 0, 0x68);
        if (arm == 1 || arm == 3)
            *(uint32_t *)(w + 0x0c) = (uint32_t)(uintptr_t)crt_malloc(8);
        flags = (arm == 3) ? (st.rand() & ~1u)  // free(text), keep self
                           : (1u + 2u * st.range(0, 1)); // free(text)+free(self)
    }
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(w, flags);
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)w); // MOV EAX,ESI 0x004ef7c0
}

// 0x004ef7d0: identical to 0x004ef790 with [ESI]=0x53d920 (0x004ef7d6) and
// the free sites 0x004ef7e1 / 0x004ef7f8 (arm shapes and M145-19 notes there).
RE_SELFTEST(0x004ef7d0, "CMenuPageLinkWidget_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *w;
    uint32_t flags;
    if (arm == 0) {
        w = (uint8_t *)st.buf(0, 0x68);
        st.fill(w, 0x68);
        *(uint32_t *)(w + 0x0c) = 0;            // JZ 0x004ef7e9
        flags = st.rand() & ~1u;                // JZ 0x004ef800
    } else {
        w = (uint8_t *)crt_malloc(0x68);        // free(self) at 0x004ef7f8
        memset(w, 0, 0x68);
        if (arm == 1 || arm == 3)
            *(uint32_t *)(w + 0x0c) = (uint32_t)(uintptr_t)crt_malloc(8);
        flags = (arm == 3) ? (st.rand() & ~1u) : (1u + 2u * st.range(0, 1));
    }
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(w, flags);
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)w); // MOV EAX,ESI 0x004ef800
}

// Fastcall-shaped stub for a widget callback slot [w+0x38]: the callers keep
// ECX = self and set EDX = code (MOV EDX,3 + CALL EAX at 0x004efa3a-3f, and
// MOV EDX,6 + MOV ECX,ESI + CALL EAX at 0x004efb26-2d); nothing is pushed and
// nothing pops after the call, so the target takes both args in registers.
// It counts in the widget buffer (tracked, restored between the two sides).
static void __attribute__((fastcall)) mwp_cb_stub(void *self, int32_t code)
{
    uint8_t *w = (uint8_t *)self;
    *(uint32_t *)(w + 0x40) += 1;
    *(int32_t *)(w + 0x44) = code;
}

// thiscall stub for vtable slot +0x18 (index 6) of the next widget:
// CALL dword ptr [EAX + 0x18] at 0x004efb1c, no stack args.
static void __attribute__((thiscall)) mwp_invokeall_stub(void *self)
{
    uint8_t *w = (uint8_t *)self;
    *(uint32_t *)(w + 0x40) += 1;
}

// 0x004ef810: thiscall(self, flags; low byte only - MOV AL,[ESP+0x8] at
// 0x004ef84c is slot E+0x4 after the PUSH ESI of 0x004ef810), RET 4
// (0x004ef866). [ESI]=0x53d900 (0x004ef816); free [ESI+0xc] when non-NULL
// (0x004ef821); free [ESI+0x5c] UNCONDITIONALLY (MOV/PUSH/CALL 0x004ef829-2d);
// free [ESI+0x64] then zero it when non-NULL (0x004ef83d / 0x004ef845);
// [ESI]=0x53d840 (0x004ef850); TEST AL,1 (0x004ef856) would free(self)
// (0x004ef85b) - not taken; returns EAX=self (0x004ef863).
// Q0083 marked this SKIP for the unconditional free, but every free target is
// pinned NULL and crt_free itself returns at its guard before the SmartHeap
// engine (asm 0x00523220: MOV EAX,[ESP+4]; TEST EAX,EAX; JZ 0x0052322e RET,
// read this session), so the call is a no-op on both sides.
// M145-19 (asm dump THIS session: +0x0c TEST/JZ 0x004ef81c-1e, free 0x004ef821;
// +0x5c unconditional PUSH/CALL 0x004ef829-2d; +0x64 free 0x004ef83d then the
// MOV [ESI+0x64],0 at 0x004ef845; free(self) 0x004ef85b): the arms now run
// every site. free/zero of +0x64 is armable with the ST.BUF self (the slot
// ends 0 on both sides); +0x0c/+0x5c are freed WITHOUT nulling, so those arms
// run only on a crt_malloc'd self that is itself freed (flags=1) and never
// read back - same 136d heap recipe as 0x004ef790 above.
RE_SELFTEST(0x004ef810, "CMenuDropdownWidget_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *w;
    uint32_t flags;
    if (arm <= 1) {                             // st.buf self
        w = (uint8_t *)st.buf(0, 0x80);
        st.fill(w, 0x80);
        *(uint32_t *)(w + 0x0c) = 0;            // JZ 0x004ef829
        *(uint32_t *)(w + 0x5c) = 0;            // free(NULL) at 0x004ef82d
        // arm 1: +0x64 = heap block -> free at 0x004ef83d + null at 0x004ef845
        *(uint32_t *)(w + 0x64) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;
        flags = st.rand() & ~1u;                // JZ 0x004ef863
    } else if (arm == 2) {                      // heap self, all three owned
        w = (uint8_t *)crt_malloc(0x80);        // slots freed + free(self)
        memset(w, 0, 0x80);
        *(uint32_t *)(w + 0x0c) = (uint32_t)(uintptr_t)crt_malloc(8);
        *(uint32_t *)(w + 0x5c) = (uint32_t)(uintptr_t)crt_malloc(8);
        *(uint32_t *)(w + 0x64) = (uint32_t)(uintptr_t)crt_malloc(8);
        flags = 1u + 2u * st.range(0, 1);
    } else {                                    // heap self, all slots NULL
        w = (uint8_t *)crt_malloc(0x80);
        memset(w, 0, 0x80);                     // +0x0c/+0x64 JZ arms, +0x5c=0
        flags = 1u;
    }
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(w, flags);
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)w); // MOV EAX,ESI 0x004ef863
}

// 0x004ef870: same shape, RET 4 (0x004ef8c7), arg read at 0x004ef8aa
// (MOV AL,[ESP+0xc] = slot E+0x4 after three PUSH/ADD pairs). [ESI]=0x53d8e0
// (0x004ef876); free [ESI+0xc] when non-NULL (0x004ef881); free [ESI+0x5c],
// [ESI+0x78] and [ESI+0x7c] unconditionally (0x004ef88d / 0x004ef899 /
// 0x004ef8a5); [ESI]=0x53d840 (0x004ef8b3); TEST AL,1 (0x004ef8b1) would
// free(self) (0x004ef8bc) taken when AL&1; returns EAX=self (0x004ef8c4).
// M145-20 (asm dump THIS session, bytes 568bf18b460c at 0x004ef870): the free
// legs now RUN. st.buf arms take a heap block in every owned slot (free with
// non-NULL at 0x004ef881/88d/899/8a5); the dtor never nulls a slot (no MOV
// [ESI+x],0 in the asm), so the body zeroes the four cells after the call -
// the heap addresses differ per side. Heap-self arms 2/3 own crt_malloc(0x84):
// arm 2 all slots heap, arm 3 all NULL; flags bit 0 fires free(self) at
// 0x004ef8bc (free of an st.buf address would hit the harness pool, so the
// st.buf arms keep AL&1 clear).
RE_SELFTEST(0x004ef870, "CMenuMultiColumnDropdownWidget_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *w;
    uint32_t flags;
    if (arm <= 1) {                             // st.buf self, slots NULL / heap
        w = (uint8_t *)st.buf(0, 0x84);
        st.fill(w, 0x84);
        *(uint32_t *)(w + 0x0c) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;   // TEST/JZ 0x004ef87c
        *(uint32_t *)(w + 0x5c) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;
        *(uint32_t *)(w + 0x78) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;
        *(uint32_t *)(w + 0x7c) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;
        flags = st.rand() & ~1u;                // JZ 0x004ef8c4
    } else {                                    // heap self
        w = (uint8_t *)crt_malloc(0x84);
        memset(w, 0, 0x84);
        if (arm == 2) {
            *(uint32_t *)(w + 0x0c) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(w + 0x5c) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(w + 0x78) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(w + 0x7c) = (uint32_t)(uintptr_t)crt_malloc(8);
        }
        flags = 1u + 2u * st.range(0, 1);       // free(self) at 0x004ef8bc
    }
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(w, flags);
    if (arm <= 1) {                             // record-then-null: per-side
        *(uint32_t *)(w + 0x0c) = 0;            // heap values must not reach
        *(uint32_t *)(w + 0x5c) = 0;            // the st.buf memcmp
        *(uint32_t *)(w + 0x78) = 0;
        *(uint32_t *)(w + 0x7c) = 0;
    }
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)w); // MOV EAX,ESI 0x004ef8c4
}

// 0x004ef8d0: RET 4 (0x004ef90f), arg at 0x004ef8f2 ([ESP+0xc] = E+0x4).
// [ESI]=0x53d8c0 (0x004ef8d6); free [ESI+0xc] when non-NULL (0x004ef8e1);
// free [ESI+0x68] unconditionally (0x004ef8ed); [ESI]=0x53d840 (0x004ef8fb);
// TEST AL,1 (0x004ef8f9) with free(self) at 0x004ef904; returns EAX=self
// (0x004ef90c). M145-20: heap-member arms (chunk-2 recipe) - the dtor does
// not null its slots (no MOV [ESI+x],0 between 0x004ef8d0 and 0x004ef90f),
// so the body zeroes the two cells after the call; AL&1 stays clear for the
// st.buf self, the heap-self arms fire free(self) at 0x004ef904.
RE_SELFTEST(0x004ef8d0, "CMenuSliderWidget_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *w;
    uint32_t flags;
    if (arm <= 1) {
        w = (uint8_t *)st.buf(0, 0x70);
        st.fill(w, 0x70);
        *(uint32_t *)(w + 0x0c) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;   // TEST/JZ 0x004ef8dc
        *(uint32_t *)(w + 0x68) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;
        flags = st.rand() & ~1u;                // JZ 0x004ef90c
    } else {
        w = (uint8_t *)crt_malloc(0x70);
        memset(w, 0, 0x70);
        if (arm == 2) {
            *(uint32_t *)(w + 0x0c) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(w + 0x68) = (uint32_t)(uintptr_t)crt_malloc(8);
        }
        flags = 1u + 2u * st.range(0, 1);       // free(self) at 0x004ef904
    }
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(w, flags);
    if (arm <= 1) {
        *(uint32_t *)(w + 0x0c) = 0;
        *(uint32_t *)(w + 0x68) = 0;
    }
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)w); // MOV EAX,ESI 0x004ef90c
}

// 0x004ef920: RET 4 (0x004ef95f), arg at 0x004ef942 ([ESP+0xc] = E+0x4).
// [ESI]=0x53d8a0 (0x004ef926); free [ESI+0xc] when non-NULL (0x004ef931);
// free [ESI+0x6c] unconditionally (0x004ef93d); [ESI]=0x53d840 (0x004ef94b);
// TEST AL,1 (0x004ef949) with free(self) at 0x004ef954; returns EAX=self
// (0x004ef95c). M145-20: heap-member arms; the body zeroes the two cells
// after the call (the dtor has no slot-null stores, asm 0x004ef920-5f).
RE_SELFTEST(0x004ef920, "CMenuFortSelectorWidget_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *w;
    uint32_t flags;
    if (arm <= 1) {
        w = (uint8_t *)st.buf(0, 0x74);
        st.fill(w, 0x74);
        *(uint32_t *)(w + 0x0c) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;   // TEST/JZ 0x004ef92c
        *(uint32_t *)(w + 0x6c) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;
        flags = st.rand() & ~1u;                // JZ 0x004ef95c
    } else {
        w = (uint8_t *)crt_malloc(0x74);
        memset(w, 0, 0x74);
        if (arm == 2) {
            *(uint32_t *)(w + 0x0c) = (uint32_t)(uintptr_t)crt_malloc(8);
            *(uint32_t *)(w + 0x6c) = (uint32_t)(uintptr_t)crt_malloc(8);
        }
        flags = 1u + 2u * st.range(0, 1);       // free(self) at 0x004ef954
    }
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(w, flags);
    if (arm <= 1) {
        *(uint32_t *)(w + 0x0c) = 0;
        *(uint32_t *)(w + 0x6c) = 0;
    }
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)w); // MOV EAX,ESI 0x004ef95c
}

// 0x004ef970: RET 4 (0x004ef9a3), arg at 0x004ef989 ([ESP+0x8] = E+0x4).
// [ESI]=0x53d880 (0x004ef976); free [ESI+0xc] when non-NULL (0x004ef981);
// [ESI]=0x53d840 (0x004ef98d); TEST AL,1 (0x004ef993) with free(self) at
// 0x004ef998; returns EAX=self (0x004ef9a0). No other owned pointer.
// M145-20: the +0x0c free now runs with a crt_malloc block (cell zeroed after
// the call, per-side address), and the heap-self arms fire free(self).
RE_SELFTEST(0x004ef970, "CMenuConditionalGroupWidget_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *w;
    uint32_t flags;
    if (arm <= 1) {
        w = (uint8_t *)st.buf(0, 0x48);
        st.fill(w, 0x48);
        *(uint32_t *)(w + 0x0c) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;   // TEST/JZ 0x004ef97c
        flags = st.rand() & ~1u;                // JZ 0x004ef9a0
    } else {
        w = (uint8_t *)crt_malloc(0x48);
        memset(w, 0, 0x48);
        if (arm == 2)
            *(uint32_t *)(w + 0x0c) = (uint32_t)(uintptr_t)crt_malloc(8);
        flags = 1u + 2u * st.range(0, 1);       // free(self) at 0x004ef998
    }
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(w, flags);
    if (arm <= 1)
        *(uint32_t *)(w + 0x0c) = 0;
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)w); // MOV EAX,ESI 0x004ef9a0
}

// 0x004ef9b0: identical shape with [ESI]=0x53d860 (0x004ef9b6), free site
// 0x004ef9c1, [ESI]=0x53d840 (0x004ef9cd), TEST AL,1 0x004ef9d3, free(self)
// site 0x004ef9d8 and RET 4 0x004ef9e3. M145-20: +0x0c free runs with a
// crt_malloc block (cell zeroed after the call) and the heap-self arms fire
// free(self) at 0x004ef9d8.
RE_SELFTEST(0x004ef9b0, "CMenuFileListBoxWidget_ScalarDeletingDtor", 200)
{
    st.ignore(0x0056f920, 0x400);               // SmartHeap control block (Q52)
    int arm = (int)(st.index % 4);
    uint8_t *w;
    uint32_t flags;
    if (arm <= 1) {
        w = (uint8_t *)st.buf(0, 0x48);
        st.fill(w, 0x48);
        *(uint32_t *)(w + 0x0c) = (arm == 1)
            ? (uint32_t)(uintptr_t)crt_malloc(8) : 0u;   // TEST/JZ 0x004ef9bc
        flags = st.rand() & ~1u;                // JZ 0x004ef9e0
    } else {
        w = (uint8_t *)crt_malloc(0x48);
        memset(w, 0, 0x48);
        if (arm == 2)
            *(uint32_t *)(w + 0x0c) = (uint32_t)(uintptr_t)crt_malloc(8);
        flags = 1u + 2u * st.range(0, 1);       // free(self) at 0x004ef9d8
    }
    uint8_t *r = (uint8_t *)st.call<ScalarDtor_t>(w, flags);
    if (arm <= 1)
        *(uint32_t *)(w + 0x0c) = 0;
    st.ret((uint32_t)(uintptr_t)r == (uintptr_t)w); // MOV EAX,ESI 0x004ef9e0
}

typedef int (__attribute__((thiscall)) *OnClickDef_t)(void *, int32_t);
// 0x004efa30: thiscall(self, int@E+0x4 never read - RET 4 (0x004efa4d) only
// pops that argument). When [ESI+0x38] != 0 the callback is invoked with
// ECX = self (still the entry ECX, kept by MOV ESI,ECX 0x004efa31) and
// EDX = 3 (0x004efa3a-3f). Return value chain 0x004efa41-4c:
// MOV AL,[ESI+0x11]; NEG AL (CF = (byte != 0)); SBB EAX,EAX (0 or -1);
// AND EAX,6; DEC EAX -> 5 for a non-zero enabled byte, -1 for zero.
RE_SELFTEST(0x004efa30, "CMenuWidget_OnClickDefault", 250)
{
    uint8_t *w = (uint8_t *)st.buf(0, 0x70);
    st.fill(w, 0x70);
    *(uint32_t *)(w + 0x38) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)&mwp_cb_stub : 0u;
    *(uint32_t *)(w + 0x40) = 0;                // stub call counter
    *(int32_t *)(w + 0x44) = 0;                 // stub code slot
    w[0x11] = (uint8_t)st.range(0, 3);          // 0 -> -1, 1..3 -> 5
    st.ret((uint32_t)st.call<OnClickDef_t>(w, (int32_t)st.rand()));
}

typedef void (__attribute__((thiscall)) *InvokeAll_t)(void *);
// 0x004efb10: thiscall(self), bare RET (0x004efb30), no return value. When
// [ESI+0x3c] != 0: EAX = [[ESI+0x3c]] and CALL dword ptr [EAX + 0x18] with
// ECX = that next widget (0x004efb13-1c, vtable slot 6, no stack args). Then,
// and only then, [ESI+0x38] != 0 fires the callback with EDX = 6, ECX = self
// (0x004efb1f-2d) - a chain therefore runs tail-to-head.
RE_SELFTEST(0x004efb10, "CMenuWidget_InvokeAllBoundCallbacks", 250)
{
    uint8_t *w = (uint8_t *)st.buf(0, 0x70);
    uint8_t *n = (uint8_t *)st.buf(1, 0x70);
    uint32_t *vt = (uint32_t *)st.buf(2, 0x20);
    st.fill(w, 0x70);
    st.fill(n, 0x70);
    st.fill(vt, 0x20);
    vt[6] = (uint32_t)(uintptr_t)&mwp_invokeall_stub;  // [EAX+0x18] 0x004efb1c
    *(uint32_t *)(n + 0x00) = (uint32_t)(uintptr_t)vt; // MOV EAX,[ECX] 0x004efb1a
    *(uint32_t *)(n + 0x38) = 0;                // stub stops at n+0x40 anyway
    *(uint32_t *)(n + 0x3c) = 0;                // no further chain
    *(uint32_t *)(n + 0x40) = 0;                // stub call counter
    *(uint32_t *)(w + 0x38) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)&mwp_cb_stub : 0u;
    *(uint32_t *)(w + 0x3c) = st.range(0, 1) ? (uint32_t)(uintptr_t)n : 0u;
    *(uint32_t *)(w + 0x40) = 0;
    *(int32_t *)(w + 0x44) = 0;
    st.call<InvokeAll_t>(w);
}

// ===========================================================================
// M136j batch 3 (session 427): InitFromScript arms and the conditional-group
// render walk (0x004efb40..0x004f0a90).
// ===========================================================================

typedef void (__attribute__((thiscall)) *CondGroupInit_t)(void *, const uint8_t *);
// 0x004efb40: thiscall(self,[ESP+4]=rec), RET 4 (c20400 0x004efb75).
// [ESI+0x11] = 1 (0x004efb46); [ESI+0x38] != 0 fires the callback with EDX = 2
// (MOV EAX,[ESI+0x38] / MOV EDX,2 / CALL EAX at 0x004efb43-53, fastcall shape
// like 0x004efa30). CMP byte [EAX],0xb (0x004efb59): with rec[0] = 0xb the
// JZ skips the fatal arm (MOV ECX,0x56c874 + CALL 0x004ad770 at
// 0x004efb5e-63, never taken) and pushes rec for CALL 0x004efb80
// (ParseScriptData, 0x004efb6f). Its walk needs the mock widget manager at
// 0x005bd4f8 - identical fixture to the 0x004efb80 test at the top of this
// file (type 5/6 and [w+0x60] == rec[1] guarantee the hit; no NULL check).
RE_SELFTEST(0x004efb40, "CMenuConditionalGroupWidget_InitFromScript", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x58);   // ParseScriptData writes up to +0x54..+0x57
    st.fill(self, 0x58);
    uint8_t *rec = (uint8_t *)st.buf(1, 0x10);
    st.fill(rec, 0x10);
    rec[0] = 0x0b;                                // skips the 0x004efb5e fatal arm
    uint8_t *w = (uint8_t *)st.buf(2, 3 * 0x68);  // +5 type, +0x3c next, +0x60 id
    st.fill(w, 3 * 0x68);
    uint8_t *mgr = (uint8_t *)st.buf(3, 0x28);
    st.fill(mgr, 0x28);
    int hit = (int)st.range(0, 2);
    for (int i = 0; i < 3; i++) {
        *(uint32_t *)(w + i * 0x68 + 0x3c) =
            i == 2 ? 0 : (uint32_t)(uintptr_t)(w + (i + 1) * 0x68);
        if (i < hit) w[i * 0x68 + 5] = 0;         // type 0: can never match
        else {
            w[i * 0x68 + 5] = st.range(0, 1) ? 5 : 6;
            w[i * 0x68 + 0x60] = rec[1];          // id matches rec[1]
        }
    }
    *(uint32_t *)(mgr + 0x20) = (uint32_t)(uintptr_t)w;
    *(volatile uint32_t *)0x005bd4f8 = (uint32_t)(uintptr_t)mgr;
    *(uint32_t *)(self + 0x38) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)&mwp_cb_stub : 0u;
    *(uint32_t *)(self + 0x40) = 0;               // stub counter (+0x40/44 are
    *(int32_t *)(self + 0x44) = 0;                // NOT written by ParseScriptData)
    st.call<CondGroupInit_t>(self, rec);
}

typedef void (__attribute__((thiscall)) *FileListInit_t)(void *, const uint8_t *);
// 0x004f02c0: thiscall(self,[ESP+4]=rec), RET 4 (c20400 0x004f033a).
// [ESI+0x11] = 1 (0x004f02c9); callback with EDX = 2 when [ESI+0x38] != 0
// (0x004f02d1-d6). [ESI+0x5] = rec[0] (0x004f02de), [ESI+0x54] = unaligned
// DWORD at rec+1 (0x004f02e1-e6). [ESI+0x7c] = 0 is stored BEFORE the switch
// (0x004f02ec); CMP EAX,5 / JA 0x004f031c (0x004f02e9/0x004f02ef) with the
// switch table at 0x004f0340 read via Ghidra this session: ALL SIX entries
// are 0x004f02f8, so boxType 0..5 run one shared block (+0x30 = 0x12c,
// +0x20 = +0x28 = 0x64, +0x34 = 0xfa, +0x24 = +0x2c = 0x96); boxType > 5
// (unsigned JA) jumps to caseD_6. Tail 0x004f031c-32: +0x84 = +0x60 = 0,
// +0x64 = 0xfffffffd, +0x80 = 0, and [0x005bc200] = 0 (g_unk_5bc200, same
// write on both sides).
RE_SELFTEST(0x004f02c0, "CMenuFileListBoxWidget_InitFromScript", 250)
{
    uint8_t *w = (uint8_t *)st.buf(0, 0x88);      // last write +0x84..+0x87
    st.fill(w, 0x88);
    uint8_t *rec = (uint8_t *)st.buf(1, 8);
    st.fill(rec, 8);
    // 0..5 all share the one table target (verified above); >5 takes the JA.
    *(uint32_t *)(rec + 1) = st.range(0, 1) ? st.range(0, 5) : st.range(6, 255);
    *(uint32_t *)(w + 0x38) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)&mwp_cb_stub : 0u;
    *(uint32_t *)(w + 0x40) = 0;
    *(int32_t *)(w + 0x44) = 0;
    st.call<FileListInit_t>(w, rec);
}

typedef void (__attribute__((thiscall)) *BracketRender_t)(void *, uint32_t);
// 0x004f08f0: thiscall(self, color@E+0x4), RET 4 (c20400 0x004f0a82); the
// color only feeds the PUSH EBP sites 0x004f094c/0x004f0971/0x004f09c3/
// 0x004f09e8/0x004f0a21 inside the style-1/2 arms - unread when those are
// skipped. Body: SUB ESP,0x100 (0x004f08f0), save-buffer at E-0x100
// (LEA EDX,[ESP] 0x004f08f8), copies strlen+1 of [EBX+0xc] there
// (SCASB/copy 0x004f0905-25; the test forces a NUL at <= 200 so the copy
// fits the 0x100 buffer), then switches on byte [EBX+0x7] (MOV AL 0x004f091d)
// with the CMP chain 1 (0x004f0923/27 JNZ 0x004f0998), 2 (0x004f0998/9a JNZ
// 0x004f0a44), 3 (0x004f0a44/46 JNZ 0x004f0a56). Style 3 (0x004f0a48-53):
// +0x28 = +0x2c = -1 (EBP = 0xffffffff from OR EBP,0xffffffff 0x004f0901),
// +0x30 = +0x34 = 0. Every other style goes straight to the tail 0x004f0a56,
// which copies the saved string back over [EBX+0xc] (same buffer, same
// length - fits by construction).
// M145-20 (asm 0x004f0923-0x004f0995 read THIS session): styles 1 and 2 are
// now DRIVEN. 0x004f0929 MOV ECX,[0x005b7e50] / PUSH 0 / CALL 0x004ff140 at
// 0x004f0931; "," (0x004f0936 MOV EDI,0x56c464) and " " (0x004f0967 /
// 0x541314) REP-copied over [EBX+0x0c] with CALL 0x004f0360 (ECX=EBX, color
// PUSHed from [ESP+0x114]) at 0x004f0962/0x004f098d; style 2 uses " " then
// "and " (0x0056c8b0); SelectAndLoadFont re-selects CL=[EBX+6] (PUSH ECX
// 0x004f0995 with stale upper bytes - Font_Load ANDs 0xFF). The fixture is
// the one the armed st_font.cpp tests use: 24 font-manager records with flag
// byte +0x0c set (SelectAndLoadFont fast path 0x004ffb06: MOV byte [ECX],1 /
// MOV [EBP],DL id / MOV [EBP+8],ECX), record layout = slot+0x0c (metrics
// slot+0x10 -> rec+0x04, atlas slot+0x14 -> rec+0x08), and the color slot of
// DrawTextLine 0x004ffc10 (= RE_FUNC, 1998 on BOTH sides) gets the mock
// surface address as "color" - its entry GetDesc [param_2+0x58] and BltFast
// [..+0x1c] run on the recording vtbl. fontAlign is pinned 0..4 (align > 4
// reaches the sprintf 0x00528320 + Explore_FatalErrorExit 0x004ad770 fatal
// chain, 0x004f0872-7f - not armable headless, Q116/Q117 shape).
// g_GameMode_5ba2dc = 5 keeps SelectAndLoadFont's remap switch and the
// mwScaleX/Y resolution gate (mode == 8) closed: identity scale, no x87.
static int32_t __attribute__((stdcall)) mwfont_stub_zero(void *self)
{ (void)self; return 0; }
static int32_t __attribute__((stdcall)) mwfont_getdesc(void *self, void *desc)
{ (void)self;
  *(uint32_t *)((uint8_t *)desc + 0x08) = 480;      // bounds as the 0x004ffc10
  *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;      // test stub fills them
  return 0; }
RE_SELFTEST(0x004f08f0, "CMenuWidget_RenderBracketedGroupText", 300)
{
    static const uint8_t kStyles[] = {0, 3, 4, 5, 200};
    uint8_t *w = (uint8_t *)st.buf(0, 0x48);      // +0x44 page read by 0x004f0360
    st.fill(w, 0x48);
    uint8_t *text = (uint8_t *)st.buf(1, 0x100);
    st.fill(text, 0x100);
    text[st.range(0, 200)] = 0;                   // strlen <= 200 < 0x100 save buffer
    *(uint32_t *)(w + 0x0c) = (uint32_t)(uintptr_t)text;
    int arm = (int)(st.index % 8);
    uint32_t color;
    if (arm < 2) {                                // style 1 / style 2, font fixture
        text[st.range(0, 80)] = 0;                // label <= 80: align-4 copies the
        st.ignore(0x0056f930, 0x500);             // whole line into word[0x84]
        uint8_t *mgr = (uint8_t *)st.buf(2, 0x3320);
        st.fill(mgr, 0x3320);
        uint8_t *metrics = (uint8_t *)st.buf(3, 96 * 0x1c);
        st.fill(metrics, 96 * 0x1c);
        uint32_t *vt = (uint32_t *)st.buf(4, 0x90); // mock surface vtable (0x90:
        st.fill((uint8_t *)vt, 0x90);               // slot +0x80 needs the room)
        vt[0x00 / 4] = (uint32_t)(uintptr_t)&mwfont_stub_zero;  // QueryInterface
        vt[0x08 / 4] = (uint32_t)(uintptr_t)&mwfont_stub_zero;  // Release
        vt[0x14 / 4] = (uint32_t)(uintptr_t)&mwfont_stub_zero;  // Blt
        vt[0x1c / 4] = (uint32_t)(uintptr_t)&mwfont_stub_zero;  // BltFast
        vt[0x58 / 4] = (uint32_t)(uintptr_t)&mwfont_getdesc;    // GetDesc (entry)
        vt[0x64 / 4] = (uint32_t)(uintptr_t)&mwfont_stub_zero;  // Lock
        vt[0x74 / 4] = (uint32_t)(uintptr_t)&mwfont_stub_zero;  // GetPalette
        vt[0x80 / 4] = (uint32_t)(uintptr_t)&mwfont_stub_zero;  // Unlock
        uint8_t *sfc = (uint8_t *)st.buf(5, 8);
        memset(sfc, 0, 8);
        *(uint32_t *)sfc = (uint32_t)(uintptr_t)vt;
        uint8_t *pg = (uint8_t *)st.buf(6, 0x28);  // MenuPage: unk_04/unk_0c used
        st.fill(pg, 0x28);
        int16_t cnt = (int16_t)st.range(1, 64);
        for (int i = 0; i < 24; ++i) {             // all records cached + wired
            mgr[i * 0x220 + 0x0c] = 1;             //   (SelectAndLoadFont fast path)
            *(uint32_t *)(mgr + i * 0x220 + 0x10) = (uint32_t)(uintptr_t)metrics;
            *(uint32_t *)(mgr + i * 0x220 + 0x14) = (uint32_t)(uintptr_t)sfc;
            *(int16_t *)(mgr + i * 0x220 + 0x24) = cnt;   // rec+0x18 count
            mgr[i * 0x220 + 0x226] = 32;                  // rec+0x21a first
        }
        *(volatile uint32_t *)0x005b7e50 = (uint32_t)(uintptr_t)mgr;
        *(volatile uint8_t *)0x005ba2dc = 5;       // no remap, no res-scale gate
        *(volatile int32_t *)0x005fe364 = 0;
        *(volatile int32_t *)0x005fe354 = 0;
        *(volatile int32_t *)0x005749a8 = 0;
        *(volatile uint8_t *)0x005b7fe4 = (uint8_t)(st.range(0, 3) == 0 ? 1 : 0);
        w[0x06] = (uint8_t)st.range(0, 0x17);      // fontId: cached record, < 0x18
        w[0x07] = (uint8_t)(arm + 1);              // style 1 / 2
        *(volatile int32_t *)(w + 0x14) = (int32_t)st.range(0, 4);  // fontAlign 0..4
        *(volatile int32_t *)(w + 0x18) = (int32_t)st.range(0, 40) - 20;
        *(volatile int32_t *)(w + 0x1c) = (int32_t)st.range(0, 8);
        *(volatile int32_t *)(w + 0x20) = (int32_t)st.range(0, 300);
        *(volatile int32_t *)(w + 0x24) = (int32_t)st.range(0, 200);
        *(volatile uint32_t *)(w + 0x44) = (uint32_t)(uintptr_t)pg;
        color = (uint32_t)(uintptr_t)sfc;          // surfOrColor slot (0x004ffc10
    } else {                                       // entry derefs [arg2])
        w[0x07] = kStyles[st.range(0, 4)];         // pre-M145-20 ladder
        color = st.rand();
    }
    st.call<BracketRender_t>(w, color);
}

typedef void (__attribute__((thiscall)) *CondGroupRender_t)(void *, uint32_t);
// 0x004f0a90: thiscall(self, color@E+0x4 - never read), RET 4 (c20400
// 0x004f0b1f). EDX = 1 callback on [EDI+0x38] (0x004f0a97-0x004f0aa3,
// fastcall shape). ESI = v = MOVSX word [[EDI+0x48]] + [EDI+0x4c]
// (0x004f0aa5-0x004f0ab4); EAX = [EDI+0x3c] first chain node.
// Loop 1 (count [EDI+0x50], signed JLE 0x004f0aba / reload+CMP+JL
// 0x004f0af0-af9, index ECX from 0) writes [EAX+0x7]:
//   v == 0 -> 3 (0x004f0abe/0x004f0ac0);  ECX >= v -> 3 (0x004f0ac6/0x004f0aca);
//   ECX == 0 and v > 0 -> 0 (MOV [EAX+7],BL 0x004f0ad8);
//   ECX == v-1 -> 2 (0x004f0add-0x004f0ae4);  else (ECX < v-1) -> 1 (0x004f0aec).
// Loop 2 (count [EDI+0x54], 0x004f0afb-0x004f0b1a) CONTINUES the chain
// (EAX is not reloaded): [EAX+0x7] = (v == 0) ? 3 : 0 (0x004f0b04-0e).
// The step MOV EAX,[EAX+0x3c] (0x004f0af3 / 0x004f0b14) also runs after the
// LAST processed node, so the mock chain must be longer than g1+g2 (max 3+3
// here, chain of 10, wrapped so every +0x3c is readable).
// M145-20 (asm dump THIS session): v = *tv + targetOffset is now PINNED small
// by an arm ladder instead of relying on the random 16-bit tv, so every
// style store runs: v==0 -> 3 at 0x004f0ac0 (loop 1) and 0x004f0b08 (loop 2);
// i>=v -> 3 at 0x004f0aca; i==0 with v>0 -> BL(0) at 0x004f0ad8; i==v-1 -> 2
// at 0x004f0ae4; i<v-1 -> 1 at 0x004f0aec. Arms 1-4 force both counts >= 1 so
// loop 2's (v!=0) -> 0 leg at 0x004f0b0e runs too; arm 5 keeps the old random
// tv/counts fuzz. (The JGE 0x004f0ae8 -> 0x004f0af0 after CMP ECX,EDX cannot
// be taken when i<v: i>=v was excluded at 0x004f0ac8, so the 1-leg is the
// only fallthrough - verified against the dump above.)
RE_SELFTEST(0x004f0a90, "CMenuConditionalGroupWidget_Render", 300)
{
    int arm = (int)(st.index % 6);
    uint8_t *w = (uint8_t *)st.buf(0, 0x58);      // reads up to +0x54..+0x57
    st.fill(w, 0x58);
    int16_t *tv = (int16_t *)st.buf(1, 2);        // MOVSX word target
    uint8_t *ch = (uint8_t *)st.buf(2, 10 * 0x40); // chain: +0x7 style, +0x3c next
    st.fill(ch, 10 * 0x40);
    for (int i = 0; i < 10; i++)
        *(uint32_t *)(ch + i * 0x40 + 0x3c) =
            (uint32_t)(uintptr_t)(ch + ((i + 1) % 10) * 0x40);
    int16_t tval; int32_t target;
    if (arm == 0) { tval = 0; target = 0; }                  // v = 0
    else if (arm == 1) { tval = -3; target = 0; }            // v < 0: i>=v
    else if (arm == 2) {                                      // v = 3 (0,1,2)
        if (st.range(0, 1)) { tval = 3; target = 0; }
        else { tval = 5; target = -2; }                       // ADD leg
    }
    else if (arm == 3) { tval = 2; target = 0; }             // v = 2 (0,2,>=)
    else if (arm == 4) { tval = 100; target = 0; }           // v > counts: 0,1
    else { st.fill((uint8_t *)tv, 2); tval = *tv; target = (int32_t)st.range(0, 9) - 4; }
    *(int16_t *)tv = tval;
    *(uint32_t *)(w + 0x38) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)&mwp_cb_stub : 0u;
    *(uint32_t *)(w + 0x40) = 0;
    *(int32_t *)(w + 0x44) = 0;
    *(uint32_t *)(w + 0x3c) = (uint32_t)(uintptr_t)ch;
    *(uint32_t *)(w + 0x48) = (uint32_t)(uintptr_t)tv;
    *(int32_t *)(w + 0x4c) = target;
    *(int32_t *)(w + 0x50) = (arm == 5) ? (int32_t)st.range(0, 4) - 1
                                        : (int32_t)st.range(1, 3);
    *(int32_t *)(w + 0x54) = (arm == 5) ? (int32_t)st.range(0, 4) - 1
                                        : (int32_t)st.range(1, 3);
    st.call<CondGroupRender_t>(w, st.rand());
}

// ---------------------------------------------------------------------------
// 0x004f1110: CMenuPageLinkWidget_OnClick - FM_GetLeftPress FIRST (PUSH 0,0,0 /
// MOV ECX,0x5b9cdc / CALL 0x004e1760 at 0x4f1113-0x4f111e), TEST EAX/JZ -> -1
// (0x4f1125), guarded callback(this,3) (EDX=3, MOV ECX,ESI at 0x4f112e-0x4f1135),
// enabled +0x11 (MOV AL 0x4f1137, JZ -> -1 0x4f113c), *out = byte [ESI+0x65]
// (MOV ECX,[ESP+8] 0x4f113e, MOV AL,[ESI+0x65] 0x4f1142, store 0x4f1145), byte 0
// at [EAX+0x2] when [0x005bda78] != NULL (0x4f1147-0x4f1150), return MOVSX byte
// [ESI+0x64] (0x4f1154), RET 4. FM_GetLeftPress reads ONLY the press-flags byte
// at 0x005ee710 (return = MOVSX of that byte & 1, the three outs are NULL-guarded
// and here pushed NULL - st_fastmouse.cpp:74-93 getter fixture), so every path
// combination is deterministic; no heap call anywhere -> full coverage.
typedef int (__attribute__((thiscall)) *PageLinkClick_t)(void *, uint8_t *);
RE_SELFTEST(0x004f1110, "CMenuPageLinkWidget_OnClick", 300)
{
    uint8_t *w = (uint8_t *)st.buf(0, 0x80);      // +0x11 en, +0x38 cb, +0x64/+0x65
    st.fill(w, 0x80);
    uint8_t *out = (uint8_t *)st.buf(1, 4);       // [ESP+8] store target (0x4f113e)
    st.fill(out, 4);
    uint8_t *eng = (uint8_t *)st.buf(2, 8);       // mock engine: MOV byte [EAX+2],0 (0x4f1150)
    st.fill(eng, 8);
    *(volatile uint8_t *)0x005ee710 = (uint8_t)st.rand();   // FM press-flags bit 0
    w[0x11] = (uint8_t)st.rand();
    *(uint32_t *)(w + 0x38) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)&mwp_cb_stub : 0u;
    uint32_t savedEng = *(volatile uint32_t *)0x005bda78;
    *(volatile uint32_t *)0x005bda78 =
        st.range(0, 1) ? (uint32_t)(uintptr_t)eng : 0u;
    st.ret(st.call<PageLinkClick_t>(w, out));
    *(volatile uint32_t *)0x005bda78 = savedEng;
}

// ---------------------------------------------------------------------------
// 0x004f1510: CMenuDropdownWidget_OnClick - guarded callback(this,3) FIRST
// (0x4f1514-0x4f1520: MOV EAX,[EDI+0x38]; TEST; JZ; MOV EDX,3; CALL EAX, ECX still
// = self), enabled +0x11 (0x4f1522-0x4f1527, JZ 0x4f1596 = POP EDI; OR EAX,-1;
// RET 4 0x4f159b), FM_GetLeftPress (0x4f1529-0x4f1534, same 0x005ee710 press byte,
// JZ -> -1). PAST the FM gate comes MenuEngine_CreateDropdownListPopup 0x004ec470
// (0x4f1543; heap - the 0x004ec470 create writes the popup node address into
// [engine+0x808], and heap values differ per side, session 426 rule), vtbl slot
// calls, PositionPopupNearWidget and return -2 (MOV EAX,-2 0x4f158c). Second arg
// never read (RET 4 only). M145-20: the popup path IS now driven (arm 3). The
// engine becomes a crt_malloc(0x810) block, so the per-side popup pointer in
// [engine+0x808] never sits in compared memory, and g_pMenuEngine_5bda78 itself
// is st.ignore'd (it holds that heap address). Font-manager fixture as for the
// 0x004f08f0 arms above: 1998 CMenuDropdownPopup_Init (vtbl slot +0x04 =
// 0x004ecb50, called as 1998 code on BOTH sides) starts with
// SelectAndLoadFont(fontNormal=5) at 0x004ecb58-63, then reads UiSkin
// +0x374/+0x8c/+0x94 from the heap engine. listData (w+0x5c) = "" so the line
// loop is skipped (JZ 0x004ecc66), count stays 0, and the enabled-flags copy in
// 0x004ecb20 (w+0x64) transfers MOVSX(count)=0 bytes. If 1998 Init faults inside
// QuickSurfaceCreate (0x004ecc80) on the NULL DirectDraw globals (the suite
// runs at attach, before the device exists), the fault pairs on both sides and
// everything visible before it (mgr +0x00/+0x08, the untouched st.buf cells) is
// equal - 25% of the cases, below the WEAK threshold.
typedef int (__attribute__((thiscall)) *DropClick_t)(void *, int32_t);
RE_SELFTEST(0x004f1510, "CMenuDropdownWidget_OnClick", 300)
{
    int arm = (int)(st.index % 4);
    uint8_t *w = (uint8_t *)st.buf(0, 0x80);
    st.fill(w, 0x80);
    uint8_t snap = (uint8_t)st.rand();
    *(volatile uint8_t *)0x005ee710 = (uint8_t)(arm == 3 ? 1 : snap);
    w[0x11] = (arm == 3) ? 1u : ((snap & 1) ? 0u : (uint8_t)st.rand());
    *(uint32_t *)(w + 0x38) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)&mwp_cb_stub : 0u;
    if (arm == 3) {
        st.ignore(0x0056f920, 0x400);           // SmartHeap control block (Q52)
        st.ignore(0x005bda78, 4);               // engine pointer (heap per side)
        uint8_t *e = (uint8_t *)crt_malloc(0x810);
        memset(e, 0, 0x810);                    // +0x808 chain head = NULL
        *(int32_t *)(e + 0x94) = 300;           // boundsY2 (Init totalH)
        *(int32_t *)(e + 0x8c) = 0;
        *(uint16_t *)(e + 0x374) = (uint16_t)st.range(0, 40);  // arrowB.height
        *(volatile uint32_t *)0x005bda78 = (uint32_t)(uintptr_t)e;
        uint8_t *mgr = (uint8_t *)st.buf(1, 0x3320);
        st.fill(mgr, 0x3320);
        uint8_t *metrics = (uint8_t *)st.buf(2, 96 * 0x1c);
        st.fill(metrics, 96 * 0x1c);
        uint8_t *sfc = (uint8_t *)st.buf(3, 8);
        memset(sfc, 0, 8);
        for (int i = 0; i < 24; ++i) {          // st_font fast-path fixture
            mgr[i * 0x220 + 0x0c] = 1;
            *(uint32_t *)(mgr + i * 0x220 + 0x10) = (uint32_t)(uintptr_t)metrics;
            *(uint32_t *)(mgr + i * 0x220 + 0x14) = (uint32_t)(uintptr_t)sfc;
            *(int16_t *)(mgr + i * 0x220 + 0x24) = (int16_t)st.range(1, 64);
            mgr[i * 0x220 + 0x226] = 32;
        }
        *(volatile uint32_t *)0x005b7e50 = (uint32_t)(uintptr_t)mgr;
        *(volatile uint8_t *)0x005ba2dc = 5;    // no remap switch
        *(volatile int32_t *)0x005fe364 = 0;
        *(volatile int32_t *)0x005fe354 = 0;
        *(volatile int32_t *)0x005749a8 = 0;
        uint8_t *items = (uint8_t *)st.buf(4, 4);   // "" item block (0x004ecbba
        items[0] = 0;                              // JZ skips the line loop)
        *(uint32_t *)(w + 0x5c) = (uint32_t)(uintptr_t)items;
        *(uint32_t *)(w + 0x64) = 0;
    }
    st.ret(st.call<DropClick_t>(w, (int32_t)st.rand()));
}

// ---------------------------------------------------------------------------
// 0x004f15a0: CMenuMultiColumnDropdownWidget_OnClick (hook RE_REPLACE_SIG at
// menu_widgets.cpp:1800) - same gate shape as 0x004f1510 (callback(this,3) at
// 0x4f15a4-0x4f15b0 first, enabled 0x4f15b2-0x4f15b7 JZ 0x4f1617, FM_GetLeftPress
// 0x4f15b9-0x4f15c4 JZ -1), then the same heap path: CreateDropdownListPopup
// 0x004ec470 at 0x4f15d3, popup stores 0x4f15d8-e8 ([+0x30]=w, +0x40=5, +0x41=6,
// +0x04..05=0x0405, +0x4a..4b=[w+8] word), slot 1 call with [w+0x5c] (0x4f15f6),
// slot 4 call (0x4f15fc), 0x004f2010 (0x4f1602), MOV EAX,-2 0x4f160d, RET 4.
// M145-21: mirror of the 0x004f1510 popup arm (arm 3): enabled + heap engine +
// st_font mgr fixture + listData ""; the popup (heap) carries all field stores,
// the vt[1] dispatch into CMenuDropdownPopup_Init faults PAIRED at 0x00500bfc
// (Q118: QuickSurfaceCreate on the NULL DDraw device at attach time), so
// vt[4]/0x004f2010/-2 stay capped with Q118.
RE_SELFTEST(0x004f15a0, "CMenuMultiColumnDropdownWidget_OnClick", 300)
{
    int arm = (int)(st.index % 4);
    uint8_t *w = (uint8_t *)st.buf(0, 0x80);
    st.fill(w, 0x80);
    uint8_t snap = (uint8_t)st.rand();
    *(volatile uint8_t *)0x005ee710 = (uint8_t)(arm == 3 ? 1 : snap);
    w[0x11] = (arm == 3) ? 1u : ((snap & 1) ? 0u : (uint8_t)st.rand());
    *(uint32_t *)(w + 0x38) =
        st.range(0, 1) ? (uint32_t)(uintptr_t)&mwp_cb_stub : 0u;
    if (arm == 3) {
        st.ignore(0x0056f920, 0x400);           // SmartHeap control block (Q52)
        st.ignore(0x005bda78, 4);               // engine pointer (heap per side)
        uint8_t *e = (uint8_t *)crt_malloc(0x810);
        memset(e, 0, 0x810);                    // +0x808 chain head = NULL
        *(int32_t *)(e + 0x94) = 300;           // boundsY2 (Init totalH)
        *(int32_t *)(e + 0x8c) = 0;
        *(uint16_t *)(e + 0x374) = (uint16_t)st.range(0, 40);  // arrowB.height
        *(volatile uint32_t *)0x005bda78 = (uint32_t)(uintptr_t)e;
        uint8_t *mgr = (uint8_t *)st.buf(1, 0x3320);
        st.fill(mgr, 0x3320);
        uint8_t *metrics = (uint8_t *)st.buf(2, 96 * 0x1c);
        st.fill(metrics, 96 * 0x1c);
        uint8_t *sfc = (uint8_t *)st.buf(3, 8);
        memset(sfc, 0, 8);
        for (int i = 0; i < 24; ++i) {          // st_font fast-path fixture
            mgr[i * 0x220 + 0x0c] = 1;
            *(uint32_t *)(mgr + i * 0x220 + 0x10) = (uint32_t)(uintptr_t)metrics;
            *(uint32_t *)(mgr + i * 0x220 + 0x14) = (uint32_t)(uintptr_t)sfc;
            *(int16_t *)(mgr + i * 0x220 + 0x24) = (int16_t)st.range(1, 64);
            mgr[i * 0x220 + 0x226] = 32;
        }
        *(volatile uint32_t *)0x005b7e50 = (uint32_t)(uintptr_t)mgr;
        *(volatile uint8_t *)0x005ba2dc = 5;    // no remap switch
        *(volatile int32_t *)0x005fe364 = 0;
        *(volatile int32_t *)0x005fe354 = 0;
        *(volatile int32_t *)0x005749a8 = 0;
        uint8_t *items = (uint8_t *)st.buf(4, 4);   // "" item block (Init JZ)
        items[0] = 0;
        *(uint32_t *)(w + 0x5c) = (uint32_t)(uintptr_t)items;
        *(uint32_t *)(w + 0x64) = 0;
    }
    st.ret(st.call<DropClick_t>(w, (int32_t)st.rand()));
}

// ---------------------------------------------------------------------------
// 0x004f20d0: DestroyAllMenuPagesAndWidgets (cdecl, no args, RET at 0x4f214d;
// pack asm 0x4f20d0..0x4f214d THIS session). Reads the page root [0x005b7bd8]
// (0x4f20d2); root==0 -> JZ 0x4f2144 WITHOUT any free. Per page EBX:
// firstWidget = [EBX+0x20] (0x4f20e1), nextPage = [EBX+0x18] saved at 0x4f20e9;
// firstWidget==0 -> JZ 0x4f2133: PUSH EBX / CALL 0x00523220 frees the PAGE
// (0x4f2133-0x4f2139). Per widget ECX: next=EDI=[ECX+0x3c], text=ESI=[ECX+0x0c]
// (0x4f20ef-0x4f20f2); the scan 0x4f20f5-0x4f211c walks s=next first, then the
// LATER pages p=[p+0x18] from their [p+0x20], storing [s+0x0c]=0 (0x4f2106 MOV
// [EAX+0xc],EBP) for every s whose s+0x0c equals text (0x4f2101 CMP) - text
// pointers are compared only, never dereferenced. Then 0x4f211e-0x4f2126
// PUSH 1 / CALL [[ECX]+0x1c] (deleting-dtor slot, thiscall ECX=w). Fixture
// widgets use the base CMenuWidget vtable 0x0053d840: Ghidra read_memory THIS
// session shows +0x1c = 0x004ef550, and asm.py shows that dtor only does
// TEST AL,1 -> free(ESI) via 0x00523220 (plus MOV [ESI]=0x53d840, RET 4) - it
// frees ONLY self, so crt_malloc'd widgets are safe. Page/widget nodes are all
// crt_malloc'd per side and freed by the function itself (DPGameSessionList_
// Destroy precedent, st_d3dapp.cpp:157-203): each side frees only its own
// blocks; no fresh heap address lands in a compared location; the SmartHeap
// control block is ignored (Q52). Global [0x005b7bd8] is stored 0 at 0x4f2144
// on EVERY path (quirk kept in the rebuild).
typedef void (__attribute__((cdecl)) *DestroyAll_t)(void);
RE_SELFTEST(0x004f20d0, "DestroyAllMenuPagesAndWidgets", 150)
{
    st.ignore(0x0056f920, 0x400);          // SmartHeap control block (Q52)
    int arm = (int)(st.index % 3);
    if (arm == 0) {                        // NULL-root arm: free never reached
        *(volatile uint32_t *)0x005b7bd8 = 0;
    } else {
        int npages = (arm == 1) ? 1 : (int)(1 + st.range(0, 1));
        uint8_t *page[2];
        // allocate ALL blocks before any link: writing [page[i]+0x18] = page[i+1]
        // in one pass would store the uninitialised stack slot (seen this session:
        // the scan at 0x4f2101 read stale stack garbage and faulted, 44 of 150).
        for (int i = 0; i < npages; ++i) {
            page[i] = (uint8_t *)crt_malloc(0x28);   // freed at 0x4f2133
            memset(page[i], 0, 0x28);
        }
        for (int i = 0; i + 1 < npages; ++i)
            *(uint32_t *)(page[i] + 0x18) = (uint32_t)(uintptr_t)page[i + 1];
        if (arm == 2) {
            uint32_t tokA = 0x77770000u + (uint32_t)st.index;
            uint32_t tokB = tokA ^ 0x12345678u;
            uint8_t *ws[2][3];
            int n[2];
            for (int pg = 0; pg < npages; ++pg) {
                n[pg] = 1 + (int)st.range(0, 2);
                for (int i = 0; i < n[pg]; ++i) {
                    ws[pg][i] = (uint8_t *)crt_malloc(0x48);
                    memset(ws[pg][i], 0, 0x48);
                    *(uint32_t *)(ws[pg][i] + 0x00) = 0x0053d840; // slot 7 = 0x004ef550
                    *(uint32_t *)(ws[pg][i] + 0x0c) = (i == 0) ? tokA : tokB;
                    // forward-link: the PREVIOUS widget points here (never a
                    // slot that is still unallocated)
                    if (i == 0) *(uint32_t *)(page[pg] + 0x20) = (uint32_t)(uintptr_t)ws[pg][0];
                    else *(uint32_t *)(ws[pg][i - 1] + 0x3c) = (uint32_t)(uintptr_t)ws[pg][i];
                }
            }
            // cross-page scan hit: page 1's first widget carries tokA too, so
            // page 0's first widget match-nulls it at 0x4f2106.
            if (npages == 2) *(uint32_t *)(ws[1][0] + 0x0c) = tokA;
        }
        *(volatile uint32_t *)0x005b7bd8 = (uint32_t)(uintptr_t)page[0];
    }
    st.call<DestroyAll_t>();
}

// ---------------------------------------------------------------------------
// 0x004f2370: FreeStringTableResource (fastcall ECX=table, RET at 0x4f23c8;
// pack asm 0x4f2370..0x4f23c8 THIS session). 0x4f2373 CMP dword [EBP],0x0
// DEREFERENCES the table pointer (NULL faults) and JZ 0x4f23be when the first
// slot is 0. Outer walk EBX/ESI over table slots (0x4f2380: EAX=[EBX],
// 0x4f2382 CMP [EAX],0 JZ 0x4f23a4 = empty inner array): for each non-NULL
// inner array, the loop 0x4f238f-0x4f23a2 CRT-frees every string until the
// NULL terminator (CALL 0x00523220 at 0x4f2390; strings are never deref'd,
// only the pointer slots are read), then 0x4f23a4-0x4f23b2 frees the inner
// array itself (PUSH EBX=[slot]; CALL 0x00523220 at 0x4f23a7) and advances to
// the next outer slot, looping while [ESI+4] != 0 (0x4f23ac-0x4f23b9). Then
// EVERY path (also the *table==0 arm) frees the table at 0x4f23be
// (PUSH EBP / CALL 0x00523220). So no arm avoids a free of a heap block: the
// whole fixture is crt_malloc'd per side (DPGameSessionList_Destroy precedent
// st_d3dapp.cpp:157); each side frees only its own blocks, nothing heap-owned
// is read back, and no fresh heap address lands in a compared location.
typedef void (__attribute__((fastcall)) *FreeStrTbl_t)(char ***);
RE_SELFTEST(0x004f2370, "FreeStringTableResource", 200)
{
    st.ignore(0x0056f920, 0x400);          // SmartHeap control block (Q52)
    int nout = (int)(st.index % 3);        // outer slots; nout==0 takes the JZ 0x4f2377 arm
    char ***table = (char ***)crt_malloc((size_t)(nout + 1) * 4);
    table[nout] = 0;                       // 0x4f23ac/0x4f23b7 outer end test
    for (int i = 0; i < nout; ++i) {
        int nstr = (int)st.range(0, 3);    // nstr==0 takes CMP [EAX],0 JZ 0x4f2385
        char **inner = (char **)crt_malloc((size_t)(nstr + 1) * 4);
        for (int j = 0; j < nstr; ++j)
            inner[j] = (char *)crt_malloc(8);  // freed at 0x4f2390, never deref'd
        inner[nstr] = 0;                   // string-loop terminator (0x4f23a0 TEST)
        table[i] = inner;
    }
    st.call<FreeStrTbl_t>(table);          // frees strings, inner arrays, table
}

// ---------------------------------------------------------------------------
// 0x004ef300 MenuScript_ParseMenuPagesAndWidgets: thiscall(ECX = raw script
// buffer), RET 0. Full asm 0x004ef300..0x004ef524 read THIS session (M144-37
// fix rows). Fixture: a hand-built script in st.buf(0); pages/widgets/label
// table are fresh heap blocks - the three heap-pointer globals (g_MenuLabelTable
// 0x5b9a10, g_MenuPageRoot 0x5b7bd8, g_CurMenuPage 0x5bd4f8) are st.ignore'd and
// only DERIVED contents (page indexes, widget text strings, matched label-table
// strings) are recorded through st.ret, so per-run heap addresses never enter a
// compared location. Arms (st.index % 4):
//   0: nPages == 0 -> EDI = the raw integer 0 (0x4ef33f), the tail store
//      0x4ef50f MOV [EDI+0x18] faults at address 0x18 on both sides.
//   1: nLinks 2, 1 page, nWidgets 2: link (0,0) matches c=0 -> table[0] = the
//      widget text (0x4ef498/49e MOV [EBX+ECX*4]).
//   2: nLinks 2, 2 pages (3 + 2 widgets): links (0,1),(1,0) -> table[0],[1].
//   3: nLinks 128: the AL counter wraps (0x4ef4aa INC AL, MOVSX 0x4ef4ac, the
//      CMP/JL 0x4ef4af/4b1 stays true below 0) while ESI keeps walking FORWARD
//      (0x4ef45d ADD ESI,4, 0x4ef4a7 ADD ESI,8) over the buffer end into the
//      guard page: both sides fault at the same st.buf+end address. The old C
//      recomputed data+1+c*2 and walked BACKWARD -> infinite loop (row 2).
typedef void (__attribute__((thiscall)) *ParseMenu_t)(int32_t *);
RE_SELFTEST(0x004ef300, "MenuScript_ParseMenuPagesAndWidgets", 48)
{
    st.ignore(0x0056f920, 0x400);              // SmartHeap control block (Q52)
    st.ignore(0x005b9a10, 4);                  // g_MenuLabelTable (fresh heap ptr)
    st.ignore(0x005b7bd8, 4);                  // g_MenuPageRoot
    st.ignore(0x005bd4f8, 4);                  // g_CurMenuPage
    int arm = (int)(st.index % 4);
    static const uint32_t kBuf[4] = { 0x40, 0x200, 0x200, 0x600 };
    int32_t *data = (int32_t *)st.buf(0, kBuf[arm]);   // zeroed by st.buf
    int nLinks = (arm == 3) ? 128 : (arm == 0 ? 0 : 2);
    data[0] = nLinks;
    int nPages = (arm == 0) ? 0 : (arm == 2 ? 2 : 1);
    data[nLinks * 2 + 1] = nPages;
    if (arm) {
        data[nLinks * 2 + 2] = (arm == 3) ? 0x420 : 0x80;      // pageOffs[0]
        if (arm == 2) data[nLinks * 2 + 3] = 0x90;             // pageOffs[1]
        uint8_t *d = (uint8_t *)data;
        struct Rec { int pgoff, pd, nW; int w0, w1; } recs[2] =
            { { 0x80, 0x19F, (arm == 2) ? 3 : 2, 0xC0, 0xE0 },
              { 0x90, 0x1AF, 2, 0x100, 0 } };
        if (arm == 3) { recs[0].pgoff = 0x420; recs[0].pd = 0x4FF;
                        recs[0].nW = 2; recs[0].w0 = 0x440; recs[0].w1 = 0; }
        int npg = (arm == 2) ? 2 : 1;
        for (int pg = 0; pg < npg; ++pg) {
            const Rec &pr = recs[pg];
            *(uint32_t *)(d + pr.pgoff + 0)  = (uint32_t)pr.nW; // pageRec[0]
            *(uint32_t *)(d + pr.pgoff + 4)  = (uint32_t)pr.pd; // pageRec[1]: +1
            *(uint32_t *)(d + pr.pgoff + 8)  = (uint32_t)pr.w0; // wOffs j=1
            if (pr.w1) *(uint32_t *)(d + pr.pgoff + 0xc) = (uint32_t)pr.w1;
            for (int q = 0; q < 4; ++q)                          // pd[0..3]
                *(uint32_t *)(d + pr.pd + 1 + q * 4) = (uint32_t)st.range(0, 0x100);
            static const char *kTxt[4][2][2] = {              // [arm][page][wi]
                { { 0, 0 }, { 0, 0 } },                       // arm 0: no recs
                { { "W1", 0 }, { 0, 0 } },                    // arm 1
                { { "AA", "BBB" }, { "CCCC", 0 } },           // arm 2
                { { "WR", 0 }, { 0, 0 } }                     // arm 3
            };
            const char *txts[2] = { kTxt[arm][pg][0], kTxt[arm][pg][1] };
            int widx[2] = { pr.w0, pr.w1 };
            for (int wi = 0; wi < 2; ++wi) {
                if (!txts[wi]) continue;
                uint8_t *r = d + widx[wi];
                r[0] = 2;                                       // label widget
                *(uint32_t *)(r + 1) = (uint32_t)st.range(0, 4);// fontAlign
                *(uint32_t *)(r + 5) = (uint32_t)st.range(0, 0x100); // x
                *(uint32_t *)(r + 9) = (uint32_t)st.range(0, 0x100); // y
                r[13] = (uint8_t)st.range(0, 5);                // fontId
                int ti = 0;
                while (txts[wi][ti]) { r[14 + ti] = (uint8_t)txts[wi][ti]; ++ti; }
                r[14 + ti] = 0;                                 // rec+14 text
            }
        }
        if (arm == 1) { data[1] = 0; data[2] = 0; data[3] = 1; data[4] = 0; }
        if (arm == 2) { data[1] = 0; data[2] = 1; data[3] = 1; data[4] = 0; }
        if (arm == 3) { data[1] = 0; data[2] = 0; }             // rest stay 0
    }
    st.call<ParseMenu_t>(data);
    // Derive (arms 1,2 return; arms 0,3 faulted and never reach here).
    char out[96];
    memset(out, 0, sizeof out);
    int pos = 0;
    uint8_t *pg = (uint8_t *)*(volatile uint32_t *)0x005b7bd8;  // g_MenuPageRoot
    for (int pgi = 0; pgi < 4 && pg; ++pgi) {
        if (pos < 80) out[pos++] = (char)(0x40 + *(uint32_t *)(pg + 0x00)); // index
        uint8_t *wt = *(uint8_t **)(pg + 0x20);                 // firstWidget
        for (int wi = 0; wi < 4 && wt; ++wi) {
            const char *t = (const char *)*(uint32_t *)(wt + 0x0c); // text (heap)
            while (*t && pos < 80) out[pos++] = *t++;
            if (pos < 80) out[pos++] = '/';
            wt = *(uint8_t **)(wt + 0x3c);                      // next
        }
        pg = *(uint8_t **)(pg + 0x18);                          // next page
    }
    char **tbl = (char **)0x005b9a10;                           // g_MenuLabelTable
    // Links written: arm1 {(0,0)} -> c=0; arm2 {(0,1),(1,0)} -> c=0,1. The
    // unmatched table slots hold malloc residue - never read.
    int nMatch = (arm == 2) ? 2 : 1;
    if (nMatch > nLinks) nMatch = nLinks;
    for (int c = 0; c < nMatch && pos < 80; ++c) {
        const char *s = tbl[c];
        if (pos < 80) out[pos++] = (char)(s ? '<' : '>');
        if (s) while (*s && pos < 80) out[pos++] = *s++;
        if (pos < 80) out[pos++] = '>';
    }
    st.ret_bytes(out, sizeof out);
}

// ---------------------------------------------------------------------------
// 0x004efde0 CMenuDropdownWidget_InitFromScript: thiscall(ECX = 0x68-byte
// dropdown object, [E+4] = rec), RET 4. Full asm read THIS session; the
// maxlen update is SIGNED (0x4efe63 CMP ECX,EAX / 0x4efe65 JLE, maxlen keeps
// the malloc-arg slot: 0x4efe67 MOV [E+0x4]... see fix row M144-37). Item
// strings live in the rec buffer; text/listData/enabledFlags are fresh heap:
// derived strings + flag bytes go to st.ret and the three pointer fields are
// zeroed in the compared self buffer afterwards.
typedef void (__attribute__((thiscall)) *DropInit_t)(void *, const uint8_t *);
RE_SELFTEST(0x004efde0, "CMenuDropdownWidget_InitFromScript", 150)
{
    st.ignore(0x0056f920, 0x400);              // SmartHeap control block (Q52)
    uint8_t *w = (uint8_t *)st.buf(0, 0x68);   // dropdown object, size 0x68
    st.fill(w, 0x68);
    memset(w + 0x40, 0, 8);                    // stub counters (not written here)
    *(uint32_t *)(w + 0x38) =
        (st.index & 1) ? (uint32_t)(uintptr_t)&mwp_cb_stub : 0u;
    uint8_t *rec = (uint8_t *)st.buf(1, 0x80);
    memset(rec, 0, 0x80);                      // deterministic: trailing zeros
    rec[0] = 5;
    *(uint32_t *)(rec + 1) = (uint32_t)st.range(0, 4);      // fontAlign
    *(uint32_t *)(rec + 5) = (uint32_t)st.range(0, 0x200);  // x
    *(uint32_t *)(rec + 9) = (uint32_t)st.range(0, 0x200);  // y
    rec[13] = (uint8_t)st.range(0, 5);                      // fontId
    int selSel = (int)(st.index % 4);
    rec[14] = (uint8_t)((selSel == 3) ? 0xFF : selSel);     // (int16)(int8) -> -1
    rec[15] = (uint8_t)st.range(0, 0x74);                   // ctrlId
    int cnt = (int)st.range(0, 3);
    rec[16] = (uint8_t)cnt;                                 // itemCnt
    int p = 17;
    for (int i = 0; i < cnt; ++i) {                         // items at rec+17
        int L = (int)st.range(1, 4);
        for (int j = 0; j < L; ++j) rec[p++] = (uint8_t)('a' + i);
        rec[p++] = 0;
    }
    st.call<DropInit_t>(w, rec);
    char out[64];
    memset(out, 0, sizeof out);
    int pos = 0;
    uint8_t *flags = *(uint8_t **)(w + 0x64);               // enabledFlags
    for (int i = 0; i < cnt && pos < 56; ++i) out[pos++] = (char)(flags[i] + '0');
    char *opts = *(char **)(w + 0x5c);                      // listData
    for (int i = 0; i < cnt; ++i) {
        char *s = opts;
        for (int q = 0; q < i; ++q) { while (*s) ++s; ++s; }  // skip item q + NUL
        while (*s && pos < 56) out[pos++] = *s++;             // item i
        if (pos < 56) out[pos++] = '/';
    }
    if (selSel < cnt) {                                     // text = selected item
        const char *t = *(char **)(w + 0x0c);
        while (*t && pos < 56) out[pos++] = *t++;
    }
    st.ret_bytes(out, sizeof out);
    *(uint32_t *)(w + 0x0c) = 0;                            // drop fresh heap ptrs
    *(uint32_t *)(w + 0x5c) = 0;                            // from the compared
    *(uint32_t *)(w + 0x64) = 0;                            // self buffer
}

// ===========================================================================
// 140l-2 (2026-12-05): CMenuDropdownPopup_ProcessInput 0x004ed080.
// thiscall(self) with NO stack args: SUB ESP,8 at 0x004ed080 is undone by
// ADD ESP,8 at 0x004ed597 and every exit is a plain RET (0x004ed59a,
// c3); the only caller 0x004ebc32 `CALL [EAX+0x8]` pushes nothing. The old
// rebuild declared two dummy stack args -> RET 8; the harness's ESP check
// ("stack off by 8 bytes") makes that a FAIL on every case.
// Paths covered without heap/sound (no crt_malloc node, no SoundPlayChannel):
//  arm 0: cursor outside dstRect (+0x18..+0x24 strict, 0x004ed08e-b3) ->
//         SetCursorStyle([0x005b78dc]=NULL, 0) returns at 0x004e7037, EBX=0.
//  arm 1: up band, selected == -1 (0x004ed0fa JZ), upArrow [+0x43] = 0
//         (0x004ed1ab JZ) -> gate with EBX=0 (0x004ed1a7).
//  arm 2: down band mirror, selected == -2, downArrow [+0x44] = 0 (0x004ed328).
//  arm 3: item band with lineHeight so large that the scan is skipped
//         (0x004ed41a JGE): idx = scrollTop = selected -> 0x004ed43a JZ, then
//         FM_GetLeftPress reads byte [0x005ee710] bit 0 = 0 (0x004e1798) -> gate.
// Gate (0x004ed5a9-0x004ed5fa) with BL=0 on random Enter/Esc flag bytes;
// Esc-commit (0x004ed5fe-0x004ed63e) copies items[selected] through the
// POINTER at owner+0x0c (0x004ed625 MOV EDI,[EDX+0xc]) - items[-1]/[-2] are
// valid too (array starts at +8 of its buffer). Not armed: soft-blit 1 (needs
// the Render slot + heap nodes). Return compared as AX only (OR AX,0xffff /
// XOR AX,AX leave the upper EAX half unspecified).
typedef int (__attribute__((thiscall)) *DropPopupInput_t)(void *);
RE_SELFTEST(0x004ed080, "CMenuDropdownPopup_ProcessInput", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x58);
    st.fill(self, 0x58);
    int arm = (int)(st.index % 4);
    int32_t left = (int32_t)st.range(0, 100), top = (int32_t)st.range(0, 100);
    int32_t right = left + (int32_t)st.range(50, 300);
    int32_t bottom = top + (int32_t)st.range(100, 400);
    *(int32_t *)(self + 0x18) = left;
    *(int32_t *)(self + 0x1c) = top;
    *(int32_t *)(self + 0x20) = right;
    *(int32_t *)(self + 0x24) = bottom;
    int32_t arrowH = (int32_t)st.range(0, 20);
    uint8_t *skin = (uint8_t *)st.buf(1, 0x340);
    st.fill(skin, 0x340);
    *(int32_t *)(skin + 0x338) = arrowH;
    *(volatile uint32_t *)0x005bda78 = (uint32_t)(uintptr_t)skin;
    *(volatile uint32_t *)0x005b78dc = 0;          // cursor gallery NULL
    *(volatile uint8_t *)0x005b7fe4 = 0;           // hw blit: no Render tail
    *(volatile uint8_t *)0x005ee710 = 0;           // no left press
    static const uint32_t kKeys[6] = {0x005ee5db, 0x005ee4d3, 0x005ee1bb,
                                      0x005ee5cd, 0x005ee4c5, 0x005ee1ad};
    for (int i = 0; i < 6; i++)
        *(volatile uint8_t *)(uintptr_t)kKeys[i] = (uint8_t)st.range(0, 1);
    // items: 8 strings; array at +8 so items[-2..7] are all valid pointers
    const int n = 8;
    char *strs = (char *)st.buf(2, 10 * 32);
    uint32_t *arr = (uint32_t *)st.buf(3, 12 * 4);
    for (int i = 0; i < 10; i++) {
        int L = (int)st.range(0, 30);
        for (int j = 0; j < L; j++) strs[i * 32 + j] = (char)('a' + st.range(0, 25));
        strs[i * 32 + L] = 0;
        arr[i] = (uint32_t)(uintptr_t)(strs + i * 32);
    }
    *(uint32_t *)(self + 0x38) = (uint32_t)(uintptr_t)(arr + 2);
    uint8_t *owner = (uint8_t *)st.buf(4, 0x14);
    st.fill(owner, 0x14);
    char *dst = (char *)st.buf(5, 64);
    *(uint32_t *)(owner + 0x0c) = (uint32_t)(uintptr_t)dst;
    *(uint32_t *)(self + 0x30) = (uint32_t)(uintptr_t)owner;
    int16_t sel = (int16_t)st.range(0, n - 1);
    int32_t cx = left + 1 + (int32_t)st.range(0, (uint32_t)(right - left - 2));
    int32_t cy;
    int32_t upLimit = top + arrowH + 6, downStart = bottom - arrowH - 6;
    if (arm == 0) {                                // one bound violated
        switch (st.range(0, 3)) {
        case 0: cx = left - (int32_t)st.range(0, 5); break;
        case 1: cx = right + (int32_t)st.range(0, 5); break;
        }
        cy = top + 1 + (int32_t)st.range(0, (uint32_t)(bottom - top - 2));
        if (cx > left && cx < right)
            cy = st.range(0, 1) ? top - (int32_t)st.range(0, 5)
                                : bottom + (int32_t)st.range(0, 5);
    } else if (arm == 1) {
        cy = top + 1 + (int32_t)st.range(0, (uint32_t)(upLimit - top - 1));
        sel = -1;
        self[0x43] = 0;
    } else if (arm == 2) {
        cy = downStart + (int32_t)st.range(0, (uint32_t)(bottom - downStart - 1));
        sel = -2;
        self[0x44] = 0;
    } else {
        cy = upLimit + 1 + (int32_t)st.range(0, (uint32_t)(downStart - upLimit - 2));
        *(int16_t *)(self + 0x4c) = 1000;          // rowY >= downStart: no scan
        *(int16_t *)(self + 0x4e) = sel;           // idx = scrollTop = selected
    }
    *(int16_t *)(self + 0x4a) = sel;
    *(volatile int32_t *)0x005b7874 = cx;
    *(volatile int32_t *)0x005b7878 = cy;
    int r = st.call<DropPopupInput_t>(self);
    st.ret((uint16_t)r);
}
