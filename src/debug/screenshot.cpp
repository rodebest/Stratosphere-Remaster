// In-game screenshots for test scripts. Desktop capture (GDI) only sees black while the
// game owns the display in exclusive DirectDraw mode, so this reads the primary surface
// (*0x005fe22c) itself. Enabled with STRAT_RE_SHOTS=1: a thread polls for
// "strat_shot_req.txt" in the game folder every 100 ms; its first line is a name, the
// file is deleted and "strat_shot_<name>.bmp" (24-bit) is written. Result is logged.
#include "../core/re.h"
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include "../data/globals.h"

namespace {


bool save_primary(const char *name)
{
    // globals.h names this slot void * (menu.cpp); typed view of the same address (rule 10).
    IDirectDrawSurface *s = *(IDirectDrawSurface **)&g_pPrimarySurface_5fe22c;
    if (!s) {
        re_log("shot %s: no primary surface yet", name);
        return false;
    }
    DDSURFACEDESC d;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    HRESULT hr = s->Lock(0, &d, DDLOCK_WAIT | DDLOCK_READONLY, 0);
    if (hr != DD_OK) {
        re_log("shot %s: Lock failed hr=%08lx", name, (unsigned long)hr);
        return false;
    }
    int w = d.dwWidth, h = d.dwHeight, bpp = d.ddpfPixelFormat.dwRGBBitCount;
    bool g6 = d.ddpfPixelFormat.dwGBitMask == 0x7e0;
    int rowOut = (w * 3 + 3) & ~3;
    uint8_t *img = (uint8_t *)malloc((size_t)rowOut * h);
    for (int y = 0; y < h && img; y++) {
        const uint8_t *src = (const uint8_t *)d.lpSurface + (size_t)d.lPitch * y;
        uint8_t *dst = img + (size_t)rowOut * (h - 1 - y);
        for (int x = 0; x < w; x++) {
            uint32_t r, g, b;
            if (bpp == 16) {
                uint16_t p = ((const uint16_t *)src)[x];
                if (g6) { r = (p >> 11) << 3; g = ((p >> 5) & 0x3f) << 2; b = (p & 0x1f) << 3; }
                else    { r = ((p >> 10) & 0x1f) << 3; g = ((p >> 5) & 0x1f) << 3; b = (p & 0x1f) << 3; }
            } else if (bpp == 32 || bpp == 24) {
                const uint8_t *q = src + x * (bpp / 8);
                b = q[0]; g = q[1]; r = q[2];
            } else {
                r = g = b = src[x]; // 8-bit: palette index as grey
            }
            dst[x * 3] = (uint8_t)b; dst[x * 3 + 1] = (uint8_t)g; dst[x * 3 + 2] = (uint8_t)r;
        }
    }
    s->Unlock(0);
    if (!img)
        return false;
    char path[MAX_PATH];
    snprintf(path, sizeof path, "strat_shot_%s.bmp", name);
    FILE *f = fopen(path, "wb");
    if (f) {
        BITMAPFILEHEADER fh = {};
        BITMAPINFOHEADER ih = {};
        ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = h; ih.biPlanes = 1; ih.biBitCount = 24;
        ih.biSizeImage = rowOut * h;
        fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + ih.biSizeImage;
        fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f); fwrite(img, ih.biSizeImage, 1, f);
        fclose(f);
    }
    free(img);
    re_log("shot %s: %dx%d %dbpp%s -> %s", name, w, h, bpp, bpp == 16 ? (g6 ? " 565" : " 555") : "",
           f ? path : "(write failed)");
    return f != 0;
}

DWORD WINAPI shot_thread(void *)
{
    for (;;) {
        Sleep(100);
        FILE *f = fopen("strat_shot_req.txt", "r");
        if (!f)
            continue;
        char name[64] = "";
        fgets(name, sizeof name, f);
        fclose(f);
        DeleteFileA("strat_shot_req.txt");
        for (char *p = name; *p; p++)
            if (*p == '\r' || *p == '\n' || *p == '\\' || *p == '/' || *p == ':') *p = 0;
        save_primary(name[0] ? name : "x");
    }
}

struct Start {
    Start()
    {
        const char *e = getenv("STRAT_RE_SHOTS");
        if (e && e[0] == '1')
            CloseHandle(CreateThread(0, 0, shot_thread, 0, 0, 0));
    }
} g_start;

} // namespace
