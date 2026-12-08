// Rebuilt from strat.exe v1.00: "FastMouse" input library - mouse event recorder.
//
// The game installs a WH_MOUSE hook (0x4e0e70, installed by 0x4e0c90). The hook converts the
// point to client coordinates and calls RecordMouseEvent (0x4e0ec0), which
//   - updates the live state record   (0x5ee770: flags, modifiers, x, y)
//   - updates the "last event" record of the button (L 0x5ee708, R 0x5ee6d8, M 0x5ee768)
//   - stores press / release / double-click positions in per-button accumulators
//     (L 0x5eed98, R 0x5eed80, M 0x5ee6f0) which 0x4e1580 hands to the game once per frame
//   - appends the event to a small ring queue (0x5ee778, index 0x5ee724, capacity 0x5eedb4)
// Button-down events are handled by separate helpers (0x4e12d0 / 0x4e1380 / 0x4e1430 / 0x4e14e0).
//
// BUG (original): for right-button up/double-click, middle-button up and middle double-click
// (0x4e14e0), the accumulator got the X coordinate twice (x, x) instead of (x, y) - the code
// stored DX into both words. Anything that
// uses where a right or middle click was released received a wrong Y.
// FIX: store (x, y).
#include "strat.h"
#include "fastmouse.h"         // MouseRec / MouseClick / ClickSet: one definition (work log 11.53)
#include "../data/globals.h"   // D5: MouseRec/ClickSet-view globals (g_MouseLive, g_LastLeft, queue idx, ...)
#include <stddef.h>

namespace {

#pragma pack(push, 1)
#pragma pack(pop)
static_assert(sizeof(MouseRec) == 6 && sizeof(MouseClick) == 6, "layout");
static_assert(sizeof(ClickSet) == 18 && offsetof(ClickSet, release) == 6 && offsetof(ClickSet, dbl) == 12, "layout");
static_assert(offsetof(MouseRec, x) == 2 && offsetof(MouseRec, y) == 4, "layout");

// The mouse records/queue live in src/data/globals.h (D5): g_MouseLive, g_LastLeft,
// g_LastRight, g_LastMiddle, g_AccLeft/Right/Middle, g_SnapRight, g_SnapMiddle,
// g_EventQueue, g_MouseQueueWrite_5ee724 (write index), g_MouseQueueRead_5eedb4
// (read index; named "cap" originally), g_MouseFrame_5eedc0. The left snapshot at
// 0x5ee710 is in globals.h as g_SnapPressMods_5ee710 (menu.cpp's byte-field view);
// this file needs the whole 18-byte ClickSet, so it aliases it here (one name per
// address in globals.h; this is the same-address view rule of Rule 10 D):
#define g_SnapLeft       (*(ClickSet *)&g_SnapPressMods_5ee710)
#define g_LeftRelease    g_AccLeft.release
#define g_LeftDouble     g_AccLeft.dbl
#define g_RightRelease   g_AccRight.release
#define g_RightDouble    g_AccRight.dbl
#define g_MiddleRelease  g_AccMiddle.release

enum : uint8_t { BTN_LEFT = 0x10, BTN_RIGHT = 0x20, BTN_MIDDLE = 0x40 };
enum : uint8_t { REC_DOWN = 1, REC_UP = 2, REC_DOUBLE = 4 };
// queue event codes: high nibble = button (1 L, 2 R, 4 M), low nibble = record type
enum : uint8_t { Q_LEFT_DOWN = 0x11, Q_RIGHT_DOWN = 0x21, Q_MIDDLE_DOWN = 0x41, Q_MIDDLE_DBL = 0x44,
                 Q_LEFT_UP = 0x12, Q_LEFT_DBL = 0x14, Q_RIGHT_UP = 0x22, Q_RIGHT_DBL = 0x24, Q_MIDDLE_UP = 0x42 };

void queue_event(uint8_t code, uint8_t mods, int16_t x, int16_t y)
{
    uint8_t idx = g_MouseQueueWrite_5ee724;
    if ((uint8_t)(idx + 1) == g_MouseQueueRead_5eedb4) // queue full: drop, like the original
        return;
    MouseRec &e = g_EventQueue[idx];
    e.type = code;
    e.mods = mods;
    e.x = x;
    e.y = y;
    g_MouseQueueWrite_5ee724 = idx + 1;
}

// Shared body of 0x4e12d0 / 0x4e1380 / 0x4e1430.
void button_down(uint8_t button, uint8_t queue_code, ClickSet &acc, MouseRec &last, int ix, int iy)
{
    int16_t x = (int16_t)ix, y = (int16_t)iy;
    bool accEmpty = acc.press.mods == 0; // tested before anything is written
    g_MouseLive.type |= button;
    uint8_t mods = g_MouseLive.mods;
    g_MouseLive.x = x;
    g_MouseLive.y = y;
    last.type = REC_DOWN;
    last.mods = mods;
    last.x = x;
    last.y = y;
    if (accEmpty) { // only the first press of the frame is kept
        acc.press.x = x;
        acc.press.y = y;
        acc.press.mods = mods;
    }
    queue_event(queue_code, mods, x, y);
}

// Shared body of the six snapshot getters: any out pointer may be NULL.
int snap_get(const MouseClick &c, uint32_t *mods, int32_t *x, int32_t *y)
{
    if (mods) *mods = (uint32_t)(c.mods & 0xe0);
    if (x) *x = c.x;
    if (y) *y = c.y;
    return (int8_t)(uint8_t)c.mods & 1;
}

// Per button part of the snapshot (0x4e1580): after the copy, re-seed the press from the
// "last down" record if the button is still held and a release was seen this frame.
void snap_reseed(ClickSet &acc, const MouseRec &last)
{
    if (last.type == REC_DOWN && acc.release.mods != 0) {
        acc.press.mods = last.mods;
        acc.press.x = last.x;
        acc.press.y = last.y;
    }
}

void button_event(uint8_t button, bool set_bit, uint8_t rec_type, MouseRec &last, MouseClick &acc,
                  uint8_t queue_code, int16_t x, int16_t y)
{
    uint8_t mods = g_MouseLive.mods;
    if (set_bit)
        g_MouseLive.type |= button;
    else
        g_MouseLive.type &= (uint8_t)~button;
    g_MouseLive.x = x;
    g_MouseLive.y = y;
    acc.mods = mods;
    last.type = rec_type;
    last.mods = mods;
    last.x = x;
    last.y = y;
    acc.x = x;
    acc.y = y; // original stored x here for right/middle buttons
    queue_event(queue_code, mods, x, y);
}

} // namespace

void __stdcall FM_LeftDown(int x, int y);
void __stdcall FM_RightDown(int x, int y);
void __stdcall FM_MiddleDown(int x, int y);
void __stdcall FM_MiddleDouble(int x, int y);

// 0x4e0ec0: __fastcall RecordMouseEvent(msg, MOUSEHOOKSTRUCT*), pt already in client coordinates
// The hs reads happen ONLY inside the selected case: the entry 0x004e0ec0-ecb is
// LEA EAX,[ECX-0x200] / CMP EAX,9 / JA 0x004e1231 (POP ESI/POP EBX/RET) before the jump
// table [EAX*4+0x4e1234] touches anything (asm read THIS session; the first EDX reads are
// 004e0ed8 MOV EAX,[EDX+4] in caseD_200). With hs invalid and msg outside 0x200..0x209
// the original RETURNS without dereferencing hs - the M127i-10 diff_emulate class
// (72/200 'end ret vs fault UC_ERR_READ_UNMAPPED at body+0xd' with zeroed args).
void __fastcall FM_RecordMouseEvent(UINT msg, MOUSEHOOKSTRUCT *hs)
{
    switch (msg) {
    case WM_MOUSEMOVE:                                            // 0x004e0ed8 caseD_200
        g_MouseLive.x = (int16_t)hs->pt.x;                        // 004e0edb MOV ESI,[EDX] -> [0x5ee772]
        g_MouseLive.y = (int16_t)hs->pt.y;                        // 004e0ed8 MOV EAX,[EDX+4] -> [0x5ee774]
        break;
    case WM_LBUTTONDOWN:   FM_LeftDown(hs->pt.x, hs->pt.y); break;     // 0x004e0eed caseD_201 (full dwords pushed)
    case WM_LBUTTONUP:     button_event(BTN_LEFT, false, REC_UP, g_LastLeft, g_LeftRelease, Q_LEFT_UP, (int16_t)hs->pt.x, (int16_t)hs->pt.y); break;   // 0x004e0efe caseD_202
    case WM_LBUTTONDBLCLK: button_event(BTN_LEFT, true, REC_DOUBLE, g_LastLeft, g_LeftDouble, Q_LEFT_DBL, (int16_t)hs->pt.x, (int16_t)hs->pt.y); break; // caseD_203
    case WM_RBUTTONDOWN:   FM_RightDown(hs->pt.x, hs->pt.y); break;     // caseD_204
    case WM_RBUTTONUP:     button_event(BTN_RIGHT, false, REC_UP, g_LastRight, g_RightRelease, Q_RIGHT_UP, (int16_t)hs->pt.x, (int16_t)hs->pt.y); break; // caseD_205
    case WM_RBUTTONDBLCLK: button_event(BTN_RIGHT, true, REC_DOUBLE, g_LastRight, g_RightDouble, Q_RIGHT_DBL, (int16_t)hs->pt.x, (int16_t)hs->pt.y); break; // caseD_206
    case WM_MBUTTONDOWN:   FM_MiddleDown(hs->pt.x, hs->pt.y); break;    // caseD_207 (CALL 0x004e1430, fnctx pack)
    case WM_MBUTTONUP:     button_event(BTN_MIDDLE, false, REC_UP, g_LastMiddle, g_MiddleRelease, Q_MIDDLE_UP, (int16_t)hs->pt.x, (int16_t)hs->pt.y); break; // caseD_208
    case WM_MBUTTONDBLCLK: FM_MiddleDouble(hs->pt.x, hs->pt.y); break;  // caseD_209 (CALL 0x004e14e0, fnctx pack)
    default: break;                                               // JA 0x004e1231
    }
}
RE_REPLACE(0x4e0ec0, FM_RecordMouseEvent, "fastmouse");


// ---------------------------------------------------------------------------------------------
// Button-down helpers.  __stdcall(x, y), RET 0x8.  (The caller zeroes ECX; it is not an argument.)
// Set the button bit in the live record, store (x, y) in it, store a "down" record (type 1,
// live modifiers, x, y) in the button's last-event record, copy it into the press accumulator
// only if the accumulator is still empty (first press of the frame wins) and queue the event.
// ---------------------------------------------------------------------------------------------
// 0x4e12d0 __stdcall RET 0x8: left button down, press accumulator 0x5eed98, queue code 0x11
void __stdcall FM_LeftDown(int x, int y) { button_down(BTN_LEFT, Q_LEFT_DOWN, g_AccLeft, g_LastLeft, x, y); }
RE_REPLACE(0x4e12d0, FM_LeftDown, "fastmouse");
// 0x4e1380 __stdcall RET 0x8: right button down, press accumulator 0x5eed80, queue code 0x21
void __stdcall FM_RightDown(int x, int y) { button_down(BTN_RIGHT, Q_RIGHT_DOWN, g_AccRight, g_LastRight, x, y); }
RE_REPLACE(0x4e1380, FM_RightDown, "fastmouse");
// 0x4e1430 __stdcall RET 0x8: middle button down, press accumulator 0x5ee6f0, queue code 0x41
void __stdcall FM_MiddleDown(int x, int y) { button_down(BTN_MIDDLE, Q_MIDDLE_DOWN, g_AccMiddle, g_LastMiddle, x, y); }
RE_REPLACE(0x4e1430, FM_MiddleDown, "fastmouse");

// 0x4e14e0 __stdcall RET 0x8: middle button double-click.  Sets the middle bit, stores x/y in the
// live record, last-event record = {4, mods, x, y}, double accumulator (0x5ee6fc) = {mods, x, y}
// unconditionally, queues 0x44.
// BUG (original): the double accumulator's Y word (0x5ee700) is given X, not Y - the same typo as
// the release accumulators above. FIX: store y.
void __stdcall FM_MiddleDouble(int ix, int iy)
{
    int16_t x = (int16_t)ix, y = (int16_t)iy;
    g_MouseLive.type |= BTN_MIDDLE;
    uint8_t mods = g_MouseLive.mods;
    g_AccMiddle.dbl.mods = mods;
    g_MouseLive.x = x;
    g_MouseLive.y = y;
    g_LastMiddle.type = REC_DOUBLE;
    g_LastMiddle.mods = mods;
    g_LastMiddle.x = x;
    g_LastMiddle.y = y;
    g_AccMiddle.dbl.x = x;
    g_AccMiddle.dbl.y = y;
    queue_event(Q_MIDDLE_DBL, mods, x, y);
}
RE_REPLACE(0x4e14e0, FM_MiddleDouble, "fastmouse");

// 0x4e1260 __cdecl (no args), void: refresh live modifier byte 0x5ee771 from the key-state tables
// via 0x4e09e0 (__stdcall(key, byte *down, byte *, byte *), RET 0x10).  Start 1; Shift (0x10)
// down -> 0x81; Alt (0x12) down -> |0x40; Ctrl (0x11) down -> |0x20.  EBX/ECX preserved/unused.
void FM_UpdateModifiers()
{
    typedef void(__stdcall * KeyFn)(int key, uint8_t *down, uint8_t *a, uint8_t *b);
    KeyFn key = RE_FUNC(KeyFn, 0x4e09e0);
    uint8_t v = 1, down = 0;
    key(0x10, &down, 0, 0);
    if (down) v = 0x81;
    key(0x12, &down, 0, 0);
    if (down) v |= 0x40;
    key(0x11, &down, 0, 0);
    if (down) v |= 0x20;
    g_MouseLive.mods = v;
}
RE_REPLACE(0x4e1260, FM_UpdateModifiers, "fastmouse");

// 0x4e1580 __thiscall(uint32_t *frameStamp) = __fastcall(this, edx), plain RET, void.
// Per-frame snapshot.  Only if *this == g_MouseFrame_5eedc0 (0x5eedc0): copy the three 18-byte
// accumulators to the snapshots (L 0x5eed98->0x5ee710, R 0x5eed80->0x5ee730, M 0x5ee6f0->0x5ee750),
// bump the counter, clear the press word of each accumulator and re-seed it from the last-down
// record if the button is still held and a release was recorded; then clear every release and
// double word.  Finally *this = g_MouseFrame_5eedc0 (also when the stamps differed: just resync).
// QUIRK: only the .mods word is cleared; stale x/y stay. The press re-seed uses the last-DOWN
// record even when the release came after it, so a held button repeats its press next frame.
void __fastcall FM_FrameSnapshot(uint32_t *self, void *)
{
    uint32_t counter = g_MouseFrame_5eedc0;
    if (*self == counter) {
        counter++;
        g_SnapLeft = g_AccLeft;
        g_SnapRight = g_AccRight;
        g_SnapMiddle = g_AccMiddle;
        g_MouseFrame_5eedc0 = counter;
        g_AccLeft.press.mods = 0;
        snap_reseed(g_AccLeft, g_LastLeft);
        g_AccLeft.release.mods = 0;
        g_AccLeft.dbl.mods = 0;
        g_AccRight.press.mods = 0;
        snap_reseed(g_AccRight, g_LastRight);
        g_AccRight.release.mods = 0;
        g_AccRight.dbl.mods = 0;
        g_AccMiddle.press.mods = 0;
        snap_reseed(g_AccMiddle, g_LastMiddle);
        g_AccMiddle.release.mods = 0;
        g_AccMiddle.dbl.mods = 0;
    }
    *self = counter;
}
RE_REPLACE(0x4e1580, FM_FrameSnapshot, "fastmouse");

// 0x4e1730 / 0x4e1740 / 0x4e1750 __cdecl, no args: live button state, returns live.type & 0x10 / 0x20 / 0x40
int FM_IsLeftDown()   { return g_MouseLive.type & BTN_LEFT; }
int FM_IsRightDown()  { return g_MouseLive.type & BTN_RIGHT; }
int FM_IsMiddleDown() { return g_MouseLive.type & BTN_MIDDLE; }
RE_REPLACE(0x4e1730, FM_IsLeftDown, "fastmouse");
RE_REPLACE(0x4e1740, FM_IsRightDown, "fastmouse");
RE_REPLACE(0x4e1750, FM_IsMiddleDown, "fastmouse");

// Snapshot getters, all __stdcall(uint32_t *mods, int *x, int *y), RET 0xc.  Each out pointer may
// be NULL.  mods = snapshot mods & 0xe0 (shift/ctrl/alt bits), x/y sign-extended words.  Return
// value = snapshot mods & 1 (nonzero = an event of that kind happened in the last frame).
// 0x4e1760 left press (0x5ee710)    0x4e17b0 middle press (0x5ee750)   0x4e1800 right press (0x5ee730)
// 0x4e1850 left release (0x5ee716)  0x4e18a0 middle release (0x5ee756) 0x4e18f0 right release (0x5ee736)
int __stdcall FM_GetLeftPress(uint32_t *m, int32_t *x, int32_t *y)      { return snap_get(g_SnapLeft.press, m, x, y); }
int __stdcall FM_GetMiddlePress(uint32_t *m, int32_t *x, int32_t *y)    { return snap_get(g_SnapMiddle.press, m, x, y); }
int __stdcall FM_GetRightPress(uint32_t *m, int32_t *x, int32_t *y)     { return snap_get(g_SnapRight.press, m, x, y); }
int __stdcall FM_GetLeftRelease(uint32_t *m, int32_t *x, int32_t *y)    { return snap_get(g_SnapLeft.release, m, x, y); }
int __stdcall FM_GetMiddleRelease(uint32_t *m, int32_t *x, int32_t *y)  { return snap_get(g_SnapMiddle.release, m, x, y); }
int __stdcall FM_GetRightRelease(uint32_t *m, int32_t *x, int32_t *y)   { return snap_get(g_SnapRight.release, m, x, y); }
RE_REPLACE(0x4e1760, FM_GetLeftPress, "fastmouse");
RE_REPLACE(0x4e17b0, FM_GetMiddlePress, "fastmouse");
RE_REPLACE(0x4e1800, FM_GetRightPress, "fastmouse");
RE_REPLACE(0x4e1850, FM_GetLeftRelease, "fastmouse");
RE_REPLACE(0x4e18a0, FM_GetMiddleRelease, "fastmouse");
RE_REPLACE(0x4e18f0, FM_GetRightRelease, "fastmouse");

// 0x4e1940 __stdcall(MouseRec *out, uint8_t filter), RET 0x8, returns 1/0: pop the next queue
// event matching filter (filter & 0x70 = button mask, filter & 7 = record type mask).
// Non-matching events are consumed (read index advances) until a match or the queue is empty.
int __stdcall FM_PopEvent(MouseRec *out, uint8_t filter)
{
    uint8_t btn = filter & 0x70, typ = filter & 7;
    if (g_MouseQueueWrite_5ee724 == g_MouseQueueRead_5eedb4)
        return 0;
    for (;;) {
        const MouseRec &e = g_EventQueue[g_MouseQueueRead_5eedb4];
        if ((e.type & btn) && (e.type & typ)) {
            *out = e;
            g_MouseQueueRead_5eedb4++;
            return 1;
        }
        g_MouseQueueRead_5eedb4++;
        if (g_MouseQueueWrite_5ee724 == g_MouseQueueRead_5eedb4)
            return 0;
    }
}
RE_REPLACE(0x4e1940, FM_PopEvent, "fastmouse");

// 0x4e19e0 __cdecl, no args, plain RET 0x4e1a4a (EAX=0 from the XOR at 0x4e1a0c): ClearMouse.
// Discards all queued events (read index = write index: the byte loop 0x4e19eb-0x4e1a07 with its
// dead XOR DL,DL / TEST pairs just advances the read byte until it equals the write byte).
// All four records become {type 0, mods 1, x 0, y 0}.  live first: MOV [0x5ee770],EAX zeroes
// type/mods/x (0x4e1a0e), MOV byte [0x5ee771],1 sets live.mods (0x4e1a13), MOV [0x5ee774],AX
// zeroes y (0x4e1a20); the load MOV ECX,[0x5ee770] at 0x4e1a1a happens AFTER the mods-byte
// store, so ECX = 0x00000100 (AX stays 0 from the XOR at 0x4e1a0c).  The last records are
// written from ECX/AX: lastM 0x5ee768 (0x4e1a26/0x4e1a2c), lastL 0x5ee708 (0x4e1a32/0x4e1a38),
// lastR 0x5ee6d8 (0x4e1a3e/0x4e1a44) - each mods byte (0x5ee769/0x5ee709/0x5ee6d9) gets 1,
// exactly like live.  (The self-test for 0x004e19e0 caught a build of this function that
// wrongly cleared the last records' mods; the ECX reload order above is why they are 1.)
// QUIRK: the click accumulators and snapshots are NOT cleared.
int FM_ClearMouse()
{
    g_MouseQueueRead_5eedb4 = g_MouseQueueWrite_5ee724;
    MouseRec blank = {0, 1, 0, 0};
    g_MouseLive = blank;
    g_LastMiddle = blank;
    g_LastRight = blank;
    g_LastLeft = blank;
    return 0;
}
RE_REPLACE(0x4e19e0, FM_ClearMouse, "fastmouse");

// 0x4e0e70 __stdcall(int code, WPARAM wParam, LPARAM lParam), RET 0xc: WH_MOUSE hook.  If code == 0
// and the API at IAT slot 0x600758 (ScreenToClient-style, stdcall(hwnd = hs->hwnd, &hs->pt))
// succeeds, call RecordMouseEvent(msg = wParam, hs).  Always chains with the API at slot 0x60076c
// (CallNextHookEx-style) using hook handle 0x5eedb8 and returns its result.
LRESULT __stdcall FM_MouseHook(int code, WPARAM wParam, LPARAM lParam)
{
    MOUSEHOOKSTRUCT *hs = (MOUSEHOOKSTRUCT *)lParam;
    if (code == 0) {
        // M126a: direct ScreenToClient through our own user32 import. The original
        // passed the MOUSEHOOKSTRUCT * itself (its first field is the POINT that the
        // API writes; typedef ToClientFn took MOUSEHOOKSTRUCT * at the slot).
        if (ScreenToClient(hs->hwnd, (LPPOINT)hs))
            FM_RecordMouseEvent((UINT)wParam, hs);
    }
    return CallNextHookEx(g_MouseHook, code, wParam, lParam);
}
RE_REPLACE(0x4e0e70, FM_MouseHook, "fastmouse");
