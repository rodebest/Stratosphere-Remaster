// Rebuilt from strat.exe v1.00: "FastKey" input library - keyboard state (below FastMouse).
//
// State (all original globals, 256-byte tables indexed by (key & 0xff)):
//   0x5ee0a0 g_KeyLive_5ee0a0   - hook-written state, 0 = up, else flag byte (1 | 0x80 | 0x40 | 0x20)
//   0x5ee1a0 g_KeyCur_5ee1a0    - per-frame current state   (frame snapshot of g_KeyLive_5ee0a0)
//   0x5ee5c0 g_KeyPrev_5ee5c0   - previous frame's g_KeyCur_5ee1a0
//   0x5ee3b8 g_KeyAcc_5ee3b8    - key-press accumulator (cleared each frame)
//   0x5ee4b8 g_KeyAccPrev_5ee4b8- previous frame's g_KeyAcc_5ee3b8
//   0x5ee2a8 g_KeyQueue_5ee2a8  - ring of 256 bytes holding (key, flags) pairs; write idx 0x5ee094,
//                          read idx 0x5ee090 (both uint8)
//   0x5ee6cc hook handle, 0x5ee6d0 init refcount, 0x5ee6d4 frame counter
//
// Not rebuilt: 0x4e0430 keyboard hook proc (~1200 bytes of code, > 600 limit; it also calls
// the already rebuilt FM_UpdateModifiers 0x4e1260); 0x4e03f0 / 0x4e0e30 shutdown thunks (outside
// the requested list). 0x4e0e70 (mouse hook) already lives in fastmouse.cpp.
#include "strat.h"
#include "fastmouse.h"         // MouseRec / ClickSet: one definition (work log 11.53)
#include "../data/globals.h"   // D5: the key/mouse state globals + KeyTable typedef
#include <string.h>

namespace {

#pragma pack(push, 1)
#pragma pack(pop)
static_assert(sizeof(MouseRec) == 6 && sizeof(ClickSet) == 18, "layout");

// The key tables/flags/queue indices/hook handles and the mouse-side state touched by
// FM_Init 0x4e0c90 are in src/data/globals.h (D5; same addresses as fastmouse.cpp).
// g_SnapLeft is the full ClickSet (18 B) view of 0x5ee710, which globals.h names after
// the menu.cpp press fields (g_SnapPressMods_5ee710); one address, two views.
#define g_SnapLeft (*(ClickSet *)&g_SnapPressMods_5ee710)

} // namespace

// M128-fix-7 (session 316): forward decls for the standalone keyboard-hook body written
// below (0x004e0430 is a LAB_ block; check_hooks rule (a) forbids a hook at its VA, so
// only the standalone exe replaces the SetWindowsHookExA argument in FK_Init).
#ifdef STRAT_STANDALONE
void FM_UpdateModifiers();   // 0x4e1260, defined in fastmouse.cpp:197 (called ECX=0, RET 0)
LRESULT __attribute__((stdcall)) FK_KeyHookProc(int nCode, WPARAM wParam, LPARAM lParam);
#endif

// ---------------------------------------------------------------------------------------------
// 0x4e0060  __fastcall(uint32 ecx), plain RET.  Stores ECX into 0x5ee05c (called once from
// 0x424100 with a value from that function).
void __fastcall FK_SetOwner(uint32_t value)
{
    g_KeyOwner = value;
}
RE_REPLACE(0x4e0060, FK_SetOwner, "fastkey");

// ---------------------------------------------------------------------------------------------
// 0x4e0150  __stdcall(float a, float b) -> EAX, RET 8.  Packs two floats into a point:
//   x = trunc((a + [0x54a794]) * [0x54a790]),  y = same for b;  EAX = (x & 0xffff) | (y << 16).
// The x87 control word is switched to round-toward-zero (OR 0x0c00) for the FISTPs and restored.
// The original touches only EAX (ECX/EDX preserved), so the entry is a naked stub that
// saves/restores them around the C++ body.
extern "C" uint32_t __stdcall FK_PackPointImpl(float a, float b)
{
    uint16_t cw0, cw1;
    int32_t x, y;
    __asm__ volatile("fnstcw %0" : "=m"(cw0));
    cw1 = (uint16_t)(cw0 | 0x0c00);
    __asm__ volatile(
        "fldcw %[c1]\n\t"
        "flds %[a]\n\t fadds %[k1]\n\t fmuls %[k2]\n\t fistpl %[x]\n\t"
        "flds %[b]\n\t fadds %[k1]\n\t fmuls %[k2]\n\t fistpl %[y]\n\t"
        "fldcw %[c0]"
        : [x] "=m"(x), [y] "=m"(y)
        : [a] "m"(a), [b] "m"(b), [k1] "m"(g_fkPointBias_54a794), [k2] "m"(g_fkPointScale_54a790),
          [c1] "m"(cw1), [c0] "m"(cw0)
        : "memory");
    return ((uint32_t)x & 0xffff) | ((uint32_t)y << 16);
}
extern "C" __attribute__((naked)) uint32_t __stdcall FK_PackPoint(float a, float b)
{
    __asm__ volatile(
        "pushl %ecx\n\t"
        "pushl %edx\n\t"
        "pushl 16(%esp)\n\t" // b
        "pushl 16(%esp)\n\t" // a
        "call _FK_PackPointImpl@8\n\t"
        "popl %edx\n\t"
        "popl %ecx\n\t"
        "ret $8");
}
RE_REPLACE(0x4e0150, FK_PackPoint, "fastkey");

// ---------------------------------------------------------------------------------------------
// 0x4e0350  __fastcall(void *ecx) -> EAX = ecx, plain RET.  Keyboard library init (refcounted).
// counter 0x5ee6d0 = max(counter, 0) + 1 (a negative counter restarts at 1); *ecx = frame
// counter 0x5ee6d4.  Only if no hook is installed yet (0x5ee6cc == 0): clear the six 256-byte
// tables and both queue indices, then SetWindowsHookExA(WH_KEYBOARD, 0x4e0430, 0, thread id).
// (Original clobbers ECX; callers pass a constant ECX and ignore it afterwards.)
void *__fastcall FK_Init(void *self)
{
    int32_t n = g_KeyInitCount;
    if (n < 0)
        n = 0;
    g_KeyInitCount = n + 1;
    *(uint32_t *)self = g_KeyFrame_5ee6d4;
    if (g_KeyHook == 0) {
        g_KeyQueueWrite_5ee094 = 0;
        memset(&g_KeyQueue_5ee2a8, 0, 256);
        memset(&g_KeyLive_5ee0a0, 0, 256);
        memset(&g_KeyCur_5ee1a0, 0, 256);
        memset(&g_KeyPrev_5ee5c0, 0, 256);
        memset(&g_KeyAcc_5ee3b8, 0, 256);
        memset(&g_KeyAccPrev_5ee4b8, 0, 256);
        g_KeyQueueRead_5ee090 = 0;
#ifdef STRAT_STANDALONE
        g_KeyHook = SetWindowsHookExA(WH_KEYBOARD, FK_KeyHookProc, 0, GetCurrentThreadId());
#else
        g_KeyHook = SetWindowsHookExA(WH_KEYBOARD, RE_FUNC(HOOKPROC, 0x4e0430), 0, GetCurrentThreadId());
#endif
    }
    return self;
}
RE_REPLACE(0x4e0350, FK_Init, "fastkey");

#ifdef STRAT_STANDALONE
// ---------------------------------------------------------------------------------------------
// 128-fix-17 (session 478): replay the two FastKey static-ctor thunks in the exe.
// FK_Init 0x004e0350 has exactly TWO call sites in the whole image and both are inside
// unhooked LAB_ ctor stubs (xref.py 0x004e0350 -> "in unknown" at each; Ghidra
// get_function_by_address on both sites -> FUNCTION_NOT_FOUND), read THIS session from
// decomp/strat_all.asm:
//   004e4680  MOV ECX,0x5eefc8 ; CALL 0x004e0350 ; PUSH 0x4e46a0 ; CALL 0x005284d0 ; RET
//   004a3b40  MOV ECX,0x5b9a20 ; CALL 0x004e0350 ; PUSH 0x4a3b60 ; CALL 0x005284d0 ; RET
// (their siblings 0x004e46b0 / 0x004a3b70 do the same for FM_Init 0x004e0c90 with self
// 0x005eefd0 / 0x005b9cdc - replayed since 139b, see the note at the end of this block.)
// These are .CRT$XCU constructor stubs: the standalone replays the ctors' DATA
// (standalone_init.cpp k_cinit_runs / k_cinit_vals) but has no 1998 code, so neither ever
// runs. Consequence, and the reason ESC does nothing in a standalone mission
// (M128-fix-17): WH_KEYBOARD is never hooked in strat_re.exe, the six key tables stay 0,
// and Input_ProcessGameHotkeys 0x004e4c80 (menu.cpp:940, HotkeyPressed(0x1b) ->
// Input_IsRawKeyPressed 0x004e6350 on g_KeyCur_5ee1a0, menu.cpp:568-569) can never see a
// key, so OpenEscMenuShared() is never reached.
// The cinit data replay also restores the 1998 POST-ctor guard values - run
// {0x005ee6c0,5} of k_cinit_runs writes [0x005ee6cc] = 0x12c80bdf (a 1998 HHOOK, not a
// handle of this process) and [0x005ee6d0] = 2 (scratch/helper.py over the two arrays) -
// and FK_Init installs the hook only while [0x005ee6cc] == 0 (the :102 guard), so the two
// slots go back to their pre-ctor .bss state first, then both ctor bodies run for real.
// Two FK_Init calls = the two library objects: the second sees the hook live and only
// bumps the refcount, exactly as in 1998; the order between the two does not matter.
// NOT replayed: the atexit half (PUSH 0x4e46a0 / 0x4a3b60; those stubs are
// "MOV ECX,<self>; JMP 0x004e03f0" - FK_Shutdown is not rebuilt, see the file header
// :13-15). A thread-local WH_KEYBOARD hook is dropped by the OS when the thread ends, so
// the missing unregister changes nothing observable.
//
// 139b (2026-11-20): the FastMouse pair is replayed too. Found by the headless frame mode
// (SetWindowsHookExA capture): the 1998 exe and the proxy install three hooks (WH_KEYBOARD
// 0x4e0430, WH_MOUSE 0x4e0e70, WH_KEYBOARD 0x00428750), strat_re.exe only the first, and a
// monkey input script diverged from the 1998 trace at its first input frame. Same story as
// FastKey: the stubs (asm read THIS session, decomp/strat_all.asm)
//   004e46b0  MOV ECX,0x5eefd0 ; CALL 0x004e0c90 ; PUSH 0x4e46d0 ; CALL 0x005284d0 ; RET
//   004a3b70  MOV ECX,0x5b9cdc ; CALL 0x004e0c90 ; PUSH 0x4a3b90 ; CALL 0x005284d0 ; RET
// never run, and the data replay run {0x005eedb8u, 2} restores the 1998 post-ctor guard
// g_MouseHook = 0x22bc09c3 / g_MouseInitCount = 2 (RE_NOTES 478.2), which FM_Init's
// "g_MouseHook == 0" guard would read as "already hooked". So: back to .bss state, then both
// FM_Init calls for real (the second only bumps the refcount, as in 1998). The atexit half
// (0x004e46d0 / 0x004a3b90 -> FM shutdown 0x004e0e30) is not replayed, as for FastKey.
void *__fastcall FM_Init(void *self);                    // 0x4e0c90, defined below
extern "C" void Strat_InitFastKeyCtors(void)
{
    g_KeyHook = 0;
    g_KeyInitCount = 0;
    FK_Init((void *)(uintptr_t)0x005eefc8u);     // LAB_004e4680
    FK_Init((void *)(uintptr_t)0x005b9a20u);     // LAB_004a3b40
    g_MouseHook = 0;
    g_MouseInitCount = 0;
    FM_Init((void *)(uintptr_t)0x005eefd0u);     // LAB_004e46b0
    FM_Init((void *)(uintptr_t)0x005b9cdcu);     // LAB_004a3b70
}
#endif

// ---------------------------------------------------------------------------------------------
// 0x4e08f0  __stdcall(uint32 key), RET 4.  Called by the keyboard hook proc: record a key-down.
// flags = 1, or 0x81 if [0x5ee0b0]; |= 0x40 if [0x5ee0b2]; |= 0x20 if [0x5ee0b1].
// live[key&0xff] = cur[key&0xff] = flags.  Then push (key low byte, flags) on the key queue
// unless write+2 == read (8-bit compare).
// QUIRK (looks like a bug): only "write+2 != read" is checked although two bytes are written,
// so with exactly one free slot the second byte overwrites the read slot and the indices cross.
void __stdcall FK_KeyDown(uint32_t key)
{
    uint8_t flags = g_KeyFlagA_5ee0b0 ? 0x81 : 0x01;
    if (g_KeyFlagMid_5ee0b2)
        flags |= 0x40;
    if (g_KeyFlagRight_5ee0b1)
        flags |= 0x20;
    uint32_t k = key & 0xff;
    g_KeyLive_5ee0a0[k] = flags;
    g_KeyCur_5ee1a0[k] = flags;
    uint8_t w = g_KeyQueueWrite_5ee094;
    if ((uint8_t)(w + 2) == g_KeyQueueRead_5ee090)
        return;
    g_KeyQueue_5ee2a8[w] = (uint8_t)key;
    uint8_t w1 = (uint8_t)(w + 1);
    g_KeyQueueWrite_5ee094 = w1;
    g_KeyQueue_5ee2a8[w1] = flags;
    g_KeyQueueWrite_5ee094 = (uint8_t)(w1 + 1);
}
RE_REPLACE(0x4e08f0, FK_KeyDown, "fastkey");

#ifdef STRAT_STANDALONE
// ---------------------------------------------------------------------------------------------
// 0x004e0430..0x004e08ea: the WH_KEYBOARD hook proc installed by FK_Init (site above at
// :103). stdcall(nCode, wParam, lParam), RET 0xc; the tail 0x004e08a7 chains
// CallNextHookEx(hook 0x5ee6cc, ...) through IAT slot 0x0060076c (same slot as
// FM_MouseHook) and returns its result. Read IN FULL this session: head 0x004e0430..7b and
// press prologue 0x004e053c..d7 decoded from Ghidra read_memory bytes, the special-key
// blocks from the decomp/strat_all.asm exports (asm.py dump + sed 290718..290756/290757..
// 290790), both jump tables read with read_memory (0x004e08c0 release, 0x004e08d8 press).
// Structure:
//   nCode != 0 -> chain tail (004e043f).
//   lParam bit 31 set (release): BL=1; live[key&0xff]=0 (004e045e), acc[key&0xff]=1
//     (004e0465); then t = wParam-0x0d, t<=5 -> release table. VK 0x0e/0x0f entries jump
//     straight to the chain tail (NO modifier update). The other four call
//     FM_UpdateModifiers (ECX=0) and clear the pseudo-key live slot + set the acc slot:
//     ENTER 0x0d only if extended (bit 24) -> live[0x5f]/acc[0x5f] (0x5ee0ff/0x5ee417);
//     SHIFT 0x10 -> 0xa0 if (lParam & 0xff0000) == 0x2a0000 else 0xa1; CTRL 0x11 -> 0xa3
//     if extended else 0xa2; ALT 0x12 -> 0xa5 if extended else 0xa4 (live 0x5ee14x,
//     acc 0x5ee45x; NOTE: the release path touches live+acc only, not cur).
//   press: the inline block 004e053c..004e05c2 is FK_KeyDown(wParam) verbatim (flag
//     composition from 0x5ee0b0/0x5ee0b1/0x5ee0b2, live+cur store, queue push with the
//     write+2==read full guard), then the press table: 0x0d -> FM_UpdateModifiers then
//     FK_KeyDown(0x5f) if extended (004e088f/004e08a0); 0x10 SHIFT -> compose al, store
//     live+cur 0xa0/0xa1 and queue-push (0xa0/0xa1, al) (004e05e2, scan test 004e05ef);
//     0x11 CTRL -> extended: al, live+cur 0xa3, queue (0xa3, al) (004e07fe); else
//     FK_KeyDown(0xa2) (004e0888); 0x12 ALT -> extended 0xa5 / else 0xa4 (004e06f3).
// The pseudo live/cur/acc dwords are the 0xa0..0xa5 / 0x5f slots of the 256-byte tables
// (0x5ee140 = g_KeyLive_5ee0a0[0xa0], 0x5ee240 = g_KeyCur_5ee1a0[0xa0],
//  0x5ee458 = g_KeyAcc_5ee3b8[0xa0], 0x5ee0ff/0x5ee417 = live/acc[0x5f]).
static inline uint8_t fk_keyHookFlags()          // AL composition (004e06fa..0x726 etc)
{
    uint8_t al = 0x01;
    if (g_KeyFlagA_5ee0b0)
        al = 0x81;
    if (g_KeyFlagMid_5ee0b2)
        al |= 0x40;
    if (g_KeyFlagRight_5ee0b1)
        al |= 0x20;
    return al;
}
static inline void fk_keyHookQueuePush(uint8_t code, uint8_t flags)  // 004e061d..0x674 idiom
{
    uint8_t w = g_KeyQueueWrite_5ee094;
    if ((uint8_t)(w + 2) == g_KeyQueueRead_5ee090)
        return;
    g_KeyQueue_5ee2a8[w] = code;
    uint8_t w1 = (uint8_t)(w + 1);
    g_KeyQueueWrite_5ee094 = w1;
    g_KeyQueue_5ee2a8[w1] = flags;
    g_KeyQueueWrite_5ee094 = (uint8_t)(w1 + 1);
}
LRESULT __attribute__((stdcall)) FK_KeyHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == 0) {
        const bool extended = ((uint32_t)lParam & 0x1000000) != 0;
        const bool leftShift = ((uint32_t)lParam & 0xff0000) == 0x2a0000;
        if ((uint32_t)lParam & 0x80000000u) {           // 004e0445: release
            uint32_t k = (uint32_t)wParam & 0xff;
            g_KeyLive_5ee0a0[k] = 0;
            g_KeyAcc_5ee3b8[k] = 1;                    // BL = 1 (004e0455)
            uint32_t t = (uint32_t)wParam - 0x0d;
            if (t <= 5) {                              // 004e046b..71 (table 0x004e08c0)
                switch (t) {
                case 0:                                // 0x0d ENTER  (004e051b)
                    FM_UpdateModifiers();
                    if (extended) {
                        g_KeyLive_5ee0a0[0x5f] = 0;    // [0x5ee0ff]
                        g_KeyAcc_5ee3b8[0x5f] = 1;     // [0x5ee417]
                    }
                    break;
                case 3:                                // 0x10 SHIFT (004e047c)
                    FM_UpdateModifiers();
                    if (leftShift) {
                        g_KeyLive_5ee0a0[0xa0] = 0;
                        g_KeyAcc_5ee3b8[0xa0] = 1;
                    } else {
                        g_KeyLive_5ee0a0[0xa1] = 0;
                        g_KeyAcc_5ee3b8[0xa1] = 1;
                    }
                    break;
                case 4:                                // 0x11 CTRL  (004e04e8)
                    FM_UpdateModifiers();
                    if (extended) {
                        g_KeyLive_5ee0a0[0xa3] = 0;
                        g_KeyAcc_5ee3b8[0xa3] = 1;
                    } else {
                        g_KeyLive_5ee0a0[0xa2] = 0;
                        g_KeyAcc_5ee3b8[0xa2] = 1;
                    }
                    break;
                case 5:                                // 0x12 ALT   (004e04b5)
                    FM_UpdateModifiers();
                    if (extended) {
                        g_KeyLive_5ee0a0[0xa5] = 0;
                        g_KeyAcc_5ee3b8[0xa5] = 1;
                    } else {
                        g_KeyLive_5ee0a0[0xa4] = 0;
                        g_KeyAcc_5ee3b8[0xa4] = 1;
                    }
                    break;
                default:                               // 0x0e/0x0f -> chain tail
                    break;
                }
            }
        } else {                                       // 004e053c: press
            FK_KeyDown((uint32_t)wParam);              // 004e053c..c2 is FK_KeyDown verbatim
            uint32_t t = (uint32_t)wParam - 0x0d;
            if (t <= 5) {                              // 004e05c7..d7 (table 0x004e08d8)
                switch (t) {
                case 0:                                // 0x0d ENTER  (004e088f)
                    FM_UpdateModifiers();
                    if (extended)
                        FK_KeyDown(0x5f);
                    break;
                case 3: {                              // 0x10 SHIFT (004e05e2)
                    FM_UpdateModifiers();
                    uint8_t al = fk_keyHookFlags();
                    uint32_t pk = leftShift ? 0xa0 : 0xa1;
                    g_KeyLive_5ee0a0[pk] = al;         // 0x5ee140 / 0x5ee141
                    g_KeyCur_5ee1a0[pk] = al;          // 0x5ee240 / 0x5ee241
                    fk_keyHookQueuePush((uint8_t)pk, al);
                    break;
                }
                case 4:                                // 0x11 CTRL  (004e07fe)
                    FM_UpdateModifiers();
                    if (extended) {
                        uint8_t al = fk_keyHookFlags();
                        g_KeyLive_5ee0a0[0xa3] = al;
                        g_KeyCur_5ee1a0[0xa3] = al;
                        fk_keyHookQueuePush(0xa3, al);
                    } else {
                        FK_KeyDown(0xa2);              // 004e0888
                    }
                    break;
                case 5: {                              // 0x12 ALT   (004e06f3)
                    FM_UpdateModifiers();
                    uint8_t al = fk_keyHookFlags();
                    uint32_t pk = extended ? 0xa5 : 0xa4;
                    g_KeyLive_5ee0a0[pk] = al;
                    g_KeyCur_5ee1a0[pk] = al;
                    fk_keyHookQueuePush((uint8_t)pk, al);
                    break;
                }
                default:
                    break;
                }
            }
        }
    }
    // 004e08a7-: PUSH ESI(lParam), EDX=wParam, EDI=nCode, EAX=g_KeyHook;
    // CALL [0x0060076c] (CallNextHookEx); POP EDI/ESI/EBX; RET 0xc (EAX returned).
    return CallNextHookEx(g_KeyHook, nCode, wParam, lParam);
}
#endif // STRAT_STANDALONE

// ---------------------------------------------------------------------------------------------
// 0x4e0980  __fastcall(uint32 *ecx), plain RET.  Per-frame step of the key tables, driven by a
// caller-held frame counter.  If *ecx == global frame (0x5ee6d4): prev = cur; accPrev = acc;
// cur = live; acc = 0; global frame++.  Then in every case *ecx = global frame.
void __fastcall FK_FrameStep(uint32_t *counter)
{
    uint32_t f = g_KeyFrame_5ee6d4;
    if (*counter == f) {
        memcpy(&g_KeyPrev_5ee5c0, &g_KeyCur_5ee1a0, 256);
        memcpy(&g_KeyAccPrev_5ee4b8, &g_KeyAcc_5ee3b8, 256);
        memcpy(&g_KeyCur_5ee1a0, &g_KeyLive_5ee0a0, 256);
        f++;
        g_KeyFrame_5ee6d4 = f;
        memset(&g_KeyAcc_5ee3b8, 0, 256);
    }
    *counter = f;
}
RE_REPLACE(0x4e0980, FK_FrameStep, "fastkey");

// ---------------------------------------------------------------------------------------------
// 0x4e09e0  __stdcall(key, uint8 *prev, uint8 *held, uint8 *pressed), RET 0x10.  Any out
// pointer may be NULL.  k = key & 0xff.
//   *prev    = prev[k]                                          (raw byte, 0x5ee5c0)
//   *held    = (prev[k] && !accPrev[k]) ? 0 : (cur[k] != 0)
//   *pressed = (prev[k] && !cur[k]) ? 1 : (acc[k] != 0)
// QUIRK: *prev gets the raw flag byte (not 0/1); the derived results use the tables in an
// asymmetric way (accPrev for *held, cur for *pressed); kept verbatim.
void __stdcall FK_GetKey(uint32_t key, uint8_t *prev, uint8_t *held, uint8_t *pressed)
{
    uint32_t k = key & 0xff;
    if (prev)
        *prev = g_KeyPrev_5ee5c0[k];
    if (held) {
        uint8_t r;
        if (g_KeyPrev_5ee5c0[k] != 0 && g_KeyAccPrev_5ee4b8[k] == 0)
            r = 0;
        else
            r = g_KeyCur_5ee1a0[k] != 0;
        *held = r;
    }
    if (pressed) {
        uint8_t r;
        if (g_KeyPrev_5ee5c0[k] != 0 && g_KeyCur_5ee1a0[k] == 0)
            r = 1;
        else
            r = g_KeyAcc_5ee3b8[k] != 0;
        *pressed = r;
    }
}
RE_REPLACE(0x4e09e0, FK_GetKey, "fastkey");

// ---------------------------------------------------------------------------------------------
// 0x4e0a80  __stdcall(uint8 *key, uint8 *flags), RET 8.  Pop one (key, flags) pair from the key
// queue: *flags = 0, *key = 0 first (in that order); if write != read, *key = q[read++],
// *flags = q[read++] (8-bit wrap).  QUIRK: only checks write != read, so after the overflow
// quirk of FK_KeyDown it can read past the write index.
void __stdcall FK_PopKey(uint8_t *key, uint8_t *flags)
{
    *flags = 0;
    *key = 0;
    if (g_KeyQueueWrite_5ee094 != g_KeyQueueRead_5ee090) {
        *key = g_KeyQueue_5ee2a8[g_KeyQueueRead_5ee090];
        g_KeyQueueRead_5ee090 = (uint8_t)(g_KeyQueueRead_5ee090 + 1);
        *flags = g_KeyQueue_5ee2a8[g_KeyQueueRead_5ee090];
        g_KeyQueueRead_5ee090 = (uint8_t)(g_KeyQueueRead_5ee090 + 1);
    }
}
RE_REPLACE(0x4e0a80, FK_PopKey, "fastkey");

// ---------------------------------------------------------------------------------------------
// 0x4e0c90  __fastcall(void *ecx) -> EAX = ecx, plain RET.  Mouse-library init (counterpart of
// FK_Init); refcount 0x5eedbc same rules; *ecx = mouse frame counter 0x5eedc0.  If no mouse hook
// yet (0x5eedb8 == 0): live record = {type 0, mods 1, x 0, y 0}; the three "last" records get the
// same value; all six click sets (accumulators + snapshots) are zeroed; both queue indices
// cleared; SetWindowsHookExA(WH_MOUSE, 0x4e0e70, 0, thread id).  The mouse queue is not cleared.
void *__fastcall FM_Init(void *self)
{
    int32_t n = g_MouseInitCount;
    if (n < 0)
        n = 0;
    g_MouseInitCount = n + 1;
    *(uint32_t *)self = g_MouseFrame_5eedc0;
    if (g_MouseHook == 0) {
        const MouseRec init = {0, 1, 0, 0};
        const ClickSet zero = {};
        g_MouseLive = init;
        g_AccLeft = zero;
        g_LastLeft = init;
        g_LastRight = init;
        g_LastMiddle = init;
        g_SnapLeft = zero;
        g_AccRight = zero;
        g_SnapRight = zero;
        g_AccMiddle = zero;
        g_SnapMiddle = zero;
        g_MouseQueueWrite_5ee724 = 0;
        g_MouseQueueRead_5eedb4 = 0;
        g_MouseHook = SetWindowsHookExA(WH_MOUSE, RE_FUNC(HOOKPROC, 0x4e0e70), 0, GetCurrentThreadId());
    }
    return self;
}
RE_REPLACE(0x4e0c90, FM_Init, "fastkey");
