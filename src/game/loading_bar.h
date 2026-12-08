// CLoadingProgressBar, the 0xc4-byte loading screen object (dtor 0x0051c090).
// One definition for stats.cpp and d3dapp.cpp (code review 4.1, work log 11.53);
// before, d3dapp.cpp had an opaque copy that named only +0x40.
#pragma once
#include <windows.h>   // RECT
#include <stddef.h>
#include <stdint.h>

struct CLoadingProgressBar {
    void     *m_vtbl;                 // +0x00 (dtor 0x0051c09c stores 0x0053dc04)
    int32_t   m_missionId;            // +0x04 (0x0051c1bb MOV EBP,[ESI+0x4])
    int32_t   m_barColorRGB;          // +0x08 (prep)
    RECT      m_barFillRect;          // +0x0c..+0x1b (prep)
    RECT      m_barRect;              // +0x1c..+0x2b (prep)
    uint32_t  m_expectedHash;         // +0x2c (prep)
    uint32_t  m_stepHashIncrement;    // +0x30 (prep)
    // M143k #53: the +0x34 gate in the dtor is 0x0051c1b4 `MOV EBX,dword ptr [ESI + 0x34]`,
    // 0x0051c1b7 `CMP EBX,EBP` (EBP = 0), 0x0051c1b9 `JBE 0x0051c239` - opcode 76 = UNSIGNED
    // below-or-equal, so a hash with the sign bit set (0x80000000..) PASSES the gate and
    // writes the KMissionHash value; the earlier "SIGNED > 0" reading was wrong.
    uint32_t  m_accumulatedHash;      // +0x34 (0x0051c1b4; gate 0x0051c1b9 CMP/JBE = UNSIGNED != 0)
    uint32_t  m_nextHashThreshold;    // +0x38 (prep)
    uint32_t  m_nextTickTime;         // +0x3c (prep)
    int32_t   m_bAborted;             // +0x40 (0x0051c1ab CMP [ESI+0x40],0 / JNZ skip)
    uint8_t   m_bltFxBlock44[0x64];   // +0x44..+0xa7 (a DDBLTFX-sized block, dwSize 0x64; untouched by the dtor)
    int32_t   m_savedCursorVisible;   // +0xa8 (0x0051c1a2 MOV EDX,[ESI+0xa8])
    int32_t   m_bNeedsBorderDraw;     // +0xac (prep)
    int32_t   m_borderColorRGB;       // +0xb0 (prep)
    int32_t   m_borderInnerColorRGB;  // +0xb4 (prep)
    int32_t   m_borderThickness;      // +0xb8 (prep)
    // A945f (asm this session): +0xbc is the object RELEASED in the dtor
    // (0x0051c17d MOV EAX,[ESI+0xbc] / 0x0051c187 CALL [ECX+0x8]) = the splash
    // surface; +0xc0 is the ARGUMENT of primary->SetPalette (0x0051c166/0x0051c17a
    // CALL [EDX+0x7c]; identical PUSH idiom at 0x004aca28..0x004aca32 where the
    // pushed value is g_pDDPalette_574984; explore.cpp:3031) = the splash palette.
    void     *m_pSplashSurface;       // +0xbc
    void     *m_pSplashPalette;       // +0xc0
};
static_assert(sizeof(CLoadingProgressBar) == 0xc4, "CLoadingProgressBar size");
static_assert(offsetof(CLoadingProgressBar, m_missionId) == 0x04, "+0x04");
static_assert(offsetof(CLoadingProgressBar, m_accumulatedHash) == 0x34, "+0x34");
static_assert(offsetof(CLoadingProgressBar, m_bAborted) == 0x40, "+0x40");
static_assert(offsetof(CLoadingProgressBar, m_savedCursorVisible) == 0xa8, "+0xa8");
static_assert(offsetof(CLoadingProgressBar, m_pSplashSurface) == 0xbc, "+0xbc");
static_assert(offsetof(CLoadingProgressBar, m_pSplashPalette) == 0xc0, "+0xc0");
