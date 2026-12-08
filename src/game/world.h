// Stratosphere rebuild - src/game/world.h
// Shared types and callee macros for the M063 world-editor module (src/game/world.cpp),
// Milestone I47.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../core/re.h"
#include "component.h"   // CEditorPlacedObject
#include "obb.h"         // COrientedBoundingBox (I90 chunk 1: CJumpgateObject::m_Pillars) + mathtypes.h (Vec3f)
#include "../data/globals.h"

// Six editor layer lists: the head pointer sits at 0x0058ad74 + layer*0x50 and objects
// link through +0x000 (component.h:958; head load LEA [EDI+EDI*4], SHL 4, MOV [ECX+0x58ad74]
// at 0x0045a045/0x0045a063, seen THIS session).
#define WorldEditor_LayerHead(layer) \
    RE_GLOBAL(CEditorPlacedObject *, 0x0058ad74 + (layer) * 0x50)

// 0x00457980: fastcall(layerIndex ECX, filter EDX) -> 0/1. Name unified in M105c
// (docs/rebuild_progress.md line 110: "0x00457980 -> WorldEditor_DoesLayerMatchFilter",
// 11 switch cases, layer stride 0x50, flags at record +0x20/+0x24). Filter 1 = non-empty,
// visible and editable (digest on 0x00457fb8: MOV EBX,1; MOV EDX,EBX; MOV ECX,ESI).
// The M063 editor commands call it as MOV EDX,0x1; MOV ECX,EDI; CALL 0x00457980
// (0x00459f54/0x00459f56, seen THIS session).
#define WorldEditor_DoesLayerMatchFilter \
    RE_FUNC(int(__attribute__((fastcall)) *)(int layer, int filter), 0x00457980)

// 0x00457930: fastcall(filter ECX, &layer EDX; stack: current object), RET 4 at every
// exit (0x00457961/0x00457974/0x0045797b): returns cur->next, else the head of the next
// layer > *layer that passes the filter (advancing *layer), else NULL. GCC's fastcall is
// callee-pops for the stack argument too, so a plain prototype matches RET 4 (the naked
// call stub world.cpp had was not needed). Rebuilt in world_editor.cpp (I72).
#define WorldEditor_GetNextObjectInLayers \
    RE_FUNC(CEditorPlacedObject *(__attribute__((fastcall)) *)(int32_t filter, int32_t *layer, \
                                                               CEditorPlacedObject *cur), 0x00457930)

// ----------------------------------------------------------------------------
// Chunk 2 (PREP P063c/P063d): the wind field and the ground visible set.
//
// Grow-only byte list used by the ground visible set (0x0045d3e0 AddTileCoord reads all
// six fields; the differential self-test of 0x0045d390/0x0045d3e0 proves these offsets and
// their meaning against the original code).
struct CGroundTileList {
    uint8_t *data;      // +0x00 `count` records of `stride` bytes (the visible set stores
                        //   4-byte (int16 x, int16 y) pairs: 0x0045d3e0 copies a 4-byte
                        //   stack pair, `stride` bytes wide - digest M063 "stride must be 4")
    int32_t count;      // +0x04 records in use
    int32_t stride;     // +0x08 bytes per record
    int32_t cap;        // +0x0c records allocated (grow test count == cap at 0x0045d407)
    int32_t grow;       // +0x10 records added when the buffer grows
    int32_t zero_new;   // +0x14 nonzero: freshly grown bytes are zero-filled
};
static_assert(sizeof(CGroundTileList) == 0x18, "CGroundTileList size");
static_assert(offsetof(CGroundTileList, data) == 0x00, "CGroundTileList::data");
static_assert(offsetof(CGroundTileList, count) == 0x04, "CGroundTileList::count");
static_assert(offsetof(CGroundTileList, stride) == 0x08, "CGroundTileList::stride");
static_assert(offsetof(CGroundTileList, cap) == 0x0c, "CGroundTileList::cap");
static_assert(offsetof(CGroundTileList, grow) == 0x10, "CGroundTileList::grow");
static_assert(offsetof(CGroundTileList, zero_new) == 0x14, "CGroundTileList::zero_new");

// Ground visible set: the sub-object at CGroundTileMap + 0x64 (scenevis.h:68, reached as
// `ADD ECX,0x64; CALL 0x0045d3e0` at 0x004da398). Only the fields the M063 functions
// touch are named; the rest of scenevis.h's 0x60-byte block stays opaque padding.
// One terrain tile cell: 0x0045d4e0 indexes the row array as rows[y] + 16*x
// (0x0045d57a..0x0045d580, seen in the chunk-2 asm). 0x0045d5a0 reads +0x00/+0x04 as the
// cell's world X/Z (FLD [EDI], FLD [EDI+4] at 0x0045d5fd/0x0045d5fa) and the quadrant
// mask byte at +0x0c (MOV AL,[EDI+0xc] 0x0045d5c8; values 1..15 select the jump-table
// case, 0/>15 -> DEC/CMP 0xe/JA 0x0045ee7a = return).
struct CGroundTileCell {
    float x;              // +0x00 world X
    float z;              // +0x04 world Z
    uint8_t active[4];    // +0x08..+0x0b per-quadrant state (asm 0x0045cfbd..0x0045d0e7,
                          //   seen THIS session): 0x0045cf40 reads them (all zero -> the
                          //   scan stops early), clears one when all four sample heights
                          //   of that quadrant are above 0x0053c180 (2.5), and rebuilds
                          //   `mask` from the four bytes; 0x0045d100 instead writes
                          //   '?' + count (ADD AL,0x3f, only when the count is non-zero)
                          //   and never touches `mask`
    uint8_t mask;         // +0x0c bit0..bit3 = TL,TR,BL,BR sub-quadrants (1..15 here)
    uint8_t unk_00d[3];   // +0x0d
};
static_assert(sizeof(CGroundTileCell) == 0x10, "CGroundTileCell size");
static_assert(offsetof(CGroundTileCell, x) == 0x00, "CGroundTileCell x");
static_assert(offsetof(CGroundTileCell, z) == 0x04, "CGroundTileCell z");
static_assert(offsetof(CGroundTileCell, active) == 0x08, "CGroundTileCell active");
static_assert(offsetof(CGroundTileCell, mask) == 0x0c, "CGroundTileCell mask");

struct CGroundVisibleSet {
    CGroundTileList *list;  // +0x00
    int32_t min_x;          // +0x04 Clear sets 0x07ffffff, AddTileCoord takes the min
    int32_t min_y;          // +0x08
    int32_t max_x;          // +0x0c Clear sets 0x80000000, AddTileCoord takes the max
    int32_t max_y;          // +0x10
    int32_t cached_w;       // +0x14 last (max_x-min_x+1) the vb was sized for:
                            //   0x0045f510 grows when the current w exceeds it, ctor 0x0045f620 zeroes
    int32_t cached_h;       // +0x18 same for h = (max_y-min_y+1)
    int32_t vb_count;       // +0x1c vertex-record count (0x0045d4e0 stamp-clear loop bound;
                            //   = row_count_h2 * tile_row_stride after 0x0045f510)
    int32_t tile_row_stride;// +0x20 tile cells per terrain row: 0x0045f1a0 computes
                            // ((y-min_y)*stride - min_x + x) * 2 (asm MOV ECX,[ECX+0x20],
                            // SHL EAX,1 at 0x0045f1b5/0x0045f1b8, seen THIS session)
    int32_t row_count_h2;   // +0x24 2*cached_h+1 record-rows (0x0045f510)
    int32_t row_stride2;    // +0x28 2*tile_row_stride (0x0045f510; base of sub_idx[6..8])
    uint32_t frame_stamp;   // +0x2c per-frame stamp, INC and wrapped to 0 (0x0045d4fd..0x0045d52a)
    uint8_t *vb;            // +0x30 vertex buffer: 0x20-byte records, stamp word at +0x18
    int32_t unk_034;        // +0x34 zeroed by the ctor 0x0045f620; nothing else seen
    int32_t sub_idx[9];     // +0x38..+0x58: vertex-record index of 3x3 sub-vertex k
                            // (inline blocks read [EBP+0x38+4k], EBP = set: 0x0045d5e1,
                            // 0x0045d6f4, ... and 0x0045f180 indexes the same slots,
                            // seen THIS session)
};
static_assert(sizeof(CGroundVisibleSet) == 0x5c, "CGroundVisibleSet size");
static_assert(offsetof(CGroundVisibleSet, tile_row_stride) == 0x20, "CGroundVisibleSet stride");
static_assert(offsetof(CGroundVisibleSet, sub_idx) == 0x38, "CGroundVisibleSet sub_idx");
static_assert(offsetof(CGroundVisibleSet, list) == 0x00, "CGroundVisibleSet::list");
static_assert(offsetof(CGroundVisibleSet, min_x) == 0x04, "CGroundVisibleSet::min_x");
static_assert(offsetof(CGroundVisibleSet, min_y) == 0x08, "CGroundVisibleSet::min_y");
static_assert(offsetof(CGroundVisibleSet, max_x) == 0x0c, "CGroundVisibleSet::max_x");
static_assert(offsetof(CGroundVisibleSet, max_y) == 0x10, "CGroundVisibleSet::max_y");
static_assert(offsetof(CGroundVisibleSet, vb_count) == 0x1c, "CGroundVisibleSet::vb_count");
static_assert(offsetof(CGroundVisibleSet, frame_stamp) == 0x2c, "CGroundVisibleSet::frame_stamp");
static_assert(offsetof(CGroundVisibleSet, vb) == 0x30, "CGroundVisibleSet::vb");
static_assert(offsetof(CGroundVisibleSet, cached_w) == 0x14, "CGroundVisibleSet::cached_w");
static_assert(offsetof(CGroundVisibleSet, cached_h) == 0x18, "CGroundVisibleSet::cached_h");
static_assert(offsetof(CGroundVisibleSet, row_count_h2) == 0x24, "CGroundVisibleSet::row_count_h2");
static_assert(offsetof(CGroundVisibleSet, row_stride2) == 0x28, "CGroundVisibleSet::row_stride2");
static_assert(offsetof(CGroundVisibleSet, unk_034) == 0x34, "CGroundVisibleSet::unk_034");

// Wind-field grid cell table, 128x128 x 8 bytes (0x0045cc30 indexes z*0x80+x, indices
// clamped 0..0x7f - terrain_map.md:132, and the 0x0045cc30 differential self-test).

// Callee macros for the not-yet-rebuilt halves of this family (profiled in the M063/M064
// reply review; terrain_map.md:140/152):
// 0x0045f510: thiscall(self), RET 0 - grow the vertex buffer / reset frame stamps.
#define GroundVisibleSet_EnsureVertexBufferCapacity \
    RE_FUNC(void(__attribute__((thiscall)) *)(CGroundVisibleSet *), 0x0045f510)
// 0x0045d5a0: thiscall(ECX = terrain tile cell = row + 16*x), 5 stack args, RET 0x14
// (tail POP EDI/ESI/EBP/EBX; ADD ESP,0xc; RET 0x14 at 0x0045ee6e..0x0045ee83, seen THIS
// session). The function itself is rebuilt in world.cpp (chunk 3); this macro stays so
// the call inside GroundVisibleSet_TransformVisibleTiles still goes through the VA and
// A/B (STRAT_RE_DISABLE) can keep the original.
#define GroundTile_TransformSubTiles \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *cell, int x, int y, int p2, int p3, \
                                              CGroundVisibleSet *vis), 0x0045d5a0)

// ---- callees of 0x0045d5a0 (all original code, called through these macros) ----
// 0x0045eec0 (terrain_map.md:146): thiscall(ECX = fog object 0x005be600; pos vec3*,
// camera int, vertex), RET 0xc, EAX always 1 (tail MOV EAX,1; POP ESI; RET 0xc at
// 0x0045efbe). Gate: [fog+0x00]!=0 && [fog+0x10]==0 && [fog+0x1c]==0; mode 2 writes
// vertex+0x14, mode 1 vertex+0x10 from fog+0x40[clamp(__ftol,0,0x5f)], other nonzero
// modes write 0xffffffff/0 (Ghidra C of 0x0045eec0, THIS session).
#define GroundFog_ApplyVertexFogColor \
    RE_FUNC(void(__attribute__((thiscall)) *)(void *fog, float *pos, int cam, void *vertex), \
            0x0045eec0)
// 0x0045efd0 (terrain_map.md:147): thiscall(ECX = cell; frame stamp, sub k, camera p2,
// float matrix, out vertex), RET 0x14. The arg order follows the push sequence of the
// pair blocks (e.g. 0x0045e816..0x0045e807 / 0x0045e790..0x0045e7a0, THIS session: the
// register variant still marshals (stamp,k,p2,matrix,vertex)). It tests the record stamp
// itself (+0x18 != stamp), stores the stamp, and does the same projection as the inline
// blocks of 0x0045d5a0 plus its own fog path (Ghidra C, THIS session).
#define GroundTileCell_TransformSingleSubTileVertex \
    RE_FUNC(void(__attribute__((thiscall)) *)(CGroundTileCell *cell, uint32_t stamp, int k, \
                                              int p2, const float *m, uint8_t *v), 0x0045efd0)
// 0x0045f180 (terrain_map.md:148): thiscall(self; tile_vb, k), RET 8 ->
// tile_vb + sub_idx[k]*32 (asm 0x0045f180..0x0045f18e, size 20, THIS session).
#define GroundVisibleSet_GetSubVertexPtr \
    RE_FUNC(uint8_t*(__attribute__((thiscall)) *)(CGroundVisibleSet *, uint8_t *, int), \
            0x0045f180)
// 0x0045f1a0 (terrain_map.md:149): thiscall(self; x, y), RET 8 ->
// ((y - min_y) * tile_row_stride - min_x + x) * 2 (size 29, SHL EAX,1 real, THIS session).
#define GroundVisibleSet_GetTileBaseVertexIndex \
    RE_FUNC(int(__attribute__((thiscall)) *)(CGroundVisibleSet *, int, int), 0x0045f1a0)

// ---- render-state globals used by the ground-tile projection (all .data) ----
// The floats 0x005ac8c0..0x005ac958 are written every frame by 0x0045d4e0 (chunk 2) and
// read by 0x0045d5a0/0x0045efd0 (FMUL/FADD constants in the inline blocks, THIS session).
// Not const: 0x0045ce50 (chunk 6) recomputes XScale/XBias/YScale/YBias from the screen
// viewport - FSTP at 0x0045cefe/0x0045cf0e/0x0045cf26/0x0045cf2c, seen THIS session -
// and 0x0045d4e0 writes ClampMinY (world.cpp: RE_GLOBAL(float, 0x005ac8c4)).
// 3x3 sub-vertex offsets: 9 float pairs at 0x005ac068 (X,Z per sub-vertex), FADD
// [0x005ac068+8k]/[0x005ac06c+8k] in every inline block (constant dump THIS session).
// Not const: GroundTileMap_InitSubTileOffsetsAndUVTable 0x0045d240 fills this table
// (chunk 5; the fill is covered by that function's differential self-test).
// 8x8 ground-tile UV table: 64 cells of 8 floats (0x20 bytes) = 0x800 bytes at
// 0x005ac0b0, written by the same 0x0045d240 (cell order (u1,v1)(u1,v0)(u0,v0)(u0,v1),
// proven by the differential self-test that compares the whole block).
// The fog object CFogTableManager (sky.h:34, globals.h:954 g_FogTableManager_5be600):
// fixed `this` of 0x0045eec0 (MOV ECX,0x5be600 at 0x0045d61d).

// ----------------------------------------------------------------------------
// Chunk 4 (PREP P063f): the world-model registration tables used by
// 0x0045a090 LoadWorldModels (rebuilt in world.cpp).
//
// One model-registration slot, 0x20 bytes, array of 100 at 0x0058a0d8. The asm
// cursor (EBP at 0x0045a0f0-loop / 0x0045a956) starts at 0x0058a0f0 = record+0x18
// and walks +0x20 (ADD EBP,0x20 0x0045a899); all slot fields are read relative to
// that cursor (0x0045a5d1..0x0045a650, 0x0045a815..0x0045a861, THIS session):
// single = [EBP-0x18] (+0x00), loader = [EBP-0x14] (+0x04, = ECX of 0x004cc540),
// index = [EBP-0x10] (+0x08), table = [EBP-0xc] (+0x0c), the four dwords +0x10..
// +0x1c = [EBP-8],[EBP-4],[EBP],[EBP+4] pushed to 0x004cc540.
struct CWorldModelSlot {
    int32_t  single;   // +0x00 model pointer used when table == NULL (LEA [EBP-0x18])
    void    *loader;   // +0x04 nonzero: ECX "this" of 0x004cc540; 0: "Unable to load unit %d\n" (0x0054229c)
    int32_t  index;    // +0x08 index into table
    int32_t *table;    // +0x0c table of loaded model pointers (NULL: use `single`)
    int32_t  arg0;     // +0x10 loader stack arg 2
    int32_t  arg1;     // +0x14 loader stack arg 3
    int32_t  arg2;     // +0x18 loader stack arg 4
    int32_t  arg3;     // +0x1c loader stack arg 5
};
static_assert(sizeof(CWorldModelSlot) == 0x20, "CWorldModelSlot size (EBP +0x20 stride 0x0045a899)");
static_assert(offsetof(CWorldModelSlot, single) == 0x00, "CWorldModelSlot::single");
static_assert(offsetof(CWorldModelSlot, loader) == 0x04, "CWorldModelSlot::loader");
static_assert(offsetof(CWorldModelSlot, index) == 0x08, "CWorldModelSlot::index");
static_assert(offsetof(CWorldModelSlot, table) == 0x0c, "CWorldModelSlot::table");
static_assert(offsetof(CWorldModelSlot, arg0) == 0x10, "CWorldModelSlot::arg0");
static_assert(offsetof(CWorldModelSlot, arg1) == 0x14, "CWorldModelSlot::arg1");
static_assert(offsetof(CWorldModelSlot, arg2) == 0x18, "CWorldModelSlot::arg2");
static_assert(offsetof(CWorldModelSlot, arg3) == 0x1c, "CWorldModelSlot::arg3");

// One accepted world model, 0x1c bytes, array at 0x0058b180. The parse cursor
// ([ESP+0x18] init MOV 0x0058b190 at 0x0045a20d) = record+0x10: the name is copied
// to cursor-0x10 (0x0045a87a), code/type/slot to [cursor],[+4],[+8] (0x0045a8a6..ab)
// and the cursor steps ADD 0x1c (0x0045a8af); the pointer fill uses base 0x0058b180
// (MOV EAX,0x58b180 0x0045a932). The 28-byte "record [obj+0x154]*28 at 0x0058b194"
// of chunk 1 (world.cpp:34) is this same array read at record+0x14 = type.
struct CWorldModelEntry {
    char    name[0x10]; // +0x00 third token of the line (3rd/4th token truncated: tok3[15]=0 0x0045a313)
    int32_t code;       // +0x10 two-char file code 0x4654/0x464d/0x4643/0x4642/0x4647
    int32_t type;       // +0x14 type index 0..0xe (terrain..nav, see c_worldModelTypeRows)
    int32_t slot;       // +0x18 index into g_pUnitStringBlock_576948 for the 4th token, 0 if none
};
static_assert(sizeof(CWorldModelEntry) == 0x1c, "CWorldModelEntry size (cursor +0x1c 0x0045a8af)");
static_assert(offsetof(CWorldModelEntry, name) == 0x00, "CWorldModelEntry::name");
static_assert(offsetof(CWorldModelEntry, code) == 0x10, "CWorldModelEntry::code");
static_assert(offsetof(CWorldModelEntry, type) == 0x14, "CWorldModelEntry::type");
static_assert(offsetof(CWorldModelEntry, slot) == 0x18, "CWorldModelEntry::slot");

// The model slot pool and accepted-entry array (counts capped by the EBP==0x0058ad70
// overflow test = Slots+100, 0x0045a79c; entry count stored to 0x00589c8c at 0x0045a913).

// ----------------------------------------------------------------------------
// Chunk 6 (PREP P063k/P063l): the wind-grid rasterizer 0x0045c4e0, the viewport
// transform 0x0045ce50 and the ground-cell terrain masks 0x0045cf40/0x0045d100.

// 128x128 wind-vector grid: 8-byte (x,z) float pairs, 0x20000 bytes at
// 0x0058c038..0x005ac038 (zeroed by 0x0045c4e0; sampled as a raw 8-byte copy by
// 0x0045cc30, chunk 2). g_WindGridBase_58c038 above stays the byte view.
struct WindGridCell {
    float x;   // +0x00
    float z;   // +0x04
};
static_assert(sizeof(WindGridCell) == 0x08, "WindGridCell size");

// The 11-dword screen-viewport description 0x0045ce50 copies from its thiscall
// caller object into TWO .data copies (REP MOVSD with ECX=0xb at 0x0045ce7b and
// 0x0045ceba, seen THIS session). The four dwords read back are consumed as
// INTEGERS (FILD qword slots whose high dword is the XORed EDX = 0, i.e. a
// zero-extended uint32: 0x0045ce83..0x0045ce9d, 0x0045ceb4..0x0045cedc,
// 0x0045cee8..0x0045cef0). The second copy's +0x14..+0x20 dwords are then
// overwritten with 0.0, 0.0, 640.0 and 480.0 (FSTP 0x0045cebc/0x0045cee2/
// 0x0045cef6/0x0045cf1e from .rdata 0x0053c170/74/78).
struct CGroundViewportDesc {
    uint32_t unk_00;     // +0x00 never read
    uint32_t org_x;      // +0x04 read at 0x0045cea5 ([0x005ac8e4])
    uint32_t org_y;      // +0x08 read at 0x0045ced2 ([0x005ac8e8])
    uint32_t size_x;     // +0x0c FILD at 0x0045ce89 and 0x0045cedc ([0x005ac8ec])
    uint32_t size_y;     // +0x10 FILD at 0x0045ce7d ([0x005ac8f0])
    float view_x14;      // +0x14 = 0.0f in the second copy (0x005ac924)
    float view_y18;      // +0x18 = 0.0f (0x005ac928)
    float view_w1c;      // +0x1c = 640.0f (0x005ac92c)
    float view_h20;      // +0x20 = 480.0f (0x005ac930)
    uint32_t unk_24;     // +0x24
    uint32_t unk_28;     // +0x28
};
static_assert(sizeof(CGroundViewportDesc) == 0x2c, "11 dwords (REP MOVSD ECX=0xb)");
static_assert(offsetof(CGroundViewportDesc, org_x) == 0x04, "viewport org_x");
static_assert(offsetof(CGroundViewportDesc, org_y) == 0x08, "viewport org_y");
static_assert(offsetof(CGroundViewportDesc, size_x) == 0x0c, "viewport size_x");
static_assert(offsetof(CGroundViewportDesc, size_y) == 0x10, "viewport size_y");
static_assert(offsetof(CGroundViewportDesc, view_h20) == 0x20, "viewport view_h20");

// ----------------------------------------------------------------------------
// I83 chunk 2 (PREP P071e-P071h, M071): the palette/sprite sheet object behind
// the active palette (g_pFontAtlasHdr_5b3930 0x005b3930). Fields/size from the
// P071h prep (Argon audited those bodies against the whole asm; the offsets are
// used by 0x00475a60 Palette_FindClosestColorIndex, 0x004769a0
// CSpriteSheet_AllocateBlank and 0x00476ff0 CSpriteSheet_Dtor in src/game/world.cpp).
// surface is a plain void* (IDirectDrawSurface2*) so this header stays ddraw-free
// (sprite.h convention).
#pragma pack(push, 1)
struct CSpriteSheet {
    int16_t  width;              // +0x00
    int16_t  height;             // +0x02
    uint8_t *pixels8;            // +0x04
    uint16_t *pixels16;          // +0x08
    uint8_t *palette24;          // +0x0c  256 RGB bytes (Palette_FindClosestColorIndex walks it)
    uint16_t *palette16;         // +0x10  NULL in 8-bit display mode
    uint8_t **rows8;             // +0x14  row[y] = pixels8 + y*width
    uint16_t **rows16;           // +0x18
    void     *surface;           // +0x1c  IDirectDrawSurface2* (hardware sheet)
    int16_t  isHardwareSurface;  // +0x20
};
#pragma pack(pop)
static_assert(sizeof(CSpriteSheet) == 0x22, "CSpriteSheet size");
static_assert(offsetof(CSpriteSheet, width) == 0x00, "CSpriteSheet width");
static_assert(offsetof(CSpriteSheet, pixels8) == 0x04, "CSpriteSheet pixels8");
static_assert(offsetof(CSpriteSheet, palette24) == 0x0c, "CSpriteSheet palette24");
static_assert(offsetof(CSpriteSheet, palette16) == 0x10, "CSpriteSheet palette16");
static_assert(offsetof(CSpriteSheet, rows8) == 0x14, "CSpriteSheet rows8");
static_assert(offsetof(CSpriteSheet, surface) == 0x1c, "CSpriteSheet surface");
static_assert(offsetof(CSpriteSheet, isHardwareSurface) == 0x20, "CSpriteSheet isHardwareSurface");


// ----------------------------------------------------------------------------
// I90 chunk 1 (M078_reply): the jumpgate / collision object family. Layouts from
// the M078 reply, CONFIRMED by the CJumpgateObject_Ctor 0x0048dd80 asm read IN
// FULL this session: field immediates [ESI+0x70]/[0x74]/[0x78]/[0x9c],
// [ESI+0x4f0..0x504], [ESI+0x548]/[0x54c byte]/[0x550]/[0x554] and the 4x
// Obb_Ctor loop over [this+0xa0] with stride ADD 0x114 (= sizeof
// COrientedBoundingBox, obb.h - its +0x110 execBuf == the reply's
// m_pDebugExecBuf). CCollisionObject_Ctor 0x00492d60 writes the base part.

#pragma pack(push, 1)
struct CHeightfieldGrid;                 // full definition in heightfield.h
struct CContourPolygon {
    Vec3f *vertices;                     // +0x00
    int32_t numVertices;                 // +0x04 (zeroed by the ctor at [ESI+0x78])
    float radius;                        // +0x08 (004934af FSTP: float sqrt of +0x0c's sum)
    float radiusSq;                      // +0x0c
    float minX, minZ, maxX, maxZ;        // +0x10..+0x1c
    float centerX, centerZ;              // +0x20, +0x24
};
static_assert(offsetof(CContourPolygon, numVertices) == 0x04, "CContourPolygon");
static_assert(offsetof(CContourPolygon, radiusSq) == 0x0c, "CContourPolygon");
static_assert(offsetof(CContourPolygon, centerX) == 0x20, "CContourPolygon");
static_assert(sizeof(CContourPolygon) == 0x28, "CContourPolygon size");
// Input for CCollisionObject_InitMultipleContours 0x004932f0: the arg pointer is
// read as [pList]=count (00493333) and [pList+4]=items (00493363); each item is
// 8 bytes with numVertices at +0 (CMP dword [ECX+EBX*8],1 at 00493366) and the
// vertex pointer at +4 (MOV EDX,[EAX+0x4] at 00493389).
struct ContourDataItem {
    int32_t numVertices;                 // +0x00
    float *pVertices;                    // +0x04
};
struct ContourDataList {
    int32_t count;                       // +0x00
    ContourDataItem *items;              // +0x04
};
static_assert(sizeof(ContourDataItem) == 0x08, "ContourDataItem size");
static_assert(offsetof(ContourDataList, items) == 0x04, "ContourDataList");
struct CCollisionObject {
    void *vtable;                        // +0x00
    uint8_t unk_04[0x04];                // +0x04 (deleting-dtor flag byte read at 0049310c)
    void *m_pModelInst;                  // +0x08 (004931b4 MOV [ECX+0x8],EAX)
    float m_worldPos[3];                 // +0x0c..+0x14 (004931ba-004931c6 dword copies)
    uint8_t unk_18[0x10];                // +0x18
    CHeightfieldGrid *m_pHeightfield;    // +0x28
    uint8_t unk_2c[0x08];                // +0x2c
    int32_t m_bIgnoreHeightfieldCheck;   // +0x34
    void *m_pWorldEntity;                // +0x38 (00493250 MOV ECX,[ECX+0x38] -> vcall slot[3] RET 8)
    CContourPolygon *m_pContours;        // +0x3c
    int32_t m_numContours;               // +0x40
    int32_t *m_pContourOutcodes;         // +0x44
    int32_t *m_pActiveEdges;             // +0x48
    int32_t m_scratch4cSize;             // +0x4c (element count the +0x44 buffer was sized for; 004934bf/004934e9)
    int32_t m_scratch50Size;             // +0x50 (same for +0x48; 004934ef/0049351b)
    int32_t m_numActiveEdges;            // +0x54
    uint8_t unk_58[0x10];                // +0x58
    void *m_pDebugExecBuf;               // +0x68 (00493542 test; 0x68 also a vtable slot write)
    int32_t m_debugHighlightToggle;      // +0x6c (004939b9 read; 00493a59 XOR/SETZ write;
                                         // 0x00493a80 terrain dtor path keeps it raw)
};
static_assert(offsetof(CCollisionObject, m_debugHighlightToggle) == 0x6c, "CCollisionObject");
static_assert(offsetof(CCollisionObject, m_pModelInst) == 0x08, "CCollisionObject");
static_assert(offsetof(CCollisionObject, m_worldPos) == 0x0c, "CCollisionObject");
static_assert(offsetof(CCollisionObject, m_pHeightfield) == 0x28, "CCollisionObject");
static_assert(offsetof(CCollisionObject, m_pWorldEntity) == 0x38, "CCollisionObject");
static_assert(offsetof(CCollisionObject, m_pContours) == 0x3c, "CCollisionObject");
static_assert(offsetof(CCollisionObject, m_numActiveEdges) == 0x54, "CCollisionObject");
static_assert(sizeof(CCollisionObject) == 0x70, "CCollisionObject size");
struct CJumpgateObject : public CCollisionObject {
    void *m_pGameObject;                 // +0x70 (MOV [ESI+0x70],EDX 0048de10)
    CContourPolygon m_TriggerZone;       // +0x74 (0048ddbd/dc0 zero [ESI+0x78]/[ESI+0x74])
    int32_t unk_9c;                      // +0x9c
    COrientedBoundingBox m_Pillars[4];   // +0xa0, stride 0x114 (0048dda0 ADD EDI,0x114)
    int32_t m_numPillars;                // +0x4f0
    int32_t unk_4f4;                     // +0x4f4
    int32_t unk_4f8;                     // +0x4f8 (ctor: -1)
    int32_t unk_4fc;                     // +0x4fc (ctor: -2)
    float unk_500;                       // +0x500 (ctor: 0.3f imm 0x3e99999a)
    int32_t m_timer;                     // +0x504 (rand 0x005283a0 % 3000)
    void *m_pActiveFortresses[16];       // +0x508
    int32_t m_numActiveFortresses;       // +0x548
    uint8_t m_unk54c;                    // +0x54c (byte stores at 0048ddc3 AND 0048de00)
    uint8_t pad_54d[3];                  // +0x54d
    int32_t m_isServerOrLocal;           // +0x550
    int32_t m_networkSeq;                // +0x554
};
static_assert(offsetof(CJumpgateObject, m_pGameObject) == 0x70, "CJumpgateObject");
static_assert(offsetof(CJumpgateObject, m_TriggerZone) == 0x74, "CJumpgateObject");
static_assert(offsetof(CJumpgateObject, m_Pillars) == 0xa0, "CJumpgateObject");
static_assert(offsetof(CJumpgateObject, m_numPillars) == 0x4f0, "CJumpgateObject");
static_assert(offsetof(CJumpgateObject, m_timer) == 0x504, "CJumpgateObject");
static_assert(offsetof(CJumpgateObject, m_pActiveFortresses) == 0x508, "CJumpgateObject");
static_assert(offsetof(CJumpgateObject, m_unk54c) == 0x54c, "CJumpgateObject");
static_assert(offsetof(CJumpgateObject, m_isServerOrLocal) == 0x550, "CJumpgateObject");
static_assert(offsetof(CJumpgateObject, m_networkSeq) == 0x554, "CJumpgateObject");
static_assert(sizeof(CJumpgateObject) == 0x558, "CJumpgateObject size");
#pragma pack(pop)
