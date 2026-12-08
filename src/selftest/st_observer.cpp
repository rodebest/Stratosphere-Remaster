// Differential self-tests for src/game/observer.cpp (M136ae session 533): the eight
// remaining blind hooks of the CObserverList / CObserverListIterator layer and
// CSplashWindow_Destroy. Structs: src/game/vfs.h (CObserverListNode 0x0c,
// CObserverChainNode 0x0c, CObserverList 0x18, CObserverListIterator 0x20) and
// src/game/observer.h (CSplashWindow 0xfa8). See src/core/selftest.h.
//
// Mock-vtable pattern (M136r recipe in st_vfs.cpp): the vtables are file-static
// arrays whose slots hold the addresses of the stubs below - identical on both sides.
// The stubs record into EXTENDED bytes of the object buffers (list buffer 0x30,
// iterator buffer 0x40), so every notification is compared automatically. They never
// record a raw heap-node pointer (it differs per side): they record node->data, which
// the body set to the same value on both sides.
//
// Heap arms follow the 136d recipe: blocks come from the crt_malloc thunk 0x005230f0
// (1998 code on both sides; st_vfs.cpp:373), frees go through the same SmartHeap
// engine, only DERIVED values are st.ret'ed, heap-valued cells written into compared
// buffers are re-set by the body afterwards, and st.ignore(0x0056f920,0x400) covers
// the SmartHeap control block (Q52/Q93 convention).
#include "../core/selftest.h"
#include "../game/vfs.h"
#include "../game/observer.h"

namespace {

void *ob_listVt[8];   // CObserverList mock vtable: slot 5 (+0x14) used
void *ob_iterVt[12];  // CObserverListIterator mock vtable: slot 9 (+0x24) used

void __attribute__((thiscall)) ob_listSlot5(CObserverList *self, CObserverListNode *node)
{
    uint32_t *w = (uint32_t *)self;          // +0x18/+0x1c: extended list buffer
    w[6] = 0x4c53;
    w[7] = (uint32_t)(node ? (uintptr_t)node->data : 0);
}
void __attribute__((thiscall)) ob_iterSlot9(CObserverListIterator *self, CObserverListNode *node)
{
    uint32_t *w = (uint32_t *)self;          // +0x20/+0x24: extended iterator buffer
    w[8] = 0x4954;
    w[9] = (uint32_t)(node ? (uintptr_t)node->data : 0);
}

void *ob_wire(void) { ob_listVt[5] = (void *)&ob_listSlot5; ob_iterVt[9] = (void *)&ob_iterSlot9; return 0; }
void *ob_malloc(size_t n) { return ((void *(*)(size_t))(uintptr_t)0x005230f0u)(n); }

} // namespace

// 0x004de8a0 RemoveCurrent: gate isRegistered && current; then notify pair +
// unlink/free/count--. current must be a heap block (it is Mem_Free'd) -> the body
// nulls it->current after the call (heap value). Chain links are st.buf (notify does
// not free them) - but the chain iterator may be self or another object.
typedef void (__attribute__((thiscall)) *RemCur_t)(CObserverListIterator *);
RE_SELFTEST(0x004de8a0, "CObserverListIterator_RemoveCurrent", 60)
{
    st.ignore(0x0056f920u, 0x400);
    ob_wire();
    CObserverListIterator *it = (CObserverListIterator *)st.buf(0, 0x40);
    CObserverList *list = (CObserverList *)st.buf(1, 0x30);
    CObserverListIterator *it2 = (CObserverListIterator *)st.buf(2, 0x40);
    CObserverListNode *nbr = (CObserverListNode *)st.buf(3, 0x0c);
    CObserverChainNode *link = (CObserverChainNode *)st.buf(4, 0x0c);
    st.fill(it, 0x40); st.fill(list, 0x30); st.fill(it2, 0x40); st.fill(nbr, 0x0c);
    it->vtable = ob_iterVt; list->vtable = ob_listVt; it2->vtable = ob_iterVt;
    it->list = list;
    link->prev = 0; link->iterator = (st.range(0, 1) ? it : it2); link->next = 0;
    list->iteratorsHead = link;
    int arm = (int)st.range(0, 3);
    CObserverListNode *node = 0;
    if (arm >= 2) {
        it->isRegistered = 1;
        node = (CObserverListNode *)ob_malloc(0x0c);
        node->data = (void *)(uintptr_t)0x44440000u;   // same value both sides
        node->prev = nbr; node->next = 0;
        nbr->prev = 0; nbr->next = (CObserverListNode *)(uintptr_t)0x7777u;
        it->current = node;
        list->count = (int32_t)st.rand();
    } else {
        it->isRegistered = arm;                        // 0/1
        it->current = 0;                               // gate half 2
    }
    st.call<RemCur_t>(it);
    if (arm >= 2) it->current = 0;                     // remove heap value from the compared buffer
    st.ret(list->count);
}

// 0x004de950 RemoveNode(self,list; node): same inner pair with node as the argument
// (NULL arm returns at 0x004de958). The node pointer lives only in a register/stack
// slot, so NO compared cell ever holds a heap value here.
typedef void (__attribute__((thiscall)) *RemNode_t)(CObserverList *, CObserverListNode *);
RE_SELFTEST(0x004de950, "CObserverList_RemoveNode", 60)
{
    st.ignore(0x0056f920u, 0x400);
    ob_wire();
    CObserverList *list = (CObserverList *)st.buf(0, 0x30);
    CObserverListIterator *it = (CObserverListIterator *)st.buf(1, 0x40);
    CObserverListNode *nbr = (CObserverListNode *)st.buf(2, 0x0c);
    CObserverChainNode *link = (CObserverChainNode *)st.buf(3, 0x0c);
    st.fill(list, 0x30); st.fill(it, 0x40); st.fill(nbr, 0x0c);
    list->vtable = ob_listVt; it->vtable = ob_iterVt;
    link->prev = 0; link->iterator = it; link->next = 0;
    list->iteratorsHead = link;
    CObserverListNode *node = 0;
    if (st.range(0, 2)) {                              // 1/3 NULL-node arm
        node = (CObserverListNode *)ob_malloc(0x0c);
        node->data = (void *)(uintptr_t)0x55550000u;
        node->prev = (st.range(0, 1) ? nbr : 0);
        node->next = 0;
        st.fill(nbr, 0x0c); nbr->next = 0;             // keep the unlink writes bounded
        list->count = (int32_t)st.rand();
    }
    st.call<RemNode_t>(list, node);
    st.ret(list->count);
}

// 0x004de9f0 Iterator_Construct(self, list) RET 4 -> returns self (st.buf address,
// equal). Registered iff list && list->unk_04; the fresh 0xc chain link is heap and
// becomes iteratorsHead with prev=NULL, next=oldHead (the original does NOT store
// through the old head's prev - quirk); derived relations then oldHead restored.
typedef CObserverListIterator *(__attribute__((thiscall)) *Ctor_t)(CObserverListIterator *, CObserverList *);
RE_SELFTEST(0x004de9f0, "CObserverListIterator_Construct", 150)
{
    st.ignore(0x0056f920u, 0x400);
    CObserverListIterator *it = (CObserverListIterator *)st.buf(0, 0x40);
    CObserverList *list = (CObserverList *)st.buf(1, 0x30);
    CObserverChainNode *oldLink = (st.range(0, 1) ? (CObserverChainNode *)st.buf(2, 0x0c) : 0);
    st.fill(it, 0x40); st.fill(list, 0x30);
    if (oldLink) st.fill(oldLink, 0x0c);
    int arm = (int)st.range(0, 2);                     // 0: no list, 1: unk_04=0, 2: registered
    CObserverList *lp = arm == 0 ? 0 : list;
    if (lp) lp->unk_04 = arm == 1 ? 0 : (int32_t)st.range(1, 9);
    if (lp) lp->iteratorsHead = oldLink;
    CObserverListIterator *r = st.call<Ctor_t>(it, lp);
    st.ret(r == it);
    st.ret(it->isRegistered);
    st.ret(it->index);
    st.ret(it->current == 0);
    if (lp && lp->iteratorsHead != oldLink) {          // registered arm: heap link was pushed
        CObserverChainNode *p = lp->iteratorsHead;
        st.ret(p != 0 && p->prev == 0 && p->iterator == it && p->next == oldLink);
        lp->iteratorsHead = oldLink;                   // remove heap value from the buffer
    }
}

// 0x004deb10 CObserverListNode_ScalarDeletingDtor(self, flags) RET 4: unlink from the
// neighbour chain (next->prev=prev, prev->next=next, nextNext->prev=next), free when
// flags&1, returns self. self is a heap block (flags=1 frees it); neighbour updates
// are in st.buf cells; data field carries the same marker both sides.
typedef CObserverListNode *(__attribute__((thiscall)) *NodeDtor_t)(CObserverListNode *, uint32_t);
RE_SELFTEST(0x004deb10, "CObserverListNode_ScalarDeletingDtor", 120)
{
    st.ignore(0x0056f920u, 0x400);
    CObserverListNode *self = (CObserverListNode *)ob_malloc(0x0c);
    CObserverListNode *p1 = (CObserverListNode *)st.buf(0, 0x0c); // prev neighbour
    CObserverListNode *n1 = (CObserverListNode *)st.buf(1, 0x0c); // next neighbour
    CObserverListNode *n2 = (CObserverListNode *)st.buf(2, 0x0c); // next->next
    st.fill(p1, 0x0c); st.fill(n1, 0x0c); st.fill(n2, 0x0c);
    self->data = (void *)(uintptr_t)0x66660000u;
    self->prev = st.range(0, 1) ? p1 : 0;
    self->next = st.range(0, 1) ? n1 : 0;
    n1->next = st.range(0, 1) ? n2 : 0;
    uint32_t flags = st.range(0, 3);                   // 0/2 = no free, 1/3 = free
    st.ret(st.call<NodeDtor_t>(self, flags) == 0);     // heap pointer itself never recorded
}

// 0x004deb60 CObserverListIterator_ScalarDeletingDtor(self, flags) RET 4: re-store the
// unregistered iterator vftable (0x0053d558 - constant, compared), walk
// list->iteratorsHead for iterator==self (first match), unlink + free that link, set
// isRegistered=0 even on no-match, free self when flags&1. self is heap for the
// flags&1 arms; the matched link is heap and its neighbours/heads end up st.buf/NULL.
typedef CObserverListIterator *(__attribute__((thiscall)) *IterDtor_t)(CObserverListIterator *, uint32_t);
RE_SELFTEST(0x004deb60, "CObserverListIterator_ScalarDeletingDtor", 80)
{
    st.ignore(0x0056f920u, 0x400);
    CObserverListIterator *self = (CObserverListIterator *)ob_malloc(0x20);
    CObserverList *list = (CObserverList *)st.buf(0, 0x30);
    CObserverListIterator *other = (CObserverListIterator *)st.buf(1, 0x20);
    CObserverChainNode *lA = (CObserverChainNode *)st.buf(2, 0x0c);
    CObserverChainNode *lB = (CObserverChainNode *)st.buf(3, 0x0c);
    st.fill(list, 0x30); st.fill(other, 0x20); st.fill(lA, 0x0c); st.fill(lB, 0x0c);
    self->vtable = ob_iterVt; self->list = list;
    int arm = (int)st.range(0, 3);                     // 0 unreg, 1 match-head, 2 match-second, 3 no-match
    CObserverChainNode *hl = (CObserverChainNode *)ob_malloc(0x0c); // heap link: iterator=self
    hl->prev = 0; hl->iterator = self; hl->next = 0;
    lB->prev = 0; lB->iterator = other; lB->next = 0;
    if (arm == 0) {
        self->isRegistered = 0; list->iteratorsHead = lB;
    } else if (arm == 1) {
        self->isRegistered = 1; list->iteratorsHead = hl;
    } else if (arm == 2) {
        self->isRegistered = 1; lB->next = hl; hl->prev = lB; list->iteratorsHead = lB;
    } else {
        self->isRegistered = 1; list->iteratorsHead = lB;  // only other-iterator link
    }
    uint32_t flags = st.range(0, 1);
    st.ret(st.call<IterDtor_t>(self, flags) == 0);     // self heap -> pointer not comparable
    st.ret(list->iteratorsHead != 0);                  // (arm 1 freed the single link)
    list->iteratorsHead = (arm == 1) ? 0 : lB;         // normalize away any head we know
}

// 0x004debe0 CObserverList_UnregisterIterator(self, iter) RET 4: same walk, but
// iter->isRegistered stays untouched. Matched link is heap -> freed; heads/links
// normalized like the dtor test.
typedef void (__attribute__((thiscall)) *UnregIt_t)(CObserverList *, CObserverListIterator *);
RE_SELFTEST(0x004debe0, "CObserverList_UnregisterIterator", 120)
{
    st.ignore(0x0056f920u, 0x400);
    CObserverList *list = (CObserverList *)st.buf(0, 0x30);
    CObserverListIterator *iter = (CObserverListIterator *)st.buf(1, 0x20);
    CObserverListIterator *other = (CObserverListIterator *)st.buf(2, 0x20);
    CObserverChainNode *lA = (CObserverChainNode *)st.buf(3, 0x0c);
    CObserverChainNode *hl = (CObserverChainNode *)ob_malloc(0x0c);
    st.fill(list, 0x30); st.fill(iter, 0x20); st.fill(other, 0x20); st.fill(lA, 0x0c);
    hl->prev = 0; hl->iterator = iter; hl->next = 0;
    lA->prev = 0; lA->iterator = other; lA->next = 0;
    int arm = (int)st.range(0, 2);                     // 0 head-match, 1 second-match, 2 no-match
    if (arm == 0) list->iteratorsHead = hl;
    else if (arm == 1) { lA->next = hl; hl->prev = lA; list->iteratorsHead = lA; }
    else list->iteratorsHead = lA;
    iter->isRegistered = (int32_t)st.range(0, 3);      // must NOT be touched (unlike the dtor)
    st.call<UnregIt_t>(list, iter);
    st.ret(iter->isRegistered);
    st.ret(list->iteratorsHead != 0);
    if (list->iteratorsHead != lA) list->iteratorsHead = 0;
}

// 0x004dec30 CObserverList_NotifyIteratorsOfRemoval(self, node) RET 4: list vtable
// slot +0x14 fires EVEN for node==NULL (0x004dec44 precedes the node tests), then the
// iterator broadcast slot +0x24 per chain link only when node != 0. No frees -> the
// whole fixture (chain links included) is st.buf and fully compared.
typedef void (__attribute__((thiscall)) *Notify_t)(CObserverList *, CObserverListNode *);
RE_SELFTEST(0x004dec30, "CObserverList_NotifyIteratorsOfRemoval", 200)
{
    ob_wire();
    CObserverList *list = (CObserverList *)st.buf(0, 0x30);
    CObserverListNode *node = (CObserverListNode *)st.buf(1, 0x0c);
    CObserverListIterator *it1 = (CObserverListIterator *)st.buf(2, 0x40);
    CObserverListIterator *it2 = (CObserverListIterator *)st.buf(3, 0x40);
    CObserverChainNode *l1 = (CObserverChainNode *)st.buf(4, 0x0c);
    CObserverChainNode *l2 = (CObserverChainNode *)st.buf(5, 0x0c);
    st.fill(list, 0x30); st.fill(node, 0x0c); st.fill(it1, 0x40); st.fill(it2, 0x40);
    list->vtable = ob_listVt; it1->vtable = ob_iterVt; it2->vtable = ob_iterVt;
    l1->prev = 0; l1->iterator = it1; l1->next = (st.range(0, 1) ? l2 : 0);
    l2->prev = l1; l2->iterator = it2; l2->next = 0;
    list->iteratorsHead = (st.range(0, 2) ? l1 : 0);
    st.call<Notify_t>(list, st.range(0, 2) ? node : 0);
}

// 0x004dee20 CSplashWindow_Destroy(self), thiscall RET 0: DeleteObject(+0xfa4) then
// DestroyWindow(+0xfa0), each TEST-guarded, neither field cleared afterwards.
// GDI/window handles: NULL arm, freshly created real objects (CreateBitmap /
// CreateWindowExA from the body -> same API result class both sides; the handle
// VALUES differ but the cells are RESET to 0 after the call), and invalid random
// handles (arm 4) - Win32 validates handles in user mode and returns 0; the run
// shows whether both sides behave alike.
typedef void (__attribute__((thiscall)) *Splash_t)(CSplashWindow *);
RE_SELFTEST(0x004dee20, "CSplashWindow_Destroy", 60)
{
    CSplashWindow *w = (CSplashWindow *)st.buf(0, sizeof(CSplashWindow));
    st.fill(w, sizeof(CSplashWindow));
    int arm = (int)st.range(0, 4);
    static uint8_t pat[4] = { 0, 0, 0, 0 };
    void *bmp = 0, *wnd = 0;
    if (arm == 1 || arm == 3) bmp = CreateBitmap(1, 1, 1, 1, pat);
    if (arm == 2 || arm == 3) wnd = (void *)CreateWindowExA(0, "STATIC", "x", 0, 0, 0, 4, 4, 0, 0, 0, 0);
    if (arm == 4) { bmp = (void *)(uintptr_t)st.rand(); wnd = (void *)(uintptr_t)st.rand(); }
    w->hbitmap = bmp;
    w->hwnd = wnd;
    st.call<Splash_t>(w);
    w->hbitmap = 0; w->hwnd = 0;   // handle cells held side-specific values
}

// ============================================================================
// 140z-V5b (session 532): the remaining blind observer rows - CObserverList
// PopFront/PopBack (0x004de3c0/0x004de4b0), CObserverList_ScalarDeletingDtor
// (0x004de920) and CObserverListIterator_OnNodeUnlink (0x004deac0). The two
// RE_SELFTEST_SKIP lines in st_vfs.cpp go away: the 136d heap recipe plus the
// mock vtables above arm all four now (helpers: obs_list_notify_all = list
// slot +0x14 + chain slot +0x24, obs_list_unlink_and_free = neighbour patch +
// Mem_Free(node) + count--, observer.cpp:40-60).
// ============================================================================

namespace {
void __attribute__((thiscall)) ob_iterSlot2(CObserverListIterator *self)  // vtable +0x08
{
    uint32_t *w = (uint32_t *)self;                 // +0x28: extended iterator buffer
    w[10] = 0x535432;
}
void __attribute__((thiscall)) ob_iterSlot3(CObserverListIterator *self)  // vtable +0x0c
{
    uint32_t *w = (uint32_t *)self;                 // +0x2c: extended iterator buffer
    w[11] = 0x535433;
}
void *ob_wire_steps(void) { ob_iterVt[2] = (void *)&ob_iterSlot2;
                           ob_iterVt[3] = (void *)&ob_iterSlot3; return 0; }
} // namespace

// --- 0x004de3c0 PopFront / 0x004de4b0 PopBack (thiscall(self), RET): node =
// list->head / list->tail; when nonzero, notify pair then unlink+free+count--
// (observer.cpp:207-225). head/tail neighbours are kept NULL-anchored (node is
// the first/last element) so the neighbour patching never writes a heap value
// into a compared buffer; the head/tail cells themselves are re-set afterwards.
typedef void (__attribute__((thiscall)) *Pop_t)(CObserverList *);
static CObserverListNode *s_popnode;   // the heap node the body created (for normalize)
RE_SELFTEST(0x004de3c0, "CObserverList_PopFront", 60)
{
    st.ignore(0x0056f920u, 0x400);
    ob_wire();
    CObserverList *list = (CObserverList *)st.buf(0, 0x30);
    CObserverListIterator *it = (CObserverListIterator *)st.buf(1, 0x40);
    CObserverChainNode *link = (CObserverChainNode *)st.buf(2, 0x0c);
    st.fill(list, 0x30); st.fill(it, 0x40); st.fill(link, 0x0c);
    list->vtable = ob_listVt; it->vtable = ob_iterVt;
    link->prev = 0; link->iterator = it; link->next = 0;
    int arm = (int)st.range(0, 3);
    CObserverListNode *node = 0;
    if (arm >= 1) {
        node = (CObserverListNode *)ob_malloc(0x0c);
        node->data = (void *)(uintptr_t)0x33330000u;
        node->prev = 0;                               // head: no prev neighbour
        node->next = (arm >= 2) ? (CObserverListNode *)ob_malloc(0x0c) : 0;
        if (node->next) { node->next->data = (void *)(uintptr_t)0x33340000u;
                          node->next->prev = node; node->next->next = 0; }
    }
    s_popnode = node;
    list->head = node;
    list->tail = node->next ? node->next : node;
    list->iteratorsHead = (arm == 3) ? link : 0;      // chain-broadcast arm
    list->count = (int32_t)st.range(0, 1000);
    st.call<Pop_t>(list);
    list->head = 0; list->tail = 0;                   // remove heap node values
    st.ret(link->iterator == it);
}
RE_SELFTEST(0x004de4b0, "CObserverList_PopBack", 60)
{
    st.ignore(0x0056f920u, 0x400);
    ob_wire();
    CObserverList *list = (CObserverList *)st.buf(0, 0x30);
    CObserverListIterator *it = (CObserverListIterator *)st.buf(1, 0x40);
    CObserverChainNode *link = (CObserverChainNode *)st.buf(2, 0x0c);
    st.fill(list, 0x30); st.fill(it, 0x40); st.fill(link, 0x0c);
    list->vtable = ob_listVt; it->vtable = ob_iterVt;
    link->prev = 0; link->iterator = it; link->next = 0;
    int arm = (int)st.range(0, 3);
    CObserverListNode *node = 0;
    if (arm >= 1) {
        node = (CObserverListNode *)ob_malloc(0x0c);
        node->data = (void *)(uintptr_t)0x44440000u;
        node->next = 0;                               // tail: no next neighbour
        node->prev = (arm >= 2) ? (CObserverListNode *)ob_malloc(0x0c) : 0;
        if (node->prev) { node->prev->data = (void *)(uintptr_t)0x44450000u;
                          node->prev->next = node; node->prev->prev = 0; }
    }
    s_popnode = node;
    list->head = node->prev ? node->prev : node;
    list->tail = node;
    list->iteratorsHead = (arm == 3) ? link : 0;
    list->count = (int32_t)st.range(0, 1000);
    st.call<Pop_t>(list);
    list->head = 0; list->tail = 0;
    st.ret(link->iterator == it);
}

// --- 0x004de920 CObserverList_ScalarDeletingDtor(self, flags) RET 4: re-store
// the plain vftable 0x0053d540, clear unk_04, Mem_Free(self) iff bit0
// (observer.cpp:306-314). st.buf self compares both stores; heap self exercises
// the free with derived checks only.
typedef CObserverList *(__attribute__((thiscall)) *ListDtor_t)(CObserverList *, uint32_t);
RE_SELFTEST(0x004de920, "CObserverList_ScalarDeletingDtor", 30)
{
    st.ignore(0x0056f920u, 0x400);
    bool heapSelf = (st.range(0, 2) == 0);
    CObserverList *self;
    if (heapSelf) {
        self = (CObserverList *)ob_malloc(0x18);
        st.ret(self != 0);
    } else {
        self = (CObserverList *)st.buf(0, 0x30);
        st.fill(self, 0x30);
    }
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    CObserverList *r = st.call<ListDtor_t>(self, flags);
    st.ret(r == self);
}

// --- 0x004deac0 CObserverListIterator_OnNodeUnlink(self, node) RET 4: only when
// node == current: direction != 0 -> vtable slot +0x0c call, direction flips to
// 0? (it becomes 1... see body); direction == 0 -> slot +0x08 call, index--
// unless -1, direction flips (observer.cpp:325-341). All-st.buf fixture, fully
// compared; the mock slots record which fired.
typedef void (__attribute__((thiscall)) *OnUnlink_t)(CObserverListIterator *, CObserverListNode *);
RE_SELFTEST(0x004deac0, "CObserverListIterator_OnNodeUnlink", 200)
{
    ob_wire_steps();
    CObserverListIterator *it = (CObserverListIterator *)st.buf(0, 0x40);
    CObserverListNode *cur = (CObserverListNode *)st.buf(1, 0x0c);
    CObserverListNode *other = (CObserverListNode *)st.buf(2, 0x0c);
    st.fill(it, 0x40); st.fill(cur, 0x0c); st.fill(other, 0x0c);
    it->vtable = ob_iterVt;
    it->current = cur;
    it->direction = (int32_t)st.range(0, 1);
    it->index = (int32_t)st.range(0, 1) ? (int32_t)st.range(0, 4) : -1;
    CObserverListNode *node = (st.range(0, 2) == 0) ? other : cur;  // 1/3 no-match
    st.call<OnUnlink_t>(it, node);
}
