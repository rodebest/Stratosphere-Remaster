// Stratosphere rebuild - Milestone I8 (M032 reply, "sky" packet): the
// CObserverList / CObserverListIterator method layer (0x004de8a0..0x004decbf)
// and the splash-window destroy (0x004dee20). Structs come from src/game/vfs.h
// (M031 canonical copy); the vftables referenced here are 0x0053d558 (the
// unregistered stack-iterator table, vfs.h header comment) - the immediate
// stores at 0x004dea16 and 0x004deb66 write exactly that value.
//
// Every body below was checked against decomp/strat_all.asm THIS session
// (2026-10-28). Where the original does redundant re-tests or re-stores
// (e.g. reloading the node pointer after testing it, or storing next->next
// back onto itself), the C keeps the same observable effect, not the noise.
#include "strat.h"
#include "observer.h"
#include "../data/globals.h"

// Indirect vtable calls seen in the asm:
//   CObserverList slot +0x14 ([EAX+0x14], index 5): list "node about to be
//   removed" notification - called at 0x004de8d0 / 0x004de97a / 0x004dec44.
//   CObserverListIterator slot +0x24 ([EDX+0x24], index 9): per-iterator
//   "your node was removed" notification - called at 0x004de8f4 / 0x004de99e.
// Both are thiscall with (obj, node).
typedef void (__attribute__((thiscall)) *ListOnRemoveFn)(CObserverList *, CObserverListNode *);
typedef void (__attribute__((thiscall)) *IterOnRemoveFn)(CObserverListIterator *, CObserverListNode *);

static inline ListOnRemoveFn ListSlot5(void *vtable)
{
    return reinterpret_cast<ListOnRemoveFn>(static_cast<void **>(vtable)[5]);
}
static inline IterOnRemoveFn IterSlot9(void *vtable)
{
    return reinterpret_cast<IterOnRemoveFn>(static_cast<void **>(vtable)[9]);
}

// Shared unlink+free+count-- sequence of RemoveCurrent (0x004de8d7..0x004de912)
// and RemoveNode (0x004de981..0x004de9c6) - the two bodies are identical.
// The original loads next, then next->next, then prev, and also re-stores
// next->next = (the value it just read) and nextNext->prev = next (which is
// already its value); the observable change is only next->prev = prev and
// prev->next = next, reproduced below in the same guards.
static void obs_list_unlink_and_free(CObserverList *list, CObserverListNode *node)
{
    CObserverListNode *next = node->next;
    CObserverListNode *nextNext = (next != NULL) ? next->next : NULL;
    CObserverListNode *prev = node->prev;
    if (next != NULL)
        next->prev = prev;
    if (prev != NULL)
        prev->next = next;
    if (nextNext != NULL)
        nextNext->prev = next;
    Mem_Free(node);          // 0x004de901 / 0x004de9ab (EAX = node, cdecl)
    list->count--;             // 0x004de90c / 0x004de9b8 (DEC [list+8])
}

static void obs_list_notify_all(CObserverList *list, CObserverListNode *node)
{
    ListSlot5(list->vtable)(list, node);                       // CALL [EAX+0x14]
    for (CObserverChainNode *link = list->iteratorsHead; link != NULL; link = link->next)
        IterSlot9(link->iterator->vtable)(link->iterator, node); // CALL [EDX+0x24]
}

// 0x004de8a0, thiscall(self), RET. Gate: self->isRegistered != 0 AND
// self->current != 0 (0x004de8a4/0x004de8ac; the asm re-tests the node at
// 0x004de8b3 - redundant, same effect). Then the notification pair and the
// node unlink/free/count-- (shared with RemoveNode).
void __attribute__((thiscall)) CObserverListIterator_RemoveCurrent(CObserverListIterator *self)
{
    if (self->isRegistered != 0 && self->current != NULL) {
        CObserverListNode *node = self->current;
        if (node != NULL) {
            obs_list_notify_all(self->list, node);
            obs_list_unlink_and_free(self->list, node);
        }
    }
}

// 0x004de950, thiscall(self, node) RET 4. node == NULL -> RET (0x004de958
// TEST ESI,ESI / JZ). Otherwise identical to RemoveCurrent's inner block,
// with self as the list.
void __attribute__((thiscall)) CObserverList_RemoveNode(CObserverList *self, CObserverListNode *node)
{
    if (node != NULL) {
        obs_list_notify_all(self, node);
        obs_list_unlink_and_free(self, node);
    }
}

// 0x004de9f0, thiscall(self, list) RET 4, returns self (MOV EAX,ESI 0x004dea57;
// Ghidra's decompile omits the return). Field init 0x004de9fd..0x004dea13
// (isRegistered 0, list, current 0, index -1, atBol/atEol/direction 0) and
// vtable := 0x0053d558 (immediate MOV at 0x004dea16 - the unregistered stack
// iterator table). isRegistered = (list != 0 && list->unk_04 != 0)
// (0x004dea1c..0x004dea2e). When registered: Mem_Alloc(0xc) at 0x004dea35
// and the new link becomes the head with prev = NULL - the original does NOT
// store through the old head's prev (0x004dea44 writes only the new link's
// three fields), reproduced verbatim.
CObserverListIterator *__attribute__((thiscall)) CObserverListIterator_Construct(CObserverListIterator *self, CObserverList *list)
{
    self->vtable = g_ObserverIterVftable_53d558;
    self->isRegistered = 0;
    self->list = list;
    self->current = NULL;
    self->index = -1;
    self->atBol = 0;
    self->atEol = 0;
    self->direction = 0;
    if (list != NULL && list->unk_04 != 0) {
        self->isRegistered = 1;
        CObserverChainNode *link = (CObserverChainNode *)Mem_Alloc(sizeof(CObserverChainNode));
        if (link != NULL) {
            link->prev = NULL;
            link->iterator = self;
            link->next = list->iteratorsHead;
            list->iteratorsHead = link;
        }
    }
    return self;
}

// 0x004deb10, thiscall(self, flags) RET 4, returns self (free-or-not, the
// original still returns EAX = self - MOV EAX,ESI 0x004deb4c). Unlink self
// from the node chain (same guard shape as RemoveCurrent's unlink, 0x004deb14
// ..0x004deb37), free when flags & 1 (TEST byte [ESP+8],1 at 0x004deb3c -
// the deleting destructor). No list/notify involved: the node dtor does not
// touch CObserverList (no count--).
CObserverListNode *__attribute__((thiscall)) CObserverListNode_ScalarDeletingDtor(CObserverListNode *self, uint32_t flags)
{
    CObserverListNode *next = self->next;
    CObserverListNode *nextNext = (next != NULL) ? next->next : NULL;
    CObserverListNode *prev = self->prev;
    if (next != NULL)
        next->prev = prev;
    if (prev != NULL)
        prev->next = next;
    if (nextNext != NULL)
        nextNext->prev = next;
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;
}

// 0x004deb60, thiscall(self, flags) RET 4, returns self. First stores the
// unregistered iterator vftable again (0x004deb66), then if isRegistered
// (0x004deb6c) walks list->iteratorsHead for the link whose iterator == self
// (first-match loop, head special-cased by CMP at 0x004deb8a), unlinks and
// frees that link (Mem_Free 0x004deba6), and finally sets isRegistered = 0
// (0x004debb8 - also when no link was found). Deleting dtor: free self when
// flags & 1.
CObserverListIterator *__attribute__((thiscall)) CObserverListIterator_ScalarDeletingDtor(CObserverListIterator *self, uint32_t flags)
{
    self->vtable = g_ObserverIterVftable_53d558;
    if (self->isRegistered != 0) {
        CObserverList *list = self->list;
        CObserverChainNode *head = list->iteratorsHead;
        for (CObserverChainNode *curr = head; curr != NULL; curr = curr->next) {
            if (curr->iterator == self) {
                if (curr == head)
                    list->iteratorsHead = head->next;
                if (curr->prev != NULL)
                    curr->prev->next = curr->next;
                if (curr->next != NULL)
                    curr->next->prev = curr->prev;
                Mem_Free(curr);
                break;
            }
        }
        self->isRegistered = 0;
    }
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;
}

// 0x004debe0, thiscall(self, iter) RET 4. Same first-match walk over
// self->iteratorsHead for the link holding `iter`; unlink + Mem_Free
// (0x004dec23) and return - iter->isRegistered is NOT touched (that is the
// difference to the iterator's own dtor above).
void __attribute__((thiscall)) CObserverList_UnregisterIterator(CObserverList *self, CObserverListIterator *iter)
{
    CObserverChainNode *head = self->iteratorsHead;
    for (CObserverChainNode *curr = head; curr != NULL; curr = curr->next) {
        if (curr->iterator == iter) {
            if (curr == head)
                self->iteratorsHead = head->next;
            if (curr->prev != NULL)
                curr->prev->next = curr->next;
            if (curr->next != NULL)
                curr->next->prev = curr->prev;
            Mem_Free(curr);
            return;
        }
    }
}

// 0x004dec30, thiscall(self, node) RET 4. The list slot +0x14 notification is
// called even when node == NULL (the call at 0x004dec44 precedes the node
// tests at 0x004dec49..); the iterator broadcast runs only for node != 0.
void __attribute__((thiscall)) CObserverList_NotifyIteratorsOfRemoval(CObserverList *self, CObserverListNode *node)
{
    ListSlot5(self->vtable)(self, node);
    if (node != NULL) {
        for (CObserverChainNode *link = self->iteratorsHead; link != NULL; link = link->next)
            IterSlot9(link->iterator->vtable)(link->iterator, node);
    }
}

// 0x004de3c0: thiscall(self), RET. Pops/frees list->head with observer notifications.
static void __attribute__((thiscall)) CObserverList_PopFront(CObserverList *self)
{
    CObserverListNode *node = self->head;
    if (node != NULL) {
        obs_list_notify_all(self, node);
        obs_list_unlink_and_free(self, node);
    }
}

// 0x004de4b0: thiscall(self), RET. Pops/frees list->tail with observer notifications.
static void __attribute__((thiscall)) CObserverList_PopBack(CObserverList *self)
{
    CObserverListNode *node = self->tail;
    if (node != NULL) {
        obs_list_notify_all(self, node);
        obs_list_unlink_and_free(self, node);
    }
}

// 0x004de5d0: thiscall(self), RET (CObserverIterReg vtable 0x0053d580 slot +0x08).
static void __attribute__((thiscall)) CObserverListIterator_Next(CObserverListIterator *self)
{
    CObserverListNode *curr = self->current;
    self->direction = 1;
    if (curr == NULL) {
        if (self->list != NULL)
            self->current = self->list->head;
        if (self->current != NULL) {
            self->index = 0;
            self->atEol = 0;
            self->atBol = 0;
        } else {
            self->index = -1;
            self->atEol = 1;
            self->atBol = 1;
        }
    } else {
        if (self->list != NULL)
            self->current = curr->next;
        if (self->current != NULL) {
            self->index++;
            self->atEol = 0;
        } else {
            self->index = -1;
            self->atEol = 1;
        }
    }
}

// 0x004de640: thiscall(self), RET (CObserverIterReg vtable 0x0053d580 slot +0x0c).
static void __attribute__((thiscall)) CObserverListIterator_Prev(CObserverListIterator *self)
{
    CObserverListNode *curr = self->current;
    self->direction = 0;
    if (curr == NULL) {
        CObserverList *list = self->list;
        if (list != NULL)
            self->current = list->tail;
        if (self->current != NULL) {
            self->index = list->count - 1;
            self->atEol = 0;
            self->atBol = 0;
        } else {
            self->index = -1;
            self->atEol = 1;
            self->atBol = 1;
        }
    } else {
        if (self->list != NULL)
            self->current = curr->prev;
        if (self->current != NULL) {
            self->index--;
            self->atBol = 0;
        } else {
            self->index = -1;
            self->atBol = 1;
        }
    }
}

// 0x004de6b0: thiscall(self), RET (CObserverIterReg vtable 0x0053d580 slot +0x10).
static void __attribute__((thiscall)) CObserverListIterator_RewindToTail(CObserverListIterator *self)
{
    CObserverList *list = self->list;
    self->direction = 0;
    if (list != NULL)
        self->current = list->tail;
    if (self->current != NULL) {
        self->index = list->count - 1;
        self->atEol = 0;
        self->atBol = 0;
    } else {
        self->index = -1;
        self->atEol = 1;
        self->atBol = 1;
    }
}

// 0x004de920: thiscall(self, flags), RET 4 (CObserverList vtable 0x0053d540 +0x00).
static CObserverList *__attribute__((thiscall)) CObserverList_ScalarDeletingDtor(CObserverList *self, uint32_t flags)
{
    self->vtable = g_CObserverListVftable_53d540;
    self->unk_04 = 0;
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;
}

// 0x004de9c0: thiscall(self, node), RET 4 (CObserverListSpec vtable 0x0053d4f0 +0x14).
static void __attribute__((thiscall)) CObserverList_OnNodeUnlink(CObserverList *self, CObserverListNode *node)
{
    if (self->head == node)
        self->head = node->next;
    if (self->tail == node)
        self->tail = node->prev;
}

// 0x004deac0: thiscall(self, node), RET 4 (CObserverIterReg vtable 0x0053d580 +0x24).
static void __attribute__((thiscall)) CObserverListIterator_OnNodeUnlink(CObserverListIterator *self, CObserverListNode *node)
{
    if (node == self->current) {
        if (self->direction != 0) {
            typedef void (__attribute__((thiscall)) *IterStepFn)(CObserverListIterator *);
            ((IterStepFn)((void **)self->vtable)[0x0c / 4])(self);
            self->direction = (self->direction == 0) ? 1 : 0;
        } else {
            typedef void (__attribute__((thiscall)) *IterStepFn)(CObserverListIterator *);
            ((IterStepFn)((void **)self->vtable)[0x08 / 4])(self);
            if (self->index != -1)
                self->index--;
            self->direction = (self->direction == 0) ? 1 : 0;
        }
    }
}

// 0x004dbc10: thiscall(self, flags), RET 4 (vtable 0x0053d5a8 +0x00: owned pointer list dtor).
struct CFileObserverList {
    void *vtable;
    CObserverList list;
};

static CFileObserverList *__attribute__((thiscall)) CFileObserverList_ScalarDeletingDtor(
        CFileObserverList *self, uint32_t flags)
{
    typedef void (__attribute__((thiscall)) *IterResetFn)(CObserverListIterator *, int32_t);
    typedef void *(__attribute__((thiscall)) *ItemDeletingDtorFn)(void *, uint32_t);
    self->vtable = g_CFileManagerBaseVftable_53d5a8;
    CObserverListIterator it;
    CObserverListIterator_Construct(&it, &self->list);
    it.vtable = g_ObserverIterRegVftable_53d580;
    RE_FUNC(IterResetFn, 0x004dea60)(&it, 1);
    while (self->list.count > 0) {
        RE_FUNC(IterResetFn, 0x004dea60)(&it, 1);
        CObserverListNode *node = it.current;
        void *item = node->data;
        if (item != NULL)
            ((ItemDeletingDtorFn)(*(void ***)item)[0])(item, 1);
        node = it.current;
        if (it.isRegistered != 0 && node != NULL) {
            CObserverList_NotifyIteratorsOfRemoval(&self->list, node);
            if (node != NULL)
                CObserverListNode_ScalarDeletingDtor(node, 1);
            self->list.count--;
        }
    }
    it.vtable = g_ObserverIterVftable_53d558;
    if (it.isRegistered != 0)
        CObserverList_UnregisterIterator(&self->list, &it);
    self->list.vtable = g_CObserverListVftable_53d540;
    self->list.unk_04 = 0;
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;
}

// The splash destroy calls gdi32 DeleteObject (FF 15 at 0x004dee2d) and user32
// DestroyWindow (FF 15 at 0x004dee3f) - addresses from decomp/strat_all.asm this
// session. M126a: DIRECT calls through this DLL's own imports; the original passed
// the struct fields untyped, so the HWND field needs the handle cast here.
#define g_imp_DeleteObject  DeleteObject
#define g_imp_DestroyWindow DestroyWindow

// 0x004dee20, thiscall(self), RET (no stack args). DeleteObject(self->hbitmap
// [+0xfa4]) first, then DestroyWindow(self->hwnd [+0xfa0]); each guarded by
// its own TEST; neither field is cleared afterwards.
void __attribute__((thiscall)) CSplashWindow_Destroy(CSplashWindow *self)
{
    if (self->hbitmap != NULL)
        g_imp_DeleteObject(self->hbitmap);
    if (self->hwnd != NULL)
        g_imp_DestroyWindow((HWND)self->hwnd);
}

// ---- Hooks. Sigs are the first 5 entry bytes read from decomp/strat_all.asm
// this session (check_hooks.py verifies them against original/strat.exe; a
// duplicate 5-byte prefix between two hooks - the two dtors share "568bf18b46"
// - is fine, the bytes are checked at the given address only). ----
RE_REPLACE_SIG(0x004de8a0, CObserverListIterator_RemoveCurrent,   "observer.cpp", "8b41045385");
RE_REPLACE_SIG(0x004de950, CObserverList_RemoveNode,              "observer.cpp", "53578b7c24");
RE_REPLACE_SIG(0x004de9f0, CObserverListIterator_Construct,       "observer.cpp", "5356578b7c");
RE_REPLACE_SIG(0x004deb10, CObserverListNode_ScalarDeletingDtor,  "observer.cpp", "568bf18b46");
RE_REPLACE_SIG(0x004deb60, CObserverListIterator_ScalarDeletingDtor, "observer.cpp", "568bf18b46");
RE_REPLACE_SIG(0x004debe0, CObserverList_UnregisterIterator,      "observer.cpp", "568b710c8b");
RE_REPLACE_SIG(0x004dec30, CObserverList_NotifyIteratorsOfRemoval, "observer.cpp", "568bf1578b");
RE_REPLACE_SIG(0x004dee20, CSplashWindow_Destroy,                 "observer.cpp", "568bf18b86");
RE_REPLACE_SIG(0x004de3c0, CObserverList_PopFront,                "observer.cpp", "538bd9578b");
RE_REPLACE_SIG(0x004de4b0, CObserverList_PopBack,                 "observer.cpp", "538bd9578b");
RE_REPLACE_SIG(0x004de5d0, CObserverListIterator_Next,            "observer.cpp", "8b410c5633");
RE_REPLACE_SIG(0x004de640, CObserverListIterator_Prev,            "observer.cpp", "8b410c33d2");
RE_REPLACE_SIG(0x004de6b0, CObserverListIterator_RewindToTail,    "observer.cpp", "8b410833d2");
RE_REPLACE_SIG(0x004de920, CObserverList_ScalarDeletingDtor,      "observer.cpp", "8a44240456");
RE_REPLACE_SIG(0x004de9c0, CObserverList_OnNodeUnlink,            "observer.cpp", "8b41108b54");
RE_REPLACE_SIG(0x004deac0, CObserverListIterator_OnNodeUnlink,    "observer.cpp", "8b44240456");
RE_REPLACE_SIG(0x004dbc10, CFileObserverList_ScalarDeletingDtor,  "observer.cpp", "83ec205355");
