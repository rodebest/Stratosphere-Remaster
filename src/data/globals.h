// Every global of the original strat.exe (.rdata/.data/.bss) that src/ uses, ONE line per address,
// sorted by address. Files include this header and use these names instead of their own #define or an
// inline RE_GLOBAL(type, 0x...). In Phase 3 (Milestone 125) the lines become `extern` declarations of
// the regenerated data and no user of a name has to change.
//
// Forms (the only two that tools/scripts/data_symbols.py accepts here):
//   #define g_name_5b3a50  RE_GLOBAL(HRESULT, 0x005b3a50)    // scalar or struct, used as an lvalue
//   #define g_LzhLeft      ((uint16_t *)0x005e24b8)          // array, used as g_LzhLeft[i]
// Names: keep the existing name when only one name is used for the address in src/; otherwise pick the
// clearest and add the address (g_pBackBuffer_5fe230). Types come from the asm (operand size), not from
// the AI replies. Macros are textual, so a struct type only has to be complete where the name is used.
// Gate: python tools/scripts/data_symbols.py --check <files>   (TASKS.md rule 10, D tasks)
#pragma once
#include "../core/re.h"

// Forward declarations for the types named in macro bodies below (a struct type
// only has to be complete where a name is USED, so a declaration suffices).
struct SoundManager;
struct CMatrix4x4;    // mathtypes.h
struct ProjArchetype; // projectile.h
struct DisplayMode;   // strat.h
// D9 (menu.cpp) additions; every struct below is DEFINED (class or struct) in the TU that
// uses the name (menu.cpp/components.h/msound.h), the declaration only names the pointer type.
struct CFortress;
struct CMainMenuButton;
struct CTooltipBox;
struct FMVTableEntry;
struct KeyBindWidget;
struct KeyNameEntry;
struct ModalGate573bbc;
struct ScreenView5bbe64;
struct SoundStreamObj;
// D4 (texture/display files): the asset-list entry types are defined in component.h
// (explore.cpp already names these two slots); IDirectDrawPalette comes from ddraw.h.
struct CMaterialAssetRe;
struct CTextureAssetRe;
struct IDirectDrawPalette;
struct CSoftwareCursorManager;
struct IDirect3DDeviceRaw;
struct PaletteEntryRGBA;   // sky.h:147 (4-byte entry)
struct IDirectDrawSurface2;  // (g_pBackBufferSurf2_5fe230 view, mpsetup.cpp)
struct IDirectDrawSurface3;  // the ddraw.h COM interface (g_pPrimarySurface_5fe22c /
                             // g_pBackBuffer_5fe230 / g_BackBufferSurface_5fe234 /
                             // g_pSurface_5fe238 contents views; TUs without ddraw.h
                             // only compare/cast these names)
// D7 (savegame/src/debug): both structs are DEFINED in game/savegame.h
// (CUIWindow :106, CSavePointerFixupTable :55).
struct CUIWindow;
struct CSavePointerFixupTable;
struct CNetWorldSyncManager;   // DEFINED in game/mpsetup.h (g_NetSession_574644 contents view)
struct ModeTable;              // DEFINED in game/ddraw_display.cpp (g_ModeTable_5fe24c struct view)
struct CDaveArchive;           // DEFINED in game/vfs.h (g_daveArchive* in-place block views)
struct CCameraController;      // DEFINED in game/camera.cpp (g_pCameraController_5bde80 contents)
struct UiSkin;                    // menu skin object (g_pMenuEngine_5bda78)
struct CEditorModelDescriptor;    // editor model slot (g_aEditorModelDescriptors_58a0d8)
struct CDynArrayPtrOwner;         // game/containers.h (owner blocks in .data)
struct CProjectileOrEffect;       // game/component.h:1752 (g_pObjListA_5acc40 contents view)
struct CGameClock;                // game/explore.h (g_GameClockObj_5bd928 block)
struct SScriptVMM51;              // scriptvm/savegame (g_MissionScriptVM_5bdeac contents)
struct CEditorLayer;              // game/world_editor.h (g_EditorLayers in-place array)
struct CollGridHdr;               // game/projectile.cpp:2620 (g_CollisionGridB/C/D slot views)
struct BlitClipRect;              // game/projectile.cpp:4688 (g_rectUiA/B/C cast bodies)
struct CDynArray;                 // game/containers.h (g_TerrainGrid and friends)
struct CSpriteSheet;              // game/world.h:293 (g_pRadarSpriteSheet_5b7124 view)
// g_MouseLive's MouseRec is NOT forward-declared here: it lives in the unnamed
// namespace of game/fastmouse.h (dll_hash identity); users include that header.
// Draw-text slot type of g_pfnDrawText_5b3fb0 (D11 s160: moved here from
// world_editor.cpp:3019; world_editor.cpp keeps an IDENTICAL local typedef (legal
// C++ redefinition); scriptvm.cpp's old alias typedef RenderTextFn_5b3fb0 was deleted).
typedef void (__fastcall *DrawText2DFn)(int fontIdx, uint8_t color, int x, int y, const char *pszText, const void *pClipRect);
// g_ActiveWeatherSystem_5e0a44's typed view is now also used in savegame.cpp,
// which does not include sky.h; the struct is DEFINED there (sky.h:259).
struct CWeatherParticleSystem;

// .rdata 0x0053b000..0x0053eb66
// QueryInterface riid pushed at 0x00500c3a (font.cpp/sprite.cpp surface helpers).
#define g_p_53b058                       ((void *)(uintptr_t)0x0053b058u)   // D11 auto-name (site src/game/net_chat.cpp:261)
#define g_p_53b060                       ((void **)(uintptr_t)0x0053b060u)   // D11 auto-name (site src/game/net_chat.cpp:598)
#define k_f_53b090                       ((const float *)(uintptr_t)0x0053b090u)   // D11 auto-name (site src/game/net_sync.cpp:4034)
#define k_f_53b0b0                       ((const float *)(uintptr_t)0x0053b0b0u)   // D11 auto-name (site src/game/net_sync.cpp:4238)
#define g_p_53b120                       ((void *)(uintptr_t)0x0053b120u)   // D11 auto-name (site src/game/net_opcodes.cpp:578)
#define g_p_53b298                       ((void *)(uintptr_t)0x0053b298u)   // D11 auto-name (site src/game/net_opcodes.cpp:572)
#define g_p_53b4d0                       ((void *)(uintptr_t)0x0053b4d0u)   // D11 auto-name (site src/game/net_sync.cpp:5251)
#define g_p_53b5d8                       ((void *)(uintptr_t)0x0053b5d8u)   // D11 auto-name (site src/game/net_transport.cpp:246)
#define kCoalesceFlushRatio_53b644 RE_GLOBAL(const float, 0x0053b644)
#define DPLOBBY_VTABLE          ((void *)0x0053b670)     // CDirectPlayLobby vtable (stored by 0x00415f70)
#define NETHOST_VTABLE ((void *)0x0053b678)
#define g_p_53b69c                       ((void *)(uintptr_t)0x0053b69cu)   // D11 auto-name (site src/game/d3dapp.cpp:559)
#define g_DoubleOne_53b6d0              RE_GLOBAL(const double, 0x0053b6d0)
#define g_p_53b708                       ((void *)(uintptr_t)0x0053b708u)   // D11 auto-name (site src/game/d3dapp.cpp:4768)
#define g_fQuantHealthEncodeScale RE_GLOBAL(const float, 0x0053b720)
#define g_fQuantHealthDecodeScale RE_GLOBAL(const float, 0x0053b724)
#define g_fConst_0053b728 RE_GLOBAL(const float, 0x0053b728)  // slot-tick period, FSUB at 0041eca4
#define g_p_53b72c                       ((const void *)(uintptr_t)0x0053b72cu)   // D11 auto-name (site src/game/d3dapp.cpp:6130)
#define g_p_53b730                       ((const void *)(uintptr_t)0x0053b730u)   // D11 auto-name (site src/game/d3dapp.cpp:6163)
#define g_p_53b734                       ((const void *)(uintptr_t)0x0053b734u)   // D11 auto-name (site src/game/d3dapp.cpp:6049)
#define g_p_53b738                       ((const void *)(uintptr_t)0x0053b738u)   // D11 auto-name (site src/game/d3dapp.cpp:6235)
#define g_fConst_0053b750 RE_GLOBAL(const float, 0x0053b750)  // half step of the quantizer (0041f071..)
#define g_fConst_0053b754_53b754 RE_GLOBAL(const float, 0x0053b754)  // unpack fVal1, flag-bit path
#define g_fConst_0053b758 RE_GLOBAL(const float, 0x0053b758)  // unpack fVal1, normal path
#define g_fConst_0053b75c RE_GLOBAL(const float, 0x0053b75c)  // type-4 value offset (0041f95c..)
#define g_fConst_0053b760 RE_GLOBAL(const float, 0x0053b760)  // type-4 value scale   (0041f95c..)
#define g_fConst_0053b764 RE_GLOBAL(const float, 0x0053b764) // type-4 read scale: FILD; FMUL at 0x0041fd8a-d
#define g_IID_IDirectDraw2     ((const void *)0x0053b7d0)       // IID bytes; push-site 0x004206a8
#define g_p_53b7e0                       ((const GUID *)(uintptr_t)0x0053b7e0u)   // D11 auto-name (site src/game/d3dapp.cpp:9976)
#define g_iid_53b7f0             ((const void *)0x0053b7f0)
// IID of the IDirect3DTexture2-side interface the texture loaders QI (PUSH imm32 at
// 0x004c9d1c / 0x004ca4f2 / 0x004cab5f; texture_asset/unit_texture2/unit_texture3.cpp).
#define g_p_53b840                       ((const GUID *)(uintptr_t)0x0053b840u)   // D11 auto-name (site src/game/d3dapp.cpp:9906)
#define g_p_53b850                       ((const GUID *)(uintptr_t)0x0053b850u)   // D11 auto-name (site src/game/d3dapp.cpp:9897)
#define g_p_53b890                       ((const void *)(uintptr_t)0x0053b890u)   // D11 auto-name (site src/game/d3dapp.cpp:9834)
#define g_p_53b8a0                       ((const GUID *)(uintptr_t)0x0053b8a0u)   // D11 auto-name (site src/game/d3dapp.cpp:10003)
#define g_iidTex2_53b8c0         ((const void *)0x0053b8c0)
// GUID_SysMouse (cursor.h/cursor.cpp D5; DInput_CreateDevice arg at 0x004e...).
// The GUID type only has to be complete where the name is used (cursor.cpp sees windows.h).
#define IID_DIRECTPLAY3A        ((const void *)0x0053b950)
#define g_GUID_SysMouse          RE_GLOBAL(const GUID, 0x0053bb40)
// Vtable tags of the scenevis GridPoint/Footprint structs (prologue init loop
// 0x004d9166..0x004d917f, GridPoint_Destruct 0x004d98d0, fp write 0x004d9195).
#define g_fConstZero_53bc58            RE_GLOBAL(const float, 0x0053bc58)
#define g_dConstOne_53bc60             RE_GLOBAL(const double, 0x0053bc60)
#define k_f_53bccc                       RE_GLOBAL(const float, 0x0053bccc)   // D11 auto-name (site src/game/d3dapp.cpp:14489)
#define k_f_53bcd0                       RE_GLOBAL(const float, 0x0053bcd0)   // D11 auto-name (site src/game/d3dapp.cpp:14406)
#define k_f_53bcd4                       RE_GLOBAL(const float, 0x0053bcd4)   // D11 auto-name (site src/game/d3dapp.cpp:14407)
#define k_f_53bcd8                       RE_GLOBAL(const float, 0x0053bcd8)   // D11 auto-name (site src/game/d3dapp.cpp:14465)
#define k_f_53bcdc                       RE_GLOBAL(const float, 0x0053bcdc)   // D11 auto-name (site src/game/d3dapp.cpp:14467)
#define k_f_53bce0                       RE_GLOBAL(const float, 0x0053bce0)   // D11 auto-name (site src/game/d3dapp.cpp:14471)
#define k_f_53bce4                       RE_GLOBAL(const float, 0x0053bce4)   // D11 auto-name (site src/game/d3dapp.cpp:14483)
#define k_f_53bce8                       RE_GLOBAL(const float, 0x0053bce8)   // D11 auto-name (site src/game/d3dapp.cpp:14491)
#define k_f_53bcf0                       RE_GLOBAL(const float, 0x0053bcf0)   // D11 auto-name (site src/game/d3dapp.cpp:14499)
#define k_f_53bcf4                       RE_GLOBAL(const float, 0x0053bcf4)   // D11 auto-name (site src/game/d3dapp.cpp:14625)
#define k_f_53bcf8                       RE_GLOBAL(const float, 0x0053bcf8)   // D11 auto-name (site src/game/d3dapp.cpp:14677)
#define k_fTechMinMP_53bd10 RE_GLOBAL(const float, 0x0053bd10)
#define k_fTechMin_53bd14   RE_GLOBAL(const float, 0x0053bd14)
#define k_fTechMax_53bd18   RE_GLOBAL(const float, 0x0053bd18)
#define k_fTechBase_53bd1c  RE_GLOBAL(const float, 0x0053bd1c)
#define g_fFortFileVersion_1_2 RE_GLOBAL(const float, 0x0053bd20)
#define g_fFortFileVersion_1_1 RE_GLOBAL(const float, 0x0053bd24)
#define g_fPi_53bd28                    RE_GLOBAL(const float, 0x0053bd28)  // FSUB arg base 0x0042dfc4
#define g_fHexColStep_53bd30              RE_GLOBAL(const float, 0x0053bd30)  // FMUL 0x0042e8f9 = 2.5099f (Ghidra read_memory 0x0053bd28 len 96 THIS session)
#define g_fHalf_53bd34                  RE_GLOBAL(const float, 0x0053bd34)  // FMUL 0x0042dfca
#define g_fQuarter_53bd38              RE_GLOBAL(const float, 0x0053bd38) // 0.25f
#define g_fZero_53bd3c                 RE_GLOBAL(const float, 0x0053bd3c)
#define g_fNegOne_53bd40               RE_GLOBAL(const float, 0x0053bd40) // -1.0f
#define g_fFortressRadiusSqMul_53bd54   RE_GLOBAL(const float, 0x0053bd54)  // (s549: FMUL at 0x0042d24c)
#define g_fFortressRadiusSub_53bd58     RE_GLOBAL(const float, 0x0053bd58)  // FSUB 0x0042d260
#define g_fFortressRadiusMin_53bd5c     RE_GLOBAL(const float, 0x0053bd5c)  // FCOM clamp 0x0042d266
#define g_fFortressRadiusMul_53bd60     RE_GLOBAL(const float, 0x0053bd60)  // FMUL 0x0042d286
#define g_fOddRowXShift_53bd64         RE_GLOBAL(const float, 0x0053bd64)   // -1.0f
#define g_fCueSizeHi_53bd68             RE_GLOBAL(const float, 0x0053bd68)  // FCOMP 0x0042e075 (6.0f)
#define g_fCueSizeLo_53bd6c             RE_GLOBAL(const float, 0x0053bd6c)  // FCOMP 0x0042e0a0 (3.0f)
#define g_fNine_53bd70                  RE_GLOBAL(const float, 0x0053bd70)  // FMUL 0x0042e253 (9.0f)
#define g_fThirtyTwo_53bd74               RE_GLOBAL(const float, 0x0053bd74)  // FMUL 0x0042e90f = 32.0f
#define g_fCalvingForcePerHex_53bd78      RE_GLOBAL(const float, 0x0053bd78)  // FMUL 0x0042f2d1 = -0.01f
#define g_fCalvingForceImpact2_53bd7c     RE_GLOBAL(const float, 0x0053bd7c)  // FSUBR 0x0042f2f2 = 0.1f
#define g_fOne_53bd80                 RE_GLOBAL(const float, 0x0053bd80)
#define g_fOneOver256_53bd84          RE_GLOBAL(const float, 0x0053bd84)  // 2^-8 (byte -> 0..1)
#define g_fOneOver128_53bd88          RE_GLOBAL(const float, 0x0053bd88)  // 2^-7
#define g_fOneTwentieth_53bd8c        RE_GLOBAL(const float, 0x0053bd8c)  // 0.05f
#define g_fNegHalf_53bd94             RE_GLOBAL(const float, 0x0053bd94)  // -0.5f (tu bias)
#define g_fNegPoint33_53bd98          RE_GLOBAL(const float, 0x0053bd98)  // -0.33f (tv bias)
#define g_dZero_53bda0                 RE_GLOBAL(const double, 0x0053bda0)
#define g_dOne_53bda8                  RE_GLOBAL(const double, 0x0053bda8)  // FDIVR src 0x00430846
#define g_fNegInvSqrt2_53bdb0          RE_GLOBAL(const float, 0x0053bdb0)   // -0.707107f
#define g_fLightWeight1_53bdb4         RE_GLOBAL(const float, 0x0053bdb4)   // 0.7f FMUL 0x0043098d
#define g_fLightWeight2_53bdb8         RE_GLOBAL(const float, 0x0053bdb8)   // -0.7f FMUL 0x004309b2
#define g_dShadeScale_53bdc0           RE_GLOBAL(const double, 0x0053bdc0)  // -255.0 FMUL qword 0x004309d9
#define g_dRockLightDistSq_53bdc8       RE_GLOBAL(const double, 0x0053bdc8)  // FCOMP 0x00431af
#define g_fScanRadiusMul_53bdd0       RE_GLOBAL(const float, 0x0053bdd0) // FLD+FMUL 0x004323ce.. (P095i)
#define g_fScanRadiusMin_53bdd4       RE_GLOBAL(const float, 0x0053bdd4) // FCOMP max() floor
#define g_fScanRadiusMul_53bdd8         RE_GLOBAL(const float, 0x0053bdd8)   // FMUL 0x00432888
#define g_fFive_53bde4                 RE_GLOBAL(const float, 0x0053bde4) // 5.0f
#define g_fNegTwo_53bdf0                   RE_GLOBAL(const float, 0x0053bdf0)
#define g_fNegTwo_53bdf4               RE_GLOBAL(const float, 0x0053bdf4) // -2.0f
#define g_fFloatstonePts8_53bdf8      RE_GLOBAL(const float, 0x0053bdf8)
#define g_fFloatstonePts9_53bdfc      RE_GLOBAL(const float, 0x0053bdfc)
#define g_fFloatstonePts10_53be00     RE_GLOBAL(const float, 0x0053be00)
#define g_fFloatstonePts11_53be04     RE_GLOBAL(const float, 0x0053be04)
#define g_fFloatstonePts12_53be08     RE_GLOBAL(const float, 0x0053be08)
#define g_fSimBudgetInit_53be30        RE_GLOBAL(const float, 0x0053be30)
#define g_dHalf_53be38                     RE_GLOBAL(const double, 0x0053be38)
#define g_fTerrainRadiusBias_53be40        RE_GLOBAL(const float, 0x0053be40)
#define g_fTen_53be44             RE_GLOBAL(const float, 0x0053be44) // 10.0f HUD power scale
#define g_fNegTwo_53be48                RE_GLOBAL(const float, 0x0053be48)
#define g_fNegTen_53be4c                RE_GLOBAL(const float, 0x0053be4c)
#define g_fOneNinth_53be50              RE_GLOBAL(const float, 0x0053be50)
#define g_dNinetyHundredths_53be58  RE_GLOBAL(const double, 0x0053be58)  // 0.9 (read_memory)
#define g_dOnePointOne_53be60       RE_GLOBAL(const double, 0x0053be60)  // 1.1 (read_memory)
#define g_fOneOver32_53be68         RE_GLOBAL(const float, 0x0053be68)   // 0.03125 (read_memory)
#define k_fPi_53be6c            RE_GLOBAL(const float, 0x0053be6c) // pi
#define k_fFootprintColStep_53be74      RE_GLOBAL(const float, 0x0053be74) // hex-column world step (2.51f, per d850 FILD/FMUL)
#define k_fHeightStepScale_53be80       RE_GLOBAL(const float, 0x0053be80) // height table i*i*this
#define k_fGridExtent32_53be84          RE_GLOBAL(const float, 0x0053be84) // 32.0f grid extent
#define k_fZero_53be88                  RE_GLOBAL(const float, 0x0053be88) // 0.0f comparison constant
#define k_fNeg200_53be8c        RE_GLOBAL(const float, 0x0053be8c) // -200.0f
#define k_fRingRotStep_53be90   RE_GLOBAL(const float, 0x0053be90) // 1/64 turn (pi*K90 = 0.0490874)
#define k_fTen_53be94           RE_GLOBAL(const float, 0x0053be94) // 10.0f
#define g_fPi_53bea0                 RE_GLOBAL(const float, 0x0053bea0) // pi
#define g_fHexStepX_53bea8           RE_GLOBAL(const float, 0x0053bea8) // 2.51f
#define g_fHalf_53beac                 RE_GLOBAL(const float, 0x0053beac) // 0.5f
#define k_fFloatQuarter_53beb0           RE_GLOBAL(const float, 0x0053beb0)  // 0.25f
#define g_fZero_53beb4               RE_GLOBAL(const float, 0x0053beb4) // 0.0f
#define g_fOne_53beb8                  RE_GLOBAL(const float, 0x0053beb8) // 1.0f
#define g_fGrid32_53bebc             RE_GLOBAL(const float, 0x0053bebc) // 32.0f
#define k_dCategoryMin11_53bec0        RE_GLOBAL(const double, 0x0053bec0)              // 0043f742 FCOMP qword (11.0)
#define k_fNegHalf_53bec8              RE_GLOBAL(const float, 0x0053bec8)               // 0043fb58 FSUB (-0.5f)
#define k_fSplashScale_53becc          RE_GLOBAL(const float, 0x0053becc)               // 0044014a FMUL
#define k_fGridCheatPower_53bed0   RE_GLOBAL(const float, 0x0053bed0)  // FLD 004436c2
#define k_fFloatOneHundredth_53bed4    RE_GLOBAL(const float, 0x0053bed4)    // 0.01f (0044467b/004447f3/0044498a FMUL)
#define g_fNeg500_53bed8        RE_GLOBAL(const float, 0x0053bed8)   // 0044096d/00440ab9 FSUB (-500.0f; the fast-build / fast-reload cheat adds 500)
#define g_fNeg1_53bedc          RE_GLOBAL(const float, 0x0053bedc)   // 0044097f/00440acb FSUB (-1.0f; the plain one-tick advance)
#define g_fThreeQuarters_53bee0 RE_GLOBAL(const float, 0x0053bee0)   // 00440a1e/00440a32 FMUL (0.75f)
#define k_fRangeBoost_53bee4  RE_GLOBAL(const float, 0x0053bee4)  // 1.2f (fortress flags2e0 bit 0x100000)
#define k_fFullArc_53beec     RE_GLOBAL(const float, 0x0053beec)  // 3.14f (omnidirectional test)
#define k_fNegTwo_53bef0      RE_GLOBAL(const float, 0x0053bef0)  // -2.0f
#define k_fFour_53bef4        RE_GLOBAL(const float, 0x0053bef4)  // 4.0f
#define k_fGroundY_53bef8     RE_GLOBAL(const float, 0x0053bef8)  // 50.0f (ground/structure height)
#define k_fOutOfRange_53befc  RE_GLOBAL(const float, 0x0053befc)  // 100.0f "cannot aim" return
#define k_fDistBound40000_53bf00 RE_GLOBAL(const float, 0x0053bf00) // 40000.0f queued-target distSq bound (FCOMP 0x0044134e)
#define k_fSpeedWin0125_53bf04 RE_GLOBAL(const float, 0x0053bf04)   // 0.125f smoothed-vs-linear speed window (0x00441225-ish gates)
#define k_fTurnCap15_53bf08   RE_GLOBAL(const float, 0x0053bf08)    // 1.5f max predicted turn angle
#define k_fEpsCirc001_53bf0c  RE_GLOBAL(const float, 0x0053bf0c)    // 0.001f circular-motion threshold (0x00441fa8-ish FCOMP)
#define k_fDamageTake010_53bf10  RE_GLOBAL(const float, 0x0053bf10) // 00442f21 FMUL (0.1f)
#define k_fBonusPower090_53bf14  RE_GLOBAL(const float, 0x0053bf14) // 00442f2b FMUL (0.9f)
#define k_fNegQuarter_53bf18             RE_GLOBAL(const float, 0x0053bf18)  // -0.25f
#define k_fScalerGateEps_53bf1c    RE_GLOBAL(const float, 0x0053bf1c)  // 0x38d1b717 ~1.09e-22 (epsilon, NOT 500.0f - s148 note was a misread; value re-read s149 Ghidra read_memory): 00443d7e/00443e18/00443e3f/00443eb0 gates
#define k_fScalerSeed500_53bf20    RE_GLOBAL(const float, 0x0053bf20)  // 500.0f: FLD seed 00443da7/00443e4c (any ratio < 500 beats it, so the min-search works as written; the s148 "-0.1f" belonged to 0x0053bf24)
#define k_fPerkMinDisp_53bf28          RE_GLOBAL(const float, 0x0053bf28)    // 0.2f (00444688/00444800/00444997; s149 read_memory)
#define k_fNeg1000_53bf3c              RE_GLOBAL(const float, 0x0053bf3c) // -1000.0f (00444a4f FMUL; value from the P101g read - re-confirmed s150 read_memory)
#define k_fNeg0001_53bf40              RE_GLOBAL(const float, 0x0053bf40) // -0.0001f (00444a76 FMUL; same)
#define k_f0p1_53c038                  RE_GLOBAL(const float, 0x0053c038) // 0.1f  bits 0x3dcccccd (0044e5c2 FMUL; Ghidra read_memory this session)
#define k_f0p1_53c03c                  RE_GLOBAL(const float, 0x0053c03c) // 0.1f  bits 0x3dcccccd (0044e5da FMUL; same)
#define k_f10_53c040                   RE_GLOBAL(const float, 0x0053c040) // 10.0f bits 0x41200000 (0044e5f7 FMUL; same)
#define g_fConstPi_53c070               RE_GLOBAL(const float, 0x0053c070)
#define k_f_53c07c                       ((const float *)(uintptr_t)0x0053c07cu)   // D11 auto-name (site src/game/world_editor.cpp:2076)
#define g_fConstZero_53c084             RE_GLOBAL(const float, 0x0053c084)
#define k_f_53c08c                       ((const float *)(uintptr_t)0x0053c08cu)   // D11 auto-name (site src/game/world_editor.cpp:1514)
#define g_fConst_53c0a0                 RE_GLOBAL(const float, 0x0053c0a0)
#define g_fConstOne_53c0a4              RE_GLOBAL(const float, 0x0053c0a4)
#define k_f_53c0b4                       ((const float *)(uintptr_t)0x0053c0b4u)   // D11 auto-name (site src/game/world_editor.cpp:2079)
#define k_f_53c0b8                       ((const float *)(uintptr_t)0x0053c0b8u)   // D11 auto-name (site src/game/world_editor.cpp:2078)
#define k_f_53c0dc                       ((const float *)(uintptr_t)0x0053c0dcu)   // D11 auto-name (site src/game/world_editor.cpp:2253)
#define g_p_53c0e0                       ((const double *)(uintptr_t)0x0053c0e0u)   // D11 auto-name (site src/game/world_editor.cpp:2269)
#define g_fWaypointRelaxEps_53c0f4      RE_GLOBAL(const float, 0x0053c0f4)
#define g_fConst180_53c104              RE_GLOBAL(const float, 0x0053c104)
#define g_fConst_53c108                 RE_GLOBAL(const float, 0x0053c108)
#define g_fConst_53c110                 RE_GLOBAL(const float, 0x0053c110)
#define g_fWaypointNearThreshold_53c11c RE_GLOBAL(const float, 0x0053c11c)
#define g_fZero_53c12c              RE_GLOBAL(const float, 0x0053c12c) // 0.0f
#define g_fWindStrengthScale_53c144 RE_GLOBAL(const float, 0x0053c144) // 0x36a7c5ac ~ 1.99e-6
#define g_fGroundWorldMin_53c148    RE_GLOBAL(const float, 0x0053c148) // -2500.0f
#define g_fGridPerWorld_53c14c      RE_GLOBAL(const float, 0x0053c14c) // 0x3cd1b717 = 128/5000
#define g_fCellCenterBias_53c150    RE_GLOBAL(const float, 0x0053c150) // -0.5f
#define g_fWorldPerCell_53c154      RE_GLOBAL(const float, 0x0053c154) // 39.0625f = 5000/128
#define g_fGroundWorldMax_53c158    RE_GLOBAL(const float, 0x0053c158) // 2500.0f
#define g_fSubTileStepA_53c168 RE_GLOBAL(const float, 0x0053c168)
#define g_fZero_53c170              RE_GLOBAL(const float, 0x0053c170) // 0.0f
#define g_fViewWidth_53c174         RE_GLOBAL(const float, 0x0053c174) // 640.0f
#define g_fViewHeight_53c178        RE_GLOBAL(const float, 0x0053c178) // 480.0f
#define g_fHalfNeg_53c17c           RE_GLOBAL(const float, 0x0053c17c) // -0.5f
#define g_fHeightThreshold_53c180   RE_GLOBAL(const float, 0x0053c180) // 2.5f
#define g_fSubTileStepB_53c184 RE_GLOBAL(const float, 0x0053c184)
#define g_fUvStep_53c188       RE_GLOBAL(const float, 0x0053c188)
#define g_fUvBiasV0_53c18c     RE_GLOBAL(const float, 0x0053c18c)
#define g_fUvBias_53c190       RE_GLOBAL(const float, 0x0053c190)
#define g_fUvStepU_53c194      RE_GLOBAL(const float, 0x0053c194)
#define g_GroundRecipNumerator RE_GLOBAL(const float, 0x0053c198)  // 1.0f; FDIVR 0x0045d654
#define g_GroundZClipLimit   RE_GLOBAL(const float, 0x0053c19c)
#define g_GroundCellOrigin RE_GLOBAL(const float, 0x0053c1a0)
#define g_GroundCellStep   RE_GLOBAL(const float, 0x0053c1a4)
#define k_GridPointVtableTag  ((void **)0x0053c1c0)
#define k_FootprintVtableTag  ((void **)0x0053c200)
// .rdata float/double constants of the projectile code (values commented are the image
// contents, quoted from projectile.h's block - D6 task).
#define k_XZDupToleranceSqF RE_GLOBAL(const float, 0x0053c260)
#define k_WindingZeroD    RE_GLOBAL(const double, 0x0053c268)  // FCOM qword 0x004623f9
#define k_WindingLimitF   RE_GLOBAL(const float, 0x0053c270)   // FCOMP dword 0x0046240e
#define k_TwoD RE_GLOBAL(const double, 0x0053c288)
#define VT_MESHCOLLIDERBUILDER ((void *)(uintptr_t)0x0053c290)   // 0x00461897
#define VT_MESHSLICEEDGE_CTOR ((void *)(uintptr_t)0x0053c2ac)  // 0x00462e90
#define VT_MESHSLICEEDGE_BASE ((void *)(uintptr_t)0x0053c2b0)  // 0x00462ea0
#define k_fZero_53c2dc        RE_GLOBAL(const float, 0x0053c2dc)   // 0.0f  "unset" sentinel
#define k_f90001_53c2e4       RE_GLOBAL(const float, 0x0053c2e4)   // 90001.0f scan start
#define k_fOne_53c2ec         RE_GLOBAL(const float, 0x0053c2ec)   // 1.0f  popup spread
#define kVtbl_WorldTurret_53c2f8                       ((void *)(uintptr_t)0x0053c2f8u)   // D11 auto-name (site src/game/entities.cpp:244)
#define kVtbl_StaticEntity_53c318                       ((void *)(uintptr_t)0x0053c318u)   // D11 auto-name (site src/game/entities.cpp:1087)
#define kVtbl_PopupTurret_53c330                       ((void *)(uintptr_t)0x0053c330u)   // D11 auto-name (site src/game/entities.cpp:267)
#define kVtbl_LavaVent_53c350                       ((void *)(uintptr_t)0x0053c350u)   // D11 auto-name (site src/game/entities.cpp:303)
#define k_fHalf_53c378      RE_GLOBAL(const float, 0x0053c378)
#define k_f025_53c37c       RE_GLOBAL(const float, 0x0053c37c)
#define k_fZero_53c380      RE_GLOBAL(const float, 0x0053c380)
#define k_f14400_53c384     RE_GLOBAL(const float, 0x0053c384)   // proximity range squared
#define k_f01_53c388        RE_GLOBAL(const float, 0x0053c388)
#define k_f3_53c38c         RE_GLOBAL(const float, 0x0053c38c)
#define k_f2_53c390         RE_GLOBAL(const float, 0x0053c390)
#define k_f075_53c394       RE_GLOBAL(const float, 0x0053c394)
#define k_fOne_53c398       RE_GLOBAL(const float, 0x0053c398)
#define k_fNeg1_53c39c      RE_GLOBAL(const float, 0x0053c39c)
#define k_fNeg15_53c3a0     RE_GLOBAL(const float, 0x0053c3a0)
#define g_fXZToleranceSq_53c3b8 RE_GLOBAL(const float, 0x0053c3b8)  // 0.25f (Ghidra read_memory this session: 00 00 80 3e; 0.5 radius squared, digest:914)
#define kF_Pi         RE_GLOBAL(const float, 0x0053c410)  // 3.14159274
#define kF_2_51       RE_GLOBAL(const float, 0x0053c418)  // 2.51 hex column spacing
#define kF_1_2        RE_GLOBAL(const float, 0x0053c41c)  // 1.2
#define kF_Half       RE_GLOBAL(const float, 0x0053c420)  // 0.5
#define kF_0_25       RE_GLOBAL(const float, 0x0053c424)  // 0.25
#define kF_Neg2       RE_GLOBAL(const float, 0x0053c428)  // -2.0
#define kF_Zero       RE_GLOBAL(const float, 0x0053c42c)  // 0.0
#define kF_2          RE_GLOBAL(const float, 0x0053c430)  // 2.0
#define kD_One        RE_GLOBAL(const double, 0x0053c438) // 1.0 (qword)
#define kF_Neg1       RE_GLOBAL(const float, 0x0053c440)  // -1.0
#define kF_One        RE_GLOBAL(const float, 0x0053c444)  // 1.0
#define kF_1000       RE_GLOBAL(const float, 0x0053c448)  // 1000.0
#define kF_Neg0_001   RE_GLOBAL(const float, 0x0053c44c)  // -0.001
#define kF_3_5        RE_GLOBAL(const float, 0x0053c450)  // 3.5
#define kF_5          RE_GLOBAL(const float, 0x0053c454)  // 5.0
#define kF_Neg0_9     RE_GLOBAL(const float, 0x0053c458)  // -0.9
#define kF_0_95       RE_GLOBAL(const float, 0x0053c45c)  // 0.95
#define kF_Neg0_3     RE_GLOBAL(const float, 0x0053c460)  // -0.3
#define kF_0_3        RE_GLOBAL(const float, 0x0053c464)  // 0.3
#define kD_Zero       RE_GLOBAL(const double, 0x0053c468) // 0.0 (qword)
#define kF_0_4        RE_GLOBAL(const float, 0x0053c470)  // 0.4
#define kF_0_001      RE_GLOBAL(const float, 0x0053c474)  // 0.001
#define kF_NegHalf    RE_GLOBAL(const float, 0x0053c47c)  // -0.5
#define kF_Neg0_4     RE_GLOBAL(const float, 0x0053c480)  // -0.4
#define kF_0_97       RE_GLOBAL(const float, 0x0053c484)  // 0.97
#define kF_20         RE_GLOBAL(const float, 0x0053c488)  // 20.0
#define kF_32         RE_GLOBAL(const float, 0x0053c490)  // 32.0
#define kF_0_125      RE_GLOBAL(const float, 0x0053c494)  // 0.125
#define kF_4          RE_GLOBAL(const float, 0x0053c498)  // 4.0
#define kF_1_5        RE_GLOBAL(const float, 0x0053c49c)  // 1.5
// Weapon-accuracy / particle-spread constants (I51 session 267, Ghidra read_memory
// 0x0053c49c..0x0053c4c3): used by 0x0046ab40 / 0x0046aea0 / 0x0046b120.
#define kF_100        RE_GLOBAL(const float, 0x0053c4a0)  // 100.0
#define kF_0_01       RE_GLOBAL(const float, 0x0053c4a4)  // 0.01
#define kF_0_2        RE_GLOBAL(const float, 0x0053c4a8)  // 0.2
#define kF_1_512      RE_GLOBAL(const float, 0x0053c4ac)  // 1/256 (bits 0x3b800000, read_memory
                                                            // M145-16; the NAME is legacy, review
                                                            // 2026-11-28 flagged it; value always
                                                            // read via RE_GLOBAL, never the name)
#define kF_1_256      RE_GLOBAL(const float, 0x0053c4b0)  // 1/256 (0046ac84 FMUL angle seed; I81 session 403)
#define kF_0_8        RE_GLOBAL(const float, 0x0053c4b4)  // 0.8 (0046ad90/0046adc4/0046adf8 jitter FMUL; I81 session 403)
#define kF_m0_1       RE_GLOBAL(const float, 0x0053c4b8)  // +1.8 (bits 0x3fe66666, read_memory M145-16;
                                                            // NAME legacy; the -0.1 copy is 0x0053c4c0)
// Constants read by 0x0046b430 / 0x0046b6e0 / 0x0046c590 (I51 session 268; values
// re-read M144-9 Ghidra read_memory 0x0053c4c4: c4bc=0.33f, c4c0=-0.1f (a SECOND -0.1
// copy, the one 0x0046b6e0 FSUBs off y), c4c4=-7.0f (bits 0xc0e00000), c4c8=+7.0f).
#define kF_0_33       RE_GLOBAL(const float, 0x0053c4bc)  // 0.33
#define kF_m0_1b      RE_GLOBAL(const float, 0x0053c4c0)  // -0.1 (0x46b6e0: y - (-0.1) = y+0.1)
#define kF_7          RE_GLOBAL(const float, 0x0053c4c4)  // -7.0 (0046c732 FSUB => y+7; src/data/rdata.c bits 0xc0e00000)
// 10.0f, Ghidra read_memory 0x0053c500 THIS session 405 (bytes 00 00 20 41 at 508;
// 500 = 0.5f, 504 = 0.25f also seen, unreferenced here): the FMUL scale of both
// power-grid demand and supply in CFortressComponent_RenderPowerGridConduits
// (00472793/004727a3).
#define kF_Pi_53c4f4    RE_GLOBAL(const float, 0x0053c4f4)
#define kF_Half_53c500  RE_GLOBAL(const float, 0x0053c500)
#define kF_0_25_53c504          RE_GLOBAL(const float, 0x0053c504) // 00473675 FMUL (Ghidra read_memory 500=0.5 504=0.25 508=10.0 50c=0.0)
#define kF_10         RE_GLOBAL(const float, 0x0053c508)  // 10.0
// CUIWindow base-class vtable in .rdata, installed by the save deserializer
// (`*(void **)this = CUIWindow_VTABLE` in the CUIWindow record fn, savegame.cpp:971).
#define kF_Zero_53c50c   RE_GLOBAL(const float, 0x0053c50c)
#define kF_8_53c51c      RE_GLOBAL(const float, 0x0053c51c)
#define kF_0_02_53c520   RE_GLOBAL(const float, 0x0053c520)
#define kF_0_065_53c524  RE_GLOBAL(const float, 0x0053c524)
#define kF_1_12_53c528  RE_GLOBAL(const float, 0x0053c528)
#define kF_1_18_53c52c          RE_GLOBAL(const float, 0x0053c52c)
#define kF_1_6_53c534           RE_GLOBAL(const float, 0x0053c534)
#define kF_1_3_53c538           RE_GLOBAL(const float, 0x0053c538)
#define kF_1_15_53c53c          RE_GLOBAL(const float, 0x0053c53c)
#define kF_1_0_53c540           RE_GLOBAL(const float, 0x0053c540)
#define kF_1_2_53c544           RE_GLOBAL(const float, 0x0053c544)
#define kF_3_14_53c548          RE_GLOBAL(const float, 0x0053c548)
#define kF_1_30_53c54c          RE_GLOBAL(const float, 0x0053c54c)
#define kF_0_2_53c550           RE_GLOBAL(const float, 0x0053c550)
#define kF_Pi_53c574    RE_GLOBAL(const float, 0x0053c574)   // 3.14159274
#define g_Flt53c588 RE_GLOBAL(const float, 0x0053c588)
#define kF_Zero_53c590  RE_GLOBAL(const float, 0x0053c590)   // 0.0
#define kF_M2_53c594    RE_GLOBAL(const float, 0x0053c594)   // -2.0
#define kF_30_53c598  RE_GLOBAL(const float, 0x0053c598)   // 30.0 (Ghidra read 00 00 f0 41)
#define kF_3000_53c59c RE_GLOBAL(const float, 0x0053c59c)  // 3000.0 (speed scale)
#define kF_0_01_53c5a0 RE_GLOBAL(const float, 0x0053c5a0)  // 0.01 (sector bias)
#define kF_16_53c5a4   RE_GLOBAL(const float, 0x0053c5a4)  // 16.0 (32-sector map)
#define kF_1_3_53c5a8  RE_GLOBAL(const float, 0x0053c5a8)   // 0.33333334 (00478677 FMUL)
#define kF_1_6_53c5ac  RE_GLOBAL(const float, 0x0053c5ac)   // 0.16666667 (00478728/4b FMUL)
#define kF_4_53c5b0   RE_GLOBAL(const float, 0x0053c5b0)   // 4.0 (00478aa5 FMUL)
#define kF_m1_53c5b4  RE_GLOBAL(const float, 0x0053c5b4)   // -1.0 (00478ab1 FSUB)
#define g_Flt53c5b8                    RE_GLOBAL(const float, 0x0053c5b8)  // 0047b3fe FSUB
#define g_Flt53c5bc                 RE_GLOBAL(const float, 0x0053c5bc) // -50000.0f (cheat resource adds)
#define g_Flt53c5c0                 RE_GLOBAL(const float, 0x0053c5c0) // 8.0f (tech-level clamp)
#define kF_Zero_53c5dc                RE_GLOBAL(const float, 0x0053c5dc)
#define CUIWindow_VTABLE         ((void *)0x0053c610)
// Height-loop 0.0f and the double subtracted before ceil() in the world->cell conversion
// (heightfield.h D6; operand sites quoted in heightfield.h, RE_NOTES Milestone 81).
#define g_p_53c680                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053c680u)   // D11 auto-name (site src/game/world.cpp:11375)
#define g_p_53c6f0                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053c6f0u)   // D11 auto-name (site src/game/world.cpp:12398)
#define g_p_53c760                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053c760u)   // D11 auto-name (site src/game/world.cpp:12730)
#define g_p_53c7d0                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053c7d0u)   // D11 auto-name (site src/game/world.cpp:12781)
#define g_p_53c840                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053c840u)   // D11 auto-name (site src/game/world.cpp:12640)
#define g_p_53c8b0                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053c8b0u)   // D11 auto-name (site src/game/world.cpp:13457)
#define g_p_53c920                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053c920u)   // D11 auto-name (site src/game/world.cpp:13632)
#define g_p_53c990                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053c990u)   // D11 auto-name (site src/game/world.cpp:13745)
#define g_p_53ca00                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053ca00u)   // D11 auto-name (site src/game/world.cpp:13823)
#define g_p_53ca70                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053ca70u)   // D11 auto-name (site src/game/world.cpp:14036)
#define g_p_53cae0                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053cae0u)   // D11 auto-name (site src/game/world.cpp:14106)
#define g_p_53cb50                       ((CUiTreeNodeVtable *)(uintptr_t)0x0053cb50u)   // D11 auto-name (site src/game/world.cpp:14180)
#define k_fRadarHalfPi        RE_GLOBAL(const float, 0x0053cbbc) // x2*0.5 = 90 deg (0048bc33/48c033/48c1e6/48c399)
#define k_fRadarHalf         RE_GLOBAL(const float, 0x0053cbc8) // span*0.5 (0048b4e0/501); = +0.5f (V077 Ghidra read, RE_NOTES:13538)
#define k_fRadarMapScale     RE_GLOBAL(const float, 0x0053cbd0) // bounds scale (0048b496..4ca)
#define k_fRadarMapPadMin    RE_GLOBAL(const float, 0x0053cbd4) // min corners: x*scale - pad (b49c/4bc)
#define k_fRadarMapPadMax    RE_GLOBAL(const float, 0x0053cbd8) // max corners (b4ac/4d0)
#define k_fRadarMapScaleNeg  RE_GLOBAL(const float, 0x0053cbdc) // x flip (0048b77a/b7b4)
#define k_fRadarDefaultInvRange RE_GLOBAL(const float, 0x0053cbe0) // 1/800 scale (0048b8dc FMUL in ctor)
#define k_fRadarZero         RE_GLOBAL(const float, 0x0053cbe8) // = 0.0f (FCOMP 0048c614 inside 0x0048c610; V077 read)
#define k_fRadarNegHalf      RE_GLOBAL(const float, 0x0053cbec) // = -0.5f (FSUB 0048c625 inside 0x0048c610; V077 read)
#define k_fPreviewHalf_53cbfc     RE_GLOBAL(const float, 0x0053cbfc)    // 0.5f (read_memory 0x0053cbf4)
#define k_fVpNegHalf_53cc14       RE_GLOBAL(const float, 0x0053cc14)  // -0.5f (read_memory 0x0053cbf4: cc04=-1.0f cc08=1.0f cc0c=2.0f cc10=0.0f cc14=-0.5f)
#define k_fJgOffsetOuter RE_GLOBAL(const float, 0x0053cc2c) // 36.25f
#define k_fJgWidthPillar RE_GLOBAL(const float, 0x0053cc30) // 16.0f
#define k_fJgDepthBack   RE_GLOBAL(const float, 0x0053cc34) // 10.0f
#define k_fJgDepthFront  RE_GLOBAL(const float, 0x0053cc38) // 5.0f
#define k_fJgTriggerHalfX RE_GLOBAL(const float, 0x0053cc3c) // 31.25f
#define k_fJgTriggerHalfZ RE_GLOBAL(const float, 0x0053cc40) // 3.5f
#define g_53cc50                         RE_GLOBAL(const double, 0x0053cc50)   // D11 auto-name (site src/game/world.cpp:16921)
#define k_f_53cc58                       RE_GLOBAL(const float, 0x0053cc58)   // D11 auto-name (site src/game/world.cpp:16924)
#define k_f_53cc5c                       RE_GLOBAL(const float, 0x0053cc5c)   // D11 auto-name (site src/game/world.cpp:16959)
#define g_53cc68                         RE_GLOBAL(const double, 0x0053cc68)   // D11 auto-name (site src/game/world.cpp:16857)
#define k_f_53cc8c                       RE_GLOBAL(const float, 0x0053cc8c)   // D11 auto-name (site src/game/world.cpp:19448)
#define k_f_53cc90                       RE_GLOBAL(const float, 0x0053cc90)   // D11 auto-name (site src/game/world.cpp:17005)
#define k_f_53cc94                       RE_GLOBAL(const float, 0x0053cc94)   // D11 auto-name (site src/game/world.cpp:17008)
#define k_f_53cca8                       RE_GLOBAL(const float, 0x0053cca8)   // D11 auto-name (site src/game/world.cpp:20173)
#define k_f_53ccac                       RE_GLOBAL(const float, 0x0053ccac)   // D11 auto-name (site src/game/world.cpp:19954)
#define g_p_53ccc8                       ((void *)(uintptr_t)0x0053ccc8u)   // D11 auto-name (site src/game/world.cpp:17396)
#define k_hfNegEps   RE_GLOBAL(const float, 0x0053cd08)      // -1.63841e-4f
#define k_hfPosEps   RE_GLOBAL(const float, 0x0053cd0c)      // +1.63841e-4f
#define k_hfInv255   RE_GLOBAL(const float, 0x0053cd10)      // 0x3b808081 = 1/255f
#define k_hfNegHalf  RE_GLOBAL(const double, 0x0053cd18)     // 0xBFE0000000000000 = -0.5
#define g_p_53cd20                       ((void *)(uintptr_t)0x0053cd20u)   // D11 auto-name (site src/game/terrain.cpp:2007)
#define k_fConst_53cd28 RE_GLOBAL(const float, 0x0053cd28)   // 0x40490FDB pi
#define k_fConst_53cd34 RE_GLOBAL(const float, 0x0053cd34)   // 0x3F000000 0.5f
#define k_fConst_53cd3c RE_GLOBAL(const float, 0x0053cd3c)   // 0.0f
#define k_fConst_53cd44 RE_GLOBAL(const float, 0x0053cd44)   // 1.0f
#define k_dConst_53cd58 RE_GLOBAL(const double, 0x0053cd58)  // 0.0 (double, 00494bb2 FCOMP)
#define k_fConst_53cd60 RE_GLOBAL(const float, 0x0053cd60)   // -0.5f
#define k_fConst_53cd6c RE_GLOBAL(const float, 0x0053cd6c)   // 1000.0f
#define k_fConst_53cd70 RE_GLOBAL(const float, 0x0053cd70)   // 2000.0f
#define k_fConst_53cd74 RE_GLOBAL(const float, 0x0053cd74)   // 0.2f
#define g_p_53cd78                       ((void *)(uintptr_t)0x0053cd78u)   // D11 auto-name (site src/game/world.cpp:17309)
#define g_p_53cda0                       ((void *)(uintptr_t)0x0053cda0u)   // D11 auto-name (site src/game/world.cpp:18668)
#define k_fConst_53cdd4 RE_GLOBAL(const float, 0x0053cdd4)  // 0.5f
#define k_fConst_53cddc RE_GLOBAL(const float, 0x0053cddc)  // 1.0f
#define HF_kZero      RE_GLOBAL(const float, 0x0053cde0)
#define HF_kCellBias  RE_GLOBAL(const double, 0x0053cde8)
// 1.0f (0x3f800000, Ghidra read_memory 2026-10-31) - the translucent depth divide
// scale of CSceneRenderQueue (renderqueue.cpp s_depthOne).
#define HF_VTBL_BASE   0x0053cdf8 // CHeightfieldGrid (set by the base ctor 0x00495490)
#define k_fConst_53ceb8 RE_GLOBAL(const float, 0x0053ceb8)   // 0x3DAB596E 0.085449f (dmg rescale divisor)
#define k_fConst_53cebc RE_GLOBAL(const float, 0x0053cebc)   // 0x40490FDB pi
#define k_f_53cec4                       RE_GLOBAL(const float, 0x0053cec4)   // D11 auto-name (site src/game/world.cpp:22944)
#define k_fConst_53cec8 RE_GLOBAL(const float, 0x0053cec8)   // 0.5f (pi*0.5 side offset)
#define k_dConst_53ced0 RE_GLOBAL(const double, 0x0053ced0)  // double 0.0 (chordDot FCOMP 0049b1bf)
#define k_fConst_53ced8 RE_GLOBAL(const float, 0x0053ced8)   // 0.0f
#define g_fHexStep_53cedc RE_GLOBAL(const float, 0x0053cedc)   // 32.0f (read_memory THIS session: 00 00 00 42)
#define k_fConst_53cee0 RE_GLOBAL(const float, 0x0053cee0)   // 0.0001f length epsilon
#define k_fConst_53cee4 RE_GLOBAL(const float, 0x0053cee4)   // -0.5f (chord midpoint)
#define k_fConst_53cee8 RE_GLOBAL(const float, 0x0053cee8)   // 1.0f
#define k_fConst_53ceec RE_GLOBAL(const float, 0x0053ceec)   // -1.0f (restitution base [5899d0]-(-1))
#define k_fConst_53cef4 RE_GLOBAL(const float, 0x0053cef4)   // 0.2f (position push-off)
#define k_fConst_53cef8 RE_GLOBAL(const float, 0x0053cef8)   // 4.0f (max turn-rate scale)
#define k_fConst_53cefc RE_GLOBAL(const float, 0x0053cefc)   // -4.0f
#define k_fConst_53cf00 RE_GLOBAL(const float, 0x0053cf00) // 6.0f (read_memory THIS session: 00 00 C0 40)
#define k_fConst_53cf04 RE_GLOBAL(const float, 0x0053cf04) // 3.0f (read_memory THIS session: 00 00 40 40)
#define k_fConst_53cf08 RE_GLOBAL(const float, 0x0053cf08) // 0x3D360B61 ~0.04444f; max tilt = pi * this (~8 deg)
#define k_fConst_53cf0c RE_GLOBAL(const float, 0x0053cf0c) // 200.0f heavy-impact damage gate
#define k_fConst_53cf10 RE_GLOBAL(const float, 0x0053cf10) // 0.005f impulse scale
#define k_fConst_53cf14 RE_GLOBAL(const float, 0x0053cf14) // 0.48f impulse saturation factor
#define k_fConst_53cf18 RE_GLOBAL(const float, 0x0053cf18) // 0.9f per-step tilt damping
#define k_fConst_53cf1c RE_GLOBAL(const float, 0x0053cf1c) // 2.0f (not used by this chunk; value recorded for reference)
#define g_fPi_53cf90    RE_GLOBAL(const float, 0x0053cf90)
#define g_f2p51_53cf98      RE_GLOBAL(const float, 0x0053cf98)
#define g_fHalf_53cf9c  RE_GLOBAL(const float, 0x0053cf9c)
#define kMsToSec_0053cfb0              RE_GLOBAL(float, 0x0053cfb0)   // FMUL const bytes 6f 12 83 3a = 0.001f (read_memory THIS session)
#define g_fRange2_53cfb4    RE_GLOBAL(const float, 0x0053cfb4)
#define g_fNeg2_53cfb8      RE_GLOBAL(const float, 0x0053cfb8)
#define g_fArc3p14_53cfbc   RE_GLOBAL(const float, 0x0053cfbc)
#define g_fSlack_53cfc0     RE_GLOBAL(const float, 0x0053cfc0)
#define g_fSlackNeg_53cfc4  RE_GLOBAL(const float, 0x0053cfc4)
#define g_f32_53cfc8        RE_GLOBAL(const float, 0x0053cfc8)
#define k_f_53cfec                       RE_GLOBAL(const float, 0x0053cfec)   // D11 auto-name (site src/game/explore.cpp:2008)
#define k_f_53cff4                       RE_GLOBAL(const float, 0x0053cff4)   // D11 auto-name (site src/game/explore.cpp:2342)
#define k_f_53cff8                       RE_GLOBAL(const float, 0x0053cff8)   // D11 auto-name (site src/game/explore.cpp:2464)
#define k_f_53cffc                       RE_GLOBAL(const float, 0x0053cffc)   // D11 auto-name (site src/game/explore.cpp:2465)
#define g_FltOne_53d014        RE_GLOBAL(const float, 0x0053d014)   // 1.0f; FCOMP 004aa523
#define k_f_53d038                       RE_GLOBAL(const float, 0x0053d038)   // D11 auto-name (site src/game/explore.cpp:3507)
#define k_f_53d044                       RE_GLOBAL(const float, 0x0053d044)   // D11 auto-name (site src/game/explore.cpp:3521)
#define k_f_53d048                       RE_GLOBAL(const float, 0x0053d048)   // D11 auto-name (site src/game/explore.cpp:3518)
#define g_53d058                         RE_GLOBAL(const double, 0x0053d058)   // D11 auto-name (site src/game/explore.cpp:3554)
#define k_f_53d060                       RE_GLOBAL(const float, 0x0053d060)   // D11 auto-name (site src/game/explore.cpp:3589)
#define k_fPi_53d070            RE_GLOBAL(const float, 0x0053d070)
#define k_fHalf_53d07c          RE_GLOBAL(const float, 0x0053d07c)
#define k_fQuarter_53d080                RE_GLOBAL(float, 0x0053d080)   // D11 (value from image dump)
#define k_fOneOver180_53d084             RE_GLOBAL(float, 0x0053d084)   // D11 (value from image dump)
#define k_fMinFortressRadius_53d08c RE_GLOBAL(const float, 0x0053d08c)
#define k_fNegHalf_53d090                RE_GLOBAL(float, 0x0053d090)   // D11 (value from image dump)
#define k_fOne_53d094           RE_GLOBAL(const float, 0x0053d094)
#define k_fMinOverviewRadius_53d098 RE_GLOBAL(const float, 0x0053d098)   // = 10.0f bits
#define k_fZero_53d09c          RE_GLOBAL(const float, 0x0053d09c)
#define k_fYawSpeedPos_53d0a0   RE_GLOBAL(const float, 0x0053d0a0)
#define k_fYawSpeedNeg_53d0a4   RE_GLOBAL(const float, 0x0053d0a4)
#define k_fShearStepPos_53d0a8  RE_GLOBAL(const float, 0x0053d0a8)
#define k_fShearMin_53d0ac      RE_GLOBAL(const float, 0x0053d0ac)       // = -1.5f bits
#define k_fShearStepNeg_53d0b0  RE_GLOBAL(const float, 0x0053d0b0)
#define k_fShearMax_53d0b4      RE_GLOBAL(const float, 0x0053d0b4)       // = +1.5f bits
#define k_fTwo_53d0b8           RE_GLOBAL(const float, 0x0053d0b8)
#define k_fNegOne_53d0bc        RE_GLOBAL(const float, 0x0053d0bc)
#define k_fNegTwo_53d0c0        RE_GLOBAL(const float, 0x0053d0c0)
#define k_fMaxHorizon_53d0c4    RE_GLOBAL(const float, 0x0053d0c4)       // = 3.0f bits
#define k_fAudioListenerDist_53d0c8 RE_GLOBAL(const float, 0x0053d0c8)
#define k_fMaxFarClip_53d0cc    RE_GLOBAL(const float, 0x0053d0cc)       // = 5000.0f bits
#define k_fFarClipPad_53d0d0    RE_GLOBAL(const float, 0x0053d0d0)       // -1024.0f
#define k_fFogOffset_53d0d4     RE_GLOBAL(const float, 0x0053d0d4)       // -512.0f
#define k_fFogScale_53d0d8      RE_GLOBAL(const float, 0x0053d0d8)       // 1/32f
#define k_fMaxTechSandbox_53d0dc         RE_GLOBAL(float, 0x0053d0dc)   // D11 (value from image dump)
#define g_fPi_53d0e8     RE_GLOBAL(const float, 0x0053d0e8)      // 3.14159274f
#define g_fHexStepX_53d0f0        RE_GLOBAL(const float, 0x0053d0f0)  // d7 a3 20 40
#define g_fHalf_53d0f4   RE_GLOBAL(const float, 0x0053d0f4)      // 0.5f
#define g_fNegOne_53d0fc RE_GLOBAL(const float, 0x0053d0fc)      // -1.0f
#define g_fOne_53d100    RE_GLOBAL(const float, 0x0053d100)      //  1.0f
#define g_fZero_53d104   RE_GLOBAL(const float, 0x0053d104)      //  0.0f
#define g_f10000_53d110   RE_GLOBAL(const float, 0x0053d110)      // 10000.0f (0x004b8200)
#define g_fTen_53d114     RE_GLOBAL(const float, 0x0053d114)      // 10.0f (0x004b8456)
#define k_fScriptVer_53d118       RE_GLOBAL(const float, 0x0053d118)
#define g_fThirtyTwo_53d11c       RE_GLOBAL(const float, 0x0053d11c)  // 00 00 00 42
#define k_fFifty_53d120                RE_GLOBAL(const float, 0x0053d120)
#define k_fRandScoreJitter_53d134   RE_GLOBAL(const float, 0x0053d134)
#define k_fHealthScoreWeight_53d138 RE_GLOBAL(const float, 0x0053d138)
#define FLT_DEPTH_ONE      RE_GLOBAL(const float, 0x0053d16c)
// 255.0f / 1-255.0f x87 scale constants of the material colour path (unit_texture2.cpp
// names k_Scale255/k_Inv255; FMUL sites 0x004c8c84-0x004c8cc1 colour->byte and
// 0x004c8ecc colorKey/255; Ghidra values 255.0f and 1-255.0f from the M059 session).
#define k_Scale255         RE_GLOBAL(const float, 0x0053d1a0)
#define k_Inv255           RE_GLOBAL(const float, 0x0053d1a4)
// Float constants read from the image with Ghidra read_memory (modelmgr chunk-2 session):
// 0x0053d210 = 10.0f, 0x0053d214 = 0.0f, 0x0053d218 = 8.0f (BuildCacheName scaling),
// 0x0053d228 = 1.0f (ReadFixedVertices FDIVR dividend), 0x0053d22c = 1/32767 (0x38000100),
// 0x0053d244 = 255.0f (BuildGrayPalette byte scaling).
#define g_Double_2_0               RE_GLOBAL(const double, 0x0053d1d0) // FLD 004caefd
#define FLT_SCALE_10     RE_GLOBAL(const float, 0x0053d210)
#define FLT_ZERO         RE_GLOBAL(const float, 0x0053d214)
#define FLT_SCALE_8      RE_GLOBAL(const float, 0x0053d218)
#define FLT_ONE          RE_GLOBAL(const float, 0x0053d228)
#define FLT_1_OVER_32767 RE_GLOBAL(const float, 0x0053d22c)
// 0x0053d1f4/0x0053d1f8 (Ghidra read_memory 0x0053d1e0: ... 00 00 80 3f, 00 00 7f
// 43 = 1.0f then 255.0f). FCOMP gate + FMUL scale of LoadUnit_ReadModelSubNodeAnd-
// Materials 0x004cd170 (004cd3c2 / 004cd4d9).
#define g_fOne_53d1f4            RE_GLOBAL(const float, 0x0053d1f4)   // 1.0f
#define g_fScale255_53d1f8       RE_GLOBAL(const float, 0x0053d1f8)   // 255.0f
#define FLT_255          RE_GLOBAL(const float, 0x0053d244)
// Sky/weather constants and vtable tags (sky.h chunks 1-3, operand sites quoted there
// and in RE_NOTES; values marked "read_memory" were read from the image with Ghidra).
#define k_fZero_53d268        RE_GLOBAL(const float, 0x0053d268)   // +0.0f (FCOMP 004d0a07/0a5e area)
#define k_fConstZero_53d280   RE_GLOBAL(const float, 0x0053d280)   // +0.0f (FCOMP 004d1624 area)
#define k_fAnimFps_53d284     RE_GLOBAL(const float, 0x0053d284)   // anim fps numerator (FLD 004d1199)
#define k_Shift_53d288     RE_GLOBAL(const float, 0x0053d288) // cos1's arg subtracts [53d288]*[53d294]
#define k_Shift_53d294     RE_GLOBAL(const float, 0x0053d294)
#define k_ScaleSub_53d29c    RE_GLOBAL(const float, 0x0053d29c) // 1.5f (bytes 00 00 c0 3f read this session)
#define k_LiftAdj_53d2a0   RE_GLOBAL(const float, 0x0053d2a0) // lift = h + (h*[5be4e8] - this)
#define k_ClipZero_53d2a8  RE_GLOBAL(const float, 0x0053d2a8) // 0.0f (also the Terrain miss value above)
#define k_f_53d2ac                       RE_GLOBAL(const float, 0x0053d2ac)   // D11 auto-name (site src/game/explore_render.cpp:685)
#define k_ClipOne_53d2b0   RE_GLOBAL(const float, 0x0053d2b0) // 1.0f
#define k_NegEps_53d2b4    RE_GLOBAL(const float, 0x0053d2b4) // -0.0001f
#define k_PosEps_53d2b8    RE_GLOBAL(const float, 0x0053d2b8) // +0.0001f
#define k_Shift_53d2bc     RE_GLOBAL(const float, 0x0053d2bc) // fa = yaw_20c - this
#define k_EulerQuarterA RE_GLOBAL(const float, 0x0053d2c0)
#define k_EulerQuarterB RE_GLOBAL(const float, 0x0053d2cc)
#define k_f_53d2d4                       RE_GLOBAL(const float, 0x0053d2d4)   // D11 auto-name (site src/game/explore_render.cpp:1124)
#define k_f_53d2d8                       RE_GLOBAL(const float, 0x0053d2d8)   // D11 auto-name (site src/game/explore_render.cpp:1156)
#define k_ExecAlphaScale  RE_GLOBAL(const float, 0x0053d30c) // alpha -> 0..255 scale in 0x004d4970
#define k_FogFloor        RE_GLOBAL(const float, 0x0053d32c) // clamp floor and table-walk start t0
#define k_FogEndMode2     RE_GLOBAL(const float, 0x0053d338) // end substitute when end < floor, mode 2
#define k_FogEndMode1     RE_GLOBAL(const float, 0x0053d33c) // end substitute when end < floor, mode 1
#define k_FogTableScale   RE_GLOBAL(const float, 0x0053d340) // e = ftol(t * scale)
#define k_FogTableStep    RE_GLOBAL(const float, 0x0053d344) // t -= step after each of the 96 entries
#define k_FogRangeNumer   RE_GLOBAL(const float, 0x0053d348) // K in range_term = K / (end^2 - start^2)
#define g_Double_0053d350        RE_GLOBAL(const double, 0x0053d350) // fogStart = fogEnd * this (FMUL qword @0x004d52fc)
#define g_Float_0053d368         RE_GLOBAL(const float, 0x0053d368)  // streak offset scale (FMUL @0x004d5a7e)
#define g_Float_0053d370         RE_GLOBAL(const float, 0x0053d370)  // density -> streak count (FMUL @0x004d5a22)
#define g_Vtable_RainWeather     ((void *)0x0053d380)                // MOV [ESI],0x53d380 @0x004d5a10/0x004d5b03
#define g_Float_0053d3a8         RE_GLOBAL(const float, 0x0053d3a8)  // horizon split scale (0x004d70c0)
#define g_Float_0053d3b4         RE_GLOBAL(const float, 0x0053d3b4)  // 16-bit sky comp -> float scale (0x004d6a00)
#define g_Float_0053d3b8         RE_GLOBAL(const float, 0x0053d3b8)  // 1.0f (invLen FDIV / normY subtract)
#define g_Float_0053d3e0         RE_GLOBAL(const float, 0x0053d3e0)  // density -> snow count (FMUL [ESI+0x20] @0x004d7652..0x004d765b)
#define g_Vtable_SnowWeather     ((void *)0x0053d3f0)                // MOV [ESI],0x53d3f0 @0x004d763e / 0x004d77f3
#define g_Float_0053d41c         RE_GLOBAL(const float, 0x0053d41c)  // 0.5f (bits 3f000000, Ghidra read_memory); FMUL @0x004d8404
#define g_WeatherDensityMin      RE_GLOBAL(const float, 0x0053d424)  // 0.0f; SetParticleDensity lower bound (0x004d8480)
#define g_Float_0053d428         RE_GLOBAL(const float, 0x0053d428)  // -0.5f (bits bf000000); FMUL @0x004d841d
#define g_WeatherDensityMax      RE_GLOBAL(const float, 0x0053d42c)  // 1.0f; upper bound (0x004d8480)
#define g_Double_DegToRad        RE_GLOBAL(const double, 0x0053d430) // (double)i * this; sin/cos LUT build @0x004d85e3
#define g_Float_0053d438         RE_GLOBAL(const float, 0x0053d438)  // 1/255f (bits 3b808081); ramp component scale
#define g_Float_0053d43c         RE_GLOBAL(const float, 0x0053d43c)  // 255.0f (bits 437f0000); ramp packing multiply
#define g_Vtable_WeatherBase     ((void *)0x0053d440)                // MOV [ESI],0x53d440 @0x004d8236 / 0x004d8286
// Constants of the scenevis ground-tile-map init (0x004d8c18.., values read with
// Ghidra read_memory 0x0053d46c..0x0053d4a0, session 39):
#define k_HalfF_0053d46c         RE_GLOBAL(const float, 0x0053d46c)   //  0.5f (FMUL dword 0x004d8c76)
#define k_SqrtTwoArgD_0053d478   RE_GLOBAL(const double, 0x0053d478)  //  double 2.0 (FLD qword 0x004d8c66; the reply's "0.5" comment was wrong)
#define k_HalfF_0053d480         RE_GLOBAL(const float, 0x0053d480)   //  0.5f (FDIVR dword 0x004d8c94)
#define k_OneD_0053d488          RE_GLOBAL(const double, 0x0053d488)  //  double 1.0 (FLD qword 0x004d8c28 = FPATAN y)
#define k_5000F_0053d490         RE_GLOBAL(const float, 0x0053d490)   //  5000.0f (FDIVR dword 0x004d8c88)
#define k_TwoF_0053d494          RE_GLOBAL(const float, 0x0053d494)   //  2.0f (FSUBR dword 0x004d8c9c)
#define k_Neg32F_0053d498        RE_GLOBAL(const float, 0x0053d498)   //  -32.0f (FSUB dword 0x004d8cac)
#define k_RowScaleF_0053d49c     RE_GLOBAL(const float, 0x0053d49c)   //  0.03125f (FMUL dword 0x004d8cdb)
#define k_ZeroF_0053d4a0         RE_GLOBAL(const float, 0x0053d4a0)   //  0.0f (FCOMP dword throughout 0x004d9160)
#define g_fWeldDistSqThreshold_53d4c0 RE_GLOBAL(const float, 0x0053d4c0)   // FCOMP dword at 0x004db59f etc.
#define g_dOne_53d4c8                 RE_GLOBAL(const double, 0x0053d4c8)  // FDIVR qword at 0x004db705
// Vftables of the file-code class family (CFileManager / CVirtualFile + subclasses and the
// observer list/iterator pair). Contents read with Ghidra read_memory 0x0053d4d8 (384 B) and
// 0x0053d580/0x0053d5a8 (40 B) on 2026-10-30; every store below is a `MOV dword ptr [reg],imm`
// in decomp/strat_all.asm at the quoted site (EBX = ECX = `this` in CFileManager_Destruct,
// 0x004dd8e4 MOV EBX,ECX).
#define g_CFileManagerVftable_53d4d8      ((CFileManagerVtbl *)0x0053d4d8)   // 0x004db974, 0x004dd8f1
// CObserverList vftable of CFileManager::openFiles while the manager is alive (its +0x18 slot
// 0x004dbad0 is manager-specific, which is why the list is re-pointed to the plain table in pass 2):
#define g_OpenFilesListVftable_53d4f0     ((void *)0x0053d4f0)               // 0x004db95a
// Abstract CVirtualFile vftable (scalar deleting dtor 0x004dbad0), restored by every layered dtor
// before the base teardown of +0x04/+0x08/+0x10:
#define g_CVirtualFileVftable_53d508      ((CVirtualFileVtbl *)0x0053d508)   // 0x004dbad6, 0x004dbef1
// Plain CObserverList vftable (slot[0] 0x004de920), stored over openFiles' at 0x004dda60:
#define g_CObserverListVftable_53d540     ((void *)0x0053d540)
// Unregistered CObserverListIterator vftable (observer.cpp 0x004de9f0/0x004deb60 store it
// by immediate at 0x004dea16/0x004deb66). Ghidra read_memory 2026-10-30: slot[0] 0x004deb60,
// then the purecall thunk 0x00528770, then the registered iterator methods 0x004de590..
#define g_ObserverIterVftable_53d558  ((void *)0x0053d558)
// CObserverListIterator vftable of the constructed (possibly registered) iterator, stored at
// 0x004de... see the three sites below; slot[0] 0x004deb60, then 0x004de590/0x004de5d0/0x004de640/
// 0x004de6b0/0x004de6f0/0x004de8a0/0x004de7c0 (the Insert/Rewind family).
#define g_ObserverIterRegVftable_53d580   ((void *)0x0053d580)               // 0x004dd90b (via EBP), 0x004dd963, 0x004dda14
// Second CFileManager vftable, stored into the same [EBX] slot in destruction pass 2
// (0x004dda03 MOV dword ptr [EBX],0x53d5a8): slot[0] 0x004dbc10, then five purecall thunks.
#define g_CFileManagerBaseVftable_53d5a8  ((CFileManagerVtbl *)0x0053d5a8)
#define g_CDiskFileVftable_53d5c0         ((CVirtualFileVtbl *)0x0053d5c0)   // 0x004dbed6, 0x004dc427-side, 0x004dda33-side stores
#define g_CMemMappedFileVftable_53d5f8    ((CVirtualFileVtbl *)0x0053d5f8)   // 0x004dc186
#define g_CArchiveFileVftable_53d630      ((CVirtualFileVtbl *)0x0053d630)   // 0x004dc440, 0x004dc576
// Float constants of the menu hotkey / demo-cursor code (menu.cpp D9; values decoded
// from original/strat.exe by scratch/probe.py 2026-10-31; the blocks repeat {pi, sqrt3,
// 2.51, 0.5, 0.25} and only the slots named by call sites are listed).
// CTextInputBuffer vtable (input.h D5; ctor 0x004e3e80 / dtor 0x004e3f10 store it at +0x00).
#define g_CTextInputBuffer_Vtable ((void *)0x0053d748)
#define g_fPi_53d750                RE_GLOBAL(const float, 0x0053d750)   // 3.14159274

#define g_fOne_53d75c               RE_GLOBAL(const float, 0x0053d75c)   // 0.5 (dword 0x3f000000, Ghidra read_memory 2026-12-06 for M144-47 0x004e4c80: the 2026-11-14 note claiming "1.0/0x3f800000" was wrong; the name is kept, every use reads the .rdata dword)

#define g_fZero_53d764              RE_GLOBAL(const float, 0x0053d764)   // 0.0

#define g_fNegHalf_53d768           RE_GLOBAL(const float, 0x0053d768)   // -1.0 (dword 0xbf000000, Ghidra read_memory 2026-12-06; the name is misleading, the macro reads the real dword - menu.cpp F4 hotkey Pi*[0x0053d768] = -Pi, asm 004e4ff9)

#define g_fNeg5000_53d76c           RE_GLOBAL(const float, 0x0053d76c)   // -5000.0 (Alt+8 cheat)

#define g_fStep6_53d770             RE_GLOBAL(const float, 0x0053d770)   // 6.0 (demo-cursor step)

// Clock/UI scale floats (session-58 byte reads, re-decoded by probe.py 2026-10-31):
#define g_fMsToSec_53d7b0           RE_GLOBAL(const float, 0x0053d7b0)   // 0.001f

#define g_fDoorSpeed_53d7b4         RE_GLOBAL(const float, 0x0053d7b4)   // 0.1f

#define g_fInvScreenW_53d7b8        RE_GLOBAL(const float, 0x0053d7b8)   // 1/640

#define g_fInvScreenH_53d7bc        RE_GLOBAL(const float, 0x0053d7bc)   // 1/480

// Popup vtables stay in the original image (MOV [EAX],<imm> stores seen at
// 0x004ec483/4f3/553 and the base-vtable store 0x004ec5a6; menu.cpp D9 task).
#define kVtbl_DropdownPopup         ((void **)0x0053d7c0)

#define kVtbl_SliderPopup           ((void **)0x0053d7d8)

#define kVtbl_ConfirmPopup          ((void **)0x0053d7f0)

#define kVtbl_PopupBase             ((void **)0x0053d808)

// Menu resolution-scale float constants (menu_widgets.cpp; session-67 reads
// 0x3ACCCDCD/0x3B088889/0x3F000000-sign-flipped/0x3C99999A):
#define FLT_INV640_53d830       RE_GLOBAL(float, 0x0053d830)    // 1/640-ish width scale
#define FLT_INV480_53d834       RE_GLOBAL(float, 0x0053d834)    // 1/480 exactly
#define FLT_MHALF_53d838        RE_GLOBAL(float, 0x0053d838)    // -0.5 (height rounding bias)
#define FLT_FORTFILE_VER_53d83c RE_GLOBAL(const float, 0x0053d83c) // 1.2f .for header version
#define g_float_1_0_at_53d9b8      RE_GLOBAL(const float, 0x0053d9b8)  // 1.0 (dword 0x3f800000, Ghidra read_memory 2026-11-14; old name g_float_0_5 "0.5" was WRONG - no users left; FMUL operand at 0x004f6b38 etc.)
#define g_float_0_25               RE_GLOBAL(const float, 0x0053d9bc)  // 0.25
#define g_float_minus_1            RE_GLOBAL(const float, 0x0053d9c0)  // -1.0
#define g_float_1_0                RE_GLOBAL(const float, 0x0053d9c4)  // 1.0
#define g_float_0_0                RE_GLOBAL(const float, 0x0053d9c8)  // 0.0
#define g_float_0_125              RE_GLOBAL(const float, 0x0053d9cc)  // 0.125
#define g_float_0_2                RE_GLOBAL(const float, 0x0053d9d0)  // 0.2
#define g_float_100_0              RE_GLOBAL(const float, 0x0053d9d4)  // 100.0
#define g_float_0_01               RE_GLOBAL(const float, 0x0053d9d8)  // 0.01
#define g_float_1_9                RE_GLOBAL(const float, 0x0053d9dc)  // 0.111111f (1/9)
#define g_float_180_0              RE_GLOBAL(const float, 0x0053da14)  // 180.0f (FDIVR 0x004fc082)
// Modal-dialog vtables (dialogs.cpp; slot contents Ghidra read_memory 0x0053da30):
// base {dtor 0x004fcab0, 0x00528770, 0x004fcae0}, OK {0x004fccb0, 0x004fccf0, 0x004fce30},
// OK/Cancel {0x004fd150, 0x004fd1b0, 0x004fd340}.
#define g_Vtbl_ModalDialogBase_53da30     ((void **)0x0053da30)
#define g_Vtbl_ModalDialogOK_53da40       ((void **)0x0053da40)
#define g_Vtbl_ModalDialogOKCancel_53da50 ((void **)0x0053da50)
// Sprite scale factors 1/640f / 1/480f (FMUL 0x00503016/0x0050301e):
#define kScaleW_53dac8          (*(const float *)0x0053dac8)
#define kScaleH_53dacc          (*(const float *)0x0053dacc)
// Cloud-scroll FSUB constant at 0x005090f1 = -0.25f (probe.py 2026-10-31).
#define g_fCloudScrollSpeed_53db38  RE_GLOBAL(const float, 0x0053db38)

#define FLT_PI_53db78      (*(const float *)(uintptr_t)0x0053db78) // pi
#define FLT_HALF_53db84    (*(const float *)(uintptr_t)0x0053db84) // 0.5f
#define FLT_ONE_53db8c     (*(const float *)(uintptr_t)0x0053db8c) // 1.0f
#define FLT_INV640_53db90  (*(const float *)(uintptr_t)0x0053db90) // 1/640
#define FLT_INV480_53db94  (*(const float *)(uintptr_t)0x0053db94) // 1/480
#define FLT_RADAR_53db98   (*(const float *)(uintptr_t)0x0053db98) // 0x3d5c28f6 radar factor
#define FLT_M02_53db9c     (*(const float *)(uintptr_t)0x0053db9c) // -0.2f
#define FLT_ZERO_53dba0    (*(const float *)(uintptr_t)0x0053dba0) // 0.0f (FCOM reference)
#define FLT_M1_53dba4      (*(const float *)(uintptr_t)0x0053dba4) // -1.0f
#define g_fFortFileVersion1_2           RE_GLOBAL(const float, 0x0053dbbc) // CMPSS operand at 0x00516aa2
#define g_Double_53dbd8            RE_GLOBAL(const double, 0x0053dbd8)
#define g_Double_53dbe0            RE_GLOBAL(const double, 0x0053dbe0)
#define g_Double_53dbe8            RE_GLOBAL(const double, 0x0053dbe8)
#define g_p_53dc04                       ((void *)(uintptr_t)0x0053dc04u)   // D11 auto-name (site src/game/stats.cpp:1940)
#define g_FloatOne              RE_GLOBAL(const float, 0x0053dc4c) // bank version FCOMP at 0x0052142d; also the 1.0f of FSUBR at 0x00522514/0x00522563
#define g_SoundDbFloorF         RE_GLOBAL(const float, 0x0053dc68)  // FSUBR operand at 0x00522585
#define g_SoundPanScaleF        RE_GLOBAL(const float, 0x0053dc6c)  // FMUL operand at 0x005226a3
#define g_SoundDbEnergyScale    RE_GLOBAL(const double, 0x0053dc70) // FMUL operand in SoundAccumFlush
#define g_SoundDbClamp          RE_GLOBAL(const double, 0x0053dc78) // FCOM/FLD/FSUB operand in SoundAccumFlush

// .data / .bss 0x0053f000..0x005ff56c
// CRT file-open mode strings (Ghidra read_memory, modelmgr sessions: 0x005414a4 = "rb",
// 0x005414cc = "wb"). modelmgr.cpp called these g_FortFileReadDesc/g_FortFileWriteDesc.
#define kStrChatColon_54128c         ((const char *)(uintptr_t)0x0054128c)
#define kStrChatAngleColon_541290    ((const char *)(uintptr_t)0x00541290)
#define kStrChatNewline_541294       ((const char *)(uintptr_t)0x00541294)
#define kStr_541298                      ((const char *)(uintptr_t)0x00541298u)   // D11 auto-name (site src/game/net_chat.cpp:70)
#define kStr_5412a0                      ((const char *)(uintptr_t)0x005412a0u)   // D11 auto-name (site src/game/net_chat.cpp:55)
#define kStr_5412ac                      ((const char *)(uintptr_t)0x005412acu)   // D11 auto-name (site src/game/net_chat.cpp:52)
#define kStr_5412c0                      ((const char *)(uintptr_t)0x005412c0u)   // D11 auto-name (site src/game/net_chat.cpp:45)
#define kStr_5412d4                      ((const char *)(uintptr_t)0x005412d4u)   // D11 auto-name (site src/game/net_chat.cpp:42)
#define kStr_5412ec                      ((const char *)(uintptr_t)0x005412ecu)   // D11 auto-name (site src/game/net_chat.cpp:39)
#define kStrSpace_541314        ((const char *)0x00541314)  // " " (default drive label, dialogs.cpp)
#define kStr_541318                      ((const char *)(uintptr_t)0x00541318u)   // D11 auto-name (site src/game/net_chat.cpp:729)
#define g_RingBaseTable_541320 RE_GLOBAL(int32_t, 0x00541320)
#define g_Ring2Table_541324 RE_GLOBAL(int32_t, 0x00541324)
#define g_Ring1Table_541328 RE_GLOBAL(int32_t, 0x00541328)
#define g_Ring0Table_54132c RE_GLOBAL(int32_t, 0x0054132c)
#define kNetRateConfig_541340 ((uint32_t *)(uintptr_t) 0x00541340) // rate table, stride 0x14
#define g_pNetReservedOpcodes       ((uint8_t *)(uintptr_t)0x005413f0) // PUSH 0x5413f0 at 0x0040754e; 4-byte entries
#define g_NetReservedOpcodeCount    RE_GLOBAL(int32_t, 0x00541424)   // read 0x00407541/58; decremented in the dedupe at 0x0040759d..9e
#define g_StrModeRb_5414a4      ((const char *)0x005414a4)
#define STR_SRC_NFILE  ((const char *)(uintptr_t)0x005414a8) // "C:\strat\strat\network\n_file.cpp" (PUSH at 0x00409848/0x00409f59); n_file.cpp line numbers 0x4e/0xcc follow it
#define g_StrModeWb_5414cc      ((const char *)0x005414cc)
// Cutscenes config dword (menu.cpp g_dwCutscenesConfig):
#define g_ClientPingPayload     RE_GLOBAL(uint8_t, 0x0054152c)
#define g_HostPingPayload       RE_GLOBAL(uint8_t, 0x00541530)
#define kStr_541660                      ((const char *)(uintptr_t)0x00541660u)   // D11 auto-name (site src/game/d3dapp.cpp:4140)
#define kStr_54166c                      ((const char *)(uintptr_t)0x0054166cu)   // D11 auto-name (site src/game/d3dapp.cpp:4140)
#define kStr_5416a0                      ((char *)(uintptr_t)0x005416a0u)   // D11 auto-name (site src/game/net_transport.cpp:535)
#define kStr_5416a8                      ((const char *)(uintptr_t)0x005416a8u)   // D11 auto-name (site src/game/net_transport.cpp:715)
#define kStr_5416c0                      ((const char *)(uintptr_t)0x005416c0u)   // D11 auto-name (site src/game/net_transport.cpp:714)
#define kStr_5416e4                      ((const char *)(uintptr_t)0x005416e4u)   // D11 auto-name (site src/game/net_transport.cpp:712)
#define kStr_5416fc                      ((const char *)(uintptr_t)0x005416fcu)   // D11 auto-name (site src/game/net_transport.cpp:711)
#define kStr_541714                      ((const char *)(uintptr_t)0x00541714u)   // D11 auto-name (site src/game/net_transport.cpp:710)
#define kStr_54172c                      ((const char *)(uintptr_t)0x0054172cu)   // D11 auto-name (site src/game/net_transport.cpp:708)
#define kStr_541744                      ((const char *)(uintptr_t)0x00541744u)   // D11 auto-name (site src/game/net_transport.cpp:706)
#define kStr_54175c                      ((const char *)(uintptr_t)0x0054175cu)   // D11 auto-name (site src/game/net_transport.cpp:704)
#define kStr_541774                      ((const char *)(uintptr_t)0x00541774u)   // D11 auto-name (site src/game/net_transport.cpp:705)
#define kStr_541778                      ((const char *)(uintptr_t)0x00541778u)   // D11 auto-name (site src/game/net_transport.cpp:705)
#define kStr_54177c                      ((const char *)(uintptr_t)0x0054177cu)   // D11 auto-name (site src/game/net_transport.cpp:703)
#define kStr_5417ac                      ((const char *)(uintptr_t)0x005417acu)   // D11 auto-name (site src/game/net_transport.cpp:3105)
#define kStr_5417d4                      ((const char *)(uintptr_t)0x005417d4u)   // D11 auto-name (site src/game/net_transport.cpp:3106)
#define kStr_541860                      ((const char *)(uintptr_t)0x00541860u)   // D11 auto-name (site src/game/net_transport.cpp:3108)
#define kStr_541870                      ((const char *)(uintptr_t)0x00541870u)   // D11 auto-name (site src/game/net_transport.cpp:3104)
#define kStr_541894                      ((const char *)(uintptr_t)0x00541894u)   // D11 auto-name (site src/game/net_transport.cpp:3103)
#define kStr_5418c0                      ((const char *)(uintptr_t)0x005418c0u)   // D11 auto-name (site src/game/net_transport.cpp:3102)
#define kStr_5418e0                      ((const char *)(uintptr_t)0x005418e0u)   // D11 auto-name (site src/game/net_transport.cpp:3101)
#define kStr_541908                      ((const char *)(uintptr_t)0x00541908u)   // D11 auto-name (site src/game/net_transport.cpp:3100)
#define kStr_541938                      ((const char *)(uintptr_t)0x00541938u)   // D11 auto-name (site src/game/net_transport.cpp:3099)
#define kStr_54196c                      ((const char *)(uintptr_t)0x0054196cu)   // D11 auto-name (site src/game/net_transport.cpp:3097)
#define kStr_541994                      ((const char *)(uintptr_t)0x00541994u)   // D11 auto-name (site src/game/net_transport.cpp:3096)
#define kStr_5419cc                      ((const char *)(uintptr_t)0x005419ccu)   // D11 auto-name (site src/game/net_transport.cpp:3095)
#define kStr_541a08                      ((const char *)(uintptr_t)0x00541a08u)   // D11 auto-name (site src/game/net_transport.cpp:3094)
#define kStr_541a5c                      ((const char *)(uintptr_t)0x00541a5cu)   // D11 auto-name (site src/game/net_transport.cpp:3093)
#define kStr_541a8c                      ((const char *)(uintptr_t)0x00541a8cu)   // D11 auto-name (site src/game/net_transport.cpp:3092)
#define kStr_541ab8                      ((const char *)(uintptr_t)0x00541ab8u)   // D11 auto-name (site src/game/net_transport.cpp:3091)
#define kStr_541b10                      ((const char *)(uintptr_t)0x00541b10u)   // D11 auto-name (site src/game/net_transport.cpp:3090)
#define kStr_541b38                      ((const char *)(uintptr_t)0x00541b38u)   // D11 auto-name (site src/game/net_transport.cpp:3089)
#define kStr_541b60                      ((const char *)(uintptr_t)0x00541b60u)   // D11 auto-name (site src/game/net_transport.cpp:3088)
#define kStr_541bc0                      ((const char *)(uintptr_t)0x00541bc0u)   // D11 auto-name (site src/game/net_transport.cpp:3087)
#define kStr_541c0c                      ((const char *)(uintptr_t)0x00541c0cu)   // D11 auto-name (site src/game/net_transport.cpp:3086)
#define kStr_541c38                      ((const char *)(uintptr_t)0x00541c38u)   // D11 auto-name (site src/game/net_transport.cpp:3085)
#define kStr_541c68                      ((const char *)(uintptr_t)0x00541c68u)   // D11 auto-name (site src/game/net_transport.cpp:3084)
#define kStr_541c9c                      ((const char *)(uintptr_t)0x00541c9cu)   // D11 auto-name (site src/game/net_transport.cpp:3083)
#define kStr_541d84                      ((const char *)(uintptr_t)0x00541d84u)   // D11 auto-name (site src/game/net_transport.cpp:3082)
#define kStr_541da8                      ((const char *)(uintptr_t)0x00541da8u)   // D11 auto-name (site src/game/net_transport.cpp:3081)
#define kStr_541dc8                      ((const char *)(uintptr_t)0x00541dc8u)   // D11 auto-name (site src/game/net_transport.cpp:3080)
#define kStr_541de8                      ((const char *)(uintptr_t)0x00541de8u)   // D11 auto-name (site src/game/net_transport.cpp:3079)
#define kStr_541e14                      ((const char *)(uintptr_t)0x00541e14u)   // D11 auto-name (site src/game/net_transport.cpp:3078)
#define kStr_541e5c                      ((const char *)(uintptr_t)0x00541e5cu)   // D11 auto-name (site src/game/net_transport.cpp:3077)
#define kStr_541eb4                      ((const char *)(uintptr_t)0x00541eb4u)   // D11 auto-name (site src/game/net_transport.cpp:3076)
#define kStr_541ef0                      ((const char *)(uintptr_t)0x00541ef0u)   // D11 auto-name (site src/game/net_transport.cpp:3075)
#define kStr_541f14                      ((const char *)(uintptr_t)0x00541f14u)   // D11 auto-name (site src/game/net_transport.cpp:3073)
#define kStr_541f58                      ((const char *)(uintptr_t)0x00541f58u)   // D11 auto-name (site src/game/net_transport.cpp:3074)
#define kStr_541f9c                      ((const char *)(uintptr_t)0x00541f9cu)   // D11 auto-name (site src/game/net_transport.cpp:3072)
#define kStr_542020                      ((const char *)(uintptr_t)0x00542020u)   // D11 auto-name (site src/game/net_transport.cpp:3071)
#define kStr_542058                      ((const char *)(uintptr_t)0x00542058u)   // D11 auto-name (site src/game/net_transport.cpp:3070)
#define kStr_542078                      ((const char *)(uintptr_t)0x00542078u)   // D11 auto-name (site src/game/net_transport.cpp:3069)
#define kStr_542160                      ((const char *)(uintptr_t)0x00542160u)   // D11 auto-name (site src/game/d3dapp.cpp:847)
#define kStr_542164                      ((const char *)(uintptr_t)0x00542164u)   // D11 auto-name (site src/game/d3dapp.cpp:843)
#define kStr_5421f0                      ((const char *)(uintptr_t)0x005421f0u)   // D11 auto-name (site src/game/d3dapp.cpp:1368)
#define kStr_5421f8                      ((const char *)(uintptr_t)0x005421f8u)   // D11 auto-name (site src/game/d3dapp.cpp:1539)
#define g_n_542210                       RE_GLOBAL(int32_t, 0x00542210)   // D11 auto-name (site src/game/world.cpp:19940)
#define g_p_542210                       ((int32_t *)(uintptr_t)0x00542210u)   // D11 auto-name (site src/game/world.cpp:19942)
#define g_n_54228c                       RE_GLOBAL(int32_t, 0x0054228c)   // D11 auto-name (site src/game/world.cpp:19944)
#define g_StrUnableToLoadUnit_54229c    ((const char *)0x0054229c)
// "Data file may be corrupt.\nDetails: expected token %c%c, received %c,%c"
// (Ghidra read_memory 0x005669bc; logged by 0x004cd170 tail via 0x00425cb0).
#define g_szDataCorruptToken_5669bc     ((const char *)0x005669bc)
// "Out of memory in loadunit" (Ghidra read_memory 0x00566a04, 0x004cd670 subs
// OOM tail) and "Out of memory\nCouldn't allocate space for..." (0x00566a20,
// the group-vector OOM of 0x004cd670); both via 0x00425cb0 with 1 arg.
#define g_szOOMInLoadunit_566a04        ((const char *)0x00566a04)
#define g_szOutOfMemAlloc_566a20        ((const char *)0x00566a20)
// 0x004cc540 LoadUnit_LoadOrCompileUnitModel strings (Ghidra read_memory
// 0x00566880..0x005669c0, session 165): fatal-box formats, path formats, exts.
#define kStrErrWriteToModel_566884      ((const char *)0x00566884) // "Error writing to model %s"
#define kStrErrWriteMat_5668a0          ((const char *)0x005668a0) // "Error writing material %s"
#define kStrErrOpenMat_5668bc           ((const char *)0x005668bc) // "Error opening material %s"
#define kStrErrWriteModel_5668d8        ((const char *)0x005668d8) // "Error writing model %s"
#define kStrErrOpenMatFor_5668f0        ((const char *)0x005668f0) // "Error opening material %s for model %s"
#define kStrErrReadModel_566918         ((const char *)0x00566918) // "Error reading model %s"
#define kStrErrUnitToken_566930         ((const char *)0x00566930) // "Error loading unit received token %d"
#define kStrExtMat_566958               ((const char *)0x00566958) // ".mat" (CRT_makepath ext arg)
#define kStrExtGeo_566960               ((const char *)0x00566960) // ".geo" (wb compile-output ext, 004cc7de)
#define kStrUnableOpenModel_566968      ((const char *)0x00566968) // "Unable to open model %s"
#define kFmtGeoName_566980              ((const char *)0x00566980) // "%s%s%s.geo"
#define kSrcLoadunitCpp_56698c          ((const char *)0x0056698c) // "C:\strat\strat\esource\Loadunit.cpp"
#define kFmtUntName_5669b0              ((const char *)0x005669b0) // "%s%s%s.unt"
// Search-path list arg of File_ResolveAssetPath for unit .geo files
// (PUSH 0x00566d40 at 0x004cc6cf / 0x004cc74e).
#define kUnitsDirList_566d40            ((const void *)0x00566d40)
#define g_PlayerBitMaskTable_5422b8 RE_GLOBAL(uint32_t, 0x005422b8)
#define g_pPeerMaskSlots_5422c0 ((uint32_t *)(uintptr_t)0x005422c0)   // net_sync.cpp:174 idiom (16-byte stride slots)
#define kNetSlotPeerMasks_5422c4  ((const uint32_t *)(uintptr_t)0x005422c4) // 4 x {dword mask, 12 pad}
#define g_PeerSlotClearMask_5423b8      ((uint32_t *)0x005423b8)   // const dropped D11 s161 (self-test writes the table)
#define kNetPeerPriMask_5423f8   ((const uint32_t *)(uintptr_t)0x005423f8)
#define kNetPeerPriShift_542438  ((const uint8_t *)(uintptr_t)0x00542438)
#define g_StrServerIsFull_542454        ((const char *)0x00542454)
#define g_StrServerCanceled_542464      ((const char *)0x00542464)
#define g_StrTimeoutConnecting_54247c   ((const char *)0x0054247c)
#define g_StrErrorCaption_5424a0        ((const char *)0x005424a0)
#define g_StrLoadingBg0_5424a8          ((const char *)0x005424a8)
#define g_p_5424d0                       ((const GUID *)(uintptr_t)0x005424d0u)   // D11 auto-name (site src/game/d3dapp.cpp:4070)
#define kStr_5424e0                      ((const char *)(uintptr_t)0x005424e0u)   // D11 auto-name (site src/game/d3dapp.cpp:4102)
#define kStr_542504                      ((const char *)(uintptr_t)0x00542504u)   // D11 auto-name (site src/game/d3dapp.cpp:4100)
#define kStr_54251c                      ((const char *)(uintptr_t)0x0054251cu)   // D11 auto-name (site src/game/d3dapp.cpp:4061)
#define kStr_542524                      ((const char *)(uintptr_t)0x00542524u)   // D11 auto-name (site src/game/d3dapp.cpp:4056)
#define SZ_SUBKEY_PATH    ((const char *)(uintptr_t)0x0054252c) // "Software\Kodiak..." (registry_fix.h:2)
#define kStr_542560                      ((const char *)(uintptr_t)0x00542560u)   // D11 auto-name (site src/game/d3dapp.cpp:4189)
#define kStr_542564                      ((const char *)(uintptr_t)0x00542564u)   // D11 auto-name (site src/game/d3dapp.cpp:4146)
#define kStr_542584                      ((const char *)(uintptr_t)0x00542584u)   // D11 auto-name (site src/game/d3dapp.cpp:4142)
#define kStr_542594                      ((const char *)(uintptr_t)0x00542594u)   // D11 auto-name (site src/game/d3dapp.cpp:5036)
#define kStr_5425bc                      ((const char *)(uintptr_t)0x005425bcu)   // D11 auto-name (site src/game/d3dapp.cpp:5032)
#define kStr_5425d4                      ((const char *)(uintptr_t)0x005425d4u)   // D11 auto-name (site src/game/d3dapp.cpp:5024)
#define kStr_5425ec                      ((const char *)(uintptr_t)0x005425ecu)   // D11 auto-name (site src/game/d3dapp.cpp:5111)
#define kStr_542610                      ((const char *)(uintptr_t)0x00542610u)   // D11 auto-name (site src/game/d3dapp.cpp:5107)
#define kStr_542628                      ((const char *)(uintptr_t)0x00542628u)   // D11 auto-name (site src/game/d3dapp.cpp:5103)
#define kStr_542640                      ((const char *)(uintptr_t)0x00542640u)   // D11 auto-name (site src/game/d3dapp.cpp:5101)
#define k_szPrepareForBattle ((const char *)0x00542658) // "Prepare for battle!." (Ghidra read_memory THIS session)
#define k_szStandsReady    ((const char *)0x00542670)   // " stands ready."
#define g_NetParamBitTable ((const int8_t *)0x005426a8) // 2 int8 per uConfig: [bits fVal0, bits fVal1]
#define g_ForceSetCoopLevel    RE_GLOBAL(int32_t, 0x005426bc)   // set to 1 here; read by SetCooperativeLevel users
#define kStr_542724                      ((const char *)(uintptr_t)0x00542724u)   // D11 auto-name (site src/game/d3dapp.cpp:8292)
#define kStr_542754                      ((const char *)(uintptr_t)0x00542754u)   // D11 auto-name (site src/game/d3dapp.cpp:8287)
#define kStr_54277c                      ((const char *)(uintptr_t)0x0054277cu)   // D11 auto-name (site src/game/d3dapp.cpp:8282)
#define kStr_542798                      ((const char *)(uintptr_t)0x00542798u)   // D11 auto-name (site src/game/d3dapp.cpp:8276)
#define kStr_5427d0                      ((const char *)(uintptr_t)0x005427d0u)   // D11 auto-name (site src/game/d3dapp.cpp:8203)
#define kStr_542804                      ((const char *)(uintptr_t)0x00542804u)   // D11 auto-name (site src/game/d3dapp.cpp:8312)
#define kStr_542834                      ((const char *)(uintptr_t)0x00542834u)   // D11 auto-name (site src/game/d3dapp.cpp:8157)
#define kStr_542864                      ((const char *)(uintptr_t)0x00542864u)   // D11 auto-name (site src/game/d3dapp.cpp:8140)
#define kStr_54289c                      ((const char *)(uintptr_t)0x0054289cu)   // D11 auto-name (site src/game/d3dapp.cpp:8130)
#define kStr_5428d0                      ((const char *)(uintptr_t)0x005428d0u)   // D11 auto-name (site src/game/d3dapp.cpp:8124)
#define kStr_54290c                      ((const char *)(uintptr_t)0x0054290cu)   // D11 auto-name (site src/game/d3dapp.cpp:7974)
#define kStr_542934                      ((const char *)(uintptr_t)0x00542934u)   // D11 auto-name (site src/game/d3dapp.cpp:7962)
#define kStr_54295c                      ((const char *)(uintptr_t)0x0054295cu)   // D11 auto-name (site src/game/d3dapp.cpp:7956)
#define kStr_542978                      ((const char *)(uintptr_t)0x00542978u)   // D11 auto-name (site src/game/d3dapp.cpp:7920)
#define kStr_5429b8                      ((const char *)(uintptr_t)0x005429b8u)   // D11 auto-name (site src/game/d3dapp.cpp:7913)
#define kStr_542a00                      ((const char *)(uintptr_t)0x00542a00u)   // D11 auto-name (site src/game/d3dapp.cpp:7826)
#define kStr_542a34                      ((const char *)(uintptr_t)0x00542a34u)   // D11 auto-name (site src/game/d3dapp.cpp:7861)
#define kStr_542a68                      ((const char *)(uintptr_t)0x00542a68u)   // D11 auto-name (site src/game/d3dapp.cpp:7851)
#define kStr_542a94                      ((const char *)(uintptr_t)0x00542a94u)   // D11 auto-name (site src/game/d3dapp.cpp:7834)
#define kStr_542abc                      ((const char *)(uintptr_t)0x00542abcu)   // D11 auto-name (site src/game/d3dapp.cpp:7771)
#define kStr_542ae8                      ((const char *)(uintptr_t)0x00542ae8u)   // D11 auto-name (site src/game/d3dapp.cpp:7760)
#define kStr_542b40                      ((const char *)(uintptr_t)0x00542b40u)   // D11 auto-name (site src/game/d3dapp.cpp:8371)
#define kStr_542b60                      ((const char *)(uintptr_t)0x00542b60u)   // D11 auto-name (site src/game/d3dapp.cpp:8398)
#define kStr_542b8c                      ((const char *)(uintptr_t)0x00542b8cu)   // D11 auto-name (site src/game/d3dapp.cpp:8460)
#define kStr_542bb4                      ((const char *)(uintptr_t)0x00542bb4u)   // D11 auto-name (site src/game/d3dapp.cpp:8447)
#define kStr_542c0c                      ((const char *)(uintptr_t)0x00542c0cu)   // D11 auto-name (site src/game/d3dapp.cpp:8431)
#define kStr_542c5c                      ((const char *)(uintptr_t)0x00542c5cu)   // D11 auto-name (site src/game/d3dapp.cpp:8503)
#define s_BltBackBufferErr   ((const char *)0x00542cb4)
#define s_FlipErr            ((const char *)0x00542ce4)
#define s_NotReadyErr        ((const char *)0x00542d10)
#define kStr_542d54                      ((const char *)(uintptr_t)0x00542d54u)   // D11 auto-name (site src/game/d3dapp.cpp:8852)
#define kStr_542d94                      ((const char *)(uintptr_t)0x00542d94u)   // D11 auto-name (site src/game/d3dapp.cpp:8946)
#define kStr_542db8                      ((const char *)(uintptr_t)0x00542db8u)   // D11 auto-name (site src/game/d3dapp.cpp:8939)
#define kStr_542dec                      ((const char *)(uintptr_t)0x00542decu)   // D11 auto-name (site src/game/d3dapp.cpp:8930)
#define kStr_542e20                      ((const char *)(uintptr_t)0x00542e20u)   // D11 auto-name (site src/game/d3dapp.cpp:8917)
#define kStr_542e54                      ((const char *)(uintptr_t)0x00542e54u)   // D11 auto-name (site src/game/d3dapp.cpp:9790)
#define kStr_542e70                      ((const char *)(uintptr_t)0x00542e70u)   // D11 auto-name (site src/game/d3dapp.cpp:9660)
#define kStr_542e7c                      ((const char *)(uintptr_t)0x00542e7cu)   // D11 auto-name (site src/game/d3dapp.cpp:9789)
#define kStr_542e98                      ((const char *)(uintptr_t)0x00542e98u)   // D11 auto-name (site src/game/d3dapp.cpp:9788)
#define kStr_542eb4                      ((const char *)(uintptr_t)0x00542eb4u)   // D11 auto-name (site src/game/d3dapp.cpp:9787)
#define kStr_542ed0                      ((const char *)(uintptr_t)0x00542ed0u)   // D11 auto-name (site src/game/d3dapp.cpp:9786)
#define kStr_542ee4                      ((const char *)(uintptr_t)0x00542ee4u)   // D11 auto-name (site src/game/d3dapp.cpp:9785)
#define kStr_542ef8                      ((const char *)(uintptr_t)0x00542ef8u)   // D11 auto-name (site src/game/d3dapp.cpp:9784)
#define kStr_542f0c                      ((const char *)(uintptr_t)0x00542f0cu)   // D11 auto-name (site src/game/d3dapp.cpp:9783)
#define kStr_542f28                      ((const char *)(uintptr_t)0x00542f28u)   // D11 auto-name (site src/game/d3dapp.cpp:9782)
#define kStr_542f40                      ((const char *)(uintptr_t)0x00542f40u)   // D11 auto-name (site src/game/d3dapp.cpp:9781)
#define kStr_542f54                      ((const char *)(uintptr_t)0x00542f54u)   // D11 auto-name (site src/game/d3dapp.cpp:9780)
#define kStr_542f68                      ((const char *)(uintptr_t)0x00542f68u)   // D11 auto-name (site src/game/d3dapp.cpp:9779)
#define kStr_542f7c                      ((const char *)(uintptr_t)0x00542f7cu)   // D11 auto-name (site src/game/d3dapp.cpp:9778)
#define kStr_542f90                      ((const char *)(uintptr_t)0x00542f90u)   // D11 auto-name (site src/game/d3dapp.cpp:9777)
#define kStr_542fa4                      ((const char *)(uintptr_t)0x00542fa4u)   // D11 auto-name (site src/game/d3dapp.cpp:9776)
#define kStr_542fc0                      ((const char *)(uintptr_t)0x00542fc0u)   // D11 auto-name (site src/game/d3dapp.cpp:9775)
#define kStr_542fe0                      ((const char *)(uintptr_t)0x00542fe0u)   // D11 auto-name (site src/game/d3dapp.cpp:9774)
#define kStr_543000                      ((const char *)(uintptr_t)0x00543000u)   // D11 auto-name (site src/game/d3dapp.cpp:9773)
#define kStr_543020                      ((const char *)(uintptr_t)0x00543020u)   // D11 auto-name (site src/game/d3dapp.cpp:9772)
#define kStr_543040                      ((const char *)(uintptr_t)0x00543040u)   // D11 auto-name (site src/game/d3dapp.cpp:9771)
#define kStr_543060                      ((const char *)(uintptr_t)0x00543060u)   // D11 auto-name (site src/game/d3dapp.cpp:9770)
#define kStr_543080                      ((const char *)(uintptr_t)0x00543080u)   // D11 auto-name (site src/game/d3dapp.cpp:9769)
#define kStr_5430a0                      ((const char *)(uintptr_t)0x005430a0u)   // D11 auto-name (site src/game/d3dapp.cpp:9766)
#define kStr_5430bc                      ((const char *)(uintptr_t)0x005430bcu)   // D11 auto-name (site src/game/d3dapp.cpp:9765)
#define kStr_5430dc                      ((const char *)(uintptr_t)0x005430dcu)   // D11 auto-name (site src/game/d3dapp.cpp:9764)
#define kStr_5430f8                      ((const char *)(uintptr_t)0x005430f8u)   // D11 auto-name (site src/game/d3dapp.cpp:9763)
#define kStr_543118                      ((const char *)(uintptr_t)0x00543118u)   // D11 auto-name (site src/game/d3dapp.cpp:9762)
#define kStr_543138                      ((const char *)(uintptr_t)0x00543138u)   // D11 auto-name (site src/game/d3dapp.cpp:9767)
#define kStr_543150                      ((const char *)(uintptr_t)0x00543150u)   // D11 auto-name (site src/game/d3dapp.cpp:9768)
#define kStr_54316c                      ((const char *)(uintptr_t)0x0054316cu)   // D11 auto-name (site src/game/d3dapp.cpp:9761)
#define kStr_543188                      ((const char *)(uintptr_t)0x00543188u)   // D11 auto-name (site src/game/d3dapp.cpp:9760)
#define kStr_5431a8                      ((const char *)(uintptr_t)0x005431a8u)   // D11 auto-name (site src/game/d3dapp.cpp:9759)
#define kStr_5431c0                      ((const char *)(uintptr_t)0x005431c0u)   // D11 auto-name (site src/game/d3dapp.cpp:9756)
#define kStr_5431e0                      ((const char *)(uintptr_t)0x005431e0u)   // D11 auto-name (site src/game/d3dapp.cpp:9755)
#define kStr_5431fc                      ((const char *)(uintptr_t)0x005431fcu)   // D11 auto-name (site src/game/d3dapp.cpp:9754)
#define kStr_54321c                      ((const char *)(uintptr_t)0x0054321cu)   // D11 auto-name (site src/game/d3dapp.cpp:9758)
#define kStr_543238                      ((const char *)(uintptr_t)0x00543238u)   // D11 auto-name (site src/game/d3dapp.cpp:9757)
#define kStr_543250                      ((const char *)(uintptr_t)0x00543250u)   // D11 auto-name (site src/game/d3dapp.cpp:9753)
#define kStr_543270                      ((const char *)(uintptr_t)0x00543270u)   // D11 auto-name (site src/game/d3dapp.cpp:9752)
#define kStr_543288                      ((const char *)(uintptr_t)0x00543288u)   // D11 auto-name (site src/game/d3dapp.cpp:9751)
#define kStr_5432a0                      ((const char *)(uintptr_t)0x005432a0u)   // D11 auto-name (site src/game/d3dapp.cpp:9748)
#define kStr_5432f0                      ((const char *)(uintptr_t)0x005432f0u)   // D11 auto-name (site src/game/d3dapp.cpp:9727)
#define kStr_543328                      ((const char *)(uintptr_t)0x00543328u)   // D11 auto-name (site src/game/d3dapp.cpp:9725)
#define kStr_543360                      ((const char *)(uintptr_t)0x00543360u)   // D11 auto-name (site src/game/d3dapp.cpp:9738)
#define kStr_5433a4                      ((const char *)(uintptr_t)0x005433a4u)   // D11 auto-name (site src/game/d3dapp.cpp:9750)
#define kStr_5433dc                      ((const char *)(uintptr_t)0x005433dcu)   // D11 auto-name (site src/game/d3dapp.cpp:9745)
#define kStr_54345c                      ((const char *)(uintptr_t)0x0054345cu)   // D11 auto-name (site src/game/d3dapp.cpp:9743)
#define kStr_5434a0                      ((const char *)(uintptr_t)0x005434a0u)   // D11 auto-name (site src/game/d3dapp.cpp:9741)
#define kStr_5434e8                      ((const char *)(uintptr_t)0x005434e8u)   // D11 auto-name (site src/game/d3dapp.cpp:9734)
#define kStr_54351c                      ((const char *)(uintptr_t)0x0054351cu)   // D11 auto-name (site src/game/d3dapp.cpp:9733)
#define kStr_54354c                      ((const char *)(uintptr_t)0x0054354cu)   // D11 auto-name (site src/game/d3dapp.cpp:9739)
#define kStr_5435d0                      ((const char *)(uintptr_t)0x005435d0u)   // D11 auto-name (site src/game/d3dapp.cpp:9730)
#define kStr_543638                      ((const char *)(uintptr_t)0x00543638u)   // D11 auto-name (site src/game/d3dapp.cpp:9726)
#define kStr_54365c                      ((const char *)(uintptr_t)0x0054365cu)   // D11 auto-name (site src/game/d3dapp.cpp:9724)
#define kStr_5436c4                      ((const char *)(uintptr_t)0x005436c4u)   // D11 auto-name (site src/game/d3dapp.cpp:9737)
#define kStr_5436e4                      ((const char *)(uintptr_t)0x005436e4u)   // D11 auto-name (site src/game/d3dapp.cpp:9747)
#define kStr_543710                      ((const char *)(uintptr_t)0x00543710u)   // D11 auto-name (site src/game/d3dapp.cpp:9729)
#define kStr_543740                      ((const char *)(uintptr_t)0x00543740u)   // D11 auto-name (site src/game/d3dapp.cpp:9736)
#define kStr_543760                      ((const char *)(uintptr_t)0x00543760u)   // D11 auto-name (site src/game/d3dapp.cpp:9740)
#define kStr_5437c8                      ((const char *)(uintptr_t)0x005437c8u)   // D11 auto-name (site src/game/d3dapp.cpp:9722)
#define kStr_54381c                      ((const char *)(uintptr_t)0x0054381cu)   // D11 auto-name (site src/game/d3dapp.cpp:9749)
#define kStr_54386c                      ((const char *)(uintptr_t)0x0054386cu)   // D11 auto-name (site src/game/d3dapp.cpp:9731)
#define kStr_5438dc                      ((const char *)(uintptr_t)0x005438dcu)   // D11 auto-name (site src/game/d3dapp.cpp:9732)
#define kStr_543958                      ((const char *)(uintptr_t)0x00543958u)   // D11 auto-name (site src/game/d3dapp.cpp:9742)
#define kStr_5439b0                      ((const char *)(uintptr_t)0x005439b0u)   // D11 auto-name (site src/game/d3dapp.cpp:9723)
#define kStr_543a0c                      ((const char *)(uintptr_t)0x00543a0cu)   // D11 auto-name (site src/game/d3dapp.cpp:9728)
#define kStr_543a6c                      ((const char *)(uintptr_t)0x00543a6cu)   // D11 auto-name (site src/game/d3dapp.cpp:9744)
#define kStr_543ac0                      ((const char *)(uintptr_t)0x00543ac0u)   // D11 auto-name (site src/game/d3dapp.cpp:9746)
#define kStr_543ae8                      ((const char *)(uintptr_t)0x00543ae8u)   // D11 auto-name (site src/game/d3dapp.cpp:9735)
#define kStr_543b44                      ((const char *)(uintptr_t)0x00543b44u)   // D11 auto-name (site src/game/d3dapp.cpp:9721)
#define kStr_543b8c                      ((const char *)(uintptr_t)0x00543b8cu)   // D11 auto-name (site src/game/d3dapp.cpp:9720)
#define kStr_543c00                      ((const char *)(uintptr_t)0x00543c00u)   // D11 auto-name (site src/game/d3dapp.cpp:9719)
#define kStr_543c20                      ((const char *)(uintptr_t)0x00543c20u)   // D11 auto-name (site src/game/d3dapp.cpp:9718)
#define kStr_543c68                      ((const char *)(uintptr_t)0x00543c68u)   // D11 auto-name (site src/game/d3dapp.cpp:9717)
#define kStr_543ca0                      ((const char *)(uintptr_t)0x00543ca0u)   // D11 auto-name (site src/game/d3dapp.cpp:9716)
#define kStr_543cd0                      ((const char *)(uintptr_t)0x00543cd0u)   // D11 auto-name (site src/game/d3dapp.cpp:9715)
#define kStr_543d28                      ((const char *)(uintptr_t)0x00543d28u)   // D11 auto-name (site src/game/d3dapp.cpp:9714)
#define kStr_543d58                      ((const char *)(uintptr_t)0x00543d58u)   // D11 auto-name (site src/game/d3dapp.cpp:9713)
#define kStr_543d80                      ((const char *)(uintptr_t)0x00543d80u)   // D11 auto-name (site src/game/d3dapp.cpp:9712)
#define kStr_543e28                      ((const char *)(uintptr_t)0x00543e28u)   // D11 auto-name (site src/game/d3dapp.cpp:9711)
#define kStr_543e64                      ((const char *)(uintptr_t)0x00543e64u)   // D11 auto-name (site src/game/d3dapp.cpp:9710)
#define kStr_543ec8                      ((const char *)(uintptr_t)0x00543ec8u)   // D11 auto-name (site src/game/d3dapp.cpp:9709)
#define kStr_543f20                      ((const char *)(uintptr_t)0x00543f20u)   // D11 auto-name (site src/game/d3dapp.cpp:9708)
#define kStr_543f6c                      ((const char *)(uintptr_t)0x00543f6cu)   // D11 auto-name (site src/game/d3dapp.cpp:9707)
#define kStr_543f9c                      ((const char *)(uintptr_t)0x00543f9cu)   // D11 auto-name (site src/game/d3dapp.cpp:9706)
#define kStr_544000                      ((const char *)(uintptr_t)0x00544000u)   // D11 auto-name (site src/game/d3dapp.cpp:9705)
#define kStr_544040                      ((const char *)(uintptr_t)0x00544040u)   // D11 auto-name (site src/game/d3dapp.cpp:9704)
#define kStr_544074                      ((const char *)(uintptr_t)0x00544074u)   // D11 auto-name (site src/game/d3dapp.cpp:9702)
#define kStr_5440c4                      ((const char *)(uintptr_t)0x005440c4u)   // D11 auto-name (site src/game/d3dapp.cpp:9701)
#define kStr_544144                      ((const char *)(uintptr_t)0x00544144u)   // D11 auto-name (site src/game/d3dapp.cpp:9700)
#define kStr_5441a4                      ((const char *)(uintptr_t)0x005441a4u)   // D11 auto-name (site src/game/d3dapp.cpp:9699)
#define kStr_54421c                      ((const char *)(uintptr_t)0x0054421cu)   // D11 auto-name (site src/game/d3dapp.cpp:9698)
#define kStr_544284                      ((const char *)(uintptr_t)0x00544284u)   // D11 auto-name (site src/game/d3dapp.cpp:9695)
#define kStr_5442f0                      ((const char *)(uintptr_t)0x005442f0u)   // D11 auto-name (site src/game/d3dapp.cpp:9696)
#define kStr_544368                      ((const char *)(uintptr_t)0x00544368u)   // D11 auto-name (site src/game/d3dapp.cpp:9697)
#define kStr_5443c8                      ((const char *)(uintptr_t)0x005443c8u)   // D11 auto-name (site src/game/d3dapp.cpp:9694)
#define kStr_544424                      ((const char *)(uintptr_t)0x00544424u)   // D11 auto-name (site src/game/d3dapp.cpp:9693)
#define kStr_544484                      ((const char *)(uintptr_t)0x00544484u)   // D11 auto-name (site src/game/d3dapp.cpp:9692)
#define kStr_5444f4                      ((const char *)(uintptr_t)0x005444f4u)   // D11 auto-name (site src/game/d3dapp.cpp:9691)
#define kStr_544554                      ((const char *)(uintptr_t)0x00544554u)   // D11 auto-name (site src/game/d3dapp.cpp:9690)
#define kStr_544574                      ((const char *)(uintptr_t)0x00544574u)   // D11 auto-name (site src/game/d3dapp.cpp:9689)
#define kStr_5445cc                      ((const char *)(uintptr_t)0x005445ccu)   // D11 auto-name (site src/game/d3dapp.cpp:9688)
#define kStr_5445e8                      ((const char *)(uintptr_t)0x005445e8u)   // D11 auto-name (site src/game/d3dapp.cpp:9687)
#define kStr_544618                      ((const char *)(uintptr_t)0x00544618u)   // D11 auto-name (site src/game/d3dapp.cpp:9686)
#define kStr_544688                      ((const char *)(uintptr_t)0x00544688u)   // D11 auto-name (site src/game/d3dapp.cpp:9685)
#define kStr_5446f0                      ((const char *)(uintptr_t)0x005446f0u)   // D11 auto-name (site src/game/d3dapp.cpp:9684)
#define kStr_54471c                      ((const char *)(uintptr_t)0x0054471cu)   // D11 auto-name (site src/game/d3dapp.cpp:9683)
#define kStr_544778                      ((const char *)(uintptr_t)0x00544778u)   // D11 auto-name (site src/game/d3dapp.cpp:9682)
#define kStr_5447e0                      ((const char *)(uintptr_t)0x005447e0u)   // D11 auto-name (site src/game/d3dapp.cpp:9681)
#define kStr_5447f8                      ((const char *)(uintptr_t)0x005447f8u)   // D11 auto-name (site src/game/d3dapp.cpp:9680)
#define kStr_544864                      ((const char *)(uintptr_t)0x00544864u)   // D11 auto-name (site src/game/d3dapp.cpp:9679)
#define kStr_544880                      ((const char *)(uintptr_t)0x00544880u)   // D11 auto-name (site src/game/d3dapp.cpp:9678)
#define kStr_5448d0                      ((const char *)(uintptr_t)0x005448d0u)   // D11 auto-name (site src/game/d3dapp.cpp:9677)
#define kStr_5448f4                      ((const char *)(uintptr_t)0x005448f4u)   // D11 auto-name (site src/game/d3dapp.cpp:9676)
#define kStr_544920                      ((const char *)(uintptr_t)0x00544920u)   // D11 auto-name (site src/game/d3dapp.cpp:9675)
#define kStr_544968                      ((const char *)(uintptr_t)0x00544968u)   // D11 auto-name (site src/game/d3dapp.cpp:9674)
#define kStr_54499c                      ((const char *)(uintptr_t)0x0054499cu)   // D11 auto-name (site src/game/d3dapp.cpp:9673)
#define kStr_5449d0                      ((const char *)(uintptr_t)0x005449d0u)   // D11 auto-name (site src/game/d3dapp.cpp:9672)
#define kStr_544a14                      ((const char *)(uintptr_t)0x00544a14u)   // D11 auto-name (site src/game/d3dapp.cpp:9671)
#define kStr_544a68                      ((const char *)(uintptr_t)0x00544a68u)   // D11 auto-name (site src/game/d3dapp.cpp:9670)
#define kStr_544aac                      ((const char *)(uintptr_t)0x00544aacu)   // D11 auto-name (site src/game/d3dapp.cpp:9669)
#define kStr_544af4                      ((const char *)(uintptr_t)0x00544af4u)   // D11 auto-name (site src/game/d3dapp.cpp:9668)
#define kStr_544b1c                      ((const char *)(uintptr_t)0x00544b1cu)   // D11 auto-name (site src/game/d3dapp.cpp:9667)
#define kStr_544b5c                      ((const char *)(uintptr_t)0x00544b5cu)   // D11 auto-name (site src/game/d3dapp.cpp:9666)
#define kStr_544b98                      ((const char *)(uintptr_t)0x00544b98u)   // D11 auto-name (site src/game/d3dapp.cpp:9665)
#define kStr_544bc0                      ((const char *)(uintptr_t)0x00544bc0u)   // D11 auto-name (site src/game/d3dapp.cpp:9664)
#define kStr_544c08                      ((const char *)(uintptr_t)0x00544c08u)   // D11 auto-name (site src/game/d3dapp.cpp:9663)
#define kStr_544c4c                      ((const char *)(uintptr_t)0x00544c4cu)   // D11 auto-name (site src/game/d3dapp.cpp:9662)
#define kStr_544c60                      ((const char *)(uintptr_t)0x00544c60u)   // D11 auto-name (site src/game/d3dapp.cpp:9661)
#define kStr_544c78                      ((const char *)(uintptr_t)0x00544c78u)   // D11 auto-name (site src/game/d3dapp.cpp:9910)
#define kStr_544c9c                      ((const char *)(uintptr_t)0x00544c9cu)   // D11 auto-name (site src/game/d3dapp.cpp:9901)
#define kStr_544cc0                      ((const char *)(uintptr_t)0x00544cc0u)   // D11 auto-name (site src/game/d3dapp.cpp:9935)
#define kStr_544ce4                      ((const char *)(uintptr_t)0x00544ce4u)   // D11 auto-name (site src/game/d3dapp.cpp:10026)
#define kStr_544d10                      ((const char *)(uintptr_t)0x00544d10u)   // D11 auto-name (site src/game/d3dapp.cpp:9999)
#define kStr_544d30                      ((const char *)(uintptr_t)0x00544d30u)   // D11 auto-name (site src/game/d3dapp.cpp:9980)
#define kStr_544d68                      ((const char *)(uintptr_t)0x00544d68u)   // D11 auto-name (site src/game/d3dapp.cpp:10389)
#define kStr_544d90                      ((const char *)(uintptr_t)0x00544d90u)   // D11 auto-name (site src/game/d3dapp.cpp:10381)
#define kStr_544db8                      ((const char *)(uintptr_t)0x00544db8u)   // D11 auto-name (site src/game/d3dapp.cpp:10372)
#define kStr_544de0                      ((const char *)(uintptr_t)0x00544de0u)   // D11 auto-name (site src/game/d3dapp.cpp:10349)
#define kStr_544e18                      ((const char *)(uintptr_t)0x00544e18u)   // D11 auto-name (site src/game/d3dapp.cpp:10217)
#define kStr_544e4c                      ((const char *)(uintptr_t)0x00544e4cu)   // D11 auto-name (site src/game/d3dapp.cpp:10210)
#define g_FullscreenFlag            RE_GLOBAL(int32_t, 0x00544e8c)   // 1 = exclusive fullscreen (RE_NOTES:991)
#define g_dwCutscenesConfig_544e90  RE_GLOBAL(int32_t, 0x00544e90)

// Sky/world code (sky.h g_WorldId, clamped 0..13 at 0x004d68f0/0x004d6f80) and the fortress
// loader (fortfile.cpp g_SearchPathIdx) share this slot: it indexes the 14 per-world entries
// of g_FortSearchPathTable_566e00 below. sky.h's body is byte-identical so both names can be
// visible in one TU.
#define g_WorldId_544e94        RE_GLOBAL(int32_t, 0x00544e94)
// Detail-level dwords, written on mission restart from the pixel-doubling pair below:
#define g_544e98                    RE_GLOBAL(int32_t, 0x00544e98)

#define g_544e9c                    RE_GLOBAL(int32_t, 0x00544e9c)

// Pixel-doubling x/y (options.cpp SetResolution cases 0x4f45f9..0x4f46c4; menu.cpp
// "detail level (read)", explore.cpp box-select divisors 0x004a6ba0-side).
#define g_544ea0                RE_GLOBAL(int32_t, 0x00544ea0)
#define g_544ea4                RE_GLOBAL(int32_t, 0x00544ea4)
#define g_DWord_544ea8             RE_GLOBAL(int32_t, 0x00544ea8)    // != 0 gate at 0x0051aedb
#define g_SoundEnabled          RE_GLOBAL(int32_t, 0x00544eac)  // TEST guard at 0x00522402 (and 0x00521fe0/0x005220f0/0x005221e0 prologues)
#define g_bClipCursorEnabled        RE_GLOBAL(int32_t, 0x00544ec0)   // same slot as explore.cpp:4305; switches[10]/[11] clear/set it
#define g_EncryptedCmdSwitches      ((uint8_t *)0x00544f90)           // 18 XOR-0xAB-encrypted switch strings
#define kStr_QueryCancelAutoPlay    ((const char *)0x005450c8)
#define kStr_MswheelRollMsg         ((const char *)0x005450dc)
#define kStr_CmdLineDelims          ((const char *)0x005450ec)
#define kStr_LowSwapFileWarning     ((const char *)0x005450f0)
#define kStr_WarningCaption         ((const char *)0x0054519c)
#define kStr_Need256ColorError      ((const char *)0x005451a4)
#define kStr_NoRunFromWinDirError   ((const char *)0x00545200)
#define kStr_NoRunFromCdRomError    ((const char *)0x00545238)
#define SZ_SHOW_TUTMENU   ((const char *)(uintptr_t)0x00545268) // "Show Tutorial Menu" (registry_fix.h:10)
#define kStrBackslash_54527c    ((const char *)0x0054527c)      // "\\" (image_util find loops; menu.cpp calls it ADDR_Backslash)
#define kStr_545280                      ((const char *)(uintptr_t)0x00545280u)   // D11 auto-name (site src/game/d3dapp.cpp:11197)
#define kStr_545290                      ((const char *)(uintptr_t)0x00545290u)   // D11 auto-name (site src/game/d3dapp.cpp:11195)
#define kStr_54529c                      ((const char *)(uintptr_t)0x0054529cu)   // D11 auto-name (site src/game/d3dapp.cpp:11192)
#define kStr_5452a8                      ((const char *)(uintptr_t)0x005452a8u)   // D11 auto-name (site src/game/d3dapp.cpp:11191)
#define kStr_5452b8                      ((const char *)(uintptr_t)0x005452b8u)   // D11 auto-name (site src/game/d3dapp.cpp:11190)
#define kStr_5452c8                      ((const char *)(uintptr_t)0x005452c8u)   // D11 auto-name (site src/game/d3dapp.cpp:11189)
#define kStr_5452d0                      ((const char *)(uintptr_t)0x005452d0u)   // D11 auto-name (site src/game/d3dapp.cpp:11169)
#define kStr_5452f0                      ((const char *)(uintptr_t)0x005452f0u)   // D11 auto-name (site src/game/d3dapp.cpp:11119)
#define kStr_545304                      ((const char *)(uintptr_t)0x00545304u)   // D11 auto-name (site src/game/d3dapp.cpp:11085)
#define kStr_545344                      ((const char *)(uintptr_t)0x00545344u)   // D11 auto-name (site src/game/d3dapp.cpp:11309)
#define kStr_545360                      ((const char *)(uintptr_t)0x00545360u)   // D11 auto-name (site src/game/d3dapp.cpp:11303)
#define kStr_545388                      ((const char *)(uintptr_t)0x00545388u)   // D11 auto-name (site src/game/d3dapp.cpp:11297)
#define g_szFmtString_5453a4            ((const char *)0x005453a4)
#define kStr_5453d8                      ((const char *)(uintptr_t)0x005453d8u)   // D11 auto-name (site src/game/d3dapp.cpp:11394)
#define kStr_5453ec                      ((const char *)(uintptr_t)0x005453ecu)   // D11 auto-name (site src/game/d3dapp.cpp:11380)
#define kStr_54540c                      ((const char *)(uintptr_t)0x0054540cu)   // D11 auto-name (site src/game/d3dapp.cpp:11371)
#define kStrCreateVpFailed_545428 ((const char *)0x00545428)            // "Create D3D viewport failed.\n%s" (read_memory 0x00545420)
#define kStr_545448                      ((const char *)(uintptr_t)0x00545448u)   // D11 auto-name (site src/game/d3dapp.cpp:12815)
#define kStr_545460                      ((const char *)(uintptr_t)0x00545460u)   // D11 auto-name (site src/game/d3dapp.cpp:12805)
#define g_StrCannotStartNetwork_545464 ((const char *)0x00545464)     // "Cannot startup network services."
#define g_StrIntroFmvName_545488       ((const char *)0x00545488)     // "intro.fmv"
#define g_StrLogoFmvName_545494        ((const char *)0x00545494)     // "logo.fmv"
#define kStr_5454a0                      ((const char *)(uintptr_t)0x005454a0u)   // D11 auto-name (site src/game/explore.cpp:4744)
#define kStr_5454c8                      ((const char *)(uintptr_t)0x005454c8u)   // D11 auto-name (site src/game/explore.cpp:4732)
#define kStrCfd_545564          ((const char *)0x00545564)      // "CFD" (EnsureEmptyDirectoryExists arg, 0x0050800c)
#define g_CmdSwitchFlag_54557c      RE_GLOBAL(int32_t, 0x0054557c)   // switches[8]/[9] set/clear it
#define kStr_MutexName_5455bc          ((const char *)0x005455bc)
#define kStr_WaitCursor_5455d8          ((const char *)0x005455d8)   // "WAIT"
#define kStr_CANCEL_5455e0              ((const char *)0x005455e0)
#define kStr_FINGER_5455e8              ((const char *)0x005455e8)
#define kStr_CursorLowResSuffix_5455f0  ((const char *)0x005455f0)   // "LOW"
#define kStr_SHELLCURSOR_5455f4         ((const char *)0x005455f4)
#define g_szLoadingBgName_545600 ((const char *)0x00545600)   // "LOADINGBACKGROUND" (Ghidra read_memory 0x00545600 THIS session)
#define kStr_5460b0                      ((const char *)(uintptr_t)0x005460b0u)   // D11 auto-name (site src/game/d3dapp.cpp:13938)
#define kStr_546124                      ((const char *)(uintptr_t)0x00546124u)   // D11 auto-name (site src/game/d3dapp.cpp:13922)
#define kStr_546180                      ((const char *)(uintptr_t)0x00546180u)   // D11 auto-name (site src/game/d3dapp.cpp:13911)
#define kStr_5461f8                      ((const char *)(uintptr_t)0x005461f8u)   // D11 auto-name (site src/game/d3dapp.cpp:13900)
#define kStr_546250                      ((const char *)(uintptr_t)0x00546250u)   // D11 auto-name (site src/game/d3dapp.cpp:13887)
#define g_afCategoryWeights      ((const float *)(uintptr_t)0x005462b0)
#define g_budgetTierCap             RE_GLOBAL(const int32_t, 0x00546340) // class budget caps[0] (yard gauges)
#define g_gaugeDivisor              RE_GLOBAL(const int32_t, 0x00546350) // = caps[4], points gauge divisor
#define g_fortPointsCap             RE_GLOBAL(const int32_t, 0x00546354) // = caps[5], points clamp
// "Lock back buffer failed.\n%s" / "Lock z buffer failed.\n%s" Stratosphere_FatalErrorBox formats of
// Comp_ComputeScreenBounds (component.cpp D6; contents in the image string run there).
// CFortressComponent destroy-callback table, [slot type idx * 4 + 0x00546738] CALL site
// 0x004402e3 (component.cpp D11; entry fn is thiscall ECX=comp, RET 0 no stack args).
#define g_aSensorDirectionWeights_5463d8 RE_GLOBAL(SensorDirectionWeightsTable, 0x005463d8)
#define g_aAlertThresholds_5464a0 ((int32_t *)(uintptr_t)0x005464a0u)   // const dropped D11 s161 (self-test writes entries)
#define g_nAlertThreshold2_5464a4      RE_GLOBAL(int32_t, 0x005464a4)        // MOV EAX 0x00431505 (alert types 2/3)
#define g_nSyncPriority_5464a8          RE_GLOBAL(int32_t, 0x005464a8)      // CMP [EDI+0x170] 0x0042e1bb
#define g_nCoreOverloadAlert_5464ac   RE_GLOBAL(int32_t, 0x005464ac)  // 5464xx alert
#define kStr_5464cc                      ((const char *)(uintptr_t)0x005464ccu)   // D11 auto-name (site src/game/fortress.cpp:1229)
#define kStr_5464f4                      ((const char *)(uintptr_t)0x005464f4u)   // D11 auto-name (site src/game/fortress.cpp:1254)
#define kStr_546520                      ((const char *)(uintptr_t)0x00546520u)   // D11 auto-name (site src/game/fortress.cpp:1337)
#define g_apComponentDestroyCallbacks_546738 ((ComponentDestroyCallbackFn *)(uintptr_t)0x00546738)
#define g_pDefaultAnimChannelTable_546768 ((const int32_t *)(uintptr_t)0x00546768) // 00440b5f MOV EAX,[EDX*4+0x546768]
#define kStr_546960                      ((const char *)(uintptr_t)0x00546960u)   // D11 auto-name (site src/game/fortress.cpp:13486)
#define kStr_54697c                      ((const char *)(uintptr_t)0x0054697cu)   // D11 auto-name (site src/game/fortress.cpp:12966)
#define g_szDestroyUnitFmt             ((const char *)(uintptr_t)0x00546a0c)            // "DESTROY UNIT %s pos %d,%d on fort %s index %d\n" (0043f785 PUSH)
#define kStrLockZBufferFailed       ((const char *)0x00546a3c)
#define kStrLockBackBufferFailed    ((const char *)0x00546a58)
// CFortressComponent fire-handler function table, MOVSX-indexed by
// CComponentDef.fireFnIndex (menu.cpp:679; the entry type FireFn_t is menu.cpp's own).
#define g_ComponentFireFnTable_546a88 ((void **)0x00546a88)
// Component behaviour tables (component.cpp D6; entry sizes as indexed in the slot
// initialisers; g_BehaviorInitTable is [slot type byte] of BehaviorInitFn*).
#define g_BehaviorInitTable_5477e8    ((void **)0x005477e8)
#define g_PresetDualSensor_547928     ((const uint8_t *)0x00547928)   // 28 B entries (0x0044a190)
#define g_PresetSingleSensor_548208   ((const uint8_t *)0x00548208)   // 12 B entries (0x0044a670)
#define g_PresetThreeAxis_548388      ((const uint8_t *)0x00548388)   // 3 B entries (0x0044aa40)
#define g_PresetTwoChToggle_548480    ((const uint8_t *)0x00548480)   // 2 B entries (0x0044ac80)
#define g_PresetPerimeter_548520      ((const uint8_t *)0x00548520)   // 40 B entries (0x0044b5b0)
#define g_PresetCyclicAct_548610      ((const uint8_t *)0x00548610)   // 16 B entries (0x0044c4b0)
#define g_PresetDualSeq_548640        ((const uint8_t *)0x00548640)   // 40 B entries (0x0044ce80)

// Nine sky-band colours, written 0.0f then filled by the horizon renderer 0x004d6a00
// (sky.h; three bands, stride 0x08 between R,G,B and 0x10 between bands).
#define g_FootprintHexData       ((const uint8_t *)(uintptr_t)0x00548679)
#define g_aFortHexMatDefs_5492a8        ((const FortressHexMatDef *)(uintptr_t)0x005492a8)
#define g_p_5493a8                       ((void *)(uintptr_t)0x005493a8u)   // D11 auto-name (site src/game/explore.cpp:2964)
#define g_p_5493f8                       ((void *)(uintptr_t)0x005493f8u)   // D11 auto-name (site src/game/explore.cpp:2968)
#define g_p_549448                       ((void *)(uintptr_t)0x00549448u)   // D11 auto-name (site src/game/explore.cpp:2972)
#define g_p_549498                       ((void *)(uintptr_t)0x00549498u)   // D11 auto-name (site src/game/explore.cpp:2976)
#define g_p_5494e8                       ((void *)(uintptr_t)0x005494e8u)   // D11 auto-name (site src/game/explore.cpp:2980)
#define g_SkyColorR_1           RE_GLOBAL(float, 0x0054953c)
#define g_SkyColorG_1           RE_GLOBAL(float, 0x00549540)
#define g_SkyColorB_1           RE_GLOBAL(float, 0x00549544)
#define g_SkyColorR_2           RE_GLOBAL(float, 0x0054954c)
#define g_SkyColorG_2           RE_GLOBAL(float, 0x00549550)
#define g_SkyColorB_2           RE_GLOBAL(float, 0x00549554)
#define g_SkyColorR_3           RE_GLOBAL(float, 0x0054955c)
#define g_SkyColorG_3           RE_GLOBAL(float, 0x00549560)
#define g_SkyColorB_3           RE_GLOBAL(float, 0x00549564)
// sprintf formats of the mission-name buffer (world load 0x004d6f80; contents Ghidra
// read_memory 0x0054a5f0 (48 B) this session):
#define g_TeamLightingTable         ((const uint32_t *)0x00549588)  // 17-dword rows, index = unitDef+0xec as MOVSX byte
#define g_ModelColors_549f78    ((const uint32_t *)(uintptr_t)0x00549f78)
#define g_apszColorNames_549fe8         ((const char **)0x00549fe8)
#define g_apszCameraSpeedNames_54a030   ((const char **)0x0054a030)
#define g_apszWaypointModeNames_54a040  ((const char **)0x0054a040)
#define g_p_54a050                       ((const int32_t *)(uintptr_t)0x0054a050u)   // D11 auto-name (site src/game/world_editor.cpp:1783)
#define g_p_54a068                       ((const int32_t *)(uintptr_t)0x0054a068u)   // D11 auto-name (site src/game/world_editor.cpp:1784)
#define g_p_54a080                       ((const int32_t *)(uintptr_t)0x0054a080u)   // D11 auto-name (site src/game/world_editor.cpp:1785)
#define g_anLayerIconBaseIndices_54a098 ((const int32_t *)0x0054a098)
#define g_p_54a0b0                       ((const int32_t *)(uintptr_t)0x0054a0b0u)   // D11 auto-name (site src/game/world_editor.cpp:1782)
#define kStr_54a0c8                      RE_GLOBAL(const char **, 0x0054a0c8)   // D11 auto-name (site src/game/world_editor.cpp:1406)
#define kStr_54a100                      ((const char **)(uintptr_t)0x0054a100u)   // D11 auto-name (site src/game/world_editor.cpp:1405)
#define kStrMulti_54a10c             ((const char *)0x0054a10c)  // "multi" (0x00511694)
#define kStrSingle_54a114            ((const char *)0x0054a114)  // "single" (0x00511678)
#define kStr_54a310                      ((const char *)(uintptr_t)0x0054a310u)   // D11 auto-name (site src/game/world_editor.cpp:1414)
#define kStr_54a318                      ((const char *)(uintptr_t)0x0054a318u)   // D11 auto-name (site src/game/world_editor.cpp:1409)
#define kStr_54a350                      ((const char *)(uintptr_t)0x0054a350u)   // D11 auto-name (site src/game/world_editor.cpp:2971)
#define kStr_54a364                      ((const char *)(uintptr_t)0x0054a364u)   // D11 auto-name (site src/game/world_editor.cpp:2967)
#define kStr_54a36c                      ((const char *)(uintptr_t)0x0054a36cu)   // D11 auto-name (site src/game/world_editor.cpp:2965)
#define kStr_54a384                      ((const char *)(uintptr_t)0x0054a384u)   // D11 auto-name (site src/game/world_editor.cpp:2962)
#define kStr_54a390                      ((const char *)(uintptr_t)0x0054a390u)   // D11 auto-name (site src/game/world_editor.cpp:2959)
#define kStr_54a39c                      ((const char *)(uintptr_t)0x0054a39cu)   // D11 auto-name (site src/game/world_editor.cpp:2940)
#define kStr_54a3e4                      ((const char *)(uintptr_t)0x0054a3e4u)   // D11 auto-name (site src/game/world_editor.cpp:2930)
#define kStr_54a3ec                      ((const char *)(uintptr_t)0x0054a3ecu)   // D11 auto-name (site src/game/world_editor.cpp:2870)
#define g_szFmtGrid_54a404              ((const char *)0x0054a404)
#define g_szFmtAngle_54a414             ((const char *)0x0054a414)
#define g_szFmtOffset_54a420            ((const char *)0x0054a420)
#define g_szFmtTotalLinkPoints_54a434   ((const char *)0x0054a434)
#define g_szTogether_54a44c             ((const char *)0x0054a44c)
#define g_szInPlace_54a458              ((const char *)0x0054a458)
#define g_szGround_54a464               ((const char *)0x0054a464)
#define g_szSeaLevel_54a46c             ((const char *)0x0054a46c)
#define g_szEditorTitle_54a474          ((const char *)0x0054a474)
#define g_szSelectModel_54a494          ((const char *)0x0054a494)
#define g_szSelectColor_54a4a4          ((const char *)0x0054a4a4)
#define k_FmtScaleZ    ((const char *)(uintptr_t)0x0054a4b4) // "ScaleZ %.4f"
#define k_FmtScaleY    ((const char *)(uintptr_t)0x0054a4c0) // "ScaleY %.4f"
#define k_FmtScaleX    ((const char *)(uintptr_t)0x0054a4cc) // "ScaleX %.2f"
#define k_FmtScaleXZ   ((const char *)(uintptr_t)0x0054a4d8) // "ScaleXZ %.2f"
#define k_FmtScaleXYZ1 ((const char *)(uintptr_t)0x0054a4e8) // "ScaleXYZ %.2f"
#define k_FmtRotateZ   ((const char *)(uintptr_t)0x0054a4f8)
#define k_FmtRotateY   ((const char *)(uintptr_t)0x0054a508)
#define k_FmtRotateX   ((const char *)(uintptr_t)0x0054a518)
#define k_FmtMoveY     ((const char *)(uintptr_t)0x0054a528)
#define k_FmtMoveXZ    ((const char *)(uintptr_t)0x0054a534) // "MoveXZ %.1f,%.1f"
#define k_FmtScale3    ((const char *)(uintptr_t)0x0054a548) // "Scale %.2f,%.2f,%.2f"
#define k_FmtRot3      ((const char *)(uintptr_t)0x0054a560)
#define k_FmtOffset3   ((const char *)(uintptr_t)0x0054a574)
#define k_FmtPos3      ((const char *)(uintptr_t)0x0054a58c)
#define k_FmtFloat     ((const char *)(uintptr_t)0x0054a5a0) // "%f"
#define k_ExtLay       ((const char *)(uintptr_t)0x0054a5a4) // ".lay" (writer)
#define k_PeditCpp     ((const char *)(uintptr_t)0x0054a5ac) // VFS_Open source-file tag
#define k_ExtLAY       ((const char *)(uintptr_t)0x0054a5d0) // ".LAY" (readers)
#define k_FmtPoint    ((const char *)(uintptr_t)0x0054a5d8) // "point%d"
#define k_FmtPMulti   ((const char *)(uintptr_t)0x0054a5e0) // "pmulti%d"
#define k_FmtPSingle  ((const char *)(uintptr_t)0x0054a5ec) // "psingle%d"
#define kStrFmtMission          ((const char *)0x0054a5f8)      // "mission%d"
#define kStrFmtMulti            ((const char *)0x0054a604)      // "multi%d"
#define kStrFmtSingle           ((const char *)0x0054a60c)      // "single%d"
#define k_BaseLayerName    ((const char *)(uintptr_t)0x0054a618) // "world"
#define kStr_54a620                      ((const char *)(uintptr_t)0x0054a620u)   // D11 auto-name (site src/game/world.cpp:1438)
#define kStr_54a628                      ((const char *)(uintptr_t)0x0054a628u)   // D11 auto-name (site src/game/world.cpp:1345)
#define kStr_54a660                      ((const char *)(uintptr_t)0x0054a660u)   // D11 auto-name (site src/game/world.cpp:1373)
#define kStr_54a6f8                      ((const char *)(uintptr_t)0x0054a6f8u)   // D11 auto-name (site src/game/world.cpp:27786)
#define kStr_54a710                      ((const char *)(uintptr_t)0x0054a710u)   // D11 auto-name (site src/game/world.cpp:1276)
#define kStr_54a718                      ((const char *)(uintptr_t)0x0054a718u)   // D11 auto-name (site src/game/world.cpp:1271)
#define kStr_54a724                      ((const char *)(uintptr_t)0x0054a724u)   // D11 auto-name (site src/game/world.cpp:1228)
#define kStr_54a748                      ((const char *)(uintptr_t)0x0054a748u)   // D11 auto-name (site src/game/world.cpp:1224)
#define kStr_54a74c                      ((const char *)(uintptr_t)0x0054a74cu)   // D11 auto-name (site src/game/world.cpp:1221)
#define kFmtPctD_54a758                            ((const char *)0x0054a758)   // "%d"
// FK_PackPoint (0x004e0150, fastkey.cpp): x = trunc((a + bias) * scale) packed to
// (x & 0xffff) | (y << 16). Ghidra read_memory 0x0054a790 this session:
// 0x0054a790 = 0.015625f (1/64), 0x0054a794 = 150000.0f (bias; world coords +/- 150000).
#define g_GroundQuadIndices  ((const uint16_t *)(uintptr_t)0x0054a770)
#define STR_GROUND_MASK_EXT     ((const char *)(uintptr_t)0x0054a77c)
#define STR_GROUND_MASK_DEFAULT ((const char *)(uintptr_t)0x0054a784)
#define g_fkPointScale_54a790     RE_GLOBAL(const float, 0x0054a790)
#define g_fkPointBias_54a794      RE_GLOBAL(const float, 0x0054a794)
// Projectile tick/archetype data (projectile.h D6; values and roles quoted there).
#define STR_TILEMAP_SOURCE ((const char *)(uintptr_t)0x0054a798)
#define g_ClipTab_54a7d0   ((const int32_t *)(uintptr_t)0x0054a7d0) // 3x3 side-class combination table
#define g_archTagIdx_54a84c   RE_GLOBAL(int32_t, 0x0054a84c)
#define g_archTagIdx_54a850   RE_GLOBAL(int32_t, 0x0054a850)
#define g_archTagIdx_54a854   RE_GLOBAL(int32_t, 0x0054a854)
#define PROJ_TICK_MS              ((const int32_t *)0x0054a8b8)  // ms offset of tick n within the frame
#define g_ExpireFlagMask          RE_GLOBAL(uint32_t, 0x0054aa10) // 0x02000000 in .data
#define PROJ_RAND_SCALE           ((const float *)0x0054aa58)    // 8 floats 0.80..1.15
#define PROJ_SKILL_DECOY          ((const int32_t *)0x0054aa78)  // decoy radius per gunner skill
// "Couldn't load image file %s.\n" - FatalErrorBox format after Image_Load fails
// (PUSH at 0x004ca158 in the 8-bit texture loader; contents Ghidra read_memory
// 0x00556aa0 2026-11-01).
#define g_pCursorTable_54ac08 ((SCursorTableEntry *)(uintptr_t)0x0054ac08)
#define g_p_54ac24                       ((int32_t *)(uintptr_t)0x0054ac24u)   // D11 auto-name (site src/game/projectile.cpp:4449)
#define g_CursorTableCount_54ad08 RE_GLOBAL(int32_t, 0x0054ad08)
#define g_abCursorAnimMarks_54ad10 ((const uint8_t *)(uintptr_t)0x0054ad10) // ".X" frame markers
#define g_BarWidth320_556638        ((const int32_t *)0x00556638) // {0,1,1,2,3,3,4,5,5,6,7,7,8} (Ghidra read 0x00556638: 13 ints, then 0.3f at +0x3c)
#define g_p_556670                       ((const void *)(uintptr_t)0x00556670u)   // D11 auto-name (site src/game/projectile.cpp:5259)
#define g_p_556730                       ((const void *)(uintptr_t)0x00556730u)   // D11 auto-name (site src/game/projectile.cpp:5260)
#define g_p_5567f0                       ((const void *)(uintptr_t)0x005567f0u)   // D11 auto-name (site src/game/projectile.cpp:5261)
#define g_p_5568b0                       ((const void *)(uintptr_t)0x005568b0u)   // D11 auto-name (site src/game/projectile.cpp:5262)
#define g_p_556970                       ((const void *)(uintptr_t)0x00556970u)   // D11 auto-name (site src/game/projectile.cpp:5259)
#define kStr_556a08                      ((const char *)(uintptr_t)0x00556a08u)   // D11 auto-name (site src/game/projectile.cpp:5313)
#define kStr_556a6c                      ((char *)(uintptr_t)0x00556a6cu)   // D11 auto-name (site src/game/explore.cpp:2976)
#define kStr_556a78                      ((char *)(uintptr_t)0x00556a78u)   // D11 auto-name (site src/game/explore.cpp:2972)
#define kStr_556a84                      ((char *)(uintptr_t)0x00556a84u)   // D11 auto-name (site src/game/explore.cpp:2964)
#define kStr_556a90                      ((char *)(uintptr_t)0x00556a90u)   // D11 auto-name (site src/game/explore.cpp:2968)
#define kStrCannotLockSurface_556a98 ((const char *)(uintptr_t)0x00556a98) // "Cannot Lock surface"
#define kStrCantLoadImageFmt    ((const char *)0x00556aac)
#define g_LineBatcherColors_556ae0 ((const uint32_t *)(uintptr_t)0x00556ae0)
#define kStr_556b00                      ((char *)(uintptr_t)0x00556b00u)   // D11 auto-name (site src/game/explore.cpp:2980)
#define g_unitStatLabelTable_556ff0   RE_GLOBAL(char *, 0x00556ff0)  // stat id -> caption (TECH LEVEL..ENERGY DEMAND; (&name)[id], 0x004faa2e)
#define kUnitStatFmtTable_557048                 ((const char **)0x00557048)   // 12x "%ld", pairs with g_unitStatLabelTable_556ff0 (0x004faa1b)
#define g_StatLineFmtTable_5570f8 ((const void *)(uintptr_t)0x005570f8)
#define g_unitStatOrder_557150        RE_GLOBAL(const uint8_t, 0x00557150) // 0xff-terminated stat id list (0x004faa0c)
#define g_WindSoundVolTable_557168 ((const uint32_t *)(uintptr_t)0x00557168)
#define g_p_5571a0                       ((const uint8_t *)(uintptr_t)0x005571a0u)   // D11 auto-name (site src/game/world.cpp:11079)
#define kStr_5573e8                      ((const char *)(uintptr_t)0x005573e8u)   // D11 auto-name (site src/game/world.cpp:9112)
#define kStr_557418                      ((const char *)(uintptr_t)0x00557418u)   // D11 auto-name (site src/game/world.cpp:9181)
#define kStr_557424                      ((const char *)(uintptr_t)0x00557424u)   // D11 auto-name (site src/game/world.cpp:9192)
#define kStr_55742c                      ((const char *)(uintptr_t)0x0055742cu)   // D11 auto-name (site src/game/world.cpp:9200)
#define kStr_5575a8                      ((const char *)(uintptr_t)0x005575a8u)   // D11 auto-name (site src/game/world.cpp:9045)
#define kStr_5575b4                      ((const char *)(uintptr_t)0x005575b4u)   // D11 auto-name (site src/game/world.cpp:9245)
#define kStr_5575c0                      ((const char *)(uintptr_t)0x005575c0u)   // D11 auto-name (site src/game/world.cpp:9235)
#define kStr_5575cc                      ((const char *)(uintptr_t)0x005575ccu)   // D11 auto-name (site src/game/world.cpp:9010)
#define s_FmtTps_005578c0       ((const char *)(uintptr_t)0x005578c0)  // "%%d Tps"
#define s_SPEED_005578c8        ((const char *)(uintptr_t)0x005578c8)  // "SPEED"
#define s_FmtDistKm_005578d0    ((const char *)(uintptr_t)0x005578d0) // "DISTANCE %4.1f Km"
#define s_OBJECTIVES_005578e4   ((const char *)(uintptr_t)0x005578e4) // "OBJECTIVES"
#define s_Three_005578f0        ((const char *)(uintptr_t)0x005578f0) // "3"
#define s_Two_005578f4          ((const char *)(uintptr_t)0x005578f4) // "2"
#define s_One_005578f8          ((const char *)(uintptr_t)0x005578f8) // "1"
#define s_FmtScore_005578fc     ((const char *)(uintptr_t)0x005578fc) // "%d/%d"
#define kStr_557904                      ((const char *)(uintptr_t)0x00557904u)   // D11 auto-name (site src/game/world.cpp:9732)
#define kStr_557910                      ((const char *)(uintptr_t)0x00557910u)   // D11 auto-name (site src/game/world.cpp:9723)
#define kStr_557928                      ((const char *)(uintptr_t)0x00557928u)   // D11 auto-name (site src/game/world.cpp:9706)
#define kStr_557938                      ((const char *)(uintptr_t)0x00557938u)   // D11 auto-name (site src/game/world.cpp:9701)
#define kStr_557944                      ((const char *)(uintptr_t)0x00557944u)   // D11 auto-name (site src/game/world.cpp:9686)
#define kStr_557950                      ((const char *)(uintptr_t)0x00557950u)   // D11 auto-name (site src/game/world.cpp:9635)
#define kStr_557964                      ((const char *)(uintptr_t)0x00557964u)   // D11 auto-name (site src/game/world.cpp:9628)
#define kStr_557978                      ((const char *)(uintptr_t)0x00557978u)   // D11 auto-name (site src/game/world.cpp:9423)
#define kStr_55798c                      ((const char *)(uintptr_t)0x0055798cu)   // D11 auto-name (site src/game/world.cpp:9418)
#define kStr_557998                      ((const char *)(uintptr_t)0x00557998u)   // D11 auto-name (site src/game/world.cpp:9310)
#define kStr_5579ac                      ((const char *)(uintptr_t)0x005579acu)   // D11 auto-name (site src/game/world.cpp:9284)
#define kStr_5579b8                      ((const char *)(uintptr_t)0x005579b8u)   // D11 auto-name (site src/game/world.cpp:9269)
#define kStr_5579cc                      ((const char *)(uintptr_t)0x005579ccu)   // D11 auto-name (site src/game/world.cpp:9267)
#define kStr_5579dc                      ((const char *)(uintptr_t)0x005579dcu)   // D11 auto-name (site src/game/world.cpp:9255)
#define kStr_5579ec                      ((const char *)(uintptr_t)0x005579ecu)   // D11 auto-name (site src/game/world.cpp:9223)
#define kStr_5579fc                      ((const char *)(uintptr_t)0x005579fcu)   // D11 auto-name (site src/game/world.cpp:9151)
#define kStr_557a04                      ((const char *)(uintptr_t)0x00557a04u)   // D11 auto-name (site src/game/world.cpp:9125)
#define kStr_557a10                      ((const char *)(uintptr_t)0x00557a10u)   // D11 auto-name (site src/game/world.cpp:9103)
#define kStr_557a14                      ((const char *)(uintptr_t)0x00557a14u)   // D11 auto-name (site src/game/world.cpp:9081)
#define kStr_557a1c                      ((const char *)(uintptr_t)0x00557a1cu)   // D11 auto-name (site src/game/world.cpp:9067)
#define kStr_557a28                      ((const char *)(uintptr_t)0x00557a28u)   // D11 auto-name (site src/game/world.cpp:9025)
#define s_TargetUnavailable_557a30 ((const char *)(uintptr_t)0x00557a30) // "TARGET UNAVAILABLE" (Ghidra read 00557a30)
#define kStrUnderscore_557a44   ((char *)0x00557a44)  // "_" (file-dialog label suffix, 0x00507c0a)
// Clip bound + the two 3x4 matrices the horizon splitter 0x004d70c0 projects with
// (view matrix columns continue at g_ViewMat_00558e08 below):
#define kStr_557a48                      ((char *)(uintptr_t)0x00557a48u)   // D11 auto-name (site src/game/world.cpp:11059)
#define kStr_557a64                      ((char *)(uintptr_t)0x00557a64u)   // D11 auto-name (site src/game/world.cpp:11056)
#define kStr_557a80                      ((const char *)(uintptr_t)0x00557a80u)   // D11 auto-name (site src/game/world.cpp:11041)
#define kStr_557aa4                      ((const char *)(uintptr_t)0x00557aa4u)   // D11 auto-name (site src/game/world.cpp:11035)
#define kStr_557ac8                      ((const char *)(uintptr_t)0x00557ac8u)   // D11 auto-name (site src/game/world.cpp:11041)
#define kStr_557af0                      ((const char *)(uintptr_t)0x00557af0u)   // D11 auto-name (site src/game/world.cpp:11035)
#define kStr_557b14                      ((const char *)(uintptr_t)0x00557b14u)   // D11 auto-name (site src/game/world.cpp:11041)
#define kStr_557b40                      ((const char *)(uintptr_t)0x00557b40u)   // D11 auto-name (site src/game/world.cpp:11035)
#define kStr_557b68                      ((const char *)(uintptr_t)0x00557b68u)   // D11 auto-name (site src/game/world.cpp:11040)
#define kStr_557b8c                      ((const char *)(uintptr_t)0x00557b8cu)   // D11 auto-name (site src/game/world.cpp:11034)
#define kStr_557bb0                      ((const char *)(uintptr_t)0x00557bb0u)   // D11 auto-name (site src/game/world.cpp:11040)
#define kStr_557bd0                      ((const char *)(uintptr_t)0x00557bd0u)   // D11 auto-name (site src/game/world.cpp:11034)
#define kStr_557bf0                      ((const char *)(uintptr_t)0x00557bf0u)   // D11 auto-name (site src/game/world.cpp:11040)
#define kStr_557c10                      ((const char *)(uintptr_t)0x00557c10u)   // D11 auto-name (site src/game/world.cpp:11034)
#define kStr_557c2c                      ((const char *)(uintptr_t)0x00557c2cu)   // D11 auto-name (site src/game/world.cpp:11039)
#define kStr_557c4c                      ((const char *)(uintptr_t)0x00557c4cu)   // D11 auto-name (site src/game/world.cpp:11033)
#define kStr_557c6c                      ((const char *)(uintptr_t)0x00557c6cu)   // D11 auto-name (site src/game/world.cpp:11039)
#define kStr_557c90                      ((const char *)(uintptr_t)0x00557c90u)   // D11 auto-name (site src/game/world.cpp:11033)
#define kStr_557cb4                      ((const char *)(uintptr_t)0x00557cb4u)   // D11 auto-name (site src/game/world.cpp:11039)
#define kStr_557cd4                      ((const char *)(uintptr_t)0x00557cd4u)   // D11 auto-name (site src/game/world.cpp:11033)
#define kStr_557cf4                      ((const char *)(uintptr_t)0x00557cf4u)   // D11 auto-name (site src/game/world.cpp:11038)
#define kStr_557d14                      ((const char *)(uintptr_t)0x00557d14u)   // D11 auto-name (site src/game/world.cpp:11032)
#define kStr_557d34                      ((const char *)(uintptr_t)0x00557d34u)   // D11 auto-name (site src/game/world.cpp:11038)
#define kStr_557d54                      ((const char *)(uintptr_t)0x00557d54u)   // D11 auto-name (site src/game/world.cpp:11032)
#define kStr_557d74                      ((const char *)(uintptr_t)0x00557d74u)   // D11 auto-name (site src/game/world.cpp:11038)
#define kStr_557d94                      ((const char *)(uintptr_t)0x00557d94u)   // D11 auto-name (site src/game/world.cpp:11032)
#define kStr_557db4                      ((const char *)(uintptr_t)0x00557db4u)   // D11 auto-name (site src/game/world.cpp:11037)
#define kStr_557dd8                      ((const char *)(uintptr_t)0x00557dd8u)   // D11 auto-name (site src/game/world.cpp:11031)
#define kStr_557dfc                      ((const char *)(uintptr_t)0x00557dfcu)   // D11 auto-name (site src/game/world.cpp:11037)
#define kStr_557e28                      ((const char *)(uintptr_t)0x00557e28u)   // D11 auto-name (site src/game/world.cpp:11031)
#define kStr_557e50                      ((const char *)(uintptr_t)0x00557e50u)   // D11 auto-name (site src/game/world.cpp:11037)
#define kStr_557e74                      ((const char *)(uintptr_t)0x00557e74u)   // D11 auto-name (site src/game/world.cpp:11031)
#define kStr_557e98                      ((const char *)(uintptr_t)0x00557e98u)   // D11 auto-name (site src/game/world.cpp:11036)
#define kStr_557ec0                      ((const char *)(uintptr_t)0x00557ec0u)   // D11 auto-name (site src/game/world.cpp:11030)
#define kStr_557ee8                      ((const char *)(uintptr_t)0x00557ee8u)   // D11 auto-name (site src/game/world.cpp:11036)
#define kStr_557f10                      ((const char *)(uintptr_t)0x00557f10u)   // D11 auto-name (site src/game/world.cpp:11030)
#define kStr_557f38                      ((char *)(uintptr_t)0x00557f38u)   // D11 auto-name (site src/game/world.cpp:10992)
#define kStr_557f5c                      ((char *)(uintptr_t)0x00557f5cu)   // D11 auto-name (site src/game/world.cpp:10991)
#define kStr_557f74                      ((char *)(uintptr_t)0x00557f74u)   // D11 auto-name (site src/game/world.cpp:10982)
#define kStr_557f98                      ((char *)(uintptr_t)0x00557f98u)   // D11 auto-name (site src/game/world.cpp:10981)
#define kStr_557fb4                      ((char *)(uintptr_t)0x00557fb4u)   // D11 auto-name (site src/game/world.cpp:10972)
#define kStr_557fdc                      ((char *)(uintptr_t)0x00557fdcu)   // D11 auto-name (site src/game/world.cpp:10971)
#define kStr_558000                      ((char *)(uintptr_t)0x00558000u)   // D11 auto-name (site src/game/world.cpp:10948)
#define kStr_558030                      ((const char *)(uintptr_t)0x00558030u)   // D11 auto-name (site src/game/world.cpp:10960)
#define kStr_558050                      ((char *)(uintptr_t)0x00558050u)   // D11 auto-name (site src/game/world.cpp:10939)
#define kStr_558080                      ((char *)(uintptr_t)0x00558080u)   // D11 auto-name (site src/game/world.cpp:10938)
#define kStr_5580a4                      ((char *)(uintptr_t)0x005580a4u)   // D11 auto-name (site src/game/world.cpp:10930)
#define kStr_5580c8                      ((char *)(uintptr_t)0x005580c8u)   // D11 auto-name (site src/game/world.cpp:10922)
#define kStr_5580e8                      ((char *)(uintptr_t)0x005580e8u)   // D11 auto-name (site src/game/world.cpp:10914)
#define kStr_558108                      ((char *)(uintptr_t)0x00558108u)   // D11 auto-name (site src/game/world.cpp:10906)
#define kStr_558134                      ((char *)(uintptr_t)0x00558134u)   // D11 auto-name (site src/game/world.cpp:10896)
#define kStr_558154                      ((char *)(uintptr_t)0x00558154u)   // D11 auto-name (site src/game/world.cpp:10895)
#define kStr_558174                      ((const char *)(uintptr_t)0x00558174u)   // D11 auto-name (site src/game/world.cpp:10877)
#define kStr_558208                      RE_GLOBAL(char *, 0x00558208)   // D11 auto-name (site src/game/world.cpp:12824)
#define kStr_55820c                      RE_GLOBAL(char *, 0x0055820c)   // D11 auto-name (site src/game/world.cpp:12823)
#define kStr_558210                      RE_GLOBAL(char *, 0x00558210)   // D11 auto-name (site src/game/world.cpp:12822)
#define kStr_558214                      RE_GLOBAL(char *, 0x00558214)   // D11 auto-name (site src/game/world.cpp:12825)
#define g_abUiBarColorMap_5582a0 ((const int8_t *)(uintptr_t)0x005582a0)
#define kStr_5582e4                      ((const char *)(uintptr_t)0x005582e4u)   // D11 auto-name (site src/game/world.cpp:13753)
#define kStr_558364                      ((const char *)(uintptr_t)0x00558364u)   // D11 auto-name (site src/game/world.cpp:11379)
#define kStr_558370                      ((const char *)(uintptr_t)0x00558370u)   // D11 auto-name (site src/game/world.cpp:12420)
#define kStr_55837c                      ((const char *)(uintptr_t)0x0055837cu)   // D11 auto-name (site src/game/world.cpp:12417)
#define kStr_55838c                      ((const char *)(uintptr_t)0x0055838cu)   // D11 auto-name (site src/game/world.cpp:12411)
#define kStr_55839c                      ((const char *)(uintptr_t)0x0055839cu)   // D11 auto-name (site src/game/world.cpp:12799)
#define kStr_5583b0                      ((const char *)(uintptr_t)0x005583b0u)   // D11 auto-name (site src/game/world.cpp:13759)
#define kStr_5583c0                      ((const char *)(uintptr_t)0x005583c0u)   // D11 auto-name (site src/game/world.cpp:13756)
#define kStr_5583d0                      ((const char *)(uintptr_t)0x005583d0u)   // D11 auto-name (site src/game/world.cpp:15590)
#define kStr_5583d8                      ((const char *)(uintptr_t)0x005583d8u)   // D11 auto-name (site src/game/world.cpp:14138)
#define kStr_5583e8                      ((const char *)(uintptr_t)0x005583e8u)   // D11 auto-name (site src/game/world.cpp:14137)
#define kStr_5583f8                      ((const char *)(uintptr_t)0x005583f8u)   // D11 auto-name (site src/game/world.cpp:14136)
#define kStr_558404                      ((const char *)(uintptr_t)0x00558404u)   // D11 auto-name (site src/game/world.cpp:14135)
#define kStr_558418                      ((const char *)(uintptr_t)0x00558418u)   // D11 auto-name (site src/game/world.cpp:14134)
#define kStr_558424                      ((const char *)(uintptr_t)0x00558424u)   // D11 auto-name (site src/game/world.cpp:14133)
#define kStr_558434                      ((const char *)(uintptr_t)0x00558434u)   // D11 auto-name (site src/game/world.cpp:14132)
#define kStr_558448                      ((const char *)(uintptr_t)0x00558448u)   // D11 auto-name (site src/game/world.cpp:14131)
#define kStr_55845c                      ((const char *)(uintptr_t)0x0055845cu)   // D11 auto-name (site src/game/world.cpp:14130)
#define kStr_558474                      ((const char *)(uintptr_t)0x00558474u)   // D11 auto-name (site src/game/world.cpp:14129)
#define kStr_558488                      ((const char *)(uintptr_t)0x00558488u)   // D11 auto-name (site src/game/world.cpp:14128)
#define kStr_558494                      ((const char *)(uintptr_t)0x00558494u)   // D11 auto-name (site src/game/world.cpp:14127)
#define kStr_5584a8                      ((const char *)(uintptr_t)0x005584a8u)   // D11 auto-name (site src/game/world.cpp:14126)
#define kStr_5584bc                      ((const char *)(uintptr_t)0x005584bcu)   // D11 auto-name (site src/game/world.cpp:14125)
#define kStr_5584d0                      ((const char *)(uintptr_t)0x005584d0u)   // D11 auto-name (site src/game/world.cpp:14124)
#define kStr_5584e4                      ((const char *)(uintptr_t)0x005584e4u)   // D11 auto-name (site src/game/world.cpp:14123)
#define kStr_5584f0                      ((const char *)(uintptr_t)0x005584f0u)   // D11 auto-name (site src/game/world.cpp:14122)
#define kStr_5584f8                      ((const char *)(uintptr_t)0x005584f8u)   // D11 auto-name (site src/game/world.cpp:14121)
#define kStr_558500                      ((const char *)(uintptr_t)0x00558500u)   // D11 auto-name (site src/game/world.cpp:14120)
#define kStr_558510                      ((const char *)(uintptr_t)0x00558510u)   // D11 auto-name (site src/game/world.cpp:14118)
#define kStr_558524                      ((const char *)(uintptr_t)0x00558524u)   // D11 auto-name (site src/game/world.cpp:14117)
#define kStr_558538                      ((const char *)(uintptr_t)0x00558538u)   // D11 auto-name (site src/game/world.cpp:14110)
#define kStr_558598                      ((const char *)(uintptr_t)0x00558598u)   // D11 auto-name (site src/game/world.cpp:15623)
#define kStrNull_5585a4      ((const char *)(uintptr_t)0x005585a4)  // "NULL" (0x004b14b6)
#define WORLD_TBL_558640   ((const uint8_t *)(uintptr_t)0x00558640)
#define kStr_55879c                      ((const char *)(uintptr_t)0x0055879cu)   // D11 auto-name (site src/game/world.cpp:15933)
#define kStr_5587c0                      ((const char *)(uintptr_t)0x005587c0u)   // D11 auto-name (site src/game/world.cpp:15930)
#define g_ClipBound_005587dc    RE_GLOBAL(float, 0x005587dc)
// "Attempted to access an invalid execute buffer pointer" (Ghidra read_memory
// 0x005588bc this session) - the Stratosphere_FatalErrorBox argument of the
// dwMagic != 0x12345678 checks in the terrain sub-mesh and normal-builder paths.
#define k_vpScaleTable_5587e0     ((const float *)(uintptr_t)0x005587e0) // float PAIRS per layoutIdx (read_memory 0x005587d4 this session: [0]=(1.0,1.0), [1]=(0.95,...))
#define kStrSetViewportFailed_558828 ((const char *)0x00558828)       // "SetViewport failed.\n%s" (read_memory 0x00558820)
#define kStrAddVpFailed_558840    ((const char *)0x00558840)            // "Add D3D viewport failed.\n%s" (read_memory 0x00558820)
#define g_558860                         RE_GLOBAL(const CMatrix4x4, 0x00558860)   // D11 auto-name (site src/game/world.cpp:16948)
#define k_f_5588b0                       RE_GLOBAL(const float, 0x005588b0)   // D11 auto-name (site src/game/world.cpp:17199)
#define k_f_5588b4                       RE_GLOBAL(const float, 0x005588b4)   // D11 auto-name (site src/game/world.cpp:17200)
#define k_f_5588b8                       RE_GLOBAL(const float, 0x005588b8)   // D11 auto-name (site src/game/world.cpp:17201)
#define kStrInvalidExecBufPtr   ((const char *)0x005588bc)
#define g_aTerrainOutcodeEdgeTab_558908    ((const int32_t *)(uintptr_t)0x00558908u)
#define g_LineClipFuncTable_558a50  ((const LineClipFn *)0x00558a50) // 9x9 region-pair clip fns (original, un-rebuilt)
#define g_LightDirX          RE_GLOBAL(float, 0x00558d00) // normalised in place at 004a0d3d/45/4b
#define g_LightDirY          RE_GLOBAL(float, 0x00558d04)
#define g_LightDirZ          RE_GLOBAL(float, 0x00558d08)
#define kStr_558d0c                      ((const char *)(uintptr_t)0x00558d0cu)   // D11 auto-name (site src/game/world.cpp:24288)
#define kStrSec_00558d30 ((const char *)(uintptr_t)0x00558d30)      // "sec"; PUSH at 0049f232/0049f50f
#define kStrFmtHexSec_00558d34 ((const char *)(uintptr_t)0x00558d34) // "%s%s%s.%s"; PUSH at 0049f819
#define kStr_558d40                      ((const char *)(uintptr_t)0x00558d40u)   // D11 auto-name (site src/game/world.cpp:27870)
#define kStr_558d48                      ((const char *)(uintptr_t)0x00558d48u)   // D11 auto-name (site src/game/world.cpp:27853)
#define kStr_558d54                      ((const char *)(uintptr_t)0x00558d54u)   // D11 auto-name (site src/game/world.cpp:27833)
#define kStr_558d5c                      ((const char *)(uintptr_t)0x00558d5cu)   // D11 auto-name (site src/game/world.cpp:27811)
#define kStr_558d64                      ((const char *)(uintptr_t)0x00558d64u)   // D11 auto-name (site src/game/world.cpp:27794)
#define kStr_558d6c                      ((const char *)(uintptr_t)0x00558d6cu)   // D11 auto-name (site src/game/world.cpp:27204)
#define kStr_558d70                      ((const char *)(uintptr_t)0x00558d70u)   // D11 auto-name (site src/game/world.cpp:27202)
#define kStr_558d74                      ((const char *)(uintptr_t)0x00558d74u)   // D11 auto-name (site src/game/world.cpp:27200)
#define kStr_558d78                      ((const char *)(uintptr_t)0x00558d78u)   // D11 auto-name (site src/game/world.cpp:26468)
#define kStr_558d9c                      ((const char *)(uintptr_t)0x00558d9cu)   // D11 auto-name (site src/game/world.cpp:27579)
#define g_pD3DMatrixData_558dc8  ((const void *)(uintptr_t)0x00558dc8)
#define g_ProjMat_00558dcc      RE_GLOBAL(float, 0x00558dcc)
#define g_ProjMat_00558dd4      RE_GLOBAL(float, 0x00558dd4)
#define g_ProjMat_00558ddc      RE_GLOBAL(float, 0x00558ddc)
#define g_ProjMat_00558de4      RE_GLOBAL(float, 0x00558de4)
#define g_ProjMat_00558de8      RE_GLOBAL(float, 0x00558de8)
#define g_ProjMat_00558dec      RE_GLOBAL(float, 0x00558dec)
#define g_ProjMat_00558df0      RE_GLOBAL(float, 0x00558df0)
#define g_ProjMat_00558df4      RE_GLOBAL(float, 0x00558df4)
#define g_ProjMat_00558dfc      RE_GLOBAL(float, 0x00558dfc)
#define g_ProjMat_00558e00      RE_GLOBAL(float, 0x00558e00)
#define g_ProjMat_00558e04      RE_GLOBAL(float, 0x00558e04)
// Camera basis columns used by the pan block of SoundSetChannelPos (0x00522592..):
// "right" = the three columns also taken in the final dot at 0x00522685/0x0052268d/
// 0x00522695, "fwd" = the interleaved set at 0x005225c0/0x005225c8/0x005225dc.
// sky.h already names these slots g_ViewMat_*; the body kept identical to sky.h's
// (plain `float`, written by the camera code) so a TU that sees both cannot clash.
// msound.cpp called them g_SoundCamRightX/FwdX/FwdY/RightZ/FwdZ.
#define g_ViewMat_00558e08      RE_GLOBAL(float, 0x00558e08)
#define g_ViewMat_00558e0c      RE_GLOBAL(float, 0x00558e0c)
#define g_ViewMat_00558e10      RE_GLOBAL(float, 0x00558e10)
#define g_SoundCamRightY        RE_GLOBAL(const float, 0x00558e18) // only msound names this slot
#define g_ViewMat_00558e20      RE_GLOBAL(float, 0x00558e20)
#define g_ViewMat_00558e28      RE_GLOBAL(float, 0x00558e28)
#define g_ViewMat_00558e2c      RE_GLOBAL(float, 0x00558e2c)
#define g_ViewMat_00558e30      RE_GLOBAL(float, 0x00558e30)
#define g_ViewMat_00558e38      RE_GLOBAL(float, 0x00558e38)
#define g_ViewMat_00558e3c      RE_GLOBAL(float, 0x00558e3c)
#define g_ViewMat_00558e40      RE_GLOBAL(float, 0x00558e40)
// Identity 4x4 (mathtypes.h D6; read_memory 1,0,0,0 / 0,1,0,0 / 0,0,1,0 / 0,0,0,1).
// explore.cpp's g_pD3DMatrixData_558e48 (its D task) views the same block as void *.
#define g_matIdentity_558e48    RE_GLOBAL(const CMatrix4x4, 0x00558e48)
// Group-selection action masks, WORD per action at [EBX*2+0x00558e80] (0x004e64f4;
// the image holds float data below the masks).
#define g_GroupSelectionMasks_558e80 (&RE_GLOBAL(int16_t, 0x00558e80))

// Mesh-detail flag byte (options.cpp:366 / menu.cpp:4971; MOV byte [0x558e88],1 at
// 0x4f43be/0x4f43f3/0x4f4407). screens.cpp names the same slot g_byte_558e88.
#define g_MeshDetailFlag_558e88 RE_GLOBAL(uint8_t, 0x00558e88)
#define g_dword_558e8c              RE_GLOBAL(int32_t, 0x00558e8c)   // = 4 written by the yard screen (float data below g_GroupSelectionMasks_558e80)
#define g_adwBitMask_558ef8 ((const uint32_t *)(uintptr_t)0x00558ef8u)
#define g_HexColorRemapTable        ((const int32_t *)0x00558f78)  // colour -> execute-buffer index (.rdata)
#define g_musicTrack_558fb8            RE_GLOBAL(int32_t, 0x00558fb8) // 1|2 (004a3fdc); explore.cpp:4296 aliases g_bSoundInitializedFlag
#define kStr_558fbc                      ((const char *)(uintptr_t)0x00558fbcu)   // D11 auto-name (site src/game/explore.cpp:2319)
#define kStr_558fe0                      ((const char *)(uintptr_t)0x00558fe0u)   // D11 auto-name (site src/game/explore.cpp:2429)
#define kStr_559004                      ((const char *)(uintptr_t)0x00559004u)   // D11 auto-name (site src/game/explore.cpp:2417)
#define kStr_559024                      ((const char *)(uintptr_t)0x00559024u)   // D11 auto-name (site src/game/explore.cpp:2401)
#define kStr_559044                      ((const char *)(uintptr_t)0x00559044u)   // D11 auto-name (site src/game/explore.cpp:2393)
#define kStr_559064                      ((const char *)(uintptr_t)0x00559064u)   // D11 auto-name (site src/game/explore.cpp:2385)
#define kStr_559084                      ((const char *)(uintptr_t)0x00559084u)   // D11 auto-name (site src/game/explore.cpp:2376)
#define kStr_5590d4                      ((const char *)(uintptr_t)0x005590d4u)   // D11 auto-name (site src/game/explore.cpp:2370)
#define kStr_559124                      ((const char *)(uintptr_t)0x00559124u)   // D11 auto-name (site src/game/explore.cpp:2364)
#define kStr_559174                      ((const char *)(uintptr_t)0x00559174u)   // D11 auto-name (site src/game/explore.cpp:2358)
#define kStr_5591d0                      ((const char *)(uintptr_t)0x005591d0u)   // D11 auto-name (site src/game/explore.cpp:2352)
#define kStr_559224                      ((const char *)(uintptr_t)0x00559224u)   // D11 auto-name (site src/game/explore.cpp:2343)
#define kStr_559270                      ((const char *)(uintptr_t)0x00559270u)   // D11 auto-name (site src/game/explore.cpp:2334)
#define kStr_55929c                      ((const char *)(uintptr_t)0x0055929cu)   // D11 auto-name (site src/game/explore.cpp:2322)
#define kStr_5592c0                      ((const char *)(uintptr_t)0x005592c0u)   // D11 auto-name (site src/game/explore.cpp:2314)
#define g_SoundDirList          ((const void *)0x005592e8)        // path list for File_ResolveAssetPath
#define g_SoundExtList          ((const void *)0x005592f8)
#define kStr_559314                      ((const char *)(uintptr_t)0x00559314u)   // D11 auto-name (site src/game/explore.cpp:4823)
#define g_StrWacSuffix          ((const char *)0x0055931c)        // strstr needle at 0x0051f371
// ".\data" / ".\rdata" directory strings (dialogs.cpp kDaveSearchPaths list
// {(const void *)0x00559d00, (const void *)0x00559cf8, 0}, stores 0x004fcb37-47;
// contents Ghidra read_memory 0x00559cf0 this session). Names kept from src/.
#define kStr_559350                      ((const char *)(uintptr_t)0x00559350u)   // D11 auto-name (site src/game/explore.cpp:4103)
#define kStr_55935c                      ((const char *)(uintptr_t)0x0055935cu)   // D11 auto-name (site src/game/explore.cpp:4102)
#define kStr_559368                      ((const char *)(uintptr_t)0x00559368u)   // D11 auto-name (site src/game/explore.cpp:4101)
#define kStr_559374                      ((const char *)(uintptr_t)0x00559374u)   // D11 auto-name (site src/game/explore.cpp:4100)
#define kStr_559380                      ((const char *)(uintptr_t)0x00559380u)   // D11 auto-name (site src/game/explore.cpp:4099)
#define kStr_55938c                      ((const char *)(uintptr_t)0x0055938cu)   // D11 auto-name (site src/game/explore.cpp:4097)
#define kStr_559398                      ((const char *)(uintptr_t)0x00559398u)   // D11 auto-name (site src/game/explore.cpp:4093)
#define kStr_5593a4                      ((const char *)(uintptr_t)0x005593a4u)   // D11 auto-name (site src/game/explore.cpp:4092)
#define kStr_5593b0                      ((const char *)(uintptr_t)0x005593b0u)   // D11 auto-name (site src/game/explore.cpp:4091)
#define kStr_5593bc                      ((const char *)(uintptr_t)0x005593bcu)   // D11 auto-name (site src/game/explore.cpp:4090)
#define kStr_5593c8                      ((const char *)(uintptr_t)0x005593c8u)   // D11 auto-name (site src/game/explore.cpp:4089)
#define kStr_5593d0                      ((const char *)(uintptr_t)0x005593d0u)   // D11 auto-name (site src/game/explore.cpp:4088)
#define kStr_5593dc                      ((const char *)(uintptr_t)0x005593dcu)   // D11 auto-name (site src/game/explore.cpp:4087)
#define kStr_5593e8                      ((const char *)(uintptr_t)0x005593e8u)   // D11 auto-name (site src/game/explore.cpp:4086)
#define kStr_5593f4                      ((const char *)(uintptr_t)0x005593f4u)   // D11 auto-name (site src/game/explore.cpp:4085)
#define kStr_559400                      ((const char *)(uintptr_t)0x00559400u)   // D11 auto-name (site src/game/explore.cpp:4084)
#define kStr_55940c                      ((const char *)(uintptr_t)0x0055940cu)   // D11 auto-name (site src/game/explore.cpp:4083)
#define kStr_559418                      ((const char *)(uintptr_t)0x00559418u)   // D11 auto-name (site src/game/explore.cpp:4082)
#define kStr_559424                      ((const char *)(uintptr_t)0x00559424u)   // D11 auto-name (site src/game/explore.cpp:4081)
#define kStr_559430                      ((const char *)(uintptr_t)0x00559430u)   // D11 auto-name (site src/game/explore.cpp:4080)
#define kStr_55943c                      ((const char *)(uintptr_t)0x0055943cu)   // D11 auto-name (site src/game/explore.cpp:4078)
#define kStr_559448                      ((const char *)(uintptr_t)0x00559448u)   // D11 auto-name (site src/game/explore.cpp:4077)
#define kStr_559454                      ((const char *)(uintptr_t)0x00559454u)   // D11 auto-name (site src/game/explore.cpp:4076)
#define kStr_559460                      ((const char *)(uintptr_t)0x00559460u)   // D11 auto-name (site src/game/explore.cpp:4075)
#define kStr_55946c                      ((const char *)(uintptr_t)0x0055946cu)   // D11 auto-name (site src/game/explore.cpp:4074)
#define kStr_559478                      ((const char *)(uintptr_t)0x00559478u)   // D11 auto-name (site src/game/explore.cpp:4071)
#define kStr_559484                      ((const char *)(uintptr_t)0x00559484u)   // D11 auto-name (site src/game/explore.cpp:4070)
#define kStr_559490                      ((const char *)(uintptr_t)0x00559490u)   // D11 auto-name (site src/game/explore.cpp:4068)
#define kStr_55949c                      ((const char *)(uintptr_t)0x0055949cu)   // D11 auto-name (site src/game/explore.cpp:4067)
#define kStr_5594a8                      ((const char *)(uintptr_t)0x005594a8u)   // D11 auto-name (site src/game/explore.cpp:4072)
#define kStr_5594b4                      ((const char *)(uintptr_t)0x005594b4u)   // D11 auto-name (site src/game/explore.cpp:4064)
#define kStr_5594c0                      ((const char *)(uintptr_t)0x005594c0u)   // D11 auto-name (site src/game/explore.cpp:4062)
#define kStr_5594cc                      ((const char *)(uintptr_t)0x005594ccu)   // D11 auto-name (site src/game/explore.cpp:4061)
#define kStr_5594d8                      ((const char *)(uintptr_t)0x005594d8u)   // D11 auto-name (site src/game/explore.cpp:4060)
#define kStr_5594e4                      ((const char *)(uintptr_t)0x005594e4u)   // D11 auto-name (site src/game/explore.cpp:4059)
#define kStr_5594f0                      ((const char *)(uintptr_t)0x005594f0u)   // D11 auto-name (site src/game/explore.cpp:4057)
#define kStr_5594fc                      ((const char *)(uintptr_t)0x005594fcu)   // D11 auto-name (site src/game/explore.cpp:4056)
#define kStr_559508                      ((const char *)(uintptr_t)0x00559508u)   // D11 auto-name (site src/game/explore.cpp:4055)
#define kStr_559514                      ((const char *)(uintptr_t)0x00559514u)   // D11 auto-name (site src/game/explore.cpp:4063)
#define kStr_559520                      ((const char *)(uintptr_t)0x00559520u)   // D11 auto-name (site src/game/explore.cpp:4053)
#define kStr_55952c                      ((const char *)(uintptr_t)0x0055952cu)   // D11 auto-name (site src/game/explore.cpp:4051)
#define kStr_559538                      ((const char *)(uintptr_t)0x00559538u)   // D11 auto-name (site src/game/explore.cpp:4050)
#define kStr_559544                      ((const char *)(uintptr_t)0x00559544u)   // D11 auto-name (site src/game/explore.cpp:4048)
#define kStr_559550                      ((const char *)(uintptr_t)0x00559550u)   // D11 auto-name (site src/game/explore.cpp:4047)
#define kStr_55955c                      ((const char *)(uintptr_t)0x0055955cu)   // D11 auto-name (site src/game/explore.cpp:4045)
#define kStr_559568                      ((const char *)(uintptr_t)0x00559568u)   // D11 auto-name (site src/game/explore.cpp:4044)
#define kStr_559574                      ((const char *)(uintptr_t)0x00559574u)   // D11 auto-name (site src/game/explore.cpp:4043)
#define kStr_559580                      ((const char *)(uintptr_t)0x00559580u)   // D11 auto-name (site src/game/explore.cpp:4040)
#define kStr_55958c                      ((const char *)(uintptr_t)0x0055958cu)   // D11 auto-name (site src/game/explore.cpp:4041)
#define kStr_559598                      ((const char *)(uintptr_t)0x00559598u)   // D11 auto-name (site src/game/explore.cpp:4009)
#define kStr_5595a0                      ((const char *)(uintptr_t)0x005595a0u)   // D11 auto-name (site src/game/explore.cpp:4008)
#define kStr_5595a8                      ((const char *)(uintptr_t)0x005595a8u)   // D11 auto-name (site src/game/explore.cpp:4007)
#define kStr_5595b0                      ((const char *)(uintptr_t)0x005595b0u)   // D11 auto-name (site src/game/explore.cpp:4006)
#define kStr_5595b8                      ((const char *)(uintptr_t)0x005595b8u)   // D11 auto-name (site src/game/explore.cpp:4005)
#define kStr_5595c0                      ((const char *)(uintptr_t)0x005595c0u)   // D11 auto-name (site src/game/explore.cpp:4004)
#define kStr_5595cc                      ((const char *)(uintptr_t)0x005595ccu)   // D11 auto-name (site src/game/explore.cpp:4003)
#define kStr_5595d8                      ((const char *)(uintptr_t)0x005595d8u)   // D11 auto-name (site src/game/explore.cpp:4002)
#define kStr_5595e4                      ((const char *)(uintptr_t)0x005595e4u)   // D11 auto-name (site src/game/explore.cpp:4001)
#define kStr_5595f0                      ((const char *)(uintptr_t)0x005595f0u)   // D11 auto-name (site src/game/explore.cpp:4000)
#define kStr_5595fc                      ((const char *)(uintptr_t)0x005595fcu)   // D11 auto-name (site src/game/explore.cpp:3999)
#define kStr_559608                      ((const char *)(uintptr_t)0x00559608u)   // D11 auto-name (site src/game/explore.cpp:3998)
#define kStr_559610                      ((const char *)(uintptr_t)0x00559610u)   // D11 auto-name (site src/game/explore.cpp:3997)
#define kStr_55961c                      ((const char *)(uintptr_t)0x0055961cu)   // D11 auto-name (site src/game/explore.cpp:3996)
#define kStr_559628                      ((const char *)(uintptr_t)0x00559628u)   // D11 auto-name (site src/game/explore.cpp:3995)
#define kStr_559634                      ((const char *)(uintptr_t)0x00559634u)   // D11 auto-name (site src/game/explore.cpp:3994)
#define kStr_55963c                      ((const char *)(uintptr_t)0x0055963cu)   // D11 auto-name (site src/game/explore.cpp:3993)
#define kStr_559644                      ((const char *)(uintptr_t)0x00559644u)   // D11 auto-name (site src/game/explore.cpp:3992)
#define kStr_55964c                      ((const char *)(uintptr_t)0x0055964cu)   // D11 auto-name (site src/game/explore.cpp:3991)
#define kStr_559654                      ((const char *)(uintptr_t)0x00559654u)   // D11 auto-name (site src/game/explore.cpp:3990)
#define kStr_559660                      ((const char *)(uintptr_t)0x00559660u)   // D11 auto-name (site src/game/explore.cpp:3989)
#define kStr_559668                      ((const char *)(uintptr_t)0x00559668u)   // D11 auto-name (site src/game/explore.cpp:3988)
#define kStr_559670                      ((const char *)(uintptr_t)0x00559670u)   // D11 auto-name (site src/game/explore.cpp:3987)
#define kStr_559678                      ((const char *)(uintptr_t)0x00559678u)   // D11 auto-name (site src/game/explore.cpp:3986)
#define kStr_559680                      ((const char *)(uintptr_t)0x00559680u)   // D11 auto-name (site src/game/explore.cpp:3985)
#define kStr_559688                      ((const char *)(uintptr_t)0x00559688u)   // D11 auto-name (site src/game/explore.cpp:3984)
#define kStr_559690                      ((const char *)(uintptr_t)0x00559690u)   // D11 auto-name (site src/game/explore.cpp:3983)
#define kStr_559698                      ((const char *)(uintptr_t)0x00559698u)   // D11 auto-name (site src/game/explore.cpp:3982)
#define kStr_5596a0                      ((const char *)(uintptr_t)0x005596a0u)   // D11 auto-name (site src/game/explore.cpp:3981)
#define kStr_5596a8                      ((const char *)(uintptr_t)0x005596a8u)   // D11 auto-name (site src/game/explore.cpp:3980)
#define kStr_5596b0                      ((const char *)(uintptr_t)0x005596b0u)   // D11 auto-name (site src/game/explore.cpp:3979)
#define kStr_5596bc                      ((const char *)(uintptr_t)0x005596bcu)   // D11 auto-name (site src/game/explore.cpp:3978)
#define kStr_5596c4                      ((const char *)(uintptr_t)0x005596c4u)   // D11 auto-name (site src/game/explore.cpp:3976)
#define kStr_5596cc                      ((const char *)(uintptr_t)0x005596ccu)   // D11 auto-name (site src/game/explore.cpp:3975)
#define kStr_5596d4                      ((const char *)(uintptr_t)0x005596d4u)   // D11 auto-name (site src/game/explore.cpp:3974)
#define kStr_5596dc                      ((const char *)(uintptr_t)0x005596dcu)   // D11 auto-name (site src/game/explore.cpp:3973)
#define kStr_5596e4                      ((const char *)(uintptr_t)0x005596e4u)   // D11 auto-name (site src/game/explore.cpp:3972)
#define kStr_5596ec                      ((const char *)(uintptr_t)0x005596ecu)   // D11 auto-name (site src/game/explore.cpp:3971)
#define kStr_5596f4                      ((const char *)(uintptr_t)0x005596f4u)   // D11 auto-name (site src/game/explore.cpp:3970)
#define kStr_5596fc                      ((const char *)(uintptr_t)0x005596fcu)   // D11 auto-name (site src/game/explore.cpp:3969)
#define kStr_559704                      ((const char *)(uintptr_t)0x00559704u)   // D11 auto-name (site src/game/explore.cpp:3968)
#define kStr_55970c                      ((const char *)(uintptr_t)0x0055970cu)   // D11 auto-name (site src/game/explore.cpp:3967)
#define kStr_559714                      ((const char *)(uintptr_t)0x00559714u)   // D11 auto-name (site src/game/explore.cpp:3965)
#define kStr_55971c                      ((const char *)(uintptr_t)0x0055971cu)   // D11 auto-name (site src/game/explore.cpp:3964)
#define kStr_559724                      ((const char *)(uintptr_t)0x00559724u)   // D11 auto-name (site src/game/explore.cpp:3963)
#define kStr_55972c                      ((const char *)(uintptr_t)0x0055972cu)   // D11 auto-name (site src/game/explore.cpp:3966)
#define kStr_559734                      ((const char *)(uintptr_t)0x00559734u)   // D11 auto-name (site src/game/explore.cpp:3962)
#define kStr_55973c                      ((const char *)(uintptr_t)0x0055973cu)   // D11 auto-name (site src/game/explore.cpp:3961)
#define kStr_559744                      ((const char *)(uintptr_t)0x00559744u)   // D11 auto-name (site src/game/explore.cpp:3960)
#define kStr_55974c                      ((const char *)(uintptr_t)0x0055974cu)   // D11 auto-name (site src/game/explore.cpp:3959)
#define kStr_559754                      ((const char *)(uintptr_t)0x00559754u)   // D11 auto-name (site src/game/explore.cpp:3958)
#define kStr_55975c                      ((const char *)(uintptr_t)0x0055975cu)   // D11 auto-name (site src/game/explore.cpp:3957)
#define kStr_559764                      ((const char *)(uintptr_t)0x00559764u)   // D11 auto-name (site src/game/explore.cpp:3956)
#define kStr_55976c                      ((const char *)(uintptr_t)0x0055976cu)   // D11 auto-name (site src/game/explore.cpp:3955)
#define kStr_559774                      ((const char *)(uintptr_t)0x00559774u)   // D11 auto-name (site src/game/explore.cpp:3954)
#define kStr_55977c                      ((const char *)(uintptr_t)0x0055977cu)   // D11 auto-name (site src/game/explore.cpp:3953)
#define kStr_559784                      ((const char *)(uintptr_t)0x00559784u)   // D11 auto-name (site src/game/explore.cpp:3952)
#define kStr_559790                      ((const char *)(uintptr_t)0x00559790u)   // D11 auto-name (site src/game/explore.cpp:3951)
#define kStr_55979c                      ((const char *)(uintptr_t)0x0055979cu)   // D11 auto-name (site src/game/explore.cpp:3950)
#define kStr_5597a4                      ((const char *)(uintptr_t)0x005597a4u)   // D11 auto-name (site src/game/explore.cpp:3949)
#define kStr_5597ac                      ((const char *)(uintptr_t)0x005597acu)   // D11 auto-name (site src/game/explore.cpp:3948)
#define kStr_5597b4                      ((const char *)(uintptr_t)0x005597b4u)   // D11 auto-name (site src/game/explore.cpp:3947)
#define kStr_5597bc                      ((const char *)(uintptr_t)0x005597bcu)   // D11 auto-name (site src/game/explore.cpp:3946)
#define kStr_5597c4                      ((const char *)(uintptr_t)0x005597c4u)   // D11 auto-name (site src/game/explore.cpp:3945)
#define kStr_5597cc                      ((const char *)(uintptr_t)0x005597ccu)   // D11 auto-name (site src/game/explore.cpp:3944)
#define kStr_5597d4                      ((const char *)(uintptr_t)0x005597d4u)   // D11 auto-name (site src/game/explore.cpp:3943)
#define kStr_5597dc                      ((const char *)(uintptr_t)0x005597dcu)   // D11 auto-name (site src/game/explore.cpp:3941)
#define kStr_5597e8                      ((const char *)(uintptr_t)0x005597e8u)   // D11 auto-name (site src/game/explore.cpp:3940)
#define kStr_5597f0                      ((const char *)(uintptr_t)0x005597f0u)   // D11 auto-name (site src/game/explore.cpp:3939)
#define kStr_5597f8                      ((const char *)(uintptr_t)0x005597f8u)   // D11 auto-name (site src/game/explore.cpp:3938)
#define kStr_559800                      ((const char *)(uintptr_t)0x00559800u)   // D11 auto-name (site src/game/explore.cpp:3937)
#define kStr_559808                      ((const char *)(uintptr_t)0x00559808u)   // D11 auto-name (site src/game/explore.cpp:3936)
#define kStr_559810                      ((const char *)(uintptr_t)0x00559810u)   // D11 auto-name (site src/game/explore.cpp:3935)
#define kStr_55981c                      ((const char *)(uintptr_t)0x0055981cu)   // D11 auto-name (site src/game/explore.cpp:3934)
#define kStr_559824                      ((const char *)(uintptr_t)0x00559824u)   // D11 auto-name (site src/game/explore.cpp:3933)
#define kStr_55982c                      ((const char *)(uintptr_t)0x0055982cu)   // D11 auto-name (site src/game/explore.cpp:3932)
#define kStr_559834                      ((const char *)(uintptr_t)0x00559834u)   // D11 auto-name (site src/game/explore.cpp:3930)
#define kStr_55983c                      ((const char *)(uintptr_t)0x0055983cu)   // D11 auto-name (site src/game/explore.cpp:3929)
#define kStr_559844                      ((const char *)(uintptr_t)0x00559844u)   // D11 auto-name (site src/game/explore.cpp:3928)
#define kStr_55984c                      ((const char *)(uintptr_t)0x0055984cu)   // D11 auto-name (site src/game/explore.cpp:3927)
#define kStr_559854                      ((const char *)(uintptr_t)0x00559854u)   // D11 auto-name (site src/game/explore.cpp:3926)
#define kStr_55985c                      ((const char *)(uintptr_t)0x0055985cu)   // D11 auto-name (site src/game/explore.cpp:3925)
#define kStr_559864                      ((const char *)(uintptr_t)0x00559864u)   // D11 auto-name (site src/game/explore.cpp:3924)
#define kStr_55986c                      ((const char *)(uintptr_t)0x0055986cu)   // D11 auto-name (site src/game/explore.cpp:3923)
#define kStr_559874                      ((const char *)(uintptr_t)0x00559874u)   // D11 auto-name (site src/game/explore.cpp:3931)
#define kStr_55987c                      ((const char *)(uintptr_t)0x0055987cu)   // D11 auto-name (site src/game/explore.cpp:3922)
#define kStr_559884                      ((const char *)(uintptr_t)0x00559884u)   // D11 auto-name (site src/game/explore.cpp:3921)
#define kStr_55988c                      ((const char *)(uintptr_t)0x0055988cu)   // D11 auto-name (site src/game/explore.cpp:3920)
#define kStr_559894                      ((const char *)(uintptr_t)0x00559894u)   // D11 auto-name (site src/game/explore.cpp:3919)
#define kStr_55989c                      ((const char *)(uintptr_t)0x0055989cu)   // D11 auto-name (site src/game/explore.cpp:3917)
#define kStr_5598a4                      ((const char *)(uintptr_t)0x005598a4u)   // D11 auto-name (site src/game/explore.cpp:3915)
#define kStr_5598b0                      ((const char *)(uintptr_t)0x005598b0u)   // D11 auto-name (site src/game/explore.cpp:3914)
#define kStr_5598bc                      ((const char *)(uintptr_t)0x005598bcu)   // D11 auto-name (site src/game/explore.cpp:3913)
#define kStr_5598c8                      ((const char *)(uintptr_t)0x005598c8u)   // D11 auto-name (site src/game/explore.cpp:3912)
#define kStr_5598d0                      ((const char *)(uintptr_t)0x005598d0u)   // D11 auto-name (site src/game/explore.cpp:3911)
#define kStr_5598d8                      ((const char *)(uintptr_t)0x005598d8u)   // D11 auto-name (site src/game/explore.cpp:3910)
#define kStr_5598e4                      ((const char *)(uintptr_t)0x005598e4u)   // D11 auto-name (site src/game/explore.cpp:3909)
#define kStr_5598ec                      ((const char *)(uintptr_t)0x005598ecu)   // D11 auto-name (site src/game/explore.cpp:3916)
#define kStr_5598f8                      ((const char *)(uintptr_t)0x005598f8u)   // D11 auto-name (site src/game/explore.cpp:3908)
#define kStr_559900                      ((const char *)(uintptr_t)0x00559900u)   // D11 auto-name (site src/game/explore.cpp:3907)
#define kStr_559908                      ((const char *)(uintptr_t)0x00559908u)   // D11 auto-name (site src/game/explore.cpp:3906)
#define kStr_559910                      ((const char *)(uintptr_t)0x00559910u)   // D11 auto-name (site src/game/explore.cpp:3905)
#define kStr_55991c                      ((const char *)(uintptr_t)0x0055991cu)   // D11 auto-name (site src/game/explore.cpp:3904)
#define kStr_559924                      ((const char *)(uintptr_t)0x00559924u)   // D11 auto-name (site src/game/explore.cpp:3903)
#define kStr_55992c                      ((const char *)(uintptr_t)0x0055992cu)   // D11 auto-name (site src/game/explore.cpp:3902)
#define kStr_559934                      ((const char *)(uintptr_t)0x00559934u)   // D11 auto-name (site src/game/explore.cpp:3901)
#define kStr_55993c                      ((const char *)(uintptr_t)0x0055993cu)   // D11 auto-name (site src/game/explore.cpp:3900)
#define kStr_559944                      ((const char *)(uintptr_t)0x00559944u)   // D11 auto-name (site src/game/explore.cpp:3899)
#define kStr_55994c                      ((const char *)(uintptr_t)0x0055994cu)   // D11 auto-name (site src/game/explore.cpp:3898)
#define kStr_559954                      ((const char *)(uintptr_t)0x00559954u)   // D11 auto-name (site src/game/explore.cpp:3897)
#define kStr_55995c                      ((const char *)(uintptr_t)0x0055995cu)   // D11 auto-name (site src/game/explore.cpp:3896)
#define kStr_559964                      ((const char *)(uintptr_t)0x00559964u)   // D11 auto-name (site src/game/explore.cpp:3895)
#define kStr_55996c                      ((const char *)(uintptr_t)0x0055996cu)   // D11 auto-name (site src/game/explore.cpp:3894)
#define kStr_559974                      ((const char *)(uintptr_t)0x00559974u)   // D11 auto-name (site src/game/explore.cpp:3893)
#define kStr_559980                      ((const char *)(uintptr_t)0x00559980u)   // D11 auto-name (site src/game/explore.cpp:3892)
#define kStr_559988                      ((const char *)(uintptr_t)0x00559988u)   // D11 auto-name (site src/game/explore.cpp:3891)
#define kStr_559990                      ((const char *)(uintptr_t)0x00559990u)   // D11 auto-name (site src/game/explore.cpp:3890)
#define kStr_559998                      ((const char *)(uintptr_t)0x00559998u)   // D11 auto-name (site src/game/explore.cpp:3889)
#define kStr_5599a0                      ((const char *)(uintptr_t)0x005599a0u)   // D11 auto-name (site src/game/explore.cpp:3888)
#define kStr_5599a8                      ((const char *)(uintptr_t)0x005599a8u)   // D11 auto-name (site src/game/explore.cpp:3887)
#define kStr_5599b0                      ((const char *)(uintptr_t)0x005599b0u)   // D11 auto-name (site src/game/explore.cpp:3886)
#define kStr_5599b8                      ((const char *)(uintptr_t)0x005599b8u)   // D11 auto-name (site src/game/explore.cpp:3885)
#define kStr_5599c0                      ((const char *)(uintptr_t)0x005599c0u)   // D11 auto-name (site src/game/explore.cpp:3884)
#define kStr_5599c8                      ((const char *)(uintptr_t)0x005599c8u)   // D11 auto-name (site src/game/explore.cpp:2960)
#define kStr_5599ec                      ((const char *)(uintptr_t)0x005599ecu)   // D11 auto-name (site src/game/explore.cpp:2977)
#define kStr_559a18                      ((const char *)(uintptr_t)0x00559a18u)   // D11 auto-name (site src/game/explore.cpp:2973)
#define kStr_559a44                      ((const char *)(uintptr_t)0x00559a44u)   // D11 auto-name (site src/game/explore.cpp:2969)
#define kStr_559a6c                      ((const char *)(uintptr_t)0x00559a6cu)   // D11 auto-name (site src/game/explore.cpp:2965)
#define kStr_559a98                      ((const char *)(uintptr_t)0x00559a98u)   // D11 auto-name (site src/game/explore.cpp:5002)
#define kStr_559aac                      ((const char *)(uintptr_t)0x00559aacu)   // D11 auto-name (site src/game/explore.cpp:5001)
#define kStr_559ac0                      ((const char *)(uintptr_t)0x00559ac0u)   // D11 auto-name (site src/game/explore.cpp:4997)
#define kStr_559ad4                      ((const char *)(uintptr_t)0x00559ad4u)   // D11 auto-name (site src/game/explore.cpp:4996)
#define kStr_559ae8                      ((const char *)(uintptr_t)0x00559ae8u)   // D11 auto-name (site src/game/explore.cpp:4995)
#define kStr_559afc                      ((const char *)(uintptr_t)0x00559afcu)   // D11 auto-name (site src/game/explore.cpp:4994)
#define kStr_559b10                      ((const char *)(uintptr_t)0x00559b10u)   // D11 auto-name (site src/game/explore.cpp:5036)
#define kStr_559b20                      ((const char *)(uintptr_t)0x00559b20u)   // D11 auto-name (site src/game/explore.cpp:5035)
#define kStr_559b30                      ((const char *)(uintptr_t)0x00559b30u)   // D11 auto-name (site src/game/explore.cpp:4991)
#define kStr_559b44                      ((const char *)(uintptr_t)0x00559b44u)   // D11 auto-name (site src/game/explore.cpp:4992)
#define kStr_559b58                      ((const char *)(uintptr_t)0x00559b58u)   // D11 auto-name (site src/game/explore.cpp:5006)
#define kStr_559b68                      ((const char *)(uintptr_t)0x00559b68u)   // D11 auto-name (site src/game/explore.cpp:5005)
#define kStr_559b78                      ((const char *)(uintptr_t)0x00559b78u)   // D11 auto-name (site src/game/explore.cpp:4990)
#define kStr_559b8c                      ((const char *)(uintptr_t)0x00559b8cu)   // D11 auto-name (site src/game/explore.cpp:4989)
#define kStr_559ba0                      ((const char *)(uintptr_t)0x00559ba0u)   // D11 auto-name (site src/game/explore.cpp:4835)
#define kStr_559cc4                      ((const char *)(uintptr_t)0x00559cc4u)   // D11 auto-name (site src/game/explore.cpp:4826)
#define kStr_559cc8                      ((const char *)(uintptr_t)0x00559cc8u)   // D11 auto-name (site src/game/explore.cpp:4822)
#define kStr_559ce4                      ((const char *)(uintptr_t)0x00559ce4u)   // D11 auto-name (site src/game/explore.cpp:4800)
#define ADDR_DIR1_559cf8        ((const char *)0x00559cf8)        // ".\\data"
#define ADDR_DIR0_559d00        ((const char *)0x00559d00)        // ".\\rdata"
// String constants read out of the image with Ghidra (modelmgr chunk-2 session): 0x00566a5c =
// "C:\strat\strat\jsource\Modelmgr.cpp" (the VFS source-path tag the original pushes at
// both Open sites), 0x00566a80 = "%s%s.p%s" and 0x00566a8c = "%s%s.m%s" (BuildCacheName
// formats, read_memory @0x00566a80).
// Startup-.data NULL-terminated component behaviour-tick callback table: chunk 5
// walks it to find an index (MOV EAX,[0x00566448], 0x004c272a; loop 0x004c2731-46),
// chunk 6 indexes it directly ([idx*4+0x00566448], 0x004c2ee8-f0).
#define kStr_559d08                      ((const char *)(uintptr_t)0x00559d08u)   // D11 auto-name (site src/game/explore.cpp:3049)
#define kStr_559d30                      ((const char *)(uintptr_t)0x00559d30u)   // D11 auto-name (site src/game/explore.cpp:3044)
#define kStr_559d58                      ((const char *)(uintptr_t)0x00559d58u)   // D11 auto-name (site src/game/explore.cpp:3040)
#define kStr_559d80                      ((const char *)(uintptr_t)0x00559d80u)   // D11 auto-name (site src/game/explore.cpp:3036)
#define k_f_55ddc8                       ((const float *)(uintptr_t)0x0055ddc8u)   // D11 auto-name (site src/game/explore.cpp:3503)
#define g_pFootprintRotationMask_565de0 ((int8_t *)(uintptr_t)0x00565de0)
#define g_abOpcodeLengths_565e00 ((const int8_t *)(uintptr_t)0x00565e00)
#define g_bOpcode5Length_565e05  RE_GLOBAL(const int8_t, 0x00565e05) // table entry of 5
#define g_adwSpawnTable_565e98   ((const uint32_t *)(uintptr_t)0x00565e98)
#define g_awSoundCueTable_565eb0 ((const uint16_t *)(uintptr_t)0x00565eb0)
#define kTutorialCursorBtnIdx_566078 ((const int16_t *)(uintptr_t)0x00566078)
#define g_afTargetPriority_5660d0   ((const float *)(uintptr_t)0x005660d0)
#define kStrSetPlayerPin_5661d0 ((const char *)(uintptr_t)0x005661d0) // "Set player number to %d, PIN %d\n"
#define kStrObjective3_5661f4   ((const char *)(uintptr_t)0x005661f4) // "Objective 3"
#define kStrObjective2_566200   ((const char *)(uintptr_t)0x00566200) // "Objective 2"
#define kStrObjective1_56620c   ((const char *)(uintptr_t)0x0056620c) // "Objective 1"
#define kStrButtonFmt_566218    ((const char *)(uintptr_t)0x00566218) // "Button %d"
#define kFmtStr4Float_566224 ((const char *)(uintptr_t)0x00566224) // "%s %.2f,%.2f,%.2f,%.2f"
#define kFmtStr3Float_56623c ((const char *)(uintptr_t)0x0056623c)
#define kFmtStr2Float_566250 ((const char *)(uintptr_t)0x00566250)
#define kFmtStr1Float_566260 ((const char *)(uintptr_t)0x00566260)
#define kFmtFloat_566268     ((const char *)(uintptr_t)0x00566268) // "%.2f"
#define kStrConsoleDashes_566270  ((const char *)(uintptr_t)0x00566270)  // "----------------"
#define kStrErrMissionData_566284   ((const char *)(uintptr_t)0x00566284)
#define kStrErrMissionVer_5662b0    ((const char *)(uintptr_t)0x005662b0)
#define kStrErrMissionHdr_5662f4    ((const char *)(uintptr_t)0x005662f4)
#define kStrErrNoMissionFile_56632c ((const char *)(uintptr_t)0x0056632c)
#define kStrMissionBinExt_56635c  ((const char *)(uintptr_t)0x0056635c)  // ".bin"
#define kStrMissionCpp_566364     ((const char *)(uintptr_t)0x00566364)
#define kStrErrAiVer_566388        ((const char *)(uintptr_t)0x00566388)
#define kStrErrAiHdr_5663c8        ((const char *)(uintptr_t)0x005663c8)
#define kStrErrNoAiFile_5663f8     ((const char *)(uintptr_t)0x005663f8)
#define kStrAiFortDir_566424       ((const char *)(uintptr_t)0x00566424)
#define g_BehaviorTickCbTable_566448 ((void **)(uintptr_t)0x00566448)
// Source-tag string "C:\strat\strat\asource\savegame.cpp" (contents Ghidra
// read_memory 0x00566654, 2026-11-03) passed to VFS_Open at 0x004c446b.
#define g_szSavegameSrcPath_566654 ((const char *)0x00566654)
// "fortai" (Ghidra read_memory 0x00566678: the AI-script name the world loader passes to
// Mission_LoadAIScriptFile after the mission script) and "Error in execute buffer"
// (Ghidra read_memory 0x005666bc; PUSH at 0x004c82be before Stratosphere_FatalErrorBox, renderqueue).
#define kStrFortai              ((const char *)0x00566678)
#define kStrCffSlot3_566680            ((const char *)0x00566680)  // "CFD\\CFF3"
#define kStrCffSlot2_56668c            ((const char *)0x0056668c)  // "CFD\\CFF2"
#define kStrCffSlot1_566698            ((const char *)0x00566698)  // "CFD\\CFF1"
#define kStrCffSlot0_5666a4            ((const char *)0x005666a4)  // "CFD\\CFF0"
#define kStrErrorInExecuteBuffer ((const char *)0x005666bc)
// Error strings of the external 8-bit texture asset loader 0x004ca100 (contents Ghidra
// read_memory 0x005666f0, 384 B, 2026-11-01; each is PUSHed to Stratosphere_FatalErrorBox
// 0x00425cb0 in the unit_texture3.cpp failure tails; the %s forms take the 0x00422d60
// error-message string).
#define kStrGetTexHandleFailedFmt   ((const char *)0x005666f4) // "Get texture object handle failed. %s" (0x004cacf5)
#define kStrOutOfVideoMemory        ((const char *)0x0056671c) // "Out of video memory.\n" (0x004cacdb)
#define kStrNoSurfDescription       ((const char *)0x00566734) // "Couldn't get surface description" (0x004cacc1)
#define kStrNoHwTextureLoad         ((const char *)0x00566758) // "Couldn't load texture for the hardware\n" (0x004caca7)
#define kStrQISurfFailedFmt         ((const char *)0x00566780) // "QueryInterface surface failed. %s" (0x004cab97)
#define kStrCreateTexObjFailedFmt   ((const char *)0x005667a4) // "Create texture object failed. %s" (0x004ca9f4/0x004cac0c)
#define kStrSetPaletteFailedFmt     ((const char *)0x005667c8) // "Set Palette failed. %s" (0x004ca93f)
#define kStrCreatePaletteFailedFmt  ((const char *)0x005667e0) // "Create Palette failed. %s" (0x004ca8b3)
#define kStrLockSurfFailedFmt       ((const char *)0x005667fc) // "Lock surface failed. %s" (0x004ca808)
#define kStrCreateSurfFailedFmt     ((const char *)0x00566814) // "Create surface failed. %s" (0x004ca734/0x004cab0d)
#define kStrOutOfMemory             ((const char *)0x00566830) // "Out of memory.\n" (0x004ca20e/0x004ca22b)
#define kStrErrNoPalette8Bit        ((const char *)0x00566840) // "Error: No palette, can't load 8 bit textures." (0x004ca123)
#define g_Str_DefaultWhiteMatName  ((const char *)0x0056687c) // PREP (0x004cbfc? sites)
#define g_ModelmgrSrcPath       ((const char *)0x00566a5c)
#define g_CacheFmtP             ((const char *)0x00566a80)
#define g_CacheFmtM             ((const char *)0x00566a8c)
// Fog distances written by GameOptions_ApplyToEngineGlobals (options.cpp PUSH
// [0x566d0c]/[0x566d10] at 0x4f4461/0x4f445c before each 0x4d4e30 call).
#define g_uLODPresetLowMul      RE_GLOBAL(uint32_t, 0x00566aa4)    // LOD threshold preset multipliers (004d029f..)
#define g_uLODPresetMedMul      RE_GLOBAL(uint32_t, 0x00566aa8)
#define g_aLODBaseThresholds    ((const void *)(uintptr_t)0x00566ab0) // base threshold table (arg to 0x004d4720)
#define g_aLODRemapTable        ((const int32_t *)(uintptr_t)0x00566ad4) // [numLODs*3 + lod] LOD remap (004d0ab0 area)
#define g_UnitMatrix_566b28 ((const float *)(uintptr_t)0x00566b28) // 16 dwords, copied as m1/m2 start
#define g_EulerTrans ((float *)(uintptr_t)0x00566b78)
#define g_EulerX  ((float *)(uintptr_t)0x00566bb8)
#define g_EulerY  ((float *)(uintptr_t)0x00566bf8)
#define g_EulerZ  ((float *)(uintptr_t)0x00566c38)
#define g_EulerScale ((float *)(uintptr_t)0x00566c78) // diag scale for the scaled Euler_* builders
#define g_EulerXY ((float *)(uintptr_t)0x00566cb8)
#define g_FogStart_00566d0c     RE_GLOBAL(float, 0x00566d0c)
#define g_FogEnd_00566d10       RE_GLOBAL(float, 0x00566d10)
#define g_nFogMode_566d14       RE_GLOBAL(int32_t, 0x00566d14) // scriptvm.cpp:2582
#define g_FogMode_00566d18      RE_GLOBAL(int32_t, 0x00566d18)      // ==2 selects the fog BltFx (0x004d70c0)
// Key-bind tables of the options menu (menu.cpp M036; KeyNameEntry type is menu.cpp's):
#define g_ModelLoadExtList_566ed0        ((const void *)(uintptr_t)0x00566ed0) // 2-entry + NULL ext list for File_ResolveAssetPath (Ghidra read_memory 0x00566ec0: 0x00567894, 0x00566960, 0)
#define g_KeySlotToMapIdx_56bbce    ((const uint8_t *)0x56bbce)   // widget slot -> map index

#define g_szFastMouseSyncAcquire  RE_GLOBAL(const char, 0x0056bbec)  // "FastMouseSyncAcquire" (cursor.cpp:110 RegisterWindowMessageA, D5)

#define g_singleStepSim_56bc24         RE_GLOBAL(int32_t, 0x0056bc24) // 0 -> force 1 tick (004a3f5e/004a4342)
#define g_KeyMapIdxList_56bc28      ((const uint8_t *)0x56bc28)   // zero-terminated map-index list (27)

#define g_KeyNames_56bc4c           ((const KeyNameEntry *)0x56bc4c)
#define kStrBack_56c64c                            ((const char *)0x0056c64c)   // "Back"

// Option/main-menu strings (contents read with Ghidra read_memory 0x0056c640 and
// 0x0056c940, 2026-10-31, this session):
#define kStrWinss_56c66c            ((const char *)0x0056c66c)    // "winss" (CRT_unlink 0x4f52e7; mp spawn name 0x4e4c80)

#define kStrExtSav_56c674           ((const char *)0x0056c674)    // "sav" (OpenNewFileDialog ext)

#define kStrForExt_56c678           ((const char *)0x0056c678)    // "for" (OpenNewFileDialog ext)

#define g_HoverLastId_56c69c        RE_GLOBAL(int32_t, 0x0056c69c) // last hovered item id (image init ff ff ff ff)

#define kStrAcceptKeys_56c6a0       ((const char *)0x0056c6a0)    // "Accept Keys"

#define kStrRestoreDefaultKeys_56c6ac ((const char *)0x0056c6ac)  // "Restore Default Keys"

#define kStrConfigName_56c6c4       ((const char *)0x0056c6c4)    // "CONFIGNAME" (widget label)

#define g_szPressDesiredKey_56c6fc  ((const char *)0x0056c6fc)    // "Press desired key"

#define g_StrFillText56c71c         ((char *)0x0056c71c)          // "Cant SurfaceFill text surface in grid device"

#define g_StrClearBottom56c74c      ((char *)0x0056c74c)          // "Cannot clear Grid Surface bottom edge to black"

#define g_StrClearTop56c77c         ((char *)0x0056c77c)          // "Cannot clear Grid Surface top edge to black"

#define g_StrClearRight56c7a8       ((char *)0x0056c7a8)          // "Cannot clear Grid Surface right edge to black"

#define g_StrClearLeft56c7d8        ((char *)0x0056c7d8)          // "Cannot clear Grid Surface left edge to black"

#define g_StrClearFull56c808        ((char *)0x0056c808)          // "Cannot clear Grid Surface to FillColor"

#define kStrRandomHurricane_56c950  ((const char *)0x0056c950)    // "Random Hurricane" (special fort classId 5)

#define kStrRandomNimbus_56c964     ((const char *)0x0056c964)    // "Random Nimbus" (classId 4)

#define kStrRandomCumulus_56c974    ((const char *)0x0056c974)    // "Random Cumulus" (classId 3)

#define kStrRandomAtmus_56c984      ((const char *)0x0056c984)    // "Random Atmus" (classId 2)

#define kStrRandomIonus_56c994      ((const char *)0x0056c994)    // "Random Ionus" (classId 1)

#define kStrMysteryShip_56c9a4      ((const char *)0x0056c9a4)    // "MYSTERY SHIP" (classId 0)

#define kStrFortsGlobPrefix_56c9b4  ((const char *)0x0056c9b4)    // "forts\\*." (menu.cpp ADDR_FortsGlobPrefix)

#define kStrDotBackslash_56c9c0     ((const char *)0x0056c9c0)    // ".\\"

#define kStrDotStarDotStar_56c9c4   ((const char *)0x0056c9c4)    // "*.*"

#define kStrStar_56c9c8             ((const char *)0x0056c9c8)    // "*"
#define kFortClassNames_56ca58                   ((const char **)0x0056ca58)   // IONUS..APOCALYPSE CLASS table (0x004f7... class draw)
#define kStrDowngToHurricane_56cacc                ((const char *)0x0056cacc)   // "Downgrade to Hurricane Class"
#define kStrDowngToCumulus_56caec                  ((const char *)0x0056caec)   // "Downgrade to Cumulus Class"
#define kStrDowngToNimbus_56cb08                   ((const char *)0x0056cb08)   // "Downgrade to Nimbus Class"
#define kStrDowngToAtmus_56cb24                    ((const char *)0x0056cb24)   // "Downgrade to Atmus Class"
#define kStrDowngToIonus_56cb40                    ((const char *)0x0056cb40)   // "Downgrade to Ionus Class"
#define kStrCantDowngIonus_56cb5c                  ((const char *)0x0056cb5c)   // "Cannot downgrade beyond Ionus Class"
#define kStrCantUpgApocalypse_56cb80               ((const char *)0x0056cb80)   // "Cannot upgrade beyond Apocalypse Class"
#define kStrCantUpgHurricane_56cba8                ((const char *)0x0056cba8)   // "Cannot upgrade beyond Hurricane Class"
#define kStrUpgToHurricane_56cbd0                  ((const char *)0x0056cbd0)   // "Upgrade to Hurricane Class"
#define kStrUpgToCumulus_56cbec                    ((const char *)0x0056cbec)   // "Upgrade to Cumulus Class"
#define kStrUpgToNimbus_56cc08                     ((const char *)0x0056cc08)   // "Upgrade to Nimbus Class"
#define kStrUpgToAtmus_56cc20                      ((const char *)0x0056cc20)   // "Upgrade to Atmus Class"
#define kStrDecOreRatio_56cc38                     ((const char *)0x0056cc38)   // "Decrease Ore Ratio"
#define kStrIncOreRatio_56cc4c                     ((const char *)0x0056cc4c)   // "Increase Ore Ratio"
#define kStrDecRockRatio_56cc60                    ((const char *)0x0056cc60)   // "Decrease Rock Ratio"
#define kStrIncRockRatio_56cc74                    ((const char *)0x0056cc74)   // "Increase Rock Ratio"
#define kStrDecCrystalRatio_56cc88                 ((const char *)0x0056cc88)   // "Decrease Crystal Ratio"
#define kStrIncCrystalRatio_56cca0                 ((const char *)0x0056cca0)   // "Increase Crystal Ratio"
#define kStrDowngToEpsilonCmd_56ccb8               ((const char *)0x0056ccb8)   // "Downgrade to Epsilon Command"
#define kStrDowngToDeltaCmd_56ccd8                 ((const char *)0x0056ccd8)   // "Downgrade to Delta Command"
#define kStrDowngToBetaCmd_56ccf4                  ((const char *)0x0056ccf4)   // "Downgrade to Beta Command"
#define kStrDowngToAlphaCmd_56cd10                 ((const char *)0x0056cd10)   // "Downgrade to Alpha Command"
#define kStrCantDowngAlphaCmd_56cd2c               ((const char *)0x0056cd2c)   // "Cannot downgrade beyond Alpha Command"
#define kStrLandRemovedQ_56cd54                    ((const char *)0x0056cd54)   // "Land will be removed from your fortress. Do you wish to continue?"
#define kStrUnitsRemovedQ_56cd98                   ((const char *)0x0056cd98)   // "Units will be removed from your fortress. Do you wish to continue?"
#define kStrCantUpgGammaCmd_56cddc                 ((const char *)0x0056cddc)   // "Cannot upgrade beyond Gamma Command" (order from the image string run)
#define kStrUpgToGammaCmd_56ce00                   ((const char *)0x0056ce00)   // "Upgrade to Gamma Command"
#define kStrUpgToEpsilonCmd_56ce1c                 ((const char *)0x0056ce1c)   // "Upgrade to Epsilon Command"
#define kStrUpgToDeltaCmd_56ce38                   ((const char *)0x0056ce38)   // "Upgrade to Delta Command"
#define kStrUpgToBetaCmd_56ce54                    ((const char *)0x0056ce54)   // "Upgrade to Beta Command"
#define kStrDecTechLevel_56ce6c                    ((const char *)0x0056ce6c)   // "Decrease Fortress Tech Level"
#define kStrTechLevelMin_56ce8c                    ((const char *)0x0056ce8c)   // "Tech Level 1 is the minimum"
#define kStrUnitsLostQ_56cea8                      ((const char *)0x0056cea8)   // "Units will be lost from your fortress. Do you still wish to continue?"
#define kStrIncTechLevel_56cef0                    ((const char *)0x0056cef0)   // "Increase Fortress Tech Level"
#define kStrTechLevelMax_56cf10                    ((const char *)0x0056cf10)   // "Tech Level 8 is the maximum"
#define kStrDeleteFortress_56cf2c                  ((const char *)0x0056cf2c)   // "Delete Current Fortress"
#define kStrSaveFortress_56cf44                    ((const char *)0x0056cf44)   // "Save Your Fortress"
#define kStrLoadSavedFortress_56cf58               ((const char *)0x0056cf58)   // "Load a Saved Fortress"
#define kStrTestDriveFortress_56cf70               ((const char *)0x0056cf70)   // "Test Drive Your Fortress"
#define kStrCdMissing_56cf8c                       ((const char *)0x0056cf8c)   // "CD Missing from Drive"
#define kStrReturnToMainMenu_56cfa4                ((const char *)0x0056cfa4)   // "Return to Main Menu" (dialogs.cpp/menu use views)
#define kStrExitBuilderQ_56cfb8                    ((const char *)0x0056cfb8)   // "Are you sure you wish to exit the Fortress Builder?"
#define kStrNotSavedQ_56cfec                       ((const char *)0x0056cfec)   // "This fortress has not been saved. Do you still wish to continue?"
#define kFmtPctI_56d030                            ((const char *)0x0056d030)   // "%i"
#define kFmtPct0f_56d034                           ((const char *)0x0056d034)   // "%.0f"
#define kFmtPct0fPct_56d03c                        ((const char *)0x0056d03c)   // "%.0f%%"
#define kStrProtoFort_56d044                       ((const char *)0x0056d044)   // "Proto Fort"
#define kFmtPlusPctD_56d050                        ((const char *)0x0056d050)   // "+%d"
#define kStrBuildPtsChangeQ_56d054                 ((const char *)0x0056d054)   // "Current allocation of Build Points will change. Do you wish to continue?"
#define kStrHuman_56d0a0                           ((const char *)0x0056d0a0)   // "human" (File_ResolveAssetPath stem)
#define g_encCategoryTitles_56d0b8  RE_GLOBAL(char *, 0x0056d0b8)    // encyclopedia tab captions ((&name)[tab], 0x004fa55b/0x004faac1)
#define g_unitArtChunkMap_56d0d8    RE_GLOBAL(int32_t, 0x0056d0d8)   // art map index -> chunk id, -1 = none (0x004f9c3f)
#define g_unitArtIdxMap_56d2d0      RE_GLOBAL(int16_t, 0x0056d2d0)   // unitId -> art map index (MOVSX 0x004f9c37; (&name)[id])
#define kStrRdataLibraryBlk_56d3f8                 ((const char *)0x0056d3f8)   // "rdata\\Library.blk"
#define kStrRdataUnitArt2Blk_56d40c                ((const char *)0x0056d40c)   // "rdata\\UnitArt2.blk"
#define kStrRdataUnitArt1Blk_56d420                ((const char *)0x0056d420)   // "rdata\\UnitArt1.blk"
#define kStrReturnToChronicle_56d434               ((const char *)0x0056d434)   // "Return to Chronicle Device"
#define kStrTechnoMageUnits_56d450                 ((const char *)0x0056d450)   // "TechnoMage Units"
#define kStrManeuverUnits_56d464                   ((const char *)0x0056d464)   // "Manuever Units" (sic, original spelling)
#define kStrEnergyUnits_56d474                     ((const char *)0x0056d474)   // "Energy Units"
#define kStrDefenseUnits_56d484                    ((const char *)0x0056d484)   // "Defense Units"
#define kStrAttackUnits_56d494                     ((const char *)0x0056d494)   // "Attack Units"
#define kStrAllUnits_56d4a4                        ((const char *)0x0056d4a4)   // "All Units"
#define kStrNewUnits_56d4b0                        ((const char *)0x0056d4b0)   // "New Units"
#define kStrArmoredWall_56d4bc                     ((const char *)0x0056d4bc)   // "ARMORED WALL" (unit uid 0x7b)
#define kStrNoUnitsAvailable_56d4cc                ((const char *)0x0056d4cc)   // "NO %s ARE CURRENTLY AVAILABLE"
#define kStrPlayGame_56d4fc                        ((const char *)0x0056d4fc)   // "Play Game"
#define kStrForward_56d508                         ((const char *)0x0056d508)   // "Forward"
#define kStrCantFindScrubBin_56d510                ((const char *)0x0056d510)   // "Cannot find data\\SCRUB.BIN"
#define kStrCareerCppSource_56d52c                 ((const char *)0x0056d52c)   // "C:\\strat\\strat\\rsource\\Career.cpp"
#define kStrNarrationTooLong_56d550                ((const char *)0x0056d550)   // "Narration filename is too long : %s"
#define kStrBadScrubCmdCode_56d59c                 ((const char *)0x0056d59c)   // "Bad scrub command code : %d"
#define kStrImgExceedsHeight_56d5b8                ((const char *)0x0056d5b8)   // "Image on page #%d of mission %d exceeds screen height"
#define kStrImgExceedsWidth_56d5f0                 ((const char *)0x0056d5f0)   // "Image on page #%d of mission %d exceeds screen width"
#define kStrStringTooLong_56d628                   ((const char *)0x0056d628)   // "String exceeds max length : %s"
#define kStrEnterMissionNumber_56d648              ((const char *)0x0056d648)   // "Enter Mission Number" (debug jump modal)
#define kCampaignFortPathSlots_56d660 ((const char **)0x0056d660)
#define g_biomeTechTable_56d668     RE_GLOBAL(const float, 0x0056d668) // 24-byte biome rows; row b field 0 gates "new" (0x004fa25d)

// String constants in the original .data (address from the CALL sites seen in
// decomp/strat_all.asm; contents quoted from the binary's strings, not all byte-
// verified):
#define LEVEL_TBL_56d670   ((const uint8_t *)(uintptr_t)0x0056d670)
#define g_aWorldLevelPresets     RE_GLOBAL(WorldPresetTable, 0x0056d678) // [EAX+0x56d678] @004aa74e THIS session
#define g_FmtCannotOpen         ((const char *)0x56e5d4)        // "Cannot open %s", 0x0051f3ba
// FMV/credits strings and the per-biome FMV table (menu.cpp PlayCampaignMissionFMV):
#define kStrCancel_56e7c4          ((const char *)0x0056e7c4)  // "Cancel" (last dropdown item)
#define g_szVersionCopyright_56e93c ((const char *)0x0056e93c)    // "v1.00 Copyright 1998 Kodiak Interactive"

// Volume table (menu.cpp named it g_MusicVolTable_56e988, msound.cpp g_VolumeTable;
// body kept identical to menu.cpp's to avoid a redefinition warning): [idx*4] at
// 0x004ab940 etc.
#define g_MusicVolTable_56e988  ((const int32_t *)0x56e988)
#define g_FMVTable_56e9b8           ((const FMVTableEntry *)0x0056e9b8) // {biomeId, movie1, movie2}; entry type is menu.cpp's

#define g_dwFMVTableCount_56ea00    RE_GLOBAL(int32_t, 0x0056ea00)   // entries in g_FMVTable_56e9b8

#define kStr_56ea54                      ((const char *)(uintptr_t)0x0056ea54u)   // D11 auto-name (site src/game/mpsetup.cpp:149)
#define BLIP1_X_56eae0     ((const int32_t *)(uintptr_t)0x0056eae0)
#define BLIP1_Y_56eb10     ((const int32_t *)(uintptr_t)0x0056eb10)
#define BLIP1_FLAG_56eb40  ((const int32_t *)(uintptr_t)0x0056eb40)
#define BLIP2_X_56eb70     ((const int32_t *)(uintptr_t)0x0056eb70)
#define BLIP2_Y_56eb88     ((const int32_t *)(uintptr_t)0x0056eb88)
#define BLIP2_FLAG_56eba0  ((const int32_t *)(uintptr_t)0x0056eba0)
#define SZ_RETURN_TO_GAME_56ebb4  ((const char *)(uintptr_t)0x0056ebb4) // "Return to Game" (0x0050d6a1)
#define SZ_GO_BACK_PREV    ((const char *)(uintptr_t)0x0056ebc4) // "Go Back to Previous Screen"
#define kStr_56ebe0                      ((const char *)(uintptr_t)0x0056ebe0u)   // D11 auto-name (site src/game/tacmap.cpp:1737)
#define kStrCannotMake_56ec04        ((const char *)0x0056ec04)  // "Cannot make directory 'CFD'"
#define kStrCannotRemove_56ec20      ((const char *)0x0056ec20)  // "Cannot remove directory 'CFD'"
#define kStrWaiting_56ec40           ((const char *)0x0056ec40)  // "Waiting...."
#define kStrTeamDefault_56ec4c       ((const char *)0x0056ec4c)  // "Team: "
#define kStr_56ec54                      ((const char *)(uintptr_t)0x0056ec54u)   // D11 auto-name (site src/game/mpsetup.cpp:849)
#define kStr_56ec5c                      ((const char *)(uintptr_t)0x0056ec5cu)   // D11 auto-name (site src/game/mpsetup.cpp:848)
#define kStr_56ec64                      ((const char *)(uintptr_t)0x0056ec64u)   // D11 auto-name (site src/game/mpsetup.cpp:847)
#define kStr_56ec6c                      ((const char *)(uintptr_t)0x0056ec6cu)   // D11 auto-name (site src/game/mpsetup.cpp:846)
#define kStrTipTeamColor_56ec74    ((const char *)0x0056ec74)  // "Team Color"
#define kStrTipRegen_56ec80        ((const char *)0x0056ec80)  // "Regeneration"
#define kStrTipSkill_56ec90        ((const char *)0x0056ec90)  // "Skill Level"
#define kStrTipResources_56ec9c    ((const char *)0x0056ec9c)  // "Resources"
#define kStrTipReturn_56eca8       ((const char *)0x0056eca8)  // "Return to Throne Room"
#define kStrTipBriefing_56ecc0     ((const char *)0x0056ecc0)  // "Mission Briefing"
#define kStrTipValley_56ecd4       ((const char *)0x0056ecd4)  // "Valley"
#define kStrTipObjective_56ecdc    ((const char *)0x0056ecdc)  // "Objective"
#define kStrTipMission_56ece8      ((const char *)0x0056ece8)  // "Mission"
#define kStrReadyLocked_56ecf0     ((const char *)0x0056ecf0)  // "Changes cannot be made while ready box is checked"
#define kStrTipPlayerType_56ed24   ((const char *)0x0056ed24)  // "Player Type"
#define kStrTipReady_56ed30        ((const char *)0x0056ed30)  // "Ready"
#define kStrNoFortress_56ed38      ((const char *)0x0056ed38)  // "No fortress has been selected"
#define kStrTipFortress_56ed58     ((const char *)0x0056ed58)  // "Fortress"
#define kStrTipFortClass_56ed64    ((const char *)0x0056ed64)  // "Fortress Class"
#define kStrTipTeam_56ed74         ((const char *)0x0056ed74)  // "Team"
#define kStrSlotLocked_56ed7c      ((const char *)0x0056ed7c)  // "This slot cannot be changed in this mission"
#define kStrTipName_56eda8         ((const char *)0x0056eda8)  // "Name"
#define kStrFortFmt_56edb0         ((const char *)0x0056edb0)  // "Fort: %s"
#define kStrFortRandom_56edbc      ((const char *)0x0056edbc)  // "Fort: Random Fort"
#define kStrWingman_56edd0         ((const char *)0x0056edd0)  // "Wingman"
#define kStrGotoBriefing_56edd8    ((const char *)0x0056edd8)  // "Goto Briefing"
#define kStrValleyFmt_56ede8       ((const char *)0x0056ede8)  // "Valley: %s"
#define kStrMissionFmt_56edf4      ((const char *)0x0056edf4)  // "Mission: %s"
#define kStrNoMissions_56ee00      ((const char *)0x0056ee00)  // "No Missions Available"
#define kStrGoalFmt_56ee18         ((const char *)0x0056ee18)  // "Goal: %s"
#define kStrWaitingDots3_56ee24    ((const char *)0x0056ee24)  // "Waiting..." (3 dots; 0x0056ec40 has 4)
#define kStrClosed_56ee30          ((const char *)0x0056ee30)  // "Closed"
#define kStrBandwidthWarn_56ee38   ((const char *)0x0056ee38)  // "Warning: Computer opponents may bog down with connection speed."
#define kStrComputer_56ee78        ((const char *)0x0056ee78)  // "Computer"
#define kStrCffNameFmt_56ee84          ((const char *)0x0056ee84)  // "CFD\\CFF%d" (0x00515e89)
#define kStrAllFortressesSameTeam_56ee90 ((const char *)0x0056ee90) // "All fortresses are on the same team"
#define kStrNoFortForPlayer_56eeb4     ((const char *)0x0056eeb4)  // "No fortress has been chosen for Player %d"
#define kStr_56eee0                      ((const char *)(uintptr_t)0x0056eee0u)   // D11 auto-name (site src/game/mpsetup.cpp:3731)
#define kStrNotAllPlayersPresent_56ef00 ((const char *)0x0056ef00) // "Not all players are present"
#define kStrNoMissionSelected_56ef1c   ((const char *)0x0056ef1c)  // "No mission has been selected"
#define kStr_56ef3c                      ((const char *)(uintptr_t)0x0056ef3cu)   // D11 auto-name (site src/game/mpsetup.cpp:3201)
#define kStr_56ef60                      ((char *)(uintptr_t)0x0056ef60u)   // D11 auto-name (site src/game/mpsetup.cpp:3272)
#define kStr_56ef8c                      ((const char *)(uintptr_t)0x0056ef8cu)   // D11 auto-name (site src/game/mpsetup.cpp:3490)
#define kStr_56ef94                      ((const char *)(uintptr_t)0x0056ef94u)   // D11 auto-name (site src/game/mpsetup.cpp:3483)
#define kStr_56ef9c                      ((const char *)(uintptr_t)0x0056ef9cu)   // D11 auto-name (site src/game/mpsetup.cpp:3471)
#define kStr_56efa4                      ((const char *)(uintptr_t)0x0056efa4u)   // D11 auto-name (site src/game/mpsetup.cpp:3554)
#define kStr_56efb0                      ((const char *)(uintptr_t)0x0056efb0u)   // D11 auto-name (site src/game/mpsetup.cpp:3553)
#define kStr_56efbc                      ((const char *)(uintptr_t)0x0056efbcu)   // D11 auto-name (site src/game/mpsetup.cpp:3958)
#define kStr_56eff8                      ((const char *)(uintptr_t)0x0056eff8u)   // D11 auto-name (site src/game/mpsetup.cpp:3123)
#define kStr_56effc                      ((const char *)(uintptr_t)0x0056effcu)   // D11 auto-name (site src/game/mpsetup.cpp:3046)
#define kStr_56f068                      ((const char *)(uintptr_t)0x0056f068u)   // D11 auto-name (site src/game/stats.cpp:648)
#define kStr_56f07c                      ((const char *)(uintptr_t)0x0056f07cu)   // D11 auto-name (site src/game/stats.cpp:771)
#define kStr_56f090                      ((const char *)(uintptr_t)0x0056f090u)   // D11 auto-name (site src/game/stats.cpp:768)
#define kStr_56f0a4                      ((const char *)(uintptr_t)0x0056f0a4u)   // D11 auto-name (site src/game/stats.cpp:764)
#define kStr_56f0b0                      ((const char *)(uintptr_t)0x0056f0b0u)   // D11 auto-name (site src/game/stats.cpp:761)
#define kStr_56f0bc                      ((const char *)(uintptr_t)0x0056f0bcu)   // D11 auto-name (site src/game/stats.cpp:757)
#define kStr_56f0c4                      ((const char *)(uintptr_t)0x0056f0c4u)   // D11 auto-name (site src/game/stats.cpp:754)
#define kStr_56f0c8                      ((const char *)(uintptr_t)0x0056f0c8u)   // D11 auto-name (site src/game/stats.cpp:751)
#define kStr_56f0d0                      ((const char *)(uintptr_t)0x0056f0d0u)   // D11 auto-name (site src/game/stats.cpp:748)
#define kStr_56f0e4                      ((const char *)(uintptr_t)0x0056f0e4u)   // D11 auto-name (site src/game/stats.cpp:744)
#define kStr_56f0f0                      ((const char *)(uintptr_t)0x0056f0f0u)   // D11 auto-name (site src/game/stats.cpp:727)
#define g_StrMsoundCpp          ((const char *)0x56f14c)        // source name passed to VFS_Open
#define g_StrModeRPlusB         ((const char *)0x56f170)
#define g_StrErrPrimaryFmt      ((const char *)0x56f174)
#define g_StrErrDsDefault       ((const char *)0x56f1a0)
#define g_StrErrDsPrioLevel     ((const char *)0x56f1c0)
#define g_StrErrDsUninit        ((const char *)0x56f214)
#define g_StrErrDsBadFormat     ((const char *)0x56f24c)
#define g_StrErrDsNoDriver      ((const char *)0x56f278)
#define g_StrErrDsInvalidCall   ((const char *)0x56f2a0)
#define g_StrErrDsCtrlUnavail   ((const char *)0x56f2e0)
#define g_StrErrDsAlreadyInit   ((const char *)0x56f31c)
#define g_StrErrDsAllocated     ((const char *)0x56f340)
#define g_StrErrDsInvalidParam  ((const char *)0x56f370)
#define g_StrErrDsOutOfMem      ((const char *)0x56f3ac)
#define g_StrErrDsNoAggreg      ((const char *)0x56f3f0)
#define g_StrErrPrimaryBuf      ((const char *)0x56f41c)
#define g_StrErrDsNoInterface   ((const char *)0x56f444)
#define g_StrErrCoopLevel       ((const char *)0x56f474)
#define g_StrErrDsCreate        ((const char *)0x56f4a0)
#define g_FmtErrExtraBytes      ((const char *)0x56f4bc)
#define g_FmtErrExtraLen        ((const char *)0x56f4e0)
#define g_FmtErrFormatData      ((const char *)0x56f50c)
#define g_FmtNotWavefile        ((const char *)0x56f530)
#define g_StrErrStreamRead      ((const char *)0x56f548)
#define g_StrErrStreamLock      ((const char *)0x56f588)
#define g_StrErrStreamStopped   ((const char *)0x56f5b4)
#define g_StrErrDupBuffer       ((const char *)0x56f5ec)
#define g_FmtCreatedInHw        ((const char *)0x56f670)
#define g_StrCantGetCaps        ((const char *)0x56f690)
#define g_FmtIncorrectVersion   ((const char *)0x56f6ac)
#define g_FmtCantReadFile       ((const char *)0x56f6c4)
#define g_FmtCannotFind         ((const char *)0x56f6d8)
#define g_FmtErrStreamNode      ((const char *)0x56f6e8)
#define g_FmtErrStreamBuf       ((const char *)0x56f718)
// The CRT stderr/stdout FILE objects themselves (static _iob entries, not pointer slots):
// LZH_FatalError begins PUSH 0x0056fd80 (sig bytes 6880fd5600), so the ADDRESS is the argument.
// image_lbm.cpp used an RE_GLOBAL (dereferencing) body for the same slot; unified here.
#define kStr_56f750                      ((char *)(uintptr_t)0x0056f750u)   // D11 auto-name (site src/game/smack_player.cpp:1409)
#define g_p_56f898                       ((int32_t *)(uintptr_t)0x0056f898u)   // D11 auto-name (site src/game/smack_player.cpp:1315)
#define kStr_56f8e8                      ((const char *)(uintptr_t)0x0056f8e8u)   // D11 auto-name (site src/game/smack_player.cpp:1589)
#define kStr_56f8ec                      ((const char *)(uintptr_t)0x0056f8ecu)   // D11 auto-name (site src/game/smack_player.cpp:1481)
#define kStr_56f8fc                      ((const char *)(uintptr_t)0x0056f8fcu)   // D11 auto-name (site src/game/smack_player.cpp:1480)
#define kStr_56f90c                      ((const char *)(uintptr_t)0x0056f90cu)   // D11 auto-name (site src/game/smack_player.cpp:1430)
#define kStr_56f924                      ((const char *)(uintptr_t)0x0056f924u)   // D11 auto-name (site src/game/smack_player.cpp:1398)
#define Strat_Stdout            ((void *)0x0056fd60)
#define Strat_Stderr            ((void *)0x0056fd80)
// The modal-dialog gate object (*0x00573bbc; tacmap.cpp views the slot as void *):
#define kStr_5737ec                      ((const char *)(uintptr_t)0x005737ecu)   // D11 auto-name (site src/game/smack_player.cpp:1284)
#define g_pModal573bbc              RE_GLOBAL(ModalGate573bbc *, 0x00573bbc)

// Multiplayer session pointer slot (projectile.h's g_NetSession / component.cpp's
// g_EffectsGate; msound.cpp called it g_SoundNetSession): non-zero in a net game.
// SoundSetChannelPos passes the first dword of the object (MOV EAX,[0x574644];
// MOV ECX,[EAX] at 0x0052241c/0052243e) to 0x0040e830 with EDX = the raw index dword.
#define g_NetSendSuppressed_573c2c      RE_GLOBAL(int32_t, 0x00573c2c)
#define g_RemotePlayerActive_573c30 RE_GLOBAL(int32_t, 0x00573c30)
#define g_RemotePlayerPos_573c40 RE_GLOBAL(float, 0x00573c40)
#define g_pNetOpcodeTable_573d1c ((void *)(uintptr_t)0x00573d1c)   // MOV ECX, 0x004b122e
#define g_bNetOpcodeTableInit_573d38 RE_GLOBAL(uint32_t, 0x00573d38)  // TEST 0x004b94d2
#define g_abyWireOpcodeTable_573d3c  RE_GLOBAL(uint8_t *, 0x00573d3c)
#define g_NetMessageQueueMapPtr                          RE_GLOBAL(void *, 0x00574120)
#define g_LastDPlayError_5743fc         RE_GLOBAL(HRESULT, 0x005743fc)
// Wizard page DLGPROC page-pointer copies (each page stores lParam+0x1c in its own
// global; 128-fix-9a, asm 00417a23-2a / 00417e13 page 0x70):
#define g_pWizardPage6E_574538  RE_GLOBAL(CNetConnectionWizard *, 0x00574538)
#define g_pWizardPage6F_57453c  RE_GLOBAL(CNetConnectionWizard *, 0x0057453c)
#define g_pWizardPage70_574540  RE_GLOBAL(CNetConnectionWizard *, 0x00574540)
// "PreferConnect" REG_DWORD flag, queried/stored through the wizard's CRegistryKey at
// [wizard+0x68] (asm 00417a44/00417b3c; default 1 in the image data, src/data/data.c).
#define g_bPreferConnect_54211c RE_GLOBAL(uint32_t, 0x0054211c)
#define g_pJoinGameWizard   RE_GLOBAL(CNetConnectionWizard *, 0x00574544)
#define g_dwSlotMask_5745b0      RE_GLOBAL(uint32_t, 0x005745b0)
#define g_5745b4 RE_GLOBAL(uint32_t, 0x005745b4)
#define g_5745b8 RE_GLOBAL(uint32_t, 0x005745b8)
#define g_5745bc RE_GLOBAL(uint32_t, 0x005745bc)
#define g_LoadingBitmapInfo_5745d8      RE_GLOBAL(BITMAP, 0x005745d8)
#define g_LoadingBitmap_57460c          RE_GLOBAL(HGDIOBJ, 0x0057460c)
// Contents = the net session object pointer (NULL in a single-player game). d3dapp.cpp
// dereferences it as CNetWorldSyncManager (mpsetup.h); other users take void*/cast views.
#define g_NetSession_574644     RE_GLOBAL(CNetWorldSyncManager *, 0x00574644)
// The created DirectDraw palette OBJECT: CreatePalette writes this slot (PUSH
// 0x00574984 as the ppPalette out-param at 0x004212e9/0x00421359, vtable calls at
// 0x0042138b..); the texture loaders guard it (CMP [0x00574984],EDI at 0x004c9b33 /
// 0x004ca106) and pass it to the surface SetPalette-style vtable slot +0x7c (MOV
// ECX,[0x00574984] @0x004c9676). unit_texture.cpp's "g_TexturePaletteRGB" and
// unit_texture2/3.cpp's "g_PaletteRGB24Ptr" byte-array views were wrong (768-byte
// palette data comes from the stream buffer / g_SystemPalette_5fcb80); explore.cpp
// already has this name+body.
#define g_p_574648                       ((void *)(uintptr_t)0x00574648u)   // D11 auto-name (site src/game/d3dapp.cpp:4037)
#define g_D3DAppPauseCount        RE_GLOBAL(int, 0x00574980)
#define g_pDDPalette_574984      RE_GLOBAL(IDirectDrawPalette *, 0x00574984)
// The 3D render-target geometry and the current save filename (options.cpp
// resolution cases 0x4f45df..0x4f46a6; font.cpp 0x004ff175 reads the width).
#define g_D3DAppInSetCursor       RE_GLOBAL(int, 0x00574988)
#define g_hWnd                      RE_GLOBAL(HWND, 0x00574990)
#define g_hInstance                 RE_GLOBAL(HINSTANCE, 0x00574994)
#define g_AppShouldExit             RE_GLOBAL(int32_t, 0x00574998)   // outer loop condition
#define g_MsgWheelRoll              RE_GLOBAL(uint16_t, 0x005749a0)  // RegisterWindowMessageA("MSWHEEL_ROLLMSG") (16-bit store @0x0042453b)
#define g_ViewportWidth_5749a8      RE_GLOBAL(int32_t, 0x005749a8)
#define g_ViewportHeight            RE_GLOBAL(int32_t, 0x005749ac)
#define g_TextureDepthBits          RE_GLOBAL(int32_t, 0x005749b0)   // 8/16 bpp
#define g_n_5749b8                       RE_GLOBAL(uint32_t, 0x005749b8)   // D11 auto-name (site src/game/d3dapp.cpp:11025)
#define g_p_5749b8                       ((void **)(uintptr_t)0x005749b8u)   // D11 auto-name (site src/game/d3dapp.cpp:11290)
#define g_AppHInstance_5749c0           RE_GLOBAL(HINSTANCE, 0x005749c0)
#define g_MsgQueryCancelAutoPlay    RE_GLOBAL(uint16_t, 0x005749c8)  // RegisterWindowMessageA("QueryCancelAutoPlay")
#define g_nWorldState_5749d0        RE_GLOBAL(int32_t, 0x005749d0)
#define g_szCurrentSaveFilename     ((char *)0x005749d8) // the 260-byte name buffer (D7: savegame.h's typed SaveFilenameBuf define removed)
// 3D debug-overlay gate (component.cpp D6; the ready flag is g_DebugDrawReady at
// 0x005b75d8 above; gates the buffer locks / axis-sprite-line drawing in 0x00445230).
#define g_StartupZero_574a58        RE_GLOBAL(int32_t, 0x00574a58)
#define g_DebugDraw                 RE_GLOBAL(int32_t, 0x00574a60)
#define g_Byte_574a64              RE_GLOBAL(uint8_t, 0x00574a64)   // TEST at 0x00519612
#define g_fogModeDefault            RE_GLOBAL(int32_t, 0x00574a6c)   // fog mode arg of CFogTableManager_SetFogParametersIfChanged (screens.cpp 0x004f5e..)
// Per-screen input handler slots (set/cleared together: MOV [..],EBX 0x004249d7/
// 0x004249ed, MOV [..],ECX 0x00425ae0/0x00425af0; read 0x00425a57/0x00425a70; the
// names log them, src/debug/input_trace.cpp).
#define g_pKeyHandler_574a7c        RE_GLOBAL(void *, 0x00574a7c)
// 8-dword pixel-format/caps block copied into the 16-bit/vidmem upload surface desc
// at d18..d25 (LEA+imm 0x004c9d67-6c then REP MOVSD 0x004c9d9a in 0x004c9b10; same
// source memcpy at 0x004c9803-ish in UnitFile_LoadTextureFrame16).
#define g_PaintCallback_574a80          RE_GLOBAL(uintptr_t, 0x00574a80)
#define g_p_574a88                       ((void *)(uintptr_t)0x00574a88u)   // D11 auto-name (site src/game/explore.cpp:4751)
#define g_ScreenHeight_574a90   RE_GLOBAL(int32_t, 0x00574a90)   // row-table size / clip bottom
#define g_ScreenWidth_574a94    RE_GLOBAL(int32_t, 0x00574a94)   // clip right
#define g_SurfPitchBytes_574a98 RE_GLOBAL(int32_t, 0x00574a98)   // locked surface pitch (bytes)
#define g_SurfaceCapsBlock_574ad0 ((const void *)0x00574ad0)
// Sky/world state (sky.h block): 5-6-5 green mask (texture_asset.cpp g_GreenChannelMask
// view), palette variant and the mission/script flags the setup screens fill.
#define g_GreenBitMask_574ae4           RE_GLOBAL(uint32_t, 0x00574ae4)   // ==0x7e0 selects the 5-6-5 shift pack (0x004d6a00)
// (paired with g_pKeyHandler_574a7c above; same store/load sites)
#define g_ClipEnabled_574afc  RE_GLOBAL(int32_t, 0x00574afc)
#define g_pMouseHandler_574b00          RE_GLOBAL(void *, 0x00574b00)
// Hardware-TnL flag (CMP at 0x004c8f5d gates the material lighting defaults in
// UnitFile_LoadMaterial; unit_texture2.cpp name).
#define g_HardwareTnL            RE_GLOBAL(int, 0x00574b10)
// CD-check presence and the restart/debug mode flags (screens.cpp:364 reads g_hasCdCheck):
#define g_574b14                         RE_GLOBAL(int32_t, 0x00574b14)  // == 1 selects the fog flag branch at 0x0045abee
#define g_574b18                         RE_GLOBAL(int32_t, 0x00574b18)  // read only on the other branch (result dead, 0x0045abf6)
#define g_missionStateFlag1_574b1c     RE_GLOBAL(int32_t, 0x00574b1c) // 004a3d51/004a4381
#define g_missionStateFlag2_574b20     RE_GLOBAL(int32_t, 0x00574b20) // 004a3d5d
#define g_hasCdCheck                RE_GLOBAL(int32_t, 0x00574b24)
#define g_dword_574b28              RE_GLOBAL(int32_t, 0x00574b28)   // gates the chronicle debug-jump modal (0x004fb2fe)

#define g_SkyPaletteVariant             RE_GLOBAL(int32_t, 0x00574b2c)
#define g_MissionNumber_574b30          RE_GLOBAL(int32_t, 0x00574b30)    // sprintf arg with mission%d/multi%d/single%d (menu.cpp g_nCurrentMissionId view)
#define g_IsSinglePlayerCustom_574b34   RE_GLOBAL(int32_t, 0x00574b34)
#define g_IsMultiplayer_574b38          RE_GLOBAL(int32_t, 0x00574b38)    // NOT the 0x005b8868 byte; different slot, same idea
#define g_SkipInitialScriptSlice_574b3c RE_GLOBAL(int32_t, 0x00574b3c)
#define g_574b40                    RE_GLOBAL(int32_t, 0x00574b40)   // F5 flag, cleared by restart
// Windowed/display-mode flag dword: MOV [0x574b44],1 at 0x0042636c and =EDI/=EBX stores
// in the D3D/DD setup code (0x004212d5/0x00426d5b), read by the 16-bit-texture-path test
// at 0x004cb9c2 (Texture_CreateAssetFromFile) and the loaders' mode8 arg (0x004c9104).
// explore.cpp name+body kept; texture_asset/unit_texture2.cpp called it g_Texture16BitPath.
#define g_bWindowedMode_574b44    RE_GLOBAL(int32_t, 0x00574b44)

#define g_574b48                    RE_GLOBAL(int32_t, 0x00574b48)   // debug / editor mode flag
// Loadunit 'FM'/'FT' alpha-write switches: 0 -> write tokens back into the
// compile stream ([P+0x14]=1 at 0x004cc864 / 0x004cc851, 0x004cc540).
#define g_574b68                    RE_GLOBAL(int32_t, 0x00574b68)   // 'FT' switch
#define g_574b6c                    RE_GLOBAL(int32_t, 0x00574b6c)   // 'FM' switch

// Options-driven render toggles (options.cpp <- unknown_12c/138/screen_mode,
// 0x4f4597..0x4f46cc):
#define g_bDebugLogFlags_574b4c        RE_GLOBAL(uint8_t, 0x00574b4c)                  // 0043f759 MOV AL
#define g_bAIDisabled_574b50       RE_GLOBAL(int32_t, 0x00574b50) // CMP 0x00432f45
#define g_nCmdLineMultiplayerCount     RE_GLOBAL(int32_t, 0x00574b58) // CMP [..],1 @0x00425d81: command-line player count
#define g_FilteringEnabled            RE_GLOBAL(int32_t, 0x00574b70)
#define g_Accel3DEnabled              RE_GLOBAL(int32_t, 0x00574b74)
#define g_RenderFlag78                RE_GLOBAL(int32_t, 0x00574b78)
#define g_UseLowResRenderTarget       RE_GLOBAL(int32_t, 0x00574b7c)
#define g_bInstantEndTrigger_574b80 RE_GLOBAL(int32_t, 0x00574b80)   // 0047ed5c/0047edb6 = 1 (cheats 10/11)
#define g_ddEnumDone_574b84         RE_GLOBAL(int32_t, 0x00574b84)   // =1 after the two DirectDrawEnumerateA calls
#define g_dword_574b88              RE_GLOBAL(int32_t, 0x00574b88)   // chronicle exit path (0x004f9473-side)
// Software-cursor manager slot (input.h:112) and the empty string "" it and menu.cpp
// pass around (0x00574bf8; menu.cpp's name).
#define g_PreloadAllModels     RE_GLOBAL(int32_t, 0x00574b90)       // CMP 004a96d5 / 004aa4bb
#define g_bSandboxMode_574b94            RE_GLOBAL(int32_t, 0x00574b94)   // D11 (value from image dump)
#define g_hSingleInstanceMutex_574bd8  RE_GLOBAL(HANDLE, 0x00574bd8)
#define g_pSoftwareCursorManager  RE_GLOBAL(CSoftwareCursorManager *, 0x00574be0)
// Set by the original ReplaceSystemCursors path; cursor.cpp only clears it (Cursor_Restore, D5).
#define g_SystemCursorsReplaced   RE_GLOBAL(int, 0x00574bdc)
// Loading progress-bar object: destroyed (vtable call 0x0051c090) + freed when a
// save is applied, slot then NULL (0x004c6b06-1a); name from savegame.h (D7).
#define g_pLoadingProgressBar     RE_GLOBAL(void *, 0x00574be4)
#define g_OldScreenSaverState  RE_GLOBAL(UINT, 0x00574be8)    // SPI 0x61 out-slot (PUSH 0x574be8 @0x004286d2/0x00428712)
#define g_hKeyboardHook        RE_GLOBAL(HHOOK, 0x00574bec)   // WH_KEYBOARD handle (0x004286f9 / 0x00428721 / 0x00428731)
#define g_hBlackBackdropWnd    RE_GLOBAL(HWND, 0x00574bf0)    // backdrop window (MOV [0x574bf0],EAX @0x0042885c)
#define g_bCtrlKeyDown         RE_GLOBAL(int32_t, 0x00574bf4) // VK_CONTROL state kept by 0x00428750 (P091b claim)
#define ADDR_EmptyStr             ((const char *)0x00574bf8)
#define g_pLastRockFort_574c70          RE_GLOBAL(CFortress *, 0x00574c70)   // MOV [0x574c70],ESI 0x00431a24
#define g_pFortressPoolOwner     RE_GLOBAL(CDynArrayPtrOwner *, 0x00574c74)
#define g_nLastRockTris_574c78          RE_GLOBAL(int32_t, 0x00574c78)       // 0x00431a12 and DUP 0x00431a51
#define g_fHexHalfDepth_574c7c            RE_GLOBAL(float, 0x00574c7c)   // const dropped D11 s161 (self-test writes it)
#define g_pEntityListHead_574c80        RE_GLOBAL(CFortress *, 0x00574c80) // fortress list head, +0x00 next walk (scenevis also walks it as CSceneEntity @0x004d968a; type = the majority src/ use, RE_NOTES D6)
// Set to 10 when a shot expires (component.cpp g_EffectResult + projectile.h g_574cb8
// merged; read by CProjectileComponent_SpawnAttachedEffect 0x00449be0):
#define g_nLastRockVerts_574c9c         RE_GLOBAL(int32_t, 0x00574c9c)       // 0x004319fb = [+0x3da8]
#define g_fHexHalfWidth_574ca0            RE_GLOBAL(float, 0x00574ca0)
#define g_TargetFortress_574ca8     RE_GLOBAL(CFortress *, 0x00574ca8)
#define g_ImpactDefObject_574cac RE_GLOBAL(CFortressComponent *, 0x00574cac)  // canonical name (projectile.cpp:2375)
#define g_HexRow_574cb0 RE_GLOBAL(int32_t, 0x00574cb0u)
#define g_HexCol_574cb4 RE_GLOBAL(int32_t, 0x00574cb4u)
#define g_EffectResult_574cb8       RE_GLOBAL(int32_t, 0x00574cb8)
// Fortress free-list head (screens.cpp g_FortressFreeList void* view of the same slot):
#define g_nRockVertCap_574cbc           RE_GLOBAL(int32_t, 0x00574cbc)       // 0x00431a07 = [+0x3dac]
#define g_FortressFreeList          RE_GLOBAL(CFortress *, 0x00574cc0)
// Tick index within the frame (tick trio continues at 0x005bd938/48/4c):
#define g_TickInFrame               RE_GLOBAL(int32_t, 0x00574cd0)
// Hex-grid origin/pitch floats written at mission load (component.cpp D6):
#define g_pLastRockVerts_574cd8         RE_GLOBAL(void *, 0x00574cd8)        // 0x00431a30 = [+0x3da4]
#define g_nLastRockBaseTris_574cdc      RE_GLOBAL(int32_t, 0x00574cdc)       // 0x00431a1e = [+0x3db8]
#define g_fHexRowStepZ_574cf4             RE_GLOBAL(float, 0x00574cf4)
#define g_fHexHalfStepZ_574d90          RE_GLOBAL(float, 0x00574d90)
#define g_nAuraPreviewHexCount_574d98   RE_GLOBAL(int32_t, 0x00574d98)
#define g_aFootprintHeightLookup_5753e4 ((uint32_t *)(uintptr_t)0x005753e4u)   // const dropped D11 s161 (self-test fills it)
#define g_fHexHalfStepX_5754e8          RE_GLOBAL(float, 0x005754e8)
#define g_acFootprintRotY        ((int8_t *)(uintptr_t)0x00575567)   // const dropped D11 s161 (self-test fills it)
#define g_acFootprintRotX        ((int8_t *)(uintptr_t)0x00575b67)   // const dropped D11 s161 (self-test fills it)
#define g_nUnitPreviewHexCount_5760f0   RE_GLOBAL(int32_t, 0x005760f0)
#define g_FootprintOffsetTable   ((int16_t *)(uintptr_t)0x00576740)   // const dropped D11 s161 (self-test writes offsets)
#define g_fHexStepZ_576880              RE_GLOBAL(float, 0x00576880)
#define g_fCompHexHalfStepZ_576888   RE_GLOBAL(const float, 0x00576888)
#define g_fCompHexHalfStepX_576898   RE_GLOBAL(const float, 0x00576898)
#define g_fCompHexStepZ_5768b4       RE_GLOBAL(const float, 0x005768b4)
#define g_afSpreadAngleOffsets_5768c0 ((const float *)(uintptr_t)0x005768c0) // 004444ad FLD [EDX*4+0x5768c0]; all four slots 0x00000000 in the IMAGE (s149 read_memory) - runtime data
#define g_HexOriginX                RE_GLOBAL(float, 0x00576908)
#define g_HexRowOffset              RE_GLOBAL(float, 0x00576918)
#define g_HexRowPitch               RE_GLOBAL(float, 0x00576934)
// Editor/debug colour bytes (scriptvm.cpp's g_uColor4..8 names kept; component.cpp's
// wireframe and world.cpp's LOS/nav-graph draws use the same slots, 0x004ba018..040):
#define g_uAlertColorLo_576958   RE_GLOBAL(uint8_t, 0x00576958)  // 00442e52 MOV DL,[0x576958]
#define g_uColor4_576959            RE_GLOBAL(uint8_t, 0x00576959)
#define g_uColor_57695a             RE_GLOBAL(uint8_t, 0x0057695a) // bar scheme 2 dark
#define g_uColor_57695c             RE_GLOBAL(uint8_t, 0x0057695c) // bar scheme 0 dark
#define g_uColor_57695e             RE_GLOBAL(uint8_t, 0x0057695e) // bar scheme 1 dark
#define g_uColor5_57695f            RE_GLOBAL(uint8_t, 0x0057695f)
#define g_uColor6_57695d            RE_GLOBAL(uint8_t, 0x0057695d)
#define g_uColor7_57695b            RE_GLOBAL(uint8_t, 0x0057695b)
#define g_uColor8_576961            RE_GLOBAL(uint8_t, 0x00576961)
#define g_pUnitStringBlock_576948   RE_GLOBAL(void *, 0x00576948)    // free+null in CEncyclopediaScreen_Cleanup (0x004f920b); unit-text block view
#define g_b_576963                       RE_GLOBAL(uint8_t, 0x00576963)   // D11 auto-name (site src/game/world_editor.cpp:1986)
#define g_b_576965                       RE_GLOBAL(uint8_t, 0x00576965)   // D11 auto-name (site src/game/world_editor.cpp:1990)
#define kColorStripB_576966     ((uint8_t *)(uintptr_t)0x00576966) // 16 bytes (004711f7)
#define g_uColorShadow_57696b     RE_GLOBAL(uint8_t, 0x0057696b)
#define g_uColorThumbFill_57696e RE_GLOBAL(uint8_t, 0x0057696e)
#define g_uColorHighlight_576971  RE_GLOBAL(uint8_t, 0x00576971)
#define g_uColorBevel_576974    RE_GLOBAL(uint8_t, 0x00576974)
#define kColorStripC_576976     ((uint8_t *)(uintptr_t)0x00576976) //  8 bytes (00471223)
#define g_uColor_576979             RE_GLOBAL(uint8_t, 0x00576979) // bar scheme 3 dark
#define g_uColor_57697a         RE_GLOBAL(uint8_t, 0x0057697a)     // build-boundary ring colour
#define g_uColor_57697c             RE_GLOBAL(uint8_t, 0x0057697c) // bar scheme 3 bright
#define g_pUnitSoundTable_576980    RE_GLOBAL(void *, 0x00576980)    // free+null in CEncyclopediaScreen_Cleanup (0x004f9223)
// Start of the component/unit def record table (0x268-byte entries; the save code
// converts pointer<->index as (p-0x00576988)/0x268, MOVSX+LEA chain 0x004c1eb9-c5,
// component.h:87 "index = (p-0x00576988)/0x268").
#define g_nUnitStringCount_576984 RE_GLOBAL(int32_t, 0x00576984)
#define g_unitRecordBlock_576988  ((uint8_t *)(uintptr_t)0x00576988)
#define g_unitTypeScanStart                  ((uint8_t *)(uintptr_t)0x005769c6)   // unit-record type byte (entry+0x3e, first entry 0x00576988)
// Level-default lens block: 7 dwords 0x00589a68..0x00589a80 are copied to
// 0x005bde58/5c/68/... on level init (RE_NOTES "Lens copy"; resolution.cpp Hor+ reads
// 0x00589a68 = default horizontal lens scale as the untouched source `src`).
#define g_unitFlagScanStart_5769c7       ((uint8_t *)(uintptr_t)0x005769c7u)   // unit-record flag byte, stride 0x268 (D11)
#define g_NetEnergyScale_577928     RE_GLOBAL(float, 0x00577928) // FMUL at 0x004091ce
#define g_NetEnergyTimerInit_57792c RE_GLOBAL(float, 0x0057792c) // FLD at 0x004091eb, trunc via CALL 0x005283d0 at 0x004091f1
#define g_fNetEffectScale_577930        RE_GLOBAL(const float, 0x00577930)   // net_sync.cpp:203 same address
#define g_ppszDefaultCitadelCode_577cd0 RE_GLOBAL(const char *, 0x00577cd0)
#define g_PreviewDef_587708 ((void *)(uintptr_t)0x00587708)  // 0047873e MOV ESI
#define g_PreviewDef_587970 ((void *)(uintptr_t)0x00587970)  // 004787ba MOV ESI
#define g_PreviewDef_587bd8 ((void *)(uintptr_t)0x00587bd8)  // 00478751 MOV ESI
#define g_fFortMassNormal_5898e8    RE_GLOBAL(const float, 0x005898e8)
#define g_fFortMassFortified_5898ec RE_GLOBAL(const float, 0x005898ec)
#define g_fFortCapNormal0_5898f0    RE_GLOBAL(float, 0x005898f0)   // const dropped D11 s161 (self-test writes bit patterns)
#define g_fFortCapNormal1_5898f4    RE_GLOBAL(float, 0x005898f4)
#define g_fFortCapNormal2_5898f8    RE_GLOBAL(float, 0x005898f8)
#define g_fHexCostFortified0_5898fc    RE_GLOBAL(float, 0x005898fc)  // FADD [+0x4ec] 0x0042dbc5; const dropped D11 s161 (self-test writes it)
#define g_fHexCostFortified1_589900    RE_GLOBAL(float, 0x00589900)  // FADD [+0x4f0] 0x0042dbd7
#define g_fHexCostFortified2_589904    RE_GLOBAL(float, 0x00589904)  // FADD [+0x4f4] 0x0042dbe9
#define g_uDefault_589928         RE_GLOBAL(const uint32_t, 0x00589928)
#define g_uDefault_589938         RE_GLOBAL(const uint32_t, 0x00589938)
#define g_uDefault_589948         RE_GLOBAL(const uint32_t, 0x00589948)
#define g_fHexMaxHPNormal_589950       RE_GLOBAL(const float, 0x00589950)  // FLD 0x0042dc77 -> __ftol 0x0042dc93
#define g_fHexMaxHPFortified_589954    RE_GLOBAL(const float, 0x00589954)  // FLD 0x0042db96 -> __ftol 0x0042dbb2
#define g_fNormalTileBuildTime    RE_GLOBAL(const float, 0x00589958)
#define g_fFortifiedTileBuildTime RE_GLOBAL(const float, 0x0058995c)
#define g_fReverseSpeedRatio_589964    RE_GLOBAL(const float, 0x00589964) // FMUL 0x00433a65
#define g_fLinearStopThr_589978        RE_GLOBAL(const float, 0x00589978) // FLD 0x00433a9f
#define g_fMinAngVelThreshold_5899a0   RE_GLOBAL(const float, 0x005899a0) // FCOMP 0x0043374a (fortress_ai.cpp:642 same global)
#define g_fPitchAccelScale_5899b0      RE_GLOBAL(const float, 0x005899b0) // FMUL 0x00433d88
#define g_fPitchVelDamp_5899b4         RE_GLOBAL(const float, 0x005899b4) // FLD 0x00433dc6
#define g_fPitchRestoreStep_5899b8     RE_GLOBAL(const float, 0x005899b8) // FLD 0x00433e16
#define g_fPitchMaxAngle_5899bc        RE_GLOBAL(const float, 0x005899bc) // FCOMP 0x00433e45
#define g_fRollAccelScale_5899c0       RE_GLOBAL(const float, 0x005899c0) // FMUL 0x00433db4
#define g_fRollVelDamp_5899c4          RE_GLOBAL(const float, 0x005899c4) // FLD 0x00433dd8
#define g_fRollRestoreStep_5899c8      RE_GLOBAL(const float, 0x005899c8) // FLD 0x00433eba
#define g_fRollMaxAngle_5899cc         RE_GLOBAL(const float, 0x005899cc) // FCOMP 0x00433ee7
#define g_fWorldColParam_5899d0 RE_GLOBAL(float, 0x005899d0) // restitution e
#define g_fWorldColParam_5899d4 RE_GLOBAL(float, 0x005899d4) // tangential friction cap scale
#define g_fWorldColParam_5899d8 RE_GLOBAL(float, 0x005899d8) // ram-damage scale
#define g_fWorldColParam_5899dc RE_GLOBAL(const float, 0x005899dc) // damageType-2 global scale; 0.0f in the image (read_memory 0x005899d8 len 0x30 THIS session: 48 zero bytes)
#define g_fImpulseRadiusMargin_5899e0 RE_GLOBAL(const float, 0x005899e0)     // read_memory 0x005899dc len 16
#define g_fWorldColParam_5899e8 RE_GLOBAL(float, 0x005899e8) // restitution/mass scale (00494fd5)
#define g_fWorldColParam_5899f0 RE_GLOBAL(float, 0x005899f0) // damage scale (00495063)
#define g_fWorldColParam_5899f4 RE_GLOBAL(const float, 0x005899f4) // damageType-3 global scale; 0.0f in the image (same read)
#define g_fWorldColParam_5899f8 RE_GLOBAL(float, 0x005899f8) // radius margin scale (00494e31)
#define g_fOverviewDistScale_589a00 RE_GLOBAL(float, 0x00589a00)
#define g_fOverviewDistSpeed_589a04 RE_GLOBAL(float, 0x00589a04)
#define g_fOverviewPitchRad_589a0c  RE_GLOBAL(float, 0x00589a0c)
#define g_fOverviewPitchSpd_589a10  RE_GLOBAL(float, 0x00589a10)
#define g_fCombatZoomScale_589a14        RE_GLOBAL(float, 0x00589a14)   // D11 (value from image dump)
#define g_fCombatZoomBias_589a18         RE_GLOBAL(float, 0x00589a18)   // D11 (value from image dump)
#define g_fNormalDistSpeed_589a1c   RE_GLOBAL(float, 0x00589a1c)
#define g_fCombatPitchRad_589a24    RE_GLOBAL(float, 0x00589a24)
#define g_fNormalPitchSpeed_589a28  RE_GLOBAL(float, 0x00589a28)
#define g_fMaxUnitRange_589a2c    RE_GLOBAL(float, 0x00589a2c)
#define g_fMaxUnitRangeB_589a30   RE_GLOBAL(float, 0x00589a30)
#define g_fMinDistScale_589a34      RE_GLOBAL(float, 0x00589a34)
#define g_fMaxPresetDist_589a38     RE_GLOBAL(float, 0x00589a38)
#define g_fDistStep_589a3c          RE_GLOBAL(float, 0x00589a3c)
#define g_fMinPresetPitch_589a40    RE_GLOBAL(float, 0x00589a40)
#define g_fMaxPresetPitch_589a44    RE_GLOBAL(float, 0x00589a44)
#define g_fPitchStep_589a48         RE_GLOBAL(float, 0x00589a48)
#define g_fYawSpeed_589a4c      RE_GLOBAL(float, 0x00589a4c)
#define g_fPresetPitch1c_589a50          RE_GLOBAL(float, 0x00589a50)   // D11 (value from image dump)
#define g_fPreset24_589a54               RE_GLOBAL(float, 0x00589a54)   // D11 (value from image dump)
#define g_fMpPresetPitch1c_589a58        RE_GLOBAL(float, 0x00589a58)   // D11 (value from image dump)
#define g_fMpPreset24_589a5c             RE_GLOBAL(float, 0x00589a5c)   // D11 (value from image dump)
#define g_fPreset20_589a60               RE_GLOBAL(float, 0x00589a60)   // D11 (value from image dump)
#define g_fPreset28_589a64               RE_GLOBAL(float, 0x00589a64)   // D11 (value from image dump)
#define g_LensScaleHLevel_589a68  RE_GLOBAL(float, 0x00589a68)
#define k_f_589a6c                       RE_GLOBAL(float, 0x00589a6c)   // D11 auto-name (site src/game/explore.cpp:2452)
#define g_defaultPitch              RE_GLOBAL(float, 0x00589a70)     // default camera pitch (camera.cpp float view; screens.cpp had an int32_t define, no use)
#define g_defaultYaw                RE_GLOBAL(float, 0x00589a74)     // default camera yaw (same note)

// One slot, three subsystem views (RE_NOTES): sky camera Y, projectile water plane and
// the sound listener height.
#define k_f_589a78                       RE_GLOBAL(float, 0x00589a78)   // D11 auto-name (site src/game/explore.cpp:2455)
#define k_f_589a7c                       RE_GLOBAL(float, 0x00589a7c)   // D11 auto-name (site src/game/explore.cpp:2456)
#define k_f_589a80                       RE_GLOBAL(float, 0x00589a80)   // D11 auto-name (site src/game/explore.cpp:2457)
#define g_DefaultWeatherCamY_589a84     RE_GLOBAL(float, 0x00589a84)      // camPos[1] load @0x004d830d (projectile.h g_WaterY, component.cpp g_SoundHeight)
#define g_GroundY                       RE_GLOBAL(float, 0x00589a90)      // ground plane height (bss; projectile.h D6)
#define g_fRockBottomBaseY_589a94     RE_GLOBAL(const float, 0x00589a94)  // FSUBR 0x00430358
#define g_fRockBottomCenterScale_589a98 RE_GLOBAL(const float, 0x00589a98) // FMUL 0x0043033c
#define g_fRockBottomNoiseScale_589a9c RE_GLOBAL(const float, 0x00589a9c)  // FMUL 0x00430348
#define g_fRockBottomEdgeBlend_589aa0 RE_GLOBAL(const float, 0x00589aa0)   // FMUL 0x00430324
#define g_fRockBottomEdgeDepth_589aa4 RE_GLOBAL(const float, 0x00589aa4)   // FLD 0x0043032a
#define g_fRockTopDefaultBaseY_589aa8 RE_GLOBAL(const float, 0x00589aa8)   // FADD 0x00430273
#define g_fRockTopDefaultNoiseScale_589aac RE_GLOBAL(const float, 0x00589aac) // FMUL 0x0043026d
#define g_fRockTopCraterBaseY_589ab0  RE_GLOBAL(const float, 0x00589ab0)   // FADD 0x00430262
#define g_fRockTopCraterNoiseScale_589ab4 RE_GLOBAL(const float, 0x00589ab4) // FMUL 0x0043025c
#define g_fRockJitterXZScale_589ab8   RE_GLOBAL(const float, 0x00589ab8)   // FMUL 0x004301cb...
#define g_fFortressAvoidMaxDistSq_589abc   RE_GLOBAL(const float, 0x00589abc) // FCOMP 0043833e
#define g_fFortressAvoidDistScale_589ac0   RE_GLOBAL(const float, 0x00589ac0) // FLD   00438355
#define g_fFortressAvoidTurnScale_589ac4   RE_GLOBAL(const float, 0x00589ac4) // FMUL  00438401
#define g_fFortressAvoidDecelScale_589ac8  RE_GLOBAL(const float, 0x00589ac8) // FMUL  00438409
#define g_fFortressAvoidConeScale_589acc   RE_GLOBAL(const float, 0x00589acc) // FLD   00438487
#define g_fSteerThrustAngleAlt_589ad8      RE_GLOBAL(float, 0x00589ad8)   // bMode != 0
#define g_fTerrainAvoidRadiusScale_589adc  RE_GLOBAL(float, 0x00589adc) // effRadius FMUL; const dropped D11 s161 (self-test writes it)
#define g_fSteerThrustAngleDef_589ae0      RE_GLOBAL(float, 0x00589ae0)   // bMode == 0
#define g_fTerrainBrakingScale_589ae4      RE_GLOBAL(float, 0x00589ae4) // lookahead divide
#define g_fTerrainSweptBoxWidth_589ae8     RE_GLOBAL(float, 0x00589ae8) // BuildSwept-
#define g_fProjAvoidMaxDistSq_589aec       RE_GLOBAL(float, 0x00589aec)
#define g_fProjAvoidDistScale_589af0       RE_GLOBAL(float, 0x00589af0)
#define g_fProjAvoidTurnScale_589af4       RE_GLOBAL(float, 0x00589af4)
#define g_fProjAvoidDecelScale_589af8      RE_GLOBAL(float, 0x00589af8)
#define g_fProjAvoidConeScale_589afc       RE_GLOBAL(float, 0x00589afc)
#define g_fWedgeAngleA_589b00              RE_GLOBAL(float, 0x00589b00)
#define g_fWedgeAngleB_589b04              RE_GLOBAL(float, 0x00589b04)
#define g_n_589b38                       RE_GLOBAL(int32_t, 0x00589b38)   // D11 auto-name (site src/game/world_editor.cpp:1719)
#define g_GroundBlock_589b40             ((void *)(uintptr_t)0x00589b40)
#define g_GroundBlkWord40_589b80         RE_GLOBAL(uint32_t, 0x00589b80) // block+0x40
#define g_GroundBlkModel_589bd0          RE_GLOBAL(uint32_t, 0x00589bd0) // block+0x90
#define g_GroundBlkDc_589c1c             RE_GLOBAL(uint32_t, 0x00589c1c) // block+0xdc
#define g_GroundBlkE0_589c20             RE_GLOBAL(uint32_t, 0x00589c20) // block+0xe0
#define g_GroundBlkE4_589c24             RE_GLOBAL(uint32_t, 0x00589c24) // block+0xe4
#define g_ActiveWorldDirBuf             ((char *)0x00589c40)              // strcpy dst @0x004d6f80
#define g_bIsRubberBandSelecting_589c60 RE_GLOBAL(int32_t, 0x00589c60)
#define g_ActiveAIScriptDirBuf          ((char *)0x00589c68)              // strcpy dst @0x004d6f80
// Alt+F7 toggle scratch (menu.cpp hotkey block):
// Editor layer slot array (in place, 10 entries; world_editor.h view moved to globals D11).
#define g_uEditorFrameCounter_589c88    RE_GLOBAL(uint8_t, 0x00589c88)
#define g_WE_Flag_589c94      RE_GLOBAL(int32_t, 0x00589c94)
#define g_nActiveEditorTool_589c98      RE_GLOBAL(int32_t, 0x00589c98)
#define g_n_589c9c                       RE_GLOBAL(int32_t, 0x00589c9c)   // D11 auto-name (site src/game/world_editor.cpp:1979)
#define g_fGizmoAxisLength_589ca0       RE_GLOBAL(float, 0x00589ca0)
#define g_EditorListBoxModal_589ca8     RE_GLOBAL(CEditorListBoxModal, 0x00589ca8)
#define g_bListBoxModalOpen_589cd0      RE_GLOBAL(int32_t, 0x00589cd0)
#define g_WE_Flag_589cdc      RE_GLOBAL(int32_t, 0x00589cdc)
#define g_bModalDialogActive_589ce8     RE_GLOBAL(int32_t, 0x00589ce8)
#define g_nBufferedKeysCount_589cec     RE_GLOBAL(int32_t, 0x00589cec)
#define g_anBufferedKeys_589cf0         ((int32_t *)0x00589cf0)
#define g_uCursorLastZ_589e30           RE_GLOBAL(uint16_t, 0x00589e30)
#define g_bSingleObjectInspected_589e38 RE_GLOBAL(int32_t, 0x00589e38)
#define g_nCameraSpeedMode_589e3c       RE_GLOBAL(int32_t, 0x00589e3c)
#define g_WE_Template_589e40  ((CEditorPlacedObject *)(uintptr_t)0x00589e40)
#define g_PlacementGhostModel_589e90    ((void *)0x00589e90)
#define g_WE_Abort_58a014     RE_GLOBAL(int32_t, 0x0058a014)  // set by 0x00456c60/0x00456930
#define g_NavNextHop_58a018   RE_GLOBAL(uint8_t *, 0x0058a018) // n*n bytes (writer 0x0045909a)
#define g_WE_SelRecord_58a024 RE_GLOBAL(int32_t, 0x0058a024)
#define g_NavWaypointObjs_58a028 RE_GLOBAL(CEditorPlacedObject **, 0x0058a028)
#define g_nActiveLayer_58a02c           RE_GLOBAL(int32_t, 0x0058a02c)
#define g_nWaypointDisplayMode_58a030   RE_GLOBAL(int32_t, 0x0058a030)
#define g_fPlacementScaleX_58a038       RE_GLOBAL(float, 0x0058a038)
#define g_fPlacementScaleY_58a03c       RE_GLOBAL(float, 0x0058a03c)
#define g_fPlacementScaleZ_58a040       RE_GLOBAL(float, 0x0058a040)
#define g_pszInspectedObjectName_58a044 RE_GLOBAL(char *, 0x0058a044)
#define g_fPlacementRotX_58a048         RE_GLOBAL(float, 0x0058a048)
#define g_fPlacementRotY_58a04c         RE_GLOBAL(float, 0x0058a04c)
#define g_fPlacementRotZ_58a050         RE_GLOBAL(float, 0x0058a050)
#define g_WE_Centroid_58a058  ((float *)(uintptr_t)0x0058a058)  // x/y/z
#define g_fSelectionCentroidY_58a05c    RE_GLOBAL(float, 0x0058a05c)
#define g_fSelectionCentroidZ_58a060    RE_GLOBAL(float, 0x0058a060)
#define g_fAngleSnapRadians_58a064      RE_GLOBAL(float, 0x0058a064)
#define g_nPlacementTransformMode_58a06c RE_GLOBAL(int32_t, 0x0058a06c)
#define g_n_58a070                       RE_GLOBAL(int32_t, 0x0058a070)   // D11 auto-name (site src/game/world_editor.cpp:1776)
#define k_f_58a074                       RE_GLOBAL(float, 0x0058a074)   // D11 auto-name (site src/game/world_editor.cpp:1709)
#define g_pLastClickedObject_58a078     RE_GLOBAL(CEditorPlacedObject *, 0x0058a078)
#define g_fInspectedObjectPosX_58a080   RE_GLOBAL(float, 0x0058a080)
#define g_fInspectedObjectPosY_58a084   RE_GLOBAL(float, 0x0058a084)
#define g_fInspectedObjectPosZ_58a088   RE_GLOBAL(float, 0x0058a088)
#define g_bGridSnapEnabled_58a08c       RE_GLOBAL(int32_t, 0x0058a08c)
#define g_fCameraTargetX_58a090         RE_GLOBAL(float, 0x0058a090)
#define g_fCameraTargetY_58a094         RE_GLOBAL(float, 0x0058a094)
#define g_fCameraTargetZ_58a098         RE_GLOBAL(float, 0x0058a098)
#define g_n_58a09c                       RE_GLOBAL(int32_t, 0x0058a09c)   // D11 auto-name (site src/game/world_editor.cpp:1720)
#define g_vTransformDragDelta_58a0a0    ((float *)0x0058a0a0)
#define g_bHideCursor_58a0b0            RE_GLOBAL(int32_t, 0x0058a0b0)
#define g_WE_SnapGround_58a0b4 RE_GLOBAL(uint32_t, 0x0058a0b4)
#define g_WE_SelTeam_58a0b8   RE_GLOBAL(uint32_t, 0x0058a0b8)
#define g_WE_DragX0_58a0c0    RE_GLOBAL(int32_t, 0x0058a0c0)
#define g_WE_DragY0_58a0c4    RE_GLOBAL(int32_t, 0x0058a0c4)
#define g_bHideAxisLines_58a0c8         RE_GLOBAL(int32_t, 0x0058a0c8)
#define g_NavDistMatrix_58a0cc RE_GLOBAL(float *, 0x0058a0cc)  // n*n floats
#define g_bWorldEditorMode_58a0d4  RE_GLOBAL(int32_t, 0x0058a0d4)  // CMP [..],ESI 0x004d035d
#define g_bTransformDragActive_58ad58   RE_GLOBAL(int32_t, 0x0058ad58)
#define g_WE_PrevTool_58ad68  RE_GLOBAL(int32_t, 0x0058ad68)
#define g_n_58ad6c                       RE_GLOBAL(int32_t, 0x0058ad6c)   // D11 auto-name (site src/game/world_editor.cpp:1721)
#define g_EditorLayers ((CEditorLayer *)(uintptr_t)0x0058ad74)
#define g_nEditorModelCount_589c8c      RE_GLOBAL(int32_t, 0x00589c8c)
// Build fix 2026-11-12 (s157): the world.h/heightfield.h D-migration deleted these local
// #defines before the aliases existed; the names below are still the ones world.cpp,
// world_editor.cpp, terrain.cpp and heightfield.cpp use. Each ALIASES the canonical name
// above; a later D task renames the uses and deletes the alias.
#define g_WorldModelEntryCount  g_nEditorModelCount_589c8c   // world.cpp:1386/1389/1428
#define g_58a020                        RE_GLOBAL(int32_t, 0x0058a020)
// The three CProjectileOrEffect lists binned by SceneVis_BinListIntoCells 0x004da3e0
// (component.h:217-227: 0x005acc40 active combat list = projectile.h g_ProjActive,
// 0x005acbd8/0x005acbe8 effects, and savegame.cpp treats 0x005acc08 the same way).
// CONTENTS view (MOV ECX,[0x005acb90] at 0x004a3e26/0x004a3e49, clock_fixes.cpp): the slot
// holds a pointer to a CDynArray-style object. world.cpp's CDynArrayPtrOwner struct-at-slot
// view must use a typed view of this name in its D task (rule 10).
#define g_aEditorModelDescriptors_58a0d8 ((CEditorModelDescriptor *)0x0058a0d8)
#define g_WorldModelLoadSlots ((CWorldModelSlot *)(uintptr_t)g_aEditorModelDescriptors_58a0d8)  // world.cpp:1250; body identical to world_editor.cpp:18
#define g_EditorLayer1Head  RE_GLOBAL(CEditorPlacedObject *, 0x0058adc4)    // layer 1 head (0x00459647)
#define g_NavFlag                    RE_GLOBAL(int32_t, 0x0058ade4)   // 0x0045b350 gate: must be != 0
#define g_nPlacementStepSpeed_58af50    RE_GLOBAL(int32_t, 0x0058af50)
#define g_nScreenHeight_58af54          RE_GLOBAL(int32_t, 0x0058af54)
#define g_WE_MoveAnchorX_58af58 RE_GLOBAL(float, 0x0058af58)
#define g_WE_MoveAnchorZ_58af60 RE_GLOBAL(float, 0x0058af60)
#define g_fGridSnapX_58af68             RE_GLOBAL(float, 0x0058af68)
#define g_fGridSnapZ_58af6c             RE_GLOBAL(float, 0x0058af6c)
#define g_p_58af70                       ((void *)(uintptr_t)0x0058af70u)   // D11 auto-name (site src/game/world_editor.cpp:1743)
#define g_fPlacementOffsetX_58afd8      RE_GLOBAL(float, 0x0058afd8)
#define g_fPlacementOffsetY_58afdc      RE_GLOBAL(float, 0x0058afdc)
#define g_fPlacementOffsetZ_58afe0      RE_GLOBAL(float, 0x0058afe0)
#define g_ModelLoadCtx_58afe8       ((void *)(uintptr_t)0x0058afe8)  // same name/type as world.cpp:1034
#define g_WE_SpaceTool_58b178 RE_GLOBAL(int32_t, 0x0058b178)  // space-select active
#define g_WorldModelEntries   ((CWorldModelEntry *)(uintptr_t)0x0058b180)
// Wind/weather grid base (byte view; WindGridCell entries at 0x10 stride live in
// sky.h's CWeather code, which keeps its own typed view).
// World-object kind table, int32 view (explore_render.cpp; index = sub->idx_154 * 7,
// camera.cpp:1016 comment quotes the same *7 stride). fortress.cpp:4336 has the matching
// struct (sizeof 0x1c = 7 dwords) and gets a use-site cast of this name in its D task.
#define g_TerrainFlagTab       ((int32_t *)0x0058b194)
#define g_nEditorRenderMode_58bc74      RE_GLOBAL(int32_t, 0x0058bc74)
#define g_WE_HoverObj_58bc78  RE_GLOBAL(CEditorPlacedObject *, 0x0058bc78)
#define g_nPlacementScaleSubMode_58bc7c RE_GLOBAL(int32_t, 0x0058bc7c)
#define g_apszModelNames_58bc80         ((const char **)0x0058bc80)
#define g_auColorPaletteMap_58be10      ((uint8_t *)0x0058be10)   // const dropped D11 s161: world_editor.cpp writes element 0
#define g_uAxisColorX_58be11            RE_GLOBAL(uint8_t, 0x0058be11)
#define g_uAxisColorY_58be12            RE_GLOBAL(uint8_t, 0x0058be12)
#define g_uAxisColorZ_58be13            RE_GLOBAL(uint8_t, 0x0058be13)
#define g_b_58be14                       RE_GLOBAL(uint8_t, 0x0058be14)   // D11 auto-name (site src/game/world_editor.cpp:1989)
#define g_b_58be15                       RE_GLOBAL(uint8_t, 0x0058be15)   // D11 auto-name (site src/game/world_editor.cpp:1986)
#define g_b_58be16                       RE_GLOBAL(uint8_t, 0x0058be16)   // D11 auto-name (site src/game/world_editor.cpp:1990)
#define g_b_58be17                       RE_GLOBAL(uint8_t, 0x0058be17)   // D11 auto-name (site src/game/world_editor.cpp:1991)
#define g_bTransformInPlace_58be18      RE_GLOBAL(int32_t, 0x0058be18)
#define g_NavCount_58be1c     RE_GLOBAL(int32_t, 0x0058be1c)
#define g_WE_CursorWorld_58be20 ((float *)(uintptr_t)0x0058be20) // x/y/z
#define g_n_58be24                       RE_GLOBAL(uint32_t, 0x0058be24)   // D11 auto-name (site src/selftest/st_world.cpp:550)
#define g_CursorZ       RE_GLOBAL(float, 0x0058be28)
#define g_bHideEditorLinks_58be34       RE_GLOBAL(int32_t, 0x0058be34)
#define g_bAngleSnapEnabled_58be3c      RE_GLOBAL(int32_t, 0x0058be3c)
#define g_EditorTextInputModal_58be40   ((CEditorTextInputModal *)0x0058be40)
#define g_bTextInputModalOpen_58beac    RE_GLOBAL(int32_t, 0x0058beac)
#define g_WE_ScreenW_58beb4   RE_GLOBAL(int32_t, 0x0058beb4)
#define g_fMapOffsetX_58beb8            RE_GLOBAL(float, 0x0058beb8)
#define g_fMapOffsetZ_58bebc            RE_GLOBAL(float, 0x0058bebc)
#define g_ModelColorsAlt_58bec8 ((const uint32_t *)(uintptr_t)0x0058bec8)
#define g_ModelmgrA_58bf04               RE_GLOBAL(void *, 0x0058bf04)   // stores 0x0045a167/0x45a16e; Modelmgr (0x98) for types 6..9
#define g_ModelmgrB_58bf08               RE_GLOBAL(void *, 0x0058bf08)   // types 1/3
#define g_ModelmgrC_58bf0c               RE_GLOBAL(void *, 0x0058bf0c)   // type 2 (ledge)
#define g_n_58bf10                       RE_GLOBAL(int32_t, 0x0058bf10)   // D11 auto-name (site src/game/world_editor.cpp:1732)
#define g_GroundModelPath_58bf18         ((char *)(uintptr_t)0x0058bf18) // zeroed at 0x0045a117, = WorldDir + "\" + tok3 in the "ground" branch
#define g_WindGridBase_58c038 ((uint8_t *)0x0058c038)
#define g_WindGridBase        g_WindGridBase_58c038           // world.cpp:671/2545 (byte view)
#define g_WindGridCells       ((WindGridCell *)g_WindGridBase_58c038)  // world.cpp:2627; WindGridCell defined in world.h
#define g_GroundXBias          RE_GLOBAL(float, 0x005ac054)   // FADD 0x0045d6b7; set by 0x0045cf26
#define g_GroundSubVertOfs     ((float *)(uintptr_t)0x005ac068)
#define g_GroundTileUV         ((float *)(uintptr_t)0x005ac0b0)
#define g_GroundBlendFlags  ((uint32_t *)(uintptr_t)0x005ac8b0)
#define g_GroundXScale         RE_GLOBAL(float, 0x005ac8c0)   // FMUL 0x0045d6b1; set by 0x0045cefe
#define g_GroundClampMinY      RE_GLOBAL(float, 0x005ac8c4)  // FCOMP/dword copy 0x0045d6da..0x0045d6ed; world.cpp WRITES it (0045cf2c) -> not const
#define g_GroundYBias          RE_GLOBAL(float, 0x005ac8c8)   // FADD 0x0045d6c8; set by 0x0045cf2c
#define g_GroundTexHandles  ((uint32_t *)(uintptr_t)0x005ac8d0)
#define g_GroundViewportA RE_GLOBAL(CGroundViewportDesc, 0x005ac8e0)
#define g_GroundViewportB RE_GLOBAL(CGroundViewportDesc, 0x005ac910)
#define g_GroundYScale         RE_GLOBAL(float, 0x005ac948)   // FLD 0x0045d6bf; set by 0x0045cf0e
#define g_GroundClampFlag      RE_GLOBAL(int32_t, 0x005ac958)      // MOV [0x005ac958] by 0x0045d4e0
#define g_SignTableBase   ((int *)(uintptr_t)0x005aca00)
#define g_SignTableReady  RE_GLOBAL(int32_t, 0x005aca6c)
#define g_ObjectArrayOwner_5acb90 RE_GLOBAL(CDynArrayPtrOwner, 0x005acb90)
#define g_pProjPoolOwner2        RE_GLOBAL(CDynArrayPtrOwner *, 0x005acbb8)
#define g_nProjCounter_5acbbc    RE_GLOBAL(int32_t, 0x005acbbc)
#define g_pProjPoolOwner3        RE_GLOBAL(CDynArrayPtrOwner *, 0x005acbc0)
#define g_HexZ0                         RE_GLOBAL(float, 0x005acbc4)      // hex z origin / 32 (bss; projectile.h D6)
#define g_fWeaponInaccuracy_5acc00     RE_GLOBAL(float, 0x005acc00)          // 004446cd/00444843/004449da FSTP; explore.cpp aliases the same dword (g_nWorldFlag_5acc00)
#define g_nProjCounter_5acc04    RE_GLOBAL(int32_t, 0x005acc04)
#define g_pProjPoolOwner1        RE_GLOBAL(CDynArrayPtrOwner *, 0x005acc18)
#define g_nProjCounter_5acc20    RE_GLOBAL(int32_t, 0x005acc20)
#define g_HexSlantZ                     RE_GLOBAL(float, 0x005acc38)      // hex slant-face height (FLD 0046d3f4/0046d434, FCOMP 0046d3c6; I81 session 403)
#define g_WeaponStatTable_5accb4 (&RE_GLOBAL(int32_t, 0x005accb4))
#define g_NetImpulseTimerInit_5ae4f0 RE_GLOBAL(float, 0x005ae4f0) // FLD at 0x0040935f
#define g_ShieldDomeArchetype_005afd30  ((void *)(uintptr_t)0x005afd30)      // PUSH 0x5afd30 0x00431cc9
#define g_HexZBias                      RE_GLOBAL(float, 0x005b11e8)      // grid z origin bias: gridZ = (bias + g_HexZ0*32) - localZ (0046d2f9 FLD; I81 session 403)
#define g_pObjListC_5acbd8              RE_GLOBAL(CProjectileOrEffect *, 0x005acbd8) // arg to 0x004da3e0 @0x004d989a
#define g_EffectFree                    RE_GLOBAL(CProjectileOrEffect *, 0x005acbe8) // free effects list head (projectile.h D6)
#define g_pObjListB_5acc08              RE_GLOBAL(CProjectileOrEffect *, 0x005acc08) // arg to 0x004da3e0 @0x004d988c
// Save chunk-5 projectile/effect list head (CMP/TEST 0x004c4a89; list built at
// 0x0046637a/0x004abe5b); name from savegame.cpp (D7).
#define g_pProjectileList_5acc28        RE_GLOBAL(void *, 0x005acc28)
#define g_pObjListA_5acc40              RE_GLOBAL(CProjectileOrEffect *, 0x005acc40) // arg to 0x004da3e0 @0x004d987e (projectile.h g_ProjActive view)
#define g_ProjFree                      RE_GLOBAL(CProjectileOrEffect *, 0x005acc50) // free projectiles list head (projectile.h D6)
#define g_HexRowZ                       RE_GLOBAL(float, 0x005acc6c)      // hex row spacing (bss)
#define PROJ_ARCHETYPES                 ((ProjArchetype *)0x005acc70)     // archetype array (projectile.h)
#define g_HexHalfW                      RE_GLOBAL(float, 0x005acbfc)      // odd-row x offset (bss)
#define PROJ_ARCH_CLUSTER               ((ProjArchetype *)0x005acd0c)     // archetype 1: cluster bomblet
// Archetypes 76/77 (the "expires" effects; projectile.h D6):
#define PROJ_ARCH_EXPIRE_A              ((ProjArchetype *)0x005afac0)
#define PROJ_ARCH_EXPIRE_B              ((ProjArchetype *)0x005afb5c)
// Mission-restart scratch dwords (menu.cpp 0x004e4c80 tail writes) and the
// cursor-manager set flag (0x004e7068):
#define g_5b1220                    RE_GLOBAL(int32_t, 0x005b1220)

#define g_5b1224                    RE_GLOBAL(int32_t, 0x005b1224)

#define g_5b1228                    RE_GLOBAL(int32_t, 0x005b1228)

#define g_bManagerSpriteSet_5b1230  RE_GLOBAL(uint8_t, 0x005b1230)

// The layout-selector table pointers written together by 0x00477b80
// (resolution.cpp Res_LayoutSelect; RE_NOTES 3.1 names them L/B/A/C). Bodies kept
// identical to the scriptvm.cpp/explore.cpp/component.cpp locals (their D tasks
// remove those defines). L is 0x005b6e10 (g_pHudLayout_5b6e10, below).
#define g_BeamSlots_5b1248  ((SBeamSlot *)(uintptr_t)0x005b1248u)
#define g_nCursorTicks_5b1a4c   RE_GLOBAL(int32_t, 0x005b1a4c)
#define g_pHudAnchors_5b1a50      RE_GLOBAL(uint8_t *, 0x005b1a50)   // HUD layout anchors C (2184 B; MOV [0x005b1a50],0x554338 @0x00477bb4 etc.)
#define g_pUiLayoutData_5b1a5c    RE_GLOBAL(uint8_t *, 0x005b1a5c)   // UI control rectangle table A (7056 B)
#define g_abCursorAnimStart_5b1a68 ((const uint8_t *)(uintptr_t)0x005b1a68) // first frame per cursor
#define g_nCursorAnim_5b1a7c    RE_GLOBAL(int32_t, 0x005b1a7c)              // current frame index
#define g_nCursorPeriod_5b1a80  RE_GLOBAL(int32_t, 0x005b1a80)              // reset for ticks
#define g_nCursorActive_5b1a84  RE_GLOBAL(int32_t, 0x005b1a84)              // active cursor index
#define g_SpriteBase              RE_GLOBAL(uint8_t *, 0x005b1a8c)   // sprite layout metadata table B (2464 B)

// Software draw function slots, written by the grid-device setup (component.cpp D6;
// the entry types DrawSpriteFn/DrawLineFn are component.cpp's own typedefs):
#define g_nCursorHW_5b1aa0      RE_GLOBAL(int32_t, 0x005b1aa0)              // hw path taken flag
#define g_pSheetBlit_5b1aa8    RE_GLOBAL(uint8_t *, 0x005b1aa8)  // selector 2: blit.lbm
#define g_HexTransformMatrix        ((float *)0x005b3830)          // 16-float D3DMATRIX scratch for the hex overlay
#define g_pSheetBlit2_5b387c   RE_GLOBAL(uint8_t *, 0x005b387c)  // selector 3: blit2.lbm
#define g_rectUiC_5b3880        ((BlitClipRect *)(uintptr_t)0x005b3880)
#define g_n_5b3884                       RE_GLOBAL(int32_t, 0x005b3884)   // D11 auto-name (value unverified)
#define g_n_5b3888                       RE_GLOBAL(int32_t, 0x005b3888)   // D11 auto-name (value unverified)
#define g_pfnDrawVLine      RE_GLOBAL(DrawVLineFn, 0x005b3898)
#define g_pSpriteSpanMask_5b38a8 RE_GLOBAL(void *, 0x005b38a8)
#define g_pFontAtlasHdr_5b3930 RE_GLOBAL(uint8_t *, 0x005b3930)  // selector 0: gui.lbm
#define g_ActivePaletteSheet (*(CSpriteSheet **)&g_pFontAtlasHdr_5b3930)  // world.cpp:4455/15955; CSpriteSheet defined in world.h
#define g_pfnDrawHook_5b3934    RE_GLOBAL(uint32_t, 0x005b3934)  // 0x00473c80 (no batcher) / 0x00473d80
#define g_ShadowDarkenLUT8          ((const uint8_t *)0x005b3938) // 256-byte darken LUT (runs up to g_Pal16Mask_5b3a38)
#define g_Pal16Mask_5b3a38      RE_GLOBAL(uint16_t, 0x005b3a38)  // 0xf7de (5-6-5) / 0x7bde (5-5-5)
#define g_pfnDrawHLine      RE_GLOBAL(DrawHLineFn, 0x005b3a40)
#define g_ConduitModelInitFlags   RE_GLOBAL(uint8_t, 0x005b3a44)     // 00472840 MOV AL / 00472890 store
#define g_DrawSprite            RE_GLOBAL(DrawSpriteFn, 0x005b3a4c)
#define g_lastBlitResult_5b3a50 RE_GLOBAL(int32_t, 0x005b3a50)  // DDraw Lock HRESULT scratch (font.cpp:1163, image_util.cpp)
#define g_pSheetEdit2_5b3a54   RE_GLOBAL(uint8_t *, 0x005b3a54)  // selector 6: blited2.lbm
#define g_rectUiB_5b3a58        ((BlitClipRect *)(uintptr_t)0x005b3a58)
#define g_n_5b3a5c                       RE_GLOBAL(int32_t, 0x005b3a5c)   // D11 auto-name (value unverified)
#define g_n_5b3a60                       RE_GLOBAL(int32_t, 0x005b3a60)   // D11 auto-name (value unverified)
#define g_LineClipBox_5b3a70        ((float *)0x005b3a70)          // {minX,minY,maxX,maxY} set by Draw2D_ClippedLine8Bit
#define g_SoftwareRenderCtx     ((void *)0x005b3a80)                // PUSH 0x5b3a80 @0x004d6318 (software line/point ctx)
#define g_SoftwareCtxX_5b3a80   RE_GLOBAL(int32_t, 0x005b3a80) // dword at that base (00480c36, pair with g_HudCacheY)
#define g_HudCacheY             RE_GLOBAL(int32_t, 0x005b3a84)
#define g_n_5b3a88                       RE_GLOBAL(int32_t, 0x005b3a88)   // D11 auto-name (site src/game/world_editor.cpp:2018)
#define g_n_5b3a8c                       RE_GLOBAL(int32_t, 0x005b3a8c)   // D11 auto-name (site src/game/world_editor.cpp:2018)
#define g_rectUiA_5b3a90        ((BlitClipRect *)(uintptr_t)0x005b3a90)
#define g_pfnBlitSpriteZ_5b3ebc         RE_GLOBAL(BlitSpriteZFn, 0x005b3ebc)
#define g_pfnTileSprite         RE_GLOBAL(TileSpriteFn, 0x005b3ec0)
#define g_DrawLine              RE_GLOBAL(DrawLineFn, 0x005b3ec4)
// The shared DDSURFACEDESC block at 0x005b3f00 (dwSize 0x6c; lpSurface at +0x24 read
// as g_BackBufferBits/g_ZBufferBits after the locks; component.cpp D6):
#define g_pSheetGui2_5b3ecc    RE_GLOBAL(uint8_t *, 0x005b3ecc)  // selector 1: gui2.lbm
#define g_uiMetric_5b3ed0       RE_GLOBAL(int32_t, 0x005b3ed0)   // fixed: 4
#define g_uiMetric_5b3ed4       RE_GLOBAL(int32_t, 0x005b3ed4)   // fixed: 0x90
#define g_uiMetric_5b3ed8       RE_GLOBAL(int32_t, 0x005b3ed8)   // fixed: 0x70
#define g_uiMetric_5b3edc       RE_GLOBAL(int32_t, 0x005b3edc)   // screen height - 9
#define g_pSheetEdit_5b3ee0    RE_GLOBAL(uint8_t *, 0x005b3ee0)  // selector 5: blitedit.lbm
#define g_uiMetric_5b3ee8       RE_GLOBAL(int32_t, 0x005b3ee8)
#define g_uiMetric_5b3eec       RE_GLOBAL(int32_t, 0x005b3eec)
#define g_uiMetric_5b3ef0       RE_GLOBAL(int32_t, 0x005b3ef0)
#define g_uiMetric_5b3ef4       RE_GLOBAL(int32_t, 0x005b3ef4)
#define g_LockDescSize          RE_GLOBAL(uint32_t, 0x005b3f00)
#define g_LockDescSurface       RE_GLOBAL(uint32_t, 0x005b3f24)
// 3D view clip RECT "L T R B" at 0x005b6d50 (explore.cpp name; scriptvm.cpp has
// g_nViewportLeft/Right_5b6d50/58 views until their D tasks):
#define g_pfnRadarBlitSprite RE_GLOBAL(RadarSpriteBlitFn, 0x005b3f6c)
#define g_QueuedLineCount              RE_GLOBAL(int32_t, 0x005b3f74) // zeroed 004a403e; same name as wireframe3d.h:35
#define g_devOut_5b3f78         ((void *)(uintptr_t)0x005b3f78)
#define g_pfnRadarBlitTerrain RE_GLOBAL(RadarTerrainBlitFn, 0x005b3f80)
#define g_FramePitch2_5b3f88    RE_GLOBAL(int32_t, 0x005b3f88)   // desc lPitch / 2 (row table B)
#define g_FrameWidth_5b3f90     RE_GLOBAL(int32_t, 0x005b3f90)   // row length in pixels
#define g_ScreenClipRect_5b3f98         ((void *)0x005b3f98)
#define g_pfnDrawZLine          RE_GLOBAL(DrawZLineFn, 0x005b3fa8)
#define g_pSheetBuild_5b3fac   RE_GLOBAL(uint8_t *, 0x005b3fac)  // selector 4: build.lbm
#define g_pfnDrawText_5b3fb0            RE_GLOBAL(DrawText2DFn, 0x005b3fb0)
#define g_Pal16Table_5b3fb8     ((uint16_t *)(uintptr_t)0x005b3fb8) // 256 words; fonts start 0x5b41bc
#define g_surfDesc_5b5fe0       ((void *)(uintptr_t)0x005b5fe0)
#define g_surfDescPitch_5b5ff0  RE_GLOBAL(int32_t, 0x005b5ff0)
#define g_ConduitParentMatrixPtr  RE_GLOBAL(uintptr_t, 0x005b6c90)   // 0047286b clear / 00472a24 store
#define g_ConduitFlagD4           RE_GLOBAL(uint8_t, 0x005b6cd4)     // 00472871
#define g_ConduitFlagD5           RE_GLOBAL(uint8_t, 0x005b6cd5)     // 00472877
#define g_ConduitDwordD8          RE_GLOBAL(uint32_t, 0x005b6cd8)    // 0047287d
#define g_ConduitDwordDC          RE_GLOBAL(uint32_t, 0x005b6cdc)    // 00472883
#define g_ConduitModelDataPtr     RE_GLOBAL(uintptr_t, 0x005b6ce0)   // 00472896 / 00472a10
#define g_ConduitAnimSpeed        RE_GLOBAL(float, 0x005b6d24)       // 00472a3e FSTP
#define g_ConduitDword28          RE_GLOBAL(uint32_t, 0x005b6d28)    // 0047289c
#define g_ConduitDword2C          RE_GLOBAL(uint32_t, 0x005b6d2c)    // 004728ac
#define g_ConduitDword30          RE_GLOBAL(uint32_t, 0x005b6d30)    // 004728a2
#define g_ConduitDword34          RE_GLOBAL(uint32_t, 0x005b6d34)    // 004728a7
#define g_ConduitDword38          RE_GLOBAL(uint32_t, 0x005b6d38)    // 004728b1 = 0xffffffff
#define g_ConduitDword3C          RE_GLOBAL(uint32_t, 0x005b6d3c)    // 004728bb
#define g_ConduitDword40          RE_GLOBAL(uint32_t, 0x005b6d40)    // 004728c1
#define g_ConduitDword44          RE_GLOBAL(uint32_t, 0x005b6d44)    // 004728c7
#define g_ConduitDword48          RE_GLOBAL(uint32_t, 0x005b6d48)    // 004728cd
#define g_ClipLeft_5b6d50       RE_GLOBAL(int32_t, 0x005b6d50)
#define g_ClipTop_5b6d54              RE_GLOBAL(int32_t, 0x005b6d54)
#define g_ClipRight_5b6d58      RE_GLOBAL(int32_t, 0x005b6d58)
// Mission HUD object slot: allocated 0x004aa6c0, freed 0x004acac0, NULL outside
// missions (hud_redraw.cpp). scriptvm.cpp views the same slot as its g_pUnk5b6dfc.
#define g_ClipBottom_5b6d5c           RE_GLOBAL(int32_t, 0x005b6d5c)
#define g_HexGridScale_5b6d68      RE_GLOBAL(float, 0x005b6d68) // 00473661 FMUL (orientation arrow); const dropped D11 s161 (self-test writes it)
#define g_pLineBatcher_5b6d6c   RE_GLOBAL(void *, 0x005b6d6c)    // the 0x883a4-byte line batcher
#define g_BuildBoundaryPadding_5b6d70 RE_GLOBAL(float, 0x005b6d70) // 00472ecd/3011 FADD
#define g_FullViewLeft_5b6d78   RE_GLOBAL(int32_t, 0x005b6d78)
#define g_FullViewTop_5b6d7c    RE_GLOBAL(int32_t, 0x005b6d7c)
#define g_FullViewRight_5b6d80  RE_GLOBAL(int32_t, 0x005b6d80)
#define g_FullViewBottom_5b6d84 RE_GLOBAL(int32_t, 0x005b6d84)
#define g_HudState_5b6dfc         RE_GLOBAL(void *, 0x005b6dfc)
// Master HUD layout struct L (280 B, screen insets at +0x00..; written by 0x00477b80) -
// scriptvm.cpp body kept identical.
#define g_pHudLayout_5b6e10       RE_GLOBAL(uint8_t *, 0x005b6e10)
// UI window tree roots serialized into save chunk 9 (fixup ids +0x10..+0x1a in
// 0x004c4579-004c4779; write order 0..5). Root 0 is g_uiBuildTree2 below (0x005b6f5c);
// roots 1..5 keep the savegame.h names (D7).
#define g_CheatResultString_5b6e18  ((char *)(uintptr_t)0x005b6e18)  // 0047e960..: default-result text buffer
#define g_nRadarFilterMode_5b6e88   RE_GLOBAL(int32_t, 0x005b6e88)   // 00482cf2/00482d6b/00482fd3
#define g_pUIWindowRoot5          RE_GLOBAL(CUIWindow *, 0x005b6e8c)  // id +0x1a
// Font pointer table indexed by a window's nFontIndex (fontIndex * 4); the typedef
// UIFontPtrArray lives in savegame.h (D7).
#define g_bInspectorTechSpecs_5b6e90    RE_GLOBAL(int32_t, 0x005b6e90) // 00478fd3/0047910d
#define g_apUIFonts               RE_GLOBAL(UIFontPtrArray, 0x005b6e98)
// HUD slot-state byte row 0x005b6ea8.. (dword store 0x00489e23, scriptvm property
// 0xfd byte write; the save header +0x2c copies it MOVSX at 0x004be996 - signed
// view per RE_NOTES D7; scriptvm.cpp has the same slot as its g_abyHudBytes_5b6ea8
// uint8_t view).
#define g_abSlotStates_5b6ea8     ((int8_t *)(uintptr_t)0x005b6ea8)
#define g_pUiScrollBarNode1_5b6eb0    RE_GLOBAL(CUIWindow *, 0x005b6eb0)
#define g_bInspectorHotkeys_5b6eb4      RE_GLOBAL(int32_t, 0x005b6eb4) // 0047909c; explore.cpp:1806 alias g_bUnitPreviewActive_5b6eb4
#define g_pUiScrollBarNode2_5b6eb8    RE_GLOBAL(CUIWindow *, 0x005b6eb8)
#define g_pUIWindowRoot2          RE_GLOBAL(CUIWindow *, 0x005b6ec4)  // id +0x14
#define g_uiBuildTree1              RE_GLOBAL(void *, 0x005b6ec8)    // CUiTreeNode build tree 1 (0x004f86d3 ECX; explore.cpp CUIWindow* view)
#define g_pFocusObj_5b6ed0          RE_GLOBAL(void *, 0x005b6ed0)    // radar focus object (word [+6] = radius)
#define g_pActiveUiNode_5b6ed8      RE_GLOBAL(void *, 0x005b6ed8)    // active UI node slot (CMP dword [0x5b6ed8],ESI @0x004860cb; screens.cpp stores 0)
// Eight special world objects (0x005b6f28..0x005b6f47) whose save ids go into
// header +0x1c; loop bound CMP EAX,0x5b6f48 at 0x004bec37. Typedef
// SpecialPlacedObjArray8 lives in savegame.h (D7).
#define g_pPrevUiNode_5b6edc        RE_GLOBAL(void *, 0x005b6edc)
#define g_pUiButtonClickParam_5b6ee0  RE_GLOBAL(void *, 0x005b6ee0)  // pushed with the
#define g_dwTooltipStart_5b6ee4     RE_GLOBAL(uint32_t, 0x005b6ee4)
#define g_nTooltipMouseX_5b6ee8     RE_GLOBAL(int32_t, 0x005b6ee8)
#define g_nTooltipMouseY_5b6eec     RE_GLOBAL(int32_t, 0x005b6eec)
#define g_nInfoTipScreenX_5b6ef0    RE_GLOBAL(int32_t, 0x005b6ef0) // 00480e01 (CUiTreeNode_ShowInfoTip)
#define g_nInfoTipScreenY_5b6ef4    RE_GLOBAL(int32_t, 0x005b6ef4) // 00480e07
#define g_bTooltipActive_5b6ef8     RE_GLOBAL(int32_t, 0x005b6ef8)
#define g_bTooltipUnk_5b6efc        RE_GLOBAL(int32_t, 0x005b6efc)
#define g_nInfoTipW_5b6f00          RE_GLOBAL(int32_t, 0x005b6f00) // 00480d0d
#define g_nInfoTipH_5b6f04          RE_GLOBAL(int32_t, 0x005b6f04) // 00480d13
#define g_InspectorHotkeyVal1_5b6f08    RE_GLOBAL(int32_t, 0x005b6f08) // 004790c8
#define g_nWaypointScreenX       RE_GLOBAL(int32_t, 0x005b6f10) // 00489fed/0048a04c reads
#define g_nWaypointScreenY       RE_GLOBAL(int32_t, 0x005b6f14) // 00489fe0/0048a046 reads
#define g_pUiButtonTreeNode_5b6f20    RE_GLOBAL(CUIWindow *, 0x005b6f20)
#define g_apSpecialPlacedObjs_5b6f28 RE_GLOBAL(SpecialPlacedObjArray8, 0x005b6f28)
// HUD tab index (scriptvm property 0xfc store 0x00489ec1/FILD 0x004b8eb9); the save
// header copies it with MOV AX (WORD, 0x004be9a7) but writes back a full DWORD
// (0x004c4806-0a) - asm type int32_t, RE_NOTES D7; name from scriptvm.cpp (D7).
#define g_fHudWaypointDistance_5b6f48 RE_GLOBAL(float, 0x005b6f48)   // 0047ae5c FLD
#define g_nCurHudTab_5b6f50       RE_GLOBAL(int32_t, 0x005b6f50)   // =1 at 0x004ba075
#define g_nHudScriptIndex_5b6f58  RE_GLOBAL(int32_t, 0x005b6f58)
#define g_uiBuildTree2              RE_GLOBAL(void *, 0x005b6f5c)    // CUiTreeNode build tree 2 (0x004f86e2; = save root 0, id +0x10)
#define g_nPrevHudTab_5b6f60      RE_GLOBAL(int32_t, 0x005b6f60)   // old cur at 0x004ba06f
#define kColorBlocks_5b6f68     ((uint8_t *)(uintptr_t)0x005b6f68)
#define kConsoleMsgColors_5b702b  ((const uint8_t *)(uintptr_t)0x005b702b)
#define g_nWaypointMinScreenSize RE_GLOBAL(int32_t, 0x005b708c) // 00489fa6 PUSH imm out arg
#define g_AutoTargetMode_5b7098    RE_GLOBAL(int32_t, 0x005b7098)   // 00477f5b
#define g_bGroupMixed_5b709c RE_GLOBAL(int32_t, 0x005b709c)   // 004848ff/00484913 (P075a)
#define g_5b70a0                    RE_GLOBAL(int32_t, 0x005b70a0)   // UI selection state (Esc path)
#define g_pUIWindowRoot3          RE_GLOBAL(CUIWindow *, 0x005b7088)  // save root 3, id +0x16
#define g_uContextButtonMask_5b70a4   RE_GLOBAL(uint32_t, 0x005b70a4)
#define g_pSelUnitNode_5b70a8   RE_GLOBAL(uint8_t *, 0x005b70a8)   // 004786d3
#define g_pInspectFortNode_5b70ac    RE_GLOBAL(uint8_t *, 0x005b70ac)  // 00478875
#define g_pSelRepairNode_5b70b0 RE_GLOBAL(uint8_t *, 0x005b70b0)   // 004786f2
#define g_pInspectObjNode_5b70b4     RE_GLOBAL(uint8_t *, 0x005b70b4)  // 00478d99
#define g_nCompassTargetSpriteIdx_5b70b8 RE_GLOBAL(int32_t, 0x005b70b8) // 00478301
#define g_fltCompassTargetX_5b70bc       RE_GLOBAL(float, 0x005b70bc)   // 00478317
#define g_fltCompassTargetZ_5b70c0       RE_GLOBAL(float, 0x005b70c0)   // 0047830f
#define g_bSelObjFlag_5b70c4          RE_GLOBAL(uint8_t, 0x005b70c4)
#define g_pUIWindowRoot4          RE_GLOBAL(CUIWindow *, 0x005b70d4)  // save root 4, id +0x18
#define g_InspectorSpecPageIdx_5b70d8   RE_GLOBAL(int32_t, 0x005b70d8) // 00479059
#define g_pUIWindowRoot1          RE_GLOBAL(CUIWindow *, 0x005b70dc)  // save root 1, id +0x12

// Viewport/parameter block the software line drawer and the horizon splitter read
// (sky.h; 0x005b7150 is the D3D viewport passed to GetViewport vtable +0x40 @0x004d83e8,
// scenevis calls the same slot the render-camera parameter):
#define g_nBuildTreeSortMode_5b70e4 RE_GLOBAL(int32_t, 0x005b70e4)
#define g_nFortInspectSubmode_5b70ec RE_GLOBAL(int32_t, 0x005b70ec)    // 004789b9/004789ec
#define g_InspectorHotkeyVal2_5b70f0    RE_GLOBAL(int32_t, 0x005b70f0) // 004790e6
#define g_nCurTreePanelId_5b70f4    RE_GLOBAL(int32_t, 0x005b70f4)   // tree panel id active at ctor 0047f679
#define g_nHudMessageExpireTime_5b70f8 RE_GLOBAL(int32_t, 0x005b70f8) // now+0x1388 0x004ba09f
#define g_bWaypointOnScreen      RE_GLOBAL(int32_t, 0x005b7104) // 00489fb7 store of EAX
#define g_bInspectorLastSpecPage_5b710c RE_GLOBAL(int32_t, 0x005b710c) // 0047906a/00479072
#define g_pRadarSpriteSheet_5b7124      RE_GLOBAL(void *, 0x005b7124)  // void*& binding at explore.cpp:5109; world.cpp uses (CSpriteSheet *) cast views
#define g_nRadarCenterZ      RE_GLOBAL(int16_t, 0x005b713c) // 0048b510
#define g_nRadarCenterX      RE_GLOBAL(int16_t, 0x005b7140) // 16-bit ftol store 0048b4f7 (MOV [..],AX)
#define g_pRenderCameraParam_5b7150     RE_GLOBAL(void *, 0x005b7150)   // sky.h g_D3DViewport2 view
// View mode and the zoom-state pair (camera.cpp:794/797 and explore.cpp:783 use
// g_MapViewActive_5b7158 / g_dwMapView_5b7194 with these same bodies; screens.cpp has
// vague g_dword_* views; menu.cpp read them as int32 at 0x004e4a75..0x004e4a87):
#define g_MapViewActive_5b7158      RE_GLOBAL(int32_t, 0x005b7158)

#define g_PreviewViewport2_5b7168 RE_GLOBAL(D3DVIEWPORT2, 0x005b7168)   // fields X/Y/W/H at chunk-5 macros 5b716c..78
#define g_PreviewViewportX_5b716c RE_GLOBAL(int32_t, 0x005b716c)
#define g_PreviewViewportY_5b7170 RE_GLOBAL(int32_t, 0x005b7170)
#define g_PreviewViewportW_5b7174 RE_GLOBAL(int32_t, 0x005b7174)
#define g_PreviewViewportH_5b7178 RE_GLOBAL(int32_t, 0x005b7178)
#define g_PreviewScaleX_5b717c    RE_GLOBAL(float, 0x005b717c)          // +0x14/+0x18/+0x1c/+0x20 of that block
#define g_PreviewScaleY_5b7180    RE_GLOBAL(float, 0x005b7180)
#define g_PreviewMaxX_5b7184      RE_GLOBAL(float, 0x005b7184)
#define g_PreviewMaxY_5b7188      RE_GLOBAL(float, 0x005b7188)
#define g_dwMapView_5b7194          RE_GLOBAL(int32_t, 0x005b7194)

#define g_5b7198                    RE_GLOBAL(int32_t, 0x005b7198)   // zoom state B (cleared on restart)

#define g_pD3DViewport_5b719c           RE_GLOBAL(void *, 0x005b719c)   // scenevis Execute arg
#define g_ViewportParams                ((void *)0x005b71a8)            // PUSH 0x5b71a8 @0x004d62e1
#define g_ViewportX                     RE_GLOBAL(int32_t, 0x005b71ac)  // RECT pack @0x004d70c0
#define g_ViewportY                     RE_GLOBAL(int32_t, 0x005b71b0)
#define g_ViewportW                     RE_GLOBAL(int32_t, 0x005b71b4)
#define g_ViewportH                     RE_GLOBAL(int32_t, 0x005b71b8)
#define g_ViewportB_5b71d8              ((void *)0x005b71d8)             // second viewport block (component.cpp 0x00445190/0x00445230 args)
#define g_5b7214                    RE_GLOBAL(int32_t, 0x005b7214)   // zoom base (ECX to 0x0048ca40)

// Shared OBB wireframe material (created once by 0x00499ec0; obb.h D6; the
// D3DMATERIALHANDLE typedef comes from d3d.h where the name is used):
#define g_nTerrainIntersectionCount RE_GLOBAL(int32_t, 0x005b72d8)   // g_NumHits
#define g_p_5b72e0                       ((int32_t *)(uintptr_t)0x005b72e0u)   // D11 auto-name (site src/game/world.cpp:21572)
#define g_p_5b7308                       ((CContourPolygon **)(uintptr_t)0x005b7308u)   // D11 auto-name (site src/game/world.cpp:21573)
#define k_f_5b7348                       ((float *)(uintptr_t)0x005b7348u)   // D11 auto-name (site src/game/world.cpp:19597)
#define g_ContourDebugMaterial       RE_GLOBAL(void *, 0x005b73a4)
#define g_ContourDebugMaterialHandle RE_GLOBAL(D3DMATERIALHANDLE, 0x005b73a8)
#define g_nHeightfieldAllocBytes_5b73e0 RE_GLOBAL(int32_t, 0x005b73e0)
#define g_nHeightfieldAllocBytes g_nHeightfieldAllocBytes_5b73e0  // heightfield.cpp:212
#define g_pDebugMaterial RE_GLOBAL(void *, 0x005b73e4)          // IDirect3DMaterial *
#define g_hDebugMaterial RE_GLOBAL(D3DMATERIALHANDLE, 0x005b73e8)
// Terrain-intersection result arrays (world.cpp contour hit collection, 004904a0-c6):
#define g_anContourEdgeIdx_5b72e0      ((int32_t *)(uintptr_t)0x005b72e0)       // edge indices, 10 dwords (004904be)
#define g_apContourPolygons_5b7308     ((CContourPolygon **)(uintptr_t)0x005b7308) // contour ptrs, 16 slots (004904ac)
#define g_ObbMaterial               RE_GLOBAL(void *, 0x005b7454)       // IDirect3DMaterial*
#define g_ObbMaterialHandle         RE_GLOBAL(D3DMATERIALHANDLE, 0x005b7458)
// Submenu popup instance; Alt+6 debug-draw flag; the menu-input ownership byte:
#define k_f_5b745c                       RE_GLOBAL(float, 0x005b745c)   // D11 auto-name (site src/game/world.cpp:22500); const dropped s161 (st_world writes it)
#define k_f_5b746c                       RE_GLOBAL(float, 0x005b746c)   // D11 auto-name (site src/game/world.cpp:22501)
#define k_f_5b7488                       RE_GLOBAL(float, 0x005b7488)   // D11 auto-name (site src/game/world.cpp:22502)
#define g_pRockObjects                     RE_GLOBAL(CDynArray *, 0x005b7490)
#define g_bRockObjectsValid                RE_GLOBAL(int32_t,     0x005b7494)
// One name per address (gate): world.cpp calls the same block "SecondaryCollision
// CellMap" (21111 RebuildSectorMaps) and "Mission Tercol Sector Map" (free section,
// 004a10cd-1115); WorldBlockerArray* view (old g_pSecondaryCollisionCellMap body).
#define g_pSecondaryCollisionCellMap_5b74a0 RE_GLOBAL(WorldBlockerArray *, 0x005b74a0)
#define g_pMissionTercolSectorMapObjPool   RE_GLOBAL(void *,      0x005b74a4)
#define g_nMissionTercolSectorMapTotalObjs RE_GLOBAL(int32_t,     0x005b74a8)
#define g_CollisionGridD_5b74b8   RE_GLOBAL(CollGridHdr *, 0x005b74b8u) // hits damaged via 0x00493250
#define g_pTrrSectorMapObjPool             RE_GLOBAL(void *,      0x005b74bc)
#define g_nTrrSectorMapTotalObjs           RE_GLOBAL(int32_t,     0x005b74c0)
#define g_pBuildingAndTurretObjects        RE_GLOBAL(CDynArray *, 0x005b74c8)
#define g_bBuildingAndTurretObjectsValid   RE_GLOBAL(int32_t,     0x005b74cc)
#define g_CollisionGridC_5b74d0   RE_GLOBAL(CollGridHdr *, 0x005b74d0u) // obj+0x34 -> world floatstone (0x00464680)
#define g_pRockSectorMapObjPool            RE_GLOBAL(void *,      0x005b74d4)
#define g_nRockSectorMapTotalObjs          RE_GLOBAL(int32_t,     0x005b74d8)
#define g_pJumpgateArr_5b74e0          RE_GLOBAL(void *, 0x005b74e0)  // world.cpp:16119 aliases g_pProjectilesDynArr
// CONTENTS view (MOV ECX,[0x005b7508] at 0x004a3e96/0x004a3eaf, clock_fixes.cpp); see the
// g_ObjectArrayOwner_5acb90 note above for the world.cpp struct view.
#define g_bJumpgateObjectsValid            RE_GLOBAL(int32_t,     0x005b74e4)
#define g_pRockContourObjects              RE_GLOBAL(CDynArray *, 0x005b74e8)
#define g_bRockContourObjectsValid         RE_GLOBAL(int32_t,     0x005b74ec)
// One name per address: 0x005b74f0 is the sector-map WRAPPER object in place
// (first dword = data ptr); void* contents view kept, the old
// CStaticPropCellMap*-address view is written at its world.cpp:21098 site as
// `(CStaticPropCellMap *)(uintptr_t)&g_pTercolSectorMap_5b74f0`.
#define g_pTercolSectorMap_5b74f0                 RE_GLOBAL(void *,      0x005b74f0)
#define g_pTercolSectorMapObjPool          RE_GLOBAL(void *,      0x005b74f4)
#define g_nTercolSectorMapTotalObjs        RE_GLOBAL(int32_t,     0x005b74f8)
#define g_DynArrayOwner_5b7508   RE_GLOBAL(CDynArrayPtrOwner, 0x005b7508)
#define g_TerrainGrid     RE_GLOBAL(CDynArray *, 0x005b7510) // terrain spatial grid; world.cpp:23504 g_pMtnSectorMapEntries had CDynArray* (D11 s160); explore_render.cpp uses a TerrainGridHdr* cast view; projectile.cpp keeps its local CollGridHdr* define (own D task)
#define g_pMtnSectorMapObjPool             RE_GLOBAL(void *,      0x005b7514)
#define g_nMtnSectorMapTotalObjs           RE_GLOBAL(int32_t,     0x005b7518)
#define g_CollisionGridB_5b7520   RE_GLOBAL(CollGridHdr *, 0x005b7520u)
#define g_pJgateSectorMapObjPool           RE_GLOBAL(void *,      0x005b7524)
#define g_nJgateSectorMapTotalObjs         RE_GLOBAL(int32_t,     0x005b7528)
#define g_TerrainChunkArray_5b7538         RE_GLOBAL(CDynArray *, 0x005b7538)
#define g_bLedgeObjectsValid               RE_GLOBAL(int32_t,     0x005b753c)
#define g_pObstacleList_5b7540 RE_GLOBAL(CDynArray *, 0x005b7540) // typed view here
#define g_bLedgeAndMountainObjectsValid    RE_GLOBAL(int32_t,     0x005b7544)
#define g_bLightNormalized   RE_GLOBAL(int32_t, 0x005b7554) // 0 -> normalise once (004a0cd1/0x004a0d0b)
#define g_pSubMenuPopup_5b7590      RE_GLOBAL(void *, 0x005b7590)    // (0x5092c7/0x5092d1 store)

#define g_ViewProjMatrix                ((void *)0x005b7598)             // MOV ECX,0x5b7598 @0x004d62d7; also the FlushAndRenderAll 2nd arg (0x004daae0 region)
#define g_DebugDrawReady            RE_GLOBAL(int32_t, 0x005b75d8)   // component.cpp:83 same body

#define g_bInMenuUiInput_5b75dc     RE_GLOBAL(uint8_t, 0x005b75dc)   // != 0: mouse input belongs to a menu

// Screen size WORDs (MOVSX'd at 0x004e715b/0x004e716b, 0x004fcbd6/0x004fcbd9):
#define g_nScreenWidth_5b75e0       RE_GLOBAL(int16_t, 0x005b75e0)
#define g_MappedKeyStateTable     (&RE_GLOBAL(uint8_t, 0x005b75e8)) // CInputMapper mapped key table, 256 B (input.h D5; rebuilt @0x004e46e2..0x004e46fc, read @0x004e490a)

#define kStatsScreenArchive        ((CDaveArchive *)0x005b76f0)     // ECX at 0x00519512/0x005195cd
#define g_dwKeyCtrl_5b7830          RE_GLOBAL(uint32_t, 0x005b7830) // VK_CONTROL   (dword store 0x004a4ee8)
#define g_nScreenHeight_5b7834      RE_GLOBAL(int16_t, 0x005b7834)
// Page index of the drawn page; cutscenes byte; default cursor sprite slot:
#define g_nCursorAction_5b7838      RE_GLOBAL(int32_t, 0x005b7838)
#define g_nMenuPageCounter_5b783c   RE_GLOBAL(int32_t, 0x005b783c)   // (0x004eb838)
#define g_auWorldState_5b7848    RE_GLOBAL(WorldStateArrayM51, 0x005b7848)
#define g_pEncyclopediaScreen       RE_GLOBAL(void *, 0x005b7870)    // CEncyclopediaScreen instance (0x004f8b9f store, 0x004f8ba6 null)

// Mouse cursor position pair (explore.cpp; dialogs.cpp reads them as the modal
// dialog's mouse position at 0x004fd490/0x004fd49e).
#define g_CursorX_5b7874            RE_GLOBAL(int32_t, 0x005b7874)
#define g_CursorY_5b7878            RE_GLOBAL(int32_t, 0x005b7878)
#define g_nBoxSelectState_5b787c      RE_GLOBAL(int32_t, 0x005b787c)     // 0/1/2 (store 2 at 0x004a558d)
#define g_fHexZBase_5b7880            RE_GLOBAL(float, 0x005b7880)       // also FLD'd by HexGrid 0x004a6ea0
#define g_bSkipTerrainRender_5b7888     RE_GLOBAL(uint8_t, 0x005b7888)
#define g_fSavedFortPosX_5b788c    RE_GLOBAL(float,    0x005b788c)
#define g_fSavedFortPosZ_5b7890    RE_GLOBAL(float,    0x005b7890)
#define g_fSavedFortHeading_5b7894 RE_GLOBAL(float,    0x005b7894)
#define g_uSavedFortFlags_5b7898   RE_GLOBAL(uint32_t, 0x005b7898)
#define g_fSavedFortVelX_5b789c    RE_GLOBAL(float,    0x005b789c)
#define g_fSavedFortVelZ_5b78a0    RE_GLOBAL(float,    0x005b78a0)
#define g_fSavedFortF244_5b78a4    RE_GLOBAL(float,    0x005b78a4)
#define g_fSavedFortF218_5b78a8    RE_GLOBAL(float,    0x005b78a8)
#define g_fSavedFortF21c_5b78ac    RE_GLOBAL(float,    0x005b78ac)
#define g_fSavedCamDist_5b78b0     RE_GLOBAL(float,    0x005b78b0)
#define g_fSavedCamPitch_5b78b4    RE_GLOBAL(float,    0x005b78b4)
#define g_fSavedCamYawOff_5b78b8   RE_GLOBAL(float,    0x005b78b8)
#define g_nSavedHudTab_5b78bc      RE_GLOBAL(int32_t,  0x005b78bc)
#define g_nSavedHudMode_5b78c0     RE_GLOBAL(int32_t,  0x005b78c0)
#define g_fmtSel_5b78c4         RE_GLOBAL(uint8_t, 0x005b78c4)   // red bit count (5/6): CMP bytes at 0x00500d80
#define g_SoundMgr_5b78c8       RE_GLOBAL(SoundManager *, 0x5b78c8) // also g_SoundSystem (component.cpp) / g_soundManager (dialogs.cpp, screens.cpp)
#define g_bCutscenesEnabled_5b78cc  RE_GLOBAL(uint8_t, 0x005b78cc)

#define g_pGameModeState_5b78d0         RE_GLOBAL(uint8_t *, 0x005b78d0)  // byte +0x16 read at 0x004daad5 (component.cpp g_NoFloatstoneUse view)
#define g_pCursorSpriteDefault_5b78d4 RE_GLOBAL(void *, 0x005b78d4)
#define g_pFortYardScreenOld        RE_GLOBAL(void *, 0x005b78d8)    // previous yard screen (0x00424f3a/0x00427391, read 0x004f9124)

#define g_pCursorGallery_5b78dc   RE_GLOBAL(void *, 0x005b78dc) // CMouseCursorGallery `this` (ECX of 0x004e7030; dialogs CursorGallery_SetCursorStyle)
#define g_hDefaultPropMaterial_5b78e0   RE_GLOBAL(uint32_t, 0x005b78e0)
// Music/stream handle slots: the handle OBJECT lives at the slot, its ADDRESS is
// passed to the sound API (SoundStreamObj layout in msound.h/menu.cpp:1794).
#define g_DDrawHWCaps_5b78e8        RE_GLOBAL(DDCAPS_DX5, 0x005b78e8) // IDirectDraw2::GetCaps arg2 block IN-PLACE (dwSize 0x16c written at 0x00424d19; review 1126 #1: explicit DX5, the DDCAPS typedef is version-dependent)
#define g_nBoxSelectStartX_5b7a54     RE_GLOBAL(int32_t, 0x005b7a54)
#define g_nBoxSelectStartY_5b7a58     RE_GLOBAL(int32_t, 0x005b7a58)
#define g_hGameMusicB_5b7a60        ((SoundStreamObj **)0x005b7a60)

// File-dialog screen instance (menu.cpp CFileDialogScreen_Construct store; tacmap.cpp
// has the same name/body):
#define g_DisconnectedPlayerIds    RE_GLOBAL(DisconnectedIdsArray, 0x005b7a68)
#define g_pFileDialog               RE_GLOBAL(void *, 0x005b7a80)

// DDCOLORKEY structure passed to SetColorKey (PUSH/LEA at 0x00500c84; font.cpp,
// sprite.cpp surface helpers).
#define g_colorKey_5b7a88         ((const void *)0x005b7a88)
// Page-index bytes of the DirectDraw flip (font.cpp/dialogs.cpp): draw page count
// 0x005b7bd4, blit/source page 0x005bc4d4 (MOV AL,[0x5b7bd4]-style operands).
#define g_uGreenColorNative2     RE_GLOBAL(uint32_t, 0x005b7a8c)
#define g_p_5b7a90                       ((void *)(uintptr_t)0x005b7a90u)   // D11 auto-name (site src/game/d3dapp.cpp:11026)
#define g_nDrawPage_5b7bd4        RE_GLOBAL(uint8_t, 0x005b7bd4)
// Options-menu page list head (0x005b7bd8; menu.cpp has the CMenuPage*-typed name
// g_pFirstMenuPage_5b7bd8 for the same slot).
#define g_MenuPageRoot            RE_GLOBAL(MenuPage *, 0x005b7bd8)
// Fort-yard state flag (screens.cpp g_uiHoverZoneActive is a view of this slot):
#define g_hD3DProjMatrix_5b7bdc  RE_GLOBAL(uint32_t, 0x005b7bdc)
#define g_MenuEngineFlag_5b7be0     RE_GLOBAL(int32_t, 0x005b7be0)   // set 1 by 0x4f52c1, cleared at 0x4f40e6

// Save-slot object pointer (char* view; case-8 restore 0x005067a4-0x005067dc).
#define g_afSpiralSearchDist_5b7be8   ((float *)(uintptr_t)0x005b7be8u)  // 64 floats, [k]
#define g_fSpiralSearchMax_5b7ce4     RE_GLOBAL(const float, 0x005b7ce4)
#define g_pObj_5b7cec             RE_GLOBAL(char *, 0x005b7cec)
// LoadStringTableResource(0) result, char*** (menu_widgets.cpp [6][classId];
// dialogs.cpp keeps the raw pointer value).
#define g_ScrubStringTable0       RE_GLOBAL(char ***, 0x005b7cf0)
// Cursor-style sprite slots for the gallery switch 0x004e2530 (menu.cpp D9):
#define g_pCursorSpriteStyle3_5b7cf4 RE_GLOBAL(void *, 0x005b7cf4)
// Mission-restart scratch dword:
#define kSetupScreenArchive ((CDaveArchive *)0x005b7cf8)
#define g_dwKeyShift_5b7e38         RE_GLOBAL(uint32_t, 0x005b7e38) // VK_SHIFT keydown (dword store 0x004a4ed2)
#define g_missionTextTable_5b7e3c   RE_GLOBAL(char ***, 0x005b7e3c)  // LoadStringTableResource(2) (prep: g_pMissionTextTables)
#define g_5b7e40                    RE_GLOBAL(int32_t, 0x005b7e40)   // = 1000 at 0x004e4c80

// CFontManager singleton slot (ECX of 0x004ff140/0x004ffc10/0x00500550; menu.cpp/
// mpsetup.cpp/tacmap.cpp/sprite.cpp share this name; menu_widgets.h called it g_FontMgr).
#define g_pLobbySavedState_5b7e44   RE_GLOBAL(void *, 0x005b7e44)    // CMultiplayerLobbySavedState* (mpsetup.h:511)
#define g_DDClipper2_5b7e48         RE_GLOBAL(LPDIRECTDRAWCLIPPER, 0x005b7e48) // clipper made by 0x00425180 (distinct from g_DDClipper 0x005fc740)
#define g_nRenderState_5b7e4c    RE_GLOBAL(int32_t, 0x005b7e4c)
#define g_pFontManager_5b7e50     RE_GLOBAL(void *, 0x005b7e50)
#define g_dwKeyAlt_5b7e54           RE_GLOBAL(uint32_t, 0x005b7e54) // VK_MENU      (dword store 0x004a4ef7)
#define g_SoundErrBuf           ((char *)0x5b7e58)              // sprintf target for sound error strings
// Software-rendering flag byte: != 0 selects the software blit paths (0x00506250
// MOV AL,[0x5b7fe4]; menu.cpp's two views g_bSkipGalleryRestore_5b7fe4 /
// g_bSoftwareBlit_5b7fe4, dialogs.cpp g_softwareBlit_5b7fe4).
#define g_szFortSearchPath_5b7ee0   ((char *)0x005b7ee0)             // cwd + 0x0054527c string
#define g_bSoftwareBlit_5b7fe4    RE_GLOBAL(uint8_t, 0x005b7fe4)
#define g_ZBufferBits             RE_GLOBAL(uint32_t, 0x005b7fe8)   // z-buffer lock lpSurface (component.cpp D6)
// The four main-menu button objects (menu.cpp:72/89 view the slot as uint8_t **):
#define g_pMainMenuButtons_5b7fec   RE_GLOBAL(CMainMenuButton **, 0x005b7fec)
#define g_yardArchive                        ((void *)(uintptr_t)0x005b8040)   // CDaveArchive: yard art (PUSH/MOV EDX immediate)
#define g_yardMetersArchive                  ((void *)(uintptr_t)0x005b8180)   // CDaveArchive: meter/button art (0x004f5f6c-side PUSH)

// Default-case file-info block of the file-dialog ctor (pairs with
// g_defFilePath_5bbe68 below).
#define g_defFileInfo_5b82c0      ((void *)0x005b82c0)
// Handle of the currently playing mission music stream (menu.cpp Sound_Pause/
// Sound_Play at 0x004e7ba0-side; save applies it with start 0x004c6a5c-side);
// name from savegame.h (D7).
#define g_hMusicStream            RE_GLOBAL(void *, 0x005b85d4)
// Menu-background clouds gate:
#define g_fHexColConst_5b85d8 RE_GLOBAL(float, 0x005b85d8)
#define g_pMenuButtonArchive_5b85e0   ((uint32_t)0x005b85e0)         // archive path string, address pushed
#define g_bCloudsOn_5b8720          RE_GLOBAL(uint8_t, 0x005b8720)   // (0x50905b)

// Game-mode flag byte (fortfile.cpp g_IsMultiplayer, camera.cpp "is_mp", menu.cpp
// g_bMultiplayerMode_5b8868); body kept identical to menu.cpp's line.
#define g_fHorizonOffset_5b8724     RE_GLOBAL(float, 0x005b8724)
#define g_pMenuBgArchive_5b8728     ((uint32_t)0x005b8728)           // menu background archive path
#define g_bMultiplayerMode_5b8868 RE_GLOBAL(uint8_t, 0x005b8868)
// WinMain per-frame handler slot; CSmackMoviePlayer_InitDisplayAndSurfaces arg2; cursor style sprites 2;
// mission-restart scratch dword:
#define g_nWorldState_5b886c     RE_GLOBAL(int32_t, 0x005b886c)
#define g_pMenuArchive_5b8870       ((uint32_t)0x005b8870)            // frame/sprite archive object: its
#define g_frameHandler_5b89b0       RE_GLOBAL(void *, 0x005b89b0)    // CALL [0x5b89b0] (RE_NOTES g_frameHandler)

#define g_hD3DViewMatrix_5b89b8  RE_GLOBAL(uint32_t, 0x005b89b8)
#define g_5b89bc                    RE_GLOBAL(int32_t, 0x005b89bc)   // = 0 at 0x004e4c80

// The main window HWND (d3dapp.cpp message posts; "ECX of 0x00421720" note kept from the
// earlier menu.cpp view - same slot, HWND value).
#define g_pD3DApp_5b89c0            RE_GLOBAL(HWND, 0x005b89c0)

#define g_pCursorSpriteStyle2_5b89c4 RE_GLOBAL(void *, 0x005b89c4)
#define g_abSpiralSearchOfs_5b89c8    ((uint8_t *)(uintptr_t)0x005b89c8u) // 64 packed (dy<<4|dx+8)
#define g_BackBufferBits          RE_GLOBAL(uint32_t, 0x005b8a08)   // back-buffer lock lpSurface (component.cpp D6)

// Game mode dword, copied from the save header byte +3 (0x004be58f-93 MOVSX store)
// and back at 0x004be920-side; name from savegame.h (D7).
#define g_nGameMode3                RE_GLOBAL(int32_t, 0x005b9a14)
// Game type and the hex-grid cursor position pair (explore.cpp:799/800 same bodies):
#define g_nGameType_5b9a1c          RE_GLOBAL(int32_t, 0x005b9a1c)

#define g_pKeyMgrBlock_5b9a20      ((uint32_t *)(uintptr_t)0x005b9a20) // ECX immediate 0x004d08dd: the block IS the global slot
#define g_activeProjCount_5b9a24       RE_GLOBAL(int32_t, 0x005b9a24) // 004a4093/004a40b2...
#define g_hexCursorX_5b9a30         RE_GLOBAL(int32_t, 0x005b9a30)   // hex cursor x (0..31)

#define g_hexCursorY_5b9a34         RE_GLOBAL(int32_t, 0x005b9a34)   // hex cursor y (0..31)

// Mouse state pointer slot (screens.cpp g_pTextInputBuffer_5b9cd4 views the same slot):
#define g_RowStartTable_5b9a38  RE_GLOBAL(int32_t *, 0x005b9a38) // row -> first pixel index
#define g_fRadarRelX          RE_GLOBAL(float, 0x005b9cc0)   // FSTP 0048bc41/48c041/48c1cc/48c3a7 (0048c67d inside 0x0048c650)
#define g_fRadarYaw           RE_GLOBAL(float, 0x005b9cc4)   // FSTP 0048bc71/48c071/48c206/48c3da
#define g_fRadarRelZ          RE_GLOBAL(float, 0x005b9cc8)   // FSTP 0048bc65/48c065/48c1f0/48c3ce
#define g_bShowRangeRings_5b9cd0    RE_GLOBAL(int32_t, 0x005b9cd0)
#define g_pMouseState_5b9cd4        RE_GLOBAL(uint8_t *, 0x005b9cd4) // +5: button byte (0x5099d5)

// Mission-restart scratch dword:
#define g_DDrawCaps_5b9ce0          RE_GLOBAL(DDCAPS_DX5, 0x005b9ce0) // IDirectDraw2::GetCaps arg1 block IN-PLACE (dwSize 0x16c written at 0x00424d19; review 1126 #1: explicit DX5, the DDCAPS typedef is version-dependent)
#define g_fHoveredHexLocalX_5b9e50    RE_GLOBAL(float, 0x005b9e50)
#define g_fHoveredHexLocalY_5b9e54    RE_GLOBAL(float, 0x005b9e54)
#define g_fHoveredHexLocalZ_5b9e58    RE_GLOBAL(float, 0x005b9e58)
#define g_5b9e5c                    RE_GLOBAL(int32_t, 0x005b9e5c)   // = 1 at 0x004e4c80

// Menu tooltip string-table slot (mpsetup.cpp g_pStringTable_5ba2e8 view; +0x0c =
// ppszDefaultTeamNames 0x0051068b, +0x00 = the menu.cpp tooltip array):
#define g_LocalTeam                     RE_GLOBAL(int32_t, 0x005b9e70)      // net_chat.cpp:19
#define g_fHexGridConst5_5ba194 RE_GLOBAL(float, 0x005ba194)  // reply g_fHexGridConst5
#define ARCHIVE_5ba198     ((uint32_t)(uintptr_t)0x005ba198)
#define g_NetLobbyWizard          RE_GLOBAL(void *, 0x005ba2e4)     // (M048_reply name)
#define g_pMenuTooltipStrings_5ba2e8 RE_GLOBAL(char ***, 0x005ba2e8)

// In-game activity flag; current biome/mission id WORD (savegame.h:180 has the same
// body); front-end game music handle A:
#define g_UnitModelRegistry_5ba2f0    ((ModelRegistryEntry *)0x005ba2f0)   // MOV ECX 004a96c3
#define g_GameActive_5bb2b0         RE_GLOBAL(int32_t, 0x005bb2b0)   // 0 at 0x004ebe88/ebf8a/c02d

#define g_wCurrentBiomeId           RE_GLOBAL(int16_t, 0x005bb400)

#define g_hGameMusicA_5bb408        ((SoundStreamObj **)0x005bb408)
#define g_libraryArchive                     ((void *)(uintptr_t)0x005bb410)   // CDaveArchive: encyclopedia screens (MOV EDX,0x5bb410)

// Dirty-rect tracker pointer; cursor-style sprite 1; the file-dialog screen state
// object (explore.cpp:779 views the slot as uint8_t *):
#define g_stringTable1_5bb550       RE_GLOBAL(void *, 0x005bb550)    // LoadStringTableResource(1) result (unnamed slot)
#define g_ConduitFallbackModel    RE_GLOBAL(uintptr_t, 0x005bbc18)   // 00472a03 (table==0)
#define g_ConduitModelName        RE_GLOBAL(void *, 0x005bbc1c)      // 004729b3 (loader ECX)
#define g_ConduitModelIndex       RE_GLOBAL(int32_t, 0x005bbc20)     // 004729a8
#define g_ConduitModelTable       RE_GLOBAL(uintptr_t, 0x005bbc24)   // 00472903 / 004729ef re-read
#define g_ConduitModelArg2        RE_GLOBAL(int32_t, 0x005bbc28)     // 004729d2
#define g_ConduitModelArg3        RE_GLOBAL(int32_t, 0x005bbc2c)     // 004729cb
#define g_ConduitModelArg4        RE_GLOBAL(int32_t, 0x005bbc30)     // 004729c4
#define g_ConduitModelArg5        RE_GLOBAL(int32_t, 0x005bbc34)     // 004729bd
#define g_pHoveredComponent            RE_GLOBAL(CFortressComponent *, 0x005bbd58)      // 0043f852/0043f862
#define g_pDirtyTracker_5bbd5c      RE_GLOBAL(void *, 0x005bbd5c)    // CDirtyRectTracker*

// Mission-script name buffer (sky.h g_MissionFileNameBuf / savegame.h
// g_szMissionScriptName are views of this 0x1e4-byte sprintf destination; ECX of
// Mission_LoadScript 0x004ba480).
#define g_MissionFileNameBuf_5bbd60       ((char *)0x005bbd60)
#define g_pCursorSpriteStyle1_5bbe60 RE_GLOBAL(void *, 0x005bbe60)

#define g_pScreen5bbe64             RE_GLOBAL(ScreenView5bbe64 *, 0x005bbe64)

// Default-case path buffer of the file-dialog ctor (pairs with g_defFileInfo_5b82c0):
#define g_defFilePath_5bbe68              ((char *)0x005bbe68)
#define g_unitArt1Archive                    ((void *)(uintptr_t)0x005bbf70)   // CDaveArchive: unit art 1 (PUSH 0x5bbf70)
#define g_unitArt2Archive                    ((void *)(uintptr_t)0x005bc0b0)   // CDaveArchive: unit art 2
// The active modal dialog object (menu.cpp gates menu input on it as
// g_bModalBlock_5b9a18; mpsetup.cpp shares this name).
#define g_pModalDialog_5b9a18     RE_GLOBAL(void *, 0x005b9a18)
#define g_fmtSel_5b9a28         RE_GLOBAL(uint8_t, 0x005b9a28)   // green bit count (5/6)
#define g_fmtSel_5ba2e0         RE_GLOBAL(uint8_t, 0x005ba2e0)   // blue bit count (5/6)
// The two CDaveArchive objects the font table kFontSources reads its glyph chunks
// from (font.cpp; low fonts at 0x005b9a40, high fonts at 0x005b9b80).
#define g_daveArchive_5b9a40      ((CDaveArchive *)(uintptr_t)0x005b9a40)
#define g_daveArchive_5b9b80      ((CDaveArchive *)(uintptr_t)0x005b9b80)
// CMouseHookManager `this` (menu.cpp:2064; screens.cpp has g_mouseHookManager).
#define g_pMouseHookMgr_5b9cdc    RE_GLOBAL(void *, 0x005b9cdc)
// Whole-screen blit destination RECT (menu.cpp:2073; screens.cpp g_bgBlitDestRect).
#define g_pScreenRect_5b9e60      ((RECT *)0x005b9e60)
// Game-mode byte (menu.cpp:2044; == 5 picks the dialog UI cues 0x0B/0x00 at
// 0x004fd3e0, == 8 gates the menu resolution-scale math).
#define g_GameMode_5ba2dc         RE_GLOBAL(uint8_t, 0x005ba2dc)
#define g_wPixelBpp_5bb3fc      RE_GLOBAL(int16_t, 0x005bb3fc)   // surface bpp WORD
// Cursor-style-touched byte, cleared at 0x00506424 (screens.cpp g_byte_5bb404).
#define g_bCursorStyleTouched_5bb404 RE_GLOBAL(uint8_t, 0x005bb404)
#define PROJ_MODEL_DESCS          ((uint8_t *)0x005bb558)  // 0x20-byte projectile model descriptors (projectile.h D6)
// Front-end menu music handle slot (address passed):
#define g_hMenuMusic_5bc1f0         ((SoundStreamObj **)0x005bc1f0)
#define g_pWorldTerrain_5bc1f8      RE_GLOBAL(void *, 0x005bc1f8)    // tactical-map terrain object (0x004fb363; savegame.h g_pWorldTerrain, scriptvm.cpp g_pUnk5bc1f8 views)

#define g_bDisableSceneLights_5bc1fc    RE_GLOBAL(int32_t, 0x005bc1fc)   // scenevis light loop guard
// Selected FortListEntry* in the file dialog (0x4f3dc0/0x4f3e38 stores; menu_widgets.cpp:1117)
#define g_unk_5bc200            RE_GLOBAL(FortListEntry *, 0x005bc200)
#define g_chronicleArchive                   ((void *)(uintptr_t)0x005bc208)   // CDaveArchive: chronicle sprites/hit mask (0x004fae9f/0x004faf6e)
// Popup result / scratch text-x WORD: menu.cpp poll() store 0x004ebc35, menu_widgets.cpp
// text-x store 0x4edb47 (was g_MenuTextX there).
#define g_PopupResult_5bc34c    RE_GLOBAL(uint16_t, 0x005bc34c)
#define g_chronicleImageArchive              ((void *)(uintptr_t)0x005bc350)   // CDaveArchive: chronicle embedded page images (0x004fc0df)
// Dynamic menu label table (CRT_malloc(nLinks*4) at 0x4ef329; menu_widgets.cpp):
#define g_MenuLabelTable        RE_GLOBAL(char **, 0x005b9a10)
// Main-menu movie sound handle OBJECT (Sound_IsPlaying gets the ADDRESS at
// 0x509884-8c etc.); menu background object; latched main-menu choice byte:
#define g_hMenuMovieSound_5bc4a0    ((void *)0x005bc4a0)

// CGameStatsScreen object slot (dialogs.cpp g_GameStats; menu.cpp shares this name).
#define g_GameStats_5bc4a8      RE_GLOBAL(void *, 0x005bc4a8)
#define g_pMenuBg_5bc4ac            RE_GLOBAL(uint8_t *, 0x005bc4ac) // CMainMenuBackground* (byte +0x10 visible; mpsetup.cpp g_pMainMenuBg_5bc4ac view)

#define g_PrimaryPixelFormat     RE_GLOBAL(DDPIXELFORMAT, 0x005bc4b0)
#define g_RedMask_5bc4c0        RE_GLOBAL(uint32_t, 0x005bc4c0)  // MOV EAX,[..] at 0x00501530
#define g_GreenMask_5bc4c4      RE_GLOBAL(uint32_t, 0x005bc4c4)  // MOV ECX,[..] at 0x00501546
#define g_BlueMask_5bc4c8       RE_GLOBAL(uint8_t, 0x005bc4c8)   // MOV DL,[..] at 0x0050154c
#define g_bMainMenuChoice_5bc4d0    RE_GLOBAL(uint8_t, 0x005bc4d0)   // 1..4 executed choice, 0xFF latched by a click

// Active blit/source page (0x0050628b MOV CL,[0x5bc4d4]; mpsetup.cpp g_uActivePage_5bc4d4).
#define g_nBlitPage_5bc4d4      RE_GLOBAL(uint8_t, 0x005bc4d4)
// 32x32 hex distance grid [col*32+row] (explore.cpp body kept; component.cpp's
// behaviour presets read it):
#define g_pHexBufRed_5bc4d8     RE_GLOBAL(void *, 0x005bc4d8)    // D3D execute buffers named
#define g_pHexBufGreen_5bc4dc   RE_GLOBAL(void *, 0x005bc4dc)    // "red_hex"/"green_hex"/
#define g_pHexBufBlue_5bc4e0    RE_GLOBAL(void *, 0x005bc4e0)    // "blue_hex"/"yellow_hex"
#define g_pHexBufYellow_5bc4e4  RE_GLOBAL(void *, 0x005bc4e4)    // (strings 0x00556a6c..0x00556a99)
#define g_pBuf_5bc4e8            RE_GLOBAL(void *, 0x005bc4e8)
#define g_pHexDistanceGrid_5bc4f0 ((float *)(uintptr_t)0x005bc4f0)
// Options-menu state and the file-dialog name buffers (dialogs.cpp / menu_widgets.cpp):
#define g_fHexZStep_5bd4f4            RE_GLOBAL(float, 0x005bd4f4)       // (reply g_fHexGridConst3)
#define g_CurMenuPage           RE_GLOBAL(MenuPage *, 0x005bd4f8)  // page being built (0x4ef3e0)
#define g_fHexGridConst4_5bd4fc RE_GLOBAL(float, 0x005bd4fc)  // reply g_fHexGridConst4
#define g_word_5bd500               RE_GLOBAL(uint16_t, 0x005bd500)  // colour for the chronicle DDBLTFX (0x004fbefb)
#define g_mainMenuSel_5bd504    RE_GLOBAL(int32_t, 0x005bd504)     // main-menu selection, cleared by state 0
#define g_forFileInfo_5bd508    ((void *)0x005bd508)               // ".for" case file-info block
#define g_szFilePath_5bd50c     ((char *)0x005bd50c)               // Load filename / Save filePath (0x005081cb/0x005084b0)
#define g_szFortName_5bd60c     ((char *)0x005bd60c)               // Save fortName (0x005084b5); "%s cannot be written." source
#define g_MenuStringBuffer      ((char *)0x005bd820)               // static label buffer (MOV EDI 0x4f01e1)
// CGameClock object and two of its fields (0x4a43c0 thiscall gets g_GameClockObj's
// address; explore.cpp:560 g_Clock_5bd928 is the same object as CGameClock *):
#define g_GameClockObj_5bd928        ((CGameClock *)(uintptr_t)0x005bd928)

#define g_nVisFrameStamp_5bd92c         RE_GLOBAL(int32_t, 0x005bd92c)   // scenevis per-frame cell stamp (loads @0x004da290/0x004da6b4/0x004da850; compared as int16 at 0x004da52d/0x004da99e)
#define g_prevTimeMs_5bd930            RE_GLOBAL(int32_t, 0x005bd930) // 004a3f13/004a42f7
#define g_frameDeltaMs_5bd934          RE_GLOBAL(int32_t, 0x005bd934) // 004a3f25/004a4309
#define g_GameMs                    RE_GLOBAL(int32_t, 0x005bd938)  // current game ms (CGameClock; projectile.h D6)
#define g_prevTimeSec_5bd93c           RE_GLOBAL(float, 0x005bd93c)   // 004a3f2d/004a4311
#define g_fFrameDt_5bd940              RE_GLOBAL(float, 0x005bd940)   // same file-local name as renderqueue.cpp:3131 (FSTP 004a3f4c)
#define g_ClockSeconds_5bd944       RE_GLOBAL(float, 0x005bd944)
#define g_TicksThisFrame            RE_GLOBAL(int32_t, 0x005bd948)  // ticks this frame
#define g_TickCounter               RE_GLOBAL(int32_t, 0x005bd94c)  // running tick counter (RE_NOTES)

#define g_simRemainderMs_5bd950        RE_GLOBAL(int32_t, 0x005bd950) // 004a3f0c/004a3f88 (AND 0x1f)
#define g_ClockAdjust_5bd958        RE_GLOBAL(int32_t, 0x005bd958)   // multiplied by 6 at both clock writes

// Clock (frozen flag / cached tick / base tick): names kept from menu.cpp:2077-2079,
// msound.cpp called them g_ClockFrozen / g_ClockCachedTick / g_ClockEpoch.
#define g_ClockPauseCount_5bd960  RE_GLOBAL(int32_t, 0x005bd960)
#define g_ClockPausedAt_5bd964    RE_GLOBAL(uint32_t, 0x005bd964)
#define g_ClockBaseTick_5bd968    RE_GLOBAL(uint32_t, 0x005bd968)
// ".for" case path buffer of the file-dialog ctor (pairs with g_forFileInfo_5bd508;
// the default case is g_defFilePath_5bbe68/g_defFileInfo_5b82c0 below).
#define g_forFilePath_5bd970      ((char *)0x005bd970)
// The options-menu skin / MenuEngine object (0x4ed7cf). One slot, three typed views
// in src/: menu_widgets.cpp+tacmap.cpp use UiSkin fields (menu_widgets.cpp called
// it g_UiSkin), menu.cpp views it as MenuEngine* / FlagsView5bda78*; menu.cpp's
// local defines stay until its D task, so the body here keeps the UiSkin* view.
#define g_bUnitPlacementValid_5bda74  RE_GLOBAL(int32_t, 0x005bda74)
#define g_pMenuEngine_5bda78      RE_GLOBAL(UiSkin *, 0x005bda78)
// Asset list heads (M059): material node {name, texAsset, texture2 iface,
// IDirect3DMaterial, next} list at 0x005bdd78 (0x004c9328 store, 0x004c9321 push),
// texture asset object list at 0x005bdd7c (0x004c9009 load, 0x004c9121/0x004c912e
// insert). explore.cpp bodies kept identical (D4; unit_texture2.cpp g_MaterialList/
// g_TextureList and the texture_restore.cpp int* walks use these names).
#define g_UnitModelTable       ((CModelAsset **)0x005bda80)         // PUSH 004a96bb
#define g_MiscModelTable       ((CModelAsset **)0x005bdc78)         // PUSH 004aa4a6
#define g_pMaterialAssetList_5bdd78 RE_GLOBAL(CMaterialAssetRe *, 0x005bdd78)
#define g_pTextureAssetList_5bdd7c  RE_GLOBAL(CTextureAssetRe *, 0x005bdd7c)
#define g_dword_5bdd80              RE_GLOBAL(int32_t, 0x005bdd80)   // yard screen scratch (screens.cpp body 0x004f5e..)
// Active horizontal lens scale (projection D0 of 0x004d3ea0; MOV [0x005bde58],ECX at
// 0x004a73ee from level data; resolution.cpp writes the Hor+ value src*k/fov).
#define g_nDisconnectedPlayerCount     RE_GLOBAL(int32_t, 0x005bdd84) // same file-local name as explore.cpp:64 (004a4266)
#define g_lastMusicChangeMs_5bdd88     RE_GLOBAL(int32_t, 0x005bdd88) // +0x2710 gate 004a3fb9; explore.cpp:4384 aliases g_nRenderState_5bdd88
#define g_fFrustumFar_5bde38      RE_GLOBAL(float, 0x005bde38)  // written at 0x004af3d4 (camera)
#define g_fCamGround_5bde3c     RE_GLOBAL(float, 0x005bde3c)
#define g_fFrustumHalfW_5bde40    RE_GLOBAL(float, 0x005bde40)
#define g_LensScaleH_5bde58         RE_GLOBAL(float, 0x005bde58)
#define k_f_5bde5c                       RE_GLOBAL(float, 0x005bde5c)   // D11 auto-name (site src/game/explore.cpp:2452)
#define g_camAnglePitch             RE_GLOBAL(float, 0x005bde68)     // camera pitch angle (camera.cpp float view; screens.cpp define unused)
#define g_camAngleYaw               RE_GLOBAL(float, 0x005bde6c)     // camera yaw angle (same note)
// The two-level camera/mission-manager slot (RE_NOTES "THE 0x5bde80 TWO-LEVEL GLOBAL"):
// [0x5bde80] is the camera controller ("mgr"); the viewed fortress is [mgr] (double
// deref). msound.cpp called it g_SoundCameraFortress (listener floats at mgr+0x70/
#define g_pChronicle_5bb3f8         RE_GLOBAL(void *, 0x005bb3f8)    // CChronicleScreen instance (0x004f9473/0x004f94b2; tacmap.cpp same text)
// 0x74/0x78, 0x00522445: MOV EDX,[..]; ADD EDX,0x70; reads [EDX],[EDX+4],[EDX+8]).
// Camera record pool base (0xFC-byte records): stored/cleared 0x004abc14/1c, set
// from ESI 0x004acc71, reloaded per loop iteration 0x004be317; active camera
// controller = base + (int8)hdr+0x42 * 0xFC (0x004c4560-73).
#define g_pCameraBase_5bde7c        RE_GLOBAL(void *, 0x005bde7c)
// Camera controller POINTER slot (contents = CCameraController *, NULL-safe only after
// the 3D start; explore.cpp/camera.cpp read through it).
#define g_pCameraController_5bde80  RE_GLOBAL(CCameraController *, 0x005bde80)
#define g_pEditorCameraCtrl      RE_GLOBAL(SCameraCtrlM51 *, 0x005bde84)
#define g_fHexGridExtentZ_5bde88  RE_GLOBAL(const float, 0x005bde88)
#define g_5bde8c RE_GLOBAL(void *, 0x005bde8c)  // fortress VM -> +0xa0
#define g_fField_5bde90                 RE_GLOBAL(float, 0x005bde90)     // scriptvm.cpp:2587
#define g_5bdea0 RE_GLOBAL(int32_t, 0x005bdea0)  // mission VM -> +0xa4
#define g_5bdea4 RE_GLOBAL(void *, 0x005bdea4)  // fortress VM -> +0xa8 (AI object array, CEditorPlacedObject **)
#define g_bNetPlayerMask_5bdea8  RE_GLOBAL(uint8_t, 0x005bdea8)  // read 0x004b13f2
#define g_MissionScriptVM_5bdeac      RE_GLOBAL(void *, 0x005bdeac)       // CScriptVM_Ctor result @0x004d6f80 (savegame.cpp g_pScriptVMRaw view)
// The save pointer-fixup manager (struct CSavePointerFixupTable in savegame.h:55):
// stored during a load (0x004c455a), cleared at 0x004c44aa; every chunk handler
// reloads [0x005bdef0] itself (RE_NOTES D7).
#define g_fHexHalfWidth_5bdeb0    RE_GLOBAL(const float, 0x005bdeb0)
#define g_5bdeb4 RE_GLOBAL(int32_t, 0x005bdeb4)  // fortress VM -> +0xa4
#define g_5bdeb8 RE_GLOBAL(void *, 0x005bdeb8)  // mission VM -> +0xa0
#define g_5bdebc RE_GLOBAL(void *, 0x005bdebc)  // mission VM -> +0xac
#define g_5bdec4 RE_GLOBAL(void *, 0x005bdec4)  // fortress VM -> +0xac
#define g_5bdec8 RE_GLOBAL(void *, 0x005bdec8)  // fortress VM -> +0xb0 pCodeBase
#define g_5bded4 RE_GLOBAL(void *, 0x005bded4)  // mission VM -> +0xa8
#define g_5bded8 RE_GLOBAL(void *, 0x005bded8)  // mission VM -> +0xb0 pCodeBase
#define g_fHexRowStepZ_5bdee8     RE_GLOBAL(const float, 0x005bdee8)
#define g_SavePointerFixupTable_5bdef0 RE_GLOBAL(CSavePointerFixupTable *, 0x005bdef0)
// CSaveGameManager singleton (dialogs.cpp uses the raw pointer; savegame.h:174 has
// the typed CSaveGameManager* view as its own define, merged at that file's D task).
#define g_pSaveGameManager        RE_GLOBAL(void *, 0x005bdf1c)
// Embedded-texture degrade flags: set 1 together at 0x004c9f3a/0x004c9f3f when a frame
// upload failed; 0x004c8fdc load and 0x004c8ffd CMP gate the embedded-texture block in
// UnitFile_LoadMaterial (unit_texture2.cpp names).
#define g_EmbedDegrade1           RE_GLOBAL(int, 0x005bdfc8)
#define g_EmbedDegrade2           RE_GLOBAL(int, 0x005bdfcc)
// The DAVE archive object the modal dialogs load their images from (the object
// ITSELF at 0x005bb2b8; PUSH 0x5bb2b8 at 0x004fcba6; mpsetup.cpp calls it
// ADDR_DAVE_5bb2b8).
#define g_daveArchive             ((CDaveArchive *)0x005bb2b8)
// Fog/sky render plumbing (sky.h): DDraw BltFx blocks, the global fog object
// (screens.cpp g_fogTableManager view of the same slot) and the scenevis terrain
// exec-buffer pair.
#define g_SkyGroundBltFx                RE_GLOBAL(DDBLTFX_Re, 0x005be008)   // memset + dwSize 0x64 @0x004d6a00
// Current-material state (M059): material colour bytes (ftol of chunk dwords *255;
// byte stores MOV [0x005be0b8],AL at 0x004c8c97/0x004c8cab and 0x004c8e81/0x004c8e95)
// plus three FIFO triples {latest, previous, two-back} rotated on material insert at
// 0x004c9336-0x004c9387: the material's QI'ed texture2 interface (nd+0x8), the first
// entry's D3DTEXTUREHANDLE, and the mode/argA value. Reset to 0 by both DestroyList
// tails (0x004c8a4d-0x004c8a8f / 0x004c8bd1-0x004c8c13, incl. byte 0s of the colour
// bytes at 0x004cc2d5-0x004cc2dc).
#define g_ModelAssetPtrList_5be078      RE_GLOBAL(CPtrList, 0x005be078)
#define g_ModelList_Cursor    RE_GLOBAL(CPtrListNode *, 0x005be080)
#define g_ModelList_CursorIdx RE_GLOBAL(uint32_t, 0x005be088)
#define g_MatR                    RE_GLOBAL(unsigned char, 0x005be0b8)
#define g_MatG                    RE_GLOBAL(unsigned char, 0x005be0bc)
#define g_MatB                    RE_GLOBAL(unsigned char, 0x005be0c0)
#define g_CurMatTex0_5be0c8       RE_GLOBAL(void *, 0x005be0c8)
#define g_CurMatTex1_5be0cc       RE_GLOBAL(void *, 0x005be0cc)
#define g_CurMatTex2_5be0d0       RE_GLOBAL(void *, 0x005be0d0)
#define g_CurMatHandle0_5be0d8    RE_GLOBAL(void *, 0x005be0d8)
#define g_CurMatHandle1_5be0dc    RE_GLOBAL(void *, 0x005be0dc)
#define g_CurMatHandle2_5be0e0    RE_GLOBAL(void *, 0x005be0e0)
#define g_CurMatFlag0_5be0e8      RE_GLOBAL(void *, 0x005be0e8)
#define g_CurMatFlag1_5be0ec      RE_GLOBAL(void *, 0x005be0ec)
#define g_CurMatFlag2_5be0f0      RE_GLOBAL(void *, 0x005be0f0)
// Just past the three material columns (0x005be0c8..0x005be0f0): 0/1 flag written
// by LoadUnit_ReadModelSubNodeAndMaterials 0x004cd170 (004cd398 clears, 004cd3d7
// sets when a material's texture desc alpha != 1.0f; also read by 0x004cc540).
#define g_AlphaTexBlendActive_5be0f4 RE_GLOBAL(uint32_t, 0x005be0f4)
// Engine-global targets of GameOptions_ApplyToEngineGlobals (options.cpp): the LOD
// table and ground-tile-map fixed objects (MOV ECX,imm - the ADDRESS is the this
// pointer) and the fog mode dword stored before every 0x4d4e30 call.
#define g_LODTableInstance              ((void *)0x005be1b8)
#define g_FogModeGlobal                 RE_GLOBAL(int32_t, 0x005be290)
// 0x40-byte scratch of Mat4_MulAffineSafe 0x004d2c00 (mathtypes.h D6):
#define g_DefaultMatRaw         ((uint32_t *)(uintptr_t)0x005be298) // default D3DMATERIAL50 block (20 dwords;
#define g_nDefaultShadeMode     RE_GLOBAL(int32_t, 0x005be2e4)     // D3DSHADE_* for the default material
#define g_nNetSyncResult_5be2f0    RE_GLOBAL(int32_t, 0x005be2f0)  // written 0x004d037d/0x004d038a; ECX for Clock (0x004d0439); clock_fixes.cpp:7 names this the mission-state flag
#define g_WeatherFocusX_5be300     RE_GLOBAL(uint32_t, 0x005be300) // 0x004d0760; also the +0x0c slot's 4th arg (PUSH imm 0x004d0755)
#define g_WeatherFocusY_5be304     RE_GLOBAL(float,    0x005be304) // 0x004d076c (from g_DefaultWeatherCamY_589a84)
#define g_WeatherFocusZ_5be308     RE_GLOBAL(uint32_t, 0x005be308) // 0x004d0782
#define g_nAnimFrameIdx         RE_GLOBAL(int32_t, 0x005be310)      // 004d11d3
#define g_fKeyframeDt         RE_GLOBAL(float, 0x005be314)         // animTime - kf->fTime, clamped >= 0 (004d161c..162c)
#define g_nCurMeshGroupCount    RE_GLOBAL(int32_t, 0x005be324)      // 004d0e69
#define g_nCurDamageIdx         RE_GLOBAL(int32_t, 0x005be32c)      // 004d0e7e (dmgOffset/nLODs)
#define g_nCurLODOrGroupIdx     RE_GLOBAL(int32_t, 0x005be330)      // LOD index, then group index
#define g_pCurExecCmd           RE_GLOBAL(uint32_t *, 0x005be334)   // 004d1243..0126b
#define g_bSubNodeHidden        RE_GLOBAL(int32_t, 0x005be338)      // out arg of 0x004d1590 (004d0f7c)
#define g_MatModelCam           ((float *)(uintptr_t)0x005be340)    // world*view matrix (out of 0x004d0990; fog z)
#define g_pCurMeshGroupArray    RE_GLOBAL(SModelMeshGroup *, 0x005be380) // group array of the chosen LOD/damage
#define g_pCurAnimTexNode       RE_GLOBAL(SAnimTexPatchNode *, 0x005be388)
#define g_pCurAnimTexAsset      RE_GLOBAL(SAnimTexAsset *, 0x005be390)
#define g_MatSubNodeCam         ((float *)(uintptr_t)0x005be398)    // sub-node world*view matrix (+0x18 floats)
#define g_CurAnimMaterial       RE_GLOBAL(D3DMaterial50, 0x005be3d8) // 0x50-byte anim material block (004d11e2..ef)
#define g_hAnimTexHandle        RE_GLOBAL(uint32_t, 0x005be420)     // chosen frame's texture handle (004d1224)
#define g_nCurDamageOrNodeIdx   RE_GLOBAL(int32_t, 0x005be428)      // damage offset, then sub-node index
#define g_pCurModelAsset        RE_GLOBAL(CModelAsset *, 0x005be42c) // self->model_asset (004d0dfb)
#define g_MatKeyframeRot      ((float *)(uintptr_t)0x005be430)     // out matrix of Mat4_FromAxisAngle (004d1697 site, per PREP)
#define g_pCurKeyframe        RE_GLOBAL(SModelKeyframe *, 0x005be470) // current keyframe pointer
#define g_ExecBufDesc           RE_GLOBAL(D3DExecuteBufferDescRaw, 0x005be478) // Lock desc (dwSize 0x14, 004d114c)
#define g_pLockedExecBufData    RE_GLOBAL(void *, 0x005be488)       // desc.lpData written by Lock
#define g_bExecBufLocked        RE_GLOBAL(int32_t, 0x005be48c)      // 004d1144/01171
#define g_pCurSubNode           RE_GLOBAL(SModelSubNode *, 0x005be498) // 004d0f89
#define g_bEnableCustomColors_5be4a8   RE_GLOBAL(int32_t, 0x005be4a8)      // custom-color copy master switch
#define g_ShadowMatrixHandle RE_GLOBAL(uint32_t, 0x005be4e0)  // D3DMATRIXHANDLE of the shadow matrix (004d2697 one-shot gate)
#define g_ShadowScaleInit    RE_GLOBAL(int32_t, 0x005be4e4)   // one-shot flag for the two HScale/HMax float inits (004d2650)
#define g_ShadowHScale     RE_GLOBAL(float, 0x005be4e8)
#define g_ShadowHMax       RE_GLOBAL(float, 0x005be4ec)   // clamp for the shadow lift
#define g_ShadowColorFlag    RE_GLOBAL(int32_t, 0x005be4f0)   // vertex color 0x60000000 vs white; first half of the alpha-blend gate
#define g_ShadowAlphaFlag    RE_GLOBAL(int32_t, 0x005be4f4)   // second half of the alpha-blend gate (tested twice: 004d276f / 004d28b7)
#define g_ShadowMaterial  RE_GLOBAL(void *, 0x005be4f8)                  // shared shadow IDirect3DMaterial2
#define g_ShadowMatHandle    RE_GLOBAL(uint32_t, 0x005be4fc)  // material handle written by Shadow_EnsureSharedMaterial (0x004d2410 vt[6])
#define g_nShadowRendererCount RE_GLOBAL(int32_t, 0x005be500)   // live ShadowRenderer count (INC 004d1a34, DEC 004d1a6b)
#define g_Mat4AffineTmp               ((float *)(uintptr_t)0x005be528)
#define g_FogTableManager_5be600        ((void *)0x005be600)                // ECX of 0x004d4e30 @0x004d6f80
#define g_GroundFogObject               g_FogTableManager_5be600            // terrain.cpp:159, world.cpp:895/1336/1464
#define g_bFogStateDirty_5be608    RE_GLOBAL(int32_t, 0x005be608)  // gate 0x004d038f, cleared 0x004d03b7
#define g_n_5be610                       RE_GLOBAL(int32_t, 0x005be610)   // D11 auto-name (site src/selftest/st_terrain.cpp:111)
#define g_n_5be61c                       RE_GLOBAL(int32_t, 0x005be61c)   // D11 auto-name (site src/selftest/st_terrain.cpp:112)
#define g_ShadowInvert     RE_GLOBAL(int32_t, 0x005be620) // mode 2: gate = 0xff - ramp
#define g_HorizonDist_5be624            RE_GLOBAL(float, 0x005be624)        // component.cpp g_ViewRadius, projectile.h g_AttractRadius views
#define g_ShadowDistBase   RE_GLOBAL(float, 0x005be62c)   // (dist2 - base) * scale -> ramp index
#define g_ShadowDistScale  RE_GLOBAL(float, 0x005be630)
#define g_pTerrainInitExecBuf_5be634    RE_GLOBAL(IDirect3DExecuteBufferRaw *, 0x005be634)
#define g_pDefaultStateExecBuf_5be638   RE_GLOBAL(void *, 0x005be638)        // execute #2 buf (0x00431ace)
#define g_bTerrainInitExecBufRun_5be63c RE_GLOBAL(int32_t, 0x005be63c)
#define g_ShadowRamp       ((uint32_t *)(uintptr_t)0x005be640) // 0x60 dwords, only low byte used; const dropped D11 s161 (self-test fills it)
#define g_SkyFogBltFx                   RE_GLOBAL(DDBLTFX_Re, 0x005ca818)
#define g_SkyClearColorRaw              RE_GLOBAL(uint32_t, 0x005ca888)     // palette idx / 16-bit colour before mask
#define g_SkyClearBltFx                 RE_GLOBAL(DDBLTFX_Re, 0x005d4940)   // copy of g_SkyFogBltFx (@0x004d6a00)
// Extension-list buffer handed to File_ResolveAssetPath by the sky palette loader
// (PUSH 0x005d49b8 at 0x004d693f inside 0x004d68f0; get_xrefs_to this session: dialog
// ctors and the file code call File_ResolveAssetPath (0x004d3f90) with 0x005d49b8/0x005d49bc to append the
// NULL-initialised .bss list; msound's sound-specific counterpart is g_SoundExtList).
#define g_ExtListBuf_5d49b8             ((const void *)0x005d49b8)
// Weather particle system (sky.h chunk 3/M029): the active system slot (savegame.h
// g_pActiveWeatherSystem void* view), its LUT-built flag and the 360-entry sin/cos
// table (sky.h g_SinCosLUT read view / g_WeatherSinCosLut write view of ONE buffer).
#define ADDR_MenuResDirList     0x5d49bc   // 1st stack arg of 0x4d3f90 (0x4ef265)
#define g_GroundInstancePtr_5d49c0       RE_GLOBAL(uint32_t, 0x005d49c0)
#define g_ActiveWeatherSystem_5e0a44    RE_GLOBAL(CWeatherParticleSystem *, 0x005e0a44) // destroyed/created @0x004d82d0..0x004d83c1
#define g_WeatherLutBuilt               RE_GLOBAL(int32_t, 0x005e0a48)      // ==0 -> Ctor (re)builds the sin/cos LUT, then sets 1
#define g_SinCosLUT_5e0a50              ((SinCosEntry *)0x005e0a50)         // EBX*8 index @0x004d7e0b/0x004d7e25; build loop 0x004d85de..
// Horizon render state (sky.h):
#define g_pSceneVisInstance        ((CSceneVisibilityManager *)(uintptr_t)0x005e1590) // MOV ECX,0x5e1590 at 0x004d06cc/0x004d06e1 (scenevis.cpp:643)
#define g_fClipHalfH_5e15c8         RE_GLOBAL(float, 0x005e15c8)
#define g_fClipHalfW_5e15cc         RE_GLOBAL(float, 0x005e15cc)
#define g_fClipFar_5e15d0           RE_GLOBAL(float, 0x005e15d0)
#define g_fClipNormH_5e15d4         RE_GLOBAL(float, 0x005e15d4)
#define g_fClipNormW_5e15d8         RE_GLOBAL(float, 0x005e15d8)
#define g_fClipNegNormH_5e15dc      RE_GLOBAL(float, 0x005e15dc)
#define g_fInvViewMat00_5e15e0      RE_GLOBAL(float, 0x005e15e0)
#define g_fInvViewMat01_5e15e4      RE_GLOBAL(float, 0x005e15e4)
#define g_fInvViewMat02_5e15e8      RE_GLOBAL(float, 0x005e15e8)
#define g_fInvViewMat10_5e15ec      RE_GLOBAL(float, 0x005e15ec)
#define g_fInvViewMat11_5e15f0      RE_GLOBAL(float, 0x005e15f0)
#define g_fInvViewMat12_5e15f4      RE_GLOBAL(float, 0x005e15f4)
#define g_fInvViewMat20_5e15f8      RE_GLOBAL(float, 0x005e15f8)
#define g_fInvViewMat21_5e15fc      RE_GLOBAL(float, 0x005e15fc)
#define g_fInvViewMat22_5e1600      RE_GLOBAL(float, 0x005e1600)
#define g_fListenerPosX_5e1604      RE_GLOBAL(float, 0x005e1604)
#define g_fListenerPosY_5e1608      RE_GLOBAL(float, 0x005e1608)
#define g_fListenerPosZ_5e160c      RE_GLOBAL(float, 0x005e160c)
#define g_fCullFarDist_5e1610       RE_GLOBAL(float, 0x005e1610)
#define g_fCullConeRadius_5e1614    RE_GLOBAL(float, 0x005e1614)
#define g_fCullSphereRadius_5e1618  RE_GLOBAL(float, 0x005e1618)
#define g_nCullGridSpan_5e161c      RE_GLOBAL(int32_t, 0x005e161c)
#define g_IsHorizonVisible              RE_GLOBAL(int32_t, 0x005e1624)
#define g_HorizonProjectedY             RE_GLOBAL(float, 0x005e1628)
// The fixed ground-tile-map object (MOV ECX,0x5e2308 @0x4f4452, options.cpp; same
// ECX convention as g_LODTableInstance).
#define g_GroundTileMapInstance         ((void *)0x005e2308)
#define g_GroundVisibleSet      ((void *)(uintptr_t)0x005e236c)     // thiscall self of 0x0045f4d0 (MOV ECX 004d0c1b)
#define g_GroundClearColorRGB           RE_GLOBAL(uint32_t, 0x005e23c8)     // >>16/>>8/&0xff split @0x004d6a00
#define g_HorizonFillMode               RE_GLOBAL(int32_t, 0x005e23cc)      // ==2 -> two-band fill (0x004d70c0)
// SceneVis manager state (scenevis.cpp, chunk asm sites quoted in the names' comments):
#define g_bUseHardware3DOr16Bit  RE_GLOBAL(int32_t, 0x005e240c)
#define g_nRenderedVisibilityNodes_5e2444 RE_GLOBAL(int32_t, 0x005e2444)
#define g_pDefaultPropMatExecBuf_5e2448  RE_GLOBAL(IDirect3DExecuteBufferRaw *, 0x005e2448)
#define g_bNoPropBinning_5e244c          RE_GLOBAL(int32_t, 0x005e244c)     // != 0: skip the static-prop binning (0x004da678/0x004da7e3)
// ---- LZH decompressor state (BSS; every address is a direct memory operand in the
// 0x004dcfc0..0x004dd8xx asm, e.g. 66 8B 15 D0 94 5E 00 = MOV DX,[0x005e94d0]). ----
#define g_LzhOutBufAlloc        RE_GLOBAL(uint8_t *, 0x005e249c)
#define g_LzhOrigSize           RE_GLOBAL(uint32_t, 0x005e24a4)
#define g_LzhLeft               ((uint16_t *)0x005e24b8)
#define g_LzhOutBufPtr          RE_GLOBAL(uint8_t *, 0x005e2cb0)
#define g_LzhBlockSize          RE_GLOBAL(uint16_t, 0x005e34b4)
#define g_LzhPtLen              ((uint8_t *)0x005e34b8)
#define g_LzhCompSize           RE_GLOBAL(int32_t, 0x005e3508)
#define g_LzhCTable             ((uint16_t *)0x005e3510)
#define g_LzhRight              ((uint16_t *)0x005e5518)
// Write-notify listener array (VFS_NotifyWrite 0x004de2c0 walks 0x005e5d18..0x005e5d28,
// 4 slots; the end is the same address as g_LzhSubBitBuf below).
#define g_VFSWriteListeners_5e5d18  ((void **)0x005e5d18)
// Arithmetic-code bit accumulator. The asm writes it with 16-bit operands (66 ..) while
// some loads use the 32-bit form; the 16-bit view matches every store. It also sits at
// the one-past-end of g_VFSWriteListeners_5e5d18 (two views of one address).
#define g_LzhSubBitBuf          RE_GLOBAL(uint16_t, 0x005e5d28)
#define g_LzhInPtr              RE_GLOBAL(uint8_t *, 0x005e6d38)
#define g_LzhBitBuf             RE_GLOBAL(uint16_t, 0x005e6d3c)
#define g_LzhPtTable            ((uint16_t *)0x005e6fa0)
#define g_LzhDecodeIndex        RE_GLOBAL(uint16_t, 0x005e71a0)
#define g_LzhCLen               ((uint8_t *)0x005e72c8)
#define g_LzhCompBuf            RE_GLOBAL(uint8_t *, 0x005e74c8)
#define g_LzhDictBuf            ((uint8_t *)0x005e74d0) // 0x2000-byte sliding window, ends at 0x005e94d0
#define g_LzhBitCount           RE_GLOBAL(int16_t, 0x005e94d0)
// Read-notify listener array (VFS_NotifyRead 0x004de290 walks 0x005e94d8..0x005e94e8,
// 4 slots; VFS_AddListener 0x004de2f0 / VFS_RemoveListener 0x004de310 use the same range).
#define g_VFSReadListeners_5e94d8   ((void **)0x005e94d8)
#define g_pFileManager_5eaec0   RE_GLOBAL(void *, 0x005eaec0)   // the CFileManager singleton (vfs.h has g_pFileManager, msound.cpp had g_FileManager)
#define g_LzhDecodeCount        RE_GLOBAL(int16_t, 0x005eaec4)  // immediately behind the manager slot
// ---- D5 (input/fastkey/fastmouse/cursor) 2026-11-02: the FastKey keyboard library tables
// (src/game/fastkey.cpp: hook-written live state, per-frame cur/prev, accumulators acc/accPrev
// and the (key,flags) byte ring; frame step 0x004e0980) and the CInputMapper views of the same
// slots (input.h/input.cpp 0x004e46e0/0x004e4780/0x004e4830: "raw" = cur 0x5ee1a0,
// "released latch" = acc 0x5ee3b8, "pressed latch" = accPrev 0x5ee4b8, "latch mask" = prev
// 0x5ee5c0, g_KeyTable5ee0a0 = live 0x5ee0a0). One canonical name per slot; the input.h names
// are gone. KeyTable is the array type, so NAME[k] is the byte view and &NAME its address
// (asm reads the tables with byte operands, e.g. MOV [EAX+0x5ee0bb] zeroes live[0x1b]). ----
typedef uint8_t KeyTable[256];
#define g_LogHandle_5eaf34               RE_GLOBAL(int32_t, 0x005eaf34)  // pushed as arg1 of the NullSub_00403f60 call at 0x0045a8bc
#define g_KeyOwner                RE_GLOBAL(uint32_t, 0x005ee05c)  // FK_SetOwner 0x004e0060: MOV [0x5ee05c],ECX
#define g_KeyQueueRead_5ee090     RE_GLOBAL(uint8_t, 0x005ee090)   // key queue read index (FK_PopKey 0x004e0a80)
#define g_KeyQueueWrite_5ee094    RE_GLOBAL(uint8_t, 0x005ee094)   // key queue write index (FK_KeyDown 0x004e08f0)
#define g_KeyLive_5ee0a0          RE_GLOBAL(KeyTable, 0x005ee0a0)  // hook-written key state (was fastkey g_KeyLive / input.h g_KeyTable5ee0a0)
#define g_KeyFlagA_5ee0b0         RE_GLOBAL(uint8_t, 0x005ee0b0)   // != 0: key flags become 0x81 instead of 1
#define g_KeyFlagRight_5ee0b1       RE_GLOBAL(uint8_t, 0x005ee0b1)   // right-click key byte (fastkey.cpp g_KeyFlagRight)
#define g_KeyFlagMid_5ee0b2       RE_GLOBAL(uint8_t, 0x005ee0b2)   // != 0: flags |= 0x40
// Scroll/page key state bytes read by ProcessMainDialogInput (0x005064e8-0x00506551
// operand bytes in decomp/strat_all.asm) and the menu.cpp-named key flags:
#define g_keyPageUp_5ee0c1      RE_GLOBAL(uint8_t, 0x005ee0c1)
#define g_keyPageDown_5ee0c2    RE_GLOBAL(uint8_t, 0x005ee0c2)
#define g_keyUp_5ee0c6          RE_GLOBAL(uint8_t, 0x005ee0c6)
#define g_keyDown_5ee0c8        RE_GLOBAL(uint8_t, 0x005ee0c8)
#define g_KeyCur_5ee1a0           RE_GLOBAL(KeyTable, 0x005ee1a0)  // per-frame current state (was g_KeyCur / input.h g_RawKeyStateTable)
#define g_byte_5ee1ad           RE_GLOBAL(uint8_t, 0x005ee1ad)   // screens.cpp:436 (key gate)
#define g_KeyFlag_5ee1bb        RE_GLOBAL(uint8_t, 0x005ee1bb)   // menu.cpp:2173 (dialogs g_byte_5ee1bb)
#define g_byte_5ee1c3            RE_GLOBAL(uint8_t, 0x005ee1c3)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_byte_5ee1c4            RE_GLOBAL(uint8_t, 0x005ee1c4)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_byte_5ee1e3            RE_GLOBAL(uint8_t, 0x005ee1e3)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_byte_5ee1ee            RE_GLOBAL(uint8_t, 0x005ee1ee)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_KeyQueue_5ee2a8         RE_GLOBAL(KeyTable, 0x005ee2a8)  // (key,flags) byte ring of 256 (was fastkey g_KeyQueue)
#define g_KeyAcc_5ee3b8           RE_GLOBAL(KeyTable, 0x005ee3b8)  // key-press accumulator (was g_KeyAcc / input.h g_KeyReleasedLatchTable)
#define g_KeyAccPrev_5ee4b8       RE_GLOBAL(KeyTable, 0x005ee4b8)  // previous acc (was g_KeyAccPrev / input.h g_KeyPressedLatchTable)
#define g_byte_5ee4c5           RE_GLOBAL(uint8_t, 0x005ee4c5)   // screens.cpp:435
#define g_KeyFlag_5ee4d3        RE_GLOBAL(uint8_t, 0x005ee4d3)   // menu.cpp:2172 (dialogs g_byte_5ee4d3)
#define g_byte_5ee4db            RE_GLOBAL(uint8_t, 0x005ee4db)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_byte_5ee4dc            RE_GLOBAL(uint8_t, 0x005ee4dc)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_byte_5ee4fb            RE_GLOBAL(uint8_t, 0x005ee4fb)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_byte_5ee506            RE_GLOBAL(uint8_t, 0x005ee506)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_KeyPrev_5ee5c0          RE_GLOBAL(KeyTable, 0x005ee5c0)  // previous cur state (was g_KeyPrev / input.h g_KeyLatchMaskTable)
#define g_byte_5ee5cd           RE_GLOBAL(uint8_t, 0x005ee5cd)   // screens.cpp:434 (Esc gate)
#define g_KeyFlag_5ee5db        RE_GLOBAL(uint8_t, 0x005ee5db)   // menu.cpp:2171 (dialogs g_byte_5ee5db, Enter gate)
#define g_byte_5ee5e3            RE_GLOBAL(uint8_t, 0x005ee5e3)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_byte_5ee5e4            RE_GLOBAL(uint8_t, 0x005ee5e4)   // keyboard gate byte (encyclopedia/chronicle input paths)
#define g_byte_5ee603            RE_GLOBAL(uint8_t, 0x005ee603)   // keyboard gate byte (encyclopedia/chronicle input paths)
// ---- D10 (screens.cpp) 2026-11-01: the Fortress Yard / Encyclopedia / Chronicle
// screen globals. String contents decoded from original/strat.exe with
// scratch/probe.py this session; data tables at their screens.cpp use-site notes. ----
#define g_byte_5ee60e            RE_GLOBAL(uint8_t, 0x005ee60e)   // keyboard gate byte (encyclopedia/chronicle input paths)
// FastKey library handles/counters (fastkey.cpp D5; FK_Init 0x004e0350 guard on the hook,
// SetWindowsHookExA WH_KEYBOARD; FK_FrameStep 0x004e0980 rotates tables with the frame):
#define g_KeyHook               RE_GLOBAL(HHOOK, 0x005ee6cc)      // WH_KEYBOARD hook handle
#define g_KeyInitCount          RE_GLOBAL(int32_t, 0x005ee6d0)    // keyboard init refcount (max(n,0)+1)
#define g_KeyFrame_5ee6d4       RE_GLOBAL(uint32_t, 0x005ee6d4)   // key frame counter (was fastkey g_KeyFrame / st fk_Frame)
// FastMouse records (fastmouse.cpp D5; the MouseRec/ClickSet struct types are defined
// locally in each TU that uses these names - fastkey.cpp, fastmouse.cpp, st_fastmouse.cpp):
#define g_LastRight             RE_GLOBAL(MouseRec, 0x005ee6d8)   // last right-button event record
#define g_AccMiddle             RE_GLOBAL(ClickSet, 0x005ee6f0)   // middle-button click accumulator
#define g_LastLeft              RE_GLOBAL(MouseRec, 0x005ee708)   // last left-button event record
// Left-click snap record fields: fastmouse.cpp struct ClickSet (18 B, press/release/
// dbl each {mods,x,y}) lives at 0x005ee710 (g_SnapLeft there); menu.cpp:2830-2832 read
// the press fields as byte/WORD/WORD. RE_NOTES D9: same slot, three views.
#define g_SnapPressMods_5ee710      RE_GLOBAL(unsigned char, 0x005ee710)

#define g_SnapPressX_5ee712         RE_GLOBAL(unsigned short, 0x005ee712)

#define g_SnapPressY_5ee714         RE_GLOBAL(unsigned short, 0x005ee714)

// FastMouse queue and the remaining records (fastmouse.cpp D5; queue_event 0x004e1350
// writes [EAX*6+0x5ee778], FM_PopEvent 0x004e1940 reads with the read byte):
#define g_MouseQueueWrite_5ee724    RE_GLOBAL(uint8_t, 0x005ee724)  // mouse queue write index (was fastmouse g_EventQueueIdx / fastkey g_MouseQueueWrite)
#define g_SnapRight                 RE_GLOBAL(ClickSet, 0x005ee730)  // R snapshot (getters 0x4e1800/0x4e18f0)
#define g_SnapMiddle                RE_GLOBAL(ClickSet, 0x005ee750)  // M snapshot (0x4e17b0/0x4e18a0)
#define g_LastMiddle                RE_GLOBAL(MouseRec, 0x005ee768)  // last middle-button event record
#define g_MouseLive                 RE_GLOBAL(MouseRec, 0x005ee770)  // live mouse record {type,mods,x,y} (FM_RecordMouseEvent 0x4e0ec0)
#define g_EventQueue                ((MouseRec *)0x005ee778)         // 256-entry mouse event ring
#define g_AccRight                  RE_GLOBAL(ClickSet, 0x005eed80)  // R click accumulator
#define g_AccLeft                   RE_GLOBAL(ClickSet, 0x005eed98)  // L click accumulator
#define g_MouseQueueRead_5eedb4     RE_GLOBAL(uint8_t, 0x005eedb4)   // mouse queue read index (was g_EventQueueCap / g_MouseQueueRead)
#define g_MouseHook                 RE_GLOBAL(HHOOK, 0x005eedb8)     // WH_MOUSE hook handle (FM_Init 0x4e0c90, FM_MouseHook 0x4e0e70)
#define g_MouseInitCount            RE_GLOBAL(int32_t, 0x005eedbc)   // mouse init refcount
#define g_MouseFrame_5eedc0         RE_GLOBAL(uint32_t, 0x005eedc0)  // mouse frame counter (was fastmouse g_FrameCounter)
// DirectInput joystick slots (input.h/input.cpp D5; device written by the enum callback
// 0x004e39e0, caps copied 11 dwords into CJoystickInput::devCaps @0x004e3cd0):
#define g_pDIJoystickDevice         RE_GLOBAL(IDirectInputDevice2A *, 0x005eedf8)
#define g_DIJoystickDevCaps         RE_GLOBAL(StratDIDEVCAPS, 0x005eee00)

// CJoystickInput object (menu.cpp names it with that struct type and reads +0x08/
// +0x0c; options.cpp writes its first byte from Options.unknown_150 at 0x4f46e9 —
// this file's view is the byte, noted in RE_NOTES).
#define g_JoystickInputObj      RE_GLOBAL(uint8_t, 0x005eee30)
#define g_uJoystickButtons_5eee3c   RE_GLOBAL(uint32_t, 0x005eee3c)
#define g_hJoystickWnd          RE_GLOBAL(HWND, 0x005eee6c)  // CJoystickInput_InitializeDirectInputJoystick stores hWnd (input.h D5)
// Active keyboard scancode lookup table, 256 bytes (options.h name; input.h's
// g_KeyRemapTable define for this address was removed by D5, its users use this name).
// Array form (a RE_GLOBAL with an array type cannot be cast in-place).
#define g_ActiveKeymap          ((uint8_t *)0x005eeeb0)
// Demo-cursor target WORDs (0x004e6950 MOVSX reads) and the fixed keyboard-hook
// manager OBJECT (this = the ADDRESS, menu.cpp:594/961):
#define g_DemoCursorTargetY_5eefb0  RE_GLOBAL(int16_t, 0x005eefb0)

#define g_DemoCursorTargetX_5eefb4  RE_GLOBAL(int16_t, 0x005eefb4)

#define g_pKeyHookMgr_5eefc8        ((void *)0x005eefc8)

// 4-slot alternate (replayed/net) input buffer (input.h D5; shifted by
// CInputMapper_UpdateMappedKeyTable 0x004e4752, written by scriptvm ops 0xf7-0xfa):
#define g_pMouseHookMgr_5eefd0      ((void *)0x005eefd0)             // FM_FrameSnapshot this (0x00424696)
#define g_AltInputLive            (&RE_GLOBAL(uint8_t, 0x005eefdc))
#define g_AltInputFrameCurr       (&RE_GLOBAL(uint8_t, 0x005eefe8))
#define g_AltInputFramePrev       (&RE_GLOBAL(uint8_t, 0x005eefec))
#define g_bUseAltInputBuffer      RE_GLOBAL(int32_t, 0x005eeffc)  // != 0: use the alt buffer (scriptvm op 0xf6)

// The two Options instances (menu.cpp's GameOptions* views g_OptionsLive/g_OptionsEdit;
// options.h typed them RE_GLOBAL(Options, ...) but the type is not visible to all
// users, so the slot address is exposed as void* here and field views cast at use).
#define g_OptionsLive_5ef048    ((void *)0x005ef048)             // live options
// Volume-table indices (operand addresses from the decomp/strat_all.asm operand lines
// quoted at each site; values not asserted):
#define g_SoundSfxVolIdx        RE_GLOBAL(int32_t, 0x005ef064)  // MOV EAX,[..] at 0x005223f5, table add at 0x005225ea
#define g_SoundVoiceVolIdx      RE_GLOBAL(int32_t, 0x005ef068)  // first instruction of 0x005221c0 (a1 68f05e00)
#define g_MusicVolumeIdx_5ef06c RE_GLOBAL(int32_t, 0x005ef06c)  // read at 0x0051ffbf/0x004ab934 (also g_bMusicEnabled elsewhere)
#define g_WeatherDetailLevel            RE_GLOBAL(int32_t, 0x005ef178)      // ==2 -> enabled(+0x04)=1 @0x004d8457
#define g_DisplayModeSetting_5ef188 RE_GLOBAL(int32_t, 0x005ef188)   // options.cpp screen-mode index 0..2
#define g_MaxSoundNodes         RE_GLOBAL(int32_t, 0x5ef18c)    // compared at 0x005201c9
// Edit copy of the options block and the options/file dialog page object (dialogs.cpp
// Options_Load/Save `this`; menu.cpp:2048 "value; NO null guard at 0x00508291"):
#define g_OptionsEdit_5ef1b0    ((void *)0x005ef1b0)             // edit copy (menu.cpp:2047)
#define g_pOptionsPage_5ef318   RE_GLOBAL(void *, 0x005ef318)    // CMenuPage* of the options page
// Options-menu key-capture widget, hover tooltip object and its dwell start
// (GetTickCount via IAT 0x600504); menu.cpp M036:
#define g_pKeyCaptureWidget_5ef31c  RE_GLOBAL(KeyBindWidget *, 0x005ef31c)

// The tooltip box object (created 0x004e8f02; sprite.h typed view).
#define g_TooltipBox            RE_GLOBAL(CTooltipBox *, 0x005ef320)
#define g_pHoverTooltip_5ef324      RE_GLOBAL(CTooltipBox *, 0x005ef324) // created 0x004e90e0, destroyed 0x004e90a0

#define g_HoverStartTick_5ef328     RE_GLOBAL(uint32_t, 0x005ef328)

// Menu-background cloud scratch and the tour-narration flag (the registry-backed
// "Show Tutorial Menu" byte of the menu.cpp:6-22 block):
#define g_nCloudOverflow_5efd10     RE_GLOBAL(int32_t, 0x005efd10)   // (0x50907d)

#define g_bSpeaking_5efd7c          RE_GLOBAL(uint8_t, 0x005efd7c)   // != 0: tour narrating (gates 0x50929a, 0x509f10)

// Runtime-composed CD base-path buffer; the D3D viewport tail object
// (0x004e68db passes its ADDRESS); CSmackMoviePlayer_InitDisplayAndSurfaces arg3 slot; work surface of
// blit modes 7/8; the flag toggled beside g_nBlitPage; the two CreateD3DViewport
#define kFortSearchDirs_566e90                   ((const void **)0x00566e90)   // {".\\forts\\Fort", ".\\forts\\general", 0} (0x004f871b File_ResolveAssetPath)
// size args (menu.cpp:351/352):
#define g_fogOfWarDirty_5efe08      RE_GLOBAL(int32_t, 0x005efe08)   // set by 0x0050e110 (e110 tail)
#define g_SmackWindows             ((SmackWindowSlot *)(uintptr_t)0x005eff18)
#define g_szCdPrefix_5f0000         ((char *)0x005f0000)

// CD-ROM game-disc state (CFileManager_OpenCdFile path): g_cdRomDriveReady is the name
// menu.cpp:5607/screens.cpp:363 use (body identical to menu.cpp's); the drive letter is
// MOVSX'd at 0x004dde7c.
#define kStr_5f0058                      ((const char **)(uintptr_t)0x005f0058u)   // D11 auto-name (site src/game/smack_player.cpp:1314)
#define g_cdRomDriveReady_5f00bc RE_GLOBAL(uint8_t, 0x005f00bc) // set by CDRom_InitAndVerifyGameDisc 0x00522bd0
#define g_CdDriveLetter         RE_GLOBAL(int8_t, 0x005f00c0)
// PCX loader scratch (image/pcx.cpp 0x00539150): `MOV dword ptr [0x005f0704],0x539540`
// then eleven `CALL dword ptr [0x005f0704]` in the same body (decomp/strat_all.asm
// 408406..408478) - an indirect-call slot holding ImageStream_ReadUInt16LE's address.
#define g_DefaultCodePage RE_GLOBAL(UINT, 0x005f0440)
#define g_LocaleSupport   RE_GLOBAL(int, 0x005f0700)   // 0 = unknown, 1 = W works, 2 = A only
#define g_PcxIndirectCallFn_5f0704 RE_GLOBAL(uint32_t, 0x005f0704)
// PCX RLE carry-over between scanlines (byte operands at 0x00539270):
#define g_PcxRleCount           RE_GLOBAL(uint8_t, 0x005f070c)
#define g_PcxRleValue           RE_GLOBAL(uint8_t, 0x005f0710)
// GIF LZW decoder tables (image/gif.cpp 0x00539270-side bodies; 0x4000 bytes each):
#define g_GifPrefixTable        ((uint16_t *)0x005f0718)
#define g_GifSuffixTable        ((uint16_t *)0x005f4718)
#define g_GifPixelStack         ((uint16_t *)0x005f8718)
// GIF block/bit reader state (four uint32 scratch globals, .bss):
#define g_GifByteIndex          RE_GLOBAL(uint32_t, 0x005fc718)
#define g_GifBlockLen           RE_GLOBAL(uint32_t, 0x005fc71c)
#define g_GifBitCount           RE_GLOBAL(uint32_t, 0x005fc720)
#define g_GifCurrentByte        RE_GLOBAL(uint32_t, 0x005fc724)
// The system palette (256 entries @0x004d67e0 loop to 0x005fcf81; unit_texture3.cpp
// g_PaletteScratch is the same table seen as raw scratch), and the palettization flag
// that selects the palette vs 16-bit sky paths.
// Set while SetDisplayMode runs (window procedure ignores activation messages; strat.h D6):
#define g_BufferWidth                   RE_GLOBAL(int32_t, 0x005fc728)  // width passed to buffer creation
#define g_BufferHeight                  RE_GLOBAL(int32_t, 0x005fc72c)
#define g_D3DAppInitCallback      RE_GLOBAL(void *, 0x005fc730)
#define g_D3DAppInitialized       RE_GLOBAL(int, 0x005fc734)
#define g_D3DAppCallbackDepth   RE_GLOBAL(int, 0x005fc738)  // INC @0x00428a20-21, DEC path 0x004289e0
#define g_D3DAppFrontDirtyCount_5fc73c   RE_GLOBAL(int, 0x005fc73c)
#define g_DDClipper                     RE_GLOBAL(IDirectDrawClipper *, 0x005fc740) // first load at 0x00420956
#define g_SavedSystemPalette   ((PALETTEENTRY *)0x005fc760)     // 256 entries saved at startup
#define g_InModeSwitch                  RE_GLOBAL(int, 0x5fcb60)
#define g_SystemPalette_5fcb80          ((PaletteEntryRGBA *)0x005fcb80)
#define g_D3DAppBackDirtyRects    RE_GLOBAL(RectList30, 0x005fcf80)
#define g_D3DAppErrorBuf          RE_GLOBAL(ErrBuf256, 0x005fd160)
#define g_D3DAppDestroyCallback   RE_GLOBAL(void *, 0x005fd260)
#define g_D3DAppDestroyContext    RE_GLOBAL(void *, 0x005fd264)
#define g_IsPalettizedMode              RE_GLOBAL(int32_t, 0x005fd268)
// Last DirectDraw/D3D HRESULT scratch (strat.h local define; body kept token-identical
// so TUs including both compile without a redefinition warning - texture_restore.cpp).
#define g_DDResult     RE_GLOBAL(HRESULT, 0x5fd26c)
// The D3D interface slots: the d3d/world param (MOV EAX,[0x5fd484] @0x004d8db4; sky
// passes it as ctor arg 1 @0x004d8369/0x004d83ae under the name g_D3D2), the
// immediate-mode context, the device wrapper object (62 xrefs; written by
// D3DApp_CreateWindowAndDevice/CreateD3DDevice; its vtable+0x44 loads a 4x4 matrix at
#define kStrRdataScrubBin_56c938                   ((const char *)0x0056c938)   // "rdata\\scrub.bin"
// 0x004c80a0 case 6; renderqueue g_D3DDevice and sky g_D3DDevice1 were names for it -
// msound.cpp g_D3DDevice names the DIFFERENT slot 0x005fd488) and the render context
// (sky g_D3DDevice2; render-state slot +0x5c call (self,0x2b,fill)).
#define g_PaletteAttached               RE_GLOBAL(int32_t, 0x005fd270)  // =1 at 0x004213f6 after palette attach
#define g_D3DAppBackDirtyCount_5fd274    RE_GLOBAL(int, 0x005fd274)
#define g_D3DAppSavedWinWidth     RE_GLOBAL(int, 0x005fd278)
#define g_D3DAppSavedWinHeight    RE_GLOBAL(int, 0x005fd27c)
#define g_D3DAppFrontDirtyRects   RE_GLOBAL(RectList30, 0x005fd280)
#define g_D3DAppInitContext       RE_GLOBAL(void *, 0x005fd460)
#define g_D3DAppHwnd              RE_GLOBAL(HWND, 0x005fd480)
#define g_pWorldParam_5fd484            RE_GLOBAL(void *, 0x005fd484)
#define g_pD3DContext_5fd488            RE_GLOBAL(void *, 0x005fd488)       // msound.cpp also calls this slot g_D3DDevice
#define g_pD3DDevice_5fd48c             RE_GLOBAL(IDirect3DDeviceRaw *, 0x005fd48c) // GetCaps vtable +0x10 RET 0xc @0x004d6a00 (scenevis.h type)
#define g_pRenderContext_5fd490         RE_GLOBAL(void *, 0x005fd490)
#define g_pD3DRenderer_5fd494       RE_GLOBAL(void *, 0x005fd494)

#define g_PreviewRenderer_5fd498  RE_GLOBAL(void *, 0x005fd498)
#define g_NumDrivers_5fd49c      RE_GLOBAL(int, 0x005fd49c)
#define g_CurrDriver      RE_GLOBAL(int, 0x005fd4a0)
#define g_RGBDriver       RE_GLOBAL(int, 0x005fd4a4)
#define g_D3DAppDrivers   ((D3DAppDriverInfo *)0x005fd4a8) // RE_GLOBAL can't cast to array type
#define g_D3DDrivers                    ((D3DDriverInfo *)0x005fd540) // RE_GLOBAL can't cast to array type
#define g_ThisDriver            RE_GLOBAL(D3DAppDriverInfo, 0x005fdb38) // REP MOVSD 0x54 from 0x00423855
#define g_FogMode_005fdba0              RE_GLOBAL(int32_t, 0x005fdba0)      // ==2 -> GetCaps fogGray 0xc0 test @0x004d6a00
#define g_IsSoftwareRenderer_5fdc74     RE_GLOBAL(int32_t, 0x005fdc74)      // ==0 gate on the device2 render-state call (unit_texture2/3 g_VidmemUpgrade view)
#define g_Flag5fdc7c                    RE_GLOBAL(int32_t, 0x005fdc7c)      // I122 (asm 004cd13c..4b): !=0 -> 1 written as a dword into the execute-buffer stream by LoadUnit_EmitPostRenderStateInstructions; meaning unknown (kept raw)
// CSceneRenderQueue: the value passed with render state 0x15, read at call time.
#define g_NumTextureFormats     RE_GLOBAL(int, 0x005fdc88)              // 0x00423abe/0x00423ae1
#define g_CurrTextureFormat     RE_GLOBAL(int, 0x005fdc8c)              // 0x00423b31
#define g_TextureFormats        ((D3DAppTextureFormat *)0x005fdc90)     // RE_GLOBAL can't cast to array type
#define g_ThisTextureFormat     RE_GLOBAL(D3DAppTextureFormat, 0x005fe190)
#define g_SupportsAlphaFlatBlend_5fe210  RE_GLOBAL(uint32_t, 0x005fe210)
#define g_ModulateBlendMode_5fe214       RE_GLOBAL(int, 0x005fe214)
#define g_RenderState15Value            RE_GLOBAL(int, 0x005fe218)
#define g_SupportsBothInvSrcAlpha RE_GLOBAL(int, 0x005fe21c)
#define g_pUnk5fe220                RE_GLOBAL(void *, 0x005fe220)    // arg3 of CSmackMoviePlayer_InitDisplayAndSurfaces

// The DirectDraw object chain: the surface-factory/DirectDraw slot (strat.h types it
// g_DirectDraw IDirectDraw2*; W11: EAX=[0x5fe224] then MOV ECX,[EAX] at 0x00424d38),
// the primary surface and the back buffer (font.cpp name; menu_widgets.cpp reads the
// same slot as a hover colour dword, mpsetup.cpp as g_pBackBufferSurface_5fe230):
#define g_pSfcFactory_5fe224        RE_GLOBAL(void *, 0x005fe224)   // vtable +0x18 = CreateSurface (0x00500c3a)
#define g_IsPrimaryDDraw_5fe228       RE_GLOBAL(int32_t, 0x005fe228)   // 1 iff the plain DirectDrawCreate path ran
// Primary (front) DirectDraw surface POINTER slot; typed view kept for d3dapp.cpp
// (Create/Flip/Release through it); other users cast (menu.cpp:2091, 0x004ea005).
#define g_pPrimarySurface_5fe22c    RE_GLOBAL(IDirectDrawSurface3 *, 0x005fe22c)
// Loading/front buffer surface POINTER slot (MOV ECX,[0x5fe230] / PUSH ECX at 0x4f1b46);
// d3dapp.cpp calls through it, menu.cpp casts the value to IDirectDrawSurface2*.
#define g_pBackBuffer_5fe230        RE_GLOBAL(IDirectDrawSurface3 *, 0x005fe230)
// Second named view of the same slot (D11, mpsetup.cpp): that file calls Blt/BltFast
// (vtable +0x14/+0x1c) with IDirectDrawSurface2 src args, as its former local
// RE_GLOBAL(IDirectDrawSurface2 *, 0x005fe230) #define typed it (0x00510dc4, 0x00511a2c).
#define g_pBackBufferSurf2_5fe230   (*(IDirectDrawSurface2 **)&g_pBackBuffer_5fe230)
// The back-buffer surface slot (component.cpp g_BackBuffer void** view):
#define g_BackBufferSurface_5fe234      RE_GLOBAL(IDirectDrawSurface3 *, 0x005fe234)  // Blt vtable +0x14 (5th slot) @0x004d70c0
#define g_ZBuffer                       RE_GLOBAL(void **, 0x005fe23c)     // z-buffer surface slot (component.cpp view)
// GUI overlay surface POINTER slot (menu.cpp workSurface, d3dapp Create/Release).
#define g_pSurface_5fe238           RE_GLOBAL(IDirectDrawSurface3 *, 0x005fe238)

// Surface-helper scratch (font.cpp: the next surface pointer, only != 0 tested at
// 0x00500b00-0b0a) and the mode block (0x005fe354 = DisplayMode, CMP with 0x280 at
// 0x004ff169; 0x005fe364 nonzero selects g_CurrentMode sizes over the 0x5749a8 pair):
// BackBufferInSysMem flag dword (MOV [0x5fe240],1 at 0x00420b6b/0x00420d1e;
// = (ddsCaps>>14)&1 at 0x0042100b).
#define g_unk_5fe240                RE_GLOBAL(int32_t, 0x005fe240)
#define g_ZBufferInSysMem               RE_GLOBAL(int32_t, 0x005fe244)
#define g_unk_5fe248                RE_GLOBAL(int32_t, 0x005fe248)   // (0x50afc9)
// Display-mode block: count (0x5fe24c), selected index (0x5fe250) and the 16 x
// DisplayMode entries (0x5fe254) filled by DD_FindDisplayMode 0x420730 (struct
// ModeTable is ddraw_display.cpp's view; sizeof 0x108).
#define g_ModeTable_5fe24c      RE_GLOBAL(ModeTable, 0x005fe24c)

// The active screen mode (strat.h's g_CurrentMode + font.cpp's int view; the type is
// strat.h's DisplayMode - font.cpp reads .width through *(int*)&):
#define g_D3DAppCurModeIndex      RE_GLOBAL(int, 0x005fe250)
#define g_D3DAppModeTable         RE_GLOBAL(ModeList16, 0x005fe254)
#define g_CurrentMode_5fe354        RE_GLOBAL(DisplayMode, 0x5fe354)
#define g_unk_5fe364                RE_GLOBAL(int32_t, 0x005fe364)
// The static stream channel entry ITSELF (0x1c bytes, .bss, never written anywhere:
// the original binary's only reference to 0x5effd8 is PUSH 0x005effd8 at 0x00521bb4,
// i.e. SoundStreamCreate passes the ADDRESS). W11: declaring this RE_GLOBAL as a
// pointer stored at 0x5effd8 made SoundCreateNode store dword 0 (the zeroed struct's
// first word) into node+0x04, and SoundFlushQueues then read node->channelEntry->mode
// from a NULL entry (crash msound.cpp:2214 / DINPUT.dll+0x1fbc3).
#define g_StreamChannelEntry    RE_GLOBAL(SoundChannelEntry, 0x5effd8)
// MSVC "scratch global" slots: the originals spill locals/cached temporaries into
// these .bss globals (plus an atexit cleanup for each block). Rebuilt functions
// keep the same slots so the not-yet-rebuilt neighbours stay compatible.
#define g_StreamLockSize2       RE_GLOBAL(DWORD, 0x5eff20)      // 0x0051f920/0x0051fa62
#define g_StreamBytesToRead     RE_GLOBAL(uint32_t, 0x5eff24)   // 0x0051f884/0x0051f8e9
#define g_PumpWritePos          RE_GLOBAL(DWORD, 0x5eff2c)      // PUSH 0x0051fc27/0x0051fd9d (GetCurrentPosition)
#define g_CreateNodeTempHandle  RE_GLOBAL(SoundNodeHandle, 0x5eff38) // 0x00520176/0x0052017c
#define g_PumpCurNode           RE_GLOBAL(SoundNode *, 0x5eff44)     // 0x0051fbef/0x0051fc3d
#define g_InsertedFlag          RE_GLOBAL(uint8_t, 0x5eff4c)    // 0x00520307/0x005203a0
#define g_PumpRefillStatus      RE_GLOBAL(int32_t, 0x5eff50)    // 0x0051fc1e, CMP -1 0x0051fd3e
#define g_PumpCurVolume         RE_GLOBAL(LONG, 0x5eff54)       // 0x0051fe3d/0x0051fe53
#define g_PumpBufferStatus      RE_GLOBAL(DWORD, 0x5eff58)      // 0x0051fdfb
#define g_StreamLockPtr1        RE_GLOBAL(void *, 0x5eff60)     // 0x0051f8dd/0x0051fac9
#define g_PlayObjTempHandle     RE_GLOBAL(SoundNodeHandle, 0x5eff68) // 0x005205be/0x005205ca
#define g_StreamRefillInProgress RE_GLOBAL(uint8_t, 0x5eff70)   // set 0x0051f767, cleared 0x0051f9df
#define g_PumpInitFlag          RE_GLOBAL(uint8_t, 0x5eff74)    // MOV AL 0x0051fba1
#define g_NewNode               RE_GLOBAL(SoundNode *, 0x5eff78) // 0x00520268/0x0052028a
#define g_StreamLockSize1       RE_GLOBAL(DWORD, 0x5eff7c)      // 0x0051f92f/0x0051fa75
#define g_PumpTempHandle        RE_GLOBAL(SoundNodeHandle, 0x5eff88) // 0x0051fbbc/0x0051fbc8
#define g_CreateNodeHr          RE_GLOBAL(HRESULT, 0x5eff90)    // 0x005203e7/0x0052041d
#define g_StreamRefillResult    RE_GLOBAL(int32_t, 0x5eff94)    // 0x0051f7a3/0x0051faaa
#define g_PlayObjInitFlag       RE_GLOBAL(uint8_t, 0x5eff98)    // MOV AL 0x005205a0
#define g_StreamLockPtr2        RE_GLOBAL(void *, 0x5effa4)     // 0x0051f925/0x0051fa6c
#define g_CreateNodeInitFlag    RE_GLOBAL(uint8_t, 0x5effa8)    // MOV CL 0x0052015a
#define g_PumpPlayPos           RE_GLOBAL(DWORD, 0x5effb4)      // 0x0051fc37/0x0051fd13
#define g_StreamLockBytes       RE_GLOBAL(uint32_t, 0x5effb8)   // 0x0051f785/0x0051f86d
#define g_WalkNode              RE_GLOBAL(SoundNode *, 0x5effbc) // 0x00520302/0x0052032f
#define g_PumpStreamActive      RE_GLOBAL(uint8_t, 0x5effc0)    // 0x0051fc17/0x0051fccc
#define g_PumpNextNode          RE_GLOBAL(SoundNode *, 0x5effd0) // 0x0051fbbd/0x005200ab
// DAVE (.DAV) loader state (font.cpp 0x004fd830/0x004fdb30/0x004fd500): one shared read
// FILE plus its path/mode buffers, and the load-tag counter. vfs.h defined these names.
#define g_daveFileHandle        RE_GLOBAL(CVirtualFile *, 0x005efa34) // shared dave FILE
#define g_daveGlobalPath        ((char *)0x005efa38)       // path buffer (NUL-search capped 0x24 at 0x004fd910)
#define g_daveGlobalMode        ((char *)0x005efb40)       // mode buffer (gets "rb"+NUL, 3 bytes)
#define g_daveLoadCounter       RE_GLOBAL(int32_t, 0x005efb54)        // LoadChunkFromDisk tag counter
// ---- .rdata tables and strings of the file code, in address order ----
// Per-world fortress directory pairs, 12-byte entries {dir, alt-dir, 0} (each entry is a
// NULL-terminated two-string list); FortFile_Load/FortFile_Check pass
// g_FortSearchPathTable_566e00 + g_WorldId_544e94*12 as the search-path list (0x0042a6c3
// region, fortfile.cpp). Ghidra read_memory 0x00566e00 (192 B) 2026-10-30: entry 0 =
// {0x005679b8 ".\forts\", 0x005679a8 ".\forts\general", 0}, entries 1..13 name Crystal,
// Meadow, Mirror, LavaLake, Swallowd, Glacier, Queens, sawtooth, lizard, twilight,
// charcoal, general.
#define g_FortSearchPathTable_566e00  ((const void *)0x00566e00)
#define g_FortExtList_566ea8          ((const void *)0x00566ea8)  // entry 14 of the same table: {0x005678c0 ".for", 0x005678b8 ".frt", 0}
// Directory/extension list HEADS used by the texture loaders' File_ResolveAssetPath
// 0x004d3f90 call (PUSH 0x00566ec0 at 0x004ca13d/0x004caea2 then PUSH 0x00566eb8 at
// 0x004ca142/0x004caea7 - the ADDRESS is the argument; the old unit_texture3.cpp
// defines dereferenced the first slot instead, which the PUSH sites refute).
#define g_TexSearchPaths_566eb8       ((const void *)0x00566eb8)
#define g_TexExtList_566ec0           ((const void *)0x00566ec0)
#define kStrExtFor_5678c0             ((const char *)0x005678c0)  // ".for" (the entry above; file-dialog ext test 0x005083a4)
// Sky/world .data slots (Ghidra read_memory 0x00567ae0: "C:\strat\strat\Esource\sky.cpp",
// the VFS source tag of the sky file code):
#define g_SkySrcPath            ((const char *)0x00567ae0)
#define g_Float_00567b1c        RE_GLOBAL(const float, 0x00567b1c)  // rand&0x7ff -> world units (sky spawn loops)
#define g_vDefaultNormal_567b30 RE_GLOBAL(const Vec3, 0x00567b30)   // scenevis default arg fill at 0x004db3da
// The ZPR archive search table passed to the five CFileManager_MountZprArchivesPass calls
// (0x004db983..0x004db9b1; the CZprMountSpec type is declared in vfs.cpp):
#define g_ArchiveSearchTable_567b50   ((const CZprMountSpec *)0x00567b50)
// Strings of the file code; contents read from the image with Ghidra read_memory 0x00567ca4
// (136 B) on 2026-10-30 (the tail "%c:\" confirms 0x00567d28 = "%c:\setup\%s"):
#define STR_ErrorTxt            ((const char *)0x00567ca4)  // "error.txt" (inline strcmp at 0x004db9df, PUSH at 0x004ddac8)
#define STR_WriteAppendChars    ((const char *)0x00567cb0)  // "wa+" (CRT_strpbrk arg at 0x004dc3e4)
#define STR_LzhBadTable         ((const char *)0x00567cb4)  // "Bad table" (LZH_FatalError arg in 0x004dd3d0)
#define STR_UnableToOpenFmt     ((const char *)0x00567cc0)  // "Error: Unable to open %s...\n"
#define STR_IgnoreExt1          ((const char *)0x00567ce0)  // ".m1"
#define STR_IgnoreExt2          ((const char *)0x00567ce4)  // ".H0"
#define STR_DuplicateFileFmt    ((const char *)0x00567ce8)  // "Duplicate (possibly older) file found within ZPR system: %s\n"
#define STR_CdSetupPathFmt      ((const char *)0x00567d28)  // "%c:\setup\%s"
// The four ADPCM step tables (256 rows, one row per index byte, 2^bits uint16 entries
// each). Bases/strides asm-checked at the decoder's `ADD ESI,0x567dc4`/`0x5681c4`/
// `0x5689c4`/`0x5699c4` sites (0x004df155 / 0x004df685 / 0x004def25 / 0x004df985);
// row stride is 2/4/8/16 entries (SHL 2/3/4/5 bytes).
#define g_SOS_ADPCMTable1Bit    ((const uint16_t *)0x00567dc4)
#define g_SOS_ADPCMTable2Bit    ((const uint16_t *)0x005681c4)
#define g_SOS_ADPCMTable3Bit    ((const uint16_t *)0x005689c4)
#define g_SOS_ADPCMTable4Bit    ((const uint16_t *)0x005699c4)
// File-dialog extension/parent-dir strings (contents Ghidra read_memory 0x0056c8b8
// this session; the "..\\" strcmp at 0x00507816-29, ".str" at 0x00508258/0x0050861b).
#define kStrExtStr_56c8c0       ((const char *)0x0056c8c0)   // ".str"
#define kStrDotDotSlash_56c8f8  ((const char *)0x0056c8f8)   // "..\\"
#define g_daveCrc32Table        ((const uint32_t *)0x0056de50) // standard reflected CRC32-C table
// Modal-dialog archive names by screen mode (dialogs.cpp 0x004fcb3b-58; contents
// Ghidra read_memory 0x0056de10 this session).
#define kStrFileHi16Blk_56de14  ((const char *)0x0056de14)   // "rdata\\FileHi16.blk"
#define kStrFileHi8Blk_56de28   ((const char *)0x0056de28)   // "rdata\\FileHi8.blk"
#define kStrFileLowBlk_56de3c   ((const char *)0x0056de3c)   // "rdata\\FileLow.blk"
#define g_daveSrcFile           ((const char *)0x0056e250)     // "dave.cpp" (VFS source tag at 0x004fd910/0x004fdc8a)
// Font-code error strings (font.cpp; contents Ghidra read_memory 0x0056e270/0x0056e2d0
// this session, args to Strat_FatalError / CRT_sprintf(g_SoundErrBuf, ...)).
#define kStrDirtyTableOverflow_56e27c   ((char *)0x0056e27c)       // "ERROR: DirtyTable Overflow"
#define kStrBadDirtyTablePage_56e298    ((char *)0x0056e298)       // "BAD DirtyTable page number"
#define kStrUndefinedFontId_56e2c4      ((const char *)0x0056e2c4) // "Undefined font id %d"
#define kStrNoFontSurface_56e2dc        ((const char *)0x0056e2dc) // "Can't create a Font Surface for FONT #%d"
#define kStrNoAttachedPalette_56e308    ((const char *)0x0056e308) // "Font #%d does not have an attached palette"
#define kStrFontIdExceeds_56e334        ((const char *)0x0056e334) // "Requested FontId #%d exceeds MAX..."
// Map-marker definition block (image_util.cpp): first pass immediates at
// 0x0050286b/0x0050299d; the 4-entry pointer table behind it is 0x0056e498 (g_IconPointers
// in image_util.cpp, four definition blocks read with Ghidra read_memory).
#define g_IconDef0              ((const uint8_t *)0x0056e380)
// "Cannot SafeLock surface" - the silent-error string of the surface-lock helpers
// (0x00501300/1750/1a00; NullSub_00403f60 argument).
#define kStrCannotSafeLock      ((char *)0x0056e4a8)
// QuickSurfaceCreate silent-error sprintf formats (font.cpp 0x00500c13/0x00500c62/
// 0x00500ca1; contents Ghidra read_memory 0x0056e4b0/0x0056e518 this session).
#define kStrQuickSurfColorKey_56e4c0 ((const char *)0x0056e4c0) // "QuickSurfCreate cannot set color key of requested surface of width = %d and height = %d."
#define kStrQuickSurfCreate_56e518   ((const char *)0x0056e518) // "QuickSurfCreate cannot create requested surface of width = %d and height = %d."
#define kStrFindAllFiles        ((const char *)0x0056e5e4)  // "\*.*" (PUSH in 0x00501ec0/0x00502060)
#define kStrBlitBadBpp          ((const char *)0x0056e5ec)  // 0x005022b6-ish
// Silent-error strings of the blit and fill helpers (ECX = string before CALL 0x00403f60):
#define kStrBlitHeightMismatch  ((const char *)0x0056e624)  // 0x0050225a
#define kStrBlitWidthMismatch   ((const char *)0x0056e668)  // 0x00502242
#define kStrFillBadBpp          ((const char *)0x0056e6a8)  // 0x0050278e
#define kStrFillBottomNegative  ((const char *)0x0056e6e0)  // 0x00502627
#define kStrFillRightNegative   ((const char *)0x0056e718)  // 0x005025e6
// "Can't create direct draw surface" (sprite.cpp 0x005033c7 NullSub arg).
#define kFmtNoSfc_56e75c        ((const char *)0x0056e75c)
// Drive labels and file-dialog error formats (dialogs.cpp drive list and
// SaveFortFile dialog; contents Ghidra read_memory 0x0056e800 this session).
#define kStrRamDrive_56e80c     ((const char *)0x0056e80c)  // "RAM Drive"
#define kStrCdRomDrive_56e818   ((const char *)0x0056e818)  // "CD ROM Drive"
#define kStrRemoteDrive_56e828  ((const char *)0x0056e828)  // "Remote Drive"
#define kStrLocalDrive_56e838   ((const char *)0x0056e838)  // "Local Drive"
#define kStrDiskDrive_56e844    ((const char *)0x0056e844)  // "Disk Drive"
#define kStrDriveA_56e850       ((const char *)0x0056e850)  // "A:\\" (path template 0x0050696b)
#define kStrDriveW_56e854       ((const char *)0x0056e854)  // "W:\\" (label-width sample 0x00506c00)
#define kStrOutOfBounds_56e858  ((const char *)0x0056e858)  // "%s is out of bounds and will be fixed.  Do you wish to continue?"
#define kStrNeedsFixBuilder_56e89c ((const char *)0x0056e89c) // "File %s needs to be fixed, use Fortress Builder."
#define kStrErrorLoading_56e8d0 ((const char *)0x0056e8d0)  // "Error loading %s."
#define kStrWrongVersion_56e8e4 ((const char *)0x0056e8e4)  // "%s is wrong version or has bad data."
#define kStrSavExt_56e90c       ((const char *)0x0056e90c)  // ".sav"
#define kStrCannotBeWritten_56e914 ((const char *)0x0056e914) // "%s cannot be written."

#define g_DesktopWidth          RE_GLOBAL(uint32_t, 0x005fe368)
#define g_DesktopHeight         RE_GLOBAL(uint32_t, 0x005fe36c)
#define g_DesktopBPP_5fe370            RE_GLOBAL(uint32_t, 0x005fe370)
#define g_5fe378                    RE_GLOBAL(int32_t, 0x005fe378)

#define g_5fe37c                    RE_GLOBAL(int32_t, 0x005fe37c)
#define g_D3DAppClientOrigin      RE_GLOBAL(POINT, 0x005fe380)
#define g_D3DAppIsPaused          RE_GLOBAL(int, 0x005fe388)
#define g_D3DAppIsActiveApp       RE_GLOBAL(int, 0x005fe38c)
#define g_UseSysMemSurfaces_5fe390      RE_GLOBAL(int32_t, 0x005fe390) // world.cpp:4826 name (prep: g_ForceSysMem)
#define g_D3DAppAllowSW_5fe394           RE_GLOBAL(int, 0x005fe394)
#define g_D3DAppForceHW           RE_GLOBAL(int, 0x005fe398)
#define g_D3DAppDeviceReady       RE_GLOBAL(int, 0x005fe3a0)
#define g_ddEnumFlag_5fe3a4         RE_GLOBAL(int32_t, 0x005fe3a4)   // cleared @0x00424c20-ish before the DD enumerations
