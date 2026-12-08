// Self-test notes for src/game/fortress.cpp (I108 chunk 1, session 548).
// No RE_SELFTEST here: all four functions of this chunk are NOT TESTABLE -
//   0x0042c3c0 CFortFileUnitRecord_Deserialize: needs a live VFS stream object
//     (vtable[+0x20] read + VFS_NotifyRead 0x004de290 on the game file manager).
//   0x0042c590 CFortFileUnitRecord_InstantiateOnFortress: heap (Mem_Alloc 0x00523420),
//     the unit model loader 0x004cc540 (needs the renderer, st_world_editor.cpp:18),
//     Stratosphere_FatalErrorBox (dialog) and CompCtor 0x0043dce0 on CFortress.
//   0x0042cb20 CFortress_Construct: CRT heap (0x00523420/0x005230f0/0x005231c0/
//     0x00523220), CDynArray_Create 0x0040f900 and Proj_Ctor game entities.
//   0x0042ce30 CFortress_Destruct: frees those CRT heap blocks and tears down the
//     D3D shadow renderer (0x004d1a50/0x004d1b00 on live COM, st_renderqueue.cpp:27-29).
// All four were instead ASM-CHECKED in full this session (fnctx decomp+asm).
//
// I108 chunk 2 (session 549), also NOT TESTABLE, also ASM-CHECKED in full:
//   0x0042cf50 CFortress_InitFromSpawn: operator new (0x00523420) for the script VM and
//     shadow renderer, Crt_Rand (0x005283a0 hangs the selftest process - st_stats.cpp:823),
//     Fortress_LoadFortFile (VFS), CFortress_Rebuild3DMeshAndPerimeter (mesh/D3D),
//     camera controller + UI tree globals, BroadcastSpawn needs a live CNetSession.
//   0x0042d690 CFortress_LoadFromSaveStream: new/D3D as above plus
//     CFortress_DeserializeFromSaveRecord (0x004bf710) over a real save stream.
//   0x0042d870 CFortress_Shutdown: virtual deleting dtors on hud/bracket objects,
//     CPowerGridManager dtor + five Mem_Free of game-heap buffers, live camera
//     controller array, stats screen, mission script VM.
// I108 chunk 3 (session 550), also NOT TESTABLE, also ASM-CHECKED in full
// (fnctx decomp+asm; 0x0042df80 also via Ghidra decompile + read_memory of the
// 0x0053bd28 constants):
//   0x0042daf0 CFortress_AddOrFortifyHex / 0x0042dd10 CFortress_SetHexStateSilent /
//     0x0042ddd0 CFortress_HealHex: all three call CFortress_UpdateHexAndNeighbors-
//     Topology 0x00435660 (unreversed original, walks+writes the hex grids) and the
//     Add/Heal pair further calls Fortress_SpawnAttachedHexEffect 0x0046dff0
//     (spawns into the fortress effect/proj lists, needs a live Proj manager) and
//     CNetEntityProxy sends 0x004022d0/0x00402400 on the fort netProxy.
//   0x0042df80 CFortress_SellOrStripHexOrUnit: additionally CALL [0x006007b0]
//     timeGetTime (wall clock - not self-testable, cf. d3dapp.cpp:13261),
//     SoundSetChannelPos 0x005223c0 (live sound manager at 0x005b78c8) and
//     Fortress_DestroyAttachedHexEffectsByMask 0x0046e1b0 over the runtime effect
//     lists; the editor branch walks the live CFortYardScreen object at 0x005b78d0.
//
// I108 chunk 4 (session 551), also NOT TESTABLE, also ASM-CHECKED in full
// (fnctx asm + Ghidra disassemble_function __ftol + read_memory constants):
//   0x0042e340 CFortress_DestroyHexAndCheckCalving: CALL [0x006007b0] timeGetTime
//     (wall clock), SpawnHexSurfaceEffect 0x0046b6e0 and
//     Fortress_DestroyAttachedHexEffectsByMask 0x0046e1b0 over the runtime effect
//     lists, CNetEntityProxy_Reset/Flush 0x004023e0/0x004024a0 + SendTileFlag_1F
//     on the fort netProxy, CFortress_FloodFillHexGrid 0x0042f820 (unreversed
//     original), CFortressComponent_Dtor 0x0043f730 + Mem_Free 0x00523220 on
//     game-heap components, SoundSetChannelPos 0x005223c0, and the editor branch
//     walks the live CFortYardScreen object at 0x005b78d0. Recursion (nDepth+1)
//     and the 0x00574c7c.. runtime geometry globals make a differential test
//     meaningless without the game heap.
#include "../core/selftest.h"
#include "../game/component.h"
#include "../game/shared_structs.h" // H2 (session 186): SInfluenceEntry - one definition there
#include "../game/containers.h"
#include "../game/projectile.h"   // ProjArchetype (I111 chunk 3 hazard-avoidance test)
#include <initializer_list>
#include "../game/world_editor.h" // g_EditorLayers / record154 (T14 ScanNearbyWorldStructures)
#include "../data/globals.h"

// I108 chunk 5 (session 552, M094e): the three hex-grid helpers below ARE testable and
// ARE self-tested (src/game/fortress.cpp). Prep's local CFortress copy REJECTED - this
// TU uses the component.h layout (sizeof 0x7788).
//
// CFortress_ClearHexToEmpty (0x0042f4d0, thiscall ECX=this, stack (pHex, nUnused2),
// RET 8). isActive(+0x4700)=0 keeps BOTH sides off the net-proxy path (no live session
// in the harness); the always-on log callee NullSub_DebugLogStub 0x00404200 is the same
// original no-op for both sides.
// 135d (session 351): arm all 7 blocks. g_bDebugLogFlags_574b4c bit 0 takes the
// EMPTY_HEX log call (0042f4e1..0042f4fd, a no-op stub); isActive [+0x4700] (0042f538
// MOV EAX,[EDI+0x4700]) + non-NULL g_NetSession_574644 (0042f545) arm the coalesce
// branch; the proxy (this_->netProxy, loaded 0042f54e) is a ZEROED buffer so
// CNetEntityProxy_AppendCoalescedPair_1E 0x00402500 sees no transport at 0x00402503
// and returns 1 (fixture verified in st_net_sync.cpp:386 arm 0) -> the "sent a
// delete" log block 0042f55e..0042f576 runs. asm re-read THIS session (pack).
RE_SELFTEST(0x0042f4d0, "CFortress_ClearHexToEmpty", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 31);
    coord[1] = (int32_t)st.range(0, 31);
    self->name2ed[0x20] = '\0';
    g_bDebugLogFlags_574b4c = (uint8_t)st.rand();      // TEST AL,0x1 at 0042f4db
    self->isActive = (decltype(self->isActive))st.range(0, 1);   // [+0x4700]
    if (self->isActive != 0) {
        uint8_t *sess  = (uint8_t *)st.buf(2, 8);      // 0042f54a only TESTs it
        uint8_t *proxy = (uint8_t *)st.buf(3, 0x140);  // zeroed: pNetTransport NULL
        g_NetSession_574644 = (CNetWorldSyncManager *)sess;
        self->netProxy = (decltype(self->netProxy))proxy;
    } else {
        g_NetSession_574644 = NULL;
        self->netProxy = (decltype(self->netProxy))NULL;
    }
    st.call<Fn>(self, coord, 0);
}

// CFortress_ApplyHexImpactImpulse (0x0042f580, thiscall, stack (pHex, fMagnitude),
// RET 8). hexFlags4784 mask cell feeds the 64-entry topology geo-word table index
// ((geo >> 10) & 0xF -> runtime angle table 0x00574d60, all zero in the image, so the
// index value itself is not observable; the STRUCTURED fill keeps any cell read in
// range regardless of row/column order). radius forced non-zero -> fMaxRadius != 0.
RE_SELFTEST(0x0042f580, "CFortress_ApplyHexImpactImpulse", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, float);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    for (int32_t x = 0; x < 32; ++x)
        for (int32_t z = 0; z < 32; ++z)
            self->hexFlags4784[x][z] = (int32_t)((x * 37 + z * 13) & 63);
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(1, 30);
    coord[1] = (int32_t)st.range(1, 30);
    self->radius = (float)st.range(50, 150);
    float fMagnitude = (float)st.range(1, 100) * 0.1f;
    st.call<Fn>(self, coord, fMagnitude);
}

// CFortress_FloodFillHexGrid (0x0042f820, thiscall, stack (pHex, nMode), RET 8).
// Random hexFlags grid (st.fill) drives both mode arms and the recursion.
RE_SELFTEST(0x0042f820, "CFortress_FloodFillHexGrid", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 31);
    coord[1] = (int32_t)st.range(0, 31);
    int32_t nMode = (int32_t)st.range(0, 1);
    st.call<Fn>(self, coord, nMode);
}

// I108 chunk 5 continued - the two mesh builders of this chunk are NOT TESTABLE and
// were instead ASM-CHECKED in full (P094j/P094k):
//   0x0042f940 CFortress_Build2DCollisionPolygon: calls CFortress_RebuildAllHexNeighborMasks
//     (hex-mask rebuild, hook fortress.cpp:6694) and Mem_Free/Mem_Alloc on the game CRT heap.
//   0x0042fc00 CFortress_Generate3DRockMesh: heap for vertex/normal/index buffers,
//     scanline pointers through the live g_pWorldNoiseContext 0x005b1a5c bitmap
//     layers, Crt_Rand (0x005283a0 hangs the selftest process - st_stats.cpp:823) and
//     callee CFortress_ComputeRockMeshVertexNormals 0x004305a0 (mesh normals).

// I109 chunk 1 (session 553, M095a): four of the eight functions of this chunk
// are SELF-TESTED below (0x004308a0, 0x004308f0, 0x00430a80, 0x00430e00); the
// other four are NOT TESTABLE and were ASM-CHECKED in full (P095a/P095b/P095c
// prep bodies, Ghidra read_memory of the chunk heads/constants and the
// 0x00431178 switch table, plus the Ghidra disassembly of 0x00431190):
//   0x004305a0 CFortress_ComputeRockMeshVertexNormals: CRT_malloc/Mem_Free.
//   0x00430a40 Fortress_RebuildAllActiveMeshes: walks the live fortress list
//     [0x00574c80] and calls the D3D-heavy 0x00430c40.
//   0x00430bd0 CFortress_RebuildFortressGeometryIfDirty: net proxy send +
//     the same 0x00430c40 body.
//   0x00430c40 CFortress_Rebuild3DMeshAndPerimeter: debug ASCII map through
//     CRT_sprintf on uninitialized stack, the two mesh builders (heap,
//     Crt_Rand, live noise bitmap) and the D3D shadow renderer 0x004d1ab0.
// The st.fill'd float buffers deliberately include NaN/inf bit patterns: they
// pin the x87 C0/C3 arm differences found in the prep (see the comments in
// src/game/fortress.cpp).

// Hex geometry globals: ZERO in the image (runtime-init, RE_NOTES session 551).
// Written from the test so both sides see the same non-degenerate values; the
// harness resets .data between the two runs, so the writes are part of what is
// compared. Named stG_* to avoid clashing with the fortress.cpp file macros.

// CFortress_ExtractLightVectorsFromMatrix (0x004308a0, thiscall ECX=this - not
// read by the callee, stack (pMat, pOutPrimary, pOutSecondary), RET 0xc). The
// matrix comes from the filled struct (+0x2c); NaN/inf columns keep the 80-bit
// FADD/FMUL chain and its single rounding observable.
RE_SELFTEST(0x004308a0, "CFortress_ExtractLightVectorsFromMatrix", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const float *, float *, float *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    float *pOut1 = (float *)st.buf(1, 3 * sizeof(float));
    float *pOut2 = (float *)st.buf(2, 3 * sizeof(float));
    st.call<Fn>(self, self->matrix, pOut1, pOut2);
}

// CFortress_UpdateRockMeshVertexLighting (0x004308f0, thiscall, RET 0). Vertex
// colours (+0x10 in each 0x20-byte vertex) and the normals buffer are random;
// the two clamp arms and the 0x404040 / 0xff-default shades are exercised by
// the NaN and sign mix coming out of st.fill.
RE_SELFTEST(0x004308f0, "CFortress_UpdateRockMeshVertexLighting", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    // SRockMeshVertex is a fortress.cpp-local struct; the test uses its 0x20
    // byte stride (component.h rockMeshVerts3da4 is a void*) directly.
    void *pVerts = st.buf(1, 8 * 0x20);
    void *pNorms = st.buf(2, 8 * 3 * sizeof(float));
    st.fill(pVerts, 8 * 0x20);
    st.fill(pNorms, 8 * 3 * sizeof(float));
    self->rockMeshVerts3da4 = pVerts;
    self->rockMeshNormals3db0 = pNorms;
    self->rockMeshVertCount3da8 = (int32_t)st.range(0, 8);
    st.call<Fn>(self);
}

// CFortress_ComputeBoundingRadiusAndBox (0x00430a80, thiscall, RET 0). Random
// x,z pairs (+0x3d9c, 8-byte stride) drive the min/max stores: the mins update
// on the C0 flag (NaN wins), the maxes only when strictly greater, and the
// radius tail reaches the 30.0 clamp through the same flag class.
RE_SELFTEST(0x00430a80, "CFortress_ComputeBoundingRadiusAndBox", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    float *pVerts = (float *)st.buf(1, 16 * sizeof(float));
    st.fill(pVerts, 16 * sizeof(float));
    self->pHullLocalVerts = pVerts;
    self->hullVertsCount = (int32_t)st.range(0, 8);
    st.call<Fn>(self);
}

// CFortress_EvaluateRammingCollisionZone (0x00430e00, thiscall, stack
// (nMode, bKeepMarkedBits), RET 8). The walk starts at (x0,z0) = (9,10) and
// steps to (x1,z1) = (25,2) for the fixed segment below (16 DDA steps), so it
// crosses the grid diagonally; the exists/marked tests and the six-way probes
// fire along the way. hexGrid (+0x2d88, same x*32+z index) stays NULL except
// for ONE component at [9][6] reached as a probe target, with powerTimer1a8 != 0
// so the caller-dependent __ftol() arm inside 0x00431190 is never taken (see the
// fortress.cpp comment); def -> a .data CComponentDef feeds ramBonus6c into
// ramSpike4678. componentCount = 2 exercises the powerTimer1a8 zeroing loop.
// The callee's recursion is deliberately unreachable for this grid pattern, so
// what is compared here is 0x00430e00's own walk, probes, clears and tallies.
RE_SELFTEST(0x00430e00, "CFortress_EvaluateRammingCollisionZone", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, int32_t, int32_t);
    static CFortressComponent s_comp;                 // .data: same address both sides
    static CFortressComponent s_comps[2];
    static CFortressComponent *s_pList[2] = { s_comps, s_comps + 1 };
    static CComponentDef s_def;
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));

    g_fHexHalfDepth_574c7c = 2.5f;
    g_fHexHalfWidth_574ca0 = 2.5f;
    g_fHexRowStepZ_574cf4 = 5.0f;

    // hexFlags pattern for the differential: exists on (x + 2z) % 7 == 0. The six
    // neighbour offsets used by 0x00430e00 (and by 0x00431190's recursion) change
    // (x+2z) by +/-1, +/-2 or +/-3, never by a multiple of 7, so no two
    // exists-cells are hex-adjacent and the callee cannot recurse: the marked set
    // is exactly the DDA seeds plus their six-way probes, which is what this
    // function owns. The low bits feed ramEmptyHexHP4660 / impactedHP4658.
    for (int32_t x = 0; x < 32; ++x)
        for (int32_t z = 0; z < 32; ++z)
            self->hexFlags[x][z] = (((x + 2 * z) % 7) == 0)
                                 ? (0x10000u | (uint32_t)((x * 5 + z) & 0x3f)) : 0u;
    self->hexFlags[7][7] |= 0x40000u;                // exists AND pre-marked: the
                                                     // seed call has to skip it

    for (int32_t x = 0; x < 32; ++x)
        for (int32_t z = 0; z < 32; ++z)
            self->hexGrid[x][z] = 0;
    s_comp.powerTimer1a8 = 5;
    s_comp.def = &s_def;
    s_def.ramBonus6c = 0.25f;
    // (9,6) satisfies (9+12)%7==0 and is a probe target of the walk (neighbour
    // (+0,+1) of the seed (9,5)) -> the occupied branch of 0x00431190 runs.
    self->hexGrid[9][6] = (int32_t)(uintptr_t)&s_comp;

    self->collSegLocalX0 = -60.0f;                    // x0 = 9,  x1 = 25
    self->collSegLocalX1 = -20.0f;
    self->collSegLocalZ0 = 30.0f;                     // z0 = 10, z1 = 2
    self->collSegLocalZ1 = 70.0f;

    s_comps[0].powerTimer1a8 = 7;
    s_comps[1].powerTimer1a8 = 9;
    self->componentCount = 2;
    self->components3d90 = s_pList;

    st.call<Fn>(self, (int32_t)st.range(0, 3), (int32_t)st.range(0, 1));
}

// ---- I109 chunk 2 (session 554, M095a / P095d_prep): 0x00431190 + 0x004315c0 ----
// Again the component.h layout (prep's local struct copies REJECTED, s552 note).
// The 0x00431190 first-hit arm (powerTimer1a8 == 0) is NOT pinned away anymore: the
// asm walk of 0x00431190 THIS session shows FLD [comp+0x550] at 0x004311d2 right in
// front of the CALL __ftol at 0x004311d8 (the s553 "caller's ST0" note cited
// 0x004311c2, which is TEST EBP,EBP) - the arm is deterministic with
// curHealth550 in [0,1000]. The half-plane gates follow the x87 chain
// 0x00431302-432 via a symbolic FPU-stack replay (scratch/tmp.py): same algebra
// as prep, but t1 multiplies the UNROUNDED chains and t2/t3 the ROUNDED float
// slots - prep's all-float C form rounds too often (see the comment above the
// body in fortress.cpp).
RE_SELFTEST(0x00431190, "CFortress_MarkRammingHexRecursive", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, int32_t, int32_t, int32_t);
    static CFortressComponent s_comp;                 // .data: same address both sides
    static CComponentDef s_def;
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));

    // Only the seed cell may own a component: the flood cells then all take the
    // empty-hex branch (a random component pointer in the grid would deref garbage).
    for (int32_t x = 0; x < 32; ++x)
        for (int32_t z = 0; z < 32; ++z)
            self->hexGrid[x][z] = 0;

    g_fHexHalfDepth_574c7c = 2.5f;
    g_fHexHalfWidth_574ca0 = 2.5f;
    g_fHexRowStepZ_574cf4 = 5.0f;

    s_comp.def = &s_def;
    s_comp.powerTimer1a8 = (st.range(0, 1) == 0) ? 0 : (int32_t)st.range(1, 10);
    s_comp.curHealth550 = (float)st.range(0, 1000);   // bounded: __ftol arm is exact
    s_def.ramBonus6c = (float)st.range(0, 100);

    self->collSegLocalX0 = (float)st.range(0, 100);   // the gate chord (random half-plane
    self->collSegLocalZ0 = (float)st.range(0, 100);   // pair -> both arms of all 3 tests)
    self->collSegLocalX1 = (float)st.range(0, 100);
    self->collSegLocalZ1 = (float)st.range(0, 100);
    self->ramSpike4678 = (float)st.range(0, 100);

    int32_t startX = (int32_t)st.range(0, 31);
    int32_t startZ = (int32_t)st.range(0, 31);
    if (st.range(0, 1) != 0) {
        self->hexGrid[startX][startZ] = (int32_t)(uintptr_t)&s_comp;
    }

    // hexFlags stay RANDOM (from st.fill): ~1/2 exists, ~1/2 pre-marked, so the
    // six-way probes and the three gates fire in both arms while the 0x40000 mark
    // bounds the flood. The mode arg is pushed but never read.
    st.call<Fn>(self, startX, startZ, (int32_t)st.rand());
}

// CFortress_BuildRotationScaleMatrix (0x004315c0, thiscall ECX=this, RET 0).
// The callees Euler_ToMatrixYXZ 0x004d31e0 / Euler_UniformScale 0x004d3350 are
// already rebuilt (explore_render.cpp) and bit-exact (their own 300-case tests);
// heading is pinned to |a| < ~10 like st_explore_render.cpp:353 so the FastMath
// table lookups stay finite. All three scale arms (== 1.0f, != and NaN -> the
// 0x00431644 JNZ arm of TEST AH,0x40, M144-3) are covered.
RE_SELFTEST(0x004315c0, "CFortress_BuildRotationScaleMatrix", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));

    self->posX = (float)((int32_t)st.range(0, 1000) - 500);
    self->posZ = (float)((int32_t)st.range(0, 1000) - 500);
    self->heading = (float)(int32_t)st.range(0, 628) / 100.0f;
    self->unk7784 = (int32_t)st.range(0, 1);
    { // M144-3: the scale test gates on C3 (equal OR NaN) at 0x00431625/0x00431628.
      uint32_t nb = 0x7fc00000u; float qnan; memcpy(&qnan, &nb, 4);
      uint32_t r = st.range(0, 2);
      self->f218 = (r == 0) ? 1.0f : (r == 1) ? qnan : (float)st.range(1, 20) / 10.0f; }

    st.call<Fn>(self);
}

// 0x00431470 CFortress_ApplyRammingCollisionDamage: NOT TESTABLE on its own
// (timeGetTime wall clock via [0x006007b0] + the live-heap damage callee
// 0x0049d3c0) per P095d_prep STEP 1 - ASM-CHECKED in full this session instead
// (fnctx asm 0x00431470 + read_memory 0x004315ac/0x005464a0). It IS covered
// indirectly: the 0x00406ea0 test at st_net_sync.cpp:1020 calls it at 0x00406f43
// with a zeroed entity buffer and the paused clock (g_ClockPauseCount_5bd960 = 1),
// so with this hook installed that test now runs the rebuilt body on one side.

// Fortress_BuildWorldTransform (0x00431660, thiscall ECX=this, RET 0; P095e_prep).
// Angles pinned to |a| < 6.29 like the 0x004315c0 test so the FastMath tables stay
// finite; all three scale arms (f218 == 1.0f, != and NaN -> the 0x004316ea JNZ arm of
// TEST AH,0x40 at 0x004316d1/0x004316d4, M144-3) and both pos[1] arms (unk7784) are
// covered; the 16 view floats at 0x00558e08 are re-randomised per case (globals
// region the selftest compares).
RE_SELFTEST(0x00431660, "Fortress_BuildWorldTransform", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    self->posX = (float)((int32_t)st.range(0, 10000) - 5000);
    self->posZ = (float)((int32_t)st.range(0, 10000) - 5000);
    self->heading = (float)(int32_t)st.range(0, 628) / 100.0f;
    self->tiltPitch224 = (float)(int32_t)st.range(0, 628) / 100.0f;
    self->tiltRoll228 = (float)(int32_t)st.range(0, 628) / 100.0f;
    self->unk7784 = (int32_t)st.range(0, 1);
    { // M144-3: NaN f218 must take the 0x004d31e0 arm (TEST AH,0x40 sets JNZ on unordered)
      uint32_t nb = 0x7fc00000u; float qnan; memcpy(&qnan, &nb, 4);
      uint32_t r = st.range(0, 2);
      self->f218 = (r == 0) ? 1.0f : (r == 1) ? qnan : (float)st.range(1, 100) / 10.0f; }
    g_DefaultWeatherCamY_589a84 = (float)((int32_t)st.range(0, 1000) - 500);
    float *view = ((float *)(uintptr_t)&g_ViewMat_00558e08);
    for (int i = 0; i < 16; ++i)
        view[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.1f;
    st.call<Fn>(self);
}

// Fortress_ScanNearbyFortresses (0x004323c0, thiscall ECX=this, RET 0; P095i_prep).
// List targetFort -> other1 -> other2 -> self: self hits its own `continue`, the
// others cover both team arms (teams random 0..3), the AI-target arm, the 7-cap
// (never reached with 3 others) and the 1e10f-no-match sqrt arms. regBlock1b34 is
// a 0x100 buffer with +0xf8 = targetFort or NULL (CScriptVM pFortressReg2 slot).
RE_SELFTEST(0x004323c0, "Fortress_ScanNearbyFortresses", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    self->maxWeaponPower510 = (float)st.range(100, 2000);
    self->team = (int32_t)st.range(0, 3);
    self->posX = (float)st.range(100, 5000);
    self->posZ = (float)st.range(100, 5000);

    uint8_t *aiCtrl = (uint8_t *)st.buf(1, 0x100);
    st.fill(aiCtrl, 0x100);
    self->regBlock1b34 = aiCtrl;

    CFortress *targetFort = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill(targetFort, sizeof(CFortress));
    targetFort->posX = (float)st.range(100, 5000);
    targetFort->posZ = (float)st.range(100, 5000);
    targetFort->team = (int32_t)st.range(0, 3);

    CFortress *other1 = (CFortress *)st.buf(3, sizeof(CFortress));
    st.fill(other1, sizeof(CFortress));
    other1->posX = (float)st.range(100, 5000);
    other1->posZ = (float)st.range(100, 5000);
    other1->team = (int32_t)st.range(0, 3);

    CFortress *other2 = (CFortress *)st.buf(4, sizeof(CFortress));
    st.fill(other2, sizeof(CFortress));
    other2->posX = (float)st.range(100, 5000);
    other2->posZ = (float)st.range(100, 5000);
    other2->team = (int32_t)st.range(0, 3);

    *(CFortress **)(aiCtrl + 0xf8) = st.range(0, 1) ? targetFort : NULL;
    targetFort->next = other1;
    other1->next = other2;
    other2->next = self;
    self->next = NULL;
    g_pEntityListHead_574c80 = targetFort;

    st.call<Fn>(self);
}

// Fortress_IsLineOfFireClearOfAllies (0x004325a0, thiscall ECX=this + 9 stack
// args RET 0x24; P095i_prep). Modes 0..3, 0..2 allies with 1/10 NULL slots, cone
// half-angles and shot distances random so both block arms (mode 1 radius band,
// mode 2 distance factor) and the clear path all fire. Return recorded with st.ret.
// M144-3 arms (1 case in 4): 1 = qNaN fAngleFactor in mode 2 (NaN cone: 0x004326fc
// TEST AH,0x1 enters the inner test, the old `<` skipped it), 2 = qNaN fDistFactor
// in mode 1 (0x0043282c FCOMPP TEST AH,0x1 JNZ blocks -> must return 0), 3 = qNaN
// fDistFactor in mode 2 (0x0043270f TEST AH,0x41 stays strict-ordered - the arm
// pins that the unchanged `>` matches). Arms 2/3 force the cone open (angleFactor
// 1000.0f: cone >= ~pi/2*1000 > any normalized |angleDiff|).
RE_SELFTEST(0x004325a0, "Fortress_IsLineOfFireClearOfAllies", 200)
{
    typedef int (__attribute__((thiscall)) *Fn)(
        CFortress *, float, float, float, float, float, float, int, float, float);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));

    CFortress *ally1 = (CFortress *)st.buf(1, sizeof(CFortress));
    st.fill(ally1, sizeof(CFortress));
    ally1->posX = (float)st.range(100, 1000);
    ally1->posZ = (float)st.range(100, 1000);
    ally1->radius = (float)st.range(10, 100);

    CFortress *ally2 = (CFortress *)st.buf(2, sizeof(CFortress));
    st.fill(ally2, sizeof(CFortress));
    ally2->posX = (float)st.range(100, 1000);
    ally2->posZ = (float)st.range(100, 1000);
    ally2->radius = (float)st.range(10, 100);

    CFortress **allies = (CFortress **)self->apTargetFortList2_1c78;
    self->targetFortCount1d3c = (int32_t)st.range(0, 2);
    allies[0] = (st.range(0, 9) == 0) ? NULL : ally1;
    allies[1] = (st.range(0, 9) == 0) ? NULL : ally2;

    int32_t nMode = (int32_t)st.range(0, 3);
    float fSX = (float)st.range(100, 1000), fSZ = (float)st.range(100, 1000);
    float fEX = (float)st.range(100, 1000), fEZ = (float)st.range(100, 1000);
    float fDistF = (float)st.range(1, 10) * 0.5f;   // fDistFactor (E+0x20)
    float fAngF  = (float)st.range(1, 10) * 0.5f;   // fAngleFactor (E+0x24)
    uint32_t nanArm = st.range(0, 4);               // M144-3 NaN arms (see header)
    if (nanArm != 0) {
        uint32_t nb = 0x7fc00000u; float qnan; memcpy(&qnan, &nb, 4);
        self->targetFortCount1d3c = 1;
        allies[0] = ally1; allies[1] = NULL;
        fAngF = (nanArm == 1) ? qnan : 1000.0f;
        if (nanArm >= 2) fDistF = qnan;
        nMode = (nanArm == 1 || nanArm == 3) ? 2 : 1;
    }
    int res = st.call<Fn>(self, fSX, 0.0f, fSZ, fEX, 0.0f, fEZ, nMode, fDistF, fAngF);
    st.ret(res);
}

// 0x00431710 / 0x00431b30 / 0x00431bb0 / 0x00431be0 / 0x00432870 (P095f/g/h/j
// preps): NOT TESTABLE - live D3D device/viewport/execute-buffer COM pipeline,
// render queue + model instances, the fog object 0x005be600, sound playback,
// Proj_SpawnEffect and Mem_Free teardown, and the live editor layer lists
// (0x004578f0/0x00457930). ASM-CHECKED in full instead (see the fortress.cpp
// comments). Session 102 RE_REPLACE_SIG'd 0x00431710 / 0x00431be0 / 0x00432870
// into fortress.cpp after re-reading each body end-to-end in decomp/strat_all.asm.
//
// I109 M095d chunk (P095k/l/m preps, session 103):
// 0x00432a90 CFortress_UpdateTick and 0x00432d10 CFortress_ProcessControlInputs
// are NOT TESTABLE - the UpdateTick coordinator needs the tick-time globals, the
// live fortress/effect lists, camera/net state and the D3D-heavy 0x00430c40, and
// ProcessControlInputs needs the input mapper (0x004e48e0 is live keyboard/
// joystick state), the script VM, the camera controller 0x005bde80 and the
// obstacle-avoidance / propulsion subsystems. Both were instead ASM-CHECKED in
// full this session (fnctx decomp+asm; deltas vs the preps in RE_NOTES s103).
// 0x00433000 IS self-tested below.

// CFortress_CalculatePropulsionCoefficients (0x00433000, thiscall ECX=thisPtr,
// bare RET; P095m_prep - landed as the reply's naked inline-asm thunk).
// Reads: byte 0x498 crew-efficiency index (clamped to 15, table 0x00546410),
// thrust dwords 0x2ac/0x2b0/0x2bc/0x2c0/0x2c4/0x2c8, mass 0x1c30, scales
// 0x1bf8/0x1bfc; writes 0x254/0x258/0x25c/0x260/0x264/0x268/0x26c/0x270/0x274/
// 0x278/0x27c/0x280/0x284. Positive non-zero thrusts/mass keep the FDIVs finite;
// the 0/1..3 picks drive the two 0x254/0x268 FCOM arms (0x258/0x260 zero-vs-compute
// branches) and the [0x2bc]>0 halving tail; index 0..20 covers the clamp at 15.
RE_SELFTEST(0x00433000, "CFortress_CalculatePropulsionCoefficients", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x1c34);
    st.fill(self, 0x1c34);

    // Crew efficiency index in [0, 20]: tests normal indices 0..15 and clamping to 15.
    self[0x498] = (uint8_t)st.range(0, 20);

    // Set non-zero positive floats to exercise valid physics calculations without divide-by-zero
    *(float *)(self + 0x2ac)  = (float)st.range(1, 1000) * 0.1f;     // turnThrust2ac
    *(float *)(self + 0x1c30) = (float)st.range(1, 500) * 0.05f;     // normMass1c30
    *(float *)(self + 0x2c4)  = (float)st.range(0, 500) * 0.1f;      // boostThrust2c4
    *(float *)(self + 0x2c0)  = (float)st.range(0, 500) * 0.1f;      // brakeThrust2c0
    *(float *)(self + 0x1bf8) = (float)st.range(1, 200) * 0.01f;     // f1bf8 speed scale
    *(float *)(self + 0x1bfc) = (float)st.range(1, 200) * 0.01f;     // f1bfc turn scale

    // Exercise both zero and non-zero branches
    *(float *)(self + 0x2b0) = (st.range(0, 3) == 0) ? 0.0f : (float)st.range(1, 500) * 0.1f;   // passiveTurnThrust2b0
    *(float *)(self + 0x2bc) = (st.range(0, 3) == 0) ? 0.0f : (float)st.range(1, 1000) * 0.1f;  // fwdThrust2bc
    *(float *)(self + 0x2c8) = (st.range(0, 3) == 0) ? 0.0f : (float)st.range(1, 500) * 0.1f;   // passiveFwdThrust2c8

    st.call<Fn>(self);
}

// I109 M095e chunk (P095n_prep, session 104): BOTH functions self-tested below, and
// their bodies were re-read IN FULL from decomp/strat_all.asm this session anyway
// (45 B / 215 B): 0x00433550's three filter TESTs all read the UNFILTERED EAX (the
// first AND runs into EDX, 0x0043355a-62) - matching the prep structure; the
// 0x00433580 FNSTSW gates are "clamp iff NOT(> 0.0)" for sinking (NaN clamps) and
// "skip iff C0 = <1.0 OR NaN" for spawning. The prep's `<= 0.0f` sinking test was
// fixed to !(fScale > 0.0f) in src/game/fortress.cpp (NaN difference only; every
// finite value matches). component.h layout again (prep's 0x1c38 CFortress copy
// REJECTED; canonical is 0x7788 - fields10/flags/f218/f21c/field1c00).

// CFortress_RefreshActiveStateFlags (0x00433550, thiscall ECX=this, bare RET).
// flags10 fully random from st.fill: ~50% bit0 clear (mask1 arm), ~50% bit 0x1000
// (mask3 arm), ~75% AL&6 (mask2 arm) and the combination cases (bit0 clear AND
// bit 0x12 set) pin the "tests see the unfiltered byte" structure.
RE_SELFTEST(0x00433550, "CFortress_RefreshActiveStateFlags", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    st.call<Fn>(self);
}

// CFortress_UpdateSpawnAndSinkScale (0x00433580, thiscall ECX=this, bare RET).
// Six modes: early return, sinking clamp/no-clamp, spawning clamp/no-clamp, neither.
// f218/f21c are set to plain k/100 floats so the x87 store-vs-compare rounding can
// not straddle a gate; the sinking clamp additionally exercises the RefreshActive-
// StateFlags filter tail on the RANDOM flags10 left by st.fill (its bit 0 and
// bit 0x1000 arms), the spawning one the field1c00 store too.
RE_SELFTEST(0x00433580, "CFortress_UpdateSpawnAndSinkScale", 500)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));

    uint32_t mode = st.range(0, 5);
    if (mode == 0) {
        // Bit 0 clear: early return without changes
        self->flags &= ~0x1u;
    } else if (mode == 1) {
        // Sinking (bit 1 set) with scale <= 0.0 clamp
        self->flags |= 0x3u;
        self->f218 = (float)st.range(0, 100) / 100.0f;
        self->f21c = self->f218 + (float)st.range(0, 50) / 100.0f;
    } else if (mode == 2) {
        // Sinking (bit 1 set) without clamp (scale > 0.0f)
        self->flags |= 0x3u;
        self->f218 = (float)st.range(50, 100) / 100.0f;
        self->f21c = (float)st.range(1, 40) / 100.0f;
    } else if (mode == 3) {
        // Spawning (bit 2 set) with scale >= 1.0 clamp
        self->flags = (self->flags & ~0x2u) | 0x5u;
        self->f218 = (float)st.range(50, 100) / 100.0f;
        self->f21c = (float)st.range(50, 100) / 100.0f;
    } else if (mode == 4) {
        // Spawning (bit 2 set) without clamp (scale < 1.0f)
        self->flags = (self->flags & ~0x2u) | 0x5u;
        self->f218 = (float)st.range(0, 40) / 100.0f;
        self->f21c = (float)st.range(0, 40) / 100.0f;
    } else {
        // Neither sinking nor spawning (bits 1 and 2 clear)
        self->flags = (self->flags & ~0x6u) | 0x1u;
    }

    st.call<Fn>(self);
}

// ---- I110 chunk 1 (session 106, P096d/P096e) ----
// CFortress_IsHexOccupied (0x00434e40, thiscall ECX=this, stack pHex, RET 4):
// in-bounds 0..31 on both axes + hexFlags(+0x5784) bit 0x10000.
RE_SELFTEST(0x00434e40, "CFortress_IsHexOccupied", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *);
    CFortress *this_ = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(this_, sizeof(CFortress));
    int32_t *pHex = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    if (st.range(0, 3) == 0) {
        pHex[0] = (int32_t)st.rand();   // wild values (incl. negatives as int32)
        pHex[1] = (int32_t)st.rand();
    } else {
        pHex[0] = (int32_t)st.range(0, 35) - 2;
        pHex[1] = (int32_t)st.range(0, 35) - 2;
    }
    st.ret(st.call<Fn>(this_, pHex));
}

// CDynArray_RemoveAt (0x00435230, fastcall ECX=array EDX=index, plain RET).
// Tail-slot zeroing is gated on bZeroInit (TEST EAX,EAX / JE 0x00435276-7e,
// byte check THIS session); index<0 addresses the last element and index>=
// nCount returns 0 without touching the buffer. The padded 512-byte buffer
// covers the negative-index write below pData (count==0, index=-1) on both sides.
RE_SELFTEST(0x00435230, "CDynArray_RemoveAt", 300)
{
    typedef int (__attribute__((fastcall)) *Fn)(CDynArray *, int32_t);
    CDynArray *arr = (CDynArray *)st.buf(0, sizeof(CDynArray));
    st.fill(arr, sizeof(CDynArray));
    uint8_t *rawBuf = (uint8_t *)st.buf(1, 512);
    st.fill(rawBuf, 512);
    int32_t elemSize = (int32_t)st.range(1, 16);
    int32_t capacity = 256 / elemSize;
    arr->pData = rawBuf + 64;
    arr->nCount = (int32_t)st.range(0, capacity);
    arr->nElemSize = elemSize;
    arr->nCapacity = capacity;
    arr->nGrowBy = 4;
    arr->bZeroInit = (int32_t)st.range(0, 1);
    CDynArray *pTarget = (st.range(0, 9) == 0) ? NULL : arr;
    int32_t index = (int32_t)st.range(0, (uint32_t)arr->nCount + 2u) - 2;
    st.ret(st.call<Fn>(pTarget, index));
}

// CDynArray_GetElementPtr (0x004352b0, fastcall ECX=array EDX=index, plain RET).
// Returns pData + index*nElemSize (ADD EAX,[ECX] = pData deref at 0x004352d4,
// byte check this session). NULL array -> NULL, index<0 -> last element,
// index>=count -> NULL. Only the numeric pointer value is compared.
RE_SELFTEST(0x004352b0, "CDynArray_GetElementPtr", 300)
{
    typedef void *(__attribute__((fastcall)) *Fn)(void *, int32_t);
    CDynArray *arr = (CDynArray *)st.buf(0, sizeof(CDynArray));
    st.fill(arr, sizeof(CDynArray));
    uint8_t *rawBuf = (uint8_t *)st.buf(1, 512);
    st.fill(rawBuf, 512);
    int32_t elemSize = (int32_t)st.range(1, 16);
    int32_t capacity = 256 / elemSize;
    arr->pData = rawBuf + 64;
    arr->nCount = (int32_t)st.range(0, capacity);
    arr->nElemSize = elemSize;
    arr->nCapacity = capacity;
    arr->nGrowBy = 4;
    arr->bZeroInit = (int32_t)st.range(0, 1);
    void *pTarget = (st.range(0, 9) == 0) ? NULL : (void *)arr;
    int32_t index = (int32_t)st.range(0, (uint32_t)arr->nCount + 2u) - 2;
    st.ret((uintptr_t)st.call<Fn>(pTarget, index));
}

// CFortress_StepHexInDirection (0x00434380, thiscall ECX=this (unused), stack
// (nDir, pHex), RET 8): one-step hex move, dirs 0..7 (>=6 = default, no move).
RE_SELFTEST(0x00434380, "CFortress_StepHexInDirection", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, uint32_t, int32_t *);
    CFortress *self = (CFortress *)st.buf(0, 4);   // ECX never dereferenced
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    st.fill(coord, 2 * sizeof(int32_t));
    uint32_t dir = st.range(0, 7);
    st.call<Fn>(self, dir, coord);
}

// CFortress_ValidateHexAction (0x00434660, thiscall ECX=this, stack
// (pHex, 5 x int), RET 0x18) - P096c prep test adapted to component.h names.
// The still-original callees (SimulateHexBuildTotalCost 0x00436530,
// CanAffordResourceCost 0x0043aec0) run IDENTICALLY on both sides (no hook in
// the selftest process); pointer fields they might walk are NULLed where the
// prep did, hexFlags4784 cells stay <= 0x3F so the 0x00546358 word table
// (126 B, st_explore.cpp:157) cannot index out of .rdata, and boundaryRadius_c4
// points at a 4-byte st buffer so *(float**)(+0xc4) derefs safely.
RE_SELFTEST(0x00434660, "CFortress_ValidateHexAction", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t,
                                                int32_t, int32_t, int32_t, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));

    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 33) - 1;   // -1..32: bounds, in-grid, centre 16
    coord[1] = (int32_t)st.range(0, 33) - 1;

    float *pRadius = (float *)st.buf(2, sizeof(float));
    *pRadius = (float)st.range(5, 30);
    self->boundaryRadius_c4 = pRadius;

    for (int x = 0; x < 32; ++x) {
        for (int z = 0; z < 32; ++z) {
            self->hexFlags4784[x][z] &= 0x3F;
        }
    }

    if (st.range(0, 3) != 0) {
        self->flags |= 0x400u;                 // exercise the real path
    } else {
        self->flags &= ~0x400u;                // and the +0x14 early exit
    }

    self->coreComponent = NULL;
    self->components3d90 = NULL;
    self->componentCount = 0;
    self->regBlock1b34 = NULL;

    if (st.range(0, 1) == 0 && coord[0] >= 0 && coord[0] < 32 && coord[1] >= 0 && coord[1] < 32) {
        self->hexGrid[coord[0]][coord[1]] = 0; // reach the ratio/cost calculations
    }

    self->f1d68 = (float)st.range(0, 500);
    self->floatstone = (float)st.range(0, 500);
    self->f1d6c = (float)st.range(0, 500);

    // M144-49 NaN-gate arms (rows 1-4 TRUE; .data writes are restored by the
    // runner between the two sides, cf. the M144-4 arm at :1070):
    //  arm 1 = NaN ratio repair leg: divisor g_fHexMaxHPFortified_589954 = 0,
    //    cell hp 0 with bit 0x80000 (fortified divisor), so fRatio = 0/0 is
    //    NaN. 0x00434759 (TEST AH,0x1 = LT-or-NaN) WRITES the NaN cost triplet,
    //    0x0043479a/7ad/c0/d3 keep "passing" through the NaN comparisons and
    //    0x004347e0 returns 7; the old IEEE `fRatio < 1`/`cost <= stock` form
    //    skipped all of it and returned 3 with zero costs.
    //  arm 2 = NaN radius: absent hex, 4784 mask non-zero, radius qNaN ->
    //    0x00434a54 (C0 = LT-or-NaN) returns 2; the old `grid > radius` form
    //    fell through to the stock ladder, trial-marked hexFlags and returned 6.
    int32_t nanArm = (int32_t)st.range(0, 3);
    if (nanArm == 1 || nanArm == 2) {
        coord[0] = 2; coord[1] = 2;
        self->hexGrid[2][2] = 0;
        self->flags |= 0x400u;
        if (nanArm == 1) {
            self->hexFlags[2][2] = 0x10000u | 0x80000u;       // nHp = 0, fortified
            *(uint32_t *)(uintptr_t)0x00589954u = 0u;         // divisor 0 -> NaN ratio
        } else {
            self->hexFlags[2][2] = 0u;                        // absent
            self->hexFlags4784[2][2] = 5u;                    // mask non-zero
            *(uint32_t *)pRadius = 0x7fc00000u;               // qNaN radius
        }
    }

    int32_t p2 = (int32_t)st.range(0, 1);
    int32_t p3 = (int32_t)st.range(0, 1);
    int32_t p4 = (int32_t)st.range(0, 1);
    int32_t p5 = (int32_t)st.range(0, 1);
    int32_t p6 = (int32_t)st.range(0, 1);
    if (nanArm == 1 || nanArm == 2) { p2 = 1; p5 = 0; }
    st.ret(st.call<Fn>(self, coord, p2, p3, p4, p5, p6));
}

// Influence-list structs live in ../game/shared_structs.h (H2 / HC3);
// CDynArray comes from containers.h.

// SInfluenceListNode_FindUnitIndex (0x00435620, thiscall ECX=node, stack pUnit,
// RET 4): linear pEntries scan for entry.pUnit == pUnit, index or -1.
RE_SELFTEST(0x00435620, "SInfluenceListNode_FindUnitIndex", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(SInfluenceListNode *, CFortressComponent *);

    SInfluenceListNode *node = (SInfluenceListNode *)st.buf(0, sizeof(SInfluenceListNode));
    st.fill(node, sizeof(SInfluenceListNode));
    node->pMergedInto = NULL;               // not touched by 0x00435620
    node->bMarkedForDelete = 0;

    CFortressComponent *targetUnit = (CFortressComponent *)st.buf(1, 0x10);
    CFortressComponent *otherUnit = (CFortressComponent *)st.buf(4, 0x10);

    // 0 = NULL pEntries, 1 = empty pEntries (count 0), 2 = target present, 3 = absent
    int mode = (int)st.range(0, 3);
    if (mode == 0) {
        node->pEntries = NULL;
    } else {
        CDynArray *entries = (CDynArray *)st.buf(2, sizeof(CDynArray));
        st.fill(entries, sizeof(CDynArray));
        node->pEntries = entries;

        int maxEntries = 8;
        SInfluenceEntry *data = (SInfluenceEntry *)st.buf(3, maxEntries * sizeof(SInfluenceEntry));
        st.fill(data, maxEntries * sizeof(SInfluenceEntry));

        if (mode == 1) {
            entries->nCount = 0;
            entries->pData = (st.range(0, 1) == 0) ? NULL : data;
        } else {
            int count = (int)st.range(1, maxEntries);
            entries->nCount = count;
            entries->pData = data;
            entries->nElemSize = sizeof(SInfluenceEntry);
            for (int i = 0; i < count; ++i) {
                data[i].pUnit = otherUnit;
                data[i].fValue = (float)st.range(1, 100);
            }
            if (mode == 2) {
                int targetIdx = (int)st.range(0, (uint32_t)(count - 1));
                data[targetIdx].pUnit = targetUnit;
            }
        }
    }
    st.ret(st.call<Fn>(node, targetUnit));
}

// CFortress_UpdateHexAndNeighborsTopology (0x00435660, thiscall ECX=this, stack
// pHex, RET 4): rewrites hexFlags4784(+0x4784) centre + six neighbour cells from
// hexFlags(+0x5784) bit 0x10000; buffer diff only (coord kept in 0..31).
RE_SELFTEST(0x00435660, "CFortress_UpdateHexAndNeighborsTopology", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 31);
    coord[1] = (int32_t)st.range(0, 31);
    st.call<Fn>(self, coord);
}

// CFortress_IsNeighborHexOccupied (0x00435910, thiscall ECX=this, stack
// (pHex, nDir), RET 8): direction step + bounds test + hexFlags(+0x5784) bit
// 0x10000; dir 6/7 exercise the default (no move) branch.
RE_SELFTEST(0x00435910, "CFortress_IsNeighborHexOccupied", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, uint32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 33) - 1;   // -1..32: edges and out-of-bounds
    coord[1] = (int32_t)st.range(0, 33) - 1;
    uint32_t dir = st.range(0, 7);
    st.ret(st.call<Fn>(self, coord, dir));
}

// CFortress_RebuildAllHexNeighborMasks (0x004359c0, thiscall ECX=this, RET 0):
// rewrites all 1024 hexFlags4784(+0x4784) cells from hexFlags(+0x5784); buffer
// diff only.
RE_SELFTEST(0x004359c0, "CFortress_RebuildAllHexNeighborMasks", 50)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    st.call<Fn>(fort);
}

// CFortress_UpdateMaxStructureHeight (0x00435c00, thiscall ECX=this, RET 0):
// maxStructureHeight298(+0x298) = max(first-entry fValue over influence nodes in the
// localizedShields1d88(+0x1d88) slots, hexHeights6784 over existing hexes).
// Nodes/arrays/entries live in st buffers; pData[0] is always readable
// (the original derefs it unguarded once the node is non-NULL).
RE_SELFTEST(0x00435c00, "CFortress_UpdateMaxStructureHeight", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    memset(fort->localizedShields1d88, 0, sizeof(fort->localizedShields1d88));

    SInfluenceListNode *nodes = (SInfluenceListNode *)st.buf(1, 4 * sizeof(SInfluenceListNode));
    st.fill(nodes, 4 * sizeof(SInfluenceListNode));
    CDynArray *arrays = (CDynArray *)st.buf(2, 4 * sizeof(CDynArray));
    st.fill(arrays, 4 * sizeof(CDynArray));
    SInfluenceEntry *entries = (SInfluenceEntry *)st.buf(3, 4 * sizeof(SInfluenceEntry));
    st.fill(entries, 4 * sizeof(SInfluenceEntry));

    // M144-4 arms: 1 in 4 -> qNaN in one influence entry (0x00435c36 FCOMP +
    // 0x00435c3b TEST AH,0x1 = C0 (LT-or-NaN) ASSIGNS the NaN where the old C
    // `<` kept the running max), and 1 in 6 -> qNaN in one hex height (the
    // second gate 0x00435c62 TEST AH,0x41 then SKIPS it: strict ordered).
    uint32_t nb = 0x7fc00000u;
    float qnan;
    memcpy(&qnan, &nb, 4);
    for (int i = 0; i < 4; ++i) {
        nodes[i].pEntries = &arrays[i];
        arrays[i].pData = &entries[i];
        entries[i].fValue = (st.range(0, 3) == 0) ? qnan : (float)st.range(0, 500);
        int r = (int)st.range(0, 31);
        int c = (int)st.range(0, 31);
        fort->localizedShields1d88[r][c] = &nodes[i];
    }
    for (int r = 0; r < 32; ++r) {
        for (int c = 0; c < 32; ++c) {
            fort->hexHeights6784[r][c] = (st.range(0, 5) == 0)
                                       ? qnan : (float)st.range(0, 500);
        }
    }
    st.call<Fn>(fort);
}

// CFortress_GetFloatstonePointValue (0x00435c90, thiscall ECX=this, RET 0,
// value in ST(0)): core component (+0xbc) NULL -> tier-12 value; else
// def->voiceCue48 (+0x48) = tier 8..12 selects the 0x53bdf8.. dword constant,
// anything else 0.0f.
RE_SELFTEST(0x00435c90, "CFortress_GetFloatstonePointValue", 200)
{
    typedef double (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(fort, sizeof(CFortress));
    if (st.range(0, 1) == 0) {
        fort->coreComponent = NULL;
    } else {
        CFortressComponent *comp = (CFortressComponent *)st.buf(1, sizeof(CFortressComponent));
        st.fill(comp, sizeof(CFortressComponent));
        CComponentDef *def = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
        st.fill(def, sizeof(CComponentDef));
        def->voiceCue48 = (int16_t)st.range(5, 15);   // tiers 8..12 + misses
        comp->def = def;
        fort->coreComponent = comp;
    }
    st.ret(st.call<Fn>(fort));
}

// P096i (I110 chunk 3): 0x00435de0 CFortress_DowngradeFloatstone, 0x00435ed0
// CFortress_OnExternalComponentDestroyed, 0x00435f80 CFortress_OnProjectileDestroyed
// and 0x00436050 CFortress_OnOtherFortressDestroyed are NOT TESTABLE: every path
// either performs heap work on live components (dtor/Mem_Free/Mem_Alloc + CompCtor
// at 0x0043f730/0x00523220/0x00523420/0x0043dce0) or walks live component / script-VM
// objects through the notification callees 0x00444dd0/0x00444eb0/0x00445090 and the
// already-rebuilt VM clearers 0x004bac80/0x004bacf0/0x004bad50, all of which
// dereference pointers that an isolated st.buf() buffer cannot provide. They are
// ASM-CHECKED instead (each read in full this session); see RE_NOTES Session 108.

// ---- P096j (I110 chunk 4, last of M096) ----

// CFortress_QueueHexBuildAction (0x00436100, thiscall ECX=this, stack (pHex,
// action), RET 8). Pure field/grid stores: +0x13c/0x140/0x144, field51c /
// dmgFortCount520 decrements and hexFlags AND-clears (all inside the fort buffer).
RE_SELFTEST(0x00436100, "CFortress_QueueHexBuildAction", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 31);
    coord[1] = (int32_t)st.range(0, 31);
    st.call<Fn>(self, coord, (int32_t)st.range(0, 5));
}

// CFortress_QueueUnitRebuildFromBlueprint (0x004361c0, thiscall ECX=this, stack
// (slot), RET 4). Copies queue530 entry slot (64 x 0x58 inside the buffer,
// component.h:704) into the queued-build slots; no pointer chase.
RE_SELFTEST(0x004361c0, "CFortress_QueueUnitRebuildFromBlueprint", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    st.call<Fn>(self, (int32_t)st.range(0, 63));
}

// CFortress_QueueNewUnitBuild (0x00436220, thiscall ECX=this, stack (pHex, dir,
// def), RET 0xC). Pure stores; the def pointer is only parked in buildDef160.
RE_SELFTEST(0x00436220, "CFortress_QueueNewUnitBuild", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t,
                                                 CComponentDef *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 31);
    coord[1] = (int32_t)st.range(0, 31);
    CComponentDef *pDef = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill(pDef, sizeof(CComponentDef));
    st.call<Fn>(self, coord, (int32_t)st.range(0, 5), pDef);
}

// CFortress_CanPlaceUnitFootprint (0x00436260, thiscall ECX=this, stack (pHex,
// dir, def, nNoWaterOk), RET 0x10). The x87 stock comparison chain only diverts to
// CFortress_CanAffordResourceCost 0x0043aec0 when a def cost STRICTLY exceeds its
// stock (00436271-0043629c; RE_NOTES "x87 masks aligned in fortress.cpp"), and the
// st.call ESP-diff check pins that thiscall+3 floats+RET 0xC there (the
// ValidateHexAction precedent at :650); NaN cost/stock pairs are armed below.
// boundaryRadius_c4 (dword@+0xc4) must point at real memory for the dist-vs-radius
// FCOMPP path. Footprint ids keep pFp inside the exe .rdata tables both sides read
// identically (st_world.cpp:974 precedent).
RE_SELFTEST(0x00436260, "CFortress_CanPlaceUnitFootprint", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t,
                                                const CComponentDef *, int32_t);
    uint32_t arm = st.index % 9;            // 0..4 = the old random arms, 5..8 pinned grids
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(2, 28);
    coord[1] = (int32_t)st.range(2, 28);
    CComponentDef *pDef = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill(pDef, sizeof(CComponentDef));
    pDef->footprintIdx34 = (int16_t)st.range(0, 3);
    pDef->cost10 = (float)st.range(0, 50);
    pDef->cost14 = (float)st.range(0, 50);
    pDef->cost18 = (float)st.range(0, 50);
    self->f1d68 = (float)st.range(100, 500);     // stocks beat costs -> no afford call
    self->floatstone = (float)st.range(100, 500); // (0x1d70 stock, f1d68/1d70/1d6c
    self->f1d6c = (float)st.range(100, 500);      //  vs cost10/14/18 per d3dapp:14135)
    // M144-4 arms: every gate is `TEST AH,0x41` + JZ (00436279/89/99), so a NaN
    // cost or stock pair is NOT a shortfall and must not divert to
    // CFortress_CanAffordResourceCost (the old `cost <= stock` chain diverted and
    // returned that callee's answer). 1 in 3 NaN cost10, 1 in 5 NaN f1d6c.
    {
        uint32_t nb = 0x7fc00000u; float qnan; memcpy(&qnan, &nb, 4);
        if (st.range(0, 2) == 0) pDef->cost10 = qnan;
        if (st.range(0, 4) == 0) self->f1d6c = qnan;
        // M144-4 put a real strict shortfall on cost14 (stock + 100) so the divert
        // 0043629e-004362b4 (CALL 0x0043aec0, 004362b2 TEST EAX,EAX / JZ 0x004363dd)
        // ran for the ORDERED reason. M145-4 adds the other two pairs (arm 2 ->
        // cost10 > f1d68, arm 3 -> cost18 > f1d6c): each gate is the first failing
        // one, so all three JZ-to-0043629e arms and the 0043629c JNZ fallthrough
        // now run.
        uint32_t pairArm = arm <= 4 ? st.index % 4 : 9;
        if (pairArm == 1 || arm == 4) {                    // cost14 (as before)
            self->floatstone = (float)st.range(0, 300);
            pDef->cost14 = self->floatstone + 100.0f;
        } else if (pairArm == 2) {
            self->f1d68 = (float)st.range(0, 300);
            pDef->cost10 = self->f1d68 + 100.0f;
        } else if (pairArm == 3) {
            self->f1d6c = (float)st.range(0, 300);
            pDef->cost18 = self->f1d6c + 100.0f;
        }
    }
    float *pRadius = (float *)st.buf(3, sizeof(float));
    *pRadius = (float)st.range(10, 50);
    self->boundaryRadius_c4 = pRadius;

    // M145-4 (the row's second half): the grids are PINNED instead of left to
    // st.fill garbage, so the hex legs of the footprint walk are all reachable:
    //  00436359 TEST byte [EDX],0x40 -> terrain entry: 0043636a TEST 0x10000 /
    //  00436371 TEST 0x800000; non-terrain: 00436386 TEST 0x10000 -> 0043638e MOV
    //  ECX,[EDI+EAX*4+0x2d88] + 00436395 TEST + 00436397 JNZ (the PASS leg needs
    //  hexFlags 0x10000 AND hexGrid == 0: random 32-bit grids are never 0), else
    //  0043639b 0x800000 -> 004363a3 arg4 (nNoWaterOk) -> 004363b1-004363c1
    //  FCOMPP dist-vs-radius on the .data grid 0x005bc4f0.
    // Coords 12..19 with footprint ids 0..7 keep hx/hy inside 0..31 (the ±8 LUT
    // deltas of 0x00575b67/0x00575567), and the costs are ordered so the divert
    // does not interfere with these legs.
    if (arm >= 5) {
        pDef->footprintIdx34 = (int16_t)st.range(0, 7);
        coord[0] = (int32_t)st.range(12, 19);
        coord[1] = (int32_t)st.range(12, 19);
        pDef->cost10 = (float)st.range(0, 50);
        pDef->cost14 = (float)st.range(0, 50);
        pDef->cost18 = (float)st.range(0, 50);
        self->f1d68 = (float)st.range(100, 500);
        self->floatstone = (float)st.range(100, 500);
        self->f1d6c = (float)st.range(100, 500);
        uint32_t *flags = (uint32_t *)&self->hexFlags[0][0];
        int32_t *grid = (int32_t *)&self->hexGrid[0][0];
        for (int i = 0; i < 1024; ++i) {
            flags[i] = (arm == 5 || arm == 6) ? 0x10000u : (arm == 7 ? 0x800000u : 0u);
            if (arm == 6) grid[i] = (int32_t)st.rand();          // non-zero -> 00436397
            else grid[i] = 0;                                    // -> the pass leg
        }
        if (arm == 8) {                                          // FCOMPP legs
            float *distGrid = (float *)(uintptr_t)0x005bc4f0u;   // 32x32 .data
            for (int i = 0; i < 1024; ++i)
                distGrid[i] = (float)(int32_t)st.range(0, 30) - (float)(*pRadius);
        }
    }
    st.ret(st.call<Fn>(self, coord, (int32_t)st.range(0, 5), pDef,
                       (int32_t)(arm == 8 ? 0 : st.range(0, 1))));
}

// CFortress_BuildMissingHexesForUnitFootprint (0x004363f0, thiscall ECX=this,
// stack (pHex, dir, def), RET 0xC). NO bounds gate in the original (00436484-4364a4
// index the grids raw): coords are 8..23 and footprint ids 0..3 so hx/hy stay in
// 0..31 in this test. 3/4 of runs clear BOTH busy gates (dword@byte13c via the
// same cast idiom as the body, and field148) to take the walk; the rest return 8
// at 004363f8. The walk CALLS the just-REPLACED CFortress_QueueHexBuildAction
// 0x00436100 (patched jump -> the same C body on both sides) and reads the real
// .rdata footprint tables.
RE_SELFTEST(0x004363f0, "CFortress_BuildMissingHexesForUnitFootprint", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t,
                                                const CComponentDef *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    if (st.range(0, 3) != 0) {
        *(int32_t *)&self->byte13c = 0;          // dword view (body idiom)
        self->field148 = 0;
    }
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(8, 23);
    coord[1] = (int32_t)st.range(8, 23);
    CComponentDef *pDef = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill(pDef, sizeof(CComponentDef));
    pDef->footprintIdx34 = (int16_t)st.range(0, 3);
    // M144-4 arm: g_fHexMaxHPNormal_589950 (0x00589950, .data, restored between
    // the two sides) = qNaN in 1 in 3 cases -> the HP ratio (004364d0 FILD,
    // 004364d4 FDIV) is NaN and 004364e2 TEST AH,0x1 (C0 = LT-or-NaN) ENTERS the
    // result = 8 + QueueHexBuildAction branch the old `fRatio < 1.0f` skipped;
    // 1 in 6 = 0.0f -> ratio +-Inf (004364e5 JZ skips, both sides).
    if (st.range(0, 2) == 0)      *(uint32_t *)(uintptr_t)0x00589950u = 0x7fc00000u;
    else if (st.range(0, 5) == 0) *(uint32_t *)(uintptr_t)0x00589950u = 0u;
    st.ret(st.call<Fn>(self, coord, (int32_t)st.range(0, 5), pDef));
}

// ---- I111 chunk 1 (P097a) ----
// The hex-cost tables 0x005898f0..0x00589904 are re-randomised per case (the
// runner restores start-up globals between the two sides).

// CFortress_SimulateHexBuildTotalCost (0x00436530, thiscall, RET 0xc) - P097a.
// bBaseCostOnly = st.range(1,3) is never 0, so this test pins the fortify-vs-build
// TRIPLET SELECTION (bit copy of the randomised tables into fActionCost46f4/f8/fc,
// 0043654d-6589) and the return 1; the dry-run loop is not reachable here (needs
// live sub-objects; the original spins on statuses other than 6/8 - the loop was
// separately asm-checked THIS session, see RE_NOTES Session 110).
// 135d (session 351): mode 0 keeps the old base-cost-only arm (random cost-bit
// globals: they pin the bit-copy table selection). mode 1/2 set bBaseCostOnly = 0
// so the dry-run loop (00436644-00436766, frame grids 004365ac-00436619) runs.
// Spin rule from the asm (00436655-0043667a): ONLY status 6 or a failing bridge
// breaks the loop; the fixture forces that through the ORIGINAL
// CFortress_ValidateHexAction 0x00434660 (rebuilt body read THIS session,
// fortress.cpp:5703-5887 - param_5=0 skips the busy gates, the loop call is
// (pHex,1,bFortify,1,0,1)):
//  mode 1 -> status 6: flags |= 0x400 (00434687 gate); hexFlags grid ALL set to
//    0x10000 so every trial-loop neighbour takes the "occupied -> skip" short
//    circuit (the six IsHexOccupied probes never see a hole) => nDir == 6 -> 6;
//    the target cell is 0x00000000 (absent, no 0x800000 refuse bit) and
//    hexFlags4784[target] = 0x3F (nonzero neighbour mask); the dist grid
//    0x005bc4f0 is zero in the image (runtime-init) and boundaryRadius_c4 -> 5.0f;
//    the six cost globals get finite values so "payable from the 100000.0f
//    simulated budget" (0043662d MOV EAX,0x47c35000) holds and
//    CFortress_CanAffordResourceCost stays uncalled.
//  mode 2 -> status 8, bridge returns 0: hz even; target, N=(x,hz-1) and
//    E1=(x-1,hz-1) cleared of 0x10000, everything else occupied: at dir1 the
//    neighbour is E1 and the trial probe mask is s0|s1<<1|s2<<2|s5<<5 = 39 ->
//    topo[39] = 0x0180 (0x100 set -> break; the fallback at dir2 gives mask 30
//    -> topo[30] = 0x0000, bit7 clear -> break; both words read via Ghidra
//    read_memory 0x00546358 THIS session), so nDir=1, param_4=1, param_5=0 -> 8.
//    CFortress_SimulateBridgeHexBuildRecursive 0x00436bb0 then validates its
//    first (occupied) neighbour: hex exists + param_2=1 -> 3 (random hexGrid
//    cell) or 7 (cost triplet zeroed by Validate's own entry) - never 6/8 -
//    and returns 0 (body fortress.cpp:7455+, P097b asm note) -> MOV EBP,1
//    00436671 -> TEST EBP -> tail -> return 0. Never (16,16): that returns 1
//    and would spin (00434684 JNZ).
RE_SELFTEST(0x00436530, "CFortress_SimulateHexBuildTotalCost", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(4, 27);
    coord[1] = (int32_t)st.range(4, 27);

    *(uint32_t *)&g_fFortCapNormal0_5898f0    = st.rand();   // random BIT patterns on purpose:
    *(uint32_t *)&g_fFortCapNormal1_5898f4    = st.rand();   // pins the bit-copy selection
    *(uint32_t *)&g_fFortCapNormal2_5898f8    = st.rand();   // (an sNaN must survive)
    *(uint32_t *)&g_fHexCostFortified0_5898fc = st.rand();
    *(uint32_t *)&g_fHexCostFortified1_589900 = st.rand();
    *(uint32_t *)&g_fHexCostFortified2_589904 = st.rand();

    int32_t bFortify = (int32_t)st.range(0, 2);
    int32_t bBaseCostOnly = (int32_t)st.range(1, 3);

    uint32_t mode = st.range(0, 2);
    if (mode != 0) {
        bBaseCostOnly = 0;
        if (coord[0] == 16 && coord[1] == 16) coord[1] = 15;          // centre -> 1 -> spin
        if (mode == 2) {
            coord[1] &= ~1;                                          // hz even
            if (coord[1] < 5) coord[1] = 6;
        }
        for (int x = 0; x < 32; ++x)
            for (int z = 0; z < 32; ++z)
                self->hexFlags[x][z] |= 0x10000u;                    // all neighbours land
        self->hexFlags[coord[0]][coord[1]] = 0x00000000u;            // target absent
        self->hexFlags4784[coord[0]][coord[1]] = 0x3Fu;              // neighbour mask != 0
        self->flags |= 0x400u;                                       // 00434687 gate
        float *rad = (float *)st.buf(2, 8);
        *rad = 5.0f;                                                 // dist grid is zero
        self->boundaryRadius_c4 = rad;
        *(float *)&g_fFortCapNormal0_5898f0    = 1.0f;               // payable from the
        *(float *)&g_fFortCapNormal1_5898f4    = 2.0f;               // simulated budget
        *(float *)&g_fFortCapNormal2_5898f8    = 3.0f;
        *(float *)&g_fHexCostFortified0_5898fc = 1.0f;
        *(float *)&g_fHexCostFortified1_589900 = 2.0f;
        *(float *)&g_fHexCostFortified2_589904 = 3.0f;
        if (mode == 2) {
            // 0x800000 (crater/refuse bit) on BOTH holes: the bridge's own
            // ValidateHexAction on an empty neighbour then returns 2, and
            // SimulateBridgeHexBuildRecursive 0x00436bb0 returns 0 at once (any
            // status != 6/8 -> 0, P097b asm note fortress.cpp:7455) -> MOV EBP,1.
            // Without the bit the bridge dry-BUILDS rings and the outer loop at
            // 00436644 re-runs Validate -> 8 forever (NONDET 3 s timeout at
            // hexFlags bit 0x20000, case 5 of the first run THIS session).
            self->hexFlags[coord[0]][coord[1] - 1] =
                (st.rand() & ~0x10000u) | 0x800000u;                 // empty neighbour N
            self->hexFlags[coord[0] - 1][coord[1] - 1] =
                (st.rand() & ~0x10000u) | 0x800000u;                 // E1: dir1 hole, mask 39
        }
    }
    st.ret(st.call<Fn>(self, coord, bFortify, bBaseCostOnly));
}

// CFortress_SimulateUnitPlacementTotalCost (0x00436780, thiscall, RET 0x10) -
// P097a. Takes BOTH bBaseCostOnly paths. All hexFlags(+0x5784) cells get bit
// 0x10000 SET, so pass 1 never finds a missing land hex (no ValidateHexAction /
// SetHexStateSilent / bridge entry) while both footprint passes, the grid
// save/restore, the g_anFootprintHexStatus_5765a4 failure marks (pass 2 fires on
// flag-0x40 records) and the (budget - remaining) + cost10/14/18 x87 tail all run
// against the real .rdata footprint tables (ids 0..7, coords 10..20 keep the walk
// inside the grids). Def costs and the three stocks stay finite.
// M135l (session 513) sim modes (old arm = mode 0). Facts pinned from memory
// reads THIS session: g_acFootprintRotX (0x00575b67) / RotY (0x00575567) are
// ZERO at start-up (every record maps cell -> coord unless an entry is pinned);
// g_pHexDistanceGrid_5bc4f0 is ZERO; the g_fFortCapNormal0 cost triplet at
// 0x005898f0 is ZERO (payable from the 100000.0 sim budget); the 0x00546358
// topology word table is indexed by masks/4784 values kept <= 0x3F. Footprint
// records live at 0x00548678 + 2*k (even = packed byte, odd = flag byte, flag
// 0 terminates); this test pins g_FootprintOffsetTable[7] = 4096.
// rotIdx for packed B with dir 0 = ((B&0xF-8)<<4) + ((B>>4)-8): 0x89 -> 16,
// 0x99 -> 17.
//   mode 1: rec (0x89,0x01) = missing land at A=(16,14), 4784[A]=1,
//     flags |= 0x400, boundaryRadius_c4 = 1e30 -> CFortress_ValidateHexAction
//     (cell,1,0,1,0,1) reaches the six-neighbour trial loop with all neighbours
//     land and RETURNS 6: the deduct chain 0043693e-698c + the CFortress_
//     SetHexStateSilent(cell,2) call (0x0042dd10: ORs 0x10000 + self-tested
//     UpdateHexAndNeighborsTopology). Pass-2 rec (0x99 -> B=(18,13), flag 0x41)
//     has its land bit CLEAR, so 00436a81 JZ skips the fail block; status 8
//     re-loops (00436ad9 JZ 0043684f); iteration 2 takes the 00436906 JNZ (cell
//     A now land) and stays at status 6 -> tail, return 1.
//   mode 2: rec (0x89,0x41) on a LAND cell A: pass 1 skips at 004368f0, pass 2
//     takes the fail block 00436a83-6aaf (bFailed + status[nRec]=2).
//   mode 3: rec (0x89,0x01) missing with hexFlags4784[A] = 0 -> status 8
//     WITHOUT Validate (0043691b JZ); rec (0x99,0x41) on a land B -> the
//     pass-2 fail ends the loop. (Missing cell + 4784 zero + no failing record
//     would re-loop forever in the ORIGINAL too -> never arm that combo.)
//   mode 4: ValidateHexAction RETURNS 8 (bad dir-0 neighbour, break, param_4=1,
//     param_5=0) -> the CMP-8 block 0043698e, the bridge dry-run CALL
//     00436993/0x00436bb0 (original code: walks the same st.buf grids, memory-
//     only, self-test-safe callees) and, if the bridge fails, the fail-store
//     block 004369a8 (bFailed + status[nRec]=2, ends the loop).
// coord y odd + rotY[16] odd also arms the two parity-bump blocks
// 004368da/00436a5a.
RE_SELFTEST(0x00436780, "CFortress_SimulateUnitPlacementTotalCost", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t,
                                                const CComponentDef *, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(10, 20);
    coord[1] = (int32_t)st.range(10, 20);

    CComponentDef *pDef = (CComponentDef *)st.buf(2, sizeof(CComponentDef));
    st.fill(pDef, sizeof(CComponentDef));
    pDef->cost10 = (float)(int32_t)st.range(0, 5000);
    pDef->cost14 = (float)(int32_t)st.range(0, 5000);
    pDef->cost18 = (float)(int32_t)st.range(0, 5000);
    pDef->footprintIdx34 = (int16_t)st.range(0, 7);

    self->f1d68 = (float)(int32_t)st.range(0, 10000);
    self->f1d6c = (float)(int32_t)st.range(0, 10000);
    self->floatstone = (float)(int32_t)st.range(0, 10000);

    int32_t nDir = (int32_t)st.range(0, 5);
    int32_t bBaseCostOnly = (int32_t)st.range(0, 1);

    for (int x = 0; x < 32; ++x)
        for (int z = 0; z < 32; ++z)
            self->hexFlags[x][z] |= 0x10000u;   // no missing-hex branch

    int32_t simMode = (int32_t)st.range(0, 4);
    if (simMode != 0) {
        // coord y = 13 ODD + rotY[16] = 1 ODD -> the parity bump INC EAX runs
        // (pass-1 block 004368da, pass-2 block 00436a5a). rec0 rotIdx 16
        // (packed 0x89) -> A = (12+3+1, 13+1) = (16,14); rec1 rotIdx 17
        // (packed 0x99, rotX[17]=6, rotY[17]=0 -> no bump) -> B = (18,13).
        coord[0] = 12; coord[1] = 13;
        pDef->footprintIdx34 = 7;
        nDir = 0;
        bBaseCostOnly = 0;
        self->flags |= 0x400u;
        float *pRad = (float *)st.buf(3, 4);
        *pRad = 1e30f;
        self->boundaryRadius_c4 = pRad;

        g_FootprintOffsetTable[7] = 4096;
        uint8_t *recBase = (uint8_t *)(uintptr_t)(0x00548678u + 2u * 4096u);
        g_acFootprintRotX[16] = 3;  g_acFootprintRotY[16] = 1;
        g_acFootprintRotX[17] = 6;  g_acFootprintRotY[17] = 0;
        if (simMode == 2) {
            recBase[0] = 0x89; recBase[1] = 0x41;      // one fail-only record on A
            recBase[2] = 0x00; recBase[3] = 0x00;      // terminator
        } else {
            recBase[0] = 0x89; recBase[1] = 0x01;      // required land hex A
            recBase[2] = 0x99; recBase[3] = 0x41;      // "no land" hex B
            recBase[4] = 0x00; recBase[5] = 0x00;      // terminator
        }

        for (int x = 0; x < 32; ++x)
            for (int z = 0; z < 32; ++z) {
                self->hexFlags[x][z] = 0x10000u | (uint32_t)st.range(0, 7);
                self->hexFlags4784[x][z] = (uint32_t)st.range(0, 0x3F);
            }
        if (simMode != 2) {
            self->hexFlags[16][14] = 0;                // A missing (modes 1/3/4)
            self->hexFlags4784[16][14] = 1;            // Validate runs (mode 3 zeroes again)
        }
        if (simMode == 1) {
            self->hexFlags[18][13] = (uint32_t)st.range(0, 7);   // B missing: no fail
        } else if (simMode == 3) {
            self->hexFlags4784[16][14] = 0;            // status 8 without Validate
        } else if (simMode == 4) {
            // ValidateHexAction ABSENT path trial: dir-0 neighbour (15,14) is
            // empty and its own six probes give uMask = 0x01 (only (14,14) is
            // land); the topology word table (Ghidra read_memory 0x00546358:
            // word[1] = 0x02CD) has bit 0x80 CLEAR for mask 1 -> the dir loop
            // BREAKS with nDir < 6; param_4 = 1 and param_5 = 0 skip the sim
            // tail -> RETURN 8 -> 00436993 CALL 0x00436bb0 (bridge dry run on
            // the ORIGINAL, memory-only) and the 004369a8 fail store if it
            // returns 0. B (18,13) stays land -> pass-2 fail ends the pass.
            // the three empty A-neighbours carry 0x800000 (ValidateHexAction
            // ABSENT branch "refuse -> return 2") so every bridge candidate
            // fails and 0x00436bb0 returns 0 -> block 004369a8. The 0x10000
            // bit stays clear everywhere, so A's uMask (=1) is unaffected.
            self->hexFlags[15][14] = 0x800000u;
            self->hexFlags[15][13] = 0x800000u;
            self->hexFlags[15][15] = 0x800000u;
            self->hexFlags[14][13] = 0;
            self->hexFlags[14][15] = 0;
        }
    }

    st.ret(st.call<Fn>(self, coord, nDir, pDef, bBaseCostOnly));
}

// CFortress_SimulateBridgeHexBuildRecursive (0x00436bb0) and
// CFortress_SimulateHoleFillHexBuild (0x00436f80): NOT TESTABLE (P097b STEP 1) -
// they walk live CFortress grids/pointers and call ValidateHexAction,
// SetHexStateSilent, FloodFillHexGrid, StepHexInDirection and IsHexOccupied on
// them; both bodies were instead re-read from the asm in full THIS session
// (per-line citations in the P097b section of fortress.cpp; label asm-checked).

// ---- P097d (I111 chunk 2, session 111) ----
// component.h CFortress layout (hexFlags +0x5784, hexGrid +0x2d88); the prep's
// local CFortress copy REJECTED.

// CFortress_HasAnyOccupiedNeighborHex (0x004378b0, thiscall + pHex, RET 4):
// six neighbours, hexFlags bit 0x10000, flat ((col+d)<<5)+row+d index, no bounds
// check (coords 1..30 keep probes inside the grids on both sides).
RE_SELFTEST(0x004378b0, "CFortress_HasAnyOccupiedNeighborHex", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    if (st.range(0, 1) == 0) {
        for (int i = 0; i < 32; ++i)
            for (int j = 0; j < 32; ++j)
                self->hexFlags[i][j] &= ~0x10000u;              // dense-1 then dense-0
        if (st.range(0, 1) == 0) {
            for (int k = 0; k < 60; ++k)
                self->hexFlags[st.range(0, 31)][st.range(0, 31)] |= 0x10000u;
        }
    }
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(1, 30);
    coord[1] = (int32_t)st.range(1, 30);
    st.ret(st.call<Fn>(self, coord));
}

// CFortress_HasAnyComponentNeighborHex (0x00437950, thiscall + pHex, RET 4):
// 004379b2 TEST [ECX+EAX*4+0x5784],0x10000 / JZ, then 004379bb MOV EDX,[ECX+EAX*4
// +0x2d88] + 004379c2 TEST EDX,EDX / 004379c4 JNZ 0x004379d5 (return 1) - so the
// hexGrid(+0x2d88) dword must be non-null as well as hexFlags bit 0x10000.
// The old random arms (t3_s0384) only gave (bit clear)x(grid any) and (bit set,
// grid != 0): 004379bb-0x004379c4 was never taken with the bit SET. The three M145-4
// arms pin the whole 3x3 neighbourhood of the probe centre instead:
//   arm 2 all six probes bit+grid 0            -> the JZ-after-TEST fallthrough x6
//           (plus a bit+grid set at the CENTRE, which is not one of the six probes:
//            a body that probes the wrong cell returns 1 and fails),
//   arm 3 only probe 0 has a grid entry       -> return 1 on the first probe,
//   arm 4 only probe 5 has a grid entry       -> the walk must reach the sixth probe.
// With coord[1] even the probe order is fixed by the jump table at 0x004379e4 (asm
// THIS session, labels caseD_0..caseD_5): (dx,dz) = (-1,0),(-1,-1),(0,-1),(1,0),
// (0,1),(-1,1); odd z would move three of them, so the arm uses even z only.
RE_SELFTEST(0x00437950, "CFortress_HasAnyComponentNeighborHex", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    uint32_t arm = st.index % 5;
    if (arm <= 1) {
        if (st.range(0, 1) == 0) {
            for (int i = 0; i < 32; ++i)
                for (int j = 0; j < 32; ++j) {
                    self->hexFlags[i][j] &= ~0x10000u;
                    if (st.range(0, 1) == 0) {
                        self->hexGrid[i][j] = 0;
                    }
                }
            if (st.range(0, 1) == 0) {
                for (int k = 0; k < 60; ++k) {
                    int32_t x = (int32_t)st.range(0, 31);
                    int32_t z = (int32_t)st.range(0, 31);
                    self->hexFlags[x][z] |= 0x10000u;
                    self->hexGrid[x][z] = (int32_t)st.rand();
                }
            }
        }
        coord[0] = (int32_t)st.range(1, 30);
        coord[1] = (int32_t)st.range(1, 30);
    } else {
        static const int32_t dxs[6] = { -1, -1, 0, 1, 0, -1 };
        static const int32_t dzs[6] = { 0, -1, -1, 0, 1, 1 };
        int32_t x = (int32_t)st.range(2, 29);
        int32_t z = 2 * (int32_t)st.range(1, 14);         // even -> fixed probe order
        for (int i = 0; i < 32; ++i)
            for (int j = 0; j < 32; ++j) {
                self->hexFlags[i][j] &= ~0x10000u;
                self->hexGrid[i][j] = 0;
            }
        int32_t hit = (arm == 2) ? -1 : (arm == 3 ? 0 : 5);
        for (int k = 0; k < 6; ++k) {
            self->hexFlags[x + dxs[k]][z + dzs[k]] |= 0x10000u;   // bit set on every probe
            if (k == hit)
                self->hexGrid[x + dxs[k]][z + dzs[k]] = (int32_t)0x11223344;
        }
        self->hexFlags[x][z] = 0x10000u;                          // centre: not a probe
        self->hexGrid[x][z] = (int32_t)0x77777777;
        coord[0] = x;
        coord[1] = z;
    }
    st.ret(st.call<Fn>(self, coord));
}

// CFortress_BuildSweptCollisionBox2D (0x00437a00, thiscall + (t, scale, out),
// RET 0xC). Inputs kept finite (integer-scaled) so sqrtf/FastMath_Cos paths run;
// 1-in-4 zero-velocity cases take the heading-perpendicular branch. outBox fully
// written on both sides; the differential compares the whole 0x38 buffer.
RE_SELFTEST(0x00437a00, "CFortress_BuildSweptCollisionBox2D", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, float, float,
                                                 SSweptCollisionBox2D *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    self->posX = (float)(int32_t)st.range(0, 2000) - 1000.0f;
    self->posZ = (float)(int32_t)st.range(0, 2000) - 1000.0f;
    self->heading = (float)(int32_t)st.range(0, 628) * 0.01f;
    self->radius = (float)(int32_t)st.range(10, 200);
    if (st.range(0, 3) == 0) {
        self->velX23c = 0.0f;
        self->velZ240 = 0.0f;
    } else {
        self->velX23c = (float)(int32_t)st.range(0, 200) - 100.0f;
        self->velZ240 = (float)(int32_t)st.range(0, 200) - 100.0f;
    }
    float t = (float)(int32_t)st.range(1, 10) * 0.1f;
    float scale = (float)(int32_t)st.range(5, 20) * 0.1f;
    SSweptCollisionBox2D *outBox =
        (SSweptCollisionBox2D *)st.buf(1, sizeof(SSweptCollisionBox2D));
    st.fill(outBox, sizeof(SSweptCollisionBox2D));
    st.call<Fn>(self, t, scale, outBox);
}

// ---- P097e + P097f (I111 chunk 3, session 112) ----
// The preps invented a "CProjectileHazard" (0x178) and an "SProjectileHazardDef"
// (0x1c); both are repo classes already: the walk is the ACTIVE COMBAT list
// 0x005acc40 = CProjectileOrEffect (component.h, 0x22C) and the "def" is its
// ProjArchetype (projectile.h, 0x9C). The differential below is what pins the
// archetype slots +0x11 / +0x14 / +0x18 (now named there).
// The 0x00589aec.. tuning floats are ZERO in the image (Ghidra read_memory
// 0x00589ab8 s112: runtime-set), so every case writes them itself - the same
// values on both sides - otherwise the distance test would never pass.

static float st_randF(re_st_ctx &st, int32_t lo, int32_t hi)
{
    int32_t v = (int32_t)st.range(0, (uint32_t)(hi - lo)) + lo;
    return (float)v + (float)st.range(0, 99) * 0.01f;    // 2 decimals, always finite
}

// CFortress_CheckProjectileHazardAvoidance (0x00437d00, thiscall +
// (SAngleInterval intervals[32], int32_t nMode), RET 0x8). nMode 1 admits this
// fortress' own projectiles; the wedge carve goes through the un-rebuilt
// AngleIntervalList_SubtractWedge 0x004396c0, which writes the interval array -
// both sides run the SAME original code there, so the 32*0x0C buffer comparison
// checks the wedge arithmetic too.
RE_SELFTEST(0x00437d00, "CFortress_CheckProjectileHazardAvoidance", 200)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, SAngleInterval *, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    CFortress *other = (CFortress *)st.buf(1, sizeof(CFortress));
    CProjectileOrEffect *haz =
        (CProjectileOrEffect *)st.buf(2, 2 * sizeof(CProjectileOrEffect));
    ProjArchetype *arch = (ProjArchetype *)st.buf(3, 2 * sizeof(ProjArchetype));
    SAngleInterval *intervals =
        (SAngleInterval *)st.buf(4, 32 * sizeof(SAngleInterval));
    st.fill(self, sizeof(CFortress));
    st.fill(other, sizeof(CFortress));
    st.fill(haz, 2 * sizeof(CProjectileOrEffect));
    st.fill(arch, 2 * sizeof(ProjArchetype));

    self->posX = st_randF(st, -40, 40);
    self->posZ = st_randF(st, -40, 40);
    self->heading = st_randF(st, -6, 6);
    self->velX23c = st_randF(st, -20, 20);
    self->velZ240 = st_randF(st, -20, 20);
    self->f250 = st_randF(st, -20, 20);
    self->angAccel254 = st_randF(st, 1, 20);
    self->decelRate264 = st_randF(st, 1, 20);
    self->scriptF1ba4 = st_randF(st, 1, 16);      // divisor: never 0
    self->radius = st_randF(st, 1, 20);
    self->isActive = (int32_t)st.range(0, 1);
    self->team = (int32_t)st.range(0, 2);

    other->posX = st_randF(st, -40, 40);
    other->posZ = st_randF(st, -40, 40);
    other->heading = st_randF(st, -6, 6);
    other->radius = st_randF(st, 1, 20);
    other->team = (int32_t)st.range(0, 2);
    other->isActive = (int32_t)st.range(0, 1);

    if (st.range(0, 3) == 0) {
        g_pEntityListHead_574c80 = NULL;                 // no blockage scan at all
    } else {
        self->next = (st.range(0, 1) == 0) ? other : NULL;
        other->next = NULL;
        g_pEntityListHead_574c80 = self;
    }

    uint32_t nHaz = st.range(0, 2);
    if (nHaz == 0) {
        g_pObjListA_5acc40 = NULL;
    } else {
        g_pObjListA_5acc40 = haz;
        for (uint32_t i = 0; i < nHaz; ++i) {
            CProjectileOrEffect *p = &haz[i];
            p->next = (i + 1 < nHaz) ? &haz[i + 1] : NULL;
            p->ownerFort = (st.range(0, 1) == 0) ? NULL : self;
            p->arch = &arch[i];
            p->vel.x = st_randF(st, -30, 30);
            p->vel.z = st_randF(st, -30, 30);
            p->pos.x = st_randF(st, -40, 40);
            p->pos.z = st_randF(st, -40, 40);
            arch[i].avoidFlag11 = (uint8_t)st.range(0, 1);
            arch[i].hazardRadius14 = st_randF(st, 1, 20);
            arch[i].hazardSpeedScale18 = st_randF(st, 1, 16);
        }
    }

    // tuning: half the cases put the distance gate inside the arena (1e4), half
    // make it small so the early-out and the boundary both get hit.
    g_fProjAvoidMaxDistSq_589aec =
        (st.range(0, 1) == 0) ? 10000.0f : st_randF(st, 0, 900);
    g_fProjAvoidDistScale_589af0 = st_randF(st, 1, 4);
    g_fProjAvoidTurnScale_589af4 = st_randF(st, 1, 4);
    g_fProjAvoidDecelScale_589af8 = st_randF(st, 1, 4);
    g_fProjAvoidConeScale_589afc = st_randF(st, 1, 4);
    g_fWedgeAngleA_589b00 = st_randF(st, 0, 3);
    g_fWedgeAngleB_589b04 = st_randF(st, 0, 3);

    st.ret(st.call<Fn>(self, intervals, (int32_t)st.range(0, 2)));
}

// CFortress_CheckFortressAvoidance (0x00438250) is NOT SELF-TESTED (P097f STEP 1,
// confirmed here): its per-node gate reads the live-list fields +0x4700 / +0x14 /
// +0x1b98 / +0x250 and its wedge carve ends in the un-rebuilt 0x004396c0 over the
// interval array. The body was instead ASM-CHECKED IN FULL in session 112 (one
// asm.py dump of 0x00438250..0x004387c9, per-instruction citations in
// src/game/fortress.cpp).

// ---------------------------------------------------------------------------
// CFortress_CheckTerrainAvoidanceAndCollision (0x004387d0, thiscall +
// (SAngleInterval *intervals, int32_t nMode), RET 8) - I111 chunk 4 (P097g).
// SELF-TESTED 200 cases. Fake world: 0/1 chunk array x 1 obstacle x 1 polygon;
// the polygon is an AXIS-ALIGNED RECTANGLE in ring order (convex), so the
// front/back classification of every span edge is single-valued for both sides
// (a self-intersecting quad can classify an edge with both chiralities in one
// run, which then rides on the un-rebuilt 0x004396c0/0x004397f0 keeping state
// between edges - the reason the prep's four free vertices were tightened).
// The obstacle's scratch arrays (pVertCodes +0x44, pCandidateEdges +0x48) and
// the fort fields the body writes (hullActiveEdges/hullEdgeCount, spans at
// +0x45b4, chord at +0x4630, sweptBox2_4684) all live in the compared buffers.
// The tuning floats 0x00589adc/ae4/ae8 are ZERO in the .data image (runtime-set),
// so each case writes them; both sides then read equal values. 0x0053be40 (the
// effRadius subtraction) is a .rdata CONSTANT (Ghidra list_segments: .rdata
// 0x0053b000..0x0053ebff is r--; writing it faults, which is what turned this
// test into "all 200 cases faulted the same way" before) - it is never written,
// both sides read the same image value.
// g_574b48 is randomized so the debug-wireframe draws run half the time (their
// side effect is the shared queue at 0x005b1ab0, written identically by the
// already-rebuilt adders on both sides).

RE_SELFTEST(0x004387d0, "CFortress_CheckTerrainAvoidanceAndCollision", 200)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CFortress *, SAngleInterval *, int32_t);

    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    CDynArray *arr = (CDynArray *)st.buf(1, sizeof(CDynArray));
    CTerrainObstacle **slots = (CTerrainObstacle **)st.buf(2, 2 * sizeof(CTerrainObstacle *));
    CTerrainObstacle *obs = (CTerrainObstacle *)st.buf(3, sizeof(CTerrainObstacle));
    STerrainPolygon *polys = (STerrainPolygon *)st.buf(4, 2 * sizeof(STerrainPolygon));
    Vec3f *verts = (Vec3f *)st.buf(5, 8 * sizeof(Vec3f));
    int32_t *scratch = (int32_t *)st.buf(6, 32 * sizeof(int32_t));
    SAngleInterval *intervals = (SAngleInterval *)st.buf(7, 32 * sizeof(SAngleInterval));

    g_574b48 = (int32_t)st.range(0, 2);
    fort->posX = (float)((int32_t)st.range(0, 200) - 100);
    fort->posZ = (float)((int32_t)st.range(0, 200) - 100);
    fort->f250 = (float)((int32_t)st.range(0, 100) - 50);
    fort->decelRate264 = st.range(0, 3) ? (float)st.range(1, 50) : 0.0f;
    fort->scriptF1ba0 = (float)st.range(1, 20);         // mass scale: never 0
    fort->radius = (float)st.range(5, 40);

    g_fTerrainAvoidRadiusScale_589adc = st_randF(st, 0, 3);
    g_fTerrainBrakingScale_589ae4 = st_randF(st, 1, 8);        // braking scale: never 0
    g_fTerrainSweptBoxWidth_589ae8 = st_randF(st, 1, 30);

    if (st.range(0, 3) == 0) {
        g_TerrainChunkArray_5b7538 = NULL;                // no obstacles at all
    } else {
        float xa = (float)((int32_t)st.range(0, 60) - 40);
        float za = (float)((int32_t)st.range(0, 60) - 40);
        float xb = xa + (float)st.range(5, 60);
        float zb = za + (float)st.range(5, 60);
        verts[0] = { xa, 0.0f, za };
        verts[1] = { xb, 0.0f, za };
        verts[2] = { xb, 0.0f, zb };
        verts[3] = { xa, 0.0f, zb };
        polys[0].pVerts = verts;
        polys[0].nVerts = 4;
        polys[0].unk_08 = 0;
        polys[0].radiusSq = (float)st.range(0, 50000);  // circle gate sometimes blocks
        polys[0].minX = xa;
        polys[0].minZ = za;
        polys[0].maxX = xb;
        polys[0].maxZ = zb;
        polys[0].centerX = (xa + xb) * 0.5f;
        polys[0].centerZ = (za + zb) * 0.5f;
        // M144-48 NaN arm (1 in 4): poly->minX = NaN. At 00438952 the gate is
        // FCOMP + TEST AH,0x1; JNZ-skip, so an unordered compare DROPS the
        // candidate; the pre-fix C form `!(fMaxX < minX)` kept it (and then the
        // 00438999 ixMin FCOMPP picks pBox->fMinX on NaN, which the fixed C does
        // too). The hull/interval buffers are all compared st.buf regions.
        if (st.range(0, 3) == 0) {
            union { uint32_t u; float f; } nb;
            nb.u = 0x7fc00000u;
            polys[0].minX = nb.f;
        }

        obs->pPolygons = polys;
        obs->nPolygons = 1;
        obs->pVertCodes = scratch;
        obs->pCandidateEdges = scratch + 16;

        slots[0] = obs;
        arr->pData = (uint8_t *)slots;
        arr->nCount = 1;
        arr->nElemSize = (int32_t)sizeof(CTerrainObstacle *);
        g_TerrainChunkArray_5b7538 = arr;
    }

    st.ret(st.call<Fn>(fort, intervals, (int32_t)st.rand()));
}

// ---------------------------------------------------------------------------
// CTerrainObstacle_ClipEdgesAgainstSweptBox (0x00438ea0, thiscall +
// (CFortress *pFort, STerrainPolygon *pPoly, SSweptCollisionBox2D *pBox),
// RET 0xC) - I111 chunk 4 (P097h). SELF-TESTED 300 cases.
// The box is the closed rectangle [-10,10]x[-10,10] and the four hull edge
// indices 0..3 are pre-set (ClipQuadEdgesToAABB is NOT part of this body).
// Polygon vertices sit STRICTLY outside the box on one random side with an odd
// offset in [-5,7], so no vertex can sit at a box corner and every candidate
// segment crosses the box boundary 0 or 2 times: the nHits == 1 path never runs.
// There the original would store raw stack-slot dwords (write-cursor/frame
// pointer values) into the chord fields at obstacle +0x58..0x64 and fort
// +0x4630..0x463c - frame-dependent, so the differential cannot cover it
// (comment at the function in fortress.cpp).
RE_SELFTEST(0x00438ea0, "CTerrainObstacle_ClipEdgesAgainstSweptBox", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(
        CTerrainObstacle *, CFortress *, STerrainPolygon *, SSweptCollisionBox2D *);

    CTerrainObstacle *obs = (CTerrainObstacle *)st.buf(0, sizeof(CTerrainObstacle));
    CFortress *fort = (CFortress *)st.buf(1, sizeof(CFortress));
    STerrainPolygon *poly = (STerrainPolygon *)st.buf(2, sizeof(STerrainPolygon));
    SSweptCollisionBox2D *box = (SSweptCollisionBox2D *)st.buf(3, sizeof(SSweptCollisionBox2D));
    int32_t *cand = (int32_t *)st.buf(4, 8 * sizeof(int32_t));
    Vec3f *verts = (Vec3f *)st.buf(5, 8 * sizeof(Vec3f));

    box->afCorners[0][0] = -10.0f; box->afCorners[0][1] = -10.0f;
    box->afCorners[1][0] =  10.0f; box->afCorners[1][1] = -10.0f;
    box->afCorners[2][0] =  10.0f; box->afCorners[2][1] =  10.0f;
    box->afCorners[3][0] = -10.0f; box->afCorners[3][1] =  10.0f;

    fort->hullActiveEdges[0] = 0;
    fort->hullActiveEdges[1] = 1;
    fort->hullActiveEdges[2] = 2;
    fort->hullActiveEdges[3] = 3;
    fort->hullEdgeCount = 4;

    int32_t nVerts = (int32_t)st.range(3, 6);
    poly->pVerts = verts;
    poly->nVerts = nVerts;
    for (int32_t i = 0; i < nVerts; ++i) {
        int32_t side = (int32_t)st.range(0, 3);
        float off = (float)((int32_t)st.range(0, 6) * 2 - 5);   // -5,-3,-1,1,3,5,7
        verts[i].y = 0.0f;
        if (side == 0)      { verts[i].x = -20.0f; verts[i].z = off; }
        else if (side == 1) { verts[i].x =  20.0f; verts[i].z = off; }
        else if (side == 2) { verts[i].x = off;    verts[i].z = -20.0f; }
        else                { verts[i].x = off;    verts[i].z =  20.0f; }
    }

    int32_t nCand = (int32_t)st.range(0, nVerts);
    for (int32_t i = 0; i < nCand; ++i) cand[i] = i;
    obs->pCandidateEdges = cand;
    obs->nCandidateEdges = nCand;

    // M144-24 NaN arm (st.index % 4 == 3), pinned fixture so a FAIL is traceable:
    // v0.x = +FLT_MAX, v1.x = -FLT_MAX make the FSTP'd dPolyX dword -Inf
    // (overflow, x87expr 00439010/00439016 pattern), and v1.z == 10 == the y of
    // box corners 1/2 and the y of corners 0/3 for edge q=3/0 pairs makes that
    // corner's cross product 0*(-Inf) = NaN. Straddle test 1 (00438faa TEST
    // AH,0x41 / 00438fbf + 00438fcc TEST AH,0x1 / 00438fe1 TEST AH,0x41) then
    // ENTERS on the C0 class where the ordered C `<`/`>` skipped -> test 2 is
    // ordered-passing (c3/c4 = -/+6.8e38) and a hit with x = 0*(-Inf) = NaN is
    // recorded through CFortress_RecordImpactedPolygonEdge (only finite poly
    // verts reach its atan2 -> no NormalizeAngle spin). Edge 2 (v2->v3, all
    // finite) contributes two finite hits, so a finite pair drives the chord
    // stores (distSq with NaN never updates bestDistSq) and the nHits == 1
    // frame-address path stays out (st_fortress.cpp:1636-1642).
    if (st.index % 4 == 3) {
        poly->nVerts = 4;
        verts[0].x =  3.40282347e+38f; verts[0].y = 0.0f; verts[0].z = 20.0f;
        verts[1].x = -3.40282347e+38f; verts[1].y = 0.0f; verts[1].z = 10.0f;
        verts[2].x = -20.0f;           verts[2].y = 0.0f; verts[2].z = -5.0f;
        verts[3].x =  20.0f;           verts[3].y = 0.0f; verts[3].z =  5.0f;
        obs->nCandidateEdges = 4;
        for (int32_t i = 0; i < 4; ++i) cand[i] = i;
    }

    st.ret(st.call<Fn>(obs, fort, poly, box));
}

// ===========================================================================
// I111 chunk 5 (s114, P097i + P097j + P097k): the steering consumer 0x00439260,
// the wedge carver 0x004396c0 it and the scans share, the impact-span appender
// 0x004397f0, the AI target query 0x004398c0 and its range/LOS gate 0x00439c50.
// The interval list is always 32 x SAngleInterval (component.h). Tuning slots
// 0x00589ad8/589ae0 and the .rdata sensor table 0x005463d8 are NEVER written -
// both sides read the same image value (the .rdata write rule from s113).
// g_574b48 is randomized in 0x00439260: the arc draws go through the rebuilt
// Wireframe3D_AddPolarArcSector on both sides (s113 precedent, st_wireframe3d.cpp).

// CFortress_ApplyAvoidanceSteeringOverride (0x00439260, thiscall + (intervals,
// bMode), RET 8). Wedge angles/span are arbitrary floats (NormalizeAngleRadians
// is a rebuilt callee); intervals mix active/inactive. bMode random picks the
// threshold slot (both 0.0f in the image).
RE_SELFTEST(0x00439260, "CFortress_ApplyAvoidanceSteeringOverride", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, SAngleInterval *, int32_t);
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    SAngleInterval *iv = (SAngleInterval *)st.buf(1, 32 * sizeof(SAngleInterval));
    st.fill(iv, 32 * sizeof(SAngleInterval));

    g_574b48 = (int32_t)st.range(0, 2);
    fort->posX = st_randF(st, -500, 500);
    fort->posZ = st_randF(st, -500, 500);
    fort->heading = st_randF(st, -6, 6);
    fort->f220 = st_randF(st, -6, 6);
    fort->f250 = st_randF(st, -20, 20);          // sign drives the +pi move heading
    fort->scriptVelCmd2a8 = (int32_t)st.range(0, 3);
    fort->scriptAccelCmd2b4 = (int32_t)st.range(0, 3);
    fort->avoidanceActive1bd8 = (int32_t)st.range(0, 3) - 1;   // -1..1
    fort->field1bdc[0] = st.range(0, 3);
    fort->field1bdc[1] = st.range(0, 3);
    for (int i = 0; i < 32; ++i) {
        iv[i].nActive = (st.range(0, 3) == 0) ? 1 : 0;
        iv[i].fStartAngle = st_randF(st, -6, 6);
        iv[i].fSpanAngle = st_randF(st, 0, 6);
    }
    // M144-4 NaN arms on a fixed case ladder (arm = st.index % 4) so a FAIL names
    // the arm by case index: 0 none, 1 qNaN f250 (00439320 pi-add and the
    // 004395ae/0043964d thrust+turn gates take the C0 side the old C `<` skipped),
    // 2 qNaN in ONE active interval's start (0043940c C0 -> the "< startA" arm; the
    // six minAngleDist FCOM gates 004393aa/6c... enter on NaN), 3 qNaN in its span
    // (endA NaN -> 0043946b TEST AH,0x41 counts it as <= and opens bCurOpen).
    // Arms 1..3 also pin a DETERMINISTIC one-interval fixture (every other slot
    // inactive, the fort fields fixed) and alternate the arc-draw switch
    // g_574b48, so the NaN path is traceable and few globals get written.
    {
        uint32_t nb = 0x7fc00000u; float qnan; memcpy(&qnan, &nb, 4);
        int nArm = st.index % 4;
        if (nArm == 1) {
            fort->f250 = qnan;
            if (st.index % 8 == 1)
                for (int i = 0; i < 32; ++i) iv[i].nActive = 0;   // 00439676/80 (bAnyOpen=0)
        } else if (nArm >= 2) {
            memset(iv, 0, 32 * sizeof(SAngleInterval));
            iv[0].nActive = 1;
            iv[0].fStartAngle = (nArm == 2) ? qnan : 0.5f;
            iv[0].fSpanAngle = (nArm == 3) ? qnan : 1.0f;
            fort->posX = 0.0f;  fort->posZ = 0.0f;
            // Arm 3 keeps moveHeading (0.2) BELOW startA (0.5) so bCurOpen stays 0
            // and the post-loop AngleDelta chain runs with bestTargetAngle = NaN
            // (the dEndWrap update, 0043949b-9b) and f250 = NaN: that is the
            // 004395ae C0 + 004395ba block (thrust 2 on NaN delta while reversing).
            fort->heading = (nArm == 3) ? 0.2f : 1.0f;
            fort->f220 = 0.2f;
            fort->f250 = (nArm == 3) ? qnan : 1.0f;
            fort->scriptVelCmd2a8 = 1;
            fort->scriptAccelCmd2b4 = 1;
            fort->avoidanceActive1bd8 = 0;
            fort->field1bdc[0] = 1;
            fort->field1bdc[1] = 1;
            // The arc-draw switch stays OFF for these arms: with NaN wedge angles
            // the DRAW CALLEE 0x00472ab0 (Wireframe3D_AddPolarArcSector, rebuilt
            // elsewhere, not this row) writes .data differently between its 1998
            // bytes and its C body (observed: 0x005b1ae8 = 9.59 vs 0), which hides
            // this function's own comparison. Every gate M144-4 changed here is
            // draw-independent; -Blocks confirms the reach (session 532).
            g_574b48 = 0;
        }
    }
    st.call<Fn>(fort, iv, (int32_t)st.range(0, 1));
}

// AngleIntervalList_SubtractWedge (0x004396c0, thiscall ECX=fortress - unused by
// the body, RET 0xC). Interval list pre-filled active/inactive (all-empty 1 in 5,
// which takes the 004397c7 wraparound-interval tail); wedge arbitrary. The
// 32-entry list is fully compared after the call, including any split-off tail.
RE_SELFTEST(0x004396c0, "AngleIntervalList_SubtractWedge", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, float, float,
                                                 SAngleInterval *);
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    SAngleInterval *iv = (SAngleInterval *)st.buf(1, 32 * sizeof(SAngleInterval));
    st.fill(iv, 32 * sizeof(SAngleInterval));

    bool allEmpty = (st.range(0, 4) == 0);
    for (int i = 0; i < 32; ++i) {
        iv[i].nActive = (!allEmpty && st.range(0, 2) == 0) ? 1 : 0;
        iv[i].fStartAngle = st_randF(st, -6, 6);
        iv[i].fSpanAngle = st_randF(st, 0, 6);
    }
    st.call<Fn>(fort, st_randF(st, -6, 6), st_randF(st, 0, 6), iv);
}

// CFortress_RecordImpactedPolygonEdge (0x004397f0, thiscall + (pPoly, edgeIdx),
// RET 8). 4 polygons with random nVerts; the span list holds 0..10 records over
// those same pointers (dup pPoly -> first match wins), edgeIdx within the arg
// polygon's nVerts. count can be 10 to probe the append cap (the count slot at
// +0x462c directly follows the 10 records).
RE_SELFTEST(0x004397f0, "CFortress_RecordImpactedPolygonEdge", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, STerrainPolygon *, int32_t);
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    STerrainPolygon *polys = (STerrainPolygon *)st.buf(1, 4 * sizeof(STerrainPolygon));
    st.fill(polys, 4 * sizeof(STerrainPolygon));
    for (int i = 0; i < 4; ++i)
        polys[i].nVerts = (int32_t)st.range(3, 16);

    int32_t count = (int32_t)st.range(0, 11);
    fort->nTerrainImpactSpans = count;
    int32_t initSlots = (count < 10) ? count : 10;
    for (int32_t i = 0; i < initSlots; ++i) {
        STerrainPolygon *p = &polys[st.range(0, 3)];
        fort->terrainImpactSpans[i].pPoly = p;
        fort->terrainImpactSpans[i].nStartEdge =
            (int32_t)st.range(0, (uint32_t)p->nVerts - 1);
        fort->terrainImpactSpans[i].nEndEdge =
            (int32_t)st.range(0, (uint32_t)p->nVerts - 1);
    }
    STerrainPolygon *pArg = &polys[st.range(0, 3)];
    st.call<Fn>(fort, pArg, (int32_t)st.range(0, (uint32_t)pArg->nVerts - 1));
}

// Shared init for the two target-query tests: plausible geometry, sensor profile
// 0..3 into the .rdata weight table (read-only, both sides equal).
static void st_aiFortInit(re_st_ctx &st, CFortress *f)
{
    f->posX = (float)((int32_t)st.range(0, 2000) - 1000);
    f->posZ = (float)((int32_t)st.range(0, 2000) - 1000);
    f->heading = st_randF(st, -6, 6);
    f->team = (int32_t)st.range(0, 2);
    f->flags2e0 = st.range(0, 3);        // detection bits 0x1/0x2 mix
    f->i1bbc = (int32_t)st.range(0, 3);
    f->f1bc0 = (float)st.range(10, 2000);
    f->i1bc8 = 0;                        // LOS off: 0x005b7540 not walked here
    f->scriptAiPoint1be8[0] = st_randF(st, -1000, 1000);
    f->scriptAiPoint1be8[1] = st_randF(st, -100, 100);
    f->scriptAiPoint1be8[2] = st_randF(st, -1000, 1000);
}


// LOS dummies used here too; their definitions are below (the 0x00439c50 test).
static int32_t __attribute__((thiscall)) st_LosSeg_Pass(void *pShape, const void *pStart,
                                                       const void *pEnd, void *pOutHit);
static int32_t __attribute__((thiscall)) st_LosSeg_Hit(void *pShape, const void *pStart,
                                                      const void *pEnd, void *pOutHit);

// CFortress_EvaluateTargetQuery (0x004398c0, thiscall + ctx, RET 4).
// M145-4 arms every part of the review row:
//  * qtype 14..17 (0x00439b56-0x00439bcf) are NOT remapped any more: they call
//    CFortress_FindClosestVisibleResourceDeposit 0x0043a310 with masks
//    0x70000 / 0x10000 / 0x20000 / 0x40000. The deposit fixture is the one that
//    function's own test uses (line 2047: g_pObjListB_5acc08 = linked nodes,
//    next +0x00, def +0x144 with resource bits at def+0x04, world position
//    +0x16c), and forts[0].i1bc8 is forced 0 for those cases so the callee's LOS
//    walk stays off. The winner lands in ctx->pClosestDeposit110 (+0x110, the
//    whole ctx buffer is compared).
//  * g_pObstacleList_5b7540 is a REAL CDynArray of records for the 0x00439c50 /
//    0x00439fc0 legs (1 in 3 cases): fixture of the 0x00439c50 test (line 1889) -
//    stride-4 record pointers, record +0x28 collider (NULL or a shape whose
//    vtable slot +0x18 is st_LosSeg_Pass/Hit), matrix floats +0xb0.. random - with
//    forts[0].i1bc8 = 1 so the walk is entered.
//  * the negative aiTargetType1bc4 arm (M144-4) stays - that part of the row was
//    already closed; cases >= 19 (switch default -> return 0) stay too.
RE_SELFTEST(0x004398c0, "CFortress_EvaluateTargetQuery", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CFortress *, SAITargetQueryContext *);
    CFortress *forts = (CFortress *)st.buf(0, 3 * sizeof(CFortress));
    SAITargetQueryContext *ctx =
        (SAITargetQueryContext *)st.buf(1, sizeof(SAITargetQueryContext));
    CFortress **fortSlots = (CFortress **)st.buf(2, 4 * sizeof(CFortress *));
    uint8_t **structSlots = (uint8_t **)st.buf(3, 4 * sizeof(uint8_t *));
    uint8_t *structs = (uint8_t *)st.buf(4, 2 * 0x24);
    uint8_t *deposits = (uint8_t *)st.buf(5, 3 * 0x178 + 3 * 8);   // nodes, then their defs
    uint8_t *defs = deposits + 3 * 0x178;
    uint8_t *losMem = (uint8_t *)st.buf(6, 0x2C0);  // arr +0, slots +0x10, recs +0x40, shapes +0x240

    for (int i = 0; i < 3; ++i)
        st_aiFortInit(st, &forts[i]);
    forts[0].next = st.range(0, 3) ? &forts[1] : NULL;
    forts[1].next = st.range(0, 3) ? &forts[2] : NULL;
    forts[2].next = NULL;
    g_pEntityListHead_574c80 = st.range(0, 4) ? &forts[0] : NULL;

    for (int i = 0; i < 2; ++i) {
        Vec3f *pPos = (Vec3f *)(structs + i * 0x24 + 0x14);
        pPos->x = st_randF(st, -1000, 1000);
        pPos->y = st_randF(st, -100, 100);
        pPos->z = st_randF(st, -1000, 1000);
    }
    ctx->ppFortressSlots = fortSlots;
    ctx->ppStructureSlots = structSlots;
    for (int i = 0; i < 4; ++i) {
        fortSlots[i] = st.range(0, 2) ? &forts[1 + (int32_t)st.range(0, 1)] : NULL;
        structSlots[i] = st.range(0, 2) ? (structs + st.range(0, 1) * 0x24) : NULL;
    }
    ctx->pPrimaryFortress = st.range(0, 2) ? &forts[1] : NULL;
    ctx->pSecondaryFortress = st.range(0, 2) ? &forts[2] : NULL;
    ctx->pPrimaryStructure = st.range(0, 2) ? structs : NULL;
    ctx->pSecondaryStructure = st.range(0, 2) ? (structs + 0x24) : NULL;

    // deposit list for the qtype 14..17 legs (0x0043a310 walks g_pObjListB_5acc08;
    // same layout as that function's own test at line 2047)
    uint32_t nDep = st.range(0, 3);
    for (uint32_t i = 0; i < nDep; ++i) {
        uint8_t *dep = deposits + i * 0x178;
        *(void **)(dep + 0x00) = (i + 1 < nDep) ? (void *)(deposits + (i + 1) * 0x178) : NULL;
        *(void **)(dep + 0x144) = (void *)(defs + i * 8);
        *(uint32_t *)(defs + i * 8 + 0x04) = st.range(0, 7);   // resource bit mask
        *(float *)(dep + 0x16c) = st_randF(st, -500, 500);
        *(float *)(dep + 0x170) = 0.0f;
        *(float *)(dep + 0x174) = st_randF(st, -500, 500);
    }
    g_pObjListB_5acc08 = (nDep > 0) ? (CProjectileOrEffect *)deposits : NULL;

    uint32_t qtype = st.range(0, 18);                 // 14..17 are REAL arms now
    if (st.range(0, 7) == 7)
        qtype = st.range(19, 30);                     // switch default -> return 0
    forts[0].aiTargetType1bc4 = (int32_t)qtype;
    // M144-4 coverage arm (1 in 4): a NEGATIVE aiTargetType1bc4. The dispatch is
    // 0x004398ce `CMP EAX,0x12` + 0x004398d1 JA (UNSIGNED) -> 0x00439bee return 0,
    // which the C switch default matches; the row asked for the negative arm.
    if (st.range(0, 3) == 0)
        forts[0].aiTargetType1bc4 = -(int32_t)st.range(1, 40);
    // M144-4 arm (1 in 3): a NaN-position target. The list scan keeps the closest
    // passing candidate and the replace test is 00439988 / 00439a08 `TEST AH,0x1`
    // (C0 = LT-or-NaN -> NaN REPLACES the best); the old C `fDist < fBestDist`
    // never replaced.
    if (st.range(0, 2) == 0) {
        uint32_t nb = 0x7fc00000u; float qnan; memcpy(&qnan, &nb, 4);
        forts[1].posX = qnan;
        forts[1].posZ = qnan;
    }

    // g_pObstacleList_5b7540 (0x005b7540) is armed for the 0x00439c50 / 0x00439fc0
    // legs (qtype 0..13 and 18): CDynArray of record pointers, record +0x28 shape
    // with vtable slot +0x18 -> the Pass/Hit dummies, matrix floats +0xb0.. random.
    // i1bc8 = 1 opens the walk (the old body pinned the list NULL on every case).
    int32_t eff = forts[0].aiTargetType1bc4;          // what the switch sees
    if ((eff >= 0 && eff <= 13) || eff == 18) {
        if (st.range(0, 2) == 0) {
            forts[0].i1bc8 = 1;
            CDynArray *arr = (CDynArray *)losMem;
            void **slots = (void **)(losMem + 0x10);
            uint8_t *recs = losMem + 0x40;
            uint8_t *shapes = losMem + 0x240;
            int32_t count = (int32_t)st.range(0, 2);
            arr->pData = slots;
            arr->nCount = count;
            arr->nElemSize = (int32_t)sizeof(void *);
            for (int32_t k = 0; k < count; ++k) {
                uint8_t *node = recs + k * 0x100;
                slots[k] = node;
                if (st.range(0, 3) == 0) {
                    *(void **)(node + 0x28) = NULL;
                } else {
                    uint8_t *shape = shapes + k * 0x40;
                    uint8_t *vtbl = shape + 0x08;
                    *(void **)(shape + 0x00) = vtbl;
                    *(void **)(vtbl + 0x18) = st.range(0, 1) ? (void *)&st_LosSeg_Pass
                                                             : (void *)&st_LosSeg_Hit;
                    *(void **)(node + 0x28) = shape;
                }
                for (int m = 0; m < 15; ++m)
                    *(float *)(node + 0xb0 + m * 4) = st_randF(st, -10, 10);
            }
            g_pObstacleList_5b7540 = arr;
            g_DefaultWeatherCamY_589a84 = st_randF(st, 0, 200);
        } else {
            g_pObstacleList_5b7540 = NULL;
        }
    } else {                                          // 14..17: 0x0043a310 legs
        forts[0].i1bc8 = 0;                           // pure range/weight query
        g_pObstacleList_5b7540 = NULL;
        g_DefaultWeatherCamY_589a84 = 0.0f;
    }

    st.ret(st.call<Fn>(&forts[0], ctx));
}

// CFortress_CheckTargetFortressRangeAndLOS (0x00439c50, thiscall + (pTarget,
// &outDist), RET 8). The obstacle array at 0x005b7540 is a CDynArray of record
// POINTERS (stride 4); each record: +0x28 collider (NULL or a shape whose vtable
// +0x18 is one of the two dummies below - they XOR the transformed endpoints into
// pOutHit so the differential pins the 3x4 matrix transform bit-for-bit), matrix
// floats +0xb0..0xe8 random. self's 0x200000 cloak bit and i1bc8 randomized.
static int32_t __attribute__((thiscall)) st_LosSeg_Pass(void *pShape, const void *pStart,
                                                        const void *pEnd, void *pOutHit)
{
    (void)pShape;
    const uint32_t *s = (const uint32_t *)pStart;
    const uint32_t *e = (const uint32_t *)pEnd;
    uint32_t *o = (uint32_t *)pOutHit;
    o[0] = s[0] ^ e[0];
    o[1] = s[1] ^ e[1];
    o[2] = s[2] ^ e[2];
    return 0;
}

static int32_t __attribute__((thiscall)) st_LosSeg_Hit(void *pShape, const void *pStart,
                                                       const void *pEnd, void *pOutHit)
{
    (void)pShape;
    const uint32_t *s = (const uint32_t *)pStart;
    const uint32_t *e = (const uint32_t *)pEnd;
    uint32_t *o = (uint32_t *)pOutHit;
    o[0] = s[0] ^ e[0];
    o[1] = s[1] ^ e[1];
    o[2] = s[2] ^ e[2];
    return 1;
}

RE_SELFTEST(0x00439c50, "CFortress_CheckTargetFortressRangeAndLOS", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CFortress *, CFortress *, float *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    CFortress *tgt = (CFortress *)st.buf(1, sizeof(CFortress));
    float *pOutDist = (float *)st.buf(2, sizeof(float));
    CDynArray *arr = (CDynArray *)st.buf(3, sizeof(CDynArray));
    void **slots = (void **)st.buf(4, 2 * sizeof(void *));
    uint8_t *nodes = (uint8_t *)st.buf(5, 2 * 0x100);
    uint8_t *shapes = (uint8_t *)st.buf(6, 2 * 0x40);

    st_aiFortInit(st, self);
    st_aiFortInit(st, tgt);
    self->i1bc8 = (int32_t)st.range(0, 1);          // walk the LOS scan half the time
    if (st.range(0, 3) == 0)
        self->flags2e0 |= 0x200000u;                // sensorless: detection gate off
    g_DefaultWeatherCamY_589a84 = st_randF(st, 0, 200); // segment altitude

    uint32_t arrMode = st.range(0, 3);
    if (arrMode == 0) {
        g_pObstacleList_5b7540 = NULL;
    } else {
        int32_t count = (int32_t)(arrMode - 1);     // 0, 1 or 2 records
        arr->pData = slots;
        arr->nCount = count;
        arr->nElemSize = (int32_t)sizeof(void *);
        for (int32_t k = 0; k < count; ++k) {
            uint8_t *node = nodes + k * 0x100;
            slots[k] = node;
            if (st.range(0, 3) == 0) {
                *(void **)(node + 0x28) = NULL;
            } else {
                uint8_t *shape = shapes + k * 0x40;
                uint8_t *vtbl = shape + 0x08;
                *(void **)(shape + 0x00) = vtbl;
                *(void **)(vtbl + 0x18) =
                    (void *)(st.range(0, 1) ? &st_LosSeg_Pass : &st_LosSeg_Hit);
                *(void **)(node + 0x28) = shape;
            }
            for (int m = 0; m < 15; ++m)
                *(float *)(node + 0xb0 + m * 4) = st_randF(st, -10, 10);
        }
        g_pObstacleList_5b7540 = arr;
    }

    st.ret(st.call<Fn>(self, tgt, pOutDist));
}

// ---- I112 chunk 1 (session 115): M098a P098a/P098b self-tests ----

// M135l (session 513): the obstacle-loop arm of 0x00439fc0. The walk ends at
// 0043a2ab MOV EAX,[ECX] / CALL dword [EAX+0x18] with THREE float*-pointer
// args (PUSH EDX/EBX at 0043a194/0043a1a3 plus PUSH EDX at 0043a28c) and NO
// ADD ESP after the CALL -> the slot target is a thiscall callee with RET 0xC,
// exactly like the st_LosSeg_Pass/Hit dummies of the 0x00439c50 test above
// (same selftest process, so the DLL function's address is identical on both
// sides). The RE_NOTES:8548 cap ("no safe constant-return stub exists in the
// image") is obsolete for this reason. The stub returns the int32 at
// shape+0x10, so the fixture picks block (result != 0 -> the walk breaks and
// the function returns 0) or clear (result 0 -> next obstacle).
static int32_t __attribute__((thiscall)) St_LosObstacleHitStub(void *pShape,
                                                               const void *pA,
                                                               const void *pB,
                                                               const void *pC)
{
    (void)pA;
    (void)pB;
    (void)pC;
    return *(const int32_t *)((const uint8_t *)pShape + 0x10);
}

// CFortress_CheckWorldPointRangeAndLOS (0x00439fc0, thiscall + (pWorldPos,
// &outDist), RET 8). The world-position twin of 0x00439c50 above.
// listMode (M135l): 0 = old form, 0x005b7540 NULL (zero obstacles walked);
// 1 = list present, count 0; 2 = one record with +0x28 == 0 (0043a150 JZ);
// 3 = one occluder, stub returns 0 (loop exhausts -> 1); 4 = occluder stub
// returns 1 (break -> 0043a2c1 JNZ -> return 0); 5 = two records: +0x28 NULL
// then blocking. Modes 1..5 force the LOS branch itself: i1bc8 = 1 and
// i1bc0 = 1e30f with the weight triplet pinned to 1.0 (0x005463d8 is .data;
// dist*1 < 1e30 ordered-LESS enters 0043a0e4; the loop's index-guard arms
// 0043a133 (list NULL inside the loop), 0043a13f (index<0) and 0043a2fa
// (index>=count, ESI<EDI by the loop bound) stay dead).
// i1bbc kept 0..3 (the weights table at 0x005463d8 is read-only on both sides
// and the asm has no bound check).
RE_SELFTEST(0x00439fc0, "CFortress_CheckWorldPointRangeAndLOS", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, const float *, float *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x1c00);
    float *pos = (float *)st.buf(1, 3 * sizeof(float));
    float *outDist = (float *)st.buf(2, sizeof(float));

    *(float *)(self + 0x1fc) = st_randF(st, -1000, 1000);
    *(float *)(self + 0x200) = st_randF(st, -1000, 1000);
    *(float *)(self + 0x20c) = st_randF(st, -315, 315) * 0.01f;
    *(int32_t *)(self + 0x1bbc) = (int32_t)st.range(0, 3);
    *(float *)(self + 0x1bc0) = st_randF(st, 10, 1500);
    *(int32_t *)(self + 0x1bc8) = (int32_t)st.range(0, 1);

    pos[0] = st_randF(st, -1000, 1000);
    pos[1] = st_randF(st, -100, 100);
    pos[2] = st_randF(st, -1000, 1000);

    g_DefaultWeatherCamY_589a84 = 10.0f;
    g_pObstacleList_5b7540 = NULL;

    uint32_t listMode = st.range(0, 5);
    if (listMode != 0) {
        *(int32_t *)(self + 0x1bc8) = 1;
        *(float *)(self + 0x1bc0) = 1e30f;
        // pin the fov weight band table (0x005463d8 + 0xc * i1bbc, the three
        // floats at +0/+4/+8) so the product dist*1.0 is strictly LESS than
        // 1e30 and the ordered-greater test at 0043a0db falls through into the
        // walk block 0043a0e4.
        float *w = (float *)(uintptr_t)0x005463d8u;
        for (int k = 0; k < 12; ++k) w[k] = 1.0f;
        // CDynArray view: +0 pData, +4 nCount, +8 nElemSize; entries = ptrs.
        uint8_t *listMem = (uint8_t *)st.buf(3, 0x40);
        uint8_t *recs = (uint8_t *)st.buf(4, 2 * 0x100);   // obstacle records
        uint8_t *occs = (uint8_t *)st.buf(5, 2 * 0x20);    // +0x28 objects
        uint8_t *vts = (uint8_t *)st.buf(6, 2 * 0x20);     // their vtables
        *(uint32_t *)(listMem + 0x00) = (uint32_t)(uintptr_t)(listMem + 0x10);
        *(uint32_t *)(vts + 0x18) = (uint32_t)(uintptr_t)&St_LosObstacleHitStub;
        *(uint32_t *)(vts + 0x20 + 0x18) = (uint32_t)(uintptr_t)&St_LosObstacleHitStub;

        int32_t n = (listMode == 5) ? 2 : ((listMode == 1) ? 0 : 1);
        *(uint32_t *)(listMem + 0x04) = (uint32_t)n;
        *(uint32_t *)(listMem + 0x08) = 4;                 // stride: dword ptrs
        *(uint32_t *)(listMem + 0x10 + 0) = (uint32_t)(uintptr_t)recs;
        *(uint32_t *)(listMem + 0x10 + 4) = (uint32_t)(uintptr_t)(recs + 0x100);

        if (listMode == 5) {
            // first record walks the JZ arm (no +0x28 object), second blocks
            *(uint32_t *)(recs + 0x28) = 0;
            *(uint32_t *)(recs + 0x100 + 0x28) = (uint32_t)(uintptr_t)(occs + 0x20);
            *(uint32_t *)(occs + 0x20 + 0x00) = (uint32_t)(uintptr_t)(vts + 0x20);
            *(uint32_t *)(occs + 0x20 + 0x10) = 1u;
        } else if (listMode == 2) {
            *(uint32_t *)(recs + 0x28) = 0;                // JZ 0043a2b8
            *(uint32_t *)(recs + 0x100 + 0x28) = 0;        // not walked (n=1)
        } else {
            *(uint32_t *)(recs + 0x28) = (uint32_t)(uintptr_t)occs;
            *(uint32_t *)(occs + 0x00) = (uint32_t)(uintptr_t)vts;
            *(uint32_t *)(occs + 0x10) = (listMode == 4) ? 1u : 0u;
            *(uint32_t *)(recs + 0x100 + 0x28) = 0;        // not walked (n=1)
        }
        g_pObstacleList_5b7540 = (CDynArray *)(uintptr_t)listMem;
    }

    st.ret(st.call<Fn>(self, pos, outDist));
}


// CFortress_FindClosestVisibleResourceDeposit (0x0043a310, thiscall +
// (ctx, mask, &outDist), RET 0xc). 0..3 linked deposit nodes (next +0x00, def
// +0x144 with resource flags at +0x04, world position +0x16c): i1bc8=0 and
// 0x005b7540 NULL make every candidate a pure range/weight query. The winner
// lands at ctx+0x110 - the harness compares the whole buffer, so a wrong slot
// or pointer shows as FAIL.
RE_SELFTEST(0x0043a310, "CFortress_FindClosestVisibleResourceDeposit", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, void *, uint32_t, float *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x1c00);
    uint8_t *ctx = (uint8_t *)st.buf(1, 0x114);
    float *outDist = (float *)st.buf(2, sizeof(float));
    uint8_t *deposits = (uint8_t *)st.buf(3, 3 * 0x178);
    uint8_t *defs = (uint8_t *)st.buf(4, 3 * 8);

    *(float *)(self + 0x1fc) = st_randF(st, -500, 500);
    *(float *)(self + 0x200) = st_randF(st, -500, 500);
    *(float *)(self + 0x20c) = st_randF(st, -315, 315) * 0.01f;
    *(int32_t *)(self + 0x1bbc) = (int32_t)st.range(0, 3);
    *(float *)(self + 0x1bc0) = st_randF(st, 50, 1500);
    *(int32_t *)(self + 0x1bc8) = 0;
    g_pObstacleList_5b7540 = NULL;
    g_DefaultWeatherCamY_589a84 = 0.0f;

    uint32_t n = st.range(0, 3);
    for (uint32_t i = 0; i < n; ++i) {
        uint8_t *dep = deposits + i * 0x178;
        *(void **)(dep + 0x00) = (i + 1 < n) ? (deposits + (i + 1) * 0x178) : NULL;
        *(void **)(dep + 0x144) = defs + i * 8;
        *(uint32_t *)(defs + i * 8 + 0x04) = st.range(0, 7);
        *(float *)(dep + 0x16c) = st_randF(st, -500, 500);
        *(float *)(dep + 0x170) = 0.0f;
        *(float *)(dep + 0x174) = st_randF(st, -500, 500);
    }
    g_pObjListB_5acc08 = (n > 0) ? (CProjectileOrEffect *)deposits : NULL;

    st.ret(st.call<Fn>(self, ctx, st.range(0, 7), outDist));
}


// 140z-V5b (session 543): pin timeGetTime to a fixed stamp for the running-clock arm of
// 0x0043a3b0 below. Idiom copied from st_d3dapp.cpp:4682-4706 (which copies
// st_net_transport.cpp:3163-3191): the original reaches the clock through
// `MOV EBP,[0x006007b0] / CALL EBP`, so the exe IAT slot is patched, and this TU's own
// __imp__timeGetTime is patched for safety; both are restored after the call, so no other
// test sees the stub.
extern "C" void *st_f543_imp_timeGetTime asm("__imp__timeGetTime@0");
static uint32_t re_st_f543_fixedTimeGetTime(void) { return 0x11223344u; }
static uint32_t st_f543SavedTimeIat;
static void *st_f543SavedOurIat;
static DWORD st_f543OurIatOldProt;
static void st_f543PinTime(void)
{
    st_f543SavedTimeIat = *(uint32_t *)(uintptr_t)0x006007b0;
    *(uint32_t *)(uintptr_t)0x006007b0 = (uint32_t)(uintptr_t)&re_st_f543_fixedTimeGetTime;
    VirtualProtect(&st_f543_imp_timeGetTime, sizeof st_f543_imp_timeGetTime, PAGE_READWRITE,
                   &st_f543OurIatOldProt);
    st_f543SavedOurIat = st_f543_imp_timeGetTime;
    st_f543_imp_timeGetTime = (void *)&re_st_f543_fixedTimeGetTime;
}
static void st_f543RestoreTime(void)
{
    DWORD tmp;
    *(uint32_t *)(uintptr_t)0x006007b0 = st_f543SavedTimeIat;
    st_f543_imp_timeGetTime = st_f543SavedOurIat;
    VirtualProtect(&st_f543_imp_timeGetTime, sizeof st_f543_imp_timeGetTime,
                   st_f543OurIatOldProt, &tmp);
}

// CFortress_UpdateExposedCoreOverload (0x0043a3b0, thiscall, RET 0). Time comes
// from the paused clock (g_ClockPauseCount_5bd960 = 1 -> now = g_ClockPausedAt_
// 5bd964), so neither side ever does CALL [0x006007b0] (wall clock, cf.
// 0x0042df80 in this file's header). The sound manager is a zeroed 0x4000-byte
// buffer whose channelTable(+0x394) points at itself: 0x005220f0/0x005223c0
// read entry 0/0xD3 soundIdx (0 != -1) then bail on g_SoundSfxVolIdx(0x005ef064)
// == 0 (pinned, like g_SoundEnabled 0x00544eac) before any other access.
// path: 0 = flags10 bit 0x1000 set; 1/2 = now-timer310 <= 8000 ms (alarm <= / >
// 1000 ms); 3/4 = <= 10000 ms (positional alarm <= / > 250 ms); 5 = > 10000 ms
// detonation branch (+0x130 both sides of the +30000 ms rule).
RE_SELFTEST(0x0043a3b0, "CFortress_UpdateExposedCoreOverload", 400)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *core = (uint8_t *)st.buf(1, 0x700);
    uint8_t *snd = (uint8_t *)st.buf(2, 0x4000);

    *(void **)(self + 0xbc) = core;
    *(void **)(snd + 0x394) = snd;
    g_SoundMgr_5b78c8 = (SoundManager *)snd;
    g_SoundSfxVolIdx = 0;
    g_SoundEnabled = 0;
    // 140z-V5b (session 543): the body used to pin g_ClockPauseCount_5bd960 = 1 in every
    // case, so all six `TEST ECX,ECX / JZ -> CALL EBP` (EBP = [0x006007b0] timeGetTime)
    // legs - 0x0043a3df, 0x0043a40e, 0x0043a547, 0x0043a5c7, 0x0043a62a, 0x0043a66b -
    // stayed int3-missed (26 of 35). 1/3 of the cases now run the clock against the
    // pinned fixed stamp (st_f543PinTime above) and set g_ClockBaseTick_5bd968 so that
    // `fixedNow - baseTick` is the same value the paused arm puts in 0x005bd964: the
    // stores of `now` to [self+0x130] and [self+0x314] stay deterministic.
    bool runClock = (st.range(0, 2) == 0);
    g_ClockPauseCount_5bd960 = runClock ? 0 : 1;
    g_DefaultWeatherCamY_589a84 = 100.0f;
    g_nCoreOverloadAlert_5464ac = (int32_t)st.range(0, 10);
    *(int32_t *)(self + 0x170) = (int32_t)st.range(0, 10);

    *(float *)(self + 0x1fc) = st_randF(st, -5000, 5000) * 0.25f;
    *(float *)(self + 0x200) = st_randF(st, -5000, 5000) * 0.25f;
    *(float *)(self + 0x20c) = st_randF(st, -3141, 3141) * 0.001f;
    *(float *)(self + 0x294) = st_randF(st, -1000, 1000) * 0.5f;
    *(float *)(core + 0x000) = st_randF(st, -1000, 1000) * 0.125f;
    *(float *)(core + 0x008) = st_randF(st, -1000, 1000) * 0.125f;
    // M135l (session 513): BL (byte@+0x12d) selects the blocks behind
    // 0043a50b CMP BL,BL. Arm experiment THIS session: forcing self[0x12d] = 7
    // in every path-5 (detonation) case did NOT arm 0043a50f/0043a51a/0043a527
    // (they stay int3-missed) while 0043a537/0043a540/0043a54f/0043a55f stay
    // reached - the byte read at 0043a4ff is always 0 on the executed path.
    // RE_NOTES:8545 "26/35 is the honest ceiling" CONFIRMED; the unexplained
    // asymmetry is filed as FABLE_QUEUE Q74.
    self[0x12d] = (uint8_t)st.range(0, 255);          // ownerId (copied on timeout)

    uint32_t baseStart = st.range(10000, 500000);
    *(uint32_t *)(self + 0x310) = baseStart;          // timer310

    // nowVal is the value the function must read as "now" (0x005bd964 when the clock is
    // paused, fixedNow - 0x005bd968 when it runs); the path gates are the CMP 0x1f40 /
    // 0x2710 pair at 0x0043a3fb / 0x0043a42a.
    uint32_t nowVal = 0;
    uint32_t path = st.range(0, 5);
    if (path == 0) {
        *(uint32_t *)(self + 0x10) |= 0x1000u;
        nowVal = baseStart + st.range(0, 20000);
    } else {
        *(uint32_t *)(self + 0x10) &= ~0x1000u;
        if (path == 1 || path == 2) {                 // <= 8000 ms
            nowVal = baseStart + st.range(0, 8000);
            *(uint32_t *)(self + 0x314) = nowVal
                - (path == 1 ? st.range(0, 1000) : st.range(1001, 5000));
        } else if (path == 3 || path == 4) {          // 8001..10000 ms
            nowVal = baseStart + st.range(8001, 10000);
            *(uint32_t *)(self + 0x314) = nowVal
                - (path == 3 ? st.range(0, 250) : st.range(251, 5000));
        } else {                                      // > 10000 ms
            nowVal = baseStart + st.range(10001, 25000);
            *(uint32_t *)(self + 0x130) = nowVal
                - (st.range(0, 1) ? st.range(30001, 60000) : st.range(0, 30000));
        }
    }

    if (runClock) {
        g_ClockBaseTick_5bd968 = 0x11223344u - nowVal;    // fixed stamp - now
        st_f543PinTime();
    } else {
        g_ClockPausedAt_5bd964 = nowVal;
    }
    st.call<Fn>(self);
    if (runClock) {
        st_f543RestoreTime();
    }
}

// CFortress_CanDowngradeFloatstone (0x0043ad40, thiscall, RET 0). The centre-dist
// grid 0x005bc4f0 and the tier radii at 0x00576850+t*0x268 are .data
// (Ghidra list_segments: .data 0x0053f000..0x005ff56b rw-), so the body writes
// both randomly and every hexFlag/hexGrid cell is randomized -> all four returns
// (3 no-core / 3 tier-8 / 2 flagged-outside-WITH-unit / 1 outside-only / 0 fits)
// are reachable.
RE_SELFTEST(0x0043ad40, "CFortress_CanDowngradeFloatstone", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *core = (uint8_t *)st.buf(1, 0x700);
    float *distGrid = (float *)(uintptr_t)0x005bc4f0u;         // 32x32 floats
    float *radii = (float *)(uintptr_t)0x00576850u;            // stride 0x268/tier

    for (int i = 0; i < 1024; ++i)
        distGrid[i] = st_randF(st, -60, 80);
    for (int t = 0; t <= 8; ++t)
        radii[t * 0x268 / 4] = st_randF(st, -10, 60);

    uint32_t mode = st.range(0, 4);
    if (mode == 0) {
        *(void **)(self + 0xbc) = NULL;
    } else {
        *(void **)(self + 0xbc) = core;
        *(int32_t *)(core + 0x5d4) = (mode == 1) ? 8 : (int32_t)st.range(0, 7);
        if (mode >= 2) {
            uint32_t *hexFlags = (uint32_t *)(self + 0x5784);
            int32_t *hexGrid = (int32_t *)(self + 0x2d88);
            for (int i = 0; i < 1024; ++i) {
                hexFlags[i] = (st.range(0, 3) == 0) ? 0x10000u : 0u;
                hexGrid[i] = (mode == 2 && st.range(0, 15) == 0) ? 1 : 0;
            }
        }
    }

    st.ret(st.call<Fn>(self));
}


// CFortress_CanAffordResourceCost (0x0043aec0, thiscall + (oreCost, floatstoneCost,
// crystalCost) - pairing fixed in s115 per the V098a audit; args 1/2/3 compared
// against stocks +0x1d68/+0x1d70/+0x1d6c in this order; all three drawn from the
// same distribution so the test itself is pairing-agnostic), RET 0xc).
// mode 0: no yard object (converter path); 1: bInGameMode16
// = 0 with the +0x4700/+0x14&0x800000 gate (budget path; gate flags half random);
// 2: bInGameMode16 = 0 gate FAILS -> must return 0; 3: bInGameMode16 != 0.
// Half-step stocks/costs make the x87->int conversions (round vs truncate) and
// the 4:1:9 pool boundary bit-visible.
// M143q-2 (review 1126 blind row): the old draws were UNSIGNED-only in effect
// (stock/cost in [0,250.99], never negative, never equal, never huge), so the
// `stock < cost` deficit arms, the negative-budget clamp and the __ftol
// INVALID edge (the arg2=FLT_MAX counterexample that needed a second fix
// round, RE_NOTES:20565) had no coverage. Signed st_randF draws (explicit
// signed range, no negative st.range literals - M143t style), tie arms that
// force cost == the stock of the compared slot (pins `<` vs `<=` at
// 0x1d68/0x1d70/0x1d6c per the Ghidra pairing), and a 1/8 huge-cost arm
// (3.0e38f, finite; the ftol-invalid path). M145-35 (review 1126 blind row, partly
// stale: the pool draw at line 2364 is ALREADY the signed pattern): the special arm
// now picks {+-3.0e38f, +-Inf, NaN} for a cost and a 1/8 arm replaces one stock with
// NaN/+-Inf, driving the unordered FCOMP branches (TEST AH,0x41 at 0043af09/af37/
// af5f/aff3 - the x87_c0c3 sites M142f fixed) and __ftol's indefinite result (low
// dword 0); both sides run the same FISTT-qword arithmetic, so the arms pair.
RE_SELFTEST(0x0043aec0, "CFortress_CanAffordResourceCost", 500)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, float, float, float);
    uint8_t *self = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *pool = (uint8_t *)st.buf(1, 0x168);

    uint32_t mode = st.range(0, 3);
    if (mode == 0) {
        g_pGameModeState_5b78d0 = NULL;
    } else {
        g_pGameModeState_5b78d0 = pool;
        pool[0x16] = (uint8_t)(mode == 3 ? 1 : 0);
        // signed explicit (a negative-lo literal would reach the uint32
        // parameter as 0xFFFFFF38u)
        *(int32_t *)(pool + 0x164) = (int32_t)st.range(0, 2000) - 200;
    }

    *(int32_t *)(self + 0x4700) = (int32_t)st.range(0, 1);
    *(uint32_t *)(self + 0x14) = st.range(0, 1) ? 0x800000u : 0u;
    *(uint32_t *)(self + 0x2e0) = st.range(0, 1) ? 0x20000u : 0u;

    float s68 = st_randF(st, -60, 260) + (st.range(0, 1) ? 0.5f : 0.0f);
    float s6c = st_randF(st, -60, 260) + (st.range(0, 1) ? 0.5f : 0.0f);
    float s70 = st_randF(st, -60, 260) + (st.range(0, 1) ? 0.5f : 0.0f);
    *(float *)(self + 0x1d68) = s68;
    *(float *)(self + 0x1d6c) = s6c;
    *(float *)(self + 0x1d70) = s70;
    // M145-35: 1/8 cases replace one stock with NaN/+Inf/-Inf (unordered compares at
    // the FCOMP sites and NaN/Inf through the converter FMUL chain 0043af9f-afe7)
    if (st.range(0, 7) == 0u) {
        static const uint32_t SV[3] = { 0x7fc00000u, 0x7f800000u, 0xff800000u };
        static const uint32_t SOFF[3] = { 0x1d68, 0x1d6c, 0x1d70 };
        *(uint32_t *)(self + SOFF[(int)st.range(0, 2)]) = SV[(int)st.range(0, 2)];
    }

    auto cost = [&](uint32_t tieVal, float stock) -> float {
        if (tieVal == 0u) return stock;                       // exact-tie arm
        if (st.range(0, 7) == 0u) {                          // ftol-invalid / unordered arm
            static const float SPV[4] = { 3.0e38f, -3.0e38f,
                                          __builtin_inff(), __builtin_nanf("") };
            return SPV[(int)st.range(0, 3)];
        }
        return st_randF(st, -60, 260) + (st.range(0, 1) ? 0.5f : 0.0f);
    };
    uint32_t tie = st.range(0, 3);      // 3 = no tie this case
    // pairing per the Ghidra body: arg1 vs +0x1d68, arg2 vs +0x1d70, arg3 vs
    // +0x1d6c; call order (fFs, fOre, fCr) keeps the test pairing-agnostic
    float fFs  = cost(tie == 0 ? 0u : 3u, s68);
    float fOre = cost(tie == 1 ? 0u : 3u, s70);
    float fCr  = cost(tie == 2 ? 0u : 3u, s6c);

    st.ret(st.call<Fn>(self, fFs, fOre, fCr));
}

// CFortress_DeductResourceCost (0x0043b010, thiscall + (fOreCost, fFloatstoneCost,
// fCrystalCost) - the 0x0043aec0 pairing above (args vs +0x1d68/+0x1d70/+0x1d6c),
// RET 0xc, P098e s116). mode 0: yard pool present, budget gate pieces
// (bInGameMode16, +0x4700, flags bit 0x800000) randomized AND flags2e0 bit
// 0x20000 half-on - a C converter gate that forgot the pool-NULL test (or the
// budget gate) fails the differential; mode 1: NULL pool + converter; mode 2:
// NULL pool, plain deduction. Half-step stocks/costs land on the 4:1:9 weight
// boundaries, the budget/4 and budget/9 integer splits, ftol round-vs-trunc
// edges, the negative-budget clamp and the converter proportional split
// (including the original's reused ore-cost*[-2.0] slot at 0x0043b383).
// Costs can exceed the pool -> the converter leaves everything unchanged on
// BOTH sides. M144-3: mode 0 additionally pins the pool gate and injects a qNaN
// cost (~1/6 of mode-0 cases): the three budget gates 0x0043b14e/1ae/219 test
// only C0, so NaN must take the short-fall (rem) path; x87_ftol(NaN) = the x87
// indefinite low dword 0 on both sides. The stock-deficit gates (0x0043b0b7 /
// 0x0043b0ef TEST AH,0x41 + JNZ-skip) stay ordered-strict-greater, so NaN skips
// them identically. The converter (mode 1) and plain path stay NaN-free.
RE_SELFTEST(0x0043b010, "CFortress_DeductResourceCost", 500)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, float, float, float);
    uint8_t *self = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *pool = (uint8_t *)st.buf(1, 0x168);

    uint32_t mode = st.range(0, 2);
    uint32_t nanArm = 0;
    if (mode == 0) {
        g_pGameModeState_5b78d0 = pool;
        pool[0x16] = (uint8_t)(st.range(0, 3) == 0 ? 1 : 0);          // bInGameMode16
        *(int32_t *)(pool + 0x164) = (int32_t)st.range(0, 5500) - 500; // resourcePool164
        *(int32_t *)(self + 0x4700) = (int32_t)st.range(0, 2);        // isActive
        *(uint32_t *)(self + 0x14) = st.range(0, 3) ? 0x800000u : 0u; // flags
        *(uint32_t *)(self + 0x2e0) = st.range(0, 1) ? 0x20000u : 0u; // flags2e0
        nanArm = st.range(0, 5);                                      // M144-3 NaN arm
        if (nanArm) {                                                 // pin the pool gate
            pool[0x16] = 0;
            *(int32_t *)(self + 0x4700) = 1;
            *(uint32_t *)(self + 0x14) = 0x800000u;
        }
    } else {
        g_pGameModeState_5b78d0 = NULL;
        *(int32_t *)(self + 0x4700) = 0;
        *(uint32_t *)(self + 0x14) = 0u;
        *(uint32_t *)(self + 0x2e0) = (mode == 1) ? 0x20000u : 0u;
    }

    *(float *)(self + 0x1d68) = (float)(int32_t)st.range(0, 1000) * 0.5f; // ore stock
    *(float *)(self + 0x1d6c) = (float)(int32_t)st.range(0, 1000) * 0.5f; // crystal
    *(float *)(self + 0x1d70) = (float)(int32_t)st.range(0, 1000) * 0.5f; // floatstone

    float fOre = (float)(int32_t)st.range(0, 1200) * 0.25f;
    float fFs  = (float)(int32_t)st.range(0, 1200) * 0.25f;
    float fCr  = (float)(int32_t)st.range(0, 1200) * 0.25f;
    if (nanArm != 0) {                                                // M144-3: TEST AH,0x1 gates take NaN
        uint32_t nb = 0x7fc00000u; float qnan; memcpy(&qnan, &nb, 4);
        if (nanArm == 1) fOre = qnan; else if (nanArm == 2) fFs = qnan; else fCr = qnan;
    }

    st.call<Fn>(self, fOre, fFs, fCr);
}

// CFortress_AddResources (0x0043b430, thiscall + (fOreCost, fFloatstoneCost,
// fCrystalCost), RET 0xc, P098e s116). The gate per the prep's asm reading has
// NO bInGameMode16 test (unlike aec0/b010) - pool[0x16] is randomized here to
// keep that claim pinned: if the original did test it, budget-vs-stock diverges
// and the case FAILS. Budget mode: three ftol(cost*4/1/9) point credits; else
// direct stock adds. Integer-step values -> no NaN, no x87 tie-breakers.
RE_SELFTEST(0x0043b430, "CFortress_AddResources", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, float, float, float);
    uint8_t *self = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *pool = (uint8_t *)st.buf(1, 0x168);

    if (st.range(0, 1)) {
        g_pGameModeState_5b78d0 = pool;
        pool[0x16] = (uint8_t)(st.range(0, 1) ? 1 : 0);                // (see above)
        *(int32_t *)(pool + 0x164) = (int32_t)st.range(0, 11000) - 1000;
        *(int32_t *)(self + 0x4700) = (int32_t)st.range(0, 2);
        *(uint32_t *)(self + 0x14) = st.range(0, 3) ? 0x800000u : 0u;
    } else {
        g_pGameModeState_5b78d0 = NULL;
        *(int32_t *)(self + 0x4700) = (int32_t)st.range(0, 1);
        *(uint32_t *)(self + 0x14) = (uint32_t)st.range(0, 1) ? 0x800000u : 0u;
    }

    *(float *)(self + 0x1d68) = (float)(int32_t)st.range(0, 2000) * 0.25f;
    *(float *)(self + 0x1d6c) = (float)(int32_t)st.range(0, 2000) * 0.25f;
    *(float *)(self + 0x1d70) = (float)(int32_t)st.range(0, 2000) * 0.25f;

    float fOre = (float)(int32_t)st.range(0, 1000) * 0.25f;
    float fFs  = (float)(int32_t)st.range(0, 1000) * 0.25f;
    float fCr  = (float)(int32_t)st.range(0, 1000) * 0.25f;

    st.call<Fn>(self, fOre, fFs, fCr);
}

// ---------------------------------------------------------------------------
// I112 M098b chunk (session 117, preps P098g/P098h/P098i).
// CFortress_NormalizeResourceRatios (0x0043b9e0, thiscall ECX=this, RET 0):
// reads and writes f1d68/f1d6c/floatstone (0x1d68/1d6c/1d70). mode 0 forces the
// zero-total fallback, mode 1 nonneg, mode 2 signed (can still sum to 0).
RE_SELFTEST(0x0043b9e0, "CFortress_NormalizeResourceRatios", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(uint8_t *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x1d74);
    st.fill(self, 0x1d74);

    float *pOre = (float *)(self + 0x1d68);
    float *pCrystal = (float *)(self + 0x1d6c);
    float *pFloatstone = (float *)(self + 0x1d70);

    uint32_t mode = st.range(0, 2);
    if (mode == 0) {
        *pOre = 0.0f;
        *pCrystal = 0.0f;
        *pFloatstone = 0.0f;
    } else if (mode == 1) {
        *pOre = (float)st.range(0, 1000) * 0.25f;
        *pCrystal = (float)st.range(0, 1000) * 0.125f;
        *pFloatstone = (float)st.range(0, 1000) * 0.5f;
    } else {
        *pOre = ((int32_t)st.range(0, 2000) - 1000) * 0.1f;
        *pCrystal = ((int32_t)st.range(0, 2000) - 1000) * 0.1f;
        *pFloatstone = ((int32_t)st.range(0, 2000) - 1000) * 0.1f;
    }

    st.call<Fn>(self);
}

// CFortress_CalculateTotalPointCost (0x0043bc90, thiscall ECX=this, RET 0):
// 0x6784-byte fortress; three components + center floatstone over small def
// records; hexFlags bit 0x80000 grid fully random. The fortified-tile weights
// (globals 0x005898fc..904) are rewritten per case and left at their random
// values - the earlier fortress tests that read them run their own fixtures.
// (D11 s161: the old local #define/#undef pair around this test was removed;
//  the bodies use the globals.h names directly.)

typedef int32_t (__attribute__((thiscall)) *CalcPointCost_t)(uint8_t *);
RE_SELFTEST(0x0043bc90, "CFortress_CalculateTotalPointCost", 200)
{
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    st.fill(fort, 0x6784);

    // slot 1 must cover comp+0x5d4 (i5d4 write below): 4 records of 0x5d8 bytes
    uint8_t *comps = (uint8_t *)st.buf(1, 4 * 0x5d8);
    st.fill(comps, 4 * 0x5d8);

    uint8_t *defs = (uint8_t *)st.buf(2, 4 * 0x268);
    st.fill(defs, 4 * 0x268);

    void **compPtrs = (void **)st.buf(3, 3 * sizeof(void *));

    g_fHexCostFortified0_5898fc = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified1_589900 = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified2_589904 = (float)(int32_t)st.range(0, 500);

    *(float *)(fort + 0x1d68) = (float)(int32_t)st.range(0, 10000);
    *(float *)(fort + 0x1d6c) = (float)(int32_t)st.range(0, 10000);
    *(float *)(fort + 0x1d70) = (float)(int32_t)st.range(0, 10000);
    *(float *)(fort + 0x1d74) = (float)((int32_t)st.range(0, 10) - 1);

    if (st.range(0, 3) != 0) {
        uint8_t *centerComp = comps + 3 * 0x554;
        uint8_t *centerDef = defs + 3 * 0x268;
        *(int16_t *)(centerDef + 0x48) = (int16_t)st.range(0, 15);
        *(int32_t *)(centerComp + 0x5d4) = (int32_t)st.range(0, 15);
        *(void **)(centerComp + 0x54c) = centerDef;
        *(void **)(fort + 0xbc) = centerComp;
    } else {
        *(void **)(fort + 0xbc) = NULL;
    }

    int32_t count = (int32_t)st.range(0, 2);
    *(int32_t *)(fort + 0x3d8c) = count;
    *(void ***)(fort + 0x3d90) = compPtrs;

    for (int32_t i = 0; i < count; ++i) {
        uint8_t *c = comps + i * 0x554;
        uint8_t *d = defs + i * 0x268;
        compPtrs[i] = c;
        *(void **)(c + 0x54c) = d;
        *(int32_t *)(c + 0x444) = (int32_t)st.range(0, 1);
        *(int16_t *)(d + 0x48) = (int16_t)st.range(0, 20);
        *(float *)(d + 0x10) = (float)(int32_t)st.range(0, 5000);
        *(float *)(d + 0x14) = (float)(int32_t)st.range(0, 20000);
        *(float *)(d + 0x18) = (float)(int32_t)st.range(0, 5000);
    }

    st.ret(st.call<CalcPointCost_t>(fort));
}

// CFortress_UpdateDeathSequence (0x0043bf80, thiscall ECX=this, RET 0):
// stage 0 (spin-flag seed bits, timer countdown, transition to stage 1 with
// durations[tier], proj0e4 NULL so no Proj_SpawnEffect), stage 1 non-burst ticks
// ((timer&7)!=0, incl. i1f4 completion when the decrement reaches 0), other
// stage values (immediate RET), and (128-fix-6, session 313) mode 3: the
// (timer&7)==0 BURST branch 0043c17b-0043c309 - rand angle, FastMath_Cos chain,
// SpawnHexSurfaceEffect and the ParticleSpawnBurst arm passing vWorld.y's RAW
// float bits (the regression lock for the float->uint32 truncation fix).
// Crt_Rand 0x005283a0 was the old blocker ("hangs the selftest process",
// st_stats.cpp:833): the game CRT startup never runs, so its _getptd 0x0052bdf0
// finds the TLS index global 0x00570008 = 0xffffffff (Ghidra read_memory THIS
// session), TlsGetValue fails and the crt_calloc fallback on the uninitialised
// SmartHeap hangs. Seeding fixes it: TlsAlloc ONE index per selftest process
// (static, so both sides share it), point that slot at a static 0x74-byte ptd
// in this DLL (never compared - dinput .bss, not the exe image), store the
// index into 0x00570008, and re-seed [ptd+0x14] (rand's only touch, 0x005283a0
// body: seed*214013+2531011, result >>16&0x7fff - Ghidra this session; the
// same [ptd+0x14] layout trace.cpp:118-122 reads) plus the crt_compat mirror
// via crt_srand, so side 0 and side 1 draw the identical stream.
// The spawn chain needs no heap: Proj_LinkActive 0x00467020 / Proj_NetRegister
// 0x00419e70 (Ghidra: writes self+0x214, the rest only if g_NetSession_574644
// != 0 - NULL at startup) touch only the two projectile buffers and the shared
// st.buf list head (activeHead at +0x08, component.h:1755). SoundSetChannelPos
// 0x005223c0 reads the channel-table pointer at mgr+0x394 and the entry word
// before its switch guards, so g_SoundMgr_5b78c8 (0 at startup) points at a
// buffer with a zeroed channel table wired at +0x394 (the st_camera.cpp:288-290
// shape) and g_SoundSfxVolIdx/g_SoundEnabled are pinned 0.
RE_SELFTEST(0x0043bf80, "CFortress_UpdateDeathSequence", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(uint8_t *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x6784);
    st.fill(self, 0x6784);

    // 135d (session 351): modes 4/5 arm the two proj1ac blocks (0043bfe7 JLE fall-
    // through + 0043bff1 destroy/clear, and 0043c001-f7 the anim FILD/FMUL/FSTP at
    // [eff+0xa4]); the mode-0 sub-arm arms the stage0->stage1 spawn tail
    // (0043c3c6-0043c468, Proj_SpawnEffect 0x00466e50 with archetype dword
    // g_DeathExplosionArchetype_5af988 = 0 -> record 0, model struct 0x005bb558 -
    // both read via Ghidra read_memory THIS session: the PROJ_ARCHETYPES image is
    // zero there, st_world note at PROJ_ARCHETYPES in the mode-3 block).
    uint32_t mode = st.range(0, 6);
    if (mode == 0) {
        *(int32_t *)(self + 0x19c) = 0;                        // stage 0
        *(int32_t *)(self + 0x1a0) = (int32_t)st.range(0, 5) - 1;
        *(int32_t *)(self + 0x1a8) = (int32_t)st.range(0, 5);  // durations table index
        *(void **)(self + 0xe4) = NULL;                        // proj0e4 -> no spawn
        if (st.range(0, 1) == 0) {                             // spawn tail arm (135d)
            uint8_t *eff = (uint8_t *)st.buf(7, 0x400);        // zeroed stage0 effect
            uint8_t *mdl = (uint8_t *)st.buf(6, 0x100);        // model block for struct 0
            *(float *)(mdl + 0x0a) = 1.0f;                     // the only read field
            uint8_t *M = (uint8_t *)(uintptr_t)0x005bb558;     // 004599d0 model desc 0
            *(void **)(M + 0x00) = mdl;
            *(uint32_t *)(M + 0x04) = 0;
            *(uint32_t *)(M + 0x08) = 0;
            *(uint32_t *)(M + 0x0c) = 0;
            *(void **)(self + 0xe4) = eff;                     // 0043c3c0 fall-through
            *(int32_t *)(self + 0x1a0) = 1;                    // DEC -> 0 -> transition
        }
    } else if (mode == 1) {
        *(int32_t *)(self + 0x19c) = 1;                        // stage 1, non-burst tick
        int32_t timer = (int32_t)st.range(1, 7) + ((int32_t)st.range(0, 4) - 1) * 8;
        *(int32_t *)(self + 0x1a0) = timer;
    } else if (mode == 2) {
        *(int32_t *)(self + 0x19c) = (int32_t)st.range(2, 10); // no-op stages
    } else {
        // ---- mode 3: stage-1 burst tick (0043bfa0 (timer&7)==0) ----
        static uint32_t s_ptd[0x1D];        // fake _getptd block (0x74 B), CRT never
                                            // reaches its calloc path with TLS seeded
        static int s_tlsIdx = -1;
        if (s_tlsIdx < 0) {
            DWORD i = TlsAlloc();
            s_tlsIdx = (i == TLS_OUT_OF_INDEXES) ? 64 : (int)i;
        }
        *(uint32_t *)(uintptr_t)0x00570008 = (uint32_t)s_tlsIdx;   // exe CRT TLS index
        TlsSetValue((DWORD)s_tlsIdx, &s_ptd[0]);
        s_ptd[0x14 / 4] = st.rand();                               // [ptd+0x14] seed
        crt_srand(s_ptd[0x14 / 4]);                                // crt_compat mirror

        *(int32_t *)(self + 0x19c) = 1;                            // stage 1
        *(int32_t *)(self + 0x1a0) = (mode == 5) ? 8 : 16;         // (t&7)==0; 16>10 destroy, 8 anim
        *(int32_t *)(self + 0x1a8) = (int32_t)st.range(0, 5);      // tier, no clamp (0043bfb3)
        *(void **)(self + 0x1ac) = (mode == 4 || mode == 5)
            ? (void *)st.buf(7, 0x400)                             // projBuf: +0x1c0/+0xa4 fields
            : (void *)NULL;                                        // 0043bfe7 JZ (mode 3)
        *(int32_t *)(self + 0x3d8c) = 0;                           // no components (0043c027)
        // 135d: mode 6 arms the component loop 0043c01d-0043c091 (blocks 0043c02d,
        // 0043c031, the gate block 0043c03e and the loop tail 0043c086) WITHOUT
        // running CFortressComponent_ApplyDamage 0x00442e30: with the tier tables
        // armed (duration 100, max radius 10.0 -> radiusSq ~70 at timer 16) a
        // component at localPos (100,100) fails the 0043c059 FCOMP gate -> JZ
        // 0043c086 -> INC/CMP -> JL back to 0043c031 -> fall to 0043c091 JMP.
        // Tables are .data (0x00546470 int / 0x00546488 float, FILD/FMUL in the asm);
        // 6 entries (0x546488-0x546470 = 0x18).
        if (mode == 6) {
            uint8_t *fx = (uint8_t *)st.buf(7, 0x470);             // comps array + one record
            uint8_t *comp = fx + 16;                               // 0x450 bytes for the record
            st.fill(comp, 0x450);
            *(void **)(fx) = comp;                                 // components3d90[0]
            *(void **)(self + 0x3d90) = fx;
            *(int32_t *)(self + 0x3d8c) = 1;
            *(float *)(comp + 0x00) = 100.0f;                      // localPos.x  (0043c041)
            *(float *)(comp + 0x08) = 100.0f;                      // localPos.z  (0043c03e)
            for (int t = 0; t < 6; ++t) {                          // names are fortress.cpp-
                ((int32_t *)(uintptr_t)0x00546470u)[t] = 100;      // local #defines; raw .data
                ((float *)(uintptr_t)0x00546488u)[t] = 10.0f;      // addresses from 0043bfbf/bfd3
            }
        }
        *(uint32_t *)(self + 0x2e0) &= ~0x40000u;                  // 0043c2ae -> burst arm

        uint8_t *effA = (uint8_t *)st.buf(1, 0x400);   // fort+0xe4 surface effect
        uint8_t *effB = (uint8_t *)st.buf(2, 0x400);   // g_EffectFree spark projectile
        void **head = (void **)st.buf(3, 4);           // shared active-list head
        // SoundSetChannelPos 0x005223c0 (asm this session): after the idx==-1 test it
        // reads the channel-table POINTER at mgr+0x394 and CMPs word [tbl+idx*0x1c]
        // against -1 BEFORE the switch guards - so mgr must be a buffer with a table
        // wired at +0x394 (the st_camera.cpp:288-290 shape); cue 0 (all-zero arch
        // table) lands on chan[0].soundIdx = 0, then g_SoundSfxVolIdx == 0 returns.
        uint8_t *mgr = (uint8_t *)st.buf(4, 0x400);    // fake g_SoundMgr_5b78c8
        uint8_t *chan = (uint8_t *)st.buf(5, 0x800);   // its channel table
        *(void **)(mgr + 0x394) = chan;
        *head = NULL;
        *(void **)(effA + 0x08) = head;                // CProjectileOrEffect.activeHead
        *(void **)(effB + 0x08) = head;
        *(void **)(self + 0xe4) = effA;                // SpawnHexSurfaceEffect local path
        *(uint32_t *)(self + 0x4700) = 1;              // isActive (0046b74e)
        *(float *)(self + 0x294) = 5.5f;               // posY -> vWorld.y raw bits (p2)
        g_EffectFree = (CProjectileOrEffect *)effB;    // ParticleSpawnBurst pool head
        *(void **)(uintptr_t)0x005b78c8 = mgr;         // g_SoundMgr_5b78c8 (no msound.h dep)
        g_SoundEnabled = 0;                            // sound callee guards
        g_SoundSfxVolIdx = 0;

        // Proj_InitFromArchetype (0x00466a90) 00466b47 CALL 0x004599d0 with
        // ECX = 0x005bb558 + (int8)arch[+0x01]*0x20 (model descriptor struct);
        // CEditorModelDescriptor_GetOrLoadModelPtr (0x004599d0, Ghidra this session): if [M+0x0c]==0 it returns M, then
        // 00466b4c MOV EAX,[M+0] and 00466cb7 FLD [[EAX]+0xa] follow the FILE-INITIAL
        // dword at M+0 (garbage pointer) - that faulted all 75 mode-3 cases at
        // 00466cb7 (run 2026-11-16). PROJ_ARCHETYPES (0x005acc70, stride 0x9C) is
        // all-zero at startup (Ghidra read_memory of 79*0x9C=0x005afcd4 and
        // 88*0x9C=0x005b02b0), so arch+0x01/0x41/0x44../0x5c are 0 (no FSTP overrun,
        // all table floats finite) and the model byte names struct 0 only; seed the
        // struct for every archetype index we spawn (79 and 88/89/90) anyway:
        // M+0x00 -> fake model block (only its +0x0a float is ever read:
        // 00466cb7/6ceb/6cf7/6d16/6d35), +0x04/+0x08/+0x0c zero so the
        // FatalErrorBox/LoadUnit arms of CEditorModelDescriptor_GetOrLoadModelPtr stay impossible.
        uint8_t *mdlBlk = (uint8_t *)st.buf(6, 0x100);
        *(float *)(mdlBlk + 0x0a) = 1.0f;
        const int32_t kArchUse[4] = { 0x4f, 0x58, 0x59, 0x5a };
        for (int k = 0; k < 4; k++) {
            const uint8_t *a = (const uint8_t *)(PROJ_ARCHETYPES + kArchUse[k]);
            uint8_t *M = (uint8_t *)(uintptr_t)(0x005bb558 + (int)(int8_t)a[0x01] * 0x20);
            *(void **)(M + 0x00) = mdlBlk;
            *(uint32_t *)(M + 0x04) = 0;
            *(uint32_t *)(M + 0x08) = 0;
            *(uint32_t *)(M + 0x0c) = 0;
        }
    }

    st.call<Fn>(self);
}

// ---------------------------------------------------------------------------
// I112 session 118 chunk (P098j/P098k): 0x0043c480 GetScreenSpaceBoundingRect,
// 0x0043c690 ToggleSelectedComponentsPower, 0x0043c9a0 AddHarvestedResource,
// 0x0043ca70 DamageAttribution_UpdateLastAttacker, 0x0043caf0
// Player_ArePlayersEnemies, 0x0043cb60/0x0043cbb0 alert-timer raisers.
// ---------------------------------------------------------------------------

// CFortress_GetScreenSpaceBoundingRect (0x0043c480, thiscall, RET 0x8)
RE_SELFTEST(0x0043c480, "CFortress_GetScreenSpaceBoundingRect", 200)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(void *, int32_t *, int32_t *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x3de0);
    uint8_t *cam = (uint8_t *)st.buf(1, 0x24);
    int32_t *outRect = (int32_t *)st.buf(2, 4 * sizeof(int32_t));
    int32_t *outSize = (int32_t *)st.buf(3, sizeof(int32_t));

    st.fill(outRect, 4 * sizeof(int32_t));
    st.fill(outSize, sizeof(int32_t));

    *(uint8_t **)(self + 0x18) = cam;                 // hud18
    *(uint32_t *)(cam + 0x20) = (st.range(0, 3) == 0) ? 0u : 2u;  // gate bit 0x2,
                                                                 // upper bytes kept 0

    // identity world/view-projection so both the behind-clip rejection and the
    // pass path occur; the translation column controls the projected depth
    for (int i = 0; i < 16; ++i) {
        ((float *)(self + 0x2c))[i] = (i % 5 == 0) ? 1.0f : 0.0f;   // matrix (+0x2c)
        ((float *)g_ViewProjMatrix)[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    }
    ((float *)(self + 0x2c))[12] = (float)((int32_t)st.range(0, 40) - 20);
    ((float *)(self + 0x2c))[13] = (float)((int32_t)st.range(0, 40) - 20);
    ((float *)(self + 0x2c))[14] = (st.range(0, 4) == 0) ? -50.0f : (float)st.range(20, 200);
    ((float *)(self + 0x2c))[15] = 1.0f;
    ((float *)g_ViewProjMatrix)[11] = 1.0f;
    ((float *)g_ViewProjMatrix)[15] = 10.0f;

    g_ClipLeft_5b6d50 = (int32_t)st.range(0, 100);
    g_ClipRight_5b6d58 = g_ClipLeft_5b6d50 + (int32_t)st.range(100, 640);
    ((int32_t *)g_ViewportB_5b71d8)[0] = g_ClipLeft_5b6d50;   // raw int32 dwords; BOTH sides
    ((int32_t *)g_ViewportB_5b71d8)[1] = 0;                      // read the same bytes, the
    ((int32_t *)g_ViewportB_5b71d8)[2] = g_ClipRight_5b6d58;  // layout need not be known
    ((int32_t *)g_ViewportB_5b71d8)[3] = 480;

    // bounds_3dd0[0..3] = 3dd0/3dd4/3dd8/3ddc
    *(float *)(self + 0x3dd0) = (float)st.range(1, 30);
    *(float *)(self + 0x3dd4) = (float)st.range(1, 30);
    *(float *)(self + 0x3dd8) = -(float)st.range(1, 30);
    *(float *)(self + 0x3ddc) = -(float)st.range(1, 30);

    st.ret(st.call<Fn>(self, outRect, outSize));
}

// CFortress_ToggleSelectedComponentsPower (0x0043c690, thiscall, RET 0)
// Arms ASM READ THIS SESSION (whole body 0043c690-0043c990):
//   scan 1 (0043c6ad) counts selected ([comp+0x15c] & 3).
//   arm 0 (legacy): stateFlags bit 0x4 never set -> only the toggle-ON legs run
//     (scan2 predicate 0043c6f7-0043c73d, OR AL,4 store 0043c7ba-bc).
//   arm 1: every component starts POWERED (bit 0x4 set); the selected half is
//     selected, so scan 2 (0043c725 TEST byte,4 JNZ) counts 0 -> scan 4 runs:
//     selected comps get AND [comp+0x438],~4 (0043c809), unselected powered
//     comps counted (0043c811-0043c81a), [EBP+0x2d0] = count (0043c826), and
//     CMP [EBP+0x2cc] decides (0043c82c) the SoundAccumChannel(0xcf) call at
//     0043c83f (the body forces the compare to differ in half the cases, so
//     BOTH the equal-RET and the CALL leg run).
//   arm 2: nothing selected (sel byte 4) and everything powered -> scan 1 is
//     empty (JZ 0043c84a), the c858 scan counts 0 (powered comps fail the
//     0043c88f / 0043c89a TEST-byte-4 JNZ) -> the c92f pass clears bit 0x4 of
//     EVERY comp (MOV EAX,0xfffffffb at 0043c93b; AND 0043c960) while counting
//     the powered ones (0043c95b-5f), then count>0 -> sound at 0043c97c
//     (this branch never reads +0x2cc, 0043c96d JZ only checks ESI).
// The sound call passes ECX = [0x005b78c8] (0 at startup, Ghidra read) into
// 0x005221c0, which (asm read THIS session, 005221c0-005221d9 + 005221e0)
// computes EAX = [[mgr+0x394] + 0xcf*7*4] and CMP word[EAX],-1 ->
// 0x00522368 = bare POPx5/RET 0xc (Grep THIS session): pin a mock manager
// (mgr+0x394 -> chan) whose channel-0xcf word is 0xFFFF and the call is a
// safe no-op; [0x005ef068] = 0 at startup so the 0x56e988 table read is in
// image. st.buf pins survive because .data is reset before every side.
RE_SELFTEST(0x0043c690, "CFortress_ToggleSelectedComponentsPower", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x3da0);
    uint32_t count = st.range(0, 6);
    void **compPtrs = (void **)st.buf(1, 8 * sizeof(void *));
    uint8_t *comps = (uint8_t *)st.buf(2, 8 * 0x554);
    uint8_t *defs = (uint8_t *)st.buf(3, 8 * 0x4c);
    uint8_t *mgr  = (uint8_t *)st.buf(4, 0x3a0);
    uint8_t *chan = (uint8_t *)st.buf(5, 0x16b0);   // 0xcf*28 = +0x16A4

    st.fill(comps, 8 * 0x554);
    st.fill(defs, 8 * 0x4c);

    int arm = (int)st.range(0, 2);

    *(int32_t *)(self + 0x3d8c) = (int32_t)count;      // componentCount
    *(void **)(self + 0x3d90) = compPtrs;              // components3d90
    *(int32_t *)(self + 0x2d0) = (int32_t)st.range(0, 10);   // dword byte2d0 alias

    if (arm != 0) {                                    // safe SoundAccumChannel
        *(void **)(uintptr_t)0x005b78c8u = mgr;
        *(void **)(mgr + 0x394) = chan;
        *(uint16_t *)(chan + 0x16a4) = 0xffffu;
    }

    int32_t unselectedFlagged = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t *c = comps + i * 0x554;
        uint8_t *d = defs + i * 0x4c;
        compPtrs[i] = c;

        *(void **)(c + 0x54c) = d;                     // def
        *(float *)(d + 0x28) = 100.0f;                 // maxHealth28
        *(float *)(c + 0x550) = (st.range(0, 1) != 0) ? 50.0f : 100.0f; // curHealth550

        *(void **)(c + 0x3f0) = self;                  // fortress
        *(void **)(c + 0x3f4) = (st.range(0, 1) != 0) ? self : (self + 4); // ownerFortress

        uint8_t sel; uint32_t pwr;
        if (arm == 0) {
            sel = (uint8_t)st.range(0, 7);             // legacy: random selection
            pwr = st.rand() & ~4u;                     // never powered at entry
        } else if (arm == 1) {
            sel = (i < (count + 1) / 2) ? 1 : 4;       // selected / unselected halves
            pwr = st.rand() | 4u;                      // ALL powered
        } else {
            sel = 4;                                   // scan 1 empty -> OFF branch
            pwr = st.rand() | 4u;                      // all powered -> c92f clear+count
        }
        c[0x15c] = sel;

        *(uint32_t *)(c + 0x438) = pwr;
        if ((sel & 3u) == 0 && (pwr & 4u) != 0)
            ++unselectedFlagged;
    }
    *(int32_t *)(self + 0x2cc) = unselectedFlagged;    // dword byte2cc alias
    if (arm == 1 && st.range(0, 1))                    // half the cases: differ -> CALL sound
        *(int32_t *)(self + 0x2cc) += (int32_t)st.range(1, 4);

    st.call<Fn>(self);
}

// CFortress_AddHarvestedResource (0x0043c9a0, thiscall, RET 0x8)
RE_SELFTEST(0x0043c9a0, "CFortress_AddHarvestedResource", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, int32_t, float);
    uint8_t *self = (uint8_t *)st.buf(0, 0x1d80);
    st.fill(self, 0x1d80);
    *(float *)(self + 0x1d68) = (float)(int32_t)st.range(0, 10000) * 0.5f;
    *(float *)(self + 0x1d6c) = (float)(int32_t)st.range(0, 10000) * 0.5f;
    *(float *)(self + 0x1d70) = (float)(int32_t)st.range(0, 10000) * 0.5f;

    uint8_t *stats = (uint8_t *)st.buf(1, 0x100);
    st.fill(stats, 0x100);
    uint8_t *players = (uint8_t *)st.buf(2, 16 * 0xb4);
    st.fill(players, 16 * 0xb4);
    *(uint8_t **)(stats + 0x28) = players;             // m_pPlayerStats (stats.cpp:120)
    g_GameStats_5bc4a8 = stats;

    // 1 is a NON-NULL "session live" marker only: the rebuilt stats trio never
    // dereferences [0x00574644] (st_stats.cpp:797 precedent with 0x11110000).
    g_NetSession_574644 = (CNetWorldSyncManager *)(uintptr_t)st.range(0, 1);
    *(int8_t *)(self + 0x12d) = st.range(0, 1) ? (int8_t)st.range(0, 7)
                                               : (int8_t)(0x10 | st.range(0, 7));

    static const int32_t types[4] = { 0x10000, 0x20000, 0x40000, 0x80000 };
    int32_t resType = types[st.range(0, 3)];
    float fAmount = (float)(int32_t)st.range(0, 500);

    st.call<Fn>(self, resType, fAmount);
    g_NetSession_574644 = NULL;                     // leave no stale fixture
}

// DamageAttribution_UpdateLastAttacker (0x0043ca70, fastcall, RET 0x8)
RE_SELFTEST(0x0043ca70, "DamageAttribution_UpdateLastAttacker", 300)
{
    typedef void (__attribute__((fastcall)) *Fn)(int8_t, int8_t *, int8_t, uint32_t *);
    int8_t *pOutAttacker = (int8_t *)st.buf(0, 4);
    uint32_t *pTimestamp = (uint32_t *)st.buf(1, 4);
    *pOutAttacker = (int8_t)st.range(0, 255);
    *pTimestamp = (uint32_t)st.range(0, 100000);

    int8_t ownerIdx = (int8_t)st.range(0, 7);
    int8_t attackerIdx = st.range(0, 1) ? ownerIdx : (int8_t)st.range(0, 7);

    // keep the clock deterministic: pause depth != 0 -> frozen [0x005bd964],
    // neither side ever does CALL [0x006007b0]
    g_ClockPauseCount_5bd960 = (int32_t)st.range(1, 5);
    g_ClockPausedAt_5bd964 = (uint32_t)st.range(0, 150000);

    st.call<Fn>(ownerIdx, pOutAttacker, attackerIdx, pTimestamp);
}

// Player_ArePlayersEnemies (0x0043caf0, fastcall, RET 0)
RE_SELFTEST(0x0043caf0, "Player_ArePlayersEnemies", 300)
{
    typedef uint32_t (__attribute__((fastcall)) *Fn)(uint8_t, uint8_t);
    uint8_t *stats = (uint8_t *)st.buf(0, 0x40);
    st.fill(stats, 0x40);
    uint8_t *players = (uint8_t *)st.buf(1, 16 * 0xb4);
    st.fill(players, 16 * 0xb4);
    for (int i = 0; i < 16; ++i)
        players[i * 0xb4 + 0x55] = (uint8_t)st.range(0, 3);   // PlayerStats::m_teamId
    *(uint8_t **)(stats + 0x28) = players;
    g_GameStats_5bc4a8 = stats;

    uint32_t modeA = st.range(0, 2);
    uint8_t playerA = (modeA == 0) ? 0xffu : (modeA == 1) ? (uint8_t)(0x10u | st.range(0, 3))
                                                          : (uint8_t)st.range(0, 15);
    uint32_t modeB = st.range(0, 2);
    uint8_t playerB = (modeB == 0) ? 0xffu : (modeB == 1) ? (uint8_t)(0x10u | st.range(0, 3))
                                                          : (uint8_t)st.range(0, 15);

    st.ret(st.call<Fn>(playerA, playerB));
}

// CFortress_RaiseAlertTimerByDamageType (0x0043cb60, thiscall, RET 0x4)
RE_SELFTEST(0x0043cb60, "CFortress_RaiseAlertTimerByDamageType", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, uint32_t);
    uint8_t *self = (uint8_t *)st.buf(0, 0x180);
    st.fill(self, 0x180);
    *(int32_t *)(self + 0x170) = (int32_t)st.range(0, 1000) - 200;    // field170
    g_aAlertThresholds_5464a0[0] = (int32_t)st.range(0, 1000) - 200;     // 0x005464a0
    g_aAlertThresholds_5464a0[1] = (int32_t)st.range(0, 1000) - 200;     // 0x005464a4

    uint32_t damageType = (uint32_t)st.range(0, 5);
    st.call<Fn>(self, damageType);
}

// CFortress_RaiseAlertTimerByIndex (0x0043cbb0, thiscall, RET 0x4)
RE_SELFTEST(0x0043cbb0, "CFortress_RaiseAlertTimerByIndex", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, int32_t);
    uint8_t *self = (uint8_t *)st.buf(0, 0x180);
    st.fill(self, 0x180);
    *(int32_t *)(self + 0x170) = (int32_t)st.range(0, 1000) - 200;
    g_aAlertThresholds_5464a0[0] = (int32_t)st.range(0, 1000) - 200;
    g_aAlertThresholds_5464a0[1] = (int32_t)st.range(0, 1000) - 200;

    int32_t alertIndex = (int32_t)st.range(0, 1);
    st.call<Fn>(self, alertIndex);
}

// ---- I113 chunk 1 (M099, P099a) ----
// NOT TESTABLE: 0x0043cff0 Footprint_DumpTxt (writes footdata.txt through the
// real VFS; body asm-read IN FULL session 119).


// CFortress_DestroyManagedEffectArray (0x0043cbd0, thiscall ECX = 8-byte
// CDynArrayPtrOwner holder at CFortress+0xd0, RET 0): bOwns, pArray==NULL,
// nCount<=0 and all-NULL item slots - modes 0..3. Mode 4 (M145-5, review
// block ARMED) runs the destroy loop: 0043cbf3 MOV ESI,[EDI] / TEST -> CALL
// 0x00466620 (thiscall ECX=item) then PUSH ESI / CALL 0x00523220 (Mem_Free,
// ADD ESP,4 - asm read THIS SESSION, 0043cbd0-0043cc12). Proj_Destroy
// 0x00466620 (asm read THIS session): skips the [item+0xe8] vtable-slot-0
// CALL when +0xe8 is NULL, frees [item+0xfc] and [item+0x104] through
// Mem_Free (NULL -> TEST/JZ no-op at 0x00523224), stores 0 over item
// +0x00..+0x0c, RET - fully safe on a zeroed mock. The items themselves
// reach the REAL free, so they must be real heap blocks: ST_MALLOC (local
// copy of st_component.cpp:1457, crt_malloc thunk 0x005230f0, chunk-2
// heap-dtor recipe st_vfs.cpp:1202). Heap addresses differ between sides,
// so the items[] slots are zeroed in the body after the call, and the
// SmartHeap stat block 0x0056f920..0x0056fd1f is st.ignore'd (precedent
// st_net_opcodes.cpp:702).
#define ST_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0)
RE_SELFTEST(0x0043cbd0, "CFortress_DestroyManagedEffectArray", 60)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint32_t *holder = (uint32_t *)st.buf(0, 8);
    uint32_t *arr = (uint32_t *)st.buf(1, 8);
    uint32_t *items = (uint32_t *)st.buf(2, 32);

    uint32_t mode = st.range(0, 4);
    if (mode == 4) {
        st.ignore(0x0056f920u, 0x400);           // heap stats: alloc/free counts
        uint32_t n = st.range(1, 4);
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t *obj = (uint32_t *)ST_MALLOC(0x110);   // covers +0x104
            st.ret(obj != 0);
            if (!obj) { n = i; break; }
            for (uint32_t j = 0; j < 0x110 / 4; ++j) obj[j] = 0u;  // clean mock
            items[i] = (uint32_t)(uintptr_t)obj;
        }
        holder[0] = (uint32_t)(uintptr_t)arr;    // bOwns=1 via holder[1]
        holder[1] = st.range(1, 100);
        arr[0] = (uint32_t)(uintptr_t)items;
        arr[1] = n;
        st.call<Fn>(holder);
        for (uint32_t i = 0; i < 8; ++i) items[i] = 0u;   // heap addrs not comparable
        return;
    }
    if (mode == 0) {
        // bOwnsItems == 0
        holder[0] = (uintptr_t)arr;
        holder[1] = 0;
        arr[0] = (uintptr_t)items;
        arr[1] = (uint32_t)st.range(0, 8);
    } else if (mode == 1) {
        // pArray == NULL
        holder[0] = 0;
        holder[1] = st.range(1, 100);
    } else if (mode == 2) {
        // nCount <= 0
        holder[0] = (uintptr_t)arr;
        holder[1] = st.range(1, 100);
        arr[0] = (uintptr_t)items;
        arr[1] = (uint32_t)(-(int32_t)st.range(0, 10));
    } else {
        // nCount > 0, all item pointers NULL (avoids Proj_Destroy / Mem_Free)
        holder[0] = (uintptr_t)arr;
        holder[1] = st.range(1, 100);
        arr[0] = (uintptr_t)items;
        arr[1] = st.range(1, 8);
    }
    st.call<Fn>(holder);
}

// Footprint_InitLookupTables (0x0043cdc0, cdecl, RET 0): offset-table scan of
// the real .data footdata, the 63-entry squared-height table and the 32x32
// octant/hash grid; the three hex-step floats are re-rolled per case.
RE_SELFTEST(0x0043cdc0, "Footprint_InitLookupTables", 20)
{
    typedef void (__cdecl *Fn)(void);
    if (st.index > 0) {
        g_fHexHalfStepX_5754e8 = (float)(int32_t)st.range(1, 500) * 0.25f;
        g_fHexHalfStepZ_574d90 = (float)(int32_t)st.range(1, 500) * 0.25f;
        g_fHexStepZ_576880     = (float)(int32_t)st.range(1, 500) * 0.5f;
    }
    st.call<Fn>();
}

// Footprint_BuildHexRotationTables (0x0043d0f0, cdecl, RET 0): pure table
// build, global inputs only.
RE_SELFTEST(0x0043d0f0, "Footprint_BuildHexRotationTables", 5)
{
    typedef void (__cdecl *Fn)(void);
    st.call<Fn>();
}

// ---- P099b (I113 chunk 1) ----

// CFortress_EvaluateUnitPlacementFootprintPreview (0x0043d200, thiscall,
// 5 stack args, RET 0x14): unit+aura footprint traversal, rotation lookups,
// cellFlags color classification, camera blink gate, fortress busy/cap checks
// and invalid-color repaint. Bridge sim (bAllowBridgeSim) and the affordability
// callee stay untriggered (costs <= stockpiles, P099b STEP 3).
RE_SELFTEST(0x0043d200, "CFortress_EvaluateUnitPlacementFootprintPreview", 200)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(
        void *, const int32_t *, int32_t, const uint8_t *, int32_t, int32_t);

    uint8_t *self = (uint8_t *)st.buf(0, 0x6784);
    st.fill(self, 0x6784);

    int32_t *coord = (int32_t *)st.buf(1, 8);
    coord[0] = (int32_t)st.range(0, 35) - 2;
    coord[1] = (int32_t)st.range(0, 35) - 2;

    uint8_t *typeDef = (uint8_t *)st.buf(2, 0x230);
    st.fill(typeDef, 0x230);

    uint8_t *view = (uint8_t *)st.buf(3, 0xb0);
    st.fill(view, 0xb0);
    *(int32_t *)(view + 0x98) = (int32_t)st.range(0, 1);
    *(int32_t *)(view + 0xa0) = (int32_t)st.range(0, 8);
    g_pCameraController_5bde80 = (CCameraController *)view;
    g_5b89bc = st.rand();

    // Rotation & height lookup tables and the aura index table in .data/.bss
    // so the offsets vary across cases.
    st.fill(g_acFootprintRotX, 0x600);
    st.fill(g_acFootprintRotY, 0x600);
    st.fill(g_aFootprintHeightLookup_5753e4, 0x100);
    // 0x00549218 (auraType -> footprint index) stays the static image data:
    // a random int16 here would index g_FootprintOffsetTable far out of range.
    int16_t *footOffsets = g_FootprintOffsetTable;
    for (int i = 0; i < 32; ++i) {
        footOffsets[i] = (int16_t)st.range(0, 16);
    }

    *(int16_t *)(typeDef + 0x34) = (int16_t)st.range(0, 15);
    *(int8_t *)(typeDef + 0x229) = (int8_t)(st.range(0, 1) ? st.range(1, 4) : 0);

    // Valid finite costs and sufficient stockpiles so CanAffordResourceCost
    // is not called.
    float costOre = (float)st.range(0, 500);
    float costEnergy = (float)st.range(0, 500);
    float costCrystal = (float)st.range(0, 500);
    *(float *)(typeDef + 0x10) = costOre;
    *(float *)(typeDef + 0x14) = costEnergy;
    *(float *)(typeDef + 0x18) = costCrystal;
    *(float *)(self + 0x1d68) = costOre + 10.0f;
    *(float *)(self + 0x1d70) = costEnergy + 10.0f;
    *(float *)(self + 0x1d6c) = costCrystal + 10.0f;

    // Toggle the 0x800 gate flag and the busy-slot block
    if (st.range(0, 3) != 0) {
        *(uint32_t *)(self + 0x14) |= 0x800u;
    }
    if (st.range(0, 1)) {
        *(int32_t *)(self + 0x14c) = 0;
        *(int32_t *)(self + 0x13c) = 0;
        *(int32_t *)(self + 0x148) = 0;
        *(int32_t *)(self + 0x150) = 0;
        *(int32_t *)(self + 0x3d8c) = (int32_t)st.range(0, 0x45);
    }

    // boundaryRadius_c4 (+0xc4) must point at a readable float when the
    // bridge-free classification path is reachable: seed it with a slot of
    // the self buffer holding a big radius (the rebuilt *reads* it only when
    // bAllowBridgeSim != 0; the ORIGINAL reads the same slot either way when
    // classification reaches that branch, so both sides need it valid).
    float *radiusSlot = (float *)(self + 0x6700);
    *radiusSlot = (float)st.range(1, 5000);
    *(uintptr_t *)(self + 0xc4) = (uintptr_t)radiusSlot;

    int32_t facing = (int32_t)st.range(0, 5);
    int32_t nSimArg = (int32_t)st.rand();
    st.ret(st.call<Fn>(self, coord, facing, typeDef, 0, nSimArg));
}

// ---- P099c (I113 chunk 1) ----
// NOT TESTABLE: 0x0043d780 / 0x0043d850 (live 0x00476790 / 0x004cc540 /
// 0x004d0dd0 / CRT heap; bodies asm-read IN FULL session 119).


// Footprint_RenderPlacementHexHighlights (0x0043dac0, thiscall RET 0):
// non-positive counts only; positive counts call 0x004759c0 which needs the
// live world/renderer (P099c STEP 1).
// 135d (session 351): positive preview counts run both loops (0043dadb / 0043db13),
// which call HexOverlay_RenderColored3DHex 0x004759c0 (original code both sides).
// The callee is armed with the SAME mock-device shape as its own passing test
// st_world.cpp:1427: device object -> vtable with slot +0x20 = Execute (stdcall,
// pops 5 dwords) and +0x40 = SetMatrix (stdcall, pops 4 dwords); here the stubs
// log nothing (we only measure the caller's 7 blocks). Also as there: the
// material window 0x005bc4d8 (16 dwords, written at the raw address by the
// st_world test too), g_pD3DViewport_5b719c non-NULL, and the 16 floats at
// fort+0x2c finite. Colour/status bytes stay in 0..11: g_HexColorRemapTable
// (.rdata 0x00558f78, st_world.cpp:1411) maps those to 0..3. Preview tables are
// plain .data (compared between sides): unit coords 0x005760f4 (pair stride 8),
// heights 0x00576414 (stride 4), status 0x005765a4; aura 0x00574d9c / 0x005750bc
// / 0x0057524c (asm THIS session: loops read [ESI] + [ESI+0x190] per entry).
static void __attribute__((stdcall)) StFp_SetMatrix(void *dev, uint32_t h, const float *m)
{ (void)dev; (void)h; (void)m; }
static void __attribute__((stdcall)) StFp_Execute(void *dev, void *buf, void *vp, uint32_t flags)
{ (void)dev; (void)buf; (void)vp; (void)flags; }
RE_SELFTEST(0x0043dac0, "Footprint_RenderPlacementHexHighlights", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x100);
    st.fill(fort, 0x100);
    for (int i = 0; i < 16; ++i)
        *(float *)(fort + 0x2c + i * 4) = (float)((int32_t)st.range(0, 400) - 200) * 0.25f;
    void **devVtbl = (void **)st.buf(1, 0x44);
    st.fill(devVtbl, 0x44);
    devVtbl[0x20 / 4] = (void *)&StFp_Execute;
    devVtbl[0x40 / 4] = (void *)&StFp_SetMatrix;
    void **devObj = (void **)st.buf(2, 8);
    devObj[0] = devVtbl;
    g_pD3DDevice_5fd48c = (IDirect3DDeviceRaw *)(uintptr_t)devObj;
    g_pD3DViewport_5b719c = (void *)0x12000000u;
    for (int i = 0; i < 16; ++i)
        *(uint32_t *)(0x005bc4d8u + (unsigned)i * 4u) = 0x11000000u + (uint32_t)i * 0x10u;

    int32_t *uCoords   = (int32_t *)(uintptr_t)0x005760f4u;
    float   *uHeights  = (float   *)(uintptr_t)0x00576414u;
    int32_t *uStatus   = (int32_t *)(uintptr_t)0x005765a4u;
    int32_t *aCoords   = (int32_t *)(uintptr_t)0x00574d9cu;
    float   *aHeights  = (float   *)(uintptr_t)0x005750bcu;
    int32_t *aColors   = (int32_t *)(uintptr_t)0x0057524cu;
    for (int i = 0; i < 24; ++i) {
        uCoords[i * 2]     = (int32_t)((int32_t)st.range(0, 80) - 40);
        uCoords[i * 2 + 1] = (int32_t)((int32_t)st.range(0, 80) - 40);
        uHeights[i] = (float)((int32_t)st.range(0, 400) - 200) * 0.25f;
        uStatus[i]  = (int32_t)st.range(0, 11);
        aCoords[i * 2]     = (int32_t)((int32_t)st.range(0, 80) - 40);
        aCoords[i * 2 + 1] = (int32_t)((int32_t)st.range(0, 80) - 40);
        aHeights[i] = (float)((int32_t)st.range(0, 400) - 200) * 0.25f;
        aColors[i]  = (int32_t)st.range(0, 11);
    }
    g_nUnitPreviewHexCount_5760f0 = (int32_t)((int32_t)st.range(0, 20) - 4);
    g_nAuraPreviewHexCount_574d98 = (int32_t)((int32_t)st.range(0, 20) - 4);
    st.call<Fn>(fort);
}

// ===========================================================================
// T14 chunk 1 (session 123): section 2a.14 self-tests, part 1.
// ===========================================================================

// CFortress_SetHexStateSilent (0x0042dd10, thiscall ECX=this, stack
// (pHex, nHexType), RET 8). SUB EAX,2 / DEC / JNZ at 0042dd17-20: nHexType==2
// ORs the hexFlags(+0x5784) cell with 0x10000 and rebuilds the low half from
// (cell & 0xfedf0000) + ftol([0x00589950]) (0042dd8c-0042dda4); nHexType==3
// ORs 0x90000 with (cell & 0xfe9f0000) + ftol([0x00589954]) (0042dd42-54);
// every other value does nothing (0042dd20 JNZ -> RET). Cell index =
// (pHex[0] << 5) + pHex[1]. Tail CALL 0x00435660 UpdateHexAndNeighborsTopology
// (ECX=this, PUSH pHex), already self-tested with this exact setup.
RE_SELFTEST(0x0042dd10, "CFortress_SetHexStateSilent", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, uint32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 31);
    coord[1] = (int32_t)st.range(0, 31);
    uint32_t nHexType = st.range(1, 4);   // both write arms + both no-op arms
    st.call<Fn>(self, coord, nHexType);
}

// Fortress_ResetAllRockVertexColors (0x00431bb0, __cdecl, no args, bare RET).
// Walks the fortress list [0x00574c80] (.data head; +0 = next) and for each
// node calls 0x004d5810 (ECX=0x005be600 but the callee never derefs ECX - pure
// stores, Ghidra C this session: for i < param_2: *(dword*)(param_1+0x14+i*0x20)=0;
// the param_3==-1 store is dead because 0x00431bc7 pushes 0). param_1/param_2
// are the node's +0x3da4 (array) / +0x3da8 (count) with the pushes at
// 00431bc7-ca. The session-553 "NOT TESTABLE" note above is wrong for THIS
// callee: no COM, no D3D, no faults -> one fake list node suffices.
RE_SELFTEST(0x00431bb0, "Fortress_ResetAllRockVertexColors", 300)
{
    typedef void (__attribute__((cdecl)) *Fn)(void);
    uint8_t *node = (uint8_t *)st.buf(0, 0x3e00);
    st.fill(node, 0x3e00);
    uint8_t *arr = (uint8_t *)st.buf(1, 0x400);
    st.fill(arr, 0x400);
    *(uint32_t *)(node + 0x0000) = 0;                          // end the list
    *(uint32_t *)(node + 0x3da4) = (uint32_t)(uintptr_t)arr;
    *(int32_t *)(node + 0x3da8) = (int32_t)st.range(0, 30);    // last write 0x14+29*0x20=0x3a4
    g_pEntityListHead_574c80 = (CFortress *)node;                      // .data, compared region
    st.call<Fn>();
}

// Fortress_ScanNearbyWorldStructures (0x00432870, thiscall ECX=this, bare RET).
// Filter-9 editor-layer walk: 0x004578f0/0x00457930 with g_EditorLayers
// (0x0058ad74, .data, stride 0x50, head +0) - filter 9 matches ONLY layer 2
// (DoesLayerMatchFilter 0x00457980 case 9, jump table read this session), so
// the walk is a plain cur->next chain once faked. obj->record154 indexes
// 28-byte records at 0x0058b194 (004328d6-db: MOV EDX,EAX/SHL 3/SUB EAX = 7*rec,
// then MOV [EDX*4+0x58b194]): pass only for 6/7/8/9 (004328e4-8f6). f16c/f170 == 0.0f or NaN skip
// (FCOMP [0x0053bd3c] + C3 at 00432902/19). obj->i174 == this->team(0x2a0)
// selects the FAR array (+0x1cf8 ptrs / +0x1d18 dists, count +0x1d44, best
// +0x1d58), else the NEAR array (+0x1cb8 / +0x1cd8, +0x1d40, +0x1d54); each
// takes at most 8 entries and only those with distsq < (this+0x510 *
// [0x0053bdd8])^2 (FSTP slot E-0x8, FCOMP 004329a0). Stored obj pointers are
// st.buf addresses - identical on both sides. Tail sqrt of both best floats.
RE_SELFTEST(0x00432870, "Fortress_ScanNearbyWorldStructures", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    CEditorPlacedObject *o1 = (CEditorPlacedObject *)st.buf(1, 0x1d4);
    st.fill(o1, 0x1d4);
    CEditorPlacedObject *o2 = (CEditorPlacedObject *)st.buf(2, 0x1d4);
    st.fill(o2, 0x1d4);
    o1->next = o2;
    o2->next = NULL;
    for (int l = 0; l < 6; ++l)
        g_EditorLayers[l].head = NULL;      // the .data table itself (compared region)
    g_EditorLayers[2].head = o1;            // filter 9 -> layer 2 only
    uint32_t r1 = st.range(0, 63), r2 = st.range(0, 63);
    o1->record154 = (int32_t)r1;
    o2->record154 = (int32_t)r2;
    g_TerrainFlagTab[7 * r1] = st.range(5, 9); // half pass, half skip
    g_TerrainFlagTab[7 * r2] = st.range(5, 9);
    o1->i174 = self->team;                  // far arm for o1
    o2->i174 = self->team + 1;              // near arm for o2
    st.call<Fn>(self);
}

// CFortress_FindNextBridgeHexToBuild (0x00433fc0, thiscall ECX=this, stack
// (param_1 row, param_2 col, param_3 out), RET 0xC).
// Re-enabled 2026-12-07 after M144-4 fixed 0x00434410: PASS 200 cases, 69/70 blocks (98%).
RE_SELFTEST(0x00433fc0, "CFortress_FindNextBridgeHexToBuild", 200)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, int32_t, uint32_t, int32_t *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    float *radius = (float *)st.buf(1, sizeof(float));
    *radius = (float)((int32_t)st.range(0, 1100) - 100);
    if (st.range(0, 5) == 0) {
        uint32_t nb = 0x7fc00000u;
        memcpy(&*radius, &nb, 4);
    }
    self->boundaryRadius_c4 = radius;
    int32_t *out = (int32_t *)st.buf(2, 2 * sizeof(int32_t));
    int32_t p1 = (int32_t)st.range(0, 31);
    uint32_t p2 = st.range(0, 31);
    st.ret(st.call<Fn>(self, p1, p2, out));
}

// CFortress_FindEnclosedHoleHexToBuild (0x00434410, thiscall ECX=this, stack
// (param_1, param_2, param_3, param_4, param_5), RET 0x14). Clears hexFlags
// bit 0x20000 grid-wide, probes the six neighbours of (param_3, param_4)
// (same parity switch + dist gate as above), trial-marks and FloodFill-modes,
// then reports the first cell still carrying 0x20000 into param_5 = {row, col}
// and returns Validate==6 ? 6 : exhausted 8.
RE_SELFTEST(0x00434410, "CFortress_FindEnclosedHoleHexToBuild", 200)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, int32_t, int32_t, int32_t,
                                                uint32_t, int32_t *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    float *radius = (float *)st.buf(1, sizeof(float));
    *radius = (float)((int32_t)st.range(0, 1100) - 100);
    // M144-4 arm (1 in 5): the gate is 0x004344e6 FLD [radius] / 0x004344e8 FCOMP
    // [dist] / 0x004344f1 TEST AH,0x1 (C0 = LT-or-NaN of RADIUS vs dist) +
    // 0x004344f4 JNZ next-dir, so a NaN radius skips ALL six directions and the
    // walk returns 8 straight away; the old C `dist > radius` continued.
    if (st.range(0, 4) == 0) {
        uint32_t nb = 0x7fc00000u;
        memcpy(radius, &nb, 4);
    }
    self->boundaryRadius_c4 = radius;
    int32_t *out = (int32_t *)st.buf(2, 2 * sizeof(int32_t));
    int32_t p1 = (int32_t)st.range(0, 31);
    int32_t p2 = (int32_t)st.range(0, 31);
    int32_t p3 = (int32_t)st.range(0, 31);
    uint32_t p4 = st.range(0, 31);
    st.ret(st.call<Fn>(self, p1, p2, p3, p4, out));
}

// Shared setup for the three On*Destroyed notifications (0x00435ed0/0x00435f80/
// 0x00436050). All six callees read this session are pure memory work on plain
// objects - no heap, no COM, no live list:
//   component notify 0x00444dd0 (state 1), 0x00445090 (state 4), 0x00444eb0
//     (state 2, plus Math3D helper 0x004ada30 on the dead object's +0x20c -
//     kept a small float so any table indexing stays in range);
//   script-VM clears 0x004bacf0 (regs +0xdc/+0xe0, fields +0x108/+0x10c),
//     0x004bad50 (+0xe4/+0xe8, +0x110/+0x114), 0x004bac80 (+0xd0/+0xcc,
//     +0xf4/+0xf8/+0xfc).
// The session-110 "NOT TESTABLE" verdict (st_fortress.cpp:859) is superseded:
// every callee touches only the buffers the harness controls.
// Slots: 0 self, 1 pDead, 2 aux (0x60: [0..15] component ptrs, [16..23] VM regs),
// 3 four 0x700 component buffers, 4 the 0x200 VM register block.
static void st_onDestroyInit(re_st_ctx &st, CFortress *self, void *pDead, int notifyState)
{
    uint32_t *aux = (uint32_t *)st.buf(2, 0x60);
    st.fill(aux, 0x60);
    uint8_t *comps = (uint8_t *)st.buf(3, 4 * 0x700);
    st.fill(comps, 4 * 0x700);
    for (int i = 0; i < 4; ++i)
        aux[i] = (uint32_t)(uintptr_t)(comps + i * 0x700);
    self->componentCount = (int32_t)st.range(0, 4);
    self->components3d90 = (CFortressComponent **)aux;
    if (st.range(0, 1))                       // 0x00444dd0 target-queue +0x160 hit arm
        *(uint32_t *)(comps + 0x160) = (uint32_t)(uintptr_t)pDead;
    if (st.range(0, 1))
        *(uint32_t *)(comps + 0x410) = (uint32_t)notifyState;
    if (st.range(0, 1))
        *(uint32_t *)(comps + 0x424) = (uint32_t)notifyState;
    *(uint32_t *)(comps + 0x414) = (uint32_t)(uintptr_t)pDead;
    *(uint32_t *)(comps + 0x428) = (uint32_t)(uintptr_t)pDead;
    if (notifyState == 2)                     // 0x00444eb0 feeds dead+0x20c to Math3D 0x004ada30:
        *(float *)((char *)pDead + 0x20c) =   // keep the angle small so any table index is in range
            (float)((int32_t)st.range(0, 12566) - 6283) * 0.0001f;
    uint8_t *vm = (uint8_t *)st.buf(4, 0x200);
    st.fill(vm, 0x200);
    self->regBlock1b34 = vm;                  // 0x00435ed0 has NO NULL guard (0x00435f07)
    // scriptvm.h: pRegsF-view array +0xcc / count +0xd0 (0x004bac80), pRegsD +0xdc /
    // nRegsD +0xe0 (0x004bacf0), pRegsE +0xe4 / nRegsE +0xe8 (0x004bad50).
    *(uint32_t *)(vm + 0xcc) = (uint32_t)(uintptr_t)&aux[16];
    *(uint32_t *)(vm + 0xd0) = (int32_t)st.range(0, 6);
    *(uint32_t *)(vm + 0xdc) = (uint32_t)(uintptr_t)&aux[16];
    *(uint32_t *)(vm + 0xe0) = (int32_t)st.range(0, 6);
    *(uint32_t *)(vm + 0xe4) = (uint32_t)(uintptr_t)&aux[16];
    *(uint32_t *)(vm + 0xe8) = (int32_t)st.range(0, 6);
    if (st.range(0, 1))
        aux[16 + st.range(0, 5)] = (uint32_t)(uintptr_t)pDead;
    for (unsigned off : {0xf4u, 0xf8u, 0xfcu, 0x108u, 0x10cu, 0x110u, 0x114u})
        if (st.range(0, 2) == 0)
            *(uint32_t *)(vm + off) = (uint32_t)(uintptr_t)pDead;
}

// CFortress_OnExternalComponentDestroyed (0x00435ed0, thiscall ECX=this, stack
// pDead, RET 4; asm read IN FULL this session, 0x00435ed0-0x00435f7d): notify
// loop over components3d90 (the snapshot-vs-reread nuance 00435ee7 keeps every
// passed element valid), then the UNGUARDED VM clear 0x004bacf0, then the
// build-queue priority cleanup: entry e at fort+0x530+0x58e, slots k=0..7 at
// entry+0x24..0x40, CMP [ESI],EBP 00435f30, forward-shift 00435f42-4b, last
// slot zeroed 00435f51, k NOT advanced on a hit (JMP 0x00435f57).
RE_SELFTEST(0x00435ed0, "CFortress_OnExternalComponentDestroyed", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, CFortressComponent *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    CFortressComponent *pDead = (CFortressComponent *)st.buf(1, 0x400);
    st.fill(pDead, 0x400);
    st_onDestroyInit(st, self, pDead, 1);
    uint32_t q = st.range(0, 4);
    self->queueCount528 = (int32_t)q;
    if (q && st.range(0, 1))
        *(uint32_t *)(self->queue530 + 0x24 + 0x58 * st.range(0, q - 1) +
                      4 * st.range(0, 7)) = (uint32_t)(uintptr_t)pDead;
    st.call<Fn>(self, pDead);
}

// CFortress_OnProjectileDestroyed (0x00435f80, thiscall ECX=this, stack pDead,
// RET 4; asm 0x00435f80-0x00436042 this session): component notify via
// 0x00445090 (same snapshot loop), GUARDED VM projectile clear 0x004bad50
// (0x00435fb8-0e: NULL skip at JZ 00435fc4, VM always valid here), then
// self+0x1ac/+0x1b0 zero-on-match and the attached list at +0x1b4 (count
// +0x1d4, max 8, remove-shift 0043600d-1e + count decrement 00436026).
RE_SELFTEST(0x00435f80, "CFortress_OnProjectileDestroyed", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, void *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    uint8_t *pDead = (uint8_t *)st.buf(1, 0x400);
    st.fill(pDead, 0x400);
    st_onDestroyInit(st, self, pDead, 4);
    if (st.range(0, 1))
        *(uint32_t *)((char *)self + 0x1ac) = (uint32_t)(uintptr_t)pDead;
    if (st.range(0, 1))
        *(uint32_t *)((char *)self + 0x1b0) = (uint32_t)(uintptr_t)pDead;
    uint32_t n = st.range(0, 8);
    *(uint32_t *)((char *)self + 0x1d4) = n;      // loop bound, JLE-guard at 00435fee
    if (n && st.range(0, 1))
        *(uint32_t *)((char *)self + 0x1b4 + 4 * st.range(0, n - 1)) =
            (uint32_t)(uintptr_t)pDead;
    st.call<Fn>(self, pDead);
}

// CFortress_OnOtherFortressDestroyed (0x00436050, thiscall ECX=this, stack
// pGone, RET 4; asm 0x00436050-0x004360fc this session): component notify via
// 0x00444eb0 (state 2 + Math3D), [self+0x128] relink to self on match
// (00436086-8e), guarded VM fortress clear 0x004bac80, then zero-out scans of
// the two target lists: +0x1c38 (count +0x1d38) and +0x1c78 (count +0x1d3c),
// both compared against pGone - counts kept under the array ends.
RE_SELFTEST(0x00436050, "CFortress_OnOtherFortressDestroyed", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    CFortress *pGone = (CFortress *)st.buf(1, 0x400);   // reads stop at +0x298
    st.fill(pGone, 0x400);
    st_onDestroyInit(st, self, pGone, 2);
    if (st.range(0, 1))
        *(uint32_t *)((char *)self + 0x128) = (uint32_t)(uintptr_t)pGone;
    uint32_t c1 = st.range(0, 60), c2 = st.range(0, 40);
    *(uint32_t *)((char *)self + 0x1d38) = c1;
    *(uint32_t *)((char *)self + 0x1d3c) = c2;
    if (c1 && st.range(0, 1))
        *(uint32_t *)((char *)self + 0x1c38 + 4 * st.range(0, c1 - 1)) =
            (uint32_t)(uintptr_t)pGone;
    if (c2 && st.range(0, 1))
        *(uint32_t *)((char *)self + 0x1c78 + 4 * st.range(0, c2 - 1)) =
            (uint32_t)(uintptr_t)pGone;
    st.call<Fn>(self, pGone);
}

// CFortress_SimulateBridgeHexBuildRecursive (0x00436bb0, thiscall ECX=this,
// stack (hexX, hexY), RET 8) and CFortress_SimulateHoleFillHexBuild
// (0x00436f80, thiscall, stack (origX, origY, bridgeX, bridgeY), RET 0x10) -
// both ASM-CHECKED IN FULL when integrated (fortress.cpp:7540-7655+ with
// per-line citations; the C0-style distance gate deviation from the prep is
// documented there). Their callees (ValidateHexAction, StepHexInDirection,
// IsHexOccupied, FloodFillHexGrid, SetHexStateSilent) are all self-tested with
// a st.fill'd CFortress; the rescan terminates because SetHexStateSilent
// sets the 0x10000 exists-bit that the neighbour pre-test at 00436c5b checks.
// boundaryRadius_c4 gets a real float; all coords stay 0..31 because the cell
// LEAs ([hexX][hexY] at 00436caa / [bridgeX][bridgeY] at 0043707a) are
// unguarded. Cost/resource floats keep random bit patterns (deterministic
// FSUB chains on both sides).
RE_SELFTEST(0x00436bb0, "CFortress_SimulateBridgeHexBuildRecursive", 200)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, int32_t, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    float *radius = (float *)st.buf(1, sizeof(float));
    *radius = (float)((int32_t)st.range(0, 1100) - 100);
    self->boundaryRadius_c4 = radius;
    st.ret(st.call<Fn>(self, (int32_t)st.range(0, 31), (int32_t)st.range(0, 31)));
}

RE_SELFTEST(0x00436f80, "CFortress_SimulateHoleFillHexBuild", 200)
{
    typedef int (__attribute__((thiscall)) *Fn)(CFortress *, int32_t, int32_t, int32_t, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    float *radius = (float *)st.buf(1, sizeof(float));
    *radius = (float)((int32_t)st.range(0, 1100) - 100);
    self->boundaryRadius_c4 = radius;
    st.ret(st.call<Fn>(self, (int32_t)st.range(0, 31), (int32_t)st.range(0, 31),
                       (int32_t)st.range(0, 31), (int32_t)st.range(0, 31)));
}

// ---------------------------------------------------------------------------
// T14 chunk 2 (session 124): CFortress_UpdateBudgetSizeTierFromCost (0x0043b7c0)
// and CFortress_AllocateRemainingBudgetToResources (0x0043b870), both over the
// CFortress_CalculateTotalPointCost (0x0043bc90) fixture of their passing test
// above (draw sequence copied verbatim).
// 0x0043b7c0 asm (read in full this session): gate [0x00574644] == 0
// (0043b7c0-c8 JNZ 0043b862), then cost (EAX from CALL 0043b7d0) CMP-immediates
// 0x30d40/0x3d090/0x493e0/0x57e40/0xc3500 (200000/250000/300000/360000/800000);
// tier byte [ESI+0x1d79] is only RAISED while (signed)(int8)old <= new tier
// (TEST AL,AL / JG and CMP CL,AL / JG at 0043b7e2-851: 0x80..0xff overwrite,
// 1..0x7f above the tier keep), cost > 800000 writes 5 UNCONDITIONALLY
// (0043b85b, no compare). clearGrid=1 zeroes the hexFlags 0x80000 scan region
// (fort+0x5784, row step +4, col step +0x80, 32x32 -> last read 0x0056780..83,
// the bc90 loop 0043be06-be2e), so the tech/center/component/resource table
// sums (<= ~690000) reach tiers 0..4; the random grid gives huge costs -> tier 5.
// 0x0043b870 asm (read in full this session): NO net gate; share-sum window
// [0.9d,1.1d] at 0043b888-93 (FCOM/TEST AH,0x1 = LT-or-NaN skips); weighted
// 9/4/1 renormalise 0043b8aa-2f with the total-vs-0 C3 fallback to 3.0/1.0/1.0/
// 1.0 (0043b8e6-f1: C3=1 (>=0 or unordered) takes the fallback); save+zero the
// three fields 0043b937-65; caps[(int8)[ESI+0x1d79]] - cost via FILD/FISUB
// 0043b97b-82 (caps table 0x00546340 is in .data 0x0053f000..0x005ff56b, so a
// random signed byte stays mapped and both sides read the same startup bytes);
// negative/NaN remaining skips the allocation (0043b98e-91 JNZ 0043b9d4). The
// share floats are always zeroed by 0043b959-65 BEFORE CALL 0043bc90, so garbage
// share bit patterns never reach __ftol; +0x1d74 and the def floats stay in the
// bc90 fixture's safe ranges.
// ---------------------------------------------------------------------------
static void budgetFortressFixture(re_st_ctx &st, uint8_t **fortOut, int clearGrid)
{
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    st.fill(fort, 0x6784);
    uint8_t *comps = (uint8_t *)st.buf(1, 4 * 0x5d8);
    st.fill(comps, 4 * 0x5d8);
    uint8_t *defs = (uint8_t *)st.buf(2, 4 * 0x268);
    st.fill(defs, 4 * 0x268);
    void **compPtrs = (void **)st.buf(3, 3 * sizeof(void *));

    g_fHexCostFortified0_5898fc = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified1_589900 = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified2_589904 = (float)(int32_t)st.range(0, 500);

    *(float *)(fort + 0x1d68) = (float)(int32_t)st.range(0, 10000);
    *(float *)(fort + 0x1d6c) = (float)(int32_t)st.range(0, 10000);
    *(float *)(fort + 0x1d70) = (float)(int32_t)st.range(0, 10000);
    *(float *)(fort + 0x1d74) = (float)((int32_t)st.range(0, 10) - 1);

    if (st.range(0, 3) != 0) {
        uint8_t *centerComp = comps + 3 * 0x554;
        uint8_t *centerDef = defs + 3 * 0x268;
        *(int16_t *)(centerDef + 0x48) = (int16_t)st.range(0, 15);
        *(int32_t *)(centerComp + 0x5d4) = (int32_t)st.range(0, 15);
        *(void **)(centerComp + 0x54c) = centerDef;
        *(void **)(fort + 0xbc) = centerComp;
    } else {
        *(void **)(fort + 0xbc) = NULL;
    }

    int32_t count = (int32_t)st.range(0, 2);
    *(int32_t *)(fort + 0x3d8c) = count;
    *(void ***)(fort + 0x3d90) = compPtrs;

    for (int32_t i = 0; i < count; ++i) {
        uint8_t *c = comps + i * 0x554;
        uint8_t *d = defs + i * 0x268;
        compPtrs[i] = c;
        *(void **)(c + 0x54c) = d;
        *(int32_t *)(c + 0x444) = (int32_t)st.range(0, 1);
        *(int16_t *)(d + 0x48) = (int16_t)st.range(0, 20);
        *(float *)(d + 0x10) = (float)(int32_t)st.range(0, 5000);
        *(float *)(d + 0x14) = (float)(int32_t)st.range(0, 20000);
        *(float *)(d + 0x18) = (float)(int32_t)st.range(0, 5000);
    }

    if (clearGrid) {
        for (int i = 0; i < 32; ++i)
            for (int j = 0; j < 32; ++j)
                *(uint32_t *)(fort + 0x5784 + i * 4 + j * 0x80) = 0;
    }
    *fortOut = fort;
}

RE_SELFTEST(0x0043b7c0, "CFortress_UpdateBudgetSizeTierFromCost", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(uint8_t *);
    g_NetSession_574644 = NULL;                        // 0043b7c8 TEST; JNZ gate
    uint8_t *fort;
    budgetFortressFixture(st, &fort, (int)st.range(0, 1));
    st.ret(fort[0x1d79]);
    st.call<Fn>(fort);
    st.ret(fort[0x1d79]);
}

RE_SELFTEST(0x0043b870, "CFortress_AllocateRemainingBudgetToResources", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(uint8_t *);
    uint8_t *fort;
    // mode 0: random (garbage) share dwords + random grid; mode 1: shares in
    // 0.000..1.000 (sum can leave OR hit [0.9d,1.1d]); mode 2: shares 0.35/
    // 0.32/0.33 (sum ~1 -> normalise skipped) with a cleared grid, so the
    // caps[tier]-cost remaining is usually >= 0 and the 0043b993-c9 FXCH
    // allocation chain runs with meaningful inputs.
    int mode = (int)st.range(0, 2);
    budgetFortressFixture(st, &fort, mode != 0);
    float *pOre = (float *)(fort + 0x1d68);
    float *pCrystal = (float *)(fort + 0x1d6c);
    float *pFloatstone = (float *)(fort + 0x1d70);
    if (mode == 1) {
        *pOre = (float)st.range(0, 1000) * 0.001f;
        *pCrystal = (float)st.range(0, 1000) * 0.001f;
        *pFloatstone = (float)st.range(0, 1000) * 0.001f;
    } else if (mode == 2) {
        *pOre = 0.35f;
        *pCrystal = 0.32f;
        *pFloatstone = 0.33f;
    }
    st.call<Fn>(fort);
    st.ret(*(uint32_t *)(fort + 0x1d68));   // dword views, not float lvalues
    st.ret(*(uint32_t *)(fort + 0x1d6c));
    st.ret(*(uint32_t *)(fort + 0x1d70));
    st.ret(fort[0x1d79]);
}

// ---------------------------------------------------------------------------
// M136o batch 1 (session 514): formal TEST/SKIP decisions for the eight blind
// functions the I108 header notes (top of this file) left unmarked. Decisions
// rest on the asm in the session-514 context pack (asm.py dumps of 0x0042c3c0,
// 0x0042c590, 0x0042cb20, 0x0042ce30, 0x0042cf50, 0x0042d690, 0x0042d870,
// 0x0042daf0) plus this session's Grep/Read of vfs.cpp (listener array
// 0x005e94d8, startup-zero), st_d3dapp.cpp:2383 (0x00429b00 pins) and
// Ghidra read_memory (0x00576990 table is zero at startup; 0x0053bd20 =
// 3f99999a = 1.2f, 0x0053bd24 = 3f8ccccd = 1.1f).
// The self-test runs with NO hooks installed (selftest.h header): every callee
// reached through an address (RE_FUNC or the original CALL) executes the same
// 1998 code on both sides, so unreversed callees cannot diverge - only fault.
// Heap pointers, however, differ between sides, and every st.buf() is compared
// byte for byte: any function that stores a 0x00523420/0x005230f0/0x005231c0
// result into a compared buffer is out of differential reach. That is the
// common blocker behind the six SKIP rows below.
// ---------------------------------------------------------------------------

// RE_SELFTEST_SKIP(0x0042c590): place arm 0x0042c671-0x0042c6b7 Mem_Alloc's 0x6a0 and hands the
//   raw block to CompCtor 0x0043dce0, which links the heap pointer into the fortress - a heap
//   address inside the compared buffer, different on both sides; the model arm calls
//   LoadUnit_LoadOrCompileUnitModel 0x004cc540 (renderer) and 0x0042c5f5 shows a MODAL
//   Stratosphere_FatalErrorBox 0x00425cb0 dialog; every remaining arm (unitType93 == -1 at
//   0042c5a3, no-model log return 0042c63a, (def+0x3e & 7)==0 && !(fort+0x14 & 0x100000) at
//   0042c650-661) returns without writing anything, so there is no observable output to compare.
// RE_SELFTEST_SKIP(0x0042cb20): CFortress_Construct is a heap constructor: the owner/CDynArray/
//   data trio at fort+0xd0 comes from 0x00523420/0x005230f0/0x005231c0 (per-side heap addresses
//   land in the compared buffer) and the 0042ccac loop does 100 x (Mem_Alloc(0x22c) + Proj_Ctor
//   0x00466430), storing each effect's heap pointer into the fort+0xd4.. chain and the array
//   data; 0042ccd6 also stores through a NULL pEffect when an alloc fails (original fault
//   quirk). No comparable st.ret subset exists.
// RE_SELFTEST_SKIP(0x0042ce30): CFortress_Destruct passes owned pointers to the game-heap frees
//   0x00523220 (owner/array/data trio, shadow renderer at 0042ce9c) - a fixture cannot supply
//   blocks the SmartHeap free recognises (st.buf addresses are not heap blocks; the two sides
//   allocate different addresses) - and 0042ce80/0042ce97 call the D3D shadow-renderer release/
//   destroy 0x004d1b00/0x004d1a50 against [0x005fd48c] (NULL without the game -> both sides
//   fault the same way = WEAK). With every owned field NULL the function writes only zeros,
//   which every case gives identically regardless of implementation (also WEAK).
// RE_SELFTEST_SKIP(0x0042cf50): CFortress_InitFromSpawn stores heap results into the compared
//   buffer (CScriptVM_ctor over new 0x1284 at 0042d04b -> +0x1b34; CFortressShadowRenderer_
//   Construct over new 0x74 at 0042d555 -> +0x467c when flags bit 0x100), dereferences the live
//   camera controller [0x005bde80] with NO null guard on the else branch (0042d629 CMP [ECX],EBX
//   faults when the pointer is NULL, i.e. always in the self-test), reads game-state globals
//   ([0x00589a84], [0x005b9a1c], [0x00574b88], biome table [0x005bb400]/[0x0056d680]), and ends
//   in Fortress_LoadFortFile 0x0042a610 (VFS), UiTree/CUiTreeNode calls 0x00489c60/0x0047f820 and
//   BroadcastSpawn 0x00406540 (live session objects).
// RE_SELFTEST_SKIP(0x0042d690): CFortress_LoadFromSaveStream writes a heap CScriptVM_ctor result
//   (new 0x1284 at 0042d729) to +0x1b34 before anything else is observable, and every scalar it
//   produces afterwards (grids, radius constants, flag mask) comes only after
//   CFortress_DeserializeFromSaveRecord 0x004bf710 (0042d77f) has walked the whole fortress save
//   record through the stream vtable; faking that record layout needs 0x004bf710's complete
//   field table, beyond this audit line's scope. The shadow arm adds [0x005fd48c]/[0x005fdc74].
// RE_SELFTEST_SKIP(0x0042d870): CFortress_Shutdown is a live-game teardown loop set: camera
//   controllers [0x005bde7c]+0x00..0x2f4 step 0xfc (0042d879 reloads the global, NULL base ->
//   fault), stats screen [0x005bc4a8] calls 0x0051bc00/0x0051b700, the component loop calls
//   CFortressComponent_Dtor 0x0043f730 + Mem_Free 0x00523220 on heap components, the fortress
//   list [0x00574c80] walks 0x00436050 per node, mission VM [0x005bdeac] call 0x004bac80, the
//   projectile list [0x005acc40] walks 0x00466670 per node, hud18/hud1c/buildNode20 get virtual
//   deleting dtors (CALL [EDX] at 0042d9ae - a faked vtable target then Mem_Free's a non-heap
//   block), +0x3d94 dtor 0x00443340 + free, five Mem_Free of the hull/rock buffers, the effect
//   conversion 0x0046e2b0/0x0046e0e0 (heap allocs into compared state), and the shadow renderer
//   release/destroy on [0x005fd48c].

// finite small float from the RNG (same helper as st_d3dapp.cpp:2320; TU-static).
static float st_finite_float(re_st_ctx &st)
{
    int32_t v = (int32_t)st.range(0, 20000) - 10000;
    return (float)v * 0.125f;
}

// CFortress_AddOrFortifyHex (0x0042daf0, thiscall ECX=this, stack
// (pHex, nHexType, bSilent), RET 0xc; asm 0x0042daf0-0x0042dd0b from the session-514
// pack): the file-header "needs a live Proj manager" claim is REFUTED for the silent
// path - with g_NetSession_574644 = NULL the net send 0x004022d0 never runs (0042db08
// gate), and every callee (UpdateHexAndNeighborsTopology 0x00435660, the __ftol thunk
// 0x005283d0 at 0042dbb2/0042dc93, the log stub 0x00404200 behind the [0x00574b4c]&1
// gate, UpdateMassAndSpeedMultipliers 0x00429b00) runs identical 1998 code on both
// sides. The topology callee is already self-tested through exactly this setup by the
// 0x0042dd10 test above (st.fill'd CFortress, coords 0..31); the 0x00429b00 pins are
// copied verbatim from st_d3dapp.cpp:2383 (citadel+def at +0xbc, def+0x48 0..24,
// finite 0x4e0..0x4f4/0x1c28/0x1d74/0x1f4). nHexType 2/3 take the write arms (OR
// 0x10000/0x90000 + (cell & 0xfedf0000/0xfe9f0000)+ftol(maxHP .data globals), cost
// sums at +0x4ec/0x4f0/0x4f4 and mass += .data constant at +0x1c28), 1/4 the no-op
// tail; bSilent==0 && !active returns early (0042db28-2e); the spawn arm 0042dc1d
// (Fortress_SpawnAttachedHexEffect 0x0046dff0, type 3 && bSilent==0) is the ONE arm
// kept out of reach: it Mem_Alloc's an effect and chains its heap pointer through
// fort+0xd4.., which the byte-for-byte buffer compare cannot tolerate.
RE_SELFTEST(0x0042daf0, "CFortress_AddOrFortifyHex", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, uint32_t, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    uint8_t *citadel = (uint8_t *)st.buf(1, 0x5dc);   // 0x00429b00 pins (st_d3dapp.cpp:2383)
    st.fill(citadel, 0x5dc);
    uint8_t *def = (uint8_t *)st.buf(2, 0x268);
    st.fill(def, 0x268);
    *(void **)(citadel + 0x054c) = def;
    *(int16_t *)(def + 0x0048) = (int16_t)st.range(0, 24);
    *(void **)((uint8_t *)self + 0x00bc) = st.range(0, 1) ? citadel : NULL;
    *(int32_t *)((uint8_t *)self + 0x01f4) = (int32_t)st.range(0, 1);
    *(float *)((uint8_t *)self + 0x04e0) = st_finite_float(st);
    *(float *)((uint8_t *)self + 0x04e4) = st_finite_float(st);
    *(float *)((uint8_t *)self + 0x04e8) = st_finite_float(st);
    *(float *)((uint8_t *)self + 0x04ec) = st_finite_float(st);
    *(float *)((uint8_t *)self + 0x04f0) = st_finite_float(st);
    *(float *)((uint8_t *)self + 0x04f4) = st_finite_float(st);
    *(float *)((uint8_t *)self + 0x1c28) = st_finite_float(st);
    if (*(float *)((uint8_t *)self + 0x1c28) == 0.0f)
        *(float *)((uint8_t *)self + 0x1c28) = 1.0f;
    *(float *)((uint8_t *)self + 0x1d74) = st_finite_float(st);

    int32_t *coord = (int32_t *)st.buf(3, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 31);
    coord[1] = (int32_t)st.range(0, 31);

    // .data game constants this function reads (0x005898e8..0x00589954; reset and
    // compared with every other .data, so pinning them is test-local). g_fHexMaxHP-
    // Normal_589950, g_fHexMaxHPFortified_589954 and the two mass constants are
    // declared CONST in globals.h (zeroed slots, written by the config loader at
    // game start): left at their startup 0.0f here - ftol(0)=0 and mass += 0 keep
    // both arms running without a write through a const lvalue. The cost/cap trios
    // are writable and randomised (same as budgetFortressFixture above).
    g_NetSession_574644 = NULL;
    g_fFortCapNormal0_5898f0   = (float)(int32_t)st.range(0, 500);
    g_fFortCapNormal1_5898f4   = (float)(int32_t)st.range(0, 500);
    g_fFortCapNormal2_5898f8   = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified0_5898fc = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified1_589900 = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified2_589904 = (float)(int32_t)st.range(0, 500);

    uint32_t nHexType = st.range(1, 4);       // write arms 2/3 + no-op arms 1/4
    int32_t bSilent = (int32_t)st.range(0, 1);
    if (nHexType == 3) bSilent = 1;           // 0x0046dff0 spawn arm: heap pointers
    st.call<Fn>(self, coord, nHexType, bSilent);
}

// CFortFileUnitRecord_Deserialize (0x0042c3c0, thiscall ECX=record, stack
// (pStream, fVersion), RET 0xc; asm 0x0042c3c0-0x0042c57f from the session-514 pack).
// Mock-backed: the stream vtable slot +0x20 (0042c3f1/0042c4a3 CALL [EAX+0x20],
// thiscall RET 0xc: nItems/size/buf) points at c3c0MockRead in this TU (the
// session-513 in-DLL vtable-stub precedent); VFS_NotifyRead 0x004de290 walks the
// listener array 0x005e94d8..0x005e94e8 (vfs.cpp comment, startup-zero -> no-op) and
// derefs the stream only inside a listener call (0x004de290 asm, both sides the
// original). The UNIT_DEF table 0x00576990 stride 0x268 ends at 0x005898c0 (126 defs,
// 0042c46d-474) and is ALL ZERO at startup (Ghidra read_memory this session), so the
// inline strcmp scan (0042c43a MOV EAX,[EDI]; MOV DL,[EAX]) faults on def[0]'s NULL
// name+0 unless the body pins every name pointer - .data, reset per side, test-local.
// def+0x00 = name char*. The version compares use the .rdata constants 0x0053bd20
// (3f99999a) / 0x0053bd24 (3f8ccccd) - passed back verbatim from st_finite reads so
// FCOMP is exactly EQ-or-NaN (x87 C3): mode 6 (NaN version) checks that both sides
// take the 1.2 branch, which plain C `==` does NOT do -> fixed in fortress.cpp this
// session. nRead==0 (0042c3ff TEST EDI / 0042c4b1) returns 0 with no writes.
#include <cstring>
static uint8_t s_c3c0Payload[0x90];           // file bytes the mock stream returns
static uint32_t s_c3c0RetBytes;
// Call site 0042c3de-3f1/0042c49b-4a3: PUSH 1 (nItems), PUSH size, PUSH buf with
// ECX = stream and NO caller ADD ESP -> thiscall, 3 stack args, RET 0xc.
static int __attribute__((thiscall)) c3c0MockRead(void *self, void *dst, uint32_t nSize,
                                                  uint32_t nItems)
{
    (void)self;
    memcpy(dst, s_c3c0Payload, (size_t)nSize * nItems);
    return (int)s_c3c0RetBytes;               // TEST EDI,EDI afterwards: 0 = read failed
}
static void *s_c3c0Vt[9];                     // [+0x20] = slot 8 = the read
static const char k_c3c0Name0[9] = "ZZZZZZZZ"; // def 0..0, 2..125: never matched
static const char k_c3c0Name1[9] = "TESTUNIT"; // def 1: the match arm lands here

RE_SELFTEST(0x0042c3c0, "CFortFileUnitRecord_Deserialize", 300)
{
    typedef uint8_t (__attribute__((thiscall)) *Fn)(uint8_t *, void *, float);
    uint8_t *rec = (uint8_t *)st.buf(0, 0x100);
    st.fill(rec, 0x100);
    uint8_t *stream = (uint8_t *)st.buf(1, 0x40);
    if (s_c3c0Vt[8] == NULL) s_c3c0Vt[8] = (void *)&c3c0MockRead;
    *(void **)stream = s_c3c0Vt;

    for (int i = 0; i < 126; ++i)
        *(uint32_t *)(uintptr_t)(0x00576990u + (uint32_t)i * 0x268u) =
            (uint32_t)(uintptr_t)(i == 1 ? k_c3c0Name1 : k_c3c0Name0);

    // modes: 0 = v1.2 match (index 1), 1 = v1.2 no-match (type93 stays -1),
    // 2 = v1.1 legacy match, 3 = v1.1 legacy no-match (+0xc := -1),
    // 4 = v1.0 legacy (scan skipped, +0xc from the file bytes),
    // 5 = v1.2 read fails (nRead 0 -> return 0), 6 = NaN version (must take v1.2)
    int mode = (int)st.range(0, 6);
    st.fill(s_c3c0Payload, sizeof s_c3c0Payload);
    const char *code = (mode == 1 || mode == 3) ? "AABBAABB" : "TESTUNIT";
    memcpy(s_c3c0Payload + 0x05, code, 8);    // v1.2: dst = rec+0x90, code at +0x95
    memcpy(s_c3c0Payload + 0x10, code, 8);    // legacy: dst = rec+0, code at +0x10
    s_c3c0RetBytes = (mode == 5) ? 0 : 1;

    float v12 = *(const float *)(uintptr_t)0x0053bd20;
    float v11 = *(const float *)(uintptr_t)0x0053bd24;
    float ver;
    if (mode == 2 || mode == 3) ver = v11;
    else if (mode == 4) ver = 1.0f;
    else if (mode == 6) { uint32_t nanBits = 0x7fc00000u; memcpy(&ver, &nanBits, 4); }
    else ver = v12;

    st.ret(st.call<Fn>(rec, stream, ver));
    st.ret(*(uint32_t *)(rec + 0x90));        // facing90/hexX91/hexY92/type93 (v1.2 arm)
    st.ret(*(uint32_t *)(rec + 0x94));        // code95..9b / type93 high + code95
    st.ret(*(uint32_t *)(rec + 0x0c));        // legacy dword at +0xc (scan result or file)
}

// ---------------------------------------------------------------------------
// M136o batch 2 (session 515): the pack's next 8 blind fortress.cpp functions
// (0x0042ddd0, 0x0042df80, 0x0042e340, 0x0042f940, 0x0042fc00, 0x004305a0,
// 0x00430a40, 0x00430bd0). Harness facts established THIS session
// (src/core/selftest.h read; st_mpsetup.cpp:469-470 precedent):
//  - compared: st.ret values, every st.buf slot, whole exe .data/.bss. FILE-
//    STATIC data of THIS TU lives in DINPUT.dll and is NOT compared -> a
//    function that Mem_Alloc's into the fixture (f940/fc00 below) is still
//    differential-testable with a static fort, selective st.ret of the
//    computed contents read back THROUGH the per-side heap pointer, and
//    heap-slot fields preserved across cases so the function's own entry
//    Mem_Free pairs the blocks (no leaks, no free of a non-heap block);
//  - the fortress effect callees are NULL-GUARDED: Fortress_SpawnAttached-
//    HexEffect 0x0046dff0 returns when fort+0xe4 == 0 (projectile.cpp:4114-
//    4116, read this session) and both Fortress_Destroy*AttachedHexEffects
//    0x0046e0e0/0x0046e1b0 return on isActive(+0x4700)==0 or chain +0xd4==0
//    (projectile.cpp:4326-4330/4157-4161). The session-514 "spawn chains a
//    heap pointer through the compared fort+0xd4" ceiling therefore only
//    binds when +0xe4 is live: pinned NULL here, the spawn/destroy arms of
//    ddd0/df80/e340 are clean NO-OPs and come into reach;
//  - CNetEntityProxy_SendOpcode_20 0x004025b0 returns 1 immediately with
//    proxy+0x08 (pNetTransport) == 0 (Ghidra decompile this session), so the
//    zeroed-proxy call arm of 0x00430bd0 is safe (its full send bodies are
//    differential-tested by the 0x004025b0 test at st_net_sync.cpp:2496);
//  - NullSub_DebugLogStub 0x00404200 is bare RET + NOP pad (net_sync.cpp:
//    2944); g_bDebugLogFlags_574b4c is 0 at startup (Ghidra read_memory this
//    session) so randomising bit 0 arms the log CALL harmlessly;
//  - clock gates: g_ClockPauseCount_5bd960 != 0 makes the [0x006007b0]
//    timeGetTime reads take g_ClockPausedAt_5bd964 instead (deterministic;
//    used by df80/e340).
// ---------------------------------------------------------------------------

// CFortress_UpdateMassAndSpeedMultipliers (0x00429b00) pins, verbatim from the
// 0x0042daf0 test above / st_d3dapp.cpp:2383: citadel+def at +0xbc, def+0x48
// 0..24, finite +0x4e0..0x4f4/+0x1c28(non-zero)/+0x1d74, +0x1f4 0/1. Used by
// ddd0 (upgrade arm), df80 (strip tail) and e340 (perimeter tail).
static void s515_massPins(re_st_ctx &st, uint8_t *self)
{
    uint8_t *citadel = (uint8_t *)st.buf(4, 0x5dc);
    st.fill(citadel, 0x5dc);
    uint8_t *def = (uint8_t *)st.buf(5, 0x268);
    st.fill(def, 0x268);
    *(void **)(citadel + 0x054c) = def;
    *(int16_t *)(def + 0x0048) = (int16_t)st.range(0, 24);
    *(void **)(self + 0x00bc) = st.range(0, 1) ? citadel : NULL;
    *(int32_t *)(self + 0x01f4) = (int32_t)st.range(0, 1);
    *(float *)(self + 0x04e0) = st_finite_float(st);
    *(float *)(self + 0x04e4) = st_finite_float(st);
    *(float *)(self + 0x04e8) = st_finite_float(st);
    *(float *)(self + 0x04ec) = st_finite_float(st);
    *(float *)(self + 0x04f0) = st_finite_float(st);
    *(float *)(self + 0x04f4) = st_finite_float(st);
    *(float *)(self + 0x1c28) = st_finite_float(st);
    if (*(float *)(self + 0x1c28) == 0.0f)
        *(float *)(self + 0x1c28) = 1.0f;
    *(float *)(self + 0x1d74) = st_finite_float(st);
}

// Fortress_RebuildAllActiveMeshes (0x00430a40, cdecl, no args, RET 0; asm from
// the session-515 pack): walk g_pEntityListHead_574c80 through +0x00 (00430a75
// MOV ESI,[ESI]), per node store [ESI+0x4674]=1 (00430a5a) BEFORE the TEST
// [ESI+0x14],0x100 (00430a60-65), then 0 at 00430a6f. The 1-then-0 sandwich
// collapses to 0 on reached nodes, so the distinguishing signal is the 0xAA
// sentinel surviving on every UNreached node (wrong step = deref of a st.buf
// address that stays 0xAA or faults).
// M145-15 arm (review row TRUE: the old body forced ~0x100u on both nodes):
// 1/3 of the cases SET bit 0x100, so the conditional CALL 0x00430c40(1) at
// 0x00430a6a runs. asm.py head dump of 0x00430c40 THIS session: 00430c50 MOV
// dword [ESI+0x4680],0 UNCONDITIONALLY before any gate - a pre-set 0xAA there
// is the proof the call happened (st.ret reports it); 00430c5a/5f TEST
// [0x00574b4c],1 / JZ 0x00430dbc keeps the log block dead (flag pinned 0).
// The mesh walk past 0x00430dbc then faults IDENTICALLY on both engines at
// 0x0042f9de - the empty-hull ceiling the 0x00430bd0 test (M145-4) and the
// 0x00430c40 test itself document; arm kept at 1/3 so paired faults stay far
// under the WEAK line. The callee's real body/args are differential-tested
// by its own tests; here only the call leg is armed.
RE_SELFTEST(0x00430a40, "Fortress_RebuildAllActiveMeshes", 120)
{
    typedef void (*Fn)(void);
    uint8_t *n1 = (uint8_t *)st.buf(0, 0x4700);
    uint8_t *n2 = (uint8_t *)st.buf(1, 0x4700);
    int mode = (int)st.range(0, 2);           // 0 = empty list, 1 = one node, 2 = chain
    int arm100 = (st.index % 3 == 1) && mode != 0;   // M145-15: 0x00430c40 runs
    g_pEntityListHead_574c80 = (mode == 0) ? NULL : (CFortress *)n1;
    *(void **)(n1 + 0x00) = (mode == 2) ? (void *)n2 : NULL;
    *(void **)(n2 + 0x00) = NULL;
    *(uint32_t *)(n1 + 0x14) = (uint32_t)st.range(0, 0x3ffffff);
    *(uint32_t *)(n2 + 0x14) = (uint32_t)st.range(0, 0x3ffffff);
    if (!arm100) {                            // non-arm cases keep 0x100 CLEAR
        *(uint32_t *)(n1 + 0x14) &= ~0x100u;
        *(uint32_t *)(n2 + 0x14) &= ~0x100u;
    } else {
        *(uint32_t *)(n1 + 0x14) |= 0x100u;
        *(uint32_t *)(n2 + 0x14) |= 0x100u;
        RE_GLOBAL(uint8_t, 0x00574b4c) = 0;   // 00430c5f JZ 0x00430dbc (no log block)
        *(int32_t *)(n1 + 0x4680) = 0xAA;     // cleared by 00430c50 if the call ran
        *(int32_t *)(n2 + 0x4680) = 0xAA;
    }
    *(int32_t *)(n1 + 0x4674) = 0xAA;
    *(int32_t *)(n2 + 0x4674) = 0xAA;
    st.call<Fn>();
    if (arm100) {
        st.ret((int32_t)(*(int32_t *)(n1 + 0x4680)));
        st.ret((int32_t)(*(int32_t *)(n2 + 0x4680)));
    }
}

// CFortress_RebuildFortressGeometryIfDirty (0x00430bd0, thiscall ECX=this,
// stack (bFromNetwork, bForceFlag), RET 8; asm from the session-515 pack):
// 00430bda-4674=1 gate, net send chain 00430be6-bfb (isActive(+0x4700)!=0 &&
// bFromNetwork==0 && [0x00574644]!=0 -> CALL 0x004025b0 with ECX = +0x4728),
// TEST AH,0x1 of [ESI+0x14] at 00430c0b guarding the 0x00430c40 call, final store
// 0x4674=0 at 00430c2d on every path. The proxy fixture has +0x08 = 0, so
// 0x004025b0 takes its bare guard (return 1, no writes). Distinguishing
// observables: sentinel 0xAA in +0x4674 survives only when bFromNetwork==0
// (00430bda skipped) - with flags 0x100 clear the tail always re-zeroes it.
// M145-4 arms 2/3 set flags bit 0x100 (00430c0b TEST AH,0x1) so the branch
// 0x00430c10-0x00430c28 runs: bArg = (arg2 != 0 || arg1 != 0) ? 1 : 0 and
// CALL 0x00430c40. CFortress_Rebuild3DMeshAndPerimeter 0x00430c40 writes
// fort+0x4680 = 0 UNCONDITIONALLY at 00430c50 (asm THIS session) before any gate,
// so the pre-set 0xAA sentinel there is the proof that the call happened; the fort
// stays all-zero (no st.fill) and the debug-log flag bit clear (00430c5f JZ
// 0x00430dbc), which makes its mesh walk fault IDENTICALLY on both sides at
// 0x0042f9de - the empty-hull ceiling its own test documents (line 4765). The arg
// value inside 0x00430c40 is exercised by that test (it calls it with 0/1 directly).
RE_SELFTEST(0x00430bd0, "CFortress_RebuildFortressGeometryIfDirty", 150)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, int32_t, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    uint8_t *proxy = (uint8_t *)st.buf(1, 0x140);
    uint32_t oArm = st.index % 8;        // 6 of 8 keep the old arms: the 0x100 arms
    if (oArm <= 5) {                     // fault paired in the 0x00430c40 walk, and
        st.fill(self, sizeof(CFortress));  // the runner calls >50% alike-faults WEAK
        st.fill(proxy, 0x140);
    }
    *(void **)(proxy + 0x08) = NULL;                  // 0x004025b0 bare guard
    *(void **)((uint8_t *)self + 0x4728) = proxy;
    if (oArm <= 5)
        *(uint32_t *)((uint8_t *)self + 0x14) &= ~0x100u;   // old arms: 0x00430c40 off
    else
        *(uint32_t *)((uint8_t *)self + 0x14) |= 0x100u;
    *(int32_t *)((uint8_t *)self + 0x4674) = 0xAA;
    *(int32_t *)((uint8_t *)self + 0x4680) = 0xAA;    // cleared by 00430c50 if called
    *(void **)(uintptr_t)0x00574644u =
        (st.range(0, 1) ? (void *)st.buf(2, 0x40) : NULL);   // g_NetSession_574644
    RE_GLOBAL(uint8_t, 0x00574b4c) = (oArm <= 5) ? (uint8_t)st.range(0, 1) : 0u;
    int32_t a1 = (oArm == 7) ? 1 : (int32_t)st.range(0, 1);   // 00430bda gate + bArg
    int32_t a2 = (int32_t)st.range(0, 1);                     // 00430c16 bArg operand
    st.call<Fn>(self, a1, a2);
    st.ret((int32_t)(*(int32_t *)((uint8_t *)self + 0x4680)));   // the 0xAA/0 signal
}

// CFortress_HealHex (0x0042ddd0, thiscall ECX=this, stack (pHex, bUpgrade),
// RET 8; asm from the session-515 pack): modes over the crater bit 0x100000
// and fortified bit 0x80000 of hexFlags[x][z] (+0x5784 + (x*32+z)*4, ECX =
// SHL 5 + ADD, 0042de07-11):
//  m0 plain/bUpgrade=0 -> only the 0042df63 HP := (cell & 0xffff0000) +
//     ftol(g_fHexMaxHPNormal_589950) store (const is 0 at startup, same as
//     the daf0 test: CONST zero slots);
//  m1 fortified -> 0042de8c same store with g_fHexMaxHPFortified_589954,
//     RET at 0042dea6 (net proxy +0x4728 NOT loaded: g_NetSession_574644
//     pinned NULL gates 0042de2d; log stub 0x00404200 = bare RET, flag bit
//     randomised to arm 0042dde6 too);
//  m2 crater, not fortified -> AND 0xffefffff (0042de26-2b), re-TEST 0x80000
//     FALSE -> no 0x0046dff0 spawn, rebuildFlag4674 := 1 (0042de66), then
//     m0 tail;
//  m3 crater + fortified -> spawn 0x0046dff0(0x5b) RUNS: fort+0xe4 pinned
//     NULL = bare-guard no-op (projectile.cpp:4115), 4674=1, fortified store;
//  m4 plain + bUpgrade=1 -> HP := fort max, re-read OR 0x80000 (0042deeb),
//     mass/cost += (fort - normal) const pairs (x87 FLD/FSUB/FADD/FSTP at
//     0042deed-ff47, 80-bit diff kept), CALL 0x00429b00 (s515_massPins),
//     spawn 0x0046dff0 again no-op. The whole st.buf fort (grids, +0x4674,
//     +0x1c28/+0x4ec/+0x4f0/+0x4f4) is compared after both sides.
RE_SELFTEST(0x0042ddd0, "CFortress_HealHex", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    s515_massPins(st, (uint8_t *)self);
    *(void **)((uint8_t *)self + 0x00d4) = NULL;      // attached-effect chain (callee guard)
    *(void **)((uint8_t *)self + 0x00e4) = NULL;      // spawn mgr -> 0x0046dff0 no-op
    *(void **)((uint8_t *)self + 0x4728) = NULL;
    int32_t *coord = (int32_t *)st.buf(3, 2 * sizeof(int32_t));
    coord[0] = (int32_t)st.range(0, 31);
    coord[1] = (int32_t)st.range(0, 31);

    g_NetSession_574644 = NULL;
    *(uint8_t *)(uintptr_t)0x00574b4cu = (uint8_t)st.range(0, 1);   // log stub arm
    g_fFortCapNormal0_5898f0   = (float)(int32_t)st.range(0, 500);
    g_fFortCapNormal1_5898f4   = (float)(int32_t)st.range(0, 500);
    g_fFortCapNormal2_5898f8   = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified0_5898fc = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified1_589900 = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified2_589904 = (float)(int32_t)st.range(0, 500);

    int mode = (int)st.range(0, 4);
    uint32_t bits = (uint32_t)st.range(0, 0xffff) << 16;            // HP field
    if (mode == 1 || mode == 3) bits |= 0x80000u;
    if (mode == 2 || mode == 3) bits |= 0x100000u;
    size_t cellOff = 0x5784 + ((size_t)coord[0] * 32 + (size_t)coord[1]) * 4;
    *(uint32_t *)((uint8_t *)self + cellOff) = bits;
    *(int32_t *)((uint8_t *)self + 0x4674) = 0xAA;                  // rebuildFlag sentinel

    int32_t bUpgrade = (mode == 4) ? 1 : (mode == 0 ? 0 : (int32_t)st.range(0, 1));
    st.call<Fn>(self, coord, bUpgrade);
}

// CFortress_SellOrStripHexOrUnit (0x0042df80, thiscall ECX=this, stack
// (pHex, nParam2, nParam3), RET 0xc; asm 0x0042df80-0x0042e33a from the
// session-515 pack):
//  m0 centre hex (0x10,0x10) -> 0042df8a-97 RET, nothing written;
//  m1/m2 component path (isActive +0x4700 != 0 AND hexGrid[x][z] (+0x2d88) =
//     comp): the 4 x FastMath_Cos 0x004ada30 world-position chain (pure table
//     function, same 1998 code both sides), then nParam2 gate 0042e064: m1
//     nParam2==0 skips the cue block, m2 nParam2!=0 runs the cue-size chain
//     (def = comp+0x54c, FLD [def+0xc] FCOMP .rdata 0x0053bd68/0x0053bd6c ->
//     cue 0/1/2, NaN -> 2) and SoundSetChannelPos 0x005223c0 on the FAKE mgr
//     (mgr+0x394 -> zeroed chan table, g_SoundEnabled/g_SoundSfxVolIdx = 0:
//     the 0x0043bf80 pattern; cue words read chan[idx*0x1c], all 0 != -1,
//     soundIdx 0 -> return). Timeouts under the PAUSED clock: g_ClockPause-
//     Count_5bd960 != 0 -> now = g_ClockPausedAt_5bd964, the CALL [0x006007b0]
//     timeGetTime sites (0042e0fa/e15e) unreachable (a wall clock = NONDET).
//     0042e118-20 MOV BL,[ESI+0x12d]; CMP BL,BL; JZ -> the 0042e122 store+
//     stamp block is DEAD in the original (kept that way in fortress.cpp);
//     the live tail timeout at 0042e14e can set +0x12c, which is copied to
//     comp+0x3f8 (0042e17c). comp+0x3dc/3e0/3e4/444 := args (0042e190-1a6);
//     comp+0x3f0 -> self (NO null guard at 0042e1b0): fort+0x170 bump vs
//     g_nSyncPriority_5464a8 (0042e1bb JGE skips the store);
//  m3 strip (isActive=1, hexGrid cell NULL, hexFlags cell bit 0x80000 set),
//     nParam2==0: refund - pool arm (g_pGameModeState_5b78d0 -> the comp
//     buffer, fort flags |= 0x800000: the three __ftol 0x005283d0 adds into
//     +0x164 at 0042e22f/e248/e267, FMUL .rdata 0x0053bd54/0x0053bd70) or
//     floatstone arm (pool NULL: +0x1d68/+0x1d70/+0x1d6c += cost trio, the
//     FXCH interleave 0042e274-9a); then mass -= g_fFortMassFortified (0 at
//     startup, same as daf0), cost trio +=, isActive RE-read -> 0x0046e1b0
//     DestroyAttachedHexEffectsByMask 0xff runs on the NULL +0xd4 chain (guard
//     return, projectile.cpp:4326-4330), hexFlags := (cell & 0xffe70000) +
//     ftol(g_fHexMaxHPNormal_589950 = 0), CALL 0x00429b00 (s515_massPins);
//  m4 strip with isActive==0 (ECX from 0042df9d stays live into 0042e1fc ->
//     refund skipped, effect destroy skipped at the 0042e2ac re-read) - same
//     mass/hexFlags/0x00429b00 tail;
//  m5 hexFlags cell bit 0x80000 CLEAR -> 0042e1df JZ 0x0042e333 bare epilogue
//     (no mass tail, no 0x00429b00 call).
RE_SELFTEST(0x0042df80, "CFortress_SellOrStripHexOrUnit", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    uint8_t *comp = (uint8_t *)st.buf(2, 0x600);       // also the refund pool (+0x164)
    st.fill(comp, 0x600);
    uint8_t *compDef = (uint8_t *)st.buf(3, 0x268);
    st.fill(compDef, 0x268);
    *(void **)(comp + 0x54c) = compDef;
    *(void **)(comp + 0x3f0) = self;
    s515_massPins(st, (uint8_t *)self);                // slots 4/5 (0x00429b00)
    *(void **)((uint8_t *)self + 0x00d4) = NULL;       // effect chain guard
    *(void **)((uint8_t *)self + 0x00e4) = NULL;

    int mode = (int)st.range(0, 5);
    coord[0] = (mode == 0) ? 0x10 : (int32_t)st.range(0, 31);
    coord[1] = (mode == 0) ? 0x10 : (int32_t)st.range(0, 31);
    size_t idx = (size_t)coord[0] * 32 + (size_t)coord[1];
    if (mode == 1 || mode == 2) {
        *(uint32_t *)((uint8_t *)self + 0x4700) = 1;
        *(void **)((uint8_t *)self + 0x2d88 + idx * 4) = comp;
    } else {
        *(void **)((uint8_t *)self + 0x2d88 + idx * 4) = NULL;
        *(uint32_t *)((uint8_t *)self + 0x4700) = (mode == 3) ? 1u : 0u;
    }
    uint32_t fbits = (uint32_t)st.range(0, 0xffff) << 16;
    if (mode == 3 || mode == 4) fbits |= 0x80000u;     // fortified -> strip lives
    *(uint32_t *)((uint8_t *)self + 0x5784 + idx * 4) = fbits;

    g_ClockPauseCount_5bd960 = 1;                      // paused clock: no wall time
    g_ClockPausedAt_5bd964 = st.rand();
    g_ClockBaseTick_5bd968 = st.rand();
    g_nSyncPriority_5464a8 = (int32_t)st.rand();
    *(void **)(uintptr_t)0x00574644u = NULL;
    g_pGameModeState_5b78d0 = (mode == 3 && st.range(0, 1)) ? comp : NULL;
    if (g_pGameModeState_5b78d0 != NULL)
        *(uint32_t *)((uint8_t *)self + 0x14) |= 0x800000u;

    uint8_t *sound = (uint8_t *)st.buf(6, 0xC00);      // mgr at +0, chan table at +0x400
    *(void **)(sound + 0x394) = sound + 0x400;
    *(void **)(uintptr_t)0x005b78c8u = (mode == 2) ? (void *)sound : NULL;
    g_SoundEnabled = 0;
    g_SoundSfxVolIdx = 0;

    int32_t nParam2 = (mode == 2) ? (int32_t)st.range(1, 3) : 0;
    st.call<Fn>(self, coord, nParam2, (int32_t)st.rand());
}

// CFortress_ComputeRockMeshVertexNormals (0x004305a0, thiscall ECX=this, RET 0;
// full asm 0x004305a0-0x0043089f this session): the I108 header note
// "CRT_malloc/Mem_Free -> NOT TESTABLE" is REFUTED. The pFace buffer (CALL
// 0x005230f0 at 004305b8, freed at 0043088f, NULL guard 004305c8 skips pass 2
// AND the free) is a pure local in [ESP+0x1c] - it never lands in a compared
// buffer; only the SmartHeap control block/stats in .data change, covered by
// the session-340 st.ignore(0x0056f900,0x540) recipe. verts +0x3da4, indices
// +0x3dbc and normals +0x3db0 are wired to st.buf slots by the body (same
// address on both sides -> the diff_emulate store-alias repro of
// rockMeshVertCount3da8 cannot fire; the LIVE re-read at 00430879 stays
// equal), counts +0x3da8/+0x3db4 are small, indices stay < nVert, and the
// st.fill'd vertex floats deliberately include NaN/inf bit patterns (the
// FSQRT never sees a negative sum of squares; the 0043071a FCOMP-dbl0/
// 00430846 FDIVR-dbl1 arithmetic is exactly what the differential compares).
RE_SELFTEST(0x004305a0, "CFortress_ComputeRockMeshVertexNormals", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, 0x3dc0);  // fields touched up to +0x3dbc
    st.fill(self, 0x3dc0);
    uint8_t *verts = (uint8_t *)st.buf(1, 0x800);      // 40 verts x 0x20
    st.fill(verts, 0x800);
    uint16_t *idx = (uint16_t *)st.buf(2, 0x200);      // 48 tris x 3 x 2 (144 words)
    uint8_t *nrm = (uint8_t *)st.buf(3, 0x200);        // 40 normals x 12
    st.fill(nrm, 0x200);
    // nTri >= 1: SmartHeap malloc(0) faulted identically on both sides in an
    // earlier run of this test (24/200 cases at nTri == 0) - the empty-triangle
    // arm stays a documented ceiling; nVert may be 0 (pass 2 JLE at 00430776,
    // pass 1 still runs through the pinned-zero indices).
    int32_t nVert = (int32_t)st.range(0, 40);
    int32_t nTri = (int32_t)st.range(1, 48);
    for (int i = 0; i < nTri * 3; ++i)
        idx[i] = (uint16_t)(nVert > 0 ? (int)st.range(0, (uint32_t)nVert - 1) : 0);
    *(uint32_t *)((uint8_t *)self + 0x3da8) = (uint32_t)nVert;
    *(uint32_t *)((uint8_t *)self + 0x3db4) = (uint32_t)nTri;
    *(void **)((uint8_t *)self + 0x3da4) = verts;
    *(void **)((uint8_t *)self + 0x3dbc) = idx;
    *(void **)((uint8_t *)self + 0x3db0) = nrm;
    st.ignore(0x0056f900, 0x540);                      // SmartHeap control + stats
    st.call<Fn>(self);
}

// CFortress_Build2DCollisionPolygon (0x0042f940, thiscall ECX=this, RET 0; asm
// 0x0042f940-0x0042fbca from the session-515 pack): the two hull buffers are
// Mem_Free 0x00523220'd at entry (0042fa60-67/fa87-8e) and Mem_Alloc 0x00523420
// (count<<3) stored back at +0x3d9c/+0x3da0 (0042fa6c-aa) - per-side heap
// addresses INSIDE the fortress, so the fort is a FILE-STATIC buffer here (not
// compared; the st_mpsetup.cpp:469-470 "pointer lives in the file-static
// screen" precedent) and the results are read back THROUGH +0x3d9c with
// st.ret. The heap-slot fields are ZEROED with every other field: the harness
// resets the .data SmartHeap control block between sides and runs, so a block
// allocated by an earlier side/run is no longer recognised by Mem_Free
// (measured THIS session: the extra uninit-pattern run faulted at 0x0052455f
// inside the allocator when a stale hull pointer was freed -> NONDET). The
// entry Mem_Free therefore always sees NULL; each call's small blocks
// (count <= 101 -> <= 808 B) are leaked on purpose, st.ignore covers the
// SmartHeap control/stats .data. The fixture hexFlags existence bit
// 0x10000 was chosen with scratch/probe.py THIS session against the topology
// table 0x00546358 (Ghidra read_memory this session; masks are recomputed by
// CFortress_RebuildAllHexNeighborMasks 0x004359c0 at 0042f949 before the walk):
//  mode0 single hex (16,16)   -> boundary walk CLOSED, hullVertsCount 1 (both
//          walk loops run the full cycle -> all hull verts are written);
//  mode1 2x2 blob (10..11)    -> the CMP 0x64/JG break at 0042fa4c/fba2
//          (count 101); loop 2 reloads the count from +0x3d98 (0042fb98), so
//          with 101 it stops after the first cell -> the unwritten tail of the
//          fresh block is uninitialised heap bytes and is NOT read back.
// Both shapes terminate inside the 32x32 grid for EVERY parity reading: the
// loop-1 switch tests the low bit of the CELL POINTER (MOV BL of LEA EBX,
// [EDI+0x4784]+4*z - always 0) while the loop-2 switch tests a stale AL from
// the table byte (0042fb4f writes CL, not AL); probe.py simulated both
// parities in both loops and both shapes closed/braked either way.
static uint8_t s_f940Fort[0x6784] __attribute__((aligned(16)));

RE_SELFTEST(0x0042f940, "CFortress_Build2DCollisionPolygon", 100)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    memset(s_f940Fort, 0, sizeof s_f940Fort);          // heap slots NULL -> entry free(NULL)

    int mode = (int)st.range(0, 1);
    static const int kSingle[1][2] = { { 16, 16 } };
    static const int kSquare[4][2] = { { 10, 10 }, { 11, 10 }, { 10, 11 }, { 11, 11 } };
    const int (*cells)[2] = (mode == 0) ? kSingle : kSquare;
    int nCells = (mode == 0) ? 1 : 4;
    for (int i = 0; i < nCells; ++i) {
        int x = cells[i][0], z = cells[i][1];
        *(uint32_t *)(s_f940Fort + 0x5784 + ((size_t)x * 32 + (size_t)z) * 4) =
            0x10000u | ((uint32_t)st.range(0, 0xffff) << 16);
    }
    st.ignore(0x0056f900, 0x540);                      // SmartHeap control + stats
    st.call<Fn>((CFortress *)s_f940Fort);

    int32_t n = *(int32_t *)(s_f940Fort + 0x3d98);     // hullVertsCount
    st.ret(n);
    if (mode == 0 && n > 0 && n <= 1024) {             // closed walk: all written
        const float *hv = *(const float **)(s_f940Fort + 0x3d9c);
        if (hv != NULL)
            for (int i = 0; i < n * 2; ++i) st.ret(*(const uint32_t *)&hv[i]);
    }
}

// Crt_Rand seeding (the 0x0043bf80 test's recipe, st_fortress.cpp:2319-2329):
// the game CRT startup never runs in the selftest process, so 0x005283a0's
// _getptd finds TLS index 0x00570008 = 0xffffffff and the crt_calloc fallback
// on the uninitialised SmartHeap HANGS. One TlsAlloc per process (static: both
// sides share it), one static ptd in DINPUT .bss (never compared), seed
// [ptd+0x14] from the case RNG and mirror it into crt_compat with crt_srand so
// side 0 and side 1 draw the identical stream. Used by 0x0042fc00 (the bottom
// vertex colour rand) and 0x0042e340 (SpawnHexSurfaceEffect's jitter rand).
static void s515_seedRand(re_st_ctx &st)
{
    static uint32_t s_ptd[0x1D];
    static int s_tlsIdx = -1;
    if (s_tlsIdx < 0) {
        DWORD i = TlsAlloc();
        s_tlsIdx = (i == TLS_OUT_OF_INDEXES) ? 64 : (int)i;
    }
    *(uint32_t *)(uintptr_t)0x00570008u = (uint32_t)s_tlsIdx;
    TlsSetValue((DWORD)s_tlsIdx, &s_ptd[0]);
    s_ptd[0x14 / 4] = st.rand();
    crt_srand(s_ptd[0x14 / 4]);
}

// CFortress_Generate3DRockMesh (0x0042fc00, thiscall ECX=this, RET 0; pack asm
// 0x0042fc00-0x00430245 + asm.py slices 0x0042fee7..0x0043009f read THIS
// session): heap-heavy - three Mem_Free 0x00523220 / Mem_Alloc 0x00523420
// pairs at 0x0042ff83-30032 store per-side addresses at +0x3da4 (verts,
// (nVert+0x100)<<5 with a 0x800-dword zero STOSD at 0x0042ffd0), +0x3db0
// (normals, nVert*12) and +0x3dbc (indices, (nTri+0x100)*6) INSIDE the
// fortress, cap +0x3dac and rockMeshBaseTri +0x3db8 too -> file-STATIC fort
// again (zeroed incl. the heap slots -> the entry frees see NULL; blocks are
// small and leaked per case exactly as in the 0x0042f940 test above, where
// freeing a cross-run block faulted at 0x0052455f), the counts/verts/normals/
// indices read back THROUGH the pointers with st.ret.
// Fixture pins, all .data (test-local, reset+compared per side):
//  - spiral tables: g_abSpiralSearchOfs_5b89c8 / g_afSpiralSearchDist_5b7be8 /
//    g_fSpiralSearchMax_5b7ce4 are ZERO at startup (runtime-init, the
//    fortress.cpp:2486 note) -> the body writes a deterministic 64-entry
//    offset/dist pattern (0042fc42-50 unpack: (uPacked & 0xF) - 8 /
//    (uPacked >> 4) - 8, the odd-parity nDx++ at 0042fc56-5f) so pass 0 runs
//    the found arm (dist[k]/max at 0042fc92-aa) AND the k==64 arm (0x5b7ce4
//    store);
//  - g_pUiLayoutData_5b1a5c -> a static SWorldNoiseContext (typed view at
//    fortress.cpp:2475, aLayers stride 0x1C at +0x1b24 per the asm disp
//    pattern), each layer pBitmap (0x18, +0x14 = ppScanlines) wired to static
//    row arrays + pixel blocks; offsets 0, x/z = 0..31 in bounds;
//  - g_afHexCenterDistGrid_5bc4f0 (runtime zero) left 0, radius +0x1c18 pinned
//    non-zero (0043016c FDIV guard);
//  - Crt_Rand seeded (s515_seedRand) for the bottom-vertex shade
//    (00430391-3a3 rand&0x1F + 0x40).
// Modes: 0 = single hex (16,16) blob, 1 = 2x2 blob, 2 = no hex but mask cells
// from the single-hex pattern (bottom-only verts + the 4784!=0 arm), 3 =
// two-cell blob (16,16)+(17,16). nVert is never 0, so no Mem_Alloc(0) happens
// here (SmartHeap malloc(0) faulted identically on both sides in an earlier
// 0x004305a0 run - the empty-fortress arm stays a documented ceiling). Blob cells
// carry random HP/crater(0x100000)/fort(0x80000) bits -> the crater-vs-default
// top y/color arms (0x0043024c-279) and both effect-free paths are covered.
// Pass-1 top/bottom/side indexing, pass-2 mirroring and the 4 index blocks are
// pure integer bookkeeping compared through the +0x3dbc block; the x87 chains
// (noise FILD->FMUL->FSTP, the bottom-y blend 0x0043032a-35e, UV divide) are
// exactly what -ControlWord 007f re-runs.
static uint8_t s_fc00Fort[0x6784] __attribute__((aligned(16)));
static uint8_t s_fc00Noise[0x1b94 + 4 * 0x18 + 4 * 33 * 4 + 4 * 128];
static uint8_t s_fc00Pix[4][128 * 2];

RE_SELFTEST(0x0042fc00, "CFortress_Generate3DRockMesh", 80)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    memset(s_fc00Fort, 0, sizeof s_fc00Fort);          // heap slots NULL at entry

    // Blob shapes MUST be closed under the triangle-corner refs, or pass 3
    // stores topVertIdx == -1 (uint16 0xFFFF) into the index block and the
    // trailing CFortress_ComputeRockMeshVertexNormals 0x004305a0 derefs
    // verts[65535] - in the full suite that faulted 60/80 cases at 0043061d
    // (WEAK). Every referenced corner (x+1,z), (x+(z&1?1:0),z+1) and their
    // parities is inside blob-frame+1, and the hexFlags4784 RING (0x3f, read
    // at 0x0042fdcb/0x0042ff0f: a non-existing cell with a non-zero mask gets
    // the SHARED top/bottom id at 0x0042fdd7-ddf) supplies the id there. The
    // ring is set one cell beyond the blob in every direction, so no -1 ever
    // reaches an index slot.
    int mode = (int)st.range(0, 3);
    int ax = 16, az = 16, bx = 16, bz = 16;            // blob rectangle (mode 0/2/3)
    if (mode == 1) { ax = az = 10; bx = bz = 13; }
    else if (mode == 3) { ax = 16; bx = 17; az = bz = 16; }
    for (int x = ax; x <= bx; ++x)
        for (int z = az; z <= bz; ++z) {
            uint32_t v = 0x10000u | ((uint32_t)st.range(0, 0xffff) << 16);
            if (st.range(0, 2) == 0) v |= 0x100000u;   // crater arm
            if (st.range(0, 1) == 0) v |= 0x80000u;    // fortified arm
            *(uint32_t *)(s_fc00Fort + 0x5784 + ((size_t)x * 32 + (size_t)z) * 4) = v;
        }
    for (int x = ax - 1; x <= bx + 1; ++x)
        for (int z = az - 1; z <= bz + 1; ++z)
            *(uint32_t *)(s_fc00Fort + 0x4784 + ((size_t)x * 32 + (size_t)z) * 4) = 0x3fu;
    if (mode == 2) {   // bottom-only: no existence bit, mask ring only -> the
        // pass-1 else-branch (shared id) runs with ALL gates false (no
        // neighbouring existence bit) -> topTriIdxA/B stay -1 and pass 3
        // writes no index slots at all (0x0042ff18/ff3e CMP -1 jumps).
        memset(s_fc00Fort + 0x5784, 0, 0x1000);
    }

    // spiral search tables (zero at startup -> pin deterministically)
    for (int k = 0; k < 64; ++k) {
        int dx = (k % 7) - 3, dz = (k / 7) - 4;        // both parities appear
        ((uint8_t *)(uintptr_t)0x005b89c8u)[k] = (uint8_t)(((dz + 8) << 4) | (dx + 8));
        ((float *)(uintptr_t)0x005b7be8u)[k] = (float)k * 3.5f;
    }
    *(float *)(uintptr_t)0x005b7ce4u = 100.0f;

    // noise context: ctx at s_fc00Noise, aLayers at +0x1b24 (4 x 0x1C),
    // bitmaps after it, row arrays after those, pixel blocks = s_fc00Pix
    uint8_t *ctx = s_fc00Noise;
    memset(ctx, 0, sizeof s_fc00Noise);
    uint8_t *bitmaps = ctx + 0x1b94;
    uint8_t *rows = bitmaps + 4 * 0x18;
    for (int L = 0; L < 4; ++L) {
        uint8_t *lay = ctx + 0x1b24 + L * 0x1C;
        *(int16_t *)(lay + 0x00) = 0;                  // nOffsetX (0043007d)
        *(int16_t *)(lay + 0x02) = 0;                  // nOffsetY (0043006e)
        *(void **)(lay + 0x0C) = bitmaps + L * 0x18;   // pBitmap (00430075)
        *(void **)(bitmaps + L * 0x18 + 0x14) = rows + L * 33 * 4;
        for (int r = 0; r < 33; ++r)
            *(uint8_t **)(rows + L * 33 * 4 + r * 4) = s_fc00Pix[L] + (size_t)r * 128;
        for (size_t p = 0; p < sizeof s_fc00Pix[L]; ++p)
            s_fc00Pix[L][p] = (uint8_t)st.rand();
    }
    g_pUiLayoutData_5b1a5c = ctx;

    *(float *)(s_fc00Fort + 0x1c18) = 100.0f;          // radius (0043016c FDIV)
    s515_seedRand(st);                                  // bottom shade + no other rand
    st.ignore(0x0056f900, 0x540);                       // SmartHeap control + stats
    st.call<Fn>((CFortress *)s_fc00Fort);

    // The harness caps the st.ret() recording at 512 bytes (beyond that it
    // cannot re-compare the two identical original runs -> it reports NONDET),
    // so the three mesh buffers - the full pass-3 payload - are compared as an
    // exact 64-bit FNV-1a over the bytes each side reads THROUGH its own heap
    // pointer, plus the four count/cap dwords verbatim.
    int32_t nVert = *(int32_t *)(s_fc00Fort + 0x3da8);
    int32_t nTri = *(int32_t *)(s_fc00Fort + 0x3db4);
    st.ret(nVert); st.ret(nTri);
    st.ret(*(int32_t *)(s_fc00Fort + 0x3dac));          // vertCap (count+0x100)
    st.ret(*(int32_t *)(s_fc00Fort + 0x3db8));          // rockMeshBaseTri
    if (nVert < 0) nVert = 0;
    if (nVert > 600) nVert = 600;
    if (nTri < 0) nTri = 0;
    if (nTri > 1200) nTri = 1200;
    const uint8_t *vv = *(const uint8_t **)(s_fc00Fort + 0x3da4);
    const uint8_t *nn = *(const uint8_t **)(s_fc00Fort + 0x3db0);
    const uint8_t *ii = *(const uint8_t **)(s_fc00Fort + 0x3dbc);
    uint64_t h = 0xcbf29ce484222325ull;
    if (vv) for (size_t i = 0; i < (size_t)nVert * 0x20; ++i) { h ^= vv[i]; h *= 0x100000001b3ull; }
    if (nn) for (size_t i = 0; i < (size_t)nVert * 12; ++i) { h ^= nn[i]; h *= 0x100000001b3ull; }
    if (ii) for (size_t i = 0; i < (size_t)nTri * 6; ++i) { h ^= ii[i]; h *= 0x100000001b3ull; }
    st.ret(h);
}

// CFortress_DestroyHexAndCheckCalving (0x0042e340, thiscall ECX=this, stack
// (pHex, nParam2, nParam3, nParam4, nImpactType, nAttacker, nDepth), RET 0x1c;
// pack asm 0x0042e340-0x0042e965 + asm.py slices 0x0042e46f-0x0042f21c read
// THIS session + the rebuilt tail fortress.cpp:1995-2136 for the
// impulse/cascade/flush stretch 0x0042f2ad-0x0042f493):
//  m0 centre hex (16,16) with hexGrid[16][16] (+0x35c8) = comp, nParam2==0:
//     world-pos cos chain (4 x FastMath_Cos), no cue call; the FULL
//     store+stamp attacker form (0x0042e48a-560: uAttacker arg6 vs comp+0x3f9
//     / fort+0x12d -> comp+0x3f8 + comp+0x3fc stamp, fort+0x12c + fort+0x130
//     stamp; paused clock pins), comp+0x3dc/3e0/3e4/444/3ec stores, fort+0x170
//     bump via comp+0x3f0 (NO null guard); RET 0x1c at 0x0042e5b6 with NO
//     coalesce flush (0042e5a3 JGE -> 0x0042f493 path);
//  m1 centre + comp NULL -> 0042e36a JZ 0x0042f493, nothing written;
//  m2 hexFlags cell bit 0x10000 CLEAR -> 0x0042e5cc JZ epilogue;
//  m3 perimeter (hexFlags4784[cell] = 31 -> table 0x6e8c, TEST byte,0x80 set,
//     0x0042e638 hexGrid cell NULL -> skip the comp block, 0042e645 JZ):
//     fortified cell, nParam2==0 -> dismantle refund (pool arm via
//     g_pGameModeState_5b78d0 = comp buffer + flags 0x800000, the three ftol
//     adds at 0x0042e96f-9e1/ea15-51, or floatstone +0x1d68/70/6c), mass -=
//     fortified (0x0042ea1b), cost +=, DestroyAttachedHexEffectsByMask 0xff
//     (chain NULL guard no-op), ClearHexToEmpty 0x0042f4d0 (self-tested
//     elsewhere; hexGrid cell NULL), rebuildFlag4674 := 1 BETWEEN the calls
//     (0042eb87), UpdateHexAndNeighborsTopology 0x00435660; the mask re-read
//     after 0x0042eba1 then sees the COMPUTED mask 0 (table 0x0080: 0x100 bit
//     CLEAR) -> the whole calving neighbour block (flood fill 0x0042f820,
//     CFortressComponent_Dtor+Mem_Free 0x0042ef0c-14, cascade recursion) stays
//     out of reach BY CONSTRUCTION - the grids are single-cell blobs;
//  m4 as m3 but rock hex (no 0x80000): cap-normal refund/mass arms
//     (0x0042eaf9-f1d3 spelling), nParam4/nParam2 != 0 arms -> OR 0x200000 +
//     field51c++ (0042f10d-22, 520 NOT touched) or nothing;
//  m5 fortified + nParam2!=0: OR 0x600000 + field51c++/dmgFortCount520++
//     (0x0042e8bc-d7) then SpawnHexSurfaceEffect 0x0046b6e0 at 0x0042e8dd:
//     rand jitter needs s515_seedRand; isActive(+0x4700)=1 pinned and
//     fort+0xe4 NULL -> the callee's e4 guard returns (projectile.cpp:2501-4);
//  m6 crater path: hexFlags4784[cell] = 29 (table 0x0000, TEST byte,0x80
//     clear -> 0x0042e632 JZ 0x0042f3ba): cell &= 0xffff0000, crater bit set +
//     SendTileFlag gated by g_NetSession (NULL), rebuildFlag4674 := 1;
//  m7 = m0 with nParam2!=0: the cue-size FCOMP chain + SoundSetChannelPos on
//     the fake mgr (def+0xc random -> cue 0/1/2 incl. NaN).
// nDepth arg pinned 0 (the net gates need g_NetSession_574644 != NULL anyway,
// and it stays NULL everywhere); g_ClockPauseCount_5bd960 != 0 pins every
// timeGetTime read to g_ClockPausedAt_5bd964 (0042e5ee-612 stamps +0x52c);
// the cascade recursion (0x0042f36c: neighbour exists && HP field == 0) never
// fires - every other hexFlags cell is 0.
RE_SELFTEST(0x0042e340, "CFortress_DestroyHexAndCheckCalving", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, const int32_t *, int32_t,
                                                 int32_t, int32_t, int32_t, int32_t, int32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    memset((uint8_t *)self + 0x2d88, 0, 0x1000);       // hexGrid 32x32 dwords
    memset((uint8_t *)self + 0x4784, 0, 0x1000);       // hexFlags4784 grid
    memset((uint8_t *)self + 0x5784, 0, 0x1000);       // hexFlags grid
    uint8_t *comp = (uint8_t *)st.buf(2, 0x600);
    st.fill(comp, 0x600);
    uint8_t *compDef = (uint8_t *)st.buf(3, 0x268);
    st.fill(compDef, 0x268);
    *(void **)(comp + 0x54c) = compDef;
    *(void **)(comp + 0x3f0) = self;
    s515_massPins(st, (uint8_t *)self);                // slots 4/5 (0x00429b00)
    *(void **)((uint8_t *)self + 0x00d4) = NULL;       // effect chain (0x0046e1b0)
    *(void **)((uint8_t *)self + 0x00e4) = NULL;       // surface/spawn mgr
    *(void **)((uint8_t *)self + 0x4728) = NULL;       // net proxy (session NULL anyway)

    int mode = (int)st.range(0, 7);
    int32_t *coord = (int32_t *)st.buf(1, 2 * sizeof(int32_t));
    if (mode == 0 || mode == 1 || mode == 7) {
        coord[0] = 0x10; coord[1] = 0x10;
        if (mode != 1) *(void **)((uint8_t *)self + 0x2d88 + (0x10u * 32 + 0x10u) * 4u) = comp;
    } else {
        coord[0] = (int32_t)st.range(0, 31);
        coord[1] = (int32_t)st.range(0, 31);
        size_t idx = (size_t)coord[0] * 32 + (size_t)coord[1];
        uint32_t v = 0x10000u | ((uint32_t)st.range(0, 0xffff) << 16);
        if (mode == 2) v = (uint32_t)st.range(0, 0xffff) << 16;      // no existence
        if (mode == 3 || mode == 5) v |= 0x80000u;
        *(uint32_t *)((uint8_t *)self + 0x5784 + idx * 4) = v;
        *(uint32_t *)((uint8_t *)self + 0x4784 + idx * 4) = (mode == 6) ? 29u : 31u;
    }

    g_NetSession_574644 = NULL;
    *(uint8_t *)(uintptr_t)0x00574b4cu = (uint8_t)st.range(0, 1);   // log stub arm
    g_ClockPauseCount_5bd960 = 1;
    g_ClockPausedAt_5bd964 = st.rand();
    g_ClockBaseTick_5bd968 = st.rand();
    g_nSyncPriority_5464a8 = (int32_t)st.rand();
    g_fFortCapNormal0_5898f0   = (float)(int32_t)st.range(0, 500);
    g_fFortCapNormal1_5898f4   = (float)(int32_t)st.range(0, 500);
    g_fFortCapNormal2_5898f8   = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified0_5898fc = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified1_589900 = (float)(int32_t)st.range(0, 500);
    g_fHexCostFortified2_589904 = (float)(int32_t)st.range(0, 500);
    g_pGameModeState_5b78d0 =
        ((mode == 3 || mode == 4) && st.range(0, 1)) ? comp : NULL;
    if (g_pGameModeState_5b78d0 != NULL)
        *(uint32_t *)((uint8_t *)self + 0x14) |= 0x800000u;
    if (mode == 3 || mode == 4 || mode == 5)
        *(uint32_t *)((uint8_t *)self + 0x4700) = 1;   // isActive (pool gate)

    uint8_t *sound = (uint8_t *)st.buf(6, 0xC00);
    *(void **)(sound + 0x394) = sound + 0x400;
    // m0's nParam2 may be != 0 too -> the centre comp block reaches the cue
    // call there as well (an early run faulted 19/300 cases at 0x005223e1,
    // the callee reading [mgr+0x394] through the NULL mgr).
    *(void **)(uintptr_t)0x005b78c8u =
        (mode == 7 || mode == 0) ? (void *)sound : NULL;
    g_SoundEnabled = 0;
    g_SoundSfxVolIdx = 0;

    s515_seedRand(st);                                  // m5 SpawnHexSurfaceEffect rand

    int32_t nParam2 = (mode == 5 || mode == 7) ? (int32_t)st.range(1, 3)
                      : ((mode == 3 || mode == 4) ? 0 : (int32_t)st.range(0, 1));
    int32_t nParam4 = (mode == 5 || mode == 4) ? (int32_t)st.range(0, 1) : 0;
    st.call<Fn>(self, coord, nParam2, (int32_t)st.rand(), nParam4,
                (int32_t)st.range(0, 3), (int32_t)st.range(0, 255), 0);
}

// ===========================================================================
// M136o batch 1, chunk of 8 (session 517): blind-function audit of
// 0x00430c40, 0x00431470, 0x00431710, 0x00431b30, 0x00431be0, 0x00432a90,
// 0x00432d10, 0x00433660. This chunk SUPERSEDES the "NOT TESTABLE" prose of
// I109 s102/s103 (fortress.cpp comments + this file lines 152-154/464-479):
// 0x00431710 / 0x00432d10 / 0x00431b30 / 0x00433660 / 0x00430c40 ARE
// self-testable with the pins below (the D3D/heavy calls are gated off, the
// input/wind/fastmath callees 0x004e48e0 / 0x0045cc30 / 0x0049db60 /
// 0x00469cb0 / 0x004308f0 / 0x00433000 are themselves self-tested). Only
// 0x00431be0 and 0x00432a90 stay skipped (markers at the end).
// ===========================================================================

// CFortress_ApplyRammingCollisionDamage (0x00431470, thiscall ECX=this, stack
// (nAlertType, uAttacker), RET 0x8; pack asm 0x00431470-0x004315a6 read THIS
// session): g_ClockPauseCount_5bd960 != 0 pins BOTH clock reads (0x00431488-96
// and 0x004314b2-c0) onto g_ClockPausedAt_5bd964, so CALL [0x006007b0]
// timeGetTime never runs (same trick as the 0x0042e340 test above). The
// hexFlags grid is pinned to carry AT MOST ONE of the caller gate bits
// 0x40000 / 0x10000 (test pair at 0x00431566-72), so the live-heap recursive
// callee CFortress_ApplyDamageToHexRecursive 0x0049d3c0 (st_world.cpp:6354:
// "live-heap callees + sound/UI", also skipped in st_hexdamage.cpp:14) is
// never entered - same deliberate-unreachable-callee pattern as the
// 0x00430e00 test. ramOccupiedHexCount466c / ramEmptyHexCount4668 are pinned
// non-negative so the CDQ/IDIV at 0x0043154f-52 can never #DE (the 0-total
// repair store 0x00431537 makes the divisor >= 1); ramDamage4670 fully random.
// Alert types 0..4 cover the switch table 0x004315ac arms incl. the >3 guard
// (JA 0x004314eb); flags2e0 bit 0x10 random drives the loop-skip arm.
RE_SELFTEST(0x00431470, "CFortress_ApplyRammingCollisionDamage", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, int32_t, uint32_t);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    uint8_t *p = (uint8_t *)self;

    g_ClockPauseCount_5bd960 = 1;
    g_ClockPausedAt_5bd964 = st.rand();
    g_ClockBaseTick_5bd968 = st.rand();

    uint32_t *hg = (uint32_t *)(p + 0x5784);
    uint32_t *grid = (uint32_t *)(p + 0x2d88);
    uint32_t arm = st.index % 4;
    if (arm <= 1) {                                   // the old t3_s0373 arms
        for (int i = 0; i < 32 * 32; ++i) {
            uint32_t pick = st.range(0, 2);          // 0x40000-only / 0x10000-only / none
            hg[i] = (pick == 0) ? 0x40000u : ((pick == 1) ? 0x10000u : 0u);
        }
        *(int32_t *)(p + 0x466c) = (int32_t)st.range(0, 500);
        *(int32_t *)(p + 0x4668) = (int32_t)st.range(0, 500);
        *(int32_t *)(p + 0x4670) = (int32_t)st.rand();
    } else {
        // M145-4: 00431566 TEST 0x40000 AND 0043156d TEST 0x10000 (JZ 0x0043158c for
        // either) - both bits together open the CALL 0x0049d3c0 at 00431585 with the
        // carry ECX = previous return + EBX (0043157d ADD ECX,EBX / 0043158a MOV ECX,
        // EAX). CFortress_ApplyDamageToHexRecursive 0x0049d3c0 (decompiled THIS
        // session) is safe on a mock fort when fort+0x18 == 0 (skips
        // CUiTreeNode_TriggerAlertFlash), hexGrid(+0x2d88) == 0 (land branch: the HP16
        // store at +0x5784) and fort+0xe4 == NULL (DestroyHexAndCheckCalving 0x0042e340
        // bare guard, the st_fortress.cpp:3800 fact). DamageAttribution_UpdateLast-
        // Attacker 0x0043ca70 + RaiseAlertTimerByDamageType 0x0043cb60 write only
        // +0x12c/+0x130/+0x170 from the pinned clock globals and 0x005464a0/4.
        for (int i = 0; i < 32 * 32; ++i) {
            hg[i] = 0x40000u;                        // no 0x10000 -> callee early-return
            grid[i] = 0;
        }
        *(uint32_t *)(p + 0x18) = 0;                 // no UI alert flash
        *(void   **)(p + 0xe4) = NULL;               // destroy/calving spawn mgr guard
        *(uint32_t *)(p + 0x2e0) &= ~0x10u;          // 0043151a: open the hex scan
        *(int32_t *)(p + 0x466c) = 500;              // divisor: IDIV stays non-zero
        *(int32_t *)(p + 0x4668) = 500;
        *(int32_t *)(p + 0x4670) = 400000;           // EBX = 400 damage per hex
        if (arm == 2) {                              // every hex: HP survives
            for (int i = 0; i < 32 * 32; ++i)
                hg[i] |= 0x10000u | 0x0fffu;         // HP16 4095 > 400 -> no destroy
        } else {                                     // three hexes: HP exhausted
            // interior cells only (0049d4b2/0049d555 neighbour index has NO bounds
            // check), and exactly these three carry the bit pair so the one-level
            // recursion reaches only early-return hexes (no exponential walk).
            const int cells[3][2] = { { 5, 5 }, { 17, 19 }, { 25, 26 } };
            for (int k = 0; k < 3; ++k)
                hg[(size_t)cells[k][0] * 32 + (size_t)cells[k][1]] =
                    0x40000u | 0x10000u | 0x0001u;   // HP16 1 < 400 -> destroy path
        }
    }
    RE_GLOBAL(int32_t, 0x005464a0) = (int32_t)st.rand();   // case 1 threshold
    RE_GLOBAL(int32_t, 0x005464a4) = (int32_t)st.rand();   // case 2/3 threshold

    // The review's second claim (g_ClockPauseCount_5bd960 = 1 skips the timeGetTime
    // branch) stays a documented ceiling: 0043149e/004314c2 do CALL [0x006007b0]
    // (winmm timeGetTime, the wall clock) and store timeGetTime() - g_ClockBaseTick_
    // 5bd968 into fort+0x130, which is INSIDE the compared st.buf; the two sides run
    // microseconds apart, so the store is per-side varying by definition (NONDET/FAIL,
    // and the same reason DamageAttribution_UpdateLastAttacker 0x0043ca70 keeps its
    // clock-pinned path here). The clock-pinned paths of both are armed instead.
    st.call<Fn>(self, (int32_t)st.range(0, 4), st.rand());
}

// Fortress_RenderRockMeshAndShadow (0x00431710, thiscall ECX=this, bare RET;
// pack asm 0x00431710-0x00431b2f read THIS session). Pins that gate the D3D
// heavy calls OFF: flags(+0x14) bit 0x100 CLEARED + unk7784(+0x7784)!=0
// (render block 0x00431896-aa -> both exits at 0x00431ab5 skip the whole
// Execute/SetTransform/SetRenderState/DrawIndexedPrimitive chain), and
// shadowRenderer467c(+0x467c)=NULL skips CFortressShadowRenderer_-
// UpdateAndRender 0x004d1b30. Camera at 0x005bde80 -> st.buf with [0] (target
// fortress) != this, so Explore_RenderActiveFortressOverlays 0x004a6a10 is
// skipped, while the eye triple cam+0x70/74/78 stays random (dist2 gate +
// shadow arg stack). g_nRockQuality_5be1b8: modes 0/1 pin 2 (0x0043175d JZ
// skips lighting), other modes pin 0/1 so the dist2 chain runs and CALL
// 0x004308f0 (self-tested above, needs the verts/normals/count pins) fires on
// the C0 arm. mp byte 0x005b8868 = 0, skip-terrain byte 0x005b7888 = 0 pin
// the lighting gate open (0x0043176b-83); the double constant at 0x0053bdc8
// is .rdata (never written). Fog object block: [0x005be600] mode, the two
// hw-fog dwords 0x005be610/0x005be61c pinned 0 so 0x004317ef/fd pass, then
// mode 2 = the ftol ramp chain (tx/xform+0x9c, tz/+0xa4, g_ShadowDistBase/-
// Scale, g_ShadowRamp 0x005be640 filled, cap [0x005be604] + 0x60 arm random)
// and mode 5 = the 0xffffffff/0 vertex loop; [0x005be600] 0/1 with
// fieldB0(+0xb0)!=-1 jumps past both (0x004317cd/e1). mode 0: fieldB0 = -1
// (0x00431757 JZ -> render gate).
// M145-4 device mocks for the render-gate arm (the st_sky.cpp:927 pattern). Every
// call in 0x00431710 pushes the OBJECT as arg1 and has no ADD ESP after it (asm
// THIS session at 004318d1/8f1/9ad/9bd/9d3/9e1/9f0/1a84/1a91/1aa1/1aaf) -> stdcall,
// callee pops; unused vtable slots stay 0 so an extra/renumbered call faults (IP 0)
// instead of passing quietly. The stubs record a tag + their arguments into the
// st.buf recorder, which the harness compares byte for byte.
//   [0x005fd48c] slot +0x20 Execute(dev, [0x005be634], [0x005b719c], 2)   4 args
//   [0x005fd490] slot +0x68 (dev, 1, self+0x6c)                            3 args
//                 slot +0x64 (dev, 1, *(matNode+0x08))                     3 args
//                 slot +0x5c (dev, state, val) x5 then x3 after the draw    3 args
//                 slot +0x78 (dev, 4, 2, +0x3da4, +0x3da8, +0x3dbc, n*3, 8) 8 args
static uint32_t *s588_rec;
static uint32_t s588_recn;
static void s588_put(uint32_t v) { if (s588_rec && s588_recn < 0x70) s588_rec[s588_recn++] = v; }
static int32_t __attribute__((stdcall)) s588_dev_20(void *d, uint32_t a, uint32_t b, uint32_t c)
{ s588_put(0x5F303244u); s588_put((uint32_t)(uintptr_t)d); s588_put(a); s588_put(b); s588_put(c); return 0; }
static int32_t __attribute__((stdcall)) s588_rc_68(void *d, uint32_t a, void *b)
{ s588_put(0x5F383644u); s588_put((uint32_t)(uintptr_t)d); s588_put(a); s588_put((uint32_t)(uintptr_t)b); return 0; }
static int32_t __attribute__((stdcall)) s588_rc_64(void *d, uint32_t a, uint32_t b)
{ s588_put(0x5F343644u); s588_put((uint32_t)(uintptr_t)d); s588_put(a); s588_put(b); return 0; }
static int32_t __attribute__((stdcall)) s588_rc_5c(void *d, uint32_t st, uint32_t v)
{ s588_put(0x5F433544u); s588_put((uint32_t)(uintptr_t)d); s588_put(st); s588_put(v); return 0; }
// +0x78 (00431a57-a85): PUSH 0x8 / n*3 / +0x3dbc / +0x3da8 / +0x3da4 / 0x2 / 0x4 / dev
// = EIGHT args (RET 0x20). The first version of this stub declared nine, and its
// stdcall RET popped 4 bytes too many: the caller's frame shifted, so the ORIGINAL
// side died on a call through address 0 while the rebuilt side (different frame
// layout) survived - the asymmetry that pointed here.
static int32_t __attribute__((stdcall)) s588_rc_78(void *d, uint32_t a, uint32_t b, uint32_t c,
                                                  uint32_t e, uint32_t f, uint32_t g, uint32_t h)
{
    s588_put(0x5F383744u); s588_put((uint32_t)(uintptr_t)d); s588_put(a); s588_put(b);
    s588_put(c); s588_put(e); s588_put(f); s588_put(g); s588_put(h);
    return 0;
}
// slot index = byte offset / 4
static uint32_t s588_vtDev[9] = {
    0, 0, 0, 0, 0, 0, 0, 0, (uint32_t)(uintptr_t)&s588_dev_20,        // +0x20
};
static uint32_t s588_vtRc[31] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    (uint32_t)(uintptr_t)&s588_rc_5c,                                 // +0x5c idx 23
    0,
    (uint32_t)(uintptr_t)&s588_rc_64,                                 // +0x64 idx 25
    (uint32_t)(uintptr_t)&s588_rc_68,                                 // +0x68 idx 26
    0, 0, 0,
    (uint32_t)(uintptr_t)&s588_rc_78,                                 // +0x78 idx 30
};
static uint32_t s588_objDev[1] = { (uint32_t)(uintptr_t)&s588_vtDev[0] };
static uint32_t s588_objRc[1]  = { (uint32_t)(uintptr_t)&s588_vtRc[0] };
static char s588_matName[] = "S588MAT";
static char s588_texName[] = "S588TEX";

RE_SELFTEST(0x00431710, "Fortress_RenderRockMeshAndShadow", 250)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    uint8_t *p = (uint8_t *)self;

    void *pVerts = st.buf(1, 8 * 0x20);
    void *pNorms = st.buf(2, 8 * 3 * sizeof(float));
    st.fill(pVerts, 8 * 0x20);
    *(void **)(p + 0x3da4) = pVerts;
    *(void **)(p + 0x3db0) = pNorms;
    *(int32_t *)(p + 0x3da8) = (int32_t)st.range(0, 8);   // both loop arms

    uint8_t *cam = (uint8_t *)st.buf(3, 0x80);
    st.fill(cam, 0x80);
    *(uint32_t *)(cam + 0x00) = (uint32_t)(uintptr_t)st.buf(4, 8); // != self
    RE_GLOBAL(uint32_t, 0x005bde80) = (uint32_t)(uintptr_t)cam;

    *(uint32_t *)(p + 0x14)   &= ~0x100u;       // render gate closed
    *(uint32_t *)(p + 0x7784)  = 1u;            // second gate condition too
    *(void   **)(p + 0x467c)   = NULL;          // no shadow renderer

    g_bMultiplayerMode_5b8868 = 0;
    g_bSkipTerrainRender_5b7888 = 0;

    int mode = (int)st.range(0, 5);
    *(int32_t *)(p + 0xb0) = (mode == 0) ? -1 : (int32_t)st.range(0, 20);
    RE_GLOBAL(int32_t, 0x005be1b8) = (mode <= 1) ? 2 : (int32_t)st.range(0, 1);
    int32_t fogMode;
    if (mode == 2)      fogMode = 2;
    else if (mode == 3) fogMode = 5;
    else if (mode == 0) fogMode = (int32_t)st.range(0, 1);   // irrelevant, b0=-1
    else                fogMode = (st.range(0, 1) ? 2 : 5);
    RE_GLOBAL(int32_t, 0x005be600) = fogMode;
    RE_GLOBAL(int32_t, 0x005be604) = (int32_t)st.range(0, 1); // cap arm
    g_n_5be610 = 0;
    g_n_5be61c = 0;
    g_ShadowDistBase  = (float)((int32_t)((int32_t)st.range(0, 1000) - 500)) / 4.0f;
    g_ShadowDistScale = (float)((int32_t)st.range(1, 64)) / 8.0f;
    for (int i = 0; i < 0x60; ++i)
        g_ShadowRamp[i] = st.rand() & ((st.range(0, 1) ? 0xffu : 0x1ffu));

    // ---- M145-4: the two blocks the review row leaves untested ----
    // rArm 2 opens the OVERLAY leg 0x00431720-0x00431730 ([*0x005bde80] == self AND
    // cam+0x38 == 0 -> CALL 0x004a6a10), rArm 3 opens the RENDER GATE
    // 0x00431896-0x00431ab2 (flags 0x100 set, +0x7784 == 0) with the device mocks
    // above plus a material/texture registry the two lookups 0x004d43c0/0x004d4420
    // find. The shadow interior 0x00431abf-0x00431b27 stays a documented ceiling:
    // CFortressShadowRenderer_UpdateAndRender 0x004d1b30 carries its own
    // RE_SELFTEST_SKIP row (st_renderqueue.cpp:33, "ProjectShadowVerticesToTerrain
    // 0x004d1f60 + device Execute"), and its +0x467c object shape is not read in
    // this lane - the guard at 0x00431ab5 itself runs in every arm.
    uint32_t rArm = st.index % 5;   // 3 = Execute leg on/off by chance, 4 = Execute pre-set (off)
    uint8_t *ovl = NULL;
    s588_rec = NULL; s588_recn = 0;
    if (rArm == 2) {
        *(uint32_t *)(cam + 0x00) = (uint32_t)(uintptr_t)self;   // 00431720 CMP ECX,ESI
        *(int32_t  *)(cam + 0x38) = 0;                           // 00431727 TEST
        ovl = (uint8_t *)st.buf(6, 0x620);
        int32_t **arr = (int32_t **)ovl;                         // slot array
        uint8_t *comp = ovl + 0x20;
        arr[0] = (int32_t *)comp;
        *(int32_t  *)(comp + 0x15c) = 0;        // selectionFlags: no 0x00472760 call
        *(uint32_t *)(comp + 0x1a8) = 0x5555u;  // pass 1 (004a6a59) clears this to 0
        // pulseState1ac > 0 calls 0x00472760, which derefs comp->fortress(+0x3f0)
        // and the power-grid manager unguarded (the first run faulted 50/50 of these
        // cases inside it at 0x0047277a); == 2 derefs comp+0x544 UNGUARDED (004a6ac0).
        // So: 0 with an empty CComponentConduits (count 0, list non-NULL) - pass 2
        // completes and the only write is pass 1's +0x1a8 clear.
        *(int32_t  *)(comp + 0x1ac) = 0;
        *(int32_t  *)(comp + 0x544) = 0;                      // conduits.count
        *(void    **)(comp + 0x548) = arr;                    // conduits.list
        self->componentCount = 1;
        self->components3d90 = (CFortressComponent **)arr;
    } else if (rArm >= 3) {
        *(uint32_t *)(p + 0x14)   |= 0x100u;                    // 00431899 TEST AH,1
        *(uint32_t *)(p + 0x7784)  = 0;                         // 004318a8
        *(int32_t  *)(p + 0xb0)   = -1;                         // 00431757 JZ: no lighting
        *(int32_t  *)(p + 0xac)   = (int32_t)st.range(0, 7);    // material index EBP
        *(int32_t  *)(p + 0x2a4)  = 0;                          // 0043193b no +4
        *(uint32_t *)(p + 0x2e0) &= ~0x10u;                     // 0043191b -> EBP = +0xac
        s588_rec = (uint32_t *)st.buf(7, 0x200);
        RE_GLOBAL(uint32_t, 0x005fd48c) = (uint32_t)(uintptr_t)&s588_objDev[0];
        RE_GLOBAL(uint32_t, 0x005fd490) = (uint32_t)(uintptr_t)&s588_objRc[0];
        RE_GLOBAL(uint32_t, 0x005be63c) = (uint32_t)(st.range(0, 1)); // 0 -> +0x20 Execute
        RE_GLOBAL(uint32_t, 0x005be634) = (uint32_t)(uintptr_t)s588_matName;
        RE_GLOBAL(uint32_t, 0x005be638) = 0;                     // shadow Execute off
        RE_GLOBAL(uint32_t, 0x005b719c) = (uint32_t)(uintptr_t)&s588_objRc[0];
        uint8_t *mat = (uint8_t *)st.buf(6, 0x14);               // material node
        *(const char **)(mat + 0x00) = s588_matName;             // +0x00 name
        *(uint32_t *)(mat + 0x08)    = 0x11223344u;              // arg of the +0x64 call
        *(void **)(mat + 0x10)       = NULL;                     // next
        RE_GLOBAL(uint32_t, 0x005bdd78) = (uint32_t)(uintptr_t)mat;
        // Every style entry 0..7 gets the same pair of names (the .data table
        // 0x005492a8, stride 0x10: +0x00 material, +0x04 texture), so the lookup
        // succeeds for whatever EBP the gate computes; the nodes below match them.
        for (uint32_t k = 0; k < 8; ++k) {
            *(uint32_t *)(uintptr_t)(0x005492a8u + k * 0x10u)
                = (uint32_t)(uintptr_t)s588_matName;
            *(uint32_t *)(uintptr_t)(0x005492acu + k * 0x10u)
                = (uint32_t)(uintptr_t)s588_texName;
        }
        // texture node + its +0x08 chain (see the block below for the arms)
        uint8_t *tex = (uint8_t *)st.buf(5, 0x30);
        *(const char **)(tex + 0x00) = s588_texName;
        *(uint32_t *)(tex + 0x08)    = (uint32_t)(uintptr_t)(tex + 0x10);
        *(void **)(tex + 0x0c)       = NULL;
        *(uint32_t *)(tex + 0x10 + 0x08) = (uint32_t)(uintptr_t)(tex + 0x20);
        *(uint32_t *)(tex + 0x20)    = 0x33445566u;
        // CTextureAsset_FindByName 0x004d4420 walks the head itself; the list is
        // never NULL here (that is what the paired fault at address 0 in the first
        // run showed for the CMaterialAsset-style guard NOT existing in that code),
        // so the "not found" leg is armed with a NON-matching node name instead:
        // the walk stops at node->next == 0 and returns 0 -> 00431975 JZ -> +0xb8 = 0.
        RE_GLOBAL(uint32_t, 0x005bdd7c) = (uint32_t)(uintptr_t)tex;
        if (st.range(0, 1) == 0)
            *(const char **)(tex + 0x00) = s588_matName;      // name mismatch -> miss
        // and the two-link +0x08 chain of 00431977-85: complete, broken at link 1,
        // broken at link 2 (all three store 0 or the far pointer into +0xb8).
        uint32_t chain = st.range(0, 2);
        if (chain == 1) *(uint32_t *)(tex + 0x08) = 0;
        else if (chain == 2) *(uint32_t *)(tex + 0x10 + 0x08) = 0;
    }

    st.call<Fn>(self);
    st.ret(s588_recn);                       // number of recorded vtable dwords
    if (rArm == 2)
        st.ret(ovl ? *(uint32_t *)(ovl + 0x20 + 0x1a8) : 0u);   // comp+0x1a8 after pass 1
}

// CFortress_ProcessControlInputs (0x00432d10, thiscall ECX=this, bare RET;
// pack asm 0x00432d10-0x00432ff8 read THIS session). isActive(+0x4700) random
// (0x00432d1c early RET); propulsion arm: propulsionDirty214(+0x214) and
// g_TickInFrame random - when the gate opens and flags bit 0x100 is set the
// CALL 0x00433000 (self-tested above) runs on the filled struct (FDIV-by-0 is
// flag-only, no fault); controlsLocked1c34(+0x1c34) random (0x00432d5b RET
// past everything). Branch pins: bit 0x80000 always CLEARED (AI arm reaches
// the script VM 0x004b10a0 / obstacle-avoidance 0x00437c30 over live layers),
// bit 0x40000 set except mode 2 (no branch at all). Player gate chain:
// cam(+0x00) = self (mode 3: NULL -> 0x00432f9c), screen byte +0x01 random,
// game-mode byte +0x16 (buffer or NULL), build byte 0x005b7888 random, and
// the modal object: NULL / +0xa0==0 (input block) / +0xa0!=0 (jump straight
// to the cam+0xe8 arm, 0x00432db7->0x00432f28). cam+0xe8 pinned 0 so the
// avoidance call at 0x00432f8f never runs (avoidanceActive1bd8 store does).
// Keys: alt-buffer flag 0x005eeffc = 0 -> CInputMapper_IsKeyDown 0x004e48e0
// (self-tested) reads the raw .data table g_MappedKeyStateTable[vk]; the five
// VKs 0x10/0x25/0x26/0x27/0x28 pinned random 0/1, joystick dword fully random
// (its bits AND 0xff + shifts drive every OR arm). The two FCOMP gates at
// 0x00432e75/0x00432ef9 read f250(+0x250) random from st.fill (NaN arms
// included). g_NetSession_574644 random non-NULL arms the 0x00432f9c tail.
RE_SELFTEST(0x00432d10, "CFortress_ProcessControlInputs", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    uint8_t *p = (uint8_t *)self;

    int mode = (int)st.range(0, 4);
    *(int32_t *)(p + 0x4700) = (mode == 0) ? (int32_t)st.range(0, 1) : 1;
    *(int32_t *)(p + 0x214)  = (int32_t)st.range(0, 1);
    g_TickInFrame            = (int32_t)st.range(0, 1);
    *(int32_t *)(p + 0x1c34) = (mode == 1) ? (int32_t)(st.rand() | 1u) : 0;

    uint32_t uFlags = *(uint32_t *)(p + 0x14) & ~0x00080000u;
    if (mode != 2) uFlags |= 0x00040000u;
    *(uint32_t *)(p + 0x14) = uFlags;

    uint8_t *cam = (uint8_t *)st.buf(1, 0x100);
    st.fill(cam, 0x100);
    *(uint32_t *)(cam + 0x00) = (mode == 3) ? 0u
                                  : (uint32_t)(uintptr_t)self;
    *(uint32_t *)(cam + 0xe8) = 0u;             // no 0x00437c30
    RE_GLOBAL(uint32_t, 0x005bde80) = (uint32_t)(uintptr_t)cam;

    uint8_t *scr = (uint8_t *)st.buf(2, 8);
    st.fill(scr, 8);
    scr[0x01] = (uint8_t)st.range(0, 1);
    RE_GLOBAL(uint32_t, 0x005bbe64) = (uint32_t)(uintptr_t)scr;

    uint8_t *ms = NULL;
    if (st.range(0, 1)) {
        ms = (uint8_t *)st.buf(3, 0x18);
        ms[0x16] = (uint8_t)st.range(0, 1);
    }
    g_pGameModeState_5b78d0 = ms;
    g_bSkipTerrainRender_5b7888 = (uint8_t)st.range(0, 1);

    if (st.range(0, 2) == 0) {                  // 1/3: modal present
        uint8_t *mo = (uint8_t *)st.buf(4, 0xa8);
        st.fill(mo, 0xa8);
        *(uint32_t *)(mo + 0xa0) = (st.range(0, 1) ? st.rand() | 1u : 0u);
        RE_GLOBAL(uint32_t, 0x00573bbc) = (uint32_t)(uintptr_t)mo;
    } else {
        RE_GLOBAL(uint32_t, 0x00573bbc) = 0u;
    }

    g_bUseAltInputBuffer = 0;                   // IsKeyDown -> raw table
    static const uint32_t kVk[5] = { 0x10, 0x25, 0x26, 0x27, 0x28 };
    for (int i = 0; i < 5; ++i)
        g_MappedKeyStateTable[kVk[i]] = (uint8_t)st.range(0, 1);
    g_uJoystickButtons_5eee3c = st.rand();

    if (st.range(0, 1)) {
        uint8_t *sess = (uint8_t *)st.buf(5, 8);
        RE_GLOBAL(uint32_t, 0x00574644) = (uint32_t)(uintptr_t)sess;
    } else {
        RE_GLOBAL(uint32_t, 0x00574644) = 0u;
    }

    st.call<Fn>(self);
}

// CFortress_IntegratePhysicsStep (0x00433660, thiscall ECX=this, bare RET;
// pack asm 0x00433660-0x00433c96 + the rebuilt body fortress.cpp:4545-4884
// read THIS session). Every callee is self-tested and fault-free on random
// floats: CFortress_DampImpactTilt 0x0049db60 (st_world.cpp:6392), the
// FastMath table trio 0x004ada30/0x004adac0/0x004adb20/0x004adb70/0x004ad920
// (st_fastmath.cpp), __ftol 0x005283d0 and WindGrid_SampleAtWorldXZ 0x0045cc30
// (st_world.cpp:238: index ftol'd then clamped 0..0x7f per axis over the fixed
// 0x58c038..0x5ac038 .data grid). The grid is filled per case so the wind-add
// block 0x00433854-72 runs on ordered non-zero pairs and the C3 (zero/NaN)
// arms run on the rest. Field pins needed because the function stores THROUGH
// the history-ring write index: field41c[0](+0x41c) pinned 0..31 keeps BOTH
// the count==31 ring arm (0x00433c6f) and the grow arm, and the slot pair
// field41c[0]/[1] (+0x41c/+0x420) pinned 0..31/0..30 bounds the
// histSpd[wr]/histTurn[wr] stores (0x31c/0x39c, 32 floats each) INSIDE the
// struct - unpinned random wr faults the whole suite. M144-49: the flags
// 0x200 freeze gate 0x00433670 and controlsLocked1c34 (0x00433673) are now
// PINNED open on 3/4 of the draws (see the body) so the integrator and the
// count==31 window actually run; the pinned-open draw keeps everything else
// (knockback countdown 0x16c, script commands 0x2a8/0x2b4, flags2e0 boost
// bit, sinking -2.0f arm, heading/speed NaN and inf through the FSQRT/FDIV
// chains) from st.fill; float FDIV/FSQRT set flags only, no faults. The
// 1/4 forced-freeze draw keeps the freeze block + controlsLocked1c34 DEC arm.
RE_SELFTEST(0x00433660, "CFortress_IntegratePhysicsStep", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    uint8_t *p = (uint8_t *)self;
    *(int32_t *)(p + 0x41c) = (int32_t)st.range(0, 31);
    *(int32_t *)(p + 0x420) = (int32_t)st.range(0, 30);
    // M144-49 review row TRUE: with flags/controlsLocked left to st.fill,
    // (flags & 0x200) == 0 OR controlsLocked1c34 != 0 held on essentially every
    // case, so the freeze early-return 0x0043366d-83 -> 0x00433f6c ran and the
    // whole physics block (incl. the 0x41c==31 window arm) stayed cold.
    // 3/4 of the draws now pin the gate open; 1/4 keeps the freeze leg.
    if (st.range(0, 3) != 0) {
        *(uint32_t *)(p + 0x14) |= 0x200u;             // moving flag (0x00433670)
        *(int32_t *)(p + 0x1c34) = 0;                  // controlsLocked1c34 (0x433673)
    } else {
        *(uint32_t *)(p + 0x14) &= ~0x200u;            // forced freeze arm
    }
    // M144-49 double-rounding discriminator (count==31 arm only): force the
    // turn sum field and the slot being subtracted to the SAME float 2^30
    // (ulp 128) and pin heading/f220 so |turnDelta| <= pi < ulp. The asm
    // rounds T_un = (ld)2^30 + turnDelta at 0x00433ce2 FST / 0x00433ce6 FLD to
    // exactly 2^30, then the 0x00433cf2 FSUB histTurn gives
    // float(2^30 - 2^30) = 0; a single-rounding chain instead keeps turnDelta.
    // +0x428/+0x430 are inside the compared struct buffer.
    int32_t cntPin = *(int32_t *)(p + 0x41c);
    int32_t wrPin  = *(int32_t *)(p + 0x420);          // range 0..30 -> wr+1 1..31
    if (cntPin == 31 && st.range(0, 1) == 0) {
        *(uint32_t *)(p + 0x428) = 0x4B000000u;        // *turnSum428 = 2^30
        *(uint32_t *)(p + 0x39c + (wrPin + 1) * 4) = 0x4B000000u; // histTurn[nwr]
        *(float *)(p + 0x20c) = 1.0f;                  // heading
        *(float *)(p + 0x220) = 2.0f;                  // f220 (bounds turnDelta)
    }
    st.fill(g_WindGridBase_58c038, 0x20000);   // wind grid cells (floats)
    st.call<Fn>(self);
}

// Fortress_RenderAllComponentsAndEffects (0x00431b30, thiscall ECX=this,
// stack pQueue, RET 0x4; pack asm 0x00431b30-0x00431ba8 read THIS session).
// Component loop: +0x3d8c pinned 0..3 (bound re-read at 0x00431b4b is stable,
// the enqueue never touches the fortress, so the NULL-fault arm at 0x00431b5e
// stays unreachable by construction - documented ceiling), +0x3d90 points at
// a 3-entry pointer array parked in the unused hexFlags4784 field block
// (+0x4800), comp->def (+0x54c) -> a def buffer with the MOVSX'd unit-type
// word (+0x48) pinned 0..15 so the bucket index in the callee can never go
// negative. CSceneRenderQueue_EnqueueUnitModelInstance 0x004c7610 (built,
// renderqueue.cpp:237-732; the Ghidra body was read THIS session via fnctx)
// is driven queue-side from st.bufs: queue+0x24 (in_ECX[9]) pinned 0 selects
// the bucket-array arm (queue+0x00); the single-entry arm is UNINIT in the
// original (see the pin note below); the header's data ptr is pre-populated (no CRT alloc),
// count < capacity pins the realloc branch (0x005231c0) off, elem size 8 =
// the exact (pInst, unitType) arg pair so the tail copy never reads past the
// callee's stack args into the pattern fill. Effects: Proj_SubmitRender
// 0x00469cb0 (self-tested st_projectile.cpp:837 - arch->flags |= 0x200200
// skips Render_EnqueueModel cleanly); 0..2 chain nodes stored inside the
// fort's +0x5000 field block, arch at +0x5400. The per-component zeroing of
// +0x44c/+0x51c and the chain walk through +0x00 are the function's own work
// compared here.
RE_SELFTEST(0x00431b30, "Fortress_RenderAllComponentsAndEffects", 200)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, void *);
    CFortress *self = (CFortress *)st.buf(0, sizeof(CFortress));
    st.fill(self, sizeof(CFortress));
    uint8_t *p = (uint8_t *)self;

    uint8_t *comp = (uint8_t *)st.buf(1, 3 * 0x560);
    st.fill(comp, 3 * 0x560);
    uint8_t *defs = (uint8_t *)st.buf(2, 2 * 0x268);
    st.fill(defs, 2 * 0x268);
    for (int i = 0; i < 2; ++i)
        *(uint16_t *)(defs + i * 0x268 + 0x48) = (uint16_t)st.range(0, 15);
    for (int i = 0; i < 3; ++i)
        *(void **)(comp + i * 0x560 + 0x54c) = defs + (i & 1) * 0x268;
    uint32_t *list = (uint32_t *)(p + 0x4800);
    for (int i = 0; i < 3; ++i)
        list[i] = (uint32_t)(uintptr_t)(comp + i * 0x560);
    *(uint32_t *)(p + 0x3d90) = (uint32_t)(uintptr_t)list;
    *(int32_t *)(p + 0x3d8c) = (int32_t)st.range(0, 3);

    uint8_t *queue = (uint8_t *)st.buf(3, 0x28);
    uint8_t *buckets = (uint8_t *)st.buf(4, 16 * 4);
    uint8_t *entry = (uint8_t *)st.buf(5, 6 * 4);
    uint8_t *edata = (uint8_t *)st.buf(6, 16 * 8);
    memset(queue, 0, 0x28);
    for (int i = 0; i < 16; ++i)
        *(uint32_t *)(buckets + i * 4) = (uint32_t)(uintptr_t)entry;
    *(uint32_t *)(queue + 0x00) = (uint32_t)(uintptr_t)buckets;
    *(uint32_t *)(queue + 0x18) = (uint32_t)(uintptr_t)entry;
    // Bucket arm only (queue+0x24 == 0): the single-entry else arm at
    // 0x004c7610 copies from a LOCAL pair where the original only writes
    // local_8[0] = param_1 - the UNINIT probe THIS session saw local_8[1]
    // carry the stack pattern (a5 vs 5a change buffer +0x14), i.e. the 1998
    // else-branch enqueues (pInst, uninitialised stack) for the unitType slot.
    // That arm cannot be matched deterministically and is left untested
    // (RE_NOTES s517 note; no change to renderqueue.cpp in this chunk).
    *(uint32_t *)(queue + 0x24) = 0u;
    *(uint32_t *)(entry + 0x00) = (uint32_t)(uintptr_t)edata;
    *(uint32_t *)(entry + 0x04) = st.range(0, 2);          // count
    *(uint32_t *)(entry + 0x08) = 8u;                      // elem size
    *(uint32_t *)(entry + 0x0c) = st.range(3, 8);          // cap (> count)
    *(uint32_t *)(entry + 0x10) = 4u;                      // grow step
    *(uint32_t *)(entry + 0x14) = 0u;                      // zero-on-grow flag

    uint8_t *arch = p + 0x5400;
    st.fill(arch, 0x9c);
    *(uint32_t *)(arch + 0x04) |= 0x00200200u;             // not-rendered
    int nProj = (int)st.range(0, 2);
    uint8_t *n0 = p + 0x5000, *n1 = p + 0x5230;
    *(uint32_t *)(p + 0xd4) = (nProj == 0) ? 0u
                                  : (uint32_t)(uintptr_t)n0;
    if (nProj > 0) {
        *(uint32_t *)(n0 + 0x000) = (nProj >= 2) ? (uint32_t)(uintptr_t)n1 : 0u;
        *(uint32_t *)(n0 + 0x144) = (uint32_t)(uintptr_t)arch;
    }
    if (nProj >= 2) {
        *(uint32_t *)(n1 + 0x000) = 0u;
        *(uint32_t *)(n1 + 0x144) = (uint32_t)(uintptr_t)arch;
    }

    st.call<Fn>(self, queue);
}

// CFortress_Rebuild3DMeshAndPerimeter (0x00430c40, thiscall ECX=this, stack
// bUnusedFlag, RET 0x4; pack asm 0x00430c40-0x00430df7 read THIS session).
// All three fortress-callees are self-tested in this file: 0x0042f940 (line
// 3781), 0x00430a80 (line 203) and 0x0042fc00 (line 3872) - the fixture below
// is the 0x0042fc00 blob/spiral/noise/Crt_Rand recipe reused, so the earlier
// I109 "NOT TESTABLE" claim (this file lines 152-154) is superseded. Pins:
// shadowRenderer467c(+0x467c) NULL -> CFortressShadowRenderer_InitAndBuild-
// ExecuteBuffer 0x004d1ab0 (live D3D, st_renderqueue.cpp:31) never called;
// g_bDebugLogFlags_574b4c bit 0 random arms the debug hex-map dump (32 rows,
// CRT_sprintf 0x00528320 after s515_seedRand set the CRT TLS/ptd, and the
// no-op NullSub_DebugLogStub 0x00404200 - see the 0x0042f4d0 comment);
// name2ed(+0x2ed) stays the empty string, fortIndex(+0x24) 0 (memset).
// The fort is a file-STATIC (not st.buf): 0x0042f940/0x0042fc00 store fresh
// heap pointers inside the struct and those differ per side, so results are
// compared as st.ret counts + FNV-1a hashes over the bytes reached THROUGH
// each side's own hull/mesh pointers (same pattern as the 0x0042fc00 test);
// st.ignore covers the SmartHeap control .data. Blobs stay closed under the
// triangle-corner refs; the +0x4784 mask ring is recomputed for real by
// 0x004359c0 inside 0x0042f940 (all square-adjacent ring cells neighbour the
// blob -> non-zero mask, no -1 index reaches pass 3).
static uint8_t s_0c40Fort[0x6784] __attribute__((aligned(16)));
static uint8_t s_0c40Noise[0x1b94 + 4 * 0x18 + 4 * 33 * 4 + 4 * 128];
static uint8_t s_0c40Pix[4][128 * 2];
static uint64_t s_m136o_fnv(const uint8_t *b, size_t n)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 0x100000001b3ull; }
    return h;
}

RE_SELFTEST(0x00430c40, "CFortress_Rebuild3DMeshAndPerimeter", 60)
{
    typedef void (__attribute__((thiscall)) *Fn)(CFortress *, int32_t);
    memset(s_0c40Fort, 0, sizeof s_0c40Fort);      // heap slots NULL -> entry frees see NULL
    uint8_t *p = s_0c40Fort;
    *(void **)(p + 0x467c) = NULL;

    // Blob shapes limited to the ones the 0x0042f940 hull walk handles without
    // faulting (single + 2x2, the proven pair from that test above): an empty
    // grid (the 0x0042fc00 test's "bottom-only" mode) faults INSIDE that walk
    // at 0x0042f9de - 13/60 and 18/60 runs both showed it, all cases faulting
    // IDENTICALLY on the original side at that address (never a rebuilt-only
    // difference, and below the WEAK threshold); the empty-hull arm therefore
    // stays a documented ceiling here rather than a mode.
    int mode = (int)st.range(0, 1);
    int ax = 16, az = 16, bx = 16, bz = 16;
    if (mode == 1) { ax = az = 10; bx = bz = 11; }          // 2x2 blob
    for (int x = ax; x <= bx; ++x)
        for (int z = az; z <= bz; ++z) {
            uint32_t v = 0x10000u | ((uint32_t)st.range(0, 0xffff) << 16);
            if (st.range(0, 2) == 0) v |= 0x100000u;        // crater arm
            if (st.range(0, 1) == 0) v |= 0x80000u;         // fortified arm
            *(uint32_t *)(p + 0x5784 + ((size_t)x * 32 + (size_t)z) * 4) = v;
        }
    for (int x = ax - 1; x <= bx + 1; ++x)
        for (int z = az - 1; z <= bz + 1; ++z)
            *(uint32_t *)(p + 0x4784 + ((size_t)x * 32 + (size_t)z) * 4) = 0x3fu;
    for (int k = 0; k < 64; ++k) {                  // spiral tables (zero in image)
        int dx = (k % 7) - 3, dz = (k / 7) - 4;
        ((uint8_t *)(uintptr_t)0x005b89c8u)[k] = (uint8_t)(((dz + 8) << 4) | (dx + 8));
        ((float *)(uintptr_t)0x005b7be8u)[k] = (float)k * 3.5f;
    }
    *(float *)(uintptr_t)0x005b7ce4u = 100.0f;

    uint8_t *ctx = s_0c40Noise;
    memset(ctx, 0, sizeof s_0c40Noise);
    uint8_t *bitmaps = ctx + 0x1b94;
    uint8_t *rows = bitmaps + 4 * 0x18;
    for (int L = 0; L < 4; ++L) {
        uint8_t *lay = ctx + 0x1b24 + L * 0x1C;
        *(int16_t *)(lay + 0x00) = 0;
        *(int16_t *)(lay + 0x02) = 0;
        *(void **)(lay + 0x0C) = bitmaps + L * 0x18;
        *(void **)(bitmaps + L * 0x18 + 0x14) = rows + L * 33 * 4;
        for (int r = 0; r < 33; ++r)
            *(uint8_t **)(rows + L * 33 * 4 + r * 4) = s_0c40Pix[L] + (size_t)r * 128;
        for (size_t q = 0; q < sizeof s_0c40Pix[L]; ++q)
            s_0c40Pix[L][q] = (uint8_t)st.rand();
    }
    g_pUiLayoutData_5b1a5c = ctx;
    *(float *)(p + 0x1c18) = 100.0f;                // radius (0043016c FDIV)
    g_bDebugLogFlags_574b4c = (uint8_t)(st.range(0, 1) ? 1 : 0);
    s515_seedRand(st);
    st.ignore(0x0056f900, 0x540);                   // SmartHeap control + stats

    st.call<Fn>((CFortress *)p, (int32_t)st.range(0, 1));

    // Hull (0x0042f940 output at +0x3d98/+0x3d9c, read by 0x00430a80):
    int32_t nHull = *(int32_t *)(p + 0x3d98);
    st.ret(nHull);
    st.ret(*(uint32_t *)(p + 0x4680));              // hullTransformed4680
    if (nHull < 0) nHull = 0;
    if (nHull > 256) nHull = 256;
    const uint8_t *hv = *(const uint8_t **)(p + 0x3d9c);
    st.ret(hv ? s_m136o_fnv(hv, (size_t)nHull * 8) : 0ull);
    if (hv != NULL && nHull > 0) {                  // first hull pair, both axes
        st.ret(*(uint32_t *)&((const float *)hv)[0]);
        st.ret(*(uint32_t *)&((const float *)hv)[1]);
    }
    st.ret(*(uint32_t *)(p + 0x1c18));              // radius recomputed by 0x00430a80

    // Rock mesh (0x0042fc00 output): same clamped FNV comparison as that test.
    int32_t nVert = *(int32_t *)(p + 0x3da8);
    int32_t nTri = *(int32_t *)(p + 0x3db4);
    st.ret(nVert); st.ret(nTri);
    st.ret(*(int32_t *)(p + 0x3dac));               // vertCap
    st.ret(*(int32_t *)(p + 0x3db8));               // rockMeshBaseTri
    if (nVert < 0) nVert = 0;
    if (nVert > 600) nVert = 600;
    if (nTri < 0) nTri = 0;
    if (nTri > 1200) nTri = 1200;
    const uint8_t *vv = *(const uint8_t **)(p + 0x3da4);
    const uint8_t *nn = *(const uint8_t **)(p + 0x3db0);
    const uint8_t *ii = *(const uint8_t **)(p + 0x3dbc);
    uint64_t h = 0xcbf29ce484222325ull;
    if (vv) for (size_t i = 0; i < (size_t)nVert * 0x20; ++i) { h ^= vv[i]; h *= 0x100000001b3ull; }
    if (nn) for (size_t i = 0; i < (size_t)nVert * 12; ++i) { h ^= nn[i]; h *= 0x100000001b3ull; }
    if (ii) for (size_t i = 0; i < (size_t)nTri * 6; ++i) { h ^= ii[i]; h *= 0x100000001b3ull; }
    st.ret(h);
}

// Not armable; both stay blind-but-skipped so headless_audit stops re-serving
// them. Blockers are the call sites in the pack asm of THIS session.
// RE_SELFTEST_SKIP(0x00431be0): Fortress_UpdateComponentsAndPowerDistribution destroys/rebuilds live game-heap objects: CFortressComponent_Dtor 0x0043f730 + Mem_Free 0x00523220 on component list slots (0x00431c37-44 and 0x0043219f-a7 on comp+0x444), Proj_SpawnEffect 0x00466e50 at 0x00431d29 needs the projectile free/active pools plus the shield-dome archetype 0x005afd30, SoundAccumChannel 0x005221c0 / SoundSetChannelPos 0x005223c0 the live sound manager (0x005b78c8), CFortressComponent_UpdateTick 0x00440850 / RepairHealth 0x00442fb0 / ApplyDamage 0x00442e30 walk component model instances, and CPowerGridManager_DistributePowerAndEnergy 0x00443610 the power-grid heap; body ASM-CHECKED in full (fortress.cpp:4028-4279, pack asm this session).
// RE_SELFTEST_SKIP(0x00432a90): CFortress_UpdateTick is the per-frame orchestrator: Fortress_ScanNearbyFortresses 0x004323c0 / Fortress_ScanNearbyWorldStructures 0x00432870 walk the live global entity lists (0x00432b15/1c), the effect loop 0x00432c97-cc8 runs Proj_UpdatePhysicsStep 0x004675a0 / Proj_UpdateLifetime 0x00469840 / Proj_DeactivateAndReturnToPool 0x00466590 over the projectile pool, CGameEntity_BroadcastTransformUpdateByDistanceLOD 0x00406c80 / InterpolateNetTransform 0x00406660 / CNetEntityProxy_SendOpcode_20 0x004025b0 need a live net proxy, it calls the skipped 0x00431be0 body unconditionally at 0x00432c35, and DIV EDI at 0x00432b05 faults on sensorScanMs1d5c == 0; body ASM-CHECKED in full (fortress.cpp:5452-5594, pack asm this session).

// ---------------------------------------------------------------------------
// M136o batch-1, final chunk (session 519): the two CFortressInfluenceGrid
// walkers and the floatstone upgrade/downgrade pair. Grid layout
// (fortress.cpp:6348): +0x00 nodeArray (CDynArray*), +0x08 cells [32][32]
// (0x00434e9c MOV EBX,[ESI+EAX*4+8] with EAX = row SHL 0x5 + col).
// Node 0x10 (shared_structs.h:654): +0 pEntries (CDynArray, stride 8),
// +4 refCount, +8 mergedInto, +0xc markedForDelete.

// CFortressInfluenceGrid_RemoveUnitInfluence (0x004352e0, thiscall ECX=grid,
// stack pUnit, RET 4 - 0x0043560a c20400). NO allocation anywhere in the body:
// pass 1 removes the unit from every node (FindUnitIndex 0x00435620 CALL at
// 0x00435334, CDynArray_RemoveAt 0x00435230 CALL at 0x00435342), zeroes
// pMergedInto (0x0043534d) and marks nodes whose entry count is 0
// (0x00435359-62); pass 2 merges duplicate entry sets (0x0043545a-0x0043549a:
// per entry of A a B entry with equal pUnit AND C3-equal-or-unordered fValue,
// FLD/FCOMP + TEST AH,0x40 at 0x00435466-71; counts must match at 0x0043544c);
// pass 3 rewrites the 32x32 cells through pMergedInto (0x004354cb-0x004354f1);
// pass 4 frees MARKED nodes (free chain 0x0043555a-0x00435583 - the only heap
// calls, 0x00523220) and compacts the node array with --i/--curTotal re-test
// (0x004355ec-0x004355fd). Arms 0-2 stay mark-free (per-node sentinel entries
// keep the multisets distinct) so those cases run clean on st.buf memory
// only; arms 3/4 take the marked path, where both sides fault inside the
// original CRT free (the SmartHeap heap is never initialised in the self-test
// process - st_d3dapp.cpp:508/1071), comparing everything written before it.
RE_SELFTEST(0x004352e0, "CFortressInfluenceGrid_RemoveUnitInfluence", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, CFortressComponent *);
    uint8_t *grid = (uint8_t *)st.buf(0, 0x1008);       // CFortressInfluenceGrid
    SInfluenceListNode *nodes =
        (SInfluenceListNode *)st.buf(1, 4 * sizeof(SInfluenceListNode));
    CDynArray *heads = (CDynArray *)st.buf(2, 4 * sizeof(CDynArray));
    uint8_t *naRaw = (uint8_t *)st.buf(3, 0x100);       // node-array hdr + slots
    CDynArray *nodeArr = (CDynArray *)naRaw;
    uint32_t *slots = (uint32_t *)(naRaw + 0x80);
    uint8_t *entRaw = (uint8_t *)st.buf(4, 4 * 0x80);   // entry bytes per node
    CFortressComponent *pUnit = (CFortressComponent *)(uintptr_t)0x00770000u;

    int arm = (int)st.range(0, 4);
    int nNode = (arm == 0) ? (int)st.range(0, 4) : (int)st.range(1, 4);

    *(void **)(grid) = (arm == 0) ? NULL : (void *)nodeArr;
    nodeArr->pData = slots;
    nodeArr->nCount = nNode;
    nodeArr->nElemSize = 4;
    nodeArr->nCapacity = 16;
    nodeArr->nGrowBy = 4;
    nodeArr->bZeroInit = (int32_t)st.range(0, 1);
    for (int k = 0; k < nNode; ++k)
        slots[k] = (uint32_t)(uintptr_t)&nodes[k];

    int cr[3], cc[3];                                   // 3 random cells
    for (int i = 0; i < 3; ++i) {
        cr[i] = (int)st.range(0, 31);
        cc[i] = (int)st.range(0, 31);
        uint32_t v = (nNode == 0) ? 0u
            : (uint32_t)(uintptr_t)&nodes[(int)st.range(0, (uint32_t)(nNode - 1))];
        *(uint32_t *)(grid + 0x08 + (cr[i] * 32 + cc[i]) * 4) = v;
    }

    for (int k = 0; k < nNode; ++k) {
        nodes[k].pEntries = &heads[k];
        nodes[k].nRefCount = (int32_t)st.range(1, 4);
        nodes[k].pMergedInto = NULL;
        nodes[k].bMarkedForDelete = 0;
        heads[k].pData = entRaw + k * 0x80;
        heads[k].nElemSize = (int32_t)sizeof(SInfluenceEntry);
        heads[k].nCapacity = 8;
        heads[k].nGrowBy = 4;
        heads[k].bZeroInit = (int32_t)st.range(0, 1);
        SInfluenceEntry *ent = (SInfluenceEntry *)heads[k].pData;
        int cnt = 0;
        uint32_t fbits;
        if (arm == 3 && k == 0) {           // empties -> marked -> free faults
            cnt = 1;
            ent[0].pUnit = pUnit;
            fbits = st.rand();
            memcpy(&ent[0].fValue, &fbits, 4);
        } else if (arm == 4 && k < 2) {     // duplicate sets -> merge -> faults
            cnt = 2;                        // NaN pair exercises C3-unordered
            ent[0].pUnit = (CFortressComponent *)(uintptr_t)0x02200001u;
            ent[1].pUnit = (CFortressComponent *)(uintptr_t)0x02200002u;
            fbits = 0x7fc00000u;
            memcpy(&ent[0].fValue, &fbits, 4);
            fbits = 0x40800000u;
            memcpy(&ent[1].fValue, &fbits, 4);
        } else {                            // distinct by sentinel entry
            cnt = (int)st.range(2, 5);
            ent[0].pUnit = (CFortressComponent *)(uintptr_t)(0x01100000u + k);
            fbits = 0x40800000u + (uint32_t)k * 0x00100000u;
            memcpy(&ent[0].fValue, &fbits, 4);
            for (int i = 1; i < cnt; ++i) {
                ent[i].pUnit = (CFortressComponent *)(uintptr_t)
                    (0x02200000u + st.range(0, 3));
                fbits = (st.range(0, 7) == 0) ? 0x7fc00000u : st.rand();
                memcpy(&ent[i].fValue, &fbits, 4);
            }
            if (arm == 2 && k == 0)
                ent[1].pUnit = pUnit;       // present, node stays non-empty
        }
        heads[k].nCount = cnt;
    }

    st.call<Fn>(grid, pUnit);
    for (int k = 0; k < nNode; ++k) {       // buffers are also diffed per byte
        st.ret(nodes[k].nRefCount);
        st.ret(nodes[k].bMarkedForDelete);
        st.ret((uint32_t)(uintptr_t)nodes[k].pMergedInto);
        st.ret(heads[k].nCount);
        const SInfluenceEntry *ent = (const SInfluenceEntry *)heads[k].pData;
        for (int i = 0; i < 8; ++i) {
            st.ret((uint32_t)(uintptr_t)ent[i].pUnit);
            st.ret(*(const uint32_t *)&ent[i].fValue);
        }
    }
    st.ret(nodeArr->nCount);
    for (int s = 0; s < 16; ++s)
        st.ret(slots[s]);
    for (int i = 0; i < 3; ++i)
        st.ret(*(uint32_t *)(grid + 0x08 + (cr[i] * 32 + cc[i]) * 4));
}

// CFortress_UpgradeFloatstone (0x00435d00, thiscall ECX=fort, plain RET -
// 0x00435dcd c3). Gates checked by this test: core +0xbc NULL -> 0
// (0x00435d17/0x00435d20), busy i1f4 +0x1f4 != 0 -> 0 (0x00435d26), and
// MOVSX word [def +0x48] with def = [core +0x54c] (0x00435d32-38) >= 12
// (CMP EDI,0xc JGE 0x00435d3f) -> 0; i1f4 is NOT rewritten on those arms.
// Arms 3/4 pass the gates: the four stores 0 to core +0x3dc/0x3e0/0x3e4/0x3e8
// (0x00435d45-69, each re-reading fort+0xbc) land BEFORE the teardown, and the
// CFortressComponent_Dtor call (fortress.cpp:552 RE_FUNC -> the ORIGINAL
// 0x0043f730 machine code at 0x00435d7b on BOTH sides, no hooks in the
// self-test) faults on the zeroed core buffer (NULL back-pointer deref /
// Mem_Free 0x00523220 of a st.buf pointer, heap uninitialised) - both sides
// fault the same way and the comparison covers the pre-fault buffer state.
// Mem_Alloc(0x6a0) 0x00523420 (0x00435d8f), the def table
// 0x00435da7 LEA ECX,[EDX*8+0x576988] (= g_aUnitDefs + (tier+1)*0x268) and
// CompCtor 0x0043dce0 stay unreachable in this process (see the skip note for
// 0x00434e80: the heap faults); the body there was ASM-CHECKED in full.
RE_SELFTEST(0x00435d00, "CFortress_UpgradeFloatstone", 300)
{
    typedef uint8_t (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x800);
    uint8_t *core = (uint8_t *)st.buf(1, 0x700);
    uint8_t *def = (uint8_t *)st.buf(2, 0x100);
    int arm = (int)st.range(0, 4);

    *(void **)(fort + 0xbc) = (arm == 0) ? NULL : (void *)core;
    *(int32_t *)(fort + 0x1f4) = (arm == 1) ? (int32_t)st.range(1, 7) : 0;
    if (arm != 0) {
        *(void **)(core + 0x54c) = (void *)def;
        int32_t tier;
        if (arm == 2)
            tier = (int32_t)st.range(12, 30000);              // >= 12: refuse
        else if (st.range(0, 1))
            tier = (int32_t)st.range(0, 11);                  // pass, signed
        else
            tier = -(int32_t)st.range(0, 3000);               // MOVSX negative
        *(int16_t *)(def + 0x48) = (int16_t)tier;
        *(uint32_t *)(core + 0x3dc) = 0xa5a5003cu;
        *(uint32_t *)(core + 0x3e0) = 0xa5a500e0u;
        *(uint32_t *)(core + 0x3e4) = 0xa5a500e4u;
        *(uint32_t *)(core + 0x3e8) = 0xa5a500e8u;
    }

    st.ret((int)st.call<Fn>(fort));
    st.ret(*(int32_t *)(fort + 0x1f4));
    st.ret(*(uint32_t *)(core + 0x3dc));
    st.ret(*(uint32_t *)(core + 0x3e0));
    st.ret(*(uint32_t *)(core + 0x3e4));
    st.ret(*(uint32_t *)(core + 0x3e8));
    st.ret((uint32_t)(uintptr_t)*(void **)(core + 0x54c));
}

// CFortress_DowngradeFloatstone (0x00435de0, thiscall ECX=fort, plain RET -
// 0x00435ec7 c3). Same shape as 0x00435d00: core +0xbc NULL -> 0
// (0x00435df7/0x00435e00), busy i1f4 != 0 -> 0 (0x00435e06), then EDI is
// loaded from core +0x5d4 (0x00435e12) and CFortress_CanDowngradeFloatstone
// (0x0043ad40, self-tested above at :2007; its body re-read THIS session at
// fortress.cpp:9896: NULL core or tier == 8 -> 3) returns 3 -> 0
// (CMP EAX,0x3 / JZ 0x00435e22) - arm 2 arms tier 8 with i1f4 = 0 and nothing
// else touched. Arms 3/4: tier 0..7 with the CanDowngrade fixture (same
// globals as its own test: dist grid 0x005bc4f0, tier radii 0x00576850 stride
// 0x268, hexFlags self+0x5784 bit 0x10000, hexGrid self+0x2d88) returns 0/1/2
// -> the four stores 0 to core +0x3dc..0x3e8 (0x00435e28-52) land, then the
// dtor 0x0043f730 (RE_FUNC original code on both sides, CALL 0x00435e64) and
// Mem_Free 0x00523220 fault as in the Upgrade test above. i1f4 is cleared at
// 0x00435ea9 only AFTER the ctor - never reached here; DEC EDI + the
// 0x00435e90 LEA (g_aUnitDefs 0x00576988, (tier-1)*0x268) and the
// 0x0043adf0 TrimHexes call at 0x00435eaf likewise stay behind the faulting
// Mem_Alloc(0x6a0) at 0x00435e78.
RE_SELFTEST(0x00435de0, "CFortress_DowngradeFloatstone", 300)
{
    typedef uint8_t (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x6784);     // same size as :2007
    uint8_t *core = (uint8_t *)st.buf(1, 0x700);
    float *distGrid = (float *)(uintptr_t)0x005bc4f0u;   // 32x32 floats
    float *radii = (float *)(uintptr_t)0x00576850u;      // stride 0x268/tier
    int arm = (int)st.range(0, 4);

    *(void **)(self + 0xbc) = (arm == 0) ? NULL : (void *)core;
    *(int32_t *)(self + 0x1f4) = (arm == 1) ? (int32_t)st.range(1, 7) : 0;
    if (arm != 0) {
        *(int32_t *)(core + 0x5d4) = (arm == 2) ? 8 : (int32_t)st.range(0, 7);
        *(uint32_t *)(core + 0x3dc) = 0xa5a5003cu;
        *(uint32_t *)(core + 0x3e0) = 0xa5a500e0u;
        *(uint32_t *)(core + 0x3e4) = 0xa5a500e4u;
        *(uint32_t *)(core + 0x3e8) = 0xa5a500e8u;
        // CanDowngrade fixture (mode-2 style of its own test): arm 2 skips it
        // (tier 8 returns 3 before the grids); arm 3 flags no hex (returns 0),
        // arm 4 flags hexes outside the tier radius (returns 1, or 2 when the
        // hex also holds a component).
        for (int t = 0; t <= 8; ++t)
            radii[t * 0x268 / 4] = st_randF(st, -10, 60);
        for (int i = 0; i < 1024; ++i) {
            distGrid[i] = st_randF(st, -60, 80);
            uint32_t *flag = (uint32_t *)(self + 0x5784) + i;
            int32_t *hex = (int32_t *)(self + 0x2d88) + i;
            *flag = (arm == 4 && st.range(0, 3) == 0) ? 0x10000u : 0u;
            *hex = (arm == 4 && st.range(0, 15) == 0) ? 1 : 0;
        }
        if (arm >= 3) {   // force the radius comparison: small radii, big dists
            for (int t = 0; t <= 7; ++t)
                radii[t * 0x268 / 4] = -20.0f;
            for (int i = 0; i < 1024; ++i)
                distGrid[i] = 50.0f;
        }
    }

    st.ret((int)st.call<Fn>(self));
    st.ret(*(int32_t *)(self + 0x1f4));
    st.ret(*(int32_t *)(core + 0x5d4));
    st.ret(*(uint32_t *)(core + 0x3dc));
    st.ret(*(uint32_t *)(core + 0x3e0));
    st.ret(*(uint32_t *)(core + 0x3e4));
    st.ret(*(uint32_t *)(core + 0x3e8));
}

// Not armable; stays blind-but-skipped so headless_audit stops re-serving it.
// RE_SELFTEST_SKIP(0x00434e80): CFortressInfluenceGrid_AddUnitInfluenceToHex allocates on EVERY path - the existing-node arm CALLs Mem_Alloc 0x00523420 at 0x00434eb3 (PUSH 0x10) and the empty-cell arm at 0x00434f9d, plus CDynArray_Create 0x0040f900 at 0x00434ede/0x00434fb5, CDynArray_InsertAt 0x00409c40 (realloc 0x005231c0 in the 0x0043517f-93 node-array growth), Mem_Free 0x00523220 on the old node's entry chain at 0x00434f6c/0x00434f75/0x00434f7e and the duplicate-node free at 0x00435135-47; the self-test process never initialises the SmartHeap heap (st_d3dapp.cpp:508/1071 precedent, s517's both-side CRT faults at 0x00525cc5), so every case would fault at 0x00523420 = BAD. A st.buf-only grid fixture is impossible because the function stores fresh heap node pointers into the compared cells and the node array. Body ASM-CHECKED in full (fortress.cpp:6384-6538, pack asm this session); no C++-vs-asm discrepancy beyond unreachable-OOB guards already noted there (0x00434f56 CMP EBX,[EAX] and the 0x0043508c/0x0043521c getter derefs are unguarded in the original).

// CFortress_CheckFortressAvoidance (0x00438250, thiscall ECX=fort,
// (SAngleInterval *intervals [E+4], int32_t nMode [E+8]), RET 8 - 004387c9).
// Walks the fortress entity list at 0x00574c80 (.data head, next-link +0x00 -
// 004387b4 MOV EBX,[EBX]), carves wedges via AngleIntervalList_SubtractWedge
// 0x004396c0 (REBUILT: C++ on this side, original machine code on the orig
// side, intervals in st.buf slot 2 = the caller's SUB-ESP 0x180 array analog).
// Fixture: chain n0(slot1) -> n3(slot3) -> fort(slot0) -> n4(slot4) -> NULL,
// fort itself in the chain arms the ==self skip (0043826f). Randomised: pos
// +0x1fc/+0x200, heading +0x20c, vel +0x23c/+0x240, f250 (+0x250),
// +0x254/+0x264, team +0x2a0, flags2e0 (self gets bit 0x200000 sometimes -
// 00438294 gate; nodes get bits 0x1/0x2 - 004382a6/aa), weight +0x1b98 (exact
// ties and NaN pairs - 004382c5-dd right-of-way), radius scale +0x1b9c (pinned
// nonzero: FDIV 00438411/19), radius +0x1c18, +0x4700/+0x14&0x80000 arbitration
// gate, f250 ties forced by copying (004382ef-02 skip rule). nMode 1/2 arms the
// team-equality gate (0043827b) and the third-party cone mask (004384b3-02,
// incl. the FADD/FADD tdy-never-squared quirk at 00438512-16). Tuning globals
// 0x00589abc..ac + wedge angles 0x00589b00/b04 read ZERO in the image (runtime
// data, Ghidra read_memory 0x00589abc THIS session) -> pinned per case like the
// 0x00437d00 hazard-scan test does for 0x00589aec..
// AUDIT FIX (s520, fortress.cpp): the f250 tie-break used !x87_c0c3() which
// ALSO skips on exact speed ties; the asm skips only on strict ABOVE
// (C0=0 && C3=0, 004382f5 FCOMP / 004382fd TEST AH,0x41 / JZ 004387b4).
// Not armed: nothing here - no heap, no IAT, all callees deterministic
// (FastMath_Atan2/AngleDelta/NormalizeAngle + 0x004396c0 are self-tested).
RE_SELFTEST(0x00438250, "CFortress_CheckFortressAvoidance", 300)
{
    typedef int (__attribute__((thiscall)) *Fn)(void *, void *, int32_t);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *n0   = (uint8_t *)st.buf(1, 0x4800);
    void      *iv = st.buf(2, 0x180);          // SAngleInterval[32], zeroed
    uint8_t *n3   = (uint8_t *)st.buf(3, 0x4800);
    uint8_t *n4   = (uint8_t *)st.buf(4, 0x4800);

    *(void **)(uintptr_t)0x00574c80u = (void *)n0;
    *(void **)(n0 + 0x00) = (void *)n3;
    *(void **)(n3 + 0x00) = (void *)fort;
    *(void **)(fort + 0x00) = (void *)n4;
    *(void **)(n4 + 0x00) = NULL;

    int32_t teamSelf = (int32_t)st.range(0, 2);
    *(int32_t *)(fort + 0x2a0) = teamSelf;
    *(int32_t *)(fort + 0x2e0) =
        ((int32_t)st.range(0, 1) ? 0x00200000 : 0) | (int32_t)st.range(0, 3);
    *(uint32_t *)(fort + 0x14) = (st.range(0, 1) == 0) ? 0x00080000u : 0u;
    *(float *)(fort + 0x1b98) = st_randF(st, -5, 5);
    *(float *)(fort + 0x1b9c) = st_randF(st, 0.5f, 3.0f);   // never 0 (FDIV)
    *(float *)(fort + 0x1c18) = st_randF(st, 0, 3);
    *(float *)(fort + 0x1fc)  = st_randF(st, -20, 20);
    *(float *)(fort + 0x200)  = st_randF(st, -20, 20);
    *(float *)(fort + 0x20c)  = st_randF(st, -3.2f, 3.2f);
    *(float *)(fort + 0x23c)  = st_randF(st, -4, 4);
    *(float *)(fort + 0x240)  = st_randF(st, -4, 4);
    float fSelfV = st_randF(st, -4, 4);
    *(float *)(fort + 0x250)  = fSelfV;
    *(float *)(fort + 0x254)  = st_randF(st, 0.1f, 4);
    *(float *)(fort + 0x264)  = st_randF(st, 0.1f, 4);
    *(void **)(fort + 0x4700) = (st.range(0, 1) == 0) ? (void *)(uintptr_t)0x11110000u
                                                      : NULL;
    uint8_t *node[3] = { n0, n3, n4 };
    for (int i = 0; i < 3; ++i) {
        uint8_t *nd = node[i];
        *(int32_t *)(nd + 0x2a0) = (int32_t)st.range(0, 2);
        *(uint32_t *)(nd + 0x2e0) = st.rand() & 0x300007u;   // bits 0/1 + 2e0 misc
        *(uint32_t *)(nd + 0x14) = (st.range(0, 1) == 0) ? 0x00080000u : 0u;
        // weight: random, exact self-tie, or a NaN pair (unordered C3 arms)
        int wsel = (int)st.range(0, 5);
        if (wsel == 0)
            *(float *)(nd + 0x1b98) = *(const float *)(fort + 0x1b98);
        else if (wsel == 1)
            *(uint32_t *)(nd + 0x1b98) = 0x7fc00000u;        // +NaN
        else if (wsel == 2)
            *(uint32_t *)(fort + 0x1b98) = 0x7fc80000u;      // self NaN now
        else
            *(float *)(nd + 0x1b98) = st_randF(st, -5, 5);
        *(float *)(nd + 0x1c18) = st_randF(st, 0, 3);
        *(float *)(nd + 0x1fc)  = st_randF(st, -20, 20);
        *(float *)(nd + 0x200)  = st_randF(st, -20, 20);
        *(float *)(nd + 0x20c)  = st_randF(st, -3.2f, 3.2f);
        *(float *)(nd + 0x23c)  = st_randF(st, -4, 4);
        *(float *)(nd + 0x240)  = st_randF(st, -4, 4);
        // f250: random or exact tie with self (004382ef-02 skip rule)
        if (st.range(0, 3) == 0)
            *(float *)(nd + 0x250) = fSelfV;
        else
            *(float *)(nd + 0x250) = st_randF(st, -4, 4);
        *(void **)(nd + 0x4700) = (st.range(0, 1) == 0) ? (void *)(uintptr_t)0x11110000u
                                                        : NULL;
    }

    // tuning globals (runtime data; zero in the image) pinned per case
    *(float *)(uintptr_t)0x00589abcu = st_randF(st, 4, 900);    // avoid max distSq
    *(float *)(uintptr_t)0x00589ac0u = st_randF(st, 0.25f, 3);  // dist scale
    *(float *)(uintptr_t)0x00589ac4u = st_randF(st, 0.25f, 3);  // turn scale
    *(float *)(uintptr_t)0x00589ac8u = st_randF(st, 0.25f, 3);  // decel scale
    *(float *)(uintptr_t)0x00589accu = st_randF(st, 0.05f, 2);  // cone scale
    *(float *)(uintptr_t)0x00589b00u = st_randF(st, 0, 3.1f);   // wedge angle A
    *(float *)(uintptr_t)0x00589b04u = st_randF(st, 0, 3.1f);   // wedge angle B

    int32_t nMode = (int32_t)st.range(1, 2);
    st.ret(st.call<Fn>(fort, iv, nMode));
    st.ret(*(int32_t *)(fort + 0x2a0));
    st.ret(*(uint32_t *)(fort + 0x2e0));
}

// CFortress_UpdateObstacleAvoidanceSteering (0x00437c30, thiscall ECX=fort,
// (int32 bTerrain [E+4], bFortress [E+8], bHazards [E+0xc]), RET 0xc -
// 00437cf7). The 32-record SAngleInterval array (SUB ESP,0x180 at 00437c30)
// is st.buf slot 2; the entry loop 00437c60-6a zeroes ONLY each record's
// nActive dword at +0x08 (stride 0xc) - the +0x00/+0x04 floats keep the
// fixture value. Entry also zeroes +0x1ba8/+0x1bac/+0x1bb0 (00437c42/4c/56).
// The three TEST gates (00437c6c/8a/a8) call CheckTerrain 0x004387d0,
// CheckFortress 0x00438250 (armed above) and CheckHazards 0x00437d00
// (self-tested); bAnyDynamic = (1ba8!=0 || 1bb0!=0) ? 1 : 0 (00437cc6-dd -
// the TERRAIN trigger 1bac is NOT part of it), then Apply 0x00439260.
// Fixture pins the scanned lists so every callee stays inside st.buf:
// entity head 0x00574c80 = one fortress node (arms 438250 through the glue),
// active-combat list 0x005acc40 = NULL (437d00 entry test -> 0), terrain
// chunk CDynArray 0x005b7538 = NULL (4387d0 nObs=0; its scriptF1ba0 FDIV and
// swept-box stores stay in fort), editor wireframe flag 0x00574b48 = 0.
// Tuning floats 0x00589abc..acc + wedge 0x00589b00/b04 + 0x00589ae4/ae8
// pinned (zero in the image, runtime data). Randomised fort fields incl.
// avoidanceActive1bd8 read by Apply.
RE_SELFTEST(0x00437c30, "CFortress_UpdateObstacleAvoidanceSteering", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *, int32_t, int32_t, int32_t);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *node = (uint8_t *)st.buf(1, 0x4800);
    void      *iv = st.buf(2, 0x180);

    *(void **)(uintptr_t)0x00574c80u = (void *)node;
    *(void **)(node + 0x00) = NULL;
    *(float *)(node + 0x1b9c) = st_randF(st, 0.5f, 3.0f);   // self scan FDIV guard
    *(void **)(uintptr_t)0x005acc40u = NULL;      // hazard list
    *(void **)(uintptr_t)0x005b7538u = NULL;      // terrain chunk CDynArray
    *(int32_t *)(uintptr_t)0x00574b48u = 0;       // wireframe editor flag

    *(float *)(fort + 0x1fc)  = st_randF(st, -10, 10);
    *(float *)(fort + 0x200)  = st_randF(st, -10, 10);
    *(float *)(fort + 0x20c)  = st_randF(st, -3.2f, 3.2f);
    *(float *)(fort + 0x23c)  = st_randF(st, -4, 4);
    *(float *)(fort + 0x240)  = st_randF(st, -4, 4);
    *(float *)(fort + 0x250)  = st_randF(st, -4, 4);
    *(float *)(fort + 0x254)  = st_randF(st, 0.1f, 4);
    *(float *)(fort + 0x264)  = st_randF(st, 0.1f, 4);
    *(float *)(fort + 0x1b9c) = st_randF(st, 0.5f, 3.0f);
    *(float *)(fort + 0x1ba0) = st_randF(st, 0.5f, 3.0f);
    *(float *)(fort + 0x1ba4) = st_randF(st, 0.5f, 3.0f);
    *(float *)(fort + 0x1c18) = st_randF(st, 0, 3);
    *(int32_t *)(fort + 0x1bd8) = (int32_t)st.range(0, 2);
    *(int32_t *)(fort + 0x2a0) = (int32_t)st.range(0, 2);
    // result dwords get nonzero junk so the entry zeroing is observable
    *(int32_t *)(fort + 0x1ba8) = 0xa5a51ba8;
    *(int32_t *)(fort + 0x1bac) = 0xa5a51bac;
    *(int32_t *)(fort + 0x1bb0) = 0xa5a51bb0;
    // interval records: nActive zeroed by the entry loop, floats randomised
    for (int i = 0; i < 32; ++i) {
        *(uint32_t *)((uint8_t *)iv + i * 12 + 0x00) = st.rand();
        *(uint32_t *)((uint8_t *)iv + i * 12 + 0x04) = st.rand();
        *(int32_t  *)((uint8_t *)iv + i * 12 + 0x08) = (int32_t)st.range(0, 2);
    }
    // entity node: enough scalar fields for the 438250 walk to run its body
    *(void **)(node + 0x00) = NULL;
    *(int32_t *)(node + 0x2a0) = (int32_t)st.range(0, 2);
    *(uint32_t *)(node + 0x2e0) = st.rand() & 0x300007u;
    *(float *)(node + 0x1c18) = st_randF(st, 0, 3);
    *(float *)(node + 0x1fc)  = st_randF(st, -15, 15);
    *(float *)(node + 0x200)  = st_randF(st, -15, 15);
    *(float *)(node + 0x20c)  = st_randF(st, -3.2f, 3.2f);
    *(float *)(node + 0x23c)  = st_randF(st, -4, 4);
    *(float *)(node + 0x240)  = st_randF(st, -4, 4);
    *(float *)(node + 0x250)  = st_randF(st, -4, 4);

    *(float *)(uintptr_t)0x00589abcu = st_randF(st, 4, 900);
    *(float *)(uintptr_t)0x00589ac0u = st_randF(st, 0.25f, 3);
    *(float *)(uintptr_t)0x00589ac4u = st_randF(st, 0.25f, 3);
    *(float *)(uintptr_t)0x00589ac8u = st_randF(st, 0.25f, 3);
    *(float *)(uintptr_t)0x00589accu = st_randF(st, 0.05f, 2);
    *(float *)(uintptr_t)0x00589b00u = st_randF(st, 0, 3.1f);
    *(float *)(uintptr_t)0x00589b04u = st_randF(st, 0, 3.1f);
    *(float *)(uintptr_t)0x00589ae4u = 1.0f;      // terrain braking/swept-box
    *(float *)(uintptr_t)0x00589ae8u = 1.0f;

    st.call<Fn>(fort, (int32_t)st.range(0, 1), (int32_t)st.range(0, 1),
                (int32_t)st.range(0, 1));
    st.ret(*(int32_t *)(fort + 0x1ba8));
    st.ret(*(int32_t *)(fort + 0x1bac));
    st.ret(*(int32_t *)(fort + 0x1bb0));
}

// CFortress_TrimHexesOutsideFloatstoneRadius (0x0043adf0, thiscall ECX=fort,
// no args, plain RET - 0043aeba). Gate +0xbc core NULL (0043adf3-dff).
// Scans hexFlags +0x5784 bit 0x10000 (0043ae22, row stride 0x80 bytes, col
// +4) against the float grid at 0x005bc4f0 (0043ae11 MOV EDI,0x5bc4f0,
// walk END 0043ae7b CMP EDI,0x5bc570 = base + 0x80; s520 read) and
// fort+0xc4 boundaryRadius_c4 (float pointer, 0043ae30/38/3e - the FORT
// slot, not the core's). Selection keeps dist > radius AND dist > current max, both
// x87 C0-gates (0043ae42/4f TEST AH,0x41 - strict greater only); the exit
// test 0043ae83 is C3 (max == 0.0f OR unordered ends the scan) and otherwise
// CALLs CFortress_DestroyHexAndCheckCalving 0x0042e340 and rescans.
// Arms: 0 core NULL; 1 radius huge (first gate never passes); 2 radius
// -1000 with all dists negative (first gate passes, second gate dist > 0.0
// never fires - negative max is impossible because max starts at +0.0f);
// 3 exactly one flagged hex at dist EXACTLY 0.0 with radius -1.0 (selection
// rejected by the C3 equal in the second compare, max stays 0 -> exit);
// 4 random dists incl. NaN slots with huge radius (NaN skips both C3-gates);
// 5 ARMED (M145-5, closes the review gap): radius 10.0f with all-positive
// dists -> the scan selects the max, the exit test passes (0043ae8e not
// taken) and CALL 0x0042e340 at 0x0043aea5 fires, then the rescan loop.
// The destroy-and-rescan chain, ASM READ THIS SESSION (0x0042e340 generic
// path 0042e5b9-0042f49a, RET 0x1c): hex = [arg1]<<5 + [arg1+4] flags index;
// flag bit 0x10000 gate 0042e5c1; wall-clock store fort+0x52c 0042e5ee-612
// (PAUSE-PIN g_ClockPauseCount_5bd960=1 + g_ClockPausedAt_5bd964 fixed stamp
// kills the timeGetTime NONDET - the Q91 cure proven in the 0x0043b4f0 test);
// t4784[cell]=0 -> table[0]=0x0080 (Ghidra read 0x00546358 THIS session:
// bytes 80 00) -> bit 0x80 SET -> 0042e638, grid[cell]=0 -> JZ 0042e884;
// flag without 0x80000 -> 0042e8a1 JZ 0042ea56 -> arg2==0 -> 0042ea7f float
// drift (fort+0x1c28/0x4ec-0x4f4/0x1d68-0x1d70, all st.buf), CALLs 0x0046e1b0
// (0xff) at 0042eb75, 0x0042f4d0 at 0042eb7f which CLEARS bit 0x10000
// (AND 0xffe60000, 0042f518 - the rescan TERMINATES), 0x00435660 at 0042eb91,
// then the 6-neighbour walk (0042f2ad/f305: recurse at 0042f39f only for
// neighbours with 0x10000 set AND flag&0xffff==0, so every cleared cell is
// final - O(1024) destroys max per case). Fault risk nil: the 0042e68a
// FMUL [EDI] fault needs grid[cell] nonzero (0x0043b4f0's pinned probes);
// grid stays 0 here. [0x00574644] and [0x00574b4c] both 0 at startup (Ghidra
// read THIS session) so the 0x004023e0/402400/4024a0 event legs and the
// 0x00404200 print stay skipped. flag[16*32+16] pinned 0: (col,row)==(16,16)
// takes the crater branch 0042e353+ instead. All observables (flag array,
// dist grid 0x005bc4f0, fort float drift + clock cell 0x52c) sit in the
// compared buffers/globals.
RE_SELFTEST(0x0043adf0, "CFortress_TrimHexesOutsideFloatstoneRadius", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *core = (uint8_t *)st.buf(1, 0x700);
    float   *pool = (float *)st.buf(2, 0x40);
    float *dist = (float *)(uintptr_t)0x005bc4f0u;    // 32x32, row stride 0x80
    uint32_t *flag = (uint32_t *)(fort + 0x5784);
    int arm = (int)st.range(0, 5);

    *(void **)(fort + 0xbc) = (arm == 0) ? NULL : (void *)core;
    float rad = (arm == 2) ? -1000.0f
              : (arm == 3 ? -1.0f : (arm == 5 ? 10.0f : 1e9f));
    pool[0] = rad; pool[1] = rad;
    // 0043ae30 MOV EAX,[ESP+0x14] = FORT, 0043ae38 MOV EAX,[EAX+0xc4]:
    // the float* lives at FORT+0xc4 (boundaryRadius_c4), same field
    // ValidateHexAction reads - NOT core+0xc4 (s520 fixture fix: writing
    // core+0xc4 left fort+0xc4 = 0 and 0043ae3e FCOMP [EAX] faulted).
    if (arm != 0)
        *(float **)(fort + 0xc4) = pool + (int)st.range(0, 1);

    for (int i = 0; i < 1024; ++i) {
        flag[i] = (st.range(0, 3) == 0) ? 0x10000u : 0u;
        // arm 5 keeps flags at exactly 0x10000: the destroy path's 0x80000
        // branch (0042e8a1) leads to the calving float block, not needed.
        if (arm != 5 && st.range(0, 7) == 0)
            flag[i] |= 0x00080000u;
        if (arm == 2)
            dist[i] = st_randF(st, -60, -1);
        else if (arm == 4 && st.range(0, 5) == 0)
            *(uint32_t *)&dist[i] = 0x7fc00000u;      // +qNaN
        else if (arm == 5)
            dist[i] = st_randF(st, 20, 80);           // all > radius 10.0f
        else
            dist[i] = st_randF(st, -60, 80);
    }
    if (arm == 5) {
        flag[16 * 32 + 16] = 0u;                     // never the (16,16) crater branch
        g_ClockPauseCount_5bd960 = 1;                // Q91 clock cure (see header)
        g_ClockPausedAt_5bd964 = 0x00ABCD34;
    }
    if (arm == 3) {
        for (int i = 0; i < 1024; ++i) { flag[i] = 0u; dist[i] = -50.0f; }
        int k = (int)st.range(0, 1023);
        flag[k] = 0x10000u;
        dist[k] = 0.0f;
    }

    st.call<Fn>(fort);
    // scan-visible snapshot pins (the function writes only stack slots + the
    // hex, so the buffers plus these scalars are the whole observable state)
    st.ret((int32_t)flag[0]);
    st.ret((int32_t)dist[0]);
}

// CFortress_PruneUnfortifiedPerimeterHexes (0x0043b4f0, thiscall ECX=fort,
// no args, plain RET - 0043b7b8). do {} while (removed byte [E-9]): four
// quadrant sweeps over the 32x32 grids (Q1 rows 0..15 x cols 0..15
// 0043b500-9f, Q2 rows 31..16 0043b5a7, Q3 0043b655, Q4 0043b703; cell
// index EDI = row*0x20 + col into hexFlags +0x5784, bit 0x10000 gate
// 0043b50a). The CMP 0x10 + CMP EBX,EBP pair (0043b517-1e) only excludes
// hex (16,16), which no quadrant range can produce - the "row==16 &&
// col==16" guard in the C is dead in all four loops (kept, ASM-CHECKED).
// CALL CFortress_ValidateHexAction(this_,hex,0,0,0,1,1) (0043b539, RET
// 0x18) == 5, AND hexGrid +0x2d88 cell == 0 (0043b543), AND flags bit
// 0x80000 clear (0043b54e), AND (g_auHexTopologyTable_546358[hexFlags4784
// +0x4784 cell] & 0x100) == 0 (0043b55b-72) -> CALL 0x0042e340
// DestroyHexAndCheckCalving + set the removed byte.
// Fixture keeps ValidateHexAction (self-tested separately) away from 5
// wherever a Destroy could fire (0x00546358 word values read with Ghidra
// THIS session: idx 1 = 0x02cd bit 0x80 CLEAR, idx 5 = 0x0180 bits 0x80
// AND 0x100 SET):
//   arm 0: flags +0x14 bit 0x400 CLEAR -> validate returns 0 at its first
//          gate (fortress.cpp:5757) for every hex;
//   arm 1: bit 0x400 set, all +0x4784 cells = 1 -> delete branch refuses
//          (topology 0x80 gate) -> 1; absent cells -> 1 too;
//   arm 2: all cells = 5 (0x80 lets delete run), the six fixed probe hexes
//          (15,16),(15,15),(16,15),(17,16),(16,17),(15,17) pinned with
//          flag 0x10000 AND hexGrid nonzero (both orderings and both
//          probe semantics -> never the "lone hex" 1), not busy
//          (13c/148 = 0) -> validate reaches 5; flagged targets keep
//          hexGrid==0 and mostly get bit 0x80000 SET -> prune stops at
//          the 0x80000 test (0043b54e);
//   arm 3: like arm 2 but 0x80000 CLEAR -> the chain reaches the table
//          word 0x0180 (& 0x100 != 0, 0043b55b-72) and stops.
// Out-of-range cells (row/col 0 or 31, produced by the quadrant bounds)
// hit validate's bounds gate -> 0 and are covered.
// NOT ARMED: the CALL 0x0042e340 arms and the retry backedge 0043b7ae -
// DestroyHexAndCheckCalving reaches CALL [0x006007b0] timeGetTime (wall
// clock -> NONDET) and its effect-list callees 0x0046b6e0/0x0046e1b0
// corrupt the game (W11 A/B plan, RE_NOTES s514-516); that is also why
// 0x0042e340 itself carries a RE_SELFTEST_SKIP row. The old claim "the
// gates above keep bRemovedAny = 0" is FALSE (session 550, Q91 hunt):
// arm 1 reaches the CALL - validate returns 5 for the cell-32 hexes, and
// table[32] = 0x2AC4 (Ghidra read of 0x00546398 THIS session; the old
// "reads 0x0000" note above was wrong): bit 0x100 CLEAR, so prune's gate
// 0043b56a/72 passes, and bit 0x80 SET, so destroy takes its non-crater
// branch (grid == 0 skips the component block). Destroy first stores a
// wall-clock dword at fort+0x52c (0042e5ee-612) before the paired fault:
// destroy's 6-neighbour recursion (0042f303 block) enters a pinned probe
// hex (grid value 1 used as a component pointer) and 0042e68a FMUL dword
// ptr [EDI] reads address 1 (last reported original fault PC; 77 of 300
// cases). The clock store made the compared cell drift 1-2 ULP between
// sides - see the clock pin in the body.
RE_SELFTEST(0x0043b4f0, "CFortress_PruneUnfortifiedPerimeterHexes", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    uint32_t *flag  = (uint32_t *)(fort + 0x5784);
    uint32_t *grid  = (uint32_t *)(fort + 0x2d88);
    uint32_t *t4784 = (uint32_t *)(fort + 0x4784);
    int arm = (int)st.range(0, 3);

    *(uint32_t *)(fort + 0x14) = (arm == 0) ? 0u : 0x400u;
    *(int32_t *)(fort + 0x13c) = 0;
    *(int32_t *)(fort + 0x148) = 0;
    // s520 fixture fix: idx 1 (0x02cd) DOES have bit 0x80 set - validate
    // ran delete to 5 there and 0x0042e340 fired (NONDET via timeGetTime).
    // idx 32 corrected s550: table[32] = 0x2AC4 (0x00546398), NOT 0x0000 -
    // bit 0x80 SET, bit 0x100 CLEAR, so arm 1 reaches the destroy CALL
    // (its non-crater branch) and the clock pin in the body keeps it clean.
    for (int i = 0; i < 1024; ++i) {
        t4784[i] = (arm == 1) ? 32u : 5u;
        flag[i] = (st.range(0, 3) == 0) ? 0x10000u : 0u;
        if (arm == 2 && flag[i] != 0 && st.range(0, 15) != 0)
            flag[i] |= 0x00080000u;
        grid[i] = 0u;
    }
    static const int prA[6] = { 15, 15, 16, 17, 16, 15 };
    static const int prB[6] = { 16, 15, 15, 16, 17, 17 };
    for (int p = 0; p < 6; ++p) {   // pin probes in both row/col orderings
        int i1 = prA[p] * 32 + prB[p], i2 = prB[p] * 32 + prA[p];
        flag[i1] |= 0x10000u; flag[i2] |= 0x10000u;
        grid[i1] = 1u;        grid[i2] = 1u;
    }
    // Q91 cure (session 550): the arm-1 destroy CALL 0x0042e340 really fires (see the
    // header note), and its first store is the wall clock at fort+0x52c
    // (0042e5ee-612: pause==0 -> timeGetTime [0x006007b0] minus g_ClockBaseTick_5bd968).
    // Buffer compares do not consult st.ignore() (selftest.cpp buffer scan), so pin the
    // clock instead - pause != 0 routes every clock read inside destroy to the fixed
    // stamp, the pre-st_component.cpp:1424-1425 pattern.
    g_ClockPauseCount_5bd960 = 1;            // clock wrapper takes the paused-at slot
    g_ClockPausedAt_5bd964 = 0x00ABCD34;     // fixed stamp: no timeGetTime IAT call

    st.call<Fn>(fort);
    st.ret((int32_t)(flag[496] & 0x10000u));
    st.ret((int32_t)grid[0]);
}

// CFortress_ProcessPendingBuildActions (0x00437210, thiscall ECX=fort, no
// args; epilogue POP EDI/ESI/EBP/EBX + RET after 00437861). Entry ticks
// dword +0x148 and +0x150 (DEC if >0 else store 0, 0043721b-47). Jump
// table 00437894 on dword +0x13c (0043724d-5c; JA for >5 goes straight to
// the unit part 00437625, which EVERY hex exit joins - no early RET).
// Armmix (hex part h0..h7 x unit part u0..u5, all independent):
//   h0 state 0 (caseD_0), h1 state 6..12 (JA), h2 state 1 with 148==0 ->
//   store 0 +0x13c (0043726f), h3 state 1 with 148>0 (JNZ 00437625),
//   h4 state 2/3 with 148>0 (gates 0043727a/3ba), h5 state 2 + 148==0 +
//   flags +0x14 bit 0x400 CLEAR -> CALL 0x00434660 (push order
//   00437291-99, params p2=1,p3=0,p4=1,p5=0) returns 0 at its first gate
//   (neither 6/8/7) -> store 1 +0x13c (00437533), h6 the same for state 3
//   (push order 004373d1-d7, p3=1), h7 state 4/5 with 148>0 (gates
//   0043753e/5b7). The +0x46f4/8/c cost triplet carries junk patterns:
//   validate zeroes them (00434xxx entry) exactly on the h5/h6 arms.
// Unit part: +0x14c==0 -> RET; ==1 (0043787c): +0x150 (POST-tick)==0 ->
// store 0 +0x14c; >=3 -> JNZ RET (0043763b); ==2: +0x168!=0 arms the
// UNGUARDED g_pCameraController_5bde80 deref CMP [cam+0x38],EBX
// (00437641-52; cam pinned to st.buf, +0x38 nonzero -> store 0 +0x14c and
// RET at 00437884); then +0x150!=0 (post-tick) -> RET (00437658).
// NOT ARMED (mutator callees / heap, bodies ASM-CHECKED against the pack
// asm THIS session - fortress.cpp:9320-9616 quotes the 00437xxx orderings
// incl. EDI-before-CALL stores 004372cf/3aa/523, the ftol+DeductResource-
// Cost tail 00437490-4bd and the queue-gap REP MOVSD 00437806-35, no
// discrepancy): validate 6/8/7 success arms -> CFortress_AddOrFortifyHex
// 0x0042daf0 / CFortress_HealHex 0x0042ddd0 (these two call the
// unreversed hex-topology walk 0x00435660 and effect/net callees; both
// carry skip rows from I108 chunk 3), state 4/5 success -> 0x0042e340 /
// 0x0042df80 (timeGetTime CALL [0x006007b0] wall clock -> NONDET, and the
// W11 corruption plan), unit action 2 with +0x150==0 -> CALL 0x004363f0
// then CanPlace-success CALLs Mem_Alloc(0x6a0) 0x00523420 at 004376d0 +
// CompCtor 0x0043dce0 (heap never initialised in this process, the
// 0x00525cc5 precedent from the 0x00434e80 skip note above), and the
// SoundPlayChannel 0x005220f0 branches (cam->+0 == self and live sound
// manager 0x005b78c8 required).
RE_SELFTEST(0x00437210, "CFortress_ProcessPendingBuildActions", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *cam  = (uint8_t *)st.buf(1, 0x400);
    *(void **)(uintptr_t)0x005bde80u = (void *)cam;

    int harm = (int)st.range(0, 7);
    int uarm = (int)st.range(0, 5);
    int32_t hstate, c148;
    switch (harm) {
    case 0:  hstate = 0;                          c148 = (int32_t)st.range(0, 5); break;
    case 1:  hstate = (int32_t)st.range(6, 12);   c148 = (int32_t)st.range(0, 5); break;
    case 2:  hstate = 1;                          c148 = 0; break;
    case 3:  hstate = 1;                          c148 = (int32_t)st.range(1, 9); break;
    case 4:  hstate = (int32_t)st.range(2, 3);    c148 = (int32_t)st.range(1, 9); break;
    case 5:  hstate = 2;                          c148 = 0; break;
    case 6:  hstate = 3;                          c148 = 0; break;
    default: hstate = (int32_t)st.range(4, 5);    c148 = (int32_t)st.range(1, 9); break;
    }
    *(int32_t *)(fort + 0x13c) = hstate;
    *(int32_t *)(fort + 0x148) = c148;
    *(int32_t *)(fort + 0x140) = (int32_t)st.range(1, 30);
    *(int32_t *)(fort + 0x144) = (int32_t)st.range(1, 30);
    *(uint32_t *)(fort + 0x14) = (harm == 5 || harm == 6)
                                   ? (uint32_t)st.rand() & ~0x400u
                                   : (uint32_t)st.rand() | 0x400u;
    *(uint32_t *)(fort + 0x46f4) = 0xa5a546f4u;
    *(uint32_t *)(fort + 0x46f8) = 0xa5a546f8u;
    *(uint32_t *)(fort + 0x46fc) = 0xa5a546fcu;

    int32_t c150, c14c, c168, cam38;
    switch (uarm) {
    case 0:  c14c = 0;                            c150 = (int32_t)st.range(0, 5);
             c168 = 0;                           cam38 = 0; break;
    case 1:  c14c = 1;                            c150 = (int32_t)st.range(0, 5);
             c168 = 0;                           cam38 = 0; break;
    case 2:  c14c = (int32_t)st.range(3, 9);      c150 = (int32_t)st.range(0, 5);
             c168 = (int32_t)st.range(0, 1);      cam38 = (int32_t)st.rand(); break;
    // c150 >= 2: the entry tick DECs it once, and it must stay != 0 so the
    // arms never fall through to CALL 0x004363f0 (s520: c150 == 1 faulted 4
    // both-side cases at 00436421 inside the footprint builder)
    case 3:  c14c = 2;                            c150 = (int32_t)st.range(2, 9);
             c168 = 0;                           cam38 = 0; break;
    case 4:  c14c = 2;                            c150 = (int32_t)st.range(0, 5);
             c168 = 1;                           cam38 = (int32_t)st.range(1, 99); break;
    default: c14c = 2;                            c150 = (int32_t)st.range(2, 9);
             c168 = (int32_t)st.range(0, 1);      cam38 = 0; break;
    }
    *(int32_t *)(fort + 0x150) = c150;
    *(int32_t *)(fort + 0x14c) = c14c;
    *(int32_t *)(fort + 0x168) = c168;
    *(uint32_t *)(cam + 0x38)  = (uint32_t)cam38;
    *(uint32_t *)(cam + 0x00)  = (uint32_t)(uintptr_t)(st.range(0, 1) ? fort : (void *)0x12340000u);

    st.call<Fn>(fort);
    st.ret(*(int32_t *)(fort + 0x13c));
    st.ret(*(int32_t *)(fort + 0x148));
    st.ret(*(int32_t *)(fort + 0x150));
    st.ret(*(int32_t *)(fort + 0x14c));
    st.ret(*(uint32_t *)(fort + 0x46f4));
}

// CFortress_EnforceBudgetTierCap (0x0043ba70, thiscall ECX=fort, no args,
// RET - 0043bc8b). g_NetSession_574644 != NULL -> RET before anything
// (0043ba70-e0). Else: save dwords +0x1d6c/+0x1d70/+0x1d68 (crystal/
// floatstone/ore) to stack slots, ZERO the three fields (0043baa8-b4),
// cost = CALL CFortress_CalculateTotalPointCost 0x0043bc90 (self-tested
// separately; reads the ZEROED pools + the def+0x48/tech tables + the
// 0x005898fc.. hex-cost triplets), cap = 0x00546340 + 4*MOVSX(byte
// +0x1d79) read ONCE into [E-0x10] (0043bac1-cf). cost <= cap -> restore
// the three (0043bc66-7f on every non-net exit). cost > cap: UNGUARDED
// chain +0xbc -> +0x54c -> MOVSX word +0x48 minus 8 (0043badb-eb); while
// cost > cap && tier-8 > 0 (0043baf2/0043bb1b) CALL
// CFortress_DowngradeFloatstone 0x00435de0, re-read +0xbc/+0x54c/+0x48
// (0043bafd-0f) and recalc (0043bb12). Still over: FLD +0x1d74 / FCOMP
// 0.0 / TEST AH,0x41 / JNZ 0043bbef enters the tech loop only while tech
// > 0 strictly: tech -= 1.0f (0043bb4d-5b), strip each component (count
// +0x3d8c re-read 0043bbc0) whose (tech - [0x0053bd64 = -1.0f]) <
// def+0x0c OR unordered (0043bb7c-96 TEST AH,0x1/JZ keep) and def+0x48
// outside [8,12] (word CMPs 0043bb98-a6) -> +0x3dc/0x3e0/0x3e4 = 0,
// +0x444 = 1; recalc (0043bbcd); backedge only while tech > 0 strict
// (0043bbd2-e9). Final pass 0043bbef-0043bc56 strips EVERY out-of-[8,12]
// component unconditionally until cost <= cap; still over -> byte
// +0x1d79 = 0 (0043bc60).
// Arms (image caps table 0x00546340 = {200000,250000,300000,360000,
// 420000,800000} - M098b read; hex-cost triplets keep image values, so
// fortified hexes do not change cost in this process):
//   a0: g_NetSession_574644 pinned non-NULL -> straight RET (fields and
//       the tier byte untouched);
//   a1: cost <= cap (tech 0..2.9, small pools, byte1d79 mostly 0..5 with
//       an occasional negative MOVSX probe) -> save/zero/restore only;
//   a2: cost > cap by techLevel_1d74 = 8.0f (0x0043bc90 fall-through
//       table = 200000) plus a component cost (def +0x10/0x14/0x18
//       float triplet, def+0x48 = 13 OUTSIDE [8,12]), byte1d79 = 0
//       (cap 200000), core def +0x48 = 8 -> fsTier 0 skips the
//       downgrade loop (0043baef JLE); def +0x0c pinned large so the
//       tech loop STRIPS the comp -> recalc drops under cap -> exit at
//       0043bb45 with byte1d79 intact;
//   a3: same but def +0x0c pinned tiny (tech strip never fires): the
//       loop runs until tech <= 0 (start mix 8.0/3.5/1.5/0.0/-0.5/NaN -
//       NaN skips it at 0043bb2e), then the FINAL pass strips every
//       non-[8,12] comp (def+0x48 = 7 arm included) and byte1d79 goes
//       0 only if still over;
//   a4: cost > cap with core def +0x48 in 9..12 -> fsTier > 0:
//       DowngradeFloatstone runs (busy +0x1f4 pinned 0, core +0x5d4
//       pinned != 8 - the CanDowngrade 0x0043ad40 "return 3" arm would
//       leave tier unchanged and the while at 0043baf2 SPINS forever,
//       a hazard of the original too); its teardown faults in the
//       original dtor 0x0043f730 on BOTH sides exactly as in the
//       0x00435de0 self-test (s519), so a4 cases fault identically and
//       are excluded (a4 <= ~1/5 of cases, never all-case BAD).
RE_SELFTEST(0x0043ba70, "CFortress_EnforceBudgetTierCap", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(void *);
    uint8_t *fort     = (uint8_t *)st.buf(0, 0x6784);
    uint8_t *core     = (uint8_t *)st.buf(1, 0x700);
    uint8_t *defCore  = (uint8_t *)st.buf(2, 0x100);
    void   **arr      = (void **)st.buf(3, 0x100);
    uint8_t *compA    = (uint8_t *)st.buf(4, 0x600);
    uint8_t *compB    = (uint8_t *)st.buf(5, 0x600);
    uint8_t *defA     = (uint8_t *)st.buf(6, 0x100);
    uint8_t *defB     = (uint8_t *)st.buf(7, 0x100);
    int arm = (int)st.range(0, 4);

    *(void **)(uintptr_t)0x00574644u =
        (arm == 0) ? (void *)(uintptr_t)0x12340000u : NULL;
    *(void **)(fort + 0xbc)   = (void *)core;      // Enforce >cap deref is
    *(void **)(core + 0x54c)  = (void *)defCore;   // unguarded (0043badb)
    *(int16_t *)(defCore + 0x48) = (int16_t)((arm == 4) ? st.range(9, 12) : 8);
    *(int32_t *)(core + 0x5d4) = (arm == 4)
        ? (int32_t)(st.range(0, 1) ? st.range(9, 12) : st.range(0, 7))
        : (int32_t)st.range(0, 7);
    *(int32_t *)(fort + 0x1f4) = 0;                // Downgrade busy gate

    *(float *)(fort + 0x1d68) = st_randF(st, 0, 500);
    *(float *)(fort + 0x1d6c) = st_randF(st, 0, 500);
    *(float *)(fort + 0x1d70) = st_randF(st, 0, 500);
    if (arm == 2 || arm == 3) {
        *(uint8_t *)(fort + 0x1d79) = 0;           // cap 200000
        // tech start mix: 8.0, 3.5, 1.5, 0.0, -0.5, +qNaN (single uint32
        // view of the float slot per the type-pun rule):
        static const uint32_t techBits[6] = { 0x41000000u, 0x40600000u,
            0x3fc00000u, 0x00000000u, 0xbf000000u, 0x7fc00000u };
        *(uint32_t *)(fort + 0x1d74) = techBits[(int)st.range(0, 5)];
    } else {
        *(uint8_t *)(fort + 0x1d79) =
            (st.range(0, 4) == 0) ? (uint8_t)-(int32_t)st.range(1, 4)
                                  : (uint8_t)st.range(0, 5);
        *(float *)(fort + 0x1d74) = st_randF(st, 0, 2.9f);
    }

    int32_t nComp = (arm == 0) ? (int32_t)st.range(0, 2) : (int32_t)st.range(0, 2);
    arr[0] = (void *)compA;
    arr[1] = (void *)compB;
    *(void **)(fort + 0x3d90) = (void *)arr;
    *(int32_t *)(fort + 0x3d8c) = nComp;
    *(void **)(compA + 0x54c) = (void *)defA;
    *(void **)(compB + 0x54c) = (void *)defB;
    *(int16_t *)(defA + 0x48) = (int16_t)((arm == 3 && st.range(0, 1) == 0) ? 7 : 13);
    *(int16_t *)(defB + 0x48) = (int16_t)(st.range(0, 1) ? 10 : 9);   // inside 8..12
    *(float *)(defA + 0x14)   = st_randF(st, 1, 500);
    *(float *)(defA + 0x10)   = st_randF(st, 0, 50);
    *(float *)(defA + 0x18)   = st_randF(st, 0, 50);
    *(float *)(defA + 0x0c)   = (arm == 2) ? st_randF(st, 20, 1000)
                                           : st_randF(st, -50, -5);
    *(float *)(defB + 0x0c)   = st_randF(st, -50, 1000);
    *(uint32_t *)(compA + 0x3dc) = 0xa5a503dcu;
    *(uint32_t *)(compA + 0x3e0) = 0xa5a503e0u;
    *(uint32_t *)(compA + 0x3e4) = 0xa5a503e4u;
    *(uint32_t *)(compA + 0x444) = 0xa5a50444u;
    *(uint32_t *)(compB + 0x3dc) = 0xa5a513dcu;
    *(uint32_t *)(compB + 0x3e0) = 0xa5a513e0u;
    *(uint32_t *)(compB + 0x3e4) = 0xa5a513e4u;
    *(uint32_t *)(compB + 0x444) = 0xa5a51444u;
    uint32_t *flag = (uint32_t *)(fort + 0x5784);
    for (int i = 0; i < 1024; ++i)
        flag[i] = (st.range(0, 5) == 0) ? 0x00080000u : 0u;

    st.call<Fn>(fort);
    st.ret(*(uint32_t *)(fort + 0x1d74));
    st.ret((int32_t)(int8_t)*(uint8_t *)(fort + 0x1d79));
    st.ret(*(uint32_t *)(fort + 0x1d6c));
    st.ret(*(uint32_t *)(fort + 0x1d70));
    st.ret(*(uint32_t *)(fort + 0x1d68));
    st.ret((int32_t)*(uint32_t *)(compA + 0x444));
    st.ret((int32_t)*(uint32_t *)(compB + 0x444));
}

// Not armable; stays blind-but-skipped so headless_audit stops re-serving it.
// RE_SELFTEST_SKIP(0x0043a690): CFortress_RenderPlacementPowerConduits CALLs CPtrSet_Init 0x00443230 at 0043a69b BEFORE the powerGridMgr +0x3d94 gate (0043a6b6) on EVERY arm, and CPtrSet_Init unconditionally CALLs Mem_Alloc(0x40<<2) 0x00523420 (component.cpp:4252-4259, "no NULL guard on the allocation") - the self-test process never initialises the SmartHeap heap (0x00525cc5 precedent of the 0x00434e80 note above), so every case faults at once = BAD; the +0x3d94-NULL early return additionally CALLs CPtrSet_Destroy 0x004432b0 (Mem_Free 0x00523220, faults the same way). Past that the body CALLs the world.cpp renderers PowerGrid_RenderConduitModelBetweenPoints 0x00472840 (0043aac9) and CFortressComponent_RenderPowerGridConduits 0x00472760 (0043ab37) - the same "needs the renderer" blocker named at the head of this file (0x004cc540). A st.buf-only fixture is impossible: CPtrSet items/adjSet.count come from the heap and the compared cells would hold fresh heap pointers (the 0x00434e80 argument applies verbatim). Body ASM-CHECKED in full this session (pack asm vs fortress.cpp:10883-11052): footprint loop (MOVSX def+0x34 -> offset table 0x00576740 -> data base 0x00548679, SHL 0x4 orientation term 0043a724, rot LUTs 0x00575b67/0x00575567, odd-row nudge 0043a75d-69), the six-adjacency gather with the diagonal parity split 0043a77b-0043a93c, the groupVisited window (REP STOSD zeroes only nGroups dwords 0043a6df-e9; [ESP+EAX*4+0x44] indexing unbounded at 0043a981 - the zeroed-window deviation documented in the C comment stands, original reads stack garbage for gridIdx >= nGroups), per-group FADD chains 0043a9a1-b7, ftol*10.0f HUD stores 0043a9ea-f7 (0x005b6f08/0x005b70f0), the FCOM/FCOMP scale ladder 0043aa01-38 (5.0f 0x40a00000 / 3.0f 0x40400000 / 0.0f), hex-centre 80-bit chain 0043aa3a-9c and the NULL-clamped component loops 0043aad4-0043ab40 all match the asm; no discrepancy to fix.

// RE_SELFTEST_SKIP(0x0043ab60): CFortress_RenderPlacementArcAndArrow runs the unitdef renderers on EVERY arm - the g_DebugDraw (0x00574a60) != 0 branch 0043ac35-0043acb5 Mat4_Multiply 0x00427560 against the global view-projection matrix 0x005b7598 then CALLs UnitDef_RenderFiringArcPreview 0x00473150 and UnitDef_RenderFootprintOrientationArrow 0x004735e0; the ==0 branch 0043acc7-0043ad23 CALLs the same two on the matLocal x this_->matrix(+0x2c) products. Both hit the world.cpp renderer chain (model + D3D device - the 0x004cc540 "needs the renderer" blocker at the head of this file), which faults in the self-test process before any comparable state exists; Euler_ToMatrixZXY/Mat4_Multiply alone are testable but sit above the skip gate. Body ASM-CHECKED in full this session (pack asm vs fortress.cpp:11067-11109): SUB ESP,0xa0 locals (fPos at E-0x80 via 0043ab73 LEA ESI,[ESP+0x2c], Euler at E-0xa0..E-0x90 via 0043abff/0043ac03/0043ac07), the hex-centre 80-bit chain 0043ab77-0043abff (x = FILD(col)*0x0053bd30 + FILD(row&1)*0x00574ca0 - 0x00574ca0*0x0053bd74 with the FSUBP order per 0043abfb-ff; z = 0x00574c7c*0x0053bd74 - FILD(row)*0x00574cf4 0043abbb-c3), fPos[1] = 0x3dcccccd (0.1f) dword store 0043ac07, Euler[0] = 0 dword 0043ac0f, Euler[1] = pi + def+0xdc + g_afOrientationYaw_589b20[nOri] (FLD pi 0043ab91, FADD [ESI+0xdc] 0043abdc, FADD table 0043abec) versus the second Euler = pi + yaw only (0043ac71/0043acf1 - no def offset), Euler[2] = [0x0053bd3c] (0043abf3), and RET 0x10 (0043acc4/0043ad32) all match; no discrepancy to fix.

// M136p batch-2 chunk-2 (session 521). 0x0043be70 CFortress_StartDeathSequence ARMED.
// The two former blockers are both avoidable (pack asm read THIS session):
//  - CALL [0x006007b0] timeGetTime exists ONLY at 0043be9c/0043bec0, each guarded by
//    MOV EAX,[0x005bd960]; TEST EAX,EAX; JZ (0043be86-8d / 0043beb0-b7): with
//    g_ClockPauseCount_5bd960 pinned NON-ZERO every case takes g_ClockPausedAt_5bd964
//    (0043be8f / 0043beb9) and the wall clock never runs (g_ClockBaseTick_5bd968
//    unread as well). The body writes .data globals exactly as the batch-1 tests do.
//  - Crt_Rand 0x005283a0 (0043bf51) is armable with the 0x0043bf80 seeding recipe
//    (st_fortress.cpp:2319-2329): one TlsAlloc index published to the exe CRT global
//    0x00570008, a static 0x74-byte ptd, [ptd+0x14] re-seeded per case plus the
//    crt_srand mirror, so side 0 (original 0x005283a0: seed*214013+2531011,
//    >>16 & 0x7fff) and side 1 (crt bridge) draw the identical stream - the stored
//    self+0x1a4 is compared (the Q51 "hangs" cap is stale, confirmed by the passing
//    0x0043bf80 mode-3 arm).
// Arms: 0043be7e both ways (BL == / != [ESI+0x12d]); in the == arm 0043beda JNC both
// ways (field130 + 0x7530 >= / < uNow); 0043beef JGE both ways (SIGNED self+0x170 vs
// g_nCoreOverloadAlert_5464ac); random flags10 drives the three gates 0043bf02
// (TEST AL,0x1 -> AND 0xc5b011ff), 0043bf12 (TEST AL,0x6 -> AND 0xc5b073ff) and
// 0043bf1d (TEST AH,0x10 - always true after OR DH,0x10 0043befa, AND 0xffb013ff),
// plus the TEST AH,0x1 pair at 0043bf36 that stores +0x1a0 = 1/0.
// Tail 0043bf5c-6f pins coreComponent [self+0xbc] -> st.buf, its +0x54c -> def st.buf,
// def word +0x48 MOVSX - 8 -> self+0x1a8. RET 0x4 (0043bf77) thiscall.
// C-vs-asm check (pack asm vs fortress.cpp:10621-10655): every store/branch quoted in
// that body matches the listing (incl. the byte-store form of +0x12c, the ADD/CMP JNC
// order at 0043bed2-d9 and OR DH,0x10 at 0043befa); no discrepancy to fix.
RE_SELFTEST(0x0043be70, "CFortress_StartDeathSequence", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(uint8_t *, int8_t);
    uint8_t *self = (uint8_t *)st.buf(0, 0x6784);
    st.fill(self, 0x6784);
    uint8_t *core = (uint8_t *)st.buf(1, 0x560);      // +0x54c def slot (0043bf62)
    st.fill(core, 0x560);
    uint8_t *def  = (uint8_t *)st.buf(2, 0x60);       // word +0x48 (0043bf68)
    st.fill(def, 0x60);
    *(void **)(core + 0x54c) = def;
    *(void **)(self + 0xbc)  = core;                  // 0043bf5c MOV EAX,[ESI+0xbc]

    // Crt_Rand seeding recipe (see the block comment above).
    static uint32_t s_ptd[0x1D];
    static int s_tlsIdx = -1;
    if (s_tlsIdx < 0) {
        DWORD i = TlsAlloc();
        s_tlsIdx = (i == TLS_OUT_OF_INDEXES) ? 64 : (int)i;
    }
    *(uint32_t *)(uintptr_t)0x00570008 = (uint32_t)s_tlsIdx;   // exe CRT TLS index
    TlsSetValue((DWORD)s_tlsIdx, &s_ptd[0]);
    s_ptd[0x14 / 4] = st.rand();                               // [ptd+0x14] seed
    crt_srand(s_ptd[0x14 / 4]);                                // crt_compat mirror

    // No wall clock: g_ClockPauseCount_5bd960 != 0 pins the 0043be8f / 0043beb9 arms.
    *(uint32_t *)(uintptr_t)0x005bd960 = 1u;
    uint32_t uNow = st.rand();
    *(uint32_t *)(uintptr_t)0x005bd964 = uNow;                 // g_ClockPausedAt_5bd964
    int32_t alert = (int32_t)st.rand();
    *(int32_t *)(uintptr_t)0x005464ac = alert;                 // g_nCoreOverloadAlert

    uint8_t owner = (uint8_t)st.rand();                        // CMP BL,[ESI+0x12d]
    *(uint8_t *)(self + 0x12d) = owner;
    uint32_t mode = st.range(0, 3);
    int8_t killer;
    if (mode == 0) {                                           // killer != owner arm
        killer = (int8_t)(uint8_t)(owner + 1 + st.range(0, 254));
        *(uint32_t *)(self + 0x130) = st.rand();               // overwritten anyway
    } else if (mode == 1) {                                    // == owner, +0x7530 < now
        killer = (int8_t)owner;
        *(uint32_t *)(self + 0x130) = uNow - 0x7531u;          // ADD -> now-1 < now
    } else {                                                   // == owner, no write
        killer = (int8_t)owner;
        *(uint32_t *)(self + 0x130) = uNow - 0x7530u + st.range(0, 4);
    }
    int32_t d170 = (int32_t)st.range(0, 2);                    // 0,1,2 -> below/equal/above
    *(int32_t *)(self + 0x170) = alert - 3 + d170 * 3;         // 0043beed CMP/JGE
    *(uint32_t *)(self + 0x10) = st.rand();                    // flags10 gate bits
    *(int16_t *)(def + 0x48) = (int16_t)((int32_t)st.range(0, 100) - 40);     // MOVSX - 8 -> +0x1a8

    st.call<Fn>(self, killer);
    st.ret((int32_t)(uint8_t)*(uint8_t *)(self + 0x12c));      // byte stores 0043be80/dc
    st.ret(*(uint32_t *)(self + 0x130));
    st.ret(*(int32_t *)(self + 0x170));
    st.ret(*(uint32_t *)(self + 0x10));                        // flags10 OR DH,0x10
    st.ret(*(uint32_t *)(self + 0x14));                        // flags + AND masks
    st.ret(*(uint32_t *)(self + 0x19c));                       // = 0 (0043bf2c)
    st.ret(*(uint32_t *)(self + 0x1a0));                       // TEST AH,0x1 pair
    st.ret(*(uint32_t *)(self + 0x1a4));                       // Crt_Rand() 0043bf56
    st.ret(*(int32_t *)(self + 0x1a8));                        // def+0x48 - 8
}

// RE_SELFTEST_SKIP(0x0043d780): Footprint_RenderFloatstoneRadiusRing has no gate at all -
// after building the three float triples on the frame it PUSHes (pRingOwner, scale,
// euler, worldPos, pivot) and CALLs UnitPreview_Render3DComponentModel 0x00476790
// (0043d838, RET 0x8 stdcall at 0043d841), the world.cpp model/D3D renderer named at the
// head of this file (the 0x004cc540 "needs the renderer" class): the callee walks the
// model table 0x005ba2f0 and the live D3D device, both absent in the self-test process,
// so every case faults on both sides = BAD, and an st.buf fixture cannot make the
// renderer itself comparable. Body ASM-CHECKED in full THIS session (pack asm vs
// fortress.cpp:12087-12119, plus `x87expr.py 0x0043d780` run THIS session):
// SUB ESP,0x30 locals = pivot(E-0x18..E-0x10), scale(E-0x0c..E-0x04), euler(E-0x30..E-0x28),
// worldPos(E-0x24..E-0x1c) resolved through the PUSH ESI 0043d7b0 / PUSH EAX 0043d7f5 /
// PUSH EDX+ECX 0043d812-13 slot shifts; x87expr lines 0043d7d3 `slot[E-0x1c] =
// (g_005bde3c - g_0053be8c)` (worldPos[2] = camGround - k_fNeg200), 0043d7dd
// `slot[E-0x30] = slot[E+0x8]` (euler[0] = fPitch arg2), 0043d7e7 `slot[E-0x28] =
// g_0053be88` (euler[2] = 0.0f), 0043d7f6 `slot[E-0x2c] = (int(slot[E+0x4]) *
// (g_0053be6c * g_0053be90))` (euler[1] = (pi * k_fRingRotStep) * (tick & 0x7f), the tick
// spilled to the arg1 slot by 0043d7b1 MOV [ESP+0x38],ECX and read back by 0043d7bb FILD),
// and THREE independent `[EAX+0xcc] * g_0053be94` FSTPs at 0043d7ed/0043d80e/0043d814 for
// scale[0..2] (value-identical to the single rounded float the C computes once - same
// operand, same rounding); pivot dword copies 0043d7fe/0043d820/0043d824 from
// pRingOwner+0xc0/c4/c8, worldPos[0]=worldPos[1]=0 dword stores 0043d828/0043d830,
// AND ECX,0x7f 0043d7ad, tick global g_5b89bc read 0043d787, and the cdecl push order
// (EAX owner 0043d7f5, EDX scale 0043d812, ECX euler 0043d813, EDX worldPos 0043d81c...
// EDX=worldPos/E-0x24 at 0043d812? verified above: 0043d812 PUSH EDX = E-0x0c scale,
// 0043d813 PUSH ECX = E-0x30 euler, 0043d812/13 use the LEAs at 0043d7f1/0043d7fa) all
// match the rebuilt call `UnitPreview_Render3DComponentModel(pivot, worldPos, euler,
// scale, pRingOwner)`: the callee is __attribute__((fastcall)) (world.cpp:4970, read
// THIS session), so the last two LEAs 0043d818 LEA EDX,[E-0x24] / 0043d81c LEA
// ECX,[E-0x18] pass worldPos in EDX and pivot in ECX, and the three PUSHes 0043d7f5
// (owner), 0043d812 (scale E-0x0c), 0043d813 (euler E-0x30) are the stack tail in
// right-to-left order. OUR function's own RET 0x8 (0043d841) is its two stdcall args
// (pRingOwner, fPitch), matching the rebuilt `__stdcall Footprint_RenderFloatstoneRadiusRing
// (uint8_t *pRingOwner, float fPitch)`; no discrepancy to fix.

// RE_SELFTEST_SKIP(0x0043cff0): Footprint_DumpTxt runs the VFS/file stack on EVERY arm
// (no gate exists between the entry and the first call). Verified in Ghidra THIS session:
//  - VFS_Open 0x004dbcf0 (0043d009) opens with `(**(code **)(*fileManager + 0x14))(...)`:
//    the FIRST action is a double deref of the this pointer, i.e. of
//    g_pFileManager_5eaec0 (0043cff1 MOV ECX,[0x005eaec0]). That global is NULL in the
//    self-test process (only game/manager startup builds it - the same live-manager
//    blocker named for 0x0042c3c0/0x0042c590 at the head of this file), so every case
//    faults on both sides (side 1 runs the rebuilt vfs.cpp VFS_Open) = BAD.
//  - Even with a st.buf fake manager, all ~1300 prints go through VFile_PrintfFormatted
//    0x00426940 (Ghidra THIS session): `(**(code **)(*file + 0x14))(fmt, va)` = the VFile
//    vtable write + VFS_NotifyWrite; the 1998 write methods format through the CRT stdio
//    heap, the uninitialised-heap class already documented for this process (the
//    0x00525cc5 / 0x00434e80 precedent quoted in the 0x0043a690 note above), and the whole
//    purpose of the body is writing "footdata.txt" (0x005466f0, line 0x70) - a real disk
//    side effect the differential harness must not perform. VFS_Close 0x004dbd80 (0043d0d6)
//    needs the same live manager.
// Body ASM-CHECKED in full THIS session (pack asm vs fortress.cpp:11748-11783): 154-entry
// name loop (MOV EAX,[EBP*4+0x00548fb0] 0043d01d, CMP EBP,0x9a JL 0043d0a8), the
// MOVSX word footprint-offset lookup 0043d024 (table 0x00576740) into data base
// 0x00548679 (LEA 0043d03f), terminator-first loop (MOV AL,[ESI] / TEST 0043d038-4d,
// tail MOV AL,[ESI+2]; ADD ESI,2; TEST; JNZ 0043d07f-88), the pair print with the
// right-to-left push order (MOV CL,[ESI]; MOV DL,[ESI-1]; PUSH ECX,EDX 0043d053-59 ->
// args pCur[-1], pCur[0]), the eight-per-line newline (MOV EAX,EDI; AND EAX,7; CMP AL,7
// 0043d065-6f, string 0x00541294), the i==0x99 last-line string swap (CMP EBP,0x99 JZ
// 0043d08a-99, 0x005466b4 vs 0x005466c4), the g_FootprintHexData-base pointer trailer
// (PUSH 0x005bbd60 / 0x005466ac 0043d0b4-b9), the VFS_Close frame-slot form
// (LEA ECX,[ESP+0x10]; MOV [ESP+0x10],EBX; PUSH ECX; MOV ECX,[0x005eaec0] 0043d0c7-d6,
// register pops AFTER the call at 0043d0db-de) and plain RET (0043d0e0, __cdecl) all
// match; no discrepancy to fix.

// RE_SELFTEST_SKIP(0x0043d850): Footprint_RenderGhostUnitModel needs the model/D3D stack on
// EVERY arm, and faults before anything is comparable:
//  - 0043d942 MOV EAX,[EAX] is the SECOND deref of g_pCameraController_5bde80
//    (0043d8fa MOV EAX,[0x005bde80]; the value is +0x2c'd at 0043d988 and stored as the
//    lighting context at 0043d997). That global is NULL until the game builds the camera
//    controller, so the case faults at 0043d942 on both sides = BAD (an st.buf fake is
//    possible for THIS slot, but not for what follows).
//  - The model path indexes the unit-model table 0x005ba2f0 with MOVSX word def+0x48
//    SHL 5 (0043d993/be/c1), then CALLs LoadUnit_LoadOrCompileUnitModel 0x004cc540
//    (0043da00) on the demand-load arm - the renderer/file-IO blocker named at the head of
//    this file - or Stratosphere_FatalErrorBox 0x00425cb0 (0043da07, a modal message box)
//    when the record's filename is NULL; both are inside the same arm.
//  - The body ends in Euler_PivotScaleYXZ 0x004d36b0 (0043da65, __fastcall: ECX = pivot
//    E-0x114, EDX = worldPos E-0x120 from 0043da5d, stack tail euler E-0x12c / scale
//    E-0x108 / matLocal E-0xfc) and CModelInstance_RenderHierarchical 0x004d0dd0
//    (0043da75, ECX = the model instance, PUSH 0x1 + EDX=1) - the live D3D renderer -
//    then a virtual dtor CALL [EDX] (0043da89) and two Mem_Free 0x00523220 (0043da9a/aa)
//    on the uninitialised-heap class (the 0x00525cc5 / 0x00434e80 precedent above).
// Body ASM-CHECKED in full THIS session (pack asm vs fortress.cpp:12160-12252, plus
// `x87expr.py 0x0043d850` run THIS session): struct-init block (MOV [E-0xbc]=0, byte
// [E-0x78]/[E-0x77], [E-0x74]/[E-0x70], REP STOSD 17 dwords from E-0x68 0043d8b5-8df,
// [E-0x6c]/[E-0x24]/[E-0x18]/[E-0x20], [E-0x14]=0xffffffff 0043d91b, [E-0x10..E-0x4]),
// fRadiusSq = 0.0f FSTP 0043d8e1 (x87expr `slot[E-0x1c] = g_0053be88`), scale x3 =
// def+0xe0 by three FST at 0043d94a-52 (the C comment cited 0x0043d9f4 there - corrected
// in fortress.cpp THIS session; 0x0043d9f4 is a model-record field load),
// worldPos[0] x87expr 0043d97e `((int(E-0x134)*g_005754e8) + (int([ESI])*g_0053be74)) -
// (g_005754e8*g_0053be84)` and worldPos[2] 0043d9cb `((g_00574d90*g_0053be84) -
// (int(E-0x130)*g_00576880))` (both 80-bit chains spilled once at the FSTP; the C's
// commuted first sum is bit-identical), worldPos[1] = 0x3e4ccccd (0.2f) dword store
// 0043d9b0, euler[0] = 0 (MOV [E-0x12c],EBX 0043d9b8), euler[1] 0043d9d5
// `(([EDX*4+0x589b20] + [EBP+0xdc]) + g_0053be6c)` = yaw + def+0xdc + pi, euler[2]
// 0043d9d1 = 0.0f, pivot dword copies def+0xd0/d4/d8 -> E-0x114/E-0x110/E-0x10c
// (0043d9a4-a8-ac), the model-record chain 0043d9d9-39 ([ESI+0xc] slots, [ESI+0x8] index,
// LOAD: push [ESI+0x1c]/0x18/0x14/0x10 + EAX 0043d9ef-ff), the 17-dword team-lighting row
// MOVSX byte def+0xec (0043da22) -> LEA [ECX*4+0x00549588] with ECX = row*17 (SHL 4 + ADD
// 0043da2d-32) REP MOVSD into E-0x68 (0043da50), the tail frees and RET 0xc (0043dabc,
// three stack args: hex coord, facing, def) all match.

// RE_SELFTEST_SKIP(0x0043dce0): CompCtor (the CFortressComponent placement constructor)
// allocates before anything can be gated: after the field-init block it does
// PUSH 0xa0 / CALL 0x00523420 (0043dd63-dd68), a second 0xa0 (0043dd74-79) and two 0x190
// (0043dd89-8e, 0043dd9a-9f) with NO branch in between - the first NULL test is only the
// arg7 pInitData20 check at 0043ddab. The self-test process never initialises the game
// heap 0x00523420/0x00523220 (st_component.cpp:730, the 0x00434e80 precedent quoted in the
// 0x0043a690 note above), so every case faults at 0043dd68 on both sides = BAD. With a
// working heap it is still not comparable: the function stores FRESH heap pointers into the
// compared buffers (the occupied-hex set at 0043e091->+0x53c, the aura set 0043e1f2/e1fc->
// +0x540, and the whole power-grid destroy/rebuild chain), and its callees are themselves
// heap/renderer/net blockers - CFortressInfluenceGrid_AddUnitInfluenceToHex 0x00434e80
// (skipped, same heap reason), CFortressComponent_RebuildAdjacentComponentSet 0x004403f0
// (CPtrSet heap), CPowerGridManager_BuildConnectedGroups 0x004433c0,
// CDamageStatScaler_RegisterScalableStat 0x00443c30, LoadUnit_LoadOrCompileUnitModel
// 0x004cc540 + Stratosphere_FatalErrorBox 0x00425cb0 (the 0x004cc540 head-of-file
// renderer blocker), Euler_PivotScaleYXZ 0x004d36b0, CUiFortressNode_InsertComponentNode-
// Sorted 0x00483170 (live UI tree), CFortressComponent_RegisterNetworkId 0x0041e220 +
// CNetEntityProxy_SendSpawnSubObject_21 0x00402690 (needs the fort's live net proxy under
// g_NetSession_574644), CFortress_RecalculateAggregateStats 0x00429680 and
// CFortress_UpdateMaxStructureHeight 0x00435c00; Crt_Rand 0x005283a0 (0043dec5, &3 gate)
// is armable with the recipe used by the 0x0043be70/0x0043bf80 tests above but sits inside
// the faulting body.
// ASM-CHECKED for the range the pack listing carries THIS session (0x0043dce0-0x0043e2c1)
// against fortress.cpp:12796-13382: the init block (MOV [EBP+0x88], byte cc/cd,
// REP STOSD 17 dwords from +0xdc 0043dceb-f1, [EBP+0x130]=-1 0043dd3c,
// LEA ECX,[EBP+0x68c] + CALL 0x00405950 0043dd18/dd5e), the four temp allocs above, the
// optional 5-dword REP MOVSD into +0x424 (0043ddb3-ddbe) vs the single 0 store 0043ddc2,
// the +0x410 zero + debug-log gate (MOV CL,[0x00574b4c]; TEST CL,1 0043ddd4-da with
// MOV EDI,1 at 0043dddd - the +0x3dc..+0x3e8 "1" stores 0043de68-7a use that EDI) and its
// 6-arg call + ADD ESP,0x18 (0043dde4-de0b), the XOR EAX,EAX at 0043de0e that makes
// +0x144 = 0 on BOTH log paths, the ownership stores (+0x3f0/+0x3f4, byte +0x3f9 =
// ownerFortress+0x12d, byte +0x3f8 = fortress+0x12c), the +0x438 def bit
// (TEST [ECX+0xe4],0x2000000 -> 2 else 0, 0043de8c-dea6), the random-owner arm
// (fortress!=owner && (fortress+0x10 & 0x800000)==0 && (Crt_Rand()&3)==0 -> OR AL,4,
// 0043deac-ded6), +0x520/+0x524(word 1)/+0x528, the footprint walk (MOVSX def+0x34 ->
// table 0x00576740 -> base 0x00548679 0043def7-f03; rotIdx (hi-8)+((lo-8)+facing<<4)*16
// 0043df35-4b; LUTs 0x00575b67/0x00575567 + odd-row nudge 0043df5e-65; blocked arm
// 0043df6e-dfa8 with the 0x40-bit OR-back-through-the-slot 0043df81-8a, the
// write-before-cap CMP EBX,0x28 0043df87 and hexFlags LEA +0x5784 OR 0x800000; solid arm
// 0043dfaa-dff9 with the silent occupied-cell skip (TEST EDI,EDI JNZ 0043e002), grid write
// [ECX+EDX*4+0x2d88]=EBP and height LUT 0x005753e4 dword store to +0x6784), the occupied-
// set build incl. the empty-list keeps-new-garbage pX/pY quirk (TEST EBX,EBX / 895e04/
// 891e / JZ 0043e033), the aura walk with the 0..31 bounds 0043e11b-12b and the influence
// CALL 0x0043e16c (ECX = fortress+0x1d80), the adjacency rebuild (0043e20e-e24f: +0x544/
// +0x548 zeroed, count snapshot EBX at 0043e22b, per-pass RE-READ of +0x544 0043e232,
// NULL receiver via XOR ECX,ECX 0043e245) and the inline CPtrSet::AddUnique write-before-
// capacity QUIRK (0043e25f-e283: items[count]=EBP at 0043e278 BEFORE CMP EAX,[ESI] 0043e27e)
// all match the rebuilt body; the truncated remainder of the listing (the power-grid
// destroy/rebuild tail, the stat-scaler/registration block, placement, model chain, UI and
// net blocks) keeps the earlier sessions' asm-read state and was NOT re-checked here.

// RE_SELFTEST_SKIP(0x0043ec70): CFortressComponent_CtorFromSave (the savegame constructor
// twin) faults at the same first heap call: after the field-init block and
// SWeaponImpactParams_ClearOffset8 (LEA ECX,[ESI+0x68c] 0043eca8 / CALL 0x00405950
// 0043ecee) it does PUSH 0xa0 / CALL 0x00523420 (0043ecf3-ecfa), a second 0xa0
// (0x0043ed06-0b) and two 0x190 (0043ed1b-20, 0043ed2c-31) with no gate in between - the
// uninitialised game heap of the 0x00434e80 / st_component.cpp:730 precedent again. Beyond
// that it needs the whole save/model stack: SaveGame_GetUnitTypeDefById 0x004c1eb0 on the
// record word +0x89 (0043ed4b-ed52, the def lands at +0x54c), a Mem_Alloc(0x198)
// stat-scaler with the x87 chain 0043ed94-edad (FLD 1.0f, FLD [def+0x28], FMUL 0.5f,
// FXCH, FDIV ST0,ST1, FSTP [pScaler+0x194], FSTP ST0 -> 1.0f/(maxHealth28*0.5f) computed
// on the 80-bit stack, exactly the rebuilt long-double form) and its NULL branch
// (CMP EAX,EBX JZ 0043ed88-8a / XOR ECX,ECX 0043edb3 -> the +0x620 store 0043edc8), the 19
// CDamageStatScaler_RegisterScalableStat calls that RELOAD [this+0x54c] and [this+0x620]
// before every call (0043edcf-f0bf; the pair offsets and the NULL pInv via PUSH EBX match
// the STAT_PAIR block of fortress.cpp:12338-12714), the pad_148 byte from 0x00576961
// (0043f0c4-ca), the same footprint walk WITHOUT the 0..31 bounds (0043f0d6-f23e) plus the
// clash-path bare-RET log stub 0x00404200 twice (0043f1f5-f227, the second line takes both
// def+0x00 name strings), the two heap sets +0x53c/+0x540 with the same empty-list
// pX/pY quirk (0043f244-f2c8, 0043f25b JZ), the byte def+0x229 aura gate (0043f2ce-d6 JZ
// 0043f450) and the aura footprint indirection MOVSX [EAX*4+0x00549218] -> 0x00576740 ->
// 0x00548679 (0043f2df-ef); further down it also runs LoadUnit_LoadOrCompileUnitModel
// 0x004cc540 + Stratosphere_FatalErrorBox 0x00425cb0, Euler_PivotScaleYXZ, the D3D render
// chain and CFortressComponent_DeserializeFromSaveRecord 0x004c28a0 over a real save
// stream, plus the same live-fortress grid/UI/net dependencies as 0x0043dce0 above.
// ASM-CHECKED for the range the pack listing carries THIS session (0x0043ec70-0x0043f317);
// the truncated remainder (adjacency rebuild, the +0x3d88 CPtrSet insert, the power-grid
// destroy/rebuild, the deserialize/model/matrix/handler tail) keeps the earlier sessions'
// asm-read state, NOT re-checked here.
