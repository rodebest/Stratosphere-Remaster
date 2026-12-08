// Shared layouts for the main-menu sub-menu popup (Play Game / Tutorial) and the
// in-game tactical map screen. I33 chunk 1 (session 104).
//
// CSubMenuPopup: every offset below was seen as a load/store in the asm of the eight
// popup functions rebuilt in tacmap.cpp (strat_all.asm 345531..346492, read this
// session). The popup instance global is 0x005b7590 (menu.cpp g_pSubMenuPopup_5b7590).
//
// CTacticalMapScreen: layout from the M048_reply pack; the fields that its
// constructor 0x0050c300 actually writes (strat_all.asm 346766..346791, read this
// session: +0x1c, +0x30, +0x34, +0x54, +0x58, +0x178, +0x19c, +0x1a0, +0x1a4,
// +0x1a8, the 7 CSpriteSurfaces at +0x1ac..+0x34f, the CAnimatedSprite at +0x350 and
// the four pointers at +0x3b0..+0x3bc, plus the two state bytes +0x00/+0x01) are
// asm-checked. I33 chunk 2 (session 105) rebuilt 0x0050c3b0..0x0050e110 and confirmed
// the loads/stores at +0x02,+0x03 (c510), +0x09/+0x0a/+0x0d (cae0,d7b0), +0x0f (c510),
// +0x10 (d7b0), +0x20..+0x2e (c510,cae0,ce20,db40,e110), +0x30/34 (cae0,ce20),
// +0x3a (cae0), +0x3c..+0x44, +0x50 (daa0,db40,cae0,ce20), +0x58 (ce20,d7b0),
// +0x5c..+0x70 (daa0,e110,db40), +0x94..+0xa0 (cae0,d7b0,daa0), +0xb4..+0x120
// (c510,cae0,ce20), +0x124 markers zeroing (cae0), +0x174/178 (c3b0,d7b0,ce20),
// +0x19c/+0x1a0/+0x1a4 (c3b0,ca80,cae0), surf_314 fields (cae0,daa0), +0x3b0..+0x3bc
// (c3b0,c510,d7b0 blit). Still unverified by any rebuilt code: +0x54, +0x154..+0x173,
// +0x17c..+0x19b, the animSprite internals, markers[] field meanings.
// Size 0x3c0 is asm-checked (the 8th member
// CAnimatedSprite ends exactly at +0x3b0, four trailing dwords end at +0x3c0).
#pragma once

#include <windows.h>
#include <stdint.h>
#include <stddef.h>

#include "sprite.h"   // CSpriteSurface (0x3c), CAnimatedSprite (0x60), CTooltipBox, CFogOfWarSpanMap

struct CDirtyRectTracker;      // 0x10-byte layout is local to font.cpp:819; used by pointer here
struct IDirectDrawSurface2;    // forward declaration, as cursor.h does

// 0xA8 bytes: main-menu submenu popup dialog (menuId 0x12 = Play Game, 0x14 = Tutorial).
struct CSubMenuPopup {
    int32_t        stepCount;          // +0x00
    int32_t        frameCount;         // +0x04
    int32_t        menuId;             // +0x08 (0x12 = Play Game, 0x14 = Tutorial)
    int32_t        itemCount;          // +0x0c (7 for Play Game, 4 for Tutorial; set only for those two menuIds at 0x0050b5a6/0x0050b5af)
    int32_t        selectedIndex;      // +0x10 (-1 for none)
    int32_t        itemX;              // +0x14 (0x13c from Construct)
    int32_t        top;                // +0x18 (first row baseline origin from Construct)
    int32_t        itemSpacing;        // +0x1c (font height * 3/2)
    uint8_t        state;              // +0x20 (0..4 state machine, 0x0050b6a0)
    uint8_t        pad_21;             // +0x21
    uint8_t        exitCode;           // +0x22 (written by 0x0050bdf0, read by 0x0050be70)
    uint8_t        pad_23;             // +0x23
    char         **itemTexts;          // +0x24 (Mem_Alloc'd array of itemCount string copies)
    float          unk_28;             // +0x28 (deltaLeft)
    float          unk_2c;             // +0x2c (currentLeft, iris transition)
    float          unk_30;             // +0x30 (deltaRight)
    float          unk_34;             // +0x34 (currentRight)
    float          unk_38;             // +0x38 (deltaTop)
    float          unk_3c;             // +0x3c (currentTop)
    float          unk_40;             // +0x40 (deltaBottom)
    float          unk_44;             // +0x44 (currentBottom)
    uint8_t        mouseZone;          // +0x48 (0=outside rcDest, 1=items, 2=border/title, set at 0x0050b71a/720/726)
    uint8_t        mouseZonePrev;      // +0x49 (0x0050b6e2)
    uint16_t       pad_4a;             // +0x4a
    RECT           transitionRect;     // +0x4c (left=+0x4c, top=+0x50, right=+0x54, bottom=+0x58, 0x0050bad0)
    RECT           itemsRect;          // +0x5c (left=+0x5c, top=+0x60, right=+0x64, bottom=+0x68, 0x0050b669..0x0050b685)
    CSpriteSurface surface;            // +0x6c..+0xa7 (0x3c bytes, background sheet frame 1)
};
static_assert(sizeof(CSubMenuPopup) == 0xa8, "CSubMenuPopup size");
static_assert(offsetof(CSubMenuPopup, stepCount) == 0x00, "CSubMenuPopup::stepCount");
static_assert(offsetof(CSubMenuPopup, frameCount) == 0x04, "CSubMenuPopup::frameCount");
static_assert(offsetof(CSubMenuPopup, menuId) == 0x08, "CSubMenuPopup::menuId");
static_assert(offsetof(CSubMenuPopup, itemCount) == 0x0c, "CSubMenuPopup::itemCount");
static_assert(offsetof(CSubMenuPopup, selectedIndex) == 0x10, "CSubMenuPopup::selectedIndex");
static_assert(offsetof(CSubMenuPopup, itemX) == 0x14, "CSubMenuPopup::itemX");
static_assert(offsetof(CSubMenuPopup, top) == 0x18, "CSubMenuPopup::top");
static_assert(offsetof(CSubMenuPopup, itemSpacing) == 0x1c, "CSubMenuPopup::itemSpacing");
static_assert(offsetof(CSubMenuPopup, state) == 0x20, "CSubMenuPopup::state");
static_assert(offsetof(CSubMenuPopup, exitCode) == 0x22, "CSubMenuPopup::exitCode");
static_assert(offsetof(CSubMenuPopup, itemTexts) == 0x24, "CSubMenuPopup::itemTexts");
static_assert(offsetof(CSubMenuPopup, unk_28) == 0x28, "CSubMenuPopup::unk_28");
static_assert(offsetof(CSubMenuPopup, unk_44) == 0x44, "CSubMenuPopup::unk_44");
static_assert(offsetof(CSubMenuPopup, mouseZone) == 0x48, "CSubMenuPopup::mouseZone");
static_assert(offsetof(CSubMenuPopup, mouseZonePrev) == 0x49, "CSubMenuPopup::mouseZonePrev");
static_assert(offsetof(CSubMenuPopup, transitionRect) == 0x4c, "CSubMenuPopup::transitionRect");
static_assert(offsetof(CSubMenuPopup, itemsRect) == 0x5c, "CSubMenuPopup::itemsRect");
static_assert(offsetof(CSubMenuPopup, surface) == 0x6c, "CSubMenuPopup::surface");

// 0x10 bytes: single callout marker on the tactical map (M048_reply pack; NOT yet
// touched by any rebuilt function - verify in the 0x0050c3b0.. chunk).
struct CalloutMarker {
    int32_t unk_00;
    int32_t unk_04;
    int32_t unk_08;
    int32_t unk_0c;
};
static_assert(sizeof(CalloutMarker) == 0x10, "CalloutMarker size");

// 0x3C0 bytes: in-game tactical map overlay / pre-mission briefing screen.
struct CTacticalMapScreen {
    uint8_t              isInitialized;                 // +0x00 (zeroed by Construct 0x0050c36c)
    uint8_t              isOpen;                        // +0x01 (zeroed by Construct 0x0050c36e)
    uint8_t              unk_02;                        // +0x02
    uint8_t              unk_03;                        // +0x03
    uint8_t              isClosing;                     // +0x04
    uint8_t              fontIds[4];                    // +0x05..+0x08
    uint8_t              isBriefingOpenTransitionDone;  // +0x09 (d7b0: 0 = still opening; cae0/ctor zero)
    uint8_t              briefingScrollDone;            // +0x0a (d7b0: set when the intro scroll finished; cae0 zero)
    uint8_t              briefingScrollUpEnabled;       // +0x0b (0x0050ebf0 gates the scroll-up arrow zone)
    uint8_t              briefingScrollDownEnabled;     // +0x0c (0x0050ebf0 gates the scroll-down arrow zone)
    uint8_t              unk_0d;                        // +0x0d hover objective id (cae0 0xff at init; e990 re-computes per frame, 0xff = none)
    uint8_t              hoverObjectivePrev;            // +0x0e (0x0050e990: previous frame's id)
    uint8_t              scaledFontSel;                 // +0x0f (c510: 5 at 320x240, 8 else, then scaled by ky and stored back as byte)
    uint8_t              hoverActionId;                 // +0x10 (d7b0 compares 0xb / 1 for the hover branches)
    uint8_t              pad_11[11];                    // +0x11..+0x1b
    uint8_t             *radarMask;                     // +0x1c (zeroed by Construct 0x0050c377; allocated in BuildRadarCircleMask)
    int16_t              radarMaskPitch;                // +0x20 (cae0/c510: fog row count / mask width in bytes; e110 pitch)
    int16_t              scrollCounter;                 // +0x22 (cae0 zero; ce20 += invScaleXword, reset when > 10*that; db40 reads as angle offset)
    int16_t              invScaleX_word;                // +0x24 (cae0 = (int16)trunc(1.0f/scaleX_5c); c510 same)
    int16_t              invScaleX2_word;               // +0x26 (same value; db40 halves it via SAR AX,1)
    int16_t              invScaleY_word;                // +0x28 (trunc(1.0f/scaleY_60); db40 halves it)
    uint16_t             color_2a;                      // +0x2a
    uint16_t             color_2c;                      // +0x2c
    uint16_t             color_2e;                      // +0x2e
    int16_t             *camPosX;                       // +0x30 (zeroed by Construct 0x0050c37a)
    int16_t             *camPosZ;                       // +0x34 (zeroed by Construct 0x0050c37d)
    uint16_t             hoverWord_38;                  // +0x38 (0x0050e990: = old unk_3a)
    uint16_t             unk_3a;                        // +0x3a (0x0050c510 0xffff; e990 =0xffff per frame)
    int32_t              radarRadiusMaskUnits;          // +0x3c
    int32_t              unk_40;                        // +0x40
    int32_t              briefingFrameCount;            // +0x44
    uint8_t              pad_48[8];                     // +0x48..+0x4f
    int32_t              worldId;                       // +0x50
    int32_t              unk_54;                        // +0x54 (zeroed by Construct 0x0050c389)
    int32_t              unk_58;                        // +0x58 (zeroed by Construct 0x0050c386)
    float                scaleX_5c;                     // +0x5c
    float                scaleY_60;                     // +0x60
    float                radarRadiusWorld;              // +0x64
    float                radarRadiusPrev;               // +0x68
    int32_t              radarCenterMapX;               // +0x6c
    int32_t              radarCenterMapY;               // +0x70
    // Briefing iris-open transition floats (0x0050f430 writes all eight; asm-checked
    // I34 chunk 3, session 114: stores at 0x0050f467/490/4b2/4e6/4f5/501/513/525,
    // per-frame updates 0x0050f761..0x0050f772). The step is signed int /10.
    float                irisStepX1_74;                 // +0x74 (cursorX_5b7874 / 10)
    float                irisX1_78;                     // +0x78 cursorX - step; -= step/frame
    float                irisStepX2_7c;                 // +0x7c ((int16)width_5b75e0 - cursorX) / 10
    float                irisX2_80;                     // +0x80 cursorX + step; += step/frame
    float                irisStepY1_84;                 // +0x84 (cursorY_5b7878 / 10)
    float                irisY1_88;                     // +0x88 cursorY - step; -= step/frame
    float                irisStepY2_8c;                 // +0x8c ((int16)height_5b7834 - cursorY) / 10
    float                irisY2_90;                     // +0x90 cursorY + step; += step/frame
    float                scrollOffsetFloat;             // +0x94
    float                scrollOffsetMaxFloat;          // +0x98
    float                scaleX_9c;                     // +0x9c
    float                scaleY_a0;                     // +0xa0
    RECT                 briefingIrisRect;              // +0xa4..+0xb3 dest rect of the per-frame
                                                        // front-buffer Blt in 0x0050f430 (writes
                                                        // left/top at 0x0050f607/0x0050f61f,
                                                        // right/bottom at 0x0050f619/0x0050f630,
                                                        // ftol+clamp stores at 0x0050f6a4/6b9/6dd/6fa)
    RECT                 mapViewportRect;               // +0xb4
    RECT                 briefingPanelRect;             // +0xc4..+0xd3. c510 (0x0050cd36..0x0050cd67)
                                                        // and cae0 (0x0050c84c..0x0050c87f) init
                                                        // left/top/right/bottom; 0x0050f2c0 colorfills
                                                        // it, stores top(+0xc8)=title baseline and
                                                        // bottom(+0xd0)=body end+glyphH (asm-checked
                                                        // I34 chunk 3, session 114); d7b0 clamps the
                                                        // text scroll against bottom (0x0050d89a).
    RECT                 briefingTextRect;              // +0xd4
    RECT                 objectivesRect;                // +0xe4
    RECT                 statusBoxRect;                 // +0xf4
    RECT                 briefingScrollUpRect;          // +0x104 (ebf0 hover zone; c510 writes l=0x0050c97f
    RECT                 briefingScrollDownRect;        // +0x114   t=0x0050c948 r=0x0050c96b b=0x0050c962,
                                                        //          and 0x0050c9a0/9a6/9b4/98e for the 2nd)
    CalloutMarker        markers[3];                    // +0x124..+0x153 (0x0050e990 uses these quads as objective hit RECTs, count from 0x0056d674+24*mission - may read past 3 into pad_154)
    uint8_t              pad_154[32];                   // +0x154..+0x173
    CTooltipBox         *tooltipBox;                    // +0x174
    CDirtyRectTracker   *dirtyRectTracker;              // +0x178 (zeroed by Construct 0x0050c380)
    uint8_t              pad_17c[32];                   // +0x17c..+0x19b
    CFogOfWarSpanMap    *fogOfWarMap;                   // +0x19c (zeroed by Construct 0x0050c371)
    void                *spawnPoints;                   // +0x1a0 (zeroed by Construct 0x0050c39e)
    int32_t              unk_1a4;                       // +0x1a4 (zeroed by Construct 0x0050c30c)
    int32_t              unk_1a8;                       // +0x1a8 (zeroed by Construct 0x0050c312)
    CSpriteSurface       surf_1ac;                      // +0x1ac..+0x1e7 (ctor 0x00502ef0 at 0x0050c318)
    CSpriteSurface       surf_1e8;                      // +0x1e8..+0x223
    CSpriteSurface       surf_224;                      // +0x224..+0x25f
    CSpriteSurface       surf_260;                      // +0x260..+0x29b
    CSpriteSurface       surf_29c;                      // +0x29c..+0x2d7
    CSpriteSurface       surf_2d8;                      // +0x2d8..+0x313
    CSpriteSurface       surf_314;                      // +0x314..+0x34f
    CAnimatedSprite      animSprite_350;                // +0x350..+0x3af (CAnimatedSprite_Init 0x005035f0 at 0x0050c365)
    IDirectDrawSurface2 *surf_3b0;                      // +0x3b0 (zeroed by Construct 0x0050c38c)
    IDirectDrawSurface2 *surf_3b4;                      // +0x3b4 (zeroed by Construct 0x0050c392)
    IDirectDrawSurface2 *surf_3b8;                      // +0x3b8 (NOT zeroed by Construct)
    IDirectDrawSurface2 *surf_3bc;                      // +0x3bc (zeroed by Construct 0x0050c398)
};
static_assert(sizeof(CTacticalMapScreen) == 0x3c0, "CTacticalMapScreen size");
static_assert(offsetof(CTacticalMapScreen, isInitialized) == 0x00, "CTacticalMapScreen::isInitialized");
static_assert(offsetof(CTacticalMapScreen, isOpen) == 0x01, "CTacticalMapScreen::isOpen");
static_assert(offsetof(CTacticalMapScreen, isClosing) == 0x04, "CTacticalMapScreen::isClosing");
static_assert(offsetof(CTacticalMapScreen, fontIds) == 0x05, "CTacticalMapScreen::fontIds");
static_assert(offsetof(CTacticalMapScreen, isBriefingOpenTransitionDone) == 0x09, "CTacticalMapScreen::isBriefingOpenTransitionDone");
static_assert(offsetof(CTacticalMapScreen, briefingScrollDone) == 0x0a, "CTacticalMapScreen::briefingScrollDone");
static_assert(offsetof(CTacticalMapScreen, hoverActionId) == 0x10, "CTacticalMapScreen::hoverActionId");
static_assert(offsetof(CTacticalMapScreen, radarMask) == 0x1c, "CTacticalMapScreen::radarMask");
static_assert(offsetof(CTacticalMapScreen, radarMaskPitch) == 0x20, "CTacticalMapScreen::radarMaskPitch");
static_assert(offsetof(CTacticalMapScreen, hoverObjectivePrev) == 0x0e, "CTacticalMapScreen::hoverObjectivePrev");
static_assert(offsetof(CTacticalMapScreen, hoverWord_38) == 0x38, "CTacticalMapScreen::hoverWord_38");
static_assert(offsetof(CTacticalMapScreen, scrollCounter) == 0x22, "CTacticalMapScreen::scrollCounter");
static_assert(offsetof(CTacticalMapScreen, invScaleX_word) == 0x24, "CTacticalMapScreen::invScaleX_word");
static_assert(offsetof(CTacticalMapScreen, invScaleX2_word) == 0x26, "CTacticalMapScreen::invScaleX2_word");
static_assert(offsetof(CTacticalMapScreen, invScaleY_word) == 0x28, "CTacticalMapScreen::invScaleY_word");
static_assert(offsetof(CTacticalMapScreen, color_2a) == 0x2a, "CTacticalMapScreen::color_2a");
static_assert(offsetof(CTacticalMapScreen, camPosX) == 0x30, "CTacticalMapScreen::camPosX");
static_assert(offsetof(CTacticalMapScreen, camPosZ) == 0x34, "CTacticalMapScreen::camPosZ");
static_assert(offsetof(CTacticalMapScreen, radarRadiusMaskUnits) == 0x3c, "CTacticalMapScreen::radarRadiusMaskUnits");
static_assert(offsetof(CTacticalMapScreen, worldId) == 0x50, "CTacticalMapScreen::worldId");
static_assert(offsetof(CTacticalMapScreen, scaleX_5c) == 0x5c, "CTacticalMapScreen::scaleX_5c");
static_assert(offsetof(CTacticalMapScreen, scaleY_60) == 0x60, "CTacticalMapScreen::scaleY_60");
static_assert(offsetof(CTacticalMapScreen, radarRadiusWorld) == 0x64, "CTacticalMapScreen::radarRadiusWorld");
static_assert(offsetof(CTacticalMapScreen, radarRadiusPrev) == 0x68, "CTacticalMapScreen::radarRadiusPrev");
static_assert(offsetof(CTacticalMapScreen, radarCenterMapX) == 0x6c, "CTacticalMapScreen::radarCenterMapX");
static_assert(offsetof(CTacticalMapScreen, radarCenterMapY) == 0x70, "CTacticalMapScreen::radarCenterMapY");
static_assert(offsetof(CTacticalMapScreen, irisStepX1_74) == 0x74, "CTacticalMapScreen::irisStepX1_74");
static_assert(offsetof(CTacticalMapScreen, irisY2_90) == 0x90, "CTacticalMapScreen::irisY2_90");
static_assert(offsetof(CTacticalMapScreen, scrollOffsetFloat) == 0x94, "CTacticalMapScreen::scrollOffsetFloat");
static_assert(offsetof(CTacticalMapScreen, briefingIrisRect) == 0xa4, "CTacticalMapScreen::briefingIrisRect");
static_assert(offsetof(CTacticalMapScreen, scrollOffsetMaxFloat) == 0x98, "CTacticalMapScreen::scrollOffsetMaxFloat");
static_assert(offsetof(CTacticalMapScreen, scaleX_9c) == 0x9c, "CTacticalMapScreen::scaleX_9c");
static_assert(offsetof(CTacticalMapScreen, scaleY_a0) == 0xa0, "CTacticalMapScreen::scaleY_a0");
static_assert(offsetof(CTacticalMapScreen, mapViewportRect) == 0xb4, "CTacticalMapScreen::mapViewportRect");
static_assert(offsetof(CTacticalMapScreen, briefingPanelRect) == 0xc4, "CTacticalMapScreen::briefingPanelRect");
static_assert(offsetof(CTacticalMapScreen, briefingTextRect) == 0xd4, "CTacticalMapScreen::briefingTextRect");
static_assert(offsetof(CTacticalMapScreen, objectivesRect) == 0xe4, "CTacticalMapScreen::objectivesRect");
static_assert(offsetof(CTacticalMapScreen, statusBoxRect) == 0xf4, "CTacticalMapScreen::statusBoxRect");
static_assert(offsetof(CTacticalMapScreen, briefingScrollUpEnabled) == 0x0b, "CTacticalMapScreen::briefingScrollUpEnabled");
static_assert(offsetof(CTacticalMapScreen, briefingScrollDownEnabled) == 0x0c, "CTacticalMapScreen::briefingScrollDownEnabled");
static_assert(offsetof(CTacticalMapScreen, briefingScrollUpRect) == 0x104, "CTacticalMapScreen::briefingScrollUpRect");
static_assert(offsetof(CTacticalMapScreen, briefingScrollDownRect) == 0x114, "CTacticalMapScreen::briefingScrollDownRect");
static_assert(offsetof(CTacticalMapScreen, markers) == 0x124, "CTacticalMapScreen::markers");
static_assert(offsetof(CTacticalMapScreen, tooltipBox) == 0x174, "CTacticalMapScreen::tooltipBox");
static_assert(offsetof(CTacticalMapScreen, dirtyRectTracker) == 0x178, "CTacticalMapScreen::dirtyRectTracker");
static_assert(offsetof(CTacticalMapScreen, fogOfWarMap) == 0x19c, "CTacticalMapScreen::fogOfWarMap");
static_assert(offsetof(CTacticalMapScreen, spawnPoints) == 0x1a0, "CTacticalMapScreen::spawnPoints");
static_assert(offsetof(CTacticalMapScreen, unk_1a4) == 0x1a4, "CTacticalMapScreen::unk_1a4");
static_assert(offsetof(CTacticalMapScreen, unk_1a8) == 0x1a8, "CTacticalMapScreen::unk_1a8");
static_assert(offsetof(CTacticalMapScreen, surf_1ac) == 0x1ac, "CTacticalMapScreen::surf_1ac");
static_assert(offsetof(CTacticalMapScreen, surf_1e8) == 0x1e8, "CTacticalMapScreen::surf_1e8");
static_assert(offsetof(CTacticalMapScreen, surf_224) == 0x224, "CTacticalMapScreen::surf_224");
static_assert(offsetof(CTacticalMapScreen, surf_260) == 0x260, "CTacticalMapScreen::surf_260");
static_assert(offsetof(CTacticalMapScreen, surf_29c) == 0x29c, "CTacticalMapScreen::surf_29c");
static_assert(offsetof(CTacticalMapScreen, surf_2d8) == 0x2d8, "CTacticalMapScreen::surf_2d8");
static_assert(offsetof(CTacticalMapScreen, surf_314) == 0x314, "CTacticalMapScreen::surf_314");
static_assert(offsetof(CTacticalMapScreen, animSprite_350) == 0x350, "CTacticalMapScreen::animSprite_350");
static_assert(offsetof(CTacticalMapScreen, surf_3b0) == 0x3b0, "CTacticalMapScreen::surf_3b0");
static_assert(offsetof(CTacticalMapScreen, surf_3b4) == 0x3b4, "CTacticalMapScreen::surf_3b4");
static_assert(offsetof(CTacticalMapScreen, surf_3b8) == 0x3b8, "CTacticalMapScreen::surf_3b8");
static_assert(offsetof(CTacticalMapScreen, surf_3bc) == 0x3bc, "CTacticalMapScreen::surf_3bc");
