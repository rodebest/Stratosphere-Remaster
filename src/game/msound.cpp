// Rebuilt from strat.exe v1.00: msound.cpp (music stream handle API)
//
// Data model (offsets from the original):
//   handle  (8 bytes): [0]=node*, [4]=generation
//   node:  [0x00]=file struct*, [0x08]=byte, [0x09]=fade dir byte, [0x0c]=fade steps, [0x10]=fade vol,
//          [0x14]=loop count, [0x18]=sinfo*, [0x1c]=IDirectSoundBuffer*, [0x20]=playing byte,
//          [0x28]=generation, [0x30]=prev, [0x34]=next
//   sinfo: [0x00]=mmio handle, [0x04]=offset, [0x08]=dword, [0x0c]=state byte, [0x20]=dword, [0x24]=ptr
//   this (sound manager): [0x388]=cursor node, [0x38c]=list head, [0x398]=count, [0x88c]=CRITICAL_SECTION
// Inlined in every function: handle valid <=> handle && handle[0] && handle[0]->[0x28] == handle[1].
//
// Return values: the originals set only AL (or EAX = -1/0); the upper EAX bytes are leftovers.
// We return full ints (-1 failure, 1 success); callers only test AL / EAX.
// I6 batch 1 (M025 reply): added 0x51eac0 StratIOProc, 0x51ed00 SoundInit,
// 0x51ed50 SoundShutdown, 0x51ef20 SoundInitDevice, 0x51f360 SoundWavOpen,
// 0x51f480 SoundWaveFormatRead, 0x51f6f0 SoundStreamRefill, 0x51fba0 SoundStreamPump,
// 0x520150 SoundCreateNode, 0x5205a0 SoundPlayObject, 0x520d60 SoundCreateObject,
// 0x520f10 SoundCreateBuffer. I6 batch 2: 0x521200 SoundBankLoad,
// 0x521810 SoundStreamCreate, 0x521e90 SoundWavLength, 0x521f40 SoundThreadProc -
// all 16 M025 functions are now in. I7 (M026 reply) adds the queued/positional
// channel layer: 0x521fe0/0x5220f0/0x5221c0/0x5221e0/0x5223c0/0x522790/0x5227b0/
// 0x522990/0x522a30.
// 0x403f60 (called by the originals on error paths) is a bare RET - kept as a real
// call in the new functions so the call sites match 1:1; it does nothing.
// Tracing (STRAT_RE_TRACE_MUSIC=1) of Play/Crossfade/DestroyStream lives here (moved from music_trace.cpp).

#include "../core/re.h"
#include "../core/config.h"
#include "strat.h"
#include "msound.h"
#include "x87.h"      // ld locals + x87_ftol/x87_fsqrt/comparison helpers for the I7 FPU maths.
                      // NOTE: deliberately without the `excess-precision=standard` pragma the
                      // x87.h header comment suggests - that would change float codegen of the
                      // already-integrated I6 functions here. The I7 code below carries explicit
                      // (float) casts wherever the original stores through a dword slot.
#include <dsound.h>
#include <stdlib.h>
#include <string.h>

// M11 stop-race helpers, defined in sound_fixes.cpp. Its RE_WRAP_SIG hooks at
// 0x51ed50/0x51ef20 are merged into SoundShutdown/SoundInitDevice below; the
// helpers (and the [misc] soundinitfix parse + R4 log lines) stay there.
extern int g_soundInitFix;      // -1 = not parsed yet
void SoundFix_Init(void);
int SoundFix_StopBody(uintptr_t obj);

// Music stream EOF/lost-buffer fix (was an unconditional RE_WRAP of 0x51f6f0 in
// music.cpp). Now merged into SoundStreamRefill, behind [misc] musicstreamfix
// (default 1 since 140-ini - buffer loss on Win11/DDrawCompat is the normal mode-change /
// alt-tab case; this reverts the M143-C2 2026-11-27 default 0, see docs/deviations.md.
// 0 or strict-1998 = the old wrap's absence = stock original logic).
int g_musicStreamFix = -1;
// 3D pan projection fix (used by SoundSetChannelPos below). The original multiplies
// BOTH dot products by the same delta component (FMUL [ESP+0x1c]/[0x20]/[0x24]
// twice each at 0x00522600/0x0052260a etc), so the projected vector is wrong off
// the camera axes. Default 0 = original behaviour; 1 = project each basis-vector
// dot onto its own axis.
static int g_sound3dPanFix = -1;
static void Msound_StreamFixInit(void)
{
    // 140-ini: strict-1998 forces the original logic for every sound switch, even
    // against ini fix keys. musicstreamfix defaults to 1 (see the note above);
    // sound3dpanfix is a pure 1998 bug fix, its default stays 0.
    g_musicStreamFix = Config_Strict1998() ? 0 : Config_Bool("misc", "musicstreamfix", 1);
    g_sound3dPanFix = Config_Strict1998() ? 0 : Config_Bool("misc", "sound3dpanfix", 0);
    re_log("sound: MusicStreamFix=%d Sound3dPanFix=%d", g_musicStreamFix, g_sound3dPanFix);
}

// Helpers without an original entry point (the original inlined this code at
// several sites); shared with later msound batches.
void Sound_LogDSResult(HRESULT hr)
{
    const char *msg;
    switch ((uint32_t)hr) {
    case 0x80004002u: msg = g_StrErrDsNoInterface;  break;
    case 0x80040110u: msg = g_StrErrDsNoAggreg;     break;
    case 0x8007000eu: msg = g_StrErrDsOutOfMem;     break;
    case 0x80070057u: msg = g_StrErrDsInvalidParam; break;
    case 0x8878000au: msg = g_StrErrDsAllocated;    break;
    case 0x8878001eu: msg = g_StrErrDsCtrlUnavail;  break;
    case 0x88780032u: msg = g_StrErrDsInvalidCall;  break;
    case 0x88780046u: msg = g_StrErrDsPrioLevel;    break;
    case 0x88780064u: msg = g_StrErrDsBadFormat;    break;
    case 0x88780078u: msg = g_StrErrDsNoDriver;     break;
    case 0x88780082u: msg = g_StrErrDsAlreadyInit;  break;
    case 0x88780096u: msg = g_StrErrDsUninit;       break;
    default:          msg = g_StrErrDsDefault;      break;
    }
    NullSub_00403f60(msg);
}

void Sound_FreeSoundObject(SoundObject *obj)
{
    if (!obj)
        return;
    if (obj->dsBuffer) {
        obj->dsBuffer->Release();
        obj->dsBuffer = NULL;
    }
    Mem_Free(obj->wacHeader);
    Mem_Free(obj->compressedData);
    if (obj->info) {
        Mem_Free(obj->info->name);
        Mem_Free(obj->info);
    }
    if (obj->dsbd.lpwfxFormat)
        Mem_Free(obj->dsbd.lpwfxFormat);
    Mem_Free(obj);
}

// Queue-pool free lists (stride 0x20 nodes at this+0x3a4, two lists of 16).
// Chain shape verified at the init writes 0x0051f168..0x0051f1d6 (prev at +0x1c,
// next at +0x18, list heads at +0x7a4/+0x7ac zeroed / set to the pool base).
void Sound_ResetQueues(SoundManager *self)
{
    for (int q = 0; q < 2; ++q) {
        int base = q * 16;
        self->queuePool[base].prev = NULL;
        self->queuePool[base].next = &self->queuePool[base + 1];
        for (int i = 1; i < 15; ++i) {
            self->queuePool[base + i].prev = &self->queuePool[base + i - 1];
            self->queuePool[base + i].next = &self->queuePool[base + i + 1];
        }
        self->queuePool[base + 15].prev = &self->queuePool[base + 14];
        self->queuePool[base + 15].next = NULL;
        self->queueHead[q] = NULL;
        self->queueFreeHead[q] = &self->queuePool[base];
    }
}

// Clock read as the msound originals do: tick = frozen ? cached : timeGetTime()-epoch.
uint32_t Sound_GetClockTick()
{
    if (g_ClockPauseCount_5bd960 != 0)
        return g_ClockPausedAt_5bd964;
    return timeGetTime() - g_ClockBaseTick_5bd968;
}

namespace {

bool g_trace = getenv("STRAT_RE_TRACE_MUSIC") != 0;

typedef BOOL(__stdcall *MmioCloseFn)(void *, UINT);
typedef LONG(__stdcall *MmioSeekFn)(void *, LONG, int);
typedef void(__cdecl *FreeFn)(void *);
typedef void(__stdcall *CsFn)(CRITICAL_SECTION *);

inline uint32_t &U32(void *p, uintptr_t off) { return *(uint32_t *)((uintptr_t)p + off); }
inline uint8_t &U8(void *p, uintptr_t off) { return *(uint8_t *)((uintptr_t)p + off); }
inline void *&PTR(void *p, uintptr_t off) { return *(void **)((uintptr_t)p + off); }

// 0x60058c / 0x600618: Enter/LeaveCriticalSection import slots.
// M128-fix-1 (standalone): those slots are .idata in the 1998 image but .text in
// build/strat_re.exe, so the exe build calls the real kernel32 APIs directly (winmm/
// kernel32 are linked by build.ps1 -Standalone); the #else bodies are byte-identical
// to the proxy code before this fix.
#ifdef STRAT_STANDALONE
inline void cs_enter(CRITICAL_SECTION *cs) { EnterCriticalSection(cs); }
inline void cs_leave(CRITICAL_SECTION *cs) { LeaveCriticalSection(cs); }
#else
inline void cs_enter(CRITICAL_SECTION *cs) { (*(CsFn *)0x60058c)(cs); }
inline void cs_leave(CRITICAL_SECTION *cs) { (*(CsFn *)0x600618)(cs); }
#endif
inline void free_(void *p) { crt_free(p); }

inline bool valid(void *h)
{
    if (!h)
        return false;
    void *node = PTR(h, 0);
    if (!node)
        return false;
    return U32(node, 0x28) == U32(h, 4);
}

// COM calls on the DirectSound buffer (stdcall, this pushed).
inline void ds_stop(void *ds) { ((HRESULT(__stdcall *)(void *))(*(void ***)ds)[0x48 / 4])(ds); }
inline void ds_release(void *ds) { ((ULONG(__stdcall *)(void *))(*(void ***)ds)[0x08 / 4])(ds); }

int state_of(void *h)
{
    if (!h || !PTR(h, 0))
        return -1;
    void *sinfo = PTR(PTR(h, 0), 0x18);
    return sinfo ? U8(sinfo, 0x0c) : -1;
}

// 0x5200e0: __stdcall(node), RET 4. Rewind the stream data source (EAX unspecified in original).
void __stdcall Sound_ResetStreamPos(void *node)
{
    void *file = PTR(node, 0);
    uint32_t mode = U32(file, 0x28);
    void *sinfo = PTR(node, 0x18);
    if (mode) {
        void *obj = PTR(sinfo, 0);
        uint32_t arg = U32(sinfo, 4);
        ((int(__thiscall *)(void *, uint32_t, int))(*(void ***)obj)[0x10 / 4])(obj, arg, 0);
        sinfo = PTR(node, 0x18);
        *(uint16_t *)((uintptr_t)PTR(sinfo, 0x24) + 8) = 0;
        sinfo = PTR(node, 0x18);
        *(uint16_t *)((uintptr_t)PTR(sinfo, 0x24) + 0xa) = 0;
        sinfo = PTR(node, 0x18);
        U32(sinfo, 8) = 0;
    } else {
// M128-fix-1 (standalone): 0x6007c0 is the mmioSeek import slot in the 1998 .idata,
// .text in build/strat_re.exe; mmioSeek is declared via mmsystem.h (already in scope:
// mmioOpenA/mmioDescend below) and winmm is linked by build.ps1 -Standalone.
#ifdef STRAT_STANDALONE
        mmioSeek((HMMIO)PTR(sinfo, 0), (LONG)U32(sinfo, 4), 0); // mmioSeek(h, off, SEEK_SET)
#else
        (*(MmioSeekFn *)0x6007c0)(PTR(sinfo, 0), (LONG)U32(sinfo, 4), 0); // mmioSeek(h, off, SEEK_SET)
#endif
        sinfo = PTR(node, 0x18);
        U32(sinfo, 8) = 0;
    }
}

// 0x5208a0: __thiscall(this unused, handle, loop_count), RET 8. Start a stream: playing byte=1,
// loop count stored, state=2; Play(0,0,flags) with flags=0 only if SoundObject::dataSize
// ([[node]+0]+0x04, deref stops at the SoundObject) <= 0x2b140 and loop==0,
// else DSBPLAY_LOOPING. Returns 1, or -1 if handle invalid / sinfo null.
int __thiscall Sound_Play(void *self, void *h, int loop)
{
    (void)self;
    int st_before = g_trace ? state_of(h) : 0;
    void *caller = __builtin_return_address(0);
    int ret;
    if (!valid(h) || !PTR(PTR(h, 0), 0x18)) {
        ret = -1;
    } else {
        void *node = PTR(h, 0);
        U8(node, 0x20) = 1;
        U32(PTR(h, 0), 0x14) = (uint32_t)loop;
        U8(PTR(PTR(h, 0), 0x18), 0x0c) = 2;
        node = PTR(h, 0);
        // Deref chain FIXED in M144-22 (session 544; review r2_s0013 was right):
        // 0x005208e4 8b00 EAX=[EAX] with EAX=handle -> EAX=node (a RE-LOAD);
        // 0x005208e6 8b10 EDX=[node+0x00] = SoundObject (msound.h:309 SoundNode::soundObj);
        // 0x005208e8 817a04 CMP dword [EDX+0x04],0x2b140 = SoundObject::dataSize
        // (msound.h:251/262) -- exactly TWO loads from node. The M136w code added a
        // third (PTR(PTR(node,0),0) = SoundObject::dsBuffer, then +0x04 inside the
        // DSound buffer object), which its own comment ("EDX=[node+0x00];
        // CMP [EDX+0x04]") contradicts: soundObj+0x00 as dsBuffer matters for OTHER
        // sites (0x00520621/0x0052062b create gate), not for this compare. The
        // parked Q87 test's fixture was built for the wrong chain; corrected there.
        // The Play CALL obj stays node+0x1c (0x005208f5 MOV EAX,[EAX+0x1c]).
        void *soundObj = PTR(node, 0);
        void *ds = PTR(node, 0x1c);
        DWORD flags = (U32(soundObj, 4) <= 0x2b140 && loop == 0) ? 0 : DSBPLAY_LOOPING;
        ((HRESULT(__stdcall *)(void *, DWORD, DWORD, DWORD))(*(void ***)ds)[0x30 / 4])(ds, 0, 0, flags);
        ret = 1;
    }
    if (g_trace)
        re_log("Sound_Play(0x5208a0) handle=%p loop=%d (st %d->%d) caller=%p -> ret=%d", h, loop, st_before,
               state_of(h), caller, ret);
    return ret;
}

// 0x520930: __thiscall(this unused, handle), RET 4. Pause: Stop() the buffer, state = 3.
// Returns 1, or -1 if invalid.
int __thiscall Sound_Pause(void *self, void *h)
{
    (void)self;
    if (!valid(h))
        return -1;
    void *node = PTR(h, 0);
    if (PTR(node, 0x18)) {
        ds_stop(PTR(node, 0x1c));
        U8(PTR(PTR(h, 0), 0x18), 0x0c) = 3;
    }
    return 1;
}

// 0x520980: __thiscall(this unused, handle, value), RET 8. If state is 2/4: fade-out
// (node+9=1, steps 300, vol -5000), then state=5 and sinfo+0x20=value; otherwise like Pause.
// Quirk: sinfo is dereferenced without a null check. Returns 1, or -1 if invalid.
int __thiscall Sound_Crossfade(void *self, void *h, uint32_t value)
{
    (void)self;
    int st_before = g_trace ? state_of(h) : 0;
    void *caller = __builtin_return_address(0);
    int ret = 1;
    if (!valid(h)) {
        ret = -1;
    } else {
        void *node = PTR(h, 0);
        void *sinfo = PTR(node, 0x18);
        uint8_t st = U8(sinfo, 0x0c);
        if (st == 2 || st == 4) {
            if (valid(h)) {
                U8(node, 0x09) = 1;
                U32(PTR(h, 0), 0x0c) = 300;
                U32(PTR(h, 0), 0x10) = 0xffffec78;
            }
            U8(PTR(PTR(h, 0), 0x18), 0x0c) = 5;
            U32(PTR(PTR(h, 0), 0x18), 0x20) = value;
        } else if (!valid(h)) {
            ret = -1;
        } else if (sinfo) {
            ds_stop(PTR(node, 0x1c));
            U8(PTR(PTR(h, 0), 0x18), 0x0c) = 3;
        }
    }
    if (g_trace)
        re_log("Sound_Crossfade(0x520980) handle=%p value=%u (st %d->%d) caller=%p -> ret=%d", h, value,
               st_before, state_of(h), caller, ret);
    return ret;
}

// 0x520a60: __thiscall(this unused, handle), RET 4. Stop() the buffer, clear playing byte (+0x20).
int __thiscall Sound_Stop(void *self, void *h)
{
    (void)self;
    if (!valid(h))
        return -1;
    void *node = PTR(h, 0);
    ds_stop(PTR(node, 0x1c));
    U8(PTR(h, 0), 0x20) = 0;
    return 1;
}

// 0x520ab0: __thiscall(this, handle), RET 4. Under the CS (this+0x88c): release the DS buffer,
// unlink node (fix cursor +0x388, prev/next), clear generation (+0x28), push to list head (+0x38c),
// count (+0x398)--. Returns 1, or -1 if invalid (CS left first).
int __thiscall Sound_ReleaseNode(void *self, void *h)
{
    CRITICAL_SECTION *cs = (CRITICAL_SECTION *)((uintptr_t)self + 0x88c);
    cs_enter(cs);
    if (!valid(h)) {
        cs_leave(cs);
        return -1;
    }
    void *node = PTR(h, 0);
    void *ds = PTR(node, 0x1c);
    if (ds)
        ds_release(ds); // else: original calls 0x403f60 (bare RET)
    node = PTR(h, 0);
    if (PTR(self, 0x388) == node)
        PTR(self, 0x388) = PTR(node, 0x34);
    node = PTR(h, 0);
    void *prev = PTR(node, 0x30);
    if (prev)
        PTR(prev, 0x34) = PTR(node, 0x34);
    node = PTR(h, 0);
    void *next = PTR(node, 0x34);
    if (next)
        PTR(next, 0x30) = PTR(node, 0x30);
    node = PTR(h, 0);
    PTR(node, 0x30) = 0;
    node = PTR(h, 0);
    U32(node, 0x28) = 0;
    void *head = PTR(self, 0x38c);
    if (!head) {
        PTR(PTR(h, 0), 0x34) = 0;
    } else {
        PTR(head, 0x30) = PTR(h, 0);
        PTR(PTR(h, 0), 0x34) = PTR(self, 0x38c);
    }
    PTR(self, 0x38c) = PTR(h, 0);
    U32(self, 0x398) = U32(self, 0x398) - 1;
    cs_leave(cs);
    return 1;
}

// 0x520bb0 body. Under the CS (this+0x88c): mmioClose, free sinfo, release/free the file struct,
// clear node bytes +8/+0x20 and the handle itself. The node is not freed.
// Quirk: mmioClose reads sinfo[0] without a null check.
int destroy_impl(void *self, void *h, void *caller)
{
    if (g_trace) {
        void *node = 0;
        uint32_t gen = 0;
        if (h) {
            node = PTR(h, 0);
            gen = U32(h, 4);
        }
        re_log("Sound_DestroyStream(0x520bb0) handle=%p (node=%p gen=%u) caller=%p", h, node, gen, caller);
    }
    CRITICAL_SECTION *cs = (CRITICAL_SECTION *)((uintptr_t)self + 0x88c);
    cs_enter(cs);
    if (!valid(h)) {
        cs_leave(cs);
        return -1;
    }
    // M128-fix-1 (standalone): slot 0x6007c8 = mmioClose import slot (.idata 1998 /
    // .text in the exe); call the API directly there (same as line 760 already does).
#ifdef STRAT_STANDALONE
    mmioClose((HMMIO)PTR(PTR(PTR(h, 0), 0x18), 0), 0);
#else
    (*(MmioCloseFn *)0x6007c8)(PTR(PTR(PTR(h, 0), 0x18), 0), 0);
#endif
    void *sinfo = PTR(PTR(h, 0), 0x18);
    if (sinfo) {
        if (PTR(sinfo, 0x24)) {
            free_(PTR(sinfo, 0x24));
            PTR(sinfo, 0x24) = 0;
        }
        free_(sinfo);
    }
    PTR(PTR(h, 0), 0x18) = 0;
    void *file = PTR(PTR(h, 0), 0);
    if (file) {
        void *com = PTR(file, 0);
        if (com) {
            ds_release(com);
            PTR(file, 0) = 0;
        }
        free_(PTR(file, 0x30));
        free_(PTR(file, 0x2c));
        void *p10 = PTR(file, 0x10);
        if (p10) {
            free_(PTR(p10, 0));
            free_(p10);
        }
        if (PTR(file, 0x24))
            free_(PTR(file, 0x24));
        free_(file);
    }
    U8(PTR(h, 0), 0x08) = 0;
    U8(PTR(h, 0), 0x20) = 0;
    PTR(h, 0) = 0;
    U32(h, 4) = 0;
    cs_leave(cs);
    return 1;
}

// 0x520bb0: __thiscall(this, handle), RET 4. AL-only contract (M144-11 asm re-read
// 2026-11-29): 0x00520be7 `OR AL,0xff` / 0x00520ca8 `MOV AL,1` leave the upper EAX
// bits as the LeaveCriticalSection [0x00600618] leftovers; none of the 24 CALL sites
// reads EAX (sampled 0x0042471e/0x00425c03/0x004fb46f/0x0050d7f5/0x0051fc90/0x00520d38
// - POP/MOV-global/MOV-byte/JMP right after), and the self-test compares (uint8_t)r.
// The int -1 (AL=0xff) / 1 below therefore matches where the original is observable.
int __thiscall Sound_DestroyStream(void *self, void *h)
{
    return destroy_impl(self, h, __builtin_return_address(0));
}

// 0x520cb0: __stdcall(handle, volume), RET 8. IDirectSoundBuffer::SetVolume (vtbl+0x3c);
// returns its HRESULT, or -1 if the handle is invalid.
int __stdcall Sound_SetVolume(void *h, int volume)
{
    if (valid(h)) {
        void *ds = PTR(PTR(h, 0), 0x1c);
        return ((int(__stdcall *)(void *, int))(*(void ***)ds)[0x3c / 4])(ds, volume);
    }
    return -1;
}

// 0x520d00: __thiscall(this, handle), RET 4 (ECX forwarded to DestroyStream). If state == 3 destroy
// the stream now (returns its result); else start a fade-out (node+9=0xff, steps 100, vol -10000), return 1.
int __thiscall Sound_StopFade(void *self, void *h)
{
    if (!valid(h))
        return -1;
    void *node = PTR(h, 0);
    if (U8(PTR(node, 0x18), 0x0c) == 3)
        return destroy_impl(self, h, RE_FUNC(void *, 0x00520d3d));
    U8(node, 0x09) = 0xff;
    U32(PTR(h, 0), 0x0c) = 100;
    U32(PTR(h, 0), 0x10) = 0xffffd8f0;
    return 1;
}

// 0x521fa0: __stdcall(handle), RET 4. Returns the node's playing byte (+0x20), 0 if invalid.
int __stdcall Sound_IsPlaying(void *h)
{
    if (!valid(h))
        return 0;
    return U8(PTR(h, 0), 0x20);
}

// Merged stop-thread block for both owners of the streaming thread (SoundShutdown
// 0x51ed50 and SoundInitDevice 0x51ef20). Stock logic (asm 0x0051ed5b..0x0051eda1,
// 0x0051f1f8..0x0051f246): plain store stop=1, SetEvent, bare spin on the ack for
// up to 1500 ms (timeGetTime < start+0x5dc), then CloseHandle. The fix delegates to
// SoundFix_StopBody (interlocked store/read + 10 s budget + R4 log lines); it runs
// the same stop sequence with a barrier, so the stock sequence after it is not
// needed. Guards DIFFER per site (Ghidra disassemble_function 0x0051ed50 + asm
// slice 0x0051f1f8..0x0051f24e THIS session, review 1126 CHECK 0x0051ed50):
// SoundShutdown gates ONLY on the thread handle (0x0051ed5b
// `CMP dword ptr [EDI + 0x888],-0x1` / 0x0051ed62 `743d JZ 0x0051eda1`) - with
// stopEvent == NULL it still stores stopRequested=1 (0x0051ed7b), pushes the NULL
// handle (0x0051ed74) and calls SetEvent (0x0051ed85 `FF 15 80 05 60 00`; kernel32
// rejects the invalid handle, no fault) and spins on the ack for up to 1500 ms.
// SoundInitDevice additionally requires the event BEFORE the handle test:
// 0x0051f1f8 `39ae7c080000 CMP dword ptr [ESI + 0x87c],EBP` / 0x0051f1fe JZ, then
// 0x0051f200 the same -1 handle test / 0x0051f207 JZ. The CloseHandle tail is
// guarded by stopEvent != 0 at both sites (0x0051eda7-0edab, 0x0051f24c-24e).
static void Sound_StopThread(SoundManager *self, bool requireEvent)
{
    if (g_soundInitFix < 0)
        SoundFix_Init();
    if (g_soundInitFix) {
        SoundFix_StopBody((uintptr_t)self);
    } else if (self->threadHandle != (HANDLE)(intptr_t)-1 &&
               (!requireEvent || self->stopEvent != NULL)) {
        DWORD start = timeGetTime();
        self->stopRequested = 1;
        SetEvent(self->stopEvent);
        while (*(volatile int32_t *)&self->threadExited == 0 && timeGetTime() < start + 0x5dc) {
        }
    }
    if (self->stopEvent != NULL) {
        CloseHandle(self->stopEvent);
        self->stopEvent = NULL;
    }
}

// 0x0051eac0: __stdcall(LPSTR lpmmioinfo, UINT uMsg, LPARAM lParam1, LPARAM lParam2),
// RET 0x10 (verified: all returns RET 0x10). Custom 'DOS ' MMIO IOProc bridging WinMM
// to CVirtualFile; MMIOINFO slots +0x2c = position cache, +0x30 = CVirtualFile*.
// The switch is keyed on the RAW uMsg values of the original jump table, NOT on the
// MinGW mmiscapi.h MMIOM_* spelling (mmiscapi.h: MMIOM_READ=MMIO_READ=1,
// MMIOM_WRITE=MMIO_WRITE, MMIOM_WRITEFLUSH=5 - a different numeric mapping). The
// 1998 table at 0x0051ec80 (Ghidra read_memory this session: f7eb5100 25ec5100
// 53ec5100 daea5100 dbeb5100 25ec5100) maps 0->Read (0x0051ebf7, vtable+0x20),
// 1->Write (0x0051ec25, vtable+0x2c), 2->Seek (0x0051ec53, +0x10), 3->Open
// (0x0051eada), 4->Close (0x0051ebdb), 5->Write again (0x0051ec25 = WRITEFLUSH);
// uMsg > 5 (0x0051eac9 CMP EAX,5 / JZ..JA 0x0051ec74) returns 0 (EBP=0). The old
// named cases put READ at uMsg=1, where the original WRITES (M136w fix).
LRESULT __stdcall StratIOProc(LPSTR lpmmioinfo, UINT uMsg, LPARAM lParam1, LPARAM lParam2)
{
    switch (uMsg) {
    case 0: {  // READ -> CVirtualFile vtable+0x20
        CVirtualFile *file = *(CVirtualFile **)(lpmmioinfo + 0x30);
        int32_t bytesRead = file->vtable->Read(file, (void *)lParam1, 1, (int32_t)lParam2);
        file = *(CVirtualFile **)(lpmmioinfo + 0x30);
        *(int32_t *)(lpmmioinfo + 0x2c) = file->vtable->Tell(file);
        return bytesRead;
    }
    case 1:    // WRITE
    case 5: {  // WRITEFLUSH (0x0051ec80 table entry 5 == entry 1)
        CVirtualFile *file = *(CVirtualFile **)(lpmmioinfo + 0x30);
        int32_t bytesWritten = file->vtable->Write(file, (const void *)lParam1, 1, (int32_t)lParam2);
        file = *(CVirtualFile **)(lpmmioinfo + 0x30);
        *(int32_t *)(lpmmioinfo + 0x2c) = file->vtable->Tell(file);
        return bytesWritten;
    }
    case 2: {  // SEEK -> CVirtualFile vtable+0x10
        CVirtualFile *file = *(CVirtualFile **)(lpmmioinfo + 0x30);
        file->vtable->Seek(file, (int32_t)lParam1, (int32_t)lParam2);
        file = *(CVirtualFile **)(lpmmioinfo + 0x30);
        *(int32_t *)(lpmmioinfo + 0x2c) = file->vtable->Tell(file);
        return 0;
    }
    case 3: {  // OPEN
        uint32_t flags = *(uint32_t *)lpmmioinfo;
        // M144-11 (session 592, asm 0x0051eada..0x0051ebc7): the modeStr buffer IS
        // the dead first-argument stack slot. After the 4 entry PUSHes (0x0051eac4-
        // eacc) lpmmioinfo sits at E+0x4 = [ESP+0x14] here (0x0051eada MOV EBX,
        // [ESP+0x14] keeps it alive in EBX); 0x0051eafa LEA ESI,[ESP+0x14],
        // 0x0051eb04 MOV [ESP+0x14],ESI and the REP MOVSD/MOVSB at 0x0051eb57/
        // 0x0051eb5e (SCASB count includes the NUL) copy "rb"/"wb"/"r+b" over those
        // 4 bytes, and 0x0051ebb0 LEA EDX,[ESP+0x20] (depth E-0x1c after three
        // PUSHes) hands the callee the same slot. When (flags & 3) == 3 NO copy runs
        // (0x0051eaee JNZ 0x0051eb60) - the callee then sees the raw 4 bytes of the
        // pushed lpmmioinfo pointer as the mode string, and when (flags & 0x70) >
        // 0x40 the share switch's JA leg 0x0051eb66 takes 0x0051eb97 MOV EAX,
        // [ESP+0x14] - the same slot's VALUE as shflag, not (flags & 0x70). The slot
        // was written by the caller's PUSH, so this is a deterministic stale reuse:
        // mirrored by seeding one uint32 view with the pointer (a char[] init to ""
        // would feed the callee bytes 1998 never passed; the old form diverged for
        // both arms, review rows uninitialized_stack_buffer + switch_default_uninit_
        // stack_slot).
        uint32_t modeSlot = (uint32_t)(uintptr_t)lpmmioinfo;
        uint32_t rwMode = flags & 3;
        if (rwMode == 0)
            strcpy((char *)&modeSlot, g_StrModeRb_5414a4);   // 0x0051eb34, "rb" = 3 bytes
        else if (rwMode == 1)
            strcpy((char *)&modeSlot, g_StrModeWb_5414cc);   // 0x0051eb12, "wb"
        else if (rwMode == 2)
            strcpy((char *)&modeSlot, g_StrModeRPlusB);      // 0x0051eaf0, "r+b" fills all 4
        uint32_t shflag = flags & 0x70;                      // 0x0051eb60 AND EDX,0x70
        if (shflag > 0x40)                                   // 0x0051eb66 JA 0x0051eb97
            shflag = modeSlot;                               // 0x0051eb97 MOV EAX,[ESP+0x14]
        CVirtualFile *file = CFileManager_OpenFileShared(
            g_pFileManager_5eaec0, (const char *)lParam1, (const char *)&modeSlot,
            (int)shflag, g_StrMsoundCpp, 0xb9);
        *(CVirtualFile **)(lpmmioinfo + 0x30) = file;
        *(uint32_t *)(lpmmioinfo + 0x2c) = 0;
        if (!file)
            return 0x103;
        return 0;
    }
    case 4:    // CLOSE
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)(lpmmioinfo + 0x30));
        return 0;
    default:
        return 0;
    }
}

void __attribute__((thiscall)) SoundInitDevice(SoundManager *self, HWND hwnd); // fwd (0x0051ef20, below)
void SoundThreadProc(void *param); // fwd (0x00521f40, below in this namespace)

// 0x0051ed00: __thiscall(SoundManager *self, HWND hwnd), RET 0x4. CS init, install the
// 'DOS ' IOProc (fourcc 0x20534f44 seen as PUSH at the install call), then init device.
SoundManager *__attribute__((thiscall)) SoundInit(SoundManager *self, HWND hwnd)
{
    InitializeCriticalSection(&self->cs);
    mmioInstallIOProcA(0x20534f44, (LPMMIOPROC)StratIOProc, 0x10000);
    self->stopEvent = NULL;
    self->ds = NULL;
    SoundInitDevice(self, hwnd);
    return self;
}

// 0x0051ed50: __thiscall(SoundManager *self), plain RET (verified). Stop the streaming
// thread (merged M11 block), release every active node, free the bank tables, remove
// the IOProc, release DirectSound, delete the CS.
void __attribute__((thiscall)) SoundShutdown(SoundManager *self)
{
    Sound_StopThread(self, false);   // 0x0051ed5b: handle-only guard

    while (self->activeHead != NULL) {
        SoundNode *node = self->activeHead;
        SoundNodeHandle h;
        h.node = node;
        h.generation = node->generation;
        if (node != NULL && node->generation == h.generation) {
            node->dsBuffer->Stop();
            h.node->isPlaying = 0;
        }
        Sound_ReleaseNode(self, &h);
    }

    for (int32_t i = 0; i < self->soundCount; ++i) {
        SoundObject *obj = self->soundTable[i];
        if (obj != NULL) {
            Sound_FreeSoundObject(obj);
            self->soundTable[i] = NULL;
        }
    }

    Mem_Free(self->soundTable);
    self->soundTable = NULL;
    self->soundCount = 0;

    Mem_Free(self->channelTable);
    self->channelTable = NULL;

    mmioInstallIOProcA(0x20534f44, NULL, 0x20000);

    if (self->primaryBuffer != NULL) {
        self->primaryBuffer->Stop();
        self->primaryBuffer->Release();
        self->primaryBuffer = NULL;
    }

    self->ds->Release();
    DeleteCriticalSection(&self->cs);
}

// 0x0051ef20: __thiscall(SoundManager *self, HWND hwnd), RET 0x4 (verified). Create the
// DirectSound device + primary buffer (44100/16-bit stereo), init the node pool (16 x
// 0x38, free chain +0x8..) and queue pools, then (re)spawn the streaming thread.
void __attribute__((thiscall)) SoundInitDevice(SoundManager *self, HWND hwnd)
{
    if (self->ds == NULL) {
        if (DirectSoundCreate_Thunk(NULL, &self->ds, NULL) != 0)
            Explore_FatalErrorExit(g_StrErrDsCreate);
        if (self->ds->SetCooperativeLevel(hwnd, 2) != 0)
            Explore_FatalErrorExit(g_StrErrCoopLevel);
    }

    // Review 1126 #38: the descriptor is the 0x14-byte DX3 form - asm 0051ef71
    // `MOV dword ptr [ESP + 0x28],0x14` (dwSize PINNED 0x14), then 1 / 0 / 0 / 0 in the
    // slots E-0x10..E-0x4 (stores at 0051ef79/7d/81/85; +0x10 written before +0x0c).
    // MinGW's DSBUFFERDESC adds guid3DAlgorithm at DIRECTSOUND_VERSION >= 0x0700 (default
    // 0x0900 in dsound.h:26), so sizeof(DSBUFFERDESC) would be 0x24, not the 0x14 the
    // 1998 dwSize carries. Use the file's 0x14 struct and cast at the COM call (pattern
    // of :1317/:1615/:1973).
    SoundDSBufferDesc dsbd;
    dsbd.dwSize = 0x14; // 0051ef71
    dsbd.dwFlags = 1; // DSBBCAPS_PRIMARYBUFFER, 0051ef79
    dsbd.dwBufferBytes = 0;
    dsbd.dwReserved = 0;
    dsbd.lpwfxFormat = NULL;

    WAVEFORMATEX wfx;
    wfx.wFormatTag = 1;
    wfx.nChannels = 2;
    wfx.nSamplesPerSec = 0x5622;
    wfx.nAvgBytesPerSec = 0x15888;
    wfx.nBlockAlign = 4;
    wfx.wBitsPerSample = 0x10;
    wfx.cbSize = 0;

    HRESULT hr = self->ds->CreateSoundBuffer((const DSBUFFERDESC *)&dsbd, &self->primaryBuffer, NULL); // 0051efbd CALL [ECX + 0xc]
    if (hr == 0) {
        if (self->primaryBuffer->SetFormat(&wfx) != 0)
            NullSub_00403f60(g_StrErrPrimaryFmt);
    } else {
        Sound_LogDSResult(hr);
        NullSub_00403f60(g_StrErrPrimaryBuf);
    }

    self->nodePool[0].prev = NULL;
    self->nodePool[0].next = &self->nodePool[1];
    for (int i = 1; i < 15; ++i) {
        self->nodePool[i].prev = &self->nodePool[i - 1];
        self->nodePool[i].next = &self->nodePool[i + 1];
    }
    self->nodePool[15].prev = &self->nodePool[14];
    self->nodePool[15].next = NULL;

    self->nextGeneration = 1;
    self->activeHead = NULL;
    self->activeNodeCount = 0;
    self->freeHead = &self->nodePool[0];
    self->soundCount = 0;
    self->soundTable = NULL;
    self->channelTable = NULL;

    Sound_ResetQueues(self);

    self->queueCounter = 0;
    self->accumCount = 0;

    self->primaryBuffer->Play(0, 0, 1);

    Sound_StopThread(self, true);    // 0x0051f1f8: event + handle guard

    self->stopEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (self->stopEvent != NULL) {
        self->stopRequested = 0;
        self->threadExited = 0;
        // _beginthread-style create (Sys_ThreadCreate 0x5287c0), caller cleans the
        // three args: ADD ESP,0xc seen right after the CALL at 0x0051f289. The body
        // is our SoundThreadProc (0x00521f40 rebuilt this batch); the original passed
        // its VA here.
        HANDLE hThread = (HANDLE)Strat_beginthread(SoundThreadProc, 0, self);
        self->threadHandle = hThread;
        if (hThread != (HANDLE)(intptr_t)-1)
            SetThreadPriority(hThread, 1);
    }
}

// 0x0051f360: __thiscall(SoundManager *self /*unused*/, char *fileName,
// uint32_t *outDataSize, WacHeader *outWacHeader), RET 0xc (verified). WAV: open via
// mmio, descend RIFF/'WAVE' then 'data', output the data chunk size; WAC (name contains
// the suffix string at 0x55931c): open through the VFS, read the 0x54-byte WacHeader,
// output numSamples*2. Returns the file/hmmio handle in EAX (original: MOV EAX,EBX).
void *__attribute__((thiscall)) SoundWavOpen(SoundManager *self, char *fileName,
                                             uint32_t *outDataSize, WacHeader *outWacHeader)
{
    (void)self;
    if (CRT_strstr(fileName, g_StrWacSuffix) == NULL) {
        char localName[0x84]; // the original copies the name to the stack (unused afterwards)
        strcpy(localName, fileName);
        HMMIO hmmio = mmioOpenA(fileName, NULL, 0x20);
        if (hmmio == NULL) {
            Strat_sprintf(g_SoundErrBuf, g_FmtCannotOpen, fileName);
            Explore_FatalErrorExit(g_SoundErrBuf);
        }
        MMCKINFO ckRiff;
        ckRiff.fccType = 0x45564157; // 'WAVE', MOV [ESP+0x3c] at 0x0051f3e6
        mmioDescend(hmmio, &ckRiff, NULL, MMIO_FINDRIFF); // result not tested in the original
        MMCKINFO ckData;
        ckData.ckid = 0x61746164; // 'data', 0x0051f3fd
        mmioDescend(hmmio, &ckData, &ckRiff, MMIO_FINDCHUNK);
        *outDataSize = ckData.cksize; // MOV EAX,[ESP+0x14] at 0x0051f407
        return (void *)hmmio;
    } else {
        CVirtualFile *file = (CVirtualFile *)VFS_Open(
            g_pFileManager_5eaec0, fileName, g_StrModeRb_5414a4, g_StrMsoundCpp, 0x5f);
        WacHeader localHdr;
        int32_t nRead = file->vtable->Read(file, &localHdr, sizeof(WacHeader), 1);
        CVirtualFile_NotifyReadCallbacks(file, nRead); // CALL 0x4de290 at 0x0051f43b
        if (outWacHeader != NULL)
            memcpy(outWacHeader, &localHdr, sizeof(WacHeader)); // 0x15 dwords from 0x0051f44d
        *outDataSize = (uint32_t)(localHdr.numSamples * 2); // LEA EAX,[ECX+ECX] at 0x0051f45c
        return (void *)file;
    }
}

// 0x0051f480: __thiscall(SoundManager *self /*unused*/, char *fileName), RET 0x4.
// WAV: mmio-open, descend 'fmt ', read 16 bytes (PCMWAVEFORMAT); if wFormatTag != 1
// read 2 more bytes (cbSize). WAC: synthesize 16-bit stereo PCM format from the header
// (and close the file immediately). Returns a CRT_malloc'd WAVEFORMATEX with any extra
// format bytes appended; caller frees with free() (CRT_malloc pair).
WAVEFORMATEX *__attribute__((thiscall)) SoundWaveFormatRead(SoundManager *self, char *fileName)
{
    (void)self;
    uint32_t extraBytes = 0;
    PCMWAVEFORMAT pcmFmt;
    memset(&pcmFmt, 0, sizeof(pcmFmt));
    HMMIO hmmio = NULL;

    if (CRT_strstr(fileName, g_StrWacSuffix) == NULL) {
        char localName[0x84];
        strcpy(localName, fileName);
        hmmio = mmioOpenA(fileName, NULL, 0x20);
        if (hmmio == NULL) {
            Strat_sprintf(g_SoundErrBuf, g_FmtCannotOpen, fileName);
            Explore_FatalErrorExit(g_SoundErrBuf);
        }
        MMCKINFO ckRiff;
        ckRiff.fccType = 0x45564157; // 'WAVE'
        mmioDescend(hmmio, &ckRiff, NULL, MMIO_FINDRIFF);
        MMCKINFO ckFmt;
        ckFmt.ckid = 0x20746d66; // 'fmt '
        mmioDescend(hmmio, &ckFmt, &ckRiff, MMIO_FINDCHUNK);
        if (ckFmt.cksize < 0x10) {
            Strat_sprintf(g_SoundErrBuf, g_FmtNotWavefile, fileName);
            Explore_FatalErrorExit(g_SoundErrBuf);
        }
        if (mmioRead(hmmio, (HPSTR)&pcmFmt, 0x10) != 0x10) {
            Strat_sprintf(g_SoundErrBuf, g_FmtErrFormatData, fileName);
            Explore_FatalErrorExit(g_SoundErrBuf);
        }
        if (pcmFmt.wf.wFormatTag == 1) {
            extraBytes = 0;
        } else {
            if (mmioRead(hmmio, (HPSTR)&extraBytes, 2) != 2) {
                Strat_sprintf(g_SoundErrBuf, g_FmtErrExtraLen, fileName);
                Explore_FatalErrorExit(g_SoundErrBuf);
            }
        }
    } else {
        CVirtualFile *file = (CVirtualFile *)VFS_Open(
            g_pFileManager_5eaec0, fileName, g_StrModeRb_5414a4, g_StrMsoundCpp, 0x5f);
        WacHeader localHdr;
        int32_t nRead = file->vtable->Read(file, &localHdr, sizeof(WacHeader), 1);
        CVirtualFile_NotifyReadCallbacks(file, nRead);
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&file);

        pcmFmt.wf.wFormatTag = 1;
        pcmFmt.wf.nChannels = 2;
        pcmFmt.wf.nSamplesPerSec = localHdr.sampleRate;
        pcmFmt.wf.nAvgBytesPerSec = localHdr.sampleRate << 2;
        pcmFmt.wf.nBlockAlign = 4;
        pcmFmt.wBitsPerSample = 0x10;
        extraBytes = 0;
    }

    WAVEFORMATEX *wfx = (WAVEFORMATEX *)CRT_malloc((extraBytes & 0xffff) + 0x12);
    memcpy(wfx, &pcmFmt, 0x10);
    wfx->cbSize = (WORD)extraBytes;

    if (CRT_strstr(fileName, g_StrWacSuffix) == NULL) {
        if ((uint16_t)extraBytes != 0) {
            uint32_t cb = extraBytes & 0xffff;
            if ((uint32_t)mmioRead(hmmio, (HPSTR)wfx + 0x12, cb) != cb) {
                Strat_sprintf(g_SoundErrBuf, g_FmtErrExtraBytes, fileName);
                Explore_FatalErrorExit(g_SoundErrBuf);
            }
        }
        mmioClose(hmmio, 0);
    }
    return wfx;
}

// 0x0051f6f0: __thiscall(SoundManager *self, SoundNode *node, uint32_t targetOffset),
// RET 0x8 (verified; big stack frame starts MOV EAX,0x2b144 at 0x0051f6f0). Locks the
// circular buffer from node->writePos up to targetOffset, refills it from the WAV
// (mmioRead) or WAC (compressed read + SOS_DecompressADPCM) stream, handles loop
// rewind (bytesDelivered >= dataSize) and zero-fills past EOF for non-looping streams
// (arm stopCursor). Scratch globals 0x5eff20.. are the original's spilled locals
// (addresses from decomp/strat_all.asm operand lines 0x0051f767..0x0051fada).
//
// The [misc] musicstreamfix part (was the unconditional RE_WRAP in music.cpp) wraps
// this body: writePos >= bufferSize at entry and exit gets folded to 0 (mirroring the
// original reset block, stopArmed when stopCursor != -1), and a -1 return caused by a
// lost buffer becomes Restore()+Play(), returning 0 so the pump does not destroy the
// stream. Log lines are kept verbatim for the R8 runtime check.
int32_t __attribute__((thiscall)) SoundStreamRefill(SoundManager *self, SoundNode *node,
                                                    uint32_t targetOffset)
{
    uint8_t tempBuf[0x2b140];

    if (g_musicStreamFix < 0)
        Msound_StreamFixInit();
    uint32_t fixBufSize = 0x2b140;
    if (g_musicStreamFix && node != NULL) {
        SoundStreamInfo *fsinfo = node->streamInfo;
        fixBufSize = fsinfo ? fsinfo->bufferSize : 0x2b140;
        if (node->writePos >= fixBufSize) {
            re_log("Sound_FillStream: pre-call write_offset wrapped (%u >= %u -> 0)",
                   node->writePos, fixBufSize);
            node->writePos = 0;
        }
    }

    EnterCriticalSection(&self->cs);

    int32_t ret;
    do {
        SoundStreamInfo *sinfo = node->streamInfo;
        uint8_t state = sinfo->state;
        if (state == 2 || state == 4 || state == 5) {
            if (targetOffset != sinfo->bufferSize && node->soundObj->dataSize == sinfo->bufferSize) {
                node->writePos += sinfo->chunkSize;
                ret = 0;
                break;
            }

            g_StreamRefillInProgress = 1;
            g_StreamLockBytes = targetOffset - node->writePos;

            HRESULT hr = node->dsBuffer->Lock(node->writePos, g_StreamLockBytes,
                                              &g_StreamLockPtr1, &g_StreamLockSize1,
                                              &g_StreamLockPtr2, &g_StreamLockSize2, 0);
            g_StreamRefillResult = (hr != 0) ? 1 : 0;
            if (g_StreamRefillResult != 0) {
                // Quirk kept from the original: the flag (1), not the HRESULT, is
                // passed to the DS error-name switch.
                Sound_LogDSResult((HRESULT)g_StreamRefillResult);
                NullSub_00403f60(g_StrErrStreamLock);
                ret = -1;
                break;
            }

            uint32_t bytesToRead = g_StreamLockBytes;
            if (bytesToRead + sinfo->bytesDelivered > node->soundObj->dataSize)
                bytesToRead = node->soundObj->dataSize - sinfo->bytesDelivered;
            g_StreamBytesToRead = bytesToRead;

            if (node->soundObj->isCompressed != 0) {
                CVirtualFile *file = (CVirtualFile *)sinfo->fileOrMmio;
                // /3 via the magic multiply the compiler emitted: (n/2)/3*4 bytes.
                uint32_t readBytes = (uint32_t)(((uint64_t)(bytesToRead >> 1) * 0xaaaaaaabULL) >> 34) << 2;
                int32_t nRead = file->vtable->Read(file, tempBuf, 1, (int32_t)readBytes);
                CVirtualFile_NotifyReadCallbacks(file, nRead);
                g_StreamRefillResult = nRead;
                if (nRead > 0) {
                    sinfo->wacDecoder->srcPtr = tempBuf;
                    sinfo->wacDecoder->dstPtr = g_StreamLockPtr1;
                    uint32_t numBlocks = (uint32_t)(((uint64_t)(g_StreamBytesToRead >> 1) * 0xaaaaaaabULL) >> 34);
                    SOS_DecompressADPCM(sinfo->wacDecoder, numBlocks);
                    g_StreamRefillResult = (int32_t)g_StreamBytesToRead;
                }
            } else {
                g_StreamRefillResult = mmioRead((HMMIO)sinfo->fileOrMmio, (HPSTR)g_StreamLockPtr1,
                                                (LONG)bytesToRead);
            }

            if (g_StreamRefillResult < 0) {
                node->dsBuffer->Unlock(g_StreamLockPtr1, g_StreamLockSize1,
                                       g_StreamLockPtr2, g_StreamLockSize2);
                NullSub_00403f60(g_StrErrStreamRead);
                ret = -1;
                break;
            }

            node->writePos += (uint32_t)g_StreamRefillResult;
            node->streamInfo->bytesDelivered += (uint32_t)g_StreamRefillResult;

            sinfo = node->streamInfo;
            uint32_t dataSize = node->soundObj->dataSize;
            if (sinfo->bytesDelivered >= dataSize) {
                if (node->loopCount != 0) {
                    if (sinfo->bufferSize < dataSize) {
                        if (node->soundObj->isCompressed != 0) {
                            CVirtualFile *file = (CVirtualFile *)sinfo->fileOrMmio;
                            file->vtable->Seek(file, (int32_t)sinfo->dataStartOffset, 0);
                            node->streamInfo->wacDecoder->sample = 0;
                            node->streamInfo->wacDecoder->delta = 0;
                        } else {
                            mmioSeek((HMMIO)sinfo->fileOrMmio, (LONG)sinfo->dataStartOffset, 0);
                        }
                        node->streamInfo->bytesDelivered = 0;
                        g_StreamRefillInProgress = 0; // MOV byte [0x5eff70],0 at 0x0051f9df
                    }
                    if (node->loopCount > 0)
                        node->loopCount--;
                } else {
                    if (sinfo->bufferSize < dataSize) {
                        uint32_t padBytes = g_StreamLockBytes - g_StreamBytesToRead;
                        memset((uint8_t *)g_StreamLockPtr1 + g_StreamBytesToRead, 0, padBytes);
                        sinfo = node->streamInfo;
                        if (sinfo->stopCursor == -1)
                            sinfo->stopCursor = (int32_t)node->writePos;
                        node->writePos += (g_StreamLockBytes - g_StreamBytesToRead);
                    }
                }

                sinfo = node->streamInfo;
                if (targetOffset == sinfo->bufferSize && node->loopCount == 0) {
                    sinfo->state = 1;
                    node->writePos = 0;
                    node->dsBuffer->Play(0, 0, 0);
                }
            }

            node->dsBuffer->Unlock(g_StreamLockPtr1, g_StreamLockSize1,
                                   g_StreamLockPtr2, g_StreamLockSize2);

            sinfo = node->streamInfo;
            // Original reset block at 0x0051fa8f..0x0051faa2, guarded by the
            // g_StreamRefillInProgress byte (the EOF-exact-fit case clears it above).
            if (targetOffset == sinfo->bufferSize && g_StreamRefillInProgress != 0) {
                node->writePos = 0;
                if (sinfo->stopCursor != -1)
                    sinfo->stopArmed = 1;
            }
        }

        ret = g_StreamRefillResult;
    } while (false);

    LeaveCriticalSection(&self->cs);

    if (g_musicStreamFix && node != NULL) {
        if (node->writePos >= fixBufSize) {
            re_log("Sound_FillStream: post-call write_offset wrapped (%u >= %u -> 0)",
                   node->writePos, fixBufSize);
            node->writePos = 0;
            SoundStreamInfo *fsinfo = node->streamInfo;
            if (fsinfo && fsinfo->stopCursor != -1)
                fsinfo->stopArmed = 1;
        }
        if (ret == -1 && node->dsBuffer != NULL) {
            DWORD status = 0;
            HRESULT hr_stat = node->dsBuffer->GetStatus(&status);
            bool is_lost = (SUCCEEDED(hr_stat) && (status & DSBSTATUS_BUFFERLOST)) ||
                           (hr_stat == DSERR_BUFFERLOST);
            if (is_lost) {
                HRESULT hr = node->dsBuffer->Restore();
                re_log("Sound_FillStream: DirectSound buffer lost (status=0x%lx), Restore() -> 0x%08lx",
                       (unsigned long)status, (unsigned long)hr);
                if (SUCCEEDED(hr)) {
                    // A restored buffer is stopped and empty: restart it. The fill is
                    // not re-run (the read-failure path advanced the file); the next
                    // pump tick refills.
                    node->dsBuffer->Play(0, 0, DSBPLAY_LOOPING);
                    ret = 0;
                }
            }
        }
    }
    return ret;
}

#ifdef STRAT_STANDALONE
// 128-fix-12b: the three atexit "cleanup stubs" for the scratch handles (registered in
// SoundStreamPump, SoundCreateNode and SoundPlayObject below). Ghidra read_memory this
// session: each entry is exactly `c3 90 x15` - the only instruction is a bare RET, the
// 1998 code registered EMPTY cdecl stubs. 0x005200d0/0x00520590/0x00520890 are
// mid-function LAB_ entries (16 bytes before Sound_ResetStreamPos 0x005200e0,
// SoundPlayObject 0x005205a0 and Sound_Play 0x005208a0),
// so check_hooks rule (a) forbids RE_REPLACE: proxy keeps RE_FUNC, standalone links
// these no-op rebuilds (same pattern as kWorldAtexit_00472a70 in world.cpp).
static void __cdecl SoundStreamPump_AtexitStub_005200d0(void) {}
static void __cdecl SoundCreateNode_AtexitStub_00520590(void) {}
static void __cdecl SoundPlayObject_AtexitStub_00520890(void) {}
#define kSoundAtexit_005200d0 ((void (__cdecl *)(void))&SoundStreamPump_AtexitStub_005200d0)
#define kSoundAtexit_00520590 ((void (__cdecl *)(void))&SoundCreateNode_AtexitStub_00520590)
#define kSoundAtexit_00520890 ((void (__cdecl *)(void))&SoundPlayObject_AtexitStub_00520890)
#else
#define kSoundAtexit_005200d0 RE_FUNC(void (__cdecl *)(void), 0x005200d0)
#define kSoundAtexit_00520590 RE_FUNC(void (__cdecl *)(void), 0x00520590)
#define kSoundAtexit_00520890 RE_FUNC(void (__cdecl *)(void), 0x00520890)
#endif

// 0x0051fba0: __thiscall(SoundManager *self), plain RET (verified; the RET 0x4 in the
// range is the Sound_ResetStreamPos callee at 0x5200e0). The streaming thread's pump:
// for every active node keep streams refilled (via SoundStreamRefill using
// GetCurrentPosition vs writePos), count non-stream loop wraps, step volume fades,
// fire crossfades, and release finished one-shot nodes.
// Scratch globals 0x5eff44..0x5effd0 are the original's spilled locals/cached handles
// (operand lines 0x0051fba1..0x005200b2) and stay at those addresses.
void __attribute__((thiscall)) SoundStreamPump(SoundManager *self)
{
    if ((g_PumpInitFlag & 1) == 0) {
        g_PumpInitFlag |= 1;
        g_PumpTempHandle.node = NULL;
        g_PumpTempHandle.generation = 0;
        // Cleanup stub for the scratch handle (0x005200d0): a bare RET (128-fix-12b).
        Strat_atexit(kSoundAtexit_005200d0);
    }

    EnterCriticalSection(&self->cs);
    g_PumpCurNode = self->activeHead;
    if (g_PumpCurNode == NULL) {
        LeaveCriticalSection(&self->cs);
        return;
    }

    do {
        SoundNode *cur = g_PumpCurNode;
        g_PumpNextNode = cur->next;

        if (cur->isPlaying != 0) {
            if (cur->streamInfo != NULL) {
                g_PumpStreamActive = 1;
                g_PumpRefillStatus = 0;
                cur->dsBuffer->GetCurrentPosition(&g_PumpPlayPos, &g_PumpWritePos);
                cur = g_PumpCurNode;
                if (g_PumpPlayPos == 0 && cur->streamInfo->state == 1) {
                    g_PumpTempHandle.node = cur;
                    g_PumpTempHandle.generation = cur->generation;
                    if (cur != NULL && cur->generation == g_PumpTempHandle.generation) {
                        cur->dsBuffer->Stop();
                        g_PumpTempHandle.node->isPlaying = 0;
                        cur = g_PumpCurNode;
                    }
                    cur->isPlaying = 0;
                    Sound_DestroyStream(self, &g_PumpTempHandle);
                    g_PumpStreamActive = 0;
                } else {
                    SoundStreamInfo *sinfo = cur->streamInfo;
                    uint32_t writePos = cur->writePos;
                    uint32_t threshold = writePos + sinfo->chunkSize;
                    if (g_PumpPlayPos > threshold) {
                        g_PumpRefillStatus = SoundStreamRefill(self, cur, g_PumpPlayPos);
                    } else if (g_PumpPlayPos < writePos) {
                        g_PumpRefillStatus = SoundStreamRefill(self, cur, sinfo->bufferSize);
                    }
                }

                cur = g_PumpCurNode;
                if (g_PumpStreamActive != 0 && cur->streamInfo->stopArmed != 0 &&
                    (int32_t)g_PumpPlayPos > cur->streamInfo->stopCursor) {
                    g_PumpTempHandle.node = cur;
                    g_PumpTempHandle.generation = cur->generation;
                    if (cur != NULL && cur->generation == g_PumpTempHandle.generation) {
                        cur->dsBuffer->Stop();
                        g_PumpTempHandle.node->isPlaying = 0;
                        cur = g_PumpCurNode;
                    }
                    cur->isPlaying = 0;
                    cur = g_PumpCurNode;
                    g_PumpTempHandle.node = cur;
                    g_PumpTempHandle.generation = cur->generation;
                    Sound_DestroyStream(self, &g_PumpTempHandle);
                    cur = g_PumpCurNode;
                }

                if (g_PumpRefillStatus == -1) {
                    g_PumpTempHandle.node = cur;
                    g_PumpTempHandle.generation = cur->generation;
                    if (cur != NULL && cur->generation == g_PumpTempHandle.generation) {
                        cur->dsBuffer->Stop();
                        g_PumpTempHandle.node->isPlaying = 0;
                    }
                    Sound_DestroyStream(self, &g_PumpTempHandle);
                    NullSub_00403f60(g_StrErrStreamStopped);
                    cur = g_PumpCurNode;
                }
            } else {
                if (cur->loopCount > 0) {
                    cur->dsBuffer->GetCurrentPosition(&g_PumpPlayPos, &g_PumpWritePos);
                    cur = g_PumpCurNode;
                    if (g_PumpPlayPos < cur->writePos) {
                        cur->loopCount--;
                        cur = g_PumpCurNode;
                    }
                    cur->writePos = g_PumpPlayPos;
                    cur = g_PumpCurNode;
                    if (cur->loopCount == 0)
                        cur->dsBuffer->Play(0, 0, 0);
                    cur = g_PumpCurNode;
                }
                cur->dsBuffer->GetStatus(&g_PumpBufferStatus);
                if (g_PumpBufferStatus == 0 || g_PumpBufferStatus == 2)
                    g_PumpCurNode->isPlaying = 0;
                cur = g_PumpCurNode;
            }

            if (cur->fadeDir != 0) {
                bool triggerCrossfade = false;
                if (cur->dsBuffer->GetVolume(&g_PumpCurVolume) == 0) {
                    cur = g_PumpCurNode;
                    if (g_PumpCurVolume > cur->fadeTargetVol) {
                        g_PumpCurVolume -= cur->fadeStep;
                        if (g_PumpCurVolume <= cur->fadeTargetVol) {
                            if (cur->fadeDir == -1) {
                                g_PumpTempHandle.node = cur;
                                g_PumpTempHandle.generation = cur->generation;
                                if (cur != NULL && cur->generation == g_PumpTempHandle.generation) {
                                    cur->dsBuffer->Stop();
                                    g_PumpTempHandle.node->isPlaying = 0;
                                    cur = g_PumpCurNode;
                                }
                                if (cur->streamInfo != NULL)
                                    Sound_DestroyStream(self, &g_PumpTempHandle);
                                goto next_node;
                            }
                            if (g_PumpCurVolume <= cur->fadeTargetVol) {
                                g_PumpCurVolume = cur->fadeTargetVol;
                                cur->fadeDir = 0;
                                cur = g_PumpCurNode;
                            }
                        }
                        if (cur->streamInfo->crossfadeNext != NULL && g_PumpCurVolume <= -2500)
                            triggerCrossfade = true;
                    } else {
                        g_PumpCurVolume += cur->fadeStep;
                        if (g_PumpCurVolume >= cur->fadeTargetVol) {
                            g_PumpCurVolume = cur->fadeTargetVol;
                            cur->fadeDir = 0;
                            cur = g_PumpCurNode;
                        }
                    }
                    cur->dsBuffer->SetVolume(g_PumpCurVolume);
                }

                cur = g_PumpCurNode;
                if (cur->fadeDir == 0 && cur->streamInfo->state == 5) { // 0x0051ff1d: streamInfo loaded and [s+0xc] tested with no NULL check
                    cur->dsBuffer->Stop();
                    g_PumpCurNode->streamInfo->state = 3;
                    cur = g_PumpCurNode;
                }

                if (triggerCrossfade) {
                    SoundNodeHandle *cf = cur->streamInfo->crossfadeNext;
                    if (cf != NULL && cf->node != NULL && cf->node->generation == cf->generation) {
                        if (cf->node->streamInfo != NULL) {
                            cf->node->dsBuffer->Stop();
                            cf->node->streamInfo->state = 3;
                        }
                        cf->node->streamInfo->state = 2;
                        Sound_ResetStreamPos(cf->node); // 0x5200e0, __stdcall(node)
                        cf->node->writePos = 0;
                        cf->node->dsBuffer->SetCurrentPosition(0);
                        SoundStreamRefill(self, cf->node, cf->node->streamInfo->bufferSize);
                        cf->node->streamInfo->state = 3;
                        cur = g_PumpCurNode;
                    }

                    cf = cur->streamInfo->crossfadeNext;
                    int32_t musicVol = g_MusicVolTable_56e988[g_MusicVolumeIdx_5ef06c]; // idx read 0x0051ffbf
                    if (cf != NULL && cf->node != NULL && cf->node->generation == cf->generation) {
                        cf->node->dsBuffer->SetVolume(musicVol);
                        cur = g_PumpCurNode;
                    }

                    cf = cur->streamInfo->crossfadeNext;
                    if (cf != NULL && cf->node != NULL && cf->node->generation == cf->generation &&
                        cf->node->streamInfo != NULL) {
                        cf->node->isPlaying = 1;
                        cf->node->loopCount = -1;
                        cf->node->streamInfo->state = 2;
                        cf->node->dsBuffer->Play(0, 0, DSBPLAY_LOOPING);
                        cur = g_PumpCurNode;
                    }

                    if (g_MusicVolumeIdx_5ef06c == 0) { // CMP at 0x00520039
                        cf = cur->streamInfo->crossfadeNext;
                        if (cf != NULL && cf->node != NULL && cf->node->generation == cf->generation &&
                            cf->node->streamInfo != NULL) {
                            cf->node->dsBuffer->Stop();
                            cf->node->streamInfo->state = 3;
                            cur = g_PumpCurNode;
                        }
                    }

                    cur->streamInfo->crossfadeNext = NULL;
                    cur = g_PumpCurNode;
                }
            }
        }

        if (cur->streamInfo == NULL && cur->isPlaying == 0 && cur->isPaused == 0) {
            g_PumpTempHandle.node = cur;
            g_PumpTempHandle.generation = cur->generation;
            Sound_ReleaseNode(self, &g_PumpTempHandle);
        }

    next_node:
        g_PumpCurNode = g_PumpNextNode;
    } while (g_PumpCurNode != NULL);

    LeaveCriticalSection(&self->cs);
}

// 0x00520150: __thiscall(SoundManager *self, SoundObject *soundObj,
// SoundChannelEntry *channelEntry), RET 0x8 (scratch/check.py). Takes a node from the
// free list (preempting the lowest-priority active node first if all 16 are used),
// inserts it into the active list in priority order, then either decompresses the
// WAC data into a fresh DS buffer or duplicates the object's buffer.
void __attribute__((thiscall)) SoundCreateBuffer(SoundManager *self, SoundObject *obj); // fwd (0x00520f10, below)

SoundNode *__attribute__((thiscall)) SoundCreateNode(SoundManager *self, SoundObject *soundObj,
                                                     SoundChannelEntry *channelEntry)
{
    if ((g_CreateNodeInitFlag & 1) == 0) {
        g_CreateNodeInitFlag |= 1;
        g_CreateNodeTempHandle.node = NULL;
        g_CreateNodeTempHandle.generation = 0;
        // Cleanup stub for the scratch handle (0x00520590): a bare RET (128-fix-12b).
        Strat_atexit(kSoundAtexit_00520590);
    }

    EnterCriticalSection(&self->cs);
    if (soundObj == NULL) {
        LeaveCriticalSection(&self->cs);
        return NULL;
    }

    if (self->activeNodeCount == 16 || self->activeNodeCount == g_MaxSoundNodes) { // g_MaxSoundNodes read 0x005201c9
        SoundNode *head = self->activeHead;
        if (head->channelEntry->priority <= channelEntry->priority) {
            LeaveCriticalSection(&self->cs);
            return NULL;
        }
        g_CreateNodeTempHandle.node = head;
        g_CreateNodeTempHandle.generation = head->generation;
        if (head != NULL && head->generation == g_CreateNodeTempHandle.generation) {
            head->dsBuffer->Stop();
            g_CreateNodeTempHandle.node->isPlaying = 0;
        }
        if (self->activeHead->streamInfo != NULL)
            Sound_DestroyStream(self, &g_CreateNodeTempHandle);
        g_CreateNodeTempHandle.node = self->activeHead;
        g_CreateNodeTempHandle.generation = self->activeHead->generation;
        Sound_ReleaseNode(self, &g_CreateNodeTempHandle);
    }

    g_NewNode = self->freeHead;
    self->freeHead = g_NewNode->next;
    if (self->freeHead != NULL)
        self->freeHead->prev = NULL;
    self->activeNodeCount++;

    g_NewNode->soundObj = soundObj;
    g_NewNode->channelEntry = channelEntry;
    g_NewNode->streamInfo = NULL;
    g_NewNode->generation = self->nextGeneration;
    g_NewNode->isPlaying = 0;
    self->nextGeneration++;

    if (self->activeHead == NULL) {
        g_NewNode->next = NULL;
        g_NewNode->prev = NULL;
        self->activeHead = g_NewNode;
    } else {
        g_WalkNode = self->activeHead;
        g_InsertedFlag = 0;
        do {
            SoundNode *cur = g_WalkNode;
            SoundNode *nn = g_NewNode;
            if (cur->channelEntry->priority <= nn->channelEntry->priority) {
                if (self->activeHead == cur) {
                    self->activeHead = nn;
                    nn = g_NewNode;
                    cur = g_WalkNode;
                }
                nn->prev = cur->prev;
                g_NewNode->next = g_WalkNode;
                if (g_WalkNode->prev != NULL)
                    g_WalkNode->prev->next = g_NewNode;
                g_WalkNode->prev = g_NewNode;
                g_InsertedFlag = 1;
            } else {
                if (cur->next == NULL) {
                    nn->prev = cur;
                    g_NewNode->next = NULL;
                    g_WalkNode->next = g_NewNode;
                    g_InsertedFlag = 1;
                }
            }
            if (g_InsertedFlag != 0)
                break;
            g_WalkNode = g_WalkNode->next;
        } while (true);
    }

    // Original asm at 005203ba..005203d0: gate [ESI+0x28] (isCompressed) non-zero, then
    // MOV EAX,[ESI+0x4] / MOV EBX,[ESI+0x14] / CMP EAX,EBX / JNZ duplicate-path 0x5204df.
    // [ESI+0x14] is dsbd's FIRST dword = dwSize (msound.h static_assert dsbd == +0x14),
    // NOT dwBufferBytes (+0x1c).
    if (soundObj->isCompressed != 0 && soundObj->dataSize == soundObj->dsbd.dwSize) {
        g_CreateNodeHr = self->ds->CreateSoundBuffer((const DSBUFFERDESC *)&soundObj->dsbd,
                                                     &g_NewNode->dsBuffer, NULL);
        if (g_CreateNodeHr != 0)
            goto fail;
        void *lockPtr1 = NULL;
        void *lockPtr2 = NULL;
        DWORD lockBytes1 = 0;
        DWORD lockBytes2 = 0;
        g_CreateNodeHr = g_NewNode->dsBuffer->Lock(0, soundObj->dataSize,
                                                   &lockPtr1, &lockBytes1, &lockPtr2, &lockBytes2, 0);
        if (g_CreateNodeHr != 0)
            goto fail;
        WacHeader *hdr = soundObj->wacHeader;
        int32_t blockSamples = hdr->blockSamples;
        int32_t numBlocks = (hdr->numSamples + blockSamples - 1) / blockSamples;
        void *decompBuf = Mem_Alloc((size_t)(numBlocks * blockSamples * 2));

        WacDecoderState dec;
        dec.srcPtr = soundObj->compressedData;
        dec.dstPtr = decompBuf;
        dec.sample = 0;
        dec.delta = 0;
        int32_t blockBits = hdr->blockBits;
        dec.bytesPerBlock = (uint16_t)((blockBits + ((blockBits >> 31) & 3)) >> 2);
        dec.adpcmType = hdr->adpcmType;

        SOS_DecompressADPCM(&dec, (uint32_t)numBlocks);
        memcpy(lockPtr1, decompBuf, lockBytes1);
        Mem_Free(decompBuf);
        g_NewNode->dsBuffer->Unlock(lockPtr1, lockBytes1, lockPtr2, lockBytes2);
    } else {
        g_CreateNodeHr = self->ds->DuplicateSoundBuffer(soundObj->dsBuffer, &g_NewNode->dsBuffer);
    }

    if (g_CreateNodeHr != 0) {
    fail:
        g_CreateNodeTempHandle.node = g_NewNode;
        g_CreateNodeTempHandle.generation = g_NewNode->generation;
        Sound_ReleaseNode(self, &g_CreateNodeTempHandle);
        NullSub_00403f60(g_StrErrDupBuffer);
        LeaveCriticalSection(&self->cs);
        return NULL;
    }

    soundObj->lastPlayTime = Sound_GetClockTick();
    SoundNode *result = g_NewNode;
    LeaveCriticalSection(&self->cs);
    return result;
}

// 0x005205a0: __thiscall(SoundManager *self, SoundObject *soundObj,
// SoundChannelEntry *channelEntry, SoundNodeHandle *outHandle, int32_t volume,
// int32_t pan), RET 0x14 (the RETs at the tail of the range belong to the rebuilt
// 0x520a60.. helpers). Plays an object: retrigger cooldown, mode switch
// (1/2 re-use an existing node and intentionally fall through to node creation
// when none is found), volume/pan, 1 on success, 0xff on any refusal.
uint8_t __attribute__((thiscall)) SoundPlayObject(SoundManager *self, SoundObject *soundObj,
                                                  SoundChannelEntry *channelEntry,
                                                  SoundNodeHandle *outHandle,
                                                  int32_t volume, int32_t pan)
{
    if ((g_PlayObjInitFlag & 1) == 0) {
        g_PlayObjInitFlag |= 1;
        g_PlayObjTempHandle.node = NULL;
        g_PlayObjTempHandle.generation = 0;
        // Cleanup stub for the scratch handle (0x00520890): a bare RET (128-fix-12b).
        Strat_atexit(kSoundAtexit_00520890);
    }

    EnterCriticalSection(&self->cs);
    SoundNode *node = self->activeHead;
    bool found = false;

    if (soundObj == NULL) {
        if (outHandle != NULL) {
            outHandle->node = NULL;
            outHandle->generation = 0;
        }
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }

    if (soundObj->dsBuffer == NULL) {
        SoundCreateBuffer(self, soundObj);
        if (soundObj->dsBuffer == NULL) {
            LeaveCriticalSection(&self->cs);
            return 0xff;
        }
    }

    if (channelEntry->retriggerCooldown != 0 && soundObj->lastPlayTime != 0) {
        uint32_t now = Sound_GetClockTick();
        if (now < soundObj->lastPlayTime + (uint32_t)channelEntry->retriggerCooldown) {
            LeaveCriticalSection(&self->cs);
            return 0xff;
        }
    }

    uint16_t mode = channelEntry->mode & 7;
    switch (mode) {
    case 1:
    case 2:
        while (node != NULL) {
            if (found)
                break;
            if (node->soundObj == soundObj)
                found = true;
            else
                node = node->next;
        }
        if (found) {
            if (node->isPlaying == 1) {
                if (mode == 2) {
                    uint32_t now = Sound_GetClockTick();
                    int8_t gatePri = (now > node->gateDeadline)
                        ? node->channelEntry->priorityAfterGate
                        : node->channelEntry->priorityBeforeGate;
                    if (gatePri < channelEntry->priority)
                        goto fail_out;
                    DWORD playPos = 0;
                    DWORD wrPos = 0;
                    node->dsBuffer->GetCurrentPosition(&playPos, &wrPos);
                    if (playPos > (node->soundObj->dataSize >> 4))
                        node->dsBuffer->SetCurrentPosition(0);
                    goto success_out;
                } else {
                    node->loopCount = 1;
                    node->dsBuffer->SetVolume(volume);
                    node->dsBuffer->SetPan(pan);
                    node->dsBuffer->Play(0, 0, 1);
                    goto success_out;
                }
            } else {
                node->isPlaying = 1;
                node->loopCount = 0;
                node->dsBuffer->SetCurrentPosition(0);
                node->dsBuffer->SetVolume(volume);
                node->dsBuffer->SetPan(pan);
                node->dsBuffer->Play(0, 0, 0);
                goto success_out;
            }
        }
        // Fall through to case 0 if no node with this object was found (asm: no jump
        // between the mode==1/2 scan tail and the create path).
    case 0:
    case 3:
    case 4:
        node = SoundCreateNode(self, soundObj, channelEntry);
        if (node == NULL) {
        fail_out:
            if (outHandle != NULL) {
                outHandle->node = NULL;
                outHandle->generation = 0;
            }
            LeaveCriticalSection(&self->cs);
            return 0xff;
        }
        node->fadeDir = 0;
        node->fadeTargetVol = 0;
        node->loopCount = 0;
        node->isPaused = 0;
        node->isPlaying = 1;
        node->writePos = 0;
        node->streamInfo = NULL;
        node->dsBuffer->SetCurrentPosition(0);
        node->dsBuffer->SetVolume(volume);
        node->dsBuffer->SetPan(pan);
        node->dsBuffer->Play(0, 0, 0);
        break;
    default:
        break;
    }

success_out:
    if (outHandle != NULL) {
        outHandle->node = node;
        outHandle->generation = node->generation;
    }
    LeaveCriticalSection(&self->cs);
    return 1;
}

// 0x00520d60: __thiscall(SoundManager *self, SoundBankRecord *record), RET 0x4
// (scratch/check.py). Allocates a SoundObject, resolves the record name through the
// ..\sound\ path/ext lists, keeps the record copy as obj->info, and checks existence
// by opening (and destroying) the file. flags&2 preloads the buffer.
SoundObject *__attribute__((thiscall)) SoundCreateObject(SoundManager *self, SoundBankRecord *record)
{
    EnterCriticalSection(&self->cs);

    SoundObject *obj = (SoundObject *)Mem_Alloc(sizeof(SoundObject));
    if (obj != NULL) {
        obj->dsBuffer = NULL;
        obj->info = NULL;
        obj->isCompressed = 0;
        obj->compressedData = NULL;
        obj->wacHeader = NULL;
        obj->dsbd.lpwfxFormat = NULL;
    }

    char resolvedPath[80];
    File_ResolveAssetPath(resolvedPath, record->name, g_SoundDirList, g_SoundExtList);
    // Quirk kept from the asm: the record's name field is pointed at the local array
    // (a stack address that goes stale when this function returns).
    record->name = resolvedPath;

    SoundBankRecord *info = (SoundBankRecord *)Mem_Alloc(sizeof(SoundBankRecord));
    if (info != NULL) {
        size_t len = strlen(record->name) + 1;
        info->name = (char *)Mem_Alloc(len);
        memcpy(info->name, record->name, len);
        info->flags = record->flags;
        info->preloadOrder = record->preloadOrder;
        info->durationFactor = record->durationFactor;
    }
    obj->info = info;

    bool failed = false;
    CVirtualFile *file = (CVirtualFile *)VFS_Open(
        g_pFileManager_5eaec0, resolvedPath, g_StrModeRb_5414a4, g_StrMsoundCpp, 0x57e);
    if (file == NULL) {
        failed = true;
    } else {
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&file);
        obj->dsBuffer = NULL;
    }

    if (failed) {
        Sound_FreeSoundObject(obj);
        obj = NULL;
    }

    if (obj != NULL && (record->flags & 2) != 0)
        SoundCreateBuffer(self, obj);

    LeaveCriticalSection(&self->cs);
    return obj;
}

// 0x00520f10: __thiscall(SoundManager *self, SoundObject *obj), RET 0x4
// (scratch/check.py). Loads a WAV into a static IDirectSoundBuffer, or a WAC
// (ADPCM) into a RAM block with the descriptor kept on the object for
// SoundCreateNode to decompress per node.
void __attribute__((thiscall)) SoundCreateBuffer(SoundManager *self, SoundObject *obj)
{
    IDirectSoundBuffer *dsBuf = NULL;
    EnterCriticalSection(&self->cs);

    char *fileName = obj->info->name;
    if (CRT_strstr(fileName, g_StrWacSuffix) != NULL)
        obj->wacHeader = (WacHeader *)Mem_Alloc(sizeof(WacHeader));

    WAVEFORMATEX *wfx = SoundWaveFormatRead(self, fileName);

    SoundDSBufferDesc dsbd; // 0x14-byte desc, see msound.h (stored on the object for WAC)
    dsbd.dwSize = sizeof(SoundDSBufferDesc);
    dsbd.dwFlags = 0xe2;
    dsbd.dwReserved = 0;
    dsbd.lpwfxFormat = wfx;

    uint32_t dataSize = 0;
    void *handle = SoundWavOpen(self, fileName, &dataSize, obj->wacHeader);
    dsbd.dwBufferBytes = dataSize;

    // FPU at the asm (M144-41, claim r2_s0014 TRUE; x87expr 0x00520f10 --from 0x00520fa1
    // --to 0x00520fbe): FILD dataSize, FIDIV dword (int32)nAvgBytesPerSec, FMUL dword
    // [EDI + 0x6] (float durationFactor) run entirely in the 80-bit register stack - no
    // FST/FSTP between them - and the CALL __ftol at 0x00520fbe truncates that unrounded
    // product (x87expr leaves "((int(slot[E-0x48]) / int(slot[E-0x30])) * [EDI + 0x6]:float)"
    // on the stack there). The previous 64-bit-double chain rounded the quotient and the
    // product twice before ftol; keep every operand long double (the float factor widens
    // exactly, the integers load exactly like FILD).
    long double durSec =
        ((long double)(int32_t)dataSize / (long double)(int32_t)wfx->nAvgBytesPerSec)
        * (long double)obj->info->durationFactor;
    int32_t durInt = x87_ftol(durSec);
    obj->lastPlayTime = 0;
    obj->durationMs = (uint32_t)(durInt * 1000);

    if ((obj->info->flags & 1) != 0)
        dsbd.dwFlags |= 4;   // DSBLOCK
    else
        dsbd.dwFlags |= 8;   // DEFAULTQUEUE

    if (CRT_strstr(fileName, g_StrWacSuffix) != NULL) {
        obj->dataSize = dataSize;
        obj->dsBuffer = NULL;
        obj->dsbd = dsbd;
        obj->isCompressed = 1;

        WacHeader *hdr = obj->wacHeader;
        int32_t blockSamples = hdr->blockSamples;
        int32_t numBlocks = (hdr->numSamples + blockSamples - 1) / blockSamples;
        int32_t totalBits = numBlocks * hdr->blockBits;
        int32_t numDwords = (totalBits + ((totalBits >> 31) & 3)) >> 2;

        obj->compressedData = Mem_Alloc((size_t)(numDwords * 4));
        CVirtualFile *vfile = (CVirtualFile *)handle;
        int32_t nRead = vfile->vtable->Read(vfile, obj->compressedData, 4, numDwords);
        CVirtualFile_NotifyReadCallbacks(vfile, nRead);

        CVirtualFile *closeTmp = vfile;
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&closeTmp);
    } else {
        bool createFailed = false;
        if (self->ds->CreateSoundBuffer((const DSBUFFERDESC *)&dsbd, &dsBuf, NULL) != 0)
            createFailed = true;
        if (createFailed) {
            // Fallback: a default-sound-buffer request that failed is retried without
            // DSBLOCK.
            if ((dsbd.dwFlags & 4) != 0) {
                dsbd.dwFlags &= ~4u;
                createFailed = false;
                if (self->ds->CreateSoundBuffer((const DSBUFFERDESC *)&dsbd, &dsBuf, NULL) != 0)
                    createFailed = true;
            }
        }
        if (!createFailed) {
            DSBCAPS caps; // per-buffer caps (IDirectSoundBuffer::GetCaps wants LPDSBCAPS)
            caps.dwSize = sizeof(DSBCAPS);
            if (dsBuf->GetCaps(&caps) != 0)
                NullSub_DebugLogStub(g_StrCantGetCaps);
            if ((caps.dwFlags & 4) != 0) // DSCAPS_CONTROLOVERRIDE? logged as "created in hardware"
                NullSub_DebugLogStub(g_FmtCreatedInHw, obj->info->name);

            void *lockPtr1 = NULL;
            void *lockPtr2 = NULL;
            DWORD lockBytes1 = 0;
            DWORD lockBytes2 = 0;
            if (dsBuf->Lock(0, dataSize, &lockPtr1, &lockBytes1, &lockPtr2, &lockBytes2, 0) != 0) {
                dsBuf->Release();
            } else {
                LONG nRead = mmioRead((HMMIO)handle, (HPSTR)lockPtr1, (LONG)lockBytes1);
                dsBuf->Unlock(lockPtr1, lockBytes1, lockPtr2, lockBytes2);
                if (nRead == -1) {
                    dsBuf->Release();
                } else {
                    obj->dsBuffer = dsBuf;
                    obj->dataSize = dataSize;
                }
            }
        }
        Mem_Free(wfx);
    }

    // Quirk: the handle is closed unconditionally here even in the WAC branch, where
    // CloseAndDestroyFile already destroyed the CVirtualFile (asm: mmioClose call at
    // the tail outside the branch).
    mmioClose((HMMIO)handle, 0);
    LeaveCriticalSection(&self->cs);
}

// 0x00521200: __thiscall(SoundManager *self, const char *bankFileName), RET 0x4
// (RET 0x4 visible at the mid-function fail tail 0x00521426). Releases all active
// nodes and the current bank (same shape as SoundShutdown), re-inits the queue pools
// (asm 0x00521323..0x0052138a == Sound_ResetQueues), frees channelTable at
// 0x0052138c, opens the .slb via OpenFileAuto line 0x632 (PUSH at 0x005213af), reads
// the 0x18-byte header (Read vtbl+0x20 at 0x005213e2, notify at 0x005213eb), checks
// version against 1.0f (FLD/FCOMP at 0x00521429/0x0052142d, g_FloatOne; TEST AH,0x40
// + JZ = error only when strictly unequal, so a NaN version PASSES - M144-54) and
// recordSize against 10 (0x0052143e), allocates stringTable + records
// (soundCount*0xa with the count stored in front as a cookie) + channelTable, reads
// the three sections (elem 0xa x soundCount, elem 0x1c x channelCount, then the
// stringTable elem strTableSize count 1), each short read -> g_FmtCantReadFile +
// fatal exit (fail pattern 0x005213f0..0x00521426), then three create passes:
// (flags & 3) == 3, then == 2, each in ascending preloadOrder (MOVSX + strict < at
// 0x0052163f/0x005216b8, create CALL 0x00520d60 at 0x00521610/0x00521704), then the
// rest (loop at 0x0052172e, flag not set). Record names are stringTable offsets
// (ADD at 0x00521603). Tail: free stringTable (0x0052175c), zero the name fields
// (0x00521770), then the reverse-cookie loop frees those now-NULL names
// (free [ESI-0xa] at 0x00521798) and the records block (0x005217ab), then
// loadedFlags - the original frees the pointers it just zeroed, kept verbatim.
// Every error path sprintf's, calls the fatal exit, LeaveCS's and returns -1 via
// OR AL,0xff (0x0052141d).
uint8_t __attribute__((thiscall)) SoundBankLoad(SoundManager *self, const char *bankFileName)
{
    EnterCriticalSection(&self->cs);

    // Same node-release loop as SoundShutdown (Stop is dsBuffer vtbl+0x48).
    while (self->activeHead != NULL) {
        SoundNode *node = self->activeHead;
        SoundNodeHandle h;
        h.node = node;
        h.generation = node->generation;
        if (node != NULL && node->generation == h.generation) {
            node->dsBuffer->Stop();
            h.node->isPlaying = 0;
        }
        Sound_ReleaseNode(self, &h);
    }

    for (int32_t i = 0; i < self->soundCount; ++i) {
        SoundObject *obj = self->soundTable[i];
        if (obj != NULL) {
            Sound_FreeSoundObject(obj);
            self->soundTable[i] = NULL;
        }
    }

    Mem_Free(self->soundTable);
    self->soundTable = NULL;
    self->soundCount = 0;

    Sound_ResetQueues(self);

    Mem_Free(self->channelTable);
    self->channelTable = NULL;

    CVirtualFile *file = (CVirtualFile *)VFS_Open(
        g_pFileManager_5eaec0, bankFileName, g_StrModeRb_5414a4, g_StrMsoundCpp, 0x632);
    if (file == NULL) {
        Strat_sprintf(g_SoundErrBuf, g_FmtCannotFind, bankFileName);
        Explore_FatalErrorExit(g_SoundErrBuf);
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }

    SoundBankHeader hdr;
    int32_t nRead = file->vtable->Read(file, &hdr, sizeof(SoundBankHeader), 1);
    CVirtualFile_NotifyReadCallbacks(file, nRead);
    if (nRead != 1) {
        Strat_sprintf(g_SoundErrBuf, g_FmtCantReadFile, bankFileName);
        Explore_FatalErrorExit(g_SoundErrBuf);
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }

    // M144-54: 1998 gate 00521429 `FLD dword [ESP+0x20]`, 0052142d `FCOMP dword [0x0053dc4c]`
    // (= 00 00 80 3f = 1.0f, Ghidra read_memory), 00521433 FNSTSW AX, 00521435 `TEST AH,0x40`,
    // 00521438 `JZ 0x005217d7` (error): the error branch is taken only when C3==0, i.e. the
    // version is NOT-equal and NOT-unordered. A NaN version sets C3 (equal-or-NaN) and parses
    // in 1998; `!=` in C++ would reject it. Use the repo's x87 C3 helper (same fix pattern as
    // the M143p savegame version gates).
    if (!x87_c3((ld)hdr.version, (ld)g_FloatOne) || hdr.recordSize != 10) {
        Strat_sprintf(g_SoundErrBuf, g_FmtIncorrectVersion, bankFileName);
        Explore_FatalErrorExit(g_SoundErrBuf);
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }

    char *stringTable = (char *)Mem_Alloc((size_t)hdr.stringTableSize);
    int32_t *rawRecords = (int32_t *)Mem_Alloc((size_t)(hdr.soundCount * 10 + 4));
    SoundBankRecord *records = NULL;
    if (rawRecords != NULL) {
        *rawRecords = hdr.soundCount; // the free cookie read back at 0x00521786
        records = (SoundBankRecord *)(rawRecords + 1);
        for (int32_t i = 0; i < hdr.soundCount; ++i) {
            records[i].name = NULL;
            records[i].flags = 0;
            records[i].preloadOrder = 0;
            records[i].durationFactor = 0.0f;
        }
    }

    self->channelTable = (SoundChannelEntry *)Mem_Alloc(
        (size_t)(hdr.channelCount * sizeof(SoundChannelEntry)));

    nRead = file->vtable->Read(file, records, sizeof(SoundBankRecord), hdr.soundCount);
    CVirtualFile_NotifyReadCallbacks(file, nRead);
    if (nRead != hdr.soundCount) {
        Strat_sprintf(g_SoundErrBuf, g_FmtCantReadFile, bankFileName);
        Explore_FatalErrorExit(g_SoundErrBuf);
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }

    nRead = file->vtable->Read(file, self->channelTable, sizeof(SoundChannelEntry), hdr.channelCount);
    CVirtualFile_NotifyReadCallbacks(file, nRead);
    if (nRead != hdr.channelCount) {
        Strat_sprintf(g_SoundErrBuf, g_FmtCantReadFile, bankFileName);
        Explore_FatalErrorExit(g_SoundErrBuf);
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }

    nRead = file->vtable->Read(file, stringTable, hdr.stringTableSize, 1);
    CVirtualFile_NotifyReadCallbacks(file, nRead);
    if (nRead != 1) {
        Strat_sprintf(g_SoundErrBuf, g_FmtCantReadFile, bankFileName);
        Explore_FatalErrorExit(g_SoundErrBuf);
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }

    VFS_CloseFile(g_pFileManager_5eaec0, (void **)&file);

    self->soundCount = hdr.soundCount;
    self->soundTable = (SoundObject **)Mem_Alloc((size_t)(self->soundCount * sizeof(SoundObject *)));
    uint8_t *loadedFlags = (uint8_t *)Mem_Alloc((size_t)self->soundCount);

    for (int32_t i = 0; i < hdr.soundCount; ++i) {
        records[i].name = stringTable + (uintptr_t)records[i].name; // 0x00521603
        self->soundTable[i] = NULL;
        loadedFlags[i] = 0;
    }

    // Pass 1: (flags & 3) == 3, ascending preloadOrder (MOVSX int8 at 0x0052163f).
    while (true) {
        bool found = false;
        int32_t bestIdx = 0;
        int32_t bestOrder = 0;
        for (int32_t i = 0; i < self->soundCount; ++i) {
            if (loadedFlags[i] == 0 && (records[i].flags & 3) == 3) {
                int32_t order = records[i].preloadOrder;
                if (!found || order < bestOrder) {
                    found = true;
                    bestIdx = i;
                    bestOrder = order;
                }
            }
        }
        if (!found) {
            break;
        }
        self->soundTable[bestIdx] = SoundCreateObject(self, &records[bestIdx]);
        loadedFlags[bestIdx] = 1;
    }

    // Pass 2: (flags & 3) == 2, same order scan (0x005216b8), create at 0x00521704.
    while (true) {
        bool found = false;
        int32_t bestIdx = 0;
        int32_t bestOrder = 0;
        for (int32_t i = 0; i < self->soundCount; ++i) {
            if (loadedFlags[i] == 0 && (records[i].flags & 3) == 2) {
                int32_t order = records[i].preloadOrder;
                if (!found || order < bestOrder) {
                    found = true;
                    bestIdx = i;
                    bestOrder = order;
                }
            }
        }
        if (!found) {
            break;
        }
        self->soundTable[bestIdx] = SoundCreateObject(self, &records[bestIdx]);
        loadedFlags[bestIdx] = 1;
    }

    // Pass 3: the rest, plain loop (0x0052172e), loadedFlags not set.
    for (int32_t i = 0; i < self->soundCount; ++i) {
        if (loadedFlags[i] == 0) {
            self->soundTable[i] = SoundCreateObject(self, &records[i]);
        }
    }

    Mem_Free(stringTable);
    for (int32_t i = 0; i < hdr.soundCount; ++i) {
        records[i].name = NULL; // zeroing loop 0x00521770
    }
    if (records != NULL) {
        // Reverse free through the cookie (0x00521786..0x005217b0): the names were
        // just zeroed, so these Mem_Free(NULL) calls free nothing - the original
        // does the same. Then the records block itself (pushed from [records-4]).
        int32_t *cookiePtr = (int32_t *)records - 1;
        int32_t count = *cookiePtr;
        for (int32_t i = count - 1; i >= 0; --i) {
            Mem_Free(records[i].name);
        }
        Mem_Free(cookiePtr);
    }
    Mem_Free(loadedFlags);

    LeaveCriticalSection(&self->cs);
    return 0;
}

// 0x00521810: __thiscall(SoundManager *self, char *fileName, SoundNodeHandle *outHandle),
// RET 0x8 (14 call sites). Existence probe via OpenFileAuto line 0x6d2: on failure the
// original zeroes ONLY outHandle->node (no generation write) - kept. Then
// SoundWaveFormatRead and a 0x14-byte SoundDSBufferDesc (dwFlags 0xea); sinfo (0x28)
// and obj (0x34) from Mem_Alloc; the stores at 0x005218d0 (sinfo->fileOrMmio) and
// 0x005218fe (obj->dataSize) are unconditional even on a NULL alloc (original quirk,
// crashes there). WAC: dataStartOffset = Tell() after the 0x54-byte header read,
// header copied (0x15 dwords), decoder state built with bytesPerBlock =
// blockBits/4 rounded toward zero (0x00521965-0x00521974) and adpcmType; WAV:
// dataStartOffset = mmioSeek(h, 0, SEEK_CUR). Circular buffer 0x2b140 / chunk 0x5628
// when dataSize is larger, else bufferSize = dataSize and chunk = dataSize/8 rounded
// toward zero. CreateSoundBuffer (ds vtbl+0x0c, ppbuf = &obj->dsBuffer): on hr != 0
// the message table at 0x00521dd8/0x00521dfc is exactly Sound_LogDSResult's; then
// close the file, free sinfo (+wacDecoder) (0x00521aed) and obj via
// Sound_FreeSoundObject (0x00521b0f), free wfx, outHandle = {0,0}, return -1.
// Success: free wfx, then SoundCreateNode(self, obj, g_StreamChannelEntry)
// (PUSH 0x005effd8 at 0x00521bb4). Its NULL failure path: log, close file, Release
// obj->dsBuffer directly (0x00521c26, field not nulled), free sinfo, then the free-
// obj block Releases AGAIN (0x00521c54) - double Release kept verbatim - outHandle
// = {0,0}, return -1. Node path (0x00521cd1): attach sinfo, zero the play/fade/loop
// fields EXCEPT fadeStep (+0x0c, never stored in the whole function - see below),
// SetCurrentPosition 0
// (dsBuffer vtbl+0x34), stopCursor = -1, bytesDelivered = bufferSize, stopArmed = 0,
// write the handle; the inlined handle-validity check (TEST the handle / CMP
// node->generation, always true for the handle just written) then stops the buffer,
// sets state 3->2, rewinds (WAC Seek + zero decoder state words / WAV mmioSeek),
// resets writePos/bytesDelivered/SetCurrentPosition and prefills the whole buffer
// via SoundStreamRefill(self, node, bufferSize), state back to 3. Return 1.
uint8_t __attribute__((thiscall)) SoundStreamCreate(SoundManager *self, char *fileName,
                                                    SoundNodeHandle *outHandle)
{
    EnterCriticalSection(&self->cs);

    CVirtualFile *testFile = (CVirtualFile *)VFS_Open(
        g_pFileManager_5eaec0, fileName, g_StrModeRb_5414a4, g_StrMsoundCpp, 0x6d2);
    if (testFile == NULL) {
        outHandle->node = NULL; // quirk: generation untouched on this path
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }
    VFS_CloseFile(g_pFileManager_5eaec0, (void **)&testFile);

    WAVEFORMATEX *wfx = SoundWaveFormatRead(self, fileName);

    SoundDSBufferDesc dsbd;
    dsbd.dwSize = sizeof(SoundDSBufferDesc);
    dsbd.dwFlags = 0xea;
    dsbd.dwReserved = 0;
    dsbd.lpwfxFormat = wfx;

    SoundStreamInfo *sinfo = (SoundStreamInfo *)Mem_Alloc(sizeof(SoundStreamInfo));
    if (sinfo != NULL) {
        sinfo->crossfadeNext = NULL;
        sinfo->wacDecoder = NULL;
    }

    WacHeader localWacHdr;
    uint32_t dataSize = 0;
    sinfo->fileOrMmio = SoundWavOpen(self, fileName, &dataSize, &localWacHdr); // 0x005218d0, unguarded

    SoundObject *obj = (SoundObject *)Mem_Alloc(sizeof(SoundObject));
    if (obj != NULL) {
        obj->dsBuffer = NULL;
        obj->info = NULL;
        obj->isCompressed = 0;
        obj->compressedData = NULL;
        obj->wacHeader = NULL;
        obj->dsbd.lpwfxFormat = NULL;
    }
    obj->dataSize = dataSize; // 0x005218fe, unguarded

    if (CRT_strstr(fileName, g_StrWacSuffix) != NULL) {
        CVirtualFile *vfile = (CVirtualFile *)sinfo->fileOrMmio;
        sinfo->dataStartOffset = (uint32_t)vfile->vtable->Tell(vfile);
        obj->isCompressed = 1;
        obj->wacHeader = (WacHeader *)Mem_Alloc(sizeof(WacHeader));
        memcpy(obj->wacHeader, &localWacHdr, sizeof(WacHeader));

        WacDecoderState *dec = (WacDecoderState *)Mem_Alloc(sizeof(WacDecoderState));
        sinfo->wacDecoder = dec;
        dec->srcPtr = NULL;
        dec->dstPtr = NULL;
        dec->sample = 0;
        dec->delta = 0;
        int32_t blockBits = obj->wacHeader->blockBits;
        dec->bytesPerBlock = (uint16_t)((blockBits + ((blockBits >> 31) & 3)) >> 2); // 0x00521965
        dec->adpcmType = obj->wacHeader->adpcmType;
    } else {
        sinfo->dataStartOffset = (uint32_t)mmioSeek((HMMIO)sinfo->fileOrMmio, 0, 1);
    }

    sinfo->state = 3;
    if ((int32_t)dataSize > 0x2b140) {
        sinfo->bufferSize = 0x2b140;
        sinfo->chunkSize = 0x5628;
    } else {
        sinfo->bufferSize = dataSize;
        int32_t signedSize = (int32_t)dataSize;
        sinfo->chunkSize = (uint32_t)((signedSize + ((signedSize >> 31) & 7)) >> 3);
    }
    dsbd.dwBufferBytes = sinfo->bufferSize;

    HRESULT hr = self->ds->CreateSoundBuffer((const DSBUFFERDESC *)&dsbd, &obj->dsBuffer, NULL);
    if (hr != 0) {
        Strat_sprintf(g_SoundErrBuf, g_FmtErrStreamBuf, fileName);
        NullSub_00403f60(g_SoundErrBuf);
        Sound_LogDSResult(hr); // jump table 0x00521dd8/0x00521dfc, same messages

        if (CRT_strstr(fileName, g_StrWacSuffix) != NULL) {
            CVirtualFile *vfile = (CVirtualFile *)sinfo->fileOrMmio;
            VFS_CloseFile(g_pFileManager_5eaec0, (void **)&vfile);
        } else {
            mmioClose((HMMIO)sinfo->fileOrMmio, 0);
        }
        if (sinfo != NULL) { // 0x00521aed
            if (sinfo->wacDecoder != NULL) {
                Mem_Free(sinfo->wacDecoder);
                sinfo->wacDecoder = NULL;
            }
            Mem_Free(sinfo);
        }
        Sound_FreeSoundObject(obj); // 0x00521b0f
        Mem_Free(wfx);
        outHandle->node = NULL;
        outHandle->generation = 0;
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }

    Mem_Free(wfx);
    wfx = NULL;

    // Original: PUSH 0x005effd8 (the static entry's ADDRESS; its first reference in
    // the whole binary) then CALL 0x00520150. Pass &entry, not the dword at 0x5effd8.
    SoundNode *node = SoundCreateNode(self, obj, &g_StreamChannelEntry); // 0x00521bb4
    if (node == NULL) {
        Strat_sprintf(g_SoundErrBuf, g_FmtErrStreamNode, fileName);
        NullSub_00403f60(g_SoundErrBuf);

        if (CRT_strstr(fileName, g_StrWacSuffix) != NULL) {
            CVirtualFile *vfile = (CVirtualFile *)sinfo->fileOrMmio;
            VFS_CloseFile(g_pFileManager_5eaec0, (void **)&vfile);
        } else {
            mmioClose((HMMIO)sinfo->fileOrMmio, 0);
        }
        obj->dsBuffer->Release(); // 0x00521c26, field NOT nulled -> released again below
        if (sinfo != NULL) {
            if (sinfo->wacDecoder != NULL) {
                Mem_Free(sinfo->wacDecoder);
                sinfo->wacDecoder = NULL;
            }
            Mem_Free(sinfo);
        }
        Sound_FreeSoundObject(obj); // 0x00521c54: second Release of the same buffer
        outHandle->node = NULL;
        outHandle->generation = 0;
        LeaveCriticalSection(&self->cs);
        return 0xff;
    }

    node->streamInfo = sinfo; // init block starting 0x00521cd1
    node->isPlaying = 0;      // 0x00521cd7 MOV byte [ESI+0x20],0
    node->isPaused = 0;       // 0x00521cdb [ESI+0x8], 0x00521cdf fadeDir [ESI+0x9]
    node->fadeDir = 0;
    node->fadeTargetVol = 0;  // 0x00521ce3 [ESI+0x10], 0x00521ce6 loopCount [ESI+0x14]
    node->loopCount = 0;
    // NO fadeStep (+0x0c) store: 0x00521cd1..0x00521cf7 writes +0x18,+0x20,+0x8,+0x9,
    // +0x10,+0x14,+0x24 only, and Ghidra shows no other node+0x0c write in the function.
    // The original keeps whatever fadeStep SoundCreateNode/the fade code left there.
    node->dsBuffer->SetCurrentPosition(0);
    node->writePos = 0;
    sinfo->stopCursor = -1;
    sinfo->bytesDelivered = sinfo->bufferSize;
    sinfo->stopArmed = 0;

    outHandle->node = node;
    outHandle->generation = node->generation;
    // Inlined handle-validity check on the handle just written (always true here;
    // the same TEST/CMP pair as the SoundBankLoad node loop).
    if (outHandle != NULL && node->generation == outHandle->generation) {
        if (node->streamInfo != NULL) {
            node->dsBuffer->Stop();
            node->streamInfo->state = 3;
        }
        node->streamInfo->state = 2;
        if (node->soundObj->isCompressed != 0) {
            CVirtualFile *vfile = (CVirtualFile *)sinfo->fileOrMmio;
            vfile->vtable->Seek(vfile, (int32_t)sinfo->dataStartOffset, 0);
            sinfo->wacDecoder->sample = 0;
            sinfo->wacDecoder->delta = 0;
        } else {
            mmioSeek((HMMIO)sinfo->fileOrMmio, (LONG)sinfo->dataStartOffset, 0);
        }
        sinfo->bytesDelivered = 0;
        node->writePos = 0;
        node->dsBuffer->SetCurrentPosition(0);
        SoundStreamRefill(self, node, sinfo->bufferSize); // CALL 0x0051f6f0
        sinfo->state = 3;
    }

    LeaveCriticalSection(&self->cs);
    return 1;
}

// 0x00521e90: __thiscall(SoundManager *self /*unused*/, char *fileName), RET 0x4.
// The same mmio walk as the WAV branch of SoundWavOpen (entry 81 ec ac 00 00, the
// local name copy is unused afterwards); returns the 'data' chunk cksize.
// Called from CChronicleScreen_RenderPageContent 0x004fbed0 at 0x004fc062.
uint32_t __attribute__((thiscall)) SoundWavLength(SoundManager *self, char *fileName)
{
    (void)self;
    char localName[0x84]; // unused copy, as in SoundWavOpen
    strcpy(localName, fileName);
    HMMIO hmmio = mmioOpenA(fileName, NULL, 0x20);
    if (hmmio == NULL) {
        Strat_sprintf(g_SoundErrBuf, g_FmtCannotOpen, fileName);
        Explore_FatalErrorExit(g_SoundErrBuf);
    }
    MMCKINFO ckRiff;
    ckRiff.fccType = 0x45564157; // 'WAVE'
    mmioDescend(hmmio, &ckRiff, NULL, MMIO_FINDRIFF); // results not tested
    MMCKINFO ckData;
    ckData.ckid = 0x61746164; // 'data'
    mmioDescend(hmmio, &ckData, &ckRiff, MMIO_FINDCHUNK);
    uint32_t size = ckData.cksize;
    mmioClose(hmmio, 0);
    return size;
}

// 0x00521f40: __cdecl(void *param), plain RET (size 0x56, no CALL sites - it is the
// thread body handed to Strat_beginthread in SoundInitDevice, 0x0051f289). Pump the
// streams every 200 ms until stopRequested (mgr+0x880); then threadExited = 1
// (mgr+0x884) and threadHandle = -1 (mgr+0x888).
void SoundThreadProc(void *param)
{
    SoundManager *mgr = (SoundManager *)param;
    while (mgr->stopRequested == 0) {
        WaitForSingleObject(mgr->stopEvent, 0xc8);
        if (mgr->stopRequested != 0) {
            break;
        }
        SoundStreamPump(mgr); // CALL 0x0051fba0 with ECX = mgr
    }
    mgr->threadExited = 1;
    mgr->threadHandle = (HANDLE)(intptr_t)-1;
}

// ---- I7 (M026 reply): queued / positional channel layer, 0x521fe0..0x522a30 ----
//
// Names follow docs/subsystems/msound_map.md 119-127, with one correction: the map
// calls 0x00522790 "SoundGetChannelVol", but the whole function is
// MOVSX EAX,[ESP+4]; *0x1c; FLD [EAX+EDX*4+0xc]; RET 4 (0x00522790..0x005227a6) -
// it returns entry.maxDistance, so the digest name (Sound_GetChannelMaxDist) is used,
// without the underscore to match this file's other engine names.
//
// FPU maths: x87.h's `ld` (80-bit) locals carry the intermediates the original keeps
// on the FPU stack; where a value cannot be expressed that way (the original's pow
// wrapper at 0x0052a540) the call is made from a short asm block. The FSTP ST0 at
// 0x0052277a etc are the original's OWN explicit discards of one pending result on
// early-return paths, not MSVC stack leaks: every CALL 0x0052a540 site is 2-in/1-out
// balanced (checked at 0x0052256b and 0x005226d6/2703/2724 in session 443). Our
// blocks balance the stack the same way and never read unowned entries.

// 10^((x - [0x0053dc58]) * [0x0053dc60]) - the dB -> linear energy the originals
// inline at 0x00522026/0x00522055/0x0052207a (SoundSetChannelVol), 0x00522148
// (SoundPlayChannel), 0x005222xx/0x005226c0..0x00522724 (SoundSetChannelPos) and
// 0x005220xx. One asm block reproduces the exact operand order and the 0x0052a540
// stack contract: at the CALL the FPU top is the exponent with the base below it;
// the wrapper CONSUMES BOTH and returns ONE value on ST(0) (session 443, G0169
// row 2: after the 0x0052256b CALL there is exactly one FILD 0x0052257f + FMULP
// 0x00522583 + FSUBR + __ftol; the dB sites 0x005226d6/2703/2724 each store their
// two results with exactly two FSTP qword slots). The old second fstpl was an x87
// stack underflow; removed. EBX/ESI/EDI
// stay live across these calls in the original (e.g. ESI/EDI at 0x0052203c), so the
// callee follows the cdecl register preservation.
static double Sound_DbEnergy(int32_t x)
{
    double out;
    __asm__ volatile (
        "fldl 0x0053dc50\n\t"          // FLD qword [0x0053dc50] (10.0, the base)
        "fildl %1\n\t"                 // FILD dword (x)
        "fsubl 0x0053dc58\n\t"         // FSUB qword [0x0053dc58]
        "fmull 0x0053dc60\n\t"         // FMUL qword [0x0053dc60] -> exponent on top
        "movl %2, %%eax\n\t"           // M124i: bridge crt_CIpow (was 0x0052a540; operand keeps it ASLR-safe)
        "call *%%eax\n\t"          // leaves ONE value: 10^exp
        "fstpl %0\n\t"                 // the power result; stack balanced
        : "=m"(out)
        : "m"(x), "r"((uintptr_t)(void *)&crt_CIpow)
        : "eax", "ecx", "edx", "cc", "memory"
    );
    return out;
}

// pow(base, exp) through the same wrapper, for the general rolloff branch of
// SoundSetChannelPos (0x0052255a: FLD [ESI+0x10]; FXCH; ...; FSUBR [0x0053dc4c];
// FXCH -> (exp = rolloff, base = 1-t); CALL 0x0052a540 at 0x0052256b).
static ld Sound_FpuPow(ld base, ld exp)
{
    ld out;
    __asm__ volatile (
        "fldt %1\n\t"                  // base
        "fldt %2\n\t"                  // exp  -> ST0 = exp, ST1 = base
        "movl %3, %%eax\n\t"           // M124i: bridge crt_CIpow (was 0x0052a540; operand keeps it ASLR-safe)
        "call *%%eax\n\t"          // consumes both, leaves ONE value (see above)
        "fstpt %0\n\t"                 // the power result; stack balanced
        : "=m"(out)
        : "m"(base), "m"(exp), "r"((uintptr_t)(void *)&crt_CIpow)
        : "eax", "ecx", "edx", "cc", "memory"
    );
    return out;
}

// FLDLG2 + FYL2X, the original's log10 (0x00522a4d/0x00522a71..0x00522a7f in
// SoundAccumFlush): ST1 = ST1 * log2(ST0) with lg2 pushed first.
static ld Sound_Log10(ld v)
{
    __asm__ volatile ("fldlg2\n\tfxch\n\tfyl2x" : "+t"(v));
    return v;
}

// 0x0040e830 (digest: NetSend_SpatialAudioOrEffectInRadius_0F). Call site
// 0x0052241c..0x00522440: EAX = [0x00574644]; ECX = [EAX] (first dword of the net
// session object); EDX = the raw channel-index dword; pushes 0, z, y, x; the callee
// RETs 0x10 (no caller ADD ESP). GCC cannot express an ECX+EDX argument pair, so the
// call goes through asm.
// noinline + memory operands for the three floats: the ecx/edx pair leaves too few
// registers for five "r" inputs once this is inlined into the caller.
__attribute__((noinline))
static void Sound_NetChannelPos(void *session, int32_t idxRaw, float x, float y, float z)
{
    uint32_t bx, by, bz;
    memcpy(&bx, &x, sizeof bx);
    memcpy(&by, &y, sizeof by);
    memcpy(&bz, &z, sizeof bz);
    void *obj = *(void **)session;
    __asm__ volatile (
        "movl %0, %%ecx\n\t"
        "movl %1, %%edx\n\t"
        "pushl $0\n\t"
        "pushl %2\n\t"                 // z
        "pushl %3\n\t"                 // y
        "pushl %4\n\t"                 // x
#ifdef STRAT_STANDALONE
        "movl %5, %%eax\n\t"           // M128-fix-4: target resolved by name (rebuilt_callees.h)
#else
        "movl $0x0040e830, %%eax\n\t"  // absolute target: a rel32 "call 0x.." breaks when ASLR rebases the DLL (W11 s5)
#endif
        "call *%%eax\n\t"
        :
        : "r"(obj), "r"(idxRaw), "m"(bz), "m"(by), "m"(bx)
#ifdef STRAT_STANDALONE
          , "r"((uintptr_t)RE_FUNC(void *, 0x0040e830))
#endif
        : "eax", "ecx", "edx", "cc", "memory"
    );
}

// 0x00522990: __thiscall(self, int channelIdx (dword slot, used as a word),
// double left, double right), RET 0x14. Scans the accumulator table at +0x7b8
// (stride 0x18, count +0x878); a hit FADDs into the two doubles
// (0x005229fc-0x00522a22), a miss appends only when count < 8 (0x005229ba
// CMP EDX,0x8 / JGE 0x00522a24 skips, count is NOT clamped to 8).
// count <= 0 skips the scan (0x0052299f JLE 0x005229b6); then 0x005229b6
// CMP EAX(0),EDX(count) is never equal for count < 0, so a NEGATIVE count takes
// the FADD path on row 0 - not the append. (selftest 0x00522990, 2026-11-03:
// with typed accumTable[i] indexing GCC's array-bounds pass assumed count <= 8
// and compiled `count < 8` into `count != 8` (cmp $0x8/je), appending for
// count > 8; the opaque byte view below matches the asm for any count.)
void __attribute__((thiscall)) SoundAccumulate(SoundManager *self, int32_t channelIdx,
                                               double left, double right)
{
    uint8_t *base = (uint8_t *)(uintptr_t)self;   // keep provenance out of GCC's array bounds
    int32_t count = (int32_t)*(uint32_t *)(base + 0x878); // 0x00522990 MOV EDX,[ECX+0x878]
    int32_t i = 0;                                // 0x00522997 XOR EAX,EAX
    if (count > 0) {                              // 0x0052299f/0x005229a1 JLE skip scan
        for (; i < count; ++i) {                  // 0x005229a9-0x005229b4
            if (*(int16_t *)(base + 0x7b8 + i * 0x18) == (int16_t)channelIdx)
                break;                            // 0x005229ac JZ 0x005229b6
        }
    }
    if (i == count) {                             // 0x005229b6 CMP EAX,EDX / 0x005229b8 JNZ found-path
        if (count < 8) {                          // 0x005229ba JGE -> no write at all
            *(int16_t *)(base + 0x7b8 + i * 0x18) = (int16_t)channelIdx; // 0x005229c6
            *(double *)(base + 0x7c0 + i * 0x18) = left;                 // 0x005229d7 FSTP
            *(double *)(base + 0x7c8 + i * 0x18) = right;                // 0x005229ee FSTP
            *(int32_t *)(base + 0x878) = count + 1;                      // 0x005229f1 INC
        }
        return;
    }
    *(double *)(base + 0x7c0 + i * 0x18) += left;   // 0x005229fc-0x00522a03 FLD/FADD/FSTP
    *(double *)(base + 0x7c8 + i * 0x18) += right;  // 0x00522a1c-0x00522a22
}

// 0x00522a30: __thiscall(self), RET 0. Converts each accumulated stereo energy pair
// to dB (Sound_Log10 * [0x0053dc70], clamped to [0x0053dc78] by FCOM/FNSTSW/TEST
// AH,0x41 at 0x00522a5a/0x00522a87, then [0x0053dc78] subtracted at 0x00522a75 and
// 0x00522a9c), picks the SMALLER of the two as the volume (0x00522aa2 FLD ST1 +
// FCOMP + select, CALL __ftol) and right-minus-left as the pan (FSUB ST0,ST1 at
// 0x00522ac6), then plays through SoundPlayObject. accumCount is zeroed on every
// exit path (0x00522b0a), including the count <= 0 one.
void __attribute__((thiscall)) SoundAccumFlush(SoundManager *self)
{
    for (int32_t i = 0; i < self->accumCount; ++i) {   // count re-read each iteration (0x00522af6)
        SoundAccumEntry *acc = &self->accumTable[i];
        SoundChannelEntry *ce = &self->channelTable[acc->channelIdx];
        ld l = Sound_Log10((ld)acc->leftEnergy) * (ld)g_SoundDbEnergyScale;
        if (l > (ld)g_SoundDbClamp)
            l = (ld)g_SoundDbClamp;
        l -= (ld)g_SoundDbClamp;
        ld r = Sound_Log10((ld)acc->rightEnergy) * (ld)g_SoundDbEnergyScale;
        if (r > (ld)g_SoundDbClamp)
            r = (ld)g_SoundDbClamp;
        r -= (ld)g_SoundDbClamp;
        // Stack before 0x00522aa4 is [r, l]; FLD ST1 (0x00522aa2) pushes l, so the
        // FCOMP compares l (ST0) vs r (ST1) and pops to [r, l] again. TEST AH,0x41
        // (C0|C3) is non-zero for l <= r or unordered -> JNZ 0x00522ab1 -> FLD ST0 = r;
        // fallthrough (l > r) -> FLD ST1 = l. That is the MAXIMUM of the two channel
        // volumes, NaN keeps the right value (x87_c0c3(l, r) is "l <= r or unordered").
        int32_t volume = x87_ftol(x87_c0c3(l, r) ? r : l);
        int32_t pan = x87_ftol(r - l);
        SoundPlayObject(self, self->soundTable[ce->soundIdx], ce, 0, volume, pan);
    }
    self->accumCount = 0;
}

// 0x005227b0: __thiscall(self), RET 0. Per-frame dispatcher (called from
// Render_MasterFrameUpdate 0x004d0350 @0x4d08f7 right before SoundAccumFlush, and once from 0x0050af29).
void __attribute__((thiscall)) SoundFlushQueues(SoundManager *self)
{
    cs_enter(&self->cs);                        // LEA ESI,[EBP+0x88c] at 0x005227bd
    uint32_t now = Sound_GetClockTick();        // 0x005227c3..: frozen ? cached : timeGetTime()-epoch
    bool queued = (self->queueHead[0] != NULL) || (self->queueHead[1] != NULL);
    if (queued) {
        // A request whose channel mode still has a playing node waits for the next
        // tick: flags at [ESP+0x12]/[ESP+0x13] (zeroed 0x005227f6, set 0x0052283d).
        uint8_t modeBusy[2] = { 0, 0 };
        for (SoundNode *n = self->activeHead; n; n = n->next) {
            uint8_t m = n->channelEntry->mode & 7;
            if (m > 2 && (int)(int8_t)m - 3 < 2)
                modeBusy[m - 3] = 1;
        }
        for (int q = 0; q < 2; ++q) {
            if (modeBusy[q])                    // 0x0052285a JNZ
                continue;
            SoundQueueNode *best = NULL;
            int8_t bestPri = 0;                 // BL starts 0 (0x00522844) but is set
            uint32_t bestOrder = 0;             // by the first candidate (0x005228a5)
            for (SoundQueueNode *n = self->queueHead[q]; n; n = n->next) {
                SoundChannelEntry *ce = &self->channelTable[n->channelIdx];
                if (ce->queueTimeout == 0 ||
                    now < (uint32_t)(n->enqueueTime + (uint32_t)ce->queueTimeout)) {
                    // pick: higher signed priority wins, then the smaller order stamp
                    // (0x005228b0: MOV CL,[ECX+3]; CMP CL,BL; JL / JNZ / CMP order JNC)
                    if (!best || ce->priority < bestPri ||
                        (ce->priority == bestPri && n->order < bestOrder)) {
                        best = n;
                        bestPri = ce->priority;
                        bestOrder = n->order;
                    }
                } else {
                    n->consumed = 1;            // 0x005228a2: expired, reclaim below
                }
            }
            if (best) {
                SoundChannelEntry *ce = &self->channelTable[best->channelIdx];
                SoundPlayObject(self, self->soundTable[ce->soundIdx], ce, 0,
                                best->volume, best->pan);   // 0x005228dd: +0x08, +0x04
                best->consumed = 1;
            }
            // Unlink every consumed node and push it on the mode's free list
            // (0x0052290e..0x0052296b; EDI walks the free heads at 0x7ac/0x7b0).
            for (SoundQueueNode *n = self->queueHead[q]; n; ) {
                SoundQueueNode *next = n->next;
                if (n->consumed) {
                    if (self->queueHead[q] == n)
                        self->queueHead[q] = next;
                    if (n->next)
                        n->next->prev = n->prev;
                    if (n->prev)
                        n->prev->next = n->next;
                    n->prev = NULL;
                    n->next = self->queueFreeHead[q];
                    if (self->queueFreeHead[q])
                        self->queueFreeHead[q]->prev = n;
                    self->queueFreeHead[q] = n;
                }
                n = next;
            }
        }
    }
    cs_leave(&self->cs);
}

// 0x005221e0: __thiscall(self, int channelIdx, int volume, int pan), RET 0xc.
// Modes 0-2 play immediately; modes 3/4 append to the mode's queue after the
// retrigger-cooldown scan (a repeat inside the cooldown only refreshes that node's
// timestamp); a full free list drops the request (0x005222a8 `if (node != 0)`).
void __attribute__((thiscall)) SoundQueueChannel(SoundManager *self, int32_t channelIdx,
                                                 int32_t volume, int32_t pan)
{
    if ((int16_t)channelIdx == -1)
        return;
    SoundChannelEntry *ce = &self->channelTable[(int16_t)channelIdx];
    if (ce->soundIdx == -1 || g_SoundVoiceVolIdx == 0 || g_SoundEnabled == 0)
        return;
    uint8_t mode = ce->mode & 7;               // switch at 0x00522224
    if (mode <= 2) {
        SoundPlayObject(self, self->soundTable[ce->soundIdx], ce, 0, volume, pan);
        return;
    }
    if (mode > 4)                              // modes 5..7: default case, nothing
        return;
    SoundQueueNode **head = &self->queueHead[mode - 3];          // [self+0x798+mode*4]
    SoundQueueNode **freeHead = &self->queueFreeHead[mode - 3];  // [self+0x7a0+mode*4]
    if (ce->retriggerCooldown != 0) {          // 0x0052220c: CMP [entry+0x18],0
        for (SoundQueueNode *n = *head; n; n = n->next) {
            if (n->channelIdx == (int16_t)channelIdx) {
                uint32_t tick = Sound_GetClockTick();   // compare uses THIS read
                if (tick < (uint32_t)((uint32_t)ce->retriggerCooldown + n->enqueueTime)) {
                    // G0169 row 1 FIXED (session 443): the original re-reads the clock
                    // at the store, it does not reuse the compare tick. Paused path:
                    // 0x00522379 MOV EAX,[0x005bd964] -> 0x0052237e MOV [ESI+0x10],EAX
                    // (also 0x00522370 TEST [0x005bd960]); timeGetTime path: 0x00522389
                    // CALL [0x006007b0], SUB EAX,[0x005bd968] 0x00522396 -> 0x00522398
                    // MOV [ESI+0x10],EAX; then the RET 0xc epilogue.
                    n->enqueueTime = Sound_GetClockTick();
                    return;
                }
            }
        }
    }
    SoundQueueNode *node = *freeHead;
    if (!node)
        return;
    *freeHead = node->next;
    if (node->next)
        node->next->prev = NULL;
    node->channelIdx = (int16_t)channelIdx;
    node->order = (uint32_t)self->queueCounter;      // 0x005222ce: stamp, then ++
    self->queueCounter += 1;
    node->pan = pan;
    node->volume = volume;
    node->enqueueTime = Sound_GetClockTick();
    node->consumed = 0;
    node->prev = NULL;
    node->next = *head;                        // push front (0x00522322..0x00522344)
    if (*head)
        (*head)->prev = node;
    *head = node;
}

// 0x005221c0: __thiscall(self, int channelIdx), RET 4. The map calls this
// SoundAccumChannel and says it forwards to SoundAccumulate; the asm says otherwise:
// MOV EAX,[0x005ef068] (g_SoundVoiceVolIdx) at the entry, then PUSH 0 / PUSH
// volTable[voiceIdx] / CALL 0x005221e0 (SoundQueueChannel) at 0x005221c5..0x005221d4
// with ECX = self untouched. The digest's Sound_PlayVoiceChannel reading matches the
// asm; the map name is kept for cross-referencing but the behaviour is the queue.
void __attribute__((thiscall)) SoundAccumChannel(SoundManager *self, int32_t channelIdx)
{
    int32_t volume = g_MusicVolTable_56e988[g_SoundVoiceVolIdx];
    SoundQueueChannel(self, channelIdx, volume, 0);
}

// 0x005220f0: __thiscall(self, int channelIdx), RET 4 - the main SFX entry point
// (~41 caller functions, 205 sites). Guards idx, entry.soundIdx, g_SoundSfxVolIdx,
// g_SoundEnabled (0x005220fb..); volume = g_MusicVolTable_56e988[g_SoundSfxVolIdx]; the
// mode-0x10 bit accumulates the same dB energy on both sides (one Db call, the
// result stored twice at 0x00522167/0x0052216b) else plays at once (0x00522193).
void __attribute__((thiscall)) SoundPlayChannel(SoundManager *self, int32_t channelIdx)
{
    if ((int16_t)channelIdx == -1)
        return;
    SoundChannelEntry *ce = &self->channelTable[(int16_t)channelIdx];
    if (ce->soundIdx == -1 || g_SoundSfxVolIdx == 0 || g_SoundEnabled == 0)
        return;
    int32_t volume = g_MusicVolTable_56e988[g_SoundSfxVolIdx];
    if (ce->mode & 0x10) {
        double e = Sound_DbEnergy(volume);
        SoundAccumulate(self, channelIdx, e, e);
    } else {
        SoundPlayObject(self, self->soundTable[ce->soundIdx], ce, 0, volume, 0);
    }
}

// 0x00521fe0: __thiscall(self, int channelIdx, int volume, int pan), RET 0xc.
// Guards idx and entry.soundIdx only (no volume-index/enabled gate). Mode bit 0x10
// (TEST [EAX+2],0x10 at 0x00522014) accumulates the dB-converted pair, else plays
// (0x005220c0). The pan sign picks which side gets the offset (0x00522024 branch):
// pan < 0: left = Db(vol), right = Db(vol + pan); pan >= 0: left = Db(vol - pan),
// right = Db(vol) (0x00522026..0x00522097, both stored then pushed as the two doubles).
void __attribute__((thiscall)) SoundSetChannelVol(SoundManager *self, int32_t channelIdx,
                                                  int32_t volume, int32_t pan)
{
    if ((int16_t)channelIdx == -1)
        return;
    SoundChannelEntry *ce = &self->channelTable[(int16_t)channelIdx];
    if (ce->soundIdx == -1)
        return;
    if (ce->mode & 0x10) {
        double left, right;
        if (pan < 0) {
            left = Sound_DbEnergy(volume);
            right = Sound_DbEnergy(volume + pan);
        } else {
            left = Sound_DbEnergy(volume - pan);
            right = Sound_DbEnergy(volume);
        }
        SoundAccumulate(self, channelIdx, left, right);
    } else {
        SoundPlayObject(self, self->soundTable[ce->soundIdx], ce, 0, volume, pan);
    }
}

// 0x00522790: __thiscall(self, int channelIdx) -> entry.maxDistance in ST0, RET 4.
// No guards. Only caller seen: 0x0040e864, inside 0x0040e830 (the net-sound callee of
// SoundSetChannelPos), which is how the radius check there works.
ld __attribute__((thiscall)) SoundGetChannelMaxDist(SoundManager *self, int32_t channelIdx)
{
    return (ld)self->channelTable[(int16_t)channelIdx].maxDistance;
}

// 0x005223c0: __thiscall(self, int channelIdx, float x, float y, float z, int flag),
// RET 0x14 - the 3D positional entry point (21 direct CALL sites listed by fnctx,
// ~55 total). Guards (0x005223c7..0x00522416): idx, entry.soundIdx,
// g_SoundSfxVolIdx, g_SoundEnabled, g_pCameraController_5bde80. With a live net session
// and flag == 0 the world position also goes to 0x0040e830 (0x0052241c..0x00522440).
// Listener = [g_pCameraController_5bde80] with pos at +0x70/0x74/0x78 (0x00522445).
// Distance: distSq = dx*dx+dy*dy+dz*dz on the 80-bit stack, compared against
// maxDistance^2 (FCOMPP at 0x005224c5, JZ = above -> exit, unordered continues);
// FSQRT then a float copy at [ESP+0x30]; the 80-bit copy is compared against
// minDistance (0x005224d8, NaN -> baseVolume). Attenuation for dist > min
// (0x005224eb): t = (distF - min)/(max - min), then per entry.rolloff bits:
// 1.0f -> factor = 1-t; 2.0f -> factor^2 (FMUL ST1 / FMULP at 0x00522554/0x00522556);
// otherwise (1-t)^rolloff through Sound_FpuPow; vol = ftol([0x0053dc68] -
// (-2000 - baseVolume) * factor) (FILD/FMULP at 0x0052251a/0x00522583, FSUBR at
// 0x00522585, CALL __ftol at 0x0052258b), plus g_MusicVolTable_56e988[g_SoundSfxVolIdx]
// (ADD EDI at 0x0052260e - inside the pan block, so it applies on both paths).
// Pan (0x00522592..0x005226a9): the two camera-basis dot products of the delta, then
// projX = dotRight*dx + dotFwd*dx etc - the original multiplies BOTH dots by the same
// delta component each time (FMUL [ESP+0x1c] at 0x00522600 and 0x0052260a,
// [ESP+0x20] at 0x00522619/0x00522631, [ESP+0x24] at 0x0052263d/0x00522651), which is
// only right along the camera x axis; behind [misc] sound3dpanfix the corrected
// projection is used. One of the two dots is round-tripped through the float slot
// [ESP+0x30] (0x005225f0/0x005225f4) before the multiplies; which one is hard to
// follow through the FXCH chain (0x005225f8..0x00522617) and is not reproduced here -
// a last-bit difference in pan at most. Then pan = ftol(sum(proj[i]/projLen *
// rightBasis[i]) * [0x0053dc6c]) with projLen = sqrt(sum(proj^2)) stored as float.
// Mode bit 0x10 (0x005226b3) accumulates the Db pair (same combos as
// SoundSetChannelVol), else SoundPlayObject at the final volume/pan (0x00522757).
void __attribute__((thiscall)) SoundSetChannelPos(SoundManager *self, int32_t channelIdx,
                                                  float x, float y, float z, int32_t flag)
{
    if ((int16_t)channelIdx == -1)
        return;
    SoundChannelEntry *ce = &self->channelTable[(int16_t)channelIdx];
    if (ce->soundIdx == -1 || g_SoundSfxVolIdx == 0 || g_SoundEnabled == 0 ||
        g_pCameraController_5bde80 == 0)
        return;
    if (g_NetSession_574644 != 0 && flag == 0)
        Sound_NetChannelPos(g_NetSession_574644, channelIdx, x, y, z);
    const float *listener = (const float *)((const uint8_t *)g_pCameraController_5bde80 + 0x70);
    // M145-24 (session 531): the review row X87_SPILL_PRECISION for this VA is REAL.
    // x87expr 0x005223c0 --from 0x0052245b --to 0x005224c5 THIS session:
    //   00522488 slot[E-0xc] = (in0 - slot[E-0xc])   <- FST, NOT a pop: the raw
    //   0052248e slot[E-0x8] = (in1 - slot[E-0x8])      80-bit dx/dy stay on the stack
    //   0052249a slot[E-0x4] = (slot[E+0x10] - slot[E-0x4])  <- FSTP: dz exists only rounded
    //   005224c5 compare (((in0-slot[E-0xc])*slot[E-0xc]) + ((in1-slot[E-0x8])*slot[E-0x8]))
    //                    + (slot[E-0x4]*slot[E-0x4])  with  [ESI+0xc]:float * [ESI+0xc]:float
    // so distSq = raw_dx*rounded_dx + raw_dy*rounded_dy + rounded_dz^2 - the previous
    // (ld)dx*(ld)dx rounded-squared form differs whenever x-listener loses bits rounding
    // to float (armed by the 0x005223c0 self-test arms 8/9: x = 16777218.0f,
    // listener = 1.5f -> raw 16777216.5, slot 16777216.0f).
    ld rawDx = (ld)x - (ld)listener[0];   // the value FST leaves in ST0 (00522488/48e)
    ld rawDy = (ld)y - (ld)listener[1];
    // volatile: every later use in the 1998 code reads the DWORD SLOT (FMUL [ESP+0x1c]
    // 00522494, [ESP+0x20] 0052249e, and the pan-block FMULs at 00522600..00522651),
    // never the register - a plain float local lets GCC store-forward the unrounded
    // value (M142b / "GCC x87 store-forward keeps unrounded" rule).
    volatile float dx = x - listener[0];
    volatile float dy = y - listener[1];
    volatile float dz = z - listener[2];
    ld distSq = rawDx * (ld)dx + rawDy * (ld)dy + (ld)dz * (ld)dz;
    ld maxSq = (ld)ce->maxDistance * (ld)ce->maxDistance;
    if (distSq > maxSq)                        // FCOMPP / TEST AH,0x41 / JZ exit
        return;
    ld distL = x87_fsqrt(distSq);              // FSQRT 0x005224d2
    float distF = (float)distL;                // FST dword [ESP+0x30] at 0x005224d4
    int32_t volume;
    if (!(distL > (ld)ce->minDistance)) {      // FCOMP [ESI+8]; NaN -> baseVolume
        volume = ce->baseVolume;
    } else {
        ld t = ((ld)distF - (ld)ce->minDistance) /
               ((ld)ce->maxDistance - (ld)ce->minDistance);
        ld factor = (ld)g_FloatOne - t;        // FSUBR [0x0053dc4c]
        int32_t delta = -2000 - (int32_t)ce->baseVolume;   // MOV EAX,0xfffff830; SUB
        uint32_t modelBits;
        memcpy(&modelBits, &ce->rolloff, sizeof modelBits);
        if (modelBits == 0x3f800000u) {
            volume = x87_ftol((ld)g_SoundDbFloorF - (ld)delta * factor);
        } else if (modelBits == 0x40000000u) {
            volume = x87_ftol((ld)g_SoundDbFloorF - (ld)delta * factor * factor);
        } else {
            ld p = Sound_FpuPow(factor, (ld)ce->rolloff);
            volume = x87_ftol((ld)g_SoundDbFloorF - (ld)delta * p);
        }
    }
    volume += g_MusicVolTable_56e988[g_SoundSfxVolIdx]; // ADD EDI,[EDX*4+0x56e988] at 0x0052260e
    ld dotRight = (ld)dx * (ld)g_ViewMat_00558e08 + (ld)dy * (ld)g_SoundCamRightY +
                  (ld)dz * (ld)g_ViewMat_00558e28;
    ld dotFwd = (ld)dx * (ld)g_ViewMat_00558e10 + (ld)dy * (ld)g_ViewMat_00558e20 +
                (ld)dz * (ld)g_ViewMat_00558e30;
    float projX, projY, projZ;
    // ld factors of the py/pz squares inside projLen (see the x87expr block below);
    // initialised on BOTH branches (no uninitialised locals, build gate).
    ld projYr, projZr;
    if (g_sound3dPanFix == 1) {   // -1 = config not read yet: original behaviour (the default)
        projX = (float)(dotRight * (ld)g_ViewMat_00558e08 + dotFwd * (ld)g_ViewMat_00558e10);
        projY = (float)(dotRight * (ld)g_SoundCamRightY + dotFwd * (ld)g_ViewMat_00558e20);
        projZ = (float)(dotRight * (ld)g_ViewMat_00558e28 + dotFwd * (ld)g_ViewMat_00558e30);
        projYr = (ld)projY;   // our own fix path: all-rounded squares (no 1998 asm here)
        projZr = (ld)projZ;
    } else {
        // G0169 row 3 FIXED (session 443): 0x005225f0 FST dword [ESP+0x30] spills the
        // FLOAT copy of dotRight; the FLD [ESP+0x30] at 0x005225f4/0x00522604 feed the
        // Y/Z right-terms (FMUL [ESP+0x20] at 0x00522619, [ESP+0x24] at 0x0052263d) while
        // projX's FMUL [ESP+0x1c] at 0x00522600/0x0052260a multiply the RAW 80-bit
        // dotRight/dotFwd registers. So projY/projZ use (float)dotRight x dy/dz + raw
        // dotFwd x dy/dz; only projX keeps the full-precision dotRight.
        float dotRightF = (float)dotRight;   // FST dword [ESP+0x30] 0x005225f0
        ld rawPy = (ld)dotRightF * (ld)dy + dotFwd * (ld)dy;
        ld rawPz = (ld)dotRightF * (ld)dz + dotFwd * (ld)dz;
        projYr = rawPy;
        projZr = rawPz;
        projX = (float)(dotRight * (ld)dx + dotFwd * (ld)dx);
        projY = (float)rawPy;
        projZ = (float)rawPz;
    }
    // x87expr 0x0052266f (session 560): the sqrt input is
    //   (slot[E-0x18]*slot[E-0x18] + rawPy*slot[E-0x14] + rawPz*slot[E-0x10]).
    // px is FSTP'd and re-FLD'd (0x0052261f/0x00522623) so its square uses the
    // ROUNDED float twice; py/pz are FST'd (0x00522643/0x0052265b) and squared
    // as raw-register * rounded-slot (FMUL [ESP+0x14]/[ESP+0x18] at
    // 0x00522647/0x0052265f). (The g_sound3dPanFix==1 branch is our own fix,
    // not 1998 asm: it keeps the old all-rounded squares via projYr = projY.)
    ld projLen = x87_fsqrt((ld)projX * (ld)projX + projYr * (ld)projY +
                           projZr * (ld)projZ);
    float projLenF = (float)projLen;           // FSTP dword [ESP+0x30] at 0x0052266f
    ld panLd = ((ld)projX / (ld)projLenF) * (ld)g_ViewMat_00558e08 +
               ((ld)projY / (ld)projLenF) * (ld)g_SoundCamRightY +
               ((ld)projZ / (ld)projLenF) * (ld)g_ViewMat_00558e28;
    int32_t pan = x87_ftol(panLd * (ld)g_SoundPanScaleF);   // FMUL [0x0053dc6c], CALL __ftol
    if (ce->mode & 0x10) {
        double left, right;
        if (pan < 0) {
            left = Sound_DbEnergy(volume);
            right = Sound_DbEnergy(volume + pan);
        } else {
            left = Sound_DbEnergy(volume - pan);
            right = Sound_DbEnergy(volume);
        }
        SoundAccumulate(self, channelIdx, left, right);
    } else {
        SoundPlayObject(self, self->soundTable[ce->soundIdx], ce, 0, volume, pan);
    }
}

} // namespace

RE_REPLACE(0x5200e0, Sound_ResetStreamPos, "msound.cpp");
RE_REPLACE(0x5208a0, Sound_Play, "msound.cpp");
RE_REPLACE(0x520930, Sound_Pause, "msound.cpp");
RE_REPLACE(0x520980, Sound_Crossfade, "msound.cpp");
RE_REPLACE(0x520a60, Sound_Stop, "msound.cpp");
RE_REPLACE(0x520ab0, Sound_ReleaseNode, "msound.cpp");
RE_REPLACE(0x520bb0, Sound_DestroyStream, "msound.cpp");
RE_REPLACE(0x520cb0, Sound_SetVolume, "msound.cpp");
RE_REPLACE(0x520d00, Sound_StopFade, "msound.cpp");
RE_REPLACE(0x521fa0, Sound_IsPlaying, "msound.cpp");

// M025 chunk 1 (I6): the 12 engine functions, signature-checked replaces. The first
// 5 bytes (= the patch length, what check_hooks.py requires for REPLACE) are
// verified against original/strat.exe. The two stop-hook registrations in
// sound_fixes.cpp and the fill-stream wrap in music.cpp are gone: that fix logic is
// merged into the bodies behind g_soundInitFix / g_musicStreamFix.
RE_REPLACE_SIG(0x0051eac0, StratIOProc,           "msound.cpp", "8b44240853");
RE_REPLACE_SIG(0x0051ed00, SoundInit,             "msound.cpp", "568bf18d86");
RE_REPLACE_SIG(0x0051ed50, SoundShutdown,         "msound.cpp", "83ec085355");
RE_REPLACE_SIG(0x0051ef20, SoundInitDevice,       "msound.cpp", "83ec285355");
RE_REPLACE_SIG(0x0051f360, SoundWavOpen,          "msound.cpp", "81ecac0000");
RE_REPLACE_SIG(0x0051f480, SoundWaveFormatRead,   "msound.cpp", "81ecc40000");
RE_REPLACE_SIG(0x0051f6f0, SoundStreamRefill,     "msound.cpp", "b844b10200");
RE_REPLACE_SIG(0x0051fba0, SoundStreamPump,       "msound.cpp", "51a074ff5e");
RE_REPLACE_SIG(0x00520150, SoundCreateNode,       "msound.cpp", "83ec20b001");
RE_REPLACE_SIG(0x005205a0, SoundPlayObject,       "msound.cpp", "a098ff5e00");
RE_REPLACE_SIG(0x00520d60, SoundCreateObject,     "msound.cpp", "83ec5c5355");
RE_REPLACE_SIG(0x00520f10, SoundCreateBuffer,     "msound.cpp", "83ec4c5355");

// I6 batch 2 (M025 reply): the remaining 4 engine functions. Sigs are the 5 entry
// bytes read from decomp/strat_all.asm this session (0x521e90's sig equals
// SoundWavOpen's - check_hooks.py verifies sig bytes at the given address, so the
// duplicate prefix is fine).
RE_REPLACE_SIG(0x00521200, SoundBankLoad,         "msound.cpp", "83ec285355");
RE_REPLACE_SIG(0x00521810, SoundStreamCreate,     "msound.cpp", "83ec785355");
RE_REPLACE_SIG(0x00521e90, SoundWavLength,        "msound.cpp", "81ecac0000");
RE_REPLACE_SIG(0x00521f40, SoundThreadProc,       "msound.cpp", "568b742408");

// I7 (M026 reply): the queued / positional channel layer. The 5-byte sigs are the
// entry bytes read from decomp/strat_all.asm this session (lines 375042, 375128,
// 375194, 375204, 375358, 375673, 375682, 375878, 375931).
RE_REPLACE_SIG(0x00521fe0, SoundSetChannelVol,    "msound.cpp", "83ec105356");
RE_REPLACE_SIG(0x005220f0, SoundPlayChannel,      "msound.cpp", "83ec105657");
RE_REPLACE_SIG(0x005221c0, SoundAccumChannel,     "msound.cpp", "a168f05e00");
RE_REPLACE_SIG(0x005221e0, SoundQueueChannel,     "msound.cpp", "5153555657");
RE_REPLACE_SIG(0x005223c0, SoundSetChannelPos,    "msound.cpp", "8b54240483");
RE_REPLACE_SIG(0x00522790, SoundGetChannelMaxDist, "msound.cpp", "0fbf442404");
RE_REPLACE_SIG(0x005227b0, SoundFlushQueues,      "msound.cpp", "83ec185355");
RE_REPLACE_SIG(0x00522990, SoundAccumulate,       "msound.cpp", "8b91780800");
RE_REPLACE_SIG(0x00522a30, SoundAccumFlush,       "msound.cpp", "5155568bf1");

// I8 (M032 reply): the HMI SOS ADPCM block decoder. The body is the static
// inline in msound.h so tests/unit_tests.cpp compiles the same source and A/Bs
// it against the original 3186 bytes from original/strat.exe. Sig = the entry
// ENTER 0,0 (decomp/strat_all.asm line 288912).
RE_REPLACE_SIG(0x004deeb4, SOS_DecompressADPCM,   "msound.cpp", "c800000066");
