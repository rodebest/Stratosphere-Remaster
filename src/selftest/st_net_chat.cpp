// Differential self-tests for the network chat code (src/game/net_chat.cpp).
// See src/core/selftest.h.
#include "../core/selftest.h"
#include <windows.h>
#include <stdint.h>
#include <string.h>     // memset (M136ab c2)
#include "../game/mpsetup.h"   // CMultiLineTextEdit (I63 chunk 1)
#include "../data/globals.h"

// 0x004045a0: CNetChatManager_GetRecipientPromptString
// __thiscall ECX=thisPtr, stack arg outBuffer, RET 0x4.
// With the net session global [0x00574644] NULL, formats or copies static prompt
// strings based on recipientMode at [this+0xa8] (asm read THIS session
// 0x004045a0..0x004046ff: modes 0/1/2 copy the strings at 0x5412ec/d4/c0, modes 3..6
// sprintf 0x00528320 "Send to player %d" 0x5412ac with mode-2 at 0x00404616,
// >= 7 copies "ERROR" 0x541298).
// M145-1 (session 585) ARMS the non-NULL branch (LAB_0040462a..004046cf): strcpy
// "Send to " (0x5412a0) into outBuffer, CALL 0x0041c9b0 with ECX = [0x00574644]
// (session) and the pushed player number mode-3 (0x00404650..60), then CALL
// [0x0060058c]/[0x00600618] Enter/LeaveCriticalSection around the strcpy of the found
// slot's name string, appended at the outBuffer end (0x0040468e..c0). Fixture for the
// 0x0041c9b0 callee (asm read THIS session 0x0041c9b0..0041ca2c): transport =
// [session+0x00]; the scan is a FIXED 4-iteration walk (CMP EBP,0x80 at 0x0041ca16),
// slot i probed only iff i < [transport+0x14] (CMP 0x0041c9d2); the lock sits at
// transport+0x34 (LEA EAX,[ESI+0x30] over ESI = transport+4) and is entered/left per
// probed slot; a slot counts iff its dpid [slot*0x20+0x00] != 0 (SETNZ 0x0041c9f0) and
// its player number at +0x18 equals arg1; returns the index or -1 (OR EAX,-1
// 0x0041ca22). -1 must NOT happen here: 0x0040469d would then read the name pointer
// 4 - 0x20 below the slot array. All four slots are dpids with number == index and
// count 4, so mode-3 in 0..3 always hits slot mode-3; name pointer at slot+0x04
// (0x0040469d LEA EDI,[EAX+EBX*0x1+0x4]).
// The CS at transport+0x34 uses the M143s/Q87 pattern that fixed the msound pump
// (st_msound.cpp:1091 init + :1281 memset after the call): a ZEROED section faults
// alike in kernel32 (0x76ed8f56) and a hand-written LockCount = -1 with NULL DebugInfo
// hangs; a real InitializeCriticalSection makes the function's uncontended Enter/Leave
// take the fast path (same thread).
RE_SELFTEST(0x004045a0, "CNetChatManager_GetRecipientPromptString", 100)
{
    typedef char *(__attribute__((thiscall)) *PromptFn_t)(void *, char *);
    uint8_t *chatMgr = (uint8_t *)st.buf(0, 0xb0);
    st.fill(chatMgr, 0xb0);
    char *outBuf = (char *)st.buf(1, 64);
    st.fill(outBuf, 64);
    outBuf[63] = 0;

    uint8_t *fx = (uint8_t *)st.buf(2, 0x700);   // session / transport / slots / names
    memset(fx, 0, 0x700);
    uint8_t *session   = fx;
    uint8_t *transport = fx + 0x100;
    uint8_t *slots     = fx + 0x300;              // 4 entries, stride 0x20
    char   *names      = (char *)(fx + 0x600);
    *(uint32_t *)(session + 0x00) = (uint32_t)(uintptr_t)transport;
    *(uint32_t *)(transport + 0x0c) = (uint32_t)(uintptr_t)slots;
    *(int32_t *)(transport + 0x14) = 4;           // probe count for 0x0041c9d2
    for (int i = 0; i < 4; ++i) {
        *(uint32_t *)(slots + i * 0x20 + 0x00) = 0x1000u + i;    // dpid != 0
        *(int32_t *)(slots + i * 0x20 + 0x18) = i;               // player number
        names[i * 8] = (char)('A' + i);
        names[i * 8 + 1] = 0;
        *(uint32_t *)(slots + i * 0x20 + 0x04) = (uint32_t)(uintptr_t)(names + i * 8);
    }

    // Test modes 0..8 (0=friendly, 1=enemy, 2=all, 3..6=players 1..4, >=7=ERROR);
    // gs = 1 arms the net-session path of modes 3..6 (LAB_0040462a).
    uint32_t gs = st.range(0, 1);
    uint32_t mode;
    if (gs == 0) {
        *(volatile uint32_t *)0x00574644u = 0u;                  // the old NULL arm
        mode = st.range(0, 8);
    } else {
        *(volatile uint32_t *)0x00574644u = (uint32_t)(uintptr_t)session;
        InitializeCriticalSection((CRITICAL_SECTION *)(transport + 0x34));
        mode = st.range(3, 6);
    }
    *(uint32_t *)(chatMgr + 0xa8) = mode;

    st.ret(st.call<PromptFn_t>(chatMgr, outBuf));
    memset(transport + 0x34, 0, 0x18);   // kernel-owned CS internals, both sides equal
}

// 0x00405200: CMultiLineTextEdit_Clear
// thiscall ECX = self, bare RET 0. Zeroes lines[i][0] for i < [self+0x0c] (the loop
// reloads the count every iteration at 0x00405216 MOV ESI,[ECX+0x0c] - covered by
// random nLineCount), then nCaretCol/nCaretLine/nLastSpaceCol = 0,
// nCursorX = rcDirty.left (0x0040521d/2c), nCursorY = rcDirty.top (0x00405229/2f).
// Struct CMultiLineTextEdit comes from ../game/mpsetup.h (I63 chunk 1).
RE_SELFTEST(0x00405200, "CMultiLineTextEdit_Clear", 300)
{
    typedef void (__attribute__((thiscall)) *ClearFn_t)(CMultiLineTextEdit *);

    CMultiLineTextEdit *self = (CMultiLineTextEdit *) st.buf(0, sizeof(CMultiLineTextEdit));
    st.fill(self, sizeof(CMultiLineTextEdit));
    self->nLineCount = (int32_t) st.range(0, 8);

    char **lines = (char **) st.buf(1, 8 * sizeof(char *));
    char *linePool = (char *) st.buf(2, 8 * 64);
    st.fill(linePool, 8 * 64);
    for (int i = 0; i < 8; ++i)
        lines[i] = linePool + i * 64;
    self->ppszLines = lines;

    st.call<ClearFn_t>(self);
}

// ---- I63 chunk 3 (P114d) ----

// Mirror of the file-local CNetRateTimer in net_chat.cpp (0x00405980 / 0x004059f0).
struct CNetRateTimerSt {
    uint32_t nextTime;    // +0x00
    uint32_t counter;     // +0x04
    uint32_t *pRateEntry; // +0x08
};
static_assert(sizeof(CNetRateTimerSt) == 0x0c, "sizeof(CNetRateTimerSt)");
static_assert(offsetof(CNetRateTimerSt, pRateEntry) == 0x08, "CNetRateTimerSt::pRateEntry");

// 0x004058e0: CSingleLineTextEdit_SetFont - thiscall(int fontId), RET 4, stores the
// dword at +0x04 and nothing else (mpsetup.cpp:1195, 0x004058e4).
RE_SELFTEST(0x004058e0, "CSingleLineTextEdit_SetFont", 300)
{
    typedef void (__attribute__((thiscall)) *SetFontFn_t)(CSingleLineTextEdit *, int32_t);

    CSingleLineTextEdit *edit = (CSingleLineTextEdit *) st.buf(0, sizeof(CSingleLineTextEdit));
    st.fill(edit, sizeof(CSingleLineTextEdit));
    int32_t fontId = (int32_t) st.rand();          // any 32-bit value, no range check
    st.call<SetFontFn_t>(edit, fontId);
}

// 0x00405950: SWeaponImpactParams_ClearOffset8 - 10-byte stub, thiscall, bare RET:
// MOV EAX,ECX (00405950) / MOV DWORD [EAX + 0x8],0 (00405952) / RET (00405959) -
// asm.py dump THIS session. Buffer kept at +0x08 zeroed only; the rest of the random
// 0x40 bytes must survive untouched.
// M145-2 (review row t3_s0318): the typedef used to return void, so st.call threw EAX
// away and the 00405950 `MOV EAX,ECX` (EAX = thisPtr) was never compared. The return
// type is now void * and the value is recorded: st.buf(0) sits at the same address on
// both sides (selftest.h:72), so st.ret(r) verifies EAX == thisPtr exactly.
RE_SELFTEST(0x00405950, "SWeaponImpactParams_ClearOffset8", 300)
{
    typedef void *(__attribute__((thiscall)) *Clear8Fn_t)(void *);

    uint8_t *obj = (uint8_t *) st.buf(0, 0x40);    // 0x40 (not 0x10): a store past +0x08
    st.fill(obj, 0x40);                           // would fault on the guard page and
    void *r = st.call<Clear8Fn_t>(obj);           // both sides would "agree"
    st.ret(r);                                    // EAX at 00405959 = thisPtr
    st.ret(r == (void *)obj);                     // the same fact as an explicit oracle
}

// 0x004059f0: CNetRateTimer_ResetWithJitter - thiscall(uint32_t currentTime), RET 4.
// Arms (asm 0x004059f0..0x00405a27, seen via the dump of 0x00405980's neighbour THIS
// session): pRateEntry == NULL -> counter = 0 / nextTime = arg (0x004059fe/0x00405a05);
// else Crt_Rand (0x00405a0b), DIV dword [entry] at 0x00405a15 (interval 0 faults #DE
// there, before any store) and nextTime = arg - remainder. The old note here claimed
// Crt_Rand hangs the selftest process; the Q51 re-test (Crt_Rand deterministic since
// f44a2659) armed it, and the arm caught a store-order bug in net_chat.cpp.
RE_SELFTEST(0x004059f0, "CNetRateTimer_ResetWithJitter", 300)
{
    typedef void (__attribute__((thiscall)) *ResetFn_t)(CNetRateTimerSt *, uint32_t);

    CNetRateTimerSt *timer = (CNetRateTimerSt *) st.buf(0, sizeof(CNetRateTimerSt));
    st.fill(timer, sizeof(CNetRateTimerSt));
    uint32_t arm = st.range(0, 4);
    if (arm == 0) {
        timer->pRateEntry = NULL;                     // 0x004059f6 TEST -> JZ taken
    } else {
        uint32_t idx = st.range(0, 2);
        uint32_t interval = arm == 1 ? 1u : arm == 2 ? 5u : arm == 3 ? 0x10000u : 0u;
        uintptr_t entry = (uintptr_t) (0x00541340u + idx * 0x14u);
        timer->pRateEntry = (uint32_t *) entry;
        *(volatile uint32_t *) entry = interval;      // .data table, same write per side
    }
    st.call<ResetFn_t>(timer, st.rand());
}

// 0x00405a70: NetObserverCamera_SetSlotActive - fastcall ECX = slot, EDX = active,
// bare RET. Writes [slot*4+0x00573c30] = active (no bounds check) and, iff active != 0,
// zeroes the dword pair at [slot*8+0x00573c40] / +4. Both globals live in .data, which
// the runner resets per side and compares as a whole (selftest.h:13).
RE_SELFTEST(0x00405a70, "NetObserverCamera_SetSlotActive", 300)
{
    typedef void (__attribute__((fastcall)) *SetActiveFn_t)(int32_t, int32_t);

    int32_t slot = (int32_t) st.range(0, 3);
    int32_t active = (int32_t) st.range(0, 2);     // 0 skips the X/Y clear, 1/2 do not
    st.call<SetActiveFn_t>(slot, active);
}

// ---- I63 chunk 4 (P114e) ----

// Mirror of the file-local CNetSessionDesc in net_chat.cpp (0x00405b50 / 0x00405b70).
struct CNetSessionDescSt {
    uint32_t dwSize;              // +0x00
    uint32_t dwFlags;             // +0x04
    GUID guidInstance;            // +0x08
    GUID guidApplication;         // +0x18
    uint32_t dwMaxPlayers;        // +0x28
    uint32_t dwCurrentPlayers;    // +0x2c
    char *lpszSessionNameA;       // +0x30
    char *lpszPasswordA;          // +0x34
    uint32_t dwReserved1;         // +0x38
    uint32_t dwReserved2;         // +0x3c
    uint32_t dwUser1;             // +0x40
    uint32_t dwUser2;             // +0x44
    uint32_t dwUser3;             // +0x48
    uint32_t dwUser4;             // +0x4c
    uint32_t dwReserved;          // +0x50
};
static_assert(sizeof(CNetSessionDescSt) == 0x54, "sizeof(CNetSessionDescSt)");
static_assert(offsetof(CNetSessionDescSt, dwReserved) == 0x50, "CNetSessionDescSt::dwReserved");

// 0x00405b50: CNetSessionDesc_Init - thiscall ECX = this, RET 0 (no stack args).
// Zeroes 0x14 dwords (0x50 bytes), +0x50 = 0, dwSize = 0x50, returns this. Whole random
// 0x54-byte buffer must come back zeroed except dwSize == 0x50.
RE_SELFTEST(0x00405b50, "CNetSessionDesc_Init", 300)
{
    typedef CNetSessionDescSt *(__attribute__((thiscall)) *InitFn_t)(CNetSessionDescSt *);

    CNetSessionDescSt *desc = (CNetSessionDescSt *) st.buf(0, sizeof(CNetSessionDescSt));
    st.fill(desc, sizeof(CNetSessionDescSt));
    st.ret(st.call<InitFn_t>(desc));
}

// ---- T20 (session 381): the 4 remaining net_ candidates ----

// 0x004053e0: CSingleLineTextEdit_KillFocus - thiscall ECX = self, bare RET
// (5e c3 at 0x00405409/0x0040540a, asm read THIS session): iff global
// g_pTextInputBuffer_5b9cd4 [0x005b9cd4] != 0 (MOV ECX,[0x5b9cd4] 0x004053e3,
// TEST/JZ 0x00405409): CALL 0x004e4300 at 0x004053f1 SetCharCallback(buf, [self+0x34])
// (Ghidra: MOV [ECX+0x10], stack arg) and CALL 0x004e4310 at 0x00405400
// SetKeyCallback(buf, [self+0x38]) (MOV [ECX+0x14], stack arg); the two arg values
// are only STORED, never dereferenced, so random self+0x34/38 dwords are safe.
// MOV byte [self+0x20],0 (bHasFocus) at 0x00405405, INSIDE the guard. The callees
// run as original code on both sides (selftest mode installs no hooks).
RE_SELFTEST(0x004053e0, "CSingleLineTextEdit_KillFocus", 300)
{
    typedef void (__attribute__((thiscall)) *KillFocusFn_t)(void *);

    uint8_t *self = (uint8_t *) st.buf(0, 0x40);   // last read +0x38, last write +0x20
    st.fill(self, 0x40);
    uint8_t *inputBuf = (uint8_t *) st.buf(1, 0x40);
    st.fill(inputBuf, 0x40);
    if (st.range(0, 3))                            // 3/4 cases pass the guard
        g_pMouseState_5b9cd4 = inputBuf;  // 0x004053e3 loads it twice
    else
        g_pMouseState_5b9cd4 = NULL;      // JZ 0x00405409: no writes at all
    st.call<KillFocusFn_t>(self);
    // buf+0x10/+0x14 and self are st.buf() slots: compared by the runner
}

// ---- M136ab c2 (session 567): the blind RE_REPLACE functions of net_chat.cpp ----

// 0x00405980: CNetRateTimer_InitWithJitter - thiscall ECX = timer, RET 8
// (c2 08 00 at 0x004059a6/0x004059c5; asm read THIS session 0x00405980..0x004059c5):
// entry = 0x00541340 + idx*0x14 (MOV EAX,[E+4]; LEA EAX,[EAX+EAX*4]; LEA EAX,[EAX*4+
// 0x541340] at 0x00405987..8a) and it is stored to [self+8] BEFORE the NULL test
// (TEST 0x00405991 / MOV 0x00405993 / JNZ 0x00405996). That LEA address is never 0 for
// any int idx, so the always-taken arm is the one at 0x004059a9: CALL 0x005283a0
// (Crt_Rand), re-read [self+8], XOR EDX / DIV dword [entry] (0x004059b1..b3 = UNSIGNED
// rand % interval; an interval of 0 faults #DE THERE, on both sides), counter = 0 and
// nextTime = arg2 - remainder (0x004059b5..c2, SUB wraps). net_chat.cpp:983 claimed
// Crt_Rand hangs the selftest process; the Q51 re-test says that ceiling is stale
// (f44a2659 made Crt_Rand deterministic), so this test arms it.
RE_SELFTEST(0x00405980, "CNetRateTimer_InitWithJitter", 300)
{
    typedef void (__attribute__((thiscall)) *InitJitterFn_t)(CNetRateTimerSt *, int32_t, uint32_t);

    CNetRateTimerSt *timer = (CNetRateTimerSt *) st.buf(0, sizeof(CNetRateTimerSt));
    st.fill(timer, sizeof(CNetRateTimerSt));       // incl. pRateEntry: overwritten
    int32_t idx = (int32_t) st.range(0, 2);
    uint32_t sel = st.range(0, 3);
    uint32_t interval = sel == 0 ? 1u : sel == 1 ? 5u : sel == 2 ? 0x10000u : 0u;
    // the rate-config table the entry points into is .data; both sides write the same
    // value, so the wholesale .data compare still holds
    *(volatile uint32_t *) (uintptr_t) (0x00541340u + (uint32_t) idx * 0x14u) = interval;
    st.call<InitJitterFn_t>(timer, idx, st.rand());
}

// 0x00404960: CNetPlayerTable_ResolveLocalPlayerSlot - thiscall ECX = player table
// (transport + 4), bare RET (c3 at 0x004049e0; asm read THIS session
// 0x00404960..0x004049e8). Early exit iff [self+0x2c] >= 0 (TEST/JGE 0x00404968..6a) or
// [self+0x28] (dpid) == 0 (0x0040496f..71): nothing else runs, the stored slot is
// returned. Else PUSH [self+0x30] / CALL [0x0060058c] (0x00404973..77, the CS lock-in
// import per the rebuilt body), scan entries [self+0x08] stride 0x20 while i <
// [self+0x10] for the entry dword == dpid (0x00404986..96; a MATCH exits via JZ
// 0x0040498e -> 0x004049e1 without INC, no match ends OR ESI,-1 at 0x0040499f after
// the second import call [0x00600618] at 0x00404999; the match path calls it at
// 0x004049e2). The slot is stored to [self+0x2c] BEFORE the JL test (0x004049a2..a7)
// and iff slot >= 0 the mask dword g_PeerSlotClearMask_5423b8[slot] is load-AND-stored
// into [0x005745b4], [0x005745b8] and [0x005745bc] (0x004049a9..d4).
RE_SELFTEST(0x00404960, "CNetPlayerTable_ResolveLocalPlayerSlot", 400)
{
    typedef int32_t (__attribute__((thiscall)) *ResolveFn_t)(uint8_t *);

    uint8_t *table = (uint8_t *) st.buf(0, 0x60);  // +0x30..0x47 = the CRITICAL_SECTION
    memset(table, 0, 0x60);
    uint8_t *entries = (uint8_t *) st.buf(1, 4 * 0x20);
    memset(entries, 0, 4 * 0x20);
    for (int i = 0; i < 4; ++i)
        *(uint32_t *)(entries + i * 0x20) = (uint32_t) (10 + i);   // entry dword at +0x00

    *(uint32_t *)(table + 0x08) = (uint32_t) (uintptr_t) entries;  // pSlots
    for (int s = 0; s < 4; ++s)                                    // mask table (.data)
        *(volatile uint32_t *) (uintptr_t) (0x005423b8u + (uint32_t) s * 4u) = st.rand();
    *(volatile uint32_t *) 0x005745b4u = st.rand();                // the three AND-targets
    *(volatile uint32_t *) 0x005745b8u = st.rand();
    *(volatile uint32_t *) 0x005745bcu = st.rand();

    // M145-1 (session 585): the scan arms are ARMED now. The session-567 note here said
    // the CRITICAL_SECTION at +0x30 is "not usable from a selftest body" - that only
    // held for the two states it tried: zeroed, every case faults ALIKE inside kernel32
    // (0x76ed8f56), and a hand-written LockCount = -1 (NULL DebugInfo) hangs the child.
    // A real InitializeCriticalSection in the body is the Q87/M143s fix of the msound
    // pump (st_msound.cpp:1091, memset of the CS cells at :1281): the function's
    // CALL [0x0060058c]/[0x00600618] (0x00404977/99/e2) then takes the uncontended fast
    // path on the same thread - no kernel wait - and the kernel-written CS cells are
    // wiped after the call so the st.buf compare stays side-independent.
    InitializeCriticalSection((CRITICAL_SECTION *)(table + 0x30));

    // Arms: c 0/1 = the early exits (JGE 0x0040496a on the [self+0x2c] cache, JZ
    // 0x00404971 on the dpid [self+0x28]); c 2 = scan MATCH (0x0040498c CMP dpid vs
    // [EAX] -> JZ 0x004049e1: Leave, store the slot index, mask ANDs); c 3 = scan MISS
    // (loop ends at CMP ESI,ECX 0x00404994, OR ESI,-1 at 0x0040499f); c 4 = count <= 0:
    // the scan loop is skipped whole (JLE 0x00404984), Leave, -1.
    uint32_t c = st.range(0, 4);
    int32_t slotCache, dpid, nMax;
    if (c == 0)      { slotCache = (int32_t) (st.rand() & 0x7fffffff); dpid = 12; nMax = 4; }
    else if (c == 1) { slotCache = -1; dpid = 0;  nMax = 4; }                               // dpid == 0
    else if (c == 2) { slotCache = -1; dpid = (int32_t) (10 + st.range(0, 3)); nMax = 4; }  // entries 10..13
    else if (c == 3) { slotCache = -1; dpid = 99; nMax = 4; }                               // no entry matches
    else             { slotCache = -1; dpid = 12; nMax = 0; }                               // loop skipped
    *(int32_t *)(table + 0x10) = nMax;
    *(int32_t *)(table + 0x28) = dpid;
    *(int32_t *)(table + 0x2c) = slotCache;

    st.ret(st.call<ResolveFn_t>(table));
    memset(table + 0x30, 0, 0x18);   // kernel-owned CS internals, both sides equal
    // The scan arms store the index/-1 to [self+0x2c] at 0x004049a4 BEFORE the
    // JL 0x004049a7, and iff >= 0 load-AND-store the pinned mask dword
    // [ESI*4+0x005423b8] into 0x005745b4/b8/bc (0x004049a9..d4). .data and the table
    // are compared by the runner, so the hit arm only passes when the rebuilt body
    // reproduces the store, the -1 and the three ANDs exactly.
}

// 0x00405b70: CNetSessionDesc_CopyCtor - thiscall ECX = this, arg1 = other, RET 4
// (c2 04 00 at 0x00405c2f/0x00405c42; asm read THIS session 0x00405b70..0x00405c42):
// REP MOVSD 0x14 dwords (0x00405b7a/85) = 0x50 bytes, [self+0x30] = 0 (0x00405b87), then
// for +0x30 and +0x34 the same string block: if other->str != NULL (0x00405b8d/8f) and
// strlen != 0 (SCASB 0x00405b93..9d) -> CRT_malloc(len+1) (0x00405ba1), the result is
// stored to self UNCONDITIONALLY (0x00405bad MOV [EBX+0x30],EDX before the JZ 0x00405bb0
// that skips the copy), else LAB_00405bd3 stores 0 again. Tail: MOV [EBX+0x50],0
// (0x00405c24/0x00405c37), MOV EAX,EBX. The old "NOT TESTABLE: CRT_malloc needs the
// game/CRT heap" note (net_chat.cpp:1069) is stale: st_sprite.cpp uses crt_malloc this
// same session. The two dup pointers hold heap addresses that differ per side, so they
// are snapshotted (string bytes) and zeroed before the buffer compare.
RE_SELFTEST(0x00405b70, "CNetSessionDesc_CopyCtor", 300)
{
    typedef CNetSessionDescSt *(__attribute__((thiscall)) *CopyFn_t)(CNetSessionDescSt *, const CNetSessionDescSt *);

    CNetSessionDescSt *self = (CNetSessionDescSt *) st.buf(0, 0x60);
    CNetSessionDescSt *other = (CNetSessionDescSt *) st.buf(1, 0x60);
    st.fill(other, 0x60);
    other->dwSize = 0x50;
    char *nameBuf = (char *) st.buf(2, 8);
    char *passBuf = (char *) st.buf(3, 8);
    nameBuf[0] = 'a'; nameBuf[1] = 'b'; nameBuf[2] = 'c'; nameBuf[3] = 0;
    passBuf[0] = 'p'; passBuf[1] = 'q'; passBuf[2] = 0;

    uint32_t c = st.range(0, 2);
    other->lpszSessionNameA = c == 0 ? nameBuf : c == 1 ? NULL : passBuf;  // "" arm
    other->lpszPasswordA    = c == 0 ? passBuf : c == 1 ? nameBuf : NULL;
    // st.buf slots come back zeroed; set the cells OUTSIDE the copy window and the
    // tail dword so a 0x54-byte copy or a missing +0x50 store would show
    self->dwReserved = 0xdeadbeef;          // +0x50: the tail store must clear it
    *(uint32_t *)((uint8_t *)self + 0x54) = 0x12345678u;   // past the 0x50-byte copy

    self = st.call<CopyFn_t>(self, other);
    st.ret(self);                            // EAX = this (same st.buf address both sides)
    st.ignore(0x0056f920u, 0x400);           // CRT stdio handles the game heap touches
    for (int k = 0; k < 2; ++k) {
        char snap[16];
        for (int i = 0; i < 16; ++i) snap[i] = (char) 0xaa;
        const char *p = k == 0 ? self->lpszSessionNameA : self->lpszPasswordA;
        if (p) {                             // heap address: differs per side
            for (int i = 0; i < 8; ++i) { snap[i] = p[i]; if (!snap[i]) break; }
            crt_free((void *) p);            // the dup this body's side allocated
        }
        st.ret(snap);                        // the STRING contents must match
        if (k == 0) self->lpszSessionNameA = NULL; else self->lpszPasswordA = NULL;
    }
}

// 0x00404b90: CMultiLineTextEdit_Ctor - thiscall ECX = this, (int fontId, const RECT *),
// RET 8, returns this (asm read THIS session 0x00404b90..0x00404c9f). +0x04 = fontId
// (0x00404b99) but only its LOW BYTE goes to SelectAndLoadFont (MOV CL,[ESI+4] /
// PUSH ECX at 0x00404b9c..a5, ECX = [0x005b7e50]); vtable 0x0053b058 at +0x00
// (0x00404b9f); RECT dwords at +0x28 (0x00404bb8..cd); +0x08 = max(1,(right-left) SAR 1)
// (store-then-JGE at 0x00404bde..e6); +0x0c = max(1, (bottom-top) IDIV (int8)[[mgr+8]+
// 0x21d]) with the divisor read AFTER SelectAndLoadFont repointed mgr+0x08 to the
// selected record (0x00404bf5..fa); lineCount*4 -> Mem_Alloc 0x00523420 at +0x24
// (0x00404c0e..1a); lineCount times Mem_Alloc(nMaxCharsPerLine) (0x00404c29..41, note:
// the per-line size is nMaxCharsPerLine, NOT *4); byte 0 stored per line (0x00404c54);
// +0x10/14/18 = 0, +0x1c/+0x20 = rect left/top (0x00404c64..7c); iff [0x005b9cd4] != 0
// the two getters 0x004e4320/0x004e4330 (ECX re-read at 0x00404c91) -> +0x38/+0x3c.
// IDIV divisor 0 faults #DE at 0x00404c02 (before any allocation) on both sides.
RE_SELFTEST(0x00404b90, "CMultiLineTextEdit_Ctor", 200)
{
    typedef CMultiLineTextEdit *(__attribute__((thiscall)) *MlteCtor_t)(CMultiLineTextEdit *, int32_t, const RECT *);

    CMultiLineTextEdit *self = (CMultiLineTextEdit *) st.buf(0, sizeof(CMultiLineTextEdit) + 0x20);
    memset(self, 0, sizeof(CMultiLineTextEdit) + 0x20);

    // font manager: 24 records with loaded-flag 1 (cached arm 0x004ffb06), metrics
    // pointer at record+0x10, count WORD at +0x24, byte fields +0x226..0x22a
    // (same fixture as st_sprite.cpp:965-988; 0x3400 covers record 23's +0x22a)
    uint8_t *mgr = (uint8_t *) st.buf(1, 0x3400);
    memset(mgr, 0, 0x3400);
    uint8_t *metrics = (uint8_t *) st.buf(2, 96 * 0x1c);
    for (int i = 0; i < 96; ++i) {
        uint32_t *m = (uint32_t *)(metrics + i * 0x1c);
        m[0] = 0;
        m[1] = st.range(0, 100); m[2] = st.range(0, 100);
        m[3] = st.range(2, 12);  m[4] = st.range(4, 14);
        m[5] = 0; m[6] = (uint32_t)(int32_t) ((int32_t)st.range(0, 6) - 2);
    }
    int16_t glyphCount = (int16_t) st.range(1, 96);
    uint32_t hs = st.range(0, 3);
    int8_t lineH = hs == 0 ? 8 : hs == 1 ? 1 : hs == 2 ? (int8_t) -6 : (int8_t) 0;
    for (int i = 0; i < 24; ++i) {
        uint8_t *r = mgr + i * 0x220;
        r[0x0c] = 1;
        *(uint32_t *)(r + 0x10) = (uint32_t)(uintptr_t) metrics;
        *(int16_t *)(r + 0x24) = glyphCount;
        r[0x226] = 32; r[0x227] = 1; r[0x228] = 4;
        r[0x229] = (uint8_t) lineH; r[0x22a] = 0;
    }
    *(uint32_t *)(mgr + 0x08) = (uint32_t)(uintptr_t)(mgr + 0x0c);
    *(volatile uint32_t *) 0x005b7e50u = (uint32_t)(uintptr_t) mgr;
    *(volatile uint8_t *) 0x005ba2dcu = 5;              // SelectAndLoadFont remap skip

    RECT *rcs = (RECT *) st.buf(3, 4 * sizeof(RECT));
    for (int i = 0; i < 4; ++i) {
        rcs[i].left   = (int32_t) st.range(0, 40);
        rcs[i].top    = (int32_t) st.range(0, 40);
        rcs[i].right  = rcs[i].left   + (int32_t) ((int32_t)st.range(0, 70) - 10);
        rcs[i].bottom = rcs[i].top    + (int32_t) ((int32_t)st.range(0, 80) - 20);
    }
    const RECT *rc = &rcs[st.range(0, 3)];

    uint8_t *inBuf = (uint8_t *) st.buf(4, 0x40);
    st.fill(inBuf, 0x40);
    g_pMouseState_5b9cd4 = st.range(0, 3) == 0 ? NULL : inBuf;   // 0x00404c87 JZ arm

    self = st.call<MlteCtor_t>(self, (int32_t) st.range(0, 23), rc);
    st.ret(self);                                   // EAX = this (same address both sides)
    st.ignore(0x0056f920u, 0x400);                  // the Mem_Alloc blocks below
    // ppszLines and the line buffers are heap addresses: they differ per side, so the
    // body snapshots what the Ctor wrote through them (the NUL of every line), frees the
    // blocks it owns and clears the field before the buffer compare.
    int n = self->nLineCount;
    if (n > 60) n = 60;
    char snap[64];
    for (int i = 0; i < 64; ++i) snap[i] = (char) 0xaa;
    for (int i = 0; i < n; ++i) snap[i] = self->ppszLines[i][0];
    st.ret(snap);
    for (int i = 0; i < n; ++i) crt_free(self->ppszLines[i]);
    crt_free(self->ppszLines);
    self->ppszLines = NULL;
}

// 0x00404cb0: CMultiLineTextEdit_Dtor - thiscall ECX = this, bare RET (c3 0x00404d0a;
// asm read THIS session 0x00404cb0..0x00404d0a). Vtable 0x0053b058 re-stored at +0x00
// (0x00404cb9) BEFORE anything else; iff nLineCount > 0 (TEST/JLE 0x00404cbf) the loop
// frees ppszLines[i] through Mem_Free 0x00523220 (0x00404cc3..d8, count re-read each
// iteration at 0x00404cd2); then Mem_Free(ppszLines) ITSELF, unconditionally and OUTSIDE
// the count guard (0x00404cda..de - a NULL array with count > 0 faults on the array
// read); iff [0x005b9cd4] != 0 (0x00404ce3..ee): SetCharCallback(buf, +0x38) then
// SetKeyCallback(buf, +0x3c) with ECX RE-READ at 0x00404cfd. The self buffer is not
// freed (callers 0x00510a22/0x00510e1a do that per the note in net_chat.cpp:295).
RE_SELFTEST(0x00404cb0, "CMultiLineTextEdit_Dtor", 200)
{
    typedef void (__attribute__((thiscall)) *MlteDtor_t)(CMultiLineTextEdit *);

    CMultiLineTextEdit *self = (CMultiLineTextEdit *) st.buf(0, sizeof(CMultiLineTextEdit) + 0x20);
    memset(self, 0, sizeof(CMultiLineTextEdit) + 0x20);

    uint32_t c = st.range(0, 3);
    int nLines = c == 0 ? 3 : c == 1 ? 0 : c == 2 ? -2 : 2;   // c==3: NULL array, count 2
    self->nLineCount = nLines;
    if (c != 3) {
        char **arr = (char **) crt_malloc(4 * (size_t) (nLines > 0 ? nLines : 1));
        for (int i = 0; i < nLines; ++i)
            arr[i] = (char *) crt_malloc(8);
        self->ppszLines = arr;
    }

    uint8_t *inBuf = (uint8_t *) st.buf(1, 0x40);
    st.fill(inBuf, 0x40);
    st.fill((uint8_t *)self + 0x38, 8);                       // the two callback fields
    g_pMouseState_5b9cd4 = st.range(0, 3) == 0 ? NULL : inBuf;

    st.call<MlteDtor_t>(self);
    st.ignore(0x0056f920u, 0x400);       // heap blocks freed by the function itself
    self->ppszLines = NULL;              // heap address: differs per side
}

// 0x00404d10: CMultiLineTextEdit_SetFocus - thiscall ECX = this, bare RET (asm read THIS
// session 0x00404d10..0x00404d6a). [0x005b9cd4] == 0 -> return (0x00404d1b). Else:
// GetCharCallback (0x004e4320) CMP against this (0x00404d22/24): EQUAL skips the store,
// NOT equal re-reads [0x005b9cd4] and calls the getter a SECOND time, storing the old
// callback at +0x38 (0x00404d26..31). Same shape for the key listener at +0x3c
// (0x00404d34..4e). Then SetCharCallback(buf, this) and SetKeyCallback(buf, this), ECX
// re-read before every one of the four calls (0x00404d51..64).
RE_SELFTEST(0x00404d10, "CMultiLineTextEdit_SetFocus", 200)
{
    typedef void (__attribute__((thiscall)) *MlteSetFocus_t)(CMultiLineTextEdit *);

    CMultiLineTextEdit *self = (CMultiLineTextEdit *) st.buf(0, sizeof(CMultiLineTextEdit) + 0x20);
    memset(self, 0, sizeof(CMultiLineTextEdit) + 0x20);
    st.fill((uint8_t *)self + 0x38, 8);

    uint8_t *inBuf = (uint8_t *) st.buf(1, 0x40);
    memset(inBuf, 0, 0x40);
    uint32_t c = st.range(0, 3);
    // current callbacks live at buf+0x10 / +0x14 (0x004e4320 = MOV EAX,[ECX+0x10] RET,
    // 0x004e4330 = MOV EAX,[ECX+0x14] RET, per the net_chat.cpp:226-229 RE_FUNC notes)
    *(void **)(inBuf + 0x10) = c == 1 || c == 2 ? (void *) self : (void *) (uintptr_t) 0x1234567u;
    *(void **)(inBuf + 0x14) = c == 1 || c == 3 ? (void *) self : (void *) (uintptr_t) 0x89abcdefu;
    g_pMouseState_5b9cd4 = c == 0 ? NULL : inBuf;              // 0x00404d1b JZ arm

    st.call<MlteSetFocus_t>(self);
    // self (+0x38/+0x3c) and inBuf (+0x10/+0x14) are st.buf slots, compared by the runner
}

// ---- helpers for the single-line edit control (0x00405240..0x004054eb) ----

// 24-record font-manager fixture, same shape the font batch uses (st_font.cpp:902-911,
// st_sprite.cpp:957-988): records at mgr + i*0x220, loaded-flag byte +0x0c = 1 (keeps
// SelectAndLoadFont 0x004ff140 on its cached arm 0x004ffb06), metrics pointer at +0x10,
// glyph count WORD at +0x24, the int16 at record+0x1c (= what the edit control reads as
// MOVSX word [[mgr+8]+0x10] at 0x00405577/0x004055c5), and the byte fields at
// +0x226..0x22a = rec+0x21a..0x21e (first char, h-tracking, space width, LINE HEIGHT,
// v-tracking) with rec = record base + 0x0c. mgr needs 0x3400 bytes (record 23's byte
// fields reach +0x33EA). Also pins the two globals the draws read: g_pFontManager
// [0x005b7e50] = mgr and g_GameMode_5ba2dc = 5 (SelectAndLoadFont id-remap skip).
static void FillFontMgr24(re_st_ctx &st, uint8_t *mgr, uint8_t *metrics, int lineH, int glyphCount, int glyphW)
{
    memset(mgr, 0, 0x3400);
    for (int i = 0; i < 96; ++i) {
        uint32_t *m = (uint32_t *)(metrics + i * 0x1c);
        m[0] = 0;
        m[1] = st.range(0, 100); m[2] = st.range(0, 100);
        m[3] = st.range(2, 12);  m[4] = st.range(4, 14);
        m[5] = 0; m[6] = (uint32_t)(int32_t) ((int32_t)st.range(0, 6) - 2);
    }
    for (int i = 0; i < 24; ++i) {
        uint8_t *r = mgr + i * 0x220;
        r[0x0c] = 1;
        *(uint32_t *)(r + 0x10) = (uint32_t)(uintptr_t) metrics;
        *(int16_t *)(r + 0x1c) = (int16_t) glyphW;
        *(int16_t *)(r + 0x24) = (int16_t) glyphCount;
        r[0x226] = 32; r[0x227] = 1; r[0x228] = 4;
        r[0x229] = (uint8_t)(int8_t) lineH; r[0x22a] = 0;
    }
    *(uint32_t *)(mgr + 0x08) = (uint32_t)(uintptr_t)(mgr + 0x0c);
    *(volatile uint32_t *) 0x005b7e50u = (uint32_t)(uintptr_t) mgr;
    *(volatile uint8_t *) 0x005ba2dcu = 5;
}

// Surface mock for CFontManager_DrawTextLine 0x004ffc10 (COM vtable, stdcall with this
// pushed, callee-clean): only slots +0x58 GetSurfaceDesc (writes the 0x6c desc's height
// +0x08 / width +0x0c, the bounds the draws check at 0x004ffe72..0x004ffe8b) and +0x1c
// BltFast (6 pushes incl. this -> RET 0x18) are reached, with g_bSoftwareBlit_5b7fe4
// pinned 0 (same mock pair as st_font.cpp:928-953, whose argument shapes are asm-checked
// in that session).
int32_t __attribute__((stdcall)) MockSfc_GetDesc(void *self, void *desc)
{
    (void)self;
    *(uint32_t *)((uint8_t *)desc + 0x08) = 480;
    *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;
    return 0;
}
int32_t __attribute__((stdcall)) MockSfc_BltFast(void *self, int32_t, int32_t, void *, void *, uint32_t)
{ (void)self; return 0; }

static uint8_t *MakeDrawSfc(re_st_ctx &st, uint8_t *sfc)   // sfc must be >= 8 bytes
{
    void **vt = (void **) st.buf(7, 0x80);
    memset(vt, 0, 0x80);
    vt[0x58 / 4] = (void *) &MockSfc_GetDesc;
    vt[0x1c / 4] = (void *) &MockSfc_BltFast;
    *(void **)sfc = vt;
    *(volatile uint32_t *) 0x005b7fe4u = 0;    // g_bSoftwareBlit -> no CALL 0x00502220
    return sfc;
}

// 0x00405240: CSingleLineTextEdit_Ctor - thiscall ECX = this, (int nFontIdx, const RECT
// *, int nMaxLen, const char *pszLabel), RET 0x10 (c2 10 00 at 0x0040531e; asm read THIS
// session 0x00405240..0x0040531e). +0x04 = nFontIdx (0x00405248), vtable 0x0053b060
// (0x0040524e), SelectAndLoadFont with the LOW BYTE (MOV CL,[ESI+4]/PUSH ECX at
// 0x0040524b..5b); arg4 -> +0x1c pszLabel BEFORE the RECT copy (0x0040526b), RECT's 4
// dwords -> +0x24 (0x0040526e..83); +0x08 = arg3 iff arg3 > 2 (CMP/JLE 0x0040528a..92),
// else max(1, (right - left) SAR 1) reading [self+0x2c]/[self+0x24] (0x00405294..a5);
// Mem_Alloc 0x00523420(+0x08) -> +0x18 pszText with byte [0] = 0 (0x004052ac..bb);
// +0x0c nLength = 0 (0x004052c1) and a SECOND SelectAndLoadFont (0x004052ce);
// +0x10 nCursorX = rcDirty.left, plus GetStringWidth 0x00500550(pszLabel) iff pszLabel
// != 0 (TEST/JZ 0x004052d7..eb, the ADD EAX,[EDI] at 0x004052e7 adds rcDirty.left);
// +0x14 = rcDirty.top (0x004052f3); iff [0x005b9cd4] != 0 the two getters -> +0x34/+0x38
// (0x004052f6..313, ECX re-read at 0x00405308); byte +0x20 bHasFocus = 0 UNCONDITIONALLY
// (0x00405316, unlike the Dtor); EAX = this.
RE_SELFTEST(0x00405240, "CSingleLineTextEdit_Ctor", 200)
{
    typedef CSingleLineTextEdit *(__attribute__((thiscall)) *SlteCtor_t)(
            CSingleLineTextEdit *, int32_t, const RECT *, int32_t, const char *);

    uint8_t *base = (uint8_t *) st.buf(0, 0x400);
    memset(base, 0, 0x400);
    CSingleLineTextEdit *self = (CSingleLineTextEdit *) base;
    uint8_t *mgr = (uint8_t *) st.buf(1, 0x3400);
    uint8_t *metrics = (uint8_t *) st.buf(2, 96 * 0x1c);
    FillFontMgr24(st, mgr, metrics, (int) st.range(8, 14), (int) st.range(1, 96), (int) ((int32_t)st.range(0, 80) - 40));

    RECT *rcs = (RECT *)(base + 0x100);
    for (int i = 0; i < 4; ++i) {
        rcs[i].left   = (int32_t) st.range(0, 40);
        rcs[i].top    = (int32_t) st.range(0, 40);
        rcs[i].right  = rcs[i].left   + (int32_t) ((int32_t)st.range(0, 90) - 10);
    }
    const RECT *rc = &rcs[st.range(0, 3)];

    char *label = (char *)(base + 0x200);
    int len = (int) st.range(0, 12);
    for (int i = 0; i < len; ++i) label[i] = (char) st.range(33, 120);
    label[len] = 0;

    uint8_t *inBuf = base + 0x300;
    st.fill(inBuf, 0x40);
    g_pMouseState_5b9cd4 = st.range(0, 3) == 0 ? NULL : inBuf;   // 0x004052fe JZ arm

    int32_t maxLen = st.range(0, 1) ? (int32_t) st.range(3, 0x20)   // 0x0040528d taken
                                    : (int32_t) ((int32_t)st.range(0, 7) - 5);    // 0x00405294 SAR arm
    self = st.call<SlteCtor_t>(self, (int32_t) st.range(0, 23), rc, maxLen,
                               st.range(0, 2) == 0 ? NULL : label); // 0x004052d9 JZ arm
    st.ret(self);
    st.ignore(0x0056f920u, 0x400);
    char snap[4];
    snap[0] = self->pszText ? self->pszText[0] : (char) 0x7f;   // the NUL the Ctor writes
    st.ret(snap);
    if (self->pszText) crt_free(self->pszText);                 // Mem_Alloc block
    self->pszText = NULL;                                       // heap address per side
}

// 0x00405330: CSingleLineTextEdit_Dtor - thiscall ECX = this, bare RET (c3 0x00405377;
// asm read THIS session 0x00405330..0x00405377): vtable 0x0053b060 at +0x00
// (0x00405333); iff pszText != 0 (TEST/JZ 0x0040533c): Mem_Free 0x00523220 (0x00405341)
// AND store NULL at +0x18 (0x00405349 - the field is cleared, unlike the MLTE Dtor);
// iff [0x005b9cd4] != 0 (0x00405350..58): SetCharCallback(buf, +0x34) 0x0040535e,
// SetKeyCallback(buf, +0x38) with ECX RE-READ at 0x00405367, and bHasFocus = 0 only
// INSIDE that guard (0x00405372).
RE_SELFTEST(0x00405330, "CSingleLineTextEdit_Dtor", 200)
{
    typedef void (__attribute__((thiscall)) *SlteDtor_t)(CSingleLineTextEdit *);

    uint8_t *base = (uint8_t *) st.buf(0, 0x400);
    memset(base, 0, 0x400);
    CSingleLineTextEdit *self = (CSingleLineTextEdit *) base;
    if (st.range(0, 2))                                   // the non-NULL/NULL arms
        self->pszText = (char *) crt_malloc(st.range(4, 0x40));
    st.fill((uint8_t *)self + 0x34, 8);                   // pPrevChar/pPrevKey
    self->bHasFocus = (uint8_t) st.range(0, 255);

    uint8_t *inBuf = base + 0x200;
    st.fill(inBuf, 0x40);
    g_pMouseState_5b9cd4 = st.range(0, 3) == 0 ? NULL : inBuf;

    st.call<SlteDtor_t>(self);
    st.ignore(0x0056f920u, 0x400);
    // pszText is cleared by the function itself inside the guard; the st.buf compare
    // proves it, and bHasFocus must only change when the global was non-NULL
}

// 0x00405380: CSingleLineTextEdit_SetFocus - thiscall ECX = this, bare RET (c3
// 0x004053de; asm read THIS session 0x00405380..0x004053de). Same shape as the MLTE
// SetFocus but with bHasFocus = 1 INSIDE the [0x005b9cd4] guard (c6 46 20 01 at
// 0x004053d9): GetCharCallback vs this (CMP/JZ 0x00405392..94) - equal skips the store,
// else a second Get call stores the old listener at +0x34; same for GetKeyCallback ->
// +0x38 (0x004053a4..be); then SetCharCallback(buf, this) 0x004053c8 and
// SetKeyCallback(buf, this) 0x004053d4, ECX re-read before each of the four calls.
RE_SELFTEST(0x00405380, "CSingleLineTextEdit_SetFocus", 200)
{
    typedef void (__attribute__((thiscall)) *SlteSetFocus_t)(CSingleLineTextEdit *);

    uint8_t *base = (uint8_t *) st.buf(0, 0x400);
    memset(base, 0, 0x400);
    CSingleLineTextEdit *self = (CSingleLineTextEdit *) base;
    st.fill((uint8_t *)self + 0x34, 8);
    self->bHasFocus = (uint8_t) st.range(0, 255);

    uint8_t *inBuf = base + 0x200;
    memset(inBuf, 0, 0x40);
    uint32_t c = st.range(0, 3);
    *(void **)(inBuf + 0x10) = c == 1 || c == 2 ? (void *) self : (void *)(uintptr_t) 0x1234567u;
    *(void **)(inBuf + 0x14) = c == 1 || c == 3 ? (void *) self : (void *)(uintptr_t) 0x89abcdefu;
    g_pMouseState_5b9cd4 = c == 0 ? NULL : inBuf;

    st.call<SlteSetFocus_t>(self);
}

// 0x004054f0: CSingleLineTextEdit_OnChar - thiscall ECX = this, (int ch), RET 4
// (asm read THIS session 0x004054f0..0x004055e9 and the C++ body carries the same
// offsets). Rejects ch < 0x20 / ch > 0x7e as SIGNED (CMP/JL 0x004054f6..fc,
// CMP 0x7e/JG 0x00405502) - both jump to the shared epilogue 0x00405689 without
// writing anything. Then SelectAndLoadFont with byte [+0x04] (0x0040550b..15) BEFORE
// pszText[nLength] = ch and pszText[nLength+1] = 0 (0x0040551a..29: the LENGTH at +0x0c
// is read three times, the pointer at +0x18 twice). The label test (0x0040552e..7f)
// computes labelW+textW (two GetStringWidth calls) against
// (right(+0x2c) - left(+0x24)) - (int16)[[mgr+8]+0x10] with mgr RE-READ at 0x00405574;
// totalW (0x0040558d..b8) then gates at 0x004055d2 (return iff totalW >=
// (right - glyphW) - left, the subtractions in that order), and nLength >= capacity-2
// gates at 0x004055e3 (SUB ECX,2 / CMP / JGE). Only then nLength++ and the cursor
// recompute (the whole label test again at 0x004055ed..). No heap at all: pszText is an
// st.buf block, and the writes stay inside it because nLength <= capacity-1 < 0x20.
RE_SELFTEST(0x004054f0, "CSingleLineTextEdit_OnChar", 300)
{
    typedef void (__attribute__((thiscall)) *SlteOnChar_t)(CSingleLineTextEdit *, int32_t);

    uint8_t *base = (uint8_t *) st.buf(0, 0x600);
    memset(base, 0, 0x600);
    CSingleLineTextEdit *self = (CSingleLineTextEdit *) base;
    uint8_t *mgr = (uint8_t *) st.buf(1, 0x3400);
    uint8_t *metrics = (uint8_t *) st.buf(2, 96 * 0x1c);
    FillFontMgr24(st, mgr, metrics, (int) st.range(8, 14), (int) st.range(1, 96), (int) ((int32_t)st.range(0, 80) - 40));

    char *text = (char *)(base + 0x100);       // pszText: st.buf, never freed
    int tlen = (int) st.range(0, 10);
    for (int i = 0; i < tlen; ++i) text[i] = (char) st.range(33, 120);
    text[tlen] = 0;
    self->pszText = text;
    char *label = (char *)(base + 0x200);
    int llen = (int) st.range(0, 12);
    for (int i = 0; i < llen; ++i) label[i] = (char) st.range(33, 120);
    label[llen] = 0;
    self->pszLabel = st.range(0, 2) == 0 ? NULL : label;      // 0x00405533 JZ arm

    self->nFont = (int32_t) st.range(0, 23);
    self->nBufCapacity = (int32_t) st.range(3, 0x20);
    self->nLength = (int32_t) st.range(0, (uint32_t) (self->nBufCapacity - 1));
    self->rcDirty.left   = (int32_t) ((int32_t)st.range(0, 80) - 20);
    self->rcDirty.top    = (int32_t) st.range(0, 40);
    self->rcDirty.right  = self->rcDirty.left + (int32_t) st.range(10, 300);
    self->rcDirty.bottom = self->rcDirty.top + (int32_t) st.range(10, 60);

    uint32_t cs = st.range(0, 3);              // accepted / below / above / edge chars
    int32_t ch = cs == 0 ? (int32_t) st.range(0x20, 0x7e)
               : cs == 1 ? (int32_t) ((int32_t)st.range(0, 231) - 200)
               : cs == 2 ? (int32_t) st.range(0x7f, 0x3000)
               : (int32_t) (st.range(0, 1) ? 0x20 : 0x7e);
    st.call<SlteOnChar_t>(self, ch);
}

// 0x00405690: CSingleLineTextEdit_OnKeyDown - thiscall ECX = this, (int key), RET 4.
// Dispatch and arms per the asm read THIS session (0x00405690..0x004056ce plus the
// rebuilt body's line-by-line notes, the jump table at 0x0040585c/0x00405874):
// SelectAndLoadFont FIRST for every key (0x00405693..9e); LEA EAX,[key-8] /
// CMP EAX,0x1d / JA -> 0x00405855 return; keys 8 and 0x25 share the handler 0x004056c2
// (iff nLength > 0 DEC + pszText[newLen] = 0 at 0x004056c5..d0); key 9 -> 0x00405744,
// FOUR indirect calls [vtable+0x00] with 0x20 (0x0040574a..62) - the vtable slot holds
// the ORIGINAL 0x004054f0 in this fixture, so both sides run the same code; key 0x0d ->
// 0x00405812: SoundPlayChannel 0x005220f0 with ECX = [0x005b78c8] and the cue from
// ([0x005ba2dc] == 5 ? 0 : 0x9c), then iff [0x005b9cd4] != 0 the two Set*Callback calls
// and bHasFocus = 0 (0x00405851, NOT run when the global is NULL); key 0x24 -> 0x00405769
// (nLength = 0, pszText[0] = 0). The 0x005220f0 fixture below feeds its
// "cue slot empty" exit: [mgr+0x394] points at a channel array whose WORD at
// idx*(7 dwords) is 0xffff, so it returns at 0x0052211d (the array-entry test
// CMP word ptr [EDX+ECX*4],-0x1 / JZ seen in the dump THIS session).
RE_SELFTEST(0x00405690, "CSingleLineTextEdit_OnKeyDown", 300)
{
    typedef void (__attribute__((thiscall)) *SlteOnKeyDown_t)(CSingleLineTextEdit *, int32_t);

    uint8_t *base = (uint8_t *) st.buf(0, 0xC00);
    memset(base, 0, 0xC00);
    CSingleLineTextEdit *self = (CSingleLineTextEdit *) base;
    uint8_t *mgr = (uint8_t *) st.buf(1, 0x3400);
    uint8_t *metrics = (uint8_t *) st.buf(2, 96 * 0x1c);
    FillFontMgr24(st, mgr, metrics, (int) st.range(8, 14), (int) st.range(1, 96), (int) ((int32_t)st.range(0, 80) - 40));

    char *text = (char *)(base + 0x100);
    int tlen = (int) st.range(0, 12);
    for (int i = 0; i < tlen; ++i) text[i] = (char) st.range(33, 120);
    text[tlen] = 0;
    self->pszText = text;
    self->nLength = tlen;
    char *label = (char *)(base + 0x200);
    int llen = (int) st.range(0, 8);
    for (int i = 0; i < llen; ++i) label[i] = (char) st.range(33, 120);
    label[llen] = 0;
    self->pszLabel = st.range(0, 2) == 0 ? NULL : label;
    self->nFont = (int32_t) st.range(0, 23);
    self->nBufCapacity = (int32_t) st.range(4, 0x40);
    self->rcDirty.left   = (int32_t) ((int32_t)st.range(0, 80) - 20);
    self->rcDirty.top    = (int32_t) st.range(0, 40);
    self->rcDirty.right  = self->rcDirty.left + (int32_t) st.range(10, 300);
    self->rcDirty.bottom = self->rcDirty.top + (int32_t) st.range(10, 60);
    self->bHasFocus = (uint8_t) st.range(0, 255);
    st.fill((uint8_t *)self + 0x34, 8);

    void **vtbl = (void **) (base + 0x300);
    vtbl[0] = (void *) 0x004054f0u;            // the ORIGINAL OnChar, both sides
    self->vtable = (decltype(self->vtable)) vtbl;

    uint8_t *inBuf = base + 0x400;
    st.fill(inBuf, 0x40);
    g_pMouseState_5b9cd4 = st.range(0, 3) == 0 ? NULL : inBuf;

    uint8_t *sndMgr = base + 0x500;            // >= 0x398 bytes
    *(uint32_t *)(sndMgr + 0x394) = (uint32_t)(uintptr_t)(base + 0x900);  // channel array
    *(uint16_t *)(base + 0x900) = 0xffff;      // cue slot empty -> return at 0x0052211d
    *(volatile uint32_t *) 0x005b78c8u = (uint32_t)(uintptr_t) sndMgr;    // g_SoundMgr

    uint32_t ks = st.range(0, 6);
    int32_t key = ks == 0 ? 8 : ks == 1 ? 0x25 : ks == 2 ? 9 : ks == 3 ? 0x0d
              : ks == 4 ? 0x24 : (int32_t) st.range(0, 0x300);
    st.call<SlteOnKeyDown_t>(self, key);
    // vtbl and the sound-manager graph live in the SAME st.buf block as self, so their
    // (identical) addresses are compared; the OnChar calls inside the Tab arm touch only
    // mgr/pszText/nLength/nCursorX.
}

// 0x004058a0: CSingleLineTextEdit_SetText - thiscall ECX = this, (const char *str),
// RET 4 (asm read THIS session 0x004058a0..0x004058cf): nLength = 0 (0x004058ab) and
// pszText[0] = 0 (0x004058a8 reads +0x18 BEFORE the store, no NULL check), then one
// indirect CALL [EDX] (EDX = [self+0x00] vtable) per character with MOVSX of the byte
// (0x004058bb..cb) - chars >= 0x80 arrive NEGATIVE at OnChar and are rejected there;
// the loop tests the NEXT byte at 0x004058c5, so it never reads past the terminator.
// No cursor work of its own (OnChar does that).
RE_SELFTEST(0x004058a0, "CSingleLineTextEdit_SetText", 300)
{
    typedef void (__attribute__((thiscall)) *SlteSetText_t)(CSingleLineTextEdit *, const char *);

    uint8_t *base = (uint8_t *) st.buf(0, 0x800);
    memset(base, 0, 0x800);
    CSingleLineTextEdit *self = (CSingleLineTextEdit *) base;
    uint8_t *mgr = (uint8_t *) st.buf(1, 0x3400);
    uint8_t *metrics = (uint8_t *) st.buf(2, 96 * 0x1c);
    FillFontMgr24(st, mgr, metrics, (int) st.range(8, 14), (int) st.range(1, 96), (int) ((int32_t)st.range(0, 80) - 40));

    char *text = (char *)(base + 0x100);
    self->pszText = text;
    self->nLength = (int32_t) st.range(0, 8);
    char *label = (char *)(base + 0x200);
    int llen = (int) st.range(0, 8);
    for (int i = 0; i < llen; ++i) label[i] = (char) st.range(33, 120);
    label[llen] = 0;
    self->pszLabel = st.range(0, 2) == 0 ? NULL : label;
    self->nFont = (int32_t) st.range(0, 23);
    self->nBufCapacity = (int32_t) st.range(4, 0x20);
    self->rcDirty.left   = (int32_t) ((int32_t)st.range(0, 80) - 20);
    self->rcDirty.top    = (int32_t) st.range(0, 40);
    self->rcDirty.right  = self->rcDirty.left + (int32_t) st.range(10, 300);
    self->rcDirty.bottom = self->rcDirty.top + (int32_t) st.range(10, 60);

    void **vtbl = (void **) (base + 0x300);
    vtbl[0] = (void *) 0x004054f0u;            // OnChar through the vtable
    self->vtable = (decltype(self->vtable)) vtbl;

    char *src = (char *)(base + 0x400);
    int n = (int) st.range(0, 10);
    for (int i = 0; i < n; ++i) {
        uint32_t cc = st.range(0, 3);
        src[i] = cc == 0 ? (char) st.range(32, 126)          // accepted
               : cc == 1 ? (char) st.range(0, 31)            // below 0x20
               : cc == 2 ? (char) st.range(0x80, 0xff)       // MOVSX -> negative
                         : (char) st.range(0x7f, 0xff);
    }
    src[n] = 0;
    st.call<SlteSetText_t>(self, src);
}

// 0x00405410: CSingleLineTextEdit_Render - thiscall ECX = this, (void *surface), RET 4.
// ASM read THIS session (the C++ body notes each step with the addresses): SelectAndLoadFont
// with byte [+0x04] first; iff pszLabel != 0 (0x00405426 JZ) a SECOND SelectAndLoadFont
// (0x0040542d) plus GetStringWidth(pszText) 0x00405446 and GetStringWidth(pszLabel)
// 0x00405457, and the fit test at 0x0040545c..77 against
// (right - left) - (int16)[[mgr+8]+0x10]; prefix branch 0x00405483 runs sprintf 0x00528320
// cdecl (caller ADD ESP,0x10 at 0x004054a4) with fmt "%s%s" (0x00541318) into the
// SUB ESP,0x34 frame buffer, then DrawTextLine 0x004ffc10 with that buffer; the else
// branch 0x004054c6 draws pszText alone. Both draw calls pass rcDirty.left(+0x24) /
// rcDirty.top(+0x28) and flags 0, maxw 0. The 52-byte frame buffer bounds the strings:
// label+text are kept <= 20 chars each here.
RE_SELFTEST(0x00405410, "CSingleLineTextEdit_Render", 300)
{
    typedef void (__attribute__((thiscall)) *SlteRender_t)(CSingleLineTextEdit *, void *);

    uint8_t *base = (uint8_t *) st.buf(0, 0x600);
    memset(base, 0, 0x600);
    CSingleLineTextEdit *self = (CSingleLineTextEdit *) base;
    uint8_t *mgr = (uint8_t *) st.buf(1, 0x3400);
    uint8_t *metrics = (uint8_t *) st.buf(2, 96 * 0x1c);
    FillFontMgr24(st, mgr, metrics, (int) st.range(8, 14), (int) st.range(1, 96), (int) ((int32_t)st.range(0, 240) - 40));

    char *text = (char *)(base + 0x100);
    int tlen = (int) st.range(0, 20);
    for (int i = 0; i < tlen; ++i) text[i] = (char) st.range(33, 120);
    text[tlen] = 0;
    self->pszText = text;
    char *label = (char *)(base + 0x200);
    int llen = (int) st.range(0, 20);
    for (int i = 0; i < llen; ++i) label[i] = (char) st.range(33, 120);
    label[llen] = 0;
    self->pszLabel = st.range(0, 2) == 0 ? NULL : label;      // 0x00405426 JZ arm
    self->nFont = (int32_t) st.range(0, 23);
    self->rcDirty.left   = (int32_t) ((int32_t)st.range(0, 420) - 20);
    self->rcDirty.top    = (int32_t) ((int32_t)st.range(0, 320) - 20);
    self->rcDirty.right  = self->rcDirty.left + (int32_t) st.range(0, 400);
    self->rcDirty.bottom = self->rcDirty.top + (int32_t) st.range(10, 40);
    self->nLength = tlen;

    uint8_t *sfc = (uint8_t *) st.buf(3, 8);
    MakeDrawSfc(st, sfc);
    st.call<SlteRender_t>(self, sfc);
    st.ignore(0x0056f920u, 0x400);   // DrawTextLine's flags&0x80 heap copy is not taken
}

// 0x00404de0: CMultiLineTextEdit_OnChar - thiscall ECX = this, (int ch), RET 4.
// Arms as rebuilt in net_chat.cpp:390-461 and re-read from the asm THIS session:
// signed reject of ch outside 0x20..0x7e (0x00404de6..f4); SelectAndLoadFont byte
// [+0x04]; lines[nCaretLine][nCaretCol] = ch, [+1] = 0 (0x00404e0b..28);
// nLastSpaceCol rules (col 0 -> 0 at 0x00404e34, ch/' ' or the PREVIOUS byte ' ' -> col
// at 0x00404e39..4e); GetStringWidth(curLine) vs (right - (int16)[[mgr+8]+0x10] - left)
// (MOVSX at 0x00404e72) with the second wrap trigger nCaretCol > nMaxCharsPerLine-4
// (0x00404e81..8c); the wrap with nLastSpaceCol > 0 heap-copies the tail word
// (Mem_Alloc [+0x08] at 0x00404ea0, freed at 0x00404fcc - the function owns it, so no
// side-dependent pointer survives), advances or scrolls the lines (0x00404eed..36),
// copies the word into the caret line (0x00404f5d..8b) and clears the line iff the word
// equals " " at 0x00541314 (inline strcmp 0x00404f8e..fb6); the nLastSpaceCol <= 0 path
// (0x00404fd7) clears instead. Tail: nCursorX = GetStringWidth(line)+left,
// nCursorY = (int8)[[mgr+8]+0x21d] * nCaretLine + top (0x00405030..68).
RE_SELFTEST(0x00404de0, "CMultiLineTextEdit_OnChar", 300)
{
    typedef void (__attribute__((thiscall)) *MlteOnChar_t)(CMultiLineTextEdit *, int32_t);

    uint8_t *base = (uint8_t *) st.buf(0, 0x1000);
    memset(base, 0, 0x1000);
    CMultiLineTextEdit *self = (CMultiLineTextEdit *) base;
    uint8_t *mgr = (uint8_t *) st.buf(1, 0x3400);
    uint8_t *metrics = (uint8_t *) st.buf(2, 96 * 0x1c);
    FillFontMgr24(st, mgr, metrics, (int) st.range(8, 14), (int) st.range(1, 96), (int) ((int32_t)st.range(0, 240) - 40));

    char *pool = (char *)(base + 0x100);            // 8 lines of 0x40
    char **arr = (char **)(base + 0x600);
    for (int i = 0; i < 8; ++i) {
        arr[i] = pool + i * 0x40;
        int len = (int) st.range(0, 0x1f);
        for (int k = 0; k < len; ++k) {
            uint32_t cc = st.range(0, 4);
            pool[i * 0x40 + k] = cc == 0 ? ' ' : (char) st.range(33, 120);
        }
        pool[i * 0x40 + len] = 0;
    }
    self->ppszLines = arr;
    self->nLineCount = (int32_t) st.range(1, 8);
    self->nCaretLine = (int32_t) st.range(0, (uint32_t) (self->nLineCount - 1));
    self->nCaretCol = (int32_t) st.range(0, 0x1e);
    self->nLastSpaceCol = (int32_t) st.range(0, 0x1f);
    self->nMaxCharsPerLine = 0x20;                  // line buffers are 0x40: never overrun
    self->nFontId = (int32_t) st.range(0, 23);
    self->rcDirty.left   = (int32_t) st.range(0, 20);
    self->rcDirty.top    = (int32_t) st.range(0, 20);
    self->rcDirty.right  = self->rcDirty.left + (int32_t) st.range(0, 400);  // wrap/no-wrap
    self->rcDirty.bottom = self->rcDirty.top + (int32_t) st.range(10, 80);

    uint32_t cs = st.range(0, 3);
    int32_t ch = cs == 0 ? (int32_t) st.range(0x21, 0x7e)
               : cs == 1 ? (int32_t) ' '
               : cs == 2 ? (int32_t) ((int32_t)st.range(0, 131) - 100)
               : (int32_t) st.range(0x7f, 0x500);
    st.call<MlteOnChar_t>(self, ch);
    st.ignore(0x0056f920u, 0x400);   // the wrapped-word Mem_Alloc/Mem_Free churn
}

// 0x00405070: CMultiLineTextEdit_OnKeyDown - thiscall ECX = this, (int key), RET 4
// (c2 04 00 at 0x004051be). Re-read THIS session: SelectAndLoadFont FIRST (0x0040507f);
// jump table 0x00405085..9d (LEA EAX,[key-8] / CMP EAX,0x1d / JA -> tail 0x00405183);
// keys 8 and 0x25 share 0x004050a4 - col == 0 with line > 0 moves to the previous line's
// strlen end (inline strlen 0x004050cb..dc, DEC iff col > 0 at 0x004050e1/e3) and then
// TRUNCATES that line at the caret (0x004050e7 line[nCaretCol] = 0); key 9 = four
// CALL [pVTable+0x00] with 0x20 (0x004050fc..1a, the vtable slot in this fixture holds
// the ORIGINAL 0x00404de0 so both sides run the same code); key 0x24 Home col = 0;
// key 0x0d Enter advances or scrolls the lines (0x00405127..6e) then col 0,
// line[0] = 0, nLastSpaceCol = 0 (0x00405170..80). The tail recompute runs for EVERY key.
RE_SELFTEST(0x00405070, "CMultiLineTextEdit_OnKeyDown", 300)
{
    typedef void (__attribute__((thiscall)) *MlteOnKeyDown_t)(CMultiLineTextEdit *, int32_t);

    uint8_t *base = (uint8_t *) st.buf(0, 0x1000);
    memset(base, 0, 0x1000);
    CMultiLineTextEdit *self = (CMultiLineTextEdit *) base;
    uint8_t *mgr = (uint8_t *) st.buf(1, 0x3400);
    uint8_t *metrics = (uint8_t *) st.buf(2, 96 * 0x1c);
    FillFontMgr24(st, mgr, metrics, (int) st.range(8, 14), (int) st.range(1, 96), (int) ((int32_t)st.range(0, 240) - 40));

    char *pool = (char *)(base + 0x100);
    char **arr = (char **)(base + 0x600);
    for (int i = 0; i < 8; ++i) {
        arr[i] = pool + i * 0x40;
        int len = (int) st.range(0, 0x1f);
        for (int k = 0; k < len; ++k)
            pool[i * 0x40 + k] = (char) st.range(33, 120);
        pool[i * 0x40 + len] = 0;
    }
    self->ppszLines = arr;
    self->nLineCount = (int32_t) st.range(1, 8);
    self->nCaretLine = (int32_t) st.range(0, (uint32_t) (self->nLineCount - 1));
    self->nCaretCol = (int32_t) st.range(0, 0x1e);
    self->nLastSpaceCol = (int32_t) st.range(0, 0x1f);
    self->nMaxCharsPerLine = 0x20;
    self->nFontId = (int32_t) st.range(0, 23);
    self->rcDirty.left   = (int32_t) st.range(0, 20);
    self->rcDirty.top    = (int32_t) st.range(0, 20);
    self->rcDirty.right  = self->rcDirty.left + (int32_t) st.range(100, 400);  // no wrap
    self->rcDirty.bottom = self->rcDirty.top + (int32_t) st.range(10, 80);
    void **vtbl = (void **) (base + 0x700);
    vtbl[0] = (void *) 0x00404de0u;                 // the ORIGINAL MLTE OnChar
    *(void **)base = vtbl;                          // self->pVTable

    uint32_t ks = st.range(0, 6);
    int32_t key = ks == 0 ? 8 : ks == 1 ? 0x25 : ks == 2 ? 9 : ks == 3 ? 0x0d
              : ks == 4 ? 0x24 : (int32_t) st.range(0, 0x300);
    st.ignore(0x0056f920u, 0x400);   // the Tab arm runs OnChar, whose wrap path
                                     // Mem_Alloc/Mem_Free's a word block: the CRT
                                     // residue cell 0x0056f974 then differs per run
                                     // (NONDET seen in -Together, session 567)
    st.call<MlteOnKeyDown_t>(self, key);
}

// 0x00404d70: CMultiLineTextEdit_Render - thiscall ECX = this, (void *surface), RET 4.
// Re-read THIS session: nCaretLine < 0 -> return (0x00404d76..7b, TEST/JL before the
// loop); else EBX = 0..nCaretLine INCLUSIVE (INC/CMP/JLE at 0x00404dd1..d4) with the row
// clamp clamp(EBX, 0, re-read +0x14) (0x00404d83..8f: TEST/JGE/XOR then the second CMP
// path), per row SelectAndLoadFont with byte [+0x04] (0x00404d91..9b), y =
// (int8)[[mgr+8]+0x21d] * row + rcDirty.top(+0x2c) (0x00404da0..bb), x = rcDirty.left
// (+0x28) and DrawTextLine 0x004ffc10(ppszLines[row], surface, x, y, 0, 0) RET 0x18
// (0x00404dc0..c9); nCaretLine RE-READ each iteration (0x00404dce).
RE_SELFTEST(0x00404d70, "CMultiLineTextEdit_Render", 300)
{
    typedef void (__attribute__((thiscall)) *MlteRender_t)(CMultiLineTextEdit *, void *);

    uint8_t *base = (uint8_t *) st.buf(0, 0x1000);
    memset(base, 0, 0x1000);
    CMultiLineTextEdit *self = (CMultiLineTextEdit *) base;
    uint8_t *mgr = (uint8_t *) st.buf(1, 0x3400);
    uint8_t *metrics = (uint8_t *) st.buf(2, 96 * 0x1c);
    FillFontMgr24(st, mgr, metrics, (int) st.range(8, 14), (int) st.range(1, 96), (int) ((int32_t)st.range(0, 240) - 40));

    char *pool = (char *)(base + 0x100);
    char **arr = (char **)(base + 0x600);
    for (int i = 0; i < 8; ++i) {
        arr[i] = pool + i * 0x40;
        int len = (int) st.range(0, 0x1f);
        for (int k = 0; k < len; ++k)
            pool[i * 0x40 + k] = (char) st.range(33, 120);
        pool[i * 0x40 + len] = 0;
    }
    self->ppszLines = arr;
    self->nLineCount = 8;
    uint32_t cs = st.range(0, 4);                    // 0 = the early-return arm
    self->nCaretLine = cs == 0 ? -(int32_t) st.range(1, 5)
                               : (int32_t) st.range(0, (uint32_t) (cs == 1 ? 0 : 7));
    self->nFontId = (int32_t) st.range(0, 23);
    self->rcDirty.left   = (int32_t) ((int32_t)st.range(0, 420) - 20);
    self->rcDirty.top    = (int32_t) ((int32_t)st.range(0, 320) - 20);
    self->rcDirty.right  = self->rcDirty.left + (int32_t) st.range(0, 400);
    self->rcDirty.bottom = self->rcDirty.top + (int32_t) st.range(10, 80);

    uint8_t *sfc = (uint8_t *) st.buf(3, 8);
    MakeDrawSfc(st, sfc);
    st.call<MlteRender_t>(self, sfc);
    st.ignore(0x0056f920u, 0x400);
}

// 0x00404720: CNetChatManager_BuildRecipientPeerMask - __stdcall (int recipientMode,
// uint32_t *pMaskOut), RET 8 (asm read THIS session 0x00404720..0x0040482e plus the
// rebuilt body's address notes for the rest): PUSH ECX/EBX/EBP/ESI/EDI, ECX never read.
// Gates 0x0040472c/0x00404739: [0x00574644] == 0 OR [0x005bc4a8] == 0 -> return
// (recipientMode == 2) at 0x00404945 with NOTHING written. Else *out = 0 (0x00404743),
// localSlot = 0x00404960 with ECX = [[0x00574644]]+4 (0x0040474a..54, i.e. the transport
// + 4 player table), localTeam = [0x005b9e70] (0x00404759). Modes 0/1/2 run the slot
// loop 0..3 over the mask table 0x005422c4 stride 0x10 (bound CMP ESI,0x542304 at
// 0x004047dd): playerNum = 0x0041ca30 per slot, ACTIVE = int8
// [[0x005bc4a8]+0x28][num*0xb4 + 0x5a] (0x004047a3; 0 when num < 0 via XOR at 0x00404790),
// TEAM = same record +0x55 with -1 when num < 0 (OR EAX,-1 at 0x004047b0); mode 0 keeps
// team == arg2 (CMP/JNZ 0x004047c8..cc), mode 1 team !=, mode 2 no team test; each kept
// slot ORs the mask dword and counts; a count of exactly 1 CLEARS the mask
// (0x004048c1..cd). Mode >= 3: playerNum = mode-3, active check, slot from 0x0041c9b0
// (SETZ path when the session global is NULL), and SKIPS the count==1 clear. Always:
// *out &= g_PeerSlotClearMask_5423b8[localSlot] with NO bounds check (localSlot -1 reads
// 0x005423b4) and return (*out != 0) (SETNZ AL at 0x0040493a).
// 0x0041ca30 / 0x0041c9b0 fixture (both dumps THIS session): ECX = the session object,
// [session+0x00] = transport; transport+0x0c = slot array (stride 0x20: dword +0x00 dpid,
// dword +0x18 player number), +0x14 nMaxPlayers, +0x18 the out-of-range player number
// (discarded - the flag stays 0 -> -1), +0x34 the CRITICAL_SECTION both helpers lock.
RE_SELFTEST(0x00404720, "CNetChatManager_BuildRecipientPeerMask", 400)
{
    typedef int32_t (__attribute__((stdcall)) *BuildMask_t)(int32_t, uint32_t *);

    uint8_t *base = (uint8_t *) st.buf(0, 0x1400);
    memset(base, 0, 0x1400);
    uint8_t *session = base + 0x000;
    uint8_t *transport = base + 0x100;
    uint8_t *slots = base + 0x300;                 // 4 slots stride 0x20
    uint8_t *playerInfo = base + 0x400;            // the [0x005bc4a8] object
    uint8_t *records = base + 0x500;               // 8 records stride 0xb4
    uint32_t *out = (uint32_t *)(base + 0xE00);

    *(uint32_t *)(session + 0x00) = (uint32_t)(uintptr_t) transport;
    *(uint32_t *)(transport + 0x0c) = (uint32_t)(uintptr_t) slots;
    *(int32_t *)(transport + 0x14) = (int32_t) st.range(0, 4);     // nMaxPlayers
    *(int32_t *)(transport + 0x18) = (int32_t) st.range(0, 7);     // out-of-range value
    for (int i = 0; i < 4; ++i) {
        uint32_t used = st.range(0, 3);            // one quarter of the slots empty
        *(uint32_t *)(slots + i * 0x20 + 0x00) = used ? 0x1000u + (uint32_t)i : 0u;
        *(int32_t *)(slots + i * 0x20 + 0x18) = st.range(0, 3) == 0 ? -1
                                                 : (int32_t) st.range(0, 7);
    }
    *(int32_t *)(transport + 0x28) = (int32_t) st.range(0, 3) == 0 ? 0u : 0x1002u; // dpid
    // the slot cache is an INDEX into g_PeerSlotClearMask (0x00404929 reads
    // [localSlot*4 + 0x5423b8] with NO bounds check): keep it inside the pinned range
    *(int32_t *)(transport + 0x2c) = st.range(0, 1) ? -1 : (int32_t) st.range(0, 5);
    // transport+0x34 is the CRITICAL_SECTION that 0x00404960/0x0041ca30/0x0041c9b0 lock;
    // it stays zeroed here because the armed arms return at the gate (note above).
    *(uint32_t *)(playerInfo + 0x28) = (uint32_t)(uintptr_t) records;
    for (int i = 0; i < 8; ++i) {
        records[i * 0xb4 + 0x5a] = (uint8_t) st.range(0, 2);       // active
        records[i * 0xb4 + 0x55] = (uint8_t) st.range(0, 3);       // team
    }

    for (int s = -1; s <= 8; ++s)                 // the .data AND-mask table (+0xb8)
        *(volatile uint32_t *) (uintptr_t) (0x005423b8u + (uint32_t) (s + 1) * 4u) = st.rand();
    for (int s = 0; s < 4; ++s)                   // the per-slot peer masks
        *(volatile uint32_t *) (uintptr_t) (0x005422c4u + (uint32_t) s * 0x10u) = st.rand();
    *(volatile uint32_t *) 0x005b9e70u = st.range(0, 3);           // localTeam

    // ONLY the two gate arms are armed (0x0040472c / 0x00404739). The mask-building body
    // past the gates starts with the transport lock: 0x00404960 (and 0x0041ca30 /
    // 0x0041c9b0) call [0x0060058c] = EnterCriticalSection and [0x00600618] =
    // LeaveCriticalSection (names read from original/strat.exe's import directory this
    // session) on the CRITICAL_SECTION at transport+0x34. Neither state works inside the
    // selftest child: with the section left zeroed every such case faults ALIKE inside
    // kernel32 (0x76ed8f56; the first run of this test showed that as 88 of 400
    // alike-faults), and with the section pre-initialized by hand (LockCount = -1, the
    // sentinel InitializeCriticalSection leaves) the child HANGS - two runs were killed,
    // at 300 s and at 150 s, and strat_re.log's last line named this test both times.
    // A kernel lock object is not usable from a selftest body; the loop/mode arms below
    // the gate therefore stay asm-read only.
    uint32_t gs = st.range(0, 1);
    *(volatile uint32_t *) 0x00574644u = gs == 0 ? 0u : (uint32_t)(uintptr_t) session;
    *(volatile uint32_t *) 0x005bc4a8u = gs == 1 ? 0u : (uint32_t)(uintptr_t) playerInfo;

    // mode >= 3 indexes the player records as (mode-3)*0xb4 (0x004048da..e9), so mode
    // stays <= 10: playerNum <= 7 fits the eight records above.
    uint32_t ms = st.range(0, 4);
    int32_t mode = ms == 0 ? -5 : ms == 1 ? 0 : ms == 2 ? 1 : ms == 3 ? 2
                 : (int32_t) st.range(3, 10);
    *out = 0xdeadbeefu;
    st.ret(st.call<BuildMask_t>(mode, out));       // *out itself is in the st.buf block
}
