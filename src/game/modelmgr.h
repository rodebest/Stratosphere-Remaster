// Stratosphere rebuild - Milestone I12: the M027 model-manager subsystem
// (C:\strat\strat\jsource\Modelmgr.cpp, the 20 functions 0x004ce200..0x004cfe60).
//
// All 20 are hooked by this header + src/game/modelmgr.cpp:
//   chunk 1: 0x004ce200 Init, 0x004ce270 Destroy, 0x004ce360 SetDirectory,
//   0x004ce3b0 AddRecord, 0x004ce780 SetAt, 0x004ce7d0 FreeSubObject,
//   0x004ce830 FindIndex, 0x004ce8c0 LoadAll, 0x004ceac0 GetModel, 0x004ceb00 LoadP3,
//   0x004cec50 LoadM3, 0x004cedc0 FileToModel.
//   chunk 2: 0x004cef00 SaveFile, 0x004ceff0 BuildCacheName, 0x004cf200
//   CacheSaveRecords, 0x004cf330 CacheLoadMesh, 0x004cf5e0 CacheSaveArray,
//   0x004cf750 CacheLoadArray, 0x004cfa50 ReadFixedVertices, 0x004cfe60
//   BuildGrayPalette.
// The chunk-2 bodies were re-read from decomp/strat_all.asm in the 2026-10-28
// I12-chunk-2 session (all 8 dumped in full).
//
// Canonical names: docs/subsystems/modelmgr_map.md s9 table (Ghidra already carries
// these names for all 20). Subsystem facts verified against decomp/strat_all.asm in
// the 2026-10-28 I12-chunk-1 session (every function body dumped); earlier evidence
// is RE_NOTES.md s12 / modelmgr_map.md.
//
// Shared types reused instead of reply-local copies:
//   CDynArray (src/game/containers.h) - the reply's "ModelContainer" (same 0x18 layout)
//   CVirtualFile/CFileManager/g_pFileManager (src/game/vfs.h) - the model/cache file I/O
//   Mem_Alloc/Mem_Free (src/game/strat.h)
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "strat.h"
#include "vfs.h"
#include "containers.h"
#include "shared_structs.h" // H2 (session 186): D3DExecuteBufferDescRaw - one definition there

struct ModelProto;

// One model record in the manager's CDynArray; stride 0x34 is stored in
// CDynArray.nElemSize by Modelmgr_Init (MOV [ESI+0x8],0x34 @0x004ce249).
// Field offsets seen in decomp/strat_all.asm THIS session: strncpy into +0x00 with
// count 0x1f (0x004ce3e4), id compare [EDI+0x20] (0x004ce5dc), proto pointer
// [ESI+0x24] (0x004ce2d4), free-slot +0x28 (ARG3 store @0x004ce511), radius FCOMP
// [EDI+0x2c] (0x004ce75c), model pointer [ESI+0x30] (0x004ce2c7).
struct ModelEntry {
    char        name[0x20];  // +0x00 (the original's AddRecord strncpy(dst,src,0x1f) leaves
                             //       byte [name+0x1f] as stack residue; the rebuild pins it
                             //       to 0 - M140g-6, snap-838 residue 0x00 vs 0x3F gate FAIL)
    int32_t     id;          // +0x20
    ModelProto *proto;       // +0x24
    int32_t     unk_28;      // +0x28 (ARG3 of AddRecord; never read in the dumped fns)
    float       radius;      // +0x2c (XZ bounding area, see Modelmgr_AddRecord)
    void       *model;       // +0x30 (model class object, 0x68 B, type 2/3)
};
static_assert(offsetof(ModelEntry, name)   == 0x00, "ModelEntry::name");
static_assert(offsetof(ModelEntry, id)     == 0x20, "ModelEntry::id");
static_assert(offsetof(ModelEntry, proto)  == 0x24, "ModelEntry::proto");
static_assert(offsetof(ModelEntry, unk_28) == 0x28, "ModelEntry::unk_28");
static_assert(offsetof(ModelEntry, radius) == 0x2c, "ModelEntry::radius");
static_assert(offsetof(ModelEntry, model)  == 0x30, "ModelEntry::model");
static_assert(sizeof(ModelEntry) == 0x34, "ModelEntry size (stride stored @0x004ce249)");

// The proto/model-definition record, 0xfc bytes: Mem_Alloc(0xfc) at 0x004ce3f4 and
// a whole-object copy of exactly 0x3f dwords (MOV ECX,0x3f + REP MOVSD @0x004ce477).
// Field offsets are the AddRecord zero-init stores (0x004ce414..0x004ce46b), the deep
// copy of +0xec/+0xf4 (buffers) and +0xf0/+0xf8 (their counts) at 0x004ce484..0x004ce4e5,
// and Modelmgr_Destroy's release of +0xd8/+0xec/+0xf4 (0x004ce2db..0x004ce315).
// +0x90 holds a C3D model object pointer; its first dword is the char* name
// (strncpy source `MOV ECX,[EAX]` @0x004ce3e2) and its +0x0e is the 16-float
// transform matrix that BuildCacheName/radius math read (ADD EAX,0xe @0x004ce535).
struct ModelProto {
    uint8_t  unk_00[0x40];   // +0x00 (only seen copied whole; no named field in chunk 1)
    int32_t  unk_40;         // +0x40
    uint8_t  unk_44[0x40];   // +0x44
    uint8_t  unk_84;         // +0x84
    uint8_t  unk_85;         // +0x85
    uint8_t  unk_86[2];      // +0x86
    int32_t  unk_88;         // +0x88
    int32_t  unk_8c;         // +0x8c
    void    *obj3d;          // +0x90 (char* name at +0x00, float matrix[16] at +0x0e)
    uint32_t unk_94[0x11];   // +0x94 (zeroed 0x11 dwords @0x004ce42f)
    void    *render_inst;    // +0xd8 (COM/render instance; deleting-dtor vtbl+0(1))
    int32_t  unk_dc;         // +0xdc
    int32_t  unk_e0;         // +0xe0
    int32_t  unk_e4;         // +0xe4
    int32_t  unk_e8;         // +0xe8 (init -1 @0x004ce44f)
    void    *buf_ec;         // +0xec (count_f0 records of 0x0c bytes)
    int32_t  count_f0;       // +0xf0
    void    *buf_f4;         // +0xf4 (count_f8 dwords)
    int32_t  count_f8;       // +0xf8
};
static_assert(offsetof(ModelProto, unk_40)      == 0x40, "ModelProto::unk_40");
static_assert(offsetof(ModelProto, unk_84)      == 0x84, "ModelProto::unk_84");
static_assert(offsetof(ModelProto, unk_85)      == 0x85, "ModelProto::unk_85");
static_assert(offsetof(ModelProto, unk_88)      == 0x88, "ModelProto::unk_88");
static_assert(offsetof(ModelProto, unk_8c)      == 0x8c, "ModelProto::unk_8c");
static_assert(offsetof(ModelProto, obj3d)       == 0x90, "ModelProto::obj3d");
static_assert(offsetof(ModelProto, unk_94)      == 0x94, "ModelProto::unk_94");
static_assert(offsetof(ModelProto, render_inst) == 0xd8, "ModelProto::render_inst");
static_assert(offsetof(ModelProto, unk_dc)      == 0xdc, "ModelProto::unk_dc");
static_assert(offsetof(ModelProto, unk_e0)      == 0xe0, "ModelProto::unk_e0");
static_assert(offsetof(ModelProto, unk_e4)      == 0xe4, "ModelProto::unk_e4");
static_assert(offsetof(ModelProto, unk_e8)      == 0xe8, "ModelProto::unk_e8");
static_assert(offsetof(ModelProto, buf_ec)      == 0xec, "ModelProto::buf_ec");
static_assert(offsetof(ModelProto, count_f0)    == 0xf0, "ModelProto::count_f0");
static_assert(offsetof(ModelProto, buf_f4)      == 0xf4, "ModelProto::buf_f4");
static_assert(offsetof(ModelProto, count_f8)    == 0xf8, "ModelProto::count_f8");
static_assert(sizeof(ModelProto) == 0xfc, "ModelProto size (alloc 0x004ce3f4 + 0x3f-dword copy)");

// The model manager. Three instances are allocated by the boot code LoadWorldModels
// (0x0045a090) via
// Mem_Alloc(0x98) and stored in the globals 0x0058bf04/08/0c (modelmgr_map.md s2,
// sizes/offsets quoted from its dump; the field offsets +0x90/+0x94 and the directory
// start +0x04 were re-read from the chunk-1 asm this session).
struct Modelmgr {
    int32_t   init_flag;         // +0x00 (Init arg; Destroy/LoadAll gate on it)
    char      directory[0x8c];   // +0x04 (cache/model dir; empty = build via factory)
    CDynArray *entries;          // +0x90 (ModelEntry elements, stride 0x34)
    int32_t   loaded;            // +0x94 (LoadAll sets 1; AddRecord then refuses)
};
static_assert(offsetof(Modelmgr, init_flag) == 0x00, "Modelmgr::init_flag");
static_assert(offsetof(Modelmgr, directory) == 0x04, "Modelmgr::directory");
static_assert(offsetof(Modelmgr, entries)   == 0x90, "Modelmgr::entries");
static_assert(offsetof(Modelmgr, loaded)    == 0x94, "Modelmgr::loaded");
static_assert(sizeof(Modelmgr) == 0x98, "Modelmgr size (LoadWorldModels 0x0045a090 allocates 0x98 - map s2)");

// .P cache record array (Modelmgr_LoadP3 output). {count, items} pair layout:
// MOV [EDI],EAX / MOV [EDI+4],EAX @0x004cec0f/0x004cec11.
// Chunk-2 asm verified the sub-array element type (stride 8, LEA EDI,[ECX+EBP*8]
// @0x004cf6c1):
struct ModelCacheSubArray {
    int32_t count; // +0x00 record count (asm-checked: CacheSaveArray writes it with
                   //       Write(&sub,4,1) @0x004cf6cf; CacheLoadArray reads it @0x004cf942)
    void   *data;  // +0x04 count * 0x0c bytes (asm-checked: Write(sub+4,0xc,*count)
                   //       @0x004cf6fc; malloc(count*0xc) @0x004cf967)
};
static_assert(offsetof(ModelCacheSubArray, count) == 0x00, "ModelCacheSubArray::count");
static_assert(offsetof(ModelCacheSubArray, data)  == 0x04, "ModelCacheSubArray::data");
static_assert(sizeof(ModelCacheSubArray) == 0x08, "ModelCacheSubArray size");

struct ModelCacheArray {
    int32_t             count; // +0x00 (asm-checked: 0x004cec0f)
    ModelCacheSubArray *items; // +0x04 (asm-checked: 0x004cec11)
};
static_assert(offsetof(ModelCacheArray, count) == 0x00, "ModelCacheArray::count");
static_assert(offsetof(ModelCacheArray, items) == 0x04, "ModelCacheArray::items");
static_assert(sizeof(ModelCacheArray) == 0x08, "ModelCacheArray size");

// Model factory passed to Modelmgr_LoadAll: `CALL dword ptr [ESP + 0xc8]` with
// ECX = entry at 0x004ce92f (thiscall, returns the model pointer).
typedef void *(__attribute__((thiscall)) *ModelFactoryFn)(ModelEntry *);

// D3D5 IDirect3DExecuteBuffer argument blocks as used by Modelmgr_ReadFixedVertices
// (0x004cfa50). Sizes are asm-checked from the in-image initialisation:
//   D3DExecuteData: 12 zeroed dwords at 0x004cfb50 (STOSD, LEA ESI,[ESP+0x2c]) and
//     MOV dword [ESP+0x34],0x30 @0x004cfb5f sets dwSize (struct base) = 0x30;
//     dwVertexOffset read back @0x004cfb81 (base+4), dwVertexCount @0x004cfb7d (+8).
//   D3DExecuteBufferDesc: base [ESP+0x18] zeroed 5 dwords, dwSize=0x14 stored at the
//     base @0x004cfb9b; lpData (base+0x10) read back @0x004cfbb9 (+0x28 after the
//     two pushes of the Lock call).
// Field names are the D3D5 SDK names (D3DEXECUTEDATA / D3DEXECUTEBUFFERDESC layout);
// the reply's names kept, "Raw" suffix to avoid clashing with any SDK header.
#include "dx_raw.h"   // D3DExecuteDataRaw: one definition (work log 11.53)
static_assert(offsetof(D3DExecuteDataRaw, dwSize) == 0x00, "D3DExecuteDataRaw::dwSize");
static_assert(offsetof(D3DExecuteDataRaw, dwVertexCount) == 0x08, "D3DExecuteDataRaw::dwVertexCount");
static_assert(sizeof(D3DExecuteDataRaw) == 0x30, "D3DExecuteDataRaw size (0x30 store @0x004cfb5f)");

// D3DExecuteBufferDescRaw: ONE definition in src/game/shared_structs.h (H2,
// session 186; the 0x14/dword-layout notes above moved there with it).
