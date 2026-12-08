// Multiplayer / skirmish setup screen (CMultiplayerSetupScreen, 0x2dc8 bytes) and the
// helper objects its code touches. Layout = M106_reply.txt STEP 1 (the reference layout,
// digest section 1.2), each member checked against the asm offsets cited next to it;
// shared by src/game/mpsetup.cpp (I34 ctor/dtor/update, I54 M106, I55 M107) and
// src/selftest/st_mpsetup.cpp. CSpriteSurface comes from sprite.h (M106's pSurface /
// rcLocal / nWidth = sprite.h surface / rcSrc / width).
#pragma once
#include <windows.h>
#include <ddraw.h>
#include <stdint.h>
#include <stddef.h>

#include "sprite.h"   // CSpriteSurface

// ---------------------------------------------------------------------------
// Text edit controls (rebuilt elsewhere only by entry point; fields seen in the asm)
// ---------------------------------------------------------------------------
// CSingleLineTextEdit: 0x00405240 ctor. +0x00 vtable 0x0053b060 (slot 0 = add one char, CALL [EDX]
// at 0x004058c3; MOV [ESI],0x53b060 at 0x0040524e/0x00405333), +0x04 font index (0x004058e4 SetFont),
// +0x0c length (zeroed 0x004058ab), +0x10/+0x14 cursor x/y (0x00514b0b/0x00514b0e), +0x18 text buffer
// (0x004058a8), +0x24 dirty RECT (ADD EAX,0x24 at 0x0051407a).
// I63 chunk 2 (P114c, asm-verified 2026-11-04, net_chat.cpp 0x00405240/0x00405330):
// +0x08 buffer capacity = ctor maxLen if > 2 else (rc.right-rc.left)>>1 min 1 (0x00405286..a5,
// the Mem_Alloc arg 0x004052ac), +0x1c ctor arg 5 = label string (0x0040526b; measured 0x004052d4,
// "%s%s" prefix at Render 0x00405441/0x00405468 - NOT initial text: mpsetup.cpp:853/864 passes the
// per-slot initial string to SetText 0x004058a0 separately), +0x20 focus byte (ctor 0x00405316,
// Dtor 0x00405372 clear), +0x34/+0x38 previous char/key callbacks (ctor captures via 0x004e4320/
// 0x004e4330 at 0x00405305/0x00405313, Dtor restores via 0x004e4300/0x004e4310 at 0x0040535e/
// 0x0040536d). Object size 0x3c (no direct new-fn; m_apNameEdits slots 0x20 apart at 0x005112f3,
// but the ctor writes +0x38).
struct CSingleLineTextEdit {
    void    **vtable;            // +0x00 (0x0053b060; slot 0 = OnChar, 0x004058c3 CALL [EDX])
    int32_t   nFont;             // +0x04
    int32_t   nBufCapacity;      // +0x08
    int32_t   nLength;           // +0x0c
    int32_t   nCursorX;          // +0x10
    int32_t   nCursorY;          // +0x14
    char     *pszText;           // +0x18
    const char *pszLabel;        // +0x1c
    uint8_t   bHasFocus;         // +0x20
    uint8_t   pad_21[3];         // +0x21..23
    RECT      rcDirty;           // +0x24
    void     *pPrevCharCallback; // +0x34
    void     *pPrevKeyCallback;  // +0x38
};
static_assert(sizeof(CSingleLineTextEdit) == 0x3c, "sizeof(CSingleLineTextEdit)");
static_assert(offsetof(CSingleLineTextEdit, nBufCapacity) == 0x08, "CSingleLineTextEdit::nBufCapacity");
static_assert(offsetof(CSingleLineTextEdit, nCursorX) == 0x10, "CSingleLineTextEdit::nCursorX");
static_assert(offsetof(CSingleLineTextEdit, pszText) == 0x18, "CSingleLineTextEdit::pszText");
static_assert(offsetof(CSingleLineTextEdit, pszLabel) == 0x1c, "CSingleLineTextEdit::pszLabel");
static_assert(offsetof(CSingleLineTextEdit, bHasFocus) == 0x20, "CSingleLineTextEdit::bHasFocus");
static_assert(offsetof(CSingleLineTextEdit, rcDirty) == 0x24, "CSingleLineTextEdit::rcDirty");
static_assert(offsetof(CSingleLineTextEdit, pPrevCharCallback) == 0x34, "CSingleLineTextEdit::pPrevCharCallback");
static_assert(offsetof(CSingleLineTextEdit, pPrevKeyCallback) == 0x38, "CSingleLineTextEdit::pPrevKeyCallback");

// CMultiLineTextEdit (chat box): 0x00404b90 ctor. +0x1c/+0x20 cursor x/y
// (0x00514b37/0x00514b3a), +0x28 dirty RECT (ADD EDX,0x28 at 0x00513f99).
// +0x0c/+0x14/+0x24 per M106 STEP 1.
// I63 chunk 1 (P114b, asm-verified 2026-11-04, net_chat.cpp 0x00404b90/0x00404de0):
// +0x00 vtable 0x0053b058 (MOV [ESI],0x53b058 at 0x00404b9f), +0x04 fontId
// (0x00404b99), +0x08 max chars per line = (right-left)>>1, min 1 (0x00404bd0..e6),
// +0x10 caret column (insert index 0x00404e19, col++ 0x00404e8f), +0x18 last-space
// column (0x00404e34..4e, wrap split at 0x00404ee6), +0x38/+0x3c previous char/key
// callbacks (ctor 0x00404c8e/9c via 0x004e4320/0x004e4330; restored by Dtor 0x00404cf4).
// Object size 0x40 (Mem_Alloc(0x40) at the ctor call, 0x005111ee ff).
struct CMultiLineTextEdit {
    void    *pVTable;          // +0x00 (0x0053b058 has TWO entries only: 0x00404de0 OnChar,
                               // 0x00405070 OnKeyDown. 0x0053b060 is the CSingleLineTextEdit
                               // table {0x004054f0, 0x00405690} and 0x0053b068 = 0x40490fdb
                               // = float pi, i.e. data, so neither table runs further -
                               // read_memory 2026-11-04, I63 chunk 3)
    int32_t  nFontId;          // +0x04
    int32_t  nMaxCharsPerLine; // +0x08
    int32_t  nLineCount;       // +0x0c
    int32_t  nCaretCol;        // +0x10
    int32_t  nCaretLine;       // +0x14
    int32_t  nLastSpaceCol;    // +0x18
    int32_t  nCursorX;         // +0x1c
    int32_t  nCursorY;         // +0x20
    char   **ppszLines;        // +0x24
    RECT     rcDirty;          // +0x28 (4 dwords: left +0x28, top +0x2c, right +0x30,
                               // bottom +0x34; ends at +0x38 - ctor 0x00404bb1..cd)
    void    *pPrevCharCallback;// +0x38
    void    *pPrevKeyCallback; // +0x3c
};
static_assert(sizeof(CMultiLineTextEdit) == 0x40, "sizeof(CMultiLineTextEdit)");
static_assert(offsetof(CMultiLineTextEdit, nFontId) == 0x04, "CMultiLineTextEdit::nFontId");
static_assert(offsetof(CMultiLineTextEdit, nMaxCharsPerLine) == 0x08, "CMultiLineTextEdit::nMaxCharsPerLine");
static_assert(offsetof(CMultiLineTextEdit, nCaretCol) == 0x10, "CMultiLineTextEdit::nCaretCol");
static_assert(offsetof(CMultiLineTextEdit, nLastSpaceCol) == 0x18, "CMultiLineTextEdit::nLastSpaceCol");
static_assert(offsetof(CMultiLineTextEdit, nCursorX) == 0x1c, "CMultiLineTextEdit::nCursorX");
static_assert(offsetof(CMultiLineTextEdit, rcDirty) == 0x28, "CMultiLineTextEdit::rcDirty");
static_assert(offsetof(CMultiLineTextEdit, pPrevCharCallback) == 0x38, "CMultiLineTextEdit::pPrevCharCallback");
static_assert(offsetof(CMultiLineTextEdit, pPrevKeyCallback) == 0x3c, "CMultiLineTextEdit::pPrevKeyCallback");

// ---------------------------------------------------------------------------
// Net session behind [0x00574644] (g_pNetWorldSyncManager_574644 -> +0x00 session).
// The player table methods (0x00404960, 0x00406310) take ECX = session + 4
// (ADD ECX,0x4 at 0x00514bf9 / ADD ESI,0x4 at 0x00514dcf).
// ---------------------------------------------------------------------------
struct SNetPlayerTableEntry {
    uint32_t dpid;          // +0x00 (MOV EAX,[EDX+ESI] after SHL ESI,5 at 0x00514c5c)
    char     name[0x14];    // +0x04 (0x00412af3 LEA EDX,[ECX+EDI*1+4] = this field,
                            // strncpy len 0x13 at 0x00412af0, NUL forced at +0x17 by
                            // 0x00412b06 MOV byte ptr [EAX+EDI*1+0x17],0x0 -> max 19
                            // chars; CNetPlayerTable_SetPlayerName 0x00412ad0, s.360)
    int32_t  aSlotField[2]; // +0x18 / +0x1c: the slot's two fields (SetPlayerSlotField
                            // 0x00412b30 stores [+0x18 + nField*4] at 0x00412b65; fresh
                            // slots get table +0x14 in both, Realloc 0x00413460). Field 0 is the
                            // player number: 0x0041ca5d MOV EDI,[EAX+0x18] returns it when
                            // +0x00 != 0 (CNetWorldSyncManager_GetPlayerNumberBySlot)
};
static_assert(sizeof(SNetPlayerTableEntry) == 0x20, "sizeof(SNetPlayerTableEntry)");
static_assert(offsetof(SNetPlayerTableEntry, name) == 0x04, "SNetPlayerTableEntry::name");
static_assert(offsetof(SNetPlayerTableEntry, aSlotField) == 0x18, "SNetPlayerTableEntry::aSlotField");

// ---------------------------------------------------------------------------
// Player table, 0x48 bytes, at transport +0x04 (= CNetSession +0x04 above; Ctor
// 0x00412960 with ECX = transport + 4). One definition for d3dapp.cpp, net_chat.cpp
// and net_transport.cpp (review 4.1 / HC3, work log 11.55); the names are
// net_transport.cpp's, where the field evidence is.
// Callbacks: slot callbacks are FASTCALL in the 1998 build - ECX = slot index,
// EDX = the slot RECORD whose +0x04 is the name argument, and the stack args
// (pName, nFlag, pCtx) that the CALLEE pops (the thunks below end in RET 0xc).
// EDX is load-bearing (M144-18): the callbacks the 1998 lobby registers at
// 0x0041c4c3-cd (PUSH 0x41d690 / 0x41d670 / 0x41d650, CALL 0x00412a10) are the
// thunks 0x0041d650 (join) and 0x0041d670 (leave); each one PUSHes EDX
// (0x0041d65a / 0x0041d67a) after PUSHing the flag and the name, and PUSH ECX,
// then calls the real handler with this = pCtx and the stack args
// (nSlot, pSlot, name, flag) - 0x0041d660 CALL 0x0041d280 /
// 0x0041d680 CALL 0x0041d3a0, RET 0xc at 0x0041d665/0x0041d685. Every 1998
// call site sets EDX = the record whose +0x04 it passes as the name:
// 0x004130eb (AddPlayer 0x00412f40), 0x00413661 / 0x004137aa / 0x0041383e /
// 0x004138bb (0x004135c0), and ECX = the index right before the CALL
// (0x00413667/0x00413844/0x004138c1 MOV ECX,<index reg>; AddPlayer's ECX comes
// from 0x00413067). The session-lost callback takes the context in ECX only
// (0x0041d690 `MOV EAX,[ECX+0x58]`). Gates: st_net_transport.cpp for
// 0x00412f40 / 0x00413120 / 0x004131f0 / 0x004135c0.
// ---------------------------------------------------------------------------
struct CNetTransport; // net_transport.cpp
typedef void (__attribute__((fastcall)) *PFN_PlayerSlotCb)(
        int32_t nSlot, const SNetPlayerTableEntry *pSlot, const char *pName,
        int32_t nFlag, void *pCtx);
typedef void (__attribute__((thiscall)) *PFN_SessionLostCb)(void *pCtx);

struct CNetPlayerTable {
    void                 *pDirectPlay;        // +0x00 (Ctor arg1 = pDP, 0x0041297d)
    CNetTransport        *pOwner;             // +0x04 (Ctor zeroes 0x00412983; MOV [EBX+8],EBX 0x0040f759)
    SNetPlayerTableEntry *pSlots;             // +0x08 (stride 0x20; SHL ESI,5 0x0041ca55)
    int32_t               nPlayers;           // +0x0c occupied-slot count (">1 player" gates
                                              //   0x00412b70 / 0x0041321c; INC in AddPlayer,
                                              //   DEC 0x004131bc in RemovePlayerByDPID)
    int32_t               nMaxPlayers;        // +0x10 slot count (Realloc 0x00413460; bound
                                              //   CMP ESI,[EDI+0x14] 0x0041ca41 on the transport)
    int32_t               nSlotFieldDefault;  // +0x14 Ctor arg3 (0x00412986; the transport
                                              //   passes -1): the value of both slot fields
                                              //   of a fresh slot, and what the readers take
                                              //   for a slot outside the table (0x0041ca6f
                                              //   MOV EDI,[EDI+0x18] on the transport)
    void                 *pCbCtx;             // +0x18 context for all four callbacks
    PFN_PlayerSlotCb      pfnJoin;            // +0x1c (0x00412a1f store; AddPlayer 0x004130e0)
    PFN_PlayerSlotCb      pfnLeave;           // +0x20 (0x00412a2c store; RemovePlayerByDPID 0x004131a9)
    PFN_SessionLostCb     pfnSessionLost;     // +0x24 (0x00412a2f store; NotifySessionLost 0x004131f0)
    uint32_t              dpidLocalPlayer;    // +0x28 (Ctor zeroes 0x00412989)
    int32_t               nLocalPlayerSlot;   // +0x2c -1 until resolved (0x0041298c)
    CRITICAL_SECTION      cs;                 // +0x30 (LEA EBX,[EDI+0x34] 0x0041ca46 on the transport)
};
static_assert(sizeof(CNetPlayerTable) == 0x48, "CNetPlayerTable size");
static_assert(offsetof(CNetPlayerTable, pSlots) == 0x08, "CNetPlayerTable::pSlots");
static_assert(offsetof(CNetPlayerTable, nMaxPlayers) == 0x10, "CNetPlayerTable::nMaxPlayers");
static_assert(offsetof(CNetPlayerTable, nSlotFieldDefault) == 0x14, "CNetPlayerTable::nSlotFieldDefault");
static_assert(offsetof(CNetPlayerTable, pCbCtx) == 0x18, "CNetPlayerTable::pCbCtx");
static_assert(offsetof(CNetPlayerTable, pfnJoin) == 0x1c, "CNetPlayerTable::pfnJoin");
static_assert(offsetof(CNetPlayerTable, pfnLeave) == 0x20, "CNetPlayerTable::pfnLeave");
static_assert(offsetof(CNetPlayerTable, pfnSessionLost) == 0x24, "CNetPlayerTable::pfnSessionLost");
static_assert(offsetof(CNetPlayerTable, dpidLocalPlayer) == 0x28, "CNetPlayerTable::dpidLocalPlayer");
static_assert(offsetof(CNetPlayerTable, nLocalPlayerSlot) == 0x2c, "CNetPlayerTable::nLocalPlayerSlot");
static_assert(offsetof(CNetPlayerTable, cs) == 0x30, "CNetPlayerTable::cs");

// ---------------------------------------------------------------------------
// Keep-alive timer, 0x34 bytes, at transport +0x54 (Init 0x004072d0, Update 0x00407320,
// IsHostAlive 0x00407410, IsPeerAlive 0x00407430, stamp 0x00407460). One definition
// for net_opcodes.cpp, net_sync.cpp and their two self-test files (review 4.1 / HC3,
// work log 11.57); names of net_opcodes.cpp. Init values: +0x04/+0x08 60, +0x0c/+0x10
// 60000, +0x14/+0x18 1000, +0x1c..+0x30 0.
// ---------------------------------------------------------------------------
struct CNetKeepAliveTimer {
    uint32_t param0;             // +0x00 (Init stores its arg)
    uint32_t counter4;           // +0x04
    uint32_t counter8;           // +0x08
    uint32_t timeoutHost;        // +0x0c (IsHostAlive 0x00407410)
    uint32_t timeoutClient;      // +0x10 (0x00407441 MOV ECX,[ESI+0x10])
    uint32_t pingIntervalHost;   // +0x14 (Update: + nextPingTime)
    uint32_t pingIntervalClient; // +0x18 (Update: + nextPingTime)
    uint32_t nextPingTime;       // +0x1c (Update gate)
    uint32_t lastHostTime;       // +0x20 (IsHostAlive; 0x004074a1 MOV [EBP+0x20],EAX for slot 0)
    uint32_t lastHeard[4];       // +0x24..+0x30 (read 0x0040743d [ESI+ECX*4+0x24];
                                 //  written 0x004074b6 for slot != 0; slot 0 READS
                                 //  +0x24 but WRITES +0x20 - original quirk, kept)
};
static_assert(sizeof(CNetKeepAliveTimer) == 0x34, "CNetKeepAliveTimer size");
static_assert(offsetof(CNetKeepAliveTimer, timeoutHost) == 0x0c, "CNetKeepAliveTimer::timeoutHost");
static_assert(offsetof(CNetKeepAliveTimer, timeoutClient) == 0x10, "CNetKeepAliveTimer::timeoutClient");
static_assert(offsetof(CNetKeepAliveTimer, pingIntervalHost) == 0x14, "CNetKeepAliveTimer::pingIntervalHost");
static_assert(offsetof(CNetKeepAliveTimer, nextPingTime) == 0x1c, "CNetKeepAliveTimer::nextPingTime");
static_assert(offsetof(CNetKeepAliveTimer, lastHostTime) == 0x20, "CNetKeepAliveTimer::lastHostTime");
static_assert(offsetof(CNetKeepAliveTimer, lastHeard) == 0x24, "CNetKeepAliveTimer::lastHeard");

// ---------------------------------------------------------------------------
// Send-rate table entry (0x14, table at 0x00541340, LEA EAX,[EAX*4+0x541340] at
// 0x00405987..8a) and the 3-dword rate timer that points into it (InitWithJitter
// 0x00405980, ResetWithJitter 0x004059f0; embedded at this+0xf0 / +0x21c / +0x4710).
// One definition for d3dapp.cpp, net_chat.cpp and st_d3dapp.cpp (review 4.1 / HC3,
// work log 11.58); names of d3dapp.cpp.
// ---------------------------------------------------------------------------
struct SNetRateConfig {
    uint32_t uInterval;         // +0x00 (DIV dword [ECX] at 0x004059b3 / 0x00405a15)
    uint32_t uFullSyncPeriod;   // +0x04
    float fDistSqRing0;         // +0x08
    float fDistSqRing1;         // +0x0c
    float fDistSqRing2;         // +0x10
};
static_assert(sizeof(SNetRateConfig) == 0x14, "sizeof(SNetRateConfig)");
static_assert(offsetof(SNetRateConfig, uInterval) == 0x00, "SNetRateConfig::uInterval");
static_assert(offsetof(SNetRateConfig, uFullSyncPeriod) == 0x04, "SNetRateConfig::uFullSyncPeriod");
static_assert(offsetof(SNetRateConfig, fDistSqRing0) == 0x08, "SNetRateConfig::fDistSqRing0");
static_assert(offsetof(SNetRateConfig, fDistSqRing1) == 0x0c, "SNetRateConfig::fDistSqRing1");
static_assert(offsetof(SNetRateConfig, fDistSqRing2) == 0x10, "SNetRateConfig::fDistSqRing2");

struct CNetRateTimer {
    uint32_t uNextSendTick;     // +0x00 (MOV [ESI],... at 0x004059a3 / 0x004059c2 / 0x00405a05 / 0x00405a24)
    uint32_t uCountdown;        // +0x04 (c7 46 04 00 at 0x0040599c / 0x004059b9 / 0x004059fe / 0x00405a1b)
    SNetRateConfig *pConfig;    // +0x08 (stored before its NULL test, 0x00405993)
};
static_assert(offsetof(CNetRateTimer, uNextSendTick) == 0x00, "CNetRateTimer::uNextSendTick");
static_assert(offsetof(CNetRateTimer, uCountdown) == 0x04, "CNetRateTimer::uCountdown");
static_assert(offsetof(CNetRateTimer, pConfig) == 0x08, "CNetRateTimer::pConfig");
static_assert(sizeof(CNetRateTimer) == 0x0c, "sizeof(CNetRateTimer)");

// ---------------------------------------------------------------------------
// The 0x3B sync-barrier handler object (0x28; "pHandler3B" in mpsetup.cpp). Factory
// 0x0040eda0 (PUSH 0x28, vtable 0x0053b588 at +0x00, zeroes +0x04..+0x24), receive
// handler 0x0040ede0 (RET 0x14), methods SendLocalReady 0x0040ee30, SendAllReady
// 0x0040ef30, ResetReadyFlags 0x0040ef80, AreAllActivePlayersReady 0x0040efa0.
// One definition for net_sync.cpp, net_transport.cpp and st_net_sync.cpp (review
// 4.1 / HC3, work log 11.59). Old names: +0x20 unk_20 (net_sync.cpp, st_net_sync.cpp)
// and nPendingCount (net_transport.cpp).
// Receive handler, payload byte 0 = slot (signed), byte 1 = ready flag:
//   slot < 0 (the all-ready message): +0x24 = 1, +0x20 = (ready == 0)   0x0040edf1/fe
//   slot >= 0: playerReady[slot] = 1 when ready != 0, +0x20 = (ready == 0) 0x0040ee10/1f
// AreAllActivePlayersReady needs +0x20 == 0 (0x0040eff4 MOV EDX,[ECX+0x20]).
// ---------------------------------------------------------------------------
struct CNetSyncBarrier {
    uint8_t  unk_00[0x10];      // +0x00 vtable 0x0053b588 at +0x00 (0x0040edbf), +0x04..+0x0c zeroed
    int32_t  playerReady[4];    // +0x10 per-slot ready flags (0x0040ee10 MOV [ECX+EDX*4+0x10],EAX)
    int32_t  bLastNotReady;     // +0x20 last received 0x3B message had ready == 0 (0x0040edfe / 0x0040ee1f)
    int32_t  bAllReadySeen;     // +0x24 a 0x3B message with slot < 0 arrived (0x0040edf1)
};
static_assert(sizeof(CNetSyncBarrier) == 0x28, "CNetSyncBarrier size");
static_assert(offsetof(CNetSyncBarrier, playerReady) == 0x10, "CNetSyncBarrier::playerReady");
static_assert(offsetof(CNetSyncBarrier, bLastNotReady) == 0x20, "CNetSyncBarrier::bLastNotReady");
static_assert(offsetof(CNetSyncBarrier, bAllReadySeen) == 0x24, "CNetSyncBarrier::bAllReadySeen");

struct CNetSession {
    uint8_t  unk_00[0x0c];
    SNetPlayerTableEntry *pPlayers; // +0x0c (table+0x08, 0x00514c58)
    uint8_t  unk_10[0x04];
    int32_t  nMaxPlayers;           // +0x14 (table+0x10, 0x00514cf9)
    uint8_t  unk_18[0x14];
    uint32_t dpidLocalPlayer;       // +0x2c (table+0x28, 0x00514ce8)
    int32_t  nLocalPlayerSlot;      // +0x30 (0x00514cde), -1 until resolved
    CRITICAL_SECTION csLock;        // +0x34 (table+0x30, 0x00514c4e)
    uint32_t *pNetIdCounters;       // +0x4c: per-slot netId counter array; floatstone
                                    //   deposit ctor 0x00464280 reads counters[slot] and
                                    //   increments it (MOV EDX,[EBX+0x4c] / MOV [EAX],ECX
                                    //   at 0x004643bf and 0x004643cf, session 262)
    uint8_t  unk_50[0x8c - 0x50];
    void    *pPacketDispatcher;     // +0x8c (I55: MOV ESI,[EAX+0x8c] at 0x00517abc /
                                    //   0x0051788e; passed as ECX to 0x00410660 /
                                    //   0x00410fb0 / 0x00412c80)
    uint8_t  unk_90[0xfc - 0x90];
    int32_t  nBandwidth;            // +0xfc (0x00514d75)
};
static_assert(offsetof(CNetSession, pPlayers) == 0x0c, "CNetSession::pPlayers");
static_assert(offsetof(CNetSession, nMaxPlayers) == 0x14, "CNetSession::nMaxPlayers");
static_assert(offsetof(CNetSession, dpidLocalPlayer) == 0x2c, "CNetSession::dpidLocalPlayer");
static_assert(offsetof(CNetSession, nLocalPlayerSlot) == 0x30, "CNetSession::nLocalPlayerSlot");
static_assert(offsetof(CNetSession, csLock) == 0x34, "CNetSession::csLock");
static_assert(offsetof(CNetSession, pNetIdCounters) == 0x4c, "CNetSession::pNetIdCounters");
static_assert(offsetof(CNetSession, pPacketDispatcher) == 0x8c, "CNetSession::pPacketDispatcher");
static_assert(offsetof(CNetSession, nBandwidth) == 0xfc, "CNetSession::nBandwidth");

// ---------------------------------------------------------------------------
// Packet dispatcher at transport +0x8c (Mem_Alloc(0x18) + Ctor 0x004077e0) and its
// 12-byte handler records. One definition for d3dapp.cpp, mpsetup.cpp, net_opcodes.cpp
// and net_transport.cpp (review 4.1 / HC3, work log 11.54); the names are
// net_transport.cpp's. +0x00 is the CDynArray of records (Ctor: elemSize 0xc, capacity
// 0x20, growBy 8); +0x04/+0x08 are its data pointer and count, copied in and sorted by
// the rebuild pass (0x00410660) while +0x0c is set; +0x10/+0x14 are set when any
// handler has its +0x08 / +0x0c flag (0x00517a26 / 0x00517a30, 0x0041078f / 0x0041079b).
// ---------------------------------------------------------------------------
struct CDynArray; // containers.h
struct SNetHandlerEntry {
    uint32_t uWireOpcode; // +0x00 sort and search key (unsigned compare 0x00407850)
    void    *pfnFactory;  // +0x04 handler factory; entries with the same factory share one object
    void    *pHandlerObj; // +0x08 (MOV EBP,[EAX+8] 0x005178ba)
};
static_assert(sizeof(SNetHandlerEntry) == 0x0c, "SNetHandlerEntry size (qsort PUSH 0xc 0x005179f8)");
static_assert(offsetof(SNetHandlerEntry, pHandlerObj) == 0x08, "SNetHandlerEntry::pHandlerObj");

struct CNetPacketDispatcher {
    CDynArray        *pArray;            // +0x00 (MOV [EDI],ESI 0x00407836)
    SNetHandlerEntry *pSortedTable;      // +0x04
    int32_t           nSortedCount;      // +0x08
    int32_t           bNeedsRebuild;     // +0x0c (CMP [ESI+0xc],0 0x00517898)
    int32_t           bHasPreSendHooks;  // +0x10
    int32_t           bHasPostSendHooks; // +0x14
};
static_assert(sizeof(CNetPacketDispatcher) == 0x18, "CNetPacketDispatcher size");
static_assert(offsetof(CNetPacketDispatcher, pSortedTable) == 0x04, "CNetPacketDispatcher::pSortedTable");
static_assert(offsetof(CNetPacketDispatcher, nSortedCount) == 0x08, "CNetPacketDispatcher::nSortedCount");
static_assert(offsetof(CNetPacketDispatcher, bNeedsRebuild) == 0x0c, "CNetPacketDispatcher::bNeedsRebuild");
static_assert(offsetof(CNetPacketDispatcher, bHasPreSendHooks) == 0x10, "CNetPacketDispatcher::bHasPreSendHooks");
static_assert(offsetof(CNetPacketDispatcher, bHasPostSendHooks) == 0x14, "CNetPacketDispatcher::bHasPostSendHooks");

// ---------------------------------------------------------------------------
// DirectPlay-style network session description, 0x54 bytes. Promoted from
// net_chat.cpp's file-local copy (I63 chunk 4 / P114e) to mpsetup.h in I64/M115,
// because the string-ownership tail of the same class (0x00405c50 FreeStrings,
// 0x00405c80 SetSessionName, 0x00405cf0 SetPassword, 0x00405d60 Assign) is rebuilt
// in src/game/net_sync.cpp. Field names follow the DirectPlay SESSION_DESCRIPTION
// shape (P114e hypothesis). The size is proven by the +0x50 stores (Init at
// 0x00405b50: param_1[0x14]=0; Assign re-reads [EBP+0x50] at 0x00405e22/0x00405e36),
// and +0x30 / +0x34 are the heap strings free/realloc'd in 0x00405c50..0x00405e42
// (asm read in full, session 326; re-read for Init/CopyCtor in session 296).
// ---------------------------------------------------------------------------
struct CNetSessionDesc {
    uint32_t dwSize;              // +0x00 (set to 0x50 by CNetSessionDesc_Init 0x00405b50)
    uint32_t dwFlags;             // +0x04
    GUID guidInstance;            // +0x08
    GUID guidApplication;         // +0x18
    uint32_t dwMaxPlayers;        // +0x28
    uint32_t dwCurrentPlayers;    // +0x2c
    char *lpszSessionNameA;       // +0x30 (free/realloc at 0x00405c53 / 0x00405c85 / 0x00405d77)
    char *lpszPasswordA;          // +0x34 (free/realloc at 0x00405c63 / 0x00405cf5 / 0x00405d7a)
    uint32_t dwReserved1;         // +0x38
    uint32_t dwReserved2;         // +0x3c
    uint32_t dwUser1;             // +0x40
    uint32_t dwUser2;             // +0x44
    uint32_t dwUser3;             // +0x48
    uint32_t dwUser4;             // +0x4c
    uint32_t dwReserved;          // +0x50 (Init 0x00405c24/37 zero; Assign copies 0x00405e22..25)
};
static_assert(sizeof(CNetSessionDesc) == 0x54, "sizeof(CNetSessionDesc)");
static_assert(offsetof(CNetSessionDesc, lpszSessionNameA) == 0x30, "CNetSessionDesc::lpszSessionNameA");
static_assert(offsetof(CNetSessionDesc, lpszPasswordA) == 0x34, "CNetSessionDesc::lpszPasswordA");
static_assert(offsetof(CNetSessionDesc, dwReserved) == 0x50, "CNetSessionDesc::dwReserved");

// net-id pool/hash asserts are placed after the CNetIdHashNode definition below
// (the types must be complete for offsetof/sizeof).

// net-id node pool + hash inside the sync manager, pinned by the inlined
// Floatstone_RegisterNetId 0x00464960 (session 262): LEA ESI,[EAX+0x38] (0x0046498c),
// pool head +0x38 / chunkCount +0x3c, hash count +0x44 (DIV divisor 0x004649cd),
// buckets +0x48 (0x004649d7), mask +0x4c (AND 0x004649c3). Node is 12 bytes:
// key +0x00 (doubles as the pool free-next while queued, 0x004649af), value +0x04,
// bucket chain +0x08.
struct CNetIdHashNode;
struct CNetIdPool {
    CNetIdHashNode *freeHead;      // +0x00 (manager +0x38)
    int32_t         chunkCount;    // +0x04: grow arg PUSH EAX 0x0046499d
    uint8_t         pad_08[4];     // +0x08: GrowChunk-managed, not read here
};
struct CNetIdHash {
    uint32_t         count;        // +0x00: used only when mask == 0
    CNetIdHashNode **buckets;      // +0x04
    uint32_t         mask;         // +0x08: power-of-two-1 when buckets were sized so
};
struct CNetWorldSyncManager {
    CNetSession *pSession;         // +0x00 (MOV ECX,[EAX] at 0x00514bf7)
    uint8_t      unk_04[0x24 - 0x04];
    int32_t      bSessionLocked;   // +0x24 (I55: MOV [EAX+0x24],1 at 0x005180ff, =0 at
                                   //   0x00518114, around the lock/unlock calls
                                   //   0x0040fc00 / 0x0040fc80)
    uint8_t      unk_28[0x38 - 0x28];
    CNetIdPool   idPool;           // +0x38
    CNetIdHash   idHash;           // +0x44
};
static_assert(offsetof(CNetWorldSyncManager, bSessionLocked) == 0x24, "manager +0x24");
struct CNetIdHashNode {
    union {
        uint32_t       key;        // +0x00 (netId; = free-next while in the pool)
        CNetIdHashNode *freeNext;
    };
    void          *value;          // +0x04 (the deposit object)
    CNetIdHashNode *chain;         // +0x08
};
static_assert(offsetof(CNetWorldSyncManager, idPool) == 0x38, "CNetWorldSyncManager::idPool");
static_assert(offsetof(CNetWorldSyncManager, idHash) == 0x44, "CNetWorldSyncManager::idHash");
static_assert(sizeof(CNetIdHashNode) == 12, "CNetIdHashNode size");

// ---------------------------------------------------------------------------
// Per-entity net proxy (0x134, allocated from the 0x134-byte CFreeListPool at
// manager +0x08 by CFreeListPool_Grow_0x134 0x00401f30) and its delayed-packet node
// (0x114). One definition for net_sync.cpp and st_net_sync.cpp (review 4.1 / HC3,
// work log 11.61); names and comments of net_sync.cpp, moved unchanged.
// ---------------------------------------------------------------------------
// One network-delayed packet node: 0x114 bytes. Intrusive {pNext,pPrev} head, as
// containers.h documents for SDoublyLinkedList nodes (M112 naming kept canonical).
struct SNetDelayedEvent {
    SNetDelayedEvent *pNext;    // +0x00
    SNetDelayedEvent *pPrev;    // +0x04
    uint32_t opcode;            // +0x08
    uint32_t uNetObjectId;      // +0x0C (first dword of the wire payload)
    uint32_t nSequenceNum;      // +0x10 (second dword of the wire payload)
    uint8_t payload[0x100];     // +0x14 (rest of the payload; payload total 0x108)
};
static_assert(sizeof(SNetDelayedEvent) == 0x114, "SNetDelayedEvent size");
static_assert(offsetof(SNetDelayedEvent, opcode) == 0x08, "SNetDelayedEvent::opcode");
static_assert(offsetof(SNetDelayedEvent, uNetObjectId) == 0x0C, "SNetDelayedEvent::uNetObjectId");
static_assert(offsetof(SNetDelayedEvent, payload) == 0x14, "SNetDelayedEvent::payload");

struct CNetEntityProxy {
    void *pEntity;                            // +0x00 (CGameEntity*)
    uint32_t uNetObjectId;                    // +0x04
    void *pNetTransport;                      // +0x08
    uint32_t nSequenceNum;                    // +0x0C
    SNetDelayedEvent *pDelayedPacketFreeList; // +0x10 (own node pool: head)
    int32_t delayedPacketGrowCount;           // +0x14 (own node pool: block count)
    CDynArray *pDelayedPacketSlabArray;       // +0x18 (own node pool: slab array)
    SNetDelayedEvent *pDelayedPacketListHead; // +0x1C
    SNetDelayedEvent *pDelayedPacketListTail; // +0x20
    uint32_t coalesceObjectId;                // +0x24
    uint32_t coalesceSeq;                     // +0x28
    uint8_t coalesceCount;                    // +0x2C
    uint8_t coalescePairs[0xFC];              // +0x2D (object/seq pairs)
    uint8_t pad_129[3];                       // +0x129..+0x12B
    uint32_t bCoalesceActive;                 // +0x12C
    CNetEntityProxy *pNextInHashBucket;       // +0x130
};
static_assert(sizeof(CNetEntityProxy) == 0x134, "CNetEntityProxy size");
static_assert(offsetof(CNetEntityProxy, pEntity) == 0x00, "CNetEntityProxy::pEntity");
static_assert(offsetof(CNetEntityProxy, uNetObjectId) == 0x04, "CNetEntityProxy::uNetObjectId");
static_assert(offsetof(CNetEntityProxy, pNextInHashBucket) == 0x130, "CNetEntityProxy::pNextInHashBucket");

// ---------------------------------------------------------------------------
// The 0x90 network session facade (methods CNetWorldSyncManager_* in d3dapp.cpp,
// e.g. SetCallbacks 0x0041c990 stores +0x50..+0x5c). One definition for d3dapp.cpp
// and st_d3dapp.cpp (review 4.1 / HC3, work log 11.60); names and comments of
// d3dapp.cpp, moved unchanged. st_d3dapp.cpp had a view with only +0x50..+0x5c named.
// CNetWorldSyncManager above looks like a second view of the same object
// (+0x00 pSession; idPool/idHash at +0x38/+0x44 cover objectHash +0x38..+0x50;
// +0x24 is bSessionLocked there and bRejectNewPlayers here): not merged, not
// asm-checked.
// ---------------------------------------------------------------------------
struct CNetMessageQueueMap;  // d3dapp.cpp / st_d3dapp.cpp
struct CNetPacketLogger;     // d3dapp.cpp

struct CNetObjectHashTable {
    int32_t nElemSize;        // +0x00
    int32_t nBlockCount;      // +0x04
    CDynArray *pSlabs;        // +0x08
    int32_t nBucketCount;     // +0x0C
    void *pBuckets;           // +0x10
    uint32_t uBucketMask;     // +0x14
};
static_assert(sizeof(CNetObjectHashTable) == 0x18, "CNetObjectHashTable size");
static_assert(offsetof(CNetObjectHashTable, nElemSize) == 0x00, "CNetObjectHashTable::nElemSize offset");
static_assert(offsetof(CNetObjectHashTable, nBlockCount) == 0x04, "CNetObjectHashTable::nBlockCount offset");
static_assert(offsetof(CNetObjectHashTable, pSlabs) == 0x08, "CNetObjectHashTable::pSlabs offset");
static_assert(offsetof(CNetObjectHashTable, nBucketCount) == 0x0C, "CNetObjectHashTable::nBucketCount offset");
static_assert(offsetof(CNetObjectHashTable, pBuckets) == 0x10, "CNetObjectHashTable::pBuckets offset");
static_assert(offsetof(CNetObjectHashTable, uBucketMask) == 0x14, "CNetObjectHashTable::uBucketMask offset");

typedef int32_t (__fastcall *NetOnJoinCallbackFn)(void *pContext, int32_t nSlot, const char *szName);
typedef void (__attribute__((thiscall)) *NetOnLeaveCallbackFn)(void *pContext, const char *szName);
typedef void (__attribute__((thiscall)) *NetOnServerDownCallbackFn)(void *pContext);

struct CNetSessionFacade {
    CNetTransport *pTransport;                  // +0x00
    CNetMessageQueueMap *pMessageQueueMap;      // +0x04
    int32_t unk_08;                             // +0x08
    int32_t bHostConfigured;                    // +0x0C
    int32_t nGameParamA;                        // +0x10
    int32_t bIsTeamGame;                        // +0x14
    int32_t nSavedMaxPlayers;                   // +0x18
    int32_t nMaxPlayers;                        // +0x1C
    int32_t nConnectedPlayers;                  // +0x20
    int32_t bRejectNewPlayers;                  // +0x24
    int32_t bManualStart;                       // +0x28
    int32_t nConnectionStatus;                  // +0x2C
    HWND hStatusDlg;                            // +0x30
    CDynArray *pIgnoredDPIDs;                   // +0x34
    CNetObjectHashTable objectHash;             // +0x38 (size 0x18, ends at +0x50)
    NetOnJoinCallbackFn pfnOnJoin;              // +0x50
    NetOnLeaveCallbackFn pfnOnLeave;            // +0x54
    NetOnServerDownCallbackFn pfnOnServerDown;  // +0x58
    void *pCallbackContext;                     // +0x5C
    int32_t bPreGameSyncPaused;                 // +0x60
    int32_t bLocalReadySent;                    // +0x64 (0x0041d9e2 stores the result of
                                                //   NetSend_BroadcastOpcode_0C 0x0040d620;
                                                //   read at 0x0041dce7 before the ready cue)
    int32_t anPlayerReady[4];                   // +0x68..+0x74 (0x0041dc55 MOV [EBP+EDX*4+
                                                //   0x68],1 per slot; tested 0x0041dd4e)
    int32_t uBattleStartTime;                   // +0x78 (0x0041dd7a = timeGetTime+0xfa;
                                                //   compared 0x0041dab0)
    int32_t bServerDown;                        // +0x7C
    int32_t bServerDownNotified;                // +0x80
    void *pWorldSyncMgr;                        // +0x84
    void *pCommandQueue36;                      // +0x88
    CNetPacketLogger *pPacketLogger;            // +0x8C
};
static_assert(sizeof(CNetSessionFacade) == 0x90, "CNetSessionFacade size");
static_assert(offsetof(CNetSessionFacade, pTransport) == 0x00, "CNetSessionFacade::pTransport offset");
static_assert(offsetof(CNetSessionFacade, pMessageQueueMap) == 0x04, "CNetSessionFacade::pMessageQueueMap offset");
static_assert(offsetof(CNetSessionFacade, unk_08) == 0x08, "CNetSessionFacade::unk_08 offset");
static_assert(offsetof(CNetSessionFacade, bHostConfigured) == 0x0C, "CNetSessionFacade::bHostConfigured offset");
static_assert(offsetof(CNetSessionFacade, nGameParamA) == 0x10, "CNetSessionFacade::nGameParamA offset");
static_assert(offsetof(CNetSessionFacade, bIsTeamGame) == 0x14, "CNetSessionFacade::bIsTeamGame offset");
static_assert(offsetof(CNetSessionFacade, nSavedMaxPlayers) == 0x18, "CNetSessionFacade::nSavedMaxPlayers offset");
static_assert(offsetof(CNetSessionFacade, nMaxPlayers) == 0x1C, "CNetSessionFacade::nMaxPlayers offset");
static_assert(offsetof(CNetSessionFacade, nConnectedPlayers) == 0x20, "CNetSessionFacade::nConnectedPlayers offset");
static_assert(offsetof(CNetSessionFacade, bRejectNewPlayers) == 0x24, "CNetSessionFacade::bRejectNewPlayers offset");
static_assert(offsetof(CNetSessionFacade, bManualStart) == 0x28, "CNetSessionFacade::bManualStart offset");
static_assert(offsetof(CNetSessionFacade, nConnectionStatus) == 0x2C, "CNetSessionFacade::nConnectionStatus offset");
static_assert(offsetof(CNetSessionFacade, hStatusDlg) == 0x30, "CNetSessionFacade::hStatusDlg offset");
static_assert(offsetof(CNetSessionFacade, pIgnoredDPIDs) == 0x34, "CNetSessionFacade::pIgnoredDPIDs offset");
static_assert(offsetof(CNetSessionFacade, objectHash) == 0x38, "CNetSessionFacade::objectHash offset");
static_assert(offsetof(CNetSessionFacade, pfnOnJoin) == 0x50, "CNetSessionFacade::pfnOnJoin offset");
static_assert(offsetof(CNetSessionFacade, pfnOnLeave) == 0x54, "CNetSessionFacade::pfnOnLeave offset");
static_assert(offsetof(CNetSessionFacade, pfnOnServerDown) == 0x58, "CNetSessionFacade::pfnOnServerDown offset");
static_assert(offsetof(CNetSessionFacade, pCallbackContext) == 0x5C, "CNetSessionFacade::pCallbackContext offset");
static_assert(offsetof(CNetSessionFacade, bLocalReadySent) == 0x64, "facade pre-game sync +0x64");
static_assert(offsetof(CNetSessionFacade, anPlayerReady) == 0x68, "facade per-slot ready flags +0x68");
static_assert(offsetof(CNetSessionFacade, uBattleStartTime) == 0x78, "facade battle start tick +0x78");
static_assert(offsetof(CNetSessionFacade, bServerDown) == 0x7C, "CNetSessionFacade::bServerDown offset");
static_assert(offsetof(CNetSessionFacade, bServerDownNotified) == 0x80, "CNetSessionFacade::bServerDownNotified offset");
static_assert(offsetof(CNetSessionFacade, pWorldSyncMgr) == 0x84, "CNetSessionFacade::pWorldSyncMgr offset");
static_assert(offsetof(CNetSessionFacade, pCommandQueue36) == 0x88, "CNetSessionFacade::pCommandQueue36 offset");
static_assert(offsetof(CNetSessionFacade, pPacketLogger) == 0x8C, "CNetSessionFacade::pPacketLogger offset");

// ---------------------------------------------------------------------------
// Text string table behind [0x005ba2e8]: arrays of const char * (index = setting value).
// ---------------------------------------------------------------------------
struct STextStringTable {
    const char **ppszMenuTooltips;     // +0x00 (menu.cpp)
    uint8_t      unk_04[0x08];
    const char **ppszDefaultTeamNames; // +0x0c (0x0051068b)
    uint8_t      unk_10[0x04];
    const char **ppszValleyNames;      // +0x14 (0x00514822)
    const char **ppszObjectivesMode0;  // +0x18 (0x005146fe)
    const char **ppszObjectivesMode1;  // +0x1c (0x0051471a)
    uint8_t      unk_20[0x04];
    const char **ppszResourceLevels;   // +0x24 (0x00514902)
    const char **ppszSkillLevels;      // +0x28 (0x005149c7)
    const char **ppszRegeneration;     // +0x2c (0x00514973)
    uint8_t      unk_30[0x04];
    const char **ppszFortClasses;      // +0x34 (0x005141a1)
    const char **ppszMpSlotTypes;      // +0x38 (M106 STEP 1)
    const char **ppszMiscLabels;       // +0x3c (M106 STEP 1)
    const char **ppszSpSlotTypes;      // +0x40 (M106 STEP 1)
    const char **ppszValleyTitles;     // +0x44 (0x00515014)
};
static_assert(offsetof(STextStringTable, ppszDefaultTeamNames) == 0x0c, "STextStringTable +0x0c");
static_assert(offsetof(STextStringTable, ppszFortClasses) == 0x34, "STextStringTable +0x34");
static_assert(offsetof(STextStringTable, ppszValleyTitles) == 0x44, "STextStringTable +0x44");

// ---------------------------------------------------------------------------
// CMultiplayerDropdownMenu (0x44 bytes, PUSH 0x44; CALL 0x00523420 in every dropdown opener of 0x00511cb0; ctor 0x00518860
// thiscall RET 0x14 (items, count, x, y, int *target)). +0x08 item count and +0x18 hovered
// index seen at 0x00511d33/0x00511d37 (Esc-style close picks the last item); the other
// members per M106 STEP 1, checked by the I55 bodies (0x00518860..0x00518ee0).
// ---------------------------------------------------------------------------
#pragma pack(push, 1)
struct CMultiplayerDropdownMenu {
    char   **m_ppItems;         // +0x00
    int32_t  unk_04;            // +0x04
    int32_t  m_nItemCount;      // +0x08
    int32_t  unk_0c;            // +0x0c
    int32_t *m_pTargetValue;    // +0x10
    int32_t  m_nInitialIndex;   // +0x14
    int32_t  m_nHoveredIndex;   // +0x18
    int32_t  m_nLineHeight;     // +0x1c
    RECT     m_rcLocal;         // +0x20
    RECT     m_rcScreen;        // +0x30
    IDirectDrawSurface2 *m_pSurface; // +0x40
};
#pragma pack(pop)
static_assert(offsetof(CMultiplayerDropdownMenu, m_nItemCount) == 0x08, "dropdown +0x08");
static_assert(offsetof(CMultiplayerDropdownMenu, m_nHoveredIndex) == 0x18, "dropdown +0x18");
static_assert(sizeof(CMultiplayerDropdownMenu) == 0x44, "sizeof(CMultiplayerDropdownMenu)");

// ---------------------------------------------------------------------------
// CMultiplayerSetupScreen + its fort entries
// ---------------------------------------------------------------------------
struct CMultiLineTextEdit;
struct CSingleLineTextEdit;
struct CMultiplayerDropdownMenu;

#pragma pack(push, 1)
struct SPlayerFortEntry {
    int32_t nFortClass;          // +0x000
    char szFilePath[256];        // +0x004
    char szFortName[256];        // +0x104
    char szClassName[256];       // +0x204
    int32_t unk_304;             // +0x304
    int32_t unk_308;             // +0x308
    SPlayerFortEntry *pNext;     // +0x30c
    int32_t unk_310;             // +0x310
};
#pragma pack(pop)
static_assert(offsetof(SPlayerFortEntry, unk_308) == 0x308, "SPlayerFortEntry::unk_308");
static_assert(offsetof(SPlayerFortEntry, pNext) == 0x30c, "SPlayerFortEntry::pNext");
static_assert(offsetof(SPlayerFortEntry, unk_310) == 0x310, "SPlayerFortEntry::unk_310");
static_assert(sizeof(SPlayerFortEntry) == 0x314, "sizeof(SPlayerFortEntry)");

struct STeamStringPair {
    char *pszCurrent; // +0x00
    char *pszSaved;   // +0x04  (ctor stores the team INDEX i here as a value, 0x00510688)
};
static_assert(sizeof(STeamStringPair) == 0x08, "sizeof(STeamStringPair)");

#pragma pack(push, 1)
struct CMultiplayerSetupScreen {
    int32_t unk_00;                         // +0x0000
    int32_t m_nNeedsRefresh;                // +0x0004
    int32_t m_nLocalPlayerSlot;             // +0x0008
    int32_t m_anTeamIndex[4];               // +0x000c
    int32_t m_anDefaultTeamIndex[4];        // +0x001c
    int32_t m_nGameMode;                    // +0x002c
    int32_t m_nLastValleyIndex;             // +0x0030
    int32_t m_nValleyIndex;                 // +0x0034
    int32_t m_nObjectiveIndex;              // +0x0038
    int32_t m_nObjectiveCount;              // +0x003c
    int32_t m_anValleyScrollOffset[13];     // +0x0040
    int32_t m_anValleyMissionCount[13];     // +0x0074
    int32_t m_anValleySelectedMission[13];  // +0x00a8
    int32_t m_nResourceLevel;               // +0x00dc
    int32_t m_nSkillLevel;                  // +0x00e0
    int32_t m_nRegeneration;                // +0x00e4
    int32_t m_nLastCursorBlinkTime;         // +0x00e8
    int32_t m_anSlotState[4];               // +0x00ec
    int32_t m_anLastSlotState[4];           // +0x00fc
    int32_t m_anFortSelectionType[4];       // +0x010c
    int32_t m_nVisibleMissionRows;          // +0x011c
    int32_t m_nLastMouseClickTime;          // +0x0120
    int32_t m_nLastSelectedMission;         // +0x0124
    int32_t m_nBriefingTextHeight;          // +0x0128
    int32_t m_nActivePlayerCount;           // +0x012c
    int32_t m_anMissionIds[34];             // +0x0130..+0x01b7
    int32_t m_nTeamCount;                   // +0x01b8
    uint8_t m_uExitSubState;                // +0x01bc
    uint8_t m_bMouseHeldOver500ms;          // +0x01bd
    uint8_t m_bMissionCanScrollUp;          // +0x01be
    uint8_t m_bBriefingCanScrollUp;         // +0x01bf
    uint8_t m_bMissionCanScrollDown;        // +0x01c0
    uint8_t m_bBriefingCanScrollDown;       // +0x01c1
    uint8_t m_bCursorBlinkVisible;          // +0x01c2
    uint8_t m_abSlotOccupied[4];            // +0x01c3..+0x01c6
    uint8_t m_abSlotReady[4];               // +0x01c7..+0x01ca
    uint8_t m_abTeamLocked[4];              // +0x01cb..+0x01ce
    int8_t m_nActiveTextEditId;             // +0x01cf
    uint8_t m_bIsSinglePlayer;              // +0x01d0
    int8_t m_nDropdownSlotIndex;            // +0x01d1
    uint8_t unk_01d2[2];                    // +0x01d2..+0x01d3
    const char *m_apszDefaultTeamNames[4];  // +0x01d4..+0x01e3
    const char *m_apszMissionTitles[30];    // +0x01e4..+0x025b
    char **m_ppDropdownStrings;             // +0x025c
    float m_fStepX_260;                     // +0x0260  (0x00511125 FSTP, mouseX/10)
    float m_fCurX1_264;                     // +0x0264  (0x005111af)
    float m_fStepX2_268;                    // +0x0268  (0x00511151, (width-mouseX)/10)
    float m_fCurX2_26c;                     // +0x026c  (0x005111c1)
    float m_fStepY_270;                     // +0x0270  (0x00511176)
    float m_fCurY1_274;                     // +0x0274  (0x005111d3)
    float m_fStepY2_278;                    // +0x0278  (0x0051119d)
    float m_fCurY2_27c;                     // +0x027c  (0x005111e5)
    uint8_t m_uHitZone;                     // +0x0280
    uint8_t m_uPrevHitZone;                 // +0x0281 (0x00511bf7 MOV byte [ECX+0x281],AL)
    uint8_t unk_0282[2];                    // +0x0282..+0x0283
    uint8_t *m_pHitMask_284;                // +0x0284 (0x00511c88 ADD EAX,[ECX+0x284]);
                                            // through +0x0287
    RECT m_rcTransition;                    // +0x0288..+0x0297 (0x0051197f LEA EDI,[ESI+0x288])
    RECT m_arcTeamBanner[4];                // +0x0298..+0x02d7
    RECT m_arcPlayerSlotDirty[4];           // +0x02d8..+0x0317
    int32_t m_nMissionListX;                // +0x0318
    int32_t m_nMissionListY;                // +0x031c
    uint8_t unk_0320[0x18];                 // +0x0320..+0x0337
    RECT m_rcMissionScrollUp;               // +0x0338..+0x0347
    RECT m_rcBriefingScrollUp;              // +0x0348..+0x0357
    RECT m_rcMissionScrollDown;             // +0x0358..+0x0367
    RECT m_rcBriefingScrollDown;            // +0x0368..+0x0377
    RECT m_rcBriefingSurface;               // +0x0378..+0x0387
    RECT m_rcBriefingScreenDst;             // +0x0388..+0x0397
    RECT m_rcBriefingViewport;              // +0x0398..+0x03a7
    SPlayerFortEntry m_aCurrentForts[4];    // +0x03a8..+0x0ff7
    SPlayerFortEntry m_aDefaultForts[4];    // +0x0ff8..+0x1c47
    CMultiLineTextEdit *m_apChatEdits[4];   // +0x1c48..+0x1c57
    CSingleLineTextEdit *m_apNameEdits[4];  // +0x1c58..+0x1c67
    CSingleLineTextEdit *m_apTeamEdits[4];  // +0x1c68..+0x1c77
    STeamStringPair m_aTeamStrings[4];      // +0x1c78..+0x1c97
    void *m_pDirtyRectTracker;              // +0x1c98
    CMultiplayerDropdownMenu *m_pActiveDropdown; // +0x1c9c
    IDirectDrawSurface2 *m_pBriefingSurface;// +0x1ca0
    CSpriteSurface *m_pHighlightSprite;     // +0x1ca4
    uint8_t unk_1ca8[0x3c];                 // +0x1ca8..+0x1ce3 (CSpriteSurface, ctor'd/loaded)
    CSpriteSurface m_sprBriefingBtn;        // +0x1ce4
    CSpriteSurface m_sprReturnBtn;          // +0x1d20
    CSpriteSurface m_sprPlayGameBtn;        // +0x1d5c
    CSpriteSurface m_sprMissionBtn;         // +0x1d98
    CSpriteSurface m_sprObjectiveBtn;       // +0x1dd4
    CSpriteSurface m_sprRegenBtn;           // +0x1e10
    CSpriteSurface m_sprResourcesBtn;       // +0x1e4c
    CSpriteSurface m_sprSkillBtn;           // +0x1e88
    CSpriteSurface m_sprValleyBtn;          // +0x1ec4
    CSpriteSurface m_asprNameBox[4];        // +0x1f00..+0x1fef
    CSpriteSurface m_asprFortClassBox[4];   // +0x1ff0..+0x20df
    CSpriteSurface m_asprFortNameBox[4];    // +0x20e0..+0x21cf
    CSpriteSurface m_sprUnk_21d0;           // +0x21d0..+0x220b
    CSpriteSurface m_asprNotReady[3];       // +0x220c..+0x22bf (ctor loops 4 from 0x21d0)
    uint8_t unk_22c0[0x12c];                // +0x22c0..+0x23eb (ctor loops 4 from 0x22c0)
    CSpriteSurface m_asprReady[3];          // +0x23ec..+0x249f (ctor loops 4 from 0x23b0)
    CSpriteSurface m_sprUnk_24a0;           // +0x24a0..+0x24db
    CSpriteSurface m_asprTeamBox[4];        // +0x24dc..+0x25cb
    uint8_t unk_25cc[0xf0];                 // +0x25cc..+0x26bb (ctor loops 4 from 0x25cc)
    CSpriteSurface m_sprDropdownBorderL;    // +0x26bc..+0x26f7
    CSpriteSurface m_sprDropdownBorderR;    // +0x26f8..+0x2733
    CSpriteSurface m_sprDropdownBorderT;    // +0x2734..+0x276f
    CSpriteSurface m_sprDropdownBorderB;    // +0x2770..+0x27ab
    uint8_t unk_27ac[0xf0];                 // +0x27ac..+0x289b (ctor loops 4 from 0x27ac)
    CSpriteSurface m_asprTeamColorBanner[4];// +0x289c..+0x298b
    uint8_t unk_298c[0x40];                 // +0x298c..+0x29cb (two CSpriteSurfaces 298c/29c8)
    RECT m_rcMissionListDirty;              // +0x29cc..+0x29db
    uint8_t unk_29dc[0x28];                 // +0x29dc..+0x2a03
    CSpriteSurface m_sprScrollArrowNormal;  // +0x2a04..+0x2a3f
    CSpriteSurface m_sprScrollArrowHover;   // +0x2a40..+0x2a7b
    CSpriteSurface *m_pMissionScrollUpSprite;   // +0x2a7c
    CSpriteSurface *m_pBriefingScrollUpSprite;  // +0x2a80
    CSpriteSurface *m_pMissionScrollDownSprite; // +0x2a84
    CSpriteSurface *m_pBriefingScrollDownSprite;// +0x2a88
    int32_t m_nUnkParam2a8c;                // +0x2a8c (ctor arg 2)
    int32_t m_bBandwidthWarningShown;       // +0x2a90
    uint8_t m_abLastHostSettings[12];       // +0x2a94..+0x2a9f
    uint8_t m_abLastSlotPackets[4][0x82];   // +0x2aa0..+0x2ca7
    uint32_t m_uNextPeriodicSyncTick;       // +0x2ca8
    char m_szLastSentChat[256];             // +0x2cac..+0x2dab
    uint32_t m_uNextFastChatSyncTick;       // +0x2dac
    uint32_t m_uNextSlowChatSyncTick;       // +0x2db0
    void *m_pKickedDpidArray;               // +0x2db4
    int32_t m_abSlotKickedPending[4];       // +0x2db8..+0x2dc7
};
#pragma pack(pop)
static_assert(offsetof(CMultiplayerSetupScreen, m_nLocalPlayerSlot) == 0x0008, "0008");
static_assert(offsetof(CMultiplayerSetupScreen, m_anValleyScrollOffset) == 0x0040, "0040");
static_assert(offsetof(CMultiplayerSetupScreen, m_anValleyMissionCount) == 0x0074, "0074");
static_assert(offsetof(CMultiplayerSetupScreen, m_anValleySelectedMission) == 0x00a8, "00a8");
static_assert(offsetof(CMultiplayerSetupScreen, m_anFortSelectionType) == 0x010c, "010c");
static_assert(offsetof(CMultiplayerSetupScreen, m_nVisibleMissionRows) == 0x011c, "011c");
static_assert(offsetof(CMultiplayerSetupScreen, m_nLastSelectedMission) == 0x0124, "0124");
static_assert(offsetof(CMultiplayerSetupScreen, m_nActivePlayerCount) == 0x012c, "012c");
static_assert(offsetof(CMultiplayerSetupScreen, m_uExitSubState) == 0x01bc, "01bc");
static_assert(offsetof(CMultiplayerSetupScreen, m_bMissionCanScrollUp) == 0x01be, "01be");
static_assert(offsetof(CMultiplayerSetupScreen, m_bMissionCanScrollDown) == 0x01c0, "01c0");
static_assert(offsetof(CMultiplayerSetupScreen, m_bCursorBlinkVisible) == 0x01c2, "01c2");
static_assert(offsetof(CMultiplayerSetupScreen, m_abTeamLocked) == 0x01cb, "01cb");
static_assert(offsetof(CMultiplayerSetupScreen, m_bIsSinglePlayer) == 0x01d0, "01d0");
static_assert(offsetof(CMultiplayerSetupScreen, m_apszDefaultTeamNames) == 0x01d4, "01d4");
static_assert(offsetof(CMultiplayerSetupScreen, m_ppDropdownStrings) == 0x025c, "025c");
static_assert(offsetof(CMultiplayerSetupScreen, m_fStepX_260) == 0x0260, "0260");
static_assert(offsetof(CMultiplayerSetupScreen, m_fCurY2_27c) == 0x027c, "027c");
static_assert(offsetof(CMultiplayerSetupScreen, m_uHitZone) == 0x0280, "0280");
static_assert(offsetof(CMultiplayerSetupScreen, m_pHitMask_284) == 0x0284, "0284");
static_assert(offsetof(CMultiplayerSetupScreen, m_rcTransition) == 0x0288, "0288");
static_assert(offsetof(CMultiplayerSetupScreen, m_nMissionListX) == 0x0318, "0318");
static_assert(offsetof(CMultiplayerSetupScreen, m_nMissionListY) == 0x031c, "031c");
static_assert(offsetof(CMultiplayerSetupScreen, m_rcMissionScrollUp) == 0x0338, "0338");
static_assert(offsetof(CMultiplayerSetupScreen, m_rcBriefingScrollUp) == 0x0348, "0348");
static_assert(offsetof(CMultiplayerSetupScreen, m_rcMissionScrollDown) == 0x0358, "0358");
static_assert(offsetof(CMultiplayerSetupScreen, m_rcBriefingScrollDown) == 0x0368, "0368");
static_assert(offsetof(CMultiplayerSetupScreen, m_rcBriefingSurface) == 0x0378, "0378");
static_assert(offsetof(CMultiplayerSetupScreen, m_rcBriefingScreenDst) == 0x0388, "0388");
static_assert(offsetof(CMultiplayerSetupScreen, m_rcBriefingViewport) == 0x0398, "0398");
static_assert(offsetof(CMultiplayerSetupScreen, m_aCurrentForts) == 0x03a8, "03a8");
static_assert(offsetof(CMultiplayerSetupScreen, m_aDefaultForts) == 0x0ff8, "0ff8");
static_assert(offsetof(CMultiplayerSetupScreen, m_apChatEdits) == 0x1c48, "1c48");
static_assert(offsetof(CMultiplayerSetupScreen, m_apNameEdits) == 0x1c58, "1c58");
static_assert(offsetof(CMultiplayerSetupScreen, m_apTeamEdits) == 0x1c68, "1c68");
static_assert(offsetof(CMultiplayerSetupScreen, m_aTeamStrings) == 0x1c78, "1c78");
static_assert(offsetof(CMultiplayerSetupScreen, m_pDirtyRectTracker) == 0x1c98, "1c98");
static_assert(offsetof(CMultiplayerSetupScreen, m_pActiveDropdown) == 0x1c9c, "1c9c");
static_assert(offsetof(CMultiplayerSetupScreen, m_pBriefingSurface) == 0x1ca0, "1ca0");
static_assert(offsetof(CMultiplayerSetupScreen, m_pHighlightSprite) == 0x1ca4, "1ca4");
static_assert(offsetof(CMultiplayerSetupScreen, m_sprBriefingBtn) == 0x1ce4, "1ce4");
static_assert(offsetof(CMultiplayerSetupScreen, m_asprNameBox) == 0x1f00, "1f00");
static_assert(offsetof(CMultiplayerSetupScreen, m_asprFortClassBox) == 0x1ff0, "1ff0");
static_assert(offsetof(CMultiplayerSetupScreen, m_asprFortNameBox) == 0x20e0, "20e0");
static_assert(offsetof(CMultiplayerSetupScreen, m_asprTeamBox) == 0x24dc, "24dc");
static_assert(offsetof(CMultiplayerSetupScreen, m_sprDropdownBorderL) == 0x26bc, "26bc");
static_assert(offsetof(CMultiplayerSetupScreen, m_asprTeamColorBanner) == 0x289c, "289c");
static_assert(offsetof(CMultiplayerSetupScreen, m_sprScrollArrowNormal) == 0x2a04, "2a04");
static_assert(offsetof(CMultiplayerSetupScreen, m_sprScrollArrowHover) == 0x2a40, "2a40");
static_assert(offsetof(CMultiplayerSetupScreen, m_pMissionScrollUpSprite) == 0x2a7c, "2a7c");
static_assert(offsetof(CMultiplayerSetupScreen, m_pBriefingScrollUpSprite) == 0x2a80, "2a80");
static_assert(offsetof(CMultiplayerSetupScreen, m_pMissionScrollDownSprite) == 0x2a84, "2a84");
static_assert(offsetof(CMultiplayerSetupScreen, m_pBriefingScrollDownSprite) == 0x2a88, "2a88");
static_assert(offsetof(CMultiplayerSetupScreen, m_nUnkParam2a8c) == 0x2a8c, "2a8c");
static_assert(offsetof(CMultiplayerSetupScreen, m_bBandwidthWarningShown) == 0x2a90, "2a90");
static_assert(offsetof(CMultiplayerSetupScreen, m_pKickedDpidArray) == 0x2db4, "2db4");
static_assert(offsetof(CMultiplayerSetupScreen, m_abSlotKickedPending) == 0x2db8, "2db8");
static_assert(sizeof(CMultiplayerSetupScreen) == 0x2dc8, "0x2dc8 ctor object (digest M049 note 4)");


// ---------------------------------------------------------------------------
// Lobby net packet for one player slot (0x82 bytes: zeroed by REP STOSD x0x20 + STOSW at
// 0x005183f2; field offsets = the stores of 0x005183e0 and loads of 0x005185b0).
// ---------------------------------------------------------------------------
#pragma pack(push, 1)
struct SNetLobbyPlayerSlotPacket {
    uint8_t unk_00[5];       // +0x00..+0x04 (net header, not touched by pack/unpack)
    uint8_t uSlotState;      // +0x05
    uint8_t uSlotOccupied;   // +0x06
    uint8_t uSlotReady;      // +0x07
    char    szPlayerName[20];// +0x08 (strncpy 0x13)
    char    szTeamName[32];  // +0x1c (strncpy 0x1f)
    uint8_t uTeamIndex;      // +0x3c
    int8_t  nFortSelectType; // +0x3d (MOVSX at 0x0051862b)
    int32_t nFortClass;      // +0x3e
    char    szClassName[32]; // +0x42
    char    szFortName[32];  // +0x62..+0x81
};
#pragma pack(pop)
static_assert(offsetof(SNetLobbyPlayerSlotPacket, nFortClass) == 0x3e, "packet +0x3e");
static_assert(offsetof(SNetLobbyPlayerSlotPacket, szFortName) == 0x62, "packet +0x62");
static_assert(sizeof(SNetLobbyPlayerSlotPacket) == 0x82, "sizeof(SNetLobbyPlayerSlotPacket)");

// ---------------------------------------------------------------------------
// Saved lobby state behind [0x005b7e44] (M107 STEP 1 layout; Clear 0x00518ee0 touches
// +0x1d5 and the two fort arrays at +0x1d8/+0xe28, SaveFromScreen 0x00518f50 the rest).
// ---------------------------------------------------------------------------
#pragma pack(push, 1)
struct CMultiplayerLobbySavedState {
    int32_t m_anTeamIndex[4];               // +0x0000
    int32_t m_nGameMode;                    // +0x0010
    int32_t m_nValleyIndex;                 // +0x0014
    int32_t m_nObjectiveIndex;              // +0x0018
    int32_t m_anValleyScrollOffset[13];     // +0x001c
    int32_t m_anValleySelectedMission[13];  // +0x0050
    int32_t m_anValleyMissionCount[13];     // +0x0084
    int32_t m_nResourceLevel;               // +0x00b8
    int32_t m_nSkillLevel;                  // +0x00bc
    int32_t m_nRegeneration;                // +0x00c0
    int32_t m_anSlotState[4];               // +0x00c4
    int32_t m_anFortSelectionType[4];       // +0x00d4
    char    m_aszPlayerNames[4][20];        // +0x00e4
    char    m_aszTeamStrings[4][20];        // +0x0134
    char    m_aszTeamEditNames[4][20];      // +0x0184
    uint8_t m_bIsSinglePlayer;              // +0x01d4
    uint8_t m_bIsValid;                     // +0x01d5 (0x00518f42)
    uint8_t unk_01d6[2];                    // +0x01d6
    SPlayerFortEntry m_aCurrentForts[4];    // +0x01d8 (0x00518ee9 entry+0x308 = +0x4e0)
    SPlayerFortEntry m_aDefaultForts[4];    // +0x0e28 (0x00518f14 +0x1130)
};
#pragma pack(pop)
static_assert(offsetof(CMultiplayerLobbySavedState, m_bIsValid) == 0x1d5, "saved +0x1d5");
static_assert(offsetof(CMultiplayerLobbySavedState, m_aDefaultForts) == 0xe28, "saved +0xe28");

// ---------------------------------------------------------------------------
// Rebuilt member functions (all thiscall, ECX = the screen). Original VAs in the
// RE_REPLACE_SIG lines of mpsetup.cpp.
// ---------------------------------------------------------------------------
void __attribute__((thiscall)) CMultiplayerSetupScreen_RenderPlayerSlotsAndFortInfo(CMultiplayerSetupScreen *self);        // 0x00513f60
void __attribute__((thiscall)) CMultiplayerSetupScreen_AssignDefaultTeamNamesAndColors(CMultiplayerSetupScreen *self);     // 0x00514490
void __attribute__((thiscall)) CMultiplayerSetupScreen_RenderGameSettingsAndButtons(CMultiplayerSetupScreen *self);        // 0x005145e0
void __attribute__((thiscall)) CMultiplayerSetupScreen_RenderTextEditCursorBlink(CMultiplayerSetupScreen *self);           // 0x005149e0
void __attribute__((thiscall)) CMultiplayerSetupScreen_UpdateSlotStatesAndCheckBandwidth(CMultiplayerSetupScreen *self);   // 0x00514ba0
void __attribute__((thiscall)) CMultiplayerSetupScreen_RenderMissionListAndBriefingPreview(CMultiplayerSetupScreen *self); // 0x00514f10
void __attribute__((thiscall)) CMultiplayerSetupScreen_HandleMissionListScrollAndSelect(CMultiplayerSetupScreen *self);    // 0x00515310
void __attribute__((thiscall)) CMultiplayerSetupScreen_HandleMouseAndKeyboardInput(CMultiplayerSetupScreen *self,
                                                                              const char **pTooltip, int32_t *pZoneId); // 0x00511cb0 RET 8
void __attribute__((thiscall)) CMultiplayerSetupScreen_HandleBriefingTextScroll(CMultiplayerSetupScreen *self);          // 0x00515630
void __attribute__((thiscall)) CMultiplayerSetupScreen_FormatMissionBriefingSurface(CMultiplayerSetupScreen *self);       // 0x005157d0
void __attribute__((thiscall)) CMultiplayerSetupScreen_PackPlayerSlotNetState(CMultiplayerSetupScreen *self, int32_t slot,
                                                                              SNetLobbyPlayerSlotPacket *out);           // 0x005183e0 RET 8
void __attribute__((thiscall)) CMultiplayerSetupScreen_UnpackHostSettingsNetState(CMultiplayerSetupScreen *self, const uint8_t *pkt); // 0x005184b0 RET 4
void __attribute__((thiscall)) CMultiplayerSetupScreen_UnpackPlayerSlotNetState(CMultiplayerSetupScreen *self, int32_t slot,
                                                                                const SNetLobbyPlayerSlotPacket *pkt);   // 0x005185b0 RET 8
void __attribute__((thiscall)) CMultiplayerSetupScreen_UnpackPlayerChatTextNetState(CMultiplayerSetupScreen *self, int32_t slot,
                                                                                    const char *data);                   // 0x00518680 RET 8
void __attribute__((thiscall)) CMultiplayerSetupScreen_CloseActiveDropdownMenu(CMultiplayerSetupScreen *self);            // 0x00518760
CMultiplayerDropdownMenu *__attribute__((thiscall)) CMultiplayerDropdownMenu_Construct(CMultiplayerDropdownMenu *self, char **items,
                                                                                    int32_t count, int32_t x, int32_t y,
                                                                                    int32_t *target);                    // 0x00518860 RET 0x14
void __attribute__((thiscall)) CMultiplayerDropdownMenu_Destruct(CMultiplayerDropdownMenu *self);                         // 0x00518940
void __attribute__((thiscall)) CMultiplayerDropdownMenu_CreateAndRenderSurface(CMultiplayerDropdownMenu *self, int32_t x, int32_t y); // 0x00518bc0 RET 8
uint8_t __attribute__((thiscall)) CMultiplayerDropdownMenu_UpdateMouseHover(CMultiplayerDropdownMenu *self);              // 0x00518de0
CMultiplayerLobbySavedState *__attribute__((thiscall)) CMultiplayerLobbySavedState_Clear(CMultiplayerLobbySavedState *self);                      // 0x00518ee0
void __attribute__((thiscall)) CMultiplayerLobbySavedState_SaveFromScreen(
    CMultiplayerLobbySavedState *self, const CMultiplayerSetupScreen *screen);                                           // 0x00518f50 RET 4
int32_t __attribute__((thiscall)) CMultiplayerSetupScreen_TransferFortFilesAndWaitForReady(
    CMultiplayerSetupScreen *self);                                                                                      // 0x00518170 plain RET, EAX 0/1
uint8_t __attribute__((thiscall)) CMultiplayerSetupScreen_ValidateAndLaunchGame(
    CMultiplayerSetupScreen *self);                                                                                      // 0x005158b0 plain RET, AL 0/1

// I55 chunk 2/6 (0x00516500..0x00517a80): the four net/menu helpers whose old
// RE_FUNC macros lived in mpsetup.cpp must be declared before those call sites.
uint8_t __attribute__((thiscall)) CMultiplayerSetupScreen_CopyPlayerFortFileToTempCFF(
    CMultiplayerSetupScreen *self, int32_t playerSlot);                 // 0x00516500 RET 4
void __attribute__((thiscall)) CMultiplayerSetupScreen_LoadValleyMissionScript(
    CMultiplayerSetupScreen *self, const char *pszScriptName, int32_t valleyIndex); // 0x00516690 RET 8
void __attribute__((thiscall)) CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts(
    CMultiplayerSetupScreen *self, int32_t missionIndex);               // 0x00516790 RET 4
void __attribute__((thiscall)) CMultiplayerSetupScreen_OpenFortSelectionDropdown(
    CMultiplayerSetupScreen *self, int32_t playerSlot, const RECT *pRectPos); // 0x005171d0 RET 8
void __attribute__((thiscall)) CMultiplayerSetupScreen_SelectRandomCustomFortForPlayer(
    CMultiplayerSetupScreen *self, int32_t playerSlot);                 // 0x00517370 RET 4
void __attribute__((thiscall)) CMultiplayerSetupScreen_ResetPlayerSlotToDefault(
    CMultiplayerSetupScreen *self, int32_t playerSlot);                 // 0x00517430 RET 4
void __attribute__((thiscall)) CMultiplayerSetupScreen_InitNetworkSyncAndCallbacks(
    CMultiplayerSetupScreen *self);                                     // 0x005177a0 plain RET
void __attribute__((thiscall)) CMultiplayerSetupScreen_TickNetworkLobbySync(
    CMultiplayerSetupScreen *self, int32_t bSkipKickCheck);             // 0x00517a80 RET 4
