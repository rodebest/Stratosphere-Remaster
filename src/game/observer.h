// Stratosphere rebuild - Milestone I8 (M032 reply, "sky" packet): the method
// layer for the generic observer container whose STRUCTS live in src/game/vfs.h
// (owner M031 - CObserverList / CObserverListNode / CObserverChainNode /
// CObserverListIterator are NOT redefined here), plus the startup splash
// window destroy. Every declaration below is asm-checked 2026-10-28 against
// decomp/strat_all.asm (function notes in src/game/observer.cpp).
//
// Calling conventions verified from the asm RET n and the caller stacks:
// all are __thiscall; the 4-byte stack arg is popped by the callee (RET 4),
// CSplashWindow_Destroy and CObserverListIterator_RemoveCurrent are RET (no
// stack args). The scalar-deleting-dtor pair returns `this` in EAX even when
// it just freed it (MOV EAX,ESI before RET - the original does that).
#pragma once

#include <stdint.h>
#include <stddef.h>
#include "vfs.h"

// CSplashWindow: startup splash window object (0xfa8 bytes). Only the two
// HWND/GDI members are known from rebuilt code: CSplashWindow_Destroy
// (0x004dee20) DeleteObject's +0xfa4 and DestroyWindow's +0xfa0; the first
// 0xfa0 bytes are touched only by the window-creation/procedure functions,
// which are not part of this chunk.
struct CSplashWindow {
    uint8_t blob[0xfa0];
    void *hwnd;    // +0xfa0 (DestroyWindow IAT [0x006006cc])
    void *hbitmap; // +0xfa4 (DeleteObject IAT [0x006004f0])
};
static_assert(offsetof(CSplashWindow, hwnd) == 0xfa0, "CSplashWindow::hwnd");
static_assert(offsetof(CSplashWindow, hbitmap) == 0xfa4, "CSplashWindow::hbitmap");
static_assert(sizeof(CSplashWindow) == 0xfa8, "CSplashWindow size");

// CObserverList / CObserverListIterator method layer.
void CObserverListIterator_RemoveCurrent(CObserverListIterator *self)
    __attribute__((thiscall));                                        // 0x004de8a0, RET
void CObserverList_RemoveNode(CObserverList *self, CObserverListNode *node)
    __attribute__((thiscall));                                        // 0x004de950, RET 4
CObserverListIterator *CObserverListIterator_Construct(CObserverListIterator *self, CObserverList *list)
    __attribute__((thiscall));                                        // 0x004de9f0, RET 4, returns self
CObserverListNode *CObserverListNode_ScalarDeletingDtor(CObserverListNode *self, uint32_t flags)
    __attribute__((thiscall));                                        // 0x004deb10, RET 4
CObserverListIterator *CObserverListIterator_ScalarDeletingDtor(CObserverListIterator *self, uint32_t flags)
    __attribute__((thiscall));                                        // 0x004deb60, RET 4
void CObserverList_UnregisterIterator(CObserverList *self, CObserverListIterator *iter)
    __attribute__((thiscall));                                        // 0x004debe0, RET 4
void CObserverList_NotifyIteratorsOfRemoval(CObserverList *self, CObserverListNode *node)
    __attribute__((thiscall));                                        // 0x004dec30, RET 4
void CSplashWindow_Destroy(CSplashWindow *self)
    __attribute__((thiscall));                                        // 0x004dee20, RET
