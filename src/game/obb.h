// Oriented bounding box debug wireframe (D3D immediate mode execute buffer) - Milestone 81.
// Layout from the asm of 0x00499a90..0x00499ec0.
#pragma once
#include <windows.h>
#include <d3d.h>
#include <stddef.h>
#include <stdint.h>
#include "../core/re.h"
#include "../data/globals.h"
#include "x87.h"
#include "mathtypes.h" // CMatrix4x4 (Milestone I3); obb's matrix has the same layout

struct COrientedBoundingBox {
    float minX, minY, minZ;  // +0x00
    float maxX, maxY, maxZ;  // +0x0c
    // +0x18: the box's world-space AABB. Named by I90 chunk 3: CJumpgateObject_
    // AddPillarOBB 0x0048ed20 initialises BOTH from transformed corner 0
    // (0048ee5b-ee7f) and then compares/updates +0x18/+0x1c/+0x20 and
    // +0x24/+0x28/+0x2c against the other seven corners (0048ee84-ef05).
    Vec3f worldAabbMin;      // +0x18
    Vec3f worldAabbMax;      // +0x24
    float m[4][4];           // +0x30  local->world, row vectors: p' = p * m (row 3 = translation) - layout == mathtypes.h CMatrix4x4
    // +0x70: the world->local map. 0048ed97-9b calls 0x0048f060 with ECX = this
    // +0x30 and EDX = this+0x70 (in / out matrices), and the face normals below
    // are transformed by this+0x70 (0048ed94 LEA EDI,[EBX+0x70], PUSH EDI at
    // 0048ef39/efd8/f01f). Also read as the local-space map by Obb_IsPointAtTInsideBox
    // 0x004912a0 / Ray1D_ComputeSlabIntersectionT 0x00491250 (obb.cpp).
    float inv[4][4];         // +0x70
    // +0xb0: the six face normals, in the order x, -x, y, -y, z, -z
    // (0048ef2a LEA ESI,[EBX+0xb0]; the pairs sit at +0xb0/+0xb8, +0xc8/+0xd4,
    // +0xe0/+0xec; 0x0048fbc0 Vector3_NegateXZ builds the -x/-y/-z entries).
    Vec3f faceNormals[6];    // +0xb0
    uint8_t unk_f8[0x18];    // +0xf8
    void *execBuf;           // +0x110 IDirect3DExecuteBuffer* (wireframe, built once)
};
static_assert(offsetof(COrientedBoundingBox, maxX) == 0x0c, "obb");
static_assert(offsetof(COrientedBoundingBox, worldAabbMin) == 0x18, "obb aabb min");
static_assert(offsetof(COrientedBoundingBox, worldAabbMax) == 0x24, "obb aabb max");
static_assert(offsetof(COrientedBoundingBox, m) == 0x30, "obb");
static_assert(offsetof(COrientedBoundingBox, inv) == 0x70, "obb world->local map");
static_assert(offsetof(COrientedBoundingBox, faceNormals) == 0xb0, "obb face normals");
static_assert(offsetof(COrientedBoundingBox, execBuf) == 0x110, "obb");

// Shared wireframe material g_ObbMaterial (0x005b7454, IDirect3DMaterial*) and
// g_ObbMaterialHandle (0x005b7458) are in src/data/globals.h (D6; created once
// by 0x00499ec0).

// COM slots called through the vtable (all __stdcall, this pushed first).
typedef HRESULT(__stdcall *D3D_CreateMaterialFn)(void *d3d, void **mat, void *outer);                 // IDirect3D +0x18
typedef HRESULT(__stdcall *D3DDev_CreateExecBufFn)(void *dev, D3DEXECUTEBUFFERDESC *d, void **buf, void *outer); // IDirect3DDevice +0x18
typedef HRESULT(__stdcall *D3DDev_ExecuteFn)(void *dev, void *buf, void *viewport, DWORD flags);        // IDirect3DDevice +0x20
typedef HRESULT(__stdcall *D3DBuf_LockFn)(void *buf, D3DEXECUTEBUFFERDESC *d);                         // IDirect3DExecuteBuffer +0x10
typedef HRESULT(__stdcall *D3DBuf_UnlockFn)(void *buf);                                                // IDirect3DExecuteBuffer +0x14
typedef HRESULT(__stdcall *D3DBuf_SetExecDataFn)(void *buf, D3DEXECUTEDATA *d);                       // IDirect3DExecuteBuffer +0x18
typedef HRESULT(__stdcall *D3DMat_SetMaterialFn)(void *mat, D3DMATERIAL *m);                           // IDirect3DMaterial +0x10
typedef HRESULT(__stdcall *D3DMat_GetHandleFn)(void *mat, void *dev, D3DMATERIALHANDLE *h);           // IDirect3DMaterial +0x18
template <typename T> static inline T Com_Slot(void *obj, int off) { return (*(T **)obj)[off / 4]; }

// ---- rebuilt (Milestone 81) ----
__attribute__((thiscall)) COrientedBoundingBox *Obb_Ctor(COrientedBoundingBox *self);
__attribute__((thiscall)) int Obb_EnsureDebugBuffer(COrientedBoundingBox *self, void *d3d, void *dev, DWORD hView, DWORD hWorld);
__attribute__((thiscall)) HRESULT Obb_RenderDebug(COrientedBoundingBox *self, void *dev, void *viewport);
__attribute__((thiscall)) int Obb_BuildDebugBuffer(COrientedBoundingBox *self, void *d3d, void *dev, DWORD hView, DWORD hWorld);
int __stdcall Obb_CreateDebugMaterial(void *d3d, void *dev);
