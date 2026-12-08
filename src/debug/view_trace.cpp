// Diagnostics: trace the 3D view rectangle / D3D viewport (0x48ca40), the projection builder (0x4d3ea0)
// and the level loader that copies the lens block into 0x5bde38.. (0x4a7040, store at 0x4a73ee).
// Enabled with STRAT_RE_TRACE_VIEW=1. Each distinct set of values is logged once. See docs/widescreen_research.md.
#include "../game/strat.h"
#include <stdlib.h>
#include <string.h>

namespace {

bool g_trace = getenv("STRAT_RE_TRACE_VIEW") != 0;

unsigned U32(unsigned a) { return *(volatile unsigned *)a; }
float F32(unsigned a) { return *(volatile float *)a; }
unsigned U16(unsigned a) { return *(volatile unsigned short *)a; }

struct ViewSnap {
    unsigned selector, flag;
    unsigned screenW16, screenH16, screenW32, screenH32;
    unsigned dimW, dimH;               // 0x574a94 / 0x574a90 (surface size used by the view code)
    unsigned dbl[2];                   // 0x544ea0/a4 pixel doubling
    float aspect[2];                   // 0x5587e0[sel*2], 0x5587e4[sel*2]
    unsigned hud[4];                   // layout insets +0xc0,+0xc4,+0xc8,+0xcc
    unsigned rectA[4];                 // 0x5b6d50..5c
    unsigned rectB[4];                 // 0x5b6d78..84
    unsigned rectC[4];                 // 0x5b3a80..8c
    unsigned vp[11];                   // D3DVIEWPORT2 at 0x5b71a8
};
ViewSnap g_lastView;
bool g_haveView = false;

void Trace_View(unsigned sel, unsigned flag)
{
    ViewSnap s;
    memset(&s, 0, sizeof s);
    s.selector = sel;
    s.flag = flag;
    s.screenW16 = U16(0x5b75e0);
    s.screenH16 = U16(0x5b7834);
    s.screenW32 = U32(0x5b75e0);
    s.screenH32 = U32(0x5b7834);
    s.dimW = U32(0x574a94);
    s.dimH = U32(0x574a90);
    s.dbl[0] = U32(0x544ea0);
    s.dbl[1] = U32(0x544ea4);
    if (sel < 8) {
        s.aspect[0] = F32(0x5587e0 + sel * 8);
        s.aspect[1] = F32(0x5587e4 + sel * 8);
    }
    unsigned lay = U32(0x5b6e10);
    if (lay)
        for (int i = 0; i < 4; i++)
            s.hud[i] = U32(lay + 0xc0 + i * 4);
    for (int i = 0; i < 4; i++) {
        s.rectA[i] = U32(0x5b6d50 + i * 4);
        s.rectB[i] = U32(0x5b6d78 + i * 4);
        s.rectC[i] = U32(0x5b3a80 + i * 4);
    }
    for (int i = 0; i < 11; i++)
        s.vp[i] = U32(0x5b71a8 + i * 4);
    if (g_haveView && memcmp(&s, &g_lastView, sizeof s) == 0)
        return;
    g_lastView = s;
    g_haveView = true;
    re_log("view: sel=%u flag=%u screenW/H(word)=%u/%u (dword)=%u/%u surf(574a94/90)=%u/%u dbl=%u/%u "
           "aspectTbl=%.5f/%.5f hudInsets=%u,%u,%u,%u",
           s.selector, s.flag, s.screenW16, s.screenH16, s.screenW32, s.screenH32, s.dimW, s.dimH, s.dbl[0],
           s.dbl[1], s.aspect[0], s.aspect[1], s.hud[0], s.hud[1], s.hud[2], s.hud[3]);
    re_log("view: rect[5b6d50]=L%d T%d R%d B%d  rect[5b6d78]=%d %d %d %d  rect[5b3a80]=%d %d %d %d",
           (int)s.rectA[0], (int)s.rectA[1], (int)s.rectA[2], (int)s.rectA[3], (int)s.rectB[0], (int)s.rectB[1],
           (int)s.rectB[2], (int)s.rectB[3], (int)s.rectC[0], (int)s.rectC[1], (int)s.rectC[2], (int)s.rectC[3]);
    float *f = (float *)s.vp;
    re_log("view: D3DVIEWPORT2 size=%u X=%u Y=%u W=%u H=%u clip(x=%.3f y=%.3f w=%.3f h=%.3f) z=%.3f..%.3f  "
           "(W/H=%.5f)",
           s.vp[0], s.vp[1], s.vp[2], s.vp[3], s.vp[4], f[5], f[6], f[7], f[8], f[9], f[10],
           s.vp[4] ? (double)s.vp[3] / s.vp[4] : 0.0);
}

} // namespace

// The wrap of 0x48ca40 lives in game/resolution.cpp; 0x4d3ea0 is fully rebuilt in
// game/explore_render.cpp (Render_SetProjectionMatrixFromFrustum, I44). Both call these
// after the original ran, only when STRAT_RE_TRACE_VIEW=1.
bool ViewTrace_Enabled() { return g_trace; }
void ViewTrace_OnView(unsigned ecx, unsigned edx)
{
    if (g_trace)
        Trace_View(ecx, edx);
}

namespace {

struct ProjSnap {
    float c[2], d[2], a1, a2, a3;
    unsigned state;
    float m[16];
};
ProjSnap g_lastProj;
bool g_haveProj = false;

} // namespace

void ViewTrace_OnProj(const float *ecx, const float *edx, float a1, float a2, float a3)
{
    if (!g_trace)
        return;
    ProjSnap s;
    memset(&s, 0, sizeof s);
    s.c[0] = ecx[0]; s.c[1] = ecx[1];
    s.d[0] = edx[0]; s.d[1] = edx[1];
    s.a1 = a1; s.a2 = a2; s.a3 = a3;
    s.state = U32(0x5b7bdc);
    for (int i = 0; i < 16; i++)
        s.m[i] = F32(0x558dc8 + i * 4);
    if (g_haveProj && memcmp(&s, &g_lastProj, sizeof s) == 0)
        return;
    g_lastProj = s;
    g_haveProj = true;
    re_log("proj: ECX{%.5f %.5f} EDX{%.5f %.5f} a1=%.5f a2(near?)=%.5f a3(far?)=%.5f state=%u lens[5bde58]=%.5f "
           "lens[5bde5c]=%.5f",
           s.c[0], s.c[1], s.d[0], s.d[1], a1, a2, a3, s.state, F32(0x5bde58), F32(0x5bde5c));
    for (int r = 0; r < 4; r++)
        re_log("proj: M[%d] = %10.5f %10.5f %10.5f %10.5f", r, s.m[r * 4], s.m[r * 4 + 1], s.m[r * 4 + 2],
               s.m[r * 4 + 3]);
}

// 0x4a7040 (explore.cpp level loader, contains the 0x4a73ee lens-block store):
// I36 chunk 16 (session 133) REBUILT this function (Explore_LoadUnitData) in
// src/game/explore.cpp, so the RE_WRAP that used to sit here is REMOVED -
// re_install_all would install both registrations at one address and the
// trampoline would be built over the patched entry. The identical
// STRAT_RE_TRACE_VIEW lens snapshot/log (same fields, same log-once filter)
// now lives at the end of that rebuilt body.
