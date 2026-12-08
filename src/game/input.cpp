// M034 chunk 1 (session 44): DirectInput joystick wrapper and CTextInputBuffer
// ctor/dtor. Bodies verified line-by-line against decomp/strat_all.asm this session;
// every field offset and vtable slot named in src/game/input.h was seen as a
// load/store in the asm of these five functions.
// FILE: src/game/input.cpp
#include "strat.h"
#include "input.h"

#ifdef STRAT_STANDALONE
// ---------------------------------------------------------------------------
// M128-fix-7 (session 314): the DIDEVICEENUMCALLBACK at 0x004e39e0
// (0x004e39e0..0x004e3c2a), rebuilt for the standalone exe only.  It is a LAB_
// sub-block (no entry in decomp/functions.tsv), so check_hooks.py rule (a) forbids
// a hook: in the proxy DLL the call sites pass the ORIGINAL VA and the 1998 code runs
// (A/B); build/strat_re.exe has no code there - .o_resv reserves 0x00401000..0x0053afff
// with zeroes - so the standalone build passes this body.  Asm read THIS session:
// the pack's asm.py dump (0x004e39e0..0x004e3ae1) plus two continuations
// (asm.py 0x004e3ae1, asm.py 0x004e3b9f), which cover the body to its RET.
//
// Calling convention: __stdcall, RET 0x8 (0x004e3a0c / 0x004e3a36 / ... / 0x004e3c2a
// all `RET 0x8`) => (LPCDIDEVICEINSTANCEA lpddi, LPVOID pvRef) - DIDEVICEENUMCALLBACK.
// The caller 0x004e3c30 (rebuilt: CJoystickInput_InitializeDirectInputJoystick) passes
// dwFlags 4 = DIDEVTYPE_JOYSTICK, this VA, pvRef = the pDI itself and 1
// (0x004e3c66-0x004e3c73 `PUSH 1/500/4/e0394e00/500 + CALL [ECX+0x10]`).
// Frame: SUB ESP,0x2c (0x004e39e0) + PUSH ESI/EDI (0x004e39eb/0x004e39ee); ESI = 0x10 and
// EDI = 1 from 0x004e3abb/0x004e3ac0 on.  The callback OVERWRITES its own pvRef stack
// slot through the CreateDevice out-parameter (0x004e39e7 LEA EDX,[ESP+0x34] with
// ESP = E0-0x2c -> the arg2 slot at E0+8; PUSH EDX at 0x004e39f1) and reloads the
// device from that slot before every later step (`MOV EAX,[ESP+0x3c]` with
// ESP = E0-0x34) - reproduced by the local `dev` below.
//
// Every `CALL dword ptr [ECX+off]` is a vtable call (__stdcall, `this` pushed last).
// The SLOT NUMBERS below are the asm's offsets; the method names are NOT claimed -
// this game's IDirectInputDevice vtable does not follow the documented order
// (src/game/input.h pins Acquire at +0x1c, Unacquire +0x20, GetDeviceState +0x24 and
// Poll +0x64 from the call sites), so the slots are called as observed.  Only
// pDI->vtable[0x0c/4] is identifiable (IDirectInputA::CreateDevice, cf. the
// EnumDevices helper at index 0x10/4 in input.h).
//
//   0x004e39e3-0x004e3a0c  Vt3(pDI, 0x0c, lpddi + 4, &dev, 0)   CreateDevice of THIS
//       device (lpddi+4 = DIDEVICEINSTANCEA::guidInstance, the 4-byte dwSize first);
//       hr != 0 -> return 1 (keep enumerating)
//   0x004e3a0f-0x004e3a36  Vt1(dev, 0x2c, &kDiFmtHdr_00537bc0);  hr != 0 -> Release, 1
//   0x004e3a39-0x004e3a60  Vt2(dev, 0x34, g_hJoystickWnd, 6);   hr != 0 -> Release, 1
//       (0x004e3a39 MOV EDX,[0x005eee6c]; 0x004e3a41 PUSH 0x6; 0x004e3a43 PUSH EDX)
//   0x004e3a63-0x004e3a94  caps.dwSize = 0x2c (0x004e3a67), Vt1(dev, 0x0c, &caps);
//       hr != 0 -> Release, 1
//   0x004e3a97-0x004e3ab4  (unsigned)caps.dwAxes < 2 -> Release, 1
//       (0x004e3a97 CMP [0x005eee0c],0x2 / 0x004e3a9e JNC 0x004e3ab7: >= 2 proceeds)
//   0x004e3ab7-0x004e3b0f  Vt2(dev, 0x18, 4, {0x18,0x10,0,1,0xfffffc18,0x3e8});
//       hr != 0 -> Release and return 0 (STOP) - note 0, not 1
//   0x004e3b12-0x004e3b58  Vt2(dev, 0x18, 5, {0x14,0x10,0,1,0x1388});   fail -> 0
//   0x004e3b5b-0x004e3bf2  Vt2(dev, 0x18, 4, {0x18,0x10,4,1,0xfffffc18,0x3e8}); fail -> 0
//   0x004e3bac-0x004e3bf2  Vt2(dev, 0x18, 5, {0x14,0x10,4,1,0x1388});   fail -> 0
//       (the six/four dwords above are the frame stores at 0x004e3ac5-0x004e3af1,
//        0x004e3b20-0x004e3b3c, 0x004e3b63-0x004e3b83, 0x004e3bba-0x004e3bd2;
//        the value order follows the pushes: PUSH EDX/ECX (the struct), PUSH n,
//        PUSH EAX(this), so the args are (dev, n, &struct))
//   0x004e3bf5-0x004e3c2a  g_pDIJoystickDevice = 0 (0x004e3bf9);
//       hr = Vt2(dev, 0x00, (void *)0x0053ba60, &g_pDIJoystickDevice);
//       0x004e3c03 PUSH 0x5eedf8 / 0x004e3c08 PUSH 0x53ba60 / 0x004e3c0f PUSH EAX);
//       Release(dev); return (hr < 0) ? 1 : 0 (0x004e3c1e XOR EAX, 0x004e3c21 TEST
//       ESI,ESI, 0x004e3c23 SETL AL - signed test)
//
// .rdata constants: 0x0053ba60 (the interface GUID, 16 bytes read with Ghidra
// read_memory this session: 5944e682-c92e-11cf-bfc7-444553540000) lies INSIDE the
// .o_rdata mirror (0x0053b000..0x0053eb65), so its VA is valid in the standalone exe
// and is used directly.  0x00537bc0 and 0x00537900 are inside the 1998 CODE range
// (strat.exe .text = 0x00401000..0x0053abe0: read as data, then 0xCC padding, then the
// next function at 0x00537bd8), which build/strat_re.exe keeps as the zero-filled
// .o_resv reservation - so their bytes are embedded below.  scratch/tmp.py of this
// session copied them out of original/strat.exe; the only fixup is the header's +0x14
// pointer, re-pointed at the embedded table.  Every name pointer inside the table
// (0x0053ba90..0x0053bb20) is in the mirrored .rdata and stays a raw VA.
//
// No self-test is possible for this body: the harness has no hook to compare against
// (no RE_REPLACE at a LAB_ VA) and it talks to real DirectInput.

// 0x00537900: 44 records x 16 bytes {pGuid, dataOffset, type, bits}, the object-format
// array.  Observed values: records 0-7 type 0x80ffff03 at offsets 0x00..0x1c, records
// 8-11 type 0x80ffff10 at 0x20..0x2c, records 12-43 type 0x80ffff0c at 0x30..0x4f -
// which are exactly the StratDIJOYSTATE fields (input.h:36: lX..lRz, rglSlider,
// rgdwPOV[4], rgbButtons[32]) with the DIDFT_AXIS / DIDFT_POV / DIDFT_BUTTON low bytes
// (that DIDFT reading is an interpretation, the dwords themselves are the image's).
// The first dword of the first 12 records is a pointer to a 16-byte GUID in the .rdata
// mirror (0x0053ba90, 0x0053baa0, ...; Ghidra read_memory at 0x0053ba90 this session
// shows {a36d02e0-c9f3-11cf-bfc7-444553540000} and, 16 bytes later, the same with
// Data1 = a36d02e1 - an increasing sequence, not strings).  They stay raw VAs: that
// range IS mirrored by .o_rdata in the standalone exe.
static const uint32_t kDiObjFmt_00537900[44][4] = {
    { 0x0053ba90, 0x00000000, 0x80ffff03, 0x00000100 },
    { 0x0053baa0, 0x00000004, 0x80ffff03, 0x00000100 },
    { 0x0053bab0, 0x00000008, 0x80ffff03, 0x00000100 },
    { 0x0053bac0, 0x0000000c, 0x80ffff03, 0x00000100 },
    { 0x0053bad0, 0x00000010, 0x80ffff03, 0x00000100 },
    { 0x0053bae0, 0x00000014, 0x80ffff03, 0x00000100 },
    { 0x0053baf0, 0x00000018, 0x80ffff03, 0x00000100 },
    { 0x0053baf0, 0x0000001c, 0x80ffff03, 0x00000100 },
    { 0x0053bb20, 0x00000020, 0x80ffff10, 0x00000000 },
    { 0x0053bb20, 0x00000024, 0x80ffff10, 0x00000000 },
    { 0x0053bb20, 0x00000028, 0x80ffff10, 0x00000000 },
    { 0x0053bb20, 0x0000002c, 0x80ffff10, 0x00000000 },
    { 0x00000000, 0x00000030, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000031, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000032, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000033, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000034, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000035, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000036, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000037, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000038, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000039, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000003a, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000003b, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000003c, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000003d, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000003e, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000003f, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000040, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000041, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000042, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000043, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000044, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000045, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000046, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000047, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000048, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x00000049, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000004a, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000004b, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000004c, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000004d, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000004e, 0x80ffff0c, 0x00000000 },
    { 0x00000000, 0x0000004f, 0x80ffff0c, 0x00000000 },
};

// 0x00537bc0: the 24-byte format header the 0x004e3a1b call passes.  Its last dword is
// the image's 0x00537900; in the standalone exe that address is zero-filled .o_resv, so
// it becomes the address of the copy above.
static const uint32_t kDiFmtHdr_00537bc0[6] = {
    0x00000018, 0x00000010, 0x00000001, 0x00000050, 0x0000002c,
    (uint32_t)(uintptr_t)&kDiObjFmt_00537900[0][0]
};

// Vtable call helpers: the slot offset in BYTES, as the asm writes it.
static inline int32_t Vt1(void *o, int off, void *a1) {
    return ((int32_t (__stdcall *)(void *, void *))(*(void ***)o)[off / 4])(o, a1);
}
static inline int32_t Vt2(void *o, int off, void *a1, void *a2) {
    return ((int32_t (__stdcall *)(void *, void *, void *))(*(void ***)o)[off / 4])(o, a1, a2);
}
static inline int32_t Vt3(void *o, int off, void *a1, void *a2, void *a3) {
    return ((int32_t (__stdcall *)(void *, void *, void *, void *))(*(void ***)o)[off / 4])(o, a1, a2, a3);
}
static inline void DevRelease(void *o) {   // vtable +0x08, `this` only (0x004e3a29 etc.)
    ((int32_t (__stdcall *)(void *))(*(void ***)o)[0x08 / 4])(o);
}

int32_t __stdcall DIJoystick_EnumDevicesCallback(void *lpddi, void *pvRef)
{
    void *dev = pvRef;                     // the original reloads the slot CreateDevice wrote
    int32_t hr = Vt3(pvRef, 0x0c, (char *)lpddi + 4, &dev, NULL);   // 0x004e39ef-0x004e39fb
    if (hr != 0) return 1;                                        // 0x004e39fe-0x004e3a0c
    hr = Vt1(dev, 0x2c, (void *)&kDiFmtHdr_00537bc0[0]);           // 0x004e3a0f-0x004e3a1b
    if (hr != 0) { DevRelease(dev); return 1; }                   // 0x004e3a26-0x004e3a36
    hr = Vt2(dev, 0x34, (void *)g_hJoystickWnd,                   // 0x004e3a39-0x004e3a45
               (void *)(uintptr_t)6);
    if (hr != 0) { DevRelease(dev); return 1; }                   // 0x004e3a4c-0x004e3a60
    g_DIJoystickDevCaps.dwSize = 0x2c;                            // 0x004e3a67
    hr = Vt1(dev, 0x0c, (void *)&g_DIJoystickDevCaps);            // 0x004e3a71-0x004e3a79
    if (hr != 0) { DevRelease(dev); return 1; }                   // 0x004e3a80-0x004e3a94
    if (g_DIJoystickDevCaps.dwAxes < 2) {                         // 0x004e3a97-0x004e3ab4
        DevRelease(dev);
        return 1;
    }
    // 0x004e3ac5-0x004e3af7: dwHow 0x10, dwFlags 1 (EDI), lMin 0xfffffc18, lMax 0x3e8
    const uint32_t rng1[6] = { 0x18, 0x10, 0, 1, 0xfffffc18, 0x3e8 };
    if (Vt2(dev, 0x18, (void *)(uintptr_t)4, (void *)&rng1[0]) != 0) {  // 0x004e3af3-0x004e3af7
        DevRelease(dev);                                             // 0x004e3b02-0x004e3b05
        return 0;                                                    // 0x004e3b08 XOR EAX
    }
    // 0x004e3b20-0x004e3b40
    const uint32_t dwd1[5] = { 0x14, 0x10, 0, 1, 0x1388 };
    if (Vt2(dev, 0x18, (void *)(uintptr_t)5, (void *)&dwd1[0]) != 0) {
        DevRelease(dev);
        return 0;
    }
    // 0x004e3b63-0x004e3b91: same size, dwType 4 instead of 0
    const uint32_t rng2[6] = { 0x18, 0x10, 4, 1, 0xfffffc18, 0x3e8 };
    if (Vt2(dev, 0x18, (void *)(uintptr_t)4, (void *)&rng2[0]) != 0) {
        DevRelease(dev);
        return 0;
    }
    // 0x004e3bba-0x004e3bda
    const uint32_t dwd2[5] = { 0x14, 0x10, 4, 1, 0x1388 };
    if (Vt2(dev, 0x18, (void *)(uintptr_t)5, (void *)&dwd2[0]) != 0) {
        DevRelease(dev);
        return 0;
    }
    g_pDIJoystickDevice = NULL;                                   // 0x004e3bf9
    hr = Vt2(dev, 0x00, (void *)0x0053ba60,                       // 0x004e3c03-0x004e3c10
               (void *)&g_pDIJoystickDevice);
    DevRelease(dev);                                              // 0x004e3c14-0x004e3c1b
    return hr < 0 ? 1 : 0;                                        // 0x004e3c21-0x004e3c23 SETL
}
#define kDIJoystick_EnumDevicesCallback ((void *)&DIJoystick_EnumDevicesCallback)
#else
#define kDIJoystick_EnumDevicesCallback RE_FUNC(void *, 0x004e39e0)
#endif
// 0x004e3c30: __thiscall(CJoystickInput *this, HINSTANCE hinst, HWND hWnd), RET 0x8.
// Stores g_hJoystickWnd, clears g_pDIJoystickDevice, DirectInputCreateA + EnumDevices
// (DIDEVTYPE_JOYSTICK=4, dwFlags=1, callback 0x004e39e0, ref = the pDI itself),
// Releases pDI, copies g_DIJoystickDevCaps (11 dwords) into devCaps and acquires the
// enumerated device. Ghidra misread the pDI reload at 0x004e3c76 as unaff_EDI; the
// asm reloads EAX from the reused argument slot and calls Release on it.
void __attribute__((thiscall)) CJoystickInput_InitializeDirectInputJoystick(
    CJoystickInput *self,
    HINSTANCE hinst,
    HWND hWnd)
{
    g_hJoystickWnd = hWnd;
    g_pDIJoystickDevice = NULL;

    IDirectInputA *pDI = NULL;
    if (DirectInputCreateA_Thunk(hinst, 0x0500, (void **)&pDI, NULL) == 0) {
        DInput_EnumDevices(pDI, 4, kDIJoystick_EnumDevicesCallback, pDI, 1);
        COM_Release(pDI);   // pDI reloaded from the stack slot at 0x004e3c76 (asm)
    }

    IDirectInputDevice2A *pDev = g_pDIJoystickDevice;
    self->pDevice = pDev;
    self->devCaps = g_DIJoystickDevCaps;   // 0xb-dword copy (0x2c bytes)
    if (pDev != NULL) {
        DIDev2_Acquire(pDev);
    }
}
RE_REPLACE_SIG(0x004e3c30, CJoystickInput_InitializeDirectInputJoystick, "input", "8b5424048b");

// 0x004e3cb0: __thiscall(CJoystickInput *this), RET 0. Unacquires (vtable +0x20) and
// releases (+0x08) the DirectInput joystick device, then clears +0x04.
void __attribute__((thiscall)) CJoystickInput_Shutdown(CJoystickInput *self)
{
    if (self->pDevice != NULL) {
        DIDev2_Unacquire(self->pDevice);
        COM_Release(self->pDevice);
        self->pDevice = NULL;
    }
}
RE_REPLACE_SIG(0x004e3cb0, CJoystickInput_Shutdown, "input", "568bf18b46");

// 0x004e3ce0: __thiscall(CJoystickInput *this), RET 0. Poll (vtable +0x64) +
// GetDeviceState (+0x24, 0x50-byte DIJOYSTATE) and map buttons/axes/POV to the
// dwCurrentState bitflags. Quirks reproduced: dwPrevState = dwCurrentState happens at
// ENTRY (0x004e3ce0..0x004e3ce8), a GetDeviceState failure re-acquires and zeroes
// dwCurrentState WITHOUT resetting dwPrevState, and the lY axis test in the
// button[2] block always runs (JLE at 0x004e3dc0 targets the lY test, not its end).
void __attribute__((thiscall)) CJoystickInput_PollJoystickState(CJoystickInput *self)
{
    self->dwPrevState = self->dwCurrentState;
    if (self->pDevice == NULL || self->bEnabled == 0) {
        self->dwCurrentState = 0;
        self->dwPrevState = 0;
        return;
    }

    DIDev2_Poll(self->pDevice);

    StratDIJOYSTATE joyState;
    if (DIDev2_GetDeviceState(self->pDevice, sizeof(StratDIJOYSTATE), &joyState) != 0) {
        if (self->pDevice != NULL) {
            DIDev2_Acquire(self->pDevice);
        }
        self->dwCurrentState = 0;
        return;
    }

    self->dwCurrentState = 0;

    int pressedCount = 0;
    for (int i = 0; i < 4; ++i) {
        if ((joyState.rgbButtons[i] & 0x80) != 0)
            ++pressedCount;
    }

    if (pressedCount == 1) {
        if ((joyState.rgbButtons[3] & 0x80) != 0)
            self->dwCurrentState = 0x10;          // assignment, not |=
        if ((joyState.rgbButtons[0] & 0x80) != 0)
            self->dwCurrentState |= 0x20;
    }

    int32_t lY = joyState.lY;
    int32_t lX = joyState.lX;

    if (pressedCount == 1 && (joyState.rgbButtons[1] & 0x80) != 0) {
        if (lX < 0)
            self->dwCurrentState |= 0x100;
        else if (lX > 0)
            self->dwCurrentState |= 0x200;
        if (lY < 0)
            self->dwCurrentState |= 0x400;
        else if (lY > 0)
            self->dwCurrentState |= 0x800;
    }

    if (pressedCount == 1 && (joyState.rgbButtons[2] & 0x80) != 0) {
        if (lX < 0)
            self->dwCurrentState |= 0x100;
        else if (lX > 0)
            self->dwCurrentState |= 0x200;
        if (lY < 0)
            self->dwCurrentState |= 0x40;
        else if (lY > 0)
            self->dwCurrentState |= 0x80;
    } else {
        if (lX < 0)
            self->dwCurrentState |= 0x04;
        else if (lX > 0)
            self->dwCurrentState |= 0x08;
        if (lY < 0)
            self->dwCurrentState |= 0x01;
        else if (lY > 0)
            self->dwCurrentState |= 0x02;
    }

    if (self->devCaps.dwPOVs > 0) {
        uint32_t pov = joyState.rgdwPOV[0];
        if ((uint16_t)pov != 0xFFFF) {
            if (pov == 0) {
                self->dwCurrentState |= 0x1000;
                return;
            }
            if (pov == 9000) {
                self->dwCurrentState |= 0x8000;
                return;
            }
            if (pov == 18000) {
                self->dwCurrentState |= 0x2000;
                return;
            }
            if (pov == 27000) {
                self->dwCurrentState |= 0x4000;
                return;
            }
        }
    }
}
RE_REPLACE_SIG(0x004e3ce0, CJoystickInput_PollJoystickState, "input", "83ec505356");

// 0x004e3e80: __thiscall(CTextInputBuffer *this, uint16_t nCapacity, int8_t cMinChar,
// int8_t cMaxChar), RET 0xc. Allocates nCapacity+1 bytes via Mem_Alloc (0x00523420,
// cdecl) and returns self in EAX (0x004e3efa; Ghidra omitted it).
CTextInputBuffer *__attribute__((thiscall)) CTextInputBuffer_ctor(
    CTextInputBuffer *self,
    uint16_t nCapacity,
    int8_t cMinChar,
    int8_t cMaxChar)
{
    self->nCapacity = nCapacity;
    self->vtable = g_CTextInputBuffer_Vtable;
    self->bActive = 0;
    self->pBuffer = (char *)Mem_Alloc((size_t)nCapacity + 1);

    // Zero bytes 0..nCapacity (loop @0x004e3eb8..0x004e3ecf, re-read THIS session like
    // CTextInputBuffer_Clear below): limit = nCapacity+1 as 32-bit (MOV DX,[ESI+6]
    // @0x004e3ec1 zero-extends, INC EDX @0x004e3ecc -> 1..0x10000, no wrap), store index
    // ECX copied to EAX @0x004e3ec5 and masked AND 0xffff @0x004e3ec7; nCapacity == 0xFFFF
    // loops forever (index 0..0xffff always < 0x10000). The session-44 comment claiming
    // a WORD wrap ("zeroes exactly one byte") was wrong; fixed 2026-11-01 after the T6
    // self-test of Clear exposed the same shape. Alloc size PUSHed at 0x004e3e9a is
    // likewise nCapacity+1 as 32-bit (0x10000 for nCapacity == 0xFFFF).
    {
        int32_t limit = (int32_t)((uint32_t)nCapacity + 1u);
        uint32_t ctr = 0;
        do {
            self->pBuffer[ctr & 0xffffu] = 0;
            ++ctr;
        } while ((int32_t)(ctr & 0xffffu) < limit);
    }

    self->nMaxIndex = nCapacity - 1;   // uint16 wrap when nCapacity == 0 (asm)
    self->nCursorPos = 0;
    self->nLastCharIndex = 0;
    self->cMinChar = cMinChar;
    self->cMaxChar = cMaxChar;
    self->pKeyListener = NULL;
    self->pCharListener = NULL;
    self->bModified = 0;
    return self;
}
RE_REPLACE_SIG(0x004e3e80, CTextInputBuffer_ctor, "input", "8b44240453");

// 0x004e3f10: __thiscall(CTextInputBuffer *this), RET 0. Re-stores the vtable, then
// frees pBuffer via Mem_Free (0x00523220, cdecl; caller pops at 0x004e3f26) and
// clears +0x18. The original loads the buffer pointer (0x004e3f13) BEFORE the vtable
// store (0x004e3f16).
void __attribute__((thiscall)) CTextInputBuffer_dtor(CTextInputBuffer *self)
{
    char *pBuffer = self->pBuffer;
    self->vtable = g_CTextInputBuffer_Vtable;
    if (pBuffer != NULL) {
        Mem_Free(pBuffer);
        self->pBuffer = NULL;
    }
}
RE_REPLACE_SIG(0x004e3f10, CTextInputBuffer_dtor, "input", "568bf18b46");

// ==================== M034 chunk 2 (session 45) ====================
// Rest of CTextInputBuffer (0x004e3f40..0x004e4330) and the three rebuilt CInputMapper
// key-state functions (0x004e46e0..0x004e4830). Every body below re-verified against
// decomp/strat_all.asm this session; 0x004e48e0 (IsKeyDown) is the last chunk-3 function.

// 0x004e3f40: __thiscall(CTextInputBuffer *this), RET 0. Zeroes the character buffer and
// resets cursor/last-char indices and the modified flag. Loop per the asm re-read THIS
// session (0x004e3f40..0x004e3f7b): the limit is nCapacity+1 as 32-bit (MOV AX,[ECX+6]
// zero-extends; INC EAX @0x004e3f48; re-derived every iteration by MOV SI,[ECX+6]
// @0x004e3f5a + INC ESI @0x004e3f65 - INC ESI is 32-bit, so the limit is 1..0x10000 and
// never wraps) while the STORE index is masked AND 0xffff (@0x004e3f60, EDX counter
// @0x004e3f53). nCapacity < 0xFFFF clears exactly nCapacity+1 bytes; nCapacity ==
// 0xFFFF keeps the index in 0..0xffff, always < the limit 0x10000: the original loops
// FOREVER (self-test 004e3f40 case cap=0xFFFF: 3 s time-out at 0x004e3f58; the earlier
// session-45 comment claiming a WORD wrap clearing one byte was wrong - fixed 2026-11-01
// by the T6 FAIL). The entry guard (INC EAX; TEST; JLE @0x004e3f4b) can never fail
// (cap+1 is 1..0x10000) - the do/while always runs at least once.
void __attribute__((thiscall)) CTextInputBuffer_Clear(CTextInputBuffer *self)
{
    // 127i-28 FIX: the LIMIT is re-read every iteration, like the asm
    // (MOV ESI,[ECX+0x18] @0x004e3f50 and MOV SI,[ECX+6] @0x004e3f5a + INC ESI
    // @0x004e3f65 are both INSIDE the loop): the zeroing run can walk into the
    // object itself (pBuffer overlaps self) and change nCapacity mid-loop. The
    // old code cached limit before the loop: repro 004e3f40 seed 1804448737
    // (self=0x1008cedc, nCapacity=0x8AE6, pBuffer=0x1008a208 = self-0x2CE4) -
    // the original stores k=0..0x2CDB (the stores zero [self+6] then [self+7],
    // limit shrinks to 1) and ends with EAX=0x2CDC; the cached-limit C ran to
    // EAX=0x8AE7 and cleared self+0x0c..self+0x19 (diff dwords 1008cee8..cef4).
    // GCC must (and does: stores through char* may alias everything) re-read
    // both members every iteration.
    uint32_t ctr = 0;                                         // EDX, incremented @0x004e3f53 before the store
    do {
        self->pBuffer[ctr & 0xffffu] = 0;                     // ESI re-loaded @0x004e3f50, index masked @0x004e3f60
        ++ctr;
    } while ((int32_t)(ctr & 0xffffu)
             < (int32_t)((uint32_t)self->nCapacity + 1u));    // limit re-derived @0x004e3f5a/a5..65; CMP/JL @0x004e3f66/0x004e3f68

    self->nCursorPos = 0;      // 0x004e3f6b
    self->nLastCharIndex = 0;  // 0x004e3f71
    self->bModified = 0;       // 0x004e3f77
}
RE_REPLACE_SIG(0x004e3f40, CTextInputBuffer_Clear, "input", "33c033d266");

// 0x004e3f80: __thiscall(CTextInputBuffer *this, uint16_t nMaxIndex), RET 0x4. Sets
// nMaxIndex (clamped below nCapacity, else nCapacity-1 with the uint16 wrap at
// nCapacity==0 via DEC EAX @0x004e3f94), NUL-terminates pBuffer[nMaxIndex+1] and clamps
// nLastCharIndex / nCursorPos down to nMaxIndex (unsigned 16-bit JBE @0x004e3faf/0x004e3fb9).
void __attribute__((thiscall)) CTextInputBuffer_SetMaxLength(CTextInputBuffer *self, uint16_t nMaxIndex)
{
    if (nMaxIndex < self->nCapacity)          // CMP DX,AX; JNC @0x004e3f8c
        self->nMaxIndex = nMaxIndex;
    else
        self->nMaxIndex = self->nCapacity - 1;

    self->pBuffer[self->nMaxIndex + 1] = '\0';   // 0x004e3fa2
    uint16_t limit = self->nMaxIndex;
    if (self->nLastCharIndex > limit)
        self->nLastCharIndex = limit;
    if (self->nCursorPos > limit)
        self->nCursorPos = limit;
}
RE_REPLACE_SIG(0x004e3f80, CTextInputBuffer_SetMaxLength, "input", "668b410666");

// 0x004e3fd0: __thiscall(CTextInputBuffer *this, int ch), RET 0x4. Notifies the char
// listener (thiscall vtable slot 0, 0x004e3fe1 CALL [EAX]) BEFORE the bActive gate, then
// inserts the character at the cursor. Quirks kept: bModified = 1 is stored at 0x004e3ffb
// BEFORE the cMinChar/cMaxChar range test jumps out (MOVSX byte range, signed);
// cursor == nMaxIndex overwrites the last slot WITHOUT NUL (@0x004e4022); an empty buffer
// takes the nLastCharIndex=0/nCursorPos=1 path (the 1 comes from MOV EDX,1 @0x004e3ff3);
// inserting past the last char space-pads up to the cursor (@0x004e4059 loop) and only
// advances the cursor while cursor < nMaxIndex (JNC @0x004e4095); inserting mid-string
// shifts right from nLastCharIndex down (@0x004e40a7 loop), then INC word [ESI+0xa] wraps
// the cursor at 0xFFFF before the last-index bump is guarded by AX < nMaxIndex.
void __attribute__((thiscall)) CTextInputBuffer_OnCharInput(CTextInputBuffer *self, int ch)
{
    if (self->pCharListener != NULL) {
        typedef void (__attribute__((thiscall)) *OnCharFn)(void *, int);
        (*(OnCharFn **)self->pCharListener)[0](self->pCharListener, ch);
    }

    if (self->bActive == 0)
        return;

    self->bModified = 1;
    if (ch < (int)self->cMinChar || ch > (int)self->cMaxChar)
        return;

    uint16_t cursor = self->nCursorPos;
    if (cursor == self->nMaxIndex) {
        self->pBuffer[cursor] = (char)ch;
        return;
    }

    if (self->pBuffer[0] == '\0') {
        self->pBuffer[0] = (char)ch;
        self->pBuffer[1] = '\0';
        self->nLastCharIndex = 0;
        self->nCursorPos = 1;
        return;
    }

    uint16_t lastIdx = self->nLastCharIndex;
    if (cursor > lastIdx) {
        uint16_t idx = lastIdx + 1;
        if (idx < cursor) {
            do {
                self->pBuffer[idx] = ' ';
                ++idx;
            } while (idx < self->nCursorPos);
        }
        self->pBuffer[self->nCursorPos] = (char)ch;
        self->pBuffer[self->nCursorPos + 1] = '\0';
        uint16_t pos = self->nCursorPos;
        self->nLastCharIndex = pos;
        if (pos < self->nMaxIndex)
            self->nCursorPos = pos + 1;
    } else {
        uint16_t idx = lastIdx + 1;
        if (idx > cursor) {
            do {
                self->pBuffer[idx] = self->pBuffer[idx - 1];
                --idx;
            } while (idx > self->nCursorPos);
        }
        self->pBuffer[self->nCursorPos] = (char)ch;
        self->nCursorPos++;
        if (self->nLastCharIndex < self->nMaxIndex)
            self->nLastCharIndex++;
        self->pBuffer[self->nLastCharIndex + 1] = '\0';
    }
}
RE_REPLACE_SIG(0x004e3fd0, CTextInputBuffer_OnCharInput, "input", "538b5c2408");

// 0x004e4100: __thiscall(CTextInputBuffer *this, int vkCode), RET 0x4. Notifies the key
// listener (thiscall vtable slot 1, 0x004e4112 CALL [EAX+0x4]) before the bActive gate,
// sets bModified for every key (0x004e4123, before the range test LEA EAX,[EDI-8];
// CMP 0x26; JA @0x004e4127), then a switch-table (@0x004e4258 jump table, @0x004e4274
// byte table) on VK_BACK 0x08 / VK_END 0x23 / VK_HOME 0x24 / VK_LEFT 0x25 / VK_RIGHT
// 0x27 / VK_DELETE 0x2E. Quirks kept: RIGHT increments first, clamps to nMaxIndex and
// RETURNS, then re-clamps to nLastCharIndex+1 (0x004e4156..0x004e418b); END uses 16-bit
// INC AX (0x004e41a7 6640) so nLastCharIndex==0xFFFF wraps to 0, then clamps to
// nMaxIndex; the shift-left delete loops mask the reload index AND 0xFFFF each iteration
// (dead path for a buffer <= 0x10000 bytes - plain ++idx is faithful for all real inputs).
void __attribute__((thiscall)) CTextInputBuffer_OnSpecialKeyInput(CTextInputBuffer *self, int vkCode)
{
    if (self->pKeyListener != NULL) {
        typedef void (__attribute__((thiscall)) *OnKeyFn)(void *, int);
        (*(OnKeyFn **)self->pKeyListener)[1](self->pKeyListener, vkCode);
    }

    if (self->bActive == 0)
        return;

    self->bModified = 1;
    switch (vkCode) {
    case VK_LEFT: // 0x25 - caseD_25 @0x004e413f
        if (self->nCursorPos > 0)
            self->nCursorPos--;
        break;

    case VK_RIGHT: // 0x27 - caseD_27 @0x004e4156
        self->nCursorPos++;
        if (self->nCursorPos > self->nMaxIndex) {
            self->nCursorPos = self->nMaxIndex;
            return;
        }
        if ((int32_t)self->nCursorPos > (int32_t)self->nLastCharIndex + 1)
            self->nCursorPos = self->nLastCharIndex + 1;
        break;

    case VK_HOME: // 0x24 - caseD_24 @0x004e4194
        self->nCursorPos = 0;
        break;

    case VK_END: // 0x23 - caseD_23 @0x004e419f
    {
        uint16_t endPos = self->nLastCharIndex + 1;   // 16-bit INC AX @0x004e41a7
        self->nCursorPos = endPos;
        if (endPos > self->nMaxIndex)
            self->nCursorPos = self->nMaxIndex;
        break;
    }

    case VK_DELETE: // 0x2E - caseD_2e @0x004e41bf
    {
        uint16_t idx = self->nCursorPos;
        while (self->pBuffer[idx] != '\0') {
            self->pBuffer[idx] = self->pBuffer[idx + 1];
            ++idx;
        }
        if (self->nCursorPos <= self->nLastCharIndex && self->nLastCharIndex > 0)
            self->nLastCharIndex--;
        break;
    }

    case VK_BACK: // 0x08 - caseD_8 @0x004e4204
        if (self->nCursorPos != 0) {
            uint16_t idx = self->nCursorPos - 1;
            self->nCursorPos = idx;               // cursor decremented BEFORE the shift (0x004e4215)
            while (self->pBuffer[idx] != '\0') {
                self->pBuffer[idx] = self->pBuffer[idx + 1];
                ++idx;
            }
            if (self->nCursorPos <= self->nLastCharIndex && self->nLastCharIndex > 0)
                self->nLastCharIndex--;
        }
        break;

    default:
        break;
    }
}
RE_REPLACE_SIG(0x004e4100, CTextInputBuffer_OnSpecialKeyInput, "input", "568bf1578b");

// 0x004e42a0: __thiscall(CTextInputBuffer *this, uint16_t nStartPos, const char *szText),
// RET 0x8. Bulk-writes a string at nStartPos when nStartPos <= nMaxIndex (JA gate
// @0x004e42ab), stopping when the cursor exceeds nMaxIndex (JBE @0x004e42d4), then
// NUL-terminates at the cursor, sets nLastCharIndex = cursor-1 (LEA EDX,[EAX-1] @0x004e42e7,
// so cursor==0 gives 0xFFFF - original wrap) and clamps the cursor to nMaxIndex.
void __attribute__((thiscall)) CTextInputBuffer_OverwriteStringAt(CTextInputBuffer *self, uint16_t nStartPos, const char *szText)
{
    if (nStartPos <= self->nMaxIndex) {
        self->nCursorPos = nStartPos;
        do {
            char c = *szText;
            if (c == '\0')
                break;
            self->pBuffer[self->nCursorPos] = c;
            self->nCursorPos++;
            ++szText;
        } while (self->nCursorPos <= self->nMaxIndex);

        self->pBuffer[self->nCursorPos] = '\0';
        self->nLastCharIndex = self->nCursorPos - 1;
        if (self->nCursorPos > self->nMaxIndex)
            self->nCursorPos = self->nMaxIndex;
    }
}
RE_REPLACE_SIG(0x004e42a0, CTextInputBuffer_OverwriteStringAt, "input", "668b442404");

// 0x004e4300: __thiscall(CTextInputBuffer *this, void *pCallback), RET 0x4.
void __attribute__((thiscall)) CTextInputBuffer_SetCharCallback(CTextInputBuffer *self, void *pCallback)
{
    self->pCharListener = pCallback;
}
RE_REPLACE_SIG(0x004e4300, CTextInputBuffer_SetCharCallback, "input", "8b44240489");

// 0x004e4310: __thiscall(CTextInputBuffer *this, void *pCallback), RET 0x4.
void __attribute__((thiscall)) CTextInputBuffer_SetKeyCallback(CTextInputBuffer *self, void *pCallback)
{
    self->pKeyListener = pCallback;
}
RE_REPLACE_SIG(0x004e4310, CTextInputBuffer_SetKeyCallback, "input", "8b44240489");

// 0x004e4320: __thiscall(CTextInputBuffer *this), RET 0. Returns the character input listener.
// asm seen THIS session (fnctx 0x004e4320 --no-c):
//   004e4320 8b4110 MOV EAX,dword ptr [ECX+0x10] ; 004e4323 c3 RET   (functions.tsv size 4)
// 0x004e4330: __thiscall(CTextInputBuffer *this), RET 0. Returns the special-key listener.
// asm seen THIS session (fnctx 0x004e4330 --no-c):
//   004e4330 8b4114 MOV EAX,dword ptr [ECX+0x14] ; 0x004e4333 c3 RET (functions.tsv size 4)
// Milestone 123b: the last two of the seven game functions under 5 bytes. They take the
// check_hooks rule-(b) hook (watchdog W7, CLOSED owner-decision 2026-10-28, which names
// 0x004e4320/0x004e4330 as hookable this way) like the other five. W7 evidence (also in
// RE_NOTES "M123b session 202"): original/strat.exe .text (VMA 0x00401000, raw 0x400) at file
// offset 0xe3720 (= VA 0x004e4320), read with od THIS session:
//   8b 41 10 c3 | 90 x12 | 8b 41 14 c3 | 90 x12
// Each 5-byte patch reaches only the first pad byte (0x004e4324 / 0x004e4334, both 0x90); no
// function entry lies inside [0x004e4320,0x004e4325) or [0x004e4330,0x004e4335) (functions.tsv
// rows 1697-1700), and Grep of decomp/strat_all.asm for 4e432[4-9a-f] / 4e433[4-9a-f] (the pad
// bytes 0x004e4324..0x004e432f and 0x004e4334..0x004e433f) finds NO match: nothing jumps or
// references into the pad. The 0x90 run ends at 0x004e4340 = d9 05 38 d7 53 00 (FLD dword
// [0x0053d738] ...), which the 0x004e4330 patch never touches. M034_reply.txt:1161/1167 had
// the right bodies but wrong sigs ("8b4110c3" = 4 B, and a 10-B sig assuming 0x004e4340's code
// directly follows the RET) - fixed here to the exact 5 patched bytes. The old note's claim
// "no code in src/ calls them" was stale: net_chat.cpp:227/229 and world.cpp:7592 call them
// through RE_FUNC, and those calls now land on this rebuilt code.
void *__attribute__((thiscall)) CTextInputBuffer_GetCharCallback(CTextInputBuffer *self)
{
    return self->pCharListener;
}
RE_REPLACE_SIG(0x004e4320, CTextInputBuffer_GetCharCallback, "input", "8b4110c390");

void *__attribute__((thiscall)) CTextInputBuffer_GetKeyCallback(CTextInputBuffer *self)
{
    return self->pKeyListener;
}
RE_REPLACE_SIG(0x004e4330, CTextInputBuffer_GetKeyCallback, "input", "8b4114c390");

// 0x004e46e0: __cdecl(void), RET 0. Rebuilds g_MappedKeyStateTable: mapped[i] =
// raw[remap[i]] for i = 0..0xFF (loop @0x004e46e2..0x004e46fc stores via [EAX+0x5b75e7]
// with EAX already incremented, i.e. base 0x005b75e8). Then forces mapped[1]/[2]/[4]
// from the software cursor manager's bButtonStates[0..2] (0x004e4707..0x004e4742:
// NEG/SBB/AND 0x80 -> 0x80 for a non-zero state byte, else 0x00; the manager pointer is
// loaded from [0x00574be0] and NULL-guarded). Finally, while g_bUseAltInputBuffer != 0,
// shifts the 4-entry history: framePrev = frameCurr, frameCurr = live (0x004e4752..0x004e476e).
void __cdecl CInputMapper_UpdateMappedKeyTable(void)
{
    for (int i = 0; i < 256; ++i)
        g_MappedKeyStateTable[i] = g_KeyCur_5ee1a0[g_ActiveKeymap[i]];

    CSoftwareCursorManager *pCursorMgr = g_pSoftwareCursorManager;
    if (pCursorMgr != NULL) {
        g_MappedKeyStateTable[1] = (pCursorMgr->bButtonStates[0] != 0) ? 0x80 : 0x00;
        g_MappedKeyStateTable[2] = (pCursorMgr->bButtonStates[1] != 0) ? 0x80 : 0x00;
        g_MappedKeyStateTable[4] = (pCursorMgr->bButtonStates[2] != 0) ? 0x80 : 0x00;
    }

    if (g_bUseAltInputBuffer != 0) {
        for (int i = 0; i < 4; ++i) {
            uint8_t prev = g_AltInputFrameCurr[i];
            uint8_t live = g_AltInputLive[i];
            g_AltInputFramePrev[i] = prev;
            g_AltInputFrameCurr[i] = live;
        }
    }
}
RE_REPLACE_SIG(0x004e46e0, CInputMapper_UpdateMappedKeyTable, "input", "33c033c98a");

// 0x004e4780: __fastcall(uint8_t nKey in CL, int bUseRemap in EDX), RET 0, 123+ call
// sites. With remap: alt-buffer mode scans the 4 frameCurr/framePrev slots for
// "key in this frame, not in the previous" (scan 0x004e4792..0x004e47b1): hit ->
// MOV AL,1 @0x004e47ae with EAX = loop counter 0..3, which lives entirely in the AL
// byte being replaced -> EXACTLY 1 for every slot; miss -> XOR AL,AL @0x004e47aa with
// EAX=4 after the loop (also inside AL) -> exactly 0. The "(slot<<8)|1" note from an
// earlier session was wrong; the session-171 selftest exposed it as a rebuilt-side bug.
// Non-alt: maps through
// g_ActiveKeymap (index masked AND 0xFF @0x004e47bb) and returns exactly 1 when
// (latchMask[m]==0 || pressedLatch[m]!=0) && raw[m]!=0 (@0x004e47ce..0x004e47f1).
// bUseRemap==0 uses the same test on nKey directly (0x004e47f3..).
uint32_t __attribute__((fastcall)) CInputMapper_WasKeyPressed(uint8_t nKey, int bUseRemap)
{
    if (bUseRemap != 0) {
        if (g_bUseAltInputBuffer != 0) {
            for (int slot = 0; slot < 4; ++slot) {
                if (g_AltInputFrameCurr[slot] == nKey && g_AltInputFramePrev[slot] != nKey)
                    return 1u;
            }
            return 0;
        }
        uint8_t mapped = g_ActiveKeymap[nKey];
        if ((g_KeyPrev_5ee5c0[mapped] == 0 || g_KeyAccPrev_5ee4b8[mapped] != 0) &&
            g_KeyCur_5ee1a0[mapped] != 0)
        {
            return 1;
        }
        return 0;
    } else {
        if ((g_KeyPrev_5ee5c0[nKey] == 0 || g_KeyAccPrev_5ee4b8[nKey] != 0) &&
            g_KeyCur_5ee1a0[nKey] != 0)
        {
            return 1;
        }
        return 0;
    }
}
RE_REPLACE_SIG(0x004e4780, CInputMapper_WasKeyPressed, "input", "5185d2884c");

// 0x004e4830: __fastcall(uint8_t nKey in CL, int bUseRemap in EDX), RET 0, 3 call sites.
// Mirror of WasKeyPressed for release detection: alt-buffer mode finds "key in the
// previous frame, not in this one" and likewise returns exactly 1 (MOV AL,1
// @0x004e485e, loop counter 0..3 inside the replaced AL byte) / 0 (XOR AL,AL
// @0x004e485a with EAX=4, session 171);
// non-alt returns exactly 1 when (latchMask[m]!=0 && raw[m]==0) || releasedLatch[m]!=0
// (0x004e487e..0x004e48d1), and 0 otherwise.
uint32_t __attribute__((fastcall)) CInputMapper_WasKeyReleased(uint8_t nKey, int bUseRemap)
{
    if (bUseRemap != 0) {
        if (g_bUseAltInputBuffer != 0) {
            for (int slot = 0; slot < 4; ++slot) {
                if (g_AltInputFramePrev[slot] == nKey && g_AltInputFrameCurr[slot] != nKey)
                    return 1u;
            }
            return 0;
        }
        uint8_t mapped = g_ActiveKeymap[nKey];
        if ((g_KeyPrev_5ee5c0[mapped] != 0 && g_KeyCur_5ee1a0[mapped] == 0) ||
            g_KeyAcc_5ee3b8[mapped] != 0)
        {
            return 1;
        }
        return 0;
    } else {
        if ((g_KeyPrev_5ee5c0[nKey] != 0 && g_KeyCur_5ee1a0[nKey] == 0) ||
            g_KeyAcc_5ee3b8[nKey] != 0)
        {
            return 1;
        }
        return 0;
    }
}
RE_REPLACE_SIG(0x004e4830, CInputMapper_WasKeyReleased, "input", "5185d2884c");

// 0x004e48e0: __fastcall(uint8_t nKey in CL, int bUseRemap in EDX), RET 0, 59 bytes.
// Live-held query (138 call sites per the xref list). bUseRemap != 0 AND
// g_bUseAltInputBuffer != 0 (guarded by two JZ to 0x004e490a @0x004e48e7/0x004e48f0):
// scans the 4 live slots of g_AltInputLive comparing == nKey (0x004e48f4..0x004e4900);
// hit -> MOV AL,1 @0x004e4906 with EAX = loop index 0..3 (entirely in the replaced
// AL byte) -> EXACTLY 1, same encoding as WasKeyPressed/WasKeyReleased; miss ->
// XOR AL,AL @0x004e4902 with EAX=4 -> exactly 0. Both fall-through paths (bUseRemap==0)
// index g_MappedKeyStateTable[nKey & 0xFF] (@0x004e490a..0x004e4913) and return the
// RAW BYTE value (0x80-style states), not 0/1.
uint32_t __attribute__((fastcall)) CInputMapper_IsKeyDown(uint8_t nKey, int bUseRemap)
{
    if (bUseRemap != 0 && g_bUseAltInputBuffer != 0) {
        for (int slot = 0; slot < 4; ++slot) {
            if (g_AltInputLive[slot] == nKey)
                return 1;
        }
        return 0;
    }
    return g_MappedKeyStateTable[nKey];
}
RE_REPLACE_SIG(0x004e48e0, CInputMapper_IsKeyDown, "input", "5185d2884c");
