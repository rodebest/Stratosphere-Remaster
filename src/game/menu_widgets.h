// FILE: src/game/menu_widgets.h
// Milestone I22 (M037_reply, 0x4eca30..0x4efc90): menu popups (dropdown / text-input /
// confirm), the menu script loader + page/widget parser, and the CMenuWidget subclass
// tree. Parts 1+2 of I22 (24/25) declare what the integrated functions need; the
// last chunk (0x4efc90) extends it once more.
//
// Layouts below were re-read from decomp/strat_all.asm in session 59 (every offset
// quoted here appears as a displacement or MOV immediate in that asm; the per-function
// claims are checked against it). NOTE: the popup base + dropdown/confirm structs
// duplicate the local copies menu.cpp made in M036 (MenuPopupBase etc.) - same offsets,
// different field names; a later merge should share one definition. Likewise UiSkin is
// the same *0x005bda78 object menu.cpp calls MenuEngine: skin+0xa8 is its MenuBltFx and
// arrowA/arrowB are MenuEngine.sprites[8]/[9] (stride 0x3c, shared CSpriteSurface from
// sprite.h). CMenuWidget itself comes from sprite.h (typedef MenuWidget).
#pragma once
#include <windows.h>
#include <stddef.h>
#include <stdint.h>
#include "../data/globals.h"
#include "sprite.h"   // CSpriteSurface, CMenuWidget + typedef MenuWidget

// ---------------------------------------------------------------- popup render command node
// 12-byte node malloc'd (0x5230f0) by the popup input handlers; list head at popup+0x28.
// Same nodes menu.cpp:1855 calls MenuEvent (its static_assert sizeof==0x0c agrees).
struct PopupCmd {
    int16_t   index;     // +0x00 item index, or -4 background, -1 up arrow, -2 down arrow
    int16_t   font;      // +0x02 font id to use (sign-extended byte)
    int16_t   counter;   // +0x04 frames left (DEC'd per execute, unlinked+freed at 0)
    int16_t   unk_06;    // +0x06
    PopupCmd *next;      // +0x08
};
static_assert(sizeof(PopupCmd) == 0x0c, "PopupCmd size");
static_assert(offsetof(PopupCmd, index) == 0x00, "PopupCmd.index");
static_assert(offsetof(PopupCmd, font) == 0x02, "PopupCmd.font");
static_assert(offsetof(PopupCmd, counter) == 0x04, "PopupCmd.counter");
static_assert(offsetof(PopupCmd, next) == 0x08, "PopupCmd.next");

// ---------------------------------------------------------------- popup base (vtbl 0x53d808)
struct MenuPopup {
    void     *vtbl;      // +0x00
    uint32_t  unk_04;    // +0x04
    RECT      srcRect;   // +0x08 (0,0,w,h) on own surface
    RECT      dstRect;   // +0x18 screen rect
    PopupCmd *cmdHead;   // +0x28
    void     *surface;   // +0x2c IDirectDrawSurface2* (Release = vtbl slot 2, +0x08)
    void     *unk_30;    // +0x30 owning widget (input code strcpy's into the char* buffer
                         //   STORED at its +0x0c - 0x004ed581/0x004ed625 MOV EDI,[EDX+0xc])
    void     *unk_34;    // +0x34
};
static_assert(sizeof(MenuPopup) == 0x38, "MenuPopup size");
static_assert(offsetof(MenuPopup, srcRect) == 0x08, "MenuPopup.srcRect");
static_assert(offsetof(MenuPopup, dstRect) == 0x18, "MenuPopup.dstRect");
static_assert(offsetof(MenuPopup, cmdHead) == 0x28, "MenuPopup.cmdHead");
static_assert(offsetof(MenuPopup, surface) == 0x2c, "MenuPopup.surface");
static_assert(offsetof(MenuPopup, unk_30) == 0x30, "MenuPopup.unk_30");
static_assert(offsetof(MenuPopup, unk_34) == 0x34, "MenuPopup.unk_34");

// dropdown popup (vtbl 0x53d7c0)
struct MenuDropdownPopup {
    MenuPopup base;          // +0x00
    char    **items;         // +0x38 left column strings
    char    **items2;        // +0x3c optional right column strings
    int8_t    fontNormal;    // +0x40
    int8_t    fontHighlight; // +0x41
    int8_t    fontDisabled;  // +0x42 (0x4edac9)
    uint8_t   upArrow;       // +0x43 up arrow visible (0x4ed7b6)
    uint8_t   downArrow;     // +0x44 down arrow visible (0x4ed8c7)
    uint8_t   unk_45;        // +0x45
    int16_t   count;         // +0x46 item count
    int16_t   visible;       // +0x48 visible line count
    int16_t   selected;      // +0x4a
    int16_t   lineHeight;    // +0x4c
    int16_t   scrollTop;     // +0x4e
    uint8_t  *enabled;       // +0x50 per-item enabled bytes
};
static_assert(offsetof(MenuDropdownPopup, items) == 0x38, "Dropdown.items");
static_assert(offsetof(MenuDropdownPopup, items2) == 0x3c, "Dropdown.items2");
static_assert(offsetof(MenuDropdownPopup, fontNormal) == 0x40, "Dropdown.fontNormal");
static_assert(offsetof(MenuDropdownPopup, fontHighlight) == 0x41, "Dropdown.fontHighlight");
static_assert(offsetof(MenuDropdownPopup, fontDisabled) == 0x42, "Dropdown.fontDisabled");
static_assert(offsetof(MenuDropdownPopup, upArrow) == 0x43, "Dropdown.upArrow");
static_assert(offsetof(MenuDropdownPopup, downArrow) == 0x44, "Dropdown.downArrow");
static_assert(offsetof(MenuDropdownPopup, count) == 0x46, "Dropdown.count");
static_assert(offsetof(MenuDropdownPopup, visible) == 0x48, "Dropdown.visible");
static_assert(offsetof(MenuDropdownPopup, selected) == 0x4a, "Dropdown.selected");
static_assert(offsetof(MenuDropdownPopup, lineHeight) == 0x4c, "Dropdown.lineHeight");
static_assert(offsetof(MenuDropdownPopup, scrollTop) == 0x4e, "Dropdown.scrollTop");
static_assert(offsetof(MenuDropdownPopup, enabled) == 0x50, "Dropdown.enabled");

// text-input popup (vtbl 0x53d7d8) - AI brief called it CMenuSliderPopup; 0x4edca0 drives
// CTextInputBuffer 0x5b9cd4 and the file list box, so it is a text-input popup (STEP 4).
struct MenuTextInputPopup {
    MenuPopup base;   // +0x00
    void     *unk_38; // +0x38 title string (malloc)
    void     *unk_3c; // +0x3c source/edit string (malloc)
    void     *unk_40; // +0x40 edit buffer (malloc)
    // 0x004edea0 / 0x004ee210 (142l-4, session 570) use the fields beyond 0x40:
    uint8_t   fontA;         // +0x44 (SelectAndLoadFont for the title line, 004edf2f)
    uint8_t   fontB;         // +0x45 (SelectAndLoadFont for the edit line, 004edf5c/004ee29a)
    int16_t   lineCount;     // +0x46 (0x004edca0: WORD IMUL with the font line height rec+0x10,
                             // and CTextInputBuffer_SetMaxLength(lineCount-1) at 0x004ede0b-15)
    int16_t   titleTextX;    // +0x48 (MOVSX at 004edf3e = x of the title DrawTextLine)
    int16_t   textOffsetX;   // +0x4a (written at 004edf98 = (srcRect.right>>1) - (stringWidth>>1);
                             //  the "base" arg of GetSubstringWidth at 004ee2d0)
    int16_t   editTextY;     // +0x4c (MOVSX at 004edf89 = y of the edit DrawTextLine)
    uint8_t   unk_4e[2];     // +0x4e
    int32_t   caretTextX;    // +0x50 (004ee2f1: sign-extended GetSubstringWidth result + dstRect.left)
    int32_t   lineAdvance;   // +0x54 (0x004eddec: sign-extended (recHi|lineH*... - firstChar - 10))
    int16_t   savedCursorPos;// +0x58 (0x004ede3b: CTextInputBuffer nCursorPos mirror)
    uint8_t   unk_5a[2];     // +0x5a
};
static_assert(offsetof(MenuTextInputPopup, unk_38) == 0x38, "TextInput.unk_38");
static_assert(offsetof(MenuTextInputPopup, unk_3c) == 0x3c, "TextInput.unk_3c");
static_assert(offsetof(MenuTextInputPopup, unk_40) == 0x40, "TextInput.unk_40");
static_assert(offsetof(MenuTextInputPopup, fontA) == 0x44, "TextInput.fontA");
static_assert(offsetof(MenuTextInputPopup, fontB) == 0x45, "TextInput.fontB");
static_assert(offsetof(MenuTextInputPopup, titleTextX) == 0x48, "TextInput.titleTextX");
static_assert(offsetof(MenuTextInputPopup, textOffsetX) == 0x4a, "TextInput.textOffsetX");
static_assert(offsetof(MenuTextInputPopup, editTextY) == 0x4c, "TextInput.editTextY");
static_assert(offsetof(MenuTextInputPopup, caretTextX) == 0x50, "TextInput.caretTextX");
static_assert(offsetof(MenuTextInputPopup, lineCount) == 0x46, "TextInput.lineCount");
static_assert(offsetof(MenuTextInputPopup, lineAdvance) == 0x54, "TextInput.lineAdvance");
static_assert(offsetof(MenuTextInputPopup, savedCursorPos) == 0x58, "TextInput.savedCursorPos");

// confirm (Yes/No) popup (vtbl 0x53d7f0)
struct MenuConfirmPopup {
    MenuPopup base;       // +0x00
    uint32_t  unk_38;     // +0x38 (low byte = popup kind, see 0x4ee3df)
    void     *unk_3c;     // +0x3c string (malloc, freed at 0x4ee313)
    void     *unk_40;     // +0x40 string (malloc, freed at 0x4ee327)
    uint8_t   fontA;      // +0x44 used for cmd 2 / 4 (0x4eefb6, 0x4ef012)
    uint8_t   fontB;      // +0x45 used for cmd 1 / 3 (0x4eef86, 0x4eefe4)
    uint8_t   unk_46[2];  // +0x46
    char     *yesText;    // +0x48 (freed 0x4ee339)
    char     *noText;     // +0x4c (freed 0x4ee34d)
    // 0x004ee970 (142l-4, session 570) names the +0x50 block:
    uint8_t   yesHiFont;  // +0x50 != 0 -> the yes line uses fontB (+0x45), else fontA (004eea54-5b)
    uint8_t   noHiFont;   // +0x51 same for the no line (004eea91-98)
    int16_t   msg1X;      // +0x52 (x of the unk_3c line, 004eea12)
    int16_t   msg1Y;      // +0x54 (y, 004eea0e)
    int16_t   msg2X;      // +0x56 (x of the guarded unk_40 line, 004eea3a)
    int16_t   msg2Y;      // +0x58 (y, 004eea36)
    int16_t   yesX;       // +0x5a (0x4eef99; DrawTextLine x at 004eea74)
    int16_t   yesY;       // +0x5c (0x4eef95)
    int16_t   noX;        // +0x5e (0x4eefef+)
    int16_t   noY;        // +0x60
    // 0x004eeae0 (142l-4, session 571) names the button hit-rect sizes: the rect extent is
    // dstRect.left/top + (yesX|yesY|noX|noY) .. + (yesW|yesH|noW|noH), strict both ends.
    int16_t   yesW;       // +0x62 (0x004eeb0f-15)
    int16_t   yesH;       // +0x64 (0x004eeb30-3f)
    int16_t   noW;        // +0x66 (0x004eec2e-34)
    int16_t   noH;        // +0x68 (0x004eec48-4e)
    // yesHiFont/noHiFont (+0x50/+0x51) are ALSO the previous-call hover flags: 0x004eef05/
    // 0x004eef09 store this call's hit result into them, and 0x004eedc9-0x004eeef1 read them
    // back to edge-detect hover start/end (render commands 1..4).
};
static_assert(offsetof(MenuConfirmPopup, unk_38) == 0x38, "Confirm.unk_38");
static_assert(offsetof(MenuConfirmPopup, unk_3c) == 0x3c, "Confirm.unk_3c");
static_assert(offsetof(MenuConfirmPopup, unk_40) == 0x40, "Confirm.unk_40");
static_assert(offsetof(MenuConfirmPopup, fontA) == 0x44, "Confirm.fontA");
static_assert(offsetof(MenuConfirmPopup, fontB) == 0x45, "Confirm.fontB");
static_assert(offsetof(MenuConfirmPopup, yesText) == 0x48, "Confirm.yesText");
static_assert(offsetof(MenuConfirmPopup, noText) == 0x4c, "Confirm.noText");
static_assert(offsetof(MenuConfirmPopup, yesHiFont) == 0x50, "Confirm.yesHiFont");
static_assert(offsetof(MenuConfirmPopup, noHiFont) == 0x51, "Confirm.noHiFont");
static_assert(offsetof(MenuConfirmPopup, msg1X) == 0x52, "Confirm.msg1X");
static_assert(offsetof(MenuConfirmPopup, msg2X) == 0x56, "Confirm.msg2X");
static_assert(offsetof(MenuConfirmPopup, yesX) == 0x5a, "Confirm.yesX");
static_assert(offsetof(MenuConfirmPopup, yesY) == 0x5c, "Confirm.yesY");
static_assert(offsetof(MenuConfirmPopup, noX) == 0x5e, "Confirm.noX");
static_assert(offsetof(MenuConfirmPopup, noY) == 0x60, "Confirm.noY");
static_assert(offsetof(MenuConfirmPopup, yesW) == 0x62, "Confirm.yesW");
static_assert(offsetof(MenuConfirmPopup, yesH) == 0x64, "Confirm.yesH");
static_assert(offsetof(MenuConfirmPopup, noW) == 0x66, "Confirm.noW");
static_assert(offsetof(MenuConfirmPopup, noH) == 0x68, "Confirm.noH");

// ---------------------------------------------------------------- UI skin object (*0x5bda78)
// Only the parts the dropdown/confirm draw code touches; this is menu.cpp's MenuEngine
// (arrows = sprites[8]/[9], CSpriteSurface layout from sprite.h; the +0x3c stride puts
// arrowB exactly at 0x34c = 0x310 + 0x3c).
struct UiSkin {
    uint8_t  unk_000[2];       // +0x00
    uint8_t  unk_002;          // +0x02 flag cleared by CMenuPageLinkWidget_OnClick 0x4f1110
                               // (MOV byte [g_UiSkin+2],0) when a page link is clicked
    uint8_t  pad_003[0x0e - 3];
    uint16_t fillPaletteIdx;   // +0x0e (0x004edea3-ef1: MOV CX,[EAX+0xe] -> the color passed to
                               // SoftwareFillSurfaceRect and the dword at DDBLTFX+0x50)
    uint8_t  pad_010[0x88 - 0x10];
    int32_t  boundsX1;         // +0x88 popup clamp rect, read by CMenuWidget_
    int32_t  boundsY1;         // +0x8c  PositionPopupNearWidget 0x4f2010 (MOV EDX,[0x5bda78];
    int32_t  boundsX2;         // +0x90  MOV EDX,[EDX+0x8c/0x90/0x94], CMP at 0x4f2041/0x4f2061)
    int32_t  boundsY2;         // +0x94
    uint8_t  unk_098[0xa8 - 0x98];
    uint32_t bltFxSize;        // +0xa8 start of a DDBLTFX (dwSize set to 100 at 0x4ed954)
    uint32_t bltFxDDFX;        // +0xac DDBLTFX.dwDDFX (set to 4 = DDBLTFX_MIRRORUPDOWN at 0x4ed963)
    uint8_t  pad_0b0[0x10c - 0xb0];
    void    *fileListPage;     // +0x10c CMenuPage* passed as the `page` fastcall arg of
                               // MenuWidget_SelectMatchingItemInFileListBox at 0x004ee1eb-ee
    uint8_t  pad_110[0x114 - 0x110];
    MenuWidget *hoveredWidget; // +0x114 set to the widget by the six RenderHighlighted
                               // handlers 0x4f1ad0..0x4f1ee0 (MOV EAX,[0x5bda78];
                               // MOV [EAX+0x114],ESI at 0x4f1ae8/0x4f1bbd/...)
    uint8_t  pad_118[0x2bc - 0x118];
    int32_t  bltInsetX;        // +0x2bc (0x004edea0-: popup Rect = srcRect grown by this pair,
    uint8_t  pad_2c0[0x2fc - 0x2c0]; // +0x2c0
    int32_t  bltInsetY;        // +0x2fc (004edeb1-b9 += for left/top, 004eded2/ee1 -= for right/bottom)
    uint8_t  pad_300[0x310 - 0x300];
    CSpriteSurface arrowA;     // +0x310 scroll arrow used when cmd font == fontNormal
    CSpriteSurface arrowB;     // +0x34c scroll arrow (other font); arrowB.height = item top pad
};
static_assert(offsetof(UiSkin, unk_002) == 0x02, "UiSkin.unk_002");
static_assert(offsetof(UiSkin, boundsX1) == 0x88, "UiSkin.boundsX1");
static_assert(offsetof(UiSkin, boundsY1) == 0x8c, "UiSkin.boundsY1");
static_assert(offsetof(UiSkin, boundsX2) == 0x90, "UiSkin.boundsX2");
static_assert(offsetof(UiSkin, boundsY2) == 0x94, "UiSkin.boundsY2");
static_assert(offsetof(UiSkin, hoveredWidget) == 0x114, "UiSkin.hoveredWidget");
static_assert(offsetof(UiSkin, fileListPage) == 0x10c, "UiSkin.fileListPage");
static_assert(offsetof(UiSkin, bltInsetX) == 0x2bc, "UiSkin.bltInsetX");
static_assert(offsetof(UiSkin, bltInsetY) == 0x2fc, "UiSkin.bltInsetY");
static_assert(offsetof(UiSkin, bltFxSize) == 0xa8, "UiSkin.bltFxSize");
static_assert(offsetof(UiSkin, bltFxDDFX) == 0xac, "UiSkin.bltFxDDFX");
static_assert(offsetof(UiSkin, arrowA) == 0x310, "UiSkin.arrowA");
static_assert(offsetof(UiSkin, arrowB) == 0x34c, "UiSkin.arrowB");

// ---------------------------------------------------------------- menu pages / widgets
struct MenuPage {             // 0x24 bytes, operator new (0x523420) via 0x4ef385
    int32_t     index;        // +0x00 page index i (0x4ef3e6)
    int32_t     unk_04;       // +0x04 = pd[0] (0x4ef3ed)
    int32_t     unk_08;       // +0x08 = pd[1]
    int32_t     unk_0c;       // +0x0c = pd[2]
    int32_t     unk_10;       // +0x10 = pd[3]
    int32_t     unk_14;       // +0x14 zeroed by the allocator (0x4ef393)
    MenuPage   *next;         // +0x18 (0x4ef3d3)
    MenuPage   *prev;         // +0x1c (0x4ef3d6)
    MenuWidget *firstWidget;  // +0x20 (0x4ef440)
};
static_assert(sizeof(MenuPage) == 0x24, "MenuPage size");
static_assert(offsetof(MenuPage, next) == 0x18, "MenuPage.next");
static_assert(offsetof(MenuPage, prev) == 0x1c, "MenuPage.prev");
static_assert(offsetof(MenuPage, firstWidget) == 0x20, "MenuPage.firstWidget");

// common tail of widget types 3..7 and 10 (factory 0x4ef570 zeroes +0x5c dword and +0x60
// byte for exactly those types; types 11/12 do NOT get them cleared - STEP 4, asm).
struct MenuWidgetEx {
    MenuWidget base;          // +0x00
    uint8_t    unk_48[0x11];  // +0x48
    uint8_t    unk_59;        // +0x59 (slider: rec+14 written at 0x4f012c)
    uint8_t    unk_5a;        // +0x5a
    uint8_t    itemCnt;       // +0x5b (0x4efe3c/0x4eff94: rec+16/0x21, string loop count)
    void      *listData;      // +0x5c (0x4ef5db)
    uint8_t    ctrlId;        // +0x60 (0x4ef5d8; ALL InitFromScript writers use BYTE
                              // stores here - 0x4efd7b/0x4efe34/0x4eff5e/0x4f01d1)
    uint8_t    unk_61[3];     // +0x61
};
static_assert(sizeof(MenuWidgetEx) == 0x64, "MenuWidgetEx size");
static_assert(offsetof(MenuWidgetEx, unk_59) == 0x59, "MenuWidgetEx.unk_59");
static_assert(offsetof(MenuWidgetEx, itemCnt) == 0x5b, "MenuWidgetEx.itemCnt");
static_assert(offsetof(MenuWidgetEx, listData) == 0x5c, "MenuWidgetEx.listData");
static_assert(offsetof(MenuWidgetEx, ctrlId) == 0x60, "MenuWidgetEx.ctrlId");

// type-3 action button widget, 0x68 (factory 0x4ef570; vtbl 0x53d940). Type-4 page-link
// widgets (vtbl 0x53d920) share the 0x68 size; CMenuActionWidget_InitFromScript 0x4efc90
// writes the dword after the label string into +0x64 (0x4efd15..0x4efd18).
struct MenuWidgetAction {
    MenuWidgetEx ex;             // +0x00
    int32_t      returnCode;     // +0x64 (0x4efd18; p+4 byte -> ex.ctrlId at 0x4efd1e)
};
static_assert(sizeof(MenuWidgetAction) == 0x68, "MenuWidgetAction size");
static_assert(offsetof(MenuWidgetAction, returnCode) == 0x64, "ActionW.returnCode");

// type-4 page-link widget (vtbl 0x53d920, size 0x68). CMenuPageLinkWidget_InitFromScript
// 0x4efd30: SIGNED byte rec[14] -> returnCode = max(rec[14],0) and ex.ctrlId (BYTE) =
// |rec[14]|; CMenuPageLinkWidget_OnClick 0x4f1110 returns MOVSX returnCode and writes the
// byte at label string + strlen + 1 (stored by Init in targetPage) to its out parameter.
struct MenuWidgetPageLink {
    MenuWidgetEx ex;             // +0x00 (ex.ctrlId = destination page number, BYTE store)
    int8_t       returnCode;     // +0x64
    int8_t       targetPage;     // +0x65 (record byte right after the label string's NUL)
    uint8_t      pad_66[2];      // +0x66
};
static_assert(sizeof(MenuWidgetPageLink) == 0x68, "PageLinkW size");
static_assert(offsetof(MenuWidgetPageLink, returnCode) == 0x64, "PageLinkW.returnCode");
static_assert(offsetof(MenuWidgetPageLink, targetPage) == 0x65, "PageLinkW.targetPage");

// CRT _finddata_t as filled by the statically linked _findfirst/_findnext at
// 0x529bf0/0x529d20 (Ghidra decompile of 0x529bf0 this session: param_2[0]=attrib,
// [1]=create, [2]=access, [3]=write, [4]=nFileSizeLow, name copied to param_2+5
// dwords = +0x14). The caller 0x4f2540 copies it BY VALUE (SUB ESP,0x118 + 70x
// MOVSD at 0x4f25f0-0x4f2604) into the arg slot of 0x4f23d0 (callee pops it,
// RET 0x118 at 0x4f253c).
struct FortFindData {
    uint32_t attrib;       // +0x00
    uint32_t timeCreate;   // +0x04
    uint32_t timeAccess;   // +0x08
    uint32_t timeWrite;    // +0x0C
    uint32_t size;         // +0x10
    char     name[260];    // +0x14
};
static_assert(sizeof(FortFindData) == 0x118, "FortFindData size");

// One scanned forts\*.f01 (or a synthetic fallback row), 0x314 bytes
// (operator new 0x523420 with PUSH 0x314 at 0x4f23d5 and at 0x4f27cb/0x4f2835...).
// Built by CFortListEntry_CreateFromFortFile 0x4f23d0; linked/sorted by 0x4f2540
// into MenuWidgetFortSel+0x174. classId is left UNINITIALIZED when the open
// failed (the original never zeroes +0x00); caller 0x4f2540 at 0x4f260b treats
// -1 as invalid. sortKey +0x304 = fd offset +0x0C = timeWrite (0x4f252b reads
// [ESP+0x24], the arg block starts at ESP+0x18) - NOT fd.size (+0x10), see the
// 0x4f23d0 note in menu_widgets.cpp; 0x4f2540 sorts by classId then sortKey
// (signed JLE 0x4f2749).
struct FortListEntry {
    int32_t       classId;     // +0x00 valid range 0..4 (0x4f24d6-0x4f24dd)
    char          path[0x100]; // +0x04 "forts\" (0x56c948) + fd.name (0x4f240f-0x4f2461)
    char          fileName[0x100]; // +0x104 fd.name, NUL at strlen-4 when strlen > 4 (0x4f2496)
    char          className[0x100]; // +0x204 g_ScrubStringTable0[6][classId] or ""
    int32_t       sortKey;     // +0x304
    FortListEntry *prev;       // +0x308
    FortListEntry *next;       // +0x30c
    uint32_t      unk_310;     // +0x310 zeroed by both factories
};
static_assert(sizeof(FortListEntry) == 0x314, "FortListEntry size");
static_assert(offsetof(FortListEntry, fileName) == 0x104, "FortListEntry.fileName");
static_assert(offsetof(FortListEntry, className) == 0x204, "FortListEntry.className");
static_assert(offsetof(FortListEntry, sortKey) == 0x304, "FortListEntry.sortKey");
static_assert(offsetof(FortListEntry, next) == 0x30c, "FortListEntry.next");

struct MenuWidgetFortSel {       // type 10, 0x17c bytes (factory PUSH 0x17c at 0x4ef695)
    MenuWidgetEx ex;             // +0x00
    uint32_t     fortCount;      // +0x64 NOT written by InitFromScript 0x4f0200. 0x4f2540 uses it
                                 // as the list counter: cleared at the head of the scan, ++ per
                                 // kept entry, += 6 for the special rows (ADD [EBP+0x64],EDX,
                                 // asm read session 67)
    uint8_t      unk_68;         // +0x68 compared with the link counter in 0x4ef489;
                                 // InitFromScript 0x4f0200: = rec[0x12]
    uint8_t      unk_69[3];      // +0x69
    char        *filterExt;      // +0x6c 0x4f0200: malloc(6) + strcpy of the record string at
                                 // rec+14; freed unconditionally at 0x4ef93d
    uint8_t      unk_70;         // +0x70 0x4f0200: = rec[0x13]
    char         currentClass[0x103]; // +0x71 inline text used as dynamic label (0x4ef490)
    FortListEntry *fortList;     // +0x174 head of the FortListEntry list built by
                                 // 0x4f23d0/0x4f2540; 0x4f0200 zeroes it (0x4ef489
                                 // reads it back)
    uint8_t      pad_178[4];     // +0x178
};
static_assert(sizeof(MenuWidgetFortSel) == 0x17c, "MenuWidgetFortSel size");
static_assert(offsetof(MenuWidgetFortSel, unk_68) == 0x68, "FortSel.unk_68");
static_assert(offsetof(MenuWidgetFortSel, filterExt) == 0x6c, "FortSel.filterExt");
static_assert(offsetof(MenuWidgetFortSel, currentClass) == 0x71, "FortSel.currentClass");
static_assert(offsetof(MenuWidgetFortSel, fortList) == 0x174, "FortSel.fortList");

// type-5 dropdown widget, 0x68 (new 0x68 + vtbl swap 0x53d900 at 0x4ef621..0x4ef636)
struct MenuWidgetDropdown {
    MenuWidgetEx ex;             // +0x00
    uint8_t     *enabledFlags;   // +0x64 per-item enabled bytes (count = ex.itemCnt):
                                 // Mem_Alloc(cnt), scan loop sets all ones (0x4efde0);
                                 // freed + NULLed at 0x4ef83d/0x4ef845
};
static_assert(sizeof(MenuWidgetDropdown) == 0x68, "MenuWidgetDropdown size");
static_assert(offsetof(MenuWidgetDropdown, enabledFlags) == 0x64, "DropdownW.enabledFlags");

// type-6 multi-column dropdown, 0x80 (0x4ef650..0x4ef665)
struct MenuWidgetMultiDropdown {
    MenuWidgetEx ex;             // +0x00
    int32_t      dword_64;       // +0x64 = dword rec+0x10 (0x4eff10)
    int32_t      dword_68;       // +0x68 = dword rec+0x14 (0x4eff10)
    int32_t      dword_6c;       // +0x6c = dword rec+0x18 + dword_64 (0x4eff10)
    int32_t      dword_70;       // +0x70 = dword rec+0x1c + dword_68 (0x4eff10)
    uint8_t      byte_74;        // +0x74 = rec[0x20] (0x4eff10)
    uint8_t      unk_75[3];      // +0x75
    void        *secStrings;     // +0x78 second string blob, malloc of the secondary scan
                                 // size (0x4eff10); freed unconditionally at 0x4ef899
    void        *secPtrs;        // +0x7c malloc(itemCnt*4) pointer array into secStrings
                                 // (0x4ef8a5 frees it)
};
static_assert(sizeof(MenuWidgetMultiDropdown) == 0x80, "MenuWidgetMultiDropdown size");
static_assert(offsetof(MenuWidgetMultiDropdown, dword_64) == 0x64, "MultiDropW.dword_64");
static_assert(offsetof(MenuWidgetMultiDropdown, byte_74) == 0x74, "MultiDropW.byte_74");
static_assert(offsetof(MenuWidgetMultiDropdown, secStrings) == 0x78, "MultiDropW.secStrings");
static_assert(offsetof(MenuWidgetMultiDropdown, secPtrs) == 0x7c, "MultiDropW.secPtrs");

// type-7 slider widget, 0x6c (0x4ef678..0x4ef68d)
struct MenuWidgetSlider {
    MenuWidgetEx ex;             // +0x00
    uint8_t      byte_64;        // +0x64 max label length: rec[15] at 0x4f00e0, raised to
                                 // strlen(title)+1 when bigger; text = malloc(byte_64+4)
    uint8_t      pad_65[3];      // +0x65
    char        *suffix;         // +0x68 unit-suffix string, malloc(strlen+1) (0x4f00e0);
                                 // freed unconditionally at 0x4ef8ed
};
static_assert(sizeof(MenuWidgetSlider) == 0x6c, "MenuWidgetSlider size");
static_assert(offsetof(MenuWidgetSlider, byte_64) == 0x64, "SliderW.byte_64");
static_assert(offsetof(MenuWidgetSlider, suffix) == 0x68, "SliderW.suffix");

// type-11 conditional group, 0x58 (0x4ef6c3..0x4ef6d4). CMenuConditionalGroupWidget_-
// ParseScriptData 0x4efb80 fills +0x48/+0x4c/+0x50/+0x54 from the script record.
struct MenuWidgetCondGroup {
    MenuWidget   base;           // +0x00
    int32_t     *target;         // +0x48 = &linked widget's +0x08 dword (LEA [EAX+8] 0x4efbae;
                                 // the dropdown selection: sprite.h names +0x08 int16
                                 // selectedIndex, M037 treats it as the full dword)
    int32_t      targetOffset;   // +0x4c = dword rec+2 (0x4efbc4); CMenuConditionalGroupWidget_-
                                 // Render 0x4f0a9b..0x4f0ab4: v = MOVSX(*target as WORD) + this
    int32_t      group1Count;    // +0x50 = dword rec+6 (0x4efbc9); first style loop length
    int32_t      group2Count;    // +0x54 = dword rec+10 (0x4efbcf); second loop (chain walk
                                 // CONTINUES from loop 1's end widget, 0x4f0afb does not reload)
};
static_assert(sizeof(MenuWidgetCondGroup) == 0x58, "MenuWidgetCondGroup size");
static_assert(offsetof(MenuWidgetCondGroup, target) == 0x48, "CondGroup.target");
static_assert(offsetof(MenuWidgetCondGroup, targetOffset) == 0x4c, "CondGroup.targetOffset");
static_assert(offsetof(MenuWidgetCondGroup, group1Count) == 0x50, "CondGroup.group1Count");
static_assert(offsetof(MenuWidgetCondGroup, group2Count) == 0x54, "CondGroup.group2Count");

// type-12 file list box, 0x88 (factory vtbl 0x53d860 at 0x4ef6f6). CMenuFileListBoxWidget_-
// InitFromScript 0x4f02c0: boxType = dword rec+1; when boxType <= 5 (unsigned CMP/JA) it
// presets renderedWidth +0x30 = 300, x = rectX +0x20/+0x28 = 100, renderedHeight +0x34 = 250,
// y = rectY +0x24/+0x2c = 150; then +0x84 = +0x60 = +0x80 = 0, +0x64 = -3 (dword) and
// RE_GLOBAL(dword,0x5bc200) = 0.
// Layout filled out by the render/selection asm of I24 part 1 (session 67): see the bodies
// in menu.cpp for the per-field evidence.
struct MenuWidgetFileListBox {
    MenuWidget   base;           // +0x00
    uint8_t      upArrowFlag;    // +0x48 drawn/not-drawn flag (1 at 0x4f3604, 0 at 0x4f367f,
                                 // read back at 0x4f3771 to push the first row down)
    uint8_t      downArrowFlag;  // +0x49 (1 at 0x4f3699, 0 at 0x4f373e)
    char         extName[6];     // +0x4a inline text; strcat target LEA [EBP+0x4a] at 0x4f3de9
                                 // (ends at +0x50, so the pointer needs no padding)
    char        *title;          // +0x50 column-header string (read at 0x4f3b30)
    int32_t      boxType;        // +0x54 = dword rec+1
    int32_t      totalItems;     // +0x58 (0x4f368b: scrollOffset+maxVisibleRows < totalItems)
    int32_t      maxVisibleRows; // +0x5c
    int32_t      scrollOffset;   // +0x60 up-arrow gate is != 0, NOT > 0 (TEST/JZ 0x4f35ff)
    int32_t      selIndex;       // +0x64 (initialised to -3)
    uint8_t      unk_68[4];      // +0x68 gap (no write in 0x4f3570/0x4f39f0/0x4f3b50)
    RECT         boxRect;        // +0x6c left / +0x70 top / +0x74 right / +0x78 bottom
    FortListEntry *entries;      // +0x7c FortListEntry chain head, walked via +0x30c
    FortListEntry *selectedEntry;// +0x80 (stored at 0x4f3dba)
    CMenuWidget *filenameWidget; // +0x84 label widget showing the selected file (read 0x4f3b5c)
};
static_assert(sizeof(MenuWidgetFileListBox) == 0x88, "FileListW size");
static_assert(offsetof(MenuWidgetFileListBox, upArrowFlag) == 0x48, "FileListW.upArrowFlag");
static_assert(offsetof(MenuWidgetFileListBox, extName) == 0x4a, "FileListW.extName");
static_assert(offsetof(MenuWidgetFileListBox, title) == 0x50, "FileListW.title");
static_assert(offsetof(MenuWidgetFileListBox, boxType) == 0x54, "FileListW.boxType");
static_assert(offsetof(MenuWidgetFileListBox, totalItems) == 0x58, "FileListW.totalItems");
static_assert(offsetof(MenuWidgetFileListBox, maxVisibleRows) == 0x5c, "FileListW.maxVisibleRows");
static_assert(offsetof(MenuWidgetFileListBox, scrollOffset) == 0x60, "FileListW.scrollOffset");
static_assert(offsetof(MenuWidgetFileListBox, selIndex) == 0x64, "FileListW.selIndex");
static_assert(offsetof(MenuWidgetFileListBox, boxRect) == 0x6c, "FileListW.boxRect");
static_assert(offsetof(MenuWidgetFileListBox, entries) == 0x7c, "FileListW.entries");
static_assert(offsetof(MenuWidgetFileListBox, selectedEntry) == 0x80, "FileListW.selectedEntry");
static_assert(offsetof(MenuWidgetFileListBox, filenameWidget) == 0x84, "FileListW.filenameWidget");

// ---------------------------------------------------------------- font manager
// Parts CMenuWidget_RenderAlignedText 0x4f0360 reads: currentFont's +0x12 WORD line
// height (MOVSX, added per newline) and the text cursor pair at +0x3310/+0x3314.
struct CFontObject {
    uint8_t  unk_00[0x12];
    int16_t  lineHeight;         // +0x12
};
static_assert(offsetof(CFontObject, lineHeight) == 0x12, "FontObj.lineHeight");

struct CFontManager {            // the object at *0x5b7e50
    uint8_t      unk_00[8];
    CFontObject *currentFont;    // +0x08 (0x4f0360: MOVSX word [[this+8]+0x12] on newlines)
    uint8_t      unk_0c[0x3310 - 0x0c];
    int32_t      cursorX;        // +0x3310
    int32_t      cursorY;        // +0x3314
};
static_assert(offsetof(CFontManager, currentFont) == 0x08, "FM.currentFont");
static_assert(offsetof(CFontManager, cursorX) == 0x3310, "FM.cursorX");
static_assert(offsetof(CFontManager, cursorY) == 0x3314, "FM.cursorY");

// ---------------------------------------------------------------- globals
// All global names used by this header and its users live in
// src/data/globals.h (D8 task; included at the top of this file). Renames made
// there-in: g_FontMgr -> g_pFontManager_5b7e50, g_SoftwareRender ->
// g_bSoftwareBlit_5b7fe4, g_UiSkin -> g_pMenuEngine_5bda78 (UiSkin*-typed body),
// g_MenuTextX -> g_PopupResult_5bc34c, g_FileManager -> g_pFileManager_5eaec0,
// g_unk_5ba2dc -> g_GameMode_5ba2dc, g_HighlightColor -> g_pBackBuffer_5fe230.

// vtable addresses (all seen as MOV immediates in the 0x4eca30..0x4ef570 asm)
#define VT_MenuPopupBase        0x53d808
#define VT_MenuDropdownPopup    0x53d7c0
#define VT_MenuTextInputPopup   0x53d7d8
#define VT_MenuConfirmPopup     0x53d7f0
#define VT_MenuWidget           0x53d840
#define VT_MenuLabelWidget      0x53d960   // type 2  (0x4ef5b0)
#define VT_MenuActionWidget     0x53d940   // type 3  (0x4ef5de)
#define VT_MenuPageLinkWidget   0x53d920   // type 4  (0x4ef60a)
#define VT_MenuDropdownWidget   0x53d900   // type 5  (0x4ef636)
#define VT_MenuMultiDropWidget  0x53d8e0   // type 6  (0x4ef665)
#define VT_MenuSliderWidget     0x53d8c0   // type 7  (0x4ef68d)
#define VT_MenuFortSelWidget    0x53d8a0   // type 10 (0x4ef6b5)
#define VT_MenuCondGroupWidget  0x53d880   // type 11 (0x4ef6d4)
#define VT_MenuFileListWidget   0x53d860   // type 12 (0x4ef6f6)

// data addresses passed as arguments (literals seen in the 0x4ef250 asm)
#define ADDR_MenuResName        0x56c860   // "menu.bin" resource name (EDX at 0x4ef256)
#define ADDR_MenuResDirList     0x5d49bc   // 1st stack arg of 0x4d3f90 (0x4ef265)
#define ADDR_MenuResExtList     0x5d49b8   // 2nd stack arg of 0x4d3f90 (0x4ef260)
#define ADDR_FileModeStr        0x5414a4   // open mode string (0x4ef280)
#define ADDR_MengineCppStr      0x56c83c   // source file name (Mengine.cpp), line 0x75 (0x4ef279)
// g_ScrubStringTable0 (0x5b7cf0: char*** scrub string table 0, a
// LoadStringTableResource(0) result; group [6] holds fort class names) is in
// src/data/globals.h (D8 task).
#define ADDR_CondGroupErrStr    0x56c874   // "Illegal Custom Element Id" (Ghidra bytes read
                                           // session 60; ECX arg at 0x4efb5e for 0x4ad770)

// ---------------------------------------------------------------- original functions
typedef void *(__cdecl *CRT_mallocFn)(size_t);
typedef uint8_t (__attribute__((thiscall)) *CFontManager_SelectAndLoadFontFn)(void *fm, uint8_t font);
// STEP-4 note (session 62, 0x4f0360 asm): at the LABEL/word-wrap call sites the 3rd arg
// slot carries the text COLOR (PUSH [ESP+color]), not a surface; the popup draw sites in
// this TU really do pass a surface. Named surfOrColor for that reason.
typedef void (__attribute__((thiscall)) *CFontManager_DrawTextLineFn)(void *fm, const char *s,
                                                                 void *surfOrColor,
                                                                 int x, int y, int flags, int maxw);
typedef int (__attribute__((thiscall)) *CFontManager_GetStringWidthFn)(void *fm, const char *s);
typedef int (__fastcall *SoftwareBlitSurfaceFn)(void *srcSurf, RECT *srcRect, void *dstSurf,
                                                 RECT *dstRect, int flags);
typedef void (__attribute__((thiscall)) *CSpriteSurface_BlitTransparentToFn)(CSpriteSurface *spr, void *dstSurf);
typedef void (__fastcall *File_ResolveAssetPath_t)(char *out, const char *name, void *dirs, void *exts);
typedef void *(__attribute__((thiscall)) *CFileManager_OpenFileAutoFn)(void *mgr, const char *path,
                                                                  const char *mode, const char *srcFile,
                                                                  int line);
typedef void (__attribute__((thiscall)) *CFileManager_CloseAndDestroyFileFn)(void *mgr, void **pFile);
typedef void (__fastcall *CVirtualFile_NotifyReadCallbacksFn)(void *file, int bytesRead);
typedef void (__attribute__((thiscall)) *OptionsMenu_BindWidgetCallbacksFn)(MenuPage *root);
typedef void (__fastcall *Explore_FatalErrorExit_t)(const char *msg);
typedef int  (__attribute__((thiscall)) *CFontManager_GetStringMaxHeightFn)(CFontManager *fm,
                                                                           const char *s);
typedef MenuDropdownPopup *(__attribute__((thiscall)) *MenuEngine_CreateDropdownListPopupFn)(
    UiSkin *self);
typedef int  (__attribute__((thiscall)) *FM_GetLeftPressFn)(void *self, uint32_t *pressed,
                                                            int32_t *x, int32_t *y);

// 0x5230f0: cdecl malloc (PUSH arg/CALL/ADD ESP,4 at 0x4ef2bb)
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
// 0x4ff140: thiscall CFontManager::SelectAndLoadFont(char), RET 4 (no ADD ESP at 0x4edad3)
#define CFontManager_SelectAndLoadFont            RE_FUNC(CFontManager_SelectAndLoadFontFn, 0x4ff140)
// 0x4ffc10: thiscall CFontManager::DrawTextLine(str, surf, x, y, a5, a6), RET 0x18 (no ADD ESP 0x4edb19)
#define CFontManager_DrawTextLine          RE_FUNC(CFontManager_DrawTextLineFn, 0x4ffc10)
// 0x500550: thiscall CFontManager::GetStringWidth(str), RET 4 (no ADD ESP 0x4edb32; result used 16-bit)
#define CFontManager_GetStringWidth        RE_FUNC(CFontManager_GetStringWidthFn, 0x500550)
// 0x502220: fastcall(ECX srcSurf, EDX srcRect, stack: dstSurf, dstRect, flags), callee pops 12
// (no ADD ESP after CALL at 0x4ed991/0x4eda7d/0x4eef5e)
#define Surface_SoftwareBlit          RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, const RECT *, void *, const RECT *, int32_t), 0x00502220) // H1: was SoftwareBlitSurface (typedef SoftwareBlitSurfaceFn above); text = canonical body in sprite.cpp/font.cpp
// 0x503550: thiscall CSpriteSurface::BlitTransparentTo(dstSurf), RET 4 (0x4ed83c: LEA ECX,[EDX+0x310])
#define CSpriteSurface_BlitTransparentTo      RE_FUNC(CSpriteSurface_BlitTransparentToFn, 0x503550)
// 0x4d3f90: fastcall(ECX out[256], EDX name, stack: dirs, exts), callee pops 8 (no ADD ESP at 0x4ef26a)
#define File_ResolveAssetPath         RE_FUNC(File_ResolveAssetPath_t, 0x4d3f90)
// 0x4dbcf0: thiscall CFileManager::OpenFileAuto(path, mode, srcFile, line), RET 0x10 (0x4ef286)
#define VFS_Open                           RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x4dbcf0) // H1: was CFileManager_OpenFileAuto
// 0x4dbd80: thiscall CFileManager::CloseAndDestroyFile(VFile**), RET 4 (0x4ef2e8)
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)
// 0x4de290: fastcall(ECX file, EDX bytesRead), no stack args (0x4ef2d4)
#define CVirtualFile_NotifyReadCallbacks     RE_FUNC(CVirtualFile_NotifyReadCallbacksFn, 0x4de290)
// 0x4e7520: thiscall COptionsMenuController::BindAllMenuWidgetCallbacks (ECX = root page), no stack args
#define OptionsMenu_BindWidgetCallbacks      RE_FUNC(OptionsMenu_BindWidgetCallbacksFn, 0x4e7520)
// 0x4ad770: fastcall(ECX = message), fatal error + exit; RET 0 at the call site
// (0x4efb63 CALL ... then POP ESI/RET 4 straight through, no ADD ESP)
#define Explore_FatalErrorExit        RE_FUNC(Explore_FatalErrorExit_t, 0x4ad770)
// 0x5005d0: thiscall CFontManager::GetStringMaxHeight(str), RET 4 (called from 0x4f0360 tail)
#define CFontManager_GetStringMaxHeight  RE_FUNC(CFontManager_GetStringMaxHeightFn, 0x5005d0)
// 0x4ec470: thiscall CMenuEngine::CreateDropdownListPopup, RET 0, EAX = new 0x54-byte popup
// with vtbl 0x53d7c0 (menu.cpp:3952 note; already hooked in menu.cpp - 0x4f1510 calls it
// through the hook). Called as MenuEngine_CreateDropdownListPopup(g_UiSkin).
#define MenuEngine_CreateDropdownListPopup  RE_FUNC(MenuEngine_CreateDropdownListPopupFn, 0x4ec470)
// 0x4f2010 CMenuWidget::PositionPopupNearWidget is REBUILT in I23 part 2 (session 63);
// prototype below. The old RE_FUNC define was removed: 0x4f1510/0x4f15a0 (this TU) call
// it directly; the other original call sites reach our code through the jmp hook at
// 0x4f2010 (fnctx saw 5 CALL sites).
// 0x4e1760 (body in fastmouse.cpp): thiscall(mgr, out pressed, out x, out y), RET 0xc.
// Same name + convention as menu.cpp:2119; this = g_pMouseHookMgr_5b9cdc; 0x4f1110/0x4f1510
// call it with three NULL outputs.
#define FM_GetLeftPress                   RE_FUNC(FM_GetLeftPressFn, 0x004e1760)
// 0x528320: cdecl sprintf (modelmgr.cpp:85 same name; callers pop their args)
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)

// ---------------------------------------------------------------- CRT file-find + stricmp
// cdecl helpers in the game's own CRT; conventions verified at the I24-part-1 call sites
// (session 67): _findfirst(spec,&fd) at 0x4f3140-0x4f3163 and _findnext(handle,&fd) at
// 0x4f350e-0x4f3519 (both CALL + ADD ESP,0x8), _findclose(handle) at 0x4f3552-0x4f355c
// (ADD ESP,0x4; 0x4f3090 and 0x4f2540 call it even when _findfirst returned -1),
// stricmp(a,b) at 0x4f3491-0x4f349b (PUSH b; PUSH a; ADD ESP,0x8 -> cdecl(a,b)).
// The FortFindData block is 0x118 bytes (see FortFindData above); findfirst/findnext
// return -1 when the enumeration is done.
typedef int (__cdecl *CRT_FindFirstFn)(const char *spec, FortFindData *fd);
typedef int (__cdecl *CRT_FindNextFn)(int handle, FortFindData *fd);
typedef int (__cdecl *CRT_FindCloseFn)(int handle);
typedef int (__cdecl *CRT_stricmpFn)(const char *a, const char *b);
#define CRT_FindFirst crt_findfirst  // M124i bridge (was RE_FUNC at 0x00529bf0)
#define CRT_FindNext crt_findnext  // M124i bridge (was RE_FUNC at 0x00529d20)
#define CRT_FindClose crt_findclose  // M124i bridge (was RE_FUNC at 0x00529e40)
// H1 session 184: body inlined (same type as CRT_stricmpFn above) so the macro text is
// token-identical with the CRT_stricmp defines in the .cpp files (CRT_stricmpFn kept, unused).
#define CRT_stricmp crt_stricmp  // M124i bridge (was RE_FUNC at 0x0052a470)

// ---------------------------------------------------------------- vtable slot types
typedef ULONG   (__stdcall *Com_Release_t)(void *self);                               // slot 2 (+0x08)
typedef HRESULT (__stdcall *Surf_Blt_t)(void *self, RECT *dst, void *src, RECT *srcRect,
                                        DWORD flags, void *fx);                        // slot 5 (+0x14)
typedef int  (__attribute__((thiscall)) *VFile_Tell_t)(void *self);                   // slot 3 (+0x0c)
typedef int  (__attribute__((thiscall)) *VFile_Seek_t)(void *self, int off, int whence); // slot 4 (+0x10)
typedef int  (__attribute__((thiscall)) *VFile_Read_t)(void *self, void *buf, int size, int count); // slot 8 (+0x20)
typedef void (__attribute__((thiscall)) *Widget_Init_t)(MenuWidget *self, const uint8_t *rec);   // slot 1 (+0x04)

// Widget callback ABI (sprite.h: ECX = widget, EDX = event code; MOV EDX,n/CALL EAX,
// tail-jumped plain RET at 0x4efa5c => __fastcall).
typedef void (__fastcall *MenuWidgetCb)(MenuWidget *self, int code);
// slot 5 (+0x14): BindCallbackByLabelString, thiscall, RET 8 (0x4efadf CALL [EAX+0x14])
typedef int  (__attribute__((thiscall)) *Widget_Bind_t)(MenuWidget *self, const char *name,
                                                        MenuWidgetCb cb);
// slot 6 (+0x18): InvokeAllBoundCallbacks, thiscall, RET 0 (0x4efb1c CALL [EAX+0x18])
typedef void (__attribute__((thiscall)) *Widget_InvokeAll_t)(MenuWidget *self);

// ---------------------------------------------------------------- rebuilt in these chunks (I22 parts 1+2)
void __attribute__((thiscall)) CMenuDropdownPopup_Dtor(MenuDropdownPopup *self);
int __attribute__((thiscall)) CMenuDropdownPopup_SetItemEnabledFlags(MenuDropdownPopup *self,
                                                                     const uint8_t *flags);
void __attribute__((thiscall)) CMenuDropdownPopup_ExecuteRenderCommands(MenuDropdownPopup *self,
                                                                        void *dstSurf);
MenuTextInputPopup *__attribute__((thiscall)) CMenuTextInputPopup_ScalarDeletingDtor(
    MenuTextInputPopup *self, unsigned int flags);
MenuConfirmPopup *__attribute__((thiscall)) CMenuConfirmPopup_ScalarDeletingDtor(
    MenuConfirmPopup *self, unsigned int flags);
void __attribute__((thiscall)) CMenuConfirmPopup_ExecuteRenderCommands(MenuConfirmPopup *self,
                                                                       void *dstSurf);
void *__cdecl Menu_LoadBinaryResourceFile(void);
void __attribute__((thiscall)) MenuScript_ParseMenuPagesAndWidgets(int32_t *data);
MenuWidget *__attribute__((thiscall)) CMenuWidget_Construct(MenuWidget *self);
MenuWidget *__attribute__((thiscall)) MenuScript_CreateWidgetByType(const uint8_t *rec);
MenuWidget *__attribute__((thiscall)) CMenuActionWidget_ScalarDeletingDtor(MenuWidget *self,
                                                                          unsigned int flags);
MenuWidget *__attribute__((thiscall)) CMenuPageLinkWidget_ScalarDeletingDtor(MenuWidget *self,
                                                                            unsigned int flags);
// ---- part 2 (session 60): 0x4ef810..0x4efbe0 ----
MenuWidget *__attribute__((thiscall)) CMenuDropdownWidget_ScalarDeletingDtor(MenuWidget *self,
                                                                            unsigned int flags);
MenuWidget *__attribute__((thiscall)) CMenuMultiColumnDropdownWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags);
MenuWidget *__attribute__((thiscall)) CMenuSliderWidget_ScalarDeletingDtor(MenuWidget *self,
                                                                          unsigned int flags);
MenuWidget *__attribute__((thiscall)) CMenuFortSelectorWidget_ScalarDeletingDtor(MenuWidget *self,
                                                                                unsigned int flags);
MenuWidget *__attribute__((thiscall)) CMenuConditionalGroupWidget_ScalarDeletingDtor(
    MenuWidget *self, unsigned int flags);
MenuWidget *__attribute__((thiscall)) CMenuFileListBoxWidget_ScalarDeletingDtor(MenuWidget *self,
                                                                               unsigned int flags);
int __attribute__((thiscall)) CMenuWidget_OnClickDefault(MenuWidget *self, int unused);
int __attribute__((thiscall)) CMenuWidget_BindCallbackByLabelString(MenuWidget *self,
                                                                    const char *name,
                                                                    MenuWidgetCb cb);
void __attribute__((thiscall)) CMenuWidget_InvokeAllBoundCallbacks(MenuWidget *self);
void __attribute__((thiscall)) CMenuConditionalGroupWidget_InitFromScript(MenuWidgetCondGroup *self,
                                                                          const uint8_t *rec);
void __attribute__((thiscall)) CMenuConditionalGroupWidget_ParseScriptData(MenuWidgetCondGroup *self,
                                                                           const uint8_t *rec);
void __attribute__((thiscall)) CMenuLabelWidget_InitFromScript(MenuWidget *self, const uint8_t *rec);
void __attribute__((thiscall)) CMenuActionWidget_InitFromScript(MenuWidgetAction *self,
                                                                const uint8_t *rec);

// ---------------------------------------------------------------- rebuilt in this chunk
// (I23 part 1, M038_reply 0x4efd30..0x4f1510, 12 of 25; session 62)
void __attribute__((thiscall)) CMenuPageLinkWidget_InitFromScript(MenuWidgetPageLink *self,
                                                                  const uint8_t *rec);
void __attribute__((thiscall)) CMenuDropdownWidget_InitFromScript(MenuWidgetDropdown *self,
                                                                  const uint8_t *rec);
void __attribute__((thiscall)) CMenuMultiColumnDropdownWidget_InitFromScript(
    MenuWidgetMultiDropdown *self, const uint8_t *rec);
void __attribute__((thiscall)) CMenuSliderWidget_InitFromScript(MenuWidgetSlider *self,
                                                                const uint8_t *rec);
void __attribute__((thiscall)) CMenuFortSelectorWidget_InitFromScript(MenuWidgetFortSel *self,
                                                                      const uint8_t *rec);
void __attribute__((thiscall)) CMenuFileListBoxWidget_InitFromScript(MenuWidgetFileListBox *self,
                                                                     const uint8_t *rec);
void __attribute__((thiscall)) CMenuWidget_RenderAlignedText(MenuWidget *self, uint32_t color);
void __attribute__((thiscall)) CMenuWidget_RenderBracketedGroupText(MenuWidget *self,
                                                                    uint32_t color);
// 0x4f0a90 receives the render color slot argument but NEVER uses it (RETN walk only sets
// bracketStyle bytes on the chain) - parameter kept for the vtbl slot 3 ABI.
void __attribute__((thiscall)) CMenuConditionalGroupWidget_Render(MenuWidgetCondGroup *self,
                                                                  uint32_t color);
void __attribute__((thiscall)) CMenuLabelWidget_Render(MenuWidget *self, uint32_t color);
int __attribute__((thiscall)) CMenuPageLinkWidget_OnClick(MenuWidgetPageLink *self,
                                                          uint8_t *outTargetPage);
int __attribute__((thiscall)) CMenuDropdownWidget_OnClick(MenuWidgetDropdown *self, int unused);

// ---------------------------------------------------------------- rebuilt in this chunk
// (I23 part 2, M038_reply 0x4f15a0..0x4f2370, 12 functions; session 63. Only
// 0x4f23d0 CFortListEntry_CreateFromFortFile is left for part 3.)
int __attribute__((thiscall)) CMenuMultiColumnDropdownWidget_OnClick(
    MenuWidgetMultiDropdown *self, int unused);
// the six RenderHighlighted take the BASE widget (their bodies are byte-identical and
// only touch base fields; jump/lookup tables sit in code caves after each RET, e.g.
// 0x4f1b64/0x4f1b80 - left in place by the 5-byte entry hooks):
void __attribute__((thiscall)) CMenuActionWidget_RenderHighlighted(MenuWidget *self);
void __attribute__((thiscall)) CMenuPageLinkWidget_RenderHighlighted(MenuWidget *self);
void __attribute__((thiscall)) CMenuDropdownWidget_RenderHighlighted(MenuWidget *self);
void __attribute__((thiscall)) CMenuMultiColumnDropdownWidget_RenderHighlighted(MenuWidget *self);
void __attribute__((thiscall)) CMenuSliderWidget_RenderHighlighted(MenuWidget *self);
void __attribute__((thiscall)) CMenuFortSelectorWidget_RenderHighlighted(MenuWidget *self);
// vtbl slot +0x10 (index 4) of every widget vtable (sprite.h:173): binds cb to the
// widget whose +0x60 ctrlId byte equals the FULL dword controlId.
int __attribute__((thiscall)) CMenuWidget_BindCallbackByControlID(MenuWidget *self,
                                                                  uint32_t controlId,
                                                                  MenuWidgetCb cb);
// 0x4f2010 thiscall(MenuPopup *popup) RET 4: clamps the popup dstRect from its
// srcRect size into UiSkin +0x88..+0x94 next to the widget.
void __attribute__((thiscall)) CMenuWidget_PositionPopupNearWidget(MenuWidget *self,
                                                                   MenuPopup *popup);
void __cdecl DestroyAllMenuPagesAndWidgets(void);                    // 0x4f20d0
char ***__attribute__((fastcall)) LoadStringTableResource(int sectionId); // 0x4f2150, ECX
void __attribute__((fastcall)) FreeStringTableResource(char ***table);     // 0x4f2370, ECX

// ---------------------------------------------------------------- rebuilt in this chunk
// (I23 part 3, session 64: the LAST function of M038.)
// 0x4f23d0: __stdcall with ONE 280-byte FortFindData passed by value on the stack,
// callee pops it (0x4f253c RET 0x118). Only caller seen: 0x4f2606 in 0x4f2540.
FortListEntry *__attribute__((stdcall)) CFortListEntry_CreateFromFortFile(FortFindData fd);
