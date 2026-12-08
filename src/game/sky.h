// Stratosphere rebuild - Milestone I14: M028 fog / sky / rain / snow (original source
// file "sky"; reply decomp/aistudio_chunks/rebuild_replies/M028_reply.txt).
//
// Chunk 1 (session 36, 2026-07-09): the fog-table renderer (0x004d5200..0x004d5810) and
// the CRainWeatherSystem helpers (0x004d59f0..0x004d62d0). Every offset and RET n below
// was checked against decomp/strat_all.asm / fn.py decomp THAT session (the ones marked
// otherwise come from the M028 reply and are pinned when their own chunk lands).
//
// Chunk 2 (session 37, 2026-10-28): rain particle init + palette/sky-palette/clear-colour/
// world-load/horizon-fill helpers (0x004d6340..0x004d70c0) and the whole
// CSnowWeatherSystem + base dtor cluster (0x004d7620..0x004d8280). Every body re-read
// against decomp/strat_all.asm THIS session; only 0x004d82c0 (SetActiveWeatherSystem,
// its only caller for the ctors) closes the milestone in the next session.
//
// Shared types reused, NOT redefined: D3DExecuteBufferDescRaw / D3DExecuteDataRaw /
// IDirect3DExecuteBufferRaw / IDirect3DDeviceRaw (scenevis.h), Vec3/CMatrix4x4
// (mathtypes.h), Mem_Alloc/Mem_Free (strat.h).
//
// Legacy note: an early session mislabelled this cluster as cameras ("Cam2" vtable
// 0x0053d380, RE_NOTES.md:194/339/390); M028 + sky_map.md §2 establish it is the
// CRainWeatherSystem. sky_map.md §7 is the map for this region.
#pragma once
// static_assert(offsetof(...)) on polymorphic RE structs is the point here;
// silence the per-TU -Winvalid-offsetof noise it produces.
#pragma GCC diagnostic ignored "-Winvalid-offsetof"

#include <stddef.h>
#include <stdint.h>
#include "../core/re.h"
#include "../data/globals.h"
#include "scenevis.h" // D3D execute-buffer + device plumbing, asm-checked in session 27
#include "shared_structs.h" // H2 (session 185): CFogTableManager - one definition there

// ----------------------------------------------------------------------------
// CFogTableManager - the global fog-state object at 0x005be600 - ONE definition in
// src/game/shared_structs.h (H2, session 185; included above), because
// explore_render.cpp also needs it and must not include sky.h (sky.h #defines
// File_ResolveAssetPath / CFogTableManager_SetFogParametersIfChanged, which
// explore_render.cpp defines as functions). See shared_structs.h for the layout notes.

// ----------------------------------------------------------------------------
// Terrain tile mesh as walked by the fog renderer 0x004d56d0 (asm this session):
// container->grid at +0x90; grid int16 width +0x06 / height +0x08 (MOVSX),
// tileSubCounts +0x4e, tileSubMeshes +0x52 (array per tile; submesh stride 0x20).
// A submesh exec buffer carries the same 0x12345678 magic as
// scenevis.h ValidatedExecuteBufferHandle; bad magic + non-NULL pointer ->
// Stratosphere_FatalErrorBox("Attempted to access an invalid execute buffer
// pointer" @0x005588bc) and NULL (0x004d5739).
struct TerrainTileSubMesh {
    void *execBuf;                       // +0x00
    uint32_t magic;                      // +0x04 (0x12345678)
    uint8_t unk_08[0x0c];                // +0x08
    int32_t vertexCount;                 // +0x14
    int32_t vertexByteOffset;            // +0x18
    int32_t isLit;                       // +0x1c (0 -> reset diffuse to 0xffffffff)
};
static_assert(offsetof(TerrainTileSubMesh, execBuf) == 0x00, "TerrainTileSubMesh::execBuf");
static_assert(offsetof(TerrainTileSubMesh, magic) == 0x04, "TerrainTileSubMesh::magic");
static_assert(offsetof(TerrainTileSubMesh, vertexCount) == 0x14, "TerrainTileSubMesh::vertexCount");
static_assert(offsetof(TerrainTileSubMesh, vertexByteOffset) == 0x18, "TerrainTileSubMesh::vertexByteOffset");
static_assert(offsetof(TerrainTileSubMesh, isLit) == 0x1c, "TerrainTileSubMesh::isLit");
static_assert(sizeof(TerrainTileSubMesh) == 0x20, "TerrainTileSubMesh size (submesh stride 0x20 @0x004d57c7)");

#pragma pack(push, 2)
struct TerrainGrid {
    uint8_t unk_00[0x06];                // +0x00
    int16_t width;                       // +0x06 (MOVSX @0x004d56e9)
    int16_t height;                      // +0x08 (MOVSX @0x004d56ed)
    uint8_t unk_0a[0x44];                // +0x0a
    int32_t *tileSubCounts;              // +0x4e (MOV EAX,[EBP+0x4e] @0x004d5706)
    TerrainTileSubMesh **tileSubMeshes;  // +0x52 (MOV ECX,[EBP+0x52] @0x004d571c)
};
#pragma pack(pop)
static_assert(offsetof(TerrainGrid, width) == 0x06, "TerrainGrid::width");
static_assert(offsetof(TerrainGrid, height) == 0x08, "TerrainGrid::height");
static_assert(offsetof(TerrainGrid, tileSubCounts) == 0x4e, "TerrainGrid::tileSubCounts");
static_assert(offsetof(TerrainGrid, tileSubMeshes) == 0x52, "TerrainGrid::tileSubMeshes");

struct TerrainContainer {
    uint8_t unk_00[0x90];                // +0x00
    TerrainGrid *grid;                   // +0x90 (MOV EBP,[EAX+0x90] @0x004d56d8)
};
static_assert(offsetof(TerrainContainer, grid) == 0x90, "TerrainContainer::grid");

// ----------------------------------------------------------------------------
// Weather particle vertex: 0x20-byte D3D vertex (stride from `ADD EAX,0x20` in
// 0x004d5810 and `LEA EDX,[ESI+0x20]` (v1 of a streak) in 0x004d62d0); colors at
// +0x10/+0x14 (diffuse/specular, the two dwords 0x004d5810 writes).
struct WeatherVertex {
    float x;                             // +0x00
    float y;                             // +0x04
    float z;                             // +0x08
    uint32_t reserved;                   // +0x0c
    uint32_t color;                      // +0x10 (D3DRGBA / palette index byte)
    uint32_t specular;                   // +0x14
    float tu;                            // +0x18
    float tv;                            // +0x1c
};
static_assert(offsetof(WeatherVertex, x) == 0x00, "WeatherVertex::x");
static_assert(offsetof(WeatherVertex, y) == 0x04, "WeatherVertex::y");
static_assert(offsetof(WeatherVertex, z) == 0x08, "WeatherVertex::z");
static_assert(offsetof(WeatherVertex, color) == 0x10, "WeatherVertex::color");
static_assert(offsetof(WeatherVertex, specular) == 0x14, "WeatherVertex::specular");
static_assert(sizeof(WeatherVertex) == 0x20, "WeatherVertex size");

struct RainStreak {                      // rain draws 2 vertices per streak (0x004d62d0)
    WeatherVertex v0;
    WeatherVertex v1;
};
static_assert(sizeof(RainStreak) == 0x40, "RainStreak size");

// ScreenPoint3i: output of CMatrix4x4_ProjectPointToScreen 0x004a6cd0 (Ghidra C
// writes param_1[0..2]; clip-fail writes -1 to [2]).
struct ScreenPoint3i {
    int32_t x;
    int32_t y;
    int32_t z;
};
static_assert(sizeof(ScreenPoint3i) == 0x0c, "ScreenPoint3i size");

// ---- chunk-2 (session 37) helper structs ----
// SinCos LUT at g_SinCosLUT_5e0a50 (0x005e0a50), indexed by rand()%360 (IDIV 0x168):
// FMUL [EBX*8+0x005e0a50] then FMUL [EBX*8+0x005e0a54] in 0x004d7de0 @0x004d7e0b
// /0x004d7e25 (+0x50 entry = sin, +0x54 = cos for the stored x/y).
struct SinCosEntry {
    float sinVal;                        // +0x00
    float cosVal;                        // +0x04
};
static_assert(sizeof(SinCosEntry) == 0x08, "SinCosEntry size");

// System palette: 256 RGBA entries at 0x005fcb80 (FindClosestPaletteIndexRGB
// 0x004d67e0 scans [0x005fcb85..0x005fcf81] stride 4; CSkyPalette_LoadWorldSkyPalette
// 0x004d68f0 fills r/g/b with flags byte 0x41).
struct PaletteEntryRGBA {
    uint8_t r;                           // +0x00
    uint8_t g;                           // +0x01
    uint8_t b;                           // +0x02
    uint8_t flags;                       // +0x03
};
static_assert(sizeof(PaletteEntryRGBA) == 0x04, "PaletteEntryRGBA size");

// DDraw blt fill effect: 0x004d6a00 memsets three 0x64-byte globals and writes
// dwSize = 0x64; the fill color lives at +0x50 (globals 0x005be008/0x005ca818/
// 0x005d4940, the +0x50 slots seen as 0x005be058/0x005ca868/0x005d4990 stores in
// 0x004d6a00); 0x004d70c0 blits with dwFlags 0x01000400.
struct DDBLTFX_Re {
    uint32_t dwSize;                     // +0x00
    uint8_t unk_04[0x4c];                // +0x04
    uint32_t dwFillColor;                // +0x50
    uint8_t unk_54[0x10];                // +0x54
};
static_assert(offsetof(DDBLTFX_Re, dwSize) == 0x00, "DDBLTFX_Re::dwSize");
static_assert(offsetof(DDBLTFX_Re, dwFillColor) == 0x50, "DDBLTFX_Re::dwFillColor");
static_assert(sizeof(DDBLTFX_Re) == 0x64, "DDBLTFX_Re size (dwSize=0x64, memset 25 dwords)");

// D3DDEVICEDESC: GetCaps(device1) in 0x004d6a00 passes hw/hel descriptors sized
// 0xcc (stack slots ESP+0x3c / ESP+0x108), tests (dwFlags & 0x40) and
// (+0x6c dword & 0x100) - hardware-fog rasterisation cap.
struct D3DDEVICEDESC_Re {
    uint32_t dwSize;                     // +0x00
    uint32_t dwFlags;                    // +0x04 (test & 0x40)
    uint8_t unk_08[0x64];                // +0x08
    uint32_t dpcTriCaps_dwRasterCaps;    // +0x6c (test & 0x100)
    uint8_t unk_70[0x5c];                // +0x70
};
static_assert(offsetof(D3DDEVICEDESC_Re, dwFlags) == 0x04, "devdesc::dwFlags");
static_assert(offsetof(D3DDEVICEDESC_Re, dpcTriCaps_dwRasterCaps) == 0x6c, "devdesc::dwRasterCaps");
static_assert(sizeof(D3DDEVICEDESC_Re) == 0xcc, "D3DDEVICEDESC_Re size");

// RECT for the surface Blt (vtable +0x14) in 0x004d70c0.
struct RECT_Re {
    int32_t left;                        // +0x00
    int32_t top;                         // +0x04
    int32_t right;                       // +0x08
    int32_t bottom;                      // +0x0c
};
static_assert(sizeof(RECT_Re) == 0x10, "RECT_Re size");

// D3DVIEWPORT2 as fetched by 0x004d82c0 through IDirect3DViewport2 GetViewport
// (CALL [EDX+0x40] @0x004d83e8): dwSize 0x2c written @0x004d83dc, then dwX/dwY/
// dwWidth/dwHeight read at struct +0x04/+0x08/+0x0c/+0x10 (ESP+0x20/0x24/0x28/
// 0x2c in 0x004d83f0..0x004d843c). The six float fields after +0x10 are not
// touched there; layout = the D3D5 viewport struct implied by dwSize 0x2c.
struct D3DVIEWPORT2_Re {
    uint32_t dwSize;                     // +0x00 (written 0x2c @0x004d83dc)
    uint32_t dwX;                        // +0x04 (FILD -> +0x18 centerX)
    uint32_t dwY;                        // +0x08 (FILD -> +0x1c centerY)
    uint32_t dwWidth;                    // +0x0c (FILD *0.5f -> +0x10 halfWidth)
    uint32_t dwHeight;                   // +0x10 (FILD *-0.5f -> +0x14 negHalfHeight)
    float dvClipX;                       // +0x14
    float dvClipY;                       // +0x18
    float dvClipWidth;                   // +0x1c
    float dvClipHeight;                  // +0x20
    float dvMinZ;                        // +0x24
    float dvMaxZ;                        // +0x28
};
static_assert(offsetof(D3DVIEWPORT2_Re, dwSize) == 0x00, "vp2::dwSize");
static_assert(offsetof(D3DVIEWPORT2_Re, dwX) == 0x04, "vp2::dwX");
static_assert(offsetof(D3DVIEWPORT2_Re, dwY) == 0x08, "vp2::dwY");
static_assert(offsetof(D3DVIEWPORT2_Re, dwWidth) == 0x0c, "vp2::dwWidth");
static_assert(offsetof(D3DVIEWPORT2_Re, dwHeight) == 0x10, "vp2::dwHeight");
static_assert(sizeof(D3DVIEWPORT2_Re) == 0x2c, "D3DVIEWPORT2_Re size (dwSize 0x2c @0x004d83dc)");

// ----------------------------------------------------------------------------
// CWeatherParticleSystem - base of CRainWeatherSystem / CSnowWeatherSystem.
// Offsets verified from this chunk's asm plus the decomp of its extern callees
// (fn.py output, session 36): Ctor 0x004d8570 (+0x00 vtable=0x0053d440, +0x04=1,
// +0x08/+0x0c = the two int params), dtor 0x004d8230 (+0x24 material Release via
// vtable+8, +0x28=0), InitDefaultPhysicsParams 0x004d85f0 (writes +0x3c..+0x6c:
// +0x44=80.0 windScale for rain, +0x48, +0x4c, +0x50, +0x54, +0x58=50.0, +0x5c,
// +0x60, +0x64=0, +0x6c=0x38378034), density +0x20 (0x004d8480 / FLD [ESI+0x20]
// @0x004d5a1f), ramps +0x70 (LEA EBX,[ESI+0x70] @0x004d5ab5) and +0x94
// (LEA EAX,[ESI+0x94] @0x004d5acc; indexed byte read @0x004d6272), vertex array
// +0x9c x 0x3000 dwords (LEA EDI,[EBX+0x9c] + STOS 0x3000 @0x004d6350),
// activeVertexCount +0xc09c (0x004d5a34). Field NAMES beyond +0x00..+0x0c come
// from the M028 reply; e.g. +0x08 is written with the ctor's isSoftware-style
// param but branched as "!= 0 -> packed color ramp" in 0x004d6340 (next chunk).
struct CWeatherParticleSystem {
    void *vtable;                        // +0x00
    int32_t enabled;                     // +0x04
    int32_t isHardwareD3D;               // +0x08 (reply name; see note above)
    int32_t unk_0c;                      // +0x0c
    float halfWidth;                     // +0x10 (vp.dwWidth*0.5f, FSTP @0x004d840a by 0x004d82c0)
    float negHalfHeight;                 // +0x14
    float centerX;                       // +0x18
    float centerY;                       // +0x1c
    float density;                       // +0x20
    void *material;                      // +0x24 IDirect3DMaterial2*
    uint32_t materialHandle;             // +0x28
    float prevCamPos[3];                 // +0x2c (reply names)
    float prevDt;                        // +0x38 (stale reply comment "+0x3c" led A969g
    float smoothFactor;                  // +0x3c  to claim a +4 shift; the asserts below
    float warmupFrames;                  // +0x40 (reply name) pin windScale 0x44, no shift)
    float windScale;                     // +0x44
    float spawnRadius;                   // +0x48
    float spawnRadiusSq;                 // +0x4c (reply; +0x4c written 0 by 0x004d85f0 -
                                         //        whether it is the square is unverified)
    float invSpawnRadiusSq;              // +0x50
    float respawnBaseY;                  // +0x54
    float floorY;                        // +0x58
    float ceilingHeight;                 // +0x5c
    float respawnJitterY;                // +0x60
    int32_t respawnCounter;              // +0x64
    float fallSpeed;                     // +0x68
    float depthBucketScale;              // +0x6c
    uint32_t colorRampARGB[8];           // +0x70
    int32_t colorUpdateCounter;          // +0x90 (reply name; 0 written by 0x004d85f0)
    uint8_t paletteRamp[8];              // +0x94
    WeatherVertex vertices[1536];        // +0x9c (0x3000 dwords zeroed by 0x004d6340)
    int32_t activeVertexCount;           // +0xc09c
};
static_assert(offsetof(CWeatherParticleSystem, vtable) == 0x00, "wpt::vtable");
static_assert(offsetof(CWeatherParticleSystem, enabled) == 0x04, "wpt::enabled");
static_assert(offsetof(CWeatherParticleSystem, isHardwareD3D) == 0x08, "wpt::isHardwareD3D");
static_assert(offsetof(CWeatherParticleSystem, density) == 0x20, "wpt::density");
static_assert(offsetof(CWeatherParticleSystem, material) == 0x24, "wpt::material");
static_assert(offsetof(CWeatherParticleSystem, materialHandle) == 0x28, "wpt::materialHandle");
static_assert(offsetof(CWeatherParticleSystem, windScale) == 0x44, "wpt::windScale");
static_assert(offsetof(CWeatherParticleSystem, spawnRadius) == 0x48, "wpt::spawnRadius");
static_assert(offsetof(CWeatherParticleSystem, invSpawnRadiusSq) == 0x50, "wpt::invSpawnRadiusSq");
static_assert(offsetof(CWeatherParticleSystem, respawnBaseY) == 0x54, "wpt::respawnBaseY");
static_assert(offsetof(CWeatherParticleSystem, floorY) == 0x58, "wpt::floorY");
static_assert(offsetof(CWeatherParticleSystem, ceilingHeight) == 0x5c, "wpt::ceilingHeight");
static_assert(offsetof(CWeatherParticleSystem, respawnJitterY) == 0x60, "wpt::respawnJitterY");
static_assert(offsetof(CWeatherParticleSystem, fallSpeed) == 0x68, "wpt::fallSpeed");
static_assert(offsetof(CWeatherParticleSystem, depthBucketScale) == 0x6c, "wpt::depthBucketScale");
static_assert(offsetof(CWeatherParticleSystem, colorRampARGB) == 0x70, "wpt::colorRampARGB");
static_assert(offsetof(CWeatherParticleSystem, paletteRamp) == 0x94, "wpt::paletteRamp");
static_assert(offsetof(CWeatherParticleSystem, vertices) == 0x9c, "wpt::vertices");
static_assert(offsetof(CWeatherParticleSystem, activeVertexCount) == 0xc09c, "wpt::activeVertexCount");
static_assert(sizeof(CWeatherParticleSystem) == 0xc0a0, "wpt size (rain extends to 0xc0ac)");

// CRainWeatherSystem adds the streak offset vector (written at 0x004d5a74..0x004d5a97).
struct CRainWeatherSystem : CWeatherParticleSystem {
    float streakOffsetX;                 // +0xc0a0
    float streakOffsetY;                 // +0xc0a4 (0xbf800000 = -1.0f)
    float streakOffsetZ;                 // +0xc0a8
};
static_assert(offsetof(CRainWeatherSystem, streakOffsetX) == 0xc0a0, "rain::streakOffsetX");
static_assert(offsetof(CRainWeatherSystem, streakOffsetY) == 0xc0a4, "rain::streakOffsetY");
static_assert(offsetof(CRainWeatherSystem, streakOffsetZ) == 0xc0a8, "rain::streakOffsetZ");
static_assert(sizeof(CRainWeatherSystem) == 0xc0ac, "rain size");

// CSnowWeatherSystem: 0x004d82c0 allocates it with PUSH 0xc0a0 (0x004d8335, seen
// this session) and the snow ctor 0x004d7620 touches no field beyond the base
// (vtable 0x0053d3f0 installed at 0x004d763e) - no extra members.
struct CSnowWeatherSystem : CWeatherParticleSystem {
};
static_assert(sizeof(CSnowWeatherSystem) == 0xc0a0, "snow size (Mem_Alloc 0xc0a0 @0x004d8335)");

// ----------------------------------------------------------------------------
// All .rdata constants and .data/.bss globals this header used to define moved
// to src/data/globals.h (D3 task; it is included above). Kept here only the
// software-renderer call slots and the world-directory tables, whose addresses
// data_symbols.py does not list (0x005b3eb8, 0x005b3890, 0x00566d60..0x00567128).

// Software renderer plumbing (all operands in 0x004d62d0):
// 0x004d62d0 calls it as __stdcall with 6 stack pushes and no ADD ESP -> callee RET 0x18;
// with the first two (x1,y1) in ECX/EDX that is an MSVC __fastcall of 8 args.
// 0x005b3eb8 holds the function ADDRESS itself (read the dword, call it): call via
// `(*g_pDrawSoftwareLineFn)(...)`; RE_FUNC-style cast of the slot value.
// BUGFIX M136y c4 (session 564, found by the 0x004d7eb0 self-test): the old cast
// was to a POINTER-TO-POINTER-TO-function (***), so the call expression read the
// slot and then dereferenced the function's first code dword (objdump: mov
// 0x5b3eb8,%ebx + call *(%ebx) in game__sky.o) - the 1998 site is ff 15
// (CALL [0x005b3eb8], single deref). One star less now: *(T**)slot == slot value.
#define g_pDrawSoftwareLineFn    (*(void (__fastcall **)(int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, void *))(uintptr_t)0x005b3eb8)

// (chunk-2 constants, g_WorldId_544e94, the nine sky-band colours, the clip bound
// and the ProjMat/ViewMat columns: all in src/data/globals.h.)

#define g_WorldModelDirs         ((const char *const *)0x00566d60)   // 3 dir strings per world (ECX = +wid*12 @0x004d6f80)
#define g_WorldDirNames          ((const char *const *)0x00566ee0)   // strcpy target 0x00589c40
#define g_WorldAIScriptDirNames  ((const char *const *)0x00566f18)   // strcpy target 0x00589c68
#define g_WorldPaletteNames      ((const char *const *)0x00567128)   // 2 names per world, index by g_SkyPaletteVariant+wid*2
// (g_Float_00567b1c, g_GreenBitMask_574ae4, g_SkyPaletteVariant and the
// g_MissionFileNameBuf_5bbd60 format-flag block, the two dir buffers:
// src/data/globals.h.)

// Software point plotter: CALL dword ptr [0x005b3890] @0x004d7ee8 - the slot holds
// the function ADDRESS (like 0x005b3eb8), so same call-via-cast pattern as
// g_pDrawSoftwareLineFn (RE_GLOBAL cannot spell a cast to pointer-to-function-
// pointer type inline). ECX = screen x, EDX = screen y, stack (z, colour byte [the
// 0x004d7ed6 MOV CL leaves ECX's upper half stale 0x005b75..], ctx 0x005b3a80);
// no ADD ESP at the site -> callee RET 0xc (3 stack pushes). Same one-star fix
// as g_pDrawSoftwareLineFn above (0x004d7eb0's self-test caught the old
// pointer-to-pointer-to-function double-deref: it read the stub's first code
// dword and jumped there; 1998 is ff 15, CALL [0x005b3890], single deref).
#define g_DrawSoftwarePointFn    (*(void (__fastcall **)(int32_t, int32_t, int32_t, uint32_t, void *))(uintptr_t)0x005b3890)

// (viewport RECT g_ViewportX/Y/W/H, g_MissionFileNameBuf_5bbd60,
// g_pCameraController_5bde80, g_MissionScriptVM_5bdeac: src/data/globals.h.)

// (BltFx blocks, g_FogTableManager_5be600, g_HorizonDist_5be624: globals.h.)

// (g_SinCosLUT_5e0a50, horizon state, g_pFileManager_5eaec0, g_SystemPalette_5fcb80,
// g_IsPalettizedMode, g_pD3DDevice_5fd48c / g_pRenderContext_5fd490,
// g_FogMode_005fdba0, g_IsSoftwareRenderer_5fdc74, g_BackBufferSurface_5fe234:
// globals.h.)

// (chunk-3 + M029 globals/constants - g_DefaultWeatherCamY_589a84,
// g_pRenderCameraParam_5b7150, g_ActiveWeatherSystem_5e0a44, g_WeatherDetailLevel,
// g_pWorldParam_5fd484, g_WeatherLutBuilt, g_SinCosLUT_5e0a50 and the weather float
// constants (0.5f/-0.5f/density bounds/deg2rad/1-255f/255.0f): globals.h.)

// ---- callees outside this batch (conventions verified from the CALL sites in the
// ---- chunk's asm: stack args popped by the callee RET n, see session-36 notes) ----
#define Stratosphere_FatalErrorBox RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0) // PUSH s / CALL / ADD ESP,4 @0x004d573e
// thiscall ECX = out float[2]; (float x, z) on stack, __ftol-ed inside -> RET 8.
// 0x0045cc30 - canonical name WindGrid_SampleAtWorldXZ (docs/subsystems/terrain_map.md:132);
// the body is rebuilt in src/game/world.cpp (I47 chunk 2), called here through the VA.
#define WindGrid_SampleAtWorldXZ RE_FUNC(void (__attribute__((thiscall)) *)(float *, float, float), 0x0045cc30)
// __fastcall: ECX = matrix (reads m[r][3] at +0xc..+0x3c), EDX = float[3] point,
// stack (ScreenPoint3i *out, void *viewportParams @0x5b71a8: +4 x, +8 y) -> RET 8.
#define CMatrix4x4_ProjectPointToScreen RE_FUNC(void (__fastcall *)(void *, const void *, ScreenPoint3i *, void *), 0x004a6cd0)
// ---- chunk-2 (session 37) callees; conventions from CALL sites seen this session
// ---- (RET n / no ADD ESP at site = callee cleans). Bodies are other milestones
// ---- or still original code. ----
#define LoadWorldModels          RE_FUNC(void (__attribute__((thiscall)) *)(const void *), 0x0045a090)   // ECX = g_WorldModelDirs + wid*12, plain RET
#define CScriptVM_ctor           RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t), 0x004b0b70) // PUSH 0, RET 4; result EAX
#define CScriptVM_SetEntryPoint  RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x004b1080)  // PUSH 0, RET 4
#define CScriptVM_ExecuteSlice   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004b10a0)          // plain RET
#define Mission_LoadMissionScriptFile RE_FUNC(int32_t (__attribute__((thiscall)) *)(const char *), 0x004ba480) // ECX = g_MissionFileNameBuf_5bbd60
#define Mission_LoadAIScriptFile RE_FUNC(int32_t (__attribute__((thiscall)) *)(const char *), 0x004ba830)    // ECX = (void *)0x00566678
// Same VAs as msound.h's declarations (0x004d3f90 RET 8, 0x004dbcf0 RET 0x10,
// 0x004dbd80 RET 4, 0x004de290 plain RET fastcall - verified via fnctx this
// session); 0x004dbcf0/0x004dbd80/0x004de290 are rebuilt VFS_* (I11), the hook
// redirects to the rebuilt code.
#define File_ResolveAssetPath    RE_FUNC(void (__fastcall *)(char *, const char *, const char *const *, const void *), 0x004d3f90) // void: no exit of 0x004d3f90 loads EAX (review 4.1)
#define CFogTableManager_SetFogParametersIfChanged RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, float, float), 0x004d4e30) // ECX = g_FogTableManager_5be600, RET 0xc
#define VFS_Open RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was CFileManager_OpenFileAuto
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)
#define CVirtualFile_NotifyReadCallbacks RE_FUNC(void (__fastcall *)(void *, int32_t), 0x004de290)
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)  // // ADD ESP,0xc at 0x004d6f80 site
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)  // // CALL @0x004d7de6/0x004d7df5/0x004d7e4e (respawn)
// The six CWeatherParticleSystem pieces above (0x004d8480/0x004d8570/0x004d85f0/
// 0x004d8650/0x004d8770/0x004d8980) plus 0x004d84c0 were RE_FUNC indirections until
// M029 chunk 1 (session 39); they now have real definitions in sky.cpp and real
// declarations in the block at the end of this file - call them directly.
// __fastcall: ECX = c >> 16, EDX = c >> 8 (both UNMASKED), stack byte = c & 0xff,
// RET 4 (site 0x004d89a3: CALL with no ADD ESP, verified in this chunk's asm).
#define Palette_FindClosestColorIndex RE_FUNC(uint8_t (__fastcall *)(uint32_t r, uint32_t g, uint32_t b), 0x00475a60)
// 0x004d8230 (base dtor) and 0x004d6340 (rain particle init) got real definitions
// in chunk 2 (session 37); the RE_FUNC indirections were removed - call the
// rebuilt functions directly.

// ---- this chunk (12/25), conventions = RET n seen in the asm above ----
void __attribute__((thiscall)) CFogAndSkyRenderer_BuildAndExecuteFogStateBuffer(CFogTableManager *self, void *arg0, void *d3dDevice, void *d3dViewport);   // 0x004d5200, RET 0xc
void __attribute__((thiscall)) CFogAndSkyRenderer_CreateSoftwareFogEnableDisableBuffers(CFogTableManager *self, void *arg0, void *d3dDevice, void *d3dViewport); // 0x004d5460, RET 0xc
void __attribute__((thiscall)) CFogAndSkyRenderer_ReleaseSoftwareFogBuffers(CFogTableManager *self); // 0x004d56a0, RET 0
int32_t __stdcall CFogAndSkyRenderer_UpdateTerrainTileSpecularFogVertices(TerrainContainer *terrain); // 0x004d56d0, RET 0x4
int32_t __stdcall CFogAndSkyRenderer_ResetVertexSpecularAndDiffuse(void *vertices, int32_t count, int32_t resetDiffuse); // 0x004d5810, RET 0xc
CRainWeatherSystem *__attribute__((thiscall)) CRainWeatherSystem_Ctor(CRainWeatherSystem *self, void *d3d, void *d3dDevice, int32_t isSoftware, int32_t isPalettized, void *viewMat, const float *camPos, float density); // 0x004d59f0, RET 0x1c
CRainWeatherSystem *__attribute__((thiscall)) CRainWeatherSystem_ScalarDeletingDtor(CRainWeatherSystem *self, uint32_t flags); // 0x004d5b00, RET 4
void __attribute__((thiscall)) CRainWeatherSystem_ComputeWindVelocityVector(CRainWeatherSystem *self, const float *pos, float *outVx, float *outVz); // 0x004d61a0, RET 0xc
void __attribute__((thiscall)) CRainWeatherSystem_IntegrateParticlePosition(CWeatherParticleSystem *self, float *pos, float dt, float vx, float vz); // 0x004d61f0, RET 0x10
void __attribute__((thiscall)) CRainWeatherSystem_AssignSoftwarePaletteColorByDepth(CWeatherParticleSystem *self, const float *camPos, WeatherVertex *vertex); // 0x004d6230, RET 8
int32_t __attribute__((thiscall)) CRainWeatherSystem_GetDepthColorBucketIndex(CWeatherParticleSystem *self, const float *camPos, const float *particlePos); // 0x004d6290, RET 8
void __attribute__((thiscall)) CRainWeatherSystem_DrawSoftwareRainStreak(CRainWeatherSystem *self, const RainStreak *streak); // 0x004d62d0, RET 4

// ---- this chunk (24/25), conventions = RET n seen in the asm this session ----
int32_t __attribute__((thiscall)) CRainWeatherSystem_InitializeParticles(CRainWeatherSystem *self, void *viewMat, const float *camPos); // 0x004d6340, RET 8
uint8_t __fastcall FindClosestPaletteIndexRGB(uint8_t r, uint8_t g, uint8_t b); // 0x004d67e0, RET 4 (b on stack)
void __attribute__((thiscall)) CSkyPalette_LoadWorldSkyPalette(PaletteEntryRGBA *self); // 0x004d68f0, plain RET
void __cdecl CSkyAndHorizonRenderer_InitializeClearAndFogColors(void); // 0x004d6a00, plain RET
void __cdecl LoadWorldEnvironmentAndInitializeAI(void); // 0x004d6f80, plain RET
void __cdecl CSkyAndHorizonRenderer_RenderSkyAndHorizonFill(void); // 0x004d70c0, plain RET
CSnowWeatherSystem *__attribute__((thiscall)) CSnowWeatherSystem_Ctor(CSnowWeatherSystem *self, void *d3d, void *d3dDevice, int32_t isSoftware, int32_t isPalettized, void *viewMat, const float *camPos, float density); // 0x004d7620, RET 0x1c
CSnowWeatherSystem *__attribute__((thiscall)) CSnowWeatherSystem_ScalarDeletingDtor(CSnowWeatherSystem *self, uint32_t flags); // 0x004d77f0, RET 4
void __attribute__((thiscall)) CSnowWeatherSystem_RespawnSnowParticle(CSnowWeatherSystem *self, void *unused0, const float *camPos, float *particlePos); // 0x004d7de0, RET 0xc
void __attribute__((thiscall)) CSnowWeatherSystem_DrawSoftwareSnowPoint(CSnowWeatherSystem *self, const WeatherVertex *vertex); // 0x004d7eb0, RET 4
void __attribute__((thiscall)) CWeatherParticleSystem_Dtor(CWeatherParticleSystem *self); // 0x004d8230, plain RET
CWeatherParticleSystem *__attribute__((thiscall)) CWeatherParticleSystem_ScalarDeletingDtor(CWeatherParticleSystem *self, uint32_t flags); // 0x004d8280, RET 4

// ---- chunk 3 (25/25), session 38 ----
void __fastcall SetActiveWeatherSystem(int32_t weatherType); // 0x004d82c0, RET 0; weatherType in ECX (MOV EDI,ECX @0x004d82d8)

// ---- M029 chunk 1 (12/25), session 39 - conventions (RET n, ECX use) verified
// ---- against this chunk's asm in decomp/strat_all.asm this session ----
int32_t __attribute__((thiscall)) CWeatherParticleSystem_SetParticleDensity(CWeatherParticleSystem *self, float density); // 0x004d8480, RET 4; 1 when min<=d<=max (density in [ESP+8], FLD d9442404 @0x004d8480)
void __attribute__((thiscall)) CWeatherParticleSystem_UpdateViewport(CWeatherParticleSystem *self, const D3DVIEWPORT2_Re *vp); // 0x004d84c0, RET 4; vp dwords +4/+8/+0xc/+0x10 -> +0x10..+0x1c
CWeatherParticleSystem *__attribute__((thiscall)) CWeatherParticleSystem_Ctor(CWeatherParticleSystem *self, int32_t arg8, int32_t argC); // 0x004d8570, RET 8, returns this; arg8 -> +0x08, argC -> +0x0c; one-time sin/cos LUT
int32_t __attribute__((thiscall)) CWeatherParticleSystem_InitDefaultPhysicsParams(CWeatherParticleSystem *self, float fallSpeed); // 0x004d85f0, RET 4, returns 1; raw-bit float defaults (see sky.cpp)
int32_t __attribute__((thiscall)) CWeatherParticleSystem_CreateD3DMaterial(CWeatherParticleSystem *self, void *d3d, void *d3dDevice, int32_t rampSize); // 0x004d8650, RET 0xc; vtable CreateMaterial +0x14 / SetMaterial +0x0c / GetHandle +0x14
int32_t __attribute__((thiscall)) CWeatherParticleSystem_BuildPackedColorRamp(CWeatherParticleSystem *self, int32_t count, uint32_t colorA, uint32_t colorB, uint32_t *out); // 0x004d8770, RET 0x10; ECX unused (this); count==1 divides by zero on purpose (FDIVR 0 -> inf, masked)
int32_t __attribute__((thiscall)) CWeatherParticleSystem_BuildPaletteIndexRamp(CWeatherParticleSystem *self, int32_t count, const uint32_t *colors, uint8_t *out); // 0x004d8980, RET 0xc; ECX unused (this)
