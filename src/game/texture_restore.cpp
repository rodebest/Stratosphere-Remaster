// Texture restore after display loss (monitor power-off, mode switch, alt-tab).
// See docs/texture_loss_research.md ("Implemented fix").
//
//  0x425530  was wrapped here as Hook_Present until 2026-11-09: the function is now
//            REBUILT in d3dapp.cpp (D3D_Present, I102/M089d) and calls the exported
//            TextureRestore_PresentBegin/End shims below instead (one hook, not two).
//  0x422750  was wrapped here as Hook_Present2 until 2026-11-08: the function is now
//            REBUILT in d3dapp.cpp (D3DApp_ShowBackBuffer) and calls the exported
//            TextureRestore_PresentBegin/End shims below instead (one hook, not two).
//  The 0x4cb9c0 (name->flag table) and 0x4c9930 (sys-pair backup) pieces used to be RE_WRAP
//  hooks; those functions are rebuilt in src/game/texture_asset.cpp (M059) and call back into
//  the TextureFix_* functions at the bottom of this file.
//
// The game only Restore()s the 4 display surfaces; video-memory texture surfaces stay lost forever.
// After the original present returns we Restore() lost texture surfaces and re-upload their pixels
// from a freshly created copy (IDirect3DTexture::Load into the old texture, so handles stay valid).
// Tracing (env STRAT_RE_TRACE_SURFACE=1) logs lost display surfaces and texture creations.
#include "strat.h"
#include "texture_asset.h"
#include "../data/globals.h"
#include <stdlib.h>
#include <string.h>

void Hud_RequestFullRedraw(); // src/game/hud_redraw.cpp
void Sprites_RestoreAll();    // src/game/sprite_restore.cpp

namespace {

typedef void(__cdecl *FreeFn)(void *);
typedef void *(__cdecl *MallocFn)(size_t);
// 0x4c8920 (rebuilt in src/game/texture_asset.cpp): ECX = entry array, stack arg 2 = flags
// (2 = array: Release texture+surface of each 12-byte entry, then free(arr-4)); pops 4 bytes.
typedef void(__fastcall *ArrDtorFn)(void *arr, void *edx, int flags);

bool g_trace = getenv("STRAT_RE_TRACE_SURFACE") != 0;
int g_events = 0;
int g_texCreated = 0;
bool g_inRestore = false;
DWORD g_nextPass = 0;
int g_passesLeft = 0; // restore passes still allowed after an observed display loss
DWORD g_lastPoll = 0;  // last once-per-second lost-texture poll
int g_lostAtGiveUp = 0; // textures still lost when the last passes ran out (not re-polled for)

// name -> flag map of created textures (bounded)
const int kMaxNames = 2048;
const int kNameLen = 128;
struct NameFlag {
    char name[kNameLen];
    int flag;
};
NameFlag g_names[kMaxNames];
int g_nameCount = 0;

void RecordName(const char *name, int flag)
{
    if (!name || strlen(name) >= (size_t)kNameLen)
        return;
    for (int i = 0; i < g_nameCount; i++)
        if (strcmp(g_names[i].name, name) == 0) {
            g_names[i].flag = flag;
            return;
        }
    if (g_nameCount >= kMaxNames)
        return;
    strcpy(g_names[g_nameCount].name, name);
    g_names[g_nameCount].flag = flag;
    g_nameCount++;
}

bool LookupFlag(const char *name, int *flag)
{
    if (!name)
        return false;
    for (int i = 0; i < g_nameCount; i++)
        if (strcmp(g_names[i].name, name) == 0) {
            *flag = g_names[i].flag;
            return true;
        }
    return false;
}

// COM AddRef (vt+4) / Release (vt+8)
void ComAddRef(void *o)
{
    typedef unsigned long(__stdcall * Fn)(void *);
    ((Fn)(*(void ***)o)[1])(o);
}
void ComRelease(void *o)
{
    typedef unsigned long(__stdcall * Fn)(void *);
    ((Fn)(*(void ***)o)[2])(o);
}

// Backups of the sysmem pair per entry slot (&arr[i*3]); vid = the video surface stored there
// after the upgrade, used to detect stale records of freed objects whose memory was reused.
struct Backup {
    void *slot, *vid, *sysSurf, *sysTex;
};
const int kMaxBackups = 2048;  // hard cap (live mission ~113 texture objects); oldest dropped when full
const int kPruneMark = 512;    // prune once the table grows past this
const int kPruneStep = 512;    // ... and again after this many further records
const int kMaxEntries = 4096;  // sanity limit on the per-object entry count (arr[-1])
const DWORD kPruneIntervalMs = 15000;
Backup g_bk[kMaxBackups];
int g_bkCount = 0;
int g_nextPruneAt = kPruneMark;
DWORD g_lastPrune = 0;

const Backup *FindBackup(void *slot, void *vid)
{
    for (int i = 0; i < g_bkCount; i++)
        if (g_bk[i].slot == slot)
            return g_bk[i].vid == vid ? &g_bk[i] : 0;
    return 0;
}

void DropBackup(int i)
{
    if (g_bk[i].sysTex)
        ComRelease(g_bk[i].sysTex);
    if (g_bk[i].sysSurf)
        ComRelease(g_bk[i].sysSurf);
    g_bk[i] = g_bk[g_bkCount - 1];
    g_bkCount--;
}

// Drop backups whose slot is no longer inside a listed object (object freed by the game), except
// the newest ones (object under construction is not in the list yet). Releases both COM refs.
void PruneBackups()
{
    static bool live[kMaxBackups];
    for (int i = 0; i < g_bkCount; i++)
        live[i] = i >= g_bkCount - 256;
    int guard = 0;
    for (int *t = (int *)g_pTextureAssetList_5bdd7c; t && guard < 20000; t = (int *)t[3], ++guard) {
        int *arr = (int *)t[2];
        if (!arr)
            continue;
        int n = arr[-1];
        if (n > kMaxEntries)
            n = kMaxEntries;
        for (int e = 0; e < n; e++)
            for (int i = 0; i < g_bkCount; i++)
                if (g_bk[i].slot == &arr[e * 3])
                    live[i] = true;
    }
    for (int i = g_bkCount - 1; i >= 0; i--)
        if (!live[i]) {
            DropBackup(i); // swaps the last element into i; it was already examined (or is newest)
            live[i] = true;
        }
    g_nextPruneAt = g_bkCount + kPruneStep;
    if (g_nextPruneAt < kPruneMark)
        g_nextPruneAt = kPruneMark;
    g_lastPrune = GetTickCount();
}

// Hard cap fallback: release the oldest record, keeping the order of the rest.
void DropOldest()
{
    if (g_bkCount <= 0)
        return;
    if (g_bk[0].sysTex)
        ComRelease(g_bk[0].sysTex);
    if (g_bk[0].sysSurf)
        ComRelease(g_bk[0].sysSurf);
    memmove(&g_bk[0], &g_bk[1], (g_bkCount - 1) * sizeof(Backup));
    g_bkCount--;
}

// IDirectDrawSurface::IsLost (vtable +0x60); returns the HRESULT, 0 = DD_OK
HRESULT SurfIsLost(void *s)
{
    if (!s)
        return 0;
    typedef HRESULT(__stdcall * Fn)(void *);
    return ((Fn)(*(void ***)s)[0x60 / 4])(s);
}

HRESULT SurfRestore(void *s)
{
    typedef HRESULT(__stdcall * Fn)(void *);
    return ((Fn)(*(void ***)s)[0x6c / 4])(s);
}

// IDirect3DTexture::Load (vtable +0x18): this = destination, arg = source texture
HRESULT TexLoad(void *dst, void *src)
{
    typedef HRESULT(__stdcall * Fn)(void *, void *);
    return ((Fn)(*(void ***)dst)[0x18 / 4])(dst, src);
}

// IDirectDrawSurface::Blt (vtable +0x14): whole-surface copy src -> dst, waiting for the blitter
HRESULT SurfBlt(void *dst, void *src)
{
    typedef HRESULT(__stdcall * Fn)(void *, void *, void *, void *, DWORD, void *);
    return ((Fn)(*(void ***)dst)[0x14 / 4])(dst, 0, src, 0, 0x01000000, 0);
}

struct LostInfo {
    int primary, back, s238, s234;
    bool any() const { return primary || back || s238 || s234; }
};

LostInfo QuerySurfaces()
{
    LostInfo l;
    l.primary = SurfIsLost(g_pPrimarySurface_5fe22c) != 0;
    l.back = SurfIsLost(g_pBackBuffer_5fe230) != 0;
    l.s238 = SurfIsLost(g_pSurface_5fe238) != 0;
    l.s234 = SurfIsLost(g_BackBufferSurface_5fe234) != 0;
    return l;
}

// Walk the loaded-texture list (head 0x5bdd7c). Texture object: [0]=name, [1]=entry count,
// [2]=entry array (12-byte entries {surface, IDirect3DTexture, handle}, count at arr[-1]), [3]=next.
void CountTextures(int *total, int *lostTex, int *entries, int *lostEntries)
{
    *total = *lostTex = *entries = *lostEntries = 0;
    int guard = 0;
    for (int *t = (int *)g_pTextureAssetList_5bdd7c; t && guard < 20000; t = (int *)t[3], ++guard) {
        (*total)++;
        int *arr = (int *)t[2];
        if (!arr)
            continue;
        int n = arr[-1];
        bool lost = false;
        for (int i = 0; i < n && i < kMaxEntries; i++) {
            void *surf = (void *)arr[i * 3];
            if (!surf)
                continue;
            (*entries)++;
            if (SurfIsLost(surf) != 0) {
                (*lostEntries)++;
                lost = true;
            }
        }
        if (lost)
            (*lostTex)++;
    }
}

void LogState(const char *tag, const char *fn)
{
    int tot, lt, en, le;
    CountTextures(&tot, &lt, &en, &le);
    LostInfo l = QuerySurfaces();
    re_log("surface[%s %s] lost: primary=%d back=%d s238=%d s234=%d | textures=%d (lost=%d) surfaces=%d (lost=%d)", fn,
           tag, l.primary, l.back, l.s238, l.s234, tot, lt, en, le);
}

bool TextureHasLost(int *t)
{
    int *arr = (int *)t[2];
    if (!arr)
        return false;
    int n = arr[-1];
    for (int i = 0; i < n && i < kMaxEntries; i++) {
        void *surf = (void *)arr[i * 3];
        if (surf && SurfIsLost(surf) != 0)
            return true;
    }
    return false;
}

enum { RT_FAILED = 0, RT_OK = 1, RT_UNKNOWN = 2 };

// Restore one texture object. Returns RT_OK reloaded, RT_FAILED failed/retry later,
// RT_UNKNOWN name not in the table (cannot be reloaded).
int RestoreTexture(int *t)
{
    int *arr = (int *)t[2];
    const char *name = (const char *)t[0];
    if (!arr || !name)
        return RT_UNKNOWN;
    int n = arr[-1];
    if (n > kMaxEntries)
        n = kMaxEntries;
    // 1. Restore every lost surface
    for (int i = 0; i < n; i++) {
        void *surf = (void *)arr[i * 3];
        if (surf && SurfIsLost(surf) != 0) {
            HRESULT hr = SurfRestore(surf);
            if (hr != 0) {
                re_log("texture restore: Restore('%s'[%d]) failed hr=%08x", name, i, (unsigned)hr);
                return RT_FAILED;
            }
        }
    }
    // 1b. Stream-loaded textures (0x4c9b10): reload from the retained sysmem backups, no new
    //     object, no cache/list change, nothing to free.
    {
        int have = 0, ok = 0;
        for (int i = 0; i < n; i++) {
            void *dst = (void *)arr[i * 3 + 1];
            void *dsurf = (void *)arr[i * 3];
            const Backup *b = dsurf ? FindBackup(&arr[i * 3], dsurf) : 0;
            if (!b || !dst)
                continue;
            have++;
            HRESULT hr = TexLoad(dst, b->sysTex);
            if (hr != 0) {
                re_log("texture restore: Load(backup '%s'[%d]) failed hr=%08x, trying Blt", name, i, (unsigned)hr);
                hr = SurfBlt(dsurf, b->sysSurf);
            }
            if (hr == 0)
                ok++;
        }
        if (have)
            return ok == have ? RT_OK : RT_FAILED;
    }
    int flag = 0;
    if (!LookupFlag(name, &flag))
        return RT_UNKNOWN; // surfaces restored but pixels unknown; leave it
    // 2. Fresh copy from the original loader (does not touch the cache list). The object owns
    //    the name string (the game frees it with free()), so hand it a malloc'ed copy.
    size_t len = strlen(name) + 1;
    char *nm = (char *)crt_operator_new(len);
    if (!nm)
        return RT_FAILED;
    memcpy(nm, name, len);
    int *fresh = (int *)Texture_CreateAssetFromFile(nm, flag);
    if (!fresh)
        // Loader failed; retried at the next pass. `nm` is NOT freed here, on purpose (review
        // 2.10, asm read 2026-11-10): the loader (0x004cb9c0 -> 0x004cae90 / 0x004ca100) frees
        // the name itself on its late failure paths, after the object took it (MOV [EBX],EDI
        // at 0x004cafc3 / 0x004ca262, then free([EBX]) at 0x004cb020), but not on its early
        // ones (file open fails: RET at 0x004caefc / 0x004ca18f; 16-byte object alloc fails:
        // 0x004cafbf / 0x004ca25e; device not ready: 0x004ca13c). A NULL result does not say
        // which, so freeing here could free twice. The game's own caller (0x004a7840) does
        // the same. Cost: strlen(name)+1 bytes per failed attempt.
        return RT_FAILED;
    int *farr = (int *)fresh[2];
    int ok = 0;
    if (farr) {
        int fn = farr[-1];
        for (int i = 0; i < n && i < fn; i++) {
            void *dst = (void *)arr[i * 3 + 1];
            void *src = (void *)farr[i * 3 + 1];
            if (!dst || !src)
                continue;
            HRESULT hr = TexLoad(dst, src);
            if (hr == 0) {
                ok++;
                continue;
            }
            re_log("texture restore: Load('%s'[%d]) failed hr=%08x, trying Blt", name, i, (unsigned)hr);
            void *dsurf = (void *)arr[i * 3];
            void *ssurf = (void *)farr[i * 3];
            if (dsurf && ssurf) {
                hr = SurfBlt(dsurf, ssurf);
                re_log("texture restore: Blt('%s'[%d]) hr=%08x", name, i, (unsigned)hr);
                if (hr == 0)
                    ok++;
            }
        }
        // 3. Free the fresh object like the game's own failure path (0x4cb036): destroy entry
        //    array (releases texture + surface per entry, frees arr-4), free object, free name.
        RE_FUNC(ArrDtorFn, 0x4c8920)(farr, 0, 2);
    }
    crt_free(nm);
    crt_free(fresh);
    return ok == n ? RT_OK : RT_FAILED;
}

void RestoreAllTextures()
{
    if (g_inRestore)
        return;
    g_inRestore = true;
    int lostObjs = 0, reloaded = 0, failed = 0, unknown = 0, guard = 0;
    for (int *t = (int *)g_pTextureAssetList_5bdd7c; t && guard < 20000; t = (int *)t[3], ++guard) {
        if (!t[2] || !TextureHasLost(t))
            continue;
        lostObjs++;
        int r = RestoreTexture(t);
        if (r == RT_OK)
            reloaded++;
        else if (r == RT_UNKNOWN)
            unknown++;
        else
            failed++;
    }
    if (lostObjs)
        re_log("texture restore pass: lost=%d reloaded=%d failed=%d skipped-unknown=%d (names known=%d, backups=%d)", lostObjs,
               reloaded, failed, unknown, g_nameCount, g_bkCount);
    Sprites_RestoreAll(); // 2D art surfaces (cursor, fonts, sprite sheets); only touches lost ones
    if (reloaded > 0 && failed == 0)
        Hud_RequestFullRedraw();
    g_inRestore = false;
}

bool AnyTextureLost()
{
    int guard = 0;
    for (int *t = (int *)g_pTextureAssetList_5bdd7c; t && guard < 20000; t = (int *)t[3], ++guard)
        if (t[2] && TextureHasLost(t))
            return true;
    return false;
}

int CountLostTextures()
{
    int n = 0, guard = 0;
    for (int *t = (int *)g_pTextureAssetList_5bdd7c; t && guard < 20000; t = (int *)t[3], ++guard)
        if (t[2] && TextureHasLost(t))
            n++;
    return n;
}

// Split out of DoPresent 2026-11-08 (I102 chunk 2) so the REBUILT
// D3DApp_ShowBackBuffer at 0x00422750 (d3dapp.cpp) can bracket its own body
// with the same watch (the RE_WRAP here is gone - one hook per address).
static bool g_presentLog;
static bool g_presentBeforeLost; // before.any(), needed by the armed check in End

static void PresentBegin_(const char *fn, unsigned flags)
{
    LostInfo before = QuerySurfaces();
    g_presentBeforeLost = before.any();
    g_presentLog = g_trace && g_presentBeforeLost && g_events < 200;
    if (g_presentLog) {
        g_events++;
        re_log("surface: %s flags=%u display surfaces LOST (cursorMgr=%p)", fn, flags, g_pSoftwareCursorManager);
        LogState("before", fn);
    }
}

static int PresentEnd_(int r, const char *fn)
{
    if (g_presentLog) {
        re_log("surface: %s returned %d lastHR=%08x", fn, r, (unsigned)g_DDResult);
        LogState("after", fn);
    }
    // Run restore passes only after a display loss was observed (before or after the present
    // call): one pass at once, then up to 5 more at >= 1 s intervals while textures stay lost.
    bool lostNow = QuerySurfaces().any();
    DWORD now = GetTickCount();
    if (g_bkCount > kPruneMark && (DWORD)(now - g_lastPrune) >= kPruneIntervalMs)
        PruneBackups();
    // Second trigger: DDrawCompat (or another path) can restore the display surfaces before this
    // hook ever sees them lost, so also poll the textures themselves once per second. After the
    // passes are used up, only a new loss (more lost textures than at give-up) re-arms the poll.
    bool armed = g_presentBeforeLost || lostNow;
    if (!armed && g_passesLeft == 0 && (DWORD)(now - g_lastPoll) >= 1000) {
        g_lastPoll = now;
        int lostCount = CountLostTextures();
        if (lostCount > g_lostAtGiveUp) {
            re_log("texture restore: %d lost textures found by poll (display surfaces were already restored)",
                   lostCount);
            armed = true;
        } else if (lostCount < g_lostAtGiveUp)
            g_lostAtGiveUp = lostCount;
    }
    if (armed) {
        g_passesLeft = 6;
        g_nextPass = 0;
    }
    if (g_passesLeft > 0 && !lostNow && (g_nextPass == 0 || (int)(now - g_nextPass) >= 0)) {
        if (AnyTextureLost()) {
            g_passesLeft--;
            g_nextPass = (now + 1000) | 1;
            RestoreAllTextures();
            if (g_trace)
                LogState("after-restore", fn);
            if (!AnyTextureLost())
                g_passesLeft = 0;
            if (g_passesLeft == 0)
                g_lostAtGiveUp = CountLostTextures();
        } else {
            g_passesLeft = 0;
            g_lostAtGiveUp = 0;
        }
    }
    return r;
}

// DoPresent/Hook_Present removed 2026-11-09: 0x00425530 is rebuilt in
// d3dapp.cpp (D3D_Present) and brackets its body with the shims below
// (same as Hook_Present2 was removed 2026-11-08 for 0x00422750).

} // namespace

// Entry points for the rebuilt D3DApp_ShowBackBuffer (0x00422750, d3dapp.cpp):
// the same lost-surface watch that the RE_WRAP here used to run around the original.
void TextureRestore_PresentBegin(const char *fn, unsigned flags) { PresentBegin_(fn, flags); }
int TextureRestore_PresentEnd(int r, const char *fn) { return PresentEnd_(r, fn); }

// PT10: called by the rebuilt D3DApp_Destroy (0x00422ca0, d3dapp.cpp) before it releases the
// DirectDraw object. DirectDraw frees every surface it created then, whatever the refcount, so
// our AddRef'ed sysmem pairs die with it. Forget the records WITHOUT any COM call (same rule as
// sprite_restore's ForgetAll); a Release on them later (DropBackup from RecordBackup on a reused
// slot, PruneBackups, DropOldest) called through a freed vtable: CRASH at the next mission's
// texture upload (career TM1 -> TM2, dll ComRelease <- TextureFix_RecordBackup).
void TextureRestore_ForgetBackups(void)
{
    if (g_bkCount)
        re_log("texture restore: D3D teardown, forgetting %d backups", g_bkCount);
    g_bkCount = 0;
    g_nextPruneAt = kPruneMark;
}

// ---- entry points called by the M059 rebuilds in src/game/texture_asset.cpp ----

// 0x4cb9c0 rebuild: name->flag table + optional trace (was Hook_TexCreate).
void TextureFix_OnCreate(void *obj, const char *name, int flag)
{
    if (obj)
        RecordName((const char *)((int *)obj)[0], flag);
    if (g_trace) {
        g_texCreated++;
        re_log("texture create #%d name='%s' flag=%d -> %p (16bit-path=%d hw=%d)", g_texCreated, name ? name : "(null)",
               flag, obj, g_bWindowedMode_574b44 != 0, g_IsSoftwareRenderer_5fdc74 != 0);
    }
}

// 0x4c9930 rebuild: record the AddRef'ed system pair (was Hook_Upgrade; the rebuild only calls
// this when the original body returns nonzero). Takes ownership of both references.
void TextureFix_RecordBackup(void *surfSlot, void *sysSurf, void *sysTex)
{
    if (g_bkCount >= g_nextPruneAt || g_bkCount >= kMaxBackups)
        PruneBackups();
    if (g_bkCount >= kMaxBackups)
        DropOldest();
    // replace a stale record for the same slot
    for (int i = 0; i < g_bkCount; i++)
        if (g_bk[i].slot == surfSlot) {
            DropBackup(i);
            break;
        }
    if (g_bkCount < kMaxBackups) {
        Backup b = {surfSlot, *(void **)surfSlot, sysSurf, sysTex};
        g_bk[g_bkCount++] = b;
        return;
    }
    if (sysTex)
        ComRelease(sysTex);
    if (sysSurf)
        ComRelease(sysSurf);
}

// The 0x425530 wrap hook (Hook_Present, 11 B prologue MOV EAX,[0x574be0] +
// SUB ESP,0x3c8) was removed 2026-11-09: 0x00425530 is now rebuilt in
// d3dapp.cpp (D3D_Present, RE_REPLACE_SIG with the "a1e04b5700" sig).
// The 0x422750 wrap hook (Hook_Present2, 11 B prologue) was removed
// 2026-11-08: 0x00422750 is now rebuilt in d3dapp.cpp, whose body calls the
// TextureRestore_PresentBegin/End shims above.
// 0x4cb9c0 and 0x4c9930 are no longer wrapped: rebuilt with the fix integrated in
// src/game/texture_asset.cpp (RE_REPLACE_SIG there).
