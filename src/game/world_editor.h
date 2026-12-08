// Stratosphere rebuild - src/game/world_editor.h
// World editor ("pedit.cpp") layer commands, the text-input modal and the .lyr layer
// file reader/writer (Milestone I72, replies M105a..M105e = M105 World Editor 6/6).
// The placed object is component.h's CEditorPlacedObject, the layer heads and the
// model tables come from world.h (I47); this header adds the editor-only records.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../core/re.h"
#include "world.h"   // CEditorPlacedObject, CWorldModelSlot/Entry, layer-walk macros
#include "../data/globals.h"

// One editor layer record, 6 of them at 0x0058ad74, stride 0x50 (LEA [x+x*4], SHL 4 at
// every walk). Field reads seen THIS session: head +0x00 (0x00457922), free list +0x10
// (0x00457b37 MOV EDI,[EDI+0x58ad84]), visible +0x20 / editable +0x24 (0x00457980 cases
// 0/1/3/4), file name +0x2c (strcpy dst 0x0045892c ADD EDX,0x58ada0; 0x00459299).
struct CEditorLayer {
    union {
        CEditorPlacedObject *head;       // +0x00 active object list
        CEditorPlacedObject *m_pActiveHead;
    };
    uint8_t pad_04[0x0c];
    CEditorPlacedObject *freeHead;   // +0x10 free object pool of this layer
    uint8_t pad_14[0x0c];
    union {
        int32_t visible;                 // +0x20
        int32_t m_bVisible;
    };
    union {
        int32_t editable;                // +0x24
        int32_t m_bEditable;
    };
    uint8_t pad_28[0x04];
    union {
        char name[0x24];                 // +0x2c layer file base name
        char m_szName[0x24];
    };
};
static_assert(sizeof(CEditorLayer) == 0x50, "CEditorLayer stride 0x50");
static_assert(offsetof(CEditorLayer, head) == 0x00, "CEditorLayer::head");
static_assert(offsetof(CEditorLayer, m_pActiveHead) == 0x00, "CEditorLayer::m_pActiveHead");
static_assert(offsetof(CEditorLayer, freeHead) == 0x10, "CEditorLayer::freeHead");
static_assert(offsetof(CEditorLayer, visible) == 0x20, "CEditorLayer::visible");
static_assert(offsetof(CEditorLayer, editable) == 0x24, "CEditorLayer::editable");
static_assert(offsetof(CEditorLayer, name) == 0x2c, "CEditorLayer::name");

// The new CEditorPlacedObject fields named by M105 (component.h) and the object size
// (0x00459150 keeps one on its stack: template 0x48..0x21c of the 0x28c frame).
static_assert(offsetof(CEditorPlacedObject, freeHead00c) == 0x00c, "editor obj +0x0c");
static_assert(offsetof(CEditorPlacedObject, flags48) == 0x048, "editor obj flags");
static_assert(offsetof(CEditorPlacedObject, dw0e0) == 0x0e0, "editor obj model ptr");
static_assert(offsetof(CEditorPlacedObject, subObj128) == 0x128, "editor obj +0x128");
static_assert(offsetof(CEditorPlacedObject, heap148) == 0x148, "editor obj +0x148");
static_assert(offsetof(CEditorPlacedObject, pendingDelete14c) == 0x14c, "editor obj +0x14c");
static_assert(offsetof(CEditorPlacedObject, clone15c) == 0x15c, "editor obj +0x15c");
static_assert(offsetof(CEditorPlacedObject, fileIndex160) == 0x160, "editor obj +0x160");
static_assert(offsetof(CEditorPlacedObject, collision1ac) == 0x1ac, "editor obj +0x1ac");
static_assert(offsetof(CEditorPlacedObject, custom1b0) == 0x1b0, "editor obj +0x1b0");
static_assert(sizeof(CEditorPlacedObject) == 0x1d4, "editor obj size (stack template 0x00459150)");

// Model prototype embedded at +0x50 inside CEditorPlacedObject (M103a)
struct CModelProto {
    uint8_t pad_00[0xd8];
    void *m_pRenderInstance; // +0xd8 (vtable slot 0 is scalar deleting dtor)
    uint8_t pad_dc[0x10];    // +0xdc
    void *m_pMeshBuffer1;    // +0xec
    uint8_t pad_f0[0x04];    // +0xf0
    void *m_pMeshBuffer2;    // +0xf4
    uint8_t pad_f8[0x8c];    // +0xf8 .. 0x184
};
static_assert(sizeof(CModelProto) == 0x184, "CModelProto size must be 0x184");
static_assert(offsetof(CModelProto, m_pRenderInstance) == 0xd8, "m_pRenderInstance offset");
static_assert(offsetof(CModelProto, m_pMeshBuffer1) == 0xec, "m_pMeshBuffer1 offset");
static_assert(offsetof(CModelProto, m_pMeshBuffer2) == 0xf4, "m_pMeshBuffer2 offset");

// Editor camera controller (stride 0x98, M103a)
struct CEditorCamera {
    uint8_t pad_00[0x08];                       // +0x00
    float m_fYaw;                               // +0x08
    float m_fDistance;                          // +0x0c
    float m_fPitch;                             // +0x10
    uint8_t pad_14[0x50];                       // +0x14 .. +0x63
    float m_targetPos[3];                       // +0x64 (X, Y, Z)
    float m_eyePos[3];                          // +0x70 (X, Y, Z)
    float m_eyeAngles[3];                       // +0x7c (Pitch, Yaw, Roll)
    float m_lastDistance;                       // +0x88
    float m_lastPitch;                          // +0x8c
    float m_targetX;                            // +0x90
    float m_targetZ;                            // +0x94
};
static_assert(sizeof(CEditorCamera) == 0x98, "CEditorCamera size must be 0x98");
static_assert(offsetof(CEditorCamera, m_fYaw) == 0x08, "m_fYaw offset");
static_assert(offsetof(CEditorCamera, m_fDistance) == 0x0c, "m_fDistance offset");
static_assert(offsetof(CEditorCamera, m_fPitch) == 0x10, "m_fPitch offset");
static_assert(offsetof(CEditorCamera, m_targetPos) == 0x64, "m_targetPos offset");
static_assert(offsetof(CEditorCamera, m_eyePos) == 0x70, "m_eyePos offset");
static_assert(offsetof(CEditorCamera, m_targetX) == 0x90, "m_targetX offset");
static_assert(offsetof(CEditorCamera, m_targetZ) == 0x94, "m_targetZ offset");

// The editor's one-line text prompt (thiscall `this` of 0x00458560/0x00458680/0x00458900/
// 0x00458b40). Offsets from those bodies, THIS session.
struct CEditorTextInputModal {
    char text[0x50];          // +0x00 edit buffer (strcpy dst 0x00458b65)
    const char *title;        // +0x50 (0x00458b7d)
    int32_t x;                // +0x54
    int32_t y;                // +0x58
    int32_t width;            // +0x5c = chars*8+4 (0x00458b89)
    int32_t height;           // +0x60 = 0x20 (0x00458b9c)
    int32_t maxLen;           // +0x64 = chars-1 (0x00458b90)
    int32_t caret;            // +0x68
    int32_t active;           // +0x6c
    int32_t command;          // +0x70 0..9, switch at 0x00458913
};
static_assert(sizeof(CEditorTextInputModal) == 0x74, "CEditorTextInputModal size");
static_assert(offsetof(CEditorTextInputModal, title) == 0x50, "modal title");
static_assert(offsetof(CEditorTextInputModal, caret) == 0x68, "modal caret");
static_assert(offsetof(CEditorTextInputModal, command) == 0x70, "modal command");

// Fixed 79-slot pointer list (0x00458c50: count +0x04 < 0x4f, items from +0x08).
struct CFixedPtrArray79 {
    uint32_t unk_00;
    int32_t count;            // +0x04
    void *items[79];          // +0x08
};
static_assert(offsetof(CFixedPtrArray79, items) == 0x08, "CFixedPtrArray79::items");

// .lyr chunk header (16 bytes; version 1.0f = 0x3f800000, type 0 end / 1 objects /
// 2 model names / 3 nav matrices): writer 0x00458d88..0x00458da5, readers 0x0045936a /
// 0x00459c84.
struct CEditorLayerChunkHeader {
    float version;            // +0x00 compared with [0x0053c0a4] = 1.0f
    int32_t type;             // +0x04
    int32_t count;            // +0x08
    int32_t size;             // +0x0c bytes per element
};
static_assert(sizeof(CEditorLayerChunkHeader) == 0x10, "CEditorLayerChunkHeader size");

// One placed object in a .lyr file, 0x74 bytes (writer 0x00458e76..0x00458f3c, loader
// 0x00459422..0x004594d4).
struct CEditorLayerFileRecord {
    uint32_t pos[3];          // +0x00 = obj+0x14 (x, y, z: the spawn scan reads +0/+8)
    uint32_t rot[3];          // +0x0c = obj+0x20
    uint32_t scale[3];        // +0x18 = obj+0x2c
    uint32_t flags;           // +0x24 = obj+0x48
    int32_t model;            // +0x28 = model index (remapped to the file's name table)
    int32_t link;             // +0x2c = linked object's record index, -1 = none
    uint32_t team;            // +0x30 = obj+0x44
    char name[0x20];          // +0x34 = obj+0x17c ('^' marks a spawn point)
    uint32_t custom[8];       // +0x54 = obj+0x1b0
};
static_assert(sizeof(CEditorLayerFileRecord) == 0x74, "CEditorLayerFileRecord size");
static_assert(offsetof(CEditorLayerFileRecord, name) == 0x34, "record name");
static_assert(offsetof(CEditorLayerFileRecord, custom) == 0x54, "record custom");

// Spawn point slot filled by WorldLoader_ScanLayerFileForSpawnPoints (stride 0x28:
// ADD ECX,0x28 0x00459d6b, LEA [i*5*8] 0x00459d74; x/z stores 0x00459d9c/0x00459da2).
struct CSpawnPointEntry {
    char label[0x20];         // +0x00 empty slot = label[0] == 0
    uint32_t x;               // +0x20 = record pos[0]
    uint32_t z;               // +0x24 = record pos[2]
};
static_assert(sizeof(CSpawnPointEntry) == 0x28, "CSpawnPointEntry size");

// Editor listbox modal dialog (stride 0x34; 0x00456fb0..0x0045766c).
struct CEditorListBoxModal {
    const char **m_ppItems;                    // +0x00
    const char  *m_pszTitle;                   // +0x04
    int32_t      m_nX;                         // +0x08
    int32_t      m_nY;                         // +0x0c
    int32_t      m_nWidth;                     // +0x10
    int32_t      m_nHeight;                    // +0x14
    int32_t      m_nCols;                      // +0x18
    int32_t      m_nVisibleRows;               // +0x1c
    int32_t      m_nSelectedIndex;             // +0x20
    int32_t      m_nScrollTopIndex;            // +0x24
    int32_t      m_bIsOpen;                    // +0x28
    int32_t      m_nDialogType;                // +0x2c
    int32_t      m_nTotalItems;                // +0x30
};
static_assert(sizeof(CEditorListBoxModal) == 0x34, "CEditorListBoxModal size");
static_assert(offsetof(CEditorListBoxModal, m_ppItems) == 0x00, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_pszTitle) == 0x04, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nX) == 0x08, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nY) == 0x0c, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nWidth) == 0x10, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nHeight) == 0x14, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nCols) == 0x18, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nVisibleRows) == 0x1c, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nSelectedIndex) == 0x20, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nScrollTopIndex) == 0x24, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_bIsOpen) == 0x28, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nDialogType) == 0x2c, "offset mismatch");
static_assert(offsetof(CEditorListBoxModal, m_nTotalItems) == 0x30, "offset mismatch");

// M104 editor layer slot layout (stride 0x50, 6 entries at 0x0058ad74)
struct CEditorLayerSlot {
    CEditorPlacedObject *m_pActiveHead;        // +0x00 (at 0x0058ad74 + layer * 0x50)
    uint8_t              unk_0x04[0x1c];       // +0x04
    int32_t              m_bVisible;           // +0x20 (at 0x0058ad94 + layer * 0x50)
    int32_t              m_bEditable;          // +0x24 (at 0x0058ad98 + layer * 0x50)
    uint8_t              unk_0x28[4];          // +0x28
    char                 m_szName[36];         // +0x2c (at 0x0058ada0 + layer * 0x50)
};
static_assert(sizeof(CEditorLayerSlot) == 0x50, "CEditorLayerSlot size");
static_assert(offsetof(CEditorLayerSlot, m_pActiveHead) == 0x00, "offset mismatch");
static_assert(offsetof(CEditorLayerSlot, m_bVisible) == 0x20, "offset mismatch");
static_assert(offsetof(CEditorLayerSlot, m_bEditable) == 0x24, "offset mismatch");

struct CEditorModelDescriptor {
    void       *m_pDefaultModel;               // +0x00
    const char *m_pszModelFile;                // +0x04
    int32_t     m_nUnitSlotIndex;              // +0x08
    void      **m_ppLoadedModelTable;          // +0x0c
    int32_t     m_nLoadArg1;                   // +0x10
    int32_t     m_nLoadArg2;                   // +0x14
    int32_t     m_nLoadArg3;                   // +0x18
    int32_t     m_nLoadArg4;                   // +0x1c
};
static_assert(sizeof(CEditorModelDescriptor) == 0x20, "CEditorModelDescriptor size");

// The two layer-walk leaves (0x00457930 GetNextObjectInLayers, 0x00457980
// DoesLayerMatchFilter) are declared as VA macros in world.h and defined at the end of
// world_editor.cpp.
void __attribute__((fastcall)) WorldEditor_MoveOrCopySelectedToLayer(int32_t targetLayer, int32_t deleteOriginal);
void __cdecl WorldEditor_CloneSelectedObjectsWithOffset(void);
void __cdecl WorldEditor_PurgePendingDeleteObjects(void);
void __cdecl WorldEditor_RenderActiveToolReadout(void);
void __attribute__((thiscall)) CEditorTextInputModal_Render(CEditorTextInputModal *self);
void __attribute__((thiscall)) CEditorTextInputModal_UpdateInput(CEditorTextInputModal *self);
void __attribute__((thiscall)) CEditorTextInputModal_ExecuteConfirmedCommand(CEditorTextInputModal *self);
void __attribute__((thiscall)) CEditorTextInputModal_Open(CEditorTextInputModal *self, const char *text,
                                                          const char *title, int32_t x, int32_t y,
                                                          int32_t chars, int32_t command);
void __attribute__((thiscall)) CFixedPtrArray79_Add(CFixedPtrArray79 *self, void *item, int32_t unused);
void __attribute__((fastcall)) WorldEditor_SaveLayerToFile(const char *name, int32_t layer);
void __attribute__((fastcall)) WorldEditor_LoadLayerFromFile(const char *name, int32_t layer);
#ifndef CEditorModelDescriptor_GetOrLoadModelPtr
// H1 (2026-11-13): projectile.h now defines a macro with the rebuilt function's name
// (0x004599d0 RE_FUNC call); where projectile.h comes first the macro replaces the
// prototype (it expands the token), so the prototype is only emitted if inactive.
int32_t *__attribute__((thiscall)) CEditorModelDescriptor_GetOrLoadModelPtr(CWorldModelSlot *slot);
#endif
void __attribute__((fastcall)) WorldLoader_LoadMissionSpawnPoints(int32_t world, int32_t mission,
                                                                   CSpawnPointEntry *out, int32_t max, int32_t arg3);
void __attribute__((fastcall)) WorldLoader_ScanLayerFileForSpawnPoints(const char *name, CSpawnPointEntry *out,
                                                                        int32_t max, int32_t unused);

// M104 World Editor (25 fns: 0x00454590..0x004578f0)
void __cdecl WorldEditor_Render2DOverlaysAndHUD(void);
void __cdecl WorldEditor_RenderStatusTextAndButtons(void);
void __cdecl WorldEditor_Render3DObjectsAndPickHover(void);
void __cdecl WorldEditor_RenderSelectionGizmos(void);
int __fastcall CEditorPlacedObject_Render3DAxisGizmo(void *pModelMatrix, int nColorIndex, float fAxisLength);
void __cdecl WorldEditor_RenderCameraTargetCrosshair(void);
void __cdecl WorldEditor_RenderObjectLinkLines(void);
uint16_t __cdecl WorldEditor_ReadZBufferUnderCursor(void);
void __cdecl WorldEditor_UpdatePlacementTransformKeys(void);
void __cdecl WorldEditor_RenderRubberBandSelectionBox(void);
void __cdecl WorldEditor_UpdateSelectionHotkeys(void);
void __fastcall WorldEditor_ApplyTranslationToSelected(float *pDeltaPos, int bCommit);
void __fastcall WorldEditor_ApplyRotationToSelected(float *pDeltaRot, int bCommit);
void __fastcall WorldEditor_ApplyScaleToSelected(float *pScaleFactor, int bCommit);
void __cdecl WorldEditor_RenderLayerControlPanel(void);
void __cdecl WorldEditor_HandleLayerControlPanelClick(void);
void __cdecl WorldEditor_CancelActiveTransformDrag(void);
void __cdecl WorldEditor_HandleToolbarAndButtonClicks(void);
void __fastcall CEditorListBoxModal_Render(CEditorListBoxModal *self);
void __fastcall CEditorListBoxModal_UpdateInput(CEditorListBoxModal *self);
void __fastcall CEditorListBoxModal_ConfirmSelection(CEditorListBoxModal *self);
void __attribute__((thiscall)) CEditorListBoxModal_Open(CEditorListBoxModal *self, const char **ppItems, int nInitialIdx, const char *pszTitle, int nX, int nY, int nCols, int nRows, int nType);
void __fastcall WorldEditor_MaskFlagsOnAllObjects(uint32_t uAndMask, int nFilterMode);
void __fastcall WorldEditor_SelectObjectsInScreenBox(int bCommitSelection);
CEditorPlacedObject *__fastcall WorldEditor_GetFirstObjectInLayers(int nFilterMode, int *pOutLayerIdx);

// M103 / M103a World Editor (13 functions: 0x0044f3b0..0x00450f50)
void __attribute__((thiscall)) CEditorPlacedObject_InitFromTemplate(CEditorPlacedObject *this_ptr, const CEditorPlacedObject *pSrc);
void __attribute__((thiscall)) CEditorPlacedObject_RebuildWorldCollisionAndTerrain(CEditorPlacedObject *this_ptr);
void __attribute__((thiscall)) CEditorPlacedObject_UpdateTransformMatrix(CEditorPlacedObject *this_ptr);
int __attribute__((thiscall)) CEditorPlacedObject_ComputeScreenBoundingBox(CEditorPlacedObject *this_ptr, int32_t *pOutRect, int32_t *pOutMinSize);
CEditorPlacedObject *__attribute__((thiscall)) CEditorPlacedObject_DestroyAndReturnToFreeList(CEditorPlacedObject *this_ptr);
CEditorPlacedObject *__attribute__((thiscall)) CEditorPlacedObject_FindObjectLinkingToThis(CEditorPlacedObject *this_ptr);
void __cdecl WorldEditor_EnterEditorMode(void);
void __cdecl WorldEditor_InitLayersAndPools(void);
void __cdecl WorldEditor_ShutdownAndFreePools(void);
void __attribute__((thiscall)) ModelProto_Dtor(CModelProto *this_ptr);
int __cdecl WorldEditor_MainFrameLoop(void);
void __attribute__((thiscall)) CEditorCamera_UpdateInputAndMatrices(CEditorCamera *this_ptr);
void __attribute__((thiscall)) CEditorCamera_ResetToDefaultPose(CEditorCamera *this_ptr);
