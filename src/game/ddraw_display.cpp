// Rebuilt from strat.exe v1.00: DirectDraw display-mode selection (original source file unknown,
// lives next to the DirectDraw setup code around 0x4205f0).
//
// Original behaviour (0x420730 + enum callback 0x420810 + qsort compare 0x4208c0):
//   - enumerate modes, keep only 640x480 / 800x600 / 1024x768 at 8 or 16 bpp; the callback
//     stores modes[count++ {0x5fe24c}] with no dedup. Return values (DDENUMRET_OK = 1,
//     DDENUMRET_CANCEL = 0; re-read 2026-11-10, review 2.10): a rejected mode goes to
//     0x4208b0 MOV EAX,1 = OK; an accepted one returns 0x4208a7 SETNZ (count != 16), i.e.
//     OK until the 16th stored mode, then CANCEL. The enumeration runs over every mode and
//     the table fills up to 16 entries (refresh-rate duplicates included). (The comment
//     here said "CANCEL on both paths" until 2026-11-10: it read 1 as CANCEL.)
//   - sort ASCENDING (0x4208c0: width, then height, then bpp, a > b returns +1 each),
//     look up the requested mode, fall back to entry 0 (the smallest mode).
// BUG: on modern Windows the driver usually reports no 8/16-bit modes, so the table is empty and
// entry 0 is all zeros -> SetDisplayMode(0, 0, 0) -> "SetDisplayMode to 0x0x0 failed", game exits.
// FIX: if a wanted mode isn't reported, add it anyway (Windows / DDrawCompat emulate 8 and 16 bit
// on top of 32-bit desktops), and never select an empty table entry.
#include "../core/re.h"
#include "../core/config.h"
#include "../data/globals.h"
#include "strat.h"
#include <ddraw.h>
#include <stdlib.h>

namespace {

const int kMaxModes = 16;
} // namespace
int Res_ForcedWidth();  // resolution.cpp (STRAT_RES, 0 = off)
int Res_ForcedHeight();

// [compat] displaymodefix (M143-C2, owner ruling 2026-11-27; default 1 = the FIX above).
// 0 = exact 1998: the callback stores every reported copy (no dedup), no mode is added and
// a missing wanted mode selects entry 0. -1 = not read yet (read once, on the first
// DD_FindDisplayMode call); st_ddraw_display.cpp sets it to 0 directly.
int g_displayModeFix = -1;

namespace {

struct ModeTable {
    int count;              // 0x5fe24c
    int selected;           // 0x5fe250
    DisplayMode modes[kMaxModes]; // 0x5fe254
};
static_assert(sizeof(ModeTable) == 0x108, "mode table layout");

ModeTable &g_modes = g_ModeTable_5fe24c; // globals.h (struct view of 0x5fe24c)

bool is_supported_mode(int w, int h, int bpp)
{
    bool res = (w == 640 && h == 480) || (w == 800 && h == 600) || (w == 1024 && h == 768);
    // Stage 2: the forced STRAT_RES mode (stock sizes or any >= 1024x768, validated in resolution.cpp)
    // is accepted at 8/16 bpp (and added by DD_FindDisplayMode even if the driver does not report it).
    int fw = Res_ForcedWidth();
    if (fw && w == fw && h == Res_ForcedHeight())
        res = true;
    return res && (bpp == 8 || bpp == 16);
}

void add_mode(int w, int h, int bpp)
{
    if (g_displayModeFix) {
        for (int i = 0; i < g_modes.count; i++)
            if (g_modes.modes[i].width == w && g_modes.modes[i].height == h && g_modes.modes[i].bpp == bpp)
                return;
    }
    if (g_modes.count >= kMaxModes)
        return;
    DisplayMode &m = g_modes.modes[g_modes.count++];
    m.width = w;
    m.height = h;
    m.bpp = bpp;
    m.refresh = 0;
}

HRESULT WINAPI enum_modes_cb(LPDDSURFACEDESC desc, LPVOID)
{
    int bpp = (int)desc->ddpfPixelFormat.dwRGBBitCount;
    if (is_supported_mode((int)desc->dwWidth, (int)desc->dwHeight, bpp))
        add_mode((int)desc->dwWidth, (int)desc->dwHeight, bpp);
    // Same return as the original callback (0x420810, RET 8): reject 0x4208b0 MOV EAX,1 =
    // DDENUMRET_OK; accept 0x4208a7 SETNZ (count != 16) = OK until the table is full, then
    // DDENUMRET_CANCEL (audit A905a had this right). Deviation kept for the FIX above
    // (only with [compat] displaymodefix=1): add_mode drops duplicates (the original stores every reported mode, refresh-rate
    // duplicates included), so with at most 4 sizes x 2 depths the table never fills and
    // the enumeration in practice always continues.
    return g_modes.count != kMaxModes ? DDENUMRET_OK : DDENUMRET_CANCEL;
}

// asm 0x4208c0..0x420913 (0x4208c9 width, 0x4208df height, 0x4208f7 bpp): each field
// returns +1 for a > b and -1 for a < b, i.e. ALL THREE FIELDS ASCENDING. The previous
// descending version was invented (audit A905a; re-verified against the asm in the F1
// session, 2026-11-02): entry 0 after the sort is the SMALLEST mode (640x480x8).
int compare_modes(const void *pa, const void *pb)
{
    const DisplayMode *a = (const DisplayMode *)pa, *b = (const DisplayMode *)pb;
    if (a->width != b->width)
        return a->width < b->width ? -1 : 1;
    if (a->height != b->height)
        return a->height < b->height ? -1 : 1;
    if (a->bpp != b->bpp)
        return a->bpp < b->bpp ? -1 : 1;
    return 0;
}

} // namespace

// 0x420730: enumerate display modes and select (width, height, bpp). Returns 1 on success.
int __fastcall DD_FindDisplayMode(int width, int height, int bpp)
{
    IDirectDraw2 *dd = (IDirectDraw2 *)g_pSfcFactory_5fe224;
    if (g_displayModeFix < 0) {
        // 140-ini: strict-1998 = the original mode list and selection, even against an
        // ini fix key.
        g_displayModeFix =
            Config_Strict1998() ? 0 : Config_Bool("compat", "displaymodefix", 1);
        re_log("display: DisplayModeFix=%d", g_displayModeFix);
    }
    g_modes.count = 0;
    g_DDResult = dd->EnumDisplayModes(0, NULL, NULL, enum_modes_cb);
    if (g_DDResult != DD_OK) {
        Strat_ReportError("EnumDisplayModes failed.\n%s", DD_ErrorString(g_DDResult));
        g_modes.count = 0;
        return 0;
    }
    int reported = g_modes.count;

    // Fix: make sure the requested mode and the game's standard modes exist even when the
    // driver only reports 32-bit modes. DirectDraw on Windows 8+ emulates 8/16-bit modes.
    if (g_displayModeFix) {
        if (is_supported_mode(width, height, bpp))
            add_mode(width, height, bpp);
        add_mode(640, 480, bpp == 16 ? 16 : 8);
    }

    qsort(g_modes.modes, g_modes.count, sizeof(DisplayMode), compare_modes);

    int sel = -1;
    for (int i = 0; i < g_modes.count; i++)
        if (g_modes.modes[i].width == width && g_modes.modes[i].height == height && g_modes.modes[i].bpp == bpp)
            sel = i;
    if (sel < 0 && g_displayModeFix) {
        // Original fell back to entry 0 (the smallest mode after the ASCENDING sort).
        // Prefer 640x480, which every part of the game supports (the loop keeps the LAST
        // match, i.e. the higher-bpp 640x480 entry under the ascending order).
        for (int i = 0; i < g_modes.count; i++)
            if (g_modes.modes[i].width == 640 && g_modes.modes[i].height == 480)
                sel = i;
    }
    if (sel < 0)
        sel = 0;
    g_modes.selected = sel;
    g_CurrentMode_5fe354 = g_modes.modes[sel];
    re_log("display modes: %d reported by driver, %d usable; selected %dx%dx%d (wanted %dx%dx%d)", reported,
           g_modes.count, g_CurrentMode_5fe354.width, g_CurrentMode_5fe354.height, g_CurrentMode_5fe354.bpp, width, height, bpp);
    return 1;
}
RE_REPLACE(0x420730, DD_FindDisplayMode, "ddraw display");

// 0x4217f0: switch the screen to (width, height, bpp). Returns 1 on success.
int __fastcall DD_SetDisplayMode(int width, int height, int bpp)
{
    g_InModeSwitch = 1; // window procedure ignores activation messages while this is set
    g_DDResult = ((IDirectDraw2 *)g_pSfcFactory_5fe224)->SetDisplayMode(width, height, bpp, 0, 0);
    g_InModeSwitch = 0;
    if (g_DDResult != DD_OK) {
        // asm 0x42182a: only DD_ErrorString (0x422d60) and Strat_ReportError (0x429470)
        // are called on this path; the extra re_log line was invented (A905a).
        Strat_ReportError("SetDisplayMode to %dx%dx%d failed\n%s", width, height, bpp, DD_ErrorString(g_DDResult));
        return 0;
    }
    g_CurrentMode_5fe354.width = width;
    g_CurrentMode_5fe354.height = height;
    g_CurrentMode_5fe354.bpp = bpp;
    return 1;
}
RE_REPLACE(0x4217f0, DD_SetDisplayMode, "ddraw display");
