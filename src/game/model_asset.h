// Model asset types shared by explore.cpp and renderqueue.cpp (review 4.1 / HC3,
// work log 11.62). Names and comments of renderqueue.cpp (reply M059b, PREP
// P059b/P059c, session 396); explore.cpp's old names are listed in its comment.
//
// No #pragma once and no #include here, on purpose: renderqueue.cpp includes this
// file INSIDE its unnamed namespace and explore.cpp at file scope, so each file keeps
// the linkage its types had (moving a type out of an unnamed namespace changes GCC's
// code, work log 11.53). explore.cpp includes it inside its #pragma pack(push, 1)
// block: the offsets are the same, but alignment 1 is what its code was built with
// (natural alignment changed explore.cpp's machine code, work log 11.62).
// Include it once per file; <stdint.h> and <stddef.h> must come first.
//
// SModelMeshGroup and CModelAsset joined in work log 11.69 (renderqueue.cpp's names;
// explore.cpp and explore_render.cpp used placeholder names, listed there). Their
// alignment follows the includer except CModelAsset, which carries its own pack(2):
// explore.cpp and explore_render.cpp include this file inside a pack(1) block,
// renderqueue.cpp at natural alignment.
// ModelRegistryEntry joined in work log 11.70 (own pack(4) = its natural alignment).

struct SAnimTexPatchNode {
    int32_t            nChannelIdx; // +0x00 (index into CModelInstance animTimes; 004d11c3)
    uint32_t           uCmdOffset;  // +0x04 (offset of the command slot in the locked
                                    //   execute-buffer data; 004d123e)
    void              *pTexAsset;   // +0x08 (SAnimTexAsset* at 004d11d8; zeroed by the dtor)
    SAnimTexPatchNode *pNext;       // +0x0c (004d1271)
};
static_assert(sizeof(SAnimTexPatchNode) == 0x10, "SAnimTexPatchNode");
static_assert(offsetof(SAnimTexPatchNode, pNext) == 0x0c, "SAnimTexPatchNode::pNext");

struct SModelSubNode {
    float   *pParentMatrix;    // +0x00 (NULL -> plain local-matrix copy; 004d0f99/0f9b)
    float    matWorld[16];     // +0x04 (D3DMATRIX; REP MOVSD copy dest 004d0fb0)
    uint32_t hD3DMatrix;       // +0x44 (D3DMATRIXHANDLE; DeleteMatrix device at +0x94;
                               //   SetMatrix when != 0, 004d0fbf/0fc2)
    float    matLocal[16];     // +0x48 (REP MOVSD source 004d0fad; Mat4_MulAffine arg a)
    uint16_t wFlags88;         // +0x88: +0x88 low byte, +0x89 billboard byte (bit 0x80 =
                               //   normalize the view basis, TEST [node+0x89],0x80 004d0fe2)
    uint16_t nLocatorId;       // +0x8a
    uint16_t nAnimChannel;     // +0x8c
    uint16_t nNumKeyframes;    // +0x8e
    void    *pKeyframes;       // +0x90 (crt_free'd by the dtors)
    void    *pD3DDevice;       // +0x94 (IDirect3DDevice2*; vtbl +0x48 = DeleteMatrix, 004ad410)
};
static_assert(sizeof(SModelSubNode) == 0x98, "SModelSubNode");
static_assert(offsetof(SModelSubNode, matWorld) == 0x04 &&
              offsetof(SModelSubNode, hD3DMatrix) == 0x44 &&
              offsetof(SModelSubNode, matLocal) == 0x48 &&
              offsetof(SModelSubNode, wFlags88) == 0x88 &&
              offsetof(SModelSubNode, nNumKeyframes) == 0x8E &&
              offsetof(SModelSubNode, pKeyframes) == 0x90 &&
              offsetof(SModelSubNode, pD3DDevice) == 0x94, "SModelSubNode offsets");

struct SModelMeshGroup {
    void              *pExecuteBuffer; // +0x00 (Release in CModelAsset_Dtor; SModelMeshGroup_ReleaseExecuteBuffer 0x004cc2f0
                                       //       does it in the DestroyModelTable inlining)
    uint32_t           uMagicGuard;    // +0x04 (0x87654321 once destroyed; the VALID magic
                                       //       checked before Execute/Lock is 0x12345678,
                                       //       CMP [grp+0x04],0x12345678 at 004d10d6/014d3)
    int32_t            nNumSubNodes;   // +0x08 (loop bound of the sub-node walk, 004d0f65/10c0)
    SModelSubNode     *pSubNodes;      // +0x0C (cookie vector, 0x98-byte elements)
    SAnimTexPatchNode *pPatches;       // +0x10 (singly-linked anim-texture chain)
    int32_t            nNumVertices;   // +0x14 (fog / custom-color vertex loops, 004d12eb..013f8)
    uint32_t           uVertexOffset;  // +0x18 (offset of the first vertex in the locked
                                       //       execute-buffer data, 004d12db)
    uint32_t           unk_1c;         // +0x1C
};
static_assert(sizeof(SModelMeshGroup) == 0x20, "SModelMeshGroup");
static_assert(offsetof(SModelMeshGroup, nNumSubNodes) == 0x08 &&
              offsetof(SModelMeshGroup, nNumVertices) == 0x14 &&
              offsetof(SModelMeshGroup, uVertexOffset) == 0x18, "SModelMeshGroup offsets");
#pragma pack(push, 2)
struct CModelAsset {
    void             *pName;         // +0x00 (crt_free'd)
    int16_t           nLODCategory;  // +0x04 (SelectLODForDistanceSq category arg, 0x004d0990)
    int16_t           nDamageStates; // +0x06 (damage clamp max + 1; the OLD names here were
    int16_t           nNumLODs;      // +0x08 (inner stride of the group array: flat index =
                                     //          dmgOffset*? + lod, MOVSX [asset+8] 004d0e77/0eb5
                                     //          and the LOD clamp of 0x004d0990; product with
                                     //          +0x06 = total group blocks, 004cbe4b)
    float             fAnimFrameDuration; // +0x0A (fps constant divisor, FDIV 004d11a7)
    float             matWorldCopy[16];   // +0x0E (world matrix copy written by 0x004d0990
                                          //          @004d09b6..c7, used by the renderer)
    int32_t          *paGroupCounts; // +0x4E (mesh-group count per flat index; crt_free'd)
    SModelMeshGroup **ppGroups;      // +0x52 (nDamageStates*nNumLODs group-block pointers)
    int32_t           vertex_alpha_set_56; // +0x56 (set by 0x004d48f0 at 004d495f; explore_render.cpp)
};
#pragma pack(pop)
static_assert(sizeof(CModelAsset) == 0x5a, "CModelAsset"); // PUSH 0x5a at 004cdd69 (review 4.1)
static_assert(offsetof(CModelAsset, nLODCategory) == 0x04 &&
              offsetof(CModelAsset, nDamageStates) == 0x06 &&
              offsetof(CModelAsset, nNumLODs) == 0x08 &&
              offsetof(CModelAsset, fAnimFrameDuration) == 0x0A &&
              offsetof(CModelAsset, matWorldCopy) == 0x0E &&
              offsetof(CModelAsset, paGroupCounts) == 0x4E &&
              offsetof(CModelAsset, ppGroups) == 0x52, "CModelAsset offsets");

// 0x20-byte model registry row written by ModelRegistry_RegisterModelEntry 0x004cbf70
// (session 395 asm: stores at 004cbf80..004cbfa2 in renderqueue.cpp). Read back by
// explore.cpp's preload loops (0x004a9..., I74) and world.cpp 0x00476790 (0047686f..
// 004768b9). pack(4) = natural for these fields; explore.cpp includes this file
// inside a pack(1) block but always saw this struct at natural alignment.
#pragma pack(push, 4)
struct ModelRegistryEntry {
    CModelAsset  *asset;      // +0x00 (NOT written by 0x004cbf70; the fallback asset
                              //   when table == NULL, 004aa582 / 004768b9)
    const char   *filename;   // +0x04 (EDX at entry)
    int32_t       index;      // +0x08 (stack arg 1; also the row index: 004cbf75..7a)
    CModelAsset **table;      // +0x0c (stack arg 2)
    int32_t       capacity;   // +0x10 (stack arg 3)
    int32_t       flags;      // +0x14 (stack arg 4)
    int32_t       tag;        // +0x18 (stack arg 5)
    int32_t       unk_1c;     // +0x1c (stack arg 6)
};
#pragma pack(pop)
static_assert(offsetof(ModelRegistryEntry, asset) == 0x00 &&
              offsetof(ModelRegistryEntry, filename) == 0x04 &&
              offsetof(ModelRegistryEntry, index) == 0x08 &&
              offsetof(ModelRegistryEntry, table) == 0x0c &&
              offsetof(ModelRegistryEntry, capacity) == 0x10 &&
              offsetof(ModelRegistryEntry, flags) == 0x14 &&
              offsetof(ModelRegistryEntry, tag) == 0x18 &&
              offsetof(ModelRegistryEntry, unk_1c) == 0x1c &&
              sizeof(ModelRegistryEntry) == 0x20, "ModelRegistryEntry");

// CModelInstance (0xFC bytes through +0xF8; unified from renderqueue.cpp,
// fortress.cpp and explore_render.cpp in HC3).
// +0x84 damageLevel is signed int8_t per 0x004d0ad1 SETGE AL.
struct CModelInstance {
    float        matLocal[16];         // +0x00
    union {
        float   *pParentMatrix;        // +0x40 (NULL -> matWorld = matLocal copy, 004d0998..b4)
        void    *pLightingContext;     // +0x40 (lighting ctx in 0x0043d850)
    };
    float        matWorld[16];         // +0x44 (also copied into asset->matWorldCopy, 004d09b6..c7)
    int8_t       damageLevel;          // +0x84 (>= 3 -> damage state 1, 004d0ace/004d0ad1 SETGE)
    uint8_t      unk_85;               // +0x85
    uint8_t      pad_86[2];            // +0x86..87
    uint32_t     uDword88;             // +0x88
    uint32_t     uDword8C;             // +0x8C
    CModelAsset *model_asset;          // +0x90
    union {
        float    animTimes[17];        // +0x94 (indexed by SAnimTexPatchNode::nChannelIdx, 004d11c3)
        uint32_t animTimesU32[17];     // +0x94 (raw team-lighting dwords in 0x0043d850)
    };
    void        *pSubObj;              // +0xD8 (free-slot 0043da7a-92)
    union {
        float    fRadius;              // +0xDC (surface radius subtracted in the LOD distance)
        uint32_t uDwordDC;             // +0xDC (0 in 0x0043d850)
    };
    float        fRadiusSq;            // +0xE0
    uint32_t     uDwordE4;             // +0xE4
    int32_t      nIntE8;               // +0xE8
    float       *cached_model_verts;   // +0xEC (model-space positions, 12 B each; Mem_Free arg1 0043da8b)
    int32_t      cached_vert_count;    // +0xF0
    uint32_t    *pCustomColors;        // +0xF4 (copied over locked-buffer diffuse colors; Mem_Free arg2 0043da9f)
    int32_t      nNumCustomColors;     // +0xF8
};
static_assert(sizeof(CModelInstance) == 0xFC, "CModelInstance");
static_assert(offsetof(CModelInstance, matLocal) == 0x00 &&
              offsetof(CModelInstance, pParentMatrix) == 0x40 &&
              offsetof(CModelInstance, matWorld) == 0x44 &&
              offsetof(CModelInstance, damageLevel) == 0x84 &&
              offsetof(CModelInstance, model_asset) == 0x90 &&
              offsetof(CModelInstance, animTimes) == 0x94 &&
              offsetof(CModelInstance, pSubObj) == 0xD8 &&
              offsetof(CModelInstance, fRadius) == 0xDC &&
              offsetof(CModelInstance, fRadiusSq) == 0xE0 &&
              offsetof(CModelInstance, uDwordE4) == 0xE4 &&
              offsetof(CModelInstance, nIntE8) == 0xE8 &&
              offsetof(CModelInstance, cached_model_verts) == 0xEC &&
              offsetof(CModelInstance, cached_vert_count) == 0xF0 &&
              offsetof(CModelInstance, pCustomColors) == 0xF4 &&
              offsetof(CModelInstance, nNumCustomColors) == 0xF8, "CModelInstance offsets");
