// Differential self-tests for CTextInputBuffer (src/game/input.cpp, M034 chunk 2).
// See src/core/selftest.h. T6 chunk 1, session 170.
// The five tested functions never call through the vtable or the listeners, so the
// object can live in st.buf() with random field bytes; only the fields each function
// reads (nCapacity +0x06, nMaxIndex +0x0c, nLastCharIndex +0x08, nCursorPos +0x0a,
// pBuffer +0x18) are set deliberately. The object buffer and the char buffer are
// compared after both sides.
#include "../core/selftest.h"
#include "../game/input.h"

#include <string.h>

// 0x004e3f40 __thiscall(self), RET 0: zeroes pBuffer[0..nCapacity] (limit nCapacity+1
// as 32-bit, store index masked AND 0xffff; asm 0x004e3f50..0x004e3f68), then
// cursor/lastChar/modified = 0. cap == 0xFFFF is EXCLUDED: with the masked index it is
// an endless loop in the original (3 s time-out at 0x004e3f58, seen in the first run of
// this test) - the rebuilt Clear now reproduces that hang exactly, but a test cannot
// complete on either side.
typedef void (__attribute__((thiscall)) *Clear_t)(CTextInputBuffer *);
RE_SELFTEST(0x004e3f40, "CTextInputBuffer_Clear", 400)
{
    uint16_t cap = (uint16_t)st.range(0, 64);
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, sizeof(CTextInputBuffer));
    st.fill(self, sizeof(CTextInputBuffer));
    char *buf = (char *)st.buf(1, (size_t)cap + 1);
    st.fill(buf, (size_t)cap + 1);
    self->nCapacity = cap;
    self->pBuffer = buf;
    st.call<Clear_t>(self);
}

// 0x004e3f80 __thiscall(self, uint16 nMaxIndex), RET 4.
typedef void (__attribute__((thiscall)) *SetMaxLength_t)(CTextInputBuffer *, uint16_t);
RE_SELFTEST(0x004e3f80, "CTextInputBuffer_SetMaxLength", 400)
{
    // M145-41 (row t3_s0891_input): the "< nCapacity" half is STALE - 140v already
    // draws arg from 0..cap+1 half the time (exact tie arms JNC @0x004e3f8c).
    // TRUE halves armed now: (a) nLastCharIndex/nCursorPos were full 16-bit st.fill
    // bytes, so the SKIP legs 004e3faf / 004e3fb9 (JBE, value <= limit) ran ~0.1% of
    // the time - half the cases now pin them to 0..cap+1 around the limit; (b) the
    // cap == 0 WORD-DEC wrap (004e3f94 DEC EAX -> 004e3f95 stores 0xFFFF at +0x0c)
    // was excluded. It is safe as a PAIRED fault: the store +0xc happens BEFORE the
    // NUL write at pBuffer[0x10000] (asm 004e3f95 then 004e3fa2; input.cpp:458-462
    // mirrors that order THIS session), both sides AV on that store, and the
    // harness compares what was written before the fault. 1/4 of the cases take it.
    uint16_t cap = (st.range(0, 3) == 0) ? 0 : (uint16_t)st.range(1, 64);
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, sizeof(CTextInputBuffer));
    st.fill(self, sizeof(CTextInputBuffer));
    char *buf = (char *)st.buf(1, (size_t)cap + 1);
    st.fill(buf, (size_t)cap + 1);
    self->nCapacity = cap;
    self->pBuffer = buf;
    if (st.range(0, 1)) {  // both clamp legs, not just the store leg
        self->nLastCharIndex = (uint16_t)st.range(0, (uint32_t)cap + 1);
        self->nCursorPos     = (uint16_t)st.range(0, (uint32_t)cap + 1);
    }
    // 140v (mutation sweep): half the cases draw nMaxIndex from 0..cap+1, so the exact tie
    // nMaxIndex == nCapacity (1998: clamps to cap-1, JNC @0x004e3f8c) comes up; with a full
    // 16-bit random arg alone a "<" -> "<=" swap of that gate survived.
    uint16_t arg = st.range(0, 1) ? (uint16_t)st.range(0, (uint32_t)cap + 1) : (uint16_t)st.rand();
    st.call<SetMaxLength_t>(self, arg);
}

// 0x004e42a0 __thiscall(self, uint16 nStartPos, const char *text), RET 8.
// nMaxIndex = range(0, cap-1) so every write lands inside cap+1 bytes; nStartPos
// up to nMaxIndex+3 so the JA gate (skip everything) runs too. Empty strings and
// strings longer than the remaining slots both terminate the copy loop.
typedef void (__attribute__((thiscall)) *OverwriteStringAt_t)(CTextInputBuffer *, uint16_t, const char *);
RE_SELFTEST(0x004e42a0, "CTextInputBuffer_OverwriteStringAt", 400)
{
    uint16_t cap = (uint16_t)st.range(1, 64);
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, sizeof(CTextInputBuffer));
    st.fill(self, sizeof(CTextInputBuffer));
    char *buf = (char *)st.buf(1, (size_t)cap + 1);
    st.fill(buf, (size_t)cap + 1);
    self->nCapacity = cap;
    self->nMaxIndex = (uint16_t)st.range(0, cap - 1);
    self->pBuffer = buf;

    char *text = (char *)st.buf(2, 34);
    st.fill(text, 34);
    text[st.range(0, 32)] = 0; // terminate somewhere in 0..32
    text[33] = 0;              // guarantees termination
    uint16_t start = (uint16_t)st.range(0, (uint32_t)self->nMaxIndex + 3u);
    st.call<OverwriteStringAt_t>(self, start, text);
}

// 0x004e4300 __thiscall(self, void *cb), RET 4: self->pCharListener(+0x10) = cb.
// The value is never called here, so any bit pattern is safe; the struct in buf(0)
// is compared after both sides.
typedef void (__attribute__((thiscall)) *SetCharCallback_t)(CTextInputBuffer *, void *);
RE_SELFTEST(0x004e4300, "CTextInputBuffer_SetCharCallback", 200)
{
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, sizeof(CTextInputBuffer));
    st.fill(self, sizeof(CTextInputBuffer));
    void *cb = st.range(0, 3) ? st.buf(1, 4) : (char *)0;
    st.call<SetCharCallback_t>(self, cb);
}

// 0x004e4310 __thiscall(self, void *cb), RET 4: self->pKeyListener(+0x14) = cb.
typedef void (__attribute__((thiscall)) *SetKeyCallback_t)(CTextInputBuffer *, void *);
RE_SELFTEST(0x004e4310, "CTextInputBuffer_SetKeyCallback", 200)
{
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, sizeof(CTextInputBuffer));
    st.fill(self, sizeof(CTextInputBuffer));
    void *cb = st.range(0, 3) ? st.buf(1, 4) : (char *)0;
    st.call<SetKeyCallback_t>(self, cb);
}

// 0x004e4320 __thiscall(self), RET 0: EAX = self->pCharListener(+0x10) (004e4320 8b4110 /
// 004e4323 c3, fnctx this session). Rule-(b) hook (M123b, watchdog W7). The getter only loads
// a dword and returns it, so only st.ret() can differ; the field is pinned to a buffer pointer
// or NULL so the compared dword is a meaningful value either way.
typedef void *(__attribute__((thiscall)) *GetCharCallback_t)(CTextInputBuffer *);
RE_SELFTEST(0x004e4320, "CTextInputBuffer_GetCharCallback", 200)
{
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, sizeof(CTextInputBuffer));
    st.fill(self, sizeof(CTextInputBuffer));
    self->pCharListener = st.range(0, 2) ? st.buf(1, 4) : (char *)0;
    st.call<GetCharCallback_t>(self);
}

// 0x004e4330 __thiscall(self), RET 0: EAX = self->pKeyListener(+0x14) (004e4330 8b4114 /
// 004e4333 c3, fnctx this session). Rule-(b) hook (M123b, watchdog W7).
// M145-42 (CODE_REVIEW row 693): the body mutated nothing and never passed the return value
// to st.ret, so EAX was never compared - a wrong field offset could not be caught. The field
// is pinned to an st.buf pointer or NULL, so st.ret is deterministic on both sides.
typedef void *(__attribute__((thiscall)) *GetKeyCallback_t)(CTextInputBuffer *);
RE_SELFTEST(0x004e4330, "CTextInputBuffer_GetKeyCallback", 200)
{
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, sizeof(CTextInputBuffer));
    st.fill(self, sizeof(CTextInputBuffer));
    self->pKeyListener = st.range(0, 2) ? st.buf(1, 4) : (char *)0;
    st.ret(st.call<GetKeyCallback_t>(self));
}

// ---------------------------------------------------------------------------
// T6 chunk 2 (session 171): CInputMapper key-state functions (input.cpp:459..).
// All four only read/write the .data tables named in input.h; every address was
// re-seen in the asm of the function under test THIS session. The three queries
// write NOTHING (pure reads + EAX), so only st.ret() differs; the runner also
// compares the whole .data, which covers UpdateMappedKeyTable's stores.
// ---------------------------------------------------------------------------

typedef void (__attribute__((cdecl)) *UpdateMappedKeyTable_t)(void);
// 0x004e46e0 cdecl(void), RET 0 (0x004e4770):
// - mapped[i] = raw[remap[i]] for i 0..255 (@0x004e46e2..0x004e46fc: MOV CL,
//   [i+0x5eeeb0]; MOV DL,[CL+0x5ee1a0]; store [EAX+0x5b75e7] with EAX = i+1
//   -> mapped base 0x5b75e8).
// - g_pSoftwareCursorManager (0x00574be0) non-NULL: mapped[1]/[2]/[4] = 0x80 or 0
//   from [mgr+0x158]/[0x159]/[0x15a] (NEG/SBB/AND 0x80 @0x004e4707..0x004e4742;
//   the third store address literal is 0x5b75ec = mapped+4, NOT +3).
// - g_bUseAltInputBuffer (0x005eeffc, int) != 0: for i<4 prev(0x5eefec)=curr
//   (0x5eefe8), curr=live(0x5eefdc) (@0x004e4752..0x004e476e).
RE_SELFTEST(0x004e46e0, "CInputMapper_UpdateMappedKeyTable", 300)
{
    st.fill(g_ActiveKeymap, 256);
    st.fill(g_KeyCur_5ee1a0, 256);
    st.fill(g_MappedKeyStateTable, 256);
    st.fill(g_AltInputLive, 4);
    st.fill(g_AltInputFrameCurr, 4);
    st.fill(g_AltInputFramePrev, 4);
    g_bUseAltInputBuffer = (int32_t)st.range(0, 1);
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x160); // +0x15a is the last byte read
    st.fill(mgr, 0x160);
    g_pSoftwareCursorManager = st.range(0, 1) ? (CSoftwareCursorManager *)mgr
                                              : (CSoftwareCursorManager *)0;
    st.call<UpdateMappedKeyTable_t>();
    // stores land in .data: mapped 0x5b75e8.., curr/prev 0x5eefe8.. - runner compares
}

typedef uint32_t (__attribute__((fastcall)) *WasKeyPressed_t)(uint8_t nKey, int bUseRemap);
// 0x004e4780 fastcall CL=key, EDX=bUseRemap, RET 0 (0x004e4780..0x004e4824).
// Key index is always the CL byte (PUSH ECX; MOV byte [ESP],CL; AND EAX,0xff).
// - EDX!=0, g_bUseAltInputBuffer!=0 (@0x004e4792..0x004e47b1): first i<4 with
//   curr[i]==CL && prev[i]!=CL -> MOV AL,1 @0x004e47ae; EAX = loop counter 0..3 fits
//   in the AL byte -> EXACTLY 1 for any slot; no hit -> XOR AL,AL @0x004e47aa with
//   EAX=4 (also in AL) -> exactly 0. CL is compared UNREMAPPED here.
// - EDX!=0, alt==0 (@0x004e47b2..0x004e47f2): idx = remap[CL]; mask[idx]==0 falls
//   through, else pressedLatch[idx]==0 -> 0 (JZ 0x004e4821); then
//   result = raw[idx]!=0 (EAX set to 1 or XORed to 0).
// - EDX==0 (@0x004e47f3..): identical chain with idx = CL (no remap).
RE_SELFTEST(0x004e4780, "CInputMapper_WasKeyPressed", 500)
{
    st.fill(g_ActiveKeymap, 256);
    st.fill(g_KeyCur_5ee1a0, 256);
    st.fill(g_KeyPrev_5ee5c0, 256);
    st.fill(g_KeyAccPrev_5ee4b8, 256);
    st.fill(g_AltInputFrameCurr, 4);
    st.fill(g_AltInputFramePrev, 4);
    st.fill(g_AltInputLive, 4);
    g_bUseAltInputBuffer = (int32_t)st.range(0, 1);
    int useRemap = (int)st.range(0, 1);
    // 50%: pick a key present in curr so the alt-buffer hit path is reached
    uint8_t key = st.range(0, 1) ? g_AltInputFrameCurr[st.range(0, 3)]
                                 : (uint8_t)st.rand();
    st.ret(st.call<WasKeyPressed_t>(key, useRemap));
}

typedef uint32_t (__attribute__((fastcall)) *WasKeyReleased_t)(uint8_t nKey, int bUseRemap);
// 0x004e4830 fastcall CL=key, EDX=bUseRemap, RET 0 (0x004e4830..0x004e48d1).
// - EDX!=0, alt!=0 (@0x004e4842..0x004e4861): mirror of pressed - first i<4 with
//   prev[i]==CL && curr[i]!=CL -> exactly 1 (MOV AL,1 @0x004e485e); no hit -> 0.
// - remap/no-remap (@0x004e4862../0x004e48a0..), idx = remap[CL] resp. CL:
//   mask[idx]!=0 -> raw[idx]==0 returns 1 (JZ 0x004e48cb), raw[idx]!=0 falls to the
//   latch test; mask[idx]==0 goes straight to it: releasedLatch[idx](0x5ee3b8)!=0
//   -> 1, else 0 (XOR EAX @0x004e489c/0x004e48c7).
RE_SELFTEST(0x004e4830, "CInputMapper_WasKeyReleased", 500)
{
    st.fill(g_ActiveKeymap, 256);
    st.fill(g_KeyCur_5ee1a0, 256);
    st.fill(g_KeyPrev_5ee5c0, 256);
    st.fill(g_KeyAcc_5ee3b8, 256);
    st.fill(g_AltInputFrameCurr, 4);
    st.fill(g_AltInputFramePrev, 4);
    st.fill(g_AltInputLive, 4);
    g_bUseAltInputBuffer = (int32_t)st.range(0, 1);
    int useRemap = (int)st.range(0, 1);
    // key from prev: hit iff curr[j] differs (random bytes: usually does)
    uint8_t key = st.range(0, 1) ? g_AltInputFramePrev[st.range(0, 3)]
                                 : (uint8_t)st.rand();
    st.ret(st.call<WasKeyReleased_t>(key, useRemap));
}

typedef uint32_t (__attribute__((fastcall)) *IsKeyDown_t)(uint8_t nKey, int bUseRemap);
// 0x004e48e0 fastcall CL=key, EDX=bUseRemap, RET 0 (0x004e48e0..0x004e491a).
// - EDX!=0 && g_bUseAltInputBuffer!=0 (@0x004e48f2..0x004e4909): first i<4 with
//   live[i](0x5eefdc)==CL -> exactly 1 (MOV AL,1 @0x004e4906, EAX=i in the AL byte);
//   no hit -> XOR AL,AL @0x004e4902 with EAX=4 -> exactly 0.
// - else (@0x004e490a..): EAX = CL byte, MOV AL,[EAX+0x5b75e8] -> returns the
//   mapped[idx] byte itself (0..255), NOT a 0/1 flag. No remap table here.
RE_SELFTEST(0x004e48e0, "CInputMapper_IsKeyDown", 500)
{
    st.fill(g_MappedKeyStateTable, 256);
    st.fill(g_AltInputFrameCurr, 4);
    st.fill(g_AltInputFramePrev, 4);
    st.fill(g_AltInputLive, 4);
    g_bUseAltInputBuffer = (int32_t)st.range(0, 1);
    int useRemap = (int)st.range(0, 1);
    uint8_t key = st.range(0, 1) ? g_AltInputLive[st.range(0, 3)]
                                 : (uint8_t)st.rand();
    st.ret(st.call<IsKeyDown_t>(key, useRemap));
}

// ---- M136ae (session 533): the remaining seven input.cpp functions -------------------------
// 0x004e3c30 CJoystickInput_InitializeDirectInputJoystick:
// RE_SELFTEST_SKIP(0x004e3c30): the call chain runs DirectInputCreateA through our dinput-proxy import (cursor.h:252 DirectInputCreateA_Thunk) and pDI->EnumDevices(4, callback 0x004e39e0, pDI, 1) on the REAL returned IDirectInput object - the callback then drives real-COM CreateDevice/SetDataFormat/SetProperty chains; there is no in-image seam to mock (the vtable belongs to the system DirectInput), so the path is hardware-dependent and not self-testable headless.
// The other six are armed. Mock COM device per the input.cpp comments ("all CALL [ECX+off]
// are __stdcall, this pushed last"; input.h pins Acquire +0x1c, Unacquire +0x20,
// GetDeviceState +0x24, Poll +0x64, Release +0x08 by call site, vtable order NOT the
// documented one). Listener callbacks are the text buffer's vtable slot 0 (char,
// 0x004e3fe1 CALL [EAX]) / slot 1 (key, 0x004e4112 CALL [EAX+0x4]), thiscall, recorded
// into the listener st.buf.
namespace {
uint32_t tib_cbVt[4];
void __attribute__((thiscall)) tibCharCb(void *self, int ch)
{ uint32_t *w = (uint32_t *)self; w[1] = 0x4348; w[2] = (uint32_t)ch; }
void __attribute__((thiscall)) tibKeyCb(void *self, int vk)
{ uint32_t *w = (uint32_t *)self; w[1] = 0x4b45; w[2] = (uint32_t)vk; }

uint32_t di_vt[26]; // idx = off/4 for the joystick device vtable
uint32_t __attribute__((stdcall)) di_Release(void *self)
{ *(uint32_t *)((uint8_t *)self + 0x10) = 0x31; return 1; }
uint32_t __attribute__((stdcall)) di_Acquire(void *self)
{ *(uint32_t *)((uint8_t *)self + 0x14) = 0x32; return 0; }
uint32_t __attribute__((stdcall)) di_Unacquire(void *self)
{ *(uint32_t *)((uint8_t *)self + 0x18) = 0x33; return 0; }
uint32_t __attribute__((stdcall)) di_GetState(void *self, uint32_t size, void *out)
{
    uint8_t *b = (uint8_t *)self;
    *(uint32_t *)(b + 0x1c) = 0x35;
    *(uint32_t *)(b + 0x20) = size;
    if (*(uint32_t *)(b + 0x24)) return 1;        // failure mode -> rebuild Acquires again
    memcpy(out, b + 0x40, size <= 0x50 ? size : 0x50); // StratDIJOYSTATE is 0x50
    return 0;
}
uint32_t __attribute__((stdcall)) di_Poll(void *self)
{ *(uint32_t *)((uint8_t *)self + 0x28) = 0x34; return *(uint32_t *)((uint8_t *)self + 0x2c); }
} // namespace

// ctor 0x004e3e80 (thiscall, uint16 nCapacity, int8 cMin, int8 cMax, RET 0xc):
// Mem_Alloc(nCapacity+1) at 0x00523420 (heap: pBuffer differs per side -> relation
// st.ret then re-null), zero-fill loop 0..nCapacity (index &0xffff, never wraps for
// the bounded capacities used; 0xFFFF spins forever by design - not armed), nMaxIndex
// = nCapacity-1 (uint16 wrap at 0), vtable store (address constant, equal), EAX=self.
// dtor 0x004e3f10: re-store vtable, Mem_Free(0x00523220) of the REAL block the body
// allocated through the 1998 allocator, clear +0x18; NULL arm does nothing. st.ignore
// over the SmartHeap ctl block (Q93 convention) - the ctor arm leaks on purpose (as
// the original on failure paths; the harness heap is not compared anyway).
RE_SELFTEST(0x004e3e80, "CTextInputBuffer_ctor", 200)
{
    typedef CTextInputBuffer *(__attribute__((thiscall)) *T)(CTextInputBuffer *,
                                                             uint16_t, int8_t, int8_t);
    st.ignore(0x0056f920u, 0x400);
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, 0x1c);
    st.fill(self, 0x1c);
    uint16_t cap = (uint16_t)st.range(0, 0x30);
    CTextInputBuffer *r = st.call<T>(self, cap, (int8_t)st.rand(), (int8_t)st.rand());
    st.ret(r);
    st.ret((uint32_t)(self->pBuffer != 0));
    st.ret(self->nMaxIndex);
    self->pBuffer = 0;
}
RE_SELFTEST(0x004e3f10, "CTextInputBuffer_dtor", 200)
{
    typedef void (__attribute__((thiscall)) *T)(CTextInputBuffer *);
    st.ignore(0x0056f920u, 0x400);
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, 0x1c);
    st.fill(self, 0x1c);
    if (st.range(0, 1)) {
        void *p = ((void *(*)(size_t))(uintptr_t)0x00523420u)(0x20); // 1998 Mem_Alloc
        self->pBuffer = (char *)p;
    } else {
        self->pBuffer = 0;
    }
    st.call<T>(self);
}

// OnCharInput 0x004e3fd0 (thiscall, int ch, RET 4): listener slot-0 fires BEFORE the
// bActive gate; buffer/cursor/shift arms per the rebuild comment (space-pad, mid-string
// shift, cursor==nMaxIndex overwrite-without-NUL quirk, range gate signed int8).
// OnSpecialKeyInput 0x004e4100 (thiscall, int vkCode, RET 4): listener slot-1 first,
// bModified before the [vk-8]>0x26 range test, switch on BACK/END/HOME/LEFT/RIGHT/DELETE.
// nCapacity small (0x10), all indices < nMaxIndex fit the 0x40-byte st.buf buffer.
RE_SELFTEST(0x004e3fd0, "CTextInputBuffer_OnCharInput", 400)
{
    typedef void (__attribute__((thiscall)) *T)(CTextInputBuffer *, int);
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, 0x1c);
    char *buf = (char *)st.buf(1, 0x40);
    uint32_t *cb = (uint32_t *)st.buf(2, 0x10);
    st.fill(self, 0x1c);
    st.fill(buf, 0x40);
    tib_cbVt[0] = (uint32_t)(uintptr_t)&tibCharCb;
    tib_cbVt[1] = (uint32_t)(uintptr_t)&tibKeyCb;
    cb[0] = (uint32_t)(uintptr_t)tib_cbVt;
    self->vtable = (void *)st.buf(3, 0x10); // junk vtable slot must never be called
    self->pBuffer = buf;
    self->nCapacity = 0x10;
    self->nMaxIndex = 0x0f;
    self->bActive = (uint8_t)st.range(0, 1);
    self->pCharListener = st.range(0, 1) ? (void *)cb : 0;
    self->pKeyListener = 0;
    self->nLastCharIndex = (uint16_t)st.range(0, 10);
    self->nCursorPos = (uint16_t)st.range(0, 16);
    self->cMinChar = (int8_t)st.range(0x20, 0x40);
    self->cMaxChar = (int8_t)st.range(0x41, 0x7e);
    int ch = st.range(0, 1) ? (int)st.range(0x20, 0x7e) : (int)(int8_t)st.rand();
    st.call<T>(self, ch);
}
RE_SELFTEST(0x004e4100, "CTextInputBuffer_OnSpecialKeyInput", 400)
{
    typedef void (__attribute__((thiscall)) *T)(CTextInputBuffer *, int);
    CTextInputBuffer *self = (CTextInputBuffer *)st.buf(0, 0x1c);
    char *buf = (char *)st.buf(1, 0x40);
    uint32_t *cb = (uint32_t *)st.buf(2, 0x10);
    st.fill(self, 0x1c);
    st.fill(buf, 0x40);
    buf[0] = 0;
    tib_cbVt[0] = (uint32_t)(uintptr_t)&tibCharCb;
    tib_cbVt[1] = (uint32_t)(uintptr_t)&tibKeyCb;
    cb[0] = (uint32_t)(uintptr_t)tib_cbVt;
    self->vtable = (void *)st.buf(3, 0x10);
    self->pBuffer = buf;
    self->nCapacity = 0x10;
    self->nMaxIndex = 0x0f;
    self->bActive = (uint8_t)st.range(0, 1);
    self->pKeyListener = st.range(0, 1) ? (void *)cb : 0;
    self->pCharListener = 0;
    self->nLastCharIndex = (uint16_t)st.range(0, 10);
    self->nCursorPos = (uint16_t)st.range(0, 16);
    int vk = st.range(0, 3) ? (int)st.range(0, 0x40)
                            : (int)(const int[]){8, 0x23, 0x24, 0x25, 0x27, 0x2e}[st.range(0, 5)];
    st.call<T>(self, vk);
}

// Shutdown 0x004e3cb0 (thiscall, RET 0): mock device vtable Unacquire +0x20 / Release
// +0x08 (stdcall, this pushed), then pDevice cleared; pDevice==0 arm skips everything.
RE_SELFTEST(0x004e3cb0, "CJoystickInput_Shutdown", 200)
{
    typedef void (__attribute__((thiscall)) *T)(CJoystickInput *);
    CJoystickInput *j = (CJoystickInput *)st.buf(0, 0x3c);
    uint8_t *dev = (uint8_t *)st.buf(1, 0x100);
    st.fill(j, 0x3c);
    di_vt[0x08 / 4] = (uint32_t)(uintptr_t)&di_Release;   // +0x08
    di_vt[0x20 / 4] = (uint32_t)(uintptr_t)&di_Unacquire; // +0x20
    *(uint32_t *)dev = (uint32_t)(uintptr_t)di_vt;
    j->pDevice = st.range(0, 1) ? (IDirectInputDevice2A *)dev : 0;
    st.call<T>(j);
}

// PollJoystickState 0x004e3ce0 (thiscall, RET 0): dwPrev=dwCur at ENTRY; pDevice==0 or
// !bEnabled clears both; Poll(+0x64) return ignored; GetDeviceState(+0x24, 0x50) failure
// re-Acquires (+0x1c) and zeroes dwCurrentState WITHOUT touching dwPrevState (quirk);
// success maps the mock 0x50-byte state block (st.fill: button bits, lX/lY incl. big
// ints, POV 0/9000/18000/27000/0xFFFF arms via devCaps.dwPOVs gate).
RE_SELFTEST(0x004e3ce0, "CJoystickInput_PollJoystickState", 400)
{
    typedef void (__attribute__((thiscall)) *T)(CJoystickInput *);
    CJoystickInput *j = (CJoystickInput *)st.buf(0, 0x3c);
    uint8_t *dev = (uint8_t *)st.buf(1, 0x100);
    st.fill(j, 0x3c);
    st.fill(dev, 0x40);                             // marker/fail fields (0..0x3f)
    st.fill(dev + 0x40, 0x50);                      // the fake DIJOYSTATE block
    di_vt[0x1c / 4] = (uint32_t)(uintptr_t)&di_Acquire;    // +0x1c
    di_vt[0x24 / 4] = (uint32_t)(uintptr_t)&di_GetState;   // +0x24
    di_vt[0x64 / 4] = (uint32_t)(uintptr_t)&di_Poll;       // +0x64
    *(uint32_t *)dev = (uint32_t)(uintptr_t)di_vt;
    *(uint32_t *)(dev + 0x24) = st.range(0, 1);     // GetDeviceState mode
    *(uint32_t *)(dev + 0x2c) = st.rand();          // Poll hr (ignored by both sides)
    j->pDevice = (IDirectInputDevice2A *)dev;
    j->bEnabled = (uint8_t)st.range(0, 2);          // 0 = cleared-pair arm
    // StratDIJOYSTATE (input.h:36): lX +0x00, lY +0x04, rgdwPOV[0] +0x20, buttons +0x30.
    uint8_t *js = dev + 0x40;
    if (st.range(0, 1)) {                           // force pressedCount==1 (or 0)
        for (int i = 0; i < 4; i++) js[0x30 + i] = 0;
        if (st.range(0, 1)) js[0x30 + st.range(0, 3)] = 0x80;
    }
    switch (st.range(0, 5)) {
        case 0: *(uint32_t *)(js + 0x20) = 0; break;
        case 1: *(uint32_t *)(js + 0x20) = 9000; break;
        case 2: *(uint32_t *)(js + 0x20) = 18000; break;
        case 3: *(uint32_t *)(js + 0x20) = 27000; break;
        case 4: *(uint32_t *)(js + 0x20) = 0xFFFF; break;  // neutral POV
        default: break;                                    // random POV
    }
    st.call<T>(j);
}
