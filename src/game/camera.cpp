// x87.h requires this pragma (build.ps1 uses -std=gnu++17, default excess-precision=fast
// would let the float dx spill below stay unrounded). See x87.h preamble.
#pragma GCC optimize("excess-precision=standard")
#include "../core/re.h"
#include "../data/globals.h"
#include "strat.h"
#include "component.h"   // CCameraController, CFortress (canonical layout, session 21)
#include "cursor.h"      // imp_timeGetTime (M126a: direct timeGetTime call)
#include "scenevis.h"    // CSceneEntity (globals.h g_pEntityListHead_574c80 type)
#include "savegame.h"    // CUIWindow, g_pUIWindowRoot1 (0x005b70dc)
#include "sky.h"         // CWeatherParticleSystem (globals.h g_ActiveWeatherSystem_5e0a44 type)
#include "x87.h"         // x87_fsqrt for the combat-zoom distance (I38)
#include "projectile.h"  // FastMath_Cos real prototype (rebuilt in explore.cpp, I37)

// ===== I37 chunk 4: CCameraController functions (reply M051) =====
// Original callees, calling conventions checked against decomp/strat_all.asm:
//   0x00405950: thiscall ECX = sub-object, no stack args (no ADD ESP at 0x004addc3).
//   0x00405980: thiscall ECX = sub-object, (int idx, DWORD tick), RET 8 at 0x004059a6
//               and 0x004059c5 (c20800); caller pushes 2 args, no ADD ESP (0x004ade5c..61).
//               It calls rand (0x005283a0) when the table slot at
//               0x00541340+20*idx is non-NULL (0x004059a9) - so this ctor is NOT a
//               self-test candidate (session 139 Crt_Rand lesson).
#define CNetRateTimer_InitWithJitter \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int, DWORD), 0x00405980)
#define SWeaponImpactParams_ClearOffset8 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00405950) // canonical name, component.cpp:73

// 0x004addb0 (Ghidra name from session 21): thiscall ECX, RET 0, returns self (0x004ade61).
// Verified instruction-for-instruction against asm 0x004addb0..0x004ade67 this session.
CCameraController *__attribute__((thiscall)) CCameraController_Ctor(CCameraController *self) {
    SWeaponImpactParams_ClearOffset8((void *)&self->netNextSendMs_f0); // 0x004addb6 LEA EBP,[ESI+0xf0]; 0x004addbe CALL
    self->targetFortress = NULL;                           // 0x004addd7
    self->homeFortress = NULL;                             // 0x004addd9
    self->mode38 = 0;                                      // 0x004adddc
    self->field3c = 1;                                     // 0x004adddf
    self->activeBuildSlot = 1;                             // 0x004adde2
    for (int i = 0; i < 7; i++) self->buildSlotIds[i] = 0; // 0x004adde8 REP STOSD, ECX=7 from +0xa4
    self->distance = 150.0f;                               // 0x004addea MOV [ESI+0xc],0x43160000
    // 0x004addf1..004ade0f: FLD [0x0053d070] (pi), FMUL [0x0053d084] (1/180),
    // FMUL [0x0053d088] (45.0f), FSTP [ESI+0x10]: pitch = 45 degrees in radians.
    // Loaded from the .rdata VAs (values dumped from original/strat.exe this session)
    // so the x87 sequence is identical to the original.
    self->pitch = k_fPi_53d070 * k_fOneOver180_53d084
                * RE_GLOBAL(float, 0x0053d088);
    self->yawOffset = 0;                                   // 0x004addfd
    self->field44 = 0;                                     // 0x004ade00
    self->inputHoldFlags48 = 0;                            // 0x004ade03
    self->inputActiveFlags4c = 0;                          // 0x004ade06
    // M140z-2 (2026-12-06): the eye/listener triple +0x70..+0x78. asm.py 0x004addb0 read THIS
    // session stores +0x00,04,08,0c,10,1c,20,24,28,38,3c,44,48,4c, +0xa4..+0xbf (REP STOSD 7),
    // +0xc0, +0xd4 and the +0xf0 sub-object, and never +0x70/+0x74/+0x78; the reset 0x004ade70
    // does not write them either. They are the audio listener: SoundSetChannelPos reads them on
    // the first mission tick - 00522445 MOV EDX,[0x005bde80] / 0052245b ADD EDX,0x70 /
    // 00522460-00522482 FLD+FSUB [EDX],[EDX+4],[EDX+8] against the sound's world position
    // (strat_all.asm 375400-375418, this session) - before
    // CCameraController_ComputeEyeAndLookAtPositions puts real values there (component.h:1870-1872).
    // So 1998 uses the allocator's bytes; the block is fresh (Mem_Alloc(0x3f4) at 0x004abbe3, a new
    // OS page, so 0.0f) - that is why 1998 == the default standalone (g_heap_fill = 0) and only
    // STRAT_RE_HEAP_FILL=CD diverged (0xCDCDCDCD = -4.3160208e+08f puts the listener out of
    // earshot: the tick-1 `sh` difference of the 140z heap-poison sweep, and the reason M143-C3
    // had marked that row XDIFF). Project rule: never leave memory uninitialised to mimic the
    // original - store the fixed value and say why. 0.0f is what the 1998 game actually computes
    // with, so the semantic is unchanged.
    self->eyeX_70 = 0.0f;                                  // 1998: fresh-page zero, see above
    self->eyeY_74 = 0.0f;
    self->eyeZ_78 = 0.0f;
    if (g_bMultiplayerMode_5b8868 != 0) {                  // 0x004ade12 CMP byte [0x005b8868],BL
        self->presetPitch1c = g_fMpPresetPitch1c_589a58; // 0x004ade1a..1f
        self->preset24 = g_fMpPreset24_589a5c;      // 0x004ade22
    } else {
        self->presetPitch1c = g_fPresetPitch1c_589a50; // 0x004ade2a..2f
        self->preset24 = g_fPreset24_589a54;      // 0x004ade32
    }
    self->preset20 = g_fPreset20_589a60;          // 0x004ade3b..40
    self->preset28 = g_fPreset28_589a64;          // 0x004ade43..49
    self->fieldd4 = 1;                                     // 0x004ade4c
    DWORD ticks = imp_timeGetTime();                       // 0x004ade52 CALL [0x006007b0]
    CNetRateTimer_InitWithJitter((void *)&self->netNextSendMs_f0, 0, ticks); // 0x004ade58 PUSH EAX; PUSH EBX(0); ECX=EBP
    return self;                                           // 0x004ade61 MOV EAX,ESI
}
RE_REPLACE_SIG(0x004addb0, CCameraController_Ctor, "camera", "5355568bf1");

// Callee: thiscall ECX=self, no stack args, RET (0x004afdb3; no ADD ESP after the CALL at
// 0x004adf29). REBUILT this session (I38 chunk 2) further down this file - direct C call.
void __attribute__((thiscall)) CCameraController_CycleNextUnitInCategory(CCameraController *self);

// 0x004ade70: thiscall ECX, RET 0 (asm 0x004ade70..0x004adf41 checked this session).
// Clears the state fields, zeroes field1c14 on every fortress in the list at 0x00574c80
// (0x004adee0..f3, walk via +0x000), then with a target fortress seeds headingHistory
// from fortress heading (+0x20c) and cycles the 6 build slots: +0xc0 = loop index
// (0x004adf1b MOV [ESI+0xc0],EDI with EDI = 0..5, the reply's "= 0" was wrong, the audit
// fix is right), buildSlotIds[i] = 0x7d ("empty", 0x004adf23), call 0x004afd10, and
// finally +0xc0 = 1 (0x004adf37).
void __attribute__((thiscall)) CCameraController_ResetStateForFortress(CCameraController *self) {
    self->fieldd0 = 1;                                     // 0x004ade7d
    self->field40 = 0;                                     // 0x004ade83
    self->field2c = 1;                                     // 0x004ade86
    self->mode38 = 0;                                      // 0x004ade89
    self->field3c = 1;                                     // 0x004ade8c
    self->buildRotationDir = 0;                            // 0x004ade8f
    self->field98 = 0;                                     // 0x004ade95
    self->yawOffset = 0;                                   // 0x004ade9b
    self->field34 = 0;                                     // 0x004ade9e
    self->fieldc8 = 0;                                     // 0x004adea1
    self->buildSubMode30 = 0;                              // 0x004adea7
    self->field9c = 0;                                     // 0x004adeaa
    self->fielddc = 1;                                     // 0x004adeb0
    self->fielde0 = 0;                                     // 0x004adeb6
    self->fielde4 = 0;                                     // 0x004adebc
    self->avoidPlayer_e8 = 0;                                     // 0x004adec2
    self->field14 = 0;                                     // 0x004adec8
    self->field18 = 0;                                     // 0x004adecb
    self->inputHoldFlags48 = 0;                            // 0x004adece
    self->inputActiveFlags4c = 0;                          // 0x004aded1
    self->fieldd4 = 1;                                     // 0x004aded4
    self->fieldec = 0;                                     // 0x004adeda

    for (CFortress *f = (CFortress *)(uintptr_t)g_pEntityListHead_574c80; f != NULL; f = f->next)
        f->field1c14 = 0;                                  // 0x004adee9

    if (self->targetFortress != NULL) {                    // 0x004adef5 CMP [ESI],EDI
        // 004adef9..10 (asm read THIS session): LEA EAX,[ESI+0x50]; MOV ECX,4; loop
        // { MOV EDX,[ESI] / MOV EDX,[EDX+0x20c] / MOV [EAX-4],EDX } = a RAW dword
        // copy per iteration - sNaN mantissa bits survive, so this must stay a
        // bit-copy (M136ad: the float-assignment form quieted 0x7F959E49 ->
        // 0x7FD59E49 and the 0x004adfe0/0x004ae180 self-tests failed on it).
        for (int i = 0; i < 4; i++)
            __builtin_memcpy(&self->headingHistory[i], &self->targetFortress->heading, 4);
        self->headingHistoryIdx = 0;                       // 004adf12 MOV [ESI+0x60],EDI

        for (int i = 0; i < 6; i++) {
            self->activeBuildSlot = i;                     // 0x004adf1b MOV [ESI+0xc0],EDI
            self->buildSlotIds[i] = 0x7d;                  // 0x004adf23 (slots +0xa4..+0xb8)
            CCameraController_CycleNextUnitInCategory(self); // 0x004adf29 (ECX=self 0x004adf21)
        }
        self->activeBuildSlot = 1;                         // 0x004adf37
    }
}
RE_REPLACE_SIG(0x004ade70, CCameraController_ResetStateForFortress, "camera", "535556578b");

// 0x004ae220: thiscall ECX, one int stack arg, callee pops it (PUSH 0 at
// 0x004adf80, CALL at 0x004adf91, no ADD ESP before the next instruction; RET 0x4 =
// c20400 at 0x004af6b7). REBUILT this session (I76) below this file's
// CCameraController_ToggleCameraPreset - direct C call (forward declaration).
void __attribute__((thiscall)) CCameraController_UpdateAndApplyMatrices(
        CCameraController *self, int32_t bSkipNetUpdate);

// 0x004adf50: thiscall ECX, RET 0 (asm 0x004adf50..0x004adfd8 checked this session; the
// stack frame SUB ESP,0xc at 0x004adf50 is the 3-float position buffer at [ESP+8..0x10]).
// Snaps the heading history to the target fortress heading, then CALL 0x004ae220(self, 0).
// If the weather/sound object at 0x005e0a44 and the target fortress are non-NULL, calls
// its vtable[2] (CALL [EDX+0x8] at 0x004adfd0, thiscall, 2 stack args, callee pops ->
// RET 8) with arg1 = the .data float block at 0x00558e08 (identity-matrix bytes:
// 1,0,0,0 / 0,1,0,0 / 0,0,1,0 dumped from original/strat.exe this session; the reply's
// "const char *" cast is wrong - it is float data, g_ViewMat_00558e08 in globals.h) and
// arg2 = &{fort->posX(0x1fc), [0x00589a84], fort->posZ(0x200)}.
void __attribute__((thiscall)) CCameraController_SnapToTargetFortress(CCameraController *self) {
    if (self->targetFortress == NULL) return;              // 0x004adf57 CMP [ESI],0; JZ 0x004adfd3
    self->fieldd0 = 1;                                     // 0x004adf64
    // same raw dword copy as ResetStateForFortress above (004adf6f..7e loop of 4) -
    // bit-preserving for sNaN mantissas (M136ad).
    for (int i = 0; i < 4; i++)
        __builtin_memcpy(&self->headingHistory[i], &self->targetFortress->heading, 4);
    self->headingHistoryIdx = 0;                           // 0x004adf84
    self->fieldd4 = 1;                                     // 0x004adf8b
    CCameraController_UpdateAndApplyMatrices(self, 0);     // 0x004adf91

    if (g_ActiveWeatherSystem_5e0a44 != NULL && self->targetFortress != NULL) { // 0x004adf96..a4
        float pos[3];                                      // buffer at [ESP+8..0x10]
        pos[0] = self->targetFortress->posX;               // 0x004adfa6 [fort + 0x1fc]
        pos[1] = g_DefaultWeatherCamY_589a84;              // 0x004adfac
        pos[2] = self->targetFortress->posZ;               // 0x004adfc0
        void **wtbl = *(void ***)g_ActiveWeatherSystem_5e0a44;
        ((void (__attribute__((thiscall)) *)(CWeatherParticleSystem *, const void *, const float *))
            (wtbl[2]))(g_ActiveWeatherSystem_5e0a44,                       // 0x004adfc4/004adfd0
                       (const void *)(uintptr_t)0x00558e08u, pos);         // 0x004adfcb PUSH imm
    }
}
RE_REPLACE_SIG(0x004adf50, CCameraController_SnapToTargetFortress, "camera", "83ec0c568b");

// Canonical macros for the two callees (names as in menu.cpp:395 / explore.cpp:1187 and
// savegame.h:159): 0x00481220 is thiscall(root, int) with the arg popped by the callee
// (PUSH 1 at 0x004adffe, CALL at 0x004ae000, no ADD ESP -> RET 4, checked there too).
#define UiTree_DeselectTree RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x00481220)

// 0x004adfe0: thiscall ECX, args (CFortress*, int), RET 8 (0x004ae00d c20800).
// asm 0x004adfe0..0x004ae00d checked this session: targetFortress = arg1 unconditional
// (0x004adfed), homeFortress = arg1 only when arg2 != 0 (0x004adfeb TEST / 0x004adff1),
// deselect the UI tree at 0x005b70dc when non-NULL, then ResetStateForFortress.
void __attribute__((thiscall)) CCameraController_SetTargetFortress(
        CCameraController *self, CFortress *pFortress, int bSetHome) {
    self->targetFortress = pFortress;                      // 0x004adfed
    if (bSetHome != 0) self->homeFortress = pFortress;     // 0x004adff1
    if (g_pUIWindowRoot1 != NULL)                          // 0x004adff4..ffc
        UiTree_DeselectTree(g_pUIWindowRoot1, 1);          // 0x004ae000
    CCameraController_ResetStateForFortress(self);         // 0x004ae007 (rebuilt above; direct call)
}
RE_REPLACE_SIG(0x004adfe0, CCameraController_SetTargetFortress, "camera", "8b44240456");

// ===== I38 chunk 1: CCameraController fortress-selection functions (reply M052) =====

// 0x00489c10: cdecl, RET 0 (c3 at 0x00489c5e; asm 0x00489c10..00489c5e checked this
// session). Calls vtable[0](1) on the three UI tree roots at 0x005b6f5c, 0x005b6ec8 and
// 0x005b70dc, NULLing each global after its call. ECX on entry is irrelevant (reloaded
// from [0x005b6f5c] at 0x00489c10).
#define UiTree_DestroyWorldAndBuildTrees RE_FUNC(void (__cdecl *)(void), 0x00489c10)

// 0x004ae010: thiscall ECX=self, (CFortress *pFortress, int32_t bArg2), RET 8
// (c20800 at 0x004ae172; callers 0x0042d884/0x004e5485 push 2 args, no ADD ESP).
// Body verified instruction-for-instruction against asm 0x004ae010..0x004ae172 this
// session. Note the CALL 0x00481220 sites at 0x004ae061/004ae09b/004ae0cf are
// UNCONDITIONAL (ECX = [0x005b70dc] may be NULL) - unlike SetTargetFortress, which
// tests first; reproduced exactly. The home-fortress branch at 0x004ae0ae.. restores
// the (destroyed) home pointer only to seed the snap, then 0x004ae15c/63 NULL both
// and reset again (digest M052 correction of the earlier "falls back to home" claim).
void __attribute__((thiscall)) CCameraController_OnFortressDestroyed(
        CCameraController *self, CFortress *pFortress, int32_t bArg2) {
    if (self->targetFortress == pFortress) {               // 0x004ae01a..1e
        CFortress *home = self->homeFortress;              // 0x004ae024 MOV EAX,[ESI+4]
        if (home == self->targetFortress) {                // 0x004ae027 CMP ECX,EAX; JNZ 0x004ae04b
            self->targetFortress = NULL;                   // 0x004ae02b
            self->homeFortress = NULL;                     // 0x004ae031
            UiTree_DestroyWorldAndBuildTrees();            // 0x004ae038
            CCameraController_ResetStateForFortress(self); // 0x004ae03f (rebuilt)
            return;
        }
        if (bArg2 == 0) {                                  // 0x004ae04b..51 -> 0x004ae08d
            self->targetFortress = NULL;                   // 0x004ae08d
            UiTree_DeselectTree(g_pUIWindowRoot1, 1);      // 0x004ae093..9b, no NULL test
            CCameraController_ResetStateForFortress(self); // 0x004ae0a2
            return;
        }
        if (home == NULL) {                                // 0x004ae053..55 -> 0x004ae074
            self->targetFortress = NULL;                   // 0x004ae074
            UiTree_DestroyWorldAndBuildTrees();            // 0x004ae07a
            CCameraController_ResetStateForFortress(self); // 0x004ae081
            return;
        }
        self->targetFortress = home;                       // 0x004ae057 MOV [ESI],EAX
        UiTree_DeselectTree(g_pUIWindowRoot1, 1);          // 0x004ae059..61, no NULL test
        CCameraController_ResetStateForFortress(self);     // 0x004ae068
        return;
    }

    if (bArg2 == 0) return;                                // 0x004ae0ae..b4 JZ 0x004ae16e
    if (self->homeFortress != pFortress) return;           // 0x004ae0ba..bf
    self->targetFortress = self->homeFortress;             // 0x004ae0c5 MOV [ESI],EAX
    UiTree_DeselectTree(g_pUIWindowRoot1, 1);              // 0x004ae0c7..cf, no NULL test
    CCameraController_ResetStateForFortress(self);         // 0x004ae0d6
    if (self->targetFortress != NULL) {                    // 0x004ae0db JZ 0x004ae15a
        self->fieldd0 = 1;                                 // 0x004ae0e0
        for (int i = 0; i < 4; i++)                        // 0x004ae0f2..01 loop, re-reads [ESI];
            __builtin_memcpy(&self->headingHistory[i],    // MOV EDX,[EDX+0x20c] / MOV [EAX-4],EDX
                           &self->targetFortress->heading, 4);  // raw dword copy (M136ad)
        self->headingHistoryIdx = 0;                       // 0x004ae107
        self->fieldd4 = 1;                                 // 0x004ae10e
        CCameraController_UpdateAndApplyMatrices(self, 0); // 0x004ae118
        if (g_ActiveWeatherSystem_5e0a44 != NULL && self->targetFortress != NULL) { // 0x004ae11d..2b
            float pos[3];                                  // frame slots [ESP+4..0xc]
            pos[0] = self->targetFortress->posX;           // 0x004ae133
            pos[1] = g_DefaultWeatherCamY_589a84;          // 0x004ae13d
            pos[2] = self->targetFortress->posZ;           // 0x004ae147
            void **wtbl = *(void ***)g_ActiveWeatherSystem_5e0a44; // 0x004ae14b
            ((void (__attribute__((thiscall)) *)(CWeatherParticleSystem *, const void *, const float *))
                (wtbl[2]))(g_ActiveWeatherSystem_5e0a44,   // 0x004ae157 CALL [EDX+8], RET 8
                           (const void *)(uintptr_t)0x00558e08u, pos); // 0x004ae152 PUSH imm
        }
    }
    self->homeFortress = NULL;                             // 0x004ae15c
    self->targetFortress = NULL;                           // 0x004ae163
    CCameraController_ResetStateForFortress(self);         // 0x004ae169
}
RE_REPLACE_SIG(0x004ae010, CCameraController_OnFortressDestroyed, "camera", "8b54240483");

// 0x004ae180: thiscall ECX=self, RET 0 (c3 at 0x004ae1b7). asm 0x004ae180..004ae1b7
// checked this session: targetFortress = next fortress through +0x000, wrapping to the
// list head [0x00574c80] when target is NULL or at the list end (the store of ->next at
// 0x004ae18d happens before the wrap test), then unconditional deselect of [0x005b70dc]
// and ResetStateForFortress.
void __attribute__((thiscall)) CCameraController_CycleNextFortress(CCameraController *self) {
    CFortress *t = self->targetFortress;                   // 0x004ae183
    if (t == NULL) {                                       // 0x004ae187 JZ 0x004ae19a
        self->targetFortress = (CFortress *)(uintptr_t)g_pEntityListHead_574c80; // 0x004ae19a
    } else {
        CFortress *nx = t->next;                           // 0x004ae189 [EAX+0]
        self->targetFortress = nx;                         // 0x004ae18d
        if (nx == NULL)
            self->targetFortress = (CFortress *)(uintptr_t)g_pEntityListHead_574c80; // 0x004ae191
    }
    UiTree_DeselectTree(g_pUIWindowRoot1, 1);              // 0x004ae1a2..aa, no NULL test
    CCameraController_ResetStateForFortress(self);         // 0x004ae1b1
}
RE_REPLACE_SIG(0x004ae180, CCameraController_CycleNextFortress, "camera", "568bf18b06");

// 0x004ae1c0: thiscall ECX=self, RET 0 (c3 at 0x004ae1e1; asm 0x004ae1c0..004ae1e1 this
// session). Only when homeFortress != NULL: targetFortress = homeFortress, unconditional
// deselect of [0x005b70dc], ResetStateForFortress.
void __attribute__((thiscall)) CCameraController_ReturnToHomeFortress(CCameraController *self) {
    CFortress *home = self->homeFortress;                  // 0x004ae1c3
    if (home == NULL) return;                              // 0x004ae1c8 JZ 0x004ae1e0
    self->targetFortress = home;                           // 0x004ae1ca
    UiTree_DeselectTree(g_pUIWindowRoot1, 1);              // 0x004ae1cc..d4, no NULL test
    CCameraController_ResetStateForFortress(self);         // 0x004ae1db
}
RE_REPLACE_SIG(0x004ae1c0, CCameraController_ReturnToHomeFortress, "camera", "568bf18b46");

// 0x004ae1f0: thiscall ECX=self, RET 0 (c3 at 0x004ae205/0x004ae210; asm
// 0x004ae1f0..0x004ae210 this session). buildSubMode30 ^= 1; field14 (reply: preset
// index) = 1 when the NEW +0x30 is nonzero else 0 (JZ tests the XOR result, EAX stays 1);
// field18 (reply: interpolating) = 1 in both paths.
void __attribute__((thiscall)) CCameraController_ToggleCameraPreset(CCameraController *self) {
    self->buildSubMode30 ^= 1;                             // 0x004ae1f0..fa
    if (self->buildSubMode30 != 0) {                       // 0x004ae1fd JZ 0x004ae206
        self->field14 = 1;                                 // 0x004ae1ff
        self->field18 = 1;                                 // 0x004ae202
    } else {
        self->field14 = 0;                                 // 0x004ae206
        self->field18 = 1;                                 // 0x004ae20d
    }
}
RE_REPLACE_SIG(0x004ae1f0, CCameraController_ToggleCameraPreset, "camera", "8b5130b801");

// ===== I76: the camera monolith M052 skipped - 0x004ae220 (reply M052b, V052b PASS) =====
// Body 0x004ae220..0x004af6ba (fn_size 5274), thiscall ECX=self + int stack arg,
// RET 0x4 (c20400 at 0x004af6b7). All 1493 instructions re-read from the Ghidra
// disassembly THIS session. Jump table 0x004af6bc (Ghidra read_memory, 11 entries
// 4af0a6/4af0f6/4af133/4af1b4/4af14f/4af14f/4af130/4af1b4/4af18b/4af185/4af18b) =
// exactly the switch below: case 6 stores overview=0 then falls into the case-2 body
// at 0x004af133; case 9 stores combat=0 into the case-8/10 body at 0x004af18b;
// 3/7 = the default at 0x004af1b4. The index expression [ESI+0xc8] + 4*[ESI+0x40]
// with `CMP 0xa / JA default` (0x004af08a..9f) WAS re-read this session (V052b had
// flagged "index expression itself not re-read" there).
// Two reply corrections made at merge, both seen in the asm listing this session:
//  (1) net-interest distSq 0x004af5e0..05/0f5f5: the float-spilled difference is the X
//      one (0x004af5f5 FST stores dx's rounded copy; FMUL float [ESP+0x14] at 0x004af5fd
//      multiplies the unrounded dx register -> dx80 * dx_float) and dz is squared PURE
//      80-bit (FLD ST1 / FMUL ST2 at 0x004af5f9..03, raw bytes re-read M138m). The
//      original reply AND this banner had it mirror-swapped (dz rounded) - both wrong;
//      the code comment at 0x004af5f5 (G0003 row4) carries the corrected trace.
//  (2) key-0x23 gate 0x004ae8d6 `TEST byte ptr [ESI+0x48],BL`: BL was loaded from the
//      input-state byte at 0x004ae278 and is 0 on every path reaching here (0x004ae27d
//      JNZ exits otherwise), so that term is ALWAYS false; the reply's `flags48 & 0x02`
//      was wrong. The other three key gates test real immediates (0x08/0x04/0x01).
// .rdata constants 0x0053d070..0x0053d0dc dumped via Ghidra read_memory this session:
// 070=pi 07c=0.5f 08c=15.0f 094=1.0f 098=10.0f 09c=0.0f 0a0=+0.125f 0a4=-0.125f
// 0a8=+0.0100014f 0ac=-1.5f 0b0=-0.0100014f 0b4=+1.5f 0b8=2.0f 0bc=-1.0f 0c0=-2.0f
// 0c4=3.0f 0c8=160.0f 0cc=5000.0f 0d0=-1024.0f 0d4=-512.0f 0d8=0.03125f
// .data frame-time scalar (0x004ae2df FLD [0x00589a4c]); identical to the define at
// line ~1560, needed here first.

// .data camera tuning floats at 0x00589a00..4c, all read/written through this function;
// 0x00589a4c already had the g_fYawSpeed_589a4c token (0x004aff78), redefined here in
// textually-identical form so this block can reference it before that line.

// Globals whose canonical tokens live in other files (names kept, file-local defines -
// repo pattern): [0x005749d0] is g_nWorldState_5749d0 (explore.cpp:4285; read as the
// mouse-wheel delta at 0x004ae377.., cleared in the tail 0x004af6a5), [0x005b9cd0] is
// g_bShowRangeRings_5b9cd0 (explore.cpp:324; XOR 1 at 0x004aebef-200), [0x00573c2c] is
// g_NetSendSuppressed_573c2c (net_sync.cpp:4195; net-interest pause gate at
// 0x004af553..5b), [0x005b8724] is g_nWorldState_5b8724 (explore.cpp:4345; float
// horizon-offset view used here, FST/FSTP at 0x004af295/004af2a8).
#define g_fDefaultFarPlane_5be624   g_HorizonDist_5be624      // globals.h token, float

// Camera net-interest tables (all zero-filled .data in the image except the tier index
// table; Ghidra read_memory 0x00573c2c..0x00573c67 all zeros this session):
//   0x00573c30 = 4 slot-active flag dwords, 0x00573c40..0x00573c5c = 4 (x,z) float pairs
//   (G0003 row3 corrected this session: loop 0x004af5d2..004af67a reads X=[EBX-4],
//    Z=[EBX] with EBX = 0x004af5cd starting 0x573c44, EBX += 8, EDX += 4,
//    `CMP EBX,0x573c64 / JL` -> pair base 0x00573c40, last pair 0x573c58/0x573c5c),
//   0x00541320..0x0054133c = tier base-index table, [0x541320 + (full<<4) + {0,4,8,12}],
//   dword index (full<<2)+{0..3} (0x004af61a/33/4a/5b),
//   0x005422b8 = per-slot net masks, [tableBase + offset/4 dwords] (OR at 0x004af663).
#define g_pCamNetSlotFlags_573c30   ((int32_t *)(uintptr_t)0x00573c30u)
#define g_pCamNetSlotPos_573c40     ((const float *)(uintptr_t)0x00573c40u)
#define g_pCamNetTierIdx_541320     ((const uint32_t *)(uintptr_t)0x00541320u)
#define g_pCamNetSlotMask_5422b8    ((const uint32_t *)(uintptr_t)0x005422b8u)

// Culling/clip/listener block written at 0x005e15c8..0x005e161c (0x004af42b..004af511);
// the 0x5e15e0..600 part is the transpose of the 3x3 view matrix at 0x00558e08 (stride
// 4 dwords) into a stride-3 block (0x004af30b..004af3a0).
#define g_pViewMatBlock_558e08      ((const float *)(uintptr_t)0x00558e08u)  // &g_ViewMat_00558e08

// The +0xf8 pointer field (component.h netInterestCfg_f8) targets this config; field
// offsets proven by 0x004af575 ([+0x00]), 0x004af5bc ([+0x04]) and the tier compares
// 0x004af609/22/3b ([+0x08]/[+0x0c]/[+0x10]).
struct CameraNetInterestConfig {
    uint32_t updateIntervalMs;           // +0x00
    int32_t  fullUpdatePeriod;           // +0x04
    float    distSqTier0;                // +0x08
    float    distSqTier1;                // +0x0c
    float    distSqTier2;                // +0x10
};
static_assert(offsetof(CameraNetInterestConfig, updateIntervalMs) == 0x00, "cfg 00");
static_assert(offsetof(CameraNetInterestConfig, fullUpdatePeriod) == 0x04, "cfg 04");
static_assert(offsetof(CameraNetInterestConfig, distSqTier0) == 0x08, "cfg 08");
static_assert(offsetof(CameraNetInterestConfig, distSqTier1) == 0x0c, "cfg 0c");
static_assert(offsetof(CameraNetInterestConfig, distSqTier2) == 0x10, "cfg 10");

// External callees (conventions re-verified against the call sites in this session's
// disassembly; callee RETs per the cited canonical comments):
//   0x004e4780/0x004e48e0: __fastcall(CL=vk, EDX=1), RET 0 - rebuilt input.cpp:526/583;
//   0x005220f0/0x005221c0: thiscall(g_SoundMgr_5b78c8, cue) RET 4 - rebuilt
//     msound.cpp:2564/2565 (SoundPlayChannel/SoundAccumChannel); macro names per the
//     file-local tokens below (identical text to the defines at lines ~669/~798 and
//     explore.cpp:1196);
//   0x00427560: __fastcall(ECX=dst, EDX=srcA) + 1 stack srcB, RET 4 (no ADD ESP after
//     0x004af518; Mat4_Multiply component.cpp:59);
//   0x004d3d70: __fastcall(ECX=&eye, EDX=&angles), no stack args, plain RET (0x004af306
//     with LEA EDX/ECX at 004af2ff..304 and no pushes; rebuilt explore_render.cpp:1744);
//   0x004d3ea0: __fastcall(ECX=0x5bde68, EDX=0x5bde58) + 3 stack floats (far, halfW,
//     halfH pushed at 0x004af3f1..f9 then CALL 004af3fe), RET 0xc (rebuilt
//     explore_render.cpp:1831 - do NOT hook 0x004d3ea0 a second time);
//   0x00408430: __fastcall(ECX=[[0x00574644]], EDX=&slotMask) + 1 stack ([ESI+0x70])
//     RET 4 (call site 0x004af688..98, no ADD ESP; reply STEP 3 / V052b check);
//   0x00429d20: thiscall(ECX=fortress), no stack args (CALL 0x004aebc1, no ADD ESP;
//     Ghidra fn.py body uses in_ECX only) - picks the highest-priority repair blueprint
//     and writes [fort+0x518] (Ghidra: *(undefined4 *)(in_ECX + 0x518) = 0xffffffff).
#define CInputMapper_WasKeyPressed \
    RE_FUNC(uint8_t (__attribute__((fastcall)) *)(uint8_t, int), 0x004e4780)
#define CInputMapper_IsKeyDown \
    RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint8_t, int), 0x004e48e0)
#define Mat4_Multiply \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *, const void *, const void *), 0x00427560)
#define Render_SetViewMatrixFromCameraPosAndAngles \
    RE_FUNC(void (__attribute__((fastcall)) *)(const void *, const void *), 0x004d3d70)
#define Render_SetProjectionMatrixFromFrustum \
    RE_FUNC(int32_t (__attribute__((fastcall)) *)(const void *, const void *, float, float, float), 0x004d3ea0)
#define NetSend_LocalSlotInfo_0E \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *, uint32_t *, const float *), 0x00408430)
#define CFortress_SelectHighestPriorityRepairBlueprint \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00429d20)
#define SoundPlayChannel \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0)
#define SoundAccumChannel \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005221c0)

// Later-in-file rebuilt locals called directly (canonical names):
void __attribute__((thiscall)) CCameraController_UpdateAutoCombatZoom(CCameraController *self);
int32_t __attribute__((thiscall)) CCameraController_InterpolatePitchAndDistance(
        CCameraController *self, float targetPitch, float maxPitchStep,
        float targetDist, float maxDistStep);
void __attribute__((thiscall)) CCameraController_ToggleBuildMode(CCameraController *self);
int32_t __attribute__((thiscall)) CCameraController_AdjustPitchForTerrainCollision(
        CCameraController *self, float yaw);
void __attribute__((thiscall)) CCameraController_ComputeEyeAndLookAtPositions(
        CCameraController *self, float pitch, float yaw, float dist);

// 0x004ae220 (Ghidra CCameraController_UpdateAndApplyMatrices, renamed in V051b/V052b):
// per-frame camera update: reads the mouse wheel / PgUp-PgDn / End-Home / arrow / W-E
// keys, the joystick (0x005eee3c) and the UI hold flags (+0x48), applies distance and
// pitch presets (array at +0x1c = distance, +0x24 = pitch, indexed by field14, each
// unrolled x4 per wheel notch at 0x004ae398..56f / 0x004ae59d..7f3), toggles V/B/C/I/X,
// handles the W+E and E+W yaw-lock combo, interpolates toward the overview/combat-zoom
// targets through the 11-entry switch, then (last viewport or force flag +0xd4)
// recomputes eye/look-at, view+projection matrices, the 0x005e15xx clip/cull block and
// the per-player net interest slot mask.
void __attribute__((thiscall)) CCameraController_UpdateAndApplyMatrices(
        CCameraController *self, int32_t bSkipNetUpdate) {
    CFortress *fort = self->targetFortress;              // 0x004ae230 MOV ECX,[ESI]
    if (fort != NULL && fort->isActive == 0)             // 0x004ae234/36 [fort+0x4700]
        self->fieldd0 = 1;                               // 0x004ae23e
    self->inputActiveFlags4c = 0;                        // 0x004ae244

    float ovRadius;                                      // local slot [ESP+0x14]
    // M143g #23-K3: 004ae24d FCOMP 10.0f + TEST AH,0x1 / JZ - the 10.0f clamp arm
    // (004ae25a) runs for radius < 10 OR unordered (NaN radius -> 10.0f, the old C
    // '<' kept the NaN).
    if (x87_c0((long double)fort->radius,                // 0x004ae247..55
               (long double)k_fMinOverviewRadius_53d098))
        ovRadius = 10.0f;                                // 0x004ae25a (0x41200000)
    else
        ovRadius = fort->radius;                         // 0x004ae264..6a

    // 0x004ae26e..7b: input state block [0x005bbe64] byte +1 == 0 gates ALL camera
    // input; [0x004af05a] (below the input section) is the join for the skip paths.
    if (*(const uint8_t *)((const uint8_t *)g_pScreen5bbe64 + 1) == 0) {
        if ((fort->flags & 0x4000u) == 0) {              // 0x004ae283..89 (AH & 0x40)
            self->field40 = 0;                           // 0x004af051 overview
            self->fieldc8 = 0;                           // 0x004af054 combat
        } else if (g_pModal573bbc != NULL &&
                   *(const int32_t *)((const uint8_t *)g_pModal573bbc + 0xa0) != 0) {
            // 0x004ae28f..a2: script camera object active (its +0xa0 non-zero)
            if ((g_bMultiplayerMode_5b8868 == 0 || g_pGameModeState_5b78d0[0x16] != 0) &&
                g_bSkipTerrainRender_5b7888 == 0 && self->fielde4 == 0) {   // 0x004ae2a8..cd
                // yaw-offset decay toward 0 (0x004ae2cf..ff, 0x004ae306..3a): the
                // step is frameTime * 0.125 kept 80-bit (FLD/FMUL), compared with
                // FCOM, subtracted in 80-bit, ONE round at the FSTP.
                // M143g #23-K3 (asm re-read 2026-11-28): the step is the 80-bit
                // FLD/FMUL product; 0x004ae2eb FCOM [ESI+8] puts ST0 = step against
                // the float yaw, TEST AH,0x41: ZERO (0x004ae301/03) only when C0 and
                // C3 are both clear (step > yaw ORDERED); the subtract arm also runs
                // for step == yaw and for UNORDERED (NaN yaw stays NaN, the old '>='
                // zeroed it). Guard 0x004ae2d2 TEST AH,0x41 / JNZ skips on yaw <= 0
                // or NaN alike - C's '>' already matches.
                if (self->yawOffset > k_fZero_53d09c) {                 // 0x004ae2cf..d8
                    long double step = (long double)g_fYawSpeed_589a4c
                                     * (long double)k_fYawSpeedPos_53d0a0;
                    if (x87_c0c3(step, (long double)self->yawOffset))   // 0x004ae2eb..f3
                        self->yawOffset = (float)((long double)self->yawOffset - step);
                    else
                        self->yawOffset = 0.0f;                         // 0x004ae301..03
                }
                // M143g #23-K3: guard 0x004ae309 FCOMP 0 / TEST AH,0x1 / JZ skips
                // ONLY on yaw >= 0 ordered - a NaN yaw ENTERS (C's '<' skipped it),
                // and inside, FCOM 0x004ae322 (ST0 = negative step vs yaw, TEST
                // AH,0x1 / JNZ 0x004ae338) zeroes on step < yaw OR unordered, so a
                // NaN yaw is clamped to 0.0f; subtract only when step >= yaw ordered.
                if (x87_c0((long double)self->yawOffset,                // 0x004ae306..0f
                           (long double)k_fZero_53d09c)) {
                    long double step = (long double)g_fYawSpeed_589a4c
                                     * (long double)k_fYawSpeedNeg_53d0a4;
                    if (!x87_c0(step, (long double)self->yawOffset))    // 0x004ae322..27
                        self->yawOffset = (float)((long double)self->yawOffset - step);
                    else
                        self->yawOffset = 0.0f;                         // 0x004ae338..3a
                }
            }
            if (self->field34 != 0)                      // 0x004ae33d
                CCameraController_UpdateAutoCombatZoom(self);  // 0x004ae348
        } else {
            // No script camera: wheel zoom/pitch (0x004ae377..004ae805). The original
            // reloads [0x005749d0] at loop top (0x004ae377) and decrements/increments
            // the global at loop tail (0x004ae571..79 / 0x004ae7f5..fb); each body is
            // 4 unrolled copies of the same clamp chain.
            if (self->field40 == 0 && self->fieldc8 == 0 && self->field18 == 0) {  // 0x004ae352..71
                float *presetDist  = (float *)&self->presetPitch1c;  // +0x1c/+0x20 array
                float *presetPitch = (float *)&self->preset24;       // +0x24/+0x28 array
                while (g_nWorldState_5749d0 > 0) {                   // 0x004ae377..7e
                    if (CInputMapper_IsKeyDown(0x04, 1) != 0) {       // 0x004ae384..88 CL=4
                        // wheel up + zoom key: dist += step clamp max (0x004ae398..483)
                        for (int i = 0; i < 4; i++) {
                            self->inputActiveFlags4c |= 2;
                            int idx = self->field14;
                            presetDist[idx] = presetDist[idx] + g_fDistStep_589a3c;
                            if (presetDist[idx] >= g_fMaxPresetDist_589a38)   // TEST AH,0x41
                                presetDist[idx] = g_fMaxPresetDist_589a38;    // JNZ skips;
                                                                               // store on >=
                        }
                    } else {
                        // pitch -= step clamp min (0x004ae488..56f)
                        for (int i = 0; i < 4; i++) {
                            self->inputActiveFlags4c |= 8;
                            int idx = self->field14;
                            presetPitch[idx] = presetPitch[idx] - g_fPitchStep_589a48;
                            if (!(presetPitch[idx] >= g_fMinPresetPitch_589a40))
                                presetPitch[idx] = g_fMinPresetPitch_589a40;  // 0x004ae4b3 JZ
                        }
                    }
                    g_nWorldState_5749d0 = g_nWorldState_5749d0 - 1;  // 0x004ae571..79
                }
                while (g_nWorldState_5749d0 < 0) {                   // 0x004ae584..86 (JS loop)
                    if (CInputMapper_IsKeyDown(0x04, 1) != 0) {       // 0x004ae58c..97
                        // wheel down + zoom key: dist -= step floored at
                        // max(fortress radius, 15.0f) * scale, 80-bit (0x004ae59d..6ab)
                        for (int i = 0; i < 4; i++) {                 // 4 unrolled copies
                            self->inputActiveFlags4c |= 1;            // 0x004ae5a2/5fc/656/6b0
                            float r = self->targetFortress->radius;   // 0x004ae5a0/5a7 [fort+0x1c18]
                            // M143g #23-K3: 004ae5ad FCOMP 15.0f TEST AH,0x1 / JZ ->
                            // the 15.0f arm (004ae5ba) also runs when radius is NaN.
                            long double minD = (x87_c0((long double)r,
                                                      (long double)k_fMinFortressRadius_53d08c)
                                                  ? (long double)k_fMinFortressRadius_53d08c
                                                  : (long double)r)
                                             * (long double)g_fMinDistScale_589a34;  // 0x004ae5de FMUL
                            int idx = self->field14;
                            float *pd = (float *)&self->presetPitch1c;
                            pd[idx] = pd[idx] - g_fDistStep_589a3c;    // 0x004ae5cb..d9
                            if (minD >= (long double)pd[idx])          // 0x004ae5e8 FCOM;
                                pd[idx] = (float)minD;                 // TEST AH,0x41 JNZ pops
                        }                                              // (store on >=, reply's
                                                                       // ">" same bits on ==)
                    } else {
                        // pitch += step clamp max (0x004ae70a..7f3)
                        for (int i = 0; i < 4; i++) {
                            self->inputActiveFlags4c |= 4;             // 0x004ae712/54f/787/7bf
                            int idx = self->field14;
                            float *pp = (float *)&self->preset24;
                            pp[idx] = g_fPitchStep_589a48 + pp[idx];   // 0x004ae71a..28
                            if (pp[idx] >= g_fMaxPresetPitch_589a44)   // 0x004ae73d JNZ
                                pp[idx] = g_fMaxPresetPitch_589a44;
                        }
                    }
                    g_nWorldState_5749d0 = g_nWorldState_5749d0 + 1;   // 0x004ae7f5..fb INC/JS
                }
                // 0x004ae806..004ae9a3: PgDn/PgUp/End/Home keys while Ctrl (0x11) is UP;
                // gates are IsKeyDown || (inputHoldFlags48 bit) || joystick bit
                // (0x005eee3c >> 11/10/9>>7/6); the 0x23 block tests [ESI+0x48] AND BL,
                // BL==2 (see fix note there - G0003 row1).
                if (CInputMapper_IsKeyDown(0x11, 1) == 0) {          // 0x004ae806..11
                    if (CInputMapper_IsKeyDown(0x22, 1) != 0 ||
                        (self->inputHoldFlags48 & 0x08u) != 0 ||
                        ((g_uJoystickButtons_5eee3c >> 11) & 1u) != 0) {
                        self->inputActiveFlags4c |= 8;               // 0x004ae838..40
                        int idx = self->field14;
                        float *pp = (float *)&self->preset24;
                        pp[idx] = pp[idx] - g_fPitchStep_589a48;      // 0x004ae843..4f
                        if (!(pp[idx] >= g_fMinPresetPitch_589a40))   // 0x004ae862 JZ
                            pp[idx] = g_fMinPresetPitch_589a40;
                    }
                    if (CInputMapper_IsKeyDown(0x21, 1) != 0 ||
                        (self->inputHoldFlags48 & 0x04u) != 0 ||
                        ((g_uJoystickButtons_5eee3c >> 10) & 1u) != 0) {
                        self->inputActiveFlags4c |= 4;               // 0x004ae891..99
                        int idx = self->field14;
                        float *pp = (float *)&self->preset24;
                        pp[idx] = g_fPitchStep_589a48 + pp[idx];      // 0x004ae89c..a8
                        if (pp[idx] >= g_fMaxPresetPitch_589a44)      // 0x004ae8bd JNZ skips
                            pp[idx] = g_fMaxPresetPitch_589a44;       // store on >=
                    }
                    if (CInputMapper_IsKeyDown(0x23, 1) != 0 ||
                        (self->inputHoldFlags48 & 0x02u) != 0 ||
                        (((g_uJoystickButtons_5eee3c & 0xffu) >> 7) & 0xffu) != 0) {
                        // 0x004ae8d6: TEST byte [ESI+0x48],BL with BL==2 - MOV EBX,2 at
                        // 0x004ae355 (G0003 row1: every path into the key block passes
                        // 0x004ae355; EBX is never written in 0x004ae355..0x004ae8d6,
                        // range scanned THIS session; the old "BL==0 from 0x004ae278"
                        // comment was wrong). Target 0x004ae8ec ORs EAX,EBX (bit 1) in.
                        self->inputActiveFlags4c |= 2;               // 0x004ae8ec..f4
                        int idx = self->field14;
                        float *pd = (float *)&self->presetPitch1c;
                        pd[idx] = g_fDistStep_589a3c + pd[idx];       // 0x004ae8f7..903
                        if (pd[idx] >= g_fMaxPresetDist_589a38)       // 0x004ae918 JNZ skips
                            pd[idx] = g_fMaxPresetDist_589a38;        // store on >=
                    }
                    if (CInputMapper_IsKeyDown(0x24, 1) != 0 ||
                        (self->inputHoldFlags48 & 0x01u) != 0 ||
                        ((((g_uJoystickButtons_5eee3c & 0xffu) >> 6) & 1u)) != 0) {
                        self->inputActiveFlags4c |= 1;               // 0x004ae94a..51
                        float r = fort->radius;                      // 0x004ae954 (ECX=[ESI])
                        // M143g #23-K3: 004ae95a FCOMP 15.0f TEST AH,0x1 / JZ ->
                        // the 15.0f arm (004ae967) also runs when radius is NaN.
                        long double minD = (x87_c0((long double)r,
                                                  (long double)k_fMinFortressRadius_53d08c)
                                              ? (long double)k_fMinFortressRadius_53d08c
                                              : (long double)r)
                                         * (long double)g_fMinDistScale_589a34;  // 0x004ae98b
                        int idx = self->field14;
                        float *pd = (float *)&self->presetPitch1c;
                        pd[idx] = pd[idx] - g_fDistStep_589a3c;       // 0x004ae975..86
                        if (minD >= (long double)pd[idx])             // 0x004ae999 JNZ pop
                            pd[idx] = (float)minD;                    // 0x004ae99e FSTP
                    }
                }
                // 0x004ae9a4..004aeab7: frustum shear (g_camAnglePitch/Yaw, .rdata
                // steps, .data defaults [0x00589a70/74]); arrow keys only in the
                // game-mode/demo-fail branch.
                if ((g_bMultiplayerMode_5b8868 == 0 || g_pGameModeState_5b78d0[0x16] != 0) &&
                    g_bSkipTerrainRender_5b7888 == 0) {              // 0x004ae9a4..c0
                    g_camAnglePitch = g_defaultPitch;                // 0x004aeaa0..b2
                    g_camAngleYaw   = g_defaultYaw;                  // (dword MOVs)
                } else {
                    if (CInputMapper_IsKeyDown(0x25, 1) != 0) {      // left: 0x004ae9c6
                        long double s = (long double)g_camAnglePitch
                                      - (long double)k_fShearStepPos_53d0a8;
                        g_camAnglePitch = (float)s;                  // 0x004ae9df FST
                        // M143g #23-K3: FST 004ae9df keeps the 80-bit s in ST0 and
                        // 004ae9e5 FCOMP -1.5f + TEST AH,0x1 / JZ clamps on s < -1.5
                        // OR unordered (NaN shear -> -1.5f).
                        if (x87_c0(s, (long double)k_fShearMin_53d0ac))  // 0x004ae9e5..f0
                            g_camAnglePitch = -1.5f;                 // 0x004ae9f2 (= 53d0ac)
                    }
                    if (CInputMapper_IsKeyDown(0x27, 1) != 0) {      // right: 0x004ae9fc
                        long double s = (long double)g_camAnglePitch
                                      - (long double)k_fShearStepNeg_53d0b0;
                        g_camAnglePitch = (float)s;                  // 0x004aea15 FST
                        if (s > (long double)k_fShearMax_53d0b4)     // 0x004aea23 JNZ
                            g_camAnglePitch = 1.5f;                  // 0x004aea28 (= 53d0b4)
                    }
                    if (CInputMapper_IsKeyDown(0x26, 1) != 0) {      // up: 0x004aea32
                        long double s = (long double)g_camAngleYaw
                                      - (long double)k_fShearStepNeg_53d0b0;
                        g_camAngleYaw = (float)s;                    // 0x004aea4b FST
                        if (s > (long double)k_fShearMax_53d0b4)     // 0x004aea59 JNZ
                            g_camAngleYaw = 1.5f;                    // 0x004aea5e
                    }
                    if (CInputMapper_IsKeyDown(0x28, 1) != 0) {      // down: 0x004aea68
                        long double s = (long double)g_camAngleYaw
                                      - (long double)k_fShearStepPos_53d0a8;
                        g_camAngleYaw = (float)s;                    // 0x004aea81 FST
                        if (x87_c0(s, (long double)k_fShearMin_53d0ac))  // 0x004aea87..92, same NaN arm
                            g_camAngleYaw = -1.5f;                   // 0x004aea94
                    }
                }
            }
            // 0x004aeab8..004aecac: hotkeys V/B/C/I/X then the W+E / E+W yaw-lock
            // combos. The original's viewport sentinel is EDI (XOR EDI,EDI at
            // 0x004aeac3-joined paths) and == 0 on every path here; g_TickInFrame
            // ([0x00574cd0]) is compared against it.
            if (CInputMapper_WasKeyPressed(0x56, 1) != 0 && g_TickInFrame == 0) {
                int t = self->field2c ^ 1;                            // 0x004aead0..d5
                self->field2c = t;
                SoundAccumChannel(g_SoundMgr_5b78c8, t != 0 ? 0xac : 0xab);   // ead8..ec
                if (self->mode38 != 0) {                              // 0x004aeaf1 [+0x38]
                    if (self->field2c != 0) self->field40 = 2;        // 0x004aeafb
                    else if (self->field40 == 2) self->field40 = 1;   // 0x004aeb00..05
                }
            }
            if (CInputMapper_WasKeyPressed(0x42, 1) != 0 &&
                g_TickInFrame == 0 && g_bSkipTerrainRender_5b7888 == 0)
                CCameraController_ToggleBuildMode(self);              // 0x004aeb2a CALL 004b0090
            if (CInputMapper_WasKeyPressed(0x43, 1) != 0 && g_TickInFrame == 0) {
                int t = self->field34 ^ 1;                            // 0x004aeb46..4b
                self->field34 = t;
                if (t == 0 && self->fieldc8 == 2)                     // 0x004aeb4e..58
                    self->fieldc8 = 1;
                SoundAccumChannel(g_SoundMgr_5b78c8, t != 0 ? 0xa8 : 0xa7);   // aeb5e..74
            }
            if (CInputMapper_WasKeyPressed(0x49, 1) != 0 && g_TickInFrame == 0) {
                // M143g #23 (CONTROL_FLOW_ORDER): the [0x005bde80] chain is read
                // ONLY on the i514 == 0 arm (0x004aebac MOV ECX,[0x005bde80];
                // 0x004aebb2 MOV EDX,[ECX]; 0x004aebba/a0 second [0x005bde80] read
                // for the 0x00429d20 ECX); the i514 != 0 arm stores through
                // EAX = [ESI] (self->targetFortress) alone.  The old load ABOVE the
                // test dereferenced a NULL g_pCameraController_5bde80 where the
                // original never touches it.
                if (self->targetFortress->i514 != 0) {                // 0x004aeb8e..96
                    self->targetFortress->i514 = 0;                   // 0x004aeb98
                    *(int32_t *)&self->targetFortress->byte518 = -1;  // 0x004aeba0 writes a
                                                                      // full DWORD -1 (the
                                                                      // byte518 slot at 0x518
                                                                      // is clobbered to 0x51b)
                } else {                                              // 0x004aebac, i514 == 0:
                    CFortress *mf = ((CCameraController *)g_pCameraController_5bde80)
                                        ->targetFortress;             // 0x004aebac..b2 [[5bde80]]
                    mf->i514 = 1;                                     // 0x004aebb4
                    CFortress_SelectHighestPriorityRepairBlueprint(mf);  // 0x004aebc1
                }
                SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c);             // 0x004aebc6..d1
            }
            if (CInputMapper_WasKeyPressed(0x58, 1) != 0) {
                if (g_TickInFrame != 0) goto lab_004aecb1;            // 0x004aebe3..e9
                g_bShowRangeRings_5b9cd0 ^= 1;                        // 0x004aebef..fc (XOR 1)
                SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c);             // 0x004aec02..08
            }
            if (g_TickInFrame != 0) goto lab_004aecb1;                // 0x004aec0d..13
            if (CInputMapper_WasKeyPressed(0x45, 1) != 0 &&
                CInputMapper_IsKeyDown(0x57, 1) != 0) {               // E then W held: 0x004aec19..31
                self->fielde4 = 2;                                    // 0x004aec33 MOV [+0xe4],2
                if ((g_bMultiplayerMode_5b8868 == 0 ||
                     g_pGameModeState_5b78d0[0x16] != 0) &&
                    g_bSkipTerrainRender_5b7888 == 0)
                    SoundAccumChannel(g_SoundMgr_5b78c8, 0xaf);      // 0x004aec8f..a7
                goto lab_004af043;                                    // 0x004aecac
            }
            if (g_TickInFrame != 0) goto lab_004aecb1;                // 0x004aec4d..53
            if (CInputMapper_WasKeyPressed(0x57, 1) != 0 &&
                CInputMapper_IsKeyDown(0x45, 1) != 0) {               // W then E held: 0x004aec55..6d
                self->fielde4 = 2;                                    // 0x004aec6f
                if ((g_bMultiplayerMode_5b8868 == 0 ||
                     g_pGameModeState_5b78d0[0x16] != 0) &&
                    g_bSkipTerrainRender_5b7888 == 0)
                    SoundAccumChannel(g_SoundMgr_5b78c8, 0xaf);      // 0x004aec8f..
                goto lab_004af043;                                    // 0x004aec89 JZ
            }

        lab_004aecb1:
            // 0x004aecb1..0x004af043: nothing held -> decay (0x004aecf5..004aed98, the
            // same two-step chain as the script-camera block at 0x004ae2cf) or arm
            // fielde4 = 1 (0x004aed9d); something held -> four rotate sub-blocks with
            // pi wrap loops (0x004aeda8..0x004af041), each re-loading [ESI+0x8] per
            // iteration (FSUBR float / FST pair; the wrap comparisons run on the
            // UNROUNDED 80-bit copy on the stack).
            if (CInputMapper_IsKeyDown(0x45, 1) == 0 &&
                CInputMapper_IsKeyDown(0x57, 1) == 0 &&
                (self->inputHoldFlags48 & 0x30u) == 0 &&
                (g_uJoystickButtons_5eee3c & 0x300u) == 0) {          // 0x004aecb1..cef
                if ((g_bMultiplayerMode_5b8868 == 0 ||
                     g_pGameModeState_5b78d0[0x16] != 0) &&
                    g_bSkipTerrainRender_5b7888 == 0 &&
                    self->fielde4 == 0) {                             // 0x004aecf5..ed21
                    // M143g #23-K3: same flag shapes as the script-camera copy above,
                    // re-read at 0x004aed23..95 this session (inner compares TEST
                    // AH,0x41 zero-only-when-ordered-greater / TEST AH,0x1 zero on
                    // less-or-unordered; the -yaw guard runs on NaN too).
                    if (self->yawOffset > k_fZero_53d09c) {           // 0x004aed23..58
                        long double step = (long double)g_fYawSpeed_589a4c
                                         * (long double)k_fYawSpeedPos_53d0a0;
                        if (x87_c0c3(step, (long double)self->yawOffset))
                            self->yawOffset = (float)((long double)self->yawOffset - step);
                        else
                            self->yawOffset = 0.0f;                   // 0x004aed55..57
                    }
                    if (x87_c0((long double)self->yawOffset,           // 0x004aed5a..68
                               (long double)k_fZero_53d09c)) {
                        long double step = (long double)g_fYawSpeed_589a4c
                                         * (long double)k_fYawSpeedNeg_53d0a4;
                        if (!x87_c0(step, (long double)self->yawOffset))
                            self->yawOffset = (float)((long double)self->yawOffset - step);
                        else
                            self->yawOffset = 0.0f;                   // 0x004aed93..95
                    }
                } else {
                    self->fielde4 = 1;                                // 0x004aed9d
                }
            } else {
                // E held (0x004aeda8..ee61): flag 0x20, yaw -= frameTime * +0.125f,
                // wrap [-pi, pi]: positive loop while yaw >= pi, negative loops STRICT
                // "<" at BOTH tests (G0003 row5 re-read this session): guard 0x004aee07
                // FCOMP [ESI+0x8] with ST0 = pi*[0x0053d0bc]=-1.0f product = -pi,
                // TEST AH,0x41 JNZ skips -pi >= yaw and UNORDERED alike, so the loop is
                // entered only when yaw < -pi; in-loop 0x004aee31 FCOMPP (yaw80 vs -pi)
                // + TEST AH,0x1 JNZ loops only while yaw < -pi. yaw == -pi stays -pi
                // (the old "<=" wrapped it to +pi - wrong).
                if (CInputMapper_IsKeyDown(0x45, 1) != 0) {
                    self->inputActiveFlags4c |= 0x20;                 // 0x004aedbe OR mem,ECX
                    // M143g (review 1126 #23-K4, asm re-read 2026-11-28, block shape
                    // 004aedc1..004aee38 = x87expr --from 004aecb1 --to 004af050):
                    // FLD speed; FMUL [0x53d0a0]; FSUBR [ESI+0x8] -> y80 in ST0;
                    // 004aedd0 FST [ESI+0x8] stores float(y80) but KEEPS y80, and
                    // 004aedd3 FCOMP pi + TEST AH,0x1 / JNZ tests the 80-bit copy
                    // (exit on y80 < pi OR unordered). Loop body 004aede0: FLD pi,
                    // FADD ST0,ST0, FSUBR [ESI+0x8] (RE-LOADS the float field), FST,
                    // FCOMP y80 vs pi, JZ back while C0 clear. The old code compared
                    // the rounded field, so a y80 just below float(pi) that rounds UP
                    // to pi wrapped a whole 2*pi the original does not (and the
                    // mirror case near -pi).
                    long double y80 = (long double)self->yawOffset
                        - (long double)g_fYawSpeed_589a4c * (long double)k_fYawSpeedPos_53d0a0;
                    self->yawOffset = (float)y80;                      // 004aedd0 FST
                    if (!x87_c0(y80, (long double)k_fPi_53d070)) {     // 004aedd3 TEST 0x1 / JNZ out
                        do {
                            y80 = (long double)self->yawOffset         // 004aede8 FSUBR re-loads
                                - ((long double)k_fPi_53d070 + (long double)k_fPi_53d070);
                            self->yawOffset = (float)y80;              // 004aedeb FST
                        } while (!x87_c0(y80, (long double)k_fPi_53d070));  // 004aedf9 JZ back
                    }
                    // 004aedfb..004aee38: entry guard 004aee07 FCOMP with ST0 = pi*-1.0f
                    // product, operand 2 = the FLOAT FIELD; TEST AH,0x41 / JNZ skips when
                    // -pi <= field OR unordered (enters only on field < -pi ordered). In
                    // loop: FST keeps y80, 004aee31 FCOMPP compares y80 vs a FRESH
                    // pi*-1.0f, TEST AH,0x1 / JNZ loops while y80 < -pi OR unordered.
                    if (!x87_c0c3((long double)k_fPi_53d070 * (long double)k_fNegOne_53d0bc,
                                  (long double)self->yawOffset)) {
                        do {
                            y80 = (long double)self->yawOffset
                                - (long double)k_fPi_53d070 * (long double)k_fNegTwo_53d0c0;
                            self->yawOffset = (float)y80;              // 004aee20 FST
                        } while (x87_c0(y80,
                                (long double)k_fPi_53d070 * (long double)k_fNegOne_53d0bc));
                    }
                    if ((g_bMultiplayerMode_5b8868 == 0 ||
                         g_pGameModeState_5b78d0[0x16] != 0) &&
                        g_bSkipTerrainRender_5b7888 == 0 &&
                        self->fielde4 == 1)                           // 0x004aee59
                        self->fielde4 = 0;                            // 0x004aee61
                }
                // UI/joystick hold bit for E (0x004aee67: TEST [ESI+0x48],0x20 or joy>>9)
                if ((self->inputHoldFlags48 & 0x20u) != 0 ||
                    ((g_uJoystickButtons_5eee3c >> 9) & 1u) != 0) {
                    self->inputActiveFlags4c |= 0x20;                 // 0x004aee7a
                    // M143g #23-K4: same shape as the E-held block (asm block
                    // 004aee7f..004aeef4: FST keeps y80 for the FCOMP pi TEST AH,0x1
                    // guard/loop and the FCOMPP -pi loop; guards 004aeec3/004aeecb
                    // TEST AH,0x41).
                    long double y80 = (long double)self->yawOffset
                        - (long double)g_fYawSpeed_589a4c * (long double)k_fYawSpeedPos_53d0a0;
                    self->yawOffset = (float)y80;                      // 004aee8c FST
                    if (!x87_c0(y80, (long double)k_fPi_53d070)) {     // 004aee8f / JNZ out
                        do {
                            y80 = (long double)self->yawOffset
                                - ((long double)k_fPi_53d070 + (long double)k_fPi_53d070);
                            self->yawOffset = (float)y80;              // 004aeea7 FST
                        } while (!x87_c0(y80, (long double)k_fPi_53d070));  // 004aeeb5 JZ back
                    }
                    if (!x87_c0c3((long double)k_fPi_53d070 * (long double)k_fNegOne_53d0bc,
                                  (long double)self->yawOffset)) {     // 004aeec3 TEST 0x41
                        do {
                            y80 = (long double)self->yawOffset
                                - (long double)k_fPi_53d070 * (long double)k_fNegTwo_53d0c0;
                            self->yawOffset = (float)y80;              // 004aeedc FST
                        } while (x87_c0(y80,
                                (long double)k_fPi_53d070 * (long double)k_fNegOne_53d0bc));
                    }
                }
                // W held (0x004aef01..efb0): flag 0x10, yaw -= frameTime * -0.125f
                if (CInputMapper_IsKeyDown(0x57, 1) != 0) {
                    self->inputActiveFlags4c |= 0x10;                 // 0x004aef0c
                    // M143g #23-K4: shape read 2026-11-28 at 004aef0f..004aef86 -
                    // FLD speed; FMUL [0x53d0a4]; FSUBR [ESI+8]; 004aef1e FST keeps
                    // y80; 004aef21 FCOMP pi TEST AH,0x1 JNZ out / loop 004aef47
                    // JZ back; -pi guard 004aef55 FCOMP (pi*-1 vs FIELD) TEST AH,0x41
                    // JNZ out; 004aef7f FCOMPP (y80 vs fresh -pi) TEST AH,0x1 JNZ back.
                    long double y80 = (long double)self->yawOffset
                        - (long double)g_fYawSpeed_589a4c * (long double)k_fYawSpeedNeg_53d0a4;
                    self->yawOffset = (float)y80;                      // 004aef1e FST
                    if (!x87_c0(y80, (long double)k_fPi_53d070)) {     // 004aef2c JNZ out
                        do {
                            y80 = (long double)self->yawOffset         // 004aef36 re-load
                                - ((long double)k_fPi_53d070 + (long double)k_fPi_53d070);
                            self->yawOffset = (float)y80;              // 004aef39 FST
                        } while (!x87_c0(y80, (long double)k_fPi_53d070));  // 004aef47 JZ back
                    }
                    if (!x87_c0c3((long double)k_fPi_53d070 * (long double)k_fNegOne_53d0bc,
                                  (long double)self->yawOffset)) {     // 004aef5d JNZ out
                        do {
                            y80 = (long double)self->yawOffset
                                - (long double)k_fPi_53d070 * (long double)k_fNegTwo_53d0c0;
                            self->yawOffset = (float)y80;              // 004aef6e FST
                        } while (x87_c0(y80,
                                (long double)k_fPi_53d070 * (long double)k_fNegOne_53d0bc));
                    }                                                   // 004aef86 JNZ back
                    if ((g_bMultiplayerMode_5b8868 == 0 ||
                         g_pGameModeState_5b78d0[0x16] != 0) &&
                        g_bSkipTerrainRender_5b7888 == 0 &&
                        self->fielde4 == 1)                           // 0x004aefa6
                        self->fielde4 = 0;                            // 0x004aefae
                }
                // UI/joystick hold bit for W (0x004aefb4: TEST [ESI+0x48],0x10 or joy>>8)
                if ((self->inputHoldFlags48 & 0x10u) != 0 ||
                    ((g_uJoystickButtons_5eee3c >> 8) & 1u) != 0) {
                    self->inputActiveFlags4c |= 0x10;                 // 0x004aefc7
                    // M143g #23-K4: fourth copy of the rotate/wrap shape, asm
                    // 004aefca..004af041 (FST 004aefd9 keeps y80; FCOMP pi guards
                    // 004aefdc TEST AH,0x1 / loop 004aefff; -pi guard 004af010
                    // FCOMP pi*-1 vs FIELD TEST AH,0x41; FCOMPP 004af03a TEST
                    // AH,0x1 JNZ 0x004af01a back).
                    long double y80 = (long double)self->yawOffset
                        - (long double)g_fYawSpeed_589a4c * (long double)k_fYawSpeedNeg_53d0a4;
                    self->yawOffset = (float)y80;                      // 004aefd9 FST
                    if (!x87_c0(y80, (long double)k_fPi_53d070)) {     // 004aefe7 JNZ out
                        do {
                            y80 = (long double)self->yawOffset         // 004aeff1 re-load
                                - ((long double)k_fPi_53d070 + (long double)k_fPi_53d070);
                            self->yawOffset = (float)y80;              // 004aeff4 FST
                        } while (!x87_c0(y80, (long double)k_fPi_53d070));  // 004af002 JZ back
                    }
                    if (!x87_c0c3((long double)k_fPi_53d070 * (long double)k_fNegOne_53d0bc,
                                  (long double)self->yawOffset)) {     // 004af018 JNZ out
                        do {
                            y80 = (long double)self->yawOffset
                                - (long double)k_fPi_53d070 * (long double)k_fNegTwo_53d0c0;
                            self->yawOffset = (float)y80;              // 004af029 FST
                        } while (x87_c0(y80,
                                (long double)k_fPi_53d070 * (long double)k_fNegOne_53d0bc));
                    }                                                   // 004af041 JNZ back
                }
            }
        lab_004af043:
            if (self->field34 != 0)
                CCameraController_UpdateAutoCombatZoom(self);         // 0x004af043..4a
        }
    }

    // 0x004af05a..88: delayed yaw history ring (4 floats at +0x50, index +0x60): the
    // OLD slot value ([ESP+0x10]) is this frame's delayed yaw; the slot gets the
    // fortress heading [fort+0x20c]; the index wraps at 4 (0x004af07c).
    int h = self->headingHistoryIdx;                       // 0x004af05a
    float delayedYaw = self->headingHistory[h];            // 0x004af05d..67
    self->headingHistory[h] = self->targetFortress->heading;   // 0x004af06b..71
    h++;
    self->headingHistoryIdx = h;                           // 0x004af073..79
    if (h == 4)
        self->headingHistoryIdx = 0;                       // 0x004af07c..83

    // 0x004af08a..9f: index = combat(+0xc8) + 4*overview(+0x40), `CMP 0xa / JA` to the
    // default at 0x004af1b4; 11-entry table at 0x004af6bc (see banner).
    switch (self->fieldc8 + self->field40 * 4) {
    case 0:
        if (self->field18 == 0) {                          // 0x004af0a6..ab
            self->pitch    = ((float *)&self->preset24)[self->field14];         // 0x004af0b0..bb
            self->distance = ((float *)&self->presetPitch1c)[self->field14];
        } else if (CCameraController_InterpolatePitchAndDistance(
                       self,
                       ((float *)&self->preset24)[self->field14],
                       g_fNormalPitchSpeed_589a28,
                       ((float *)&self->presetPitch1c)[self->field14],
                       g_fNormalDistSpeed_589a1c) != 0) {   // 0x004af0c3..e2
            self->field18 = 0;                             // 0x004af0ea
        }
        break;
    case 1:
        if (CCameraController_InterpolatePitchAndDistance(
                self,
                ((float *)&self->preset24)[self->field14],
                g_fNormalPitchSpeed_589a28,
                ((float *)&self->presetPitch1c)[self->field14],
                g_fNormalDistSpeed_589a1c) != 0) {          // 0x004af0f6..12b
            self->fieldc8 = 0;
            self->field18 = 0;
        }
        break;
    case 6:
        self->field40 = 0;                                 // 0x004af130 (entry 6 -> falls into 2)
        // fall through
    case 2:
        CCameraController_InterpolatePitchAndDistance(     // 0x004af133..4d/1ad
            self, g_fCombatPitchRad_589a24, g_fNormalPitchSpeed_589a28,
            self->combatZoomDist_cc, g_fNormalDistSpeed_589a1c);
        break;
    case 4:
    case 5:
        if (CCameraController_InterpolatePitchAndDistance(
                self,
                ((float *)&self->preset24)[self->field14],
                g_fOverviewPitchSpd_589a10,
                ((float *)&self->presetPitch1c)[self->field14],
                g_fOverviewDistSpeed_589a04) != 0) {        // 0x004af14f..83
            self->field40 = 0;
            self->fieldc8 = 0;
            self->field18 = 0;
        }
        break;
    case 9:
        self->fieldc8 = 0;                                 // 0x004af185 (entry 9 -> falls into 8)
        // fall through
    case 8:
    case 10:
        CCameraController_InterpolatePitchAndDistance(     // 0x004af18b..af/1ad
            self, g_fOverviewPitchRad_589a0c, g_fOverviewPitchSpd_589a10,
            (float)((long double)ovRadius
                  * (long double)g_fOverviewDistScale_589a00),   // FMUL [0x589a00] 0x004af19a
            g_fOverviewDistSpeed_589a04);
        break;
    default:
        break;
    }

    // 0x004af1b4..cc: only the last viewport (or fieldd4 != 0) rebuilds the matrices;
    // the other viewports jump to 0x004af6b0 = epilogue, SKIPPING the tail stores.
    if (self->fieldd4 == 0 && g_TickInFrame != g_TicksThisFrame - 1)
        return;

    {
        CFortress *f2 = self->targetFortress;              // 0x004af1d2
        float r2 = f2->radius;
        // M143g #23-K3: 004af1da FCOMP 15.0f TEST AH,0x1 / JZ -> the 15.0f arm also
        // runs when radius is NaN.
        long double minD = (x87_c0((long double)r2, (long double)k_fMinFortressRadius_53d08c)
                              ? (long double)k_fMinFortressRadius_53d08c
                              : (long double)r2)
                       * (long double)g_fMinDistScale_589a34;    // 0x004af1d4..f5
        if (minD >= (long double)self->distance)           // 0x004af1fb..203 (JNZ pops)
            self->distance = (float)minD;                  // 0x004af205
    }
    float effYaw = delayedYaw + self->yawOffset;           // 0x004af20c..19 FADD, one round
    self->targetWorldX_90 = self->targetFortress->posX;    // 0x004af210..1f  [+0x1fc]
    self->targetWorldZ_94 = self->targetFortress->posZ;    // 0x004af225..2e  [+0x200]
    self->effectivePitch_8c = self->pitch;                 // 0x004af237
    self->effectiveDistance_88 = self->distance;           // 0x004af23d
    CCameraController_AdjustPitchForTerrainCollision(self, effYaw);   // 0x004af243

    // 0x004af248..b1: horizon offset (FastMath_Cos returns float-rounded values used
    // with 80-bit chains; numer stored float at [ESP+0x18], divided into later).
    const long double halfPi = (long double)k_fPi_53d070 * (long double)k_fHalf_53d07c;
    float cosShifted = FastMath_Cos((float)((long double)self->effectivePitch_8c - halfPi));
    float numer = (float)(-((long double)cosShifted
                          * (long double)RE_GLOBAL(float, 0x005bde3c)
                          * (long double)RE_GLOBAL(float, 0x005bde5c)));   // FCHS 0x004af27a
    long double hz = (long double)numer
                   / ((long double)FastMath_Cos(self->effectivePitch_8c)
                    * (long double)RE_GLOBAL(float, 0x005bde40))
                   + (long double)g_camAngleYaw;           // 0x004af285..8f FADD [5bde6c]
    g_fHorizonOffset_5b8724 = (float)hz;                   // 0x004af295 FST
    if (hz >= (long double)k_fMaxHorizon_53d0c4)           // 0x004af29b..a6 JNZ skips
        g_fHorizonOffset_5b8724 = 3.0f;                    // 0x004af2a8 (= [53d0c4] bits)

    // 0x004af2b2..fa: the delayed-yaw+yawOffset sum is computed TWICE on independent
    // x87 chains (yaw1 for renderAngles[1] and the call arg, yaw2 for the second arg);
    // same bits. renderAngles(+0x7c/0x80/0x84) = { effPitch, yaw1, 0.0f }.
    float yaw1 = delayedYaw + self->yawOffset;
    float yaw2 = delayedYaw + self->yawOffset;
    self->eulerPitch_7c = self->effectivePitch_8c;         // 0x004af2da FSTP [+0x7c]
    *(uint32_t *)&self->pad_084[0] = 0;                    // 0x004af2ea [+0x84 roll] = 0
    self->eulerYaw_80 = yaw2;                              // 0x004af2f4 FSTP [+0x80]
    CCameraController_ComputeEyeAndLookAtPositions(self, self->effectivePitch_8c,
            yaw1, self->effectiveDistance_88);             // 0x004af2ff..fa RET 0xc
    Render_SetViewMatrixFromCameraPosAndAngles(&self->eyeX_70, &self->eulerPitch_7c);
                                                          // 0x004af2ff..306 fastcall
    // 0x004af30b..a0: 3x3 transpose of the view matrix at 0x00558e08 (row stride 4)
    // into the stride-3 block at 0x005e15e0 (inv-view for the cull code).
    const float *vm = g_pViewMatBlock_558e08;
    g_fInvViewMat00_5e15e0 = vm[0];                        // via MOV ECX 0x004af387/a0
    g_fInvViewMat01_5e15e4 = vm[4];                        // 0x00558e18 (FSTP 0x004af331)
    g_fInvViewMat02_5e15e8 = vm[8];                        // 0x00558e28 (0x004af33f)
    g_fInvViewMat10_5e15ec = vm[1];                        // 0x00558e0c (0x004af34d)
    g_fInvViewMat11_5e15f0 = vm[5];                        // 0x00558e1c (0x004af35b)
    g_fInvViewMat12_5e15f4 = vm[9];                        // 0x00558e2c (0x004af371)
    g_fInvViewMat20_5e15f8 = vm[2];                        // 0x00558e10 (0x004af381)
    g_fInvViewMat21_5e15fc = vm[6];                        // 0x00558e20 (0x004af392)
    g_fInvViewMat22_5e1600 = vm[10];                       // 0x004af353 FLD [0x00558e30] = vm[10]
                                                           // -> 004af39a FSTP [0x005e1600] (G0003 row2:
                                                           // old vm[12]=0x00558e38 was wrong)
    // 0x004af3a6..cc: audio listener = eye - (view third column) * 160.0f (FSUBR
    // [EDI]/[EDI+4]/[EDI+8], one float round at each store).
    g_fListenerPosX_5e1604 = (float)((long double)self->eyeX_70
        - (long double)vm[2]  * (long double)k_fAudioListenerDist_53d0c8);
    g_fListenerPosY_5e1608 = (float)((long double)self->eyeY_74
        - (long double)vm[6]  * (long double)k_fAudioListenerDist_53d0c8);
    g_fListenerPosZ_5e160c = (float)((long double)self->eyeZ_78
        - (long double)vm[10] * (long double)k_fAudioListenerDist_53d0c8);  // 004af3a8 FLD [0x00558e30]
    if (g_574b48 == 0)                                     // 0x004af38d / 0x004af3c1 JNZ
        g_fFrustumFar_5bde38 = g_fDefaultFarPlane_5be624;   // 0x004af3d4..da

    // 0x004af3e0..fe: projection build from the frustum block (fastcall regs
    // 0x5bde68/0x5bde58; pushes far, halfW, halfH -> RET 0xc).
    Render_SetProjectionMatrixFromFrustum(
        &g_camAnglePitch, &g_LensScaleH_5bde58,
        g_fFrustumHalfW_5bde40, g_fCamGround_5bde3c,
        g_fFrustumFar_5bde38);

    // 0x004af403..511: clip + cull block. sqrt and invLen each round to float once
    // (FST 0x004af43b / FSTP 0x004af445) and the norms multiply the FLOAT invLen
    // (FMUL float [ESP+0x14]). FSIN/FCOS/FPATAN use libm long-double equivalents,
    // which can differ from the x87 encodings by an ulp (NOT self-testable: needs
    // live renderer state; everything else follows the spill sites exactly).
    float halfW = g_fCamGround_5bde3c;
    float halfH = g_fFrustumHalfW_5bde40;
    float fFar = g_fFrustumFar_5bde38;             // [ESP+0x10] 0x004af42b
    long double lenSq = (long double)halfH * (long double)halfH
                      + (long double)halfW * (long double)halfW;
    // M138m: the FST at 0x004af43b spills sqrt as a float over [ESP+0x14] but the
    // slot is OVERWRITTEN by the FSTP at 0x004af445 before anything reads it - the
    // FDIVR dword [0x0053d094] at 0x004af43f divides 1.0f by the UNROUNDED sqrt
    // register. The previous code rounded sqrt first (one ulp too many); there is
    // no rlen now, matching the dead spill.
    long double len = __builtin_sqrtl(lenSq);              // FSQRT 0x004af439
    float invLenF = (float)((long double)k_fOne_53d094 / len); // FDIVR [0x53d094] + FSTP [0x14]
    long double normH = (long double)halfH * (long double)invLenF;
    long double normW = (long double)halfW * (long double)invLenF;
    g_fClipHalfH_5e15c8 = halfH;                           // 0x004af467
    g_fClipHalfW_5e15cc = halfW;                           // 0x004af46f
    g_fClipFar_5e15d0 = fFar;                              // 0x004af477
    g_fClipNormH_5e15d4 = (float)normH;                    // 0x004af45d FST
    g_fClipNormW_5e15d8 = (float)normW;                    // 0x004af480
    g_fClipNegNormH_5e15dc = (float)(-normH);              // 0x004af463 FCHS + 0x004af486
    float cullFar;
    // M143g #23-K3: 004af431 FCOMP [0x0053d0cc] of the 80-bit far value, flags taken
    // at 004af46d (FNSTSW) and tested 004af47d TEST AH,0x1 / JZ skip: the pad branch
    // (fFar - [0x0053d0d0]) also runs when far is unordered (NaN).
    if (x87_c0((long double)fFar, (long double)k_fMaxFarClip_53d0cc))  // 0x004af431; JZ 0x4af49a
        cullFar = (float)((long double)fFar - (long double)k_fFarClipPad_53d0d0);
    else
        cullFar = 5000.0f;                                 // 0x004af49c (= [53d0cc] bits)
    g_fCullFarDist_5e1610 = cullFar;                       // 0x004af4aa
    // M142f: 1998 uses the FPATAN/FSIN/FCOS opcodes (0x004af4b1/4b5/4c3); __builtin_*l
    // forms compiled to CALL _atan2l/_sinl/_cosl here. The x87.h helpers mirror the
    // opcodes (hardware approximation, honours the FPU arg/reduction exactly).
    long double angle = x87_fpatan((long double)halfH / (long double)halfW, 1.0L); // FLD1+FPATAN 004af4af-b1
    long double sinA = x87_fsin(angle);                   // FSIN 0x004af4b5
    long double cosHalfA = x87_fcos(angle * (long double)k_fHalf_53d07c);  // FMUL [0x0053d07c] + FCOS 004af4b9-c3
    long double cone = (long double)cullFar / sinA;        // FDIVR [ESP+0x10] 0x004af4c7
    g_fCullConeRadius_5e1614 = (float)cone;                // 0x004af4d9 FST
    g_fCullSphereRadius_5e1618 =
        (float)(((long double)k_fTwo_53d0b8 - cosHalfA)
              * (long double)(float)cone);                 // FMUL float [5e1614] 0x004af4e7
    // M142b (--edge-fp sweep): the conversion is the native CALL 0x005283d0 __ftol
    // (FISTP QWORD with RC forced toward zero; NaN/overflow indefinite QWORD -> low
    // dword 0), not the C (int32_t) cast (FISTP DWORD: indefinite 0x80000000, and the
    // CURRENT RC for in-range fractions). An injected NaN cone showed orig 00000000 /
    // new 80000000 at 0x005e161c. x87.h x87_ftol does the same RC dance.
    g_nCullGridSpan_5e161c = x87_ftol((cone - (long double)k_fFogOffset_53d0d4)
                                      * (long double)k_fFogScale_53d0d8);  // ftol CALL
                                                          // 0x005283d0 (V052b STEP-4 chain 0x004af4df..f1)
    Mat4_Multiply(g_ViewProjMatrix, (const void *)(uintptr_t)&g_ViewMat_00558e08,
                  (const void *)(uintptr_t)0x00558dc8u);   // 0x004af502..18 RET 4

    // 0x004af51d..004af698: net interest reschedule + slot mask (token block above).
    int32_t forceNet = self->fieldd0;                      // 0x004af523
    if (bSkipNetUpdate == 0 && g_NetSession_574644 != NULL &&
        self == (CCameraController *)g_pCameraController_5bde80) {   // 0x004af52f..43
        if (forceNet == 0) {                               // 0x004af549..4b
            uint32_t now = imp_timeGetTime();              // 0x004af54d CALL [0x006007b0]
            if (g_NetSendSuppressed_573c2c != 0)
                goto lab_004af69d;                         // 0x004af553..5b
            uint32_t next = self->netNextSendMs_f0;        // 0x004af561
            if (now < next)
                goto lab_004af69d;                         // 0x004af567 JC
            uint32_t interval = ((const CameraNetInterestConfig *)
                self->netInterestCfg_f8)->updateIntervalMs;   // 0x004af56f..75
            if ((uint32_t)(now + interval) >= next) {      // 0x004af577..7c LEA/CMP-JC
                self->netNextSendMs_f0 = (uint32_t)(interval + next);       // 0x004af57e..80
            } else {
                self->netNextSendMs_f0 =                   // 0x004af588..94 SUB/DIV/INC/
                    (uint32_t)((uint32_t)((now - next) / interval + 1u)    // IMUL/ADD (wrap
                      * interval + next);                  // safe reschedule)
            }
        }
        int32_t cd = self->netFullUpdateTick_f4 - 1;       // 0x004af59a..a9
        self->netFullUpdateTick_f4 = cd;
        uint32_t full = 0;                                 // EDI 0x004af5a0 XOR
        if (cd == 0) {                                     // 0x004af5af
            full = 1;                                      // 0x004af5b7
            self->netFullUpdateTick_f4 =
                ((const CameraNetInterestConfig *)self->netInterestCfg_f8)
                    ->fullUpdatePeriod;                    // 0x004af5bc
        }
        float eyeX = self->eyeX_70;                        // 0x004af5a2 (the original
        float eyeZ = self->eyeZ_78;                        // keeps both in the x87 stack)
        uint32_t slotMask = 0;                             // ECX / [ESP+0x1c]
        for (int off = 0; off < 4; off++) {                // 0x004af5cd..004af67a
            if (g_pCamNetSlotFlags_573c30[off] != 0) {
                const CameraNetInterestConfig *cfg =
                    (const CameraNetInterestConfig *)self->netInterestCfg_f8;  // EBP 0x004af5ef
                long double dx = (long double)eyeX - g_pCamNetSlotPos_573c40[off * 2];
                long double dz = (long double)eyeZ - g_pCamNetSlotPos_573c40[off * 2 + 1];
                // G0003 row4 (004af5e0-0605 traced THIS session): FST [ESP+0x14] at f5f5
                // stores dx's rounded COPY and FMUL [ESP+0x14] at f5fd multiplies the
                // unrounded dx -> dx80 * float(dx); dz squared PURE 80-bit via FLD ST1/
                // FMUL ST2 at f5f9-603. The old code had the rounding on dz instead.
                long double distSq = dx * (long double)(float)dx + dz * dz;
                // M143g #23-K3: all three tier tests are FCOM/FCOMP of the UNROUNDED
                // 80-bit distSq against the float thresholds, tested with TEST
                // AH,0x1 (C0 = less OR unordered): a NaN distSq takes the NEAREST
                // tier (0x54132c arm at 004af609), where C's '<' fell through to the
                // far tier / `continue`. x87_c0(a,b) = !(a >= b) is the exact flag.
                uint32_t tierIdx;
                if (x87_c0(distSq, (long double)cfg->distSqTier0))  // 0x004af609 FCOM
                    tierIdx = g_pCamNetTierIdx_541320[(full << 2) + 3];   // [EAX+0x54132c]
                else if (x87_c0(distSq, (long double)cfg->distSqTier1)) // 0x004af622
                    tierIdx = g_pCamNetTierIdx_541320[(full << 2) + 2];   // [EAX+0x541328]
                else if (x87_c0(distSq, (long double)cfg->distSqTier2)) // 0x004af63b FCOMP
                    tierIdx = g_pCamNetTierIdx_541320[(full << 2) + 1];   // [EAX+0x541324]
                else {
                    if (full == 0) continue;               // 0x004af652 TEST EDI; JZ 0x4af66e
                    tierIdx = g_pCamNetTierIdx_541320[(full << 2) + 0];   // [EAX+0x541320]
                }
                slotMask |= g_pCamNetSlotMask_5422b8[tierIdx + (uint32_t)off * 4u];
                                                          // 0x004af661..63 ADD EAX,EDX;
                                                          // OR ECX,[EAX*4+0x5422b8]
            }
        }
        if (slotMask != 0)                                 // 0x004af682..86
            NetSend_LocalSlotInfo_0E(*(void **)g_NetSession_574644,   // 0x004af688..96
                                     &slotMask, &self->eyeX_70);
    }

lab_004af69d:
    self->fieldd0 = 0;                                     // 0x004af69d..9f
    g_nWorldState_5749d0 = 0;                              // 0x004af6a5
    self->fieldd4 = 0;                                     // 0x004af6aa
}
RE_REPLACE_SIG(0x004ae220, CCameraController_UpdateAndApplyMatrices, "camera", "83ec0833d2");
// 0x004af6f0..0x004af81b checked this session). Walks the fortress list [0x00574c80];
// for every fortress on a DIFFERENT team than self->targetFortress it applies distance
// hysteresis to curr->field1c14 and tracks max(radius+radius+dist):
//   flagged (0x004af742 CMP, JZ 0x004af76d): keep while dist < [0x00589a30]
//     (0x004af760 FCOM; TEST AH,0x1 = "ST0 < operand", mapping proven by the
//     self-tested NormalizeAngleRadians fold 0x004adae8..eda and FastMath_Cos abs
//     0x004ada3c..41), else (0x004af76d) dist < [0x00589a2c] keeps, else clear;
//   unflagged (0x004af76d only): set if dist < [0x00589a2c].
// The 0x00589a14/18/2c/30 .data floats are all 0 in the image (Ghidra read_memory this
// session), seeded at runtime. No NULL test on targetFortress: 0x004af712 re-loads it
// every iteration and 0x004af714 reads [t+0x2a0], so a NULL target faults on the
// original exactly as here. x87 (long double + x87_fsqrt) keeps the 80-bit intermediates
// bit-exact; the accumulator lives as a float in [ESP+0x10] and every store rounds once.
// "!()" form reproduces the unordered/NaN branch of the original flag test.
void __attribute__((thiscall)) CCameraController_UpdateAutoCombatZoom(CCameraController *self) {
    float maxCand = 0.0f;                                // [ESP+0x10] init 0 (0x004af703 MOV EDI->st)
    int any = 0;                                         // EDI (0x004af6ff XOR)
    for (CFortress *curr = (CFortress *)(uintptr_t)g_pEntityListHead_574c80; curr != NULL;
         curr = curr->next) {                            // 0x004af6f3, 0x004af7b5
        CFortress *t = self->targetFortress;             // 0x004af712 MOV ESI,[ECX]
        if (curr->team == t->team) continue;             // 0x004af714..20 JZ 0x004af7b5
        long double dx = (long double)t->posX - curr->posX;   // FLD [t+0x1fc]; FSUB [curr+0x1fc]
        long double dz = (long double)t->posZ - curr->posZ;   // FLD [t+0x200]; FSUB [curr+0x200]
        // MSVC spill quirk (0x004af748 FST [ESP+0x14]): dx is stored to float and
        // re-multiplied as dx_80bit * dx_float, while dz * dz stays register-only.
        float dxs = (float)dx;
        long double dist = x87_fsqrt(dx * (long double)dxs + dz * dz); // FMUL/FADDP/FSQRT 0x004af74c..5a
        bool inRange;
        if (curr->field1c14 != 0)
            inRange = !(dist >= (long double)g_fMaxUnitRangeB_589a30) ||   // 0x004af760
                      !(dist >= (long double)g_fMaxUnitRange_589a2c);     // 0x004af76d fall
        else
            inRange = !(dist >= (long double)g_fMaxUnitRange_589a2c);     // 0x004af76d
        if (inRange) {
            long double total = (long double)curr->radius + t->radius + dist;   // 0x004af77a..86
            if (total >= (long double)maxCand)            // 0x004af788..93: TEST AH,0x41 drops
                maxCand = (float)total;                   // less/unordered; == rewrites same bits
            curr->field1c14 = 1;                          // 0x004af797 / 0x004af7a3
            any = 1;                                      // 0x004af79d / 0x004af7a9
        } else {
            curr->field1c14 = 0;                          // 0x004af7ad MOV [EDX+0x1c14],EBX
        }
    }
    if (any != 0) {                                       // 0x004af7bf CMP EDI,EBX
        CFortress *t = self->targetFortress;              // 0x004af7c3 MOV EAX,[ECX]
        // M144-32 (row t3_s0900 X87_SNAN_QUIETING): 004af7c9 MOV EDX,[EAX+0x1fc] /
        // 004af7cf MOV [ECX+0x90],EDX (and +0x200/+0x94 at 004af7d5/db) are RAW dword
        // copies - a float assignment here goes through FLD/FSTP and quiets a
        // signaling NaN (memory rule; same idiom at camera.cpp:1787).
        __builtin_memcpy(&self->targetWorldX_90, &t->posX, 4);  // 0x004af7cf
        __builtin_memcpy(&self->targetWorldZ_94, &t->posZ, 4);  // 0x004af7db
        self->fieldc8 = 2;                                // 0x004af7ed MOV [ECX+0xc8],2
        long double r = (long double)maxCand * g_fCombatZoomScale_589a14    // 0x004af7e1 FMUL
                      + g_fCombatZoomBias_589a18;                          // 0x004af7e7 FADD
        self->combatZoomDist_cc = (float)r;               // 0x004af7f7 FSTP, one rounding
    } else if (self->fieldc8 == 2) {                      // 0x004af805
        self->fieldc8 = 1;                                // 0x004af80e MOV [ECX+0xc8],EBP(1)
    }
}
RE_REPLACE_SIG(0x004af6f0, CCameraController_UpdateAutoCombatZoom, "camera", "83ec088b15");

// 0x004af820: __fastcall ECX = self, EDX = other, no stack args, RET 0 (c3 at 0x004af854;
// asm 0x004af820..0x004af854 checked this session). XZ distance between two fortresses,
// returned on ST(0) as 80-bit (x87.h rule: return ld so callers use ST0 unrounded).
// Same FST-spill quirk as 0x004af6f0: dx*dx is dx_80bit * dx_float (0x004af83d FST [ESP]
// / 0x004af845 FMUL [ESP]), dz*dz register-only (0x004af84b FMUL ST2).
// Canonical name shared with component.cpp:67 (FortDistFn RE_FUNC macro).
long double __attribute__((fastcall)) CFortress_GetHorizontalDistanceTo(CFortress *self, CFortress *other) {
    long double dx = (long double)self->posX - other->posX;   // FLD [ECX+0x1fc]; FSUB [EDX+0x1fc]
    long double dz = (long double)self->posZ - other->posZ;   // FLD [ECX+0x200]; FSUB [EDX+0x200]
    float dxs = (float)dx;                                    // FST [ESP] rounds to float
    return x87_fsqrt(dx * (long double)dxs + dz * dz);        // FMUL/FADDP/FSQRT, FSTP ST1 cleanup
}
RE_REPLACE_SIG(0x004af820, CFortress_GetHorizontalDistanceTo, "camera", "51d9810002");

// 0x004af860: __fastcall ECX = self, EDX = other, no stack args, RET 0 (c3 at 0x004af892;
// asm 0x004af860..0x004af892 checked this session). Squared XZ distance, returned on ST(0)
// as 80-bit. Identical to 0x004af820 minus the FSQRT: same FST-spill quirk (0x004af87d
// FST [ESP] then 0x004af885 FMUL [ESP] => dx_80bit * dx_float) and dz*dz register-only
// (0x004af889 FXCH / 0x004af88b FMUL ST2); FADDP 0x004af88d adds dz^2 + dx*dx (commutative,
// same rounding), FSTP ST1 0x004af88f leaves the sum on ST0.
long double __attribute__((fastcall)) CFortress_GetHorizontalDistanceSqTo(CFortress *self, CFortress *other) {
    long double dx = (long double)self->posX - other->posX;   // FLD [ECX+0x1fc]; FSUB [EDX+0x1fc]
    long double dz = (long double)self->posZ - other->posZ;   // FLD [ECX+0x200]; FSUB [EDX+0x200]
    float dxs = (float)dx;                                    // FST [ESP] rounds to float
    return dx * (long double)dxs + dz * dz;                   // FMUL [ESP]/FADDP, FSTP ST1 cleanup
}
RE_REPLACE_SIG(0x004af860, CFortress_GetHorizontalDistanceSqTo, "camera", "51d9810002");

// 0x004af8a0: thiscall ECX=self, stack floats (targetPitch, maxPitchStep, targetDist,
// maxDistStep), RET 0x10 (c21000 at 0x004af8bf/af9ad/af9b5; asm 0x004af8a0..0x004af8b5
// checked this session; GCC thiscall emits ret $0x10 here like the original - proven by
// ret $0x8 of SetTargetFortress in the built dinput.dll). Snaps when self->fieldd0 != 0
// (0x004af8a1..a9: pitch=targetPitch at +0x10, distance=targetDist at +0x0c, return 1).
// Otherwise interpolates toward BOTH targets with the smaller of the two progress ratios:
//   absPitchEff = float |diffPitch| (0x004af8c9 FCOM [0x0053d09c]=0.0f - verified
//     read_memory; TEST AH,0x41 routes <=0 AND NaN into the FCHS branch), clamped up to
//     maxPitchStep at 0x004af900..0f;
//   absDistEff = register |diffDist| (0x004af8eb..fa, NO float round-trip), clamped up to
//     maxDistStep at 0x004af913..20;
//   ratioPitch = maxPitchStep/absPitchEff (0x004af924..28), ratioDist = maxDistStep/
//     absDistEff (0x004af92c..30); ratioDist is spilled to float first (0x004af93a FSTP
//     [ESP+0xc]) and only then compared (0x004af93e FCOMP): ratio = ratioDist_f iff
//     ratioPitch < ratioDist_f, else ratioPitch (unordered keeps ratioPitch);
//   newPitch = ratio*diffPitch + self->pitch (FMULP ST3 0x004af951 + FADD 0x004af959,
//     diffPitch kept 80-bit on the stack since 0x004af8c2), newDist = ratio*diffDist +
//     self->distance (FMUL ST2 0x004af95e + FADD 0x004af96a); stored as float at
//     0x004af989 (+0x10) and via the 0x004af979 spill at 0x004af98e (+0x0c).
// Return: 1 iff (targetPitch - newPitch) < 0 AND (targetDist - float(newDist)) < 0
// (0x004af993..b2; C0 set only when strictly less, so an exact 0 or NaN returns 0 -
// the reply's "== 0" test was wrong).
int32_t __attribute__((thiscall)) CCameraController_InterpolatePitchAndDistance(
        CCameraController *self, float targetPitch, float maxPitchStep,
        float targetDist, float maxDistStep) {
    if (self->fieldd0 != 0) {                                     // 0x004af8a1..bf
        self->pitch = targetPitch;
        self->distance = targetDist;
        return 1;
    }
    long double diffPitch = (long double)targetPitch - self->pitch;   // 0x004af8c2..c6
    float absPitch = (float)(diffPitch > 0.0L ? diffPitch : -diffPitch); // 0x004af8d6/0x004af8dc..e0
    // M142f (--edge-fp sweep found the NaN divergence): 004af900/004af913 are
    // FCOMP + TEST AH,0x1 + JZ->skip; the assignment runs when C0 is SET, and C0 is
    // set for LESS-OR-UNORDERED - an injected NaN takes the assignment (scrubbed to
    // the max step), where a plain C `<` keeps the NaN (sweep: orig stored 0.0/slot,
    // new stored ffc00000). x87_c0 = !(a >= b) is the exact flag form.
    if (x87_c0((long double)absPitch, (long double)maxPitchStep)) // 0x004af900 FCOMP, LT-or-NaN
        absPitch = maxPitchStep;                                  // 0x004af90b..0f
    long double diffDist = (long double)targetDist - self->distance;  // 0x004af8e4..e8
    long double absDist = diffDist > 0.0L ? diffDist : -diffDist;     // 0x004af8f1..fa (register)
    if (x87_c0(absDist, (long double)maxDistStep))                // 0x004af913 FCOM, LT-or-NaN
        absDist = (long double)maxDistStep;                       // 0x004af91e..20
    long double ratioPitch = (long double)maxPitchStep / (long double)absPitch; // 0x004af924..28
    long double ratioDist = (long double)maxDistStep / absDist;               // 0x004af92c..30
    float ratioDist_f = (float)ratioDist;                         // 0x004af93a FSTP [ESP+0xc]
    // 004af944 TEST AH,0x1 + JNZ at 0x004af947: taken when C0 is SET = LESS-OR-
    // UNORDERED -> keeps ratioPitch; the fallthrough (C0 clear: >=, ordered) pops it
    // and uses ratioDist_f. A plain C `<` flips on NaN -> use the C0 flag form
    // (M142f; the header comment's "unordered keeps ratioPitch" was right, the C
    // operator was not).
    long double ratio = x87_c0(ratioPitch, (long double)ratioDist_f)
                            ? ratioPitch : (long double)ratioDist_f;           // 0x004af93e..4b
    long double newPitch = ratio * diffPitch + self->pitch;       // 0x004af951..59
    long double newDist = ratio * diffDist + self->distance;      // 0x004af95e..6a
    self->pitch = (float)newPitch;                                // 0x004af989 FSTP [ECX+0x10]
    self->distance = (float)newDist;                              // 0x004af979 spill + 0x004af98e
    long double d1 = (long double)targetPitch - newPitch;         // FSUB ST0,ST2 0x004af966
    long double d2 = (long double)targetDist - (float)newDist;    // FSUB [ESP+0xc] 0x004af97f
    // Return 1 iff BOTH differences compare EQUAL-or-UNORDERED to 0.0f: TEST AH,0x40 is
    // C3 (bit 6 of AH = SW bit 14), not C0 - JZ at 0x004af996/004af9a5 jumps to the
    // return-0 path when C3 is CLEAR (strictly != 0, ordered). Exact 0 or NaN -> 1.
    // (My first decode read AH,0x40 as C0; the 004af8a0 self-test proved it, and Ghidra
    // independently shows "== _DAT_0053d09c" for both tests.)
    bool eqOrNaN1 = !(d1 > 0.0L || d1 < 0.0L);
    bool eqOrNaN2 = !(d2 > 0.0L || d2 < 0.0L);
    return (eqOrNaN1 && eqOrNaN2) ? 1 : 0;                        // 0x004af993..b2
}
RE_REPLACE_SIG(0x004af8a0, CCameraController_InterpolatePitchAndDistance, "camera", "518b81d000");

// 0x004af9c0: thiscall ECX=self, stack args (int screenX, int screenY, float out[3],
// float planeY), RET 0x10 (c21000 at 0x004afcf0/0x004afd0c). Unprojects a screen point
// onto the plane Y=planeY. UNBLOCKED 2026-11-08 (Claude): BLOCKED since I38 (1-ulp X/Z
// miss under four rounding models). The fix follows AI Studio answer
// decomp/aistudio_chunks/ask_replies/Q0001_answer.txt, which Claude re-traced
// independently over the WHOLE asm (004afa39..004afcdd) THIS session; every spill below
// is confirmed. Frame slots (ESP-relative with no pushed arg; each PUSH arg + stdcall
// RET 4 nets 0):
//   10 halfH(f)  14 halfW(f)  1c sy  20 sp  24 sp  28 f(cp*sy)  30 f(cp*cy)
//   38 -cp  3c f(-(cy*sp))  40 cy  54 sy (call 12, FSTP 004afc19)
// FastMath_Cos (0x004ada30) returns a float TABLE entry (FLD [tbl], maybe FCHS), so
// each call result is float-exact; the products are of two floats (exact in 80-bit)
// and are rounded once by their FSTP.
// Tail (x87 stack traced instruction by instruction):
//   nY, nX are 80-bit chains (004afbb1..c03). nY is spilled FLOAT (FSTP [50] 004afc29)
//   and only that float is used afterwards. nX is FST'd (no pop) at 004afc51: ray.x uses
//   the 80-bit register (FMUL [40] 004afc67), ray.z the float spill (FMUL [50] 004afca1).
//   Xi  = f( -(sy*sp)*nYf + [28]*near )                  FSTP [28] 004afc61
//   Y2c = f( -sp*near )                                  FSTP [2c] 004afc47
//   rX  = f( nX80*cy + Xi )                              FSTP [28] 004afc89
//   rY  =    nYf*(-cp) + Y2c          80-bit, never spilled (the divisor)
//   Zi  = f( [30]*near + nYf*[3c] )                      FSTP [30] 004afc8f
//   rZ  =    (-sy)*nXf + Zi           80-bit, never spilled
//   gate 004afc99 FCOMP 0.0f / TEST AH,1 (C0) / JZ reject: continue iff rY < 0 OR
//     unordered (NaN sets C0) -> reject only when rY >= 0.
//   out[1]=planeY; out[0]=f((planeY-eyeY)*rX/rY + eyeX); out[2]=f((planeY-eyeY)*rZ/rY + eyeZ).
// Gates (integer, exact): screenX in [0x005b6d50..0x005b6d58], screenY in
// [0x005b6d54..0x005b6d5c]; if [0x005b7158] == 1 reject the HUD rects
// (x < [0x005b3888] && y >= [0x005b3884]) || (x < [0x005b3a60] && y >= [0x005b3a5c]).
// Any reject zeroes out[0..2] and returns 0 (0x004afcf3..05).
int32_t __attribute__((thiscall)) CCameraController_UnprojectScreenToHorizontalPlane(
        CCameraController *self, int32_t screenX, int32_t screenY,
        float *out, float planeY) {
    typedef long double LD;
    // volatile float = a value the original rounds through an FSTP/FST dword slot: g++ on
    // x87 (C++ default -fexcess-precision=fast) may otherwise skip the rounding store.
    int32_t vpl = g_ClipLeft_5b6d50, vpt = g_ClipTop_5b6d54;
    int32_t vpr = g_ClipRight_5b6d58, vpb = g_ClipBottom_5b6d5c;
    if (screenX < vpl || screenX > vpr || screenY < vpt || screenY > vpb) {
        out[0] = out[1] = out[2] = 0.0f;                              // 0x004afcfb..05
        return 0;
    }
    if (g_MapViewActive_5b7158 == 1) {
        if ((screenX < g_n_5b3888 && screenY >= g_n_5b3884) ||
            (screenX < g_n_5b3a60 && screenY >= g_n_5b3a5c)) {
            out[0] = out[1] = out[2] = 0.0f;
            return 0;
        }
    }
    const LD halfPi = (LD)k_fPi_53d070 * (LD)k_fHalf_53d07c;
    const float yaw = self->eulerYaw_80, pitch = self->eulerPitch_7c;
    // pure fn returning float table entries: one call per distinct argument is bit-identical
    const float sy = FastMath_Cos((float)((LD)yaw - halfPi));        // calls 1, 7, 12
    const float cp = FastMath_Cos(pitch);                            // calls 2, 5, 8
    const float sp = FastMath_Cos((float)((LD)pitch - halfPi));      // calls 3, 6, 9
    const float cy = FastMath_Cos(yaw);                              // calls 4, 10, 11
    volatile const float s28 = (float)((LD)cp * (LD)sy);                      // FSTP [28] 004afac3
    volatile const float s30 = (float)((LD)cp * (LD)cy);                      // FSTP [30] 004afb06
    volatile const float s38 = -cp;                                           // FSTP [38] 004afb46
    volatile const float s3c = (float)(-((LD)cy * (LD)sp));                   // FSTP [3c] 004afb83

    const int32_t hW = (vpr - vpl) / 2, hH = (vpb - vpt) / 2;        // CDQ/SUB/SAR
    volatile const float halfW = (float)hW, halfH = (float)hH;                // FSTP [14]/[10] 004afa8a/90
    const LD rX = (LD)(screenX - vpl), rY = (LD)(screenY - vpt);     // FILD [50]/[54]
    const LD near_ = (LD)g_fCamGround_5bde3c;
    const LD nY = (((LD)halfH - rY) / ((LD)halfH / (LD)g_ClipBound_005587dc)
                   - (LD)g_camAngleYaw)
                  * (LD)RE_GLOBAL(float, 0x005bde40) / (LD)RE_GLOBAL(float, 0x005bde5c);
    const LD nX = ((rX - (LD)halfW) / (LD)halfW - (LD)g_camAnglePitch)
                  * (LD)RE_GLOBAL(float, 0x005bde40) / (LD)RE_GLOBAL(float, 0x005bde58);
    volatile const float nYf = (float)nY;                                     // FSTP [50] 004afc29
    volatile const float nXf = (float)nX;                                     // FST  [50] 004afc51

    volatile const float Xi  = (float)(-((LD)sy * (LD)sp) * (LD)nYf + (LD)s28 * near_); // 004afc61
    volatile const float Y2c = (float)(-(LD)sp * near_);                                // 004afc47
    volatile const float rXf = (float)(nX * (LD)cy + (LD)Xi);                           // 004afc89
    const LD    rYv = (LD)nYf * (LD)s38 + (LD)Y2c;                             // 004afc7f
    volatile const float Zi  = (float)((LD)s30 * near_ + (LD)nYf * (LD)s3c);            // 004afc8f
    const LD    rZv = -(LD)sy * (LD)nXf + (LD)Zi;                              // 004afc9f..a7
    if (rYv >= 0.0L) {                       // C0 clear (>= 0, not NaN): JZ 0x004afcf3
        out[0] = out[1] = out[2] = 0.0f;                              // 0x004afcfb..05
        return 0;
    }
    out[1] = planeY;                                                  // 0x004afcc1
    const LD dY = (LD)planeY - (LD)self->eyeY_74;                     // 004afcc4 / 004afcd8
    out[0] = (float)(dY * (LD)rXf / rYv + (LD)self->eyeX_70);         // 004afccd..d6
    out[2] = (float)(dY * rZv / rYv + (LD)self->eyeZ_78);             // 004afcdb..e2
    return 1;
}
// first 5 bytes 8b 54 24 04 83 = MOV EDX,[ESP+4]; SUB ESP,... (asm 004af9c0)
RE_REPLACE_SIG(0x004af9c0, CCameraController_UnprojectScreenToHorizontalPlane, "camera", "8b54240483");

// 0x004afd10: thiscall ECX=self, no stack args, RET (c3 at 0x004afdb3; asm
// 0x004afd10..0x004afdb3 read this session). Cycles buildSlotIds[activeBuildSlot]
// (unit type index 0..125, wrap at 126 -> 0 per CMP 0x7e/JL at 0x004afd57) to the next
// entry of the current category. Category/race-tech data = byte table, entry i anchored
// at 0x005769c7 + 0x268*i (stride built by the 616 LEA chain 0x004afd62..6b):
//   category byte  = [anchored-1] & 7   (0x004afd6e, must equal +0xc0 slot value)
//   available flag = [anchored+0]       (0x004afd7b, must be != 0)
//   tech flags     = [anchored-2]       (0x004afd8a) AND raceTechMask[0x0054632c+race]
//                    (0x004afd90 TEST, JNZ skip; race index is MOVSX of fortress byte +0x1d78)
//   tech level     = float at [anchored-0x33] (0x004afd98 FCOM) - pass iff the maxTech
//                    register is STRICTLY greater (TEST AH,0x41 -> equal/unordered skip)
// maxTech/race source switch on sandbox flag [0x00574b94]: nonzero -> 20.0f at
// 0x0053d0dc (read_memory this session) and race 3; else the fortress at +0x000 (NO NULL
// test - faults in the original too at 0x004afd2e). Full wrap (idx == start) stores the
// start value back and exits (0x004afd5e JZ 0x004afda5).
void __attribute__((thiscall)) CCameraController_CycleNextUnitInCategory(CCameraController *self) {
    long double maxTech;
    int32_t raceIdx;
    if (g_bSandboxMode_574b94 != 0) {                      // 0x004afd11/1c
        maxTech = (long double)k_fMaxTechSandbox_53d0dc;        // 20.0f, FLD 0x004afd26
        raceIdx = 3;                                                // MOV byte [ESP+0x13],3 0x004afd3a
    } else {
        maxTech = (long double)self->targetFortress->techLevel_1d74; // 0x004afd2e..30
        raceIdx = (int32_t)self->targetFortress->race_1d78;          // 0x004afd41..49 + MOVSX 0x004afd85
    }
    int32_t cat = self->activeBuildSlot;                            // ESI 0x004afd1e
    int32_t idx = self->buildSlotIds[cat];                          // EDX 0x004afd4d
    int32_t start = idx;                                            // EBP 0x004afd54
    for (;;) {
        idx++;                                                      // 0x004afd56
        if (idx > 125) idx = 0;                                     // 0x004afd57..5c (CMP 0x7e)
        if (idx == start) break;                                    // 0x004afd5e..60
        uint8_t *e = g_unitFlagScanStart_5769c7 + idx * 0x268;   // 0x005769c7 (D11 name)
        if ((e[-1] & 7) != (uint32_t)cat) continue;                 // 0x004afd6e..79
        if (e[0] == 0) continue;                                    // 0x004afd7b..83
        if ((RE_GLOBAL(uint8_t, (uintptr_t)0x0054632c + (uintptr_t)raceIdx) & e[-2]) != 0)
            continue;                                               // 0x004afd8a..96
        if (!(maxTech > (long double)RE_GLOBAL(float, (uintptr_t)e - 0x33)))
            continue;                                               // 0x004afd98..a3 (FCOM maxTech,lvl)
        break;
    }
    self->buildSlotIds[cat] = idx;                                  // 0x004afda5
}
RE_REPLACE_SIG(0x004afd10, CCameraController_CycleNextUnitInCategory, "camera", "51a1944b57");

// 0x004afdc0: thiscall ECX=self, no stack args, RET (c3 at 0x004afe51/0x004afe58; asm
// 0x004afdc0..0x004afe58 read this session). Cycles activeBuildSlot (+0xc0) to the next
// category (cat++ wrapping 6 -> 0 at 0x004afdf9..ff, keeps <= 5) that contains at least
// one unit entry passing the same four checks as 0x004afd10 (maxTech source identical,
// race held in BL, MOVSX at 0x004afe15). Inner scan walks the entry table from
// 0x005769c7 upward while addr < 0x005898f7 (0x004afe01/0x004afe2f..3b: 126 entries,
// stride 0x268). On the first pass, stores the new cat at +0xc0 and returns
// (0x004afe45..51); after 6 category attempts (EDI counter, JG when > 5 at 0x004afe3d..41)
// leaves +0xc0 untouched (0x004afe52..58).
void __attribute__((thiscall)) CCameraController_CycleNextValidUnitCategory(CCameraController *self) {
    long double maxTech;
    int32_t raceIdx;
    if (g_bSandboxMode_574b94 != 0) {                      // 0x004afdc1/004afdd3
        maxTech = (long double)k_fMaxTechSandbox_53d0dc;        // 20.0f, FLD 0x004afdd7
        raceIdx = 3;                                                // MOV BL,3 0x004afdec
    } else {
        maxTech = (long double)self->targetFortress->techLevel_1d74; // 0x004afddf..e2
        raceIdx = (int32_t)self->targetFortress->race_1d78;          // 0x004afdf0..f3 + MOVSX 0x004afe15
    }
    int32_t cat = self->activeBuildSlot;                            // ESI 0x004afdd1
    for (int attempt = 0; attempt <= 5; attempt++) {                // EDI 0x004afddb/004afe3d..43
        cat++;                                                      // 0x004afdf9
        if (cat > 5) cat = 0;                                       // 0x004afdfa..ff (CMP 5, JLE keep)
        uint8_t *e = g_unitFlagScanStart_5769c7;                    // 0x004afe01 (restart per attempt)
        while ((uintptr_t)e < 0x005898f7) {                         // 0x004afe35..3b
            if ((e[-1] & 7) == (uint32_t)cat                        // 0x004afe06..0e
                && e[0] != 0                                        // 0x004afe10..13
                && (RE_GLOBAL(uint8_t, (uintptr_t)0x0054632c + (uintptr_t)raceIdx) & e[-2]) == 0
                                                                    // 0x004afe18..23
                && maxTech > (long double)RE_GLOBAL(float, (uintptr_t)e - 0x33)) {
                                                                    // 0x004afe25..2d FCOM, JZ success
                self->activeBuildSlot = cat;                        // 0x004afe47
                return;
            }
            e += 0x268;                                             // 0x004afe2f
        }
    }
}
RE_REPLACE_SIG(0x004afdc0, CCameraController_CycleNextValidUnitCategory, "camera", "a1944b5700");

// 0x004afe60: thiscall ECX=self, no stack args, RET (c3 at 0x004afeaf; asm
// 0x004afe60..0x004afeaf read this session). Saves activeBuildSlot-1 (wrap -1 -> 5 at
// 0x004afe6c..6f), then for each category 0..5 (loop 0x004afe7c..9c, EDI walks +0xa4
// slots, CMP 6): set +0xc0 = cat, decrement buildSlotIds[cat] with -1 -> 0x7d (125)
// wrap (0x004afe82..8b), and call 0x004afd10 (direct: rebuilt above) to land on a valid
// unit. Finally restore +0xc0 = saved (0x004afea0) and call 0x004afdc0 (0x004afea6) to
// move to a category that actually has units.
void __attribute__((thiscall)) CCameraController_InitDefaultUnitSelections(CCameraController *self) {
    int32_t savedCat = self->activeBuildSlot - 1;                   // 0x004afe65..6f (JNS keeps)
    if (savedCat < 0) savedCat = 5;
    for (int cat = 0; cat < 6; cat++) {                             // 0x004afe74/004afe95..9c
        self->activeBuildSlot = cat;                                // 0x004afe7c
        int32_t cur = self->buildSlotIds[cat] - 1;                  // 0x004afe82..85
        if (cur < 0) cur = 0x7d;                                    // 0x004afe87 (125)
        self->buildSlotIds[cat] = cur;                              // 0x004afe8e
        CCameraController_CycleNextUnitInCategory(self);            // 0x004afe90 (thiscall ECX)
    }
    self->activeBuildSlot = savedCat;                               // 0x004afea0
    CCameraController_CycleNextValidUnitCategory(self);             // 0x004afea6
}
RE_REPLACE_SIG(0x004afe60, CCameraController_InitDefaultUnitSelections, "camera", "538bd95556");

// ===== I38 chunk 3 (M052): build-rotation / yaw / build-mode camera fns =====
// Footprint orientation tables read by 0x004afed0 (asm checked this session):
//   0x004afed6 MOVSX EDX,byte ptr [EDX + 0x565de0] - per-unit orientation mask (byte,
//   signed index!), 0x004aff00 TEST dword ptr [EAX*4 + 0x558ef8], EDX - per-direction bits.
// 0x005220f0: thiscall(g_SoundMgr_5b78c8, cue) RET 4 - canonical SoundPlayChannel
// (explore.cpp:1196, originally tacmap.cpp:89).
#define SoundPlayChannel \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0)

void __attribute__((thiscall)) CCameraController_RotateBuildFootprint(
    CCameraController *self, int32_t unitTypeId, int32_t bClockwise, int8_t bPlaySound);

// 0x004afeb0: thiscall(self, int32 unitTypeId) RET 4 (c20400 at 0x004afecb).
// Asm 0x004afeb0..cb read this session: decrement [ECX+0xc4] (004afeb0/
// feb8/feb9/febb), then forward the pushed arg VERBATIM (MOV EAX,[ESP+0xc]; PUSH EAX at
// 004afec1-5) with bClockwise=1, bPlaySound=0 to 0x004afed0 (CALL 004afec6).
void __attribute__((thiscall)) CCameraController_EnsureValidBuildRotation(
    CCameraController *self, int32_t unitTypeId) {
    self->buildRotationDir--;                                   // 0x004afeb0 MOV EAX,[ECX+0xc4]; 004afeb8 DEC EAX
    CCameraController_RotateBuildFootprint(self, unitTypeId, 1, 0); // 0x004afeb6 PUSH 0; fe9 PUSH 1; fec5 PUSH arg; fec6 CALL
}
RE_REPLACE_SIG(0x004afeb0, CCameraController_EnsureValidBuildRotation, "camera", "8b81c40000");

// 0x004afed0: thiscall(self, unitTypeId, bClockwise, bPlaySound) RET 0xc (c20c00 at
// 0x004aff24 and 0x004aff44). Asm 0x004afed0..aff44 read this session. Two reply
// deviations corrected from the asm: the unitTypeId index into 0x00565de0 is
// SIGN-extended twice (004afed0 MOVSX EDX,[ESP+4]; 004afed6 MOVSX EDX,[EDX+0x565de0]) -
// a negative id addresses BELOW the table, so keep the signed index (reply cast to
// uint8_t which wraps -1 to 255); and bPlaySound is tested as a BYTE (004aff0d MOV AL,
// [ESP+0x14]; 84c0 TEST AL,AL at both sites) - a dword arg like 0x100 means "no sound"
// originally, hence the int8_t parameter. No guard against a mask that shares no bit
// with the six 0x00558ef8 entries: the do/while spins forever in the original
// (004aff07 JZ back), so the C loop must too (fault/behaviour parity).
void __attribute__((thiscall)) CCameraController_RotateBuildFootprint(
    CCameraController *self, int32_t unitTypeId, int32_t bClockwise, int8_t bPlaySound) {
    int32_t mask = (int32_t)g_pFootprintRotationMask_565de0[(int32_t)(int8_t)unitTypeId];
    int32_t oldDir = self->buildRotationDir;                     // 0x004afee2 MOV EDI,[ECX+0xc4]
    int32_t dir = oldDir;                                        // 0x004afee8 MOV EAX,EDI
    for (;;) {
        if (bClockwise != 0) {                                   // 0x004afeea TEST ESI,ESI; JZ
            dir++;                                               // 0x004afeee INC EAX
            if (dir == 6) dir = 0;                               // 0x004afeef CMP 6; JNZ; 004afef4 XOR
        } else {
            dir--;                                               // 0x004afef8 DEC EAX
            if (dir < 0) dir = 5;                                // 0x004afef9 JNS; 004afefb MOV 5
        }
        if ((g_adwBitMask_558ef8[dir] & mask) != 0) break;         // 0x004aff00 TEST [EAX*4+0x558ef8],EDX; 004aff07 JZ loop
    }
    if (dir == oldDir) {                                         // 0x004aff09 CMP EAX,EDI; 004aff0b JNZ
        if (bPlaySound != 0) {                                   // 0x004aff0d-13
            SoundPlayChannel(g_SoundMgr_5b78c8, 0x0c);            // 0x004aff15-1d ECX=[0x005b78c8], PUSH 0xc
        }
    } else {
        self->buildRotationDir = dir;                            // 0x004aff27
        if (bPlaySound != 0) {                                   // 0x004aff2d-33
            SoundPlayChannel(g_SoundMgr_5b78c8, 0x3f);            // 0x004aff35-3d PUSH 0x3f
        }
    }
}
RE_REPLACE_SIG(0x004afed0, CCameraController_RotateBuildFootprint, "camera", "0fbe542404");

// 0x004aff50: thiscall(self) RET 0 (RET at 0x004aff6e). Asm 0x004aff50..6e read this
// session: [ECX+0x34] ^= 1 (XOR EAX=1 store), and ONLY when the new value is 0
// (JNZ 004aff5d skips on nonzero) and [ECX+0xc8] == 2, write 1 there. field34 =
// auto-combat-zoom enable, fieldc8 = combat-zoom mode (2 = framing-enemy, 1 = returning).
void __attribute__((thiscall)) CCameraController_ToggleAutoCombatZoom(CCameraController *self) {
    self->field34 ^= 1;                                          // 0x004aff50-5a
    if (self->field34 == 0 && self->fieldc8 == 2) {              // 0x004aff5d JNZ; 004aff5f CMP 2, 004aff66 JNZ
        self->fieldc8 = 1;                                       // 0x004aff68 (EAX still 1)
    }
}
RE_REPLACE_SIG(0x004aff50, CCameraController_ToggleAutoCombatZoom, "camera", "8b5134b801");

// 0x00589a4c: camera yaw speed (float, .data), FLD at 0x004aff78 / 0x004b0008.

// Shared shape of 0x004aff70 and 0x004b0000 (both read from asm 0x004aff70..ff f1 /
// 0x004b0000..0081 this session; the two bodies are IDENTICAL except the inputActiveFlags
// bit (0x20 left / 0x10 right, OR AL imm) and the FMUL constant 0x0053d0a0 = +0.125f vs
// 0x0053d0a4 = -0.125f (read_memory dumped both this session: 0x3e000000 / 0xbe000000)).
// x87 model, per instruction: FLD [0x00589a4c]; FMUL [const]; FSUBR [ECX+8]; FST [ECX+8]
// is an 80-bit chain with exactly ONE rounding at the float store, and every loop test
// compares the UNROUNDED ST(0) register, not the stored float. long double is the x87
// 80-bit format on this ABI, so the chain is reproduced directly. Loop-flag fidelity:
// - first loop while C0==0 of FCOMP pi (TEST AH,1; JNZ exit) = "t >= pi", NaN exits      -> C (t >= pi)
// - second loop ENTRY only when C0==0 && C3==0 of FCOMP [ECX+8] (TEST AH,0x41; JNZ RET)
//   = "(-pi) > stored" strict, unordered exits                                          -> C (negPi > s)
// - second loop CONTINUES while C0==1 of FCOMPP after FXCH (TEST AH,1; JNZ back)
//   = "t < (-pi) OR unordered" - a NaN spins FOREVER in the original, so the C break
//   must exclude isnan (the reply's plain "yaw < -pi" would exit differently on NaN).
// The reply's immediate 3.141592741f/6.283185482f are right in value (pi_f32 and
// 2*pi_f32 exact) but the original derives both from FLD [0x0053d070] (pi) with
// FADD ST0,ST0 / FMUL [0x0053d0bc]=-1.0f / FMUL [0x0053d0c0]=-2.0f - all exact in 80
// bits, so widening the loaded f32 constants is equivalent.
static inline void CCameraController_RotateYaw(CCameraController *self, uint32_t flag, float speedScaleConst) {
    self->inputActiveFlags4c |= flag;                          // 0x004aff70-75 / 0x004b0000-05
    const long double pi = (long double)k_fPi_53d070;
    long double t = (long double)self->yawOffset
                  - (long double)g_fYawSpeed_589a4c * (long double)speedScaleConst;
    self->yawOffset = (float)t;                                // 0x004aff87 / 0x004b0017 FST
    while (t >= pi) {                                          // 0x004aff8a-95 / 0x004b001a-25
        t = (long double)self->yawOffset - (pi + pi);          // FLD pi; FADD ST0,ST0; FSUBR [ECX+8]
        self->yawOffset = (float)t;                            // (0x004affa2 / 0x004b0032)
    }
    const long double negPi = pi * (long double)k_fNegOne_53d0bc; // -1.0f -> -pi
    if (negPi > (long double)self->yawOffset) {                // 0x004affb2-be / 0x004b0042-56
        const long double neg2pi = pi * (long double)k_fNegTwo_53d0c0; // -2.0f -> -2pi
        for (;;) {
            t = (long double)self->yawOffset - neg2pi;         // FSUBR: stored - (-2pi)
            self->yawOffset = (float)t;                        // 0x004affd7 / 0x004b0067
            if (!(t < negPi || __builtin_isnan(t))) break;     // 0x004affe6-ef / 0x004b0076-7f
        }
    }
}

// 0x004aff70: thiscall(self) RET 0 (0x004afff1). Rotate yaw LEFT: flag 0x20, delta
// = g_fYawSpeed_589a4c * +0.125f subtracted (0x004aff7e FMUL dword [0x0053d0a0]).
void __attribute__((thiscall)) CCameraController_RotateYawLeft(CCameraController *self) {
    CCameraController_RotateYaw(self, 0x20, k_fYawSpeedPos_53d0a0); // 0x0053d0a0 = 0.125f (read_memory)
}
RE_REPLACE_SIG(0x004aff70, CCameraController_RotateYawLeft, "camera", "8b414c0c20");

// 0x004b0000: thiscall(self) RET 0 (0x004b0081). Rotate yaw RIGHT: flag 0x10, delta
// subtracted with 0x0053d0a4 = -0.125f (0x004b000e FMUL), i.e. the yaw INCREASES.
void __attribute__((thiscall)) CCameraController_RotateYawRight(CCameraController *self) {
    CCameraController_RotateYaw(self, 0x10, k_fYawSpeedNeg_53d0a4); // 0x0053d0a4 = -0.125f (read_memory)
}
RE_REPLACE_SIG(0x004b0000, CCameraController_RotateYawRight, "camera", "8b414c0c10");

// 0x005b7158: map/big-HUD view selector (explore.cpp:783 same macro);
// 0x005b7194: panel/map view selector written by ToggleBuildMode (0x004b00d7, 0x004b0122).
// 0x005221c0: thiscall(g_SoundMgr_5b78c8, idx) RET 4 voice cue (menu.cpp:431 same macro;
// REBUILT as SoundAccumChannel, msound.cpp:2544 - the CALL lands on the rebuild).
#define SoundAccumChannel \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005221c0)

// 0x004b0090: thiscall(self) RET 0 (RETs at 0x004b00ac / 004b00f9 / 004b0133). Asm
// 0x004b0090..0133 read this session; matches reply M052.
// - gate byte 0x005b8868 != 0 (004b0090-99, CMP AL,DL with EDX=0): if targetFortress is
//   NULL RETURN (004b009b-9d), else byte [0x005b78d0]+0x17 = 1 (004b00a3-a8, NO NULL test
//   of [0x005b78d0]) and RETURN - the build-mode toggle below is never reached in mp.
// - mode38 == 0 (enter build): restore mode38 from field3c (004b00b4-b7); if field2c:
//   field40 = 2 (004b00ba-c1); if [0x005b7158] != 0: fieldec = it and [0x005b7194] = 0
//   (004b00c8-d7); then MOV ECX,[ECX] - targetFortress DEREFERENCED WITH NO NULL TEST
//   (004b00dd; faults in the original too) - fortress+0x2a4 = 1 (004b00e4), voice cue
//   0xad via CALL 0x005221c0 (004b00df-ee, PUSH 0xad BEFORE the fortress store).
// - mode38 != 0 (leave build): field3c = mode38 (004b00fa); then [ECX+0x38] = 0 happens
//   BETWEEN the load of +0x40 and its JNZ (004b00fd-06) - visible order reproduced;
//   if field40 == 2 -> 1 (004b0108); fortress+0x2a4 = 0 (004b0116, again no NULL test,
//   via EAX = [ECX] at 004b010f); [0x005b7194] = fieldec (004b011c-22); cue 0xd8.
void __attribute__((thiscall)) CCameraController_ToggleBuildMode(CCameraController *self) {
    if (g_bMultiplayerMode_5b8868 != 0) {                       // 0x004b0090-99
        if (self->targetFortress == NULL) return;               // 0x004b009b-9d
        g_pGameModeState_5b78d0[0x17] = 1;                      // 0x004b00a3-a8
        return;                                                 // 0x004b00ac
    }
    if (self->mode38 == 0) {                                    // 0x004b00ad-b2
        self->mode38 = self->field3c;                           // 0x004b00b4-b7
        if (self->field2c != 0) self->field40 = 2;              // 0x004b00ba-c1
        int32_t mapView = g_MapViewActive_5b7158;               // 0x004b00c8
        if (mapView != 0) {                                     // 0x004b00cd-cf
            self->fieldec = mapView;                            // 0x004b00d1
            g_dwMapView_5b7194 = 0;                             // 0x004b00d7
        }
        self->targetFortress->buildActive2a4 = 1;               // 0x004b00dd MOV ECX,[ECX] no NULL test; 004b00e4 store
        SoundAccumChannel(g_SoundMgr_5b78c8, 0xad);            // 0x004b00df PUSH 0xad; 004b00ee-0f4 CALL
    } else {
        self->field3c = self->mode38;                           // 0x004b00fa
        int32_t zoom = self->field40;                           // 0x004b00fd
        self->mode38 = 0;                                       // 0x004b0103 (before the JNZ, as in the asm)
        if (zoom == 2) self->field40 = 1;                       // 0x004b0100-108
        self->targetFortress->buildActive2a4 = 0;               // 0x004b010f-116 no NULL test
        g_dwMapView_5b7194 = self->fieldec;                     // 0x004b011c-122
        SoundAccumChannel(g_SoundMgr_5b78c8, 0xd8);            // 0x004b0111 PUSH 0xd8; 004b0128-2e CALL
    }
}
RE_REPLACE_SIG(0x004b0090, CCameraController_ToggleBuildMode, "camera", "a068885b00");

// 0x004b0140: thiscall(self) RET 0 (RETs at 0x004b015c / 004b016a). Asm 0x004b0140..016a
// read this session; matches reply M052. Keeps field40 (zoom override) in sync with mode38:
// mode38 == 0 -> field40 2->1 (004b015d-63); mode38 in 1..4 && field2c (auto build zoom)
// -> field40 = 2 (004b0147-4c reject <=0 and >4, 004b014e-53 field2c test, 004b0155 store).
void __attribute__((thiscall)) CCameraController_SyncZoomOverrideWithBuildMode(CCameraController *self) {
    if (self->mode38 == 0) {                                    // 0x004b0143-45
        if (self->field40 == 2) self->field40 = 1;               // 0x004b015d-63
    } else if (self->mode38 > 0 && self->mode38 <= 4) {          // 0x004b0147 JLE / 004b0149-4c JG
        if (self->field2c != 0) self->field40 = 2;               // 0x004b014e-55
    }
}
RE_REPLACE_SIG(0x004b0140, CCameraController_SyncZoomOverrideWithBuildMode, "camera", "8b413885c0");

// 0x004b0170: thiscall(self) RET 0. Single instruction: XOR [ECX+0x98],1 (0x004b0170).
// Footprint-editor hotkey 3 (RE_NOTES:3930, caller 0x004e5df2 in FUN_0x004e4c80 hotkeys).
// Canonical name shared with menu.cpp:409 RE_FUNC macro CameraController_ToggleFlag98.
void __attribute__((thiscall)) CameraController_ToggleFlag98(CCameraController *self) {
    self->field98 ^= 1;                                         // 0x004b0170-76
}
RE_REPLACE_SIG(0x004b0170, CameraController_ToggleFlag98, "camera", "83b1980000");

// 0x004b0500: thiscall(self, float pitch, float yaw, float dist) RET 0xc (0x004b059e c20c00;
// entry args +4 pitch / +8 yaw / +0xc dist, proven by the ESP walk after PUSH ESI;PUSH ECX
// 0x004b0500-03: FMUL [ESP+0x10] (E+0xc arg3) = dist at 004b0537, MOV [ESP+0x8] (E+0x4 arg1) at 004b053b, FSUBR [ESP+0x10] (E+0x8 arg2) yaw at 004b055c,
// MOV ECX,[ESP+0xc] yaw at 004b0587). Asm 0x004b0500..059e read this session; matches reply
// M052. lookAt = (targetWorldX_90, 0x00589a84, targetWorldZ_94) (004b0504-1c); eye = boom
// sphere with x87 SINGLE-ROUNDING stores: cos input float(pitch - pi/2) where pi/2 is the
// 80-bit pi_f*0.5f (004b051f-2f, exact halving); eyeY = float(cos(pitch-halfPi)*dist)
// (004b0537-40); eyeZ temp = float(cos(pitch)*dist) (004b0548-4d); eyeX =
// float(-(cos(yaw-halfPi) * eyeZtemp_f)) (004b0563-79, FMUL uses the STORED float at
// [ESI+0x78]); eyeY += lookAtY (004b056b-74, 80-bit add of two floats, one store); eyeX +=
// lookAtX (004b057c-8c); final eyeZ = float(lookAtZ - cos(yaw)*eyeZtemp_f) computed with NO
// intermediate rounding (004b0594-9a FMUL+FSUBR 80-bit) -> modelled in long double.
// FastMath_Cos 0x004ada30 is REBUILT (explore.cpp, I37) - direct call lands on the rebuild.
void __attribute__((thiscall)) CCameraController_ComputeEyeAndLookAtPositions(
        CCameraController *self, float pitch, float yaw, float dist) {
    const long double halfPi = (long double)k_fPi_53d070          // pi float
                             * (long double)RE_GLOBAL(float, 0x0053d07c);         // 0.5f, 004b051f-25
    // 004b0510/13-19/1c (asm read THIS session): MOV EAX,[ESI+0x90] / MOV ECX,[ESI+0x94] /
    // MOV EDX,[0x00589a84] then three raw MOV stores to +0x64/+0x68/+0x6c - NOT an x87
    // chain, so sNaN mantissa bits survive; memcpy keeps them (M136ad FAIL at 0x004b0180).
    __builtin_memcpy(&self->lookAtX_64, &self->targetWorldX_90, 4);
    __builtin_memcpy(&self->lookAtY_68, &g_DefaultWeatherCamY_589a84, 4);
    __builtin_memcpy(&self->lookAtZ_6c, &self->targetWorldZ_94, 4);
    self->eyeY_74 = FastMath_Cos((float)((long double)pitch - halfPi)) * dist;    // 004b052b-40 (sin via cos)
    float boom = FastMath_Cos(pitch) * dist;                                      // 004b0543-4d
    self->eyeZ_78 = boom;
    self->eyeX_70 = -(FastMath_Cos((float)((long double)yaw - halfPi)) * self->eyeZ_78); // 004b055c-79
    self->eyeY_74 = (float)((long double)self->eyeY_74 + (long double)self->lookAtY_68); // 004b056b-74
    self->eyeX_70 = (float)((long double)self->eyeX_70 + (long double)self->lookAtX_64); // 004b057c-8c
    self->eyeZ_78 = (float)((long double)self->lookAtZ_6c
                            - (long double)FastMath_Cos(yaw) * (long double)boom); // 004b058f-9a NO f32 product rounding
}
RE_REPLACE_SIG(0x004b0500, CCameraController_ComputeEyeAndLookAtPositions, "camera", "568bf1518b");

// 0x004b05b0: thiscall(self, rayStart, rayEnd, pOutHitDistance) RET 0xc (c20c00 at
// 0x004b085b/0874). Asm 0x004b05b0..0882 read this session; matches reply M052 with the
// audit's FIXED collider-call argument order. self/ECX never read (004b05e8 MOV ECX,EBP
// overwrites it). 0x005b7540 = dynamic array header: data *(hdr+0), count [hdr+4], stride
// [hdr+8] (digest:717 correction confirmed); NULL header -> count 0 (004b05be-c5, 05d0);
// count <= 0 skips loop (004b05d4-5d8 JLE -> 084a return 0). Loop 004b05e6..0844: array
// header RE-READ every iteration (004b0837); obj = *(data + i*stride) (004b05fc-0604);
// collider = [obj+0x28] NULL-skipped (004b0606-0b). localStart/localEnd = inverse
// transform (3x3 at obj+0xb0..0xd8 column-major, translation +0xe0..0xe8) of rayStart/
// rayEnd; FLD/FMUL/FADD chains stay in 80-bit until one FSTP per component (004b066f/069f/
// 06d0 and 071a/0732/0740) -> long double model. Virtual call 004b0746 CALL [EAX+0x18]
// with ECX=collider, RET 0xc (stack back at 004b0763 offsets); push order 004b064d/0658/
// 0659 = (LEA frame+0x20)=localStart, (frame+0x2c)=localEnd, (frame+0x8)=localHit OUT
// -> (localStart, localEnd, localHit), audit FIX confirmed by my own frame walk. On hit
// (TEST EAX 004b0749): forward matrix obj+0x70..0x98 + translation +0xa0..0xa8, world hit
// stays 80-bit into the rayStart subtract (G0005 corrected this session); dx squared as
// float*float, dy/dz squared as 80-bit*float-copy, sum 80-bit (004b07da..080e, re-read
// THIS session). Min update: bHit slot [ESP+0x14]
// (004b0763), first hit FSTP [pOut] unconditional (004b0812-16), later hits FCOMP [pOut]
// + TEST AH,0x1 store-iff-C0 (004b081e-2d, ST0<mem per repo x87 fact). Final: bHit ->
// FLD [pOut]; FSQRT; FSTP [pOut] (004b0865-6a) return 1, else 0 (004b0852).
typedef int32_t (__attribute__((thiscall)) *ObstacleRaycastFn)(
        void *self, const float *start, const float *end, float *outHit);
int32_t __attribute__((thiscall)) CCameraController_RaycastTerrainObstacles(
        CCameraController *self, const float *rayStart, const float *rayEnd, float *pOutHitDistance) {
    (void)self;                                                 // ECX never read (004b05e8)
    int32_t bHit = 0;                                           // [ESP+0x14]
    void **arr = (void **)(uintptr_t)g_pObstacleList_5b7540;   // 004b05b3 (globals.h: CDynArray * view)
    int32_t count = (arr != NULL) ? *(int32_t *)((uint8_t *)arr + 4) : 0; // 004b05be-d0
    if (count <= 0) goto out0;                                  // 004b05d4-5d8
    for (int32_t i = 0; i < count; i++) {                       // 004b05e6..0844 (EBP loop)
        arr = (void **)(uintptr_t)g_pObstacleList_5b7540;  // 004b0837 re-read per iteration
        uint8_t *data = *(uint8_t **)arr;                       // 004b0602 ADD EAX,[EDX]
        int32_t stride = *(int32_t *)((uint8_t *)arr + 8);      // 004b05fc
        uint8_t *obj = *(uint8_t **)(data + (uintptr_t)i * (uintptr_t)stride); // 004b05ff-0604
        void *collider = *(void **)(obj + 0x28);                // 004b0606
        if (collider == NULL) continue;                         // 004b060b JZ 083d
        const float *inv = (const float *)(obj + 0xb0);         // 3x3 +0xb0..0xd8, trans +0xe0
        float localStart[3], localEnd[3], localHit[3];          // frame+0x20 / +0x2c / +0x8
        // M144-32 (row t3_s0898 x87_add_order): FADD GROUPING per the asm read THIS
        // session (004b0611-6f register replay: 0637 FMUL rs[2] of inv[8], 0642 FMUL
        // rs[1] of inv[4], 0652 FADDP combines those two; 0656 FMUL rs[0], 065a FADDP;
        // 0669 FADD trans, 066f FSTP). x87expr: every localStart[i] and localEnd[i] is
        // ((col1*r[1] + col2*r[2]) + col0*r[0]) + trans - NOT the C's left-to-right
        // ((col0 + col1) + col2). 80-bit reassociation; mirror the asm grouping.
        localStart[0] = (float)(((long double)inv[4]  * rayStart[1] + (long double)inv[8]  * rayStart[2])
                                + (long double)inv[0] * rayStart[0] + (long double)inv[12]); // 004b0611-6f
        localStart[1] = (float)(((long double)inv[5]  * rayStart[1] + (long double)inv[9]  * rayStart[2])
                                + (long double)inv[1] * rayStart[0] + (long double)inv[13]); // 004b0673-9f
        localStart[2] = (float)(((long double)inv[6]  * rayStart[1] + (long double)inv[10] * rayStart[2])
                                + (long double)inv[2] * rayStart[0] + (long double)inv[14]); // 004b06a3-d0
        localEnd[0]   = (float)(((long double)inv[4]  * rayEnd[1] + (long double)inv[8]  * rayEnd[2])
                                + (long double)inv[0] * rayEnd[0] + (long double)inv[12]);   // 004b06d4-0706
        localEnd[1]   = (float)(((long double)inv[5]  * rayEnd[1] + (long double)inv[9]  * rayEnd[2])
                                + (long double)inv[1] * rayEnd[0] + (long double)inv[13]);   // 004b070c-32
        localEnd[2]   = (float)(((long double)inv[6]  * rayEnd[1] + (long double)inv[10] * rayEnd[2])
                                + (long double)inv[2] * rayEnd[0] + (long double)inv[14]);   // 004b0736-40
        // 004b0744 MOV EAX,[ECX] (ECX=collider: vtable), 004b0746 CALL [EAX+0x18] ->
        // vtable SLOT 6. G0005 fix: the old code read the data field at collider+0x18
        // and dereferenced it - crash. Idiom as camera.cpp:154-157. RET 0xc (c20c00).
        ObstacleRaycastFn raycast = (ObstacleRaycastFn)(*(void ***)collider)[6];
        if (raycast(collider, localStart, localEnd, localHit) == 0) continue;               // audit order
        const float *fwd = (const float *)(obj + 0x70);         // 3x3 +0x70..0x98, trans +0xa0
        // wx/wy/wz stay 80-bit: the FADD of the translation (004b079e FADD [EAX+0x30],
        // 07be +0x34, 07fc +0x38) feeds straight into FSUB [EDI] / [EDI+4] / [EDI+8]
        // (07ba/07d7/0803) in ST registers - NO float store of wx/wy/wz before the
        // subtract (G0005 row 2; the FST [ESP+0x4c/0x50] at 07d3/07ff are dead
        // scheduler spills, never reloaded). dx/dy/dz rounding (G0005 row 3, slice
        // 004b07c9..080e read THIS session): dx is FSTP'd to [ESP+0x24] and squared via
        // FLD+FMUL of that same slot = (float)dx * (float)dx (the 80-bit dx itself is
        // NOT multiplied); dy/dz keep 80-bit and multiply the rounded copy: FST
        // [ESP+0x28] + FMUL [ESP+0x28], FST [ESP+0x2c] + FMUL [ESP+0x2c]. FADDP sum.
        // M144-32 (same row): x87expr THIS session for the forward transform —
        // wx = ((fwd[0]*h0 + fwd[8]*h2) + fwd[4]*h1) + fwd[12] (004b07c9: the
        // fwd[0]/fwd[8] pair is FADDP'd first, fwd[4] second),
        // wy = ((fwd[9]*h2 + fwd[5]*h1) + fwd[1]*h0) + fwd[13] (004b07d3),
        // wz = ((fwd[10]*h2 + fwd[6]*h1) + fwd[2]*h0) + fwd[14] (004b07ff).
        long double wx = ((long double)fwd[0] * localHit[0] + (long double)fwd[8] * localHit[2])
                       + (long double)fwd[4] * localHit[1] + (long double)fwd[12];       // 004b0751-7c9
        long double wy = ((long double)fwd[9] * localHit[2] + (long double)fwd[5] * localHit[1])
                       + (long double)fwd[1] * localHit[0] + (long double)fwd[13];       // 004b07a3-07d7
        long double wz = ((long double)fwd[10] * localHit[2] + (long double)fwd[6] * localHit[1])
                       + (long double)fwd[2] * localHit[0] + (long double)fwd[14];       // 004b07e7-0803
        long double dx = wx - rayStart[0],
                      dy = wy - rayStart[1],
                      dz = wz - rayStart[2];
        float dx32 = (float)dx;
        long double distSq = (long double)dx32 * (long double)dx32
                           + dy * (long double)(float)dy
                           + dz * (long double)(float)dz;       // 80-bit sum (004b07da-080e)
        if (bHit != 0) {                                        // 004b0767 TEST [ESP+0x14]
            // M144-32 (row t3_s0898 x87_compare_nan_polarity): 004b0820 FCOMP [ECX]
            // tests C0 (TEST AH,1 at 0824, JZ 082d skips the store). C0 = LESS **or
            // UNORDERED** (x87 fact), so a NaN *pOutHitDistance is OVERWRITTEN by the
            // 1998 store; the old ordered `<` skipped it. `!(>=)` matches exactly.
            if (!(distSq >= (long double)*pOutHitDistance))     // 004b0820 FCOMP; 0824 TEST AH,1
                *pOutHitDistance = (float)distSq;               // 004b0829 FSTP [ECX]
        } else {
            *pOutHitDistance = (float)distSq;                   // 004b0816 FSTP [ECX]
        }
        bHit = 1;                                               // 004b082f
    }
out0:
    if (bHit != 0) {
        *pOutHitDistance = (float)x87_fsqrt((long double)*pOutHitDistance); // 004b0865-6a FLD/FSQRT(80-bit)/FSTP
        return 1;                                               // 004b086c/0874
    }
    return 0;                                                   // 004b0852/085b
}
RE_REPLACE_SIG(0x004b05b0, CCameraController_RaycastTerrainObstacles, "camera", "83ec448b15");

// 0x004b0890: thiscall(self, const float *pos) RET 4, max terrain/object height at that
// XZ, returned in ST(0) (float). Asm 0x004b0890..0982 read this session; digest:718 grid
// correction confirmed: 0x005b7510 is an array sorted by the packed key from
// FK_PackPoint(x=pos[0], z=pos[2]) (0x004e0150, REBUILT as FK_PackPoint in
// fastkey.cpp), records of 12 bytes {key, count, dataPtr} (004b08d4-d7 LEA EDX,[ECX+ECX*2]
// x4), binary search 0x004b08cf..08ee (CMP record-key / JZ found / JGE hi=mid-1 / else
// lo=mid+1); no match OR dataPtr NULL OR count <= 0 -> FLD [0x0053d09c] = 0.0f
// (0x004b08f0/0902/0910). Per cell element (stride 4, 004b095c ADD ESI,4): obj = [ESI];
// prop = [obj+0x30]; if prop != 0: terrainIdx = [prop+0x154], skip when
// table7[terrainIdx] == 2 (004b0924-38 SHL/SUB = *7, table 0x0058b194, EBX=2); then
// height = vtable slot 5 (CALL [EAX+0x14], thiscall RET 8, args pos[0], pos[2]) at
// 0x004b093a-47; keep MAX via FLD ST0/FCOMP/TEST AH,0x41 store-iff C0=C3=0 = STRICTLY
// GREATER (004b0949-5a); max starts 0.0f (MOV [slot],0 004b0908). self/ECX only seeds the
// max slot (PUSH ECX 004b0898), never dereferenced.
float __attribute__((thiscall)) CCameraController_GetMaxTerrainHeightAtXZ(
        CCameraController *self, const float *pos) {
    (void)self;
    typedef float (__attribute__((thiscall)) *ObjHeightFn)(void *obj, float x, float z); // RET 8
    int32_t key = RE_FUNC(int32_t (__attribute__((stdcall)) *)(float, float), 0x004e0150)
                  (pos[0], pos[2]);                                                     // 004b0899-a6
    uint8_t *hdr = (uint8_t *)(uintptr_t)g_TerrainGrid;  // 004b08ab (globals.h: TerrainGridHdr * view)
    uint8_t *data = (hdr != NULL) ? *(uint8_t **)hdr : NULL;                            // 004b08b5-b9
    int32_t count = (hdr != NULL) ? *(int32_t *)(hdr + 4) : 0;                          // 004b08bb-c6
    int32_t lo = 0, hi = count - 1;                                                     // 004b08bb/c8
    uint8_t *rec = NULL;
    while (hi >= lo) {                                                                  // 004b08cd JL 08f0
        int32_t mid = (lo + hi) >> 1;                                                   // 004b08cf-d2
        uint8_t *r = data + (uintptr_t)mid * 12;                                        // 004b08d4-d7
        int32_t rk = *(int32_t *)r;                                                     // 004b08d7
        if (rk == key) { rec = r; break; }                                              // 004b08da-dc -> 097a
        if (rk >= key) hi = mid - 1; else lo = mid + 1;                                 // 004b08e2-ec JGE
    }
    uint8_t *cells = (rec != NULL) ? *(uint8_t **)(rec + 8) : NULL;                     // 004b08fc-ff
    int32_t cnt    = (rec != NULL) ? *(int32_t *)(rec + 4) : 0;                         // 004b08fc
    if (cells == NULL || cnt <= 0) return 0.0f;                                         // 004b0902/0910, FLD 0x0053d09c
    float maxH = 0.0f;                                                                  // 004b0908
    for (int32_t i = 0; i < cnt; i++) {                                                 // 004b0914-16/095c-60
        void *obj = *(void **)(cells + (uintptr_t)i * 4);                               // 004b091b
        void *prop = *(void **)((uint8_t *)obj + 0x30);                                 // 004b091d
        if (prop != NULL) {
            int32_t ti = *(int32_t *)((uint8_t *)prop + 0x154);                         // 004b0924
            if (RE_GLOBAL(int32_t, (uintptr_t)0x0058b194 + (uintptr_t)ti * 28) == 2)    // 004b092f-38 SHL/SUB *7, EBX=2
                continue;
        }
        // 004b093d MOV EAX,[ECX] (ECX=obj: vtable), 004b0944 CALL [EAX+0x14] -> vtable
        // SLOT 5. G0005 fix: old code read the data field at obj+0x14 and deref'd it.
        ObjHeightFn heightFn = (ObjHeightFn)(*(void ***)obj)[5];
        float h = heightFn(obj, pos[0], pos[2]);                                        // args pushed 093f/0943
        if (h > maxH) maxH = h;                                                         // 004b0947-5a store iff greater
    }
    return maxH;                                                                        // 004b0962 FLD [max slot]
}
RE_REPLACE_SIG(0x004b0890, CCameraController_GetMaxTerrainHeightAtXZ, "camera", "53558b6c24");

// callers in 0x004b0180 go through the hooked VA once the RE_REPLACE_SIG above is live:
#define CCameraController_GetMaxTerrainHeightAtXZ \
    RE_FUNC(float (__attribute__((thiscall)) *)(CCameraController *, const float *), 0x004b0890)

// One terrain-sampling pass of 0x004b0180's body (0x004b01ed-026f, 026f-02e2, 0308-036a,
// 0398-03fa, 0422-0484 all identical): ComputeEye(effectivePitch_8c, yaw, dist) (01f7/027b/
// 02ec/0376/0406 always push [ESI+0x8c]), h = GetMaxTerrainHeightAtXZ(&eye) (PUSH EDI at
// 0210 etc), eye.y = h (FSTP [ESI+0x74] 0218), horiz = sqrt of the eye-lookAt XZ delta
// (021b-0244; dx term is dx80 * float(dx) [FST copy 022f, FMUL 0237], dz pure 80-bit,
// FSQRT 80-bit - G0004 row 1 corrected this session),
// t = FastMath_Atan2(h - lookAtY, horiz) + pi6 (0248-58) and the max update
// "store iff C0=0 && C3=0" (025c-6d FCOM: C3=1 means EQUAL or unordered per x87 FCOM
// table) == raise only when t > pitch.
static float Camera_RaisePitchAtBoomDistance(CCameraController *self, float pitch,
                                             float yaw, float dist, float pi6) {
    CCameraController_ComputeEyeAndLookAtPositions(self, self->effectivePitch_8c, yaw, dist);
    float h = CCameraController_GetMaxTerrainHeightAtXZ(self, &self->eyeX_70);
    self->eyeY_74 = h;                                                        // 004b0218
    // 1998 computes the Atan2 y-arg from the RELOADED rounded field (FLD [EDI+0x4]
    // 004b028e after FSTP [ESI+0x74] 004b028b), not from the callee's ST0. GCC would
    // keep the unrounded ST0 copy (fld %st(0) at 0060d606) - with the emulation stub
    // returning a value that is not float-rounded that flips the y arg by 1 ULP
    // (0x004b0180 repro: Atan2 arg 0xC19F9A7A vs ...79, M127i-23). Force the reload.
    h = *(const volatile float *)&self->eyeY_74;
    // G0004 row 1 fix (slice 004b021e-44 re-read THIS session; also 0318-41, 03a8-d1,
    // 0432-?): FST [ESP+0x20] at 022f stores the ROUNDED COPY of dx80; 0237 FMUL
    // [ESP+0x20] then multiplies the unrounded ST0 (dx80) by that float copy ->
    // dx term = dx80 * float(dx); dz pushed via FLD ST1 and FMUL ST2 -> pure 80-bit
    // dz*dz. FADDP 0240, FSQRT 0242 (80-bit), float only at the arg FSTP (0248).
    long double dx80 = (long double)self->eyeX_70 - (long double)self->lookAtX_64; // 021e-20
    float dx32 = (float)dx80;                                  // FST [ESP+0x20] 004b022f (copy only)
    long double dz80 = (long double)self->eyeZ_78 - (long double)self->lookAtZ_6c; // dz stays 80-bit
    float horiz = (float)x87_fsqrt(dx80 * (long double)dx32 + dz80 * dz80); // FADDP/FSQRT, FST 0244
    long double t80 = (long double)FastMath_Atan2(h - self->lookAtY_68, horiz)
                    + (long double)pi6;                                       // 004b0248-58 FADD unrounded
    return (t80 > (long double)pitch) ? (float)t80 : pitch;                   // 004b025c-6d FCOM on 80-bit t
}

// 0x004b0180: thiscall(self, float yaw) RET 4 (c20400 at 0x004b01ea/04e3/04f2). Asm
// 0x004b0180..04f2 read this session; reply M052 structure CONFIRMED except the loop-tail
// test: 0x004b0486-95 FLD pitch_local; FCOMP [ESI+0x8c]; TEST AH,0x40; JNZ return-0 ->
// exits 0 when pitch_local == effectivePitch_8c OR UNORDERED (NaN); the reply's plain
// `pitch == m_fEffectivePitchRad` break would CONTINUE on NaN. Frame walk: SUB ESP,0x4c;
// PUSH EBX/EBP/ESI/EDI -> args at +0x58..; EBP = yaw arg (004b0190); the local `pitch`
// lives in the dead arg slot entry+4 (MOV [ESP+0x64],EAX 004b0202). fullDist =
// float(2*[0x005bde3c]) + effectiveDistance_88 (0183-b4, recomputed identically at
// 01ed/036c/03fc/0497; [0x88] never written here); pi6 = float(pi_f * [0x0053d0e0]=1/6f)
// (0199-a6). Pre-loop: ComputeEye(effectivePitch_8c - pi6, yaw, fullDist) (01b7-01c6) and
// one RaycastTerrainObstacles(lookAt, eye, &hitDist); no hit -> return 0 (01df-ea).
// Samples 1..5 at dists: fullDist, hitDist, hit - (full-hit)*[0x0053d090=-0.5f] (02e2-ff),
// hit - (full-hit)*[0x0053d080=0.25f]*[0x0053d0e4=-3.0f] (036c-93), hit + (full-hit)*0.25f
// (03fc-0421) - all distances kept 80-bit until the arg FSTP (long double model).
// Tail: unequal -> effectivePitch_8c = pitch (04a6), ComputeEye(pitch - pi6, yaw, fullDist)
// (04af-bb), raycast again: no hit -> return 1 (04d3/04e6-04f2), else next iteration
// (JMP 01ed 004b04d5).
int32_t __attribute__((thiscall)) CCameraController_AdjustPitchForTerrainCollision(
        CCameraController *self, float yaw) {
    const float pi6 = (float)((long double)k_fPi_53d070          // pi float
                            * (long double)RE_GLOBAL(float, 0x0053d0e0));        // 1/6f (0.16666667f)
    const float boom = (float)(2.0 * (double)g_fCamGround_5bde3c);      // 004b0183-95 FADD ST0,ST0 exact
    const float fullDist = (float)((long double)boom
                                 + (long double)self->effectiveDistance_88);     // 004b01aa-b4
    CCameraController_ComputeEyeAndLookAtPositions(self,
        (float)((long double)self->effectivePitch_8c - (long double)pi6), yaw, fullDist); // 01b7-01c6
    float hitDist = 0.0f;
    if (CCameraController_RaycastTerrainObstacles(self, &self->lookAtX_64, &self->eyeX_70, &hitDist) == 0)
        return 0;                                                               // 004b01df-ea
    for (;;) {                                                                  // LAB_004b01ed
        float pitch = self->effectivePitch_8c;                                  // 004b01f7-0202 init slot
        pitch = Camera_RaisePitchAtBoomDistance(self, pitch, yaw, fullDist, pi6); // sample 1: fullDist
        pitch = Camera_RaisePitchAtBoomDistance(self, pitch, yaw, hitDist, pi6);  // sample 2: hit (026f)
        // G0004 row 2 fix: the old `const float hit_ld = hitDist, diff_ld = ...`
        // silently declared BOTH as float, truncating the 80-bit difference. Asm
        // (004b02e2-03/036c-93/03fc-1d re-read THIS session): FLD [ESP+0x18] + FADD
        // [ESI+0x88] recompute fullDist in 80-bit per sample. [ESP+0x18] (frame base
        // after PUSH EDI) is the BOOM slot (FSTP 004b0195 = float(2*[0x005bde3c])), not
        // fullDist: W11 session 4 fix - the old `fullDist + effectiveDistance_88` added
        // the distance twice, so samples 3..5 probed too far out, the pitch was raised
        // too much and the near terrain sat ~3 px high on screen.
        // FSUB [ESP+0x14] (float hitDist) keeps diff 80-bit, the FMUL/FADD against the
        // hit slot stay 80-bit, and only the arg FSTP rounds:
        // d3 = float(hit - diff*-0.5f); d4 = float(hit - diff*0.25f*-3.0f);
        // d5 = float(hit + diff*0.25f) (038f FSUBR / 0419 FADD).
        const long double full80 = (long double)boom + (long double)self->effectiveDistance_88;
        const long double hit80 = (long double)hitDist, diff80 = full80 - hit80;
        float d3 = (float)(hit80 - diff80 * (long double)k_fNegHalf_53d090); // -0.5f 004b02e2-ff
        pitch = Camera_RaisePitchAtBoomDistance(self, pitch, yaw, d3, pi6);
        float d4 = (float)(hit80 - diff80 * (long double)k_fQuarter_53d080
                                   * (long double)RE_GLOBAL(float, 0x0053d0e4)); // 0.25f * -3.0f 004b036c-93
        pitch = Camera_RaisePitchAtBoomDistance(self, pitch, yaw, d4, pi6);
        float d5 = (float)(hit80 + diff80 * (long double)k_fQuarter_53d080); // +0.25f 004b03fc-0421
        pitch = Camera_RaisePitchAtBoomDistance(self, pitch, yaw, d5, pi6);
        if (!(pitch > self->effectivePitch_8c) && !(pitch < self->effectivePitch_8c))
            return 0;                                                           // 004b0486-95 FCOMP C3 -> 04da
        self->effectivePitch_8c = pitch;                                        // 004b04a6
        CCameraController_ComputeEyeAndLookAtPositions(self,
            (float)((long double)pitch - (long double)pi6), yaw, fullDist);     // 004b04af-bb
        if (CCameraController_RaycastTerrainObstacles(self, &self->lookAtX_64, &self->eyeX_70, &hitDist) == 0)
            return 1;                                                           // 004b04d3 -> 04e6
    }
}
RE_REPLACE_SIG(0x004b0180, CCameraController_AdjustPitchForTerrainCollision, "camera", "83ec4cd905");

// The single-player chat-swallow fix that lived here as a 5-byte WRAP of 0x00404210
// (Hook_Chat_HandleKeyDown / g_origChatKeyDown, removed session 319) moved into the
// I62 rebuild of 0x00404210 (CNetChatManager_OnKeyDown in src/game/net_sync.cpp);
// the fix branches and the "[chat] state" re_log are kept there 1:1, so in-game
// behaviour is unchanged by that move.
