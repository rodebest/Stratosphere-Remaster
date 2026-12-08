// Oriented bounding box debug wireframe - Milestone 81 rebuild (0x00499a90..0x00499ec0).
#pragma GCC optimize("excess-precision=standard")
#include <string.h>
#include "strat.h"
#include "obb.h"

#define Obb_BuildDebugBuffer_Orig RE_FUNC(int(__thiscall *)(COrientedBoundingBox *, void *, void *, DWORD, DWORD), 0x00499b10)
#define Obb_CreateDebugMaterial_Orig RE_FUNC(int(__stdcall *)(void *, void *), 0x00499ec0)

// 0x00499a90: thiscall(), RET. Ctor: execBuf = NULL; returns self.
__attribute__((thiscall)) COrientedBoundingBox *Obb_Ctor(COrientedBoundingBox *self)
{
    self->execBuf = 0;
    return self;
}
RE_REPLACE_SIG(0x00499a90, Obb_Ctor, "obb", "8bc1c78010");

// 0x00499aa0: thiscall(d3d, dev, hView, hWorld), RET 0x10. Builds the wireframe buffer
// through 0x00499b10 when there is none yet; 1 = buffer available.
__attribute__((thiscall)) int Obb_EnsureDebugBuffer(COrientedBoundingBox *self, void *d3d, void *dev, DWORD hView, DWORD hWorld)
{
    if (self->execBuf == 0) {
        int r = Obb_BuildDebugBuffer_Orig(self, d3d, dev, hView, hWorld);
        if (r == 0)
            return 0;
    }
    return 1;
}
RE_REPLACE_SIG(0x00499aa0, Obb_EnsureDebugBuffer, "obb", "8b81100100");

// 0x00499ae0: thiscall(dev, viewport), RET 8. dev->Execute(execBuf, viewport,
// D3DEXECUTE_CLIPPED) when the buffer exists; returns its HRESULT (0 when there is none).
__attribute__((thiscall)) HRESULT Obb_RenderDebug(COrientedBoundingBox *self, void *dev, void *viewport)
{
    void *buf = self->execBuf;
    if (buf == 0)
        return 0;
    return Com_Slot<D3DDev_ExecuteFn>(dev, 0x20)(dev, buf, viewport, 1);
}
RE_REPLACE_SIG(0x00499ae0, Obb_RenderDebug, "obb", "8b81100100");

static inline void Obb_PutIns(uint8_t *&p, uint8_t op, uint8_t size, uint16_t count)
{
    p[0] = op;
    p[1] = size;
    *(uint16_t *)(p + 2) = count;
    p += 4;
}
static inline void Obb_PutDword2(uint8_t *&p, uint32_t a, uint32_t b)
{
    *(uint32_t *)p = a;
    *(uint32_t *)(p + 4) = b;
    p += 8;
}
static inline void Obb_PutLine(uint8_t *&p, uint16_t v1, uint16_t v2)
{
    *(uint16_t *)p = v1;
    *(uint16_t *)(p + 2) = v2;
    p += 4;
}

// 0x00499b10: thiscall(d3d, dev, hView, hWorld), RET 0x10. Creates (first time) the shared
// material, then a 0x178-byte execute buffer: the 8 box corners transformed by m (8 x 0x20
// vertices, +0x10 = 1.0f), STATETRANSFORM world=hWorld view=hView, texture handle 0,
// material, PROCESSVERTICES 8, 12 LINEs, EXIT. Returns 0 on any D3D failure (a buffer whose
// Lock fails is kept, as in the original).
__attribute__((thiscall)) int Obb_BuildDebugBuffer(COrientedBoundingBox *self, void *d3d, void *dev, DWORD hView, DWORD hWorld)
{
    if (g_ObbMaterialHandle == 0) {
        if (Obb_CreateDebugMaterial_Orig(d3d, dev) == 0)
            return 0;
    }
    D3DEXECUTEBUFFERDESC desc;
    desc.dwSize = 0x14;
    desc.dwFlags = 1; // D3DDEB_BUFSIZE
    desc.dwCaps = 0;
    desc.dwBufferSize = 0x178;
    desc.lpData = 0;
    if (Com_Slot<D3DDev_CreateExecBufFn>(dev, 0x18)(dev, &desc, &self->execBuf, 0) != 0)
        return 0;
    void *buf = self->execBuf;
    if (Com_Slot<D3DBuf_LockFn>(buf, 0x10)(buf, &desc) != 0)
        return 0;
    uint8_t *data = (uint8_t *)desc.lpData;
    memset(data, 0, 0x5e * 4);

    // Corner order (asm 0x00499bd6..0x00499c66): bit0 -> X max, bit1 -> Y max, bit2 -> Z max.
    float c[8][3];
    for (int i = 0; i < 8; i++) {
        c[i][0] = (i & 1) ? self->maxX : self->minX;
        c[i][1] = (i & 2) ? self->maxY : self->minY;
        c[i][2] = (i & 4) ? self->maxZ : self->minZ;
    }
    uint8_t *v = data;
    for (int i = 0; i < 8; i++, v += 0x20) {
        float x = c[i][0], y = c[i][1], z = c[i][2];
        // Same operand order and grouping as the FPU sequence at 0x00499c7b..0x00499d01.
        ld ny = (((ld)y * self->m[1][1] + (ld)x * self->m[0][1]) + (ld)z * self->m[2][1]) + self->m[3][1];
        ld nz = (((ld)y * self->m[1][2] + (ld)z * self->m[2][2]) + (ld)self->m[0][2] * x) + self->m[3][2];
        ld nx = (((ld)self->m[0][0] * x + (ld)z * self->m[2][0]) + (ld)y * self->m[1][0]) + self->m[3][0];
        ((float *)v)[1] = (float)ny;
        ((float *)v)[2] = (float)nz;
        ((uint32_t *)v)[4] = 0x3f800000; // 1.0f
        ((float *)v)[0] = (float)nx;
    }

    uint8_t *ins = v; // data + 0x100
    uint8_t *p = ins;
    Obb_PutIns(p, 6, 8, 2);          // D3DOP_STATETRANSFORM
    Obb_PutDword2(p, 1, hWorld);     //   D3DTRANSFORMSTATE_WORLD
    Obb_PutDword2(p, 2, hView);      //   D3DTRANSFORMSTATE_VIEW
    Obb_PutIns(p, 8, 8, 1);          // D3DOP_STATERENDER
    Obb_PutDword2(p, 1, 0);          //   D3DRENDERSTATE_TEXTUREHANDLE = 0
    Obb_PutIns(p, 7, 8, 1);          // D3DOP_STATELIGHT
    Obb_PutDword2(p, 1, g_ObbMaterialHandle); // D3DLIGHTSTATE_MATERIAL
    Obb_PutIns(p, 9, 0x10, 1);       // D3DOP_PROCESSVERTICES
    *(uint32_t *)p = 0;              //   dwFlags
    *(uint16_t *)(p + 4) = 0;        //   wStart
    *(uint16_t *)(p + 6) = 0;        //   wDest
    *(uint32_t *)(p + 8) = 8;        //   dwCount
    *(uint32_t *)(p + 0xc) = 0;      //   dwReserved
    p += 0x10;
    Obb_PutIns(p, 2, 4, 0xc);        // D3DOP_LINE x12
    Obb_PutLine(p, 0, 1);
    Obb_PutLine(p, 1, 5);
    Obb_PutLine(p, 5, 4);
    Obb_PutLine(p, 4, 0);
    Obb_PutLine(p, 0, 2);
    Obb_PutLine(p, 1, 3);
    Obb_PutLine(p, 5, 7);
    Obb_PutLine(p, 4, 6);
    Obb_PutLine(p, 6, 2);
    Obb_PutLine(p, 2, 3);
    Obb_PutLine(p, 3, 7);
    Obb_PutLine(p, 7, 6);
    uint8_t *exitIns = p;            // D3DOP_EXIT
    exitIns[1] = 0;
    *(uint16_t *)(exitIns + 2) = 0;
    exitIns[0] = 0xb;

    buf = self->execBuf;
    Com_Slot<D3DBuf_UnlockFn>(buf, 0x14)(buf);
    D3DEXECUTEDATA ed;
    memset(&ed, 0, sizeof(ed));
    ed.dwSize = 0x30;
    ed.dwVertexCount = 8;
    ed.dwInstructionOffset = (DWORD)(ins - data);
    ed.dwInstructionLength = (DWORD)(exitIns - ins) + 4;
    Com_Slot<D3DBuf_SetExecDataFn>(buf, 0x18)(buf, &ed);
    return 1;
}
RE_REPLACE_SIG(0x00499b10, Obb_BuildDebugBuffer, "obb", "a158745b00");

// 0x00499ec0: stdcall(d3d, dev), RET 8. d3d->CreateMaterial(&g_ObbMaterial); sets a green
// material (diffuse 0,1,0,1; ambient 0,1,0,1; specular alpha 1; power 1; ramp size 1) and
// stores its handle for dev in 0x005b7458. 0 only when CreateMaterial fails. (The AI catalog
// calls it magenta; the asm writes G=1.0 at +0x08/+0x18 and R=B=0.)
int __stdcall Obb_CreateDebugMaterial(void *d3d, void *dev)
{
    if (Com_Slot<D3D_CreateMaterialFn>(d3d, 0x18)(d3d, &g_ObbMaterial, 0) != 0)
        return 0;
    D3DMATERIAL m;
    memset(&m, 0, sizeof(m));
    uint32_t *w = (uint32_t *)&m;
    w[0x00 / 4] = 0x50;       // dwSize
    w[0x18 / 4] = 0x3f800000; // ambient.g
    w[0x20 / 4] = 0x3f800000; // ambient.a
    w[0x08 / 4] = 0x3f800000; // diffuse.g
    w[0x10 / 4] = 0x3f800000; // diffuse.a
    w[0x30 / 4] = 0x3f800000; // specular.a
    w[0x44 / 4] = 0x3f800000; // power
    w[0x4c / 4] = 1;          // dwRampSize
    void *mat = g_ObbMaterial;
    Com_Slot<D3DMat_SetMaterialFn>(mat, 0x10)(mat, &m);
    mat = g_ObbMaterial;
    Com_Slot<D3DMat_GetHandleFn>(mat, 0x18)(mat, dev, &g_ObbMaterialHandle);
    return 1;
}
RE_REPLACE_SIG(0x00499ec0, Obb_CreateDebugMaterial, "obb", "8b44240483");
