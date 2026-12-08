#include "headless_sim.h"
#include "../core/re.h"
#include "../core/trace.h"

// 140l-8: crt_compat.cpp's clock override + cursor lockstep helpers (kept out of heavy headers).
extern "C" int32_t (*g_crt_clock_override)(void);
extern "C" volatile int g_cursor_headless_lockstep;
extern "C" void __cdecl CSoftwareCursorManager_WorkerThreadProc(void *arg);
extern "C" void CSoftwareCursorManager_HeadlessStep(void);

#include <windows.h>
#include <ddraw.h>
#include <mmsystem.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

// ============================================================================
// Configuration & State
// ============================================================================
static int      g_headless_enabled      = 0;
static int      g_headless_target_ticks = 0;
static int      g_headless_sim_running  = 0;
static DWORD    g_headless_time_ms      = 10000;
static uint32_t g_headless_mode_w       = 640;
static uint32_t g_headless_mode_h       = 480;
static uint32_t g_headless_mode_bpp     = 16;
static char     g_headless_mission[128] = "greyvale";

// Real Win32 function pointers saved before IAT patching
typedef HWND (WINAPI *PFN_CreateWindowExA)(
    DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
typedef BOOL (WINAPI *PFN_PeekMessageA)(LPMSG, HWND, UINT, UINT, UINT);
typedef DWORD (WINAPI *PFN_GetTickCount)(void);

static PFN_CreateWindowExA g_real_CreateWindowExA = NULL;
static PFN_GetTickCount    g_real_GetTickCount    = NULL;
typedef ATOM    (WINAPI *PFN_RegisterClassA)(const WNDCLASSA *);
typedef LRESULT (WINAPI *PFN_DispatchMessageA)(const MSG *);
typedef BOOL    (WINAPI *PFN_TranslateMessage)(const MSG *);
// Real USER32 entry points (GetProcAddress in ResolveRealIATTargets): calling the APIs by name
// from here would go through this module's own patched IAT and recurse.
static PFN_RegisterClassA   g_real_RegisterClassA   = NULL;
static PFN_DispatchMessageA g_real_DispatchMessageA = NULL;
static PFN_TranslateMessage g_real_TranslateMessage = NULL;
static HWND g_game_hwnd = NULL;   // the window the game created (frame-mode script messages)

// Shared memory DC + 640x480x16 DIB section for IDirectDrawSurface::GetDC
static HDC     g_mem_hdc = NULL;
static HBITMAP g_mem_dib = NULL;

static HDC GetOrCreateMemoryDC(void)
{
    if (g_mem_hdc == NULL) {
        g_mem_hdc = CreateCompatibleDC(NULL);
        BITMAPINFO bmi;
        memset(&bmi, 0, sizeof(bmi));
        bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth       = 1024;
        bmi.bmiHeader.biHeight      = -768;
        bmi.bmiHeader.biPlanes      = 1;
        bmi.bmiHeader.biBitCount    = 16;
        bmi.bmiHeader.biCompression = BI_RGB;
        void *bits = NULL;
        g_mem_dib = CreateDIBSection(g_mem_hdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (g_mem_dib != NULL) {
            SelectObject(g_mem_hdc, g_mem_dib);
        }
    }
    return g_mem_hdc;
}

static void FillRGB565PixelFormat(DDPIXELFORMAT *pf)
{
    memset(pf, 0, sizeof(*pf));
    pf->dwSize        = 0x20;
    pf->dwFlags       = 0x40; // DDPF_RGB
    pf->dwRGBBitCount = 16;
    pf->dwRBitMask    = 0xF800;
    pf->dwGBitMask    = 0x07E0;
    pf->dwBBitMask    = 0x001F;
}

static void FillPal8PixelFormat(DDPIXELFORMAT *pf)
{
    memset(pf, 0, sizeof(*pf));
    pf->dwSize        = 0x20;
    pf->dwFlags       = 0x60; // DDPF_RGB | DDPF_PALETTEINDEXED8
    pf->dwRGBBitCount = 8;
}

// ============================================================================
// Generic COM No-Op Helpers with Exact __stdcall Stack Cleanup
// ============================================================================
static ULONG __stdcall Com_AddRef(void *self)
{
    (void)self;
    return 2;
}

static ULONG __stdcall Com_Release(void *self)
{
    (void)self;
    return 1;
}

static HRESULT __stdcall Com_Noop0(void *self)
{
    (void)self;
    return 0;
}

static HRESULT __stdcall Com_Noop1(void *self, uint32_t a1)
{
    (void)self; (void)a1;
    return 0;
}

static HRESULT __stdcall Com_Noop2(void *self, uint32_t a1, uint32_t a2)
{
    (void)self; (void)a1; (void)a2;
    return 0;
}

static HRESULT __stdcall Com_Noop3(void *self, uint32_t a1, uint32_t a2, uint32_t a3)
{
    (void)self; (void)a1; (void)a2; (void)a3;
    return 0;
}

static HRESULT __stdcall Com_Noop4(void *self, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4)
{
    (void)self; (void)a1; (void)a2; (void)a3; (void)a4;
    return 0;
}

static HRESULT __stdcall Com_Noop5(
    void *self, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5)
{
    (void)self; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
    return 0;
}

static HRESULT __stdcall Com_Noop6(
    void *self, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6)
{
    (void)self; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5; (void)a6;
    return 0;
}

static HRESULT __stdcall Com_Noop7(
    void *self, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4,
    uint32_t a5, uint32_t a6, uint32_t a7)
{
    (void)self; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5; (void)a6; (void)a7;
    return 0;
}

static HRESULT __stdcall Com_QI_Self(void *self, const GUID *riid, void **ppvObj)
{
    (void)riid;
    if (!ppvObj) return E_POINTER;
    *ppvObj = self;
    return 0;
}

// ============================================================================
// Forward Declarations of Static Mock Singletons
// ============================================================================
struct NullComObj {
    void **lpVtbl;
};

extern NullComObj g_NullDDraw1;
extern NullComObj g_NullDDraw2;
extern NullComObj g_NullClipper;
extern NullComObj g_NullPalette;
extern NullComObj g_NullD3D1;
extern NullComObj g_NullD3D2;
extern NullComObj g_NullD3DDevice1;
extern NullComObj g_NullD3DDevice2;
extern NullComObj g_NullD3DViewport;
extern NullComObj g_NullD3DTexture1;
extern NullComObj g_NullD3DTexture2;
extern NullComObj g_NullD3DLight;
extern NullComObj g_NullDSound;
extern NullComObj g_NullDSBuffer;
extern NullComObj g_NullDInput;
extern NullComObj g_NullDIDevice;

// ============================================================================
// Null IDirectDrawClipper (9 slots) & IDirectDrawPalette (7 slots)
// ============================================================================
static PALETTEENTRY g_palette_entries[256];

static HRESULT __stdcall NullPalette_GetEntries(
    void *self, DWORD dwFlags, DWORD dwBase, DWORD dwNumEntries, LPPALETTEENTRY lpEntries)
{
    (void)self; (void)dwFlags;
    if (lpEntries && dwBase < 256) {
        DWORD count = (dwBase + dwNumEntries <= 256) ? dwNumEntries : (256 - dwBase);
        memcpy(lpEntries, &g_palette_entries[dwBase], count * sizeof(PALETTEENTRY));
    }
    return 0;
}

static HRESULT __stdcall NullPalette_SetEntries(
    void *self, DWORD dwFlags, DWORD dwStartingEntry, DWORD dwCount, LPPALETTEENTRY lpEntries)
{
    (void)self; (void)dwFlags;
    if (lpEntries && dwStartingEntry < 256) {
        DWORD count = (dwStartingEntry + dwCount <= 256) ? dwCount : (256 - dwStartingEntry);
        memcpy(&g_palette_entries[dwStartingEntry], lpEntries, count * sizeof(PALETTEENTRY));
    }
    return 0;
}

static void *g_ClipperVtbl[9] = {
    (void *)&Com_QI_Self,   // +0x00 QueryInterface
    (void *)&Com_AddRef,    // +0x04 AddRef
    (void *)&Com_Release,   // +0x08 Release
    (void *)&Com_Noop3,     // +0x0c GetClipList
    (void *)&Com_Noop1,     // +0x10 GetHWnd
    (void *)&Com_Noop2,     // +0x14 Initialize
    (void *)&Com_Noop1,     // +0x18 IsClipListChanged
    (void *)&Com_Noop2,     // +0x1c SetClipList
    (void *)&Com_Noop2      // +0x20 SetHWnd
};
NullComObj g_NullClipper = { g_ClipperVtbl };

static void *g_PaletteVtbl[7] = {
    (void *)&Com_QI_Self,            // +0x00 QueryInterface
    (void *)&Com_AddRef,             // +0x04 AddRef
    (void *)&Com_Release,            // +0x08 Release
    (void *)&Com_Noop1,              // +0x0c GetCaps
    (void *)&NullPalette_GetEntries, // +0x10 GetEntries
    (void *)&Com_Noop3,              // +0x14 Initialize
    (void *)&NullPalette_SetEntries  // +0x18 SetEntries
};
NullComObj g_NullPalette = { g_PaletteVtbl };

// ============================================================================
// Null IDirect3DTexture (v1, 8 slots) & IDirect3DTexture2 (v2, 6 slots)
// ============================================================================
static HRESULT __stdcall NullTexture_GetHandle(void *self, void *lpDevice, uint32_t *lphTex)
{
    (void)self; (void)lpDevice;
    if (lphTex) *lphTex = 1;
    return 0;
}

static void *g_D3DTexture1Vtbl[8] = {
    (void *)&Com_QI_Self,           // +0x00 QueryInterface
    (void *)&Com_AddRef,            // +0x04 AddRef
    (void *)&Com_Release,           // +0x08 Release
    (void *)&Com_Noop2,             // +0x0c Initialize
    (void *)&NullTexture_GetHandle, // +0x10 GetHandle
    (void *)&Com_Noop2,             // +0x14 PaletteChanged
    (void *)&Com_Noop1,             // +0x18 Load
    (void *)&Com_Noop0              // +0x1c Unload
};
NullComObj g_NullD3DTexture1 = { g_D3DTexture1Vtbl };

static void *g_D3DTexture2Vtbl[6] = {
    (void *)&Com_QI_Self,           // +0x00 QueryInterface
    (void *)&Com_AddRef,            // +0x04 AddRef
    (void *)&Com_Release,           // +0x08 Release
    (void *)&NullTexture_GetHandle, // +0x0c GetHandle
    (void *)&Com_Noop2,             // +0x10 PaletteChanged
    (void *)&Com_Noop1              // +0x14 Load
};
NullComObj g_NullD3DTexture2 = { g_D3DTexture2Vtbl };

// ============================================================================
// Null IDirectDrawSurface / IDirectDrawSurface2 / IDirectDrawSurface3 (40 slots)
// ============================================================================
struct NullSurface {
    void         **lpVtbl;
    uint32_t       width;
    uint32_t       height;
    uint32_t       bpp;
    int32_t        pitch;
    uint32_t       caps;
    DDPIXELFORMAT  ddpf;
    uint8_t       *pixels;
    size_t         bufSize;
    NullSurface   *attached;
    uint32_t       serial;     // creation order, 1-based: the surface's name in the render hash
};

extern void *g_SurfaceVtbl[40];

// ----------------------------------------------------------------------------
// Plan step 4 (H2): render and sound hashes (STRAT_RE_TRACE_AV, trace.h). Every call that
// would draw, blit, present or play mixes its arguments - and the bytes it would consume -
// into g_strat_render_hash / g_strat_sound_hash; trace.cpp prints and clears them per line.
// Surfaces are named by creation serial, never by pointer, so both passes hash alike.
// ----------------------------------------------------------------------------
static uint32_t g_surface_serial = 0;

static void AvR(const void *p, uint32_t n) { Strat_AvMix(&g_strat_render_hash, p, n); }
static void AvR32(uint32_t v) { Strat_AvMix(&g_strat_render_hash, &v, 4); }
static void AvS(const void *p, uint32_t n) { Strat_AvMix(&g_strat_sound_hash, p, n); }
static void AvS32(uint32_t v) { Strat_AvMix(&g_strat_sound_hash, &v, 4); }
static void AvRect(const RECT *r)
{
    if (r == NULL) { AvR32(0xffffffffu); return; }
    AvR(r, sizeof(RECT));
}
static uint32_t SurfSerial(const void *s);   // below: 0 for NULL or a non-null-backend object

// Step 4 triage: STRAT_RE_TRACE_AV_DETAIL=<first>-<last> writes every sound call made for trace
// lines first..last to strat_re_av_detail.txt (game dir, truncated at the first write) with the
// caller's return address (a 1998 VA in the 1998 pass, a dinput.dll address for rebuilt code).
static int AvDetailOn(void)
{
    static int s_init = 0, s_lo = 0, s_hi = -1;
    if (!s_init) {
        s_init = 1;
        const char *e = getenv("STRAT_RE_TRACE_AV_DETAIL");
        if (e != NULL) sscanf(e, "%d-%d", &s_lo, &s_hi);
    }
    return (int)g_strat_trace_line >= s_lo && (int)g_strat_trace_line <= s_hi;
}
static void AvDetail(void *ret, const char *fmt, ...)
{
    static FILE *s_f = NULL;
    if (s_f == NULL) s_f = fopen("strat_re_av_detail.txt", "w");
    if (s_f == NULL) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(s_f, "tick=%u thr=%lu ret=%p ", (unsigned)g_strat_trace_line, GetCurrentThreadId(), ret);
    vfprintf(s_f, fmt, ap);
    fputc('\n', s_f);
    fflush(s_f);
    va_end(ap);
}
#define AV_DETAIL(...) do { if (AvDetailOn()) AvDetail(__builtin_return_address(0), __VA_ARGS__); } while (0)

// Shared fallback scratch buffer if a huge surface is requested
static uint8_t g_shared_pixels[1024 * 768 * 2];

static NullSurface *CreateNullSurface(uint32_t w, uint32_t h, uint32_t bpp, uint32_t caps)
{
    if (w == 0) w = g_headless_mode_w;
    if (h == 0) h = g_headless_mode_h;
    if (bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) bpp = 16;

    NullSurface *s = (NullSurface *)calloc(1, sizeof(NullSurface));
    if (!s) return NULL;
    s->lpVtbl = g_SurfaceVtbl;
    s->serial = ++g_surface_serial;
    s->width  = w;
    s->height = h;
    s->bpp    = bpp;
    s->pitch  = (int32_t)(((w * (bpp / 8)) + 3u) & ~3u);
    s->caps   = caps | DDSCAPS_SYSTEMMEMORY | DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM;
    if (bpp == 8) {
        FillPal8PixelFormat(&s->ddpf);
    } else {
        FillRGB565PixelFormat(&s->ddpf);
    }
    s->bufSize = (size_t)s->pitch * (size_t)h;
    if (s->bufSize == 0) s->bufSize = 64;
    if (s->bufSize <= 1024 * 1024 * 2) {
        s->pixels = (uint8_t *)calloc(1, s->bufSize);
    }
    if (!s->pixels) {
        s->pixels = g_shared_pixels;
    }
    return s;
}

static HRESULT __stdcall NullSurf_QueryInterface(NullSurface *self, const GUID *riid, void **ppvObj)
{
    if (!ppvObj) return E_POINTER;
    if (riid) {
        uint32_t d1 = riid->Data1;
        // IID_IDirect3DTexture (2CDCD9E0-25A0-11CF-A31A-00AA00B93356)
        if (d1 == 0x2CDCD9E0u) {
            *ppvObj = &g_NullD3DTexture1;
            return 0;
        }
        // IID_IDirect3DTexture2 (93281502-8CF8-11D0-89AB-00A0C9054129)
        if (d1 == 0x93281502u) {
            *ppvObj = &g_NullD3DTexture2;
            return 0;
        }
        // IID_IDirect3DDevice (64108800-957D-11D0-89AB-00A0C9054129)
        if (d1 == 0x64108800u) {
            *ppvObj = &g_NullD3DDevice1;
            return 0;
        }
    }
    *ppvObj = self;
    return 0;
}

static HRESULT __stdcall NullSurf_AddAttachedSurface(NullSurface *self, NullSurface *attached)
{
    if (self && attached && self->attached == NULL) {
        self->attached = attached;
    }
    return 0;
}

static HRESULT __stdcall NullSurf_GetAttachedSurface(
    NullSurface *self, LPDDSCAPS lpCaps, NullSurface **lplpAttached)
{
    (void)lpCaps;
    if (!lplpAttached) return E_POINTER;
    if (self->attached == NULL) {
        self->attached = CreateNullSurface(
            self->width, self->height, self->bpp, DDSCAPS_BACKBUFFER | DDSCAPS_3DDEVICE);
    }
    *lplpAttached = self->attached;
    return 0;
}

static HRESULT __stdcall NullSurf_GetCaps(NullSurface *self, LPDDSCAPS lpCaps)
{
    if (lpCaps) {
        lpCaps->dwCaps = self ? self->caps : DDSCAPS_SYSTEMMEMORY;
    }
    return 0;
}

static HRESULT __stdcall NullSurf_GetClipper(NullSurface *self, void **lplpClipper)
{
    (void)self;
    if (lplpClipper) *lplpClipper = &g_NullClipper;
    return 0;
}

static HRESULT __stdcall NullSurf_GetColorKey(NullSurface *self, DWORD dwFlags, LPDDCOLORKEY lpCK)
{
    (void)self; (void)dwFlags;
    if (lpCK) {
        lpCK->dwColorSpaceLowValue  = 0;
        lpCK->dwColorSpaceHighValue = 0;
    }
    return 0;
}

static HRESULT __stdcall NullSurf_GetDC(NullSurface *self, HDC *lphDC)
{
    (void)self;
    if (!lphDC) return E_POINTER;
    *lphDC = GetOrCreateMemoryDC();
    return 0;
}

static HRESULT __stdcall NullSurf_ReleaseDC(NullSurface *self, HDC hDC)
{
    (void)self; (void)hDC;
    return 0;
}

static HRESULT __stdcall NullSurf_GetPalette(NullSurface *self, void **lplpPalette)
{
    (void)self;
    if (lplpPalette) *lplpPalette = &g_NullPalette;
    return 0;
}

static HRESULT __stdcall NullSurf_GetPixelFormat(NullSurface *self, LPDDPIXELFORMAT lpPF)
{
    if (!lpPF) return E_POINTER;
    if (self) {
        *lpPF = self->ddpf;
    } else {
        FillRGB565PixelFormat(lpPF);
    }
    return 0;
}

static void FillSurfaceDescFromSurface(NullSurface *self, LPDDSURFACEDESC lpDesc)
{
    if (!lpDesc) return;
    memset(lpDesc, 0, sizeof(DDSURFACEDESC));
    lpDesc->dwSize  = sizeof(DDSURFACEDESC);
    lpDesc->dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH |
                      DDSD_PIXELFORMAT | DDSD_LPSURFACE;
    lpDesc->dwWidth         = self ? self->width  : g_headless_mode_w;
    lpDesc->dwHeight        = self ? self->height : g_headless_mode_h;
    lpDesc->lPitch          = self ? self->pitch  : (int32_t)(g_headless_mode_w * 2);
    lpDesc->lpSurface       = self ? (LPVOID)self->pixels : (LPVOID)g_shared_pixels;
    lpDesc->ddsCaps.dwCaps  = self ? self->caps   : DDSCAPS_SYSTEMMEMORY;
    if (self) {
        lpDesc->ddpfPixelFormat = self->ddpf;
    } else {
        FillRGB565PixelFormat(&lpDesc->ddpfPixelFormat);
    }
}

static HRESULT __stdcall NullSurf_GetSurfaceDesc(NullSurface *self, LPDDSURFACEDESC lpDesc)
{
    if (!lpDesc) return E_POINTER;
    FillSurfaceDescFromSurface(self, lpDesc);
    return 0;
}

static HRESULT __stdcall NullSurf_Lock(
    NullSurface *self, LPRECT lpDestRect, LPDDSURFACEDESC lpDesc, DWORD dwFlags, HANDLE hEvent)
{
    (void)lpDestRect; (void)dwFlags; (void)hEvent;
    if (!lpDesc) return E_POINTER;
    FillSurfaceDescFromSurface(self, lpDesc);
    return 0;
}

static HRESULT __stdcall NullSurf_GetDDInterface(NullSurface *self, void **lplpDD)
{
    (void)self;
    if (lplpDD) *lplpDD = &g_NullDDraw2;
    return 0;
}

static uint32_t SurfSerial(const void *s)
{
    if (s == NULL) return 0;
    const NullSurface *ns = (const NullSurface *)s;
    return ns->lpVtbl == g_SurfaceVtbl ? ns->serial : 0xfffffffeu;
}

// A blit or flip that reaches the primary presents a frame: hash the pixels that become visible.
static void AvPresentPixels(const NullSurface *src)
{
    if (src == NULL || src->lpVtbl != g_SurfaceVtbl || src->pixels == NULL) return;
    size_t n = src->bufSize;
    if (src->pixels == g_shared_pixels && n > sizeof g_shared_pixels) n = sizeof g_shared_pixels;
    AvR(src->pixels, (uint32_t)n);
    // Triage: STRAT_RE_TRACE_AV_DUMP=<line> writes every presented frame of that trace line as
    // strat_re_av_frame_NN.raw (game dir; header: width, height, pitch, bpp as 4 uint32, then pixels).
    static int s_dumpLine = -2;
    if (s_dumpLine == -2) {
        const char *e = getenv("STRAT_RE_TRACE_AV_DUMP");
        s_dumpLine = e ? atoi(e) : -1;
    }
    static int s_dumpNo = 0;
    if (s_dumpLine > 0 && (int)g_strat_trace_line == s_dumpLine && s_dumpNo < 64) {
        char name[48];
        snprintf(name, sizeof name, "strat_re_av_frame_%02d.raw", s_dumpNo++);   // every present of the line
        FILE *f = fopen(name, "wb");
        if (f != NULL) {
            uint32_t hdr[4] = { src->width, src->height, (uint32_t)src->pitch, src->bpp };
            fwrite(hdr, sizeof hdr, 1, f);
            fwrite(src->pixels, 1, n, f);
            fclose(f);
        }
    }
}

static HRESULT __stdcall NullSurf_Blt(NullSurface *self, LPRECT lpDestRect, NullSurface *src,
                                      LPRECT lpSrcRect, DWORD dwFlags, LPDDBLTFX lpFx)
{
    if (g_strat_trace_av) {
        g_strat_render_calls++;
        AvR32(0x426c7400u);                       // 'Blt'
        AvR32(SurfSerial(self)); AvRect(lpDestRect);
        AvR32(SurfSerial(src));  AvRect(lpSrcRect);
        AvR32(dwFlags);
        if ((dwFlags & DDBLT_COLORFILL) && lpFx != NULL) AvR32(lpFx->dwFillColor);
        if (self != NULL && (self->caps & DDSCAPS_PRIMARYSURFACE)) AvPresentPixels(src);
        AV_DETAIL("Blt dst=%u src=%u flags=%08lx d=%ld,%ld,%ld,%ld s=%ld,%ld,%ld,%ld rh=%08x", SurfSerial(self), SurfSerial(src), dwFlags, lpDestRect ? lpDestRect->left : -9, lpDestRect ? lpDestRect->top : -9, lpDestRect ? lpDestRect->right : -9, lpDestRect ? lpDestRect->bottom : -9, lpSrcRect ? lpSrcRect->left : -9, lpSrcRect ? lpSrcRect->top : -9, lpSrcRect ? lpSrcRect->right : -9, lpSrcRect ? lpSrcRect->bottom : -9, g_strat_render_hash);
    }
    return 0;
}

static HRESULT __stdcall NullSurf_BltFast(NullSurface *self, DWORD x, DWORD y, NullSurface *src,
                                          LPRECT lpSrcRect, DWORD dwTrans)
{
    if (g_strat_trace_av) {
        g_strat_render_calls++;
        AvR32(0x42466100u);                       // 'BFa'
        AvR32(SurfSerial(self)); AvR32(x); AvR32(y);
        AvR32(SurfSerial(src));  AvRect(lpSrcRect);
        AvR32(dwTrans);
        if (self != NULL && (self->caps & DDSCAPS_PRIMARYSURFACE)) AvPresentPixels(src);
        AV_DETAIL("BltFast dst=%u x=%lu y=%lu src=%u rh=%08x", SurfSerial(self), x, y, SurfSerial(src), g_strat_render_hash);
    }
    return 0;
}

static HRESULT __stdcall NullSurf_Flip(NullSurface *self, NullSurface *target, DWORD dwFlags)
{
    if (g_strat_trace_av) {
        g_strat_render_calls++;
        AvR32(0x466c6970u);                       // 'Flip'
        AvR32(SurfSerial(self)); AvR32(SurfSerial(target)); AvR32(dwFlags);
        AvPresentPixels(target != NULL ? target : (self != NULL ? self->attached : NULL));
        AV_DETAIL("Flip surf=%u rh=%08x", SurfSerial(self), g_strat_render_hash);
    }
    return 0;
}

void *g_SurfaceVtbl[40] = {
    (void *)&NullSurf_QueryInterface,     // +0x00 (0)  QueryInterface
    (void *)&Com_AddRef,                  // +0x04 (1)  AddRef
    (void *)&Com_Release,                 // +0x08 (2)  Release
    (void *)&NullSurf_AddAttachedSurface, // +0x0c (3)  AddAttachedSurface
    (void *)&Com_Noop1,                   // +0x10 (4)  AddOverlayDirtyRect
    (void *)&NullSurf_Blt,                // +0x14 (5)  Blt (step 4: hashed)
    (void *)&Com_Noop3,                   // +0x18 (6)  BltBatch
    (void *)&NullSurf_BltFast,            // +0x1c (7)  BltFast (step 4: hashed)
    (void *)&Com_Noop2,                   // +0x20 (8)  DeleteAttachedSurface
    (void *)&Com_Noop2,                   // +0x24 (9)  EnumAttachedSurfaces
    (void *)&Com_Noop3,                   // +0x28 (10) EnumOverlayZOrders
    (void *)&NullSurf_Flip,               // +0x2c (11) Flip (step 4: hashed)
    (void *)&NullSurf_GetAttachedSurface, // +0x30 (12) GetAttachedSurface
    (void *)&Com_Noop1,                   // +0x34 (13) GetBltStatus
    (void *)&NullSurf_GetCaps,            // +0x38 (14) GetCaps
    (void *)&NullSurf_GetClipper,         // +0x3c (15) GetClipper
    (void *)&NullSurf_GetColorKey,        // +0x40 (16) GetColorKey
    (void *)&NullSurf_GetDC,              // +0x44 (17) GetDC
    (void *)&Com_Noop1,                   // +0x48 (18) GetFlipStatus
    (void *)&Com_Noop2,                   // +0x4c (19) GetOverlayPosition
    (void *)&NullSurf_GetPalette,         // +0x50 (20) GetPalette
    (void *)&NullSurf_GetPixelFormat,     // +0x54 (21) GetPixelFormat
    (void *)&NullSurf_GetSurfaceDesc,     // +0x58 (22) GetSurfaceDesc
    (void *)&Com_Noop2,                   // +0x5c (23) Initialize
    (void *)&Com_Noop0,                   // +0x60 (24) IsLost
    (void *)&NullSurf_Lock,               // +0x64 (25) Lock
    (void *)&NullSurf_ReleaseDC,          // +0x68 (26) ReleaseDC
    (void *)&Com_Noop0,                   // +0x6c (27) Restore
    (void *)&Com_Noop1,                   // +0x70 (28) SetClipper
    (void *)&Com_Noop2,                   // +0x74 (29) SetColorKey
    (void *)&Com_Noop2,                   // +0x78 (30) SetOverlayPosition
    (void *)&Com_Noop1,                   // +0x7c (31) SetPalette
    (void *)&Com_Noop1,                   // +0x80 (32) Unlock
    (void *)&Com_Noop5,                   // +0x84 (33) UpdateOverlay
    (void *)&Com_Noop1,                   // +0x88 (34) UpdateOverlayDisplay
    (void *)&Com_Noop2,                   // +0x8c (35) UpdateOverlayZOrder
    (void *)&NullSurf_GetDDInterface,     // +0x90 (36) GetDDInterface
    (void *)&Com_Noop1,                   // +0x94 (37) PageLock
    (void *)&Com_Noop1,                   // +0x98 (38) PageUnlock
    (void *)&Com_Noop2                    // +0x9c (39) SetSurfaceDesc
};

// ============================================================================
// Null IDirectDraw (v1) & IDirectDraw2 (v2) (24 slots)
// ============================================================================
static HRESULT __stdcall NullDDraw_QueryInterface(void *self, const GUID *riid, void **ppvObj)
{
    (void)self;
    if (!ppvObj) return E_POINTER;
    if (riid) {
        uint32_t d1 = riid->Data1;
        // IID_IDirect3D (3BBA0080-2421-11CF-A31A-00AA00B93356)
        if (d1 == 0x3BBA0080u) {
            *ppvObj = &g_NullD3D1;
            return 0;
        }
        // IID_IDirect3D2 (6AAE1EC1-662A-11D0-889D-00AA00BBB76A)
        if (d1 == 0x6AAE1EC1u) {
            *ppvObj = &g_NullD3D2;
            return 0;
        }
        // IID_IDirectDraw2 (B3A6F3E0-2B43-11CF-A2DE-00AA00B93356)
        if (d1 == 0xB3A6F3E0u) {
            *ppvObj = &g_NullDDraw2;
            return 0;
        }
    }
    *ppvObj = &g_NullDDraw2;
    return 0;
}

static HRESULT __stdcall NullDDraw_CreateClipper(
    void *self, DWORD dwFlags, void **lplpClipper, IUnknown *pUnkOuter)
{
    (void)self; (void)dwFlags; (void)pUnkOuter;
    if (!lplpClipper) return E_POINTER;
    *lplpClipper = &g_NullClipper;
    return 0;
}

static HRESULT __stdcall NullDDraw_CreatePalette(
    void *self, DWORD dwFlags, LPPALETTEENTRY lpColorArray, void **lplpPalette, IUnknown *pUnkOuter)
{
    (void)self; (void)dwFlags; (void)pUnkOuter;
    if (!lplpPalette) return E_POINTER;
    if (lpColorArray) {
        memcpy(g_palette_entries, lpColorArray, 256 * sizeof(PALETTEENTRY));
    }
    *lplpPalette = &g_NullPalette;
    return 0;
}

static HRESULT __stdcall NullDDraw_CreateSurface(
    void *self, LPDDSURFACEDESC lpDesc, NullSurface **lplpSurface, IUnknown *pUnkOuter)
{
    (void)self; (void)pUnkOuter;
    if (!lplpSurface) return E_POINTER;
    uint32_t w    = g_headless_mode_w;
    uint32_t h    = g_headless_mode_h;
    uint32_t bpp  = g_headless_mode_bpp;
    uint32_t caps = DDSCAPS_SYSTEMMEMORY;
    if (lpDesc) {
        if ((lpDesc->dwFlags & (DDSD_WIDTH | DDSD_HEIGHT)) == (DDSD_WIDTH | DDSD_HEIGHT)) {
            if (lpDesc->dwWidth > 0)  w = lpDesc->dwWidth;
            if (lpDesc->dwHeight > 0) h = lpDesc->dwHeight;
        }
        if ((lpDesc->dwFlags & DDSD_PIXELFORMAT) && lpDesc->ddpfPixelFormat.dwRGBBitCount != 0) {
            bpp = lpDesc->ddpfPixelFormat.dwRGBBitCount;
        }
        caps = lpDesc->ddsCaps.dwCaps;
    }
    NullSurface *surf = CreateNullSurface(w, h, bpp, caps);
    if ((caps & DDSCAPS_FLIP) || (caps & DDSCAPS_PRIMARYSURFACE)) {
        surf->attached = CreateNullSurface(w, h, bpp, DDSCAPS_BACKBUFFER | DDSCAPS_3DDEVICE);
    }
    *lplpSurface = surf;
    return 0;
}

static HRESULT __stdcall NullDDraw_DuplicateSurface(
    void *self, NullSurface *lpSrc, NullSurface **lplpDup)
{
    (void)self;
    if (!lplpDup) return E_POINTER;
    *lplpDup = lpSrc ? CreateNullSurface(lpSrc->width, lpSrc->height, lpSrc->bpp, lpSrc->caps)
                     : CreateNullSurface(g_headless_mode_w, g_headless_mode_h, 16, 0);
    return 0;
}

static HRESULT __stdcall NullDDraw_EnumDisplayModes(
    void *self, DWORD dwFlags, LPDDSURFACEDESC lpFilter, LPVOID lpContext,
    LPDDENUMMODESCALLBACK lpCallback)
{
    (void)self; (void)dwFlags; (void)lpFilter;
    if (!lpCallback) return 0;
    static const struct { uint32_t w, h, bpp; } kModes[] = {
        { 640,  480, 16 },
        { 640,  480,  8 },
        { 800,  600, 16 },
        { 800,  600,  8 },
        { 1024, 768, 16 },
        { 1024, 768,  8 }
    };
    for (size_t i = 0; i < sizeof(kModes) / sizeof(kModes[0]); ++i) {
        DDSURFACEDESC ddsd;
        memset(&ddsd, 0, sizeof(ddsd));
        ddsd.dwSize   = sizeof(DDSURFACEDESC);
        ddsd.dwFlags  = DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT;
        ddsd.dwWidth  = kModes[i].w;
        ddsd.dwHeight = kModes[i].h;
        ddsd.lPitch   = (int32_t)(kModes[i].w * (kModes[i].bpp / 8));
        if (kModes[i].bpp == 8) {
            FillPal8PixelFormat(&ddsd.ddpfPixelFormat);
        } else {
            FillRGB565PixelFormat(&ddsd.ddpfPixelFormat);
        }
        if (lpCallback(&ddsd, lpContext) == DDENUMRET_CANCEL) {
            break;
        }
    }
    return 0;
}

static void FillDDrawCaps(void *pCapsBuf)
{
    if (!pCapsBuf) return;
    uint32_t *d = (uint32_t *)pCapsBuf;
    uint32_t sz = d[0];
    if (sz < 0x70 || sz > 0x200) sz = 0x16c;
    memset(pCapsBuf, 0, sz);
    d[0]         = sz;
    d[0x04 / 4]  = 0x05400041u; // dwCaps: DDCAPS_3D | DDCAPS_BLT | DDCAPS_BLTCOLORFILL | DDCAPS_COLORKEY
    d[0x0c / 4]  = 0x00000200u; // dwCKeyCaps: DDCKEYCAPS_SRCBLT
    d[0x10 / 4]  = 0x00022AD0u; // dwFXCaps
    d[0x3c / 4]  = 64u * 1024u * 1024u; // dwVidMemTotal
    d[0x40 / 4]  = 64u * 1024u * 1024u; // dwVidMemFree
    d[0x68 / 4]  = 0x3040587Eu; // ddsCaps.dwCaps: TEXTURE | MIPMAP | ZBUFFER | VIDEOMEMORY | OFFSCREENPLAIN
}

static HRESULT __stdcall NullDDraw_GetCaps(void *self, void *lpDriverCaps, void *lpHELCaps)
{
    (void)self;
    FillDDrawCaps(lpDriverCaps);
    FillDDrawCaps(lpHELCaps);
    return 0;
}

static HRESULT __stdcall NullDDraw_GetDisplayMode(void *self, LPDDSURFACEDESC lpDesc)
{
    (void)self;
    if (!lpDesc) return E_POINTER;
    memset(lpDesc, 0, sizeof(DDSURFACEDESC));
    lpDesc->dwSize   = sizeof(DDSURFACEDESC);
    lpDesc->dwFlags  = DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT;
    lpDesc->dwWidth  = g_headless_mode_w;
    lpDesc->dwHeight = g_headless_mode_h;
    lpDesc->lPitch   = (int32_t)(g_headless_mode_w * (g_headless_mode_bpp / 8));
    if (g_headless_mode_bpp == 8) {
        FillPal8PixelFormat(&lpDesc->ddpfPixelFormat);
    } else {
        FillRGB565PixelFormat(&lpDesc->ddpfPixelFormat);
    }
    return 0;
}

static HRESULT __stdcall NullDDraw_GetVerticalBlankStatus(void *self, LPBOOL lpbIsInVB)
{
    (void)self;
    if (lpbIsInVB) *lpbIsInVB = TRUE;
    return 0;
}

static HRESULT __stdcall NullDDraw1_SetDisplayMode(
    void *self, DWORD dwWidth, DWORD dwHeight, DWORD dwBPP)
{
    (void)self;
    if (dwWidth > 0)  g_headless_mode_w   = dwWidth;
    if (dwHeight > 0) g_headless_mode_h   = dwHeight;
    if (dwBPP > 0)    g_headless_mode_bpp = dwBPP;
    return 0;
}

static HRESULT __stdcall NullDDraw2_SetDisplayMode(
    void *self, DWORD dwWidth, DWORD dwHeight, DWORD dwBPP, DWORD dwRefreshRate, DWORD dwFlags)
{
    (void)self; (void)dwRefreshRate; (void)dwFlags;
    if (dwWidth > 0)  g_headless_mode_w   = dwWidth;
    if (dwHeight > 0) g_headless_mode_h   = dwHeight;
    if (dwBPP > 0)    g_headless_mode_bpp = dwBPP;
    return 0;
}

static HRESULT __stdcall NullDDraw2_GetAvailableVidMem(
    void *self, LPDDSCAPS lpCaps, LPDWORD lpdwTotal, LPDWORD lpdwFree)
{
    (void)self; (void)lpCaps;
    if (lpdwTotal) *lpdwTotal = 64u * 1024u * 1024u;
    if (lpdwFree)  *lpdwFree  = 64u * 1024u * 1024u;
    return 0;
}

static void *g_DDraw1Vtbl[23] = {
    (void *)&NullDDraw_QueryInterface,         // +0x00 (0)  QueryInterface
    (void *)&Com_AddRef,                       // +0x04 (1)  AddRef
    (void *)&Com_Release,                      // +0x08 (2)  Release
    (void *)&Com_Noop0,                        // +0x0c (3)  Compact
    (void *)&NullDDraw_CreateClipper,          // +0x10 (4)  CreateClipper
    (void *)&NullDDraw_CreatePalette,          // +0x14 (5)  CreatePalette
    (void *)&NullDDraw_CreateSurface,          // +0x18 (6)  CreateSurface
    (void *)&NullDDraw_DuplicateSurface,       // +0x1c (7)  DuplicateSurface
    (void *)&NullDDraw_EnumDisplayModes,       // +0x20 (8)  EnumDisplayModes
    (void *)&Com_Noop4,                        // +0x24 (9)  EnumSurfaces
    (void *)&Com_Noop0,                        // +0x28 (10) FlipToGDISurface
    (void *)&NullDDraw_GetCaps,                // +0x2c (11) GetCaps
    (void *)&NullDDraw_GetDisplayMode,         // +0x30 (12) GetDisplayMode
    (void *)&Com_Noop2,                        // +0x34 (13) GetFourCCCodes
    (void *)&Com_Noop1,                        // +0x38 (14) GetGDISurface
    (void *)&Com_Noop1,                        // +0x3c (15) GetMonitorFrequency
    (void *)&Com_Noop1,                        // +0x40 (16) GetScanLine
    (void *)&NullDDraw_GetVerticalBlankStatus, // +0x44 (17) GetVerticalBlankStatus
    (void *)&Com_Noop1,                        // +0x48 (18) Initialize
    (void *)&Com_Noop0,                        // +0x4c (19) RestoreDisplayMode
    (void *)&Com_Noop2,                        // +0x50 (20) SetCooperativeLevel
    (void *)&NullDDraw1_SetDisplayMode,        // +0x54 (21) SetDisplayMode (3 args)
    (void *)&Com_Noop2                         // +0x58 (22) WaitForVerticalBlank
};
NullComObj g_NullDDraw1 = { g_DDraw1Vtbl };

static void *g_DDraw2Vtbl[24] = {
    (void *)&NullDDraw_QueryInterface,         // +0x00 (0)  QueryInterface
    (void *)&Com_AddRef,                       // +0x04 (1)  AddRef
    (void *)&Com_Release,                      // +0x08 (2)  Release
    (void *)&Com_Noop0,                        // +0x0c (3)  Compact
    (void *)&NullDDraw_CreateClipper,          // +0x10 (4)  CreateClipper
    (void *)&NullDDraw_CreatePalette,          // +0x14 (5)  CreatePalette
    (void *)&NullDDraw_CreateSurface,          // +0x18 (6)  CreateSurface
    (void *)&NullDDraw_DuplicateSurface,       // +0x1c (7)  DuplicateSurface
    (void *)&NullDDraw_EnumDisplayModes,       // +0x20 (8)  EnumDisplayModes
    (void *)&Com_Noop4,                        // +0x24 (9)  EnumSurfaces
    (void *)&Com_Noop0,                        // +0x28 (10) FlipToGDISurface
    (void *)&NullDDraw_GetCaps,                // +0x2c (11) GetCaps
    (void *)&NullDDraw_GetDisplayMode,         // +0x30 (12) GetDisplayMode
    (void *)&Com_Noop2,                        // +0x34 (13) GetFourCCCodes
    (void *)&Com_Noop1,                        // +0x38 (14) GetGDISurface
    (void *)&Com_Noop1,                        // +0x3c (15) GetMonitorFrequency
    (void *)&Com_Noop1,                        // +0x40 (16) GetScanLine
    (void *)&NullDDraw_GetVerticalBlankStatus, // +0x44 (17) GetVerticalBlankStatus
    (void *)&Com_Noop1,                        // +0x48 (18) Initialize
    (void *)&Com_Noop0,                        // +0x4c (19) RestoreDisplayMode
    (void *)&Com_Noop2,                        // +0x50 (20) SetCooperativeLevel
    (void *)&NullDDraw2_SetDisplayMode,        // +0x54 (21) SetDisplayMode (5 args)
    (void *)&Com_Noop2,                        // +0x58 (22) WaitForVerticalBlank
    (void *)&NullDDraw2_GetAvailableVidMem     // +0x5c (23) GetAvailableVidMem
};
NullComObj g_NullDDraw2 = { g_DDraw2Vtbl };

// ============================================================================
// Null IDirect3DLight, IDirect3DMaterial (v1/v2), IDirect3DViewport (v1/v2)
// ============================================================================
static void *g_D3DLightVtbl[6] = {
    (void *)&Com_QI_Self, // +0x00 QueryInterface
    (void *)&Com_AddRef,  // +0x04 AddRef
    (void *)&Com_Release, // +0x08 Release
    (void *)&Com_Noop1,   // +0x0c Initialize
    (void *)&Com_Noop1,   // +0x10 SetLight
    (void *)&Com_Noop1    // +0x14 GetLight
};
NullComObj g_NullD3DLight = { g_D3DLightVtbl };

struct NullMaterial {
    void   **lpVtbl;
    uint32_t handle;
    uint8_t  matData[0x50];
};

static uint32_t g_next_mat_handle = 1;

static HRESULT __stdcall NullMaterial_SetMaterial(NullMaterial *self, const void *lpMat)
{
    if (self && lpMat) {
        memcpy(self->matData, lpMat, 0x50);
    }
    return 0;
}

static HRESULT __stdcall NullMaterial_GetMaterial(NullMaterial *self, void *lpMat)
{
    if (lpMat) {
        if (self) {
            memcpy(lpMat, self->matData, 0x50);
        } else {
            memset(lpMat, 0, 0x50);
            *(uint32_t *)lpMat = 0x50;
            float *f = (float *)lpMat;
            f[1] = 1.0f; f[2] = 1.0f; f[3] = 1.0f; f[4] = 1.0f;
        }
    }
    return 0;
}

static HRESULT __stdcall NullMaterial_GetHandle(NullMaterial *self, void *lpDevice, uint32_t *lphMat)
{
    (void)lpDevice;
    if (lphMat) *lphMat = self ? self->handle : 1u;
    return 0;
}

static void *g_D3DMaterial1Vtbl[9] = {
    (void *)&Com_QI_Self,              // +0x00 QueryInterface
    (void *)&Com_AddRef,               // +0x04 AddRef
    (void *)&Com_Release,              // +0x08 Release
    (void *)&Com_Noop1,                // +0x0c Initialize
    (void *)&NullMaterial_SetMaterial, // +0x10 SetMaterial
    (void *)&NullMaterial_GetMaterial, // +0x14 GetMaterial
    (void *)&NullMaterial_GetHandle,   // +0x18 GetHandle
    (void *)&Com_Noop0,                // +0x1c Reserve
    (void *)&Com_Noop0                 // +0x20 Unreserve
};

static void *g_D3DMaterial2Vtbl[6] = {
    (void *)&Com_QI_Self,              // +0x00 QueryInterface
    (void *)&Com_AddRef,               // +0x04 AddRef
    (void *)&Com_Release,              // +0x08 Release
    (void *)&NullMaterial_SetMaterial, // +0x0c SetMaterial
    (void *)&NullMaterial_GetMaterial, // +0x10 GetMaterial
    (void *)&NullMaterial_GetHandle    // +0x14 GetHandle
};

static NullMaterial *CreateNullMaterial(void **vtbl)
{
    NullMaterial *m = (NullMaterial *)calloc(1, sizeof(NullMaterial));
    m->lpVtbl = vtbl;
    m->handle = g_next_mat_handle++;
    *(uint32_t *)m->matData = 0x50;
    float *f = (float *)m->matData;
    f[1] = 1.0f; f[2] = 1.0f; f[3] = 1.0f; f[4] = 1.0f;
    return m;
}

struct RawD3DViewport2 {
    uint32_t dwSize;
    uint32_t dwX;
    uint32_t dwY;
    uint32_t dwWidth;
    uint32_t dwHeight;
    float    dvClipX;
    float    dvClipY;
    float    dvClipWidth;
    float    dvClipHeight;
    float    dvMinZ;
    float    dvMaxZ;
};

static RawD3DViewport2 g_saved_vp2 = {
    0x2c, 0, 0, 640, 480, -1.0f, 0.75f, 2.0f, 1.5f, 0.0f, 1.0f
};

static HRESULT __stdcall NullViewport_GetViewport2(void *self, RawD3DViewport2 *lpData)
{
    (void)self;
    if (lpData) {
        *lpData = g_saved_vp2;
    }
    return 0;
}

static HRESULT __stdcall NullViewport_SetViewport2(void *self, const RawD3DViewport2 *lpData)
{
    (void)self;
    if (lpData) {
        g_saved_vp2 = *lpData;
    }
    return 0;
}

static void *g_D3DViewportVtbl[21] = {
    (void *)&Com_QI_Self,               // +0x00 (0)  QueryInterface
    (void *)&Com_AddRef,                // +0x04 (1)  AddRef
    (void *)&Com_Release,               // +0x08 (2)  Release
    (void *)&Com_Noop1,                 // +0x0c (3)  Initialize
    (void *)&NullViewport_GetViewport2, // +0x10 (4)  GetViewport
    (void *)&NullViewport_SetViewport2, // +0x14 (5)  SetViewport
    (void *)&Com_Noop4,                 // +0x18 (6)  TransformVertices
    (void *)&Com_Noop2,                 // +0x1c (7)  LightElements
    (void *)&Com_Noop1,                 // +0x20 (8)  SetBackground
    (void *)&Com_Noop2,                 // +0x24 (9)  GetBackground
    (void *)&Com_Noop1,                 // +0x28 (10) SetBackgroundDepth
    (void *)&Com_Noop2,                 // +0x2c (11) GetBackgroundDepth
    (void *)&Com_Noop3,                 // +0x30 (12) Clear
    (void *)&Com_Noop1,                 // +0x34 (13) AddLight
    (void *)&Com_Noop1,                 // +0x38 (14) DeleteLight
    (void *)&Com_Noop3,                 // +0x3c (15) NextLight
    (void *)&NullViewport_GetViewport2, // +0x40 (16) GetViewport2
    (void *)&NullViewport_SetViewport2, // +0x44 (17) SetViewport2
    (void *)&Com_Noop1,                 // +0x48 (18) SetBackgroundDepth2
    (void *)&Com_Noop2,                 // +0x4c (19) GetBackgroundDepth2
    (void *)&Com_Noop6                  // +0x50 (20) Clear2
};
NullComObj g_NullD3DViewport = { g_D3DViewportVtbl };

// ============================================================================
// Null IDirect3DExecuteBuffer (10 slots)
// ============================================================================
struct RawD3DExecuteBufferDesc {
    uint32_t dwSize;
    uint32_t dwFlags;
    uint32_t dwCaps;
    uint32_t dwBufferSize;
    void    *lpData;
};

struct RawD3DExecuteData {
    uint32_t dwSize;
    uint32_t dwVertexOffset;
    uint32_t dwVertexCount;
    uint32_t dwInstructionOffset;
    uint32_t dwInstructionLength;
    uint32_t dwHVertexOffset;
    uint32_t dsStatus_dwFlags;
    uint32_t dsStatus_dwStatus;
    int32_t  dsStatus_drExtent_x1;
    int32_t  dsStatus_drExtent_y1;
    int32_t  dsStatus_drExtent_x2;
    int32_t  dsStatus_drExtent_y2;
};

struct NullExecuteBuffer {
    void             **lpVtbl;
    uint32_t           bufSize;
    uint8_t           *data;
    RawD3DExecuteData  execData;
};

static uint8_t g_shared_exec_data[256 * 1024];

static HRESULT __stdcall NullExecBuf_Lock(NullExecuteBuffer *self, RawD3DExecuteBufferDesc *lpDesc)
{
    if (!lpDesc) return E_POINTER;
    lpDesc->dwSize       = sizeof(RawD3DExecuteBufferDesc);
    lpDesc->dwFlags      = 3; // D3DDEB_BUFSIZE | D3DDEB_LPDATA
    lpDesc->dwCaps       = 1; // D3DDEBCAPS_SYSTEMMEMORY
    lpDesc->dwBufferSize = self ? self->bufSize : sizeof(g_shared_exec_data);
    lpDesc->lpData       = (self && self->data) ? self->data : g_shared_exec_data;
    return 0;
}

static HRESULT __stdcall NullExecBuf_SetExecuteData(
    NullExecuteBuffer *self, const RawD3DExecuteData *lpData)
{
    if (self && lpData) {
        self->execData = *lpData;
    }
    return 0;
}

static HRESULT __stdcall NullExecBuf_GetExecuteData(
    NullExecuteBuffer *self, RawD3DExecuteData *lpData)
{
    if (self && lpData) {
        *lpData = self->execData;
    }
    return 0;
}

// Step 4: hash a byte range of an execute buffer, clamped to the buffer.
static void AvExecRange(const NullExecuteBuffer *eb, uint32_t off, uint32_t len)
{
    const uint8_t *base = (eb->data != NULL) ? eb->data : g_shared_exec_data;
    uint32_t size = (eb->data != NULL) ? eb->bufSize : (uint32_t)sizeof(g_shared_exec_data);
    if (off >= size) { AvR32(0xfffffffdu); return; }
    if (len > size - off) len = size - off;
    AvR(base + off, len);
}

// IDirect3DDevice::Execute(this, execBuf, viewport, flags): the 3D draw call of the D3D 3 path.
// Hashes the vertex block (32-byte D3D[TL|L]VERTEX) and the instruction stream as set by
// SetExecuteData - every triangle, state change and matrix load the game submits.
static HRESULT __stdcall NullD3DDev_Execute(void *self, NullExecuteBuffer *eb, void *viewport, DWORD flags)
{
    (void)self; (void)viewport;
    if (g_strat_trace_av) {
        g_strat_render_calls++;
        AvR32(0x45786563u);                       // 'Exec'
        AvR32(flags);
        if (eb != NULL) {
            const RawD3DExecuteData *d = &eb->execData;
            AvR32(d->dwVertexCount); AvR32(d->dwInstructionLength);
            AvExecRange(eb, d->dwVertexOffset, d->dwVertexCount * 32u);
            AvExecRange(eb, d->dwInstructionOffset, d->dwInstructionLength);
            if (AvDetailOn()) {
                uint32_t hv = 2166136261u, hi = 2166136261u;
                const uint8_t *base = eb->data ? eb->data : g_shared_exec_data;
                uint32_t size = eb->data ? eb->bufSize : (uint32_t)sizeof(g_shared_exec_data);
                if (d->dwVertexOffset < size) Strat_AvMix(&hv, base + d->dwVertexOffset, (d->dwVertexCount * 32u <= size - d->dwVertexOffset) ? d->dwVertexCount * 32u : size - d->dwVertexOffset);
                if (d->dwInstructionOffset < size) Strat_AvMix(&hi, base + d->dwInstructionOffset, (d->dwInstructionLength <= size - d->dwInstructionOffset) ? d->dwInstructionLength : size - d->dwInstructionOffset);
                AvDetail(__builtin_return_address(0), "Exec vc=%lu il=%lu vh=%08x ih=%08x rh=%08x", (unsigned long)d->dwVertexCount, (unsigned long)d->dwInstructionLength, hv, hi, g_strat_render_hash);
                // 139d-fix-3 triage: small vertex blocks (shadows, quads) are printed word by
                // word, so a one-ulp difference shows which vertex and which field.
                if (d->dwVertexCount <= 16 && d->dwVertexOffset < size
                    && d->dwVertexCount * 32u <= size - d->dwVertexOffset) {
                    const uint32_t *w = (const uint32_t *)(base + d->dwVertexOffset);
                    for (uint32_t k = 0; k < d->dwVertexCount; k++, w += 8)
                        AvDetail(__builtin_return_address(0), "  v%lu %08x %08x %08x %08x %08x %08x %08x %08x",
                                 (unsigned long)k, w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
                }
            }
        }
    }
    return 0;
}

static void *g_D3DExecBufVtbl[10] = {
    (void *)&Com_QI_Self,                // +0x00 QueryInterface
    (void *)&Com_AddRef,                 // +0x04 AddRef
    (void *)&Com_Release,                // +0x08 Release
    (void *)&Com_Noop2,                  // +0x0c Initialize
    (void *)&NullExecBuf_Lock,           // +0x10 Lock
    (void *)&Com_Noop0,                  // +0x14 Unlock
    (void *)&NullExecBuf_SetExecuteData, // +0x18 SetExecuteData
    (void *)&NullExecBuf_GetExecuteData, // +0x1c GetExecuteData
    (void *)&Com_Noop4,                  // +0x20 Validate
    (void *)&Com_Noop1                   // +0x24 Optimize
};

// ============================================================================
// Null IDirect3DDevice (v1) & IDirect3DDevice2 (v2)
// ============================================================================
static void FillD3DDeviceDesc(void *pDescBuf, int isHardware)
{
    if (!pDescBuf) return;
    uint32_t *d = (uint32_t *)pDescBuf;
    memset(pDescBuf, 0, 0xCC);
    d[0x00 / 4] = 0xCC;        // dwSize
    d[0x04 / 4] = 0x000001FFu; // dwFlags
    d[0x08 / 4] = isHardware ? 2u : 2u; // dcmColorModel = D3DCOLOR_RGB (2)
    d[0x0c / 4] = 0x000019B1u; // dwDevCaps
    d[0x14 / 4] = 1u;          // bClipping
    // Line caps (+0x18..+0x50) and Tri caps (+0x54..+0x8c)
    d[0x54 / 4] = 0x38u;       // dpcTriCaps.dwSize
    d[0x58 / 4] = 0x00000033u; // dwTriMiscCaps
    d[0x5c / 4] = 0x000001BFu; // dwTriRasterCaps
    d[0x60 / 4] = 0x000000FFu; // dwTriZCmpCaps
    d[0x64 / 4] = 0x00001FFFu; // dwTriSrcBlendCaps
    d[0x68 / 4] = 0x00001FFFu; // dwTriDestBlendCaps
    d[0x6c / 4] = 0x000000FFu; // dwTriAlphaCmpCaps
    d[0x70 / 4] = 0x0008528Au; // dwTriShadeCaps (includes 0x4000 alpha flat blend)
    d[0x74 / 4] = 0x0000081Fu; // dwTriTextureCaps (bit 0 = perspective/textures)
    d[0x78 / 4] = 0x0000003Fu; // dwTriTextureFilterCaps
    d[0x7c / 4] = 0x000000CFu; // dwTriTextureBlendCaps
    d[0x80 / 4] = 0x00004000u; // extra shade/blend bits checked at +0x80/+0x8c
    d[0x8c / 4] = 0x000000CFu; // HAL+0x8c dwTriTextureBlendCaps in D3DAppDeviceDesc
    d[0x90 / 4] = 0x00000007u; // dwTriTextureAddressCaps
    d[0x98 / 4] = 0x00000400u; // dwDeviceRenderBitDepth (DDBD_16 = 0x400)
    d[0x9c / 4] = 0x00000400u; // dwDeviceZBufferBitDepth (DDBD_16 = 0x400)
    d[0xa0 / 4] = 0u;          // dwMaxBufferSize
    d[0xa4 / 4] = 65535u;      // dwMaxVertexCount
    d[0xa8 / 4] = 1u;          // dwMinTextureWidth
    d[0xac / 4] = 1u;          // dwMinTextureHeight
    d[0xb0 / 4] = 1024u;       // dwMaxTextureWidth
    d[0xb4 / 4] = 1024u;       // dwMaxTextureHeight
}

static HRESULT __stdcall NullD3DDev_QueryInterface(void *self, const GUID *riid, void **ppvObj)
{
    (void)self;
    if (!ppvObj) return E_POINTER;
    if (riid && riid->Data1 == 0x64108800u) { // IID_IDirect3DDevice (v1)
        *ppvObj = &g_NullD3DDevice1;
        return 0;
    }
    *ppvObj = &g_NullD3DDevice2;
    return 0;
}

static HRESULT __stdcall NullD3DDev_GetCaps(void *self, void *lpHWDesc, void *lpHELDesc)
{
    (void)self;
    FillD3DDeviceDesc(lpHWDesc, 1);
    FillD3DDeviceDesc(lpHELDesc, 0);
    return 0;
}

static HRESULT __stdcall NullD3DDev_CreateExecuteBuffer(
    void *self, RawD3DExecuteBufferDesc *lpDesc, NullExecuteBuffer **lplpBuf, IUnknown *pUnkOuter)
{
    (void)self; (void)pUnkOuter;
    if (!lplpBuf) return E_POINTER;
    NullExecuteBuffer *eb = (NullExecuteBuffer *)calloc(1, sizeof(NullExecuteBuffer));
    eb->lpVtbl  = g_D3DExecBufVtbl;
    eb->bufSize = (lpDesc && lpDesc->dwBufferSize > 0) ? lpDesc->dwBufferSize : 65536u;
    eb->data    = (uint8_t *)calloc(1, (size_t)eb->bufSize + 4096u);
    if (!eb->data) {
        eb->data = g_shared_exec_data;
    }
    if (lpDesc) {
        lpDesc->lpData = eb->data;
    }
    *lplpBuf = eb;
    return 0;
}

typedef HRESULT (__stdcall *PFN_D3DEnumTextureFormatsCallback)(LPDDSURFACEDESC, LPVOID);

static HRESULT __stdcall NullD3DDev_EnumTextureFormats(
    void *self, PFN_D3DEnumTextureFormatsCallback lpCallback, LPVOID lpArg)
{
    (void)self;
    if (!lpCallback) return 0;
    DDSURFACEDESC ddsd;
    // 1. 16-bit RGB565 texture format
    memset(&ddsd, 0, sizeof(ddsd));
    ddsd.dwSize          = sizeof(DDSURFACEDESC);
    ddsd.dwFlags         = DDSD_CAPS | DDSD_PIXELFORMAT;
    ddsd.ddsCaps.dwCaps  = DDSCAPS_TEXTURE;
    FillRGB565PixelFormat(&ddsd.ddpfPixelFormat);
    if (lpCallback(&ddsd, lpArg) == DDENUMRET_CANCEL) return 0;

    // 2. 8-bit palettized texture format
    memset(&ddsd, 0, sizeof(ddsd));
    ddsd.dwSize          = sizeof(DDSURFACEDESC);
    ddsd.dwFlags         = DDSD_CAPS | DDSD_PIXELFORMAT;
    ddsd.ddsCaps.dwCaps  = DDSCAPS_TEXTURE;
    FillPal8PixelFormat(&ddsd.ddpfPixelFormat);
    lpCallback(&ddsd, lpArg);
    return 0;
}

static uint32_t g_next_matrix_handle = 1;

static HRESULT __stdcall NullD3DDev_CreateMatrix(void *self, uint32_t *lphMat)
{
    (void)self;
    if (lphMat) *lphMat = g_next_matrix_handle++;
    return 0;
}

static HRESULT __stdcall NullD3DDev_GetDirect3D(void *self, void **lplpD3D)
{
    (void)self;
    if (lplpD3D) *lplpD3D = &g_NullD3D2;
    return 0;
}

static HRESULT __stdcall NullD3DDev2_GetCurrentViewport(void *self, void **lplpVp)
{
    (void)self;
    if (lplpVp) *lplpVp = &g_NullD3DViewport;
    return 0;
}

static void *g_D3DDevice1Vtbl[22] = {
    (void *)&NullD3DDev_QueryInterface,      // +0x00 (0)  QueryInterface
    (void *)&Com_AddRef,                     // +0x04 (1)  AddRef
    (void *)&Com_Release,                    // +0x08 (2)  Release
    (void *)&Com_Noop3,                      // +0x0c (3)  Initialize
    (void *)&NullD3DDev_GetCaps,             // +0x10 (4)  GetCaps
    (void *)&Com_Noop2,                      // +0x14 (5)  SwapTextureHandles
    (void *)&NullD3DDev_CreateExecuteBuffer, // +0x18 (6)  CreateExecuteBuffer
    (void *)&Com_Noop1,                      // +0x1c (7)  GetStats
    (void *)&NullD3DDev_Execute,             // +0x20 (8)  Execute (step 4: hashed)
    (void *)&Com_Noop1,                      // +0x24 (9)  AddViewport
    (void *)&Com_Noop1,                      // +0x28 (10) DeleteViewport
    (void *)&Com_Noop3,                      // +0x2c (11) NextViewport
    (void *)&Com_Noop4,                      // +0x30 (12) Pick
    (void *)&Com_Noop2,                      // +0x34 (13) GetPickRecords
    (void *)&NullD3DDev_EnumTextureFormats,  // +0x38 (14) EnumTextureFormats
    (void *)&NullD3DDev_CreateMatrix,        // +0x3c (15) CreateMatrix
    (void *)&Com_Noop2,                      // +0x40 (16) SetMatrix
    (void *)&Com_Noop2,                      // +0x44 (17) GetMatrix
    (void *)&Com_Noop1,                      // +0x48 (18) DeleteMatrix
    (void *)&Com_Noop0,                      // +0x4c (19) BeginScene
    (void *)&Com_Noop0,                      // +0x50 (20) EndScene
    (void *)&NullD3DDev_GetDirect3D          // +0x54 (21) GetDirect3D
};
NullComObj g_NullD3DDevice1 = { g_D3DDevice1Vtbl };

// IDirect3DDevice2 draw path (DrawPrimitive API). Every vertex type the game can pass is 32 bytes.
static HRESULT __stdcall NullD3DDev2_SetRenderState(void *self, DWORD state, DWORD value)
{
    (void)self;
    if (g_strat_trace_av) { g_strat_render_calls++; AvR32(0x52537400u); AvR32(state); AvR32(value); AV_DETAIL("SetRenderState %lu %08lx rh=%08x", state, value, g_strat_render_hash); }
    return 0;
}

static HRESULT __stdcall NullD3DDev2_SetTransform(void *self, DWORD type, const void *matrix)
{
    (void)self;
    if (g_strat_trace_av) {
        g_strat_render_calls++;
        AvR32(0x58666d00u); AvR32(type);
        if (matrix != NULL) AvR(matrix, 64); else AvR32(0);
        if (AvDetailOn()) { uint32_t hm = 2166136261u; if (matrix) Strat_AvMix(&hm, matrix, 64);
            AvDetail(__builtin_return_address(0), "SetTransform %lu m=%08x rh=%08x", type, hm, g_strat_render_hash); }
    }
    return 0;
}

static HRESULT __stdcall NullD3DDev2_DrawPrimitive(void *self, DWORD primType, DWORD vtType,
                                                   const void *verts, DWORD count, DWORD flags)
{
    (void)self;
    if (g_strat_trace_av) {
        g_strat_render_calls++;
        AvR32(0x44725000u); AvR32(primType); AvR32(vtType); AvR32(count); AvR32(flags);
        if (verts != NULL && count < 0x100000u) AvR(verts, count * 32u);
        if (AvDetailOn()) { uint32_t hv = 2166136261u; if (verts != NULL && count < 0x100000u) Strat_AvMix(&hv, verts, count * 32u);
            AvDetail(__builtin_return_address(0), "DrawPrimitive %lu %lu n=%lu f=%lx v=%08x rh=%08x", primType, vtType, count, flags, hv, g_strat_render_hash); }
        if (AvDetailOn() && verts != NULL && count < 0x100000u) {   // raw vertices of every DrawPrimitive in the detail range
            static int s_dp = 0; char nm[40]; snprintf(nm, sizeof nm, "strat_re_av_dp_%03d.raw", s_dp++);
            FILE *f = fopen(nm, "wb"); if (f) { fwrite(verts, 32, count, f); fclose(f); } }
    }
    return 0;
}

static HRESULT __stdcall NullD3DDev2_DrawIndexedPrimitive(void *self, DWORD primType, DWORD vtType,
        const void *verts, DWORD vcount, const uint16_t *indices, DWORD icount, DWORD flags)
{
    (void)self;
    if (g_strat_trace_av) {
        g_strat_render_calls++;
        AvR32(0x44724900u); AvR32(primType); AvR32(vtType); AvR32(vcount); AvR32(icount); AvR32(flags);
        if (verts != NULL && vcount < 0x100000u) AvR(verts, vcount * 32u);
        if (indices != NULL && icount < 0x100000u) AvR(indices, icount * 2u);
        if (AvDetailOn()) { uint32_t hv = 2166136261u; if (verts != NULL && vcount < 0x100000u) Strat_AvMix(&hv, verts, vcount * 32u);
            AvDetail(__builtin_return_address(0), "DrawIndexed %lu %lu n=%lu i=%lu v=%08x rh=%08x", primType, vtType, vcount, icount, hv, g_strat_render_hash); }
    }
    return 0;
}

static void *g_D3DDevice2Vtbl[33] = {
    (void *)&NullD3DDev_QueryInterface,      // +0x00 (0)  QueryInterface
    (void *)&Com_AddRef,                     // +0x04 (1)  AddRef
    (void *)&Com_Release,                    // +0x08 (2)  Release
    (void *)&NullD3DDev_GetCaps,             // +0x0c (3)  GetCaps
    (void *)&Com_Noop2,                      // +0x10 (4)  SwapTextureHandles
    (void *)&Com_Noop1,                      // +0x14 (5)  GetStats
    (void *)&Com_Noop1,                      // +0x18 (6)  AddViewport
    (void *)&Com_Noop1,                      // +0x1c (7)  DeleteViewport
    (void *)&Com_Noop3,                      // +0x20 (8)  NextViewport
    (void *)&NullD3DDev_EnumTextureFormats,  // +0x24 (9)  EnumTextureFormats
    (void *)&Com_Noop0,                      // +0x28 (10) BeginScene
    (void *)&Com_Noop0,                      // +0x2c (11) EndScene
    (void *)&NullD3DDev_GetDirect3D,         // +0x30 (12) GetDirect3D
    (void *)&Com_Noop1,                      // +0x34 (13) SetCurrentViewport
    (void *)&NullD3DDev2_GetCurrentViewport, // +0x38 (14) GetCurrentViewport
    (void *)&Com_Noop2,                      // +0x3c (15) SetRenderTarget
    (void *)&Com_Noop1,                      // +0x40 (16) GetRenderTarget
    (void *)&Com_Noop3,                      // +0x44 (17) Begin
    (void *)&Com_Noop5,                      // +0x48 (18) BeginIndexed
    (void *)&Com_Noop1,                      // +0x4c (19) Vertex
    (void *)&Com_Noop1,                      // +0x50 (20) Index
    (void *)&Com_Noop1,                      // +0x54 (21) End
    (void *)&Com_Noop2,                      // +0x58 (22) GetRenderState
    (void *)&NullD3DDev2_SetRenderState,     // +0x5c (23) SetRenderState (step 4: hashed)
    (void *)&Com_Noop2,                      // +0x60 (24) GetLightState
    (void *)&Com_Noop2,                      // +0x64 (25) SetLightState
    (void *)&NullD3DDev2_SetTransform,       // +0x68 (26) SetTransform (step 4: hashed)
    (void *)&Com_Noop2,                      // +0x6c (27) GetTransform
    (void *)&Com_Noop2,                      // +0x70 (28) MultiplyTransform
    (void *)&NullD3DDev2_DrawPrimitive,      // +0x74 (29) DrawPrimitive (step 4: hashed)
    (void *)&NullD3DDev2_DrawIndexedPrimitive, // +0x78 (30) DrawIndexedPrimitive (step 4: hashed)
    (void *)&Com_Noop1,                      // +0x7c (31) SetClipStatus
    (void *)&Com_Noop1                       // +0x80 (32) GetClipStatus
};
NullComObj g_NullD3DDevice2 = { g_D3DDevice2Vtbl };

// ============================================================================
// Null IDirect3D (v1) & IDirect3D2 (v2)
// ============================================================================
typedef HRESULT (__stdcall *PFN_D3DEnumDevicesCallback)(
    GUID *, LPSTR, LPSTR, void *, void *, LPVOID);

static HRESULT __stdcall NullD3D_EnumDevices(
    void *self, PFN_D3DEnumDevicesCallback lpCallback, LPVOID lpUserArg)
{
    (void)self;
    if (!lpCallback) return 0;

    uint8_t hwDesc[0xCC];
    uint8_t helDesc[0xCC];

    // 1. RGB Software Emulation Device (GUID at 0x0053b890: A4665C60-2673-11CF-A31A-00AA00B93356)
    GUID rgbGuid = {
        0xA4665C60u, 0x2673, 0x11CF, { 0xA3, 0x1A, 0x00, 0xAA, 0x00, 0xB9, 0x33, 0x56 }
    };
    memset(hwDesc, 0, sizeof(hwDesc));
    *(uint32_t *)hwDesc = 0xCC; // dcmColorModel = 0 (software)
    FillD3DDeviceDesc(helDesc, 0);
    char rgbAbout[] = "Direct3D RGB Software Emulation";
    char rgbName[]  = "RGB Emulation";
    if (lpCallback(&rgbGuid, rgbAbout, rgbName, hwDesc, helDesc, lpUserArg) == 0) {
        return 0;
    }

    // 2. Direct3D HAL Hardware Device (84E63DE0-46AA-11CF-816F-0000C020156E)
    GUID halGuid = {
        0x84E63DE0u, 0x46AA, 0x11CF, { 0x81, 0x6F, 0x00, 0x00, 0xC0, 0x20, 0x15, 0x6E }
    };
    FillD3DDeviceDesc(hwDesc, 1);
    FillD3DDeviceDesc(helDesc, 0);
    char halAbout[] = "Direct3D HAL";
    char halName[]  = "Direct3D HAL";
    lpCallback(&halGuid, halAbout, halName, hwDesc, helDesc, lpUserArg);
    return 0;
}

static HRESULT __stdcall NullD3D_CreateLight(void *self, void **lplpLight, IUnknown *pUnkOuter)
{
    (void)self; (void)pUnkOuter;
    if (!lplpLight) return E_POINTER;
    *lplpLight = &g_NullD3DLight;
    return 0;
}

static HRESULT __stdcall NullD3D1_CreateMaterial(void *self, void **lplpMat, IUnknown *pUnkOuter)
{
    (void)self; (void)pUnkOuter;
    if (!lplpMat) return E_POINTER;
    *lplpMat = CreateNullMaterial(g_D3DMaterial1Vtbl);
    return 0;
}

static HRESULT __stdcall NullD3D2_CreateMaterial(void *self, void **lplpMat, IUnknown *pUnkOuter)
{
    (void)self; (void)pUnkOuter;
    if (!lplpMat) return E_POINTER;
    *lplpMat = CreateNullMaterial(g_D3DMaterial2Vtbl);
    return 0;
}

static HRESULT __stdcall NullD3D_CreateViewport(void *self, void **lplpVp, IUnknown *pUnkOuter)
{
    (void)self; (void)pUnkOuter;
    if (!lplpVp) return E_POINTER;
    *lplpVp = &g_NullD3DViewport;
    return 0;
}

static HRESULT __stdcall NullD3D2_CreateDevice(
    void *self, const GUID *rclsid, void *lpDDS, void **lplpD3DDevice2)
{
    (void)self; (void)rclsid; (void)lpDDS;
    if (!lplpD3DDevice2) return E_POINTER;
    *lplpD3DDevice2 = &g_NullD3DDevice2;
    return 0;
}

static void *g_D3D1Vtbl[9] = {
    (void *)&Com_QI_Self,             // +0x00 (0) QueryInterface
    (void *)&Com_AddRef,              // +0x04 (1) AddRef
    (void *)&Com_Release,             // +0x08 (2) Release
    (void *)&Com_Noop1,               // +0x0c (3) Initialize
    (void *)&NullD3D_EnumDevices,     // +0x10 (4) EnumDevices
    (void *)&NullD3D_CreateLight,     // +0x14 (5) CreateLight
    (void *)&NullD3D1_CreateMaterial, // +0x18 (6) CreateMaterial
    (void *)&NullD3D_CreateViewport,  // +0x1c (7) CreateViewport
    (void *)&Com_Noop2                // +0x20 (8) FindDevice
};
NullComObj g_NullD3D1 = { g_D3D1Vtbl };

static void *g_D3D2Vtbl[9] = {
    (void *)&Com_QI_Self,             // +0x00 (0) QueryInterface
    (void *)&Com_AddRef,              // +0x04 (1) AddRef
    (void *)&Com_Release,             // +0x08 (2) Release
    (void *)&NullD3D_EnumDevices,     // +0x0c (3) EnumDevices
    (void *)&NullD3D_CreateLight,     // +0x10 (4) CreateLight
    (void *)&NullD3D2_CreateMaterial, // +0x14 (5) CreateMaterial
    (void *)&NullD3D_CreateViewport,  // +0x18 (6) CreateViewport
    (void *)&Com_Noop2,               // +0x1c (7) FindDevice
    (void *)&NullD3D2_CreateDevice    // +0x20 (8) CreateDevice
};
NullComObj g_NullD3D2 = { g_D3D2Vtbl };

// ============================================================================
// Null IDirectSound (11 slots) & IDirectSoundBuffer (21 slots)
// ============================================================================

static uint8_t g_null_audio_buf[256 * 1024];

static HRESULT __stdcall NullDSB_GetCaps(void *self, uint32_t *lpCaps)
{
    (void)self;
    if (lpCaps) {
        lpCaps[0] = 20;
        lpCaps[1] = 0;
        lpCaps[2] = sizeof(g_null_audio_buf);
        lpCaps[3] = 0;
        lpCaps[4] = 0;
    }
    return 0;
}

static HRESULT __stdcall NullDSB_GetCurrentPosition(
    void *self, LPDWORD lpdwPlay, LPDWORD lpdwWrite)
{
    (void)self;
    if (lpdwPlay)  *lpdwPlay  = 0;
    if (lpdwWrite) *lpdwWrite = 0;
    return 0;
}

// The thread that loaded the DLL / started the exe (DllMain and the static ctors run on the
// game's main thread).
static const DWORD g_headless_main_tid = GetCurrentThreadId();

// Determinism (plan step 4): the msound worker thread polls GetStatus (0x0051fdf8, FUN_0051fba0)
// and clears the channel's +0x20 "playing" byte on 0 (stopped) or 2 (lost) - at whatever frame
// the thread happens to run, so the main thread's next SoundPlayObject (0x005205a0) took the
// "already playing" or the "restart" branch at random (the sound hash then differed even 1998
// vs 1998). The worker now always sees DSBSTATUS_PLAYING; the main thread keeps "stopped", so no
// main-thread wait on a sound can hang.
static inline int Headless_IsMainThread(void)
{
    return GetCurrentThreadId() == g_headless_main_tid;
}

static inline int Headless_TraceSoundHere(void)
{
    return g_strat_trace_av && Headless_IsMainThread();
}

static HRESULT __stdcall NullDSB_GetVolume(void *self, LPLONG lplVolume)
{
    (void)self;
    if (lplVolume) *lplVolume = 0;
    return Headless_IsMainThread() ? 0 : 1; // 140l-9: skip worker-thread fade/crossfade
}

static HRESULT __stdcall NullDSB_GetStatus(void *self, LPDWORD lpdwStatus)
{
    (void)self;
    DWORD st = Headless_IsMainThread() ? 0u : 1u /* DSBSTATUS_PLAYING */;
    if (lpdwStatus) *lpdwStatus = st;
    if (Headless_TraceSoundHere()) AV_DETAIL("GetStatus -> %lu", st);
    return 0;
}

static HRESULT __stdcall NullDSB_Lock(
    void *self, DWORD dwWriteCursor, DWORD dwWriteBytes,
    LPVOID *lplpvAudioPtr1, LPDWORD lpdwAudioBytes1,
    LPVOID *lplpvAudioPtr2, LPDWORD lpdwAudioBytes2, DWORD dwFlags)
{
    (void)self; (void)dwWriteCursor; (void)dwFlags;
    DWORD cap = (dwWriteBytes <= sizeof(g_null_audio_buf))
                ? dwWriteBytes : (DWORD)sizeof(g_null_audio_buf);
    if (cap == 0) cap = 4096;
    if (lplpvAudioPtr1)  *lplpvAudioPtr1  = g_null_audio_buf;
    if (lpdwAudioBytes1) *lpdwAudioBytes1 = cap;
    if (lplpvAudioPtr2)  *lplpvAudioPtr2  = NULL;
    if (lpdwAudioBytes2) *lpdwAudioBytes2 = 0;
    return 0;
}


// Step 4: sound calls. Every buffer is the one shared null object, so calls are hashed in
// order with their arguments; Unlock hashes the bytes the game wrote (PCM / stream data).
static HRESULT __stdcall NullDSB_Play(void *self, DWORD r1, DWORD r2, DWORD flags)
{
    (void)self;
    if (Headless_TraceSoundHere()) { g_strat_sound_calls++; AvS32(0x506c6179u); AvS32(r1); AvS32(r2); AvS32(flags); AV_DETAIL("Play %lu %lu %lu", r1, r2, flags); }
    return 0;
}
static HRESULT __stdcall NullDSB_Stop(void *self)
{
    (void)self;
    if (Headless_TraceSoundHere()) { g_strat_sound_calls++; AvS32(0x53746f70u); AV_DETAIL("Stop"); }
    return 0;
}
static HRESULT __stdcall NullDSB_SetVolume(void *self, LONG v)
{
    (void)self;
    if (Headless_TraceSoundHere()) { g_strat_sound_calls++; AvS32(0x566f6c00u); AvS32((uint32_t)v); AV_DETAIL("SetVolume %ld", v); }
    return 0;
}
static HRESULT __stdcall NullDSB_SetPan(void *self, LONG v)
{
    (void)self;
    if (Headless_TraceSoundHere()) { g_strat_sound_calls++; AvS32(0x50616e00u); AvS32((uint32_t)v); AV_DETAIL("SetPan %ld", v); }
    return 0;
}
static HRESULT __stdcall NullDSB_SetFrequency(void *self, DWORD v)
{
    (void)self;
    if (Headless_TraceSoundHere()) { g_strat_sound_calls++; AvS32(0x46726571u); AvS32(v); AV_DETAIL("SetFrequency %lu", v); }
    return 0;
}
static HRESULT __stdcall NullDSB_SetCurrentPosition(void *self, DWORD v)
{
    (void)self;
    if (Headless_TraceSoundHere()) { g_strat_sound_calls++; AvS32(0x506f7300u); AvS32(v); AV_DETAIL("SetCurrentPosition %lu", v); }
    return 0;
}
static HRESULT __stdcall NullDSB_Unlock(void *self, void *p1, DWORD n1, void *p2, DWORD n2)
{
    (void)self;
    if (Headless_TraceSoundHere()) {
        g_strat_sound_calls++;
        AvS32(0x556e6c6bu); AvS32(n1); AvS32(n2);
        if (p1 != NULL && n1 <= sizeof g_null_audio_buf) AvS(p1, n1);
        if (p2 != NULL && n2 <= sizeof g_null_audio_buf) AvS(p2, n2);
        if (AvDetailOn()) {
            uint32_t h = 2166136261u;
            if (p1 != NULL && n1 <= sizeof g_null_audio_buf) Strat_AvMix(&h, p1, n1);
            AvDetail(__builtin_return_address(0), "Unlock %lu %lu data=%08x", n1, n2, (unsigned)h);
        }
    }
    return 0;
}

static void *g_DSBufferVtbl[21] = {
    (void *)&Com_QI_Self,                // +0x00 (0)  QueryInterface
    (void *)&Com_AddRef,                 // +0x04 (1)  AddRef
    (void *)&Com_Release,                // +0x08 (2)  Release
    (void *)&NullDSB_GetCaps,            // +0x0c (3)  GetCaps
    (void *)&NullDSB_GetCurrentPosition, // +0x10 (4)  GetCurrentPosition
    (void *)&Com_Noop3,                  // +0x14 (5)  GetFormat
    (void *)&NullDSB_GetVolume,          // +0x18 (6)  GetVolume
    (void *)&Com_Noop1,                  // +0x1c (7)  GetPan
    (void *)&Com_Noop1,                  // +0x20 (8)  GetFrequency
    (void *)&NullDSB_GetStatus,          // +0x24 (9)  GetStatus
    (void *)&Com_Noop2,                  // +0x28 (10) Initialize
    (void *)&NullDSB_Lock,               // +0x2c (11) Lock
    (void *)&NullDSB_Play,               // +0x30 (12) Play (step 4: hashed, as are 13 and 15-19)
    (void *)&NullDSB_SetCurrentPosition, // +0x34 (13) SetCurrentPosition
    (void *)&Com_Noop1,                  // +0x38 (14) SetFormat
    (void *)&NullDSB_SetVolume,          // +0x3c (15) SetVolume
    (void *)&NullDSB_SetPan,             // +0x40 (16) SetPan
    (void *)&NullDSB_SetFrequency,       // +0x44 (17) SetFrequency
    (void *)&NullDSB_Stop,               // +0x48 (18) Stop
    (void *)&NullDSB_Unlock,             // +0x4c (19) Unlock
    (void *)&Com_Noop0                   // +0x50 (20) Restore
};
NullComObj g_NullDSBuffer = { g_DSBufferVtbl };

static HRESULT __stdcall NullDS_CreateSoundBuffer(
    void *self, const void *lpDesc, void **lplpBuf, IUnknown *pUnkOuter)
{
    (void)self; (void)lpDesc; (void)pUnkOuter;
    if (!lplpBuf) return E_POINTER;
    *lplpBuf = &g_NullDSBuffer;
    return 0;
}

static HRESULT __stdcall NullDS_DuplicateSoundBuffer(
    void *self, void *lpOrig, void **lplpDup)
{
    (void)self; (void)lpOrig;
    if (!lplpDup) return E_POINTER;
    *lplpDup = &g_NullDSBuffer;
    return 0;
}

static void *g_DSoundVtbl[11] = {
    (void *)&Com_QI_Self,                 // +0x00 (0)  QueryInterface
    (void *)&Com_AddRef,                  // +0x04 (1)  AddRef
    (void *)&Com_Release,                 // +0x08 (2)  Release
    (void *)&NullDS_CreateSoundBuffer,    // +0x0c (3)  CreateSoundBuffer
    (void *)&Com_Noop1,                   // +0x10 (4)  GetCaps
    (void *)&NullDS_DuplicateSoundBuffer, // +0x14 (5)  DuplicateSoundBuffer
    (void *)&Com_Noop2,                   // +0x18 (6)  SetCooperativeLevel
    (void *)&Com_Noop0,                   // +0x1c (7)  Compact
    (void *)&Com_Noop1,                   // +0x20 (8)  GetSpeakerConfig
    (void *)&Com_Noop1,                   // +0x24 (9)  SetSpeakerConfig
    (void *)&Com_Noop1                    // +0x28 (10) Initialize
};
NullComObj g_NullDSound = { g_DSoundVtbl };

// ============================================================================
// Null IDirectInputA (8 slots) & IDirectInputDevice2A (27 slots)
// ============================================================================
static HRESULT __stdcall NullDIDev_GetDeviceState(void *self, DWORD cbData, LPVOID lpvData)
{
    (void)self;
    if (lpvData && cbData > 0) {
        memset(lpvData, 0, cbData);
    }
    return 0;
}

static HRESULT __stdcall NullDIDev_GetDeviceData(
    void *self, DWORD cbObj, LPVOID rgdod, LPDWORD pdwInOut, DWORD dwFlags)
{
    (void)self; (void)cbObj; (void)rgdod; (void)dwFlags;
    if (pdwInOut) *pdwInOut = 0;
    return 0;
}

static void *g_DIDeviceVtbl[27] = {
    (void *)&Com_QI_Self,              // +0x00 (0)  QueryInterface
    (void *)&Com_AddRef,               // +0x04 (1)  AddRef
    (void *)&Com_Release,              // +0x08 (2)  Release
    (void *)&Com_Noop1,                // +0x0c (3)  GetCapabilities
    (void *)&Com_Noop3,                // +0x10 (4)  EnumObjects
    (void *)&Com_Noop2,                // +0x14 (5)  GetProperty
    (void *)&Com_Noop2,                // +0x18 (6)  SetProperty
    (void *)&Com_Noop0,                // +0x1c (7)  Acquire
    (void *)&Com_Noop0,                // +0x20 (8)  Unacquire
    (void *)&NullDIDev_GetDeviceState, // +0x24 (9)  GetDeviceState
    (void *)&NullDIDev_GetDeviceData,  // +0x28 (10) GetDeviceData
    (void *)&Com_Noop1,                // +0x2c (11) SetDataFormat
    (void *)&Com_Noop1,                // +0x30 (12) SetEventNotification
    (void *)&Com_Noop2,                // +0x34 (13) SetCooperativeLevel
    (void *)&Com_Noop3,                // +0x38 (14) GetObjectInfo
    (void *)&Com_Noop1,                // +0x3c (15) GetDeviceInfo
    (void *)&Com_Noop2,                // +0x40 (16) RunControlPanel
    (void *)&Com_Noop3,                // +0x44 (17) Initialize
    (void *)&Com_Noop4,                // +0x48 (18) CreateEffect
    (void *)&Com_Noop3,                // +0x4c (19) EnumEffects
    (void *)&Com_Noop2,                // +0x50 (20) GetEffectInfo
    (void *)&Com_Noop1,                // +0x54 (21) GetForceFeedbackState
    (void *)&Com_Noop1,                // +0x58 (22) SendForceFeedbackCommand
    (void *)&Com_Noop3,                // +0x5c (23) EnumCreatedEffectObjects
    (void *)&Com_Noop1,                // +0x60 (24) Escape
    (void *)&Com_Noop0,                // +0x64 (25) Poll
    (void *)&Com_Noop4                 // +0x68 (26) SendDeviceData
};
NullComObj g_NullDIDevice = { g_DIDeviceVtbl };

static HRESULT __stdcall NullDI_CreateDevice(
    void *self, const GUID *rguid, void **lplpDevice, IUnknown *pUnkOuter)
{
    (void)self; (void)rguid; (void)pUnkOuter;
    if (!lplpDevice) return E_POINTER;
    *lplpDevice = &g_NullDIDevice;
    return 0;
}

static void *g_DInputVtbl[8] = {
    (void *)&Com_QI_Self,         // +0x00 (0) QueryInterface
    (void *)&Com_AddRef,          // +0x04 (1) AddRef
    (void *)&Com_Release,         // +0x08 (2) Release
    (void *)&NullDI_CreateDevice, // +0x0c (3) CreateDevice
    (void *)&Com_Noop4,           // +0x10 (4) EnumDevices (no joysticks enumerated)
    (void *)&Com_Noop1,           // +0x14 (5) GetDeviceStatus
    (void *)&Com_Noop2,           // +0x18 (6) RunControlPanel
    (void *)&Com_Noop2            // +0x1c (7) Initialize
};
NullComObj g_NullDInput = { g_DInputVtbl };

// ============================================================================
// DirectX Creation Entry Points
// ============================================================================
typedef BOOL (CALLBACK *PFN_DDrawEnumCallbackA)(GUID *, LPSTR, LPSTR, LPVOID);

static HRESULT WINAPI Headless_DirectDrawEnumerateA(
    PFN_DDrawEnumCallbackA lpCallback, LPVOID lpContext)
{
    if (lpCallback) {
        char desc[] = "Primary Display Driver";
        char name[] = "display";
        lpCallback(NULL, desc, name, lpContext);
    }
    return 0;
}

static HRESULT WINAPI Headless_DirectDrawCreate(
    GUID *lpGUID, LPDIRECTDRAW *lplpDD, IUnknown *pUnkOuter)
{
    (void)lpGUID; (void)pUnkOuter;
    if (!lplpDD) return E_POINTER;
    *lplpDD = (LPDIRECTDRAW)(void *)&g_NullDDraw1;
    return 0;
}

static HRESULT WINAPI Headless_DirectSoundCreate(
    LPGUID lpGuid, void **ppDS, LPUNKNOWN pUnkOuter)
{
    (void)lpGuid; (void)pUnkOuter;
    if (!ppDS) return E_POINTER;
    *ppDS = &g_NullDSound;
    return 0;
}

static HRESULT WINAPI Headless_DirectInputCreateA(
    HINSTANCE hinst, DWORD dwVersion, void **ppDI, LPUNKNOWN punkOuter)
{
    (void)hinst; (void)dwVersion; (void)punkOuter;
    if (!ppDI) return E_POINTER;
    *ppDI = &g_NullDInput;
    return 0;
}

// ============================================================================
// DirectPlay2A Recording Shim (Milestone 140n: -AV net hash + strat_re_dp.txt)
// ============================================================================
typedef uint32_t DPID_Re;
typedef HRESULT (WINAPI *PFN_DirectPlayCreate)(const void *, void **, void *);
static PFN_DirectPlayCreate g_real_DirectPlayCreate = NULL;

// {9D460580-A822-11CF-960C-0080C7534E82}
static const uint8_t kIID_IDirectPlay2A_Bytes[16] = {
    0x80, 0x05, 0x46, 0x9D, 0x22, 0xA8, 0xCF, 0x11,
    0x96, 0x0C, 0x00, 0x80, 0xC7, 0x53, 0x4E, 0x82
};
// {133EFE40-32DC-11D0-9CFB-00A0C90A43CB}
static const uint8_t kIID_IDirectPlay3A_Bytes[16] = {
    0x40, 0xFE, 0x3E, 0x13, 0xDC, 0x32, 0xD0, 0x11,
    0x9C, 0xFB, 0x00, 0xA0, 0xC9, 0x0A, 0x43, 0xCB
};

struct RawDPVtbl {
    void *slots[46];
};
struct RawDP {
    RawDPVtbl *lpVtbl;
};
struct WrappedDP {
    void **lpVtbl;
    RawDP *pReal;
    LONG   refCount;
    int    isDP2A;
};

static CRITICAL_SECTION g_dp_cs;
static LONG             g_dp_cs_init = 0;
static FILE            *g_dp_log_file = NULL;
static uint32_t         g_dp_tx_seq = 0;
static uint32_t         g_dp_rx_seq = 0;

struct DpidMapEntry {
    DPID_Re raw;
    DPID_Re canonical;
};
static DpidMapEntry g_dpid_map[32];
static uint32_t     g_dpid_count = 0;

static void EnsureDpCs(void)
{
    if (InterlockedCompareExchange(&g_dp_cs_init, 1, 0) == 0) {
        InitializeCriticalSection(&g_dp_cs);
        InterlockedExchange(&g_dp_cs_init, 2);
    } else {
        while (InterlockedCompareExchange(&g_dp_cs_init, 2, 2) != 2) {
            Sleep(0);
        }
    }
}

static void ResetDpidMap(void)
{
    g_dpid_count = 0;
    memset(g_dpid_map, 0, sizeof(g_dpid_map));
}

static DPID_Re NormalizeDPID(DPID_Re raw)
{
    if (raw == 0 || raw == 0xFFFFFFFFu) return raw;
    for (uint32_t i = 0; i < g_dpid_count; ++i) {
        if (g_dpid_map[i].raw == raw) return g_dpid_map[i].canonical;
    }
    if (g_dpid_count < 32) {
        DPID_Re canon = g_dpid_count + 1;
        g_dpid_map[g_dpid_count].raw = raw;
        g_dpid_map[g_dpid_count].canonical = canon;
        g_dpid_count++;
        return canon;
    }
    return raw;
}

static uint32_t HashAndScrubPayload(const void *data, DWORD size, uint8_t *out_buf, DWORD max_buf)
{
    uint32_t h = 2166136261u;
    if (!data || size == 0) return h;
    uint8_t stack_buf[2048];
    uint8_t *buf = (size <= sizeof(stack_buf)) ? stack_buf : (uint8_t *)malloc(size);
    if (!buf) {
        Strat_AvMix(&h, data, size);
        return h;
    }
    memcpy(buf, data, size);
    for (DWORD off = 0; off + 4 <= size && off < 64; off += 4) {
        uint32_t val = 0;
        memcpy(&val, buf + off, 4);
        if (val > 0x100u) {
            for (uint32_t i = 0; i < g_dpid_count; ++i) {
                if (val == g_dpid_map[i].raw) {
                    uint32_t canon = g_dpid_map[i].canonical;
                    memcpy(buf + off, &canon, 4);
                    break;
                }
            }
        }
    }
    Strat_AvMix(&h, buf, size);
    if (out_buf && max_buf > 0) {
        DWORD cp = size < max_buf ? size : max_buf;
        memcpy(out_buf, buf, cp);
    }
    if (buf != stack_buf) free(buf);
    return h;
}

static void DpLogEvent(const char *dir, uint32_t seq, DPID_Re from_id, DPID_Re to_id,
                       DWORD flags, DWORD size, uint32_t hash, const uint8_t *prefix)
{
    if (!g_strat_trace_av && !getenv("STRAT_RE_TRACE_DP")) return;
    if (!g_dp_log_file) {
        g_dp_log_file = fopen("strat_re_dp.txt", "w");
    }
    if (!g_dp_log_file) return;
    fprintf(g_dp_log_file, "%s seq=%u tick=%u from=%u to=%u flags=%08lx len=%lu hash=%08x",
            dir, (unsigned)seq, (unsigned)g_strat_trace_line,
            (unsigned)from_id, (unsigned)to_id, (unsigned long)flags, (unsigned long)size,
            (unsigned)hash);
    if (prefix && size > 0) {
        DWORD n = size < 16 ? size : 16;
        fprintf(g_dp_log_file, " hex=");
        for (DWORD i = 0; i < n; ++i) fprintf(g_dp_log_file, "%02x", prefix[i]);
    }
    fputc('\n', g_dp_log_file);
    fflush(g_dp_log_file);
}

static void *g_WrappedDP1Vtbl[3];
static void *g_WrappedDP2AVtbl[32];

static WrappedDP *AllocWrappedDP(void *pReal, int isDP2A)
{
    WrappedDP *w = (WrappedDP *)calloc(1, sizeof(WrappedDP));
    if (!w) return NULL;
    w->lpVtbl = isDP2A ? g_WrappedDP2AVtbl : g_WrappedDP1Vtbl;
    w->pReal = (RawDP *)pReal;
    w->refCount = 1;
    w->isDP2A = isDP2A;
    return w;
}

static inline RawDP *UnwrapDP(void *self)
{
    WrappedDP *w = (WrappedDP *)self;
    return w->pReal;
}

static HRESULT __stdcall WrapDP_QueryInterface(void *self, const void *riid, void **ppvObj)
{
    RawDP *r = UnwrapDP(self);
    typedef HRESULT (__stdcall *FN)(void *, const void *, void **);
    HRESULT hr = ((FN)r->lpVtbl->slots[0])(r, riid, ppvObj);
    if (SUCCEEDED(hr) && ppvObj && *ppvObj && riid) {
        if (memcmp(riid, kIID_IDirectPlay2A_Bytes, 16) == 0 ||
            memcmp(riid, kIID_IDirectPlay3A_Bytes, 16) == 0) {
            WrappedDP *w2 = AllocWrappedDP(*ppvObj, 1);
            if (w2) *ppvObj = w2;
        }
    }
    return hr;
}

static ULONG __stdcall WrapDP_AddRef(void *self)
{
    WrappedDP *w = (WrappedDP *)self;
    typedef ULONG (__stdcall *FN)(void *);
    ULONG rc = ((FN)w->pReal->lpVtbl->slots[1])(w->pReal);
    InterlockedIncrement(&w->refCount);
    return rc;
}

static ULONG __stdcall WrapDP_Release(void *self)
{
    WrappedDP *w = (WrappedDP *)self;
    typedef ULONG (__stdcall *FN)(void *);
    ULONG rc = ((FN)w->pReal->lpVtbl->slots[2])(w->pReal);
    if (InterlockedDecrement(&w->refCount) <= 0 || rc == 0) {
        free(w);
    }
    return rc;
}

#define DP_PASS_1(Idx, Name) \
    static HRESULT __stdcall WrapDP_##Name(void *self, uint32_t a1) { \
        RawDP *r = UnwrapDP(self); \
        typedef HRESULT (__stdcall *FN)(void *, uint32_t); \
        return ((FN)r->lpVtbl->slots[Idx])(r, a1); \
    }
#define DP_PASS_2(Idx, Name) \
    static HRESULT __stdcall WrapDP_##Name(void *self, uint32_t a1, uint32_t a2) { \
        RawDP *r = UnwrapDP(self); \
        typedef HRESULT (__stdcall *FN)(void *, uint32_t, uint32_t); \
        return ((FN)r->lpVtbl->slots[Idx])(r, a1, a2); \
    }
#define DP_PASS_3(Idx, Name) \
    static HRESULT __stdcall WrapDP_##Name(void *self, uint32_t a1, uint32_t a2, uint32_t a3) { \
        RawDP *r = UnwrapDP(self); \
        typedef HRESULT (__stdcall *FN)(void *, uint32_t, uint32_t, uint32_t); \
        return ((FN)r->lpVtbl->slots[Idx])(r, a1, a2, a3); \
    }
#define DP_PASS_4(Idx, Name) \
    static HRESULT __stdcall WrapDP_##Name(void *self, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4) { \
        RawDP *r = UnwrapDP(self); \
        typedef HRESULT (__stdcall *FN)(void *, uint32_t, uint32_t, uint32_t, uint32_t); \
        return ((FN)r->lpVtbl->slots[Idx])(r, a1, a2, a3, a4); \
    }
#define DP_PASS_5(Idx, Name) \
    static HRESULT __stdcall WrapDP_##Name(void *self, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5) { \
        RawDP *r = UnwrapDP(self); \
        typedef HRESULT (__stdcall *FN)(void *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t); \
        return ((FN)r->lpVtbl->slots[Idx])(r, a1, a2, a3, a4, a5); \
    }

static HRESULT __stdcall WrapDP_Close(void *self)
{
    RawDP *r = UnwrapDP(self);
    typedef HRESULT (__stdcall *FN)(void *);
    HRESULT hr = ((FN)r->lpVtbl->slots[4])(r);
    EnsureDpCs();
    EnterCriticalSection(&g_dp_cs);
    ResetDpidMap();
    LeaveCriticalSection(&g_dp_cs);
    return hr;
}

static HRESULT __stdcall WrapDP_Open(void *self, void *lpsd, DWORD dwFlags)
{
    RawDP *r = UnwrapDP(self);
    typedef HRESULT (__stdcall *FN)(void *, void *, DWORD);
    EnsureDpCs();
    EnterCriticalSection(&g_dp_cs);
    ResetDpidMap();
    LeaveCriticalSection(&g_dp_cs);
    return ((FN)r->lpVtbl->slots[24])(r, lpsd, dwFlags);
}

static HRESULT __stdcall WrapDP_CreatePlayer(
    void *self, DPID_Re *lpidPlayer, void *lpPlayerName,
    HANDLE hEvent, LPVOID lpData, DWORD dwDataSize, DWORD dwFlags)
{
    RawDP *r = UnwrapDP(self);
    typedef HRESULT (__stdcall *FN)(void *, DPID_Re *, void *, HANDLE, LPVOID, DWORD, DWORD);
    HRESULT hr = ((FN)r->lpVtbl->slots[6])(r, lpidPlayer, lpPlayerName, hEvent, lpData, dwDataSize, dwFlags);
    if (SUCCEEDED(hr) && lpidPlayer) {
        EnsureDpCs();
        EnterCriticalSection(&g_dp_cs);
        NormalizeDPID(*lpidPlayer);
        LeaveCriticalSection(&g_dp_cs);
    }
    return hr;
}

struct EnumPlayersWrapCtx {
    BOOL (FAR PASCAL *userCb)(DPID_Re, DWORD, const void *, DWORD, LPVOID);
    LPVOID userCtx;
};

static BOOL FAR PASCAL WrapDP_EnumPlayersCb(
    DPID_Re dpId, DWORD dwPlayerType, const void *lpName, DWORD dwFlags, LPVOID lpContext)
{
    EnumPlayersWrapCtx *ctx = (EnumPlayersWrapCtx *)lpContext;
    EnsureDpCs();
    EnterCriticalSection(&g_dp_cs);
    NormalizeDPID(dpId);
    LeaveCriticalSection(&g_dp_cs);
    return ctx->userCb ? ctx->userCb(dpId, dwPlayerType, lpName, dwFlags, ctx->userCtx) : TRUE;
}

static HRESULT __stdcall WrapDP_EnumPlayers(
    void *self, void *lpguidInstance,
    BOOL (FAR PASCAL *lpEnumPlayersCallback2)(DPID_Re, DWORD, const void *, DWORD, LPVOID),
    LPVOID lpContext, DWORD dwFlags)
{
    RawDP *r = UnwrapDP(self);
    typedef HRESULT (__stdcall *FN)(void *, void *, void *, LPVOID, DWORD);
    EnumPlayersWrapCtx wrapCtx = { lpEnumPlayersCallback2, lpContext };
    return ((FN)r->lpVtbl->slots[12])(r, lpguidInstance, (void *)&WrapDP_EnumPlayersCb, &wrapCtx, dwFlags);
}

static HRESULT __stdcall WrapDP_Receive(
    void *self, DPID_Re *lpidFrom, DPID_Re *lpidTo, DWORD dwFlags, LPVOID lpData, LPDWORD lpdwDataSize)
{
    RawDP *r = UnwrapDP(self);
    typedef HRESULT (__stdcall *FN)(void *, DPID_Re *, DPID_Re *, DWORD, LPVOID, LPDWORD);
    HRESULT hr = ((FN)r->lpVtbl->slots[25])(r, lpidFrom, lpidTo, dwFlags, lpData, lpdwDataSize);
    if (hr == 0 && lpData && lpdwDataSize) {
        EnsureDpCs();
        EnterCriticalSection(&g_dp_cs);
        DPID_Re normFrom = lpidFrom ? NormalizeDPID(*lpidFrom) : 0;
        DPID_Re normTo   = lpidTo   ? NormalizeDPID(*lpidTo)   : 0;
        uint8_t prefix[16] = {0};
        uint32_t pktHash = HashAndScrubPayload(lpData, *lpdwDataSize, prefix, sizeof(prefix));
        if (g_strat_trace_av) {
            Strat_NetAvMix(0x52656376u /*'Recv'*/, (uint32_t)hr, normFrom, normTo,
                           dwFlags, &pktHash, sizeof(pktHash));
        }
        g_dp_rx_seq++;
        DpLogEvent("RX", g_dp_rx_seq, normFrom, normTo, dwFlags, *lpdwDataSize, pktHash, prefix);
        LeaveCriticalSection(&g_dp_cs);
    }
    return hr;
}

static HRESULT __stdcall WrapDP_Send(
    void *self, DPID_Re idFrom, DPID_Re idTo, DWORD dwFlags, LPVOID lpData, DWORD dwDataSize)
{
    RawDP *r = UnwrapDP(self);
    typedef HRESULT (__stdcall *FN)(void *, DPID_Re, DPID_Re, DWORD, LPVOID, DWORD);
    HRESULT hr = ((FN)r->lpVtbl->slots[26])(r, idFrom, idTo, dwFlags, lpData, dwDataSize);
    EnsureDpCs();
    EnterCriticalSection(&g_dp_cs);
    DPID_Re normFrom = NormalizeDPID(idFrom);
    DPID_Re normTo   = NormalizeDPID(idTo);
    uint8_t prefix[16] = {0};
    uint32_t pktHash = HashAndScrubPayload(lpData, dwDataSize, prefix, sizeof(prefix));
    if (g_strat_trace_av) {
        Strat_NetAvMix(0x53656e64u /*'Send'*/, (uint32_t)hr, normFrom, normTo,
                       dwFlags, &pktHash, sizeof(pktHash));
    }
    g_dp_tx_seq++;
    DpLogEvent("TX", g_dp_tx_seq, normFrom, normTo, dwFlags, dwDataSize, pktHash, prefix);
    LeaveCriticalSection(&g_dp_cs);
    return hr;
}

DP_PASS_2( 3, AddPlayerToGroup)
DP_PASS_5( 5, CreateGroup)
DP_PASS_2( 7, DeletePlayerFromGroup)
DP_PASS_1( 8, DestroyGroup)
DP_PASS_1( 9, DestroyPlayer)
DP_PASS_5(10, EnumGroupPlayers)
DP_PASS_4(11, EnumGroups)
static HRESULT __stdcall WrapDP_EnumSessions(
    void *self, void *lpsd, DWORD dwTimeout, void *lpCb, LPVOID lpCtx, DWORD dwFlags)
{
    RawDP *r = UnwrapDP(self);
    typedef HRESULT (__stdcall *FN)(void *, void *, DWORD, void *, LPVOID, DWORD);
    re_log("[HEADLESS-NET] EnumSessions enter timeout=%lu flags=0x%lx",
           (unsigned long)dwTimeout, (unsigned long)dwFlags);
    HRESULT hr = ((FN)r->lpVtbl->slots[13])(r, lpsd, dwTimeout, lpCb, lpCtx, dwFlags);
    re_log("[HEADLESS-NET] EnumSessions exit hr=0x%08lx", (unsigned long)hr);
    return hr;
}
DP_PASS_2(14, GetCaps)
DP_PASS_4(15, GetGroupData)
DP_PASS_3(16, GetGroupName)
DP_PASS_3(17, GetMessageCount)
DP_PASS_3(18, GetPlayerAddress)
DP_PASS_3(19, GetPlayerCaps)
DP_PASS_4(20, GetPlayerData)
DP_PASS_3(21, GetPlayerName)
DP_PASS_2(22, GetSessionDesc)
DP_PASS_1(23, Initialize)
DP_PASS_4(27, SetGroupData)
DP_PASS_3(28, SetGroupName)
DP_PASS_4(29, SetPlayerData)
DP_PASS_3(30, SetPlayerName)
DP_PASS_2(31, SetSessionDesc)

static void InitWrappedDPVtbls(void)
{
    static int s_init = 0;
    if (s_init) return;
    s_init = 1;
    g_WrappedDP1Vtbl[0] = (void *)&WrapDP_QueryInterface;
    g_WrappedDP1Vtbl[1] = (void *)&WrapDP_AddRef;
    g_WrappedDP1Vtbl[2] = (void *)&WrapDP_Release;

    g_WrappedDP2AVtbl[ 0] = (void *)&WrapDP_QueryInterface;
    g_WrappedDP2AVtbl[ 1] = (void *)&WrapDP_AddRef;
    g_WrappedDP2AVtbl[ 2] = (void *)&WrapDP_Release;
    g_WrappedDP2AVtbl[ 3] = (void *)&WrapDP_AddPlayerToGroup;
    g_WrappedDP2AVtbl[ 4] = (void *)&WrapDP_Close;
    g_WrappedDP2AVtbl[ 5] = (void *)&WrapDP_CreateGroup;
    g_WrappedDP2AVtbl[ 6] = (void *)&WrapDP_CreatePlayer;
    g_WrappedDP2AVtbl[ 7] = (void *)&WrapDP_DeletePlayerFromGroup;
    g_WrappedDP2AVtbl[ 8] = (void *)&WrapDP_DestroyGroup;
    g_WrappedDP2AVtbl[ 9] = (void *)&WrapDP_DestroyPlayer;
    g_WrappedDP2AVtbl[10] = (void *)&WrapDP_EnumGroupPlayers;
    g_WrappedDP2AVtbl[11] = (void *)&WrapDP_EnumGroups;
    g_WrappedDP2AVtbl[12] = (void *)&WrapDP_EnumPlayers;
    g_WrappedDP2AVtbl[13] = (void *)&WrapDP_EnumSessions;
    g_WrappedDP2AVtbl[14] = (void *)&WrapDP_GetCaps;
    g_WrappedDP2AVtbl[15] = (void *)&WrapDP_GetGroupData;
    g_WrappedDP2AVtbl[16] = (void *)&WrapDP_GetGroupName;
    g_WrappedDP2AVtbl[17] = (void *)&WrapDP_GetMessageCount;
    g_WrappedDP2AVtbl[18] = (void *)&WrapDP_GetPlayerAddress;
    g_WrappedDP2AVtbl[19] = (void *)&WrapDP_GetPlayerCaps;
    g_WrappedDP2AVtbl[20] = (void *)&WrapDP_GetPlayerData;
    g_WrappedDP2AVtbl[21] = (void *)&WrapDP_GetPlayerName;
    g_WrappedDP2AVtbl[22] = (void *)&WrapDP_GetSessionDesc;
    g_WrappedDP2AVtbl[23] = (void *)&WrapDP_Initialize;
    g_WrappedDP2AVtbl[24] = (void *)&WrapDP_Open;
    g_WrappedDP2AVtbl[25] = (void *)&WrapDP_Receive;
    g_WrappedDP2AVtbl[26] = (void *)&WrapDP_Send;
    g_WrappedDP2AVtbl[27] = (void *)&WrapDP_SetGroupData;
    g_WrappedDP2AVtbl[28] = (void *)&WrapDP_SetGroupName;
    g_WrappedDP2AVtbl[29] = (void *)&WrapDP_SetPlayerData;
    g_WrappedDP2AVtbl[30] = (void *)&WrapDP_SetPlayerName;
    g_WrappedDP2AVtbl[31] = (void *)&WrapDP_SetSessionDesc;
}

// ============================================================================
// PropertySheetA Dialog Driver (Milestone 140n: STRAT_RE_NET_ROLE=HOST|JOIN)
// ============================================================================
typedef INT_PTR (WINAPI *PFN_PropertySheetA)(const void *);
static PFN_PropertySheetA g_real_PropertySheetA = NULL;

struct NetWizardDriverCtx {
    DWORD        processId;
    int          isHost;
    volatile LONG stop;
    int          page6eDone;
    int          page6fDone;
    int          page70Done;
    int          page71Done;
    HWND         lastLocateHwnd;
    HWND         seenHwnds[16];
    int          seenCount;
};

static BOOL CALLBACK NetWizardEnumChildProc(HWND hwnd, LPARAM lParam)
{
    NetWizardDriverCtx *ctx = (NetWizardDriverCtx *)lParam;
    char cls[64] = {0};
    GetClassNameA(hwnd, cls, sizeof(cls));
    if (strcmp(cls, "#32770") != 0) return TRUE;

    // Wizard Page 0x6E: Select Provider (listbox 0x3e9)
    HWND hProvList = GetDlgItem(hwnd, 0x3e9);
    if (hProvList && IsWindowVisible(hwnd)) {
        if (!ctx->page6eDone) {
            LRESULT idx = SendMessageA(hProvList, LB_FINDSTRING, (WPARAM)-1, (LPARAM)"Internet TCP/IP");
            if (idx != LB_ERR) {
                SendMessageA(hProvList, LB_SETCURSEL, (WPARAM)idx, 0);
                SendMessageA(hwnd, WM_COMMAND, MAKEWPARAM(0x3e9, LBN_SELCHANGE), (LPARAM)hProvList);
                ctx->page6eDone = 1;
                re_log("[HEADLESS-NET] Page 6E -> selected TCP/IP (idx=%ld) + Next", (long)idx);
                PostMessageA(GetParent(hwnd), WM_USER + 113 /*PSM_PRESSBUTTON*/, 1 /*PSBTN_NEXT*/, 0);
            }
        }
        return TRUE;
    }

    // Wizard Page 0x6F: Host (0x3f0) vs Join (0x3f1)
    HWND hHostRadio = GetDlgItem(hwnd, 0x3f0);
    HWND hJoinRadio = GetDlgItem(hwnd, 0x3f1);
    if (hHostRadio && hJoinRadio && IsWindowVisible(hwnd)) {
        if (!ctx->page6fDone) {
            SendDlgItemMessageA(hwnd, 0x3f0, BM_SETCHECK, ctx->isHost ? BST_CHECKED : BST_UNCHECKED, 0);
            SendDlgItemMessageA(hwnd, 0x3f1, BM_SETCHECK, ctx->isHost ? BST_UNCHECKED : BST_CHECKED, 0);
            LRESULT chk = SendDlgItemMessageA(hwnd, 0x3f1, BM_GETCHECK, 0, 0);
            ctx->page6fDone = 1;
            re_log("[HEADLESS-NET] Page 6F -> %s (0x3f1=%ld) + Next", ctx->isHost ? "HOST" : "JOIN", (long)chk);
            PostMessageA(GetParent(hwnd), WM_USER + 113 /*PSM_PRESSBUTTON*/, 1 /*PSBTN_NEXT*/, 0);
        }
        return TRUE;
    }

    // Wizard Page 0x70: Host Session Settings (0x3eb = game name, 0x3ef = player name)
    if (ctx->isHost && IsWindowVisible(hwnd)) {
        HWND hGameEdit = GetDlgItem(hwnd, 0x3eb);
        HWND hNameEdit = GetDlgItem(hwnd, 0x3ef);
        if (hGameEdit && hNameEdit && !ctx->page70Done) {
            SendMessageA(hGameEdit, WM_SETTEXT, 0, (LPARAM)"Strat140n");
            SendMessageA(hNameEdit, WM_SETTEXT, 0, (LPARAM)"Host");
            ctx->page70Done = 1;
            re_log("[HEADLESS-NET] Page 70 -> Strat140n / Host + Finish");
            PostMessageA(GetParent(hwnd), WM_USER + 113 /*PSM_PRESSBUTTON*/, 2 /*PSBTN_FINISH*/, 0);
            return TRUE;
        }
    }

    // Wizard Page 0x71: Join Game (find SysTreeView32 or ListBox & finish)
    if (IsWindowVisible(hwnd) && ctx->page6fDone && !ctx->isHost && !ctx->page71Done) {
        HWND hChild = GetWindow(hwnd, GW_CHILD);
        HWND hTree = NULL;
        HWND hSessList = NULL;
        HWND hJoinName = NULL;
        while (hChild) {
            char ccls[64] = {0};
            GetClassNameA(hChild, ccls, sizeof(ccls));
            if (strcmp(ccls, "SysTreeView32") == 0) hTree = hChild;
            else if (strcmp(ccls, "ListBox") == 0) hSessList = hChild;
            else if (strcmp(ccls, "Edit") == 0) hJoinName = hChild;
            hChild = GetWindow(hChild, GW_HWNDNEXT);
        }
        if (hTree) {
            LRESULT cnt = SendMessageA(hTree, 0x1105 /*TVM_GETCOUNT*/, 0, 0);
            static LRESULT s_lastCnt = -1;
            if (cnt != s_lastCnt) {
                s_lastCnt = cnt;
                re_log("[HEADLESS-NET] Page 71 hTree=%p cnt=%ld", hTree, (long)cnt);
            }
            if (cnt > 0) {
                LRESULT hRoot = SendMessageA(hTree, 0x110A /*TVM_GETNEXTITEM*/, 0 /*TVGN_ROOT*/, 0);
                if (hRoot) {
                    SendMessageA(hTree, 0x110B /*TVM_SELECTITEM*/, 9 /*TVGN_CARET*/, hRoot);
                    if (hJoinName) {
                        SendMessageA(hJoinName, WM_SETTEXT, 0, (LPARAM)"Join");
                    }
                    ctx->page71Done = 1;
                    re_log("[HEADLESS-NET] Page 71 -> selected TreeView root (cnt=%ld) + Finish", (long)cnt);
                    PostMessageA(GetParent(hwnd), WM_USER + 113 /*PSM_PRESSBUTTON*/, 2 /*PSBTN_FINISH*/, 0);
                }
            }
        } else if (hSessList) {
            LRESULT cnt = SendMessageA(hSessList, LB_GETCOUNT, 0, 0);
            if (cnt > 0) {
                SendMessageA(hSessList, LB_SETCURSEL, 0, 0);
                int lid = GetDlgCtrlID(hSessList);
                SendMessageA(hwnd, WM_COMMAND, MAKEWPARAM(lid, LBN_SELCHANGE), (LPARAM)hSessList);
                if (hJoinName) {
                    SendMessageA(hJoinName, WM_SETTEXT, 0, (LPARAM)"Join");
                }
                ctx->page71Done = 1;
                re_log("[HEADLESS-NET] Page 71 -> selected session 0 (cnt=%ld) + Finish", (long)cnt);
                PostMessageA(GetParent(hwnd), WM_USER + 113 /*PSM_PRESSBUTTON*/, 2 /*PSBTN_FINISH*/, 0);
            }
        }
    }
    return TRUE;
}

static BOOL CALLBACK NetWizardEnumProc(HWND hwnd, LPARAM lParam)
{
    NetWizardDriverCtx *ctx = (NetWizardDriverCtx *)lParam;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != ctx->processId) return TRUE;

    char cls[64] = {0};
    GetClassNameA(hwnd, cls, sizeof(cls));
    char title[128] = {0};
    GetWindowTextA(hwnd, title, sizeof(title));

    if (strcmp(cls, "#32770") != 0) return TRUE;

    // DirectPlay TCP/IP "Locate Session" dialog (dpwsockx.dll)
    if (strstr(title, "Locate") != NULL || strstr(title, "TCP/IP") != NULL) {
        if (hwnd != ctx->lastLocateHwnd) {
            HWND hEdit = FindWindowExA(hwnd, NULL, "Edit", NULL);
            if (hEdit) {
                SendMessageA(hEdit, WM_SETTEXT, 0, (LPARAM)"127.0.0.1");
                ctx->lastLocateHwnd = hwnd;
                re_log("[HEADLESS-NET] Locate Session ('%s') -> 127.0.0.1 + OK", title);
                PostMessageA(hwnd, WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), 0);
            }
        }
        return TRUE;
    }

    EnumChildWindows(hwnd, NetWizardEnumChildProc, lParam);
    return TRUE;
}

static DWORD WINAPI NetWizardDriverThread(LPVOID arg)
{
    NetWizardDriverCtx *ctx = (NetWizardDriverCtx *)arg;
    while (!ctx->stop) {
        EnumWindows(NetWizardEnumProc, (LPARAM)ctx);
        Sleep(50);
    }
    return 0;
}

static INT_PTR WINAPI Headless_PropertySheetA(const void *lppsph)
{
    if (!g_real_PropertySheetA) {
        HMODULE hCom = GetModuleHandleA("COMCTL32.dll");
        if (!hCom) hCom = LoadLibraryA("COMCTL32.dll");
        if (hCom) {
            g_real_PropertySheetA = (PFN_PropertySheetA)(void *)GetProcAddress(hCom, "PropertySheetA");
        }
    }
    if (!g_real_PropertySheetA) return -1;

    const char *role = getenv("STRAT_RE_NET_ROLE");
    if (!role || !*role) {
        return g_real_PropertySheetA(lppsph);
    }
    NetWizardDriverCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.processId = GetCurrentProcessId();
    ctx.isHost = (_stricmp(role, "HOST") == 0) ? 1 : 0;
    re_log("[HEADLESS-NET] Starting PropertySheetA driver (role=%s)", role);
    HANDLE hThr = CreateThread(NULL, 0, NetWizardDriverThread, &ctx, 0, NULL);
    INT_PTR res = g_real_PropertySheetA(lppsph);
    ctx.stop = 1;
    if (hThr) {
        WaitForSingleObject(hThr, 2000);
        CloseHandle(hThr);
    }
    re_log("[HEADLESS-NET] PropertySheetA returned %Id", res);
    return res;
}

static HRESULT WINAPI Headless_DirectPlayCreate(
    const void *lpGUID, void **lplpDP, void *pUnk)
{
    if (!g_real_DirectPlayCreate) {
        HMODULE hDp = GetModuleHandleA("DPLAYX.dll");
        if (!hDp) hDp = LoadLibraryA("DPLAYX.dll");
        if (hDp) {
            g_real_DirectPlayCreate = (PFN_DirectPlayCreate)(void *)GetProcAddress(hDp, "DirectPlayCreate");
        }
    }
    if (!g_real_DirectPlayCreate) return E_FAIL;
    HRESULT hr = g_real_DirectPlayCreate(lpGUID, lplpDP, pUnk);
    re_log("[HEADLESS-NET] DirectPlayCreate hr=0x%08lx ptr=%p", (unsigned long)hr, lplpDP ? *lplpDP : NULL);
    if (SUCCEEDED(hr) && lplpDP && *lplpDP) {
        InitWrappedDPVtbls();
        WrappedDP *w1 = AllocWrappedDP(*lplpDP, 0);
        if (w1) *lplpDP = w1;
    }
    return hr;
}

// ============================================================================
// Win32 Window / Input / Timer Interception Hooks
// ============================================================================
static void ForceHeadlessEngineFlags(void)
{
    // Disable cutscenes/FMVs and software cursor worker thread
    *(uint8_t *)(uintptr_t)0x005b78cc = 0; // g_bCutscenesEnabled_5b78cc
    *(int32_t *)(uintptr_t)0x00544e90 = 0; // g_dwCutscenesConfig_544e90
    *(int32_t *)(uintptr_t)0x0054557c = 0; // g_CmdSwitchFlag_54557c (software cursor off)
}

static LRESULT CALLBACK Headless_DummyWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProcA(hWnd, uMsg, wParam, lParam);
}

static HWND WINAPI Headless_CreateWindowExA(
    DWORD dwExStyle, LPCSTR lpClassName, LPCSTR lpWindowName, DWORD dwStyle,
    int X, int Y, int nWidth, int nHeight,
    HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam)
{
    (void)dwExStyle; (void)lpClassName; (void)lpWindowName; (void)dwStyle;
    (void)X; (void)Y; (void)nWidth; (void)nHeight;
    (void)hWndParent; (void)hMenu; (void)hInstance; (void)lpParam;

    ForceHeadlessEngineFlags();

    // Create an invisible message-only or hidden dummy window with DefWindowProcA
    // so no WM_ACTIVATEAPP / WM_SIZE / WM_DISPLAYCHANGE messages fire into the
    // game's D3DApp_WndProc during headless startup.
    static ATOM s_dummyAtom = 0;
    if (s_dummyAtom == 0) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc   = Headless_DummyWndProc;
        wc.hInstance     = GetModuleHandleA(NULL);
        wc.lpszClassName = "StratHeadlessDummyWnd";
        s_dummyAtom = g_real_RegisterClassA ? g_real_RegisterClassA(&wc) : RegisterClassA(&wc);
    }
    PFN_CreateWindowExA fn = g_real_CreateWindowExA ? g_real_CreateWindowExA : &CreateWindowExA;
    HWND hwnd = fn(
        0, "StratHeadlessDummyWnd", "StratHeadless", WS_POPUP,
        0, 0, 640, 480, HWND_MESSAGE, NULL, GetModuleHandleA(NULL), NULL);
    if (!hwnd) {
        hwnd = fn(
            0, "StratHeadlessDummyWnd", "StratHeadless", WS_POPUP,
            0, 0, 640, 480, NULL, NULL, GetModuleHandleA(NULL), NULL);
    }
    if (!hwnd) {
        hwnd = (HWND)(uintptr_t)0x12340001u;
    }
    if (g_game_hwnd == NULL) g_game_hwnd = hwnd;
    return hwnd;
}

static BOOL WINAPI Headless_ShowWindow(HWND hWnd, int nCmdShow)
{
    (void)hWnd; (void)nCmdShow;
    return TRUE;
}

static BOOL WINAPI Headless_UpdateWindow(HWND hWnd)
{
    (void)hWnd;
    return TRUE;
}

static HWND WINAPI Headless_SetFocus(HWND hWnd)
{
    return hWnd;
}

static BOOL WINAPI Headless_SetForegroundWindow(HWND hWnd)
{
    (void)hWnd;
    return TRUE;
}

static HWND WINAPI Headless_GetActiveWindow(void)
{
    return g_game_hwnd;
}

static HWND WINAPI Headless_GetForegroundWindow(void)
{
    return g_game_hwnd;
}

static HWND WINAPI Headless_GetFocus(void)
{
    return g_game_hwnd;
}

static BOOL WINAPI Headless_IsIconic(HWND hWnd)
{
    (void)hWnd;
    return FALSE;
}

static BOOL WINAPI Headless_SetWindowPos(
    HWND hWnd, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags)
{
    (void)hWnd; (void)hWndInsertAfter; (void)X; (void)Y; (void)cx; (void)cy; (void)uFlags;
    return TRUE;
}

typedef LONG (WINAPI *PFN_SetWindowLongA)(HWND, int, LONG);
static PFN_SetWindowLongA   g_real_SetWindowLongA   = NULL;

static LONG WINAPI Headless_SetWindowLongA(HWND hWnd, int nIndex, LONG dwNewLong)
{
    if (hWnd != g_game_hwnd && g_real_SetWindowLongA) {
        return g_real_SetWindowLongA(hWnd, nIndex, dwNewLong);
    }
    (void)nIndex;
    return dwNewLong;
}

static BOOL WINAPI Headless_DestroyWindow(HWND hWnd)
{
    (void)hWnd;
    return TRUE;
}

static BOOL WINAPI Headless_MoveWindow(
    HWND hWnd, int X, int Y, int nWidth, int nHeight, BOOL bRepaint)
{
    (void)hWnd; (void)X; (void)Y; (void)nWidth; (void)nHeight; (void)bRepaint;
    return TRUE;
}

static int WINAPI Headless_ShowCursor(BOOL bShow)
{
    // Return -1 when hiding and 0 when showing so while(ShowCursor(...) ...) loops terminate in 1 step
    return bShow ? 0 : -1;
}

static HCURSOR WINAPI Headless_SetCursor(HCURSOR hCursor)
{
    return hCursor;
}

static BOOL WINAPI Headless_ClipCursor(const RECT *lpRect)
{
    (void)lpRect;
    return TRUE;
}

static BOOL WINAPI Headless_GetClientRect(HWND hWnd, LPRECT lpRect)
{
    (void)hWnd;
    if (lpRect) {
        lpRect->left   = 0;
        lpRect->top    = 0;
        lpRect->right  = (LONG)g_headless_mode_w;
        lpRect->bottom = (LONG)g_headless_mode_h;
    }
    return TRUE;
}

static BOOL WINAPI Headless_GetWindowRect(HWND hWnd, LPRECT lpRect)
{
    return Headless_GetClientRect(hWnd, lpRect);
}

static BOOL WINAPI Headless_ClientToScreen(HWND hWnd, LPPOINT lpPoint)
{
    (void)hWnd; (void)lpPoint;
    return TRUE;
}

static BOOL WINAPI Headless_ScreenToClient(HWND hWnd, LPPOINT lpPoint)
{
    (void)hWnd; (void)lpPoint;
    return TRUE;
}

static int WINAPI Headless_MessageBoxA(
    HWND hWnd, LPCSTR lpText, LPCSTR lpCaption, UINT uType)
{
    (void)hWnd;
    re_log("[HEADLESS] MessageBoxA [%s]: %s (uType=0x%x)",
           lpCaption ? lpCaption : "", lpText ? lpText : "", (unsigned)uType);
    if ((uType & 0x0Fu) == MB_YESNO || (uType & 0x0Fu) == MB_YESNOCANCEL) {
        return IDYES;
    }
    return IDOK;
}

typedef void (WINAPI *PFN_Sleep)(DWORD);
static PFN_Sleep g_real_Sleep = NULL;

static uint32_t g_net_time_spin = 0;

static void WINAPI Headless_Sleep(DWORD dwMilliseconds)
{
    if (getenv("STRAT_RE_NET_ROLE")) {
        if (!g_real_Sleep) {
            g_real_Sleep = (PFN_Sleep)(void *)GetProcAddress(GetModuleHandleA("KERNEL32.dll"), "Sleep");
        }
        if (dwMilliseconds >= 10) {
            if (g_real_Sleep) g_real_Sleep(10);
            if (GetCurrentThreadId() == g_headless_main_tid) {
                g_headless_time_ms += dwMilliseconds;
            }
        }
        return;
    }
    (void)dwMilliseconds;
    // Complete no-op in headless mode (skips 800ms/1000ms startup and shutdown delays)
}

static DWORD WINAPI Headless_timeGetTime(void)
{
    static int s_net_role = -1;
    if (s_net_role < 0) s_net_role = getenv("STRAT_RE_NET_ROLE") ? 1 : 0;
    if (s_net_role && (++g_net_time_spin & 0xFFFFu) == 0) {
        g_headless_time_ms++;
    }
    return g_headless_time_ms;
}

static DWORD WINAPI Headless_GetTickCount(void)
{
    return Headless_timeGetTime();
}

// 140l-8: CRT clock() on the same virtual time. VC6 clock() 0x0052a020 (asm 0052a020..063)
// returns wall milliseconds since the _ftime the CRT startup stored at 0x005f0168/0x005f016c
// (0x0052a070); its _ftime 0x00530850 reads CALL [0x00600650] = KERNEL32 GetLocalTime. With
// wall time the dialog blink/click timers (dialogs.cpp blinkTime/clickTime, screens.cpp,
// mpsetup.cpp) depended on how fast a pass ran, so render hashes flipped under load.
// Headless returns "virtual ms since the sim started" instead: the 1998 function is replaced
// by a JMP (PatchOriginalIATRange) and crt_clock goes through g_crt_clock_override, so
// all three passes read the same value at the same frame. kHeadlessClockEpochMs is the
// initial g_headless_time_ms, so the first reading is 0 like a fresh process.
static const DWORD kHeadlessClockEpochMs = 10000;

static int32_t __cdecl Headless_clock(void)
{
    return (int32_t)(g_headless_time_ms - kHeadlessClockEpochMs);
}

// ============================================================================
// Frame mode + input scripts (docs/plans/headless_verification_plan.md, H1 / step 2)
// ============================================================================
// STRAT_RE_HEADLESS_FRAME=1 (STRAT_RE_HEADLESS_INPUT=<file> implies it): after the mission is
// launched the private Clock_MissionTick loop is NOT used. The PeekMessage hook returns and the
// game's own WinMain loop (0x00424592: FK_FrameStep, joystick poll, FastMouse step,
// PeekMessage/Translate/Dispatch, then the frame function -> Render_MasterFrameUpdate 0x004d0350)
// runs every frame, rendering into the null backend. One frame ends at the PeekMessage call
// that answers FALSE (end of the message drain); the next call starts the next frame:
// time += 32 ms, the trace line of the frame just finished is written, and the script events
// of the new frame are queued. STRAT_RE_HEADLESS_SIM=<n> is then the number of frames.
//
// Input is delivered the way Windows does it: each queued message is handed out by one
// PeekMessage call, and right before that the game's WH_KEYBOARD / WH_MOUSE hook procs
// (FastKey 0x4e0430, the d3dapp hook 0x00428750, FastMouse 0x4e0e70; captured from
// SetWindowsHookExA and chained through CallNextHookEx like the OS) get the arguments the OS
// would pass. DispatchMessageA hands script messages to the game's window procedure (captured
// from RegisterClassA); all other messages keep the dummy window. In EVERY headless run
// GetAsyncKeyState now answers from the script key state (before, it read the real keyboard,
// so a key held during a run could change the result) and SetCursorPos no longer moves the
// real cursor.
//
// Script: one event per line, "<frame> <verb> <args>", '#' starts a comment, frames ascending.
//   <f> key <vk> down|up [ext]     vk decimal or 0x hex; ext = extended key (lParam bit 24)
//   <f> char <c>|<code>            WM_CHAR (one printable char, or a decimal / 0x code)
//   <f> mouse <x> <y>              WM_MOUSEMOVE
//   <f> ldown|lup|rdown|rup|mdown|mup <x> <y>
// tools/scripts/headless_monkey.py writes seeded random scripts in this format.

static int  g_frame_mode    = 0;
static int  g_frame_index   = 0;   // frames completed since the mission launch

extern "C" int HeadlessSim_GetFrameCount(void)
{
    return g_frame_index;
}
static int  g_frame_drained = 1;   // last PeekMessage answered FALSE -> next call = new frame
static int  g_frame_trace   = 0;   // g_strat_tick_trace as configured (held at 0 in between)
static char g_input_path[MAX_PATH] = "";

struct HeadlessInputEvent {
    int      frame;
    UINT     msg;
    uint32_t a;     // vk / char / x
    uint32_t b;     // y
    int      ext;
};
static HeadlessInputEvent *g_input_events = NULL;
static int g_input_count = 0;
static int g_input_next  = 0;

static const DWORD kScriptMsgMarker = 0x5c121e7u;   // MSG.time of every script message
static MSG     g_msg_queue[64];
static int     g_msg_head = 0, g_msg_tail = 0;
static uint8_t g_async_down[256];
static int     g_cursor_x = 320, g_cursor_y = 240;
static WNDPROC g_game_wndproc = NULL;


// --- captured hook chain (the OS calls the newest first) ---
struct HeadlessHook { int idHook; HOOKPROC proc; int active; };
static HeadlessHook g_hooks[16];
static int g_hook_count = 0;
static const uintptr_t kFakeHookBase = 0x7e570000u;

static HHOOK WINAPI Headless_SetWindowsHookExA(int idHook, HOOKPROC lpfn, HINSTANCE hmod, DWORD tid)
{
    (void)hmod; (void)tid;
    if (g_hook_count >= (int)(sizeof(g_hooks) / sizeof(g_hooks[0])) || lpfn == NULL)
        return NULL;
    g_hooks[g_hook_count].idHook = idHook;
    g_hooks[g_hook_count].proc   = lpfn;
    g_hooks[g_hook_count].active = 1;
    re_log("[HEADLESS] SetWindowsHookExA(id=%d, proc=%p) captured as hook %d", idHook, (void *)lpfn, g_hook_count);
    g_hook_count++;
    return (HHOOK)(kFakeHookBase + (uintptr_t)g_hook_count);   // index + 1
}

static int FakeHookIndex(HHOOK h)
{
    uintptr_t v = (uintptr_t)h;
    if (v <= kFakeHookBase || v > kFakeHookBase + (uintptr_t)g_hook_count) return -1;
    return (int)(v - kFakeHookBase) - 1;
}

static BOOL WINAPI Headless_UnhookWindowsHookEx(HHOOK h)
{
    int i = FakeHookIndex(h);
    if (i < 0) return FALSE;
    g_hooks[i].active = 0;
    return TRUE;
}

// The newest active hook of idHook below index 'below' (exclusive), like the OS chain.
static LRESULT CallHookChainFrom(int idHook, int below, int code, WPARAM w, LPARAM l)
{
    for (int i = below - 1; i >= 0; --i) {
        if (g_hooks[i].active && g_hooks[i].idHook == idHook)
            return g_hooks[i].proc(code, w, l);
    }
    return 0;
}

static LRESULT WINAPI Headless_CallNextHookEx(HHOOK h, int code, WPARAM w, LPARAM l)
{
    int i = FakeHookIndex(h);
    if (i < 0) return 0;
    return CallHookChainFrom(g_hooks[i].idHook, i, code, w, l);
}

static SHORT WINAPI Headless_GetAsyncKeyState(int vk)
{
    return (vk >= 0 && vk < 256 && g_async_down[vk]) ? (SHORT)0x8000 : (SHORT)0;
}

static BOOL WINAPI Headless_SetCursorPos(int x, int y)
{
    g_cursor_x = x;
    g_cursor_y = y;
    return TRUE;
}

static ATOM WINAPI Headless_RegisterClassA(const WNDCLASSA *wc)
{
    if (wc && wc->lpfnWndProc && g_game_wndproc == NULL &&
        wc->lpszClassName && ((uintptr_t)wc->lpszClassName >> 16) != 0 &&
        strcmp(wc->lpszClassName, "StratHeadlessDummyWnd") != 0) {
        g_game_wndproc = wc->lpfnWndProc;
    }
    return g_real_RegisterClassA ? g_real_RegisterClassA(wc) : 0;
}

static int IsScriptMessage(const MSG *m)
{
    return m && m->time == kScriptMsgMarker;
}

static BOOL WINAPI Headless_TranslateMessage(const MSG *m)
{
    if (IsScriptMessage(m)) return FALSE;   // WM_CHAR comes from the script explicitly
    return g_real_TranslateMessage ? g_real_TranslateMessage(m) : FALSE;
}

static LRESULT WINAPI Headless_DispatchMessageA(const MSG *m)
{
    if (IsScriptMessage(m))
        return g_game_wndproc ? CallWindowProcA(g_game_wndproc, m->hwnd, m->message, m->wParam, m->lParam) : 0;
    return g_real_DispatchMessageA ? g_real_DispatchMessageA(m) : 0;
}

static int LoadInputScript(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        re_log("[HEADLESS] input script '%s' not found", path);
        return 0;
    }
    int cap = 1024;
    g_input_events = (HeadlessInputEvent *)malloc(sizeof(HeadlessInputEvent) * cap);
    char line[256];
    int lineNo = 0, bad = 0, lastFrame = 0;
    while (fgets(line, sizeof line, f)) {
        lineNo++;
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        char verb[32] = "", a1[64] = "", a2[64] = "", a3[64] = "";
        int frame = 0;
        int n = sscanf(line, "%d %31s %63s %63s %63s", &frame, verb, a1, a2, a3);
        if (n <= 0) continue;
        HeadlessInputEvent e;
        memset(&e, 0, sizeof e);
        e.frame = frame;
        if (n >= 4 && strcmp(verb, "key") == 0) {
            e.a = (uint32_t)strtoul(a1, NULL, 0) & 0xff;
            if (strcmp(a2, "down") == 0) e.msg = WM_KEYDOWN;
            else if (strcmp(a2, "up") == 0) e.msg = WM_KEYUP;
            e.ext = (n >= 5 && strcmp(a3, "ext") == 0);
        } else if (n >= 3 && strcmp(verb, "char") == 0) {
            e.msg = WM_CHAR;
            e.a = (a1[1] == 0) ? (uint8_t)a1[0] : ((uint32_t)strtoul(a1, NULL, 0) & 0xff);
        } else if (n >= 4) {
            e.a = (uint32_t)strtoul(a1, NULL, 0);
            e.b = (uint32_t)strtoul(a2, NULL, 0);
            if      (strcmp(verb, "mouse") == 0) e.msg = WM_MOUSEMOVE;
            else if (strcmp(verb, "ldown") == 0) e.msg = WM_LBUTTONDOWN;
            else if (strcmp(verb, "lup")   == 0) e.msg = WM_LBUTTONUP;
            else if (strcmp(verb, "rdown") == 0) e.msg = WM_RBUTTONDOWN;
            else if (strcmp(verb, "rup")   == 0) e.msg = WM_RBUTTONUP;
            else if (strcmp(verb, "mdown") == 0) e.msg = WM_MBUTTONDOWN;
            else if (strcmp(verb, "mup")   == 0) e.msg = WM_MBUTTONUP;
        }
        if (e.msg == 0 || frame < lastFrame) {
            re_log("[HEADLESS] input script line %d ignored (unknown verb or frame out of order)", lineNo);
            bad++;
            continue;
        }
        lastFrame = frame;
        if (g_input_count == cap) {
            cap *= 2;
            g_input_events = (HeadlessInputEvent *)realloc(g_input_events, sizeof(HeadlessInputEvent) * cap);
        }
        g_input_events[g_input_count++] = e;
    }
    fclose(f);
    re_log("[HEADLESS] input script '%s': %d events, %d bad lines", path, g_input_count, bad);
    return 1;
}

static void QueueMessage(UINT msg, WPARAM w, LPARAM l)
{
    int n = (int)(sizeof(g_msg_queue) / sizeof(g_msg_queue[0]));
    int next = (g_msg_tail + 1) % n;
    if (next == g_msg_head) return;   // full (64 per frame is far above any script): drop
    MSG *m = &g_msg_queue[g_msg_tail];
    memset(m, 0, sizeof *m);
    m->hwnd = g_game_hwnd;
    m->message = msg;
    m->wParam = w;
    m->lParam = l;
    m->time = kScriptMsgMarker;
    m->pt.x = g_cursor_x;
    m->pt.y = g_cursor_y;
    g_msg_tail = next;
}

static void QueueScriptEventsForFrame(int frame)
{
    while (g_input_next < g_input_count && g_input_events[g_input_next].frame <= frame) {
        const HeadlessInputEvent &e = g_input_events[g_input_next++];
        if (e.msg == WM_KEYDOWN || e.msg == WM_KEYUP) {
            uint32_t scan = MapVirtualKeyA(e.a, 0) & 0xff;
            uint32_t l = 1u | (scan << 16) | (e.ext ? 0x01000000u : 0u);
            if (e.msg == WM_KEYUP) l |= 0xC0000000u;          // previous state + transition
            else if (g_async_down[e.a]) l |= 0x40000000u;     // auto-repeat
            QueueMessage(e.msg, e.a, (LPARAM)l);
        } else if (e.msg == WM_CHAR) {
            QueueMessage(WM_CHAR, e.a, 1);
        } else {
            WPARAM keys = 0;
            if (g_async_down[VK_LBUTTON]) keys |= MK_LBUTTON;
            if (g_async_down[VK_RBUTTON]) keys |= MK_RBUTTON;
            if (g_async_down[VK_MBUTTON]) keys |= MK_MBUTTON;
            QueueMessage(e.msg, keys, MAKELPARAM((WORD)e.a, (WORD)e.b));
        }
    }
}

// A queued message is being handed out: update the async key state and run the hook
// procs the OS runs for it, in the OS order (hooks first, then the message itself).
static void DeliverHooksFor(const MSG *m)
{
    switch (m->message) {
    case WM_KEYDOWN:     g_async_down[m->wParam & 0xff] = 1; break;
    case WM_KEYUP:       g_async_down[m->wParam & 0xff] = 0; break;
    case WM_LBUTTONDOWN: g_async_down[VK_LBUTTON] = 1; break;
    case WM_LBUTTONUP:   g_async_down[VK_LBUTTON] = 0; break;
    case WM_RBUTTONDOWN: g_async_down[VK_RBUTTON] = 1; break;
    case WM_RBUTTONUP:   g_async_down[VK_RBUTTON] = 0; break;
    case WM_MBUTTONDOWN: g_async_down[VK_MBUTTON] = 1; break;
    case WM_MBUTTONUP:   g_async_down[VK_MBUTTON] = 0; break;
    default: break;
    }
    if (m->message == WM_KEYDOWN || m->message == WM_KEYUP) {
        CallHookChainFrom(WH_KEYBOARD, g_hook_count, HC_ACTION, m->wParam, m->lParam);
    } else if (m->message >= WM_MOUSEFIRST && m->message <= WM_MBUTTONDBLCLK) {
        g_cursor_x = (int)(int16_t)LOWORD(m->lParam);
        g_cursor_y = (int)(int16_t)HIWORD(m->lParam);
        MOUSEHOOKSTRUCT hs;
        memset(&hs, 0, sizeof hs);
        hs.pt.x = g_cursor_x;
        hs.pt.y = g_cursor_y;
        hs.hwnd = m->hwnd;
        hs.wHitTestCode = HTCLIENT;
        CallHookChainFrom(WH_MOUSE, g_hook_count, HC_ACTION, m->message, (LPARAM)&hs);
    }
}

// Menu mode (plan step 3): STRAT_RE_HEADLESS_MIS=menu launches no mission; frame mode then runs
// the game's own menu loop from the main menu, driven by the input script.
// STRAT_RE_HEADLESS_MENU_DUMP=<file> writes every menu page and widget parsed from menu.bin
// (MenuScript_ParseMenuPagesAndWidgets 0x004ef300: page list g_MenuPageRoot 0x005b7bd8,
// MenuPage {index +0x00, next +0x18, firstWidget +0x20}, CMenuWidget (sprite.h) {type +0x05,
// enabled +0x11, text +0x0c, x +0x20, y +0x24, rectX +0x28, rectY +0x2c, renderedWidth
// +0x30, renderedHeight +0x34, callback +0x38, next +0x3c}) as TSV, once, when the menu
// engine is up. Raw fields only: which of x/y/rect* is the click box is for the script
// generator to establish.
static int  g_menu_mode = 0;
static char g_menu_dump_path[MAX_PATH] = "";

static void Headless_DumpMenu(void)
{
    if (!g_menu_dump_path[0]) return;
    FILE *f = fopen(g_menu_dump_path, "w");
    if (!f) {
        re_log("[HEADLESS] menu dump: cannot write '%s'", g_menu_dump_path);
        return;
    }
    fprintf(f, "page\twidget\taddr\ttype\tenabled\tx\ty\trectX\trectY\twidth\theight\tcallback\ttext\n");
    int nPages = 0, nWidgets = 0;
    const uint8_t *page = *(const uint8_t *const *)(uintptr_t)0x005b7bd8;
    while (page != NULL && nPages < 1000) {
        int32_t pageIndex = *(const int32_t *)(page + 0x00);
        const uint8_t *w = *(const uint8_t *const *)(page + 0x20);
        int k = 0;
        while (w != NULL && k < 1000) {
            const char *text = *(const char *const *)(w + 0x0c);
            char clean[96] = "";
            if (text != NULL && !IsBadStringPtrA(text, 96)) {
                int j = 0;
                for (; j < 95 && text[j]; ++j)
                    clean[j] = (text[j] == '\t' || text[j] == '\n' || text[j] == '\r') ? ' ' : text[j];
                clean[j] = 0;
            }
            fprintf(f, "%d\t%d\t%08x\t%u\t%u\t%d\t%d\t%d\t%d\t%d\t%d\t%08x\t%s\n",
                    pageIndex, k, (unsigned)(uintptr_t)w, (unsigned)w[0x05], (unsigned)w[0x11],
                    *(const int32_t *)(w + 0x20), *(const int32_t *)(w + 0x24),
                    *(const int32_t *)(w + 0x28), *(const int32_t *)(w + 0x2c),
                    *(const int32_t *)(w + 0x30), *(const int32_t *)(w + 0x34),
                    *(const uint32_t *)(w + 0x38), clean);
            w = *(const uint8_t *const *)(w + 0x3c);
            k++;
            nWidgets++;
        }
        page = *(const uint8_t *const *)(page + 0x18);
        nPages++;
    }
    // The main screen is not a menu.bin page: its four bitmap buttons are CMainMenuButton records
    // (menu.cpp) behind g_pMainMenuButtons_5b7fec, laid out by InitMainMenuButtons 0x00509a50 from
    // their sprite frames. Rows with page -1: widget = slot, type = id (+0x00: 1..4 = choice of
    // UpdateMainMenuLoop 0x00509850), enabled = (+0x18 no_cd_variant == 0, the hit-test gate of
    // 0x509f31), x/y = rect x0/y0 (+0x20/+0x24), rectX/rectY = rect x1/y1 (+0x28/+0x2c). The
    // hover test at 0x5096a0 is strict on all four sides: x0 < x < x1, y0 < y < y1.
    int nMain = 0;
    const uint8_t *const *mainBtns = *(const uint8_t *const *const *)(uintptr_t)0x005b7fec;
    if (mainBtns != NULL && !IsBadReadPtr(mainBtns, 4 * sizeof(void *))) {
        for (int i = 0; i < 4; ++i) {
            const uint8_t *b = mainBtns[i];
            if (b == NULL || IsBadReadPtr(b, 0x30)) continue;
            fprintf(f, "-1\t%d\t%08x\t%u\t%u\t%d\t%d\t%d\t%d\t0\t0\t00000000\tmain button %u\n",
                    i, (unsigned)(uintptr_t)b, (unsigned)b[0x00], (unsigned)(b[0x18] == 0),
                    *(const int32_t *)(b + 0x20), *(const int32_t *)(b + 0x24),
                    *(const int32_t *)(b + 0x28), *(const int32_t *)(b + 0x2c), (unsigned)b[0x00]);
            nMain++;
        }
    }
    fclose(f);
    re_log("[HEADLESS] menu dump '%s': %d pages, %d widgets, %d main buttons", g_menu_dump_path, nPages,
           nWidgets, nMain);
}

// ============================================================================
// Headless Mission Launcher & Tight Simulation Loop
// ============================================================================
#ifdef STRAT_STANDALONE
#define HEADLESS_FN(type, addr) ((type)(uintptr_t)RE_CONCAT(strat_re_callee_, addr))
#else
#define HEADLESS_FN(type, addr) ((type)(uintptr_t)(addr))
#endif

static void Headless_LaunchMission(void)
{
    ForceHeadlessEngineFlags();

    // Seed CRT rand deterministically before world & script init (entry points 0 and 1)
    uint32_t seedVal = (g_strat_seed_pending || g_strat_seed_value != 0) ? g_strat_seed_value : 1u;
    crt_srand(seedVal);

    // Check mission spec:
    //   "campaign:<biomeId>" or "biome:<biomeId>" -> Campaign preset (g_nGameType_5b9a1c = 1)
    //   "single:<valley>:<mission>" or "greyvale" (default) -> Single Mission via CMultiplayerSetupScreen
    int biomeId = -1;
    int valleyIdx = 0;
    int missionIdx = 0;
    bool isCampaign = false;

    if (strncmp(g_headless_mission, "campaign:", 9) == 0) {
        biomeId = atoi(g_headless_mission + 9);
        isCampaign = true;
    } else if (strncmp(g_headless_mission, "biome:", 6) == 0) {
        biomeId = atoi(g_headless_mission + 6);
        isCampaign = true;
    } else if (strncmp(g_headless_mission, "single:", 7) == 0) {
        const char *p = g_headless_mission + 7;
        valleyIdx = atoi(p);
        const char *colon = strchr(p, ':');
        if (colon) {
            missionIdx = atoi(colon + 1);
        }
    }

    if (isCampaign) {
        if (biomeId < 0) biomeId = 1;
        re_log("[HEADLESS] Launching campaign biome preset %d (seed=0x%08x)", biomeId, seedVal);
        typedef void *(__attribute__((thiscall)) *StatsCtorFn)(void *);
        typedef void  (__attribute__((thiscall)) *StatsDtorFn)(void *);
        StatsCtorFn fnStatsCtor = HEADLESS_FN(StatsCtorFn, 0x005194d0);
        StatsDtorFn fnStatsDtor = HEADLESS_FN(StatsDtorFn, 0x00519560);
        void *oldStats = *(void **)(uintptr_t)0x005bc4a8;
        if (oldStats != NULL) {
            fnStatsDtor(oldStats);
            crt_free(oldStats);
            *(void **)(uintptr_t)0x005bc4a8 = NULL;
        }
        void *statsMem = crt_operator_new(0x74);
        *(void **)(uintptr_t)0x005bc4a8 = statsMem ? fnStatsCtor(statsMem) : NULL;
        *(int32_t *)(uintptr_t)0x005b9a1c = 1; // g_nGameType_5b9a1c = 1 (Campaign)
        *(int32_t *)(uintptr_t)0x00574b34 = 0; // g_IsSinglePlayerCustom_574b34 = 0
        *(int32_t *)(uintptr_t)0x00574b38 = 0; // g_IsMultiplayer_574b38 = 0
        *(uint8_t *)(uintptr_t)0x005b9cd0 = 0; // g_bInGameActive_5b9cd0 = 0
        *(int16_t *)(uintptr_t)0x005bb400 = (int16_t)biomeId; // g_wCurrentBiomeId
    } else {
        re_log("[HEADLESS] Launching single mission '%s' (valley=%d, mission=%d, seed=0x%08x)",
               g_headless_mission, valleyIdx, missionIdx, seedVal);

        typedef void *(__attribute__((thiscall)) *MpConstructFn)(void *, int32_t, int32_t);
        typedef void  (__attribute__((thiscall)) *MpInitControlsFn)(void *);
        typedef void  (__attribute__((thiscall)) *MpLoadValleyFn)(void *, const char *, int32_t);
        typedef void  (__attribute__((thiscall)) *MpInitSlotsFn)(void *, int32_t);
        typedef void  (__attribute__((thiscall)) *MpValidateLaunchFn)(void *);
        typedef void  (__attribute__((thiscall)) *MpDestructFn)(void *);

        MpConstructFn      fnCtor     = HEADLESS_FN(MpConstructFn,      0x0050ff50);
        MpInitControlsFn   fnInitCtrl = HEADLESS_FN(MpInitControlsFn,   0x005110a0);
        MpLoadValleyFn     fnLoadVal  = HEADLESS_FN(MpLoadValleyFn,     0x00516690);
        MpInitSlotsFn      fnInitSlot = HEADLESS_FN(MpInitSlotsFn,      0x00516790);
        MpValidateLaunchFn fnLaunch   = HEADLESS_FN(MpValidateLaunchFn, 0x005158b0);
        MpDestructFn       fnDtor     = HEADLESS_FN(MpDestructFn,       0x00510970);

        uint8_t *pSetup = (uint8_t *)crt_operator_new(0x2dc8);
        memset(pSetup, 0, 0x2dc8);
        fnCtor(pSetup, -1, 1);
        fnInitCtrl(pSetup);

        if (valleyIdx != 0 || missionIdx != 0) {
            *(int32_t *)(pSetup + 0x34) = valleyIdx; // m_nValleyIndex
            *(int32_t *)(pSetup + 0x40 + valleyIdx * 4) = missionIdx; // m_anValleySelectedMission
            fnLoadVal(pSetup, (const char *)(uintptr_t)0x0054a114, valleyIdx); // "single"
            fnInitSlot(pSetup, missionIdx);
            memcpy(pSetup + 0x3a8, pSetup + 0xff8, 4 * 0x314); // m_aCurrentForts <- m_aDefaultForts
        }

        // Re-seed right before ValidateAndLaunchGame + 0x004260a0
        crt_srand(seedVal);
        fnLaunch(pSetup);
        fnDtor(pSetup);
        crt_free(pSetup);
    }

    // Re-seed right before 0x004260a0 (Explore_InitGameWorld / LoadWorldEnvironmentAndInitializeAI)
    crt_srand(seedVal);
    ForceHeadlessEngineFlags();

    typedef void (__cdecl *Start3DGameFn)(void);
    HEADLESS_FN(Start3DGameFn, 0x004260a0)();
}

static DWORD g_wall_start = 0;

static void Headless_LaunchAndSeed(void)
{
    g_wall_start = g_real_GetTickCount ? g_real_GetTickCount() : 0;

    Headless_LaunchMission();

    // Seed once at start of tick 1 (consumed identically in hooks-OFF and hooks-ON)
    if (!g_strat_seed_pending && g_strat_seed_value == 0) {
        g_strat_seed_value = 1u;
        g_strat_seed_pending = 1;
    }
    Strat_SeedOnce();
}

// Frame mode: write the trace line of the frame that just ended (the rebuilt Clock_MissionTick
// emits nothing because g_strat_tick_trace is held at 0, exactly as in the tick loop below).
static void Headless_FrameTrace(void)
{
    if (g_frame_trace > 0) {
        g_strat_tick_trace = g_frame_trace;
        Strat_TickTrace();
        g_strat_tick_trace = 0;
    }
}

static void Headless_FinishFrameMode(void)
{
    Headless_DumpMenu();   // at the end, so the rendered widget sizes (+0x30/+0x34) are filled
    DWORD wallEnd = g_real_GetTickCount ? g_real_GetTickCount() : 0;
    uint32_t finalTick = *(uint32_t *)(uintptr_t)0x005bd938; // g_TickCounter
    g_strat_tick_trace = g_frame_trace;
    if (g_menu_mode)
        re_log("[HEADLESS] menu mode end state: g_GameActive_5bb2b0=%d g_mainMenuSel_5bd504=%d frameProc=%08x",
               *(const int32_t *)(uintptr_t)0x005bb2b0, *(const int32_t *)(uintptr_t)0x005bd504,
               *(const uint32_t *)(uintptr_t)0x005b89b0);
    re_log("[HEADLESS] Frame mode: completed %d frames in %lu ms (finalTick=%u, script events %d/%d)",
           g_frame_index, (unsigned long)(wallEnd - g_wall_start), (unsigned)finalTick,
           g_input_next, g_input_count);
    ExitProcess(0);
}

static void Headless_RunSimulation(void)
{
    Headless_LaunchAndSeed();
    DWORD wallStart = g_wall_start;

    // Save and zero g_strat_tick_trace during Clock_MissionTick so rebuilt
    // Clock_MissionTick does not double-emit when we call Strat_TickTrace() below.
    int savedTrace = g_strat_tick_trace;
    g_strat_tick_trace = 0;

    typedef void (__attribute__((fastcall)) *ClockMissionTickFn)(int32_t);
    ClockMissionTickFn fnTick = HEADLESS_FN(ClockMissionTickFn, 0x004a3d40);

    re_log("[HEADLESS] Running %d ticks of Clock_MissionTick (0x004a3d40), trace=%d...",
           g_headless_target_ticks, savedTrace);

    for (int tick = 1; tick <= g_headless_target_ticks; ++tick) {
        g_headless_time_ms += 32;
        fnTick(0);
        if (savedTrace > 0) {
            g_strat_tick_trace = savedTrace;
            Strat_TickTrace();
            g_strat_tick_trace = 0;
        }
    }
    g_strat_tick_trace = savedTrace;

    DWORD wallEnd = g_real_GetTickCount ? g_real_GetTickCount() : 0;
    DWORD elapsed = wallEnd - wallStart;
    uint32_t finalTick = *(uint32_t *)(uintptr_t)0x005bd938; // g_TickCounter

    re_log("[HEADLESS] Completed %d ticks in %lu ms (finalTick=%u)",
           g_headless_target_ticks, (unsigned long)elapsed,
           (unsigned)finalTick);

    ExitProcess(0);
}

static BOOL WINAPI Headless_PeekMessageA(
    LPMSG lpMsg, HWND hWnd, UINT wMsgFilterMin, UINT wMsgFilterMax, UINT wRemoveMsg)
{
    (void)hWnd; (void)wMsgFilterMin; (void)wMsgFilterMax;
    if (lpMsg) {
        memset(lpMsg, 0, sizeof(MSG));
    }
    if (g_frame_mode && g_headless_sim_running) {
        if (g_frame_drained) {                       // a new frame of the WinMain loop starts
            g_frame_drained = 0;
            g_net_time_spin = 0;
            if (g_frame_index > 0)
                Headless_FrameTrace();               // state after frame g_frame_index
            if (g_frame_index >= g_headless_target_ticks)
                Headless_FinishFrameMode();          // ExitProcess
            g_frame_index++;
            g_headless_time_ms += 32;
            {
                static int s_net_pace = -1;
                if (s_net_pace < 0) {
                    s_net_pace = getenv("STRAT_RE_NET_ROLE") ? 1 : 0;
                    if (s_net_pace) timeBeginPeriod(1);
                }
                if (s_net_pace) {
                    if (!g_real_Sleep) {
                        g_real_Sleep = (PFN_Sleep)(void *)GetProcAddress(GetModuleHandleA("KERNEL32.dll"), "Sleep");
                    }
                    if (g_real_Sleep) g_real_Sleep(1);
                }
            }
#ifndef STRAT_STANDALONE
            Snaprec_OnFrame(g_frame_index);
#endif
            QueueScriptEventsForFrame(g_frame_index);
            CSoftwareCursorManager_HeadlessStep();   // 140l-8: lockstep cursor worker draw
        }
        if (g_msg_head != g_msg_tail) {
            MSG m = g_msg_queue[g_msg_head];
            if (wRemoveMsg & PM_REMOVE) {
                g_msg_head = (g_msg_head + 1) % (int)(sizeof(g_msg_queue) / sizeof(g_msg_queue[0]));
                DeliverHooksFor(&m);
            }
            if (lpMsg) *lpMsg = m;
            return TRUE;
        }
        g_frame_drained = 1;
        return FALSE;
    }
    // Wait until Win_CreateMainWindow AND MenuFrameStep_Init (0x0050a170) have both
    // completed (MenuFrameStep_Init initializes g_pFontManager_5b7e50 and g_pMenuEngine_5bda78).
    if (!g_headless_sim_running &&
        *(void **)(uintptr_t)0x005b7e50 != NULL &&
        *(void **)(uintptr_t)0x005bda78 != NULL) {
        g_headless_sim_running = 1;
        if (!g_frame_mode) {
            Headless_DumpMenu();                     // tick mode: the menu is parsed by now
            Headless_RunSimulation();                // never returns (ExitProcess)
        }
        if (g_menu_mode) {
            // No mission: consume the STRAT_RE_SEED seed NOW, as Headless_LaunchAndSeed does.
            // Left pending, the rebuilt Clock_MissionTick would apply it at the first mission
            // tick a menu run reaches and the 1998 code (no rebuilt tick) never would - the
            // two runs then differ in the rand state from that frame on (seen: frame 67).
            g_wall_start = g_real_GetTickCount ? g_real_GetTickCount() : 0;
            ForceHeadlessEngineFlags();
            if (!g_strat_seed_pending && g_strat_seed_value == 0) {
                g_strat_seed_value = 1u;
                g_strat_seed_pending = 1;
            }
            Strat_SeedOnce();
            const uint8_t *app = *(const uint8_t *const *)(uintptr_t)0x005749b8;
            re_log("[HEADLESS] menu mode state: frameProc[0x005b89b0]=%08x [0x00574998]=%d "
                   "[0x00574b3c]=%d [0x00574b40]=%d app=%p app+0xf08=%d +0xf1c=%d +0xf20=%d",
                   *(const uint32_t *)(uintptr_t)0x005b89b0, *(const int32_t *)(uintptr_t)0x00574998,
                   *(const int32_t *)(uintptr_t)0x00574b3c, *(const int32_t *)(uintptr_t)0x00574b40,
                   (const void *)app, app ? *(const int32_t *)(app + 0xf08) : -1,
                   app ? *(const int32_t *)(app + 0xf1c) : -1, app ? *(const int32_t *)(app + 0xf20) : -1);
        } else {
            Headless_LaunchAndSeed();
        }
        g_frame_trace = g_strat_tick_trace;
        g_strat_tick_trace = 0;
        re_log("[HEADLESS] Frame mode: %s, running %d frames of the WinMain loop, trace=%d, "
               "hooks captured=%d, game wndproc=%p",
               g_menu_mode ? "menu mode (no mission launched)" : "mission launched",
               g_headless_target_ticks, g_frame_trace, g_hook_count, (void *)g_game_wndproc);
        g_frame_drained = 1;
    }
    return FALSE;
}

// ============================================================================
// PE Import Address Table (IAT) & Thunk Patcher
// ============================================================================
// Headless runs must never mutate the host/VirtualStore registry (e.g. CLoadingProgressBar
// writes KMissionHash<id> on Pass 1, which changes Pass 2's bar width; ShowTutMenu in menus).
static HANDLE (WINAPI *g_real_CreateMutexA)(LPSECURITY_ATTRIBUTES, BOOL, LPCSTR) = NULL;

// Headless parallel workers (140l) run multiple strat.exe / strat_re.exe processes
// concurrently; give each process a per-PID mutex name so the single-instance check
// in WinMain (0x004277a0) does not exit the 1998 reference pass early.
static HANDLE WINAPI Headless_CreateMutexA(
    LPSECURITY_ATTRIBUTES lpMutexAttributes, BOOL bInitialOwner, LPCSTR lpName)
{
    if (!g_real_CreateMutexA) {
        g_real_CreateMutexA = (HANDLE (WINAPI *)(LPSECURITY_ATTRIBUTES, BOOL, LPCSTR))
            GetProcAddress(GetModuleHandleA("KERNEL32.dll"), "CreateMutexA");
    }
    if (lpName && lpName[0]) {
        char buf[256];
        _snprintf(buf, sizeof(buf), "%s_pid%lu", lpName, (unsigned long)GetCurrentProcessId());
        buf[sizeof(buf) - 1] = '\0';
        return g_real_CreateMutexA(lpMutexAttributes, bInitialOwner, buf);
    }
    return g_real_CreateMutexA(lpMutexAttributes, bInitialOwner, lpName);
}

static LSTATUS WINAPI Headless_RegSetValueExA(
    HKEY hKey, LPCSTR lpValueName, DWORD Reserved, DWORD dwType,
    const BYTE *lpData, DWORD cbData)
{
    (void)hKey; (void)lpValueName; (void)Reserved; (void)dwType;
    (void)lpData; (void)cbData;
    return ERROR_SUCCESS;
}

struct IATHookEntry {
    const char *dllName;
    const char *funcName;
    void       *hookFn;
    void       *realFn;
};

static IATHookEntry g_iat_hooks[] = {
    { "USER32.dll",   "CreateWindowExA",     (void *)&Headless_CreateWindowExA,     NULL },
    { "USER32.dll",   "ShowWindow",          (void *)&Headless_ShowWindow,          NULL },
    { "USER32.dll",   "UpdateWindow",        (void *)&Headless_UpdateWindow,        NULL },
    { "USER32.dll",   "SetFocus",            (void *)&Headless_SetFocus,            NULL },
    { "USER32.dll",   "SetForegroundWindow", (void *)&Headless_SetForegroundWindow, NULL },
    { "USER32.dll",   "GetActiveWindow",     (void *)&Headless_GetActiveWindow,     NULL },
    { "USER32.dll",   "GetForegroundWindow", (void *)&Headless_GetForegroundWindow, NULL },
    { "USER32.dll",   "GetFocus",            (void *)&Headless_GetFocus,            NULL },
    { "USER32.dll",   "IsIconic",            (void *)&Headless_IsIconic,            NULL },
    { "USER32.dll",   "SetWindowPos",        (void *)&Headless_SetWindowPos,        NULL },
    { "USER32.dll",   "SetWindowLongA",      (void *)&Headless_SetWindowLongA,      NULL },
    { "USER32.dll",   "DestroyWindow",       (void *)&Headless_DestroyWindow,       NULL },
    { "USER32.dll",   "MoveWindow",          (void *)&Headless_MoveWindow,          NULL },
    { "USER32.dll",   "ShowCursor",          (void *)&Headless_ShowCursor,          NULL },
    { "USER32.dll",   "SetCursor",           (void *)&Headless_SetCursor,           NULL },
    { "USER32.dll",   "ClipCursor",          (void *)&Headless_ClipCursor,          NULL },
    { "USER32.dll",   "GetClientRect",       (void *)&Headless_GetClientRect,       NULL },
    { "USER32.dll",   "GetWindowRect",       (void *)&Headless_GetWindowRect,       NULL },
    { "USER32.dll",   "ClientToScreen",      (void *)&Headless_ClientToScreen,      NULL },
    { "USER32.dll",   "ScreenToClient",      (void *)&Headless_ScreenToClient,      NULL },
    { "USER32.dll",   "MessageBoxA",         (void *)&Headless_MessageBoxA,         NULL },
    { "USER32.dll",   "PeekMessageA",        (void *)&Headless_PeekMessageA,        NULL },
    { "USER32.dll",   "TranslateMessage",    (void *)&Headless_TranslateMessage,    NULL },
    { "USER32.dll",   "DispatchMessageA",    (void *)&Headless_DispatchMessageA,    NULL },
    { "USER32.dll",   "RegisterClassA",      (void *)&Headless_RegisterClassA,      NULL },
    { "USER32.dll",   "SetWindowsHookExA",   (void *)&Headless_SetWindowsHookExA,   NULL },
    { "USER32.dll",   "UnhookWindowsHookEx", (void *)&Headless_UnhookWindowsHookEx, NULL },
    { "USER32.dll",   "CallNextHookEx",      (void *)&Headless_CallNextHookEx,      NULL },
    { "USER32.dll",   "GetAsyncKeyState",    (void *)&Headless_GetAsyncKeyState,    NULL },
    { "USER32.dll",   "SetCursorPos",        (void *)&Headless_SetCursorPos,        NULL },
    { "KERNEL32.dll", "Sleep",               (void *)&Headless_Sleep,               NULL },
    { "KERNEL32.dll", "GetTickCount",        (void *)&Headless_GetTickCount,        NULL },
    { "KERNEL32.dll", "CreateMutexA",        (void *)&Headless_CreateMutexA,        NULL },
    { "WINMM.dll",    "timeGetTime",         (void *)&Headless_timeGetTime,         NULL },
    { "DDRAW.dll",    "DirectDrawCreate",    (void *)&Headless_DirectDrawCreate,    NULL },
    { "DDRAW.dll",    "DirectDrawEnumerateA",(void *)&Headless_DirectDrawEnumerateA,NULL },
    { "DSOUND.dll",   "DirectSoundCreate",   (void *)&Headless_DirectSoundCreate,   NULL },
    { "DINPUT.dll",   "DirectInputCreateA",  (void *)&Headless_DirectInputCreateA,  NULL },
    { "DPLAYX.dll",   "DirectPlayCreate",    (void *)&Headless_DirectPlayCreate,    NULL },
    { "COMCTL32.dll", "PropertySheetA",      (void *)&Headless_PropertySheetA,      NULL },
    { "ADVAPI32.dll", "RegSetValueExA",      (void *)&Headless_RegSetValueExA,      NULL }
};

static const size_t kNumIATHooks = sizeof(g_iat_hooks) / sizeof(g_iat_hooks[0]);

static void ResolveRealIATTargets(void)
{
    g_real_CreateWindowExA = &CreateWindowExA;
    g_real_GetTickCount    = &GetTickCount;

    for (size_t i = 0; i < kNumIATHooks; ++i) {
        HMODULE hDll = GetModuleHandleA(g_iat_hooks[i].dllName);
        if (!hDll) {
            hDll = LoadLibraryA(g_iat_hooks[i].dllName);
        }
        if (hDll) {
            g_iat_hooks[i].realFn = (void *)GetProcAddress(hDll, g_iat_hooks[i].funcName);
        }
    }
    if (g_iat_hooks[0].realFn) {
        g_real_CreateWindowExA = (PFN_CreateWindowExA)g_iat_hooks[0].realFn;
    }
    for (size_t i = 0; i < kNumIATHooks; ++i) {
        if (strcmp(g_iat_hooks[i].funcName, "DirectPlayCreate") == 0 && g_iat_hooks[i].realFn) {
            g_real_DirectPlayCreate = (PFN_DirectPlayCreate)g_iat_hooks[i].realFn;
        }
    }
    HMODULE hUser = GetModuleHandleA("USER32.dll");
    if (hUser) {
        g_real_RegisterClassA   = (PFN_RegisterClassA)(void *)GetProcAddress(hUser, "RegisterClassA");
        g_real_DispatchMessageA = (PFN_DispatchMessageA)(void *)GetProcAddress(hUser, "DispatchMessageA");
        g_real_TranslateMessage = (PFN_TranslateMessage)(void *)GetProcAddress(hUser, "TranslateMessage");
        g_real_SetWindowLongA   = (PFN_SetWindowLongA)(void *)GetProcAddress(hUser, "SetWindowLongA");
    }
    for (size_t i = 0; i < kNumIATHooks; ++i) {
        if (strcmp(g_iat_hooks[i].funcName, "GetTickCount") == 0 && g_iat_hooks[i].realFn) {
            g_real_GetTickCount = (PFN_GetTickCount)g_iat_hooks[i].realFn;
        }
    }
}

static void PatchSingleIATSlot(void **pSlot, void *newFn)
{
    DWORD oldProt = 0;
    if (VirtualProtect(pSlot, sizeof(void *), PAGE_EXECUTE_READWRITE, &oldProt)) {
        *pSlot = newFn;
        VirtualProtect(pSlot, sizeof(void *), oldProt, &oldProt);
    }
}

static int PatchModuleIAT(HMODULE hMod)
{
    if (!hMod) return 0;
    uint8_t *base = (uint8_t *)hMod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;

    IMAGE_DATA_DIRECTORY impDir =
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (impDir.VirtualAddress == 0 || impDir.Size == 0) return 0;

    int patched = 0;
    IMAGE_IMPORT_DESCRIPTOR *desc =
        (IMAGE_IMPORT_DESCRIPTOR *)(base + impDir.VirtualAddress);

    for (; desc->Name != 0 && desc->FirstThunk != 0; ++desc) {
        IMAGE_THUNK_DATA *thunkIAT = (IMAGE_THUNK_DATA *)(base + desc->FirstThunk);
        IMAGE_THUNK_DATA *thunkILT = desc->OriginalFirstThunk
            ? (IMAGE_THUNK_DATA *)(base + desc->OriginalFirstThunk)
            : NULL;

        for (; thunkIAT->u1.Function != 0; ++thunkIAT, thunkILT ? ++thunkILT : NULL) {
            void *curFn = (void *)(uintptr_t)thunkIAT->u1.Function;
            const char *impName = NULL;
            if (thunkILT && !(thunkILT->u1.Ordinal & IMAGE_ORDINAL_FLAG)) {
                IMAGE_IMPORT_BY_NAME *byName =
                    (IMAGE_IMPORT_BY_NAME *)(base + thunkILT->u1.AddressOfData);
                impName = (const char *)byName->Name;
            }

            for (size_t i = 0; i < kNumIATHooks; ++i) {
                bool match = false;
                if (impName && strcmp(impName, g_iat_hooks[i].funcName) == 0) {
                    match = true;
                } else if (g_iat_hooks[i].realFn && curFn == g_iat_hooks[i].realFn) {
                    match = true;
                }
                if (match) {
                    PatchSingleIATSlot((void **)&thunkIAT->u1.Function, g_iat_hooks[i].hookFn);
                    ++patched;
                    break;
                }
            }
        }
    }
    return patched;
}

static int PatchOriginalIATRange(void)
{
    int patched = 0;
    // 140z-1: every address in this routine is a slot of the ORIGINAL 1998 .idata
    // (0x00600480..0x006004c4; objdump -p original/strat.exe puts the WINMM/DDRAW/DSOUND import
    // slots there, and decomp/strat_all.asm has the thunks: 00527e66 = JMP [0x006004a4],
    // 00527e6c = JMP [0x006004c4]). build/strat_re.exe has NO 1998 .idata: its own .text covers
    // 0x00600000.., so these writes would land inside our code, and scan_standalone.py flags every
    // raw reference to those VAs (12 findings for 0x006004a4/b0/b8/c4). The standalone exe patches
    // its own imports through PatchModuleIAT(GetModuleHandleA(NULL)) instead
    // (HeadlessSim_InitIfEnabled), so the whole routine is proxy-mode only.
#ifndef STRAT_STANDALONE
    // Scan strat.exe / strat_re.exe 0x00600480..0x006007f0 import slots by target pointer
    void **table = (void **)(uintptr_t)0x00600480;
    size_t count = (0x006007f0 - 0x00600480) / sizeof(void *);
    for (size_t s = 0; s < count; ++s) {
        void *curFn = table[s];
        if (!curFn) continue;
        for (size_t i = 0; i < kNumIATHooks; ++i) {
            if (g_iat_hooks[i].realFn && curFn == g_iat_hooks[i].realFn) {
                PatchSingleIATSlot(&table[s], g_iat_hooks[i].hookFn);
                ++patched;
                break;
            }
        }
    }
    // Also explicitly patch the known DirectX IAT slots in 0x006004a4..0x006004c4
    PatchSingleIATSlot((void **)(uintptr_t)0x0060049c, (void *)&Headless_PropertySheetA);
    PatchSingleIATSlot((void **)(uintptr_t)0x006004a4, (void *)&Headless_DirectDrawEnumerateA);
    PatchSingleIATSlot((void **)(uintptr_t)0x006004a8, (void *)&Headless_DirectDrawCreate);
    PatchSingleIATSlot((void **)(uintptr_t)0x006004b0, (void *)&Headless_DirectInputCreateA);
    PatchSingleIATSlot((void **)(uintptr_t)0x006004b8, (void *)&Headless_DirectPlayCreate);
    PatchSingleIATSlot((void **)(uintptr_t)0x006004c4, (void *)&Headless_DirectSoundCreate);

    // In proxy mode, patch the DirectX JMP thunks at 0x00527e60..0x00527e78 and 0x00537866 as well
    // (already inside the STRAT_STANDALONE guard opened above - 140z-1)
    re_patch_jump(0x00527e60, (const void *)&Headless_DirectDrawCreate,     "Headless_DirectDrawCreate");
    re_patch_jump(0x00527e66, (const void *)&Headless_DirectDrawEnumerateA, "Headless_DirectDrawEnumerateA");
    re_patch_jump(0x00527e72, (const void *)&Headless_DirectInputCreateA,   "Headless_DirectInputCreateA");
    re_patch_jump(0x00527e78, (const void *)&Headless_DirectSoundCreate,    "Headless_DirectSoundCreate");
    re_patch_jump(0x00537866, (const void *)&Headless_DirectPlayCreate,       "Headless_DirectPlayCreate");

    // 140l-8: replace VC6 clock() 0x0052a020 itself (__cdecl, no args, bare RET; asm read
    // 2026-12-06), not the GetLocalTime import [0x00600650]: that slot also feeds time()
    // 0x00528a30 (Ghidra xrefs: 0x00528a3b and _ftime 0x0053087f), and the clock baseline
    // at 0x005f0168 is taken by CRT startup before these hooks exist. The proxy's crt_clock
    // calls RE_FUNC(0x0052a020) when the 1998 CRT is live, so it lands here too.
    re_patch_jump(0x0052a020, (const void *)&Headless_clock,                 "Headless_clock");
    re_patch_jump(0x004e3300, (const void *)&CSoftwareCursorManager_WorkerThreadProc, "CSoftwareCursorManager_WorkerThreadProc");
    // 140l-5: enable SmartHeap's MEM_ZEROINIT bit (0x0056f95c & 8, read at 0x00523127 by
    // 0x005230f0) in headless mode so 1998/proxy zero-fill reused malloc blocks just like
    // standalone (g_heap_fill = 0), eliminating uninitialized heap-residue divergence (e.g.
    // CFortressComponent::unk3ec 0x67676767 -> false splash alert on single:3:0 tick 770).
    *(volatile uint32_t *)(uintptr_t)0x0056f95c |= 8u;
#endif
    return patched;
}

} // namespace

// ============================================================================
// Public Entry Points
// ============================================================================
extern "C" int HeadlessSim_IsEnabled(void)
{
    return g_headless_enabled;
}

extern "C" HRESULT WINAPI HeadlessSim_DirectInputCreateA(
    HINSTANCE hinst, DWORD dwVersion, void **ppDI, LPUNKNOWN punkOuter)
{
    return Headless_DirectInputCreateA(hinst, dwVersion, ppDI, punkOuter);
}

extern "C" void HeadlessSim_InitIfEnabled(void)
{
    const char *env = getenv("STRAT_RE_HEADLESS_SIM");
    if (!env || !*env) {
        return;
    }
    int ticks = atoi(env);
    if (ticks <= 0) {
        return;
    }

    g_headless_enabled      = 1;
    g_headless_target_ticks = ticks;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);

    const char *inEnv = getenv("STRAT_RE_HEADLESS_INPUT");
    if (inEnv && *inEnv) {
        strncpy(g_input_path, inEnv, sizeof(g_input_path) - 1);
        g_input_path[sizeof(g_input_path) - 1] = '\0';
        LoadInputScript(g_input_path);
        g_frame_mode = 1;
    }
    const char *frEnv = getenv("STRAT_RE_HEADLESS_FRAME");
    if (frEnv && *frEnv && atoi(frEnv) != 0) {
        g_frame_mode = 1;
    }

    const char *misEnv = getenv("STRAT_RE_HEADLESS_MIS");
    if (misEnv && *misEnv) {
        strncpy(g_headless_mission, misEnv, sizeof(g_headless_mission) - 1);
        g_headless_mission[sizeof(g_headless_mission) - 1] = '\0';
    }
    if (strcmp(g_headless_mission, "menu") == 0) {
        g_menu_mode = 1;
        g_frame_mode = 1;
    }
    const char *dumpEnv = getenv("STRAT_RE_HEADLESS_MENU_DUMP");
    if (dumpEnv && *dumpEnv) {
        strncpy(g_menu_dump_path, dumpEnv, sizeof(g_menu_dump_path) - 1);
        g_menu_dump_path[sizeof(g_menu_dump_path) - 1] = '\0';
    }

    // Keep stock 640x480 resolution even if modern_patch.ini has [display] overrides
    const char *resEnv = getenv("STRAT_RES");
    if (!resEnv || !*resEnv) {
        _putenv("STRAT_RES=off");
    }

    ForceHeadlessEngineFlags();

    ResolveRealIATTargets();
    g_crt_clock_override = &Headless_clock;   // 140l-8: crt_clock on virtual time (headless only)
    g_cursor_headless_lockstep = 1;           // 140l-8: deterministic lockstep cursor worker
    int exePatched = PatchModuleIAT(GetModuleHandleA(NULL));
    int origPatched = PatchOriginalIATRange();

    // If running inside dinput.dll proxy, also patch dinput.dll's own PE IAT
    MEMORY_BASIC_INFORMATION mbi;
    int dllPatched = 0;
    if (VirtualQuery((LPCVOID)&HeadlessSim_InitIfEnabled, &mbi, sizeof(mbi)) != 0) {
        HMODULE hSelf = (HMODULE)mbi.AllocationBase;
        if (hSelf && hSelf != GetModuleHandleA(NULL)) {
            dllPatched = PatchModuleIAT(hSelf);
        }
    }

    re_log("[HEADLESS] Enabled: targetTicks=%d, mission='%s', frameMode=%d, seed=0x%08x, trace=%d "
           "(IAT patched: exe=%d, orig=%d, dll=%d)",
           g_headless_target_ticks, g_headless_mission, g_frame_mode,
           (unsigned)g_strat_seed_value, g_strat_tick_trace,
           exePatched, origPatched, dllPatched);
}
