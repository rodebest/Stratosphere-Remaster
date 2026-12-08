// Raw views of two DirectX 5 structures that the game fills on the stack.
// One definition for every file (code review 4.1, work log 11.53); before, modelmgr.h
// and scenevis.h each had a D3DExecuteDataRaw, and dialogs.cpp and tacmap.cpp each a
// DDBLTFX_Min, with the same layout under different field spellings.
// "Raw"/"Min" names so they cannot clash with the SDK headers.
#pragma once
#include <stddef.h>
#include <stdint.h>

// D3DEXECUTEDATA (D3D5 SDK names), 0x30 bytes: dwSize = 0x30 at 0x004cfb5f.
struct D3DExecuteDataRaw {
    uint32_t dwSize;                // +0x00 (0x30)
    uint32_t dwVertexOffset;        // +0x04
    uint32_t dwVertexCount;         // +0x08
    uint32_t dwInstructionOffset;   // +0x0c
    uint32_t dwInstructionLength;   // +0x10
    uint32_t dwHVertexOffset;       // +0x14
    uint32_t dsStatus_dwFlags;      // +0x18  D3DSTATUS dsStatus (6 dwords, never read by name)
    uint32_t dsStatus_dwStatus;     // +0x1c
    int32_t  dsStatus_drExtent_x1;  // +0x20
    int32_t  dsStatus_drExtent_y1;  // +0x24
    int32_t  dsStatus_drExtent_x2;  // +0x28
    int32_t  dsStatus_drExtent_y2;  // +0x2c
};
static_assert(sizeof(D3DExecuteDataRaw) == 0x30, "D3DExecuteDataRaw size");
static_assert(offsetof(D3DExecuteDataRaw, dwInstructionOffset) == 0x0c, "D3DExecuteDataRaw::dwInstructionOffset");

// DDBLTFX, 100 bytes. The colour-fill sites write only dwSize (+0x00) and dwFillColor
// (+0x50) and leave the rest as it is on the stack (ignored under DDBLT_COLORFILL).
// Fill site 0x00506d5e-0x00506d90: MOV [ESP+0x38],0x64 / MOV [ESP+0x88],0x2; 0x88 - 0x38 = 0x50.
struct DDBLTFX_Min {
    uint32_t dwSize;                 // +0x00 (= 100 at these sites)
    uint32_t dwDDFX;                 // +0x04
    uint8_t  pad_08[0x50 - 0x08];
    uint32_t dwFillColor;            // +0x50
    uint8_t  pad_54[0x64 - 0x54];
};
static_assert(offsetof(DDBLTFX_Min, dwFillColor) == 0x50, "DDBLTFX_Min::dwFillColor");
static_assert(sizeof(DDBLTFX_Min) == 0x64, "DDBLTFX_Min size");

// DDSURFACEDESC v1 raw view, 0x6c bytes (27 dwords).
// Moved from src/game/screens.cpp and src/game/unit_texture2.cpp (HC3).
struct SurfDesc {
    union {
        uint32_t d[27];
        struct {
            uint32_t dwSize;       // +0x00 (0x6c)
            uint32_t flags;        // +0x04
            int32_t  height;       // +0x08
            int32_t  width;        // +0x0c
            int32_t  lPitch;       // +0x10
            uint8_t  rest[0x6c - 0x14];
        };
    };
};
static_assert(sizeof(SurfDesc) == 0x6c, "SurfDesc size");
