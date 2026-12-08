// Opt-in fixed resolution (widescreen spec Stages 1, 2, 4): source is STRAT_RES=WxH (env)
// or [display] width/height from modern_patch.ini, in that order. Allowed: stock sizes
// (640x480, 800x600, 1024x768) or any size >= 1024x768 (HUD = patched copies of the 1024
// tables, Hor+ FOV). Unset/invalid = stock behaviour.
// [camera] fov is a horizontal-FOV multiplier applied to the lens constant [0x005bde58]
// (D0 = src * k / fov; >1 = wider). Active only when a resolution is forced or fov != 1;
// with fov == 1 and no forced res nothing is written (stock behaviour, verified A/B).
// 0x004f43a0 (GameOptions_ApplyToEngineGlobals, thiscall, ECX=config 0x5ef048) applies the options
// screen resolution/pixel-doubling switch (cases at 0x4f45df..0x4f4655 write 0x5749a8/ac etc.).
// Since session 68 it is RE_REPLACE'd in options.cpp, where the forced-resolution override below
// (formerly this file's RE_WRAP) is folded in as the last block. Menus/FMV force 640x480 themselves
// and every mission start goes through that function again.
#include "../core/re.h"
#include "../core/config.h"
#include "../data/globals.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

namespace {
int g_resW, g_resH, g_parsed;

bool res_ok(int w, int h)
{
    return (w == 640 && h == 480) || (w == 800 && h == 600) ||
           (w >= 1024 && h >= 768 && w <= 4096 && h <= 4096);
}

void parse()
{
    if (g_parsed)
        return;
    g_parsed = 1;
    const char *s = getenv("STRAT_RES");
    if (s && *s) {
        int w = 0, h = 0;
        if (sscanf(s, "%dx%d", &w, &h) != 2 && sscanf(s, "%dX%d", &w, &h) != 2) {
            re_log("STRAT_RES='%s' not understood, ignored", s);
            return;
        }
        if (!res_ok(w, h)) {
            re_log("STRAT_RES=%dx%d unsupported (stock sizes or >=1024x768, max 4096), ignored", w, h);
            return;
        }
        g_resW = w;
        g_resH = h;
        re_log("STRAT_RES: forcing %dx%d in missions", w, h);
        return;
    }
    // 140-ini: strict-1998 ignores an ini-forced resolution (the game stays at the mode the
    // engine picks). The STRAT_RES env variable above is an explicit operator override
    // and stays effective, like the other env overrides.
    if (Config_Strict1998())
        return;
    int w = Config_Int("display", "width", 0);
    int h = Config_Int("display", "height", 0);
    if (!w || !h)
        return;
    if (!res_ok(w, h)) {
        re_log("modern_patch.ini: display %dx%d unsupported (stock sizes or >=1024x768, max 4096), ignored",
               w, h);
        return;
    }
    g_resW = w;
    g_resH = h;
    re_log("modern_patch.ini: forcing %dx%d in missions", w, h);
}

bool is_stock_size() { return (g_resW == 640 && g_resH == 480) || (g_resW == 800 && g_resH == 600) || (g_resW == 1024 && g_resH == 768); }
} // namespace

// view_trace.cpp
bool ViewTrace_Enabled();
void ViewTrace_OnView(unsigned ecx, unsigned edx);
void ViewTrace_OnProj(const float *ecx, const float *edx, float a1, float a2, float a3);

// Used by ddraw_display.cpp: 0 when inactive.
int Res_ForcedWidth() { parse(); return g_resW; }
int Res_ForcedHeight() { parse(); return g_resH; }

// The 0x4f43a0 RE_WRAP that used to sit here is gone: the whole function is now
// rebuilt in options.cpp (GameOptions_ApplyToEngineGlobals) with this file's
// forced-resolution override as its final block, so no trampoline is needed.

// ---------------------------------------------------------------------------------------------
// Stage 2: HUD layout selector 0x477b80 (__fastcall ECX=width, plain RET). Writes the four table pointers.
// Stock widths: original logic. Forced WxH (>=1024x768, not exactly 1024x768): the game's 1024 tables B and C
// as they are, plus PATCHED COPIES of L (0x118 B) and A (0x1b90 B) in static buffers (game tables never modified).
// Rule (per int16 element, v800/v1024 from the game's own 800 and 1024 tables, d=v1024-v800):
// d==0 copy; 224 -> v1024+dW; 168 -> v1024+dH; 112 -> v1024+dW/2; 84 -> v1024+dH/2; other -> v1024.
namespace {
const unsigned kL800 = 0x556d50, kL1024 = 0x556e68, kA800 = 0x550c18, kA1024 = 0x5527a8;
const unsigned kB1024 = 0x54ca20, kC1024 = 0x555cd0; // stock B/C tables at 1024x768 (used unpatched)
short g_L[0x118 / 2];
short g_A[0x1b90 / 2];

// L: flat int16 table (view rects etc.), generic rule. A: array of 0x1c-byte sprite descriptors
// {x,y,srcX,srcY,w,h,hotX,hotY,ptr10,ptr14,id18,id19,..}; the loader 0x470750 later writes ptrs at +0x10/+0x14.
// For A only dest x (idx 0) and dest y (idx 1) are positions; srcX/srcY/w/h/hot/ptrs are art extents (the
// blit 0x46ef60 reads w x h from the art at srcX,srcY: stretching them reads past the source surface).
void gen_table(short *dst, unsigned a800, unsigned a1024, int n, int dW, int dH, bool desc)
{
    const short *p8 = (const short *)a800, *p10 = (const short *)a1024;
    for (int i = 0; i < n; i++) {
        int d = p10[i] - p8[i], v = p10[i];
        if (desc) {
            int f = i % 14;
            if (f == 0) {
                // 224: right anchored; 112: centred; 168: sits right after a centred 96-wide piece (entry 229); else fixed
                if (d == 224) v += dW;
                else if (d == 112 || d == 168) v += dW / 2;
            } else if (f == 1) {
                if (d == 168) v += dH;
            }
        } else if (d == 224) v += dW;
        else if (d == 168) v += dH;
        else if (d == 112) v += dW / 2;
        else if (d == 84) v += dH / 2;
        dst[i] = (short)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
    }
}
} // namespace

void __fastcall Res_LayoutSelect(int width)
{
    parse();
    if (g_resW && width == g_resW && !(g_resW == 1024 && g_resH == 768) && g_resW >= 1024 && g_resH >= 768) {
        int dW = g_resW - 1024, dH = g_resH - 768;
        gen_table(g_L, kL800, kL1024, 0x118 / 2, dW, dH, false);
        gen_table(g_A, kA800, kA1024, 0x1b90 / 2, dW, dH, true);
        memcpy(&g_L[0], &g_resW, 4);
        memcpy(&g_L[2], &g_resH, 4);
        g_pHudLayout_5b6e10 = (uint8_t *)(uintptr_t)g_L;
        g_SpriteBase = (uint8_t *)(uintptr_t)kB1024;
        g_pUiLayoutData_5b1a5c = (uint8_t *)(uintptr_t)g_A;
        g_pHudAnchors_5b1a50 = (uint8_t *)(uintptr_t)kC1024;
        re_log("layout: %dx%d uses patched 1024 tables (dW=%d dH=%d)", g_resW, g_resH, dW, dH);
        return;
    }
    unsigned L, B, A, C;
    switch (width) {
    case 0x140: L = 0x556b20; B = 0x54ad40; A = 0x54d4f8; C = 0x554338; break;
    case 0x280: L = 0x556c38; B = 0x54b6e0; A = 0x54f088; C = 0x554bc0; break;
    case 0x320: L = 0x556d50; B = 0x54c080; A = 0x550c18; C = 0x555448; break;
    case 0x400: L = 0x556e68; B = 0x54ca20; A = 0x5527a8; C = 0x555cd0; break;
    default: return; // unknown width: no-op like the original
    }
    g_pHudLayout_5b6e10 = (uint8_t *)(uintptr_t)L;
    g_SpriteBase = (uint8_t *)(uintptr_t)B;
    g_pUiLayoutData_5b1a5c = (uint8_t *)(uintptr_t)A;
    g_pHudAnchors_5b1a50 = (uint8_t *)(uintptr_t)C;
}
RE_REPLACE(0x477b80, Res_LayoutSelect, "resolution");

// ---------------------------------------------------------------------------------------------
// Stage 4: Hor+. Viewport = D3DVIEWPORT2 at 0x5b71a8 (W 0x5b71b4, H 0x5b71b8).
// k = min(1, (510/368) / (vpW/vpH)) = min(1, 510*vpH / (368*vpW)); [0x5bde58] = [0x589a68] * k.
// Applied only for a forced non-stock size; 640x480/800x600/1024x768 untouched (k==1 exactly).
namespace {
float g_lastK = -1.0f;
int g_lastVW, g_lastVH;

namespace {
float g_fov = 0.0f; // [camera] fov, read once at the first projection set-up (0 = not read yet)
}

void apply_horplus()
{
    if (g_fov == 0.0f) { // review 2.6: read the setting once, not on every set-up
        // 140-ini: strict-1998 = the stock lens constant (multiplier 1.0).
        float fov = Config_Strict1998() ? 1.0f : Config_Float("camera", "fov", 1.0f);
        if (!(fov >= 0.05f))
            fov = 1.0f; // nonsense guard, also covers 0/negative/NaN
        g_fov = fov;
        re_log("fov: multiplier %.3f%s", fov, fov == 1.0f ? " (stock)" : "");
    }
    float fov = g_fov;
    if (fov == 1.0f && (!g_resW || is_stock_size()))
        return;
    float src = g_LensScaleHLevel_589a68;
    int vw = g_ViewportW, vh = g_ViewportH;
    if (src == 0.0f || vw <= 0 || vh <= 0)
        return;
    double kd = (510.0 * vh) / (368.0 * vw);
    float k = kd < 1.0 ? (float)kd : 1.0f;
    g_LensScaleH_5bde58 = src * k / fov;
    if (k != g_lastK || vw != g_lastVW || vh != g_lastVH) {
        g_lastK = k; g_lastVW = vw; g_lastVH = vh;
        re_log("ws: k=%.5f fov=%.3f D0=%.5f view=%dx%d", k, fov, src * k / fov, vw, vh);
    }
}

} // namespace
// (The `ViewFn g_origView` pair here is gone: the 0x48ca40 wrap below is removed.)

// The prelude the RE_WRAP of 0x4d3ea0 used to run before the original body: re-read the
// forced resolution, then refresh the Hor+ lens constant [0x005bde58] (which that function
// copies into [0x00558dc8] as its first store). Exported for game/explore_render.cpp, which
// now rebuilds the whole of 0x4d3ea0 (I44); keeps ONE copy of the Hor+ logic in this file.
void Res_ProjPrep()
{
    parse();
    apply_horplus();
}

// The RE_WRAP of 0x48ca40 that sat here is gone: the whole function is now
// rebuilt in game/world.cpp as Viewport_UpdateMain3D (I89 chunk 6, 2026-11-07),
// which runs the original body and then Res_ProjPrep() + ViewTrace_OnView(ecx,edx)
// exactly as this wrap did. Do not re-add a hook for 0x48ca40 here: two
// registrations at one VA run the body twice (same note as for 0x4d3ea0 below).

// The 7-byte trampoline wrap labelled "resolution: projection Hor+" that sat here is gone:
// the whole function is now rebuilt in game/explore_render.cpp as
// Render_SetProjectionMatrixFromFrustum, which calls Res_ProjPrep first and ViewTrace_OnProj
// after (I44, 2026-11-02). Do not re-add a hook for 0x4d3ea0 here: two registrations at one
// VA run the body twice.
