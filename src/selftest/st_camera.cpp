// I38 chunk 2 (session 144): differential self-tests for the six M052 camera rebuilds
// in src/game/camera.cpp (0x004af860/0x004af8a0/0x004af9c0/0x004afd10/0x004afdc0/
// 0x004afe60). Bodies verified against decomp/strat_all.asm in that session; these
// tests prove the x87 models (the FST float-spill quirks, the ratio min/rounding in
// InterpolatePitchAndDistance, the 80-bit chains in UnprojectScreenToHorizontalPlane)
// and the table/flag logic of the unit cycling.
//
// The .data globals these functions read (viewport rects, map-view/HUD rects,
// projection floats, sandbox flag, race-tech mask 0x0054632c, unit table 0x005769c7)
// are 0/absent in the image, so each case seeds them with the same random values on
// both sides (the harness resets .data/.bss before each side and compares it after).
#include "../core/selftest.h"
#include "../game/component.h"
#include "../game/savegame.h"   // CUIWindow (g_pUIWindowRoot1 view, globals.h:2767)
#include "../data/globals.h"

// CFortress_GetHorizontalDistanceSqTo (0x004af860, __fastcall ECX/EDX, RET 0, ST(0)
// long double). Squared XZ distance; catches a missing FST float-spill on dx
// (0x004af87d/0x004af885 dx_80 * dx_float, dz*dz register-only 0x004af88b).
RE_SELFTEST(0x004af860, "CFortress_GetHorizontalDistanceSqTo", 300) {
    typedef long double (__attribute__((fastcall)) *T)(CFortress *, CFortress *);
    CFortress *a = (CFortress *)st.buf(0, 0x208);
    CFortress *b = (CFortress *)st.buf(1, 0x208);
    int mode = (int)(st.rand() & 3);
    float fa = (mode == 0) ? (float)(int32_t)st.range(0, 2000) * 0.5f - 500.0f
                           : (float)(int32_t)st.range(0, 100000) * 0.01f;
    float fb = (mode == 1) ? (float)(int32_t)st.range(0, 2000) * 0.5f - 500.0f
                           : (float)(int32_t)st.range(0, 100000) * 0.01f;
    if ((st.rand() & 3) == 0) fb = fa;                 // zero-dx case (spill rounds exact)
    a->posX = fa; a->posZ = (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    b->posX = fb; b->posZ = (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    st.ret_ld(st.call<T>(a, b));
}

// CCameraController_InterpolatePitchAndDistance (0x004af8a0, thiscall + 4 floats,
// RET 0x10). Snap branch (fieldd0) and the ratio-interpolation with float-rounding
// quirks; step 0 (zero divide) and step > diff (clamp) included.
RE_SELFTEST(0x004af8a0, "CCameraController_InterpolatePitchAndDistance", 300) {
    typedef int32_t (__attribute__((thiscall)) *T)(CCameraController *,
                                                   float, float, float, float);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    c->fieldd0 = (int32_t)(st.rand() & 1);
    c->pitch = (float)(int32_t)st.range(0, 2000) * 0.001f - 1.0f;
    c->distance = (float)(int32_t)st.range(0, 2000) * 0.1f - 100.0f;
    float tp = (float)(int32_t)st.range(0, 2000) * 0.001f - 1.0f;
    float td = (float)(int32_t)st.range(0, 2000) * 0.1f - 100.0f;
    int mode = (int)(st.rand() & 3);
    float mp = (mode == 0) ? 0.0f : (float)(int32_t)st.range(0, 300) * 0.01f;
    float md = (mode == 1) ? 0.0f : (float)(int32_t)st.range(0, 30) * 0.1f;
    if (mode == 2) { mp = 10.0f; md = 100.0f; }        // step > diff -> clamp branch
    st.ret(st.call<T>(c, tp, mp, td, md));
}

// CCameraController_UnprojectScreenToHorizontalPlane (0x004af9c0, thiscall + 4 stack
// args, RET 0x10). UNBLOCKED 2026-11-08 (Claude): the I38 1-ulp X/Z miss came from the
// FST (no pop) of normX at 004afc51 (ray.x uses the 80-bit register, ray.z the float
// spill) and the never-spilled 80-bit ray.y/ray.z; see camera.cpp. Seeds the viewport
// (0x005b6d50..5c), big-map flag + HUD rects (0x005b7158, 0x005b3884/88/3a5c/60), the
// fov tangent 0x005587dc and the projection floats 0x005bde3c/40/58/5c/68/6c. Pitch
// spans looking down AND up (both gate outcomes), screen points include out-of-viewport
// and HUD-rect pixels (every reject path), out[] is compared through st.buf.
RE_SELFTEST(0x004af9c0, "CCameraController_UnprojectScreenToHorizontalPlane", 600) {
    typedef int32_t (__attribute__((thiscall)) *T)(CCameraController *, int32_t, int32_t,
                                                     float *, float);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    float *out = (float *)st.buf(1, 12);
    int32_t l = (int32_t)st.range(0, 40), t = (int32_t)st.range(0, 40);
    int32_t r = l + (int32_t)st.range(300, 1600), b = t + (int32_t)st.range(200, 1200);
    g_ClipLeft_5b6d50 = l; g_ClipTop_5b6d54 = t;
    g_ClipRight_5b6d58 = r; g_ClipBottom_5b6d5c = b;
    g_MapViewActive_5b7158 = (st.rand() & 3) == 0 ? 1 : (int32_t)st.range(0, 2) * 2;
    g_n_5b3888 = l + (int32_t)st.range(0, 300);
    g_n_5b3884 = t + (int32_t)st.range(0, 1200);
    g_n_5b3a60 = l + (int32_t)st.range(0, 300);
    g_n_5b3a5c = t + (int32_t)st.range(0, 1200);
    g_ClipBound_005587dc = (float)(int32_t)st.range(20, 300) * 0.01f;  // tan(fov/2)
    g_fCamGround_5bde3c = (float)(int32_t)st.range(1, 400) * 0.05f;   // near dist
    g_fFrustumHalfW_5bde40 = (float)(int32_t)st.range(50, 200) * 0.01f;
    g_LensScaleH_5bde58 = (float)(int32_t)st.range(30, 300) * 0.01f;
    k_f_5bde5c = (float)(int32_t)st.range(30, 300) * 0.01f;
    g_camAnglePitch = ((float)(int32_t)st.range(0, 200) - 100.0f) * 0.001f;
    g_camAngleYaw = ((float)(int32_t)st.range(0, 200) - 100.0f) * 0.001f;
    c->eyeX_70 = ((float)(int32_t)st.range(0, 200000) - 100000.0f) * 0.1f;
    c->eyeY_74 = (float)(int32_t)st.range(0, 50000) * 0.1f;
    c->eyeZ_78 = ((float)(int32_t)st.range(0, 200000) - 100000.0f) * 0.1f;
    c->eulerPitch_7c = ((float)(int32_t)st.range(0, 3200) - 1600.0f) * 0.001f;  // +-1.6 rad
    c->eulerYaw_80 = ((float)(int32_t)st.range(0, 20000) - 10000.0f) * 0.001f;  // +-10 rad
    float planeY = c->eyeY_74 - (float)(int32_t)st.range(0, 30000) * 0.1f;
    int32_t sx = l - 20 + (int32_t)st.range(0, (uint32_t)(r - l + 40));         // some outside
    int32_t sy = t - 20 + (int32_t)st.range(0, (uint32_t)(b - t + 40));
    st.ret(st.call<T>(c, sx, sy, out, planeY));
}

// Shared seeding for the three unit-cycling tests: the byte table at 0x005769c7 +
// 0x268*i (126 entries, fields at -0x33/-0x02/-0x01/+0x00), the race-tech mask bytes
// at 0x0054632c and the sandbox flag at 0x00574b94.
static void st_seedUnitTable(re_st_ctx &st, int *cats, uint8_t *flags) {
    for (int i = 0; i < 126; i++) {
        uint8_t *e = g_unitFlagScanStart_5769c7 + i * 0x268;
        cats[i] = (int)st.range(0, 7);
        flags[i] = (uint8_t)st.range(0, 1);
        e[-1] = (uint8_t)cats[i];
        e[0] = flags[i];
        e[-2] = (uint8_t)st.rand();
        *(float *)(e - 0x33) = (float)(int32_t)st.range(0, 400) * 0.1f;
    }
    for (int j = 0; j < 4; j++)
        RE_GLOBAL(uint8_t, (uintptr_t)0x0054632c + (unsigned)j) = (uint8_t)st.rand();
    g_bSandboxMode_574b94 = (int32_t)(st.rand() & 1);
}

// CCameraController_CycleNextUnitInCategory (0x004afd10, thiscall, RET 0).
// Wraps idx 125->0, full-wrap returns start, four entry checks incl. the strict
// maxTech > level FCOM and the MOVSX race index.
RE_SELFTEST(0x004afd10, "CCameraController_CycleNextUnitInCategory", 100) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    CFortress *f = (CFortress *)st.buf(1, 0x1d80);     // only +0x1d74/+0x1d78 touched
    int cats[126]; uint8_t flags[126];
    st_seedUnitTable(st, cats, flags);
    f->techLevel_1d74 = (float)(int32_t)st.range(0, 400) * 0.1f;
    f->race_1d78 = (int8_t)st.range(0, 3);
    c->targetFortress = f;
    int cat = (int)st.range(0, 6);                     // 6 = last in-array slot; random
                                                       // entry cats leave some slots empty
    c->activeBuildSlot = cat;
    c->buildSlotIds[cat] = (int32_t)st.range(0, 130);  // 126..130 also wraps immediately
    st.call<T>(c);
}

// CCameraController_CycleNextValidUnitCategory (0x004afdc0, thiscall, RET 0).
// Six category attempts; stores +0xc0 on the first category that has a passing entry.
RE_SELFTEST(0x004afdc0, "CCameraController_CycleNextValidUnitCategory", 100) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    CFortress *f = (CFortress *)st.buf(1, 0x1d80);
    int cats[126]; uint8_t flags[126];
    st_seedUnitTable(st, cats, flags);
    f->techLevel_1d74 = (float)(int32_t)st.range(0, 400) * 0.1f;
    f->race_1d78 = (int8_t)st.range(0, 3);
    c->targetFortress = f;
    c->activeBuildSlot = (int32_t)st.range(0, 7);
    st.call<T>(c);
}

// CCameraController_InitDefaultUnitSelections (0x004afe60, thiscall, RET 0).
// Calls the two functions above (rebuilt side: direct C calls; original side: the
// original code at its VA), so it also composes their behaviour.
RE_SELFTEST(0x004afe60, "CCameraController_InitDefaultUnitSelections", 100) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    CFortress *f = (CFortress *)st.buf(1, 0x1d80);
    int cats[126]; uint8_t flags[126];
    st_seedUnitTable(st, cats, flags);
    f->techLevel_1d74 = (float)(int32_t)st.range(0, 400) * 0.1f;
    f->race_1d78 = (int8_t)st.range(0, 3);
    c->targetFortress = f;
    c->activeBuildSlot = (int32_t)st.range(0, 7);
    for (int j = 0; j < 7; j++)
        c->buildSlotIds[j] = (int32_t)st.range(0, 126);
    st.call<T>(c);
}

// ===== T17a (session 235): the four remaining camera.cpp candidates =====

// Raw 32-bit pattern -> float without aliasing UB (gives NaN/inf/denormals).
static float st_fbits(uint32_t b) { float f; __builtin_memcpy(&f, &b, 4); return f; }

// CCameraController_ToggleCameraPreset (0x004ae1f0, thiscall, RET 0).
// XOR [ECX+0x30],1 then field14 = (new != 0) ? 1 : 0, field18 = 1 always
// (asm-cited src/game/camera.cpp:289-298; the store pair order is what a
// wrong condition would break).
RE_SELFTEST(0x004ae1f0, "CCameraController_ToggleCameraPreset", 300) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st.fill(c, sizeof(CCameraController));
    // M145-40 (row t3_s0904, "the JZ 0x004ae206 branch is virtually never
    // reached" - TRUE): the zero-store arm at LAB_004ae206 ([+0x14] = 0,
    // [+0x18] = 1) needs the OLD [+0x30] dword to be EXACTLY 1, because the
    // branch tests (old ^ 1) == 0 (asm 0x004ae1f0..fa XOR, then TEST/JNZ of the
    // stored value - camera.cpp:290-302). A st.fill dword equals 1 once in
    // 2^32 cases, so with 300 random fills only the [+0x14] = 1 arm ever ran.
    // Half the cases now pin 1 (mirror arm), the rest plain 0/2 (forward arm).
    c->buildSubMode30 = (st.rand() & 1) ? 1 : (int32_t)st.range(0, 1) * 2;
    st.call<T>(c);
}

// CFortress_GetHorizontalDistanceTo (0x004af820, __fastcall ECX/EDX, RET 0, ST(0)
// long double). XZ distance; the FST float-spill on dx (0x004af83d FST [ESP] then
// FMUL [ESP] = dx_80 * dx_float) vs dz*dz register-only is exactly the quirk the
// squared sibling test above pins; NaN/inf inputs via raw bits reach FSQRT.
RE_SELFTEST(0x004af820, "CFortress_GetHorizontalDistanceTo", 300) {
    typedef long double (__attribute__((fastcall)) *T)(CFortress *, CFortress *);
    CFortress *a = (CFortress *)st.buf(0, 0x208);
    CFortress *b = (CFortress *)st.buf(1, 0x208);
    // raw 32-bit float bits 1/4 of the time -> NaN/inf/denormal paths through FSUB/FMUL/FSQRT
    a->posX = (st.rand() & 3) == 0 ? st_fbits(st.rand()) : (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    a->posZ = (st.rand() & 3) == 0 ? st_fbits(st.rand()) : (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    b->posX = (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    b->posZ = (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    st.ret_ld(st.call<T>(a, b));
}

// CCameraController_UpdateAutoCombatZoom (0x004af6f0, thiscall, RET 0).
// src/game/camera.cpp:316-357 (asm 0x004af6f0..0x004af81b checked at integration):
// walks the fortress list at 0x00574c80, per fortress with team != targetFortress->team
// computes the XZ dist (long double, FST spill on dx, x87_fsqrt) and applies the
// hysteresis: flagged (field1c14 != 0) keeps while dist < [0x00589a30] else falls to
// dist < [0x00589a2c]; unflagged sets at dist < [0x00589a2c] ("!()>"-style gates keep
// the unordered/NaN branches). In-range: maxCand = max(maxCand, curr->radius +
// t->radius + dist), field1c14 = 1. Afterwards any: targetWorldX/Z_90/94 = t->posX/Z,
// fieldc8 = 2, combatZoomDist_cc = maxCand*[0x00589a14] + [0x00589a18]; else
// fieldc8 == 2 -> 1.
// Two fortresses in the list (A -> B -> NULL); targetFortress = B, so A takes the
// compute path when the teams differ and B skips (same team, the 0x004af714 JZ).
RE_SELFTEST(0x004af6f0, "CCameraController_UpdateAutoCombatZoom", 200) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st.fill(c, sizeof(CCameraController));
    CFortress *A = (CFortress *)st.buf(1, 0x1d80);
    CFortress *B = (CFortress *)st.buf(2, 0x1d80);
    st.fill(A, 0x1d80); st.fill(B, 0x1d80);
    A->next = B; B->next = NULL;
    g_pEntityListHead_574c80 = (CFortress *)(uintptr_t)A;
    c->targetFortress = B;                                  // 0x004af712 reload per iter
    B->team = (int32_t)st.range(0, 3);
    A->team = (st.rand() & 1) ? B->team + 1 : B->team;      // compute path vs skip
    // positions: raw bits sometimes -> NaN/inf through the FSUB/FMUL/FSQRT chain
    A->posX = (st.rand() & 3) == 0 ? st_fbits(st.rand()) : (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    A->posZ = (st.rand() & 3) == 0 ? st_fbits(st.rand()) : (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    // M144-32 (row t3_s0900 #1, X87_SNAN_QUIETING): one case in eight puts SIGNALING
    // NaN bit patterns into the target fortress positions; 004af7c9-0x004af7db copy
    // them to self+0x90/0x94 as RAW dwords, so the sNaN must survive the copy (the
    // rebuild formerly quieted them via float assignment). dist becomes NaN -> the
    // unordered gates (C0=1 arms) still mark A as a candidate on both sides.
    bool snanArm = (st.rand() & 7) == 0;
    B->posX = snanArm ? st_fbits(0x7F959E49u) : (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    B->posZ = snanArm ? st_fbits(0xFF9ABCD1u) : (float)(int32_t)st.range(0, 4000) * 0.25f - 500.0f;
    A->radius = (st.rand() & 3) == 0 ? st_fbits(st.rand()) : (float)(int32_t)st.range(0, 400) * 0.5f;
    B->radius = (float)(int32_t)st.range(0, 400) * 0.5f;
    // M144-32 (row t3_s0900 #2, test gap): the old (int32_t)st.rand() made
    // field1c14 == 0 probability 1/2^32, so the UNFLAGGED hysteresis entry
    // (0x004af75e JZ 0x004af76d + the enter-range test at 0x004af76d) never ran.
    // Coin flip -> 0 or a small flag value (both read != 0 / == 0 only).
    A->field1c14 = (st.rand() & 1) ? (int32_t)st.range(1, 4) : 0;  // flagged or not (0x004af742)
    B->field1c14 = (st.rand() & 1) ? (int32_t)st.range(1, 4) : 0;
    g_fMaxUnitRange_589a2c = (st.rand() & 3) == 0 ? st_fbits(st.rand()) : (float)(int32_t)st.range(0, 1000) * 0.4f;
    g_fMaxUnitRangeB_589a30 = (st.rand() & 3) == 0 ? st_fbits(st.rand()) : (float)(int32_t)st.range(0, 1000) * 0.4f;
    g_fCombatZoomScale_589a14 = (float)(int32_t)st.range(0, 200) * 0.01f;   // dist scale
    g_fCombatZoomBias_589a18 = (float)(int32_t)st.range(0, 200) * 0.5f;    // dist offset
    c->fieldc8 = (int32_t)st.range(0, 3);                   // the 2->1 else-if path (0x004af805)
    st.call<T>(c);
}

// CCameraController_ResetStateForFortress (0x004ade70, thiscall, RET 0).
// src/game/camera.cpp:76-118 (asm 0x004ade70..0x004adf41): clears ~22 self fields
// (0x004ade7d..eda), zeroes field1c14 on EVERY fortress walked from 0x00574c80
// (0x004adee0..f3), then with targetFortress != NULL seeds headingHistory[0..3]
// from fort->heading (+0x20c, loop 0x004adef9..12), headingHistoryIdx = 0, and cycles
// six times: activeBuildSlot = i (0x004adf1b), buildSlotIds[i] = 0x7d (0x004adf23),
// CALL 0x004afd10 (self-tested above; unit table + tech/race seeds identical),
// finally activeBuildSlot = 1 (0x004adf37). One fortress in the list, targetFortress
// set half the time (NULL skips the whole cycle block; the fortress-list clear still
// runs).
RE_SELFTEST(0x004ade70, "CCameraController_ResetStateForFortress", 150) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st.fill(c, sizeof(CCameraController));
    CFortress *f = (CFortress *)st.buf(1, 0x1d80);
    st.fill(f, 0x1d80);
    int cats[126]; uint8_t flags[126];
    st_seedUnitTable(st, cats, flags);
    f->techLevel_1d74 = (float)(int32_t)st.range(0, 400) * 0.1f;
    f->race_1d78 = (int8_t)st.range(0, 3);
    f->next = NULL;
    g_pEntityListHead_574c80 = (CFortress *)(uintptr_t)f;
    if (st.rand() & 1) c->targetFortress = f; else c->targetFortress = NULL;
    st.call<T>(c);
}

// ===== I38 chunk 3 (session 145): rotation / yaw / zoom-toggle tests =====

// Pick a unitTypeId whose 0x00565de0 mask byte has at least one bit among the six
// 0x00558ef8 direction bits (0x3f): the do/while at 0x004afeea..004aff07 has NO
// no-match guard and spins forever when mask & 0x3f == 0 (byte 0x00 or >= 0x40-only).
// Both sides read the same image bytes, so this guard is symmetric.
static int st_rotSafeUnitTypeId(re_st_ctx &st) {
    for (int attempt = 0; attempt < 8; attempt++) {
        int id = (int)st.range(0, 47);           // ids with table bytes 0x00..0x2f
        int mask = (int)(int8_t)(g_pFootprintRotationMask_565de0)[id];
        if ((mask & 0x3f) != 0) return id;
    }
    return 0;                                    // 0x00565de0[0] = 0x3f (read_memory)
}

// CCameraController_RotateBuildFootprint (0x004afed0, thiscall(4 stack args) RET 0xc).
// Cycle/normalize through the 6 dirs, table AND test, byte-only bPlaySound (0x100 =
// "no sound" like the original MOV AL/TEST AL). With the sound byte set the call at
// 0x005220f0 (cue 0xc at 004aff1d, cue 0x3f at 004aff3d) goes to the SAME original
// function from both sides. Work log 11.52: that callee reads the sound manager and
// its channel table (`MOV EDX,[ESI+0x394]` 00522108, `CMP word [EDX+cue*0x1c],-1`
// 00522115) BEFORE it tests the sound switch [0x00544eac]; with the manager
// [0x005b78c8] left as it was, 88 of 300 cases faulted there. The manager is a
// zeroed buffer with a zeroed channel table now (cue 0x3f -> +0x6e4) and the switch
// is 0, so the callee returns at its gate (the st_stats.cpp 0x0051a6e0 pattern).
RE_SELFTEST(0x004afed0, "CCameraController_RotateBuildFootprint", 300) {
    uint8_t *sndMgr = (uint8_t *)st.buf(1, 0x400);
    uint8_t *sndChan = (uint8_t *)st.buf(2, 0x800);
    *(uint8_t **)(sndMgr + 0x394) = sndChan;
    g_SoundMgr_5b78c8 = (SoundManager *)sndMgr;
    g_SoundEnabled = 0;
    // 4th arg typed int32_t so a 0x100 is pushed FULL: the original tests only its low
    // byte (MOV AL/TEST AL), the rebuilt side takes an int8_t parameter (MOVSX of that
    // byte) - both must agree the sound is suppressed.
    typedef void (__attribute__((thiscall)) *T)(CCameraController *, int32_t, int32_t, int32_t);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    c->buildRotationDir = (int32_t)st.range(0, 7);        // 0..6; 6 normalizes on first step
    if ((st.rand() & 7) == 0) c->buildRotationDir = -1;   // negative start (DEC/JNS path)
    int id = st_rotSafeUnitTypeId(st);
    int32_t cw = (int32_t)(st.rand() & 1);
    int bSoundMode = (int)(st.rand() % 3);
    int32_t snd = (bSoundMode == 0) ? 0 : (bSoundMode == 1 ? 1 : 0x100); // 0x100 -> low byte 0
    st.call<T>(c, id, cw, snd);
}

// CCameraController_EnsureValidBuildRotation (0x004afeb0, thiscall RET 4): dir-- then
// RotateBuildFootprint(clockwise=1, playSound=0) - composition of the store order and
// the verbatim arg forwarding.
RE_SELFTEST(0x004afeb0, "CCameraController_EnsureValidBuildRotation", 300) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *, int32_t);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    c->buildRotationDir = (int32_t)st.range(0, 7);
    if ((st.rand() & 7) == 0) c->buildRotationDir = -1;
    st.call<T>(c, st_rotSafeUnitTypeId(st));
}

// CCameraController_ToggleAutoCombatZoom (0x004aff50, thiscall RET 0): pure self-field
// XOR + the 2->1 mode switch gated on the NEW value being 0.
RE_SELFTEST(0x004aff50, "CCameraController_ToggleAutoCombatZoom", 300) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    c->field34 = (int32_t)st.range(0, 3);                // XOR 1 on any int
    c->fieldc8 = (int32_t)st.range(0, 4);                // 2 -> 1 only after XOR made 34 zero
    st.call<T>(c);
}

// CCameraController_RotateYawLeft / _Right (0x004aff70 / 0x004b0000, thiscall RET 0).
// Seeds g_fYawSpeed_589a4c (>0, so each wrap iteration moves and both loops terminate;
// speed 0 would spin forever in the ORIGINAL when |yaw| >= pi, and negative speed makes
// the matching direction diverge unbounded - both excluded) and a yaw within +-40 pi.
// Exercises the x87 model: unrounded-register loop tests, single float store per
// iteration, flag OR.
static void st_seedYaw(re_st_ctx &st, CCameraController *c) {
    g_fYawSpeed_589a4c = (float)(int32_t)st.range(1, 200) * 0.5f; // 0.5 .. 99.5
    c->yawOffset = ((float)(int32_t)st.range(0, 640) - 320.0f) * 0.1f;     // +-32.0
    c->inputActiveFlags4c = (uint32_t)st.rand();
}

RE_SELFTEST(0x004aff70, "CCameraController_RotateYawLeft", 300) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st_seedYaw(st, c);
    st.call<T>(c);
}

RE_SELFTEST(0x004b0000, "CCameraController_RotateYawRight", 300) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st_seedYaw(st, c);
    st.call<T>(c);
}

// CCameraController_SyncZoomOverrideWithBuildMode (0x004b0140, thiscall RET 0).
// mode38 incl. negative/>4, field2c gate, field40 2->1 / ->2 paths (state compared).
RE_SELFTEST(0x004b0140, "CCameraController_SyncZoomOverrideWithBuildMode", 300) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    c->mode38 = ((int32_t)st.range(0, 9) - 2);                 // negative and >4 must be no-ops
    c->field2c = (int32_t)(st.rand() & 3);                // 0 gate + nonzero
    c->field40 = (int32_t)st.range(0, 4);                 // ==2 case for the mode0 path
    st.call<T>(c);
}

// CameraController_ToggleFlag98 (0x004b0170, thiscall RET 0): XOR [ECX+0x98],1.
RE_SELFTEST(0x004b0170, "CameraController_ToggleFlag98", 300) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    c->field98 = (int32_t)st.rand();
    st.call<T>(c);
}

// CCameraController_ComputeEyeAndLookAtPositions (0x004b0500, thiscall + 3 floats,
// RET 0xc). Seeded look-at sources + weather Y; eye/lookAt slots pre-filled with junk
// so a missing store is caught. Exercises the x87 model: float(pitch - pi_f*0.5f) cos
// inputs, single-rounding FMUL/FSTP stores, and the final eyeZ = lookAtZ - cos*boom
// done WITHOUT rounding the product first (0x004b0594-9a). FastMath_Cos (0x004ada30)
// is rebuilt (explore.cpp) so both sides run the same table lookup.
RE_SELFTEST(0x004b0500, "CCameraController_ComputeEyeAndLookAtPositions", 300) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *, float, float, float);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    c->targetWorldX_90 = ((float)(int32_t)st.range(0, 20000) - 10000.0f) * 0.5f;
    c->targetWorldZ_94 = ((float)(int32_t)st.range(0, 20000) - 10000.0f) * 0.5f;
    g_DefaultWeatherCamY_589a84 = ((float)(int32_t)st.range(0, 4000) - 2000.0f) * 0.25f;
    c->lookAtX_64 = (float)(int32_t)st.range(0, 65535);   // junk so stores are forced
    c->lookAtY_68 = (float)(int32_t)st.range(0, 65535);
    c->lookAtZ_6c = (float)(int32_t)st.range(0, 65535);
    c->eyeX_70 = (float)(int32_t)st.range(0, 65535);
    c->eyeY_74 = (float)(int32_t)st.range(0, 65535);
    c->eyeZ_78 = (float)(int32_t)st.range(0, 65535);
    float pitch = ((float)(int32_t)st.range(0, 1300) - 650.0f) * 0.01f;  // +-6.5
    float yaw   = ((float)(int32_t)st.range(0, 1300) - 650.0f) * 0.01f;
    float dist  = (float)(int32_t)st.range(0, 3000) * 0.1f;              // 0 .. 300
    st.call<T>(c, pitch, yaw, dist);
}

// ===== M136ad (session 532): the remaining 11 blind camera.cpp hooks =====
// 8 armed below + 3 concrete skips at the end of the file.

// --- UI-tree mocks for the four fortress-selection tests ---
// 0x00481220 CUiTreeNode_DeselectEntireTree (disassembled THIS session): walk
// [node+0x10] to the LAST node (00481220..0048122e), then MOV EDX,[ESP+4] /
// MOV EAX,[ECX] / PUSH EDX / CALL [EAX+0x48] with ECX = the last node
// (00481230..37) -> vtable SLOT 18, thiscall, one stack arg, callee pops
// (0048123a RET 0x4). Root NULL faults at the first [ECX+0x10] (00481220).
// 0x00489c10 UiTree_DestroyWorldAndBuildTrees (disassembled THIS session): for
// each root global 0x005b6f5c / 0x005b6ec8 / 0x005b70dc: TEST ECX,JZ-skip,
// PUSH 1 / CALL [vtable+0] (ECX = root, no ADD ESP after at 00489c1e/38/52 ->
// callee pops), then MOV [global],0 (00489c26/40/54).
static void __attribute__((thiscall)) st_uiVtSlot0(void *node, int flags) {
    *(int32_t *)((uint8_t *)node + 0x18) = 0xa0 + (int32_t)flags;   // recorded in the compared buf
}
static void __attribute__((thiscall)) st_uiVtSlot18(void *node, int flags) {
    *(int32_t *)((uint8_t *)node + 0x1c) = 0xb0 + (int32_t)flags;
}
static void *const st_uiVtable[19] = {
    (void *)&st_uiVtSlot0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,      (void *)&st_uiVtSlot18,
};
static uint8_t *st_mkUiNode(re_st_ctx &st, int slot, const uint8_t *child) {
    uint8_t *n = (uint8_t *)st.buf(slot, 0x20);
    *(void **)n = (void *)st_uiVtable;                 // node+0x00 -> vtable
    *(uint8_t **)(n + 0x10) = (uint8_t *)child;        // 00481220 [ECX+0x10] walk link
    return n;
}

// CCameraController_SetTargetFortress (0x004adfe0, thiscall(self, fort, int) RET 8;
// src body camera.cpp:171-179: stores target, home when bSetHome != 0, guarded
// deselect of g_pUIWindowRoot1 (0x004adff4..ffc), then ResetStateForFortress
// (0x004ae007; its unit-table/fortress-list seeding is the existing pattern above).
// rootMode arms: NULL root (guard skips the CALL), one node (walk ends at root),
// and a two-node chain (walk to the LAST node -> slot 18 marker on the kid).
RE_SELFTEST(0x004adfe0, "CCameraController_SetTargetFortress", 200) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *, CFortress *, int32_t);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st.fill(c, sizeof(CCameraController));
    CFortress *f = (CFortress *)st.buf(1, 0x1d80);
    st.fill(f, 0x1d80);
    f->next = NULL;
    g_pEntityListHead_574c80 = (CFortress *)(uintptr_t)f;
    int cats[126]; uint8_t flags[126];
    st_seedUnitTable(st, cats, flags);
    f->techLevel_1d74 = (float)(int32_t)st.range(0, 400) * 0.1f;
    f->race_1d78 = (int8_t)st.range(0, 3);
    int rootMode = (int)(st.rand() % 3);
    if (rootMode == 0) {
        g_pUIWindowRoot1 = NULL;                                  // guarded skip (0x004adff4)
    } else if (rootMode == 1) {
        g_pUIWindowRoot1 = (CUIWindow *)(uintptr_t)st_mkUiNode(st, 2, NULL);
    } else {
        uint8_t *kid = st_mkUiNode(st, 2, NULL);
        g_pUIWindowRoot1 = (CUIWindow *)(uintptr_t)st_mkUiNode(st, 3, kid);
    }
    int32_t hs = (int32_t)st.range(0, 2);                         // 0: home NOT set, 1/2: set
    st.call<T>(c, f, hs);
}

// CCameraController_OnFortressDestroyed (0x004ae010, thiscall(self, pFort, bArg2)
// RET 8; src body camera.cpp:197-253). Destroy roots 0x005b6f5c/0x005b6ec8 are NULL
// (JZ-skip at 00489c16/26); g_pUIWindowRoot1 is the mock node so the unconditional
// deselects and the destroy slot-0 call run on both sides (slot0 marker +0x18,
// then all three globals NULLed - the reset is in the compared .data).
// M145-40 (row t3_s0899, "the home-fortress-destroyed path at 0x004ae0c5..0x004ae16e
// is never reached" - TRUE): the old six arms never set (target != p && home == p &&
// bArg2 != 0), so 0x004ae0ae JNZ -> 0x004ae0bf JNZ always escaped and the block
// (target = home at 004ae0c5, deselect, ResetStateForFortress, fieldd0 = 1 at
// 004ae0e0, the headingHistory loop 004ae0f2..01 copying target->+0x20c four times,
// [+0x60] = 0 at 004ae107, fieldd4 = 1 at 0x004ae10e and the CALL 0x004ae220 at
// 0x004ae118) never ran. Arm 6 adds it. The monolith cannot run to its end headless
// (skip note below: timeGetTime at 0x004af54d plus live sandbox state), so the case
// is armed as a PAIRED FAULT: P is a 0x4800 buffer so the monolith's own early reads
// stay in-bounds (004ae236 CMP [fort + 0x4700] and 004ae247 FLD [fort + 0x1c18],
// seen in strat_all.asm THIS session), and both sides then fault on the very next
// instruction - 004ae26e MOV EAX,[0x005bbe64] (Ghidra read_memory THIS session:
// 00 00 00 00 at 0x005bbe64) / 004ae278 MOV BL,[EAX+1] - the rebuilt side in the same read of
// camera.cpp:458. Everything written before that (the 004ae0c5..0e stores) is
// compared; the vtable tail at 0x004ae12d..57 and the two clears at 0x004ae15c..63
// stay behind the fault (the weather-system global 0x005e0a44 is NULL anyway).
RE_SELFTEST(0x004ae010, "CCameraController_OnFortressDestroyed", 300) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *, CFortress *, int32_t);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st.fill(c, sizeof(CCameraController));
    CFortress *F = (CFortress *)st.buf(1, 0x1d80);   // on the entity list
    CFortress *P = (CFortress *)st.buf(2, 0x4800);   // the destroyed fortress argument;
                                                    // 0x4800 keeps the monolith's
                                                    // +0x1c18/+0x4700 reads in-bounds
    CFortress *H = (CFortress *)st.buf(3, 0x1d80);   // other home/target
    st.fill(F, 0x1d80); st.fill(P, 0x4800); st.fill(H, 0x1d80);
    F->next = NULL;
    g_pEntityListHead_574c80 = (CFortress *)(uintptr_t)F;
    int cats[126]; uint8_t flags[126];
    st_seedUnitTable(st, cats, flags);
    F->techLevel_1d74 = (float)(int32_t)st.range(0, 400) * 0.1f;
    F->race_1d78 = (int8_t)st.range(0, 3);
    // M145-40: arm 6 walks into the 0x004ae220 monolith, whose first read is
    // 004ae236 `CMP dword ptr [ECX + 0x4700],EDX` (isActive). Pin it 50/50 so
    // BOTH legs of the 0x004ae234/3e gate run: the 0 store keeps the caller's
    // fieldd0 = 1 (004ae0e0) and adds the monolith's own store, the non-zero
    // store skips it - the second leg is what makes a wrong fieldd0 store in
    // 0x004ae0c5.. visible at all.
    *(uint32_t *)((uint8_t *)P + 0x4700) = (st.rand() & 1) ? 0u : st.range(1, 4);
    g_uiBuildTree2 = NULL;                                   // 0x005b6f5c
    g_uiBuildTree1 = NULL;                                   // 0x005b6ec8
    g_pUIWindowRoot1 = (CUIWindow *)(uintptr_t)st_mkUiNode(st, 4, NULL);
    int arm = (int)(st.rand() % 7);
    int32_t bArg2 = (int32_t)st.range(0, 2);
    switch (arm) {
        case 0: c->targetFortress = P; c->homeFortress = P; break;  // home==target==p -> destroy+reset
        case 1: c->targetFortress = P; c->homeFortress = H; bArg2 = 0; break; // target==p, !arg2
        case 2: c->targetFortress = P; c->homeFortress = NULL; bArg2 = 1; break; // home==NULL
        case 3: c->targetFortress = P; c->homeFortress = H; bArg2 = 1; break;    // target = home
        case 4: c->targetFortress = F; bArg2 = 0; break;           // target!=p, !arg2 -> no-op
        case 5: c->targetFortress = F; c->homeFortress = F; bArg2 = 1; break;   // target/home != p
        // M145-40: the home-fortress-destroyed path 0x004ae0ae..0e + 004ae0c5..118
        // (paired fault inside the 0x004ae220 monolith, see the header above).
        default: c->targetFortress = H; c->homeFortress = P; bArg2 = (int32_t)st.range(1, 2); break;
    }
    st.call<T>(c, P, bArg2);
}

// CCameraController_CycleNextFortress (0x004ae180, thiscall RET 0; src body
// camera.cpp:260-272): target = next through +0x00 (004ae189/8d) wrapping to the
// list head [0x00574c80] when NULL or at the end (004ae191), unconditional
// deselect of [0x005b70dc], then ResetStateForFortress. Target seeds: NULL,
// list-head A (-> B), list-end B (-> wrap NULL->B? no: B.next NULL -> head A),
// and a fortress off the list whose ->next is junk-but-NULL.
RE_SELFTEST(0x004ae180, "CCameraController_CycleNextFortress", 200) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st.fill(c, sizeof(CCameraController));
    CFortress *A = (CFortress *)st.buf(1, 0x1d80);
    CFortress *B = (CFortress *)st.buf(2, 0x1d80);
    st.fill(A, 0x1d80); st.fill(B, 0x1d80);
    A->next = B; B->next = NULL;
    g_pEntityListHead_574c80 = (CFortress *)(uintptr_t)A;
    int cats[126]; uint8_t flags[126];
    st_seedUnitTable(st, cats, flags);
    A->techLevel_1d74 = (float)(int32_t)st.range(0, 400) * 0.1f;
    A->race_1d78 = (int8_t)st.range(0, 3);
    B->techLevel_1d74 = (float)(int32_t)st.range(0, 400) * 0.1f;
    B->race_1d78 = (int8_t)st.range(0, 3);
    g_pUIWindowRoot1 = (CUIWindow *)(uintptr_t)st_mkUiNode(st, 3, NULL);
    int tsel = (int)(st.rand() % 3);
    c->targetFortress = tsel == 0 ? NULL : (tsel == 1 ? A : B);
    st.call<T>(c);
}

// CCameraController_ReturnToHomeFortress (0x004ae1c0, thiscall RET 0; src body
// camera.cpp:278-284): home NULL -> plain return (004ae1c8 JZ), else
// target = home, unconditional deselect, ResetStateForFortress.
RE_SELFTEST(0x004ae1c0, "CCameraController_ReturnToHomeFortress", 200) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st.fill(c, sizeof(CCameraController));
    CFortress *f = (CFortress *)st.buf(1, 0x1d80);
    st.fill(f, 0x1d80);
    f->next = NULL;
    g_pEntityListHead_574c80 = (CFortress *)(uintptr_t)f;
    int cats[126]; uint8_t flags[126];
    st_seedUnitTable(st, cats, flags);
    f->techLevel_1d74 = (float)(int32_t)st.range(0, 400) * 0.1f;
    f->race_1d78 = (int8_t)st.range(0, 3);
    g_pUIWindowRoot1 = (CUIWindow *)(uintptr_t)st_mkUiNode(st, 2, NULL);
    c->homeFortress = (st.rand() & 1) ? f : NULL;
    st.call<T>(c);
}

// CCameraController_ToggleBuildMode (0x004b0090, thiscall RET 0; src body
// camera.cpp:1583-1607). Arms: mp gate (byte 0x005b8868) with target NULL /
// non-NULL (the [0x005b78d0]+0x17 store, NO NULL test -> g_pGameModeState mock),
// and the two SP branches (enter: mode38 = field3c, field2c -> field40 = 2,
// 0x005b7158 -> fieldec + [0x005b7194] = 0, fortress+0x2a4 = 1 BEFORE cue 0xad;
// leave: field3c = mode38, [ECX+0x38] = 0 between the +0x40 load and its JNZ,
// field40 2->1, fortress+0x2a4 = 0, [0x005b7194] = fieldec, cue 0xd8). The voice
// cue callee 0x005221c0 is reached through the sound-manager mock exactly like
// the 0x004afed0 test (channel table zeroed, g_SoundEnabled = 0 -> returns at its
// gate); cues 0xad/0xd8 need channel entries at +0xad*0x1c/+0xd8*0x1c (< 0x1900).
RE_SELFTEST(0x004b0090, "CCameraController_ToggleBuildMode", 400) {
    typedef void (__attribute__((thiscall)) *T)(CCameraController *);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st.fill(c, sizeof(CCameraController));
    CFortress *f = (CFortress *)st.buf(1, 0x1d80);
    st.fill(f, 0x1d80);
    uint8_t *gs = (uint8_t *)st.buf(2, 0x20);         // [0x005b78d0] mock (byte +0x17 store)
    g_pGameModeState_5b78d0 = gs;
    uint8_t *sndMgr = (uint8_t *)st.buf(3, 0x400);
    uint8_t *sndChan = (uint8_t *)st.buf(4, 0x1900);  // covers cues 0xc/0x3f/0xad/0xd8
    *(uint8_t **)(sndMgr + 0x394) = sndChan;
    g_SoundMgr_5b78c8 = (SoundManager *)sndMgr;
    g_SoundEnabled = 0;
    int mp = (int)(st.rand() & 1);
    g_bMultiplayerMode_5b8868 = (uint8_t)mp;
    // SP enter/leave paths deref targetFortress WITHOUT a NULL test (004b00dd /
    // 004b010f) - only the mp arm may see NULL.
    c->targetFortress = (mp && (st.rand() & 1)) ? NULL : f;
    c->mode38 = (int32_t)st.range(0, 3);
    c->field3c = (int32_t)st.range(0, 3);
    c->field2c = (int32_t)(st.rand() & 3);
    c->field40 = (int32_t)st.range(0, 4);
    c->fieldec = (int32_t)st.rand();
    g_MapViewActive_5b7158 = (st.rand() & 1) ? (int32_t)st.range(1, 3) : 0;
    g_dwMapView_5b7194 = (uint32_t)st.rand();
    st.call<T>(c);
}

// --- obstacle-grid mocks for RaycastTerrainObstacles and AdjustPitch ---
// 0x004b05b0 loop (src body camera.cpp:1686-1756, banner checked vs the asm):
// array header 0x005b7540 {data, count, stride}, obj = *(data + i*stride)
// (004b05ff-0604), collider [obj+0x28] NULL-skipped (004b0606-0b), local
// inverse transform, CALL [collider-vtable + 0x18] -> SLOT 6, thiscall
// (collider, localStart, localEnd, localHit), RET 0xc (no ADD ESP at 004b0763);
// TEST EAX at 004b0749. hitFlag semantics: 0 = miss, 1 = hit, 2 = hit then
// arm miss (drives one loop pass of 0x004b0180).
static int32_t __attribute__((thiscall)) st_obsRaycast(void *col, const float *s,
                                                      const float *e, float *out) {
    (void)s; (void)e;
    uint8_t *c = (uint8_t *)col;
    int32_t flag = *(int32_t *)(c + 0x40);
    if (flag == 0) return 0;
    if (flag == 2) *(int32_t *)(c + 0x40) = 0;       // once-only (the collider is ours)
    out[0] = ((const float *)(c + 0x44))[0];
    out[1] = ((const float *)(c + 0x44))[1];
    out[2] = ((const float *)(c + 0x44))[2];
    return 1;
}
static void *const st_obsVtable[7] = { 0, 0, 0, 0, 0, 0, (void *)&st_obsRaycast };
// obj buffer (0xf0: +0x28 collider, +0x70..0xa8 forward matrix, +0xb0..0xe0
// inverse), collider buffer (vtable + hitFlag +0x40 + localHit +0x44..).
// Matrix floats stay raw-bit junk: only same-address reads happen on both sides.
static uint8_t *st_mkObstacle(re_st_ctx &st, int objslot, int colslot, int hitmode) {
    uint8_t *o = (uint8_t *)st.buf(objslot, 0xf0);
    st.fill(o, 0xf0);
    uint8_t *col = (uint8_t *)st.buf(colslot, 0x60);
    *(void **)col = (void *)st_obsVtable;
    *(int32_t *)(col + 0x40) = hitmode;
    ((float *)(col + 0x44))[0] = (float)(int32_t)st.range(0, 600) * 0.1f;
    ((float *)(col + 0x44))[1] = (float)(int32_t)st.range(0, 600) * 0.1f;
    ((float *)(col + 0x44))[2] = (float)(int32_t)st.range(0, 600) * 0.1f;
    *(uint8_t **)(o + 0x28) = (hitmode < 0) ? NULL : col;   // hitmode -1 = NULL collider
    return o;
}

// CCameraController_RaycastTerrainObstacles (0x004b05b0, thiscall(self, start,
// end, pOut) RET 0xc, returns int32). Arms: array NULL (004b05be-c5 -> count 0),
// count 0, 1..3 entries (NULL collider / miss / hit / two hits exercising the
// FCOMP-C0 min update 004b081e-2d and the first-hit FSTP 004b0812-16). The final
// FSQRT (004b0865-6a) writes *pOut, in the compared st.buf.
RE_SELFTEST(0x004b05b0, "CCameraController_RaycastTerrainObstacles", 400) {
    typedef int32_t (__attribute__((thiscall)) *T)(CCameraController *,
                                                   const float *, const float *, float *);
    CCameraController *c = (CCameraController *)st.buf(0, 0x20);   // ECX never read (004b05e8)
    float *ray = (float *)st.buf(7, 32);       // start @0, end @12, pOut @24
    st.fill(ray, 32);
    ray[2] = 0.0f; ray[5] = 0.0f;                    // start/end z finite (pOut is ray[6])
    int mode = (int)(st.rand() % 3);
    if (mode == 0) {
        g_pObstacleList_5b7540 = NULL;                  // NULL header -> count 0 (004b05be)
    } else {
        uint8_t *hdr = (uint8_t *)st.buf(1, 12);        // {data, count, stride}
        int count = (mode == 1) ? 0 : (int)st.range(1, 2);   // st.buf slots stop at 7
        uint8_t *data = (uint8_t *)st.buf(2, 16);
        *(void **)(hdr) = data;
        *(int32_t *)(hdr + 4) = count;
        *(int32_t *)(hdr + 8) = 4;                      // stride 4 (004b05fc)
        for (int i = 0; i < count; i++) {
            int hitmode = (int)st.range(0, 3) - 1;      // -1 NULL collider, 0 miss, 1/2 hit
            uint8_t *o = st_mkObstacle(st, 3 + i * 2, 4 + i * 2, hitmode);
            *(uint8_t **)(data + i * 4) = o;
        }
        g_pObstacleList_5b7540 = (CDynArray *)(uintptr_t)hdr;
    }
    st.ret(st.call<T>(c, ray, ray + 3, ray + 6));
}

// --- terrain-grid mock for GetMaxTerrainHeightAtXZ ---
// 0x004b0890 (src body camera.cpp:1773-1810): FK_PackPoint key from pos[0]/pos[2]
// (004b0899-a6), header 0x005b7510 {data, count}, 12-byte records
// {key, count, dataPtr} (004b08d4-d7), binary search with the JGE hi=mid-1 shape
// (004b08e2-ec), cells stride 4 (004b095c), obj [obj+0x30] prop, prop+0x154 index,
// g_TerrainFlagTab[ti*7] == 2 skip (004b092f-38), vtable SLOT 5 height call
// (CALL [EAX+0x14] 004b0944, thiscall RET 8, args pos[0], pos[2]), max kept iff
// strictly greater (004b0949-5a).
static float __attribute__((thiscall)) st_objHeight(void *obj, float x, float z) {
    (void)x; (void)z;
    return ((const float *)((uint8_t *)obj + 0x100))[0];
}
static void *const st_terrVtable[6] = { 0, 0, 0, 0, 0, (void *)&st_objHeight };

RE_SELFTEST(0x004b0890, "CCameraController_GetMaxTerrainHeightAtXZ", 300) {
    typedef float (__attribute__((thiscall)) *T)(CCameraController *, const float *);
    CCameraController *c = (CCameraController *)st.buf(0, 0x20);   // ECX only seeds the max slot (004b0898)
    float *pos = (float *)st.buf(1, 12);
    pos[1] = 0.0f;
    auto FK = RE_FUNC(int32_t (__attribute__((stdcall)) *)(float, float), 0x004e0150);
    // four grid pairs + the query pair; records sorted by key for the search
    float px[5], pz[5]; int32_t key[5];
    for (int i = 0; i < 5; i++) {
        px[i] = ((float)(int32_t)st.range(0, 4000) - 2000.0f) * 0.5f;
        pz[i] = ((float)(int32_t)st.range(0, 4000) - 2000.0f) * 0.5f;
        key[i] = FK(px[i], pz[i]);
    }
    // sort pairs 0..3 by key (bubble, deterministic)
    for (int a = 0; a < 4; a++)
        for (int b = 0; b + 1 < 4 - a; b++)
            if (key[b] > key[b + 1]) {
                int32_t k = key[b]; key[b] = key[b + 1]; key[b + 1] = k;
                float t = px[b]; px[b] = px[b + 1]; px[b + 1] = t;
                t = pz[b]; pz[b] = pz[b + 1]; pz[b + 1] = t;
            }
    int foundSlot = (int)st.range(0, 4);      // which sorted record carries the real cells
    int arm = (int)(st.rand() % 4);           // 0 hdr NULL, 1 count 0, 2 dataPtr NULL, 3 live
    if (arm == 0) {
        g_TerrainGrid = NULL;
        pos[0] = px[0]; pos[2] = pz[0];
    } else {
        uint8_t *hdr = (uint8_t *)st.buf(2, 12);
        uint8_t *recs = (uint8_t *)st.buf(3, 4 * 12);
        uint8_t *cells = (uint8_t *)st.buf(4, 12);          // 3 object slots, stride 4
        uint8_t *obj = (uint8_t *)st.buf(5, 0x104);         // +0x00 vtable, +0x30 prop, +0x100 h
        uint8_t *prop = (uint8_t *)st.buf(6, 0x158);        // +0x154 terrain-table index
        *(void **)obj = (void *)st_terrVtable;
        *(uint8_t **)(obj + 0x30) = (st.rand() & 1) ? prop : NULL;   // 004b091d/24
        *(int32_t *)(prop + 0x154) = (int32_t)st.range(0, 3);
        for (int ti = 0; ti < 4; ti++)
            g_TerrainFlagTab[ti * 7] = (int32_t)st.range(0, 3);      // == 2 -> skip (004b092f-38)
        ((float *)(obj + 0x100))[0] = (float)(int32_t)st.range(0, 1000) * 0.1f - 50.0f;
        int cnt = (arm == 3) ? (int)st.range(0, 3) : 3;
        for (int i = 0; i < 3; i++) *(uint8_t **)(cells + i * 4) = obj;
        for (int i = 0; i < 4; i++) {
            *(int32_t *)(recs + i * 12) = key[i];
            *(int32_t *)(recs + i * 12 + 4) = cnt;
            *(uint8_t **)(recs + i * 12 + 8) = (i == foundSlot && arm == 3) ? cells : NULL;
        }
        *(void **)(hdr) = recs;
        *(int32_t *)(hdr + 4) = (arm == 1) ? 0 : 4;
        g_TerrainGrid = (CDynArray *)(uintptr_t)hdr;
        pos[0] = px[foundSlot]; pos[2] = pz[foundSlot];
        if (arm == 3 && (st.rand() & 1)) {          // key-miss arm: query the unused 5th pair
            pos[0] = px[4]; pos[2] = pz[4];
        }
    }
    st.ret(st.call<T>(c, pos));
}

// CCameraController_AdjustPitchForTerrainCollision (0x004b0180, thiscall(self,
// float yaw) RET 4, returns int32; src body camera.cpp:1868-1913).
// g_TerrainGrid is NULL (GetMaxTerrainHeightAtXZ -> 0.0f, 004b08f0), so the loop
// math runs through ComputeEye + the obstacle stub. Loop bound: the obstacle is
// hit-once (flag 2): raycast #1 (004b01df, before the loop) hits, the loop body
// runs all five pitch samples, and the loop-tail raycast (004b04cb) misses ->
// return 1 (004b04d3/04e6). Arms: no array / miss -> return 0 immediately
// (004b01df-ea), hit-once -> one full loop pass. A NaN *pOut from the collider
// junk also exits the loop (the 004b0486-95 FCOMP C3 = unordered -> return 0).
RE_SELFTEST(0x004b0180, "CCameraController_AdjustPitchForTerrainCollision", 300) {
    typedef int32_t (__attribute__((thiscall)) *T)(CCameraController *, float);
    CCameraController *c = (CCameraController *)st.buf(0, sizeof(CCameraController));
    st.fill(c, sizeof(CCameraController));
    c->effectivePitch_8c = ((float)(int32_t)st.range(0, 300) - 150.0f) * 0.01f;   // +-1.5 rad
    c->effectiveDistance_88 = (float)(int32_t)st.range(0, 300) * 0.5f;            // 0..150
    g_fCamGround_5bde3c = (float)(int32_t)st.range(1, 400) * 0.05f;               // fullDist = 2*this + 0x88
    g_DefaultWeatherCamY_589a84 = ((float)(int32_t)st.range(0, 400) - 200.0f) * 0.25f;
    g_TerrainGrid = NULL;
    int mode = (int)(st.rand() % 3);          // 0 miss, 1 hit-once, 2 two obstacles (NULL-collider + hit-once)
    uint8_t *hdr = (uint8_t *)st.buf(1, 12);
    uint8_t *data = (uint8_t *)st.buf(2, 16);
    *(void **)(hdr) = data;
    *(int32_t *)(hdr + 4) = 1;
    *(int32_t *)(hdr + 8) = 4;
    if (mode == 0) {
        *(uint8_t **)(data) = st_mkObstacle(st, 3, 4, 0);        // collider present, always miss
    } else if (mode == 1) {
        *(uint8_t **)(data) = st_mkObstacle(st, 3, 4, 2);        // hit once
    } else {
        *(int32_t *)(hdr + 4) = 2;
        *(uint8_t **)(data) = st_mkObstacle(st, 3, 4, -1);       // NULL collider (004b060b skip)
        *(uint8_t **)(data + 4) = st_mkObstacle(st, 5, 6, 2);    // hit once
    }
    g_pObstacleList_5b7540 = (CDynArray *)(uintptr_t)hdr;
    float yaw = ((float)(int32_t)st.range(0, 600) - 300.0f) * 0.01f;   // +-3.0 rad
    st.ret(st.call<T>(c, yaw));
}

// ---------------------------------------------------------------------------
// M136ad concrete skips (3 of the 11 blind camera.cpp hooks):
//
// RE_SELFTEST_SKIP(0x004addb0): CCameraController_Ctor calls the real
// timeGetTime through the IAT - 0x004ade52 CALL dword ptr [0x006007b0]
// (decomp/strat_all.asm:223701 seen this session) - and passes the tick to
// CNetRateTimer_InitWithJitter (PUSH EAX 0x004ade58, CALL 0x00405980): the
// wall-clock value lands in the compared timer fields, so original and rebuilt
// can never agree (NONDET by construction). The 0x00405980 callee also reads
// rand 0x005283a0 when its table slot 0x00541340+20*idx is non-NULL. Checked
// against the asm (camera.cpp:30-62) instead.
//
// RE_SELFTEST_SKIP(0x004adf50): CCameraController_SnapToTargetFortress calls
// UpdateAndApplyMatrices unconditionally (0x004adf91 CALL 0x004ae220,
// decomp/strat_all.asm:223804 seen this session), which is not self-testable
// (next row); the weather-system vtable[2] call at 0x004adfd0 would be mockable.
//
// RE_SELFTEST_SKIP(0x004ae220): the 5274-byte UpdateAndApplyMatrices monolith
// calls the real timeGetTime at 0x004af54d CALL dword ptr [0x006007b0]
// (decomp/strat_all.asm:225523 seen this session) on the net-update path and
// stores the tick into the compared controller/net state; it also walks live
// sandbox state (entity list, input bytes, weather). NONDET + unarmable without
// the game. It was verified instruction-for-instruction in the I76 session
// (banner at camera.cpp:303-329) instead.
// ---------------------------------------------------------------------------
