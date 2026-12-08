// Differential self-tests for the OBB debug-wireframe code (src/game/obb.cpp). See src/core/selftest.h.
// T7 chunk 1 (session 217).
#include "../core/selftest.h"
#include "../game/obb.h"
#include <string.h>

typedef COrientedBoundingBox *(__attribute__((thiscall)) *ObbCtor_t)(COrientedBoundingBox *);
// 0x00499a90 RET: execBuf(+0x110) = 0, returns self in EAX (MOV EAX,ECX; MOV [EAX+0x110],0).
// Everything else keeps its bytes.
RE_SELFTEST(0x00499a90, "Obb_Ctor", 100)
{
    COrientedBoundingBox *self = (COrientedBoundingBox *)st.buf(0, sizeof(COrientedBoundingBox));
    st.fill(self, sizeof(COrientedBoundingBox));
    st.ret(st.call<ObbCtor_t>(self));
}

// ---- M136ae (session 533): the four remaining obb.cpp functions -----------------------------
// Fake COM objects carved from one st.buf arena (same address on both sides), vtable slots to
// the stdcall stubs below (obb.h: all slots "all __stdcall, this pushed first"). The selftest
// installs no hooks, so a RE_FUNC call from the rebuild side lands on the same 1998 code the
// original side calls: in the 0x00499aa0/0x00499b10 tests the nested 0x00499b10/0x00499ec0
// call is 1998 code on BOTH sides; 0x00499b10 and 0x00499ec0 are each tested against their
// own C rebuild. Record fields sit in the arena, so every stub call is compared automatically.
// g_ObbMaterialHandle 0x005b7458, g_ObbMaterial 0x005b7454 (globals.h D6) are written/read
// through raw *(uint32_t*) stores (memory rule: no decltype/RE_GLOBAL cast on the address).
namespace {

struct FakeDev  { void **vtable; uint32_t createRet, execRet; void *bufToGive;
                  void *recBuf, *recVp; uint32_t recFlags, execCalled; };
struct FakeBuf  { void **vtable; uint32_t lockRet, unlockRet, setRet; void *lockData;
                  uint32_t recEd[5], edCalled; };
struct FakeD3D  { void **vtable; uint32_t createMatRet; void *matToGive; };
struct FakeMat  { void **vtable; uint32_t setRet, getRet, handleToGive;
                  uint8_t recMat[0x50]; uint32_t matCalled, getCalled; void *recDev; };

HRESULT __stdcall Stub_CreateExecBuf(void *self, D3DEXECUTEBUFFERDESC *d, void **out, void *outer)
{
    FakeDev *f = (FakeDev *)self;
    if (f->createRet == 0 && out)
        *out = f->bufToGive; // real D3D only hands out an object on success
    return (HRESULT)f->createRet;
}
HRESULT __stdcall Stub_Execute(void *self, void *buf, void *vp, DWORD flags)
{
    FakeDev *f = (FakeDev *)self;
    f->recBuf = buf; f->recVp = vp; f->recFlags = flags; f->execCalled = 0x5a;
    return (HRESULT)f->execRet;
}
HRESULT __stdcall Stub_Lock(void *self, D3DEXECUTEBUFFERDESC *d)
{
    FakeBuf *f = (FakeBuf *)self;
    if (f->lockRet == 0)
        d->lpData = f->lockData;
    return (HRESULT)f->lockRet;
}
HRESULT __stdcall Stub_Unlock(void *self) { return (HRESULT)((FakeBuf *)self)->unlockRet; }
HRESULT __stdcall Stub_SetExecData(void *self, D3DEXECUTEDATA *d)
{
    FakeBuf *f = (FakeBuf *)self;
    // only the four fields obb.cpp/1998 code fill (mingw D3DEXECUTEDATA has no triangle count);
    // recording past the callee's own fill would compare stack garbage
    f->recEd[0] = d->dwSize;            f->recEd[1] = d->dwVertexCount;
    f->recEd[2] = d->dwInstructionOffset;
    f->recEd[3] = d->dwInstructionLength;
    f->edCalled = 0x5a;
    return (HRESULT)f->setRet;
}
HRESULT __stdcall Stub_CreateMaterial(void *self, void **mat, void *outer)
{
    FakeD3D *f = (FakeD3D *)self;
    if (f->createMatRet == 0 && mat)
        *mat = f->matToGive;
    return (HRESULT)f->createMatRet;
}
HRESULT __stdcall Stub_SetMaterial(void *self, D3DMATERIAL *m)
{
    FakeMat *f = (FakeMat *)self;
    memcpy(f->recMat, m, sizeof f->recMat); // D3DMATERIAL.dwSize == 0x50 (both sides fill it)
    f->matCalled = 0x5a;
    return (HRESULT)f->setRet;
}
HRESULT __stdcall Stub_GetHandle(void *self, void *dev, D3DMATERIALHANDLE *h)
{
    FakeMat *f = (FakeMat *)self;
    f->recDev = dev; f->getCalled = 0x5a;
    if (h)
        *h = f->handleToGive;
    return (HRESULT)f->getRet;
}

// arena layout (all 4-byte aligned): self, vtables, fake objects, execute buffer, viewport
struct ObbArena {
    COrientedBoundingBox *self;
    FakeDev *dev; FakeBuf *buf; FakeD3D *d3d; FakeMat *mat;
    uint8_t *dst; uint8_t *vp;
};
static ObbArena obbArena(re_st_ctx &st)
{
    uint8_t *ar = (uint8_t *)st.buf(0, 0x880);
    ObbArena a;
    a.self = (COrientedBoundingBox *)(ar + 0x000);
    void **vtblDev = (void **)(ar + 0x180);
    void **vtblBuf = (void **)(ar + 0x200);
    void **vtblD3D = (void **)(ar + 0x280);
    void **vtblMat = (void **)(ar + 0x300);
    a.dev  = (FakeDev *)(ar + 0x380);
    a.buf  = (FakeBuf *)(ar + 0x400);
    a.d3d  = (FakeD3D *)(ar + 0x480);
    a.mat  = (FakeMat *)(ar + 0x500);
    a.dst  = ar + 0x600; // 0x200 execute buffer store
    a.vp   = ar + 0x800; // 0x80 viewport bytes
    vtblDev[6] = (void *)&Stub_CreateExecBuf; // IDirect3DDevice +0x18
    vtblDev[8] = (void *)&Stub_Execute;       // +0x20
    vtblBuf[4] = (void *)&Stub_Lock;          // IDirect3DExecuteBuffer +0x10
    vtblBuf[5] = (void *)&Stub_Unlock;        // +0x14
    vtblBuf[6] = (void *)&Stub_SetExecData;   // +0x18
    vtblD3D[6] = (void *)&Stub_CreateMaterial;// IDirect3D +0x18
    vtblMat[4] = (void *)&Stub_SetMaterial;   // IDirect3DMaterial +0x10
    vtblMat[6] = (void *)&Stub_GetHandle;     // +0x18
    a.dev->vtable = vtblDev; a.buf->vtable = vtblBuf;
    a.d3d->vtable = vtblD3D; a.mat->vtable = vtblMat;
    a.dev->bufToGive = a.buf;
    a.buf->lockData = a.dst;
    a.d3d->matToGive = a.mat;
    return a;
}

} // namespace

// 0x00499aa0: thiscall(d3d, dev, hView, hWorld), RET 0x10. execBuf(+0x110) non-null -> 1;
// else Obb_BuildDebugBuffer (1998 code on both sides) decides.
typedef int (__thiscall *ObbEnsure_t)(COrientedBoundingBox *, void *, void *, DWORD, DWORD);
RE_SELFTEST(0x00499aa0, "Obb_EnsureDebugBuffer", 40)
{
    ObbArena a = obbArena(st);
    st.fill(a.self, 0x114);
    int arm = (int)st.range(0, 3);
    uint32_t handle = arm >= 2 ? 0 : st.range(1, 0x7fffffff);
    *(uint32_t *)(uintptr_t)0x005b7458u = handle;
    a.dev->createRet = arm == 2 ? st.range(1, 0x7fffffff) : 0;
    a.d3d->createMatRet = arm == 3 ? st.range(1, 0x7fffffff) : 0;
    a.self->execBuf = arm == 0 ? (void *)a.buf : 0;
    st.ret(st.call<ObbEnsure_t>(a.self, a.d3d, a.dev, st.rand(), st.rand()));
}

// 0x00499ae0: thiscall(dev, viewport), RET 8. no execBuf -> 0 with NO Execute call;
// else dev vtable +0x20 returns the stub HRESULT.
typedef HRESULT (__thiscall *ObbRender_t)(COrientedBoundingBox *, void *, void *);
RE_SELFTEST(0x00499ae0, "Obb_RenderDebug", 30)
{
    ObbArena a = obbArena(st);
    st.fill(a.self, 0x114);
    a.self->execBuf = st.range(0, 1) ? (void *)a.buf : 0;
    a.dev->execRet = st.range(0, 1) ? st.rand() : 0;
    st.ret(st.call<ObbRender_t>(a.self, a.dev, a.vp));
}

// 0x00499b10: thiscall(d3d, dev, hView, hWorld), RET 0x10. material-handle/create/lock arms;
// the full path writes the 8-corner wireframe into a.dst and SetExecData into recEd (compared).
RE_SELFTEST(0x00499b10, "Obb_BuildDebugBuffer", 60)
{
    ObbArena a = obbArena(st);
    st.fill(a.self, 0x114);
    st.fill(a.dst, 0x200);
    a.self->execBuf = 0;
    int arm = (int)st.range(0, 4);
    *(uint32_t *)(uintptr_t)0x005b7458u = arm >= 3 ? 0 : st.range(1, 0x7fffffff);
    a.d3d->createMatRet = arm == 3 ? st.range(1, 0x7fffffff) : 0;
    a.mat->handleToGive = st.range(1, 0x7fffffff);
    a.dev->createRet = arm == 1 ? st.range(1, 0x7fffffff) : 0;
    a.buf->lockRet = arm == 2 ? st.range(1, 0x7fffffff) : 0;
    a.buf->unlockRet = st.range(0, 1) ? st.rand() : 0; // ignored by both sides
    a.buf->setRet = st.range(0, 1) ? st.rand() : 0;
    st.ret(st.call<ObbEnsure_t>(a.self, a.d3d, a.dev, st.rand(), st.rand()));
}

// 0x00499ec0: stdcall(d3d, dev), RET 8. CreateMaterial -> SetMaterial(green, dwSize 0x50 into
// recMat) -> GetHandle (writes g_ObbMaterialHandle). 0 only when CreateMaterial fails.
typedef int (__stdcall *ObbCreateMat_t)(void *, void *);
RE_SELFTEST(0x00499ec0, "Obb_CreateDebugMaterial", 30)
{
    ObbArena a = obbArena(st);
    a.d3d->createMatRet = st.range(0, 1) ? st.range(1, 0x7fffffff) : 0;
    a.mat->setRet = st.range(0, 1) ? st.rand() : 0;
    a.mat->getRet = st.range(0, 1) ? st.rand() : 0;
    a.mat->handleToGive = st.range(1, 0x7fffffff);
    st.ret(st.call<ObbCreateMat_t>(a.d3d, a.dev));
}
