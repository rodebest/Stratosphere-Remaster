// Stratosphere rebuild - Milestone I4: shared 2D sprite / menu-widget types.
//
// One canonical definition per struct, merged from the local copies in the
// rebuild replies (CSpriteSurface: M036, M039-M042, M044-M049, M106-M109;
// CAnimatedSprite: M036, M040, M045, M047, M048; CTooltipBox: M045, M046, M048;
// CMenuWidget: M036-M039, digest section 1.2). Replies that used other spellings
// (e.g. "MenuWidget") reference these names after the merge step.
//
// Surface pointers are kept as `void *` (the replies' M042/M046 spelling) so
// this header does not pull <ddraw.h> into every consumer; vtable slots are
// documented below where the asm shows them.
//
// All offsets and struct sizes below were checked against decomp/strat_all.asm
// (or Ghidra disassembly) THIS session (session 20, 2026-10-28); sites:
//  CSpriteSurface (0x3c):
//   - Loader 0x0050323c..0x00503267 (tail of 0x00502f80, EBP = object):
//     ESI=[+0x2c] EDX=[+0x30] ECX=[+0x28] EAX=[+0x24]; writes [+0x04]=l,
//     [+0x08]=t, [+0x0c]=l+w, [+0x10]=t+h, [+0x14]=0, [+0x18]=0, [+0x1c]=w,
//     [+0x20]=h. 0x005031bc reads [+0x24] as byte width only when color depth
//     ([0x005bb3fc] != 8: `SHL EBX,0x1`), confirming +0x24 = width, +0x28 = height.
//   - Size 0x3c: loop `ADD EDI,0x3c` between calls to 0x00502ef0 (0x004f540b,
//     0x004f5423) and the embedded surface array in the menu struct at
//     +0x1ec, +0x228, +0x264, +0x2a0, +0x2dc, ... (LEA ECX immediates before the
//     0x00502f80 calls at 0x004f548b.. - step exactly 0x3c).
//   - +0x00 = IDirectDrawSurface2* itself (its COM vtable is dereferenced
//     directly: Lock = slot +0x58, Unlock +0x80, color-key call +0x74 in
//     0x00502f80; Blt slot +0x14 in 0x005039c0 `MOV EAX,[surface]; CALL [EAX+0x14]`
//     pattern -> wait, there obj[0] is read: see the note on CAnimatedSprite).
//   - rcSrc used as blit source: `LEA EDX,[ESI + 0x14]` at 0x00503550:00503ac4.
//   - +0x34/+0x38: never read at any site examined this session; kept as
//     padding that fixes the size at 0x3c (replies M040-M049 all assert 0x3c).
//  CAnimatedSprite (0x60):
//   - Size 0x60: array of 7 in the menu struct at +0x7c8, +0x828, +0x888,
//     +0x8e8, +0x948, +0x9a8, +0xa08 (LEA immediates before the 0x005035f0 calls
//     at 0x004f5429..0x004f5477) - step 0x60; +0x7c8 + 7*0x60 = 0xa68 = the
//     struct size confirmed by digest section 2.
//   - Init 0x005035f0 (thiscall): zeroes +0x00, +0x04, +0x08, +0x0c, +0x54,
//     +0x58, word +0x5c, bytes +0x51, +0x52 (leaves +0x50 to the caller).
//   - CAnimatedSprite_AdvanceFrameFixedPoint 0x00503d90 (thiscall RET 4):
//     `MOVSX EDI,word ptr [ECX + 0x5c]` (frameCount), `MOV EDX,[ECX + 0x58]`
//     (8.8 fixed-point accumulator), `INC dword ptr [ECX + 0x54]` /
//     `MOV dword ptr [ECX + 0x54],0` (frame-changed counter), frame =
//     `MOV EDX,[ECX]; MOV EDX,[EDX + acc>>8 *4]` stored to `[ECX + 4]`
//     -> +0x00 = CSpriteSurface *frames[], +0x04 = currentFrame.
//   - Blit-with-background 0x005039c0 (thiscall RET 8; page byte clamped <= 1):
//     page stride 0x10 for both rect arrays (`MOVSX EDI,BL; SHL EAX,0x4;
//     ADD EAX,ESI` and `LEA ECX,[EDI+0x3]; SHL ECX,0x4; LEA EDX,[ECX+ESI]`):
//     bgDestRect[2] at +0x10/+0x20 (writes [page*0x10+0x10..0x1c] from
//     frame +0x04..+0x10), bgSrcRect[2] at +0x30/+0x40 ([page+3]*0x10 base:
//     left=0, top at EAX+0x34 = +0x34/+0x44, w/h from frame rcDest extents).
//     `MOV EDX,dword ptr [ESI + EDI*0x4 + 0x8]` -> bgSurfaces[2] at +0x08/+0x0c.
//     `MOV AL,[ESI + 0x50]; TEST AL,AL; JLE` -> +0x50 signed mode byte
//     (0=off, 1=one page, 2=two); `MOV byte ptr [ESI + EDI*0x1 + 0x51],1` ->
//     bgSaved[2] at +0x51/+0x52.
//   - BlitIfFrameChanged 0x00503d50: `CMP dword ptr [ESI + 0x54], arg+1`;
//     returns `(page+1)*0x10 + this` -> dest rect for page p at this+0x10*(p+1).
//  CMenuWidget (0x48):
//   - Size 0x48: factory 0x004ef570 switches on the script type byte
//     (`ADD EAX,-0x2; CMP EAX,0xa` + jump table at 0x004ef724) and for the
//     plain base `PUSH 0x48; CALL 0x00523420` (operator new), then zeroes
//     +0x0c, +0x38, +0x3c, +0x40, +0x44 and stores vtable 0x0053d960; derived
//     types `new` 0x68/0x6c/0x80, call the base reset 0x004ef530 (stores
//     vtable 0x0053d840 + zeroes +0x0c/+0x38/+0x3c/+0x40/+0x44), then touch
//     ONLY +0x5c/+0x60 and swap in a derived vtable (0x0053d940/920/900/8e0...).
//   - +0x05 type byte: `CMP byte ptr [EBP + 0x5],AL` with AL=0xc at 0x004f3d08
//     (sibling search for type 12 = file list box).
//   - +0x0c text: freed via 0x00523220 in the dtor 0x004ef810 (`MOV EAX,[ESI+0xc]`),
//     string-scanned at 0x004f3dc6 (`MOV EDI,[ECX + 0xc]; SCASB`).
//   - +0x38 callback: `MOV dword ptr [ESI + 0x38],EDI` then `MOV EDX,0x5;
//     CALL EDI` at 0x004f1fcb.. with ECX=widget -> fastcall (ECX=widget,
//     EDX=event code). +0x3c next: `MOV EBP,[EBP + 0x3c]` sibling walk
//     (0x004f3d0d) and `CALL [child vtbl + 0x10]` recursion at 0x004f1fdd.
//     +0x40/+0x44 zeroed with that block (0x004ef5a1..0x004ef5aa); the names
//     prev/page are the M037/M038 replies' (consistent, not re-derived here).
//   - Base vtable 0x0053d840: 12 function pointers (Ghidra read_memory:
//     0x004efa10, 0x004ef9f0, 0x004efa30, 0x004efa50, 0x004efa60, 0x004efa80,
//     0x004efb10, 0x004ef550, 0x004f0d30, 0x004f02c0, 0x004f1860, 0x004efa50).
//   - Field names at +0x04..+0x34 follow the M038 reply (its static_asserts
//     passed); their offsets come from that reply and were NOT independently
//     re-derived this session, except +0x05 and +0x0c above. The derived-widget
//     "common tail" fields start at +0x48 (digest section 1.2; the factory
//     above zeroes +0x5c/+0x60 of it).
//  CTooltipBox (0x28):
//   - Size 0x28: `PUSH 0x28; CALL 0x00523420` then thiscall ctor 0x005047d0 at
//     0x004e8ecd..0x004e8f02; result stored to global 0x005ef320.
//   - Ctor 0x005047d0 (thiscall RET 0x14): `MOV byte ptr [ESI],0x12` when
//     [0x005b75e0] == 0x140 else 0x0c (font index byte at +0x00, passed to font
//     manager 0x004ff140); RECT writes +0x04=0, +0x08=0, +0x0c=w, +0x10=h and
//     +0x14=x, +0x18=y, +0x1c=x+w, +0x20=y+h; `MOV dword ptr [ESI + 0x24],EAX`
//     from surface factory 0x00500bc0, later used raw: `MOV EAX,[ESI+0x24];
//     MOV ECX,[EAX]; CALL [ECX + 0x14]` (IDirectDrawSurface2 Blt slot +0x14) ->
//     +0x24 is the bare surface pointer, NOT a CSpriteSurface wrapper.
#pragma once
#include <stddef.h>
#include <windows.h>
#include "../core/re.h"

#pragma pack(push, 1)

// ----------------------------------------------------------------------------
// CSpriteSurface - one loaded 2D sprite surface plus its blit rectangles.
// 0x3c bytes (size proven by the 0x3c stride arrays in the menu struct;
// +0x34/+0x38 are filler for now - no examined site reads them).
// The loaders that fill this are rebuilt in sprite.cpp as SpriteSheet_Load3/4
// (RE_REPLACE at 0x00502f80 / 0x00503280, thiscall RET 0xc / RET 0x10, ECX =
// destination object; Load3's last arg is a scale FLAG (only its low byte is
// tested), Load4 takes two width/height scale floats). Both call
// Sprites_TrackSurface() (sprite_restore.cpp) after the surface is filled.
struct CSpriteSurface {
    void   *surface;   // +0x00 IDirectDrawSurface2* (COM: Lock +0x58, Unlock +0x80, Blt +0x14)
    RECT    rcDest;    // +0x04 screen rect: {offsetX, offsetY, offsetX+width, offsetY+height}
    RECT    rcSrc;     // +0x14 source rect, usually {0, 0, width, height}
    int32_t width;     // +0x24
    int32_t height;    // +0x28
    int32_t offsetX;   // +0x2c screen x of rcDest.left
    int32_t offsetY;   // +0x30 screen y of rcDest.top
    int32_t unk_34;    // +0x34 (never read in the examined sites)
    int32_t unk_38;    // +0x38 (never read in the examined sites)
};
static_assert(sizeof(CSpriteSurface) == 0x3c, "CSpriteSurface size must be 0x3c");
static_assert(offsetof(CSpriteSurface, surface) == 0x00, "CSpriteSurface::surface");
static_assert(offsetof(CSpriteSurface, rcDest) == 0x04, "CSpriteSurface::rcDest");
static_assert(offsetof(CSpriteSurface, rcSrc) == 0x14, "CSpriteSurface::rcSrc");
static_assert(offsetof(CSpriteSurface, width) == 0x24, "CSpriteSurface::width");
static_assert(offsetof(CSpriteSurface, height) == 0x28, "CSpriteSurface::height");
static_assert(offsetof(CSpriteSurface, offsetX) == 0x2c, "CSpriteSurface::offsetX");
static_assert(offsetof(CSpriteSurface, offsetY) == 0x30, "CSpriteSurface::offsetY");

// ----------------------------------------------------------------------------
// CAnimatedSprite - frame-cycled chain of CSpriteSurfaces with optional
// double-buffered background save/restore (the "page" 0/1). 0x60 bytes
// (stride proven in the menu struct: 7 entries at +0x7c8..+0xa08).
// Frame advance is 8.8 fixed point (CAnimatedSprite_AdvanceFrameFixedPoint
// 0x00503d90, thiscall RET 4, returns 1 when the loop wrapped).
// Embeds at +0x30 inside the option-menu button record walked by menu.cpp
// (see 0x503d90 call there) - that record is NOT a CMenuWidget.
struct CAnimatedSprite {
    CSpriteSurface **frames;    // +0x00 array of frameCount CSpriteSurface* (indexed by acc>>8)
    CSpriteSurface  *currentFrame; // +0x04 selected by AdvanceFrameFixedPoint
    void  *bgSurfaces[2];       // +0x08/+0x0c IDirectDrawSurface2* background saves
    RECT   bgDestRect[2];       // +0x10 page0, +0x20 page1: where the bg was saved on the target
    RECT   bgSrcRect[2];        // +0x30 page0, +0x40 page1: local rect {0,0,w,h} to restore into
    int8_t bgSaveMode;          // +0x50 0 = none, 1 = one page, 2 = two pages (signed: JLE test)
    uint8_t bgSaved[2];         // +0x51/+0x52 page holds a valid saved background
    uint8_t pad_53;             // +0x53
    int32_t frameChangedCount;  // +0x54 frames the index did NOT change (reset on change)
    int32_t frameAccum;         // +0x58 8.8 fixed-point frame accumulator
    int16_t frameCount;         // +0x5c (MOVSX at 0x00503d98)
    uint16_t pad_5e;            // +0x5e
};
static_assert(sizeof(CAnimatedSprite) == 0x60, "CAnimatedSprite size must be 0x60");
static_assert(offsetof(CAnimatedSprite, frames) == 0x00, "CAnimatedSprite::frames");
static_assert(offsetof(CAnimatedSprite, currentFrame) == 0x04, "CAnimatedSprite::currentFrame");
static_assert(offsetof(CAnimatedSprite, bgSurfaces) == 0x08, "CAnimatedSprite::bgSurfaces");
static_assert(offsetof(CAnimatedSprite, bgDestRect) == 0x10, "CAnimatedSprite::bgDestRect");
static_assert(offsetof(CAnimatedSprite, bgSrcRect) == 0x30, "CAnimatedSprite::bgSrcRect");
static_assert(offsetof(CAnimatedSprite, bgSaveMode) == 0x50, "CAnimatedSprite::bgSaveMode");
static_assert(offsetof(CAnimatedSprite, frameChangedCount) == 0x54, "CAnimatedSprite::frameChangedCount");
static_assert(offsetof(CAnimatedSprite, frameAccum) == 0x58, "CAnimatedSprite::frameAccum");
static_assert(offsetof(CAnimatedSprite, frameCount) == 0x5c, "CAnimatedSprite::frameCount");

// ----------------------------------------------------------------------------
// CMenuWidget - base class of every menu/GUI widget ("MenuWidget" in the
// M036/M037 replies; same struct, vtable 0x0053d840). Base header is 0x48
// bytes: derived widgets (new 0x68/0x6c/0x80 in factory 0x004ef570) start
// their own fields at +0x48. Factory dispatches on the +0x05 type byte
// (script type - 2, jump table 0x004ef724); types 3..7 and 10 share a
// "common tail" the factory zeroes at +0x5c/+0x60 (digest section 1.2).
// Fields +0x04..+0x34 carry the M038 reply's names (its static_asserts
// passed at build); only +0x00 vtbl, +0x05 type, +0x0c text, +0x38 callback,
// +0x3c/+0x40/+0x44 link block are asm-confirmed this session - see header
// comment. Callback ABI: fastcall (ECX = widget, EDX = event code), e.g.
// event 5 fired at 0x004f1fcd.
struct CMenuWidget {
    void **vtbl;            // +0x00 base vtable 0x0053d840 (12 slots; slot +0x10 = BindCallbackByControlID)
    uint8_t unk_04;         // +0x04 (M037: 1 = label points into the menu label table)
    uint8_t type;           // +0x05 widget type byte (12 = CMenuFileListBoxWidget)
    uint8_t fontId;         // +0x06 (M036/M038: font index for hover text)
    uint8_t bracketStyle;   // +0x07 (M038)
    int16_t selectedIndex;  // +0x08 (M038; M037 saw int32 here: dropdown selection)
    uint16_t unk_0a;        // +0x0a
    char    *text;          // +0x0c owned string (freed by dtor 0x004ef810 unless flag @+0x04)
    uint8_t  unk_10;        // +0x10
    uint8_t  enabled;       // +0x11 (M038: enabled / M037: active)
    uint16_t unk_12;        // +0x12
    int32_t  fontAlign;     // +0x14 (M038)
    int32_t  marginLeft;    // +0x18 (M038)
    int32_t  lineSpacing;   // +0x1c (M038)
    int32_t  x;             // +0x20 (M038)
    int32_t  y;             // +0x24 (M038)
    int32_t  rectX;         // +0x28 (M038)
    int32_t  rectY;         // +0x2c (M038)
    int32_t  renderedWidth; // +0x30 (M038)
    int32_t  renderedHeight;// +0x34 (M038)
    void    *callback;      // +0x38 fastcall(ECX=widget, EDX=eventCode)
    CMenuWidget *next;      // +0x3c sibling list (walk at 0x004f3d0d; recursion at 0x004f1fdd)
    CMenuWidget *prev;      // +0x40 (M037/M038; slot zeroed with the block at 0x004ef5a1)
    void    *page;          // +0x44 owning menu page (M037/M038; slot zeroed at 0x004ef5a1)
};
static_assert(sizeof(CMenuWidget) == 0x48, "CMenuWidget size must be 0x48");
static_assert(offsetof(CMenuWidget, type) == 0x05, "CMenuWidget::type");
static_assert(offsetof(CMenuWidget, text) == 0x0c, "CMenuWidget::text");
static_assert(offsetof(CMenuWidget, callback) == 0x38, "CMenuWidget::callback");
static_assert(offsetof(CMenuWidget, next) == 0x3c, "CMenuWidget::next");
static_assert(offsetof(CMenuWidget, prev) == 0x40, "CMenuWidget::prev");
static_assert(offsetof(CMenuWidget, page) == 0x44, "CMenuWidget::page");

// The M036/M037 replies spell the same base class "MenuWidget"; merges
// reference this typedef instead of re-defining it.
typedef CMenuWidget MenuWidget;

// ----------------------------------------------------------------------------
// CTooltipBox - hover tooltip: a bare offscreen surface with the wrapped text
// and the screen rectangle it is blitted to. 0x28 bytes (`new 0x28` + ctor
// 0x005047d0 at 0x004e8ecd). Ctor is thiscall RET 0x14 (5 stack args: x, y,
// text, alignment mode 0..8, ...); mode switches at 0x00504af4.
struct CTooltipBox {
    uint8_t fontId;      // +0x00 font index (0x12 at 640x480, else 0xc; see ctor)
    uint8_t pad_01[3];   // +0x01
    RECT    rcSurface;   // +0x04 {0, 0, textW, textH} inside the tooltip surface
    RECT    rcScreen;    // +0x14 {x, y, x+textW, y+textH} on screen (clamped to display size)
    void   *surface;     // +0x24 IDirectDrawSurface2* (Blt slot +0x14; NOT a CSpriteSurface)
};
static_assert(sizeof(CTooltipBox) == 0x28, "CTooltipBox size must be 0x28");
static_assert(offsetof(CTooltipBox, fontId) == 0x00, "CTooltipBox::fontId");
static_assert(offsetof(CTooltipBox, rcSurface) == 0x04, "CTooltipBox::rcSurface");
static_assert(offsetof(CTooltipBox, rcScreen) == 0x14, "CTooltipBox::rcScreen");
static_assert(offsetof(CTooltipBox, surface) == 0x24, "CTooltipBox::surface");

// ----------------------------------------------------------------------------
// CFogOfWarSpanMap (0x1c) - per-row linked lists of revealed/hidden scanline
// spans, addressed by a row index (clamped by the caller to <= 0x77).  Every
// row list ends in the ONE shared sentinel node {0xffff, 0xffff, next=0} that
// the ctor allocates before the rows.
// Offsets and sizes read from the asm of 0x00504010/0x005040d0/0x00504140/
// 0x00504270/0x00504340 THIS session (I30 chunk 2, 2026-10-30):
//   - Size 0x1c: `PUSH 0x1c; CALL 0x00523420` at 0x0050caa0, ctor 0x00504010
//     called at 0x0050cac0, result stored to world+0x19c (in 0x0050ca80); the
//     same slot is destructed via 0x005040d0 (0x0050ca90) then Mem_Free.
//   - +0x00 totalSpanCount: ctor `MOV EDX,[ESI+0x8]; SHL EDX,0x1; MOV [ESI],EDX`
//     (0x005040a8-0x005040c2 - rowCount*2, one span + one shared sentinel per
//     row, digest M045 note 3); INC at 0x00504254 (split) and DEC at
//     0x005041fc (node removal); rewritten to rowCount at 0x00504459 (the
//     deserializer), then INC per appended node (0x005044d3).
//   - +0x04 spanWidth: ctor `AND EBP,0xffff; MOV [ESI+0x4],EBP`
//     (0x005040b4/0x005040c4, the leftmost ctor arg); used as the FIDIV
//     denominator when serializing (0x005042d5/0x005042e9) and as the FILD
//     multiplicand when deserializing (0x005043d5/0x005043e7).
//   - +0x08 rowCount (WORD): `MOV word ptr [ESI + 0x8],DI` (0x00504021); loop
//     bound in 0x005040d0 (unsigned `CMP DI,word; JC` 0x00504120) and in
//     0x00504270 (`JL` 0x00504309 - signed against a zero-extended AX),
//     `MOV [ESI],ECX` zero-extended at 0x00504451.
//   - +0x0a: zeroed once in the ctor (0x005040ac `MOV word ptr [ESI+0xa],0x0`);
//     never read in the five functions above, so kept as an unknown WORD.
//   - +0x0c/+0x10/+0x14 walk scratch: `[ESI+0xc]` = the node being unlinked
//     (0x005040fb, 0x0050436a, 0x00504523), `[ESI+0x10]` = node->next lookahead
//     (0x00504196), `[ESI+0x14]` = the moving cursor / list head (0x005040f1,
//     0x00504185, 0x00504212, 0x00504490, ...).
//   - +0x18 rows: `PUSH rowCount*4; CALL 0x00523420` (0x00504029-0x00504035),
//     indexed `[rows[row] ]` in 0x0050417f, 0x005041c5, 0x00504297, 0x00504408,
//     0x0050448d, 0x005044c3.
//   - Nodes are 8 bytes: `PUSH 0x8; CALL 0x00523420` (0x00504038, 0x00504069,
//     0x00504222, 0x0050449d); x1 WORD at +0x00 (0xffff = the sentinel,
//     `CMP word ptr [EAX],0xffff` 0x00504104), x2 WORD at +0x02, next DWORD at
//     +0x04 (0x0050408b).
// The 0x10 block returned by 0x00504270 is the same shape savegame.h already
// calls SFogOfWarSerializedSpans; the field names there are unchanged and the
// +0x04/+0x08 slots are spanWidth/rowCount in the asm (0x0050432a/0x00504332).
struct CFogOfWarSpanNode {
    uint16_t x1;                      // +0x00 left edge (0xffff = row sentinel)
    uint16_t x2;                      // +0x02 right edge (0xffff = row sentinel)
    struct CFogOfWarSpanNode *next;   // +0x04
};
static_assert(sizeof(CFogOfWarSpanNode) == 0x08, "CFogOfWarSpanNode must be 8 bytes");
static_assert(offsetof(CFogOfWarSpanNode, x1) == 0x00, "CFogOfWarSpanNode::x1");
static_assert(offsetof(CFogOfWarSpanNode, x2) == 0x02, "CFogOfWarSpanNode::x2");
static_assert(offsetof(CFogOfWarSpanNode, next) == 0x04, "CFogOfWarSpanNode::next");

struct CFogOfWarSpanMap {
    int32_t  totalSpanCount;       // +0x00 nodes live (ctor: rowCount*2)
    int32_t  spanWidth;            // +0x04 normalization denominator (WORD-valued)
    int16_t  rowCount;             // +0x08 number of rows in `rows`
    int16_t  unk_0a;               // +0x0a zeroed by the ctor, never read here
    CFogOfWarSpanNode *prevNode;   // +0x0c walk scratch
    CFogOfWarSpanNode *nextNode;   // +0x10 walk scratch (node->next lookahead)
    CFogOfWarSpanNode *curNode;    // +0x14 walk cursor / current list head
    CFogOfWarSpanNode **rows;      // +0x18 rowCount list heads
};
static_assert(sizeof(CFogOfWarSpanMap) == 0x1c, "CFogOfWarSpanMap size must be 0x1c");
static_assert(offsetof(CFogOfWarSpanMap, totalSpanCount) == 0x00, "fog totalSpanCount");
static_assert(offsetof(CFogOfWarSpanMap, spanWidth) == 0x04, "fog spanWidth");
static_assert(offsetof(CFogOfWarSpanMap, rowCount) == 0x08, "fog rowCount");
static_assert(offsetof(CFogOfWarSpanMap, unk_0a) == 0x0a, "fog unk_0a");
static_assert(offsetof(CFogOfWarSpanMap, prevNode) == 0x0c, "fog prevNode");
static_assert(offsetof(CFogOfWarSpanMap, nextNode) == 0x10, "fog nextNode");
static_assert(offsetof(CFogOfWarSpanMap, curNode) == 0x14, "fog curNode");
static_assert(offsetof(CFogOfWarSpanMap, rows) == 0x18, "fog rows");

// The alignment-mode argument of CTooltipBox_Ctor 0x005047d0 (jump table read
// with Ghidra read_memory at 0x00504af4 THIS session):
//   0x005048cf none, 0x005048b9 x-w/2, 0x00504a6e x-w, 0x00504a7a x-w,y-h/2,
//   0x00504ab4 y-h, 0x00504a85 x-w/2,y-h, 0x00504aad x-w,y-h,
//   0x00504adc y-h/2, 0x00504ac6 x-w/2,y-h/2.
enum CTooltipBoxAlignMode {
    kTipAlignAnchor          = 0,
    kTipAlignCenterH         = 1,
    kTipAlignRightOfAnchor   = 2,
    kTipAlignRightAboveHalf  = 3,
    kTipAlignAbove           = 4,
    kTipAlignCenterHAbove    = 5,
    kTipAlignRightAbove      = 6,
    kTipAlignAboveHalf       = 7,
    kTipAlignCenterBoth      = 8
};

#pragma pack(pop)

// CFortYardScreen - 0xa68 bytes (PUSH 0xa68 / CALL 0x00523420 at 0x004ac480).
// Moved from src/game/screens.cpp and src/game/menu.cpp (HC3).
// +0x14 is signed int8_t per 0x004f5223 MOVSX EAX,byte ptr [ESI + 0x14].
struct CFortYardScreen {
    int32_t         m_savedCamParam0;         // +0x00 fortress mgr offset 0x0c
    int32_t         m_savedCamParam1;         // +0x04 fortress mgr offset 0x10
    int32_t         m_savedCamParam2;         // +0x08 fortress mgr offset 0x08
    float           m_savedCamParam3;         // +0x0c camera pitch angle (float [0x5bde68]; dword MOVs
    float           m_savedCamParam4;         // +0x10 camera yaw angle    0x004f5f8a/0x004f6228: bit copies)
    int8_t          m_activeState;            // +0x14 1 = yard, 2 = file dialog open, 3 = leaving (MOVSX at 0x4f5223)
    uint8_t         m_fortressParam15;        // +0x15
    uint8_t         m_isTestDriving;          // +0x16 "Test Drive" is running
    uint8_t         m_returnFromTestDrive;    // +0x17 set when the test drive should end
    char            m_textBuffer[0x101];      // +0x18 sprintf target for every HUD string
    int8_t          m_classTier;              // +0x119 0..5 (Ionus..Apocalypse), signed: TEST/JLE
    int8_t          m_classBtnState;          // +0x11a 0 = normal, 1 = hover, 2 = clicked; SIGNED: sprite idx MOVSX 004f5cdb/004f78d7/004f7c2d
    int8_t          m_classBtnState2;         // +0x11b same, for the downgrade button; SIGNED: MOVSX 004f5cf4/004f78fd/004f7c53
    int8_t          m_techLevel;              // +0x11c 0..7; SIGNED: 004f6722 TEST AL,AL/JLE, 004f6607 CMP AL,7/JGE, 004f6646/67bc MOVSX
    int8_t          m_commandTier;            // +0x11d 0..4; SIGNED: 004f69c7 TEST/JLE, 004f68b6 CMP AL,4/JGE, 004f6963 MOVSX+JA
    uint8_t         m_isModified;             // +0x11e unsaved changes in the yard
    uint8_t         m_pointAnimUp;            // +0x11f play the "points up" cue once
    uint8_t         m_pointAnimDown;          // +0x120 play the "points down" cue once
    uint8_t         m_hoveredControlId;       // +0x121 written by HitTestMaskAtCursor
    uint8_t         pad_122[2];               // +0x122
    void           *m_hitMask1;               // +0x124 8-bit hit mask, loaded from archive id 0x2e
    void           *m_hitMask2;               // +0x128 second mask, id 0x2f; checked first, wins
    int32_t         unk_12c;                  // +0x12c only zeroed, never read here
    int32_t         m_commandUpgradeCost[5];  // +0x130 0, 30000, 35000, 45000, 75000
    int32_t         m_techUpgradeCost[8];     // +0x144 0, 6000, 9000, 10000, 20000, 35000, 50000, 70000
    int32_t         m_fortPointsCurrent;      // +0x164 points already committed to the class
    int32_t         m_fortPointsTarget;       // +0x168
    int32_t         m_fortPointsDelta;        // +0x16c points still to animate towards Current
    int32_t         m_stateStep;              // +0x170 0/1 = setup, >1 = interactive
    int32_t         m_mouseHeldFrames;        // +0x174 frames the left button has been held
    float           m_uiBoundsX0;             // +0x178
    float           m_uiBoundsX1;             // +0x17c
    float           m_uiBoundsX2;             // +0x180
    float           m_uiBoundsX3;             // +0x184
    float           m_uiBoundsY0;             // +0x188
    float           m_uiBoundsY1;             // +0x18c
    float           m_uiBoundsY2;             // +0x190 (unk_190, only written)
    float           m_uiBoundsY3;             // +0x194
    float           m_defaultCamDistance;     // +0x198 10000.0f
    float           m_defaultCamHeight;       // +0x19c 10000.0f
    float           m_camDistance;            // +0x1a0
    float           m_camHeight;              // +0x1a4
    float           m_camDistSaved;           // +0x1a8
    float           m_camHeightSaved;         // +0x1ac
    int32_t         m_camParam20c;            // +0x1b0 copy of fort +0x20c
    float           m_resourceOreRatio;       // +0x1b4 default 0.33f
    float           m_resourceEnergyRatio;    // +0x1b8 default 0.34f
    float           m_resourceCrystalRatio;   // +0x1bc default 0.33f
    float           m_resourceOreQuantity;    // +0x1c0
    float           m_resourceEnergyQuantity; // +0x1c4
    float           m_resourceCrystalQuantity;// +0x1c8
    float           m_sliderIncrement;        // +0x1cc set by the mouse-held-frame ladder
    int32_t         m_camParam2a0;            // +0x1d0 copy of fort +0x2a0
    int32_t         m_camParam12d;            // +0x1d4 copy of (int8_t) fort +0x12d
    uint8_t         pad_1d8[0x10];            // +0x1d8
    void           *m_offscreenSurf;          // +0x1e8 background held for the yard (QuickSurfCreate)
    CSpriteSurface  m_sprites[25];            // +0x1ec 25 * 0x3c; 0-3 static UI, 4-18 buttons, 19-24 class buttons
    CAnimatedSprite m_animatedSprites[7];     // +0x7c8 7 * 0x60; 0 points, 1 tech, 2 command, 3-5 resources, 6 point animation
};
static_assert(sizeof(CFortYardScreen) == 0xa68, "CFortYardScreen size");
static_assert(offsetof(CFortYardScreen, m_activeState) == 0x14, "m_activeState");
static_assert(offsetof(CFortYardScreen, m_isTestDriving) == 0x16, "m_isTestDriving");
static_assert(offsetof(CFortYardScreen, m_returnFromTestDrive) == 0x17, "m_returnFromTestDrive");
static_assert(offsetof(CFortYardScreen, m_textBuffer) == 0x18, "m_textBuffer");
static_assert(offsetof(CFortYardScreen, m_classTier) == 0x119, "m_classTier");
static_assert(offsetof(CFortYardScreen, m_classBtnState) == 0x11a, "m_classBtnState");
static_assert(offsetof(CFortYardScreen, m_classBtnState2) == 0x11b, "m_classBtnState2");
static_assert(offsetof(CFortYardScreen, m_techLevel) == 0x11c, "m_techLevel");
static_assert(offsetof(CFortYardScreen, m_commandTier) == 0x11d, "m_commandTier");
static_assert(offsetof(CFortYardScreen, m_isModified) == 0x11e, "m_isModified");
static_assert(offsetof(CFortYardScreen, m_hoveredControlId) == 0x121, "m_hoveredControlId");
static_assert(offsetof(CFortYardScreen, m_hitMask1) == 0x124, "m_hitMask1");
static_assert(offsetof(CFortYardScreen, m_hitMask2) == 0x128, "m_hitMask2");
static_assert(offsetof(CFortYardScreen, m_commandUpgradeCost) == 0x130, "m_commandUpgradeCost");
static_assert(offsetof(CFortYardScreen, m_techUpgradeCost) == 0x144, "m_techUpgradeCost");
static_assert(offsetof(CFortYardScreen, m_fortPointsCurrent) == 0x164, "m_fortPointsCurrent");
static_assert(offsetof(CFortYardScreen, m_fortPointsTarget) == 0x168, "m_fortPointsTarget");
static_assert(offsetof(CFortYardScreen, m_fortPointsDelta) == 0x16c, "m_fortPointsDelta");
static_assert(offsetof(CFortYardScreen, m_stateStep) == 0x170, "m_stateStep");
static_assert(offsetof(CFortYardScreen, m_mouseHeldFrames) == 0x174, "m_mouseHeldFrames");
static_assert(offsetof(CFortYardScreen, m_sliderIncrement) == 0x1cc, "m_sliderIncrement");
static_assert(offsetof(CFortYardScreen, m_offscreenSurf) == 0x1e8, "m_offscreenSurf");
static_assert(offsetof(CFortYardScreen, m_sprites) == 0x1ec, "m_sprites");
static_assert(offsetof(CFortYardScreen, m_animatedSprites) == 0x7c8, "m_animatedSprites");

// g_TooltipBox (the tooltip box object at 0x005ef320, created at 0x004e8f02) is in
// src/data/globals.h (D8 task, included below), typed CTooltipBox * as before.
#include "../data/globals.h"
