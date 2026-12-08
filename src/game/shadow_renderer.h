// The fortress shadow renderer object, shared by explore_render.cpp and renderqueue.cpp
// (review 4.1 / HC3, work log 11.71). Layout and names of explore_render.cpp (ECX of
// 0x004d1ba0); renderqueue.cpp's copy had `void *fort` and the same offsets.
//
// No #pragma once and no #include here, on purpose (as model_asset.h): renderqueue.cpp
// includes this file INSIDE its unnamed namespace and explore_render.cpp at file scope,
// so each file keeps the linkage its type had (work log 11.53). Natural alignment in
// both. <stdint.h> and <stddef.h> must come first. Include it once per file.

struct FortressObj;              // the owner fortress; explore_render.cpp has its partial
                                 //   view (pos +0x1fc, scale +0x294, radius +0x1c18, ...)

struct ShadowRenderer {          // ECX of 0x4d1ba0. Shadow renderer; 9 vertices = center + 8 rays.
    FortressObj *fort;           // +0x00 (EDI in 0x4d1ba0 = [this]; MOV [ESI],EAX 004d19bd;
                                 //   +0x294 read at 004d1ac1)
    void *exec_buf;              // +0x04 IDirect3DExecuteBuffer * (zeroed 004d1a27; built by
                                 //   0x4d24d0)
    int32_t center[3];           // +0x08 center vertex, always (0,0,0) after ComputeBoundaryRays
    float rays[8][3];            // +0x14 eight rays (x, 0, z) at 45 degree steps
};
static_assert(sizeof(ShadowRenderer) == 0x74, "ShadowRenderer");
static_assert(offsetof(ShadowRenderer, fort) == 0x00 &&
              offsetof(ShadowRenderer, exec_buf) == 0x04 &&
              offsetof(ShadowRenderer, center) == 0x08 &&
              offsetof(ShadowRenderer, rays) == 0x14, "ShadowRenderer offsets");
