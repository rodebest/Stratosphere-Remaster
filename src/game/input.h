// Joystick + text-input structures and original-callee declarations (M034 chunk 1,
// 0x004e3c30..0x004e3f10). Layouts and COM vtable slots verified against
// decomp/strat_all.asm session 44: every field offset below was seen as a load/store
// in the asm of the five rebuilt functions; callee RET n / slot offsets re-checked at
// every call site. Names are canonical (one name per VA across src/ and the replies).
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <windows.h>
#include "../data/globals.h"   // D5: the key-state/joystick globals named here (g_KeyCur_5ee1a0, g_AltInputLive, ...)
#include "strat.h"
#include "cursor.h"   // IDirectInputA, DirectInputCreateA_Thunk (M126a: our dinput proxy export), COM_Release

struct IDirectInputDevice2A;

// DirectInput DIDEVCAPS (0x2c bytes; copied from g_DIJoystickDevCaps 11 dwords at 0x004e3cd0..)
struct StratDIDEVCAPS {
    uint32_t dwSize;                // +0x00
    uint32_t dwFlags;               // +0x04
    uint32_t dwDevType;             // +0x08
    uint32_t dwAxes;                // +0x0c
    uint32_t dwButtons;             // +0x10
    uint32_t dwPOVs;                // +0x14
    uint32_t dwFFSamplePeriod;      // +0x18
    uint32_t dwFFMinTimeResolution; // +0x1c
    uint32_t dwFirmwareRevision;    // +0x20
    uint32_t dwHardwareRevision;    // +0x24
    uint32_t dwFFDriverVersion;     // +0x28
};
static_assert(sizeof(StratDIDEVCAPS) == 0x2c, "StratDIDEVCAPS size");

// DirectInput DIJOYSTATE (0x50 bytes; GetDeviceState cb at 0x004e3d0e = 0x50.
// Poll maps lX = buffer+0x00, lY = buffer+0x04 (asm ESP+0x0c/+0x10),
// rgdwPOV[0] = buffer+0x20, rgbButtons[0..3] = buffer+0x30).
struct StratDIJOYSTATE {
    int32_t  lX;             // +0x00
    int32_t  lY;             // +0x04
    int32_t  lZ;             // +0x08
    int32_t  lRx;            // +0x0c
    int32_t  lRy;            // +0x10
    int32_t  lRz;            // +0x14
    int32_t  rglSlider[2];   // +0x18
    uint32_t rgdwPOV[4];     // +0x20
    uint8_t  rgbButtons[32]; // +0x30
};
static_assert(offsetof(StratDIJOYSTATE, rgdwPOV) == 0x20, "rgdwPOV offset");
static_assert(offsetof(StratDIJOYSTATE, rgbButtons) == 0x30, "rgbButtons offset");
static_assert(sizeof(StratDIJOYSTATE) == 0x50, "StratDIJOYSTATE size");

// DirectInput joystick wrapper (0x3c bytes; used by 0x004e3c30/0x004e3cb0/0x004e3ce0)
struct CJoystickInput {
    uint8_t              bEnabled;              // +0x00
    uint8_t              pad_01[3];             // +0x01
    IDirectInputDevice2A *pDevice;              // +0x04
    uint32_t             dwPrevState;           // +0x08
    uint32_t             dwCurrentState;        // +0x0c
    StratDIDEVCAPS       devCaps;               // +0x10 (dwPOVs tested at +0x24)
};
static_assert(offsetof(CJoystickInput, bEnabled)       == 0x00, "bEnabled offset");
static_assert(offsetof(CJoystickInput, pDevice)        == 0x04, "pDevice offset");
static_assert(offsetof(CJoystickInput, dwPrevState)    == 0x08, "dwPrevState offset");
static_assert(offsetof(CJoystickInput, dwCurrentState) == 0x0c, "dwCurrentState offset");
static_assert(offsetof(CJoystickInput, devCaps)        == 0x10, "devCaps offset");
static_assert(offsetof(CJoystickInput, devCaps.dwPOVs) == 0x24, "devCaps.dwPOVs offset");
static_assert(sizeof(CJoystickInput) == 0x3c, "CJoystickInput size");

// Keyboard text input buffer (0x1c bytes, vtable at 0x0053d748; ctor 0x004e3e80/dtor 0x004e3f10)
struct CTextInputBuffer {
    void    *vtable;          // +0x00
    uint8_t bActive;          // +0x04
    uint8_t bModified;        // +0x05
    uint16_t nCapacity;       // +0x06 (buffer allocated nCapacity+1 bytes)
    uint16_t nLastCharIndex;  // +0x08
    uint16_t nCursorPos;      // +0x0a
    uint16_t nMaxIndex;       // +0x0c (= nCapacity - 1, wraps at 0)
    int8_t  cMinChar;         // +0x0e
    int8_t  cMaxChar;         // +0x0f
    void    *pCharListener;   // +0x10
    void    *pKeyListener;    // +0x14
    char    *pBuffer;         // +0x18
};
static_assert(offsetof(CTextInputBuffer, vtable)         == 0x00, "vtable offset");
static_assert(offsetof(CTextInputBuffer, bActive)        == 0x04, "bActive offset");
static_assert(offsetof(CTextInputBuffer, bModified)      == 0x05, "bModified offset");
static_assert(offsetof(CTextInputBuffer, nCapacity)      == 0x06, "nCapacity offset");
static_assert(offsetof(CTextInputBuffer, nLastCharIndex) == 0x08, "nLastCharIndex offset");
static_assert(offsetof(CTextInputBuffer, nCursorPos)     == 0x0a, "nCursorPos offset");
static_assert(offsetof(CTextInputBuffer, nMaxIndex)      == 0x0c, "nMaxIndex offset");
static_assert(offsetof(CTextInputBuffer, cMinChar)       == 0x0e, "cMinChar offset");
static_assert(offsetof(CTextInputBuffer, cMaxChar)       == 0x0f, "cMaxChar offset");
static_assert(offsetof(CTextInputBuffer, pCharListener)  == 0x10, "pCharListener offset");
static_assert(offsetof(CTextInputBuffer, pKeyListener)   == 0x14, "pKeyListener offset");
static_assert(offsetof(CTextInputBuffer, pBuffer)        == 0x18, "pBuffer offset");
static_assert(sizeof(CTextInputBuffer) == 0x1c, "CTextInputBuffer size");

// ---- Globals used in this batch: D5 moved them all to src/data/globals.h (included
// above) ----  (data verified in the asm of 0x004e3c30..; g_CTextInputBuffer_Vtable
// ctor/dtor store at +0x00; g_pDIJoystickDevice written by the enum callback 0x004e39e0;
// g_DIJoystickDevCaps type StratDIDEVCAPS below; g_hJoystickWnd stores hWnd.)

// ---- Key-state globals, chunk 2: every address is verified in the asm of
// 0x004e46e0 / 0x004e4780 / 0x004e4830 (256-byte tables), and all of them now have a
// canonical name in src/data/globals.h (D5). CInputMapper_UpdateMappedKeyTable
// (0x004e46e0) rebuilds g_MappedKeyStateTable (0x005b75e8) every frame
// (@0x004e46e2..0x004e46fc: MOV CL,[EAX+0x5eeeb0] = g_ActiveKeymap; MOV DL,[ECX+0x5ee1a0]
// = g_KeyCur_5ee1a0; MOV [EAX+0x5b75e7],DL with EAX 1..0x100), forces mapped[1]/[2]/[4]
// from the software cursor manager (@0x004e46fe MOV EAX,[0x00574be0] =
// g_pSoftwareCursorManager; TEST; reads [EAX+0x158/159/15a], NEG/SBB/AND 0x80 -> 0x80 or
// 0x00) and shifts the 4-entry alternate-buffer history (@0x004e4752: prev =
// g_AltInputFramePrev(0x5eefec) = curr = g_AltInputFrameCurr(0x5eefe8); curr =
// g_AltInputLive(0x5eefdc)) while g_bUseAltInputBuffer(0x5eeffc) != 0. Latches:
// pressed = g_KeyAccPrev_5ee4b8 @0x004e47d8, released = g_KeyAcc_5ee3b8 @0x004e4892,
// mask = g_KeyPrev_5ee5c0 @0x004e47ce; the "5th table" Input_ProcessGameHotkeys 0x004e4c80
// zeroes [0x005ee0bb] is g_KeyLive_5ee0a0[0x1b]. ----

// ---- Callees outside this batch ----
// DIDEVICEENUMCALLBACK passed to IDirectInputA::EnumDevices by 0x004e3c30 (0x004e39e0).
// M128-fix-7 (session 314): 0x004e39e0 is a LAB_ sub-block, so no hook can exist there;
// the pointer used at the EnumDevices call site is the macro kDIJoystick_EnumDevicesCallback,
// defined in src/game/input.cpp for BOTH builds (proxy = the original VA, standalone = the
// body rebuilt there).  The old macro name DIJoystick_EnumDevicesCallback is now the name of
// the standalone function, so it is not defined as a macro anywhere.

// ---- COM vtable call helpers (original calls through lpVtbl in C form:
// PUSH this, args..., CALL [obj->vtable + off]; callee pops, i.e. __stdcall) ----
static inline HRESULT DInput_EnumDevices(IDirectInputA *p, DWORD dwFlags, void *lpCallback, void *pvRef, DWORD dwFlags2) {
    return ((HRESULT (__stdcall *)(IDirectInputA *, DWORD, void *, void *, DWORD))(*(void ***)p)[0x10 / 4])(p, dwFlags, lpCallback, pvRef, dwFlags2);
}
static inline HRESULT DIDev2_Acquire(IDirectInputDevice2A *p) {
    return ((HRESULT (__stdcall *)(IDirectInputDevice2A *))(*(void ***)p)[0x1c / 4])(p);
}
static inline HRESULT DIDev2_Unacquire(IDirectInputDevice2A *p) {
    return ((HRESULT (__stdcall *)(IDirectInputDevice2A *))(*(void ***)p)[0x20 / 4])(p);
}
static inline HRESULT DIDev2_GetDeviceState(IDirectInputDevice2A *p, DWORD cbData, void *lpvData) {
    return ((HRESULT (__stdcall *)(IDirectInputDevice2A *, DWORD, void *))(*(void ***)p)[0x24 / 4])(p, cbData, lpvData);
}
static inline HRESULT DIDev2_Poll(IDirectInputDevice2A *p) {
    return ((HRESULT (__stdcall *)(IDirectInputDevice2A *))(*(void ***)p)[0x64 / 4])(p);
}

// ---- Functions rebuilt in this batch (src/game/input.cpp) ----
void __attribute__((thiscall)) CJoystickInput_InitializeDirectInputJoystick(CJoystickInput *self, HINSTANCE hinst, HWND hWnd);
void __attribute__((thiscall)) CJoystickInput_Shutdown(CJoystickInput *self);
void __attribute__((thiscall)) CJoystickInput_PollJoystickState(CJoystickInput *self);
CTextInputBuffer *__attribute__((thiscall)) CTextInputBuffer_ctor(CTextInputBuffer *self, uint16_t nCapacity, int8_t cMinChar, int8_t cMaxChar);
void __attribute__((thiscall)) CTextInputBuffer_dtor(CTextInputBuffer *self);

// chunk 2 (session 45): rest of CTextInputBuffer + CInputMapper key-state functions
void __attribute__((thiscall)) CTextInputBuffer_Clear(CTextInputBuffer *self);
void __attribute__((thiscall)) CTextInputBuffer_SetMaxLength(CTextInputBuffer *self, uint16_t nMaxIndex);
void __attribute__((thiscall)) CTextInputBuffer_OnCharInput(CTextInputBuffer *self, int ch);
void __attribute__((thiscall)) CTextInputBuffer_OnSpecialKeyInput(CTextInputBuffer *self, int vkCode);
void __attribute__((thiscall)) CTextInputBuffer_OverwriteStringAt(CTextInputBuffer *self, uint16_t nStartPos, const char *szText);
void __attribute__((thiscall)) CTextInputBuffer_SetCharCallback(CTextInputBuffer *self, void *pCallback);
void __attribute__((thiscall)) CTextInputBuffer_SetKeyCallback(CTextInputBuffer *self, void *pCallback);
// 0x004e4320/0x004e4330 GetCharCallback/GetKeyCallback: 4-byte fns hooked under check_hooks
// rule (b) (W7 owner decision) with a 5-byte sig over the entry + first 0x90 pad byte - see
// the W7 evidence note in input.cpp (M123b).
void *__attribute__((thiscall)) CTextInputBuffer_GetCharCallback(CTextInputBuffer *self);
void *__attribute__((thiscall)) CTextInputBuffer_GetKeyCallback(CTextInputBuffer *self);
void __cdecl CInputMapper_UpdateMappedKeyTable(void);
uint32_t __attribute__((fastcall)) CInputMapper_WasKeyPressed(uint8_t nKey, int bUseRemap);
uint32_t __attribute__((fastcall)) CInputMapper_WasKeyReleased(uint8_t nKey, int bUseRemap);
uint32_t __attribute__((fastcall)) CInputMapper_IsKeyDown(uint8_t nKey, int bUseRemap);
