// FILE: src/game/menu_widgets.cpp
// Milestone I22 part 1 (M037_reply chunk: 0x4eca30..0x4ef7d0, 12 of 25).
// Popup destructors / render-command executors, the menu.bin loader + page/widget
// script parser, and the CMenuWidget construct/factory/delete-dtor trio.
//
// Status: every statement below was checked against decomp/strat_all.asm THIS session
// (session 59) - fnctx output and the raw asm slices quoted in RE_NOTES.md.
// builds, not run in game. Part 2 (session 60) adds the 12 functions
// 0x4ef810..0x4efbe0, re-checked against the same asm THIS session (raw asm region
// decomp/strat_all.asm lines 310565..311050). Part 3 (session 61) adds 0x4efc90,
// re-read with fnctx THIS session: all 25 M037 functions are now hooked.
//
// Bug-compatible behaviours kept exactly as in the original asm (flagged at the sites):
//  - 0x4eca30 frees items[i]/items2[i] but only NULLS the array pointers, never the
//    arrays themselves (leak), and the popup cmd-list drain leaks/can double-use nodes.
//  - 0x4ef250 has no malloc-NULL check.
//  - 0x4ef300 initialises the "page" pointer to the raw nPages value (page->next = 0 at
//    loop exit faults if the loop never ran) and NULL-derefs on operator-new failure;
//    the factory default case uses the script record pointer AS the object.
#include "menu_widgets.h"
#include "input.h"      // 142l-4 (session 570): CTextInputBuffer layout for 0x004ee210
#include "strat.h"      // Mem_Alloc / Mem_Free
#include "component.h"  // Comp_Ftol (I23: the x87 res-scale math of 0x4f0360)
#include "mission_spawn.h" // MissionSpawnParams (128-fix-13d: CFortress_InitFromSpawn arg of 0x004f1170)
#include <string.h>     // memcpy / strlen / strcpy

// ---------------------------------------------------------------- shared helpers (this TU)
// vtable slot helpers. Slots from the CALL [reg+disp] sites in the asm:
// Release = +0x08 (0x4ecb08), Blt = +0x14 (0x4ed9c3 etc.), VFile Tell = +0x0c,
// Seek = +0x10, Read = +0x20 (0x4ef2a5..0x4ef2d1), widget InitFromScript = +0x04
// (0x4ef706 CALL [ESI+4]).
static inline void **mwVtbl(void *obj) { return *(void ***)obj; }

static inline void mwRelease(void *obj) {
    ((Com_Release_t)mwVtbl(obj)[2])(obj);
}

static void mwSurfBlt(void *dstSurf, RECT *dst, void *srcSurf, RECT *src, DWORD flags, void *fx) {
    ((Surf_Blt_t)mwVtbl(dstSurf)[5])(dstSurf, dst, srcSurf, src, flags, fx);
}

// Unaligned dword read of a script record field (the original MOV reg,[rec+disp]).
static inline int32_t mwReadI32(const uint8_t *p) {
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

// Fire a widget callback: ECX = widget, EDX = event code (sprite.h ABI; CALL EAX sites
// 0x4ef9fb/0x4efa3f/0x4efad2/0x4efb2d/0x4efbf5).
static inline void mwFireCb(MenuWidget *self, int code) {
    ((MenuWidgetCb)self->callback)(self, code);
}

static int mwVFileSeek(void *f, int off, int whence) {
    return ((VFile_Seek_t)mwVtbl(f)[4])(f, off, whence);
}
static int mwVFileTell(void *f) { return ((VFile_Tell_t)mwVtbl(f)[3])(f); }
static int mwVFileRead(void *f, void *buf, int a3, int a4) {
    return ((VFile_Read_t)mwVtbl(f)[8])(f, buf, a3, a4);
}

// Unlink+free one cmd node, exactly as the render loops' tail at 0x4edbc1/0x4ef080:
// head == cmd: head = cmd->next, then free; else scan from head for a node whose ->next
// is cmd and splice. If cmd is not in the list (or the list is empty) the original
// SKIPS the free (0x4edba8 / 0x4ef067 JZ to 0x4edbca / 0x4ef089) - kept.
static void mwPopupRemoveCmd(MenuPopup *self, PopupCmd *cmd) {
    if (self->cmdHead == cmd) {
        self->cmdHead = cmd->next;
    } else {
        PopupCmd *node = self->cmdHead;
        for (;;) {
            if (!node) return;              // not found: node NOT freed (original)
            if (node->next == cmd) { node->next = cmd->next; break; }
            node = node->next;
        }
    }
    Mem_Free(cmd);
}

// The base-destructor command-list drain inlined at 0x4ecac3..0x4ecafc (and in the
// 0x4edbe0 / 0x4ee300 teardowns): advances the head BEFORE deciding whether to free,
// so a normal (non-circular) list leaks every node. Freed node with next==self leaves
// the head dangling (0x4ecacd re-writes it) - infinite as in the original.
static void mwPopupDrainCmdList(MenuPopup *self) {
    while (self->cmdHead) {
        PopupCmd *head = self->cmdHead;
        PopupCmd *next = head->next;
        self->cmdHead = next;                       // 0x4ecac8 advance first
        if (next == head) {                         // 0x4ecac8 JNZ fall-through
            self->cmdHead = head->next;             // 0x4ecad0 re-write (same value)
            Mem_Free(head);                       // 0x4ecaee
        } else if (next) {
            // search the SUCCESSOR chain for a predecessor of head (0x4ecad9)
            for (PopupCmd *p = next; p; p = p->next) {
                if (p->next == head) { p->next = head->next; Mem_Free(head); break; }
            }
            // not found: head not freed (0x4ecaf7)
        }
        // next == NULL: nothing freed, loop reloads head (= NULL) and exits (0x4ecad5)
    }
}

// Inlined MenuPopup-base teardown (0x4ecab6..0x4ecb11, and the same shape inside the
// 0x4edbe0 / 0x4ee300 dtors): own vtbl 0x53d808, buggy drain, surface Release slot 2
// then NULL, NULL the two trailing links.
static void mwPopupBaseDtor(MenuPopup *self) {
    self->vtbl = (void**)VT_MenuPopupBase;
    mwPopupDrainCmdList(self);
    if (self->surface) {
        mwRelease(self->surface);
        self->surface = 0;
    }
    self->unk_30 = 0;
    self->unk_34 = 0;
}

// ================================================================ 0x4eca30
// thiscall, plain RET (0x4ecb17). vtbl 0x53d7c0 (0x4eca3a), count MOVSX +0x46 re-read
// every iteration (0x4eca65).
void __attribute__((thiscall)) CMenuDropdownPopup_Dtor(MenuDropdownPopup *self) {
    self->base.vtbl = (void*)VT_MenuDropdownPopup;
    if (self->items) {
        for (int32_t i = 0; i < (int32_t)self->count; i++) {   // 0x4eca65 re-reads +0x46
            if (self->items[i]) {
                Mem_Free(self->items[i]);
                self->items[i] = 0;
            }
        }
        self->items = 0;              // array itself is never freed (leak, original)
    }
    if (self->items2) {               // 0x4eca71..0x4ecaa0, same shape
        for (int32_t i = 0; i < (int32_t)self->count; i++) {
            if (self->items2[i]) {
                Mem_Free(self->items2[i]);
                self->items2[i] = 0;
            }
        }
        self->items2 = 0;             // leak kept
    }
    if (self->enabled) {              // 0x4ecaa3..0x4ecab3
        Mem_Free(self->enabled);
        self->enabled = 0;
    }
    mwPopupBaseDtor(&self->base);     // 0x4ecab6..0x4ecb11
}

// ================================================================ 0x4ecb20
// thiscall(const uint8_t *flags) RET 4 (0x4ecb20: MOV EAX,ECX; arg at [ESP+8]).
// REP MOVSD n>>2 + REP MOVSB n&3; return value = sign-extended count (EAX saved at
// 0x4ecb2f before the count is shrunk).
int __attribute__((thiscall)) CMenuDropdownPopup_SetItemEnabledFlags(MenuDropdownPopup *self,
                                                                     const uint8_t *flags) {
    int32_t n = (int32_t)self->count;                       // MOVSX +0x46
    memcpy(self->enabled, flags, (size_t)(uint32_t)n);      // huge copy for n<0, as original
    return n;
}

// RE_SELFTEST_SKIP(0x004ed770): (136j s425) every real arm needs live state: opcode >= 0 drives the font manager (0x004edad3 / 0x004edb19 - Q59 fixture), -1/-2 the UiSkin arrow sprites at [0x005bda78]+0x310/+0x34c through CSpriteSurface_BlitTransparentTo 0x00503550, and a node whose TTL word reaches 0 is freed through 0x00523220 (0x004edbc2); the empty-list arm (JZ 0x004edbd6) alone would be WEAK.
// ================================================================ 0x4ed770
// thiscall(void *dstSurf) RET 4. Walks base+0x28 cmd list; EBX = dstSurf ([ESP+0x14]
// after 4 pushes), EDI = cmd, ESI = self. Tail 0x4edbc1..0x4edbca unlinks+ages each cmd.
void __attribute__((thiscall)) CMenuDropdownPopup_ExecuteRenderCommands(MenuDropdownPopup *self,
                                                                        void *dstSurf) {
    for (PopupCmd *cmd = self->base.cmdHead; cmd; ) {
        int i = (int)cmd->index;                            // MOVSX [EDI]
        if (i == -4) {
            // background: plain colour key blit, fx = NULL (asm of the -4 block)
            mwSurfBlt(dstSurf, &self->base.dstRect, self->base.surface,
                      &self->base.srcRect, 0x1008000, 0);
        } else if (i == -1) {                               // up arrow
            if (self->upArrow) {
                UiSkin *skin = g_pMenuEngine_5bda78;
                CSpriteSurface *arrow = ((int16_t)cmd->font == (int16_t)self->fontNormal)
                                        ? &skin->arrowA : &skin->arrowB;
                arrow->rcDest.top   = self->base.dstRect.top + 6;
                arrow->rcDest.left  = (self->base.srcRect.right >> 1)
                                      + self->base.dstRect.left - (arrow->width >> 1);
                arrow->rcDest.right = arrow->rcDest.left + arrow->width;
                arrow->rcDest.bottom= arrow->rcDest.top + arrow->height;
                CSpriteSurface_BlitTransparentTo(arrow, dstSurf);   // 0x4ed83c LEA ECX,+0x310
            }
        } else if (i == -2) {                               // down arrow, 0x4ed8c7..0x4edab2
            if (self->downArrow) {
                UiSkin *skin = g_pMenuEngine_5bda78;
                CSpriteSurface *arrow = ((int16_t)cmd->font == (int16_t)self->fontNormal)
                                        ? &skin->arrowA : &skin->arrowB;
                arrow->rcDest.top   = self->base.dstRect.top + self->base.srcRect.bottom
                                      - arrow->height - 6;            // 0x4ed8e1..0x4ed8f7
                arrow->rcDest.left  = (self->base.srcRect.right >> 1)
                                      + self->base.dstRect.left - (arrow->width >> 1);
                arrow->rcDest.right = arrow->rcDest.left + arrow->width;
                arrow->rcDest.bottom= arrow->rcDest.top + arrow->height;
                skin->bltFxSize = 100;                        // 0x4ed954 / 0x4eda3f
                skin->bltFxDDFX = 4;                          // 0x4ed963 / 0x4eda4f
                if (g_bSoftwareBlit_5b7fe4) {                       // 0x4ed96d / 0x4eda59
                    Surface_SoftwareBlit(arrow->surface, &arrow->rcSrc, dstSurf,
                                        &arrow->rcDest, 5);   // PUSH 5/ECX/EBX at 0x4ed97b..
                } else {
                    mwSurfBlt(dstSurf, &arrow->rcDest, arrow->surface, &arrow->rcSrc,
                              0x1008800, &skin->bltFxSize);   // 0x4ed9a8..0x4ed9c3
                }
            }
        } else {                                            // item line, 0x4edab7..0x4edb85
            char font = self->enabled[i] ? (char)cmd->font : (char)self->fontDisabled;
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, font);  // 0x4edad3
            int y = (i - (int)self->scrollTop) * (int)self->lineHeight
                    + g_pMenuEngine_5bda78->arrowB.height + self->base.dstRect.top + 6;  // 0x4edaf4,+0x374
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->items[i], dstSurf,
                                      self->base.dstRect.left + 12, y, 0, 0);
            if (self->items2) {                               // 0x4edb21 right column
                int w = CFontManager_GetStringWidth(g_pFontManager_5b7e50, self->items2[i]);
                // 16-bit arithmetic: SUB AX,CX; SUB EAX,0xc; WORD store to 0x005bc34c,
                // then MOVSX EAX,AX for the x argument (0x4edb39..0x4edb65)
                int16_t x2 = (int16_t)((uint16_t)self->base.dstRect.right - (uint16_t)w - 0xc);
                g_PopupResult_5bc34c = x2;                             // 0x4edb47
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->items2[i], dstSurf,
                                          (int)x2, y, 0, 0);
            }
        }
        // tail (0x4edb8a): next saved BEFORE the unlink+free (0x4edb92)
        PopupCmd *next = cmd->next;
        if (--cmd->counter == 0) mwPopupRemoveCmd(&self->base, cmd);
        cmd = next;
    }
}

// ================================================================ 0x4edbe0
// thiscall(unsigned flags) RET 4; vtbl 0x53d7d8 first, three owned buffers freed+NULLed,
// then the inlined popup-base teardown; TEST byte [ESP+0xc],1 -> free self.
MenuTextInputPopup *__attribute__((thiscall)) CMenuTextInputPopup_ScalarDeletingDtor(
    MenuTextInputPopup *self, unsigned int flags) {
    self->base.vtbl = (void*)VT_MenuTextInputPopup;
    if (self->unk_38) { Mem_Free(self->unk_38); self->unk_38 = 0; }
    if (self->unk_3c) { Mem_Free(self->unk_3c); self->unk_3c = 0; }
    if (self->unk_40) { Mem_Free(self->unk_40); self->unk_40 = 0; }
    mwPopupBaseDtor(&self->base);
    if (flags & 1) Mem_Free(self);
    return self;
}

// ================================================================ 0x4edca0
// CMenuTextInputPopup_Init — M142l-4 (session 570), gap-LAB, asm read IN FULL
// (asm.py 0x004edca0: 500 B, 0x004edca0..0x004ede91, thiscall(self, char *title)
// RET 0x4 at 0x004ede74/0x004ede91). It is vtable 0x53d7d8 slot +0x04: the slot
// array read from Ghidra read_memory 0x0053d7d8 THIS session =
// {0x004edbe0 dtor, 0x004edca0 here, 0x004edfc0, 0x004ee210, 0x004edde0, 0,
// 0x004ee300} - which also names the other three of this milestone's rows below.
// Flow:
//  0x004edca4-ccf: unk_38 = crt_malloc-style new via 0x005230f0 of strlen+1 and
//     copy of title (SCASB / MOVSD+MOVSB).
//  0x004edce3-edd01: SelectAndLoadFont(fm, byte[+0x44]); width =
//     GetStringWidth(0x00500550, unk_38) (full EAX kept in EBP).
//  0x004edd01-44: SelectAndLoadFont(fm, byte[+0x45]); the font record
//     rec = [[fm]+0x08]; the MOVSX byte rec+0x21d at 0x004edd10 (SI) is DEAD
//     (overwritten at 0x004edd93). 16-bit IMUL: DX = (WORD)rec+0x10 *
//     (WORD)self->lineCount(+0x46) -> EDX = (unk_38 pointer & 0xFFFF0000) | prod16
//     (EDX's upper half is the old [EBX+0x38] load, 0x004edcf2) - stored into the
//     caller's arg1 slot (0x004edd31, not observable after the RET 0x4 pop) and
//     cell = (title+len+1) + EDX (0x004edd40, local E-0x4).
//  0x004edd43-7c: new(lineCount+1) -> +0x40, copy of unk_3c (strlen+1).
//  0x004edd70-9d: sel = (width <=s (int16)EDXprod) ? EDXprod dword : width dword
//     (CMP BP,AX / JLE 0x004edd7c; both halves keep their stale uppers);
//     x = (int16)(sel+0x18); h = (int16)(cell+0x10); [+0x48] titleTextX =
//     (int16)(SAR16(sel+0x18) - SAR16(width)); QuickSurfaceCreate(0x00500bc0
//     fastcall w=ECX=x, h=EDX=h) -> +0x2c surface; srcRect = {0, 0, h, x}
//     (0x004eddb0-9: +0x10 = x sign-extended, +0x14 = h sign-extended).
//  0x004eddd6-02-90: SelectAndLoadFont(fm, byte[+0x45]);
//     lineAdvance(+0x54) = sign-ext((int16)((rec & 0xFFFF0000 | (WORD)+0x14)
//     -(int8)rec+0x21d) - 10) (MOV CX,[+0x14] keeps the rec pointer's upper half
//     in ECX - reproduced), WORD(+0x4c) = low 16 of that;
//     MenuPopupBase_DrawPopupFrameBorders(self) (0x004ec630, menu.cpp:5373).
//  0x004eddf4-e02: cmdHead(+0x28) = 0; tib = g_pMouseState_5b9cd4;
//     CTextInputBuffer_Clear; byte[tib+0x4] = 1 (bActive);
//     CTextInputBuffer_SetMaxLength(tib, (uint16)(lineCount-1)) (0x004ede0b-18:
//     the PUSH EAX carries the [0x5b9cd4] pointer's stale upper bytes, the
//     callee's uint16_t parameter reads only the WORD);
//     CTextInputBuffer_OverwriteStringAt(tib, 0, unk_3c) (PUSH str / PUSH 0);
//     savedCursorPos(+0x58) = WORD tib+0x0a (nCursorPos); CALL vtable slot +0x10
//     (0x004edde0, NOT rebuilt - original code runs / lift block in standalone).
//  0x004ede42-90: cmd = new(12) (0x005230f0); WORD[0] = 0, WORD[2] = 0,
//     WORD[4] = (uint8)g_nDrawPage_5b7bd4 + 1 (SI, alive across the CALL),
//     +0x08 next = 0; append: head==0 -> cmdHead = cmd, else walk +0x08 to tail
//     (0x004ede77-87). RET 0x4 with XOR AL,AL: EAX = (cmd & 0xFFFFFF00) - the
//     caller sees the NODE POINTER's upper bits, so the C returns that value.
#ifndef QuickSurfaceCreate
#define QuickSurfaceCreate \
    RE_FUNC(void *(__attribute__((fastcall)) *)(int w, int h), 0x00500bc0) // font.cpp:1727, ECX=w EDX=h, RET 0
#endif
#ifndef CTextInputBuffer_Clear
#define CTextInputBuffer_Clear \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e3f40) // RET 0 (d3dapp.cpp:11737)
#endif
#ifndef CTextInputBuffer_SetMaxLength
#define CTextInputBuffer_SetMaxLength \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint16_t), 0x004e3f80) // input.cpp:451, RET 4
#endif
#ifndef CTextInputBuffer_OverwriteStringAt
#define CTextInputBuffer_OverwriteStringAt \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint16_t, const char *), 0x004e42a0) // input.cpp:622, RET 8
#endif
#ifndef MenuPopupBase_DrawPopupFrameBorders
#define MenuPopupBase_DrawPopupFrameBorders \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004ec630) // menu.cpp:5373, RET 0
#endif
int32_t __attribute__((thiscall)) CMenuTextInputPopup_Init(MenuTextInputPopup *self, char *title) {
    size_t n = strlen(title) + 1;                               // 0x004edcad-4b4 SCASB/NOT
    self->unk_38 = crt_malloc(n);                               // 0x004edcb6-bc (0x005230f0)
    memcpy(self->unk_38, title, n);                             // 0x004edccb-d7c (MOVSD/MOVSB)
    void *fm = g_pFontManager_5b7e50;
    CFontManager_SelectAndLoadFont(fm, (char)self->fontA);      // 0x004edce3-edce7
    int32_t width = CFontManager_GetStringWidth(fm, (char *)self->unk_38); // 0x004edcf2-edcfc
    CFontManager_SelectAndLoadFont(fm, (char)self->fontB);      // 0x004edd01-dd18
    const uint8_t *rec = *(const uint8_t **)((const uint8_t *)fm + 0x08); // [fm+0x08] (0x004edd0d)
    // 0x004edd1d-dd31: prod16 = (WORD)rec+0x10 * (WORD)lineCount; EDX upper = unk_38 ptr.
    uint32_t prod = (uint32_t)(uintptr_t)self->unk_38 & 0xFFFF0000u
                  | (uint32_t)(uint16_t)((uint16_t)*(const uint16_t *)(rec + 0x10)
                                         * (uint16_t)self->lineCount);
    uint32_t cell = (uint32_t)(uintptr_t)(title + n) + prod;    // 0x004edd40 (ESI = title end+1)
    self->unk_40 = crt_malloc((size_t)self->lineCount + 1);     // 0x004edd43-dd4d (count+1)
    size_t n2 = strlen((const char *)self->unk_3c) + 1;         // 0x004edd4d-dd5f
    memcpy(self->unk_40, self->unk_3c, n2);                     // 0x004edd61-dd7a
    // 0x004edd77-dd7e: (int16)width <=s (int16)prod ? prod-dword : width-dword
    uint32_t sel = ((int16_t)width <= (int16_t)(uint16_t)prod) ? prod : (uint32_t)width;
    int32_t x = (int32_t)(int16_t)(uint16_t)(sel + 0x18);       // 0x004edd84/edd96 MOVSX AX
    int32_t h = (int32_t)(int16_t)(uint16_t)(cell + 0x10);      // 0x004edd87/edd93 MOVSX CX
    // 0x004edd8a-dd9d: SAR BP,1 (width, 16-bit) / SAR DX,1 (sel+0x18, 16-bit) / SUB EDX,EBP
    // (dword subtract, but the store is WORD -> only low 16 observable).
    self->titleTextX = (int16_t)(((int16_t)(uint16_t)(sel + 0x18) >> 1)
                                 - ((int16_t)width >> 1));
    self->base.surface = QuickSurfaceCreate((int)x, (int)h);    // 0x004edda3-dda8 (ECX=x, EDX=h)
    self->base.srcRect.left = 0;                                // 0x004eddb6 [+0x08]
    self->base.srcRect.top = 0;                                 // 0x004eddb3 [+0x0c]
    self->base.srcRect.right = x;                               // 0x004eddb0 [+0x10] = EDI
    self->base.srcRect.bottom = h;                              // 0x004eddb9 [+0x14] = ESI
    CFontManager_SelectAndLoadFont(fm, (char)self->fontB);      // 0x004eddab-ddc3 (AL = byte[+0x45])
    // 0x004eddd1-ddec: MOV CX,[+0x14] (ECX keeps the rec pointer's upper half) / SUB CX,
    // MOVSX(byte rec+0x21d) / LEA EAX,[ECX-0xa] / WORD[+0x4c] = AX, dword[+0x54] = MOVSX EAX,AX.
    // Both stores use <=16-bit results: the pointer upper never shows up.
    int16_t adv = (int16_t)((uint16_t)h - (uint16_t)(int8_t)rec[0x21d] - 10);
    *(int16_t *)((uint8_t *)self + 0x4c) = adv;                 // 0x004edde8 MOV word [+0x4c],AX
    self->lineAdvance = (int32_t)adv;                           // 0x004eddec (MOVSX-ed AX)
    MenuPopupBase_DrawPopupFrameBorders(self);                  // 0x004edde3-ddef (ECX=self)
    self->base.cmdHead = NULL;                                  // 0x004eddf4 [+0x28] = EBP(0)
    CTextInputBuffer *tib = (CTextInputBuffer *)g_pMouseState_5b9cd4; // 0x004eddf7
    CTextInputBuffer_Clear(tib);                                // 0x004eddfd (0x004e3f40)
    tib->bActive = 1;                                           // 0x004ede07 byte [tib+4] = 1
    CTextInputBuffer_SetMaxLength(tib, (uint16_t)(self->lineCount - 1)); // 0x004ede0b-18 (stale
                                                                        // EAX upper unread)
    CTextInputBuffer_OverwriteStringAt(tib, 0, (const char *)self->unk_3c); // 0x004ede1d-28
    self->savedCursorPos = (int16_t)tib->nCursorPos;            // 0x004ede35-3b WORD ->[+0x58]
    // 0x004ede3f: CALL [vtbl+0x10] = 0x004edde0 (not rebuilt; runs as original/lift):
    ((void (__attribute__((thiscall)) *)(void *))((void **)self->base.vtbl)[4])(self);
    // 0x004ede42-63: node {index 0, font 0, counter (uint8)g_nDrawPage_5b7bd4 + 1, next 0}
    PopupCmd *cmd = (PopupCmd *)crt_malloc(12);                 // PUSH 0xc; CALL 0x005230f0
    cmd->index = 0;                                             // 0x004ede52 MOV word [EAX],BP
    cmd->font = 0;                                              // 0x004ede55 [+2],BP
    cmd->counter = (int16_t)((uint8_t)g_nDrawPage_5b7bd4 + 1);  // 0x004ede4c INC ESI / ede59
    cmd->next = NULL;                                           // 0x004ede5d [+8] = EBP
    if (self->base.cmdHead == NULL) {                           // 0x004ede66-6a
        self->base.cmdHead = cmd;
    } else {                                                    // 0x004ede77-87 tail walk
        PopupCmd *node = self->base.cmdHead;
        while (node->next != NULL) node = node->next;
        node->next = cmd;
    }
    return (int32_t)((uintptr_t)cmd & 0xFFFFFF00u);             // 0x004ede6d XOR AL,AL + RET
}
RE_REPLACE_SIG(0x004edca0, CMenuTextInputPopup_Init, "menu", "515355568b");

// ================================================================ 0x4ecb50
// CMenuDropdownPopup_Init — M142l-4 (session 570), gap-LAB, asm read IN FULL
// (asm.py 0x004ecb50: 561 B at strat_all.asm 306647; thiscall(self, const char *items),
// RET 0x4 at 0x004ecd7e; vtable 0x53d7c0 slot +4 per Q0037 slot dump
// 0x0053d7c4->0x004ecb50). Builds the dropdown surface from the NUL-separated item
// block at arg1 and the optional right column at items2 (+0x3c).
//  0x004ecb5f-7d: SelectAndLoadFont(fontNormal +0x40); lineHeight(+0x4c) =
//     (int16)sign(fontRec[0x21d]) (rec = [fm+0x08]).
//  0x004ecb81-93: arrowAccum = (WORD)UiSkin arrowB.height (+0x34c+0x28 = 0x374)
//     loaded as WORD; count(+0x46) = 0.
//  0x004ecb97-bc: DI = ((arrowH WORD + 6) & 0xffff) << 1; totalH = (int16)
//     (WORD boundsY2(+0x94) - WORD boundsY1(+0x8c)) kept in E-0x4 with the pointer
//     upper from MOV DX (reads are MOVSX word only); maxW E-0xc = 0; visible +0x48
//     = 0; *items == 0 skips the whole line loop (JZ 0x004ecc66).
//  Line loop 0x004ecbca-c62 (per line): items2 walk in E-0x10 — GetStringWidth is
//     thiscall RET 4 (menu_widgets.h:528) so the PUSHed arg IS the slot the original
//     bumps at 0x004ecc18: walk advances by 4 every line with items2 != NULL.
//     wsum = (w2 == 0 ? 0 : w2 + 6*sign(fontRec[0x21c]) ) + GetStringWidth(line);
//     maxW updated only on (int16)wsum > (int16)maxW (full ESI stored, reads mask low
//     16 - the pointer-upper pollution in the LEA pair is unobservable).
//     Height gate 0x004ecc3e-55: if (int32)(MOVSX DI + (int16)lineHeight) < totalH:
//     DI += (WORD)(int16)lineHeight (upper of DI unobservable - all later DI reads
//     are MOVSX) and INC word visible.
//  0x004ecc62-8b: w = MOVSX(WORD)(maxW + 0x18), h = MOVSX DI;
//     surface(+0x2c) = QuickSurfaceCreate(w, h); srcRect = {0,0,w,h};
//     MenuPopupBase_DrawPopupFrameBorders(self) (0x004ec630).
//  0x004ecc90-0b: items(+0x38) = crt_malloc(count<<2); per line: len16 =
//     (int16)(strlen+1), block = crt_malloc((uint32)len16) (negative len16 -> huge
//     malloc, original quirk), items[strIdx] = block, copy len16 bytes (MOVSD/
//     MOVSB). strIdx counts in the DEAD CALLER ARG SLOT [E+0x4] (the original zeroes
//     it at 0x004ecc98 then uses it as scratch; popped by RET 4 -> C uses a local).
//  0x004ecd0b-49: cmdHead(+0x28) = 0 (ALWAYS, 0x004ecd13-1b); if (int16)visible <
//     (int16)count: scrollTop(+0x4e) = (int16)(selected(+0x4a) - (visible >>s 1));
//     negative -> 0; else if scrollTop+visible > count: scrollTop = (int16)
//     (count - EAX), EAX being the last line's (int32)len16, or - if the copy loop
//     never ran - the items block pointer with AL zeroed (0x004eccaa MOV AL,[EBX]
//     with [EBX]=0 then jump): mirrored with a tracked `eaxLast`.
//     140z-2: the `JGE` at 0x004ecd1b (visible >= count) ALSO lands on the store at
//     0x004ecd49, so scrollTop is zeroed when every item fits; the old body skipped
//     that case and left +0x4e as raw heap bytes (see the store below).
//  0x004ecd4d-75: enabled(+0x50) = crt_operator_new((int32)count); fill enabled[0..
//     count-1] = 1 when count > 0. RET 4 with XOR AL,AL -> returns (block & ~0xff).
int32_t __attribute__((thiscall)) CMenuDropdownPopup_Init(MenuDropdownPopup *self,
                                                          const char *items)
{
    void *fm = g_pFontManager_5b7e50;                            // 0x004ecb58
    CFontManager_SelectAndLoadFont(fm, (char)self->fontNormal);  // 0x004ecb5f-63 [+0x40]
    const uint8_t *rec = *(const uint8_t **)((const uint8_t *)fm + 0x08); // 0x004ecb72
    self->lineHeight = (int16_t)(int8_t)rec[0x21d];              // 0x004ecb75-7d WORD -> +0x4c
    UiSkin *skin = g_pMenuEngine_5bda78;
    uint16_t arrowH16 = *(const uint16_t *)((const uint8_t *)skin + 0x374); // 0x004ecb8a MOV DI,word
    const char **col2 = (const char **)self->items2;             // 0x004ecb87 walk slot E-0x10
    self->count = 0;                                             // 0x004ecb91-93 INC-site init
    uint32_t arrowAcc = (uint32_t)(uint16_t)(arrowH16 + 6) << 1; // 0x004ecba0 ADD DI,6 / 0x004ecbbc SHL EDI,1
    int32_t totalH = (int32_t)(int16_t)(uint16_t)(                           // slot E-0x4 (upper is
        (uint16_t)*(const uint16_t *)((const uint8_t *)skin + 0x94)          // the items2 ptr; reads
        - (uint16_t)*(const uint16_t *)((const uint8_t *)skin + 0x8c));      // MOVSX word only
    int32_t maxW = 0;                                            // slot E-0xc
    self->visible = 0;                                           // 0x004ecbb6 [+0x48] = CX(0)
    if (*items != 0) {                                           // 0x004ecbba-c4 JZ 0x004ecc66
        const char *line = items;                                // EBX walk
        for (;;) {
            size_t sl = strlen(line);                            // 0x004ecbd4-1da inline strlen
            int32_t wsum = 0;                                    // ESI = 0 on the items2==NULL path
            if (col2 != NULL) {                                  // 0x004ecbe4-e6 TEST EAX,[EBP+0x3c]
                int32_t w2 = CFontManager_GetStringWidth(fm, *col2);   // 0x004ecbec-bf5
                col2 = (const char **)((const char *)col2 + 4);        // 0x004ecc18 ADD [E-0x10],4
                wsum = w2;                                       // MOV ESI,EAX
                if ((int16_t)wsum != 0) {                        // 0x004ecbff TEST SI
                    int32_t cw3 = (int32_t)(int8_t)rec[0x21c];   // 0x004ecc0a (LEA ECX,[EAX+EAX*2]
                    wsum = (int32_t)((uint32_t)wsum + (uint32_t)(cw3 * 3) * 2u); // upper residue unobservable)
                }                                                // JZ 0x004ecc18 keeps wsum = w2
            } else {
                ;                                                // 0x004ecc1f XOR ESI,ESI, then falls
            }                                                    // through to 0x004ecc21
            wsum += CFontManager_GetStringWidth(fm, line);       // 0x004ecc21-31 BOTH paths converge
            if ((int16_t)wsum > (int16_t)maxW) maxW = wsum;      // 0x004ecc33-3a CMP SI / JLE
            // 0x004ecc3e-55: MOVSX DI + (int16)lineHeight vs totalH, signed 32-bit
            if ((int32_t)(int16_t)(uint16_t)arrowAcc + (int32_t)self->lineHeight < totalH) {
                arrowAcc = (uint16_t)(arrowAcc + (uint16_t)self->lineHeight); // ADD EDI,EAX (AX path)
                self->visible = (int16_t)(uint16_t)(uint16_t)(self->visible + 1); // 0x004ecc55
            }
            line = line + sl + 1;                                // 0x004ecbdf INC EBX past NUL
            self->count = (int16_t)(uint16_t)((uint16_t)self->count + 1); // 0x004ecbe0 INC word
            if (*line == 0) break;                               // 0x004ecc59-5c JNZ back
        }
    }
    int32_t w = (int32_t)(int16_t)(uint16_t)(maxW + 0x18);       // 0x004ecc62-6b ADD, MOVSX CX
    int32_t h = (int32_t)(int16_t)(uint16_t)arrowAcc;            // 0x004ecc69 MOVSX ESI,DI
    self->base.surface = QuickSurfaceCreate(w, h);               // 0x004ecc73 (fastcall ECX=w, EDX=h)
    self->base.srcRect.left = 0;                                 // 0x004ecc82 [+0x08]
    self->base.srcRect.top = 0;                                  // 0x004ecc7f [+0x0c]
    self->base.srcRect.right = w;                                // 0x004ecc85 [+0x10] = EBX
    self->base.srcRect.bottom = h;                               // 0x004ecc88 [+0x14] = ESI
    MenuPopupBase_DrawPopupFrameBorders(self);                   // 0x004ecc8b (0x004ec630, ECX=self)
    int32_t cnt = (int32_t)self->count;                          // 0x004ecc90 MOVSX
    self->items = (char **)crt_malloc((size_t)(uint32_t)(cnt << 2)); // 0x004ecc9c-ac (SHL 2, 0x005230f0)
    int32_t eaxLast = (int32_t)((uintptr_t)self->items & 0xFFFFFF00u); // 0x004ecca8 MOV AL,[EBX]=0 residue
    int32_t strIdx = 0;                                          // dead caller slot E+0x4 (zeroed at
    const char *line = items;                                    // 0x004ecc98, popped by RET 4) as idx
    if (*line != 0) {                                            // 0x004eccaa-af
        for (;;) {
            size_t sl = strlen(line);                            // 0x004eccb1-cc4 strlen loop
            int16_t len16 = (int16_t)(sl + 1);                   // 0x004eccc6-0cd INC EBX/INC EAX/MOVSX
            char *blk = (char *)crt_malloc((size_t)(uint32_t)len16); // 0x004eccd0-d4 (negative -> huge)
            self->items[strIdx] = blk;                           // 0x004eccdf [EDI+ECX] (EDI = idx<<2)
            memcpy(blk, line, (size_t)(uint32_t)len16);          // 0x004eccee-0fa MOVSD/MOVSB
            eaxLast = (int32_t)len16;                            // 0x004eccf0 MOV EAX,ECX
            strIdx += 1;                                         // 0x004ecd02-05 INC [E+0x4]
            line = line + sl + 1;                                // EBX past NUL (0x004eccc6/0x004eccf5 walk)
            if (*line == 0) break;                               // 0x004ecd03-09 TEST AL / JNZ
        }
    }
    self->base.cmdHead = NULL;                                   // 0x004ecd13-1b [+0x28] = ESI(0)
    int16_t vis = self->visible, cntw = self->count;             // 0x004ecd0b-0f
    if (vis < cntw) {                                            // 0x004ecd15-1b CMP AX,CX / JGE
        int16_t st = (int16_t)((uint16_t)self->selected
                               - (uint16_t)(vis >> 1));          // 0x004ecd1d-27 SAR DI,1 / SUB DX,DI
        self->scrollTop = st;                                    // 0x004ecd2a WORD store
        if (st >= 0) {                                           // 0x004ecd2e JS -> store 0 path
            if ((int32_t)st + (int32_t)vis > (int32_t)cntw)      // 0x004ecd30-3d
                self->scrollTop = (int16_t)((uint16_t)((uint32_t)cntw - (uint32_t)eaxLast)); // 0x004ecd3f-43
        } else {
            self->scrollTop = 0;                                 // 0x004ecd2e JS -> 0x004ecd49, SI = 0
        }
    } else {
        // M140z-2 (2026-12-06): the shared tail store. 004ecd13 XOR ESI,ESI and
        // 004ecd1b JGE 0x004ecd49 (strat_all.asm 306802-306826, read this session), and
        // 004ecd49 is MOV word ptr [EBP + 0x4e],SI - so the original ALSO zeroes scrollTop
        // when every item fits (visible >= count). The body above used to fall through with
        // no store, leaving +0x4e as whatever the allocator handed out. CMenuDropdownPopup_
        // Render 0x004ecd90 reads it at 004ece37 (CMP word ptr [ESI+0x4e],0x0) and starts its
        // line loop at i = (int32)scrollTop, indexing items[i]/enabled[i] (0x004ecfd9,
        // 0x004ecff4): with STRAT_RE_HEAP_FILL=CD/A5 that index is -12851/-23131 and the
        // popup reads far off the end of those arrays - the 3 page-5 dropdown rows
        // (p05_w04/w08/w16, the only type-5 widgets in build/menu_explore/manifest.tsv) of
        // the 140z heap-poison sweep. Storing 0 is the 1998 value (the block comes from a
        // fresh SmartHeap page), so this is a fidelity fix, not a behaviour change.
        self->scrollTop = 0;                                     // 0x004ecd1b JGE -> 0x004ecd49
    }
    self->enabled = (uint8_t *)crt_operator_new((size_t)(uint32_t)cnt); // 0x004ecd4d-56 (0x00523420)
    if (cnt > 0) {                                               // 0x004ecd5e-62 guard
        for (int32_t i = 0; i < cnt; i++) self->enabled[i] = 1;  // 0x004ecd64-73 byte stores
    }
    return (int32_t)((uintptr_t)self->enabled & 0xFFFFFF00u);    // 0x004ecd78 XOR AL,AL + RET 4
}
RE_REPLACE_SIG(0x004ecb50, CMenuDropdownPopup_Init, "menu", "83ec105355");

// Needed before CMenuDropdownPopup_ProcessInput below; the identical definition further
// down this file (with CMenuTextInputPopup_Draw) then becomes a harmless redefinition.
#ifndef CursorGallery_SetCursorStyle
#define CursorGallery_SetCursorStyle RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x004e7030)
#endif

// 0x005220f0 thiscall(g_SoundMgr_5b78c8, cue), RET 4 - canonical name SoundPlayChannel
// (dialogs.cpp:117, camera.cpp:1458). menu_widgets.cpp had no such macro yet.
#ifndef SoundPlayChannel
#define SoundPlayChannel \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0)
#endif

// One node of the queue built by CMenuDropdownPopup_ProcessInput below. The asm writes the
// same {index, font, (uint8)g_nDrawPage_5b7bd4 + 1, next 0} block a dozen times
// (0x004ed104-0x004ed148, 0x004ed14b-0x004ed19c, 0x004ed1d1-0x004ed210, 0x004ed213-0x004ed26a,
// 0x004ed285-0x004ed2c9, 0x004ed2cc-0x004ed319, 0x004ed34e-0x004ed38d, 0x004ed390-0x004ed3e0,
// 0x004ed448-0x004ed494, 0x004ed4a3-0x004ed4ea, 0x004ed652-0x004ed691, 0x004ed6ab-0x004ed6f9,
// 0x004ed708-0x004ed756); only index and font differ. +0x06 stays malloc residue, as in the
// nodes of CMenuTextInputPopup_Init (line 355) and of CMenuConfirmPopup_ProcessInput.
static void mwDropdownPushCmd(MenuDropdownPopup *self, int16_t index, int16_t font)
{
    PopupCmd *cmd = (PopupCmd *)crt_malloc(12);                 // 0x004ed114 = 0x005230f0
    cmd->index = index;                                         // 0x004ed11f MOV word [EAX],BP
    cmd->font = font;                                           // 0x004ed119 MOV [EAX+2],BX
    cmd->counter = (int16_t)((uint8_t)g_nDrawPage_5b7bd4 + 1);  // 0x004ed104 MOVZX / 0x004ed113
    cmd->next = NULL;                                           // 0x004ed126 MOV [EAX+8],EBX
    if (self->base.cmdHead == NULL) {                           // 0x004ed12f-0x004ed133
        self->base.cmdHead = cmd;
    } else {                                                    // 0x004ed138-0x004ed148 walk
        PopupCmd *node = self->base.cmdHead;
        while (node->next != NULL) node = node->next;
        node->next = cmd;
    }
}

// ================================================================ 0x4ed080
// CMenuDropdownPopup_ProcessInput — M142l-4 (session 571), the last of this batch's 17
// lifted menu/UI routines (1765 B: decomp/strat_all.asm LAB_004ed080 at line 307080, the
// block runs to the RET at 0x004ed764, i.e. right up to FUN_004ed770
// CMenuDropdownPopup_ExecuteRenderCommands; the size matches src/standalone/lifted.tsv).
// It is vtable slot +0x08 of 0x0053d7c0, the dropdown popup's own table (the same slot
// index is 0x004edfc0 for the text-input popup and 0x004eeae0 for the confirm popup - see
// the read_memory(0x0053d7c0,112) dump recorded on the 0x004eeae0 body).
// Frame: SUB ESP,8 + PUSH EBX/EBP/ESI/EDI, exits POP EDI/ESI/EBP/EBX + ADD ESP,8 + RET 0:
// the 8 bytes are the function's OWN two locals (E-8, E-4), not caller args - thiscall(self)
// with no stack arguments (caller 0x004ebc32 pushes nothing).
// EBX is loaded with the cursor y at 0x004ed0d8 and zeroed by XOR EBX,EBX only on some paths
// (0x004ed11d, 0x004ed1a7, 0x004ed29e, 0x004ed324, 0x004ed436, 0x004ed5a1). That is not
// cosmetic: the key gate at 0x004ed5a9 compares the three Enter/Esc flag bytes against BL,
// and the font field of the -4 node at 0x004ed667 takes BX, so on the path that reaches the
// gate through the item area with selected == hovered index, BL is the low byte of the
// cursor y. ebxVal below mirrors that exactly.
// The frame slot E-8 (0x004ed0de) is the hovered row index (init MOVSX scrollTop) and the
// slot E-4 (0x004ed458) only carries a WORD across a crt_malloc: plain C locals below.
// Flow:
//  * cursor outside dstRect (+0x18..+0x24, strict) -> SetCursorStyle(g_pCursorGallery_
//    5b78dc, 0) (0x004ed59b-0x004ed5a4) and EBX = 0, then the key gate.
//  * inside: SetCursorStyle(..., 1) (0x004ed0b9-0x004ed0c1). arrowH = UiSkin
//    g_pMenuEngine_5bda78 +0x338 (arrowA.height, 0x004ed0c6-0x004ed0d2); the up-arrow band
//    ends at dstRect.top + arrowH + 6 (0x004ed0e2) and the down-arrow band starts at
//    dstRect.bottom - arrowH - 6 (0x004ed0e6-0x004ed0eb).
//  * Up band (cy <= that limit, 0x004ed0f0 JG leaves otherwise): if selected != -1 queue
//    {selected, fontNormal} (0x004ed0f6-0x004ed148), then selected = -1 (0x004ed150) and
//    queue {-1, fontHighlight} (0x004ed14b-0x004ed19c; index -1 = the up arrow, see the
//    PopupCmd comment in menu_widgets.h) and go to the gate. If selected WAS -1
//    (0x004ed1a4): upArrow [+0x43] must be set, FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc,
//    0,0,0) must report a press; then DEC scrollTop (0x004ed1c8), CALL [vtbl+0x10] =
//    CMenuDropdownPopup_Render 0x004ecd90 (0x004ed1ce), queue {-4, EBX(0)} (0x004ed1d1-
//    0x004ed210, index -4 = the background) and {selected, fontHighlight} (0x004ed213-
//    0x004ed241), then the click sound of 0x004ed3e3 and the gate.
//  * Down band: the mirror image (0x004ed26f-0x004ed3e0) with -2 (the down arrow), [+0x44],
//    and INC scrollTop (0x004ed345).
//  * Item band (0x004ed412): EDX = lineHeight [+0x4c]; starting from rowY =
//    (top + arrowH + 6) + lineHeight and idx = scrollTop, advance while cy >= rowY and
//    rowY < (bottom - arrowH - 6) (0x004ed416-0x004ed425). If the old selected differs from
//    that idx (0x004ed433-0x004ed43a): EBX = 0, queue {old selected, fontNormal} when
//    enabled[old selected] != 0 (0x004ed440-0x004ed494, no NULL check on [+0x50]) and
//    {idx, fontHighlight} when enabled[idx] != 0 (0x004ed497-0x004ed4ea), then
//    selected = idx (0x004ed4ed-0x004ed4f2).
//  * Then a press (0x004ed4f6-0x004ed505) commits: enabled[selected] == 0 plays cue 1
//    (game-mode byte [0x005ba2dc] == 5) else 0x9d (0x004ed51a-0x004ed541) and goes to the
//    gate; otherwise cue 0 / 0x9c (0x004ed543-0x004ed555) and the selection is pushed to the
//    owner widget: WORD [self+0x30]+0x08 = selected and strcpy of items[selected] into
//    [[self+0x30]+0x0c] (0x004ed55a-0x004ed591), return 0.
//  * Gate (0x004ed5a9-0x004ed5ca), the dialogs Enter shape but against BL: (!5ee5db ||
//    5ee4d3) && 5ee1bb -> return 0 (0x004ed5ce-0x004ed5d8). Then the same shape on the Esc
//    triple 5ee5cd/5ee4c5/5ee1ad (0x004ed5d9-0x004ed5fa): Esc armed = commit the current
//    selection the same way and return 0 (0x004ed5fe-0x004ed63e); not armed -> if
//    g_bSoftwareBlit_5b7fe4 == 0 return -1 at once (0x004ed63f-0x004ed645), else CALL the
//    Render slot, queue {-4, EBX}, and queue {selected, fontHighlight} when
//    enabled[selected] != 0 (0x004ed694-0x004ed6f9) or {selected, fontDisabled} (0x004ed708)
//    - every one of those exits returns 0xffff (OR AX,0xffff at 0x004ed6dd/0x004ed6fc/
//    0x004ed73a/0x004ed75c).
int32_t __attribute__((thiscall)) CMenuDropdownPopup_ProcessInput(MenuDropdownPopup *self)
{
    // 140l-2 (session 2026-12-05): NO stack args. ADD ESP,8 at 0x004ed597 undoes the
    // function's own SUB ESP,8 (0x004ed080, slots E-8/E-4), and the exit is a plain RET
    // (0x004ed59a); the only caller MenuEngine_ProcessInputAndActivePopups does
    // `CALL [EAX+0x8]` at 0x004ebc32 with nothing pushed. The old body declared two dummy
    // stack args, so GCC emitted RET 8 and the 1998 caller's ESP came back 8 too high: its
    // POP EDI/ESI/EBP/EBX/ECX + RET then took a wrong return address (0xC0000005 at
    // 0x01000000).
    int32_t ebxVal = g_CursorY_5b7878;             // 0x004ed0d8 MOV EBX,[0x005b7878]
    int32_t idx = (int32_t)self->scrollTop;        // slot E-8: 0x004ed0ce MOVSX [+0x4e]
    const int32_t cx = g_CursorX_5b7874;           // 0x004ed083
    const int32_t cy = g_CursorY_5b7878;           // 0x004ed0a0
    if (!(cx > self->base.dstRect.left && cx < self->base.dstRect.right       // 0x004ed08e-9a
          && cy > self->base.dstRect.top && cy < self->base.dstRect.bottom)) { // 0x004ed0a0-b3
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);             // 0x004ed59b-0x-
                                                                              //   004ed5a4
        ebxVal = 0;                                                           // 0x004ed5a1
        goto keygate;
    }
    {   // the band block: its three locals are read exactly where the asm loads them
    CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);                 // 0x004ed0b9-0x-
                                                                              //   004ed0c1
    const int32_t arrowH = g_pMenuEngine_5bda78->arrowA.height;               // 0x004ed0c6-0x-
                                                                              //   004ed0d2
    const int32_t upLimit = self->base.dstRect.top + arrowH + 6;       // 0x004ed0e2 LEA
    const int32_t downStart = self->base.dstRect.bottom - arrowH - 6;  // 0x004ed0e6-eb
    if (cy <= upLimit) {                                   // 0x004ed0ee-0x004ed0f0 (JG leaves)
        if (self->selected != -1) {                        // 0x004ed0f6-0x004ed0fe (JZ -> click)
            ebxVal = (int8_t)self->fontNormal;             // 0x004ed10c MOVSX BX,byte [+0x40]
            mwDropdownPushCmd(self, self->selected, (int16_t)ebxVal);
            ebxVal = 0;                                    // 0x004ed11d XOR EBX,EBX
            self->selected = -1;                           // 0x004ed150 MOV word [+0x4a],0xffff
            mwDropdownPushCmd(self, -1, (int8_t)self->fontHighlight);  // 0x004ed14b/0x004ed166
            goto keygate;                                  // 0x004ed183 / 0x004ed19f
        }
        ebxVal = 0;                                        // 0x004ed1a7 XOR EBX,EBX
        if (self->upArrow != 0 &&                          // 0x004ed1a4-0x004ed1ab
            FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // 0x004ed1b1-0x004ed1c0
            self->scrollTop = (int16_t)((uint16_t)self->scrollTop - 1u); // 0x004ed1c8 DEC word
            ((void (__attribute__((thiscall)) *)(void *))                 // 0x004ed1ce CALL
              ((void **)self->base.vtbl)[4])(self);          //   [vtbl+0x10] = 0x004ecd90 Render
            mwDropdownPushCmd(self, -4, 0);                  // 0x004ed1d1-0x004ed1ee (BX = 0)
            mwDropdownPushCmd(self, self->selected,          // 0x004ed213-0x004ed241: index is
                               (int8_t)self->fontHighlight); //   read back from [+0x4a] = -1
            SoundPlayChannel(g_SoundMgr_5b78c8,             // 0x004ed3e3-0x004ed40d
                             RE_GLOBAL(uint8_t, 0x005ba2dc) == 5 ? 0 : 0x9c);
        }
        goto keygate;                                      // 0x004ed1ab / 0x004ed1c0 / 0x004ed3f8
    }
    if (cy >= downStart) {                                 // 0x004ed26f-0x004ed271 (JL -> items)
        if (self->selected != -2) {                        // 0x004ed277-0x004ed27f
            ebxVal = (int8_t)self->fontNormal;             // 0x004ed28c
            mwDropdownPushCmd(self, self->selected, (int16_t)ebxVal);
            ebxVal = 0;                                    // 0x004ed29e
            self->selected = -2;                           // 0x004ed2d1 MOV [+0x4a],0xfffe
            mwDropdownPushCmd(self, -2, (int8_t)self->fontHighlight);  // 0x004ed2cc/0x004ed2e7
            goto keygate;                                  // 0x004ed304 / 0x004ed31c
        }
        ebxVal = 0;                                        // 0x004ed324
        if (self->downArrow != 0 &&                        // 0x004ed321-0x004ed328
            FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // 0x004ed32e-0x004ed33d
            self->scrollTop = (int16_t)((uint16_t)self->scrollTop + 1u); // 0x004ed345 INC word
            ((void (__attribute__((thiscall)) *)(void *))                 // 0x004ed34b
              ((void **)self->base.vtbl)[4])(self);
            mwDropdownPushCmd(self, -4, 0);                  // 0x004ed34e-0x004ed36b
            mwDropdownPushCmd(self, self->selected,          // 0x004ed390-0x004ed3be
                               (int8_t)self->fontHighlight);
            SoundPlayChannel(g_SoundMgr_5b78c8,             // 0x004ed3e3 (fall-through 0x004ed3e0)
                             RE_GLOBAL(uint8_t, 0x005ba2dc) == 5 ? 0 : 0x9c);
        }
        goto keygate;                                      // 0x004ed328 / 0x004ed33d / 0x004ed40d
    }
    // ---- item band, 0x004ed412-0x004ed591 ----
    {
        const int32_t lh = self->lineHeight;               // 0x004ed412 MOVSX [+0x4c]
        int32_t rowY = upLimit + lh;                       // 0x004ed416 ADD EAX,EDX
        if (rowY < downStart) {                            // 0x004ed418 JGE skips the scan
            for (;;) {
                if (cy < rowY) break;                      // 0x004ed41c JL -> store
                rowY += lh;                                // 0x004ed420
                idx += 1;                                  // 0x004ed422 INC EDI
                if (rowY >= downStart) break;              // 0x004ed423-0x004ed425
            }
        }                                                  // 0x004ed427 MOV [E-8],EDI
        // 140l-2 fix: 0x004ed436 XOR EBX,EBX runs BEFORE the 0x004ed438 JZ - the item
        // band zeroes EBX on EVERY path (hover-equal included), so BL is 0 at the key
        // gate. The old body zeroed only in the != branch and reached the gate with
        // BL = cursorY&0xff.
        ebxVal = 0;                                        // 0x004ed436 XOR EBX,EBX
        const int16_t selOld = self->selected;             // 0x004ed42b MOV BP,[+0x4a]
        if ((int32_t)selOld != idx) {                      // 0x004ed433/0x004ed43a JZ -> press
            if (self->enabled[(uint32_t)(int32_t)selOld] != 0)     // 0x004ed440-0x004ed446
                mwDropdownPushCmd(self, selOld, (int8_t)self->fontNormal); // 0x004ed448-0x004ed494
            if (self->enabled[(uint32_t)idx] != 0)         // 0x004ed497-0x004ed4a1
                mwDropdownPushCmd(self, (int16_t)idx,
                                  (int8_t)self->fontHighlight);      // 0x004ed4a3-0x004ed4ea
            self->selected = (int16_t)idx;                 // 0x004ed4ed-0x004ed4f2
        }
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) == 0)  // 0x004ed4f6-0x004ed505
            goto keygate;
        if (self->enabled[(uint32_t)(int32_t)self->selected] == 0) { // 0x004ed50b-0x004ed51a
            SoundPlayChannel(g_SoundMgr_5b78c8,                      // 0x004ed51e-0x004ed541
                             RE_GLOBAL(uint8_t, 0x005ba2dc) == 5 ? 1 : 0x9d);
            goto keygate;
        }
        SoundPlayChannel(g_SoundMgr_5b78c8,                         // 0x004ed543-0x004ed555
                         RE_GLOBAL(uint8_t, 0x005ba2dc) == 5 ? 0 : 0x9c);
        // 0x004ed55a-0x004ed591: commit into the owner widget: WORD [+0x30]+0x08 = selected and
        // strcpy(items[selected]) into the buffer at [[+0x30]+0x0c].
        // 140l-2 fix: the destination is the POINTER stored at owner+0x0c (0x004ed581
        // MOV EDI,[EBX+0xc] - CMenuWidget::text, char* at +0x0c, sprite.h:182), not
        // (owner+0x0c) itself; writing inline smashed the text pointer, +0x10 and the
        // +0x11 enabled byte with the item's ASCII bytes.
        void *owner = self->base.unk_30;
        const int32_t sel = (int32_t)self->selected;
        *(int16_t *)((uint8_t *)owner + 0x08) = self->selected;
        const char *text = self->items[(uint32_t)sel];
        char *dst = *(char **)((uint8_t *)owner + 0x0c);   // 0x004ed581 MOV EDI,[EBX+0xc]
        uint32_t n = 0;
        while (text[n] != 0) n++;
        n++;
        for (uint32_t i = 0; i < n; i++) dst[i] = text[i];
        return 0;                                          // 0x004ed58e XOR AX,AX
    }
    }   // end of the "cursor is over the popup" band block
keygate:
    {
        // 0x004ed5a9-0x004ed5ca: the Enter gate, the same shape st_dialogs.cpp:104 names
        // "(!b5ee5db || b5ee4d3) && b5ee1bb" - except that every compare here is against BL
        // (0x004ed5a9/0x004ed5b1/0x004ed5b9 CMP byte [flag],BL) and the final test is
        // CMP AL,BL, so the whole function returns 0 unless BL is 0 or 1. BL is 0 on every
        // path except the item band with selected == hovered index (see ebxVal).
        const int bl = (int)(uint8_t)ebxVal;
        const int enterVal =
            ((g_KeyFlag_5ee5db == (uint8_t)bl || g_KeyFlag_5ee4d3 != (uint8_t)bl) &&
             g_KeyFlag_5ee1bb != (uint8_t)bl) ? 1 : 0;
        if (enterVal != bl) {
            return 0;                                    // 0x004ed5ce XOR AX,AX / 0x004ed5d5-8
        }
        // 0x004ed5d9-0x004ed5fa: the Esc gate, the same shape on 5ee5cd/5ee4c5/5ee1ad.
        const int escVal =
            ((g_byte_5ee5cd == (uint8_t)bl || g_byte_5ee4c5 != (uint8_t)bl) &&
             g_byte_5ee1ad != (uint8_t)bl) ? 1 : 0;
        if (escVal != bl) {
            // 0x004ed5fe-0x004ed63e: Esc commits the current selection (no sound, no node).
            void *owner = self->base.unk_30;
            *(int16_t *)((uint8_t *)owner + 0x08) = self->selected;   // 0x004ed5fe-0x004ed605
            const char *text = self->items[(uint32_t)(int32_t)self->selected]; // 0x004ed609-0x-
                                                                              //   004ed613
            // 140l-2 fix: one deref (0x004ed625 MOV EDI,[EDX+0xc] loads the buffer ptr).
            char *dst = *(char **)((uint8_t *)owner + 0x0c); // 0x004ed625 MOV EDI,[EDX+0xc]
            uint32_t n = 0;
            while (text[n] != 0) n++;                     // 0x004ed61b REPNE SCASB
            n++;
            for (uint32_t i = 0; i < n; i++) dst[i] = text[i];   // 0x004ed62b-0x004ed635
            return 0;                                     // 0x004ed632 XOR AX,AX
        }
        // 0x004ed63f-0x004ed764: no key. Software blit mode returns at once; otherwise the
        // popup redraws (Render slot +0x10) and queues the background node plus one font
        // node for the hovered row - the pair that 0x004eef20-style render commands consume
        // with the highlight or the disabled font (0x004ed6a6 CMP [+0x50][selected]).
        if ((uint8_t)g_bSoftwareBlit_5b7fe4 == (uint8_t)ebxVal) { // 0x004ed63f CMP byte
                                                                   //   [0x005b7fe4],BL / JZ
            return (int16_t)0xffff;                       // 0x004ed759 OR AX,0xffff
        }
        ((void (__attribute__((thiscall)) *)(void *))                 // 0x004ed64b-0x004ed64f
          ((void **)self->base.vtbl)[4])(self);
        mwDropdownPushCmd(self, -4, (int16_t)ebxVal);     // 0x004ed652-0x004ed667: font = BX,
                                                          //   which is NOT always 0 here
        if (self->enabled[(uint32_t)(int32_t)self->selected] != 0)    // 0x004ed694-0x004ed6a9
            mwDropdownPushCmd(self, self->selected,
                              (int8_t)self->fontHighlight);           // 0x004ed6ab-0x004ed6f9
        else
            mwDropdownPushCmd(self, self->selected,
                              (int8_t)self->fontDisabled);            // 0x004ed708-0x004ed756
        return (int16_t)0xffff;                            // 0x004ed6dd/0x004ed6fc/0x004ed73a/
                                                           //   0x004ed75c OR AX,0xffff
    }
}
RE_REPLACE_SIG(0x004ed080, CMenuDropdownPopup_ProcessInput, "menu", "83ec08a174");
// 0x004ed080 has an RE_SELFTEST since 140l-2 (st_menu_widgets.cpp: outside / up / down /
// item-band-no-press paths, Enter/Esc gate and Esc-commit; the ESP check catches the old
// RET 8). The press/sound/heap-node paths and the soft-blit Render tail stay untested.

#ifndef SoftwareFillSurfaceRect
#define SoftwareFillSurfaceRect \
    RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, RECT *, uint32_t, int32_t), 0x00502580) // sprite.cpp:106, RET 8
#endif

// ================================================================ 0x4ecd90
// CMenuDropdownPopup_Render — M142l-4 (session 570), gap-LAB, asm read IN FULL
// (asm.py 0x004ecd90: 750 B at strat_all.asm 306851; thiscall(self), NO stack args,
// plain RET at 0x004ed07d; vtable 0x53d7c0 slot +0x10 per Q0037 0x0053d7d0->0x004ecd90).
// Re-renders the whole item list onto the popup's OWN surface (+0x2c) — the
// counterpart of CMenuDropdownPopup_ExecuteRenderCommands, which blits that surface
// to the screen. Q0037 AI name: popup_list_render.
//  0x004ecd90-1c: RECT local = base.srcRect grown by the UiSkin inset pair
//     (+0x2bc x, +0x2fc y; left/top +=, right/bottom -=); a 100-byte DDBLTFX local
//     at E-0x64: dwSize = 100 (0x004ecdd6/0x004ecf3c) and for the fill the dword
//     +0x50 = zero-extended WORD fillPaletteIdx (+0x0e, 0x004ecde5-ee). The other
//     DDBLTFX dwords are never written by the 1998 code -> memset 0 with this note
//     (project rule, same as the DDBLTFX local of 0x004edea0).
//     software: SoftwareFillSurfaceRect(surface, &rect, colour, 0) (0x00502580);
//     else mwSurfBlt(surface, &rect, NULL, NULL, 0x1000400, &fx) (0x004ece07-20: SIX
//     stack PUSHes surface, &rc, 0, 0, flags, &fx - the two 6a00 at 0x004ece16/0x004ece1c;
//     the 140l-2 session found the old body passed the surface again as 3rd arg).
//  0x004ece23-33: yacc BX = (WORD)UiSkin arrowB.height (+0x374) + 6 (WORD ops; the
//     upper of EBX polluted by ADD EBX,ECX at 0x004ed065 is never read - every use
//     is MOVSX BX).
//  0x004ece37-eb8: upArrow(+0x43) = scrollTop(+0x4e) != 0; when set: arrowA
//     rcDest.top(+0x318) = 6, left = (srcRect.right>>1) - (arrowA.width(+0x334)>>1)
//     (SAR'd, signed), right = width + left, bottom = height(+0x338) + top;
//     CSpriteSurface_BlitTransparentTo(&arrowA, surface) (0x00503550).
//  0x004eceb8-1c-cf9c: downArrow(+0x44) = (MOVSX scrollTop) + (MOVSX visible) <
//     (MOVSX count); when set: arrowA rcDest.top = srcRect.bottom - arrowA.height
//     - 6 and left/right/bottom recomputed as above, fx+0x04 (dwDDFX) = 4
//     (0x004ecf40), then software: Surface_SoftwareBlit(arrowA.surface, &rcSrc,
//     surface, &rcDest, 5) (0x00502220) / hw: mwSurfBlt(surface, &rcDest,
//     arrowA.surface, &rcSrc, 0x1008800, &fx) (0x004ecf6f-97).
//  Line loop 0x004ecfa0-d070: i from (int16)scrollTop (+0x7c slot), `lines` from
//     (int16)visible (>0 else skip all); font = fontHighlight(+0x41) when
//     (low 16 of i) == selected(+0x4a) else fontNormal(+0x40), re-selected to
//     fontDisabled(+0x42) when enabled(+0x50)[i] == 0; DrawTextLine(fm, items[i],
//     surface, 12, (int16)yacc, 0, 0) (PUSH 0xc = x); right column when items2 !=
//     0: x2 = (int16)(srcRect.right - GetStringWidth(items2[i]) - 0xc) (0x004ed02f-3f
//     SUB AX / SUB EAX,0xc / MOVSX - pointer-upper residue unobservable).
//     Tail: i++, yacc += lineHeight, lines--, loop while lines != 0.
void __attribute__((thiscall)) CMenuDropdownPopup_Render(MenuDropdownPopup *self)
{
    UiSkin *skin = g_pMenuEngine_5bda78;                        // 0x004ecd93
    void *fm = g_pFontManager_5b7e50;                           // 0x004ecd98 region
    RECT rc;
    rc.top    = self->base.srcRect.top    + skin->bltInsetY;    // 0x004ecda4-ac slot E-0x70
    rc.left   = self->base.srcRect.left   + skin->bltInsetX;    // 0x004ecda7-db9 slot E-0x74
    rc.right  = self->base.srcRect.right  - skin->bltInsetX;    // 0x004ecdb6-dca slot E-0x6c
    rc.bottom = self->base.srcRect.bottom - skin->bltInsetY;    // 0x004ecdc7-ddd slot E-0x68
    uint8_t fx[100];
    memset(fx, 0, sizeof fx);                                   // rest is an uninitialized frame read
    *(uint32_t *)(fx + 0x00) = 100;                             // 0x004ecdd6-dde1 dwSize [E-0x64]
    *(uint32_t *)(fx + 0x50) = (uint32_t)skin->fillPaletteIdx;  // 0x004ecde5-ee [E-0x14] = E-0x64+0x50
    if (g_bSoftwareBlit_5b7fe4) {                               // 0x004ecde9-f4
        SoftwareFillSurfaceRect(self->base.surface, &rc, (uint32_t)skin->fillPaletteIdx, 0); // 0x004ecdf6-00
    } else {
        mwSurfBlt(self->base.surface, &rc, NULL, NULL, 0x1000400, fx); // 0x004ece07-20 (src pair 0,0)
    }
    int16_t yacc = (int16_t)((uint16_t)*(const uint16_t *)((const uint8_t *)skin + 0x374) + 6); // 0x004ece28-33
    if (self->scrollTop != 0) {                                 // 0x004ece37-3c
        self->upArrow = 1;                                      // 0x004ece3e byte +0x43
        skin->arrowA.rcDest.top = 6;                            // 0x004ece48 skin+0x318
        skin->arrowA.rcDest.left = (self->base.srcRect.right >> 1) - (skin->arrowA.width >> 1); // 0x004ece52-66
        skin->arrowA.rcDest.right = skin->arrowA.width + skin->arrowA.rcDest.left;             // 0x004ece6c-7f
        skin->arrowA.rcDest.bottom = skin->arrowA.height + skin->arrowA.rcDest.top;            // 0x004ece85-98
        CSpriteSurface_BlitTransparentTo(&skin->arrowA, self->base.surface); // 0x004ece9e-b2
    } else {
        self->upArrow = 0;                                      // 0x004eceb4
    }
    if ((int32_t)self->scrollTop + (int32_t)self->visible < (int32_t)self->count) { // 0x004eceb8-c8 JGE
        self->downArrow = 1;                                    // 0x004eced1 byte +0x44
        skin->arrowA.rcDest.top = self->base.srcRect.bottom - skin->arrowA.height - 6; // 0x004eced5-89
        skin->arrowA.rcDest.left = (self->base.srcRect.right >> 1) - (skin->arrowA.width >> 1); // 0x004eceee-f9
        skin->arrowA.rcDest.right = skin->arrowA.width + skin->arrowA.rcDest.left;             // 0x004ecf03-16
        skin->arrowA.rcDest.bottom = skin->arrowA.height + skin->arrowA.rcDest.top;            // 0x004ecf1c-2f
        *(uint32_t *)(fx + 0x04) = 4;                           // 0x004ecf40 dwDDFX [E-0x60]
        if (g_bSoftwareBlit_5b7fe4) {                           // 0x004ecf35-48
            Surface_SoftwareBlit(skin->arrowA.surface, &skin->arrowA.rcSrc,
                                 self->base.surface, &skin->arrowA.rcDest, 5); // 0x004ecf4a-68
        } else {
            mwSurfBlt(self->base.surface, &skin->arrowA.rcDest, skin->arrowA.surface,
                      &skin->arrowA.rcSrc, 0x1008800, fx);      // 0x004ecf6f-97
        }
    } else {
        self->downArrow = 0;                                    // 0x004ecf9c
    }
    int32_t i = (int32_t)self->scrollTop;                       // slot E-0x7c (MOVSX reads only)
    if ((int32_t)self->visible > 0) {                           // 0x004ecfa4-076 TEST BP / JLE
        int32_t lines = (int32_t)self->visible;                 // slot E-0x78
        for (;;) {
            if ((uint16_t)i == (uint16_t)self->selected)        // 0x004ecfbe-c2 CMP DI,word
                CFontManager_SelectAndLoadFont(fm, (char)self->fontHighlight); // 0x004ecfc4-c8 +0x41
            else
                CFontManager_SelectAndLoadFont(fm, (char)self->fontNormal);    // 0x004ecfca-cd +0x40
            if (self->enabled[i] == 0)                          // 0x004ecfd9-e3 (no NULL check)
                CFontManager_SelectAndLoadFont(fm, (char)self->fontDisabled);  // 0x004ecfe5-fef +0x42
            CFontManager_DrawTextLine(fm, self->items[i], self->base.surface,
                                      12, (int32_t)yacc, 0, 0); // 0x004ecff4-012 (PUSH 0xc = x)
            if (self->items2 != NULL) {                         // 0x004ed017-1c
                int32_t w2 = CFontManager_GetStringWidth(fm, self->items2[i]); // 0x004ed01e-28
                int16_t x2 = (int16_t)((uint16_t)self->base.srcRect.right
                                       - (uint16_t)w2 - 0xc);   // 0x004ed02f-3f (SUB AX / 0xc / MOVSX)
                CFontManager_DrawTextLine(fm, self->items2[i], self->base.surface,
                                          (int32_t)x2, (int32_t)yacc, 0, 0); // 0x004ed042-53
            }
            i += 1;                                             // 0x004ed064 INC EDI
            yacc = (int16_t)((uint16_t)yacc + (uint16_t)self->lineHeight); // 0x004ed065 ADD EBX,ECX
            lines -= 1;                                         // 0x004ed067 DEC EAX
            if (lines == 0) break;                              // 0x004ed070 JNZ back
        }
    }
}
RE_REPLACE_SIG(0x004ecd90, CMenuDropdownPopup_Render, "menu", "83ec7ca178");

// ================================================================ 0x4edea0
// CMenuTextInputPopup_Draw — M142l-4 (session 570), gap-LAB, asm read IN FULL
// (asm.py 0x004edea0: 287 B; thiscall(self), NO stack args, RET at 0x004edfbe
// after POP ESI / ADD ESP,0x74). Three parts:
//  1) 0x004edea3-ef: an EXPANDED copy of base.srcRect using the UiSkin inset
//     pair (+0x2bc x / +0x2fc y): left/top += inset, right/bottom -= inset
//     (ADD at 004edeb4/de c3, SUB at 004eded2/dee1); a 0x64-byte DDBLTFX local
//     at E-0x64 with dwSize = 100 (004edf... MOV [E-0x64],0x64) and the dword
//     at +0x50 = zero-extended WORD UiSkin+0x0e fillPaletteIdx (XOR ECX,ECX
//     0x004edee3, MOV CX,[EAX+0xe] 0x004edef5, dword store 0x004edefc). The
//     other DDBLTFX dwords are NEVER written by the 1998 code (uninitialized
//     frame reads); per the project rule the C zeroes them and says so - with
//     dwDDFX(+0x44)=0 the Blt flags 0x1000400 (DDBLT_WAIT|DDBLT_DDFX, 0x004edf1b)
//     degenerate to a plain waited blit; any other 1998 behaviour there would
//     have depended on frame residue.
//  2) paint that rect onto base.surface (+0x2c): g_bSoftwareBlit_5b7fe4 != 0 ->
//     SoftwareFillSurfaceRect(surface, &rc, fillPaletteIdx, 0) (0x004edf02-0c,
//     CALL 0x00502580, callee pops 8); else mwSurfBlt vtable slot +0x14 with
//     (this=surface, dst=&rc, srcSurf=NULL, srcRect=NULL, flags 0x1000400,
//     fx=&ddbltFx) (0x004edf13-2c).
//  3) 0x004edf2f-fb title line: SelectAndLoadFont(fm, byte self+0x44 fontA),
//     DrawTextLine(fm, str self+0x38, surface, (int16)self+0x48 titleTextX,
//     y = 6 (PUSH 0x6 0x004edf4c), 0, 0); then fontB: SelectAndLoadFont(fm,
//     byte self+0x45), GetStringWidth(0x00500550 RET 4, arg = tib->pBuffer)
//     with the low WORD to g_PopupResult_5bc34c (MOV [0x5bc34c],AX 0x004edf86),
//     textOffsetX[+0x4a] = (int16)((srcRect.right >> 1) - ((int16)width >> 1))
//     (SAR AX,1 0x004edf8d / SAR ECX,1 0x004edf90 / SUB 0x004edf92 / MOV word
//     0x004edf98 - GetStringWidth's stale EAX upper half never reaches the WORD
//     result: borrow propagates only upward), DrawTextLine(fm, tib->pBuffer,
//     surface, (int16)off (MOVSX 004edf9c), (int16)self+0x4c editTextY, 0, 0).
// tib = the CTextInputBuffer at g_pMouseState_5b9cd4; the 1998 code has no NULL
// guard (natural AV on a dead buffer, mirrored).
#ifndef SoftwareFillSurfaceRect
#define SoftwareFillSurfaceRect \
    RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, RECT *, uint32_t, int32_t), 0x00502580) // sprite.cpp:106, RET 8
#endif
void __attribute__((thiscall)) CMenuTextInputPopup_Draw(MenuTextInputPopup *self) {
    UiSkin *skin = g_pMenuEngine_5bda78;                    // 0x004edea3 ([0x5bda78])
    RECT rc;                                                // locals E-0x74..E-0x68
    uint32_t ddbltFx[0x64 / 4];                             // E-0x64..E-0x01
    memset(ddbltFx, 0, sizeof(ddbltFx));                    // original: never written (rule: fixed 0)
    rc.left   = self->base.srcRect.left   + skin->bltInsetX; // 0x004edebd-ec8
    rc.top    = self->base.srcRect.top    + skin->bltInsetY; // 0x004edeb1-ebb
    rc.right  = self->base.srcRect.right  - skin->bltInsetX; // 0x004edec5-d7 (SUB at 004eded2)
    rc.bottom = self->base.srcRect.bottom - skin->bltInsetY; // 0x004eded4-ee5 (SUB at 004edee1)
    uint32_t fill = (uint32_t)(uint16_t)skin->fillPaletteIdx;// 0x004edef5-ef9 (CX after XOR)
    ddbltFx[0]      = 0x64;                                 // 0x004edef1
    ddbltFx[0x50 / 4] = fill;                               // 0x004edefc (E-0x14 = +0x50)
    if (g_bSoftwareBlit_5b7fe4 != 0) {                      // 0x004edefa-00 TEST AL / JZ
        SoftwareFillSurfaceRect(self->base.surface, &rc, fill, 0); // 0x004edf02-0c
    } else {
        mwSurfBlt(self->base.surface, &rc, 0, 0, 0x1000400, ddbltFx); // 0x004edf13-2c (NULL src pair)
    }
    void *fm = g_pFontManager_5b7e50;
    CTextInputBuffer *tib = (CTextInputBuffer *)g_pMouseState_5b9cd4; // 0x004edf6b ([0x5b9cd4])
    CFontManager_SelectAndLoadFont(fm, (char)self->fontA);  // 0x004edf2f-39 ([ESI+0x44])
    CFontManager_DrawTextLine(fm, (char *)self->unk_38, self->base.surface,
                              (int)self->titleTextX, 6, 0, 0);    // 0x004edf3e-57 (y = PUSH 0x6)
    CFontManager_SelectAndLoadFont(fm, (char)self->fontB);  // 0x004edf5c-66 ([ESI+0x45])
    int32_t w = CFontManager_GetStringWidth(fm, tib->pBuffer);    // 0x004edf6b-80 ([+0x18])
    g_PopupResult_5bc34c = (uint16_t)w;                     // 0x004edf86 MOV [0x5bc34c],AX
    int16_t off = (int16_t)((self->base.srcRect.right >> 1) - ((int16_t)w >> 1)); // 0x004edf86-92
    self->textOffsetX = off;                                // 0x004edf98 MOV word [ESI+0x4a],CX
    CFontManager_DrawTextLine(fm, tib->pBuffer, self->base.surface,
                              (int)off, (int)self->editTextY, 0, 0); // 0x004edf9c-b5
}
RE_REPLACE_SIG(0x004edea0, CMenuTextInputPopup_Draw, "menu", "83ec74a178");

// 0x004e7030 (REBUILT menu.cpp:1591): thiscall(gallery, style), RET 4.
#define CursorGallery_SetCursorStyle RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x004e7030)
// 0x004f3cf0 (REBUILT menu.cpp:6269): fastcall(ECX = widget whose text is +0xc,
// EDX = page whose widget list is +0x20), no stack args, RET.
#define MenuWidget_SelectMatchingItemInFileListBox \
        RE_FUNC(void (__attribute__((fastcall)) *)(CMenuWidget *, void *), 0x004f3cf0)

// Shared tail of 0x004edfc0 (0x004ee029-66, and the IDENTICAL second site
// 0x004ee086-0c3): append a 12-byte node {index 0, font 0, counter
// (uint16)((uint8)g_nDrawPage_5b7bd4 + 1), next 0} to base.cmdHead (+0x28).
// +0x06 is NEVER written by the original (malloc residue, same as the node the
// Init body appends at 0x004ede42). Head-empty / tail-walk exactly as asm.
static void mwPopupAppendDrawPageNode(MenuPopup *self)
{
    PopupCmd *cmd = (PopupCmd *)crt_malloc(12);                 // PUSH 0xc; CALL 0x005230f0
    cmd->index   = 0;                                           // 0x004ee039 MOV word [EAX],BX
    cmd->font    = 0;                                           // 0x004ee03c
    cmd->counter = (int16_t)((uint16_t)(uint8_t)g_nDrawPage_5b7bd4 + 1); // 004ee029 MOVZX SI / 004ee033 INC SI
    cmd->next    = NULL;                                        // 0x004ee044 MOV [EAX+8],EBX
    if (self->cmdHead == NULL) {                                // 0x004ee04d-51
        self->cmdHead = cmd;
    } else {                                                    // 0x004ee056-66 tail walk
        PopupCmd *node = self->cmdHead;
        while (node->next != NULL) node = node->next;
        node->next = cmd;
    }
}

// ================================================================ 0x4edfc0
// CMenuTextInputPopup_ProcessInput — M142l-4 (session 570), gap-LAB, asm read IN FULL
// (asm.py 0x004edfc0: 586 B at strat_all.asm 308409; thiscall(self), NO stack args,
// plain RET at 0x004ee18e / 0x004ee200 / 0x004ee209; vtable 0x53d7d8 slot +8, slots
// read from Ghidra read_memory this session). The per-frame "commit edit + mouse
// hover/click" handler of the text-input popup. Q0037 AI name: popup_input_update.
//  1) 0x004edfd5-ff9: inline strcmp of tib->pBuffer ([0x5b9cd4]+0x18) with
//     self->unk_3c; on difference (+/-1 from SBB/SBB): strcpy(unk_3c, pBuffer)
//     (0x004ee004-01f SCASB+MOVSD/MOVSB), CALL [vtbl+0x10] (0x004edde0, not a row,
//     runs as original/lift) and append a draw-page node (first site).
//  2) 0x004ee069-86: MOVSX savedCursorPos(+0x58) vs ZERO-extended tib->nCursorPos
//     (the MOV AX + AND EDX,0xffff idiom); on difference store and append a node.
//  3) 0x004ee0c6-11f: if g_CursorX_5b7874/Y_5b7878 strictly INSIDE base.dstRect
//     (JLE/JGE gates): SetCursorStyle(g_pCursorGallery_5b78dc, 1) then
//     FM_GetLeftPress(this = &g_pMouseHookMgr_5b9cdc, 3 NULL outs). Press ->
//     jump straight to the owner-text block (0x004ee1bd) with EDI = tib->pBuffer;
//     no press -> go to the key gates WITHOUT the SetCursorStyle(0) call.
//     Not inside -> SetCursorStyle(..., 0) (0x004ee113-1a) and fall to the gates.
//  4) Gate A 0x004ee11f-42: (g_KeyFlag_5ee5db==0 || g_KeyFlag_5ee4d3!=0) &&
//     g_KeyFlag_5ee1bb!=0. Set: strcpy(unk_3c, unk_40) (0x004ee144-63) and
//     strcpy(owner(+0x30)->+0xc, unk_40) (0x004ee165-88), RET with
//     EAX = (strlen(unk_40)+1) & 0xFFFF0000 (XOR AX,AX at 004ee185 — 0 for any
//     real string; mirrored).
//  5) Gate B 0x004ee18f-1b2: (g_byte_5ee5cd==0 || g_byte_5ee4c5!=0) &&
//     g_byte_5ee1ad!=0. NOT set: RET EAX = 0x0000FFFF (EAX was 0 whenever AL==0).
//     Set: owner block below.
//  Owner block 0x004ee1bd-200: src = tib->pBuffer, and if that is NULL
//     (0x004ee1c0-1c4) self->unk_40; strcpy(((CMenuWidget *)owner)->text(+0xc), src);
//     MenuWidget_SelectMatchingItemInFileListBox(owner, UiSkin+0x10c); RET with
//     EAX = high half of whatever 0x004f3cf0 leaves (XOR AX,AX at 004ee1f9) —
//     indeterminate; C returns a fixed 0 with this comment (project rule).
int32_t __attribute__((thiscall)) CMenuTextInputPopup_ProcessInput(MenuTextInputPopup *self)
{
    CTextInputBuffer *tib = (CTextInputBuffer *)g_pMouseState_5b9cd4;   // 0x004edfc0
    if (strcmp((char *)tib->pBuffer, (char *)self->unk_3c) != 0) {      // 0x004edfd5-ff9
        strcpy((char *)self->unk_3c, (char *)tib->pBuffer);             // 0x004ee004-01f
        ((void (__attribute__((thiscall)) *)(void *))((void **)self->base.vtbl)[4])(self); // 0x004ee021-26 [EDX+0x10]
        mwPopupAppendDrawPageNode(&self->base);                         // first site
    }
    if ((int32_t)self->savedCursorPos != (int32_t)(uint16_t)tib->nCursorPos) { // 0x004ee06e-80
        self->savedCursorPos = (int16_t)tib->nCursorPos;                // 0x004ee082 WORD store
        mwPopupAppendDrawPageNode(&self->base);                         // 0x004ee086 second site
    }
    char *clickSrc = NULL;      // set only on the click path; NULL = fall to the gates
    if (g_CursorX_5b7874 > self->base.dstRect.left  &&                   // 0x004ee0ce JLE
        g_CursorX_5b7874 < self->base.dstRect.right &&                   // 0x004ee0d5 JGE
        g_CursorY_5b7878 > self->base.dstRect.top   &&                   // 0x004ee0e1 JLE
        g_CursorY_5b7878 < self->base.dstRect.bottom) {                  // 0x004ee0e6 JGE
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);        // 0x004ee0e8-f0
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {    // 0x004ee0f5-104
            clickSrc = (char *)tib->pBuffer;                             // 0x004ee106-0b
            goto owner_block;                                            // 0x004ee10e
        }
        // press == 0: 0x004ee104 JZ goes to 0x004ee11f DIRECTLY (no SetCursorStyle(0))
    } else {
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);        // 0x004ee113-1a
    }
    if ((g_KeyFlag_5ee5db == 0 || g_KeyFlag_5ee4d3 != 0) &&             // 0x004ee11f-40
        g_KeyFlag_5ee1bb != 0) {
        strcpy((char *)self->unk_3c, (char *)self->unk_40);              // 0x004ee144-63
        strcpy(((CMenuWidget *)self->base.unk_30)->text, (char *)self->unk_40); // 0x004ee165-88 [+0x30]->[+0xc]
        return (int32_t)((uint32_t)(strlen((char *)self->unk_40) + 1) & 0xFFFF0000u); // 004ee174/185
    }
    if (!((g_byte_5ee5cd == 0 || g_byte_5ee4c5 != 0) &&                  // 0x004ee18f-b2
          g_byte_5ee1ad != 0))
        return 0x0000FFFF;                                              // 0x004ee201-08 OR AX,0xffff
    clickSrc = (char *)tib->pBuffer;                                    // 0x004ee1b4-ba
owner_block:
    {
        CMenuWidget *owner = (CMenuWidget *)self->base.unk_30;          // 0x004ee1bd
        const char *src = clickSrc != NULL ? clickSrc : (char *)self->unk_40; // 0x004ee1c0-1c4
        strcpy(owner->text, src);                                       // 0x004ee1c7-1e3 -> [EDX+0xc]
        MenuWidget_SelectMatchingItemInFileListBox(
            owner, g_pMenuEngine_5bda78->fileListPage);                 // 0x004ee1e5-f4
        return 0;   // 0x004ee1f9 XOR AX,AX: indeterminate high half from 0x004f3cf0; fixed 0
    }
}
RE_REPLACE_SIG(0x004edfc0, CMenuTextInputPopup_ProcessInput, "menu", "a1d49c5b00");

// ================================================================ 0x4ee210
// CMenuTextInputPopup_Render — M142l-4 (session 570), gap-LAB, asm read IN FULL
// (asm.py 0x004ee210: 234 B, thiscall(self, void *dstSurf) RET 0x4 at 0x004ee2f7).
// Part 1 (0x004ee219-8f): one pending PopupCmd at cmdHead (+0x28): draw the popup
// surface to dstSurf (software path: Surface_SoftwareBlit with flags 1 at
// 0x004ee229-36 - the g_bSoftwareBlit_5b7fe4 test at 0x004ee220; else mwSurfBlt
// vtable slot +0x14 with flags 0x1008000, fx NULL, 0x004ee23d-53), then DEC word
// cmd->counter (+0x04); at 0 the node is unlinked from the cmdHead list (+0x08
// links; head-match at 0x004ee264 else walk, no-op if not found) and freed via
// CALL 0x00523220 (Mem_Free bridge, ADD ESP,4 at 0x004ee28f).
// Part 2 (0x004ee292-f1, ONLY when dstSurf == g_pBackBuffer_5fe230): reselect the
// popup font 0x004ee29a-2a4 (SelectAndLoadFont(g_pFontManager_5b7e50, self->fontB
// +0x45, PUSH DL)); GetCharWidth(0x00500630) at &CTextInputBuffer(g_pMouseState
// _5b9cd4)->pBuffer[nCursorPos +0xa] (PUSH ECX = dword pBuffer + WORD cursor,
// 0x004ee2a9-2ba) - result's low WORD stored to g_PopupResult_5bc34c (MOV [..],AX
// 0x004ee2c5, upper EAX garbage discarded by the WORD store); GetSubstringWidth
// (0x00500690, 0x004ee2d0-2e4): text = pBuffer, base slot = CX=self->textOffsetX
// (+0x4a, upper ECX residue = whatever SelectAndLoadFont left there - NOT
// observable: the caller sign-extends AX only), maxChars = WORD nCursorPos.
// caretTextX (+0x50) = (int16)result sign-extended (MOVSX EAX,AX 0x004ee2ec) +
// dstRect.left (0x004ee2ef). No NULL guard on [0x005b9cd4]: the 1998 code faults
// if the text buffer is gone (same natural AV in C). The unlink+free block
// 0x004ee261-8c equals the file helper mwPopupRemoveCmd (head-match / walk /
// not-found-no-free / Mem_Free), used here like 0x4ed770/0x4eef20 do.
#ifndef CFontManager_GetCharWidth
#define CFontManager_GetCharWidth \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, const char *), 0x00500630) // font.cpp:1563, RET 4, arg = POINTER to char
#endif
#ifndef CFontManager_GetSubstringWidth
#define CFontManager_GetSubstringWidth \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, const char *, int32_t, int32_t), 0x00500690) // font.cpp:1596, RET 0xc
#endif
void __attribute__((thiscall)) CMenuTextInputPopup_Render(MenuTextInputPopup *self,
                                                          void *dstSurf) {
    PopupCmd *cmd = self->base.cmdHead;                       // 0x004ee219-1e
    if (cmd != NULL) {
        if (g_bSoftwareBlit_5b7fe4 != 0) {                    // 0x004ee220-27
            Surface_SoftwareBlit(self->base.surface, &self->base.srcRect,
                                 dstSurf, &self->base.dstRect, 1); // 0x004ee229-36
        } else {
            mwSurfBlt(dstSurf, &self->base.dstRect, self->base.surface,
                      &self->base.srcRect, 0x1008000, 0);     // 0x004ee23d-53
        }
        --cmd->counter;                                       // 0x004ee256 DEC word [ESI+4]
        if (cmd->counter == 0)                                // 0x004ee25a-5f CMP word,0 / JNZ
            mwPopupRemoveCmd(&self->base, cmd);               // 0x004ee261-8c (unlink + Mem_Free 0x00523220)
    }
    if ((void *)(uintptr_t)g_pBackBuffer_5fe230 != dstSurf)   // 0x004ee292-98
        return;
    CTextInputBuffer *tib = (CTextInputBuffer *)g_pMouseState_5b9cd4; // 0x004ee2a9 ([0x5b9cd4])
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)self->fontB); // 0x004ee29a-a4
    g_PopupResult_5bc34c = (uint16_t)CFontManager_GetCharWidth(   // 0x004ee2a9-2c5
        g_pFontManager_5b7e50, tib->pBuffer + (uint32_t)tib->nCursorPos); // PUSH ECX = dword+WORD
    // 0x004ee2cb-2e4: text=pBuffer(+0x18), base=CX(+0x4a, upper ECX residue not
    // observable - only the sign-extended low WORD is used below), maxChars=+0xa.
    int32_t w = CFontManager_GetSubstringWidth(g_pFontManager_5b7e50, tib->pBuffer,
                                               (int32_t)(uint16_t)self->textOffsetX,
                                               (int32_t)(uint16_t)tib->nCursorPos);
    self->caretTextX = (int32_t)(int16_t)(uint16_t)w + self->base.dstRect.left; // 0x004ee2e9-f1
}
RE_REPLACE_SIG(0x004ee210, CMenuTextInputPopup_Render, "menu", "53568b5c24");

// ================================================================ 0x4ee300
// thiscall(unsigned flags) RET 4; vtbl 0x53d7f0; frees +0x3c, +0x40, +0x48, +0x4c
// (the +0x44/+0x45 font bytes are not owned and stay untouched).
MenuConfirmPopup *__attribute__((thiscall)) CMenuConfirmPopup_ScalarDeletingDtor(
    MenuConfirmPopup *self, unsigned int flags) {
    self->base.vtbl = (void*)VT_MenuConfirmPopup;
    if (self->unk_3c) { Mem_Free(self->unk_3c); self->unk_3c = 0; }
    if (self->unk_40) { Mem_Free(self->unk_40); self->unk_40 = 0; }
    if (self->yesText) { Mem_Free(self->yesText); self->yesText = 0; }
    if (self->noText)  { Mem_Free(self->noText);  self->noText  = 0; }
    mwPopupBaseDtor(&self->base);
    if (flags & 1) Mem_Free(self);
    return self;
}

// crt_malloc'd copy of a NUL-terminated string, strlen+1 bytes: the asm's
// OR ECX,-1 / XOR EAX,EAX / REPNE SCASB / NOT ECX / PUSH ECX / CALL 0x005230f0 plus the
// REP MOVSD + MOVSB tail (0x004ee3ea-0x004ee430 and its siblings).
static char *mwPopupStrdup(const char *s)
{
    uint32_t n = 0;
    while (s[n] != 0) n++;
    n++;                                              // the NUL is inside the count
    char *d = (char *)crt_malloc(n);
    for (uint32_t i = 0; i < n; i++) d[i] = s[i];
    return d;
}

// ================================================================ 0x4ee3d0
// CMenuConfirmPopup_Init — M142l-4 (session 571), gap-LAB, asm read IN FULL
// (decomp/strat_all.asm LAB_004ee3d0 at line 308841; the block runs to the RET 0x4 at
// 0x004ee964 = 1431 B, the size in src/standalone/lifted.tsv:150. thiscall(self, arg) with
// one stack arg popped by RET 4 — read as [ESP+0x18] = E+0x4 at 0x004ee634; frame =
// PUSH ECX + PUSH EBX/EBP/ESI/EDI, one dword local at E-0x4 (0x004ee3d7) = max line width.
// It is vtable slot +0x04 of the confirm popup's table 0x0053d7f0, the same slot index as
// CMenuDropdownPopup_Init (0x004ecb50) and CMenuTextInputPopup_Init (0x004edca0) in the
// sibling tables dumped with Ghidra read_memory(0x0053d7c0,112) this session.)
// Strings: the popup copies them out of g_ScrubStringTable0: EAX=[0x005b7cf0],
// ECX=[EAX+0x1c] -> char **row = g_ScrubStringTable0[7] (0x004ee3ef-0x004ee3f4).
//  * kind byte [EBP+0x38] == 0xa (0x004ee3e2 JNZ): unk_3c = row[0]; then
//    SelectAndLoadFont(fontA [+0x44]) + GetStringWidth(unk_3c) (0x004ee432-459), and
//    unk_40 = a 0x101-byte malloc (0x004ee462 PUSH 0x101) holding FortListEntry.fileName
//    (g_unk_5bc200 + 0x104, 0x004ee47f-0x004ee4a7) with row[2] APPENDED at its NUL
//    (0x004ee4af-0x004eed07: SCASB over [EBP+0x40], DEC EDI back onto the NUL, then
//    strlen(row[2])+1 bytes copied there).
//  * kind 0xb (0x004ee50f-0x004ee511 JNZ): identical except unk_3c = row[1]
//    (0x004ee525 MOV EDI,[EDX+0x4]); the 0x101 buffer again takes fileName (0x004ee5ab-0x-
//    004ee5b3 = [0x005bc200]+0x104) plus row[2] (0x004ee5e1 [EDX+0x8]).
//  * any other kind (0x004ee634): unk_3c = strdup(the stack arg msg) and unk_40 = NULL
//    (0x004ee6a7 MOV dword [EBP+0x40],0).
// Then the common tail: unk_48 (yesText) = row[3] (0x004ee6cd [+0xc]), unk_4c (noText) =
// row[4] (0x004ee71b [+0x10]), both strdup'ed with the same idiom.
// Widths: EBX accumulates the line count * font line height [[g_pFontManager_5b7e50]+8]
// +0x21d, one term per visible message line (0xa/0xb set BX = lineH at 0x004ee46a/0x004ee-
// 596 and add a second at 0x004ee500-08/0x004ee628-30; the single-line kinds set BX at
// 0x004ee69f), plus the two button lines at 0x004ee6bd-0x004ee6c8 and 0x004ee761-0x004ee76c,
// plus 0x14 (0x004ee7b0). The max line width is kept in the E-0x4 dword but every compare
// and use is 16-bit (0x004ee450 TEST AX / 0x004ee4e8 CMP AX,word / 0x004ee7a2 CMP AX,DI),
// and the surface width is that max + 0x18 (0x004ee7b4).
// Metrics (0x004ff140 = CFontManager_SelectAndLoadFont, 0x00500550 = GetStringWidth,
// 0x005005d0 = CFontManager_GetStringMaxHeight, all thiscall on g_pFontManager_5b7e50)
// write the +0x50..+0x68 block: see the stores at 0x004ee7d5 ([+0x54] = 10), 0x004ee7e2
// ([+0x52]), 0x004ee7fa ([+0x56]), 0x004ee812 ([+0x58]), 0x004ee828/0x004ee838
// ([+0x62]/[+0x64]), 0x004ee858 ([+0x5a]), 0x004ee877/0x004ee890 ([+0x5c]), 0x004ee8a6/
// 0x004ee8b6 ([+0x66]/[+0x68]), 0x004ee8cf ([+0x60] = [+0x5c]) and 0x004ee8e2 ([+0x5e]).
// Finally the surface and the rect (0x004ee8e6 CALL 0x00500bc0 QuickSurfaceCreate with
// ECX = MOVSX DI and EDX = MOVSX BX at 0x004ee8d6-0x004ee8e0): [+0x2c] = surface,
// srcRect = {0, 0, width, height} (0x004ee8f2-0x004ee8fb), then
// MenuPopupBase_DrawPopupFrameBorders (0x004ee8fe, 0x004ec630), +0x28/+0x50/+0x51 = 0
// (0x004ee90b-0x004ee913: the hover bytes cleared for ProcessInput), then
// CALL [vtbl+0x10] = CMenuConfirmPopup_Draw (0x004ee913), and one PopupCmd {index 0,
// font 0, counter = (uint8)g_nDrawPage_5b7bd4 (NO +1 here, 0x004ee916), next 0} appended
// at +0x28 (0x004ee925-0x004ee95f). Both exits do XOR AL,AL and RET 4.
int32_t __attribute__((thiscall)) CMenuConfirmPopup_Init(MenuConfirmPopup *self,
                                                         const char *msg)
{
    // 0x004ee3df-0x004ee3e4 / 0x004ee50f-0x004ee511: the branch on the kind byte.
    char **row = g_ScrubStringTable0[7];                    // 0x004ee3ef MOV ECX,[EAX+0x1c]
    int32_t hacc = 0;                                       // BX: only BX is read (0x004ee8d6)
    int32_t maxW = 0;                                       // dword local E-0x4 (0x004ee3d7)
    if ((uint8_t)self->unk_38 == 0xa) {                     // 0x004ee3e2 CMP AL,0xa
        self->unk_3c = mwPopupStrdup(row[0]);               // 0x004ee3ea-0x004ee430
    } else if ((uint8_t)self->unk_38 == 0xb) {              // 0x004ee50f CMP AL,0xb
        self->unk_3c = mwPopupStrdup(row[1]);               // 0x004ee517-0x004ee560
    } else {
        self->unk_3c = mwPopupStrdup(msg);                  // 0x004ee634-0x004ee66e
    }
    // 0x004ee432-459 (0xa), 0x004ee562-585 (0xb), 0x004ee670-693 (other): same three steps.
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)self->fontA);
    int32_t w1 = CFontManager_GetStringWidth(g_pFontManager_5b7e50, (const char *)self->unk_3c);
    if ((int16_t)w1 > 0) maxW = w1;                         // 0x004ee450 TEST AX,AX / JLE
    if ((uint8_t)self->unk_38 == 0xa || (uint8_t)self->unk_38 == 0xb) {
        // 0x004ee45d-0x004ee4a7 (0xa) / 0x004ee589-0x004ee5d3 (0xb): a 0x101-byte buffer
        // holding FortListEntry.fileName, then row[2] appended over its NUL.
        char *buf = (char *)crt_malloc(0x101);
        hacc = (int8_t)*(const uint8_t *)((const uint8_t *)
            *(void **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d); // 0x004ee46a MOVSX BX
        const char *src = g_unk_5bc200->fileName;           // 0x004ee47f [0x005bc200]+0x104
        uint32_t n = 0;
        while (src[n] != 0) n++;
        n++;
        for (uint32_t i = 0; i < n; i++) buf[i] = src[i];   // 0x004ee49e-0x004ee4a7
        self->unk_40 = buf;                                 // 0x004ee47c [+0x40] = EDX
        const char *sfx = row[2];                           // 0x004ee4b5 [[0x5b7cf0]+0x1c]+8
        uint32_t at = 0;
        while (buf[at] != 0) at++;                          // 0x004ee4c8 SCASB over the buffer
        n = 0;
        while (sfx[n] != 0) n++;
        n++;
        for (uint32_t i = 0; i < n; i++) buf[at + i] = sfx[i]; // 0x004ee4cc-0x004eed07
        // 0x004ee4dc-0x004ee4ed: second width, 16-bit compare against maxW.
        int32_t w2 = CFontManager_GetStringWidth(g_pFontManager_5b7e50,
                                                 (const char *)self->unk_40);
        if ((int16_t)w2 > (int16_t)maxW) maxW = w2;
        // 0x004ee500-0x004ee508 (0xa) / 0x004ee625-0x004ee630 (0xb): second line height.
        hacc += (int8_t)*(const uint8_t *)((const uint8_t *)
            *(void **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
    } else {
        self->unk_40 = NULL;                                // 0x004ee6a7 MOV [+0x40],0
        hacc = (int8_t)*(const uint8_t *)((const uint8_t *)
            *(void **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d); // 0x004ee69f MOVSX BX
    }
    // ---- common tail, 0x004ee6ae-0x004ee964 (no SelectAndLoadFont until 0x004ee7b7) ----
    hacc += (int8_t)*(const uint8_t *)((const uint8_t *)
        *(void **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);  // 0x004ee6bd-0x004ee6c8
    self->yesText = mwPopupStrdup(row[3]);                  // 0x004ee6cd [+0xc] -> [+0x48]
    self->noText  = mwPopupStrdup(row[4]);                  // 0x004ee71b [+0x10] -> [+0x4c]
    CFontManager *fm = (CFontManager *)g_pFontManager_5b7e50;   // 0x004ee758
    const uint8_t *frec = (const uint8_t *)                 // 0x004ee75e MOV EAX,[EDX+0x8]
        *(void **)((uint8_t *)fm + 8);
    hacc += (int8_t)frec[0x21d];                            // 0x004ee761-0x004ee76c
    int32_t wYes = CFontManager_GetStringWidth(fm, self->yesText);  // 0x004ee76e-0x004ee77a
    int32_t wNo  = CFontManager_GetStringWidth(fm, self->noText);   // 0x004ee77f-0x004ee78b
    int32_t pair = (int32_t)((uint32_t)wYes + (uint32_t)wNo);       // 0x004ee78b ADD ESI,EAX
    frec = (const uint8_t *)*(void **)((uint8_t *)fm + 8);  // 0x004ee791
    int32_t pairAdj = (int32_t)((uint32_t)pair +            // 0x004ee79f LEA EAX,[ESI+EAX*2]
                                (uint32_t)((int32_t)(int8_t)frec[0x21c] * 2)); // 0x004ee794/0x79c
    if ((int16_t)pairAdj > (int16_t)maxW) maxW = pairAdj;   // 0x004ee7a2 CMP AX,DI / JLE
    hacc += 0x14;                                           // 0x004ee7b0 ADD EBX,0x14
    CFontManager_SelectAndLoadFont(fm, (char)self->fontA);  // 0x004ee7ad-0x004ee7b7
    // 0x004ee7b4 ADD EDI,0x18 on the E-0x4 dword, then only DI is read (0x004ee7c5 MOV SI,DI,
    // 0x004ee8d9 MOVSX EBX,DI): the surface width is (int16)(maxW + 0x18).
    const int32_t width16 = (int16_t)((uint16_t)maxW + 0x18u);
    // GetStringWidth is only ever read as AX (16-bit) except at the two SAR EAX,0x1 sites
    // below; the upper 16 bits of its return are 0 for every measured width, so the shift is
    // an ordinary /2 there.
    int32_t w1c = CFontManager_GetStringWidth(fm, (const char *)self->unk_3c); // 0x004ee7c8-7cc
    self->msg1Y = 10;                                       // 0x004ee7d5 MOV word [+0x54],0xa
    self->msg1X = (int16_t)((int16_t)(width16 >> 1) - (w1c >> 1)); // 0x004ee7c9 SAR SI / 0x004ee-
                                                            //   7d1 SAR EAX / 0x004ee7db SUB
    if (self->unk_40 != NULL) {                             // 0x004ee7e0 TEST / 0x004ee7e6 JZ
        int32_t w2c = CFontManager_GetStringWidth(fm,       // 0x004ee7ee
                              (const char *)self->unk_40);
        self->msg2X = (int16_t)(width16 - (w2c >> 1));      // 0x004ee7f4-0x004ee7fa
        frec = (const uint8_t *)*(void **)((uint8_t *)fm + 8);  // 0x004ee803
        self->msg2Y = (int16_t)((int8_t)frec[0x21d] + self->msg1Y); // 0x004ee806-0x004ee812
    }
    self->yesW = (int16_t)CFontManager_GetStringWidth(fm, self->yesText);   // 0x004ee81f-0x004ee828
    self->yesH = (int16_t)CFontManager_GetStringMaxHeight(fm, self->yesText); // 0x004ee833-0x004ee838
    frec = (const uint8_t *)*(void **)((uint8_t *)fm + 8);  // 0x004ee842
    // 0x004ee845-0x004ee858: EDX = width, SUB EDX,[EAX+EAX*2] (3*space), SUB DX,[+0x62].
    self->yesX = (int16_t)(width16 - 3 * (int8_t)frec[0x21c] - (int32_t)self->yesW);
    frec = (const uint8_t *)*(void **)((uint8_t *)fm + 8);  // 0x004ee861
    int32_t lh2 = (int32_t)(int8_t)frec[0x21d] << 1;        // 0x004ee864 MOVSX AX / 0x004ee86f SHL
    self->yesY = (int16_t)(lh2 + self->msg1Y);              // 0x004ee871 ADD AX,[+0x54] / 0x004ee877
    if (self->unk_40 != NULL) {                             // 0x004ee875 TEST / 0x004ee87b JZ
        frec = (const uint8_t *)*(void **)((uint8_t *)fm + 8);  // 0x004ee883
        self->yesY = (int16_t)((int8_t)frec[0x21d] +          // 0x004ee886 MOVSX DX
                               (int16_t)(lh2 + self->msg1Y)); // 0x004ee88e ADD EDX,EAX / 0x004ee890
    }
    self->noW = (int16_t)CFontManager_GetStringWidth(fm, self->noText);    // 0x004ee89d-0x004ee8a6
    self->noH = (int16_t)CFontManager_GetStringMaxHeight(fm, self->noText);// 0x004ee8ab-0x004ee8b6
    frec = (const uint8_t *)*(void **)((uint8_t *)fm + 8);  // 0x004ee8c0
    self->noY = self->yesY;                                 // 0x004ee8c3/0x004ee8cf [+0x60] = [+0x5c]
    // 0x004ee8d3-0x004ee8e2: ECX = ESI + 2*space, EAX = space + ECX -> width + 3*space, WORD.
    self->noX = (int16_t)(width16 + 3 * (int8_t)frec[0x21c]);
    const int16_t height16 = (int16_t)hacc;                 // 0x004ee8d6 MOVSX ESI,BX
    void *surf = QuickSurfaceCreate((int)width16, (int)height16); // 0x004ee8e6 (0x00500bc0,
                                                            //   ECX=MOVSX DI, EDX=MOVSX BX)
    self->base.surface = surf;                              // 0x004ee8ef [+0x2c] = EAX
    self->base.srcRect.top = 0;                             // 0x004ee8f2 [+0x0c] = EDI(0)
    self->base.srcRect.left = 0;                            // 0x004ee8f5 [+0x08] = EDI(0)
    self->base.srcRect.right = (int)width16;                // 0x004ee8f8 [+0x10] = EBX
    self->base.srcRect.bottom = (int)height16;              // 0x004ee8fb [+0x14] = ESI
    MenuPopupBase_DrawPopupFrameBorders(self);              // 0x004ee8fe (0x004ec630, ECX=self)
    self->base.cmdHead = NULL;                              // 0x004ee908 [+0x28] = EDI(0)
    self->yesHiFont = 0;                                    // 0x004ee90b [+0x50] = 0
    self->noHiFont = 0;                                     // 0x004ee90f [+0x51] = 0
    // 0x004ee913 CALL dword [EAX+0x10] with EAX = [EBP] = the vtable: slot +0x10 of
    // 0x0053d7f0 is 0x004ee970 CMenuConfirmPopup_Draw (the read_memory dump above).
    ((void (__attribute__((thiscall)) *)(void *))((void **)self->base.vtbl)[4])(self);
    // 0x004ee916-0x004ee95f: one node {index 0, font 0, counter = (uint8)g_nDrawPage_5b7bd4
    // (MOVZX SI, no INC: this one is a "redraw this page" command, unlike the +1 nodes of
    // ProcessInput and of 0x004edca0), next 0}. +0x06 stays malloc residue, as elsewhere.
    PopupCmd *node = (PopupCmd *)crt_malloc(12);            // 0x004ee91e PUSH 0xc / 0x004ee920
    node->index = 0;                                        // 0x004ee925 MOV word [EAX],DI
    node->font = 0;                                         // 0x004ee928 [+2],DI
    node->counter = (int16_t)g_nDrawPage_5b7bd4;            // 0x004ee92c [+4],SI
    node->next = NULL;                                      // 0x004ee930 [+8] = EDI
    if (self->base.cmdHead == NULL) {                       // 0x004ee939-0x004ee93b
        self->base.cmdHead = node;
    } else {                                                // 0x004ee94a-0x004ee95f tail walk
        PopupCmd *p = self->base.cmdHead;
        while (p->next != NULL) p = p->next;
        p->next = node;
    }
    return (int32_t)((uintptr_t)node & 0xFFFFFF00u);        // 0x004ee940/0x004ee960 XOR AL,AL
}
RE_REPLACE_SIG(0x004ee3d0, CMenuConfirmPopup_Init, "menu", "5153558be9");
// RE_SELFTEST_SKIP(0x004ee3d0): needs g_ScrubStringTable0[7] (a char** row of strings),
// g_unk_5bc200 = a 0x314-byte FortListEntry, a live g_pFontManager_5b7e50 record and
// QuickSurfaceCreate (0x00500bc0) plus the Draw slot call at the end - all four popups'
// Init/Draw/input hooks of this batch are untested headlessly (sessions 568-571).
// (asm.py 0x004ee970: 355 B; thiscall(self), NO stack args, RET at 0x004eead2
// after POP ESI/ADD ESP,0x74). Part 1 is the same expanded-RECT fill of
// base.surface as 0x004edea0 (UiSkin bltInsetX/Y growth, fillPaletteIdx,
// SoftwareFillSurfaceRect vs mwSurfBlt slot +0x14 flags 0x1000400, 100-byte
// DDBLTFX with dwSize and +0x50 = color and everything else zeroed here -
// uninitialized in the 1998 frame). Then five DrawTextLine calls (flags/maxw 0):
//  0x004ee9ff-2a: SelectAndLoadFont(fm, byte[+0x44] fontA); line = unk_3c,
//     x = (int16)[+0x52] msg1X, y = (int16)[+0x54] msg1Y;
//  0x004eea2f-4f: if unk_40 != NULL: same font, line = unk_40, x = (int16)
//     [+0x56] msg2X, y = (int16)[+0x58] msg2Y;
//  0x004eea54-8b: SelectAndLoadFont(fm, byte[+0x50] yesHiFont ? byte[+0x45]
//     fontB : byte[+0x44] fontA) (the CL-arm push at 0x004eea61 carries stale
//     ECX upper bytes; SelectAndLoadFont reads DL only); line = yesText (+0x48),
//     x = yesX [+0x5a], y = yesY [+0x5c];
//  0x004eea91- c9: same with byte[+0x51] noHiFont; line = noText (+0x4c),
//     x = noX [+0x5e], y = noY [+0x60].
void __attribute__((thiscall)) CMenuConfirmPopup_Draw(MenuConfirmPopup *self) {
    UiSkin *skin = g_pMenuEngine_5bda78;                    // 0x004ee973 ([0x5bda78])
    RECT rc;                                                // locals E-0x74..E-0x68
    uint32_t ddbltFx[0x64 / 4];                             // E-0x64..E-0x01
    memset(ddbltFx, 0, sizeof(ddbltFx));                    // original: never written (rule: fixed 0)
    rc.left   = self->base.srcRect.left   + skin->bltInsetX; // 0x004ee98d-998
    rc.top    = self->base.srcRect.top    + skin->bltInsetY; // 0x004ee97b-89
    rc.right  = self->base.srcRect.right  - skin->bltInsetX; // 0x004ee99c-9a7 (SUB 004ee9a2)
    rc.bottom = self->base.srcRect.bottom - skin->bltInsetY; // 0x004ee9ab-9b5 (SUB 004ee9b1)
    uint32_t fill = (uint32_t)(uint16_t)skin->fillPaletteIdx;// 0x004ee9b3 (XOR) + 0x004ee9c1 MOV CX
    ddbltFx[0]        = 0x64;                               // 0x004ee9b9
    ddbltFx[0x50 / 4] = fill;                               // 0x004ee9cc (E-0x14 = +0x50)
    if (g_bSoftwareBlit_5b7fe4 != 0) {                      // 0x004ee9c5-ca JZ -> Blt path
        SoftwareFillSurfaceRect(self->base.surface, &rc, fill, 0); // 0x004ee9d2-dc
    } else {
        mwSurfBlt(self->base.surface, &rc, 0, 0, 0x1000400, ddbltFx); // 0x004ee9e3-9fc
    }
    void *fm = g_pFontManager_5b7e50;
    CFontManager_SelectAndLoadFont(fm, (char)self->fontA);  // 0x004ee9ff-09 ([ESI+0x44])
    CFontManager_DrawTextLine(fm, (char *)self->unk_3c, self->base.surface,
                              (int)self->msg1X, (int)self->msg1Y, 0, 0); // 0x004eea0e-2a
    if (self->unk_40 != NULL) {                             // 0x004eea2f-34
        CFontManager_DrawTextLine(fm, (char *)self->unk_40, self->base.surface,
                                  (int)self->msg2X, (int)self->msg2Y, 0, 0); // 0x004eea36-4f
    }
    CFontManager_SelectAndLoadFont(fm,
        self->yesHiFont != 0 ? (char)self->fontB : (char)self->fontA); // 0x004eea54-6b
    CFontManager_DrawTextLine(fm, self->yesText, self->base.surface,
                              (int)self->yesX, (int)self->yesY, 0, 0); // 0x004eea70-8b
    CFontManager_SelectAndLoadFont(fm,
        self->noHiFont != 0 ? (char)self->fontB : (char)self->fontA);  // 0x004eea91-a8
    CFontManager_DrawTextLine(fm, self->noText, self->base.surface,
                              (int)self->noX, (int)self->noY, 0, 0);   // 0x004eeaad-c9
}
RE_REPLACE_SIG(0x004ee970, CMenuConfirmPopup_Draw, "menu", "83ec74a178");

// 0x0042a520 __thiscall(CFortress *, const char *path), RET 4 (dialogs.cpp:799 cites the
// same convention at 0x005083fd). Not rebuilt: called through the original VA.
#ifndef Fortress_SaveFortFile
#define Fortress_SaveFortFile \
    RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, const char *), 0x0042a520)
#endif

// One of the four node queues of CMenuConfirmPopup_ProcessInput below. The asm has four
// verbatim copies (0x004eedd4-0x004eee13 kind 1, 0x004eee21-0x004eee60 kind 2,
// 0x004eee6e-0x004eeead kind 3, 0x004eeebb-0x004eeefa kind 4); this helper is that copy.
static void mwConfirmPushHoverCmd(MenuPopup *pop, int16_t kind)
{
    PopupCmd *cmd = (PopupCmd *)crt_malloc(12);                 // PUSH 0xc; CALL 0x005230f0
    cmd->index = kind;                                          // 0x004eede4 MOV word [EAX],1
    cmd->font = 0;                                              // 0x004eede9 MOV [EAX+2],BX
    cmd->counter = (int16_t)((uint8_t)g_nDrawPage_5b7bd4 + 1);  // 0x004eedd4 MOVZX SI / 0x004eedd8
    cmd->next = NULL;                                           // 0x004eedf1 MOV [EAX+8],EBX
    if (pop->cmdHead == NULL) {                                 // 0x004eedfa-ff
        pop->cmdHead = cmd;
    } else {                                                    // 0x004eee03-0x004eee13 walk
        PopupCmd *node = pop->cmdHead;
        while (node->next != NULL) node = node->next;
        node->next = cmd;
    }
}

// ================================================================ 0x4eeae0
// CMenuConfirmPopup_ProcessInput — M142l-4 (session 571), gap-LAB, asm read IN FULL
// (decomp/strat_all.asm LAB_004eeae0 at line 309440: the block ends at the RET 0x004eef14,
// 1077 B, exactly the size in src/standalone/lifted.tsv:151. thiscall(self), NO stack
// args, frame = PUSH ECX + PUSH EBX/EBP/ESI/EDI (5 pops before every plain RET). The only
// reference to this VA in the binary is DATA at 0x0053d7f8 (Ghidra get_xrefs_to this
// session, 1 item), i.e. it is a vtable slot at +0x08; Ghidra read_memory(0x0053d7c0,112)
// shows one .rdata blob holding three sibling popup vtables:
//   0x53d7c0 dropdown   +0x00 0x004eca10, +0x04 0x004ecb50, +0x08 0x004ed080,
//                        +0x0c 0x004ed770, +0x10 0x004ecd90, +0x14 0
//   0x53d7d8 text-input +0x00 0x004edbe0, +0x04 0x004edca0, +0x08 0x004edfc0,
//                        +0x0c 0x004ee210, +0x10 0x004edea0, +0x14 0
//   0x53d7f0 confirm    +0x00 0x004ee300, +0x04 0x004ee3d0, +0x08 THIS,
//                        +0x0c 0x004eef20, +0x10 0x004ee970, +0x14 0
// Each popup keeps its input handler at slot +8, so this is the confirm/fortress popup's
// input handler, sibling of CMenuTextInputPopup_ProcessInput (0x004edfc0).
// Behaviour (every offset and constant read off the asm this session):
//  * Two STRICT hit rects off dstRect.left/top (+0x18/+0x1c): A = the yes row
//    x [left+yesX, left+yesX+yesW), y [top+yesY, top+yesY+yesH) (0x004eeae5-0x004eeb41:
//    CMP/JLE, CMP/JGE, CMP/JLE, CMP/JGE, all four leaving for the B test at 0x004eec23);
//    B = the no row with noX/noW/noY/noH (0x004eec23-0x004eec52). mouseX/mouseY are read
//    once each (0x004eeae5, 0x004eeb03) and the B test reuses those registers, so one
//    local each is faithful.
//  * In A: CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1) (0x004eeb49-51),
//    frame hover byte E-0x2 = 1 (0x004eeb5e), then FM_GetLeftPress(&g_pMouseHookMgr_
//    5b9cdc, NULL,NULL,NULL) (0x004eeb56-63, RET 0xc). Press: owner byte
//    [[EBP+0x30]+0x10] = 1 (0x004eeb70-73) and the kind switch runs. No press: the key
//    gate (0x004eeb6a JZ 0x004eec92), hover stays 1 and the edge-detect queues a command.
//  * In B: the same two calls with hover byte E-0x1 = 1 (0x004eec69), but a press clears
//    [EBP+0x30]+0x10 (0x004eec77-7a) and returns 0 (0x004eec7d XOR AX,AX).
//  * In neither: CursorGallery_SetCursorStyle(..., 0) (0x004eec86-8d), then the gate.
//  * Gate 1 (0x004eec92-0x004eecb3) is dialogs.cpp's Enter shape
//    "(!b5ee5db || b5ee4d3) && b5ee1bb": set +0x10 = 0 and return 0 (0x004eecb7-0x004eecbf).
//  * Gate 2 (0x004eecc6-0x004eece7) is the same shape on the Esc triple 5ee5cd/5ee4c5/
//    5ee1ad: not armed -> the edge-detect at 0x004eedc9; armed -> if A is not hovered,
//    +0x10 = 0 and return 0 (0x004eecf3 JZ 0x004eedba), else +0x10 = 1 (0x004eecf9-0xfc)
//    and the kind switch runs.
//  * Kind switch on byte [EBP+0x38] (0x004eeb77-85 and its twin 0x004eed00-0x004eed0e:
//    SUB 0xa / JZ, DEC / JNZ -> default):
//      0xa = delete the fortress file: crt_remove(g_unk_5bc200->path) (0x004eec14-0x004e-
//            eda1: PUSH [0x005bc200]+4, CALL 0x005287b0 = crt_remove (crt_compat.h:106),
//            ADD ESP,4) then g_unk_5bc200 = NULL (0x004eeda9 MOV [0x005bc200],EBX);
//      0xb = select it: the name copy + Fortress_SaveFortFile block described in
//            mwConfirmFortressSelect below;
//      any other kind, and both kinds after their action: return (int16)(int8)kind
//            (0x004eedaf MOVSX AX,byte [EBP+0x38]).
//  * Edge-detect (0x004eedc9-0x004eeefd): +0x50/+0x51 (named yesHiFont/noHiFont by the
//    draw code) hold the PREVIOUS call's hover state; the transitions queue cmd kinds
//    1 (A start), 2 (A end), 3 (B start), 4 (B end) through mwConfirmPushHoverCmd. The
//    original never writes node+0x06 (malloc residue, as in the node of 0x004edca0 at
//    line 355) — kept, with the same comment there.
//  * Tail: +0x50 = E-0x2, +0x51 = E-0x1 (0x004eef05-09) and OR AX,0xffff (0x004eef0e):
//    the popup stays open.
// The original returns only AX — the upper 16 bits of EAX at the MOVSX/XOR-AX/OR-AX exits
// are residue of an earlier load (e.g. 0x004eec09 follows MOV EAX,[0x005b78d0]) and no
// caller can use them; the int16_t value is what the game sees.
static int32_t mwConfirmFortressSelect(MenuConfirmPopup *self, int32_t kind)
{
    // 0x004eeb8b-0x004eebf3 (twin 0x004eed14-0x004eed75), kind == 0xb.
    void *mgr = g_pCameraController_5bde80;               // 0x004eeb8b MOV ECX,[0x5bde80]
    void *fort = *(void **)mgr;                           // 0x004eeb97 MOV EAX,[ECX]
    const char *name = g_unk_5bc200->fileName;            // 0x004eeb99 LEA EDI,[EDX+0x104]
    char *dst = (char *)fort + 0x2ed;                     // 0x004eeba2 LEA EDX,[EAX+0x2ed]
    uint32_t n = 0;                                       // 0x004eebaa-0x004eebae: REPNE SCASB
    while (name[n] != 0) n++;                             //   + NOT ECX / SUB EDI,ECX
    n++;                                                  //   the NUL is inside the count
    for (uint32_t i = 0; i < n; i++) dst[i] = name[i];    // 0x004eebb6-0x004eec01 MOVSD+MOVSB
    *(uint32_t *)((char *)fort + 0x318) =                 // 0x004eebd0-0x004eecbc-d6: the
        *(const uint32_t *)(g_pGameModeState_5b78d0 + 0x164); // dword [+0x164] of the mode state
    // 0x004eebdc-0x004eebf3: PUSH [0x005bc200]+4, CALL 0x004e6940 (the 3-byte
    // MOV EAX,[ECX]/RET stub, rebuilt as Deref_GetFirstDword at menu.cpp:1135) with
    // ECX = mgr -> the same [[0x005bde80]] dword, then CALL 0x0042a520 with ECX = it.
    void *fort2 = (void *)(uintptr_t)
        RE_FUNC(uint32_t (__attribute__((thiscall)) *)(void *), 0x004e6940)(mgr);
    Fortress_SaveFortFile(fort2, g_unk_5bc200->path);
    g_pGameModeState_5b78d0[0x11e] = 0;                   // 0x004eebf8-0x004eec03 [EAX+0x11e]=BL
    g_unk_5bc200 = NULL;                                  // 0x004eec03 MOV [0x005bc200],EBX
    return kind;
}

static int32_t mwConfirmKindAction(MenuConfirmPopup *self)
{
    const int32_t kind = (int32_t)(int8_t)self->unk_38;   // 0x004eeb77 MOVSX EAX,byte [+0x38]
    if (kind == 0xa) {                                    // 0x004eeb7e JZ -> 0x004eec14
        crt_remove(g_unk_5bc200->path);                   // 0x004eec14-0x004eeda6 (RET popped)
        g_unk_5bc200 = NULL;                              // 0x004eeda9
        return kind;                                      // 0x004eedaf
    }
    if (kind != 0xb) return kind;                         // 0x004eeb85 JNZ -> 0x004eedaf
    return mwConfirmFortressSelect(self, kind);
}

int32_t __attribute__((thiscall)) CMenuConfirmPopup_ProcessInput(MenuConfirmPopup *self)
{
    uint8_t hoverYes = 0;                        // 0x004eeaf6 MOV byte [ESP+0x12],BL = E-0x2
    uint8_t hoverNo  = 0;                        // 0x004eeafa MOV byte [ESP+0x13],BL = E-0x1
    uint8_t *owner10 = (uint8_t *)self->base.unk_30 + 0x10;  // [EBP+0x30]+0x10, no NULL check
    const int32_t xbase = self->base.dstRect.left;          // 0x004eeaf2 [EBP+0x18]
    const int32_t ybase = self->base.dstRect.top;           // 0x004eeb23 [EBP+0x1c]
    const int32_t cx = g_CursorX_5b7874;                    // 0x004eeae5
    const int32_t cy = g_CursorY_5b7878;                    // 0x004eeb03

    if (cx > xbase + (int32_t)self->yesX                    // 0x004eeb01 JLE -> B test
        && cx < xbase + (int32_t)self->yesX + (int32_t)self->yesW  // 0x004eeb17 JGE -> B test
        && cy > ybase + (int32_t)self->yesY                 // 0x004eeb28 JLE -> B test
        && cy < ybase + (int32_t)self->yesY + (int32_t)self->yesH) { // 0x004eeb41 JGE -> B test
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);  // 0x004eeb49-51, RET 4
        hoverYes = 1;                                       // 0x004eeb5e
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // 0x004eeb56-68
            *owner10 = 1;                                   // 0x004eeb70-73
            return mwConfirmKindAction(self);               // 0x004eeb77 switch
        }
    } else if (cx > xbase + (int32_t)self->noX              // 0x004eec2a JLE -> no hit
               && cx < xbase + (int32_t)self->noX + (int32_t)self->noW  // 0x004eec36 JGE
               && cy > ybase + (int32_t)self->noY           // 0x004eec44 JLE
               && cy < ybase + (int32_t)self->noY + (int32_t)self->noH) { // 0x004eec50 JGE
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 1);  // 0x004eec54-5c
        hoverNo = 1;                                        // 0x004eec69
        if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // 0x004eec61-6e
            *owner10 = 0;                                   // 0x004eec77-7a
            return 0;                                       // 0x004eec7d XOR AX,AX
        }
    } else {
        CursorGallery_SetCursorStyle(g_pCursorGallery_5b78dc, 0);  // 0x004eec86-8d PUSH EBX
    }

    // Gate 1 (0x004eec92-0x004eecb3): (!5ee5db || 5ee4d3) && 5ee1bb, the Enter gate that
    // st_dialogs.cpp:104 names for the dialog buttons.
    if ((g_KeyFlag_5ee5db == 0 || g_KeyFlag_5ee4d3 != 0) && g_KeyFlag_5ee1bb != 0) {
        *owner10 = 0;                                       // 0x004eecb7-0x004eecbf
        return 0;                                           // 0x004eecba XOR AX,AX
    }
    // Gate 2 (0x004eecc6-0x004eece7): (!5ee5cd || 5ee4c5) && 5ee1ad, the Esc gate.
    if ((g_byte_5ee5cd == 0 || g_byte_5ee4c5 != 0) && g_byte_5ee1ad != 0) {
        if (hoverYes == 0) {                                // 0x004eecf3 JZ -> 0x004eedba
            *owner10 = 0;                                   // 0x004eedba-0x004eedc0
            return 0;                                       // 0x004eedc0 XOR AX,AX
        }
        *owner10 = 1;                                       // 0x004eecf9-0x004eecfc
        return mwConfirmKindAction(self);                   // 0x004eed00 switch
    }

    // 0x004eedc9-0x004eeefd: queue the hover transitions of both rows.
    if (self->yesHiFont == 0 && hoverYes != 0)              // 0x004eedc9-0x004eedd2
        mwConfirmPushHoverCmd(&self->base, 1);
    if (self->yesHiFont != 0 && hoverYes == 0)              // 0x004eee16-0x004eee1f
        mwConfirmPushHoverCmd(&self->base, 2);
    if (self->noHiFont == 0 && hoverNo != 0)                // 0x004eee63-0x004eee6c
        mwConfirmPushHoverCmd(&self->base, 3);
    if (self->noHiFont != 0 && hoverNo == 0)                // 0x004eeeb0-0x004eeeb9
        mwConfirmPushHoverCmd(&self->base, 4);

    self->yesHiFont = hoverYes;                             // 0x004eef05 MOV [EBP+0x50],CL
    self->noHiFont  = hoverNo;                              // 0x004eef09 MOV [EBP+0x51],DL
    return (int16_t)0xffff;                                 // 0x004eef0e OR AX,0xffff
}
RE_REPLACE_SIG(0x004eeae0, CMenuConfirmPopup_ProcessInput, "menu", "5153558be9");
// RE_SELFTEST_SKIP(0x004eeae0): vtable-slot input handler - cursor globals, an
// FM_GetLeftPress (0x004e1760) press and a CursorGallery at 0x005b78dc are needed to reach
// anything, and kind 0xa/0xb then run crt_remove (0x005287b0) and Fortress_SaveFortFile
// (0x0042a520) on a real fortress object; only the hover-edge node queue would be armable.

// ================================================================ 0x4eef20
// thiscall(void *dstSurf) RET 4. cmd->index 0..4 via CMP/JA + JMP [EAX*4+0x4ef09c]
// (0x4eef35..0x4eef41); index >4 or negative (MOVSX) skips the draw (0x4ef049).
void __attribute__((thiscall)) CMenuConfirmPopup_ExecuteRenderCommands(MenuConfirmPopup *self,
                                                                       void *dstSurf) {
    for (PopupCmd *cmd = self->base.cmdHead; cmd; ) {
        int i = (int)cmd->index;
        if ((unsigned int)i <= 4u) {
            switch (i) {
            case 0:
                if (g_bSoftwareBlit_5b7fe4) {                       // 0x4eef48..0x4eef63
                    Surface_SoftwareBlit(self->base.surface, &self->base.srcRect,
                                        dstSurf, &self->base.dstRect, 1);   // PUSH 0x1
                } else {
                    mwSurfBlt(dstSurf, &self->base.dstRect, self->base.surface,
                              &self->base.srcRect, 0x1008000, 0);  // 0x4eef6d PUSH 0x0 = no fx
                }
                break;
            case 1:                                            // fontB + yes at +0x5a/+0x5c
                CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)self->fontB);
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->yesText, dstSurf,
                                          (int)self->yesX + self->base.dstRect.left,
                                          (int)self->yesY + self->base.dstRect.top, 0, 0);
                break;
            case 2:                                            // fontA + yes, same slot
                CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)self->fontA);
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->yesText, dstSurf,
                                          (int)self->yesX + self->base.dstRect.left,
                                          (int)self->yesY + self->base.dstRect.top, 0, 0);
                break;
            case 3:                                            // fontB + no at +0x5e/+0x60
                CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)self->fontB);
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->noText, dstSurf,
                                          (int)self->noX + self->base.dstRect.left,
                                          (int)self->noY + self->base.dstRect.top, 0, 0);
                break;
            case 4:                                            // fontA + no, same slot
                CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)self->fontA);
                CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->noText, dstSurf,
                                          (int)self->noX + self->base.dstRect.left,
                                          (int)self->noY + self->base.dstRect.top, 0, 0);
                break;
            }
        }
        PopupCmd *next = cmd->next;                           // 0x4ef051 before the free
        if (--cmd->counter == 0) mwPopupRemoveCmd(&self->base, cmd);
        cmd = next;
    }
}

// ================================================================ 0x4ef250
// cdecl RET 0 (SUB ESP,0x104 ... ADD ESP,0x24/RET at the end per fnctx). Opens
// ".\rdata\menu.bin" through the file manager, reads the whole file into a malloc'd
// buffer, returns it (NULL if the open failed). No NULL check on malloc (original).
void *__cdecl Menu_LoadBinaryResourceFile(void) {
    char path[0x104];
    File_ResolveAssetPath(path, (const char*)ADDR_MenuResName,
                          (void*)ADDR_MenuResDirList, (void*)ADDR_MenuResExtList); // 0x4d3f90
    void *file = VFS_Open(g_pFileManager_5eaec0, path,
                       (const char*)ADDR_FileModeStr, (const char*)ADDR_MengineCppStr,
                       0x75);                                 // 0x4dbcf0
    if (!file) return 0;
    void *holder = file;                                      // slot passed by & to 0x4dbd80
    mwVFileSeek(file, 0, 2);                                  // vtbl+0x10 Seek(0,SEEK_END)
    int size = mwVFileTell(file);                             // vtbl+0x0c Tell
    mwVFileSeek(file, 0, 0);                                  // rewind
    char *buf = (char*)CRT_malloc((size_t)size);              // 0x5230f0, unchecked
    int bytesRead = mwVFileRead(file, buf, 1, size);          // vtbl+0x20 Read(buf,1,size)
    CVirtualFile_NotifyReadCallbacks(file, bytesRead);        // 0x4de290 fastcall
    VFS_CloseFile(g_pFileManager_5eaec0, &holder); // 0x4dbd80
    return buf;
}

// ================================================================ 0x4ef300
// thiscall(ECX = raw resource buffer from 0x4ef250) RET 0. Parses the menu script:
// link table, page records (doubly linked to 0x005b7bd8), per-page widget singly-linked
// lists, and fills g_MenuLabelTable[labelIndex] with the widget text to display.
// Layout facts (asm this session): pageRec = data + *pageOffs BYTES; pageRec[0] =
// nWidgets; pageRec[1] is a BYTE offset and pd = data + pageRec[1] + 1; the widget
// offset dwords start at pageRec+8 (pre-loop ADD EDX,4 at 0x4ef402); links are 2 dwords
// each starting at data[1] (0x4ef45d ADD ESI,4 from data base).
void __attribute__((thiscall)) MenuScript_ParseMenuPagesAndWidgets(int32_t *data) {
    int32_t nLinks = data[0];
    if (nLinks > 0)
        g_MenuLabelTable = (char**)CRT_malloc((size_t)(nLinks * 4));  // 0x4ef329
    int32_t nPages = data[nLinks * 2 + 1];
    const int32_t *pageOffs = data + nLinks * 2 + 2;
    // EDI initial value (0x4ef33f MOV EDI,[ESP+0x30]) = the RAW nPages value used as a
    // pointer: if the loop below never runs, the page->next = 0 at loop exit faults on
    // this integer (0x4ef50f MOV [EDI+0x18],EBX) - original bug, kept. This is a
    // data-dependent pointer, so GCC keeps the real store and both sides fault at the
    // same address (unlike the two in-loop nw->prev stores, which are provably NULL in
    // the alloc-fail branch and go through Strat_Fault).
    MenuPage *page = (MenuPage*)(intptr_t)nPages;
    for (int32_t i = 0; i < nPages; i++) {
        const int32_t *pageRec = (const int32_t*)((char*)data + *pageOffs);
        int32_t nWidgets = pageRec[0];
        const int32_t *pd = (const int32_t*)((char*)data + pageRec[1] + 1);  // byte +1 (0x4ef37f)
        if (i == 0) {
            MenuPage *nw = (MenuPage*)Mem_Alloc(0x24);      // PUSH 0x24; 0x523420
            if (nw) {
                nw->unk_14 = 0; nw->next = 0; nw->prev = 0; nw->firstWidget = 0;
                g_MenuPageRoot = nw;
                nw->prev = 0;                                 // 0x4ef3a4 second write
            } else {
                g_MenuPageRoot = 0;                           // 0x4ef3ad
                // 0x4ef3b2 MOV [EDI+0x1c],EBX with EDI = nw = 0 (0x4ef3ab XOR): the original
                // faults. A literal store through provably-NULL nw is UB to GCC
                // (-fdelete-null-pointer-checks may drop this else branch entirely), so it
                // goes through Strat_Fault per re.h (review 2026-11-28 row M144-37).
                Strat_Fault(0x004ef3b2);
            }
            page = nw;
        } else {
            MenuPage *nw = (MenuPage*)Mem_Alloc(0x24);
            if (nw) {
                nw->unk_14 = 0; nw->next = 0; nw->prev = 0; nw->firstWidget = 0;
            } else {
                nw = 0;                                       // 0x4ef3d1
            }
            page->next = nw;                                  // 0x4ef3d3 MOV [EDI+0x18],EAX (EAX = nw, 0
                                                              // when the alloc failed - the store happens)
            if (nw == NULL)
                Strat_Fault(0x004ef3d6);                      // 0x4ef3d6 MOV [EAX+0x1c],EDI, EAX = nw = 0
            nw->prev = page;                                  // 0x4ef3d6
            page = page->next;                                // 0x4ef3d9
        }
        g_CurMenuPage = page;                                 // 0x4ef3e0
        page->index = i;                                      // 0x4ef3e6
        page->unk_04 = pd[0];                                 // 0x4ef3ed
        page->unk_08 = pd[1];
        page->unk_0c = pd[2];
        page->unk_10 = pd[3];
        int32_t k = 0;                                        // widget index in this page
        MenuWidget *w = 0;                                    // EBP (0x4ef347 init 0)
        const int32_t *wOffs = pageRec + 2;                   // first use at pageRec+8
        if (nWidgets > 1) {                                   // 0x4ef41d CMP nWidgets,1 JLE
            for (int32_t j = 1; j < nWidgets; j++) {
                const uint8_t *rec = (const uint8_t*)((char*)data + wOffs[j - 1]);
                MenuWidget *nw = MenuScript_CreateWidgetByType(rec);  // 0x4ef43b/0x4ef44b CALL
                if (j == 1) {
                    page->firstWidget = nw;                   // 0x4ef440
                    nw->prev = 0;                             // 0x4ef443
                    w = nw;                                   // 0x4ef446
                } else {
                    w->next = nw;                             // 0x4ef450
                    nw->prev = w;                             // 0x4ef453
                    w = w->next;                              // 0x4ef456 MOV EBP,[EBP+0x3c], EBP = old w (== nw)
                }
                nw->page = page;                              // 0x4ef464
                // ESI walks the link table MONOTONICALLY: 0x4ef45d ADD ESI,4 (start data+1 dword),
                // 0x4ef4a7 ADD ESI,8 per iteration, independent of the 8-bit counter AL (0x4ef4aa
                // INC AL / 0x4ef4ac MOVSX ECX,AL). With nLinks >= 128 the signed counter wraps to
                // -128 and keeps cycling (JL 0x4ef4b1 stays true) while ESI keeps walking FORWARD;
                // recomputing data+1+c*2 would read backward instead (review row 2, M144-37).
                const int32_t *link = data + 1;
                for (int8_t c = 0; (int32_t)c < nLinks; c++, link += 2) {
                    if (link[0] == i && link[1] == k) {       // page idx + widget idx (0x4ef46f+)
                        char *s;
                        if (nw->type == 0xa                   // 0x4ef47e CMP byte [w+5],0xa
                            && (int32_t)((MenuWidgetFortSel*)nw)->unk_68 == (int32_t)c)
                            s = ((MenuWidgetFortSel*)nw)->currentClass; // inline text (0x4ef490)
                        else
                            s = nw->text;                     // 0x4ef495 [w+0xc]
                        g_MenuLabelTable[(int32_t)c] = s;     // 0x4ef498..0x4ef49e
                    }
                }
                k++;                                          // 0x4ef4cb
            }
        }
        if (nWidgets > 1) w->next = 0;                        // 0x4ef4e7
        else page->firstWidget = 0;                           // 0x4ef4ec
        pageOffs++;                                           // 0x4ef4fb ADD ESI,4
    }
    page->next = 0;                                           // 0x4ef50f (see EDI note above)
    OptionsMenu_BindWidgetCallbacks(g_MenuPageRoot);          // 0x4e7520 ECX=[0x5b7bd8]
}

// ================================================================ 0x4ef530
// thiscall ECX = fresh object, RET 0, returns self (EAX). vtbl 0x53d840 and zeroes
// +0x44,+0x38,+0x3c,+0x40,+0x0c only. Supersedes the old comment aliases
// CMenuWidget_Reset / CMenuWidget_CreateByType (RE_NOTES ~line 2174).
MenuWidget *__attribute__((thiscall)) CMenuWidget_Construct(MenuWidget *self) {
    self->vtbl = (void**)VT_MenuWidget;
    self->page = 0;         // +0x44
    self->callback = 0;     // +0x38
    self->next = 0;         // +0x3c
    self->prev = 0;         // +0x40
    self->text = 0;         // +0x0c
    return self;
}

// ================================================================ 0x4ef570
// thiscall ECX = script record, RET 0, returns the widget in EAX.
// 0x4ef577: MOV CL,[EAX]; ADD CL,-2; CMP CL,0xa; JA default -> record types 2..12 reach
// the jump table at 0x4ef724 (8,9 land on default there); 0,1,>12 straight to default.
// All sizes/vtables below are the PUSH imm / MOV [obj],imm values seen in the asm.
MenuWidget *__attribute__((thiscall)) MenuScript_CreateWidgetByType(const uint8_t *rec) {
    MenuWidget *w;
    switch (rec[0]) {
    case 2: {                                              // label widget, 0x48, no ctor
        w = (MenuWidget*)Mem_Alloc(0x48);
        if (!w) { w = 0; break; }                          // tail then faults, original
        w->page = 0; w->callback = 0; w->next = 0; w->prev = 0; w->text = 0;
        w->vtbl = (void**)VT_MenuLabelWidget;
        break;
    }
    case 3: case 4: case 5: case 6: case 7: case 10: {
        static const unsigned sizes[11] = {0,0,0,0x68,0x68,0x68,0x80,0x6c,0,0,0x17c};
        static const unsigned vts[11]   = {0,0,0,VT_MenuActionWidget,VT_MenuPageLinkWidget,
                                           VT_MenuDropdownWidget,VT_MenuMultiDropWidget,
                                           VT_MenuSliderWidget,0,0,VT_MenuFortSelWidget};
        unsigned t = rec[0];
        MenuWidgetEx *e = (MenuWidgetEx*)Mem_Alloc(sizes[t]);   // 0x4ef587/5ad/5e3/60f/63b/66a/695
        if (!e) { w = 0; break; }
        CMenuWidget_Construct(&e->base);                          // 0x4ef5d3
        e->ctrlId = 0;                                           // 0x4ef5d8 byte +0x60
        e->listData = 0;                                         // 0x4ef5db dword +0x5c
        e->base.vtbl = (void**)vts[t];                           // 0x4ef5de/60a/636/665/68d/6b5
        w = &e->base;
        break;
    }
    case 11: {                                                  // 0x58, NO +0x5c/+0x60 clear
        w = (MenuWidget*)Mem_Alloc(0x58);
        if (!w) { w = 0; break; }
        CMenuWidget_Construct(w);
        w->vtbl = (void**)VT_MenuCondGroupWidget;                // 0x4ef6d4
        break;
    }
    case 12: {                                                  // 0x88, no clear either
        w = (MenuWidget*)Mem_Alloc(0x88);
        if (!w) { w = 0; break; }
        CMenuWidget_Construct(w);
        w->vtbl = (void**)VT_MenuFileListWidget;                 // 0x4ef6f6
        break;
    }
    default:
        // 0x4ef6fe: MOV ESI,[ESP+0xc] -> the PUSH-ECX saved RECORD POINTER is used as the
        // object. Types 0,1,8,9 and >12 take this path in the original; kept.
        w = (MenuWidget*)rec;
        break;
    }
    // common tail 0x4ef706: CALL [vtbl+4] slot1 InitFromScript(w, rec) RET 4; then
    // +0x18=+0x20, +0x1c=+0x24, byte +7 = 0 (0x4ef712..0x4ef71a).
    ((Widget_Init_t)mwVtbl(w)[1])(w, rec);
    w->marginLeft = w->x;
    w->lineSpacing = w->y;
    w->bracketStyle = 0;
    return w;
}

// ================================================================ 0x4ef790 / 0x4ef7d0
// scalar deleting dtors of the type-3 (action) and type-4 (page-link) widgets:
// thiscall(unsigned flags) RET 4. Own vtbl first, then free the label buffer WITHOUT
// NULLing it (0x4ef79d.. / 0x4ef7dd..: no MOV [ESI+0xc],0 - the double-free-on-reuse
// hazard of the original, kept), base vtbl 0x53d840, and free self if flags bit0.
MenuWidget *__attribute__((thiscall)) CMenuActionWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags) {
    self->vtbl = (void**)VT_MenuActionWidget;
    if (self->text) Mem_Free(self->text);
    self->vtbl = (void**)VT_MenuWidget;
    if (flags & 1) Mem_Free(self);
    return self;
}

MenuWidget *__attribute__((thiscall)) CMenuPageLinkWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags) {
    self->vtbl = (void**)VT_MenuPageLinkWidget;
    if (self->text) Mem_Free(self->text);
    self->vtbl = (void**)VT_MenuWidget;
    if (flags & 1) Mem_Free(self);
    return self;
}

// ================================================================ 0x4ef810 / 0x4ef870 /
// 0x4ef8d0 / 0x4ef920 / 0x4ef970 / 0x4ef9b0  (part 2, session 60)
// Scalar deleting destructors of widget types 5/6/7/10/11/12 (vtbl slot 0):
// thiscall(unsigned flags) RET 4, ESI = self. Pattern (identical prologue 56 8B F1 8B 46):
// own vtbl imm first, text +0xc freed but NOT nulled (no MOV [ESI+0xc],0 anywhere),
// type-specific owned buffers, base vtbl 0x53d840, TEST flags,1 -> Mem_Free(self)
// (0x523220 = the CRT-like free: NULL ok), return ESI. The flags byte is read at
// [ESP+8] or [ESP+0xc] depending on how many pushes are live - always the same argument.

MenuWidget *__attribute__((thiscall)) CMenuDropdownWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags) {
    MenuWidgetDropdown *d = (MenuWidgetDropdown*)self;
    self->vtbl = (void**)VT_MenuDropdownWidget;                // 0x4ef816
    if (self->text) Mem_Free(self->text);                    // 0x4ef821
    Mem_Free(d->ex.listData);                                // 0x4ef82d UNCONDITIONAL
                                                               // (0x4ef829 loads + pushes
                                                               // +0x5c with no NULL test)
    if (d->enabledFlags) {                                     // 0x4ef838
        Mem_Free(d->enabledFlags);                           // 0x4ef83d
        d->enabledFlags = 0;                                   // 0x4ef845
    }
    self->vtbl = (void**)VT_MenuWidget;                        // 0x4ef850
    if (flags & 1) Mem_Free(self);                           // 0x4ef858..0x4ef860
    return self;                                               // 0x4ef863
}

MenuWidget *__attribute__((thiscall)) CMenuMultiColumnDropdownWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags) {
    MenuWidgetMultiDropdown *d = (MenuWidgetMultiDropdown*)self;
    self->vtbl = (void**)VT_MenuMultiDropWidget;               // 0x4ef876
    if (self->text) Mem_Free(self->text);                    // 0x4ef881
    Mem_Free(d->ex.listData);                                // 0x4ef88d uncond
    Mem_Free(d->secStrings);                                 // 0x4ef899 uncond
    Mem_Free(d->secPtrs);                                    // 0x4ef8a5 uncond
    self->vtbl = (void**)VT_MenuWidget;                        // 0x4ef8b3
    if (flags & 1) Mem_Free(self);                           // 0x4ef8b9..
    return self;
}

MenuWidget *__attribute__((thiscall)) CMenuSliderWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags) {
    MenuWidgetSlider *s = (MenuWidgetSlider*)self;
    self->vtbl = (void**)VT_MenuSliderWidget;                  // 0x4ef8d6
    if (self->text) Mem_Free(self->text);                    // 0x4ef8e1
    Mem_Free(s->suffix);                                     // 0x4ef8ed uncond
    self->vtbl = (void**)VT_MenuWidget;                        // 0x4ef8fb
    if (flags & 1) Mem_Free(self);                           // 0x4ef901..
    return self;
}

MenuWidget *__attribute__((thiscall)) CMenuFortSelectorWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags) {
    MenuWidgetFortSel *f = (MenuWidgetFortSel*)self;
    self->vtbl = (void**)VT_MenuFortSelWidget;                 // 0x4ef926
    if (self->text) Mem_Free(self->text);                    // 0x4ef931
    Mem_Free(f->filterExt);                                  // 0x4ef93d uncond
    self->vtbl = (void**)VT_MenuWidget;                        // 0x4ef94b
    if (flags & 1) Mem_Free(self);                           // 0x4ef951..
    return self;
}

MenuWidget *__attribute__((thiscall)) CMenuConditionalGroupWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags) {
    self->vtbl = (void**)VT_MenuCondGroupWidget;               // 0x4ef976
    if (self->text) Mem_Free(self->text);                    // 0x4ef981
    self->vtbl = (void**)VT_MenuWidget;                        // 0x4ef98d
    if (flags & 1) Mem_Free(self);                           // 0x4ef995..
    return self;
}

MenuWidget *__attribute__((thiscall)) CMenuFileListBoxWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags) {
    self->vtbl = (void**)VT_MenuFileListWidget;                // 0x4ef9b6
    if (self->text) Mem_Free(self->text);                    // 0x4ef9c1
    self->vtbl = (void**)VT_MenuWidget;                        // 0x4ef9cd
    if (flags & 1) Mem_Free(self);                           // 0x4ef9d5..
    return self;
}

// ================================================================ 0x4efa30
// Base vtbl slot 2 (+0x08) "OnClick": thiscall(int unused - [ESP+8] never read) RET 4.
// callback(self, 3) if set (0x4efa3a MOV EDX,3 / CALL EAX with ECX = self); return value
// from MOV AL,[ESI+0x11]; NEG AL; SBB EAX,EAX; AND EAX,6; DEC EAX = enabled ? 5 : -1.
int __attribute__((thiscall)) CMenuWidget_OnClickDefault(MenuWidget *self, int unused) {
    (void)unused;
    if (self->callback) mwFireCb(self, 3);
    return self->enabled ? 5 : -1;
}

// ================================================================ 0x4efa80
// Base vtbl slot 5 (+0x14): bind cb to the sibling-chain widget whose text == name.
// thiscall(const char *name, MenuWidgetCb cb) RET 8 (EBX = [ESP+0x10] = name,
// EBP = [ESP+0x14] = cb after the 4 pushes). Inline strcmp (0x4efa97..0x4efabb,
// sign-producing SBB pair) only ever tested for == 0 -> strcmp equality here.
// Returns the number of matches in the widgets AFTER self (quirk 0x4efad9 -> 0x4efaff:
// a match on the LAST widget returns 0), forwarding through the next widget's vtable
// slot 5 (0x4efadf/0x4efaf5 CALL [vtbl+0x14]).
int __attribute__((thiscall)) CMenuWidget_BindCallbackByLabelString(
    MenuWidget *self, const char *name, MenuWidgetCb cb) {
    if (self->text && strcmp(self->text, name) == 0) {
        self->callback = (void*)cb;               // 0x4efac6 stored BEFORE the NULL test
        if (cb) mwFireCb(self, 5);                // 0x4efacb..0x4efad2
        if (self->next) {
            MenuWidget *n = self->next;
            return ((Widget_Bind_t)mwVtbl(n)[5])(n, name, cb) + 1;  // 0x4efae2 INC EAX
        }
        return 0;                                 // matched but no next: 0x4efaff XOR
    }
    if (self->next) {
        MenuWidget *n = self->next;
        return ((Widget_Bind_t)mwVtbl(n)[5])(n, name, cb);          // 0x4efaf5, no +1
    }
    return 0;
}

// ================================================================ 0x4efb10
// Base vtbl slot 6 (+0x18): thiscall RET 0. Recursion goes FIRST: next widget's own
// slot 6 (0x4efb1c CALL [EAX+0x18], no stack args), then this widget's callback(self, 6)
// at 0x4efb26..0x4efb2d. Walking order of a chain is therefore tail-to-head.
void __attribute__((thiscall)) CMenuWidget_InvokeAllBoundCallbacks(MenuWidget *self) {
    if (self->next) {
        MenuWidget *n = self->next;
        ((Widget_InvokeAll_t)mwVtbl(n)[6])(n);
    }
    if (self->callback) mwFireCb(self, 6);
}

// ================================================================ 0x4efb40
// Type-11 InitFromScript (vtbl slot 1): thiscall(const uint8_t *rec) RET 4.
// +0x11 = 1 and callback(self, 2) happen BEFORE the type check (0x4efb46..0x4efb53).
// rec[0] != 0xb: ECX = 0x56c874 "Illegal Custom Element Id" -> CALL 0x4ad770 (fatal
// error + process exit; RET 0 - the POP ESI/RET 4 at 0x4efb68 is only reached if it
// ever returns) and the record is NOT parsed - kept.
void __attribute__((thiscall)) CMenuConditionalGroupWidget_InitFromScript(
    MenuWidgetCondGroup *self, const uint8_t *rec) {
    self->base.enabled = 1;                                   // 0x4efb46
    if (self->base.callback) mwFireCb(&self->base, 2);        // 0x4efb4e
    if (rec[0] != 0xb) {                                      // 0x4efb59 CMP byte,0xb
        Explore_FatalErrorExit((const char*)ADDR_CondGroupErrStr);  // 0x4efb5e/0x4efb63
        return;
    }
    CMenuConditionalGroupWidget_ParseScriptData(self, rec);   // 0x4efb6f (rebuilt hook)
}

// ================================================================ 0x4efb80
// Type-11 record parse: thiscall(const uint8_t *rec) RET 4. EDI = rec advanced past
// each consumed byte (0x4efb8b/0x4efbc0/0x4efbc1 keep it at rec+2 then rec+6).
// Links to the page widget (g_CurMenuPage +0x20, singly via +0x3c) with type 5 OR 6 and
// ctrlId byte +0x60 == rec[1]: target = &widget+0x08 (0x4efbae LEA EDX,[EAX+8] -> +0x48).
// NO NULL check on w and the loop runs until BL (0x4efbbb) - faults if no match
// (original); a later matching widget would overwrite an earlier target, kept.
void __attribute__((thiscall)) CMenuConditionalGroupWidget_ParseScriptData(
    MenuWidgetCondGroup *self, const uint8_t *rec) {
    self->base.type = rec[0];                                 // 0x4efb8c
    uint8_t id = rec[1];                                      // 0x4efb95 MOV CL,[EDI]
    uint8_t found = 0;                                        // BL (0x4efb97 XOR BL,BL)
    MenuWidget *w = g_CurMenuPage->firstWidget;               // 0x4efb99
    do {
        uint8_t t = w->type;                                  // 0x4efb9c
        if (t == 5 || t == 6) {                               // 0x4efb9f / 0x4efba4
            if (((MenuWidgetEx*)w)->ctrlId == id) {           // 0x4efba9
                self->target = (int32_t*)&w->selectedIndex;   // +0x08 dword (0x4efbb3)
                found = 1;                                    // 0x4efbb1
            }
        }
        w = w->next;                                          // 0x4efbb6
    } while (!found);
    self->targetOffset = mwReadI32(rec + 2);                   // 0x4efbbd [EDI+1], EDI=rec+1
    self->group1Count = mwReadI32(rec + 6);                    // 0x4efbc9
    self->group2Count = mwReadI32(rec + 10);                   // 0x4efbcc
    self->base.text = 0;                                      // 0x4efbd2 (NOT freed)
}

// ================================================================ 0x4efbe0
// Type-2 label widget InitFromScript (vtbl slot 1): thiscall(const uint8_t *rec) RET 4.
// Same head as 0x4efb40 (+0x11=1 at 0x4efbe8 BEFORE callback(this,2)). Record fields:
// rec[0]->type, dword rec+1->+0x14 (fontAlign), dword rec+5->+0x20 (x),
// dword rec+9->+0x24 (y), rec[13]->+0x06 (fontId). Text at rec+14:
// 0x1a marker = dynamic label from g_MenuLabelTable indexed by SIGNED byte rec[15]
// (0x4efc24 MOVSX), +0x04 = 1; else malloc(strlen+5) at 0x4efc4c (0x5230f0, NOT
// operator new) and copy strlen+1 bytes incl NUL (0x4efc6f REP MOVSD/MOVSB), +0x04 = 0.
void __attribute__((thiscall)) CMenuLabelWidget_InitFromScript(MenuWidget *self,
                                                               const uint8_t *rec) {
    self->enabled = 1;                                        // 0x4efbe8
    if (self->callback) mwFireCb(self, 2);                    // 0x4efbf0
    self->type      = rec[0];                                 // 0x4efbfd
    self->fontAlign = mwReadI32(rec + 1);                     // 0x4efc06
    self->x         = mwReadI32(rec + 5);                     // 0x4efc0e
    self->y         = mwReadI32(rec + 9);                     // 0x4efc16
    self->fontId    = rec[13];                                // 0x4efc1c
    const char *s = (const char*)rec + 14;
    if ((uint8_t)s[0] == 0x1a) {                              // 0x4efc1f
        self->text = g_MenuLabelTable[(int)(int8_t)s[1]];     // 0x4efc24..0x4efc34
        self->unk_04 = 1;                                     // not owned
        return;
    }
    uint32_t n = (uint32_t)strlen(s) + 1;                     // 0x4efc44 SCASB
    char *d = (char*)CRT_malloc(n + 4);                       // strlen+5 bytes (0x4efc48)
    self->text = d;                                           // 0x4efc5d
    memcpy(d, s, n);                                          // 0x4efc6f (incl. NUL)
    self->unk_04 = 0;                                         // 0x4efc79
}

// ================================================================ 0x4efc90
// Type-3 action button InitFromScript (vtbl slot 1): thiscall(const uint8_t *rec)
// RET 4 (0x4efd24). Record head identical to 0x4efbe0: +0x11 = 1 at 0x4efc99 BEFORE
// callback(this,2) (0x4efc96 loads +0x38, TEST/JZ 0x4efc9d), type +0x05 = rec[0],
// dword rec+1 -> +0x14, dword rec+5 -> +0x20, dword rec+9 -> +0x24, rec[13] -> +0x06
// (EBX walks the record sequentially 0x4efcac..0x4efccf). Text at rec+14 has NO 0x1a
// branch: always SCASB strlen (0x4efcd7, NOT ECX = strlen+1, saved to [ESP+0x14] at
// 0x4efcdb), malloc(strlen+5) via 0x5230f0 (0x4efcdf ADD ECX,4 / 0x4efce3 CALL), copy
// strlen+1 bytes incl NUL (REP MOVSD+MOVSB 0x4efd06/0x4efd13). +0x04 is NEVER written.
// Then ADD EBX,saved (0x4efd11) -> p = s+strlen+1: dword [p] -> +0x64 returnCode
// (0x4efd15/0x4efd18), byte [p+4] -> +0x60 ctrlId (0x4efd1b/0x4efd1e).
void __attribute__((thiscall)) CMenuActionWidget_InitFromScript(MenuWidgetAction *self,
                                                                const uint8_t *rec) {
    MenuWidget *b = &self->ex.base;
    b->enabled  = 1;                                          // 0x4efc99
    if (b->callback) mwFireCb(b, 2);                          // 0x4efca1
    b->type      = rec[0];                                    // 0x4efcaf
    b->fontAlign = mwReadI32(rec + 1);                        // 0x4efcb7
    b->x         = mwReadI32(rec + 5);                        // 0x4efcbf
    b->y         = mwReadI32(rec + 9);                        // 0x4efcc7
    b->fontId    = rec[13];                                   // 0x4efccf
    const char *s = (const char*)rec + 14;
    uint32_t n = (uint32_t)strlen(s) + 1;                     // 0x4efcd7..0x4efcd9
    char *d = (char*)CRT_malloc(n + 4);                       // strlen+5 bytes (0x4efce3)
    b->text = d;                                              // 0x4efcf4
    memcpy(d, s, n);                                          // incl. NUL
    const uint8_t *p = (const uint8_t*)s + n;                 // 0x4efd11 ADD EBX,strlen+1
    self->returnCode = mwReadI32(p);                          // +0x64 (0x4efd18)
    self->ex.ctrlId = p[4];                                   // +0x60 (0x4efd1e)
}

// ---------------------------------------------------------------- hooks
// 5-byte signatures are the first 5 bytes of decomp/strat_all.asm at each VA, read in
// sessions 59/60 (0x4eca30 53 56 8B F1 33; 0x4ecb20 8B C1 56 8B 74; 0x4eef20 56 8B F1
// 57 8B; 0x4ef300 83 EC 24 53 55; ...). Groups with identical prefixes (0x4edbe0/
// 0x4ee300, 0x4ed770/0x4eef20, and EIGHT hooks sharing "568bf18b46": 0x4ef790, 0x4ef7d0,
// 0x4ef810, 0x4ef870, 0x4ef8d0, 0x4ef920, 0x4ef970, 0x4ef9b0, 0x4efa30, 0x4efb40 share
// it) are disambiguated by the VA the patch is at.
RE_REPLACE_SIG(0x004eca30, CMenuDropdownPopup_Dtor, "menu", "53568bf133");
RE_REPLACE_SIG(0x004ecb20, CMenuDropdownPopup_SetItemEnabledFlags, "menu", "8bc1568b74");
RE_REPLACE_SIG(0x004ed770, CMenuDropdownPopup_ExecuteRenderCommands, "menu", "568bf1578b");
RE_REPLACE_SIG(0x004edbe0, CMenuTextInputPopup_ScalarDeletingDtor, "menu", "568bf15733");
RE_REPLACE_SIG(0x004ee300, CMenuConfirmPopup_ScalarDeletingDtor, "menu", "568bf15733");
RE_REPLACE_SIG(0x004eef20, CMenuConfirmPopup_ExecuteRenderCommands, "menu", "568bf1578b");
RE_REPLACE_SIG(0x004ef250, Menu_LoadBinaryResourceFile, "menu", "81ec040100");
RE_REPLACE_SIG(0x004ef300, MenuScript_ParseMenuPagesAndWidgets, "menu", "83ec245355");
RE_REPLACE_SIG(0x004ef530, CMenuWidget_Construct, "menu", "8bc133c9c7");
RE_REPLACE_SIG(0x004ef570, MenuScript_CreateWidgetByType, "menu", "515356578b");
RE_REPLACE_SIG(0x004ef790, CMenuActionWidget_ScalarDeletingDtor, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004ef7d0, CMenuPageLinkWidget_ScalarDeletingDtor, "menu", "568bf18b46");
// ---- part 2 (session 60) ----
RE_REPLACE_SIG(0x004ef810, CMenuDropdownWidget_ScalarDeletingDtor, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004ef870, CMenuMultiColumnDropdownWidget_ScalarDeletingDtor, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004ef8d0, CMenuSliderWidget_ScalarDeletingDtor, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004ef920, CMenuFortSelectorWidget_ScalarDeletingDtor, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004ef970, CMenuConditionalGroupWidget_ScalarDeletingDtor, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004ef9b0, CMenuFileListBoxWidget_ScalarDeletingDtor, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004efa30, CMenuWidget_OnClickDefault, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004efa80, CMenuWidget_BindCallbackByLabelString, "menu", "5355568b6c");
RE_REPLACE_SIG(0x004efb10, CMenuWidget_InvokeAllBoundCallbacks, "menu", "568bf18b4e");
RE_REPLACE_SIG(0x004efb40, CMenuConditionalGroupWidget_InitFromScript, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004efb80, CMenuConditionalGroupWidget_ParseScriptData, "menu", "5356578b7c");
RE_REPLACE_SIG(0x004efbe0, CMenuLabelWidget_InitFromScript, "menu", "558be95657");
// ---- part 3 (session 61) ----
RE_REPLACE_SIG(0x004efc90, CMenuActionWidget_InitFromScript, "menu", "53558be956");

// ================================================================ I23 part 1 (session 62)
// M038_reply chunk 1, 12 of 25: the six widget InitFromScript handlers
// 0x4efd30..0x4f02c0, the text renderers 0x4f0360/0x4f08f0, the slot-3 renders
// 0x4f0a90/0x4f0ce0 and the OnClick handlers 0x4f1110/0x4f1510. Every statement
// re-read from decomp/strat_all.asm THIS session (fnctx + raw asm slices, quoted in
// RE_NOTES.md). builds, not run in game.
//
// Bug-compatible behaviours kept exactly as in the original asm (flagged at the sites):
//  - no malloc NULL checks anywhere in the Init handlers.
//  - 0x4f00e0: ctrlId is read one byte PAST the suffix string because 0x4f0194
//    overwrote the saved title length with the suffix length before 0x4f01c7 uses it.
//  - 0x4f0200: filterExt = malloc(6) + strcpy of the whole rec+14 string (overflow),
//    and the record cursor advances a FIXED 4 from rec+14 regardless of that string.
//  - 0x4eff10: the secondary-string scan/copy runs a fixed 3-read pattern that
//    swallows one extra NUL per string; the scan start jumps sec_src += itemCnt*4 + 1
//    (0x4f0048..0x4f0052 LEA quirk); the empty-first-string case does not return.
//  - 0x4f0360: align 4 copies the WHOLE remaining line (spaces included, until the
//    NUL) as one word and wraps if it does not fit; the word terminator lands at
//    word[edi] (0x4f07c5 computes [ESP+EDI+0x24] AFTER the PUSH EAX at 0x4f07c4, so
//    it hits the buffer start + edi - the earlier "edi+4 quirk" note was a push
//    miscount, corrected this session); the illegal-align case fatal-exits then
//    falls through to the tail.
//  - 0x4f08f0: "," / " " / "and " are strcpy'd into the widget's live text buffer.

// Resolution-scale helper, the x87 sequence of 0x4f0360 (FILD v; FILD size; FMUL mem;
// FXCH; FMULP; CALL 0x5283d0), verbatim at 0x4f04a0/0x4f05c9. Gate g_GameMode_5ba2dc == 8;
// size pair = g_CurrentMode_5fe354 (0x5fe354) when g_unk_5fe364 != 0, else 0x5749a8/0x5749ac.
static inline int32_t mwScaleX(int32_t v) {
    if (g_GameMode_5ba2dc != 8) return v;
    int32_t w = g_unk_5fe364 ? (int32_t)g_CurrentMode_5fe354.width
                             : g_ViewportWidth_5749a8;
    if (w < 640)
        return Comp_Ftol((long double)v * ((long double)w * (long double)FLT_INV640_53d830));
    if (w > 640)                                    // ADD -0x280 / SAR 1 at 0x4f0530
        return v + ((w - 640) >> 1);
    return v;                                       // == 640: unchanged
}
static inline int32_t mwScaleY(int32_t v) {
    if (g_GameMode_5ba2dc != 8) return v;
    int32_t h = g_unk_5fe364 ? (int32_t)g_CurrentMode_5fe354.height
                             : g_ViewportHeight;
    if (h < 480)                                    // FSUB [0x53d838] = -0.5 => +0.5 bias
        return Comp_Ftol((long double)v * ((long double)h * (long double)FLT_INV480_53d834)
                         - (long double)FLT_MHALF_53d838);
    if (h > 480)                                    // const -0x1e0
        return v + ((h - 480) >> 1);
    return v;
}

// ================================================================ 0x4efd30
// Type-4 page-link InitFromScript (vtbl slot 1): thiscall(const uint8_t *rec) RET 4.
// Head as 0x4efbe0: +0x11 = 1 then guarded callback(this,2). rec[0]->type, dwords
// rec+1/5/9 -> fontAlign/x/y, rec[13]->fontId. SIGNED rec[14] (load 0x4efd70,
// TEST 0x4efd72 / JGE 0x4efd77, no MOVSX): negative -> ex.ctrlId (BYTE) = -rec[14]
// (NEG AL 0x4efd79), returnCode +0x64 = 0 (0x4efd7e); else ctrlId = rec[14]
// (0x4efd84) and returnCode = rec[14] (pre-stored at 0x4efd74). Label at rec+15, NO 0x1a branch: malloc(strlen+5)
// (NOT + ADD 4, CALL 0x5230f0 at 0x4efd9b), copy strlen+1 incl NUL
// (0x4efdbb..0x4efdc5); then targetPage +0x65 = [ECX+EBX] with ECX = saved strlen+1
// reloaded at 0x4efdcb -> the record byte right AFTER the label NUL (read through
// the terminator - kept).
void __attribute__((thiscall)) CMenuPageLinkWidget_InitFromScript(
    MenuWidgetPageLink *self, const uint8_t *rec) {
    MenuWidget *b = &self->ex.base;
    b->enabled = 1;                                        // 0x4efd39
    if (b->callback) mwFireCb(b, 2);                       // 0x4efd36..0x4efd46 (MOV EDX,2 0x4efd41)
    b->type      = rec[0];                                 // 0x4efd4f
    b->fontAlign = mwReadI32(rec + 1);                     // 0x4efd57
    b->x         = mwReadI32(rec + 5);                     // 0x4efd5f
    b->y         = mwReadI32(rec + 9);                     // 0x4efd67
    b->fontId    = rec[13];                                // 0x4efd6d
    int8_t rc = (int8_t)rec[14];                           // 0x4efd70 MOV AL (signed TEST/JGE, no MOVSX)
    if (rc < 0) { self->ex.ctrlId = (uint8_t)(-rc); self->returnCode = 0; }
    else        { self->ex.ctrlId = (uint8_t)rc;     self->returnCode = rc; }
    const char *s = (const char*)rec + 15;
    uint32_t n = (uint32_t)strlen(s) + 1;                  // SCASB
    b->text = (char*)CRT_malloc(n + 4);                    // 0x5230f0, no NULL check
    memcpy(b->text, s, n);                                 // REP MOVSD/MOVSB, incl NUL
    self->targetPage = (int8_t)s[n];                       // byte after the label NUL
}

// ================================================================ 0x4efde0
// Type-5 dropdown InitFromScript (vtbl slot 1): thiscall(const uint8_t *rec) RET 4.
// Standard header first: type +0x05 = rec[0], fontAlign/x/y = dwords rec+1/5/9,
// fontId +0x06 = rec[13] (0x4efe05..0x4efe23). selectedIndex +0x08 =
// (int16)(int8)rec[14] (MOVSX 0x4efe26), ctrlId +0x60 = rec[15] (0x4efe34), itemCnt
// +0x5b = rec[16] (0x4efe3c). enabledFlags +0x64 = Mem_Alloc(itemCnt) (PUSH EDX =
// DL=cnt, CALL 0x523420 at 0x4efe42, NO NULL check); the scan loop
// (0x4efe56..0x4efe7f) over the item strings at rec+17 sets every flags byte to 1
// (0x4efe72), tracks total = sum(strlen+1) (ADD ESI,ECX 0x4efe6e) and maxlen
// (signed CMP/JLE 0x4efe63/65). text +0x0c = malloc(maxlen+4) (0x4efe85/89); listData
// +0x5c = malloc(total+1) (PUSH ESI=total+1 at 0x4efe91/96) holds the strings copied
// back-to-back NUL-separated (plus one extra trailing NUL: [EDX]=AL at 0x4eff07); the
// item whose index (ECX loop counter) == MOVSX word +0x08 is copied into text
// (0x4efeb1..0x4efed9). Empty first string: TEST at 0x4efea5, JZ 0x4efeaf -> the
// trailing store listData[0] = 0 and RETURN.
void __attribute__((thiscall)) CMenuDropdownWidget_InitFromScript(
    MenuWidgetDropdown *self, const uint8_t *rec) {
    MenuWidget *b = &self->ex.base;
    b->enabled = 1;
    if (b->callback) mwFireCb(b, 2);
    b->type      = rec[0];                                 // 0x4efe05
    b->fontAlign = mwReadI32(rec + 1);                     // 0x4efe0d
    b->x         = mwReadI32(rec + 5);                     // 0x4efe15
    b->y         = mwReadI32(rec + 9);                     // 0x4efe1d
    b->fontId    = rec[13];                                // 0x4efe23
    b->selectedIndex = (int16_t)(int8_t)rec[14];
    self->ex.ctrlId  = rec[15];
    uint8_t cnt = self->ex.itemCnt = rec[16];
    uint8_t *flags = (uint8_t*)Mem_Alloc(cnt);           // 0x4efe42 CALL 0x523420
    self->enabledFlags = flags;
    const char *p = (const char*)rec + 17;
    uint32_t total = 0;
    int32_t maxlen = 0;                                    // [ESP+0x14], dword, signed compare
    for (uint8_t i = 0; i < cnt; i++) {                    // 0x4efe65..0x4efecf
        uint32_t n = (uint32_t)strlen(p) + 1;              // SCASB NOT (0x4efe56..0x4efe61)
        if ((int32_t)n > maxlen) maxlen = (int32_t)n;      // 0x4efe63 CMP ECX,EAX / 0x4efe65 JLE:
                                                           // SIGNED (review row M144-37: a strlen+1
                                                           // with bit31 set does NOT update maxlen
                                                           // in 1998; the old comment cited an
                                                           // unsigned CMP/JBE at 0x4efeae, which is
                                                           // the empty-first-string TEST/JZ site)
        total += n;                                        // ADD ESI,ECX 0x4efe6e (dword, unsigned)
        flags[i] = 1;                                      // MOV byte,1 at 0x4efe72
        p += n;
    }
    b->text = (char*)CRT_malloc((size_t)(maxlen + 4));     // 0x4efe85 ADD EDX,4 / CALL 0x5230f0
    char *opts = (char*)CRT_malloc(total + 1);
    self->ex.listData = opts;
    const char *src = (const char*)rec + 17;
    if (*src == 0) { opts[0] = 0; return; }                // 0x4efe4b CMP byte,0
    char *dst = opts;
    for (int idx = 0;; idx++) {
        if (idx == (int)b->selectedIndex) strcpy(b->text, src);
        while ((*dst = *src) != 0) { dst++; src++; }
        dst++; src++;
        if (*src == 0) break;
    }
    *dst = 0;                                              // 0x4fef05 trailing NUL
}

// ================================================================ 0x4eff10
// Type-6 multi-column dropdown InitFromScript (vtbl slot 1): thiscall(rec) RET 4.
// Standard header first (0x4eff31..0x4eff4f). selectedIndex +0x08 = MOVSX rec[14]
// (0x4eff52); ctrlId +0x60 = rec[15]; dword_64/68 (+0x64/+0x68) = dwords
// rec+0x10/0x14 (0x4eff66/6e); dword_6c (+0x6c) = dword(rec+0x18) + dword_64
// (0x4eff73-7d); dword_70 (+0x70) = dword(rec+0x1c) + dword_68 (0x4eff80-89, the
// MOV ECX,[EBX-4] reloads the just-read dword); byte_74 = rec[0x20] (0x4eff8c);
// itemCnt = rec[0x21]; item strings at rec+0x22. Main strings scanned/copied exactly
// like 0x4efde0 (no enabledFlags, signed CMP/JLE max at 0x4effb2/74), EXCEPT the
// empty-first-string case (TEST 0x4effe8 / JZ 0x4efff2 -> 0x4f0045) does NOT return:
// the shared [EDX] = AL store at 0x4f0049 (AL = the NUL) still runs, EDX/EBX not
// advanced, and control then falls into the right-column code.
// Right column: sec_ptr = src_end + itemCnt*4 + 1 (XOR ECX at 0x4f0047, CL = itemCnt,
// LEA EBX,[EBX+ECX*4+1] at 0x4f0050 - with src_end NOT advanced in the empty case).
// Scan 0x4f005c..0x4f0077 runs off a COPY of EBX (MOV EAX,EBX 0x4f0056) and EBX is
// then re-read UNMOVED by the copy loop 0x4f00a5..0x4f00d2 (MOV AL,[EBX] 0x4f00ab;
// A921e: the reply advanced the same q in both loops -> OOB reads, fixed by q=sec_src
// before the copy loop). Both loops are the same 2-step pattern loading [ptr+1] and
// counting/advancing: an empty item is a single NUL (JZ -> LAB_004f0074); inside a
// non-empty item a NONZERO load at either step jumps back (LAB_004f0062 / JNZ
// 0x4f0062, 0x4f0072), so only a double NUL ends the item; at that end LAB_004f0074
// also counts and consumes ONE more byte, i.e. per double-NUL-separated item the
// scan consumes run+2 and total2 = run+2, one byte MORE per item than the copy
// stores (copy stores run + the byte at the 2nd NUL = its terminator via the shared
// LAB_004f00c4, 0x4f00c4-0x4f00c7).
// secStrings +0x78 = malloc(total2) (CALL 0x4f007a), secPtrs +0x7c = malloc(cnt*4)
// (SHL 2, CALL 0x4f008e); the copy loop is skipped when cnt == 0 (TEST 0x4f00a1 /
// JBE 0x4f00a3 -> 0x4f00d4), but both mallocs happen regardless.
// RE_SELFTEST_SKIP(0x004eff10): (136j s427) unconditional CRT malloc
// 0x005230f0 at 0x004effcc (maxlen+4) and 0x004effd9 (total+1) on EVERY
// input, plus 0x004f007d/0x004f008e; malloc returns different pointers on
// the two sides, so no differential fixture exists (free-NULL is fine per
// session 426; allocation is not).
void __attribute__((thiscall)) CMenuMultiColumnDropdownWidget_InitFromScript(
    MenuWidgetMultiDropdown *self, const uint8_t *rec) {
    MenuWidget *b = &self->ex.base;
    b->enabled = 1;
    if (b->callback) mwFireCb(b, 2);
    b->type      = rec[0];                                 // 0x4eff31
    b->fontAlign = mwReadI32(rec + 1);                     // 0x4eff39
    b->x         = mwReadI32(rec + 5);                     // 0x4eff41
    b->y         = mwReadI32(rec + 9);                     // 0x4eff49
    b->fontId    = rec[13];                                // 0x4eff4f
    b->selectedIndex = (int16_t)(int8_t)rec[14];
    self->ex.ctrlId  = rec[15];
    self->dword_64   = mwReadI32(rec + 0x10);
    self->dword_68   = mwReadI32(rec + 0x14);
    self->dword_6c   = mwReadI32(rec + 0x18) + self->dword_64;
    self->dword_70   = mwReadI32(rec + 0x1c) + self->dword_68;
    self->byte_74    = rec[0x20];
    uint8_t cnt = self->ex.itemCnt = rec[0x21];
    const char *p = (const char*)rec + 0x22;
    uint32_t total = 0, maxlen = 0;
    for (uint8_t i = 0; i < cnt; i++) {
        uint32_t n = (uint32_t)strlen(p) + 1;
        if (n > maxlen) maxlen = n;
        total += n;
        p += n;
    }
    b->text = (char*)CRT_malloc(maxlen + 4);
    char *opts = (char*)CRT_malloc(total + 1);
    self->ex.listData = opts;
    const char *src = (const char*)rec + 0x22;
    char *dst = opts;
    if (*src == 0) {
        opts[0] = 0;                                       // 0x4efff2 JZ -> 0x4f0045, NO return
    } else {
        for (int idx = 0;; idx++) {
            if (idx == (int)b->selectedIndex) strcpy(b->text, src);
            while ((*dst = *src) != 0) { dst++; src++; }
            dst++; src++;
            if (*src == 0) break;
        }
    }
    *dst = 0;                                              // 0x4f0049 [EDX]=AL; EBX/EDX unmoved
    const char *sec_src = src + (uint32_t)cnt * 4 + 1;     // 0x4f0050 LEA quirk (EBX)
    const char *q = sec_src;                               // 0x4f0056 MOV EAX,EBX
    uint32_t total2 = 0;                                   // XOR EDX 0x4f004e
    for (uint8_t i = 0; i < cnt; i++) {                    // 0x4f005c..0x4f0077 (ESI cnt)
        if (*q == 0) { total2++; q++; continue; }          // LAB_004f005c TEST CL / JZ LAB_004f0074
        for (;;) {                                         // LAB_004f0062: load q[1], count, advance
            uint8_t c2 = q[1]; total2++; q++;
            if (c2) continue;
            c2 = q[1]; total2++; q++;                      // 0x4f006b
            if (c2) continue;                              // JNZ 0x4f0062 restarts the 2-step
            total2++; q++; break;                          // LAB_004f0074 (byte after the 2nd NUL)
        }
    }
    char *sec = (char*)CRT_malloc(total2);                 // 0x4f007d
    self->secStrings = sec;
    char **sp = (char**)CRT_malloc((uint32_t)cnt * 4);     // 0x4f008b
    self->secPtrs = sp;
    if (cnt) {                                             // 0x4f0083 TEST/JZ
        dst = sec;                                         // ECX = write cursor
        q = sec_src;                                       // A921e: copy loop reads the UNMOVED
                                                           // EBX (MOV AL,[EBX] 0x4f00ab), not the
                                                           // scan cursor EAX
        for (uint8_t i = 0; i < cnt; i++) {                // 0x4f00a5..0x4f00d2
            sp[i] = dst;
            char c = *q;
            if (!c) { *dst++ = 0; q++; continue; }         // LAB_004f00c4 (empty item)
            for (;;) {                                     // LAB_004f00b1
                *dst++ = c;
                c = q[1]; q++;
                if (c) continue;
                c = q[1]; q++;
                if (c) continue;
                *dst++ = *q; q++;
                break;
            }
        }
    }
}

// ================================================================ 0x4f00e0
// Type-7 slider InitFromScript (vtbl slot 1): thiscall(rec) RET 4. Standard header
// first (0x4f0100..0x4f0122). unk_59 +0x59 = rec[14]; byte_64 +0x64 = rec[15] = max
// label length, RAISED to strlen(title)+1 when bigger (saved length at [ESP+0x14],
// CMP ECX,DL 0x4f0143 / JLE 0x4f0149, BYTE store CL 0x4f014b); title at rec+16.
// text +0x0c = malloc((uint8)byte_64 + 4) (0x4f0150..0x4f0157) then memcpy of
// strlen(title)+1 bytes (second SCASB 0x4f016b..0x4f0183). Suffix = title +
// (strlen(title)+1) (ADD EBP,[ESP+0x14] 0x4f0189): malloc(suffixLen+1) (PUSH ECX
// 0x4f0194, CALL 0x4f0199) + copy into +0x68 (0x4f01aa..0x4f01c5). QUIRK: the
// PUSH ECX / MOV [ESP+0x18],ECX at 0x4f0194/0x4f0195 overwrote the saved TITLE
// length with the SUFFIX length, so 0x4f01c7 reloads ECX = suffixLen and 0x4f01ce
// reads ctrlId = byte at sfx + suffixLen (one past the suffix's NUL) instead of
// after the title. Finally text (SCASB strlen+1 at 0x4f01d7) is copied into the
// static label buffer g_MenuStringBuffer 0x5bd820 (MOV EDI 0x4f01e1, copy to 0x4f01f0).
// RE_SELFTEST_SKIP(0x004f00e0): (136j s427) unconditional CRT malloc
// 0x005230f0 at 0x004f0157 (PUSH EAX = byte_64+4 at 0x004f0156) and
// 0x004f0199 (suffix length at 0x004f0194); tail also writes the static
// label buffer 0x005bd820 (MOV EDI,0x5bd820 at 0x004f01e1).
void __attribute__((thiscall)) CMenuSliderWidget_InitFromScript(
    MenuWidgetSlider *self, const uint8_t *rec) {
    MenuWidget *b = &self->ex.base;
    b->enabled = 1;
    if (b->callback) mwFireCb(b, 2);
    b->type      = rec[0];                                 // 0x4f0100
    b->fontAlign = mwReadI32(rec + 1);                     // 0x4f0109
    b->x         = mwReadI32(rec + 5);                     // 0x4f0112
    b->y         = mwReadI32(rec + 9);                     // 0x4f011b
    b->fontId    = rec[13];                                // 0x4f0122
    self->ex.unk_59 = rec[14];
    self->byte_64   = rec[15];
    const char *title = (const char*)rec + 16;
    uint32_t l1 = (uint32_t)strlen(title) + 1;
    if (l1 > (uint32_t)(uint8_t)self->byte_64)             // 0x4f013f CMP/JLE
        self->byte_64 = (uint8_t)l1;
    b->text = (char*)CRT_malloc((uint8_t)self->byte_64 + 4);
    memcpy(b->text, title, l1);
    const char *sfx = title + l1;
    uint32_t l2 = (uint32_t)strlen(sfx) + 1;
    self->suffix = (char*)CRT_malloc(l2);
    memcpy(self->suffix, sfx, l2);
    self->ex.ctrlId = (uint8_t)sfx[l2];                    // 0x4f01c7 (0x4f0194 quirk)
    memcpy(g_MenuStringBuffer, b->text, strlen(b->text) + 1);
}

// ================================================================ 0x4f0200
// Type-10 fort selector InitFromScript (vtbl slot 1): thiscall(rec) RET 4
// (prologue 53 8B D9 55 56). Head: callback load 0x4f0205, +0x11 = 1 at 0x4f020b,
// CALL EAX 0x4f0216. Standard header 0x4f0222..0x4f0244. filterExt +0x6c = malloc(6)
// (PUSH 6 at 0x4f021c BEFORE the header reads, CALL 0x5230f0 at 0x4f0247, store
// 0x4f0258) + strcpy of the record string at rec+14 (SCASB+copy 0x4f024e..0x4f027b -
// longer strings overflow the 6-byte block, kept). The cursor then advances rec+14 +
// 4 UNCONDITIONALLY (ADD EBP,0x4 at 0x4f0261, NOT strlen+1): unk_68 = byte rec[0x12]
// (store 0x4f0280), unk_70 = byte rec[0x13] (store 0x4f0296). selectedIndex +0x08 = 0
// via MOV word [+8],AX 0x4f0289 with EAX zeroed at 0x4f0276, dword_174 +0x174 = 0
// (0x4f028d), rectX +0x28 = x (0x4f0299), rectY +0x2c = y (0x4f029c), and text +0x0c =
// malloc(0x105) (PUSH 0x105 0x4f026a, CALL 0x4f029f) is left UNFILLED; the dtor frees
// it.
// RE_SELFTEST_SKIP(0x004f0200): (136j s427) unconditional CRT malloc
// 0x005230f0 at 0x004f0247 (PUSH 6 at 0x004f021c) and 0x004f029f
// (PUSH 0x105 at 0x004f026a).
void __attribute__((thiscall)) CMenuFortSelectorWidget_InitFromScript(
    MenuWidgetFortSel *self, const uint8_t *rec) {
    MenuWidget *b = &self->ex.base;
    b->enabled = 1;
    if (b->callback) mwFireCb(b, 2);
    b->type      = rec[0];                                 // 0x4f0222
    b->fontAlign = mwReadI32(rec + 1);                     // 0x4f022b
    b->x         = mwReadI32(rec + 5);                     // 0x4f0234
    b->y         = mwReadI32(rec + 9);                     // 0x4f023d
    b->fontId    = rec[13];                                // 0x4f0244
    self->filterExt = (char*)CRT_malloc(6);
    strcpy(self->filterExt, (const char*)rec + 14);
    self->unk_68 = rec[0x12];                              // = (rec+14)+4, quirk
    self->unk_70 = rec[0x13];
    b->selectedIndex = 0;
    self->fortList = 0;
    b->rectX = b->x;
    b->rectY = b->y;
    b->text = (char*)CRT_malloc(0x105);                    // never filled
}

// ================================================================ 0x4f02c0
// Type-12 file list box InitFromScript (vtbl slot 1): thiscall(rec) RET 4.
// Prologue 56 8B F1 57 33 FF (push ESI; ESI = this; push EDI; EDI = 0 used as the
// zero source in the tail). +0x11 = 1 at 0x4f02c6, guarded callback(this,2)
// (MOV EDX,[+0x38] / CMP EDI / JZ with EDX=2), type +0x05 = rec[0] (0x4f02de),
// boxType +0x54 = dword rec+1 (0x4f02e6) - NO standard fontAlign/x/y header here.
// +0x7c = 0 stored between the compare and the branch (0x4f02ec). Unsigned CMP 5 /
// JA (0x4f02e9 / 0x4f02ef; jump table 0x4f0340 - all six entries 0x4f02f8, verified
// with a Ghidra memory read this session): boxType <= 5 presets renderedWidth +0x30
// = 300 (0x4f02fd), x = rectX +0x20/+0x28 = 100 (0x4f0304/307), renderedHeight +0x34
// = 250 (0x4f030f), y = rectY +0x24/+0x2c = 150 (0x4f0316/319); boxType > 5 skips to
// the tail. Tail: +0x84 = 0, +0x60 = 0, selIndex +0x64 = -3, +0x80 = 0, and
// RE_GLOBAL(dword,0x5bc200) = 0 (0x4f0332 MOV [0x5bc200],EDI).
void __attribute__((thiscall)) CMenuFileListBoxWidget_InitFromScript(
    MenuWidgetFileListBox *self, const uint8_t *rec) {
    MenuWidget *b = &self->base;
    b->enabled = 1;
    if (b->callback) mwFireCb(b, 2);
    b->type = rec[0];
    self->boxType = mwReadI32(rec + 1);
    self->entries = NULL;                                  // +0x7c (0x4f02ec, before the JA)
    if ((uint32_t)self->boxType <= 5) {                    // 0x4f02e9 CMP / 0x4f02ef JA
        b->renderedWidth  = 300;
        b->x = b->rectX = 100;
        b->renderedHeight = 250;
        b->y = b->rectY = 150;
    }
    self->filenameWidget = NULL;                           // +0x84
    self->scrollOffset   = 0;                              // +0x60
    self->selIndex = -3;
    self->selectedEntry  = NULL;                           // +0x80
    g_unk_5bc200   = 0;
}

// ================================================================ 0x4f0360
// Label/text renderer (SUB ESP,0x90, prologue sig 81ec90000000): thiscall(MenuWidget*,
// uint32_t color) RET 4 (0x4f08ca c20400; colour at frame ESP+0xa4, verified via the
// [ESP+0xb0] reads after 3 pushes at 0x4f0788/0x4f0848). Layout numbers pass through
// mwScaleX/mwScaleY (res-scale helpers above).
//  - text = self+0x0c (ESI); leading '|' bytes each add MOVSX(currentFont +0x08 ->
//    +0x12 WORD lineHeight) + lineSpacing +0x1c to cursorY (+0x3314) and reset
//    cursorX (+0x3310) to `left` (the '|' loop ends before the switch at 0x4f046d).
//  - left  = scale(page->unk_04 + marginLeft) stored ESP+0x10, right = scale(
//    page->unk_0c + page->unk_04 - marginLeft) stored ESP+0x18 (ADD ESI,EBP /
//    SUB ESI,EDI at 0x4f03d5..0x4f03dc before the right-hand scale).
//  - fontAlign +0x14 jump table 0x4f08d0 (asm read this session): 0x4f0480, 0x4f0520,
//    0x4f0619, 0x4f070e, 0x4f070e: 0 draw at scaled x/y; 1 right-align (scaled x -
//    width, SUB 0x4f0587, clamp store 0 at 0x4f058e); 2 centre (SAR EDI,1 + SUB at
//    0x4f0680-82, XOR EDI 0x4f0688); 3 word-wrap (draw space runs, then per-word
//    wrap); 4 = same 0x4f070e block but the align-3 branches at 0x4f072c-0x4f0732
//    (SUB 3 / DEC) fall through to 0x4f0738: the copy loop 0x4f073c copies the WHOLE
//    remaining line until the NUL and the space-run drawing is skipped; >4 or
//    negative (CMP EAX,4 / JA 0x4f0867, unsigned so negatives bail too):
//    sprintf "Illegal font alignment value %d" into g_SoundErrBuf (0x5b7e58),
//    Explore_FatalErrorExit, and FALL THROUGH to the tail (no return in the asm).
//  - DrawTextLine 0x4ffc10 sites here pass the COLOR in the 2nd arg slot (the
//    surfOrColor slot, pushed 5th: PUSH 0/0/y/x/color/text), see the
//    menu_widgets.h typedef note; slots 5/6 are 0 at every site.
//  - tail (0x4f0884): renderedWidth +0x30 = (cursorY > rectY +0x2c) ? right - rectX
//    +0x28 (0x4f0897-9e) : GetStringWidth(self+0x0c) (0x4f08a2-0x4f08a6, 0x500550
//    RET 4); renderedHeight +0x34 = GetStringMaxHeight(self+0x0c) (0x4f08b8, 0x5005d0
//    RET 4 - max over glyphs of fontTable[+0x10]+[+0x18]).
// RE_SELFTEST_SKIP(0x004f0360): (136j s427) every align arm 0..4 runs the
// font manager through [0x005b7e50]: CFontManager_GetStringWidth 0x00500550
// at 0x004f0527/0x004f0620/0x004f07ca and the tail 0x004f08a6,
// CFontManager_DrawTextLine 0x004ffc10 at 0x004f060f/0x004f0704/0x004f0796/
// 0x004f0856, CFontManager_GetStringMaxHeight 0x005005d0 at 0x004f08b8;
// fontAlign > 4 reaches the fatal chain (sprintf 0x00528320 at 0x004f0872,
// then Explore_FatalErrorExit 0x004ad770 at 0x004f087f). The fake font
// manager + text surface fixture is the open Q59 blocker.
void __attribute__((thiscall)) CMenuWidget_RenderAlignedText(MenuWidget *self,
                                                             uint32_t color) {
    CFontManager *fm = (CFontManager *)g_pFontManager_5b7e50;
    MenuPage *page = (MenuPage*)self->page;
    int32_t left  = mwScaleX(page->unk_04 + self->marginLeft);
    int32_t right = mwScaleX(page->unk_0c + page->unk_04 - self->marginLeft);
    const char *t = self->text;
    while (*t == '|') {                                    // 0x4f03a8..0x4f03f0
        fm->cursorY += (int32_t)fm->currentFont->lineHeight + self->lineSpacing;
        fm->cursorX = left;
        t++;
    }
    static const char spaceStr[2] = { ' ', 0 };            // 0x541314 " "
    switch (self->fontAlign) {
    case 0:
        self->rectX = mwScaleX(self->x);
        self->rectY = mwScaleY(self->y);
        CFontManager_DrawTextLine(fm, t, (void*)(uintptr_t)color,
                                  self->rectX, self->rectY, 0, 0);
        break;
    case 1: {
        int32_t w = CFontManager_GetStringWidth(fm, t);
        self->rectX = mwScaleX(self->x) - w;               // 0x4f0587 SUB EAX,EDI
        if (self->rectX < 0) self->rectX = 0;              // 0x4f058a JNS / store 0 0x4f058e
        self->rectY = mwScaleY(self->y);
        CFontManager_DrawTextLine(fm, t, (void*)(uintptr_t)color,
                                  self->rectX, self->rectY, 0, 0);
        break;
    }
    case 2: {
        int32_t w = CFontManager_GetStringWidth(fm, t);
        self->rectX = mwScaleX(self->x) - (w >> 1);        // 0x4f0680 SAR EDI,1 / 0x4f0682 SUB
        if (self->rectX < 0) self->rectX = 0;              // 0x4f0686 JNS / XOR EDI 0x4f0688
        self->rectY = mwScaleY(self->y);
        CFontManager_DrawTextLine(fm, t, (void*)(uintptr_t)color,
                                  self->rectX, self->rectY, 0, 0);
        break;
    }
    case 3: case 4: {                                      // both table entries -> 0x4f070e
        char al = *t;
        if (!al) break;                                    // 0x4f071f JZ -> tail
        char word[0x84];                                   // stack buffer at frame ESP+0x20
        int firstWord = 1;                                 // EBP
        for (;;) {                                         // 0x4f0727 loop head
            uint32_t edi = 0;
            int32_t a = self->fontAlign;                   // re-read at 0x4f0727
            if (a == 3) {
                if (al == ' ') {                           // 0x4f074b
                    for (;;) {                             // space run, one Draw each
                        if (firstWord) {
                            self->rectX = fm->cursorX;     // 0x4f0759/0x4f0768
                            self->rectY = fm->cursorY;
                        }
                        firstWord = 0;                     // 0x4f0777 XOR EBP
                        CFontManager_DrawTextLine(fm, spaceStr,
                            (void*)(uintptr_t)color, fm->cursorX, fm->cursorY, 0, 0);
                        al = t[1]; t++;                    // 0x4f079b..0x4f07a1
                        if (al != ' ') break;
                    }
                }                                          // 0x4f07a3 reloads [ESI] (== al)
                if (al != ' ' && al != 0) {                // word copy 0x4f07ad.. until ' '/NUL
                    do {
                        word[edi++] = al;
                        al = t[1]; t++;
                    } while (al != ' ' && al != 0);
                }
            } else {                                       // align 4: 0x4f0738 TEST dead (al!=0),
                do {                                       // 0x4f073c copy to NUL, spaces kept
                    word[edi++] = al;
                    al = t[1]; t++;
                } while (al);
            }
            word[edi] = 0;                                 // 0x4f07c5, after PUSH EAX: frame+EDI+0x20
            int32_t w = CFontManager_GetStringWidth(fm, word);  // 0x4f07ca
            if (fm->cursorX + w > right) {                 // 0x4f07dd wrap (cmp right ESP+0x18)
                fm->cursorY += (int32_t)fm->currentFont->lineHeight + self->lineSpacing;
                fm->cursorX = left;                        // 0x4f0805/0x4f0809
            }
            if (firstWord) {                               // 0x4f0815 TEST EBP
                self->rectX = fm->cursorX;                 // 0x4f081f
                self->rectY = fm->cursorY;                 // 0x4f082e
            }
            firstWord = 0;                                 // 0x4f0843
            CFontManager_DrawTextLine(fm, word, (void*)(uintptr_t)color,
                                      fm->cursorX, fm->cursorY, 0, 0);   // 0x4f0856
            if (!*t) break;                                // 0x4f085b
        }
        break;
    }
    default:
        CRT_sprintf(g_SoundErrBuf, "Illegal font alignment value %d",
                    (int)self->fontAlign);                 // 0x4f07d5..0x4f07e5
        Explore_FatalErrorExit(g_SoundErrBuf);             // 0x4f07eb; RETN walk only
        break;                                             // then the tail below
    }
    if (fm->cursorY > self->rectY)                         // 0x4f07b5 CMP
        self->renderedWidth = right - self->rectX;
    else
        self->renderedWidth = CFontManager_GetStringWidth(fm, self->text);
    self->renderedHeight = CFontManager_GetStringMaxHeight(fm, self->text);
}

// ================================================================ 0x4f08f0
// Bracketed group text (SUB ESP,0x100, sig 81ec00010000): thiscall(MenuWidget*,
// uint32_t color) RET 4 (0x4f0a82 c20400; colour reloaded from [ESP+0x114] into the
// -1 SCASB counter EBP at 0x4f093f/0x4f09b6 and pushed before each render). The
// label is first copied into a local 256-byte buffer at [ESP] (LEA EDX,[ESP] before
// the 4 register pushes = ESP+0x10 later; SCASB strlen+1 then REP MOVSD/MOVSB). The
// literals are then strcpy'd into the widget's LIVE text buffer (malloc'd with +4
// slack, so "," / " " fit; the saved label copy back fits exactly).
//  bracketStyle +0x07 == 1 (0x4f0923): Font_Load(0) (PUSH 0 0x4f092f, CALL 0x4ff140
//  0x4f0931; Font_Load ANDs its arg with 0xFF - body 0x4ff140..0x4ffb4f, RET 4 at
//  0x4ffb4e - so only the low byte ever matters), text = "," (0x56c464) + render,
//  text = " " (0x541314) + render, Font_Load(fontId) (CL = byte +0x06 at 0x4f0992,
//  PUSH ECX 0x4f0995 - upper three bytes stale garbage - kept), text = saved
//  (0x4f0a18..0x4f0a39) + render (CALL 0x4f0a3d).
//  == 2 (0x4f0998): same shape with " " then "and " (0x56c8b0); fontId pushed as
//  MOV AL [0x4f0a09] / PUSH EAX 0x4f0a0c.
//  == 3 (0x4f0a44): rectX = rectY = -1 (EBP STILL 0xffffffff from the SCASB init at
//  0x4f0901 - the colour reload at 0x4f093f is inside style-1 only), renderedWidth =
//  renderedHeight = 0 (XOR EAX, 0x4f0a48).
//  Other styles jump straight to the epilogue. Every path (0x4f0a56 shared epilogue)
//  then copies the saved label back into text once more - style 1/2 already did it
//  before their last render (double copy, kept).
void __attribute__((thiscall)) CMenuWidget_RenderBracketedGroupText(MenuWidget *self,
                                                                    uint32_t color) {
    char saved[256];                                       // [ESP+0x10]
    memcpy(saved, self->text, (uint32_t)strlen(self->text) + 1);
    switch (self->bracketStyle) {
    case 1:
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0);      // 0x4f092f PUSH 0 / 0x4f0931 CALL
        strcpy(self->text, ",");                           // 0x56c464
        CMenuWidget_RenderAlignedText(self, color);
        strcpy(self->text, " ");                           // 0x541314
        CMenuWidget_RenderAlignedText(self, color);
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)self->fontId);
        strcpy(self->text, saved);
        CMenuWidget_RenderAlignedText(self, color);        // 0x4f0a3d
        break;
    case 2:
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0);
        strcpy(self->text, " ");
        CMenuWidget_RenderAlignedText(self, color);
        strcpy(self->text, "and ");                        // 0x56c8b0
        CMenuWidget_RenderAlignedText(self, color);
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)self->fontId);
        strcpy(self->text, saved);
        CMenuWidget_RenderAlignedText(self, color);
        break;
    case 3:
        self->rectX = self->rectY = -1;                    // 0x4f0a4a/0x4f0a4d, EBP = -1
        self->renderedWidth = 0;
        self->renderedHeight = 0;
        break;
    default:
        break;
    }
    strcpy(self->text, saved);                             // 0x4f0a56 epilogue copy
}

// ================================================================ 0x4f0a90
// Type-11 conditional group render (vtbl slot 3): thiscall(MenuWidgetCondGroup*,
// uint32_t color) RET 4 (0x4f0b1f). The color slot argument arrives but is NEVER
// read (asm-verified this session): guarded callback(this,1)
// (0x4f0a97..0x4f0a9c MOV EAX,[+0x38]/CMP EAX,EBX (EBX via XOR 0x4f0a95)/JZ;
//  EDX=1 0x4f0a9e; CALL EAX 0x4f0aa3), then v = MOVSX(*(WORD*)target +0x48) + targetOffset +0x4c
// (0x4f0aa5..0x4f0ab4: MOV ECX,[+0x48]; MOVSX ESI,word[ECX]; ADD [+0x4c]) and the sibling
// chain from +0x3c gets bracketStyle +0x07 bytes (NO NULL check on the walk):
//  loop 1, count +0x50 (re-read every iteration): v == 0 or i >= v -> 3; i == 0 -> 0;
//    i == v-1 -> 2; else 1.
//  loop 2, count +0x54, chain CONTINUES where loop 1 left it (0x4f0afb does not
//    reload): style = (v == 0) ? 3 : 0.
void __attribute__((thiscall)) CMenuConditionalGroupWidget_Render(
    MenuWidgetCondGroup *self, uint32_t color) {
    (void)color;                                           // never used (asm)
    if (self->base.callback) mwFireCb(&self->base, 1);     // 0x4f0a97..0x4f0a9c
    int32_t v = (int32_t)(int16_t)*(const int16_t*)self->target + self->targetOffset;
    MenuWidget *w = self->base.next;
    for (int32_t i = 0; i < self->group1Count; i++) {
        int style;
        if (v == 0 || i >= v) style = 3;
        else if (i == 0)      style = 0;
        else if (i == v - 1)  style = 2;
        else                  style = 1;
        w->bracketStyle = (uint8_t)style;
        w = w->next;
    }
    for (int32_t i = 0; i < self->group2Count; i++) {
        w->bracketStyle = (uint8_t)(v == 0 ? 3 : 0);
        w = w->next;
    }
}

// ================================================================ 0x4f0ce0
// Type-2 label widget render (vtbl slot 3): thiscall(MenuWidget*, uint32_t color)
// RET 4 (0x4f0d14/0x4f0d24, each path POP ESI then RET 0x4). Guarded
// callback(this,1) (0x4f0ce3..0x4f0cef: MOV EAX,[+0x38]; TEST; JZ; MOV EDX,1; CALL),
// SelectAndLoadFont((char)fontId +0x06) at 0x4f0cf1..0x4f0cfb (MOV AL / PUSH EAX
// with stale upper bytes - Font_Load ANDs 0xFF), then
// TEST bracketStyle +0x07 (0x4f0d00..0x4f0d05): 0 -> RenderAlignedText (0x4f0d0e), else
// RenderBracketedGroupText (0x4f0d1e), color from [ESP+0x8] (0x4f0d07/0x4f0d17).
// Both callees are rebuilt in this TU - direct calls.
// RE_SELFTEST_SKIP(0x004f0ce0): unconditional SelectAndLoadFont (CALL 0x004ff140 at 0x4f0cfb, ECX = [0x005b7e50]) before any branch, and both arms end in the render pair 0x004f0360/0x004f08f0 - the same font-manager/text-surface fixture blocker as their own skips (open Q59).
void __attribute__((thiscall)) CMenuLabelWidget_Render(MenuWidget *self,
                                                       uint32_t color) {
    if (self->callback) mwFireCb(self, 1);
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)self->fontId);
    if (!self->bracketStyle)
        CMenuWidget_RenderAlignedText(self, color);
    else
        CMenuWidget_RenderBracketedGroupText(self, color);
}

// ================================================================ 0x4f1110
// Type-4 page-link OnClick (vtbl slot 2): thiscall(MenuWidgetPageLink*,
// uint8_t *outTargetPage) RET 4 (0x4f1159/0x4f1160; -1 via OR EAX,-1 at
// 0x4f115c/0x4f1125). Order verified this session: FM_GetLeftPress FIRST
// (PUSH 0,0,0 / MOV ECX,[0x5b9cdc] / CALL 0x4e1760 at 0x4f1113..0x4f111e,
// TEST EAX,EAX; JE -> return -1), then guarded callback(this,3) (0x4f1127..0x4f1135
// TEST [ESI+0x38]/JZ; EDX=3; MOV ECX,ESI 0x4f1133), then the enabled +0x11 test
// (MOV AL 0x4f1137: !enabled -> -1).
// Success: *out = targetPage byte (ECX=[ESP+8] 0x4f113e, AL=[+0x65] 0x4f1142,
// store 0x4f1145), and when g_pMenuEngine_5bda78 != NULL (EAX=[0x5bda78] 0x4f1147..0x4f114e)
// MOV byte [g_pMenuEngine_5bda78 + 0x02], 0 (0x4f1150); returns MOVSX of returnCode +0x64
// (0x4f1154).
int __attribute__((thiscall)) CMenuPageLinkWidget_OnClick(MenuWidgetPageLink *self,
                                                          uint8_t *outTargetPage) {
    if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) == 0) return -1;
    MenuWidget *b = &self->ex.base;
    if (b->callback) mwFireCb(b, 3);
    if (!b->enabled) return -1;
    *outTargetPage = (uint8_t)self->targetPage;
    if (g_pMenuEngine_5bda78) g_pMenuEngine_5bda78->unk_002 = 0;
    return (int)self->returnCode;
}

// ================================================================ 0x4f1510
// Type-5 dropdown OnClick (vtbl slot 2): thiscall(MenuWidgetDropdown*, int) RET 4
// (0x4f1593/0x4f159b; -1 paths jump to 0x4f1596: POP EDI; OR EAX,-1).
// Order verified this session: guarded callback(this,3) FIRST (0x4f1514..0x4f1520),
// then enabled (MOV AL,[+0x11] 0x4f1522 -> -1), then FM_GetLeftPress (PUSH 0,0,0 /
// MOV ECX,[0x5b9cdc] / CALL 0x4e1760 at 0x4f1529..0x4f1534, TEST EAX / JZ -> -1). Then:
//  popup = MenuEngine_CreateDropdownListPopup(g_pMenuEngine_5bda78) (MOV ECX,[0x5bda78] 0x4f153d,
//  CALL 0x4ec470 at 0x4f1543; the 0x4ec470 rebuild in menu.cpp allocs 0x54, sets vtbl
//  0x53d7c0 and links the popup into [engine + 0x808], prev-popup link at popup+0x34 -
//  re-read from asm this session at 0x4ec470..0x4ec4d3);
//  popup->unk_30 = this (0x4f154e); fontNormal +0x40 = 5, fontHighlight +0x41 = 6,
//  fontDisabled +0x42 = 0x16 (0x4f1551..0x4f1559); selected +0x4a = plain WORD copy of
//  the widget selection +0x08 (66 8B 47 08 / 66 89 46 4A at 0x4f155d/0x4f1561, no
//  MOVSX); single WORD store 0x405 at popup+0x04 (66 C7 46 04 at 0x4f1565 - the upper
//  dword half untouched). vtable captured BEFORE these stores per 0x4f154c (EDX re-
//  loaded from [ESI] again at 0x4f157d):
//  slot 1 (+0x04 = 0x4ecb50 per the vtbl 0x53d7c0 bytes read this session; that
//  original is thiscall(void*) RET 4 - 83 C4 10 C2 04 00 at 0x4ecd7c/0x4ecd7e)
//  receives ex.listData +0x5c (PUSH EAX 0x4f156b, CALL [EDX+0x04] 0x4f156f);
//  CMenuDropdownPopup_SetItemEnabledFlags is one of our own rebuilt functions
//  (RE_REPLACE_SIG at 0x4ecb20 in this TU), called directly 0x4f1578 with
//  ex.enabledFlags +0x64 (PUSH 0x4f1572);
//  slot 4 (+0x10 = 0x4ecd90 per the same vtbl bytes; thiscall, epilogue
//  5F 5E 5D 5B 83 C4 7C C3 at 0x4ed076 = plain RET, no stack args) runs the popup
//  layout (CALL [EDX+0x10] 0x4f1581). Then
//  CMenuWidget_PositionPopupNearWidget(this, popup) (PUSH ESI / MOV ECX,EDI /
//  CALL 0x4f2010 at 0x4f1587; rebuilt in part 2 of this milestone, direct call)
//  and the function returns -2 (MOV EAX,-2 at 0x4f158c).
int __attribute__((thiscall)) CMenuDropdownWidget_OnClick(MenuWidgetDropdown *self,
                                                          int unused) {
    (void)unused;
    MenuWidget *b = &self->ex.base;
    if (b->callback) mwFireCb(b, 3);
    if (!b->enabled) return -1;
    if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) == 0) return -1;
    // vtbl slot casts (slot types live in the header; these two originals are not
    // rebuilt, so the slots are called through function-pointer typedefs here):
    typedef void (__attribute__((thiscall)) *Slot1_SetStrings_t)(void *, void *);
    typedef void (__attribute__((thiscall)) *Slot4_Layout_t)(void *);
    MenuDropdownPopup *p = MenuEngine_CreateDropdownListPopup(g_pMenuEngine_5bda78);
    void **vt = mwVtbl(p);                                 // captured before stores
    p->base.unk_30 = self;
    p->fontNormal   = 5;
    p->fontHighlight = 6;
    p->fontDisabled  = 0x16;
    p->selected = (int16_t)b->selectedIndex;
    *(uint16_t*)((uint8_t*)p + 0x04) = 0x405;              // 66 C7 single WORD store
    ((Slot1_SetStrings_t)vt[1])(p, self->ex.listData);
    CMenuDropdownPopup_SetItemEnabledFlags(p, self->enabledFlags);
    ((Slot4_Layout_t)vt[4])(p);
    CMenuWidget_PositionPopupNearWidget(b, (MenuPopup *)p);   // popup is +0x00 of it
    return -2;
}

// ---- I23 part 1 hooks (session 62). Signatures are the first bytes of each VA as
// printed in M038_reply and re-read from decomp/strat_all.asm; several Init fns
// share the "53558be956"/"538bd95556" push-pattern, disambiguated by the patch VA.
RE_REPLACE_SIG(0x004efd30, CMenuPageLinkWidget_InitFromScript, "menu", "53558be956");
RE_REPLACE_SIG(0x004efde0, CMenuDropdownWidget_InitFromScript, "menu", "53558be956");
RE_REPLACE_SIG(0x004eff10, CMenuMultiColumnDropdownWidget_InitFromScript, "menu", "53558be956");
RE_REPLACE_SIG(0x004f00e0, CMenuSliderWidget_InitFromScript, "menu", "538bd95556");
RE_REPLACE_SIG(0x004f0200, CMenuFortSelectorWidget_InitFromScript, "menu", "538bd95556");
RE_REPLACE_SIG(0x004f02c0, CMenuFileListBoxWidget_InitFromScript, "menu", "568bf15733");
RE_REPLACE_SIG(0x004f0360, CMenuWidget_RenderAlignedText, "menu", "81ec900000");
RE_REPLACE_SIG(0x004f08f0, CMenuWidget_RenderBracketedGroupText, "menu", "81ec000100");
RE_REPLACE_SIG(0x004f0a90, CMenuConditionalGroupWidget_Render, "menu", "5356578bf9");
RE_REPLACE_SIG(0x004f0ce0, CMenuLabelWidget_Render, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004f1110, CMenuPageLinkWidget_OnClick, "menu", "568bf16a00");
RE_REPLACE_SIG(0x004f1510, CMenuDropdownWidget_OnClick, "menu", "56578bf98b");

// ================================================================ 0x4f15a0
// thiscall(ECX = widget) RET 4 (PUSH ESI / PUSH EDI / MOV EDI,ECX epilogue pops; the
// RET-4 form follows the sibling 0x4f1510's verified epilogue). The
// CMenuMultiColumnDropdownWidget click: same shape as CMenuDropdownWidget_OnClick
// (0x4f1510) with three differences, all verified against decomp/strat_all.asm:
//  - fires the callback (code 3) BEFORE the enabled test (0x4f15a9-0x4f15b7: callback
//    test is the first thing after the prologue - 0x4f1510 does the same, its
//    callback load/call at 0x4f1514-0x4f1520 also precedes the enabled test at 0x4f1522);
//  - stores only two popup fonts: +0x40 = 5, +0x41 = 6 (C7 46 40 05 / C6 46 41 06);
//    there is no +0x42 (fontDisabled) store here;
//  - never calls CMenuDropdownPopup_SetItemEnabledFlags: the single popup vtable
//    call with an argument is slot 1 (+0x04, PUSH [EDI+0x5c] = ex.listData at
//    0x4f15e1) followed by slot 4 (+0x10, layout, 0x4f15ea), then
//    CMenuWidget_PositionPopupNearWidget (PUSH ESI / MOV ECX,EDI / CALL 0x4f2010
//    at 0x4f15f6) and MOV EAX,-2; RET 4.
int __attribute__((thiscall)) CMenuMultiColumnDropdownWidget_OnClick(
    MenuWidgetMultiDropdown *self, int unused) {
    (void)unused;
    MenuWidget *b = &self->ex.base;
    if (b->callback) mwFireCb(b, 3);                    // BEFORE the enabled test
    if (!b->enabled) return -1;
    if (FM_GetLeftPress(&g_pMouseHookMgr_5b9cdc, 0, 0, 0) == 0) return -1;
    typedef void (__attribute__((thiscall)) *Slot1_SetStrings_t)(void *, void *);
    typedef void (__attribute__((thiscall)) *Slot4_Layout_t)(void *);
    MenuDropdownPopup *p = MenuEngine_CreateDropdownListPopup(g_pMenuEngine_5bda78);
    void **vt = mwVtbl(p);                              // captured before stores
    p->base.unk_30 = self;
    p->fontNormal    = 5;                               // C7 46 40 05
    p->fontHighlight = 6;                               // C6 46 41 06 (no +0x42)
    p->selected = (int16_t)b->selectedIndex;            // MOV AX,[EDI+8]; 66 89 46 4A
    *(uint16_t*)((uint8_t*)p + 0x04) = 0x405;           // 66 C7 46 04 05 04
    ((Slot1_SetStrings_t)vt[1])(p, self->ex.listData);  // PUSH [EDI+0x5c]
    ((Slot4_Layout_t)vt[4])(p);                         // layout
    CMenuWidget_PositionPopupNearWidget(b, (MenuPopup *)p);   // popup is +0x00 of it
    return -2;
}

// ================================================================ 0x4f1ad0..0x4f1ee0
// Hover-highlight renderers for the widget families: the six bodies at 0x4f1ad0,
// 0x4f1ba0, 0x4f1c70, 0x4f1d40, 0x4f1e10 and 0x4f1ee0 are BYTE-IDENTICAL (compared
// instruction-for-instruction via fnctx this session; each ends with POP ESI / RET -
// thiscall, no stack args). Behaviour: fire callback code 4 (hover) if one is set,
// bail when the widget is disabled, register the widget as the skin's hovered widget
// (MOV EAX,[0x5bda78]; MOV [EAX+0x114],ESI), map the font through the original's
// byte table + jump tables (the tables live in the code caves after each RET, e.g.
// 0x4f1b64/0x4f1b80 for this first instance, and are untouched by the 5-byte entry
// hooks): 0-4 -> 1, 5-6 -> 6, 7-8 -> 8, 0xa-0xc -> 0xb, 0xd-0xf -> 0xe,
// 0x10-0x12 -> 0x11; every other value (9 and > 0x12, via CMP EAX,0x12 / JA) keeps
// the font id as it is. Then SelectAndLoadFont, then DrawTextLine with the colour
// dword loaded from 0x5fe230 (PUSH 0 / PUSH 0 / PUSH rectY / PUSH rectX / PUSH
// [0x5fe230] / PUSH text).
// RE_SELFTEST_SKIP(0x004f1ad0): enabled!=0 arm ends in SelectAndLoadFont (0x004ff140 at 0x4f1b3b) + DrawTextLine (0x004ffc10 at 0x4f1b5d) via [0x005b7e50]/[0x005fe230] (Q59 fixture); enabled==0 arm is only the guarded callback(this,4) (0x4f1ada-0x4f1adf) + POP ESI/RET.
// RE_SELFTEST_SKIP(0x004f1ba0): byte-identical body: SelectAndLoadFont 0x004ff140 at 0x4f1c0b + DrawTextLine 0x004ffc10 at 0x4f1c2d (Q59 fixture); enabled==0 arm is only callback(this,4) (0x4f1baa-0x4f1baf) + RET.
// RE_SELFTEST_SKIP(0x004f1c70): byte-identical body: SelectAndLoadFont 0x004ff140 at 0x4f1cdb + DrawTextLine 0x004ffc10 at 0x4f1cfd (Q59 fixture); enabled==0 arm is only callback(this,4) (0x4f1c7a-0x4f1c7f) + RET.
// RE_SELFTEST_SKIP(0x004f1d40): byte-identical body: SelectAndLoadFont 0x004ff140 at 0x4f1dab + DrawTextLine 0x004ffc10 at 0x4f1dcd (Q59 fixture); enabled==0 arm is only callback(this,4) (0x4f1d4a-0x4f1d4f) + RET.
// RE_SELFTEST_SKIP(0x004f1e10): byte-identical body: SelectAndLoadFont 0x004ff140 at 0x4f1e7b + DrawTextLine 0x004ffc10 at 0x4f1e9d via [0x005b7e50]/[0x005fe230] (Q59 fixture); enabled==0 arm is only the guarded callback(this,4) (0x4f1e13-0x4f1e21) + POP ESI/RET.
// RE_SELFTEST_SKIP(0x004f1ee0): byte-identical body: SelectAndLoadFont 0x004ff140 at 0x4f1f4b + DrawTextLine 0x004ffc10 at 0x4f1f6d via [0x005b7e50]/[0x005fe230] (Q59 fixture); enabled==0 arm is only the guarded callback(this,4) (0x4f1ee3-0x4f1ef1) + POP ESI/RET.
static inline void mwRenderHighlighted(MenuWidget *self) {
    if (self->callback) mwFireCb(self, 4);              // hover event
    if (!self->enabled) return;
    g_pMenuEngine_5bda78->hoveredWidget = self;                     // [skin+0x114]
    uint8_t f = self->fontId;                           // XOR EAX; MOV AL,[ESI+6]
    switch (f) {
    case 0x0: case 0x1: case 0x2: case 0x3: case 0x4: f = 0x1;  break;
    case 0x5: case 0x6:                               f = 0x6;  break;
    case 0x7: case 0x8:                               f = 0x8;  break;
    case 0xa: case 0xb: case 0xc:                     f = 0xb;  break;
    case 0xd: case 0xe: case 0xf:                     f = 0xe;  break;
    case 0x10: case 0x11: case 0x12:                  f = 0x11; break;
    default: break;                                    // keep font id (9, >0x12)
    }
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (char)f);
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->text, (void *)g_pBackBuffer_5fe230,
                              self->rectX, self->rectY, 0, 0);
}

void __attribute__((thiscall)) CMenuActionWidget_RenderHighlighted(MenuWidget *self) {
    mwRenderHighlighted(self);                          // 0x4f1ad0
}
void __attribute__((thiscall)) CMenuPageLinkWidget_RenderHighlighted(MenuWidget *self) {
    mwRenderHighlighted(self);                          // 0x4f1ba0
}
void __attribute__((thiscall)) CMenuDropdownWidget_RenderHighlighted(MenuWidget *self) {
    mwRenderHighlighted(self);                          // 0x4f1c70
}
void __attribute__((thiscall)) CMenuMultiColumnDropdownWidget_RenderHighlighted(
    MenuWidget *self) {
    mwRenderHighlighted(self);                          // 0x4f1d40
}
void __attribute__((thiscall)) CMenuSliderWidget_RenderHighlighted(MenuWidget *self) {
    mwRenderHighlighted(self);                          // 0x4f1e10
}
void __attribute__((thiscall)) CMenuFortSelectorWidget_RenderHighlighted(MenuWidget *self) {
    mwRenderHighlighted(self);                          // 0x4f1ee0
}

// ================================================================ 0x4f1fb0
// thiscall(ECX = widget) RET 8 (two stack args: PUSH controlId / PUSH cb at the call
// sites; e.g. the widget vtable slot +0x10 thunks here - see sprite.h comment
// "slot +0x10 = BindCallbackByControlID"). Walks the current page's widget chain
// binding callbacks by control id. Quirks kept, both visible in decomp/strat_all.asm:
//  - the compare is the FULL dword controlId against the zero-extended byte at
//    +0x60 (0x4f1fb8-0x4f1fc2: 33 C0 / 8A 46 60 / 3B D8 - XOR EAX,EAX; MOV AL,
//    [ESI+0x60]; CMP EBX,EAX), NOT a byte-truncated controlId as the packet had it;
//  - on a match with no next widget the original falls through to the second test
//    of [ESI+0x3c] at 0x4f1fe9 (re-testing the same NULL) and returns 0, losing
//    the +1 it would have added (0x4f1fde INC EAX only runs when next != NULL).
int __attribute__((thiscall)) CMenuWidget_BindCallbackByControlID(
    MenuWidget *self, uint32_t controlId, MenuWidgetCb cb) {
    typedef int (__attribute__((thiscall)) *Slot4_BindById_t)(
        MenuWidget *, uint32_t, MenuWidgetCb);
    MenuWidgetEx *w = (MenuWidgetEx *)self;
    if (controlId == (uint32_t)w->ctrlId) {             // CMP EBX,EAX (dword vs byte)
        self->callback = (void *)cb;                    // stored even when cb == NULL
        if (cb) cb(self, 5);                            // bind event (EDX=5, ECX=self)
        if (self->next)
            return ((Slot4_BindById_t)mwVtbl(self->next)[4])(self->next, controlId, cb) + 1;
        // match but no next: fall through like 0x4f1fe9 does, return 0
    }
    if (self->next)
        return ((Slot4_BindById_t)mwVtbl(self->next)[4])(self->next, controlId, cb);
    return 0;
}

// ================================================================ 0x4f2010
// thiscall(ECX = widget) RET 4 (one stack arg: the popup; PUSH popup / MOV ECX,widget
// at all five verified call sites 0x4f13a2, 0x4f1587, 0x4f1608 and two more).
// Positions a popup next to its widget inside the skin's screen bounds (UiSkin
// +0x88/+0x8c = x1,y1, +0x90/+0x94 = x2,y2 - reads seen at 0x4f2020-0x4f2035):
// popup width/height are the source rect's right/bottom (srcRect +0x10 / +0x14),
// and the result lands in dstRect +0x18..+0x24 (x, y, x+w, y+h; the +0x20/+0x24
// stores at 0x4f2064/0x4f2069 add w/h to the just-stored x/y).
// Preference order as in the asm: below the widget, above the widget, then beside
// it (clamped to the top of the bounds area).
void __attribute__((thiscall)) CMenuWidget_PositionPopupNearWidget(
    MenuWidget *self, MenuPopup *popup) {
    UiSkin *ui = g_pMenuEngine_5bda78;
    int pw = popup->srcRect.right;                      // [ESI+0x10] popup width
    int ph = popup->srcRect.bottom;                     // [ESI+0x14] popup height
    int x, y;
    int bottom = self->rectY + self->renderedHeight;    // widget bottom edge
    if (bottom + ph < ui->boundsY2) {                   // fits below
        y = bottom;
        x = (self->rectX + pw < ui->boundsX2) ? self->rectX : (ui->boundsX2 - pw);
    } else if (self->rectY - ph > ui->boundsY1) {       // fits above
        y = self->rectY - ph;
        x = (self->rectX + pw < ui->boundsX2) ? self->rectX : (ui->boundsX2 - pw);
    } else {                                            // beside, clamped down
        y = ui->boundsY2 - ph;
        int right = self->rectX + self->renderedWidth;
        if (right + pw < ui->boundsX2) {
            x = right;
        } else {
            int left = self->rectX - pw;
            x = (left > ui->boundsX1) ? left : ui->boundsX1;
        }
    }
    popup->dstRect.left   = x;                          // +0x18
    popup->dstRect.top    = y;                          // +0x1c
    popup->dstRect.right  = x + pw;                     // +0x20
    popup->dstRect.bottom = y + ph;                     // +0x24
}

// ================================================================ 0x4f20d0
// cdecl, plain RET (SUB ESP,4 prologue; no caller cleanup at the single verified
// caller 0x42718a). Destroys every menu page and all of its widgets, then clears
// g_MenuPageRoot (0x5b7bd8) on every exit path (0x4f20db and 0x4f2142 both store 0
// before RET). Before destroying a widget, any widget LATER in the same page's
// chain (from widget->next onward) or on any LATER page with the SAME text pointer
// gets its text cleared to 0 first (0x4f20fd-0x4f2117) so the shared string is
// released once; then the widget is destroyed through vtable slot +0x1c (index 7,
// scalar deleting destructor, PUSH 1 at 0x4f211e-0x4f2122) and the page struct
// itself is freed through 0x523220. The dead guard at 0x4f211e (CMP ECX,EBP with
// EBP = 0 and ECX provably != 0 inside the loop) is noted here; the loop shape
// keeps it unreachable either way.
void __cdecl DestroyAllMenuPagesAndWidgets(void) {
    typedef void *(__attribute__((thiscall)) *Slot7_ScalarDtor_t)(MenuWidget *, unsigned);
    MenuPage *page = g_MenuPageRoot;
    if (page) {
        do {
            MenuPage *nextPage = page->next;            // saved at 0x4f20e2/0x4f213f
            MenuWidget *w = page->firstWidget;          // [EBX+0x20]
            while (w) {
                MenuWidget *nextW = w->next;            // [ECX+0x3c]
                char *text = w->text;                   // [ECX+0x0c]
                MenuPage *p = page;                     // starts at the CURRENT page...
                MenuWidget *s = nextW;                  // ...but the scan starts at ->next
                while (p) {
                    for (; s; s = s->next)
                        if (s->text == text) s->text = 0;
                    p = p->next;                        // then later pages from firstWidget
                    if (p) s = p->firstWidget;
                }
                ((Slot7_ScalarDtor_t)mwVtbl(w)[7])(w, 1);   // PUSH 1; CALL [ECX+0x1c]
                w = nextW;
            }
            Mem_Free(page);                           // 0x523220 at 0x4f2133-0x4f213c
            page = nextPage;
        } while (page);
    }
    g_MenuPageRoot = 0;                                 // on every path (quirk kept)
}

// ================================================================ 0x4f2150
// __fastcall(ECX = sectionId), no stack args, plain RET (0x4f2358 C3). Loads one
// section of "rdata\scrub.bin" as a NULL-terminated array of NULL-terminated string
// arrays (char ***). Resolves the path through File_ResolveAssetPath with dirs
// {".\\rdata", ".\\data", NULL} on the frame and the ext list 0x5d49b8
// (ADDR_MenuResExtList - the original's 2nd stack arg, NOT a local {NULL} array as
// the packet had it); opens through 0x4dbcf0 with mode 0x5414a4 ("rb"), source
// string 0x56c83c and line 0x735 (PUSH 0x735 at 0x4f21a4); fatal "Cannot open
// scrub.bin" (0x56c920) on open failure, returning 0.
// Layout, all offsets from decomp/strat_all.asm 0x4f221e-0x4f2332:
//  - dword at buffer+0 = section count; the section table entries are indexed in
//    REVERSED order: entry (nSections - sectionId) (0x4f221e-0x4f2227: MOV EDX,[EBP];
//    SUB EDX,EBX; MOV EBX,[EBP+EDX*4]; ADD EBX,EBP), each entry is a dword offset
//    from the buffer base;
//  - at a section: dword group count, then that many dwords (skipped: ADD EBX,4;
//    LEA EBX,[EBX+EAX*4]), then the groups themselves;
//  - each group: command byte that MUST be 5 (CMP AL,5 at 0x4f225d; otherwise fatal
//    "Encountered bad Scrub command code" at 0x56c8fc - and note the read buffer is
//    NOT freed there, the original leaks it, kept as-is), then the strings, each
//    NUL-terminated, with one extra NUL byte after the last string (the count scan
//    0x4f2271-0x4f227f stops at the double NUL and the advance is ADD EBX,2);
//  - per group the count scan runs FIRST (the packet's scan/copy order is right),
//    the copy then restarts at the group's first string (MOV EBX,EDI at 0x4f2296
//    restores EDI saved at 0x4f226b - a scan from the terminator would copy nothing);
//  - each string is copied through operator new (0x523420; the strlen/SCASB pair at
//    0x4f22aa-0x4f22b8 sizes len+1 including the NUL), array slot via [arr + idx*4],
//    NULL terminator, outer array = (groups+1) dwords via 0x523420 (LEA EAX,[EAX*4+4]
//    at 0x4f2231), final outer NULL at 0x4f2338-0x4f2343; read buffer freed via
//    0x523220 (PUSH EBP; CALL 0x523220 at the end); empty file section (*p == 0
//    straight after the header) yields an empty table (result[0] = 0), no fatal.
char ***__attribute__((fastcall)) LoadStringTableResource(int sectionId) {
    char path[0x104];
    const char *dirs[] = { ".\\rdata", ".\\data", 0 };   // 0x559d00 / 0x559cf8 / 0
    File_ResolveAssetPath(path, "rdata\\scrub.bin",     // 0x56c938 name
                          (void*)dirs, (void*)ADDR_MenuResExtList);   // 0x5d49b8
    void *file = VFS_Open(g_pFileManager_5eaec0, path,
                       (const char*)ADDR_FileModeStr, (const char*)ADDR_MengineCppStr,
                       0x735);                           // 0x4dbcf0, line 0x735
    if (!file) {
        Explore_FatalErrorExit("Cannot open scrub.bin"); // 0x56c920
        return 0;
    }
    void *holder = file;
    mwVFileSeek(file, 0, 2);                             // Seek(0,SEEK_END)
    int size = mwVFileTell(file);
    mwVFileSeek(file, 0, 0);
    uint8_t *buf = (uint8_t*)CRT_malloc((size_t)size);   // 0x5230f0, unchecked
    int got = mwVFileRead(file, buf, 1, size);
    CVirtualFile_NotifyReadCallbacks(file, got);         // 0x4de290
    VFS_CloseFile(g_pFileManager_5eaec0, &holder);
    uint32_t nSections = *(uint32_t*)buf;
    uint8_t *p = buf + *(uint32_t*)(buf + (nSections - (uint32_t)sectionId) * 4);
    uint32_t groups = *(uint32_t*)p;                     // group count
    p += 4 + groups * 4;                                 // skip the group offset table
    char ***out = (char***)Mem_Alloc(groups * 4 + 4);  // 0x523420 (LEA EAX,[EAX*4+4])
    uint32_t gi = 0;
    while (*p != 0) {
        if (*p != 5) {                                   // CMP AL,5
            Explore_FatalErrorExit("Encountered bad Scrub command code"); // 0x56c8fc
            return 0;                                    // buffer leak kept (original)
        }
        p++;
        const char *start = (const char*)p;              // EDI saved at 0x4f226b
        const char *scan = start;
        uint32_t nStr = 0;
        while (*scan) {                                  // count strings, stop at 00 00
            while (*scan) scan++;
            scan++;
            nStr++;
        }
        char **arr = (char**)Mem_Alloc(nStr * 4 + 4);  // 0x4f2282-0x4f228d
        out[gi] = arr;
        uint32_t si = 0;
        const char *cur = start;                         // copy restarts at the first
        while (*cur) {                                   // string (0x4f2291-0x4f2296)
            size_t l = strlen(cur) + 1;                  // SCASB sizing, len+1
            arr[si] = (char*)Mem_Alloc(l);
            memcpy(arr[si], cur, l);                     // REP MOVSD/MOVSB
            cur += l;
            si++;
        }
        arr[si] = 0;
        p = (uint8_t*)cur + 2;                           // ADD EBX,2: double NUL
        gi++;
    }
    out[gi] = 0;                                         // 0x4f2338-0x4f2343
    Mem_Free(buf);
    return out;
}

// ================================================================ 0x4f2370
// __fastcall(ECX = table), no stack args, plain RET (0x4f23cb C3). Frees everything
// LoadStringTableResource built: every string, every inner array, and the outer
// array itself. The outer loop condition is the next entry being non-NULL
// (TEST EAX at 0x4f23b8 against the dword at [ESI+4]), i.e. a NULL-terminated outer
// array; free(table) runs on EVERY path, including when table[0] == NULL (the JZ at
// 0x4f2377 jumps straight to 0x4f23be PUSH EBP / CALL 0x523220). Quirk kept (audit
// A921h, fixed session 203): the original NEVER tests the table pointer itself -
// 0x4f2371 MOV EBP,ECX then 0x4f2373 CMP dword [EBP],0x0 dereferences table
// unconditionally, so a NULL table faults right there. Do not short-circuit that
// with "table &&": the old guard silently called Mem_Free(NULL) instead.
void __attribute__((fastcall)) FreeStringTableResource(char ***table) {
    if (*table) {
        for (char ***outer = table; *outer; outer++) {
            char **inner = *outer;
            for (char **s = inner; *s; s++) Mem_Free(*s);   // 0x4f2380-0x4f23a2
            Mem_Free(inner);                                // 0x4f23a4-0x4f23b2
        }
    }
    Mem_Free(table);                                    // 0x4f23be, every path
}

// ---- I23 part 2 hooks (session 63). Signatures are the first 5 bytes of each VA as
// re-read from decomp/strat_all.asm this session; the six RenderHighlighted share the
// same "568bf18b46" (PUSH ESI / MOV ESI,ECX / MOV EAX,[ESI]) push-pattern, also seen
// at 0x4f0ce0 (CMenuLabelWidget_Render, part 1) - disambiguated by the patch VA.
RE_REPLACE_SIG(0x004f15a0, CMenuMultiColumnDropdownWidget_OnClick, "menu", "56578bf98b");
RE_REPLACE_SIG(0x004f1ad0, CMenuActionWidget_RenderHighlighted, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004f1ba0, CMenuPageLinkWidget_RenderHighlighted, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004f1c70, CMenuDropdownWidget_RenderHighlighted, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004f1d40, CMenuMultiColumnDropdownWidget_RenderHighlighted, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004f1e10, CMenuSliderWidget_RenderHighlighted, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004f1ee0, CMenuFortSelectorWidget_RenderHighlighted, "menu", "568bf18b46");
RE_REPLACE_SIG(0x004f1fb0, CMenuWidget_BindCallbackByControlID, "menu", "538b5c2408");
RE_REPLACE_SIG(0x004f2010, CMenuWidget_PositionPopupNearWidget, "menu", "8b41345355");
RE_REPLACE_SIG(0x004f20d0, DestroyAllMenuPagesAndWidgets, "menu", "51538b1dd8");
RE_REPLACE_SIG(0x004f2150, LoadStringTableResource, "menu", "81ec200100");
RE_REPLACE_SIG(0x004f2370, FreeStringTableResource, "menu", "558be9837d");

// ================================================================ 0x4f23d0
// __stdcall with one 280-byte FortFindData (the _finddata_t the caller 0x4f2540's
// _findfirst/_findnext 0x529bf0/0x529d20 loop filled) passed BY VALUE on the stack;
// the callee pops it: 0x4f253c RET 0x118 (and the caller SUB ESP,0x118 + MOVSD copy
// at 0x4f25f0-0x4f2604). Allocates the 0x314-byte FortListEntry through operator
// new (PUSH 0x314; CALL 0x523420 at 0x4f23d5-0x4f23da).
// QUIRK kept: on allocation failure LAB_004f240d (0x4f240d XOR EBP,EBP) does NOT
// return - the original falls through and faults writing "forts\" to address 4.
// There is no `if (!e) return 0` in the asm, so none here.
// Field writes (entry in EBP; +0x30c/+0x308/+0x310 = 0 and bytes +0x204/+0x104/+04
// = 0 at 0x4f23e8-0x4f2406):
//  +0x04: strcpy "forts\" (0x56c948, full 7 bytes incl. NUL at 0x4f240f-0x4f2434),
//         then strcat fd.name AT that NUL (SCASB/DEC EDI/REP at 0x4f2436-0x4f2461);
//  +0x104: strcpy fd.name (0x4f2463-0x4f2482), then NUL written at fileName +
//         strlen(fd.name)-4 when strlen+1-5 > 0 (ADD ECX,-5/TEST/JLE 0x4f248f-
//         0x4f2494, store 0x4f2496) - the ".f01" strip, skipped for names <= 4 ch;
//  open entry->path via VFS_Open 0x4dbcf0 mode ADDR_FileModeStr
//  (0x5414a4), source ADDR_MengineCppStr (0x56c83c), line 0x797 (PUSH 0x797 at
//  0x4f24a3-0x4f24b3). When the open failed the whole block is skipped (JZ
//  0x4f252b at 0x4f24bc) and classId keeps its uninitialized heap value.
//  Inside the block: vtbl slot 8 Read(file, &classId, size=4, count=1) (PUSH 1/
//  PUSH 4/PUSH EBP/CALL [EDX+0x20] at 0x4f24c0-0x4f24c7), then
//  CVirtualFile_NotifyReadCallbacks(file, got) - EDX is the Read RETURN VALUE
//  (MOV EDX,EAX at 0x4f24ca), not the literal 4 the packet had;
//  signed TEST/JL + CMP 4/JG at 0x4f24d6-0x4f24dd accept 0..4 and strcpy the class
//  name from g_ScrubStringTable0[6][classId] (MOV ECX,[0x5b7cf0]; MOV ECX,[ECX+
//  0x18]; MOV EDI,[ECX+EAX*4] at 0x4f24df-0x4f24ee), else className[0] = 0; then
//  VFS_CloseFile (slot stored at [ESP+0x10], LEA/PUSH/CALL at
//  0x4f2517-0x4f2526, RET 4 verified in part 2).
// CORRECTION to the packet/digest ("stores fd.size at +0x304"): 0x4f252b reads
// [ESP+0x24] with ESP = ESP0-0x14 (prologue PUSH ECX/EBX/EBP/ESI/EDI; OpenFileAuto
// RET 0x10 and the virtual Read RET 0xC leave ESP unchanged afterwards - no ADD ESP
// at 0x4f24b8/0x4f24ca) and the arg block sits at ESP+0x18, so the source is fd
// offset +0x0C = timeWrite, NOT +0x10 (size). The three [ESP+0x2c] string scans map
// to fd offset +0x14 = name, which pins the layout. Caller 0x4f2540 then sorts the
// list by classId (0x4f2662) and by this field (0x4f2741-0x4f2749, signed JLE).
// RE_SELFTEST_SKIP(0x004f23d0): operator new (CALL 0x00523420 at 0x4f23da) is unconditional, and the
// read arm goes through the VFS on [0x005eaec0]: VFS_Open 0x004dbcf0 (0x4f24b3), vtable read
// CALL [EDX+0x20] (0x4f24c7), VFS_NotifyRead 0x004de290 (0x4f24ce), VFS_Close 0x004dbd80 (0x4f2526)
// plus the string table [0x005b7cf0] - no fixture for the file manager in the harness (Q59 class).
FortListEntry *__attribute__((stdcall)) CFortListEntry_CreateFromFortFile(FortFindData fd)
{
    FortListEntry *e = (FortListEntry*)Mem_Alloc(0x314);   // 0x523420, unchecked (quirk above)
    if (e) {                                                 // 0x4f23e8-0x4f2406
        e->next = 0;
        e->prev = 0;
        e->unk_310 = 0;
        e->className[0] = 0;
        e->fileName[0] = 0;
        e->path[0] = 0;
    }
    strcpy(e->path, "forts\\");                    // 0x56c948 (faults when e == NULL, as original)
    strcat(e->path, fd.name);                     // 0x4f2436-0x4f2461, appended at the NUL
    strcpy(e->fileName, fd.name);                 // 0x4f2463-0x4f2482
    size_t nameLen = strlen(fd.name);
    if ((int)nameLen - 4 > 0)                     // 0x4f248f-0x4f2494
        e->fileName[nameLen - 4] = 0;             // 0x4f2496 strip of the extension

    void *file = VFS_Open(g_pFileManager_5eaec0, e->path,
                       (const char*)ADDR_FileModeStr, (const char*)ADDR_MengineCppStr,
                       0x797);                    // 0x4dbcf0, Mengine.cpp line 0x797
    if (file) {
        int got = mwVFileRead(file, &e->classId, 4, 1);   // vtbl slot 8, 0x4f24c7
        CVirtualFile_NotifyReadCallbacks(file, got);      // 0x4de290, EDX = Read return value
        if (e->classId < 0 || e->classId > 4) {           // 0x4f24d6-0x4f24dd
            e->className[0] = 0;                          // 0x4f2510
        } else {
            strcpy(e->className, g_ScrubStringTable0[6][e->classId]); // 0x4f24df-0x4f250c
        }
        void *holder = file;                              // slot [ESP+0x10] = local
        VFS_CloseFile(g_pFileManager_5eaec0, &holder);      // 0x4dbd80, RET 4
    }
    e->sortKey = (int32_t)fd.timeWrite;           // fd+0x0C, see CORRECTION above
    return e;
}

// ---- I23 part 3 hook (session 64). Sig = first 5 bytes from decomp/strat_all.asm
// this session: 51 53 55 56 57 = PUSH ECX/EBX/EBP/ESI/EDI at 0x4f23d0..0x4f23d4.
RE_REPLACE_SIG(0x004f23d0, CFortListEntry_CreateFromFortFile, "menu", "5153555657");

// ===========================================================================
// 128-fix-13d (session 339): standalone-only bodies for the 14 unhooked LAB_
// vtable slots of the CMenu*Widget tables (gen_data --list-code-ptrs: table
// "fptr_0053d840", 20 unresolved slots at 0x0053d840..0x0053d97c).
// check_hooks rule (a) forbids RE_REPLACE at these LAB VAs, so the bodies live
// inside #ifdef STRAT_STANDALONE here and src/core/standalone_init.cpp
// (Strat_ApplyExtraVtableFixups) wires their pointers into the slot addresses.
// The proxy build never compiles this block; slot VAs are from the
// gen_data.py --list-code-ptrs run THIS session.
// ===========================================================================
#ifdef STRAT_STANDALONE

// Base widget vtable dtor slot (0x0053d85c, LAB_004ef550, asm pack dump read
// complete THIS session, RET 4): AL = delete flag, store BASE vtable (0x53d840),
// flags&1 -> crt_free(self) (0x00523220 = operator delete), return self.
// Does NOT free +0x0c text (the non-deleting dtor 0x004ef810 family does).
extern "C" void *__attribute__((thiscall)) CMenuWidget_ScalarDeletingDtor_004ef550(
    MenuWidget *self, uint32_t flags)
{
    uint32_t del = flags & 1u;                 // 004ef550 MOV AL,[ESP+4]; 004ef557 TEST AL,1
    self->vtbl = (void **)VT_MenuWidget;       // 004ef559 MOV dword [ESI],0x53d840
    if (del) crt_free(self);                   // 004ef561 PUSH ESI / CALL 0x00523220
    return self;                               // 004ef56a MOV EAX,ESI; POP ESI; RET 4
}

// CMenuLabelWidget dtor slot (0x0053d97c, LAB_004ef750, asm.py dump read complete
// THIS session 004ef750..0x004ef78a, RET 4): free +0x0c text when the +0x04
// "label points into the menu label table" flag byte is 0, swap vtable
// label(0x53d960)->base(0x53d840), then the same delete tail as 0x004ef550.
extern "C" void *__attribute__((thiscall)) CMenuLabelWidget_ScalarDeletingDtor_004ef750(
    MenuWidget *self, uint32_t flags)
{
    char *t = self->text;                        // 004ef753 MOV EAX,[ESI+0xc]
    self->vtbl = (void **)VT_MenuLabelWidget;    // 004ef756 MOV [ESI],0x53d960
    if (t && self->unk_04 == 0)                  // 004ef75c TEST EAX / 004ef760 CL=[ESI+4]
        crt_free(t);                             // 004ef768 CALL 0x00523220
    self->vtbl = (void **)VT_MenuWidget;         // 004ef774 MOV [ESI],0x53d840
    if (flags & 1u) crt_free(self);              // 004ef77f CALL 0x00523220
    return self;                                 // 004ef787 MOV EAX,ESI; RET 4
}

// Base vtable entry 0 (slot 0x0053d840): call the +0x38 callback with EDX=1.
// thiscall RET 4: one stack arg (the vtable slot arg), never read. Asm complete
// in the pack dump (004efa10..004efa1e).
extern "C" void __attribute__((thiscall)) CMenuWidget_NotifyCallback1_004efa10(
    MenuWidget *self, uint32_t slotArg)
{
    (void)slotArg;
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;  // 004efa10 MOV EAX,[ECX+0x38]
    if (cb) cb(self, 1);                             // 004efa17 MOV EDX,1 / 004efa1c CALL EAX
}

// Base vtable entry 1 (slot 0x0053d844): like 0x004efa10 but sets enabled
// (+0x11) to 1 first and sends event code 2 (asm complete in pack,
// 004ef9f0..004efa02).
extern "C" void __attribute__((thiscall)) CMenuWidget_SetEnabledAndNotify2_004ef9f0(
    MenuWidget *self, uint32_t slotArg)
{
    (void)slotArg;
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;  // 004ef9f0
    self->enabled = 1;                               // 004ef9f3 MOV byte [ECX+0x11],1
    if (cb) cb(self, 2);                             // 004ef9fb MOV EDX,2 / CALL EAX
}

// Base entries 3 and 11 and two derived shared slots (slots 0x0053d84c,
// 0x0053d86c, 0x0053d88c, 0x0053d96c): EDX=4 then TAIL-JMP into the callback
// (004efa5c JMP EAX), and the null-callback path ends in a PLAIN RET at
// 004efa5e. Ghidra read_memory 0x004efa50 length 16 THIS session:
// 8b 41 38 / 85 c0 / 74 07 / ba 04 00 00 00 / ff e0 / c3 90 -> the slot takes
// ECX=self only, NO stack arg, RET 0. F9a/A921p fix: the old (self, slotArg)
// form emits RET 4 and would pop 4 bytes no 1998 caller ever pushed.
// Null callback: EAX = cb = 0.
extern "C" int __attribute__((thiscall)) CMenuWidget_TailNotify4_004efa50(
    MenuWidget *self)
{
    int (__fastcall *cb)(MenuWidget *, int) =
        (int (__fastcall *)(MenuWidget *, int))self->callback;   // 004efa50 MOV EAX,[ECX+0x38]
    if (!cb) return 0;       // 004efa55 JZ -> 004efa5e plain RET
    return cb(self, 4);      // 004efa57 MOV EDX,4 / 004efa5c JMP EAX
}

// Base entry 4 and three derived shared slots (0x0053d850/0x0053d870/
// 0x0053d890/0x0053d970): run the NEXT sibling's vtable slot +0x10 (index 4)
// with the same two stack args. thiscall(self, a1, a2) RET 8.
// PUSH order verified from the pack asm THIS session: 004efa67 loads [E+8]
// (a2) and PUSHes it at 004efa6d, then 004efa6e loads [E+4] (a1, after the
// push [ESP+8] = E+4) and PUSHes at 004efa72 - last push = child arg1, so the
// child receives (a1, a2) UNCHANGED. Null next: EAX = 0, RET 8.
extern "C" int __attribute__((thiscall)) CMenuWidget_RunNextSiblingSlot4_004efa60(
    MenuWidget *self, void *a1, void *a2)
{
    typedef int (__attribute__((thiscall)) *Slot4Fn)(MenuWidget *, void *, void *);
    MenuWidget *n = self->next;                     // 004efa60 MOV ECX,[ECX+0x3c]
    if (!n) return 0;                               // 004efa65 JZ -> 004efa79 XOR EAX,EAX
    Slot4Fn f = (Slot4Fn)n->vtbl[4];                // 004efa6b MOV EAX,[ECX] / 004efa73 CALL [EAX+0x10]
    // M142a: the slot call is a real CALL followed by RET 0x8 at 004efa76/004efa7b -
    // a bare `return f(...)` lets GCC sibling-call-optimize it into a tail JMP, which
    // drops our RET 8 (diff_emulate guided: "esp delta orig 8 new 0" 198/200). The
    // volatile result forces a post-call read + the callee-popping RET.
    int volatile r = f(n, a1, a2);                  // ECX=n set by the 004efa60 reload
    return (int)r;
}

#endif // STRAT_STANDALONE (128-fix-13d batch 1)

// ---------------------------------------------------------------------------
// 128-fix-13d batch 2: the derived-widget vtable overrides.
// ---------------------------------------------------------------------------
#ifdef STRAT_STANDALONE

// Slot 0x0053d900 (fptr_0053d840 entry 48 = dropdown vtable 0x53d900 entry 0):
// Notify1 callback, then walk the item-string blob at +0x5c
// (MenuWidgetEx::listData, NUL-separated, double-NUL end) by `selectedIndex`
// (+0x08 signed WORD), resetting selection to 0 when the blob runs out, and
// strcpy the reached string into the +0x0c text buffer; select the +0x06 font
// via CFontManager 0x004ff140, then render: bracketStyle (+0x07)==0 ->
// CMenuWidget_RenderAlignedText (direct call of the 0x004f0360 rebuild in this
// TU), else CMenuWidget_RenderBracketedGroupText (0x004f08f0 twin at
// 0x004f0bbd). thiscall(self, color) RET 4. Full asm 0x004f0b30..0x004f0bcf
// read THIS session (asm.py dump + 0x004f0bba tail; walk verified byte-exact:
// the loop advances EDI to string k+1's head while counting A, exit on
// A >= selectedIndex).
extern "C" void __attribute__((thiscall)) CMenuDropdownWidget_Slot0SyncTextAndRender_004f0b30(
    MenuWidget *self, uint32_t color)
{
    MenuWidgetEx *ex = (MenuWidgetEx *)self;
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;    // 004f0b38 MOV EAX,[EBP+0x38]
    if (cb) cb(self, 1);                               // 004f0b3f EDX=1 / 004f0b44 CALL EAX
    const uint8_t *p = (const uint8_t *)ex->listData;  // 004f0b46 ECX=[EBP+0x5c]; EDI=ECX
    int32_t a = 0;                                     // 004f0b49 XOR EAX,EAX
    if ((int16_t)self->selectedIndex > 0) {            // 004f0b4b CMP word [+0x8],0 / JLE skip
        for (;;) {
            if (*p) {                                  // 004f0b53 CMP byte [EDI],0
                do { ++p; } while (*p);                // 004f0b57..004f0b5d: MOV DL,[EDI+1]; INC EDI; CMP DL,0; JNZ -> stops ON NUL
            }
            uint8_t b = p[1]; ++p;                     // 004f0b5f first byte of the NEXT string
            if (!b) {                                  // double NUL: blob exhausted
                a = 0;                                 // 004f0b67
                self->selectedIndex = 0;               // 004f0b69 MOV word [+0x8],BX
                p = (const uint8_t *)ex->listData;     // 004f0b6d MOV EDI,ECX
            }
            ++a;                                       // 004f0b73
            if (a >= (int16_t)self->selectedIndex)     // 004f0b6f MOVSX reload / JL back
                break;
        }
    }
    size_t n = strlen((const char *)p) + 1;            // 004f0b78.. OR -1/SCASB/NOT = strlen+1
    memcpy(self->text, p, n);                          // 004f0b87.. copy into [+0x0c] buffer
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, self->fontId); // 004f0b96..0x004f0ba0
    if (!self->bracketStyle)                           // 004f0ba5 CMP byte [+0x7],0
        CMenuWidget_RenderAlignedText(self, color);    // 004f0bb1 CALL 0x004f0360 (rebuilt, direct)
    else
        CMenuWidget_RenderBracketedGroupText(self, color); // 004f0bc4 CALL 0x004f08f0 (rebuilt)
}

// Slot 0x0053d8c8 (entry 34 = slider vtable 0x53d8c0 entry 2, OnClick twin of
// CMenuWidget_OnClickDefault): Notify3 callback; enabled byte +0x11 == 0 OR no
// left press -> return -1 (0x004f16cc sets EAX=-1, RET 4). Otherwise create the
// 0x5c-byte slider popup through MenuEngine_CreateSliderPopup (0x004ec4e0,
// rebuilt in menu.cpp: thiscall(g_pMenuEngine_5bda78)), store widget->+0x30,
// popup+0x44 = ex.unk_59 (+0x59), popup+0x45 = fontId (+0x06), malloc(+0x64
// byte_64 + 1) into popup+0x3c with strcpy of the widget text, WORD popup+0x46
// = byte_64, call popup vtable entry 1 (0x53d7d8+0x04) with the +0x68 suffix
// string, then CMenuWidget_PositionPopupNearWidget(self, popup) (0x004f2010
// direct) and return -2. Full asm 0x004f1620..0x004f16d3 read THIS session
// (asm.py dump + 0x004f16b2 tail). EBP = popup is NOT null-checked by the
// original (004f165e straight into the +0x30 store) - kept that way.
extern "C" int __attribute__((thiscall)) CMenuSliderWidget_OnClickOpenPopup_004f1620(
    MenuWidget *self, uint32_t slotArg)
{
    (void)slotArg;
    MenuWidgetSlider *sl = (MenuWidgetSlider *)self;
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;    // 004f1625
    if (cb) cb(self, 3);                               // 004f162d EDX=3 / CALL EAX
    if (self->enabled == 0)                            // 004f1634 JZ 0x004f16cc
        return -1;                                     // 004f16cf OR EAX,-1
    if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) == 0)  // 004f1645 ECX imm / 004f164a
        return -1;
    typedef void *(__attribute__((thiscall)) *CreateSliderPopupFn)(void *);
    MenuTextInputPopup *pop = (MenuTextInputPopup *)   // 004f1653/004f1659 CALL 0x004ec4e0
        RE_FUNC(CreateSliderPopupFn, 0x004ec4e0)(g_pMenuEngine_5bda78);
    pop->base.unk_30 = self;                           // 004f1662 MOV [EBP+0x30],EBX
    ((uint8_t *)pop)[0x44] = sl->ex.unk_59;            // 004f1665/004f1668 (past MenuTextInputPopup's 0x44)
    ((uint8_t *)pop)[0x45] = self->fontId;             // 004f166b/004f166e
    char *buf = (char *)crt_malloc((size_t)sl->byte_64 + 1);  // 004f1671 INC DL / 004f1676 CALL 0x005230f0
    pop->unk_3c = buf;                                 // 004f1680 MOV [EBP+0x3c],EDX
    size_t n = strlen(self->text) + 1;                 // 004f1683.. SCASB of [+0x0c]
    memcpy(buf, self->text, n);                        // 004f1695.. MOVSD/MOVSB
    *(uint16_t *)((uint8_t *)pop + 0x46) = sl->byte_64; // 004f16a3 MOVZX / 004f16ab WORD store
    typedef void (__attribute__((thiscall)) *PopupSetSuffixFn)(void *, const char *);
    // MenuPopup::vtbl is a bare void* (menu_widgets.h) - index through void**:
    ((PopupSetSuffixFn)((void **)pop->base.vtbl)[1])(pop, sl->suffix);  // 004f16af [+0x68] / 004f16b5 CALL [EDX+0x4]
    CMenuWidget_PositionPopupNearWidget(self, &pop->base);   // 004f16bb CALL 0x004f2010 (rebuilt)
    return -2;                                         // 004f16c0 MOV EAX,0xfffffffe; RET 4
}

#endif // STRAT_STANDALONE (128-fix-13d batch 2)

// ---------------------------------------------------------------------------
// 128-fix-13d batch 3: multi-dropdown entry 0 + fort-selector OnClick.
// ---------------------------------------------------------------------------
#ifdef STRAT_STANDALONE

// Slot 0x0053d8e0 (fptr_0053d840 entry 40 = multi-column dropdown vtable
// 0x53d8e0 entry 0). Full asm 0x004f0bd0..0x004f0cce read THIS session.
// 0x004f0b30's twin (Notify1 + item-blob walk + text sync + font + bracket
// render split), then: select font byte_74 (+0x74), save the CFontManager
// cursor pair (+0x3310/+0x3314), call CFontManager_DrawWrappedTextBox
// (0x00500370) with the SECONDARY string secPtrs[selectedIndex] (SEC column)
// and the widget RECT +0x64..+0x70, restore the cursor, RET 4.
// Site call layout decoded byte-exact from 0x004f0c7b..0x004f0cad: pushed =
// flags 0, the 4 RECT dwords at [ESP] after SUB ESP,0x10, then EBX (arg1 =
// surface) and EAX (sec = text), matching font.cpp (text, surface, RECT, flags).
extern "C" void __attribute__((thiscall)) CMenuMultiColumnDropdownWidget_Slot0TextSyncAndSecondaryDraw_004f0bd0(
    MenuWidget *self, uint32_t arg1)
{
    MenuWidgetMultiDropdown *md = (MenuWidgetMultiDropdown *)self;
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;         // 004f0bd8
    if (cb) cb(self, 1);                                    // 004f0bdf EDX=1
    const uint8_t *p = (const uint8_t *)md->ex.listData;    // 004f0be6 ECX=[EBP+0x5c]
    int32_t a = 0;                                          // 004f0be9
    if ((int16_t)self->selectedIndex > 0) {                 // 004f0beb CMP word +0x8,0 / JLE
        for (;;) {
            if (*p) {                                       // 004f0bf3
                do { ++p; } while (*p);                     // 004f0bf8..004f0bfe: TEST DL,DL walk -> stops ON NUL
            }
            uint8_t b = p[1]; ++p;                          // 004f0c00
            if (!b) {                                       // 004f0c08 double NUL: reset
                a = 0;
                self->selectedIndex = 0;                    // 004f0c0a
                p = (const uint8_t *)md->ex.listData;       // 004f0c0e
            }
            ++a;                                            // 004f0c14
            if (a >= (int16_t)self->selectedIndex) break;   // 004f0c10 MOVSX reload / JL
        }
    }
    size_t n = strlen((const char *)p) + 1;                 // 004f0c19.. SCASB strlen+1
    memcpy(self->text, p, n);                               // 004f0c28.. copy into [+0x0c]
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, self->fontId); // 004f0c37..0x004f0c41
    if (!self->bracketStyle)                                // 004f0c46/0x004f0c52 PUSH arg1
        CMenuWidget_RenderAlignedText(self, arg1);          // 004f0c54 CALL 0x004f0360
    else
        CMenuWidget_RenderBracketedGroupText(self, arg1);   // 004f0c5b CALL 0x004f08f0
    CFontManager *fm = (CFontManager *)g_pFontManager_5b7e50;
    int32_t curX = fm->cursorX, curY = fm->cursorY;         // 004f0c6a/0x004f0c70 ESI/EDI save
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, md->byte_74);  // 004f0c66 DL=[+0x74]
    RECT rc;                                                // 004f0c83..0x004f0c9c 4 dwords +0x64
    rc.left = md->dword_64; rc.top = md->dword_68;
    rc.right = md->dword_6c; rc.bottom = md->dword_70;
    int32_t idx = (int16_t)self->selectedIndex;             // 004f0c9f MOVSX (post-reset value)
    // MenuWidgetMultiDropdown::secPtrs is a bare void* (menu_widgets.h) - the
    // 004f0ca3 index [EDX+ECX*4] addresses 4-byte slots: use a void** view.
    const char *sec = (const char *)((void **)md->secPtrs)[idx];  // 004f0ca3 [EBP+0x7c]
    typedef void (__attribute__((thiscall)) *DrawWrappedTextBoxSiteFn)(
        void *fm, const char *text, void *surfaceArg, RECT bounds, int32_t flags);
    RE_FUNC(DrawWrappedTextBoxSiteFn, 0x00500370)(
        g_pFontManager_5b7e50, sec, (void *)(uintptr_t)arg1, rc, 0);  // 004f0cad CALL 0x00500370
    fm->cursorX = curX; fm->cursorY = curY;                 // 004f0cb8/0x004f0cc4 restore
}                                                        // 004f0cce RET 4

// Slot 0x0053d8a8 (fptr_0053d840 entry 26 = fort-selector vtable 0x53d8a0
// entry 2, OnClick). Full asm 0x004f16e0..0x004f1854 read THIS session.
// Notify3; disabled or no left press -> -1 (0x004f184a). Create the dropdown
// popup via MenuEngine_CreateDropdownListPopup (0x004ec470, rebuilt, menu.cpp
// -0x30 owner, +0x40 fontNormal=5, +0x41 fontHighlight=6, WORD +0x4a <-
// +0x08 selected, WORD +0x04=0x405). malloc(fortCount*258+2) into +0x5c and
// malloc(fortCount*4) into popup+0x3c (004f174d-0x004f176e: ECX=cnt*0x81,
// LEA EDX,[ECX+ECX+2] -> 258*cnt+2). Walk the FortListEntry chain at +0x174:
// copy fileName(+0x104) into the blob, malloc(strlen(className+0x204)+1) copy
// into the items2 pointer array (+0x30c = next). Terminator NUL at the blob
// cursor (0x004f1820), popup vtable entry 1 with the blob, entry 4 with NO
// pushed arg (0x004f1833 - the original reads stack garbage for SetItemEnabled
// Flags' pointer; model passes NULL), PositionPopupNearWidget (0x004f2010),
// return 0. thiscall(self, slotArg) RET 4.
extern "C" int __attribute__((thiscall)) CMenuFortSelectorWidget_OnClickOpenPopup_004f16e0(
    MenuWidget *self, uint32_t slotArg)
{
    (void)slotArg;
    MenuWidgetFortSel *fs = (MenuWidgetFortSel *)self;
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;         // 004f16ed
    if (cb) cb(self, 3);                                    // 004f16f4 EDX=3
    if (self->enabled == 0)                                 // 004f16fb JZ 0x004f184a
        return -1;                                          // 004f184d OR EAX,-1
    if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) == 0)  // 004f170c/004f1711
        return -1;
    MenuDropdownPopup *pop = MenuEngine_CreateDropdownListPopup(g_pMenuEngine_5bda78); // 004f171e/004f1724
    pop->base.unk_30 = self;                                // 004f172f [ESI+0x30]=EDI
    pop->fontNormal = 5;                                    // 004f1732 [ESI+0x40]=5
    pop->fontHighlight = 6;                                 // 004f1736 [ESI+0x41]=6
    pop->selected = self->selectedIndex;                    // 004f173a AX=[EDI+8] / [ESI+0x4a]
    *(uint16_t *)((uint8_t *)pop + 0x04) = 0x405;           // 004f1742 MOV word [ESI+4],0x405
    uint32_t cnt = fs->fortCount;                           // 004f1748 [+0x64]
    uint8_t *items = (uint8_t *)crt_malloc(cnt * 258u + 2u); // 004f174b..0x004f175c
    fs->ex.listData = items;
    char **items2 = (char **)crt_malloc(cnt * 4u);          // 004f175f..0x004f176e
    pop->items2 = items2;                                   // 004f176e [ESI+0x3c]
    FortListEntry *e = fs->fortList;                        // 004f1771 [+0x174]
    uint8_t *w = items;                                     // 004f1777 EBP blob cursor
    char **w2 = items2;                                     // 004f177f local [ESP+0x10]
    if (e) {
        do {                                                // 004f1789 loop head
            size_t fl = strlen(e->fileName) + 1;            // 004f178f.. SCASB [+0x104]
            memcpy(w, e->fileName, fl);                     // 004f179c.. copy
            size_t cl = strlen(e->className) + 1;           // 004f17ac.. SCASB [+0x204]
            char *cn = (char *)crt_malloc(cl);              // 004f17bb/0x004f17c1
            *w2 = cn; w2 += 1;                              // 004f17cc store / 0x004f17f4 ADD +4
            memcpy(cn, e->className, cl);                   // 004f17c7..0x004f17eb copy
            w += fl;                                        // 004f17fb..0x004f180e (re-SCASB
            e = e->next;                                    // 004f1803 [+0x30c]; LEA EBP,+strlen+1)
        } while (e);
    }
    *w = 0;                                                 // 0x004f1820 MOV byte [EBP],0
    typedef void (__attribute__((thiscall)) *PopSetItemsFn)(void *, uint8_t *);
    typedef void (__attribute__((thiscall)) *PopSetFlagsFn)(void *);
    void **pvtbl = (void **)pop->base.vtbl;                 // 0x004f1827 MOV EDX,[ESI]
    ((PopSetItemsFn)pvtbl[1])(pop, items);                  // 0x004f182c CALL [EDX+0x4]
    // F9a/A921s fix: 004f182f-33 (MOV EDX,[ESI]; MOV ECX,ESI; CALL [EDX+0x10])
    // pushes NO stack argument, and 004f1836 PUSH ESI follows with no ADD ESP,4
    // -> the target RETs 0. The old (pop, 0) pushed 4 bytes the callee never
    // pops, corrupting our frame; call with ECX=pop only.
    ((PopSetFlagsFn)pvtbl[4])(pop);
    CMenuWidget_PositionPopupNearWidget(self, &pop->base);  // 0x004f1839 CALL 0x004f2010
    return 0;                                               // 0x004f183e XOR EAX; RET 4
}

// Slot 0x0053d8a0 (fptr_0053d840 entry 24 = fort-selector vtable 0x53d8a0
// entry 0; next code CMenuPageLinkWidget_OnClick 0x004f1110 so the body ends at 0x004f110c - read IN
// FULL THIS session). Notify1; rescan the forts dir via
// FortSelector_ScanFortsDirectoryAndBuildList (0x004f2540, rebuilt in
// menu.cpp); walk the +0x174 list `selectedIndex` steps via +0x30c; when the
// walk lands on NULL build ONE fallback FortListEntry (crt_operator_new
// 0x314, zeroes +0x30c/+0x308/+0x310 and NULs +0x04/+0x104/+0x204, stores to
// +0x174, copies the .rdata fallback strings 0x0056c8e4 -> fileName,
// 0x0056c8c8 -> className, classId=0, fortCount(+0x64)=1); then strcpy
// fileName -> widget text buffer, className -> currentClass (+0x71), select
// the +0x06 font, and render bracketStyle==0 ? RenderAlignedText :
// RenderBracketedGroupText with the slot arg (color). thiscall RET 4.
// A NULL list head with selectedIndex > 0 faults in the original (walk
// through NULL) - mirrored, and crt_operator_new NULL is not checked (the
// 004f1008 copy through NULL+0x104 faults like the original).
extern "C" void __attribute__((thiscall)) CMenuFortSelectorWidget_Slot0RefreshAndRender_004f0f90(
    MenuWidget *self, uint32_t color)
{
    MenuWidgetFortSel *fs = (MenuWidgetFortSel *)self;
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;        // 004f0f98
    if (cb) cb(self, 1);                                   // 004f0f9f EDX=1 / CALL EAX
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f2540)(self); // 004f0fa8
    int32_t steps = (int16_t)self->selectedIndex;          // 004f0fad MOVSX word [+0x8]
    FortListEntry *e = fs->fortList;                       // 004f0fb1 [+0x174]
    if (steps > 0) {                                       // 004f0fb7 JLE skip
        do { e = e->next; --steps; } while (steps);        // 004f0fbb..0x004f0fc2 (NULL steps fault)
    }
    if (e == 0) {                                          // 004f0fc4 CMP EDX,0 / JNZ found
        e = (FortListEntry *)crt_operator_new(0x314);      // 004f0fd1 CALL 0x00523420
        if (e) {                                           // 004f0fdb JZ -> EAX=0
            e->next = 0; e->prev = 0; e->unk_310 = 0;      // 004f0fd9..0x004f0fef
            e->className[0] = 0; e->fileName[0] = 0; e->path[0] = 0; // +0x204/+0x104/+0x04 bytes
        }
        fs->fortList = e;                                  // 004f1002
        strcpy(e->fileName, (const char *)(uintptr_t)0x0056c8e4);  // 004f1008.. SCASB/MOVSD
        strcpy(e->className, (const char *)(uintptr_t)0x0056c8c8); // 004f1032..
        e->classId = 0;                                    // 004f1064 MOV [ECX],EBX
        e->next = 0;                                       // 004f106c
        e->prev = 0;                                       // 004f1078
        fs->fortCount = 1;                                 // 004f1084 MOV [+0x64],1
    }
    strcpy(self->text, e->fileName);                       // 004f108b.. copy to [+0x0c]
    strcpy(fs->currentClass, e->className);                // 004f10b1.. LEA EDX,[EBP+0x71]
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, self->fontId); // 004f10d5..0x004f10df
    if (!self->bracketStyle)                               // 004f10e4 / 0x004f10fc twin
        CMenuWidget_RenderAlignedText(self, color);        // 004f10f0 CALL 0x004f0360
    else
        CMenuWidget_RenderBracketedGroupText(self, color); // 004f1103 CALL 0x004f08f0
}

// Slot 0x0053d860 (fptr_0053d840 entry 8 = file-list-box vtable 0x53d860
// entry 0). Full asm 0x004f0d30..0x004f0f66 read THIS session (asm.py 165 +
// 45-line tail; the jump table 0x004f0f6c..0x004f0f83 read via Ghidra
// read_memory: entries {0x004f0dea,0x004f0dea,0x004f0e18,0x004f0e18,
// 0x004f0e46,0x004f0e46} - boxType 0/1, 2/3, 4/5 paired, >5 skips the block).
// Layout pass: SelectAndLoadFont(5); renderedHeight(+0x34) = h-12-2*
// (engine+0x2fc) (004f0d44..0x004f0d6a), round that down to a multiple of the
// current font's signed line-height byte at font+0x21d (IDIV, subtract
// remainder - a zero/signed line height faults in the original, mirrored),
// maxVisibleRows(+0x5c) = height/lineH + 1; boxRect(+0x6c) = { rectX(+0x28),
// rectY(+0x2c), rectX+renderedWidth(+0x30), rectY+h+2*(engine+0x2fc)+0xc }
// and +0x34 takes that h+2*v+0xc; then the boxType(+0x54) switch writes
// extName(+0x4a) from the .rdata patterns 0x005678c0/0x0056c8c0/0x0056c8b8
// and title(+0x50) = g_forFilePath_5bd970 / g_defFilePath_5bbe68 /
// g_szFortSearchPath_5b7ee0 (cases 0/1, 2/3, 4/5; default leaves both);
// filenameWidget(+0x84) search when 0 (0x004f0e72): engine+0x10c object's
// +0x20 first-widget chain (+0x3c walk) for the first widget with type byte
// (+0x05)==7; when found: g_MenuStringBuffer(0x005bd820) = its +0x0c text
// then append (strcat) self->extName; if g_unk_5bc200==0: selIndex(+0x64)=-3;
// entries(+0x7c) = ScanDirectoryAndBuildSortedFileList(title, extName,
// &totalItems(+0x58)) (0x004f3090 fastcall RET 4); DrawListBoxBorders
// (0x004f2b40 fastcall boxRect,surface); RenderFileItems (0x004f3570) and
// RenderHeaderTitle (0x004f39f0) with the slot arg as surface; global
// [0x005b7a78] = title; selectedEntry(+0x80) = entries when NULL; RET 4.
extern "C" void __attribute__((thiscall)) CMenuFileListBoxWidget_Slot0LayoutAndRender_004f0d30(
    MenuWidget *self, void *surface)
{
    MenuWidgetFileListBox *fl = (MenuWidgetFileListBox *)self;
    UiSkin *skin = g_pMenuEngine_5bda78;
    CFontManager *fm = (CFontManager *)g_pFontManager_5b7e50;
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;         // 004f0d35
    if (cb) cb(self, 1);                                    // 004f0d3d EDX=1
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 5); // 004f0d4a PUSH 0x5
    int32_t enginePad = *(int32_t *)((uint8_t *)skin + 0x2fc); // 004f0d5e
    int32_t h = fl->base.renderedHeight - 12 - 2 * enginePad;   // 004f0d56..0x004f0d6a
    fl->base.renderedHeight = h;
    int32_t lineH = (int8_t)((const uint8_t *)fm->currentFont)[0x21d]; // 004f0d79 MOVSX byte
    h -= h % lineH;                                         // 004f0d80..0x004f0d87 IDIV/rem
    fl->base.renderedHeight = h;
    fl->maxVisibleRows = h / lineH + 1;                     // 004f0d8a..0x004f0da1
    h += 2 * enginePad + 0xc;                               // 004f0db3..0x004f0dba EBP
    fl->base.renderedHeight = h;                            // 004f0dc1
    fl->boxRect.left = fl->base.rectX;                      // 004f0dcc/0x004f0dcf
    fl->boxRect.top = fl->base.rectY;                       // 004f0db7/0x004f0dbc
    fl->boxRect.right = fl->base.rectX + fl->base.renderedWidth;  // 004f0db0/0x004f0dd2/0x004f0dd7
    fl->boxRect.bottom = fl->base.rectY + h;                // 004f0dc4/0x004f0dc9
    switch (fl->boxType) {                                  // 004f0dda CMP/JA + table
    case 0: case 1:                                         // 0x004f0dea
        strcpy(fl->extName, (const char *)(uintptr_t)0x005678c0);
        fl->title = g_forFilePath_5bd970;                   // 004f0e0f
        break;
    case 2: case 3:                                         // 0x004f0e18
        strcpy(fl->extName, (const char *)(uintptr_t)0x0056c8c0);
        fl->title = g_defFilePath_5bbe68;                   // 004f0e3d
        break;
    case 4: case 5:                                         // 0x004f0e46
        strcpy(fl->extName, (const char *)(uintptr_t)0x0056c8b8);
        fl->title = g_szFortSearchPath_5b7ee0;              // 004f0e6b
        break;
    default: break;                                         // 0x004f0e72 (JA path)
    }
    if (fl->filenameWidget == 0) {                          // 0x004f0e72
        fl->filenameWidget = 0;                             // 004f0e7c
        void *page = *(void **)((uint8_t *)skin + 0x10c);   // 004f0e8c (NULL faults at +0x20, as original)
        void *chain = *(void **)((uint8_t *)page + 0x20);   // 004f0e92 firstWidget
        while (chain) {                                     // 004f0e95 JZ
            if (((const uint8_t *)chain)[5] == 7) break;    // 004f0e9b CMP [EAX+5],CL(7)
            chain = *(void **)((uint8_t *)chain + 0x3c);    // 004f0ea0 sibling
        }
        if (chain) fl->filenameWidget = (MenuWidget *)chain; // 004f0ea9
    }
    if (fl->filenameWidget) {                               // 0x004f0eaf JZ 0x004f0f07
        strcpy(g_MenuStringBuffer, fl->filenameWidget->text); // 0x004f0eb9..0x004f0edc
        strcat(g_MenuStringBuffer, fl->extName);            // 0x004f0ede..0x004f0f05
        // (SCASB dest end, DEC EDI, copy strlen(ext)+1 - exactly strcat)
    }
    if (g_unk_5bc200 == 0)                                  // 0x004f0f07..0x004f0f0e
        fl->selIndex = -3;                                  // 004f0f10
    fl->entries = (FortListEntry *)RE_FUNC(
        void *(__attribute__((fastcall)) *)(const char *, const char *, int32_t *),
        0x004f3090)(fl->title, fl->extName, &fl->totalItems); // 004f0f17..0x004f0f2e
    RE_FUNC(void (__attribute__((fastcall)) *)(const RECT *, void *),
            0x004f2b40)(&fl->boxRect, surface);             // 004f0f31 (ECX=EBP=+0x6c, EDX=surf)
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *),
            0x004f3570)(self, surface);                     // 004f0f39
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *),
            0x004f39f0)(self, surface);                     // 004f0f41
    RE_GLOBAL(void *, 0x005b7a78) = fl->title;              // 004f0f49
    if (fl->selectedEntry == 0)                             // 0x004f0f57
        fl->selectedEntry = fl->entries;                    // 004f0f5c/0x004f0f5f
}                                                        // 0x004f0f66 RET 4

// 2-byte-pair compare idiom 0x004f19be..0x004f19e2: bytes equal until a shared
// NUL -> 0 (match); any mismatch -> EAX = ±1 (non-zero, the sign is not used at
// the only consumer 0x004f19e7 JNZ). Returns 0 on "a starts with b's bytes
// including b's NUL".
static int prefixEqInclNul_004f19be(const char *a, const char *b)
{
    for (;;) {
        if (*a != *b) return 1;
        if (*a == 0) return 0;
        ++a; ++b;
        if (*a != *b) return 1;
        if (*a == 0) return 0;
        ++a; ++b;
    }
}

// Slot 0x0053d868 (fptr_0053d840 entry 10 = file-list-box vtable 0x53d860
// entry 2). Full asm 0x004f1860..0x004f1aca read THIS session (asm.py 150 +
// 80-line tail; next code CMenuActionWidget_RenderHighlighted 0x004f1ad0). Notify3; !enabled -> -1. Mouse-wheel
// scroll/select: if FM_IsLeftDown() and the cursor Y [0x005b7878] (F9b: NOT
// UiSkin+0x2fc - 004f1895/004f18c8 both read the global) wheel pos <
// boxRect.bottom(+0x78)-6: SelectAndLoadFont(5), lineH = signed byte at
// currentFont+0x21d, k = number of lineH steps from box top(+0x70)+lineH+6
// staying below the wheel pos (0x004f18d2..0x004f18db), and: k==0 with
// upArrowFlag(+0x48) -> scrollOffset(+0x60)--, row=-1; k==maxVisibleRows
// (+0x5c)-1 with downArrowFlag(+0x49) -> scrollOffset++, row=-2; else
// r = scrollOffset+k (-1 more when upArrowFlag), walk entries(+0x7c) r steps
// via +0x30c with NULL bail; on hit: selIndex(+0x64)=r, selectedEntry=entry,
// and when g_unk_5bc200 != entry && filenameWidget(+0x84) && classId >= 0:
// UpdateSelectedFileLabel(self, fileName+4) (0x004f3b50, rebuilt menu.cpp),
// or when fileName starts "..\\" (0x0056c8f8, read THIS session): strip
// title's last '\\' component in place (0x004f19eb..0x004f1a40) and rebuild
// the list (ScanDirectoryAndBuildSortedFileList, scrollOffset=0, selIndex=-3,
// selectedEntry=0, g_unk_5bc200=0); then g_unk_5bc200 = selectedEntry
// (0x004f1963). On the skip paths ESI (row) comes from the PUSH ECX slot at
// 004f1860 (ECX = self): 004f1971 MOV ESI,[ESP+0x10] with ESP = E-0x14 (5
// pushes in flight) reads that written cell back, so row = self there, never
// -1/-2 - a plain left click on a ".." entry takes the parent-dir arm.
// (The old "never-written, fixed -1" note was a PUSH miscount.) Then if
// FM_GetLeftPress && row not in {-1,-2} && selectedEntry && its classId == -2
// -> the ".." parent-dir branch. Draw pair RenderFileItems/RenderHeaderTitle
// with the surface UiSkin+0x12c, a second pair with +0x128, UiSkin+0x10=0,
// always return -1 (0x004f1ac5 OR EAX,-1; RET 4, PUSH ECX local popped by
// POP ECX).
extern "C" int __attribute__((thiscall)) CMenuFileListBoxWidget_Slot2WheelAndClickSelect_004f1860(
    MenuWidget *self, uint32_t slotArg)
{
    (void)slotArg;                                     // 004f1860 PUSH ECX: no site writes/reads it
    MenuWidgetFileListBox *fl = (MenuWidgetFileListBox *)self;
    // 1128 r2_s0385 #1 FIXED: 1998 has NO entry load for either global: [0x005b7e50] is
    // loaded at 004f18a6 and again at 004f18b3 AFTER SelectAndLoadFont, and [0x005bda78]
    // only at 004f1a6a / 004f1a7e / 004f1a92 / 004f1aa5 / 004f1ab9 (once per use).
    // Load them at those sites instead of caching here.
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;    // 004f1869
    if (cb) cb(self, 3);                               // 004f1870 EDX=3
    if (!self->enabled) return -1;                     // 004f1877 JZ 0x004f1ac2 (OR EAX,-1)
    int32_t row = (int32_t)(uintptr_t)self;            // 004f1860 PUSH ECX (ECX = self) WRITES this
                                       // slot; 004f1971 MOV ESI,[ESP+0x10] with ESP = E-0x14 (PUSH
                                       // ECX/EBX/EBP/ESI/EDI at 004f1860-68) reads it back: on the
                                       // no-wheel paths row = self, never -1/-2
    // FM_IsLeftDown 0x004e1730: cdecl(void), ECX=0x5b9cdc set at 004f1880 (menu.cpp:2065
    // same spelling; thiscall-with-ECX is not used by the callee per its rebuild):
    int32_t wheelDown = RE_FUNC(int (__attribute__((cdecl)) *)(void), 0x004e1730)();
    // 1128 r2_s0385 #2 FIXED: g_CursorY_5b7878 is read at 004f1895, AFTER the CALL at
    // 0x004f1885 and only when the TEST EAX,EAX at 004f188a passes (was cached before).
    if (wheelDown != 0 && g_CursorY_5b7878 < fl->boxRect.bottom - 6) {  // 004f1892..0x004f18a0
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 5);  // 004f18a6/0x004f18ac
        CFontManager *fm = (CFontManager *)g_pFontManager_5b7e50;  // 004f18b3 RELOAD after the call
        int32_t lineH = (int8_t)((const uint8_t *)fm->currentFont)[0x21d]; // 004f18c1 MOVSX
        int32_t y = fl->boxRect.top + lineH + 6;       // 004f18b9 [+0x70] / 004f18ce LEA +6
        int32_t k = 0;                                 // 004f18bc XOR ESI
        int32_t wheelY = g_CursorY_5b7878;             // 004f18c8 MOV EDX,[0x005b7878] (2nd read)
        while (y < wheelY) { y += lineH; ++k; }        // 004f18d2 JGE / 0x004f18d6 loop
        if (k == 0) {                                  // 004f18dd
            if (fl->upArrowFlag) {                     // 004f18e1 CMP [+0x48],0
                fl->scrollOffset -= 1;                 // 004f18ec
                row = -1;                              // 004f18e9 OR ESI,-1
                goto draw;                             // 004f18f0
            }
        }
        if (k == fl->maxVisibleRows - 1) {             // 004f18f5 CMP ESI,[+0x5c]-1
            if (fl->downArrowFlag) {                   // 004f18fd
                fl->scrollOffset += 1;                 // 004f190b
                row = -2;                              // 004f1905
                goto draw;                             // 004f190e
            }
        }
        int32_t r = fl->scrollOffset + k;              // 004f1910..0x004f1916 ADD ESI,ECX
        if (fl->upArrowFlag) r -= 1;                   // 004f1918..0x004f191c DEC ESI
        row = r;                                       // ESI = r from 0x004f191c on (F9b/A921s):
                                       // the walk bails 004f1928/004f1937 JMP draw with ESI = r
        FortListEntry *e = fl->entries;                // 004f191d [+0x7c]
        int32_t c = 0;                                 // 004f1920 XOR ECX
        if (r > 0) {                                   // 004f1924 JLE 0x004f1935
            for (;;) {
                if (e == 0) goto draw;                 // 004f1928 JZ 0x004f1975 (no g store!)
                e = e->next;                           // 004f192a
                ++c;
                if (c >= r) break;                     // 004f1933 JL back
            }
        }
        if (e == 0) goto draw;                         // 004f1937 JZ 0x004f1975
        fl->selIndex = r;                              // 004f1939
        fl->selectedEntry = e;                         // 004f193c
        if (g_unk_5bc200 != e && fl->filenameWidget && e->classId >= 0)  // 004f1942..0x004f1954
            RE_FUNC(void (__attribute__((thiscall)) *)(void *, char *),
                    0x004f3b50)(self, e->fileName);    // 004f1956 ADD EAX,0x104 / 0x004f195e CALL
        g_unk_5bc200 = fl->selectedEntry;              // 0x004f1963..0x004f1969 (re-reads +0x80)
    }
draw:                                                   // 0x004f1975
    if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0  // 0x004f1975..0x004f1984
        && row != -1 && row != -2                     // 0x004f198a / 0x004f1993
        && fl->selectedEntry && fl->selectedEntry->classId == -2) {    // 0x004f199c..0x004f19ad
        if (prefixEqInclNul_004f19be(fl->selectedEntry->fileName,
                                     (const char *)(uintptr_t)0x0056c8f8) == 0) {
            // ".." row clicked: parent-dir strip of title (0x004f19eb..0x004f1a40)
            // and a full rebuild (0x004f1a42..0x004f1a64).
            char *t = fl->title;
            size_t L = strlen(t);                      // 004f19f0..0x004f19fb NUL index scan
            t[L - 1] = 0;                              // 004f19fd drop the final '\\'
            char *p = t + L - 2;                       // 004f1a01..0x004f1a07 SUB EAX,2
            if (*p != '\\') {                          // 004f1a0c JZ: already at a separator
                for (;;) {
                    *p = 0;                            // 004f1a0e
                    --p;
                    if (*p == '\\') break;             // 004f1a1a..0x004f1a1d CMP DL,0x5c
                }
            }
        } else {
            strcpy(fl->title, fl->selectedEntry->path); // 0x004f1a21 ADD EDI,4 = +0x04 path,
                                        // 0x004f1a24..0x004f1a40 SCASB+MOVSD copy into +0x50 title
        }
        // Both arms converge at 0x004f1a42 (004f1a0c JZ, 004f1a1f JMP, and the
        // copy at 004f1a40 falls straight through) - F9b/A921s: the rebuild and
        // the four resets belong to the ".." arm AND the path-copy arm.
        fl->entries = (FortListEntry *)RE_FUNC(    // 004f1a42..0x004f1a51
            void *(__attribute__((fastcall)) *)(const char *, const char *, int32_t *),
            0x004f3090)(fl->title, fl->extName, &fl->totalItems);
        fl->scrollOffset = 0;                      // 004f1a54
        fl->selIndex = -3;                         // 004f1a57
        fl->selectedEntry = 0;                     // 004f1a5e
        g_unk_5bc200 = 0;                          // 004f1a64
    }
    // 1128 r2_s0385 #1: the global is re-loaded before EVERY use (asm THIS session):
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x004f3570)(   // 004f1a6a MOV EDX,
        self, *(void **)((uint8_t *)g_pMenuEngine_5bda78 + 0x12c));            // [0x5bda78] +0x12c
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x004f39f0)(   // 004f1a7e reload
        self, *(void **)((uint8_t *)g_pMenuEngine_5bda78 + 0x12c));
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x004f3570)(   // 004f1a92 reload
        self, *(void **)((uint8_t *)g_pMenuEngine_5bda78 + 0x128));
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x004f39f0)(   // 004f1aa5 reload
        self, *(void **)((uint8_t *)g_pMenuEngine_5bda78 + 0x128));
    *(int32_t *)((uint8_t *)g_pMenuEngine_5bda78 + 0x10) = 0; // 004f1ab9 reload / 0x004f1abf store
    return -1;                                        // 0x004f1ac2.. RET 4
}

// Slot 0x0053d948 (fptr_0053d840 entry 66 = action vtable 0x53d940 entry 2):
// the "clicked action button" dispatcher on MenuWidgetAction::returnCode
// (+0x64). Full asm 0x004f1170..0x004f14e8 read THIS session (asm.py 150 +
// 90-line dump; the 0x004f14ec jump table read via Ghidra read_memory:
// {0x004f11a8,0x004f12e3,0x004f1355,0x004f14a7,0x004f14c9 x3} = cases 0,1,2,
// 3,4..6). Notify3; !enabled or returnCode > 6 -> -1 (0x004f14db).
//  case 0 (0x004f11a8): selected fort g_unk_5bc200 == 0 -> -1; else the
//    "start mission" block: MissionSpawnParams at ESP+0x10.. (PUSH-order
//    decoded: the LEA ECX,[ESP+0x14] rests on the earlier PUSH EBX, so
//    params = [+0x10] g->path NAME, +0x04 pos_x1fc, +0x08 pos_z200,
//    +0x0c heading20c, +0x10 team2a0, +0x14 spawnType 0x3fd7ef01, and
//    [+0x2c]=0 zeroed; fields not written stay 0 per the uninit rule);
//    [[5bde80]]+0x1f8=0 BEFORE CFortress_Shutdown (thiscall RET 0, menu.cpp
//    macro convention), then CFortress_InitFromSpawn(thiscall (params,-1.0f,
//    0) RET 0xc) on g_FortressFreeList[0x574cc0] read BEFORE the shutdown
//    (RE_NOTES sessions_001_050 quirk, same order here); mgr+0x38=1; the
//    g_pGameModeState_5b78d0 copies (+0x164/+0x168 <- [esi+0x318], +0x119
//    <- [esi+0x1d79], +0x16c=0, +0x15 <- [esi+0x1d78], +0x11c/+0x11d <-
//    ftol([esi+0x1d74])/ftol([[esi+0xbc]+0x54c]) each DEC AL, +0x11e=0);
//    g_unk_5bc200=0; return 2.
//  case 1 (0x004f12e3): no left press or no selection -> -1; classId < 0:
//    engine==0 -> -1, else MenuEngine_PlayMenuSoundEffect(engine,1,4)
//    (0x004ec220 RET 8) and return -1; classId >= 0: confirm popup
//    (0x004ec540) with +0x30=self, +0x44=0, +0x45=1, WORD +0x04=0x405,
//    byte +0x38=0xa; shared tail: vtable entry 1(&nameBuf),
//    PositionPopupNearWidget, return -2 (nameBuf: original leaves it
//    UNWRITTEN in cases 1/2-popup path - fixed zeroed here per rule).
//  case 2 (0x004f1355): no press -> -1; selection != 0: same confirm popup
//    with byte +0x38=0xb (overwrite confirm) -> shared tail; selection == 0
//    (0x004f13b9 "save viewed fort"): strcpy [[5bde80]]+0x2ed =
//    g_MenuStringBuffer, then NUL at +0x2e9+(int8_t)strlen(name); nameBuf =
//    the char* at [0x005b7a78] then append g_MenuStringBuffer (strcat
//    idiom); [[mgr]]+0x318 = gamestate+0x164; Fortress_SaveFortFile
//    (0x0042a520 thiscall RET 4); gamestate+0x11e=0; return 2.
//  case 3 (0x004f14a7): g_wCurrentBiomeId(0x005bb400)=1, g_nGameType_5b9a1c=1,
//    return 3.  cases 4..6 (0x004f14c9): return -2.
// thiscall RET 4 (slot arg never read); frame ADD ESP,0x124 undone.
extern "C" int __attribute__((thiscall)) CMenuActionWidget_ModeSwitchOnClick_004f1170(
    MenuWidget *self, uint32_t slotArg)
{
    (void)slotArg;
    MenuWidgetAction *aw = (MenuWidgetAction *)self;
    char nameBuf[0xf4];                                   // ESP+0x30..0x124 local area
    memset(nameBuf, 0, sizeof nameBuf);                   // original: UNWRITTEN in the popup
                                        // paths (0x004f1399 passes &nameBuf) - fixed 0 per rule
    MenuWidgetCb cb = (MenuWidgetCb)self->callback;       // 004f117e
    if (cb) cb(self, 3);                                  // 004f1185 EDX=3
    if (!self->enabled) return -1;                        // 004f118c JZ 0x004f14db
    uint32_t mode = (uint32_t)aw->returnCode;             // 004f1195 [+0x64]
    if (mode > 6u) return -1;                             // 004f1198 CMP/JA + table 0x004f14ec
    switch (mode) {
    case 0u: {                                            // 0x004f11a8 start mission
        FortListEntry *g = g_unk_5bc200;
        if (!g) return -1;                                // 004f11af
        uint8_t *mgr = (uint8_t *)g_pCameraController_5bde80;
        void *spawn = (void *)g_FortressFreeList;         // 1126 #12: 0x004f11c5 MOV ESI,[0x00574cc0]
                                                          // BEFORE the CFortress_Shutdown CALL at
                                                          // 0x004f1212 (that call re-links the free
                                                          // list), ESI is the InitFromSpawn this at
                                                          // 0x004f1222
        uint8_t *fort = *(uint8_t **)mgr;                 // 004f11cb (the viewed fortress)
        MissionSpawnParams sp;
        memset(&sp, 0, sizeof sp);                        // uninit rule; fields below written
        sp.name = g->path;                                // ESP+0x10 (004f11bc, after PUSH EBX)
        sp.posX = *(float *)(fort + 0x1fc);               // 004f11d3 (params+0x04)
        sp.posZ = *(float *)(fort + 0x200);               // 004f11df
        sp.heading = *(float *)(fort + 0x20c);            // 004f11eb
        sp.team = *(int32_t *)(fort + 0x2a0);             // 004f11f7... (params+0x10)
        sp.spawnType = 0x3fd7ef01u;                       // 004f11f7
        *(uint32_t *)(fort + 0x1f8) = 0;                  // 004f1205 BEFORE shutdown (quirk kept)
        RE_FUNC(void (__attribute__((thiscall)) *)(void *),
                0x0042d870)(fort);                        // CFortress_Shutdown RET 0 (menu.cpp conv)
        RE_FUNC(void (__attribute__((thiscall)) *)(void *, MissionSpawnParams *, float, int),
                0x0042cf50)(spawn, &sp, -1.0f, 0);        // CFortress_InitFromSpawn RET 0xc
        // 1128 r2_s0382 #2 FIXED: 0x004f1229 MOV EAX,[0x005bde80] re-reads the global AFTER
        // both calls, so the +0x38 store must use that load, not `mgr` cached at entry.
        *(uint32_t *)((uint8_t *)g_pCameraController_5bde80 + 0x38) = 1; // 004f1229..0x004f122e
        uint8_t *gs = g_pGameModeState_5b78d0;
        *(uint32_t *)(gs + 0x164) = *(uint32_t *)((uint8_t *)spawn + 0x318); // 004f1235..0x004f1240
        // F9a/A921r fix: spawn+0x318 is copied to BOTH gs+0x164 (004f123a/40)
        // and gs+0x168 (004f124c MOV ECX,[ESI+0x318] / 004f1252 MOV [EDX+0x168],ECX).
        *(uint32_t *)(gs + 0x168) = *(uint32_t *)((uint8_t *)spawn + 0x318); // 004f1246..0x004f1252
        *(uint32_t *)(gs + 0x16c) = 0;                    // 004f1270
        gs[0x119] = ((uint8_t *)spawn)[0x1d79];           // 004f125e/0x004f1264
        gs[0x15] = ((uint8_t *)spawn)[0x1d78];            // 004f127c/0x004f1282
        // __ftol 0x005283d0 via Comp_Ftol (component.h); only AL used (DEC AL)
        gs[0x11c] = (uint8_t)(Comp_Ftol((long double)*(float *)((uint8_t *)spawn + 0x1d74)) - 1);
                                        // 004f1285 FLD / 0x004f128b ftol / 0x004f1296 DEC AL
        uint8_t *sub = *(uint8_t **)((uint8_t *)spawn + 0xbc);   // 004f129e
        // F9a/A921r fix: DOUBLE dereference - 004f12a4 MOV ECX,[EAX+0x54c] then
        // 004f12aa FLD dword ptr [ECX + 0xc]: the float is at def+0xc.
        uint8_t *def = *(uint8_t **)(sub + 0x54c);               // 004f12a4
        gs[0x11d] = (uint8_t)(Comp_Ftol((long double)*(float *)(def + 0xc)) - 1); // 004f12ad..0x004f12ba
        gs[0x11e] = 0;                                    // 004f12c5
        g_unk_5bc200 = 0;                                 // 004f12cb
        return 2;                                         // 004f12d1
    }
    case 1u: {                                            // 0x004f12e3 start-confirm popup
        if (!FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) return -1; // 004f12eb
        FortListEntry *g = g_unk_5bc200;                  // 004f12f8
        if (!g) return -1;
        if (g->classId < 0) {                             // 004f1305 / 004f130f JL
            if (!g_pMenuEngine_5bda78) return -1;         // 004f1309/0x004f1336 JZ tail
            RE_FUNC(void (__attribute__((thiscall)) *)(void *, int, int),
                    0x004ec220)(g_pMenuEngine_5bda78, 1, 4);  // PlayMenuSoundEffect RET 8
            return -1;                                    // 0x004f1345 OR EAX,-1
        }
        MenuConfirmPopup *pop = RE_FUNC(
            MenuConfirmPopup *(__attribute__((thiscall)) *)(void *),
            0x004ec540)(g_pMenuEngine_5bda78);            // CreateConfirmPopup (004f1311)
        pop->base.unk_30 = self;                          // 004f131e
        ((uint8_t *)pop)[0x44] = 0;                       // 004f1321 (Confirm fontA byte)
        ((uint8_t *)pop)[0x45] = 1;                       // 004f1324
        *(uint16_t *)((uint8_t *)pop + 0x04) = 0x405;     // 004f1328
        *(uint8_t *)((uint8_t *)pop + 0x38) = 0xa;        // 004f132e kind 10
        typedef void (__attribute__((thiscall)) *ConfirmSetupFn)(void *, void *);
        ((ConfirmSetupFn)((void **)pop->base.vtbl)[1])(pop, nameBuf); // 0x004f1399..0x004f139c
        CMenuWidget_PositionPopupNearWidget(self, &pop->base);        // 0x004f13a2
        return -2;                                        // 0x004f13a7
    }
    case 2u: {                                            // 0x004f1355 save/overwrite
        if (!FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) return -1; // 004f135d
        FortListEntry *g = g_unk_5bc200;                  // 004f136a
        if (g) {
            MenuConfirmPopup *pop = RE_FUNC(
                MenuConfirmPopup *(__attribute__((thiscall)) *)(void *),
                0x004ec540)(g_pMenuEngine_5bda78);        // 004f1378
            pop->base.unk_30 = self;                      // 004f1385
            ((uint8_t *)pop)[0x44] = 0;                   // 004f1388
            ((uint8_t *)pop)[0x45] = 1;                   // 004f138b
            *(uint16_t *)((uint8_t *)pop + 0x04) = 0x405; // 004f138f
            *(uint8_t *)((uint8_t *)pop + 0x38) = 0xb;    // 004f1395 kind 11
            typedef void (__attribute__((thiscall)) *ConfirmSetupFn2)(void *, void *);
            ((ConfirmSetupFn2)((void **)pop->base.vtbl)[1])(pop, nameBuf); // 0x004f1399
            CMenuWidget_PositionPopupNearWidget(self, &pop->base);
            return -2;
        }
        // 0x004f13b9: save the viewed fortress under the list-box name.
        uint8_t *mgr = (uint8_t *)g_pCameraController_5bde80;   // 004f13b9
        uint8_t *fort = *(uint8_t **)mgr;                 // 004f13c4
        strcpy((char *)(fort + 0x2ed), g_MenuStringBuffer);      // 004f13c9..0x004f13e9
        int8_t nmLen = (int8_t)strlen((const char *)(fort + 0x2ed));  // 004f13eb..0x004f1401
        fort[(int32_t)nmLen + 0x2e9] = 0;                 // 004f1407 (offset +0x2e9 kept)
        strcpy(nameBuf, RE_GLOBAL(char *, 0x005b7a78));   // 004f140e..0x004f1436 (title stored
                                        // by 0x004f0d30)
        strcat(nameBuf, g_MenuStringBuffer);              // 004f1438..0x004f1463 (SCASB dest end,
                                        // DEC EDI, copy strlen(g)+1 - exactly strcat)
        uint8_t *gs2 = g_pGameModeState_5b78d0;           // 004f1465
        *(uint32_t *)(fort + 0x318) = *(uint32_t *)(gs2 + 0x164);  // 004f146b..0x004f1473
        RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, const char *),
                0x0042a520)(fort, nameBuf);              // Fortress_SaveFortFile RET 4 (004f1485)
        gs2[0x11e] = 0;                                  // 004f148f
        return 2;                                        // 004f1495
    }
    case 3u:                                              // 0x004f14a7 mission 1 / game type 1
        g_wCurrentBiomeId = 1;
        g_nGameType_5b9a1c = 1;
        return 3;
    case 4u: case 5u: case 6u:                            // 0x004f14c9
        return -2;
    default:
        return -1;
    }
}

#endif // STRAT_STANDALONE (128-fix-13d batch 7)
