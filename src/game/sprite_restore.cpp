// 2D sprite / font surface restore after display loss. See docs/sprite_restore_research.md.
//
// The game creates its in-game 2D art (cursor + blit sheets "blit*.lbm", gui sheets, fonts) as plain
// offscreen surfaces (caps 0x840) filled once by Lock/copy/Unlock and never refilled; the source
// pixels are freed. After a display loss the surfaces are lost and, once Restore()d, hold garbage
// (the in-game cursor becomes a black square).
//
// Creators (all thiscall, callee pops args):
//   0x476b10  Image loader  (name, surfaceMode, arg): NOT wrapped any more - the rebuilt
//             CSpriteSheet_LoadFromLbmFile (world.cpp, 0x00476b10, I83 chunk 5) calls
//             Sprites_TrackSurface() with the surface it creates (surface at obj+0x1c
//             when word obj+0x20 == 1).  The old Hook_Img RE_WRAP is removed.
//   0x4ff140  Font loader   (id): NOT wrapped any more - the rebuilt function in
//             font.cpp calls Sprites_TrackFontSurface() with the atlas surface
//             itself (slot B+0x14 = rec+0x08, written by QueryInterface).  The old
//             wrap read rec+0x14 (= B+0x20, an archive WORD), so it never tracked
//             a font surface.
//   0x502f80  Sprite sheet  (3 args): NOT wrapped any more - the rebuilt SpriteSheet_Load3
//             (sprite.cpp, 0x00502f80) calls Sprites_TrackSurface() with the loaded surface.
//   0x503280  Sprite sheet  (4 args): NOT wrapped any more - the rebuilt SpriteSheet_Load4
//             (sprite.cpp, 0x00503280) calls Sprites_TrackSurface() likewise.
// After each creator returns we snapshot the new surface's pixels (read-only Lock) into a private
// buffer and hold one extra COM reference. Sprites_RestoreAll() Restore()s lost ones and copies the
// pixels back. Records are pruned when only our reference remains (the game released its own).
#include "strat.h"
#include <stdlib.h>
#include <string.h>

void Sprites_RestoreAll();

namespace {

typedef unsigned(__stdcall *ComFn0)(void *);
typedef HRESULT(__stdcall *ComLockFn)(void *, void *, void *, DWORD, void *);
typedef HRESULT(__stdcall *ComUnlockFn)(void *, void *);
typedef HRESULT(__stdcall *ComGetDescFn)(void *, void *);
typedef HRESULT(__stdcall *ComIsLostFn)(void *);
typedef HRESULT(__stdcall *ComRestoreFn)(void *);

struct Rec {
    void *surf;
    unsigned char *pix;
    unsigned rowBytes, height, size;
};
const int kMaxRecs = 512;
const unsigned kMaxTotalBytes = 48u * 1024 * 1024;
Rec g_recs[kMaxRecs];
int g_nrecs = 0;
unsigned g_total = 0;
int g_sincePrune = 0;
const int kPruneEvery = 32;
const unsigned kLowWater = 16u * 1024 * 1024;
bool g_busy = false;
bool g_enabled = true;

void **Vt(void *o) { return *(void ***)o; }
unsigned Ref(void *o, int slot) { return ((ComFn0)Vt(o)[slot])(o); }

bool ValidSurface(void *s)
{
    if (!s || IsBadReadPtr(s, 4))
        return false;
    void **vt = Vt(s);
    if (!vt || IsBadReadPtr(vt, 0x84))
        return false;
    // The vtable must live in a loaded module image and its first slot must point at executable
    // code. (Matching "ddraw.dll" by name rejected every surface: under DDrawCompat the game-folder
    // ddraw.dll is the wrapper, and the real objects' vtables are in another module.)
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(vt, &mbi, sizeof mbi) || mbi.Type != MEM_IMAGE)
        return false;
    if (!VirtualQuery(vt[0], &mbi, sizeof mbi) || mbi.Type != MEM_IMAGE)
        return false;
    return (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

bool Describe(void *s, unsigned *w, unsigned *h, unsigned *bpp)
{
    unsigned char d[0x6c];
    memset(d, 0, sizeof d);
    *(unsigned *)d = 0x6c;
    if (((ComGetDescFn)Vt(s)[0x58 / 4])(s, d) != 0)
        return false;
    *h = *(unsigned *)(d + 8);
    *w = *(unsigned *)(d + 12);
    *bpp = *(unsigned *)(d + 0x54);
    return *w && *h && (*bpp == 8 || *bpp == 16 || *bpp == 24 || *bpp == 32);
}

// Lock + copy rows between surface and buffer. toSurface: buffer -> surface.
bool Transfer(void *s, unsigned char *pix, unsigned rowBytes, unsigned height, bool toSurface)
{
    unsigned char d[0x6c];
    memset(d, 0, sizeof d);
    *(unsigned *)d = 0x6c;
    DWORD fl = 1 /*WAIT*/ | (toSurface ? 0 : 0x10 /*READONLY*/);
    if (((ComLockFn)Vt(s)[0x64 / 4])(s, 0, d, fl, 0) != 0)
        return false;
    unsigned char *base = *(unsigned char **)(d + 0x24);
    int pitch = *(int *)(d + 0x10);
    bool ok = base && pitch > 0 && (unsigned)pitch >= rowBytes;
    if (ok)
        for (unsigned y = 0; y < height; y++) {
            if (toSurface)
                memcpy(base + (size_t)y * pitch, pix + (size_t)y * rowBytes, rowBytes);
            else
                memcpy(pix + (size_t)y * rowBytes, base + (size_t)y * pitch, rowBytes);
        }
    ((ComUnlockFn)Vt(s)[0x80 / 4])(s, 0);
    return ok;
}

void Drop(int i)
{
    g_total -= g_recs[i].size;
    free(g_recs[i].pix);
    Ref(g_recs[i].surf, 2); // our reference
    g_recs[i] = g_recs[--g_nrecs];
}

// Forget every record WITHOUT touching its surface (no COM call): the DirectDraw object
// that owns them is about to be released, and DirectDraw frees all of its surfaces then,
// whatever their refcount - our extra reference does not keep them alive.
void ForgetAll()
{
    for (int i = 0; i < g_nrecs; i++)
        free(g_recs[i].pix);
    g_nrecs = 0;
    g_total = 0;
    g_sincePrune = 0;
}

// Forget (no COM call) a record whose surface no longer looks like a live COM object.
bool DropIfStale(int i)
{
    if (ValidSurface(g_recs[i].surf))
        return false;
    g_total -= g_recs[i].size;
    free(g_recs[i].pix);
    g_recs[i] = g_recs[--g_nrecs];
    return true;
}

// Release records whose surface only we still hold.
void Prune()
{
    for (int i = g_nrecs - 1; i >= 0; i--) {
        if (DropIfStale(i))
            continue;
        unsigned n = Ref(g_recs[i].surf, 1); // AddRef returns the new count
        Ref(g_recs[i].surf, 2);
        if (n <= 2)
            Drop(i);
    }
}

void Track(void *s)
{
    if (!g_enabled)
        return;
    if (g_busy || !ValidSurface(s))
        return;
    g_busy = true;
    unsigned w, h, bpp;
    for (int i = 0; i < g_nrecs; i++)
        if (g_recs[i].surf == s) {
            // same surface refilled by the game: refresh the snapshot
            if (Describe(s, &w, &h, &bpp) && w * (bpp / 8) == g_recs[i].rowBytes && h == g_recs[i].height)
                Transfer(s, g_recs[i].pix, g_recs[i].rowBytes, g_recs[i].height, false);
            g_busy = false;
            return;
        }
    if (g_nrecs >= kMaxRecs - 8 || g_sincePrune >= kPruneEvery || g_total > kLowWater) {
        Prune();
        g_sincePrune = 0;
    }
    if (g_nrecs < kMaxRecs && Describe(s, &w, &h, &bpp)) {
        unsigned rb = w * (bpp / 8), size = rb * h;
        if (g_total + size <= kMaxTotalBytes) {
            unsigned char *p = (unsigned char *)malloc(size);
            if (p) {
                if (Transfer(s, p, rb, h, false)) {
                    Ref(s, 1); // AddRef: keep alive, detect the game's release by the count
                    Rec r = {s, p, rb, h, size};
                    g_recs[g_nrecs++] = r;
                    g_total += size;
                    g_sincePrune++;
                } else
                    free(p);
            }
        }
    }
    g_busy = false;
}

} // namespace

// Called by the rebuilt CFontManager_SelectAndLoadFont (font.cpp, 0x004ff140)
// right after QueryInterface writes the font glyph-atlas surface into the
// manager slot at B+0x14 (= fontRec(self)+0x08; the QI ppv out-parameter
// address is [EBP+id*0x220+0x14], 0x004ff856).  This replaces the removed
// Hook_Font RE_WRAP above, which read rec+0x14 - the archive WORD at B+0x20,
// not a surface - and therefore never tracked any font surface.
void Sprites_TrackFontSurface(void *surface)
{
    if (surface)
        Track(surface);
}

// Called by the rebuilt SpriteSheet_Load3/4 (sprite.cpp, 0x00502f80 / 0x00503280) after
// the surface is created and filled.  This replaces the removed Hook_Sheet3/Hook_Sheet4
// RE_WRAPs (which inspected the loader's out-slot after the original call).
void Sprites_TrackSurface(void *surface)
{
    if (surface)
        Track(surface);
}

// Call after the display/texture restore pass: Restore()s lost 2D sprite surfaces and refills them.
void Sprites_RestoreAll()
{
    if (!g_enabled)
        return;
    if (g_busy)
        return;
    g_busy = true;
    Prune();
    int tracked = g_nrecs, restored = 0, refilled = 0, failed = 0;
    for (int i = 0; i < g_nrecs; i++) {
        if (DropIfStale(i)) {
            i--;
            continue;
        }
        Rec &r = g_recs[i];
        if (((ComIsLostFn)Vt(r.surf)[0x60 / 4])(r.surf) != 0) {
            if (((ComRestoreFn)Vt(r.surf)[0x6c / 4])(r.surf) != 0) {
                failed++;
                continue;
            }
            restored++;
        }
        // refill unconditionally: someone else may have restored the surface (blank/garbage contents)
        if (Transfer(r.surf, r.pix, r.rowBytes, r.height, true))
            refilled++;
        else
            failed++;
    }
    re_log("sprite restore: tracked %d, restored %d, refilled %d, failed %d", tracked, restored, refilled, failed);
    g_busy = false;
}

// 0x00422ca0: the game's D3D/DirectDraw teardown (cdecl, no register args - callers
// 0x00425c6c / 0x00426214 / 0x00426c05 / 0x0050a330 set none; returns EAX, used by
// 0x00425c71). It releases [0x005fd488] and the DirectDraw object [0x005fe224]
// (0x00422d27..0x00422d36), which frees every surface we track. Forget the records first
// (W11 2026-11-08: mission start rebuilt DirectDraw, the next Prune AddRef'd a freed
// surface and jumped into heap memory).
// I102 (2026-11-08): 0x00422ca0 is now RE_REPLACE'd in src/game/d3dapp.cpp as
// D3DApp_Destroy (asm-checked IN FULL there), so the RE_WRAP here is dropped;
// d3dapp.cpp calls the shim below as its first step, keeping the W11 fix.
void SpriteRestore_ForgetTrackedSurfaces(void)
{
    if (g_nrecs)
        re_log("sprite restore: D3D teardown, forgetting %d tracked surfaces", g_nrecs);
    ForgetAll();
}
