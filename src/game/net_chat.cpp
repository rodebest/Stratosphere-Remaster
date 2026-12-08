// Stratosphere rebuild - M114: CNetChatManager recipient prompt/mask + CMultiLineTextEdit.
// I63 chunk 1/11: first 8 functions, prepared by AI Studio (P114a_prep / P114b_prep).
// 0x004045a0 CNetChatManager_GetRecipientPromptString, 0x00404720
// CNetChatManager_BuildRecipientPeerMask (already RE_FUNC'd from net_sync.cpp by I62),
// 0x00404960 CNetPlayerTable_ResolveLocalPlayerSlot (already RE_FUNC'd from mpsetup.cpp),
// 0x00404b90 CMultiLineTextEdit_Ctor, 0x00404cb0 _Dtor, 0x00404d10 _SetFocus,
// 0x00404d70 _Render, 0x00404de0 _OnChar (the struct itself is canonical in mpsetup.h).
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#include "../core/re.h"
#include "../data/globals.h" // g_NetSession_574644, g_pFontManager_5b7e50, g_GameStats_5bc4a8
#include "mpsetup.h"         // CMultiLineTextEdit struct, CNetSession / SNetPlayerTableEntry

// ---- Globals (canonical names from globals.h; file-local where the repo has none) ----
#define g_pNetPlayerInfo  g_GameStats_5bc4a8 // 0x005bc4a8 (globals.h:1042; per-player stats, stride 0xb4)

// ---- External functions (canonical repo names; file-local RE_FUNC macros) ----
#define CNetWorldSyncManager_FindSlotByPlayerNumber \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t), 0x0041c9b0) // mpsetup.cpp:742, RET 4
#define CNetWorldSync_GetPlayerNumberBySlot \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t), 0x0041ca30) // net_sync.cpp:265, RET 4
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)  // // font.cpp:1193

// 0x004045a0: __thiscall(char *outBuffer), RET 4. Chat recipient prompt string selected
// by the recipient mode at [this+0xa8] (0 = friendly, 1 = enemy, 2 = all, 3..6 = player
// n, anything else = "ERROR"). With no net session it formats "Send to player %d";
// with a session it appends the player name from the net player table.
char * __thiscall CNetChatManager_GetRecipientPromptString(void *thisPtr, char *outBuffer)
{
    uint32_t recipientMode = *(uint32_t *)((uint8_t *)thisPtr + 0xa8);
    const char *src = NULL;

    switch (recipientMode) {
    case 0:
        src = kStr_5412ec; // "Send to friendly players"
        break;
    case 1:
        src = kStr_5412d4; // "Send to enemy players"
        break;
    case 2:
        src = kStr_5412c0; // "Send to all players"
        break;
    case 3:
    case 4:
    case 5:
    case 6:
        if (g_NetSession_574644 == NULL) {
            CRT_sprintf(outBuffer, kStr_5412ac, (int)recipientMode - 2); // "Send to player %d"
            return outBuffer;
        } else {
            strcpy(outBuffer, kStr_5412a0); // "Send to "
            int slot = CNetWorldSyncManager_FindSlotByPlayerNumber(
                g_NetSession_574644, (int)recipientMode - 3);
            // player table = session + 4 (mpsetup.h:56); names at entry +0x04, stride 0x20;
            // lock at table + 0x30 (I62: transport+0x34, LEA EBX,[ESI+0x30] ESI=transport+4)
            uint8_t *playerTable = *(uint8_t **)g_NetSession_574644 + 4;
            CRITICAL_SECTION *lpCriticalSection = (CRITICAL_SECTION *)(playerTable + 0x30);
            EnterCriticalSection(lpCriticalSection);
            uint8_t *entries = *(uint8_t **)(playerTable + 0x08);
            const char *playerName = (const char *)(entries + slot * 0x20 + 0x04);
            strcat(outBuffer, playerName);
            LeaveCriticalSection(lpCriticalSection);
            return outBuffer;
        }
    default:
        src = kStr_541298; // "ERROR"
        break;
    }

    strcpy(outBuffer, src);
    return outBuffer;
}
RE_REPLACE_SIG(0x004045a0, CNetChatManager_GetRecipientPromptString, "src/game/net_chat.cpp", "518bd15355");

// ---- file-local helpers for I63 chunk 1 (P114a) ----

// Player table used by 0x00404960 (ECX = transport + 4): CNetPlayerTable in mpsetup.h
// (one definition, work log 11.55; pPlayers = pSlots, csLock = cs).

int __thiscall CNetPlayerTable_ResolveLocalPlayerSlot(void *thisPtr);

// 0x00404720: __stdcall(int recipientMode, uint32_t *pMaskOut), RET 8. ASM-checked IN FULL
// this session (0x00404720..0x00404956): PUSH/POP ECX only - ECX is never read, and all 6
// call sites (0x00404270/2a5/3f1/426/44aa/4db) are inside 0x00404210, which is already
// rebuilt (net_sync.cpp), so the stdcall clobbers nothing an original caller needs.
// Gate 0x0040472c/39: no session [[0x00574644]] or no stats [[0x005bc4a8]] -> return
// (mode == 2), nothing written (0x00404945..). Else *out = 0 (0x00404743), localSlot =
// 0x00404960 with ECX = [[0x00574644]]+4 (0x0040474a..54), localTeam = [0x005b9e70]
// (0x00404759). Modes 0/1/2 loop slots 0..3 over 0x005422c4 stride 0x10 (loop bound
// CMP ESI,0x542304 at 0x004047dd/85e/8b9): playerNum = 0x0041ca30 per slot (raw index if
// the session global went NULL in-loop, 0x00404778..8c), active = int8
// [[0x005bc4a8]+0x28] + num*0xb4 + 0x5a (0x004047a3, 0 if num<0), team byte at +0x55
// (-1 if num<0): mode 0 keeps team == localTeam (JNZ 0x004047cc), mode 1 team !=
// (JZ 0x0040484d), mode 2 no team test; each kept player increments a counter and ORs the
// mask dword. A counter of exactly 1 CLEARS the mask (0x004048c1..cd). Mode >=3:
// playerNum = mode-3; if active (0x004048ee): slot = 0x0041c9b0 with the session, else
// SETZ (playerNum == 0) at 0x004048fc..05 (!session, playerNum!=0 -> slot 0 -> mask[0]);
// slot >= 0 ORs 0x005422c4 + slot*0x10 (0x0040490d..1f) and SKIPS the count==1 clear
// (JMP 0x00404922). Always: *out &= g_PeerSlotClearMask_5423b8[localSlot] (0x00404922..32, NO
// bounds check: localSlot -1 reads 0x005423b4), return (*out != 0) as 0/1 (SETNZ AL).
int __stdcall CNetChatManager_BuildRecipientPeerMask(int recipientMode, uint32_t *pMaskOut)
{
    if (g_NetSession_574644 == NULL || g_pNetPlayerInfo == NULL) {
        return (recipientMode == 2) ? 1 : 0; // 0x00404945..51
    }

    *pMaskOut = 0;
    CNetPlayerTable *table = (CNetPlayerTable *)(*(uint8_t **)g_NetSession_574644 + 4);
    int localSlot = CNetPlayerTable_ResolveLocalPlayerSlot(table); // 0x0040474a..54
    int localTeam = g_LocalTeam;                                   // 0x00404759
    int activeCount = 0;

    if (recipientMode == 0 || recipientMode == 1 || recipientMode == 2) {
        // 0x0040476f..0x004048bf: three near-identical unrolled loops; only the team
        // test differs (mode 0 ==, mode 1 !=, mode 2 none), so fold them.
        const uint32_t *pMaskTable = kNetSlotPeerMasks_5422c4;
        for (int i = 0; i < 4; ++i) {
            int playerNum = i;
            if (g_NetSession_574644 != NULL) {
                playerNum = CNetWorldSync_GetPlayerNumberBySlot(g_NetSession_574644, i);
            }
            int8_t isActive = 0;
            if (playerNum >= 0) {
                uint8_t *playerTable = *(uint8_t **)((uint8_t *)g_pNetPlayerInfo + 0x28);
                isActive = (int8_t)playerTable[playerNum * 0xb4 + 0x5a];
            }
            if (isActive != 0) {
                int team = -1;
                if (playerNum >= 0) {
                    uint8_t *playerTable = *(uint8_t **)((uint8_t *)g_pNetPlayerInfo + 0x28);
                    team = (int8_t)playerTable[playerNum * 0xb4 + 0x55];
                }
                if (recipientMode == 2 || (recipientMode == 0 ? team == localTeam
                                                              : team != localTeam)) {
                    *pMaskOut |= *pMaskTable;
                    activeCount++;
                }
            }
            pMaskTable = (const uint32_t *)((const uint8_t *)pMaskTable + 0x10);
        }
        if (activeCount == 1) { // 0x004048c1: exactly one kept player -> no broadcast
            *pMaskOut = 0;
        }
    } else {
        int playerNum = recipientMode - 3; // 0x004048cf ADD EAX,-3
        int8_t isActive = 0;
        if (playerNum >= 0) {
            uint8_t *playerTable = *(uint8_t **)((uint8_t *)g_pNetPlayerInfo + 0x28);
            isActive = (int8_t)playerTable[playerNum * 0xb4 + 0x5a];
        }
        if (isActive != 0) {
            int slot;
            if (g_NetSession_574644 == NULL) {
                slot = (playerNum == 0) ? 1 : 0; // SETZ at 0x00404900
            } else {
                slot = CNetWorldSyncManager_FindSlotByPlayerNumber(
                    g_NetSession_574644, playerNum);
            }
            if (slot >= 0) {
                *pMaskOut |= kNetSlotPeerMasks_5422c4[slot * 4];
            }
        }
        // 0x00404921 JMP: the count==1 clear never applies to the single-player path
    }

    // 0x00404922..0x0040493a: AND the per-slot keep mask (unbounded index, kept faithful)
    uint32_t allowedMask = g_PeerSlotClearMask_5423b8[localSlot];
    *pMaskOut &= allowedMask;
    return (*pMaskOut != 0) ? 1 : 0;
}
RE_REPLACE_SIG(0x00404720, CNetChatManager_BuildRecipientPeerMask, "src/game/net_chat.cpp", "51a1444657");

// 0x00404960: __thiscall ECX = player table (transport + 4), bare RET. ASM-checked IN FULL
// this session (0x00404960..0x004049e8). If [table+0x2c] >= 0 or [table+0x28] (dpid) == 0
// nothing happens (0x00404965..71) and the stored slot is returned. Else lock
// table+0x30 (imports [0x0060058c]/[0x00600618]), scan entries [table+0x08] stride 0x20
// for the dword == dpidLocalPlayer while index < nMaxPlayers ([table+0x10], loop skipped
// when <= 0, 0x00404984 JLE): the match exits 0x0040498e JZ -> 0x004049e1 WITHOUT
// incrementing, no match ends with ESI ORed to -1 (0x0040499f). BOTH paths leave the
// lock BEFORE the store. Store slot at [table+0x2c] (0x004049a4, before the JL test);
// when slot >= 0 AND g_PeerSlotClearMask_5423b8[slot] into [0x005745b4], [0x005745b8] and
// [0x005745bc] (0x004049a9..d4, load-AND-store each). Returns [table+0x2c] (0x004049da).
int __thiscall CNetPlayerTable_ResolveLocalPlayerSlot(void *thisPtr)
{
    CNetPlayerTable *table = (CNetPlayerTable *)thisPtr;

    if (table->nLocalPlayerSlot >= 0 || table->dpidLocalPlayer == 0) {
        return table->nLocalPlayerSlot; // 0x0040496a/71 -> 0x004049da
    }

    EnterCriticalSection(&table->cs); // 0x00404973..77
    int slot = -1;
    if (table->nMaxPlayers > 0) { // 0x00404984 JLE skips the scan
        uint32_t *entries = (uint32_t *)table->pSlots;
        for (int i = 0; i < table->nMaxPlayers; ++i, entries += 8) { // stride 0x20
            if (*entries == table->dpidLocalPlayer) {
                slot = i; // 0x0040498e JZ 0x004049e1: index kept as-is
                break;
            }
        }
    }
    LeaveCriticalSection(&table->cs); // 0x00404999 (no-match) / 0x004049e2 (match)

    table->nLocalPlayerSlot = slot; // 0x004049a4
    if (slot >= 0) {
        uint32_t mask = g_PeerSlotClearMask_5423b8[slot];
        g_5745b4 &= mask;
        g_5745b8 &= mask;
        g_5745bc &= mask;
    }
    return table->nLocalPlayerSlot;
}
RE_REPLACE_SIG(0x00404960, CNetPlayerTable_ResolveLocalPlayerSlot, "src/game/net_chat.cpp", "5356578bf9");

// ---- I63 chunk 1 part 2 (P114b): CMultiLineTextEdit 0x00404b90..0x00405068 ----
// The struct itself is canonical in mpsetup.h (fields extended with this chunk's asm).
// g_pMouseState_5b9cd4; the Ctor/Dtor/SetFocus asm use it as the CTextInputBuffer this
// (0x00404c7f MOV ECX,[0x005b9cd4]; CALL 0x004e4320; stats.cpp:693 does the same for 0x004e3f40).
#define CTextInputBuffer_SetCharCallback \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x004e4300)  // rebuilt input.cpp:441, RET 4
#define CTextInputBuffer_SetKeyCallback \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x004e4310)  // rebuilt input.cpp:448, RET 4
#define CTextInputBuffer_GetCharCallback \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004e4320)         // 4-byte fn 8b 41 10 c3 (input.cpp:451), call only
#define CTextInputBuffer_GetKeyCallback \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x004e4330)         // 4-byte fn 8b 41 14 c3, call only
#define CFontManager_SelectAndLoadFont \
    RE_FUNC(uint8_t (__attribute__((thiscall)) *)(void *, uint8_t), 0x004ff140)  // RET 4, rebuilt font.cpp:2435
#define CFontManager_DrawTextLine \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, const char *, void *, int32_t, int32_t, int32_t, int32_t), 0x004ffc10) // RET 0x18, rebuilt font.cpp:1335
#define CFontManager_GetStringWidth \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x00500550) // RET 4, rebuilt font.cpp:1512
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)  // // net_sync.cpp idiom
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)

// Ctor/Dtor/SetFocus are already RE_FUNC'd in mpsetup.cpp:380/734/735; from here on they
// land as real definitions and mpsetup.cpp's calls reach them through the patched VAs.

// 0x00404b90: __thiscall(int fontId, const RECT *pRect), RET 8, returns this. ASM-checked
// IN FULL this session (0x00404b90..0x00404ca4): fontId -> +0x04 (0x00404b99), vtable
// 0x0053b058 -> +0x00 (0x00404b9f), CFontManager_SelectAndLoadFont with ECX=
// [0x005b7e50], byte arg = fontId (0x00404b9c..ab); RECT arg -> +0x28 4 dwords
// (0x00404bb1..cd); +0x08 = max(1, (right-left) SAR 1) (0x00404bd0..e6, SAR keeps the
// sign, store-then-JGE); +0x0c = max(1, (bottom-top) / glyphHeight) with glyphHeight =
// int8 [[0x005b7e50]+8]+0x21d, IDIV (0x00404be9..0b); ppszLines(+0x24) =
// Mem_Alloc(+0x0c * 4) (0x00404c0e..1a, no NULL checks kept); +0x0c loop allocs a
// +0x08-byte buffer per line (0x00404c29..41); +0x0c loop stores byte 0 per line
// (0x00404c4c..5c); +0x10/+0x14/+0x18 = 0 (0x00404c64..72); +0x1c/+0x20 = RECT left/top
// (0x00404c79/7c); if [0x005b9cd4] != 0: +0x38 = 0x004e4320(), +0x3c = 0x004e4330()
// (ECX = [0x005b9cd4], re-read at 0x00404c91); return EAX = this (0x00404c9f).
CMultiLineTextEdit * __thiscall CMultiLineTextEdit_Ctor(CMultiLineTextEdit *thisPtr, int fontId, const RECT *pRect)
{
    thisPtr->nFontId = fontId;                    // 0x00404b99
    thisPtr->pVTable = g_p_53b058;        // 0x00404b9f
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t)fontId); // 0x00404ba5..ab
    thisPtr->rcDirty = *pRect;                    // 0x00404bb1..cd
    int32_t maxChars = (thisPtr->rcDirty.right - thisPtr->rcDirty.left) >> 1; // SAR 1 (0x00404bdd)
    thisPtr->nMaxCharsPerLine = (maxChars >= 1) ? maxChars : 1;
    int32_t glyphHeight = (int8_t) * (const uint8_t *)( // [[0x005b7e50]+8]+0x21d, 0x00404bf5..fa
        *(const uint8_t **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
    int32_t lineCount = (thisPtr->rcDirty.bottom - thisPtr->rcDirty.top) / glyphHeight; // IDIV
    thisPtr->nLineCount = (lineCount >= 1) ? lineCount : 1;

    thisPtr->ppszLines = (char **)Mem_Alloc((size_t)thisPtr->nLineCount * 4); // 0x00404c0e..1a
    for (int i = 0; i < thisPtr->nLineCount; ++i) {
        thisPtr->ppszLines[i] = (char *)Mem_Alloc((size_t)thisPtr->nMaxCharsPerLine); // 0x00404c29
    }
    for (int i = 0; i < thisPtr->nLineCount; ++i) {
        thisPtr->ppszLines[i][0] = '\0';          // 0x00404c54
    }

    thisPtr->nCaretCol = 0;                       // 0x00404c64
    thisPtr->nCaretLine = 0;                      // 0x00404c6b
    thisPtr->nLastSpaceCol = 0;                   // 0x00404c72
    thisPtr->nCursorX = thisPtr->rcDirty.left;    // 0x00404c79
    thisPtr->nCursorY = thisPtr->rcDirty.top;     // 0x00404c7c

    if (g_pMouseState_5b9cd4 != NULL) {      // 0x00404c7f..87
        thisPtr->pPrevCharCallback = CTextInputBuffer_GetCharCallback(g_pMouseState_5b9cd4);
        thisPtr->pPrevKeyCallback  = CTextInputBuffer_GetKeyCallback(g_pMouseState_5b9cd4);
    }
    return thisPtr;                               // 0x00404c9f..a4
}
RE_REPLACE_SIG(0x00404b90, CMultiLineTextEdit_Ctor, "src/game/net_chat.cpp", "8b44240455");

// 0x00404cb0: __thiscall(void), bare RET. ASM-checked IN FULL this session
// (0x00404cb0..0x00404d0a): vtable 0x0053b058 re-stored at +0x00 (0x00404cb9);
// if nLineCount > 0 (0x00404cbf JLE) Mem_Free(ppszLines[i]) i = 0..nLineCount-1
// (0x00404cc3..d8); then Mem_Free(ppszLines) itself (0x00404cda..de); if
// [0x005b9cd4] != 0 (0x00404ce3..ee): CTextInputBuffer_SetCharCallback(buf, +0x38)
// (0x00404cf4), ECX = [0x005b9cd4] RE-READ at 0x00404cfd, SetKeyCallback(buf, +0x3c).
// The buffer itself is NOT freed here (callers 0x00510a22/0x00510e1a Mem_Free it).
void __thiscall CMultiLineTextEdit_Dtor(CMultiLineTextEdit *thisPtr)
{
    thisPtr->pVTable = g_p_53b058;        // 0x00404cb9
    for (int i = 0; i < thisPtr->nLineCount; ++i) {
        Mem_Free(thisPtr->ppszLines[i]);          // 0x00404cc3..d8
    }
    Mem_Free(thisPtr->ppszLines);                 // 0x00404cda..de
    if (g_pMouseState_5b9cd4 != NULL) {
        CTextInputBuffer_SetCharCallback(g_pMouseState_5b9cd4, thisPtr->pPrevCharCallback);
        CTextInputBuffer_SetKeyCallback(g_pMouseState_5b9cd4, thisPtr->pPrevKeyCallback);
    }
}
RE_REPLACE_SIG(0x00404cb0, CMultiLineTextEdit_Dtor, "src/game/net_chat.cpp", "568bf15733");

// 0x00404d10: __thiscall(void), bare RET. ASM-checked IN FULL this session
// (0x00404d10..0x00404d6a): if [0x005b9cd4] == 0 return (0x00404d13..1b). Else, per
// listener: GetCharCallback (0x004e4320, ECX = [0x005b9cd4]); when the result EQUALS
// this (CMP EAX,ESI JZ 0x00404d24) the previous-callback store is SKIPPED (the field
// already holds this), otherwise a SECOND Get call stores it at +0x38 (0x00404d26..31).
// Same shape for the key listener: GetKeyCallback vs this, store at +0x3c
// (0x00404d34..4e). Finally SetCharCallback(buf, this) and SetKeyCallback(buf, this)
// with ECX = [0x005b9cd4] re-read before each call (0x00404d51..64).
void __thiscall CMultiLineTextEdit_SetFocus(CMultiLineTextEdit *thisPtr)
{
    if (g_pMouseState_5b9cd4 == NULL) {
        return;                                   // 0x00404d1b
    }
    if (CTextInputBuffer_GetCharCallback(g_pMouseState_5b9cd4) != thisPtr) {
        thisPtr->pPrevCharCallback =              // 0x00404d26..31 (Get re-called, as in asm)
            CTextInputBuffer_GetCharCallback(g_pMouseState_5b9cd4);
    }
    if (CTextInputBuffer_GetKeyCallback(g_pMouseState_5b9cd4) != thisPtr) {
        thisPtr->pPrevKeyCallback =               // 0x00404d43..4e
            CTextInputBuffer_GetKeyCallback(g_pMouseState_5b9cd4);
    }
    CTextInputBuffer_SetCharCallback(g_pMouseState_5b9cd4, thisPtr); // 0x00404d51..58
    CTextInputBuffer_SetKeyCallback(g_pMouseState_5b9cd4, thisPtr);  // 0x00404d5d..64
}
RE_REPLACE_SIG(0x00404d10, CMultiLineTextEdit_SetFocus, "src/game/net_chat.cpp", "568bf18b0d");

// 0x00404d70: __thiscall(void *surface), RET 4. ASM-checked IN FULL this session
// (0x00404d70..0x00404dda): nCaretLine (+0x14) < 0 -> return (0x00404d76..7b); else
// loop EBX = 0..nCaretLine INCLUSIVE (INC/CMP/JLE 0x00404dd1..d4), row = clamp(EBX,0,
// re-read +0x14) (0x00404d83..8f, redundant but kept); per row: CFontManager_SelectAndLoadFont
// with byte [ESI+0x04] (0x00404d91..9b), y = (int8[[0x005b7e50]+8]+0x21d) * row +
// rcDirty.top (+0x2c, 0x00404da0..bb), x = rcDirty.left (+0x28, 0x00404dbc),
// CFontManager_DrawTextLine(font, ppszLines[row], surface, x, y, 0, 0) (0x00404dc0..c9,
// RET 0x18 pops the 6 stack args). nCaretLine is RE-READ each iteration (0x00404dce).
void __thiscall CMultiLineTextEdit_Render(CMultiLineTextEdit *thisPtr, void *surface)
{
    int maxRow = thisPtr->nCaretLine;             // 0x00404d76
    if (maxRow < 0) {
        return;                                   // 0x00404d7b JL
    }
    for (int row = 0; row <= maxRow; ++row) {     // 0x00404dd2 JLE keeps row == maxRow
        int r = row;
        if (r < 0) r = 0;                         // 0x00404d85..89
        if (r > maxRow) r = maxRow;               // 0x00404d8b..8f
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t)thisPtr->nFontId);
        int32_t glyphHeight = (int8_t) * (const uint8_t *)( // 0x00404daa..af
            *(const uint8_t **)((uint8_t *)g_pFontManager_5b7e50 + 8) + 0x21d);
        int32_t y = glyphHeight * r + thisPtr->rcDirty.top;   // 0x00404db4..bb
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, thisPtr->ppszLines[r], surface,
                                  thisPtr->rcDirty.left, y, 0, 0); // 0x00404dbc..c9
        maxRow = thisPtr->nCaretLine;             // 0x00404dce re-read
    }
}
RE_REPLACE_SIG(0x00404d70, CMultiLineTextEdit_Render, "src/game/net_chat.cpp", "53568bf133");

// 0x00404de0: __thiscall(int ch), RET 4. NO direct CALL xref (fnctx: callers 0) - it is
// vtable slot 0 of 0x0053b058 (Ghidra read_memory THIS session: 4 entries e0 4d 40 00 /
// 70 50 40 00 / f0 54 40 00 / 90 56 40 00, float data follows), the store of the Ctor.
// ASM-checked IN FULL this session (0x00404de0..0x0040506d): ch outside 0x20..0x7e
// (signed CMP/JL-JG 0x00404de6..f4) returns; else SelectAndLoadFont(byte [+0x04])
// (0x00404dfa..06); store lines[nCaretLine][nCaretCol] = ch and NUL after
// (0x00404e0b..28); [+0x18] last-space: col==0 -> 0 (0x00404e34), else ch==' ' or the
// previous byte==' ' -> col (0x00404e39..4e); width = 0x00500550(curLine) (0x00404e51..61);
// avail = [+0x30]right - (int16[[fontrec+8]+0x10]) - [+0x28]left (0x00404e66..79,
// MOVSX WORD at +0x10 = max glyph width); wrap iff width > avail (JG 0x00404e7f) OR
// nCaretCol > [+0x08]-4 (0x00404e81..8c); else nCaretCol++ and jump to the tail.
// Wrap with [+0x18] > 0 (0x00404e97 JLE picks the no-space path): word =
// Mem_Alloc([+0x08]) (0x00404ea0), strcpy(word, curLine+[+0x18]) (inline
// SCASB/MOVSD/MOVSB 0x00404ebb..dd; EBX spilled at [ESP+0x14] across the scroll loop),
// curLine[+0x18] = 0 (0x00404ee0); if nCaretLine < nLineCount-1: nCaretCol=0,
// nCaretLine++ (0x00404eed..00), else strcpy each lines[r] = lines[r+1], r =
// 0..nCaretLine-1 (0x00404f05..36); then nCaretCol=0, lines[nCaretLine][0]=0,
// [+0x18]=0 (0x00404f3a..52), strcpy(lines[nCaretLine], word), nCaretCol =
// strlen(word) (0x00404f5d..8b); if strcmp(word, [0x00541314]==" ") (inline unrolled
// compare loop 0x00404f8e..fb6, 0x00541314 = bytes 20 00 read via Ghidra THIS session):
// nCaretCol = 0 and lines[nCaretLine][0]=0 (0x00404fbd..c9); Mem_Free(word) (0x00404fcc).
// Wrap with [+0x18] <= 0 (0x00404fd7): advance row or scroll the same way, then
// nCaretCol=0, lines[nCaretLine][0]=0, [+0x18]=0 (0x0040501e..2d). Tail (all wrap and
// advance paths): nCursorX = 0x00500550(lines[nCaretLine]) + [+0x28]left and
// nCursorY = (int8[[fontrec+8]+0x21d]) * nCaretLine + [+0x2c]top (0x00405030..68).
void __thiscall CMultiLineTextEdit_OnChar(CMultiLineTextEdit *thisPtr, int ch)
{
    if (ch < 0x20 || ch > 0x7e) {                // 0x00404de6..f4 (signed)
        return;
    }
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t)thisPtr->nFontId);
    char *curLine = thisPtr->ppszLines[thisPtr->nCaretLine];
    curLine[thisPtr->nCaretCol] = (char)ch;      // 0x00404e19
    curLine[thisPtr->nCaretCol + 1] = '\0';      // 0x00404e28

    if (thisPtr->nCaretCol == 0) {               // 0x00404e30
        thisPtr->nLastSpaceCol = 0;
    } else if ((char)ch == ' ' || curLine[thisPtr->nCaretCol - 1] == ' ') {
        thisPtr->nLastSpaceCol = thisPtr->nCaretCol; // 0x00404e4e
    }

    int textWidth = CFontManager_GetStringWidth(g_pFontManager_5b7e50, curLine); // 0x00404e5b
    const uint8_t *fontRec = *(const uint8_t **)((const uint8_t *)g_pFontManager_5b7e50 + 8);
    int16_t maxGlyphWidth = *(const int16_t *)(fontRec + 0x10); // MOVSX word 0x00404e72
    int availWidth = (thisPtr->rcDirty.right - maxGlyphWidth) - thisPtr->rcDirty.left;

    if (textWidth > availWidth ||                // 0x00404e7f JG
        thisPtr->nCaretCol > (thisPtr->nMaxCharsPerLine - 4)) { // 0x00404e8c JG
        if (thisPtr->nLastSpaceCol > 0) {        // 0x00404e97 JLE -> no-space path
            // 0x00404ea0..ed: copy the tail of the line from the last space
            char *wrappedWord = (char *)Mem_Alloc((size_t)thisPtr->nMaxCharsPerLine);
            strcpy(wrappedWord, curLine + thisPtr->nLastSpaceCol);
            curLine[thisPtr->nLastSpaceCol] = '\0';

            if (thisPtr->nCaretLine < thisPtr->nLineCount - 1) { // 0x00404eed..f6
                thisPtr->nCaretCol = 0;
                thisPtr->nCaretLine++;
            } else {                             // scroll all lines up by one
                for (int r = 0; r < thisPtr->nCaretLine; ++r) {
                    strcpy(thisPtr->ppszLines[r], thisPtr->ppszLines[r + 1]);
                }
            }

            thisPtr->nCaretCol = 0;              // 0x00404f3a..44
            thisPtr->ppszLines[thisPtr->nCaretLine][0] = '\0'; // 0x00404f4a
            thisPtr->nLastSpaceCol = 0;          // 0x00404f52
            strcpy(thisPtr->ppszLines[thisPtr->nCaretLine], wrappedWord);
            thisPtr->nCaretCol = (int)strlen(wrappedWord); // 0x00404f8b
            if (strcmp(wrappedWord, kStrSpace_541314) == 0) { // " " 0x00404fb9
                thisPtr->nCaretCol = 0;
                thisPtr->ppszLines[thisPtr->nCaretLine][0] = '\0';
            }
            Mem_Free(wrappedWord);               // 0x00404fcc
        } else {
            // 0x00404fd7..0x0040502d: no space found; advance or scroll, clear the line
            if (thisPtr->nCaretLine < thisPtr->nLineCount - 1) {
                thisPtr->nCaretCol = 0;
                thisPtr->nCaretLine++;
            } else {
                for (int r = 0; r < thisPtr->nCaretLine; ++r) {
                    strcpy(thisPtr->ppszLines[r], thisPtr->ppszLines[r + 1]);
                }
            }
            thisPtr->nCaretCol = 0;              // 0x00405024
            thisPtr->ppszLines[thisPtr->nCaretLine][0] = '\0'; // 0x0040502a
            thisPtr->nLastSpaceCol = 0;          // 0x0040502d
        }
    } else {
        thisPtr->nCaretCol++;                    // 0x00404e8e..8f
    }

    // 0x00405030..68: recompute the caret pixel position
    thisPtr->nCursorX = CFontManager_GetStringWidth(
        g_pFontManager_5b7e50, thisPtr->ppszLines[thisPtr->nCaretLine]) + thisPtr->rcDirty.left;
    // 0x0040504f-0x0040505b (asm re-read M144-5): the 1998 RELOADS [0x005b7e50] and its
    // +0x8 fontRec AFTER the CALL 0x00500550 at 0x00405040 (and the Mem_Alloc/Mem_Free
    // wrap path); reuse of the :407 cache would keep a stale fontRec if the callee or the
    // allocator ever changed them. Mirror the reload exactly.
    const uint8_t *fontRec2 = *(const uint8_t **)((const uint8_t *)g_pFontManager_5b7e50 + 8);
    int32_t glyphHeight = (int8_t) *(fontRec2 + 0x21d);  // MOVSX byte [EDX+0x21d] 0x0040505b
    thisPtr->nCursorY = glyphHeight * thisPtr->nCaretLine + thisPtr->rcDirty.top;
}
RE_REPLACE_SIG(0x00404de0, CMultiLineTextEdit_OnChar, "src/game/net_chat.cpp", "538b5c2408");

// ---- I63 chunk 2 (P114c): CMultiLineTextEdit 0x00405070/0x00405200 +
// CSingleLineTextEdit 0x00405240/0x00405330/0x00405380/0x004053e0/0x00405410.
// CSingleLineTextEdit layout (fields +0x08/+0x1c/+0x20/+0x34/+0x38 named from this
// asm) lives in the shared mpsetup.h - used by dialogs.cpp and mpsetup.cpp too.

// 0x00405070 CMultiLineTextEdit_OnKeyDown: thiscall (ECX = self, stack key), RET 4
// (c2 04 00 at 0x004051be). Vtable 0x0053b058 slot 1 (mpsetup.h:49). NO direct CALL
// xref (dispatched). ASM-CHECKED IN FULL this session (0x00405070..0x004051be):
// 0x0040507f SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t)nFontId) (MOV AL,[EBX+4]).
// Key jump table 0x00405085..0x0040509d (key [ESP+0x14]; LEA EAX,[ECX-8]; CMP 0x1d; JA
// -> default tail 0x00405183). Keys 8 and 0x25 (Left Arrow) share handler 0x004050a4 in
// the byte table 0x004051dc: caret column-- / move to previous line end (inline strlen
// 0x004050cb..0x004050dc, DEC iff col > 0 at 0x004050e3), then TRUNCATE the line at the
// caret (0x004050e7 line[nCaretCol] = 0) - the original really destroys text on Left; kept
// 1:1. Key 9 (Tab, 0x004050fc..0x0040511a): 4 unrolled CALL dword [pVTable] (OnChar slot 0)
// with 0x20. Key 0x24 (Home) nCaretCol = 0 (0x0040511e). Key 0xd (Enter, 0x00405127):
// nCaretLine < nLineCount-1 (JGE 0x0040513f) -> col 0 / line +1 (0x00405132..3a); else
// scroll: for r < nCaretLine strcpy(lines[r], lines[r+1]) (0x00405145..0x0040516e SCASB
// strlen + MOVSD/MOVSB); BOTH paths (0x00405170): col 0, line[nCaretLine][0]=0,
// nLastSpaceCol 0. Tail 0x00405183 (also the default target): nCursorX = GetStringWidth
// (lines[nCaretLine]) + rcDirty.left; nCursorY = (int8) *(*(void***)(g_pFontManager_5b7e50
// + 8) + 0x21d) * nCaretLine + rcDirty.top (MOVSX at 0x004051ac).
void __thiscall CMultiLineTextEdit_OnKeyDown(CMultiLineTextEdit *thisPtr, int key)
{
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) thisPtr->nFontId); // 0x0040507f

    switch (key) {                                  // 0x00405085..0x0040509d jump table
    case 8:                                         // Backspace
    case 0x25:                                      // Left Arrow - SAME handler (0x004050a4)
        if (thisPtr->nCaretCol == 0) {              // 0x004050a7 JNZ 0x004050e3
            if (thisPtr->nCaretLine > 0) {          // 0x004050ae JLE 0x004050e7
                thisPtr->nCaretLine--;              // 0x004050b6
                thisPtr->nCaretCol = 0;             // 0x004050b9
                const char *pszPrev = thisPtr->ppszLines[thisPtr->nCaretLine];
                int32_t col = 0;
                while (pszPrev[col] != '\0') col++; // 0x004050cb..0x004050dc inline strlen
                thisPtr->nCaretCol = col;
                if (col > 0)                        // 0x004050e1 JLE 0x004050e7
                    thisPtr->nCaretCol = col - 1;   // 0x004050e3..e4
            }
        } else {
            thisPtr->nCaretCol--;                   // 0x004050e3..e4
        }
        thisPtr->ppszLines[thisPtr->nCaretLine][thisPtr->nCaretCol] = '\0'; // 0x004050e7..f3
        break;

    case 9: {                                       // Tab -> four ' ' via OnChar, 0x004050fc
        typedef void (__attribute__((thiscall)) *MlteOnCharFn_t)(void *, int);
        MlteOnCharFn_t pfnOnChar =
            (MlteOnCharFn_t) *(void **) thisPtr->pVTable;   // CALL dword ptr [EDX], EDX=[EBX]
        pfnOnChar(thisPtr, 0x20);                   // 0x00405102
        pfnOnChar(thisPtr, 0x20);                   // 0x0040510a
        pfnOnChar(thisPtr, 0x20);                   // 0x00405112
        pfnOnChar(thisPtr, 0x20);                   // 0x0040511a
        break;
    }

    case 0xd:                                       // Enter, 0x00405127
        if (thisPtr->nCaretLine < thisPtr->nLineCount - 1) {  // 0x0040512d..30 JGE
            thisPtr->nCaretCol = 0;                 // 0x00405133
            thisPtr->nCaretLine++;                  // 0x00405132/3a
        } else {
            // 0x00405141 TEST row / JLE skips; loop while r < [EBX+0x14] (0x0040516b..6e):
            for (int32_t r = 0; r < thisPtr->nCaretLine; ++r)
                strcpy(thisPtr->ppszLines[r], thisPtr->ppszLines[r + 1]);
        }
        thisPtr->nCaretCol = 0;                     // 0x00405178
        thisPtr->ppszLines[thisPtr->nCaretLine][0] = '\0'; // 0x0040517e
        thisPtr->nLastSpaceCol = 0;                 // 0x00405180
        break;

    case 0x24:                                      // Home, 0x0040511e
        thisPtr->nCaretCol = 0;
        break;

    default:
        break;
    }

    // 0x00405183: recompute the caret pixel position (runs for EVERY key)
    thisPtr->nCursorX = CFontManager_GetStringWidth(
        g_pFontManager_5b7e50, thisPtr->ppszLines[thisPtr->nCaretLine]) + thisPtr->rcDirty.left;
    void **ppFontRec = *(void ***) ((uint8_t *) g_pFontManager_5b7e50 + 8); // MOV EAX,[EDX+8]
    thisPtr->nCursorY = (int8_t) *(uint8_t *) ((uint8_t *) ppFontRec + 0x21d)
                      * thisPtr->nCaretLine + thisPtr->rcDirty.top;
}
RE_REPLACE_SIG(0x00405070, CMultiLineTextEdit_OnKeyDown, "src/game/net_chat.cpp", "538bd98b0d");

// 0x00405200 CMultiLineTextEdit_Clear: thiscall ECX = self, bare RET 0 (5e c3 at
// 0x00405232/0x00405233, check_hooks fn_size=52, ends 0x00405234 = Ctor start).
// SELF-TESTED this session (st_net_chat.cpp, 300 rounds): loop bound from [ECX+0xc],
// per-line store reads lines[i] via MOV ESI,[ECX+0x24] / MOV ESI,[ESI+n*4-4] (post-
// increment form, read_memory 0x00405200 bytes: 56 8b 71 0c / 33 d2 33 c0 3b f2 7e 11 /
// 8b 71 24 40 / 8b 74 86 fc 88 16), then +0x10/+0x14/+0x18 = 0, nCursorX = [self+0x28],
// nCursorY = [self+0x2c] (0x0040521d..0x00405231).
void __thiscall CMultiLineTextEdit_Clear(CMultiLineTextEdit *thisPtr)
{
    // 0x0040520c..1b: first byte of every line buffer to 0, i < nLineCount
    for (int32_t i = 0; i < thisPtr->nLineCount; ++i)
        thisPtr->ppszLines[i][0] = '\0';

    thisPtr->nCaretCol = 0;         // 0x00405220 MOV [ECX+0x10],EDX (EDX still 0 from 33 d2)
    thisPtr->nCaretLine = 0;        // 0x00405223
    thisPtr->nLastSpaceCol = 0;     // 0x00405226
    thisPtr->nCursorX = thisPtr->rcDirty.left;  // 0x0040521d EAX=[ECX+0x28] / 0x0040522c
    thisPtr->nCursorY = thisPtr->rcDirty.top;   // 0x00405229 EDX=[ECX+0x2c] / 0x0040522f
}
RE_REPLACE_SIG(0x00405200, CMultiLineTextEdit_Clear, "src/game/net_chat.cpp", "568b710c33");

// 0x00405240 CSingleLineTextEdit_Ctor: thiscall (ECX = memory, stack: nFontIdx, pRect,
// nMaxLen, pszLabel), RET 0x10 (c2 10 00 at 0x0040531e), returns self (MOV EAX,ESI
// 0x0040531a). ASM-CHECKED IN FULL this session (0x00405240..0x0040531e):
// 0x00405248 nFont = arg1; 0x0040524e vtable = 0x0053b060; SelectAndLoadFont with the
// BYTE of nFont (MOV CL,[ESI+4] 0x0040524b); 0x0040526b pszLabel = arg4 (NOT initial
// text - mpsetup.cpp passes initial text to SetText 0x004058a0 separately); the RECT
// arg2 copied field-by-field to +0x24 (0x0040526e..0x00405283); capacity 0x00405286:
// nMaxLen > 2 (JLE 0x00405294) ? nMaxLen : (rc.right - rc.left) SAR 1 (0x0040529b),
// stored then raised to 1 iff < 1 (0x0040529d..a5); 0x004052ac pszText = Mem_Alloc
// (0x00523420, NO NULL check, pszText[0] = 0 straight at 0x004052bb); 0x004052c1
// nLength = 0; SECOND SelectAndLoadFont 0x004052c8; 0x004052d4 nCursorX = rcDirty.left
// (+ GetStringWidth(pszLabel) iff label, ADD EAX,[EDI] 0x004052e7 = [self+0x24]);
// nCursorY = rcDirty.top ([ESI+0x28] 0x004052ed); 0x004052f6 iff g_pMouseState_5b9cd4
// != 0 capture prev char/key callbacks at +0x34/+0x38 via 0x004e4320/0x004e4330
// (0x00405305/0x00405313); 0x00405316 bHasFocus = 0 UNCONDITIONALLY (JZ target 0x00405316
// also executes it - unlike the Dtor where the +0x20 clear IS inside the guard).
CSingleLineTextEdit *__thiscall CSingleLineTextEdit_Ctor(CSingleLineTextEdit *thisPtr,
                                                         int nFontIdx, const RECT *pRect,
                                                         int nMaxLen, const char *pszLabel)
{
    thisPtr->nFont = nFontIdx;                       // 0x00405248
    thisPtr->vtable = g_p_53b060;          // 0x0040524e
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) nFontIdx); // 0x0040525b

    thisPtr->pszLabel = pszLabel;                    // 0x0040526b
    thisPtr->rcDirty = *pRect;                       // 0x0040526e..0x00405283 (4 dword moves)

    if (nMaxLen > 2) {                               // 0x0040528a JLE 0x00405294
        thisPtr->nBufCapacity = nMaxLen;             // 0x0040528f
    } else {
        int32_t w = (thisPtr->rcDirty.right - thisPtr->rcDirty.left) >> 1; // 0x00405294..9b SAR
        thisPtr->nBufCapacity = w;                   // 0x0040529d stored unconditionally...
        if (w < 1)                                   // 0x004052a0 JGE 0x004052ac
            thisPtr->nBufCapacity = 1;               // 0x004052a5
    }

    thisPtr->pszText = (char *) Mem_Alloc((size_t) thisPtr->nBufCapacity); // CALL 0x00523420
    thisPtr->pszText[0] = '\0';                      // 0x004052bb (no NULL check kept)
    thisPtr->nLength = 0;                            // 0x004052c1
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) thisPtr->nFont); // 0x004052cf

    int32_t x = thisPtr->rcDirty.left;               // 0x004052e7 ADD EAX,[EDI] = left
    if (thisPtr->pszLabel != NULL)                   // 0x004052d7 TEST [ESI+0x1c]
        x += CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszLabel); // 0x004052e2
    thisPtr->nCursorX = x;                           // 0x004052f0
    thisPtr->nCursorY = thisPtr->rcDirty.top;        // 0x004052ed/0x004052f3

    if (g_pMouseState_5b9cd4 != NULL) {         // 0x004052f6..fe
        thisPtr->pPrevCharCallback = CTextInputBuffer_GetCharCallback(g_pMouseState_5b9cd4);
        thisPtr->pPrevKeyCallback  = CTextInputBuffer_GetKeyCallback(g_pMouseState_5b9cd4);
    }
    thisPtr->bHasFocus = 0;                          // 0x00405316 unconditional

    return thisPtr;                                  // 0x0040531a
}
RE_REPLACE_SIG(0x00405240, CSingleLineTextEdit_Ctor, "src/game/net_chat.cpp", "8b44240456");

// 0x00405330 CSingleLineTextEdit_Dtor: thiscall ECX = self, bare RET (0x00405377 c3).
// ASM-CHECKED IN FULL this session (0x00405330..0x00405377): 0x00405333 vtable =
// 0x0053b060; 0x00405339 iff pszText != 0: CALL 0x00523220 (PUSH/ADD ESP,4) then store
// NULL (0x00405349); 0x00405350 iff g_pMouseState_5b9cd4 != 0: SetCharCallback
// (buf, +0x34) 0x0040535e, SetKeyCallback (buf, +0x38) 0x0040536d, and bHasFocus = 0
// (0x00405372) INSIDE the guard.
void __thiscall CSingleLineTextEdit_Dtor(CSingleLineTextEdit *thisPtr)
{
    thisPtr->vtable = g_p_53b060;          // 0x00405333

    if (thisPtr->pszText != NULL) {                  // 0x0040533c JZ 0x00405350
        Mem_Free(thisPtr->pszText);                  // 0x00405341
        thisPtr->pszText = NULL;                     // 0x00405349
    }

    if (g_pMouseState_5b9cd4 != NULL) {         // 0x00405350..58
        CTextInputBuffer_SetCharCallback(g_pMouseState_5b9cd4, thisPtr->pPrevCharCallback);
        CTextInputBuffer_SetKeyCallback(g_pMouseState_5b9cd4, thisPtr->pPrevKeyCallback);
        thisPtr->bHasFocus = 0;                      // 0x00405372 (inside the guard, unlike Ctor)
    }
}
RE_REPLACE_SIG(0x00405330, CSingleLineTextEdit_Dtor, "src/game/net_chat.cpp", "568bf1c706");

// 0x004053e0 CSingleLineTextEdit_KillFocus: thiscall ECX = self, bare RET (5e c3 at
// 0x00405409/0x0040540a, check_hooks fn_size=43; 90 pad to 0x00405410). ASM-CHECKED
// IN FULL this session from read_memory bytes 0x004053e0..0x0040540a:
// 56 8b f1 / 8b 0d d4 9c 5b 00 (ECX = g_pMouseState_5b9cd4) / 85 c9 74 1c (JZ
// 0x00405409 = skip everything but POP ESI/RET) / 8b 46 34 50 e8 CALL 0x004e4300 at
// 0x004053f1 (SetCharCallback(buf, self+0x34)) / 8b 4e 38 51 / 8b 0d d4 9c 5b 00 e8
// CALL 0x004e4310 at 0x00405400 (SetKeyCallback(buf, self+0x38)) / c6 46 20 00 at
// 0x00405405 (bHasFocus = 0, INSIDE the guard). No vtable write (unlike the Dtor).
void __thiscall CSingleLineTextEdit_KillFocus(CSingleLineTextEdit *thisPtr)
{
    if (g_pMouseState_5b9cd4 != NULL) {         // 0x004053e3..eb (JZ 0x00405409)
        CTextInputBuffer_SetCharCallback(g_pMouseState_5b9cd4, thisPtr->pPrevCharCallback); // 0x004053f1
        CTextInputBuffer_SetKeyCallback(g_pMouseState_5b9cd4, thisPtr->pPrevKeyCallback);   // 0x00405400
        thisPtr->bHasFocus = 0;                      // 0x00405405 (inside the guard)
    }
}
RE_REPLACE_SIG(0x004053e0, CSingleLineTextEdit_KillFocus, "src/game/net_chat.cpp", "568bf18b0d");

// 0x00405380 CSingleLineTextEdit_SetFocus: thiscall ECX = self, bare RET (0x004053de
// c3). ASM-CHECKED IN FULL this session (0x00405380..0x004053de): iff
// g_pMouseState_5b9cd4 != 0 (JZ 0x004053dd): CALL 0x004e4320 (GetCharCallback),
// CMP EAX,ESI - iff the CURRENT char listener is not self, re-read GetCharCallback and
// store to +0x34 (0x00405396..0x004053a1); same shape for GetKeyCallback/0x004e4330 ->
// +0x38 (0x004053a4..0x004053be); then SetCharCallback(buf, self) 0x004053c8,
// SetKeyCallback(buf, self) 0x004053d4, bHasFocus = 1 (0x004053d9, inside the guard).
void __thiscall CSingleLineTextEdit_SetFocus(CSingleLineTextEdit *thisPtr)
{
    if (g_pMouseState_5b9cd4 != NULL) {                 // 0x00405383..8b
        if (CTextInputBuffer_GetCharCallback(g_pMouseState_5b9cd4) != thisPtr) // 0x0040538d..94
            thisPtr->pPrevCharCallback =
                CTextInputBuffer_GetCharCallback(g_pMouseState_5b9cd4);        // 0x00405396..a1
        if (CTextInputBuffer_GetKeyCallback(g_pMouseState_5b9cd4) != thisPtr)  // 0x004053a4..b1
            thisPtr->pPrevKeyCallback =
                CTextInputBuffer_GetKeyCallback(g_pMouseState_5b9cd4);         // 0x004053b3..be
        CTextInputBuffer_SetCharCallback(g_pMouseState_5b9cd4, thisPtr);       // 0x004053c1..c8
        CTextInputBuffer_SetKeyCallback(g_pMouseState_5b9cd4, thisPtr);        // 0x004053cd..d4
        thisPtr->bHasFocus = 1;                                                     // 0x004053d9
    }
}
RE_REPLACE_SIG(0x00405380, CSingleLineTextEdit_SetFocus, "src/game/net_chat.cpp", "568bf18b0d");

// 0x00405410 CSingleLineTextEdit_Render: thiscall (ECX = self, stack surface), RET 4
// (c2 04 00 at 0x004054c3/0x004054eb). ASM-CHECKED IN FULL this session
// (0x00405410..0x004054eb): 0x00405416 SelectAndLoadFont(g_pFontManager_5b7e50,
// (uint8_t)nFont) (MOV AL,[ESI+4]); iff pszLabel != 0 (0x00405426 JZ 0x0040547d) a
// SECOND SelectAndLoadFont at 0x0040542d, then GetStringWidth(pszText) 0x00405446 +
// GetStringWidth(pszLabel) 0x00405457 into EDI, and the fit test 0x0040545c..77:
// (int)textW + labelW < (rcDirty.right - rcDirty.left) - (int16) *(*(void***
// (g_pFontManager_5b7e50 + 8) + 0x10) (MOVSX word at 0x0040546f) - JGE -> no prefix.
// Prefix branch 0x00405483: sprintf (0x00528320 cdecl, caller ADD ESP,0x10 0x004054a4)
// into the 52-byte SUB ESP,0x34 frame at buf+0, fmt "%s%s" at 0x00541318 (bytes
// 25 73 25 73 00, read_memory), args (pszLabel, pszText); then DrawTextLine (0x004ffc10,
// RET 0x18) with (buf, surface [ESP+0x50] inside the frame, left [ESI+0x24], top
// [ESI+0x28], 0, 0). Text-only branch 0x004054c6: DrawTextLine (pszText, surface, left,
// top, 0, 0).
void __thiscall CSingleLineTextEdit_Render(CSingleLineTextEdit *thisPtr, void *surface)
{
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) thisPtr->nFont); // 0x00405421

    int showPrefix = 0;
    if (thisPtr->pszLabel != NULL) {                        // 0x00405426..2b
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) thisPtr->nFont); // 0x00405437
        int32_t textW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText);   // 0x00405446
        int32_t labelW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszLabel); // 0x00405457
        void **ppFontRec = *(void ***) ((uint8_t *) g_pFontManager_5b7e50 + 8); // MOV EAX,[EDX+8]
        int32_t maxW = (thisPtr->rcDirty.right - thisPtr->rcDirty.left)          // 0x0040545c..62
                     - (int16_t) *(uint16_t *) ((uint8_t *) ppFontRec + 0x10);   // 0x0040546f MOVSX
        showPrefix = (textW + labelW < maxW) ? 1 : 0;       // 0x0040546a/0x00405475 JGE -> 0
    }

    if (showPrefix) {                                       // 0x00405481 JZ 0x004054c6
        char szCombined[52];                                // SUB ESP,0x34 frame buffer
        CRT_sprintf(szCombined, kStr_541318,          // "%s%s" 0x0040548f
                    thisPtr->pszLabel, thisPtr->pszText);
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, szCombined, surface,
                                  thisPtr->rcDirty.left, thisPtr->rcDirty.top, 0, 0); // 0x004054b9
    } else {
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, thisPtr->pszText, surface,
                                  thisPtr->rcDirty.left, thisPtr->rcDirty.top, 0, 0); // 0x004054e1
    }
}
RE_REPLACE_SIG(0x00405410, CSingleLineTextEdit_Render, "src/game/net_chat.cpp", "83ec34568b");

// ---- I63 chunk 3 (P114d): CSingleLineTextEdit OnChar/OnKeyDown/SetText/SetFont and
// the CNetRateTimer / observer-slot helpers that sit in this code range ----
#define SoundPlayChannel \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0) // RET 4; canonical
// name in camera.cpp:667-670 (the function itself is rebuilt in msound.cpp:2564 as
// SoundPlayChannel); g_SoundMgr_5b78c8 from globals.h:881, g_GameMode_5ba2dc :1018.
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)  // // component.cpp:70 canonical

// 0x004054f0: __thiscall(int ch), RET 4. Vtable 0x0053b060 slot 0 (read_memory this
// session: 0x0053b058 = {0x00404de0, 0x00405070} for CMultiLineTextEdit, then
// 0x0053b060 = {0x004054f0, 0x00405690}, and 0x0053b068 = 0x40490fdb = float pi, so
// BOTH tables hold exactly 2 entries; mpsetup.h:68's "slots 1..3" comment is wrong).
// ASM-checked IN FULL this session (0x004054f0..0x0040568c): accepts only 0x20..0x7e
// signed (CMP/JL 0x004054f9, CMP 0x7e/JG 0x00405505 both jump to the shared epilogue
// 0x00405689); SelectAndLoadFont with the byte at +0x04 (0x0040550b..15) BEFORE
// writing pszText[nLength] = ch and pszText[nLength+1] = 0 (0x0040551a..29 - ECX =
// +0x0c is the LENGTH and EDX = +0x18 the POINTER, [ECX+EDX] = the same address the
// struct layout in mpsetup.h gives); the label test at 0x0040552e..7f (GetStringWidth
// of +0x1c and +0x18, glyph advance = MOVSX int16 [[0x005b7e50]+8]+0x10 at 0x00405574,
// fits iff labelW+textW < (right-left)-glyphW); total width recomputed with the same
// pair of GetStringWidth calls (0x0040558d..b8); return if totalW >= (right-glyphW)-left
// (MOVSX 0x004055c5, JGE 0x004055d2); return if nLength >= nBufCapacity-2 (SUB ECX,2 /
// CMP / JGE 0x004055de..e3); nLength++ (0x004055e9); the label test is then REPEATED in
// full (SelectAndLoadFont + 2 x GetStringWidth, 0x004055ed..64a - EBX is re-used for
// rcDirty.left there, the incoming ch is dead from then on) and finally nCursorX =
// prefixW+textW+left (0x00405650..71) or textW+left (0x0040567a..83). Every early
// return jumps to 0x00405689 and writes NOTHING further.
void __thiscall CSingleLineTextEdit_OnChar(CSingleLineTextEdit *thisPtr, int ch)
{
    if (ch < 0x20 || ch > 0x7e) {                    // 0x004054f6..05 (signed)
        return;
    }

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) thisPtr->nFont); // 0x0040550b..15
    thisPtr->pszText[thisPtr->nLength] = (char) ch;   // 0x0040551a..20
    thisPtr->pszText[thisPtr->nLength + 1] = '\0';    // 0x00405523..29

    int prefixFits = 0;                               // 0x0040552e..8b (AL flag)
    if (thisPtr->pszLabel != NULL) {
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) thisPtr->nFont); // 0x00405535..3f
        int32_t labelW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszLabel); // 0x00405544..4e
        int32_t textW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText);   // 0x00405553..5f
        void **ppFontRec = *(void ***) ((uint8_t *) g_pFontManager_5b7e50 + 8);
        int32_t glyphW = (int16_t) *(uint16_t *) ((uint8_t *) ppFontRec + 0x10); // 0x00405574 MOVSX
        prefixFits = (labelW + textW < (thisPtr->rcDirty.right - thisPtr->rcDirty.left) - glyphW)
                     ? 1 : 0;                        // 0x0040557d..7f JGE -> false
    }

    int32_t totalW;                                   // 0x0040558d..b8 (EDI)
    if (prefixFits) {
        totalW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszLabel)
               + CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText);
    } else {
        totalW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText);
    }

    {                                                 // 0x004055ba..d2
        void **ppFontRec = *(void ***) ((uint8_t *) g_pFontManager_5b7e50 + 8); // 0x004055ba..bf
        int32_t glyphW = (int16_t) *(uint16_t *) ((uint8_t *) ppFontRec + 0x10); // 0x004055c5 MOVSX
        int32_t availW = (thisPtr->rcDirty.right - glyphW) - thisPtr->rcDirty.left; // 0x004055c2..ce
        if (totalW >= availW) {                       // 0x004055d0 JGE
            return;
        }
    }

    if (thisPtr->nLength >= thisPtr->nBufCapacity - 2) { // 0x004055d8..e3
        return;
    }
    thisPtr->nLength++;                               // 0x004055e9..ea

    prefixFits = 0;                                   // 0x004055ed..64a (REPEATED test)
    if (thisPtr->pszLabel != NULL) {
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) thisPtr->nFont); // 0x004055f4..fe
        int32_t labelW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszLabel); // 0x00405603..0d
        int32_t textW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText);   // 0x00405612..1e
        void **ppFontRec = *(void ***) ((uint8_t *) g_pFontManager_5b7e50 + 8);  // 0x00405623..2e
        int32_t glyphW = (int16_t) *(uint16_t *) ((uint8_t *) ppFontRec + 0x10); // 0x00405631 MOVSX
        int32_t availW = (thisPtr->rcDirty.right - glyphW) - thisPtr->rcDirty.left; // 0x00405635..3a
        prefixFits = (labelW + textW < availW) ? 1 : 0; // 0x0040563c..3e JGE -> false
    }

    if (prefixFits) {                                 // 0x0040564c JZ 0x0040567a
        int32_t cursorX = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszLabel)
                        + CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText)
                        + thisPtr->rcDirty.left;      // 0x00405650..6f
        thisPtr->nCursorX = cursorX;                  // 0x00405671
    } else {
        thisPtr->nCursorX = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText)
                          + thisPtr->rcDirty.left;    // 0x0040567a..86
    }
}
RE_REPLACE_SIG(0x004054f0, CSingleLineTextEdit_OnChar, "src/game/net_chat.cpp", "538b5c2408");

// 0x00405690: __thiscall(int key), RET 4. Vtable 0x0053b060 slot 1. ASM-checked IN FULL
// this session (0x00405690..0x00405857): SelectAndLoadFont with byte [+0x04] runs FIRST,
// before the switch (0x00405693..9e) - so it also runs for keys that do nothing else.
// Switch: LEA EAX,[key-8] / CMP EAX,0x1d / JA 0x00405855, byte table 0x00405874 ->
// pointer table 0x0040585c = {0x004056c2, 0x00405744, 0x00405812, 0x00405769,
// 0x004056c2, 0x00405855}. Decoded from the bytes of original/strat.exe THIS session
// (scratch/tmp.py, pattern found once): 0x08 -> 0x004056c2, 0x09 -> 0x00405744,
// 0x0d -> 0x00405812, 0x24 -> 0x00405769, 0x25 -> 0x004056c2 (Left DELETES the last
// character, same quirk as CMultiLineTextEdit_OnKeyDown 0x00405070), every other key
// 0x0a..0x23 -> 0x00405855 = plain return.
// Backspace/Left 0x004056c2: iff nLength > 0 (TEST/JLE 0x004056c7, signed) DEC the count
// and pszText[newLen] = 0. Home 0x00405769: nLength = 0 and pszText[0] = 0. Both then run
// their OWN copy of the label test (0x004056d4..7f and 0x00405776..cf; SelectAndLoadFont +
// GetStringWidth(pszText) then GetStringWidth(pszLabel), fits iff textW+labelW <
// (right-left)-glyphW with glyphW = MOVSX int16 [[0x005b7e50]+8]+0x10 at 0x0040571d /
// 0x004057bf) and then the SHARED tail: 0x00405733/0x004057d5 push pszText, JZ 0x00405802
// -> nCursorX = GetStringWidth(pszText)+left, else 0x004057dd -> nCursorX =
// GetStringWidth(pszText)+GetStringWidth(pszLabel)+left (three GetStringWidth calls total).
// Tab 0x00405744: FOUR unrolled vtable-slot-0 calls with 0x20 (0x0040574a/52/5a/62), then
// POP EDI/POP ESI/RET 4 - no cursor recompute of its own.
// Enter 0x00405812: cue = ([0x005ba2dc] == 5) ? 0 : 0x9c (0x00405812..1f),
// SoundPlayChannel with ECX = [0x005b78c8] (0x00405824..2a), then iff [0x005b9cd4] != 0
// (TEST/JZ 0x00405837 - with NULL the focus byte is NOT cleared): SetCharCallback([+0x34]),
// SetKeyCallback([+0x38]) with ECX re-read from [0x005b9cd4] (0x00405846), and only then
// bHasFocus = 0 (0x00405851) which falls through to the shared epilogue 0x00405855.
void __thiscall CSingleLineTextEdit_OnKeyDown(CSingleLineTextEdit *thisPtr, int key)
{
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) thisPtr->nFont); // 0x00405693..9e

    // recompute nCursorX after a text change; two separate copies in the original
    // (0x004056d4 for Backspace/Left, 0x00405776 for Home), identical code -> one helper.
    // Called only from the Backspace/Left and Home paths.
#define RECALC_CURSOR()                                                                 \
    do {                                                                                \
        int fits = 0;                                                                   \
        if (thisPtr->pszLabel != NULL) {                                                \
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, (uint8_t) thisPtr->nFont); \
            int32_t textW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText);  \
            int32_t labelW = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszLabel); \
            void **ppFontRec = *(void ***) ((uint8_t *) g_pFontManager_5b7e50 + 8);     \
            int32_t glyphW = (int16_t) *(uint16_t *) ((uint8_t *) ppFontRec + 0x10);    \
            fits = (textW + labelW < (thisPtr->rcDirty.right - thisPtr->rcDirty.left) - glyphW) ? 1 : 0; \
        }                                                                               \
        if (fits) {                                                                     \
            thisPtr->nCursorX = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText) \
                              + CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszLabel) \
                              + thisPtr->rcDirty.left;                                  \
        } else {                                                                        \
            thisPtr->nCursorX = CFontManager_GetStringWidth(g_pFontManager_5b7e50, thisPtr->pszText) \
                              + thisPtr->rcDirty.left;                                  \
        }                                                                               \
    } while (0)

    switch (key) {
    case 8:     // Backspace 0x004056c2
    case 0x25:  // Left arrow - shares the Backspace handler (byte[29] of 0x00405874 = 4)
        if (thisPtr->nLength > 0) {                   // 0x004056c5..c7 (JLE skips)
            thisPtr->nLength--;                       // 0x004056cc..cd
            thisPtr->pszText[thisPtr->nLength] = '\0'; // 0x004056d0
        }
        RECALC_CURSOR();                              // 0x004056d4..7f + 0x00405733/57dd/5802
        return;

    case 9: {  // Tab -> four spaces, then straight out (0x00405744..66)
        typedef void (__thiscall *OnCharFn)(CSingleLineTextEdit *, int);
        for (int i = 0; i < 4; ++i) {
            ((OnCharFn) thisPtr->vtable[0])(thisPtr, 0x20); // 0x0040574a/52/5a/62 CALL [vtable]
        }
        return;
    }

    case 0x0d: // Enter (0x00405812..51)
        SoundPlayChannel(g_SoundMgr_5b78c8, (g_GameMode_5ba2dc == 5) ? 0 : 0x9c); // 0x00405812..2a
        if (g_pMouseState_5b9cd4 != NULL) {      // 0x0040582f..37
            CTextInputBuffer_SetCharCallback(g_pMouseState_5b9cd4, thisPtr->pPrevCharCallback); // 0x00405839..3d
            CTextInputBuffer_SetKeyCallback(g_pMouseState_5b9cd4, thisPtr->pPrevKeyCallback);   // 0x00405842..4c
            thisPtr->bHasFocus = 0;                   // 0x00405851 (NOT cleared when the global is NULL)
        }
        return;                                       // 0x00405855

    case 0x24:  // Home = clear the whole line (0x00405769..73)
        thisPtr->nLength = 0;
        thisPtr->pszText[0] = '\0';
        RECALC_CURSOR();                              // 0x00405776..cf + shared tail
        return;

    default:                                         // 0x004056ad JA, and table value 5
        return;                                       // 0x00405855
    }
#undef RECALC_CURSOR
}
RE_REPLACE_SIG(0x00405690, CSingleLineTextEdit_OnKeyDown, "src/game/net_chat.cpp", "568bf18b0d");

// 0x004058a0: __thiscall(const char *str), RET 4. ASM-checked IN FULL this session
// (0x004058a0..0x004058cf, 50 bytes, 41 call sites - dialogs.cpp:769 / mpsetup.cpp:737
// already RE_FUNC it): nLength = 0 and pszText[0] = 0 (0x004058a8..b2, pszText read
// BEFORE the store and never NULL-checked), then one vtable-slot-0 call per character
// (0x004058bb..cb: MOV EDX,[ESI] / MOV ECX,ESI / MOVSX EAX,AL -> chars >= 0x80 arrive
// NEGATIVE at OnChar, which rejects them; the loop tests the NEXT byte at 0x004058c5 so
// it never reads past the terminator). No cursor work of its own: OnChar updates
// nCursorX. Canonical name already in the repo (dialogs.cpp:769).
void __thiscall CSingleLineTextEdit_SetText(CSingleLineTextEdit *thisPtr, const char *str)
{
    thisPtr->nLength = 0;                     // 0x004058ab
    thisPtr->pszText[0] = '\0';               // 0x004058a8/0x004058b2
    while (*str != '\0') {                    // 0x004058b5..b9 and 0x004058c5..cb
        typedef void (__thiscall *OnCharFn)(CSingleLineTextEdit *, int);
        ((OnCharFn) thisPtr->vtable[0])(thisPtr, (int) (int8_t) *str); // 0x004058c3 CALL [EDX], MOVSX
        ++str;                                // 0x004058c8
    }
}
RE_REPLACE_SIG(0x004058a0, CSingleLineTextEdit_SetText, "src/game/net_chat.cpp", "568bf1578b");

// 0x004058e0: __thiscall(int fontId), RET 4. [this+0x04] = arg, nothing else (the repo
// already had it: mpsetup.cpp:1195 "RET 4: [ECX+4] = arg (0x004058e4)"). SELF-TESTED.
void __thiscall CSingleLineTextEdit_SetFont(CSingleLineTextEdit *thisPtr, int fontId)
{
    thisPtr->nFont = fontId;                  // 0x004058e4
}
RE_REPLACE_SIG(0x004058e0, CSingleLineTextEdit_SetFont, "src/game/net_chat.cpp", "8b44240489");

// 0x00405950: 10-byte stub, __thiscall(void), bare RET (asm-checked this session:
// 8b c1 MOV EAX,ECX / c7 40 08 00000000 MOV [EAX+8],0 / c3). Canonical name and ABI are
// already in the repo (component.cpp:74, camera.cpp:17, net_sync.cpp:220) - callers pass
// ECX = an embedded sub-object (this+0xf0, this+0x21c, this+0x4710). SELF-TESTED.
// (st_entities.cpp:572 says "writes ECX+0x0C": wrong, the asm stores at +0x08; the same
// file's line 607 has it right, +0x21c+8 = +0x224.)
// F5/A983c (asm read this session): the entry MOV EAX,ECX is not just a temp - EAX is
// the return value (MSVC sub-object constructor convention), so the function RETURNS
// thisPtr. Keep that: original returns EAX = thisPtr.
void * __thiscall SWeaponImpactParams_ClearOffset8(void *thisPtr)
{
    *(uint32_t *) ((uint8_t *) thisPtr + 0x08) = 0; // 0x00405952
    return thisPtr;                                 // 0x00405950 MOV EAX,ECX / 0x00405959 RET
}
RE_REPLACE_SIG(0x00405950, SWeaponImpactParams_ClearOffset8, "src/game/net_chat.cpp", "8bc1c74008");

// The 3-dword timer sub-object used by 0x00405980 / 0x004059f0 (ECX = an embedded object
// at this+0xf0 / this+0x21c / this+0x4710 - component.h:954, camera.cpp:17-26) is
// CNetRateTimer in mpsetup.h (one definition, work log 11.58). Old names here: nextTime =
// uNextSendTick, counter = uCountdown, pRateEntry = pConfig (its first dword, uInterval,
// is the divisor of DIV dword [ECX] at 0x004059b3 / 0x00405a15).

// (0x00541340 + idx*0x14: LEA EAX,[EAX+EAX*4] / LEA EAX,[EAX*4+0x541340] at 0x00405987..8a)

// 0x00405980: __thiscall(int rateIndex, uint32_t currentTime), RET 8 at 0x004059a6 and
// 0x004059c5. ASM-checked IN FULL this session (0x00405980..0x004059c5). entry =
// 0x00541340 + idx*0x14 (32-bit LEA arithmetic, kept wrapping); pRateEntry = entry is
// stored BEFORE the NULL test (0x00405991 TEST / 0x00405993 MOV / 0x00405996 JNZ - the
// address can only be 0 for one impossible idx, the original still guards it).
// entry == 0: counter = 0, nextTime = currentTime (0x00405998..a3). Else Crt_Rand
// (0x004059a9), re-read pRateEntry (0x004059ae), XOR EDX / DIV dword [entry] => UNSIGNED
// rand % interval (an interval of 0 faults with #DE THERE, at 0x004059b3, before any
// store), then counter = 0 (0x004059b9) and nextTime = currentTime - remainder
// (0x004059b5..c2, SUB wraps). SELF-TESTED (M136ab c2, st_net_chat.cpp): the earlier
// "Crt_Rand hangs the selftest process" note was stale (Q51 re-test; Crt_Rand has been
// deterministic since f44a2659) and the first version of this body stored uCountdown
// BEFORE the modulo, which left uCountdown == 0 where the 1998 code leaves it untouched
// when the interval is 0 - fixed below to the asm order (DIV first).
void __thiscall CNetRateTimer_InitWithJitter(CNetRateTimer *thisPtr, int rateIndex, uint32_t currentTime)
{
    uint32_t entry = (uint32_t) ((uintptr_t) kNetRateConfig_541340 + (uint32_t) rateIndex * 0x14); // 0x00405987..8a
    thisPtr->pConfig = (SNetRateConfig *) (uintptr_t) entry; // 0x00405993
    if (entry == 0) {                                 // 0x00405991/0x00405996
        thisPtr->uCountdown = 0;                         // 0x0040599c
        thisPtr->uNextSendTick = currentTime;              // 0x004059a3
        return;
    }
    uint32_t r = (uint32_t) Crt_Rand();               // 0x004059a9
    uint32_t rem = r % thisPtr->pConfig->uInterval;   // 0x004059ae..b3 (re-read, XOR EDX/DIV = unsigned)
    thisPtr->uCountdown = 0;                             // 0x004059b9, AFTER the DIV
    thisPtr->uNextSendTick = currentTime - rem;          // 0x004059c0..c2 (SUB wraps)
}
RE_REPLACE_SIG(0x00405980, CNetRateTimer_InitWithJitter, "src/game/net_chat.cpp", "8b44240456");

// 0x004059f0: __thiscall(uint32_t currentTime), RET 4 at 0x00405a08 / 0x00405a27.
// ASM-checked IN FULL this session (0x004059f0..0x00405a27): iff pRateEntry == NULL
// (TEST 0x004059f6, JNZ 0x00405a0b) counter = 0 and nextTime = currentTime; else the
// same rand()/DIV as 0x00405980: nextTime = currentTime - (unsigned rand() % *pRateEntry),
// counter = 0, and the DIV at 0x00405a15 traps BEFORE the counter store (0x00405a1b).
// The single stack argument is a TIME base here (SUB EAX,EDX at 0x00405a22), not the
// "playerSlot" the RE_FUNC at explore.cpp:2592 suggests. SELF-TESTED both paths
// (M136ab c2 added the rand path; the store order above was fixed the same way as
// CNetRateTimer_InitWithJitter).
void __thiscall CNetRateTimer_ResetWithJitter(CNetRateTimer *thisPtr, uint32_t currentTime)
{
    if (thisPtr->pConfig == NULL) {                // 0x004059f3..f8
        thisPtr->uCountdown = 0;                         // 0x004059fe
        thisPtr->uNextSendTick = currentTime;              // 0x00405a05
        return;
    }
    uint32_t r = (uint32_t) Crt_Rand();               // 0x00405a0b
    uint32_t rem = r % thisPtr->pConfig->uInterval;   // 0x00405a10..15 (DIV trap point)
    thisPtr->uCountdown = 0;                             // 0x00405a1b, AFTER the DIV
    thisPtr->uNextSendTick = currentTime - rem;          // 0x00405a22..24
}
RE_REPLACE_SIG(0x004059f0, CNetRateTimer_ResetWithJitter, "src/game/net_chat.cpp", "568bf18b46");

// Observer/camera slot state, file-local (no globals.h entry exists for these two):
// 0x00573c30 = 4 "slot active" dwords, 0x00573c40 = 4 pairs written with STRIDE 8
// (ECX*0x8 at 0x00405a7d/0x00405a84), i.e. an X,Y dword pair per slot, 0x20 bytes total.

// 0x00405a70: __fastcall(int slot /*ECX*/, int active /*EDX*), bare RET (0x00405a8b c3).
// ASM-checked IN FULL this session (Ghidra disassembly 0x00405a70..0x00405a8b, 28 bytes):
// XOR EAX,EAX; MOV [ECX*4+0x00573c30],EDX (0x00405a72 - NO bounds check, kept);
// CMP EDX,EAX / JZ 0x00405a8b, so the X/Y pair is zeroed ONLY when active != 0, using
// ECX*8: [slot*8+0x00573c40] = 0 and [slot*8+0x00573c44] = 0. SELF-TESTED.
void __fastcall NetObserverCamera_SetSlotActive(int slot, int active)
{
    ((uint32_t *)&g_RemotePlayerActive_573c30)[slot] = (uint32_t) active; // 0x00405a72 (array view, D11)
    if (active != 0) {                                     // 0x00405a79/7b
        ((float *)&g_RemotePlayerPos_573c40)[slot * 2] = 0;            // 0x00405a7d (ECX*8)
        ((float *)&g_RemotePlayerPos_573c40)[slot * 2 + 1] = 0;        // 0x00405a84
    }
}
RE_REPLACE_SIG(0x00405a70, NetObserverCamera_SetSlotActive, "src/game/net_chat.cpp", "33c089148d");

// ---- I63 chunk 4 (P114e): CNetSessionDesc Init + copy-ctor ----

#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)  // // CRT heap (font.cpp:23 precedent)

// CNetSessionDesc (0x54) PROMOTED to mpsetup.h in I64/M115: the string-ownership tail
// 0x00405c50..0x00405d60 is rebuilt in net_sync.cpp, which now shares the type. The
// Init/CopyCtor below keep their asm evidence: 0x50-byte block, +0x30 name, +0x34
// password, +0x50 trailing dword (stores at 0x00405c24 / 0x00405c37).

// 0x00405b50: __thiscall(void), RET 0 (ECX = this, no stack args; sig bytes 8b d1 = MOV EDX,ECX).
// Ghidra C (this session): zero loop of 0x14 dwords, param_1[0x14] = 0, *param_1 = 0x50,
// return param_1 - i.e. zero 0x50 bytes, +0x50 = 0, dwSize = 0x50, return this. SELF-TESTED.
CNetSessionDesc * __thiscall CNetSessionDesc_Init(CNetSessionDesc *thisPtr)
{
    memset(thisPtr, 0, 0x50);      // REP STOSD, ECX=0x14 (prologue 8b d1 57 b9 14)
    thisPtr->dwReserved = 0;       // param_1[0x14] = 0
    thisPtr->dwSize = 0x50;        // *param_1 = 0x50
    return thisPtr;
}
RE_REPLACE_SIG(0x00405b50, CNetSessionDesc_Init, "src/game/net_chat.cpp", "8bd157b914");

// 0x00405b70: __thiscall(const CNetSessionDesc *other), RET 4 (0x00405c2f/0x00405c42 c2 04 00).
// ASM-checked IN FULL this session (fnctx 0x00405b70..0x00405c42, 213 bytes; caller 0x00416e3c):
// EBP = [ESP+0xc] = other (0x00405b72), EBX = ECX = this (0x00405b77); REP MOVSD 0x14 dwords
// (0x00405b7a/0x00405b85) = copy 0x50 bytes; [EBX+0x30] = 0 (0x00405b87). If other->+0x30
// non-NULL and strlen != 0 (SCASB chain 0x00405b93..0x00405b9d): CRT_malloc(len+1), the
// malloc result is stored to [EBX+0x30] UNCONDITIONALLY (0x00405bad, before the JZ that
// skips the copy at 0x00405bb0), then byte+dword MOVSD/MOVSB copy incl. NUL (0x00405bb2..cf).
// NULL/empty both land at LAB_00405bd3 which re-stores 0. +0x34 identical block
// (0x00405bd6..0x00405c22, store-unconditional at 0x00405bfe, empty/NULL -> LAB_00405c32).
// Both exit paths: MOV [EBX+0x50],0 (0x00405c24 / 0x00405c37), MOV EAX,EBX, RET 4.
// NOT TESTABLE: CRT_malloc (0x005230f0) needs the game/CRT heap (st_net_sync.cpp:9,
// net_sync.cpp:2866 precedents).
CNetSessionDesc * __thiscall CNetSessionDesc_CopyCtor(CNetSessionDesc *thisPtr, const CNetSessionDesc *other)
{
    memcpy(thisPtr, other, 0x50);              // 0x00405b7a..0x00405b85 (ECX=0x14 MOVSD)
    thisPtr->lpszSessionNameA = NULL;          // 0x00405b87

    const char *name = other->lpszSessionNameA; // 0x00405b8a
    if (name != NULL) {                        // 0x00405b8d/0x00405b8f JZ -> LAB_00405bd3
        size_t len = strlen(name);             // 0x00405b93..0x00405b9c (SCASB, NOT, DEC)
        if (len != 0) {                        // 0x00405b9d JZ -> LAB_00405bd3
            char *dup = (char *)CRT_malloc(len + 1); // 0x00405b9f/0x00405ba1..0x00405ba8
            thisPtr->lpszSessionNameA = dup;   // 0x00405bad - EVEN WHEN dup == NULL
            if (dup != NULL)                   // 0x00405bb0 JZ -> 0x00405bd6
                strcpy(dup, name);             // 0x00405bb2..0x00405bcf (incl. NUL)
        }
    }

    thisPtr->lpszPasswordA = NULL;             // 0x00405bd8
    const char *pass = other->lpszPasswordA;   // 0x00405bdb
    if (pass != NULL) {                        // 0x00405bde/0x00405be0 JZ -> LAB_00405c32
        size_t len = strlen(pass);             // 0x00405be4..0x00405bed
        if (len != 0) {                        // 0x00405bee JZ -> LAB_00405c32
            char *dup = (char *)CRT_malloc(len + 1); // 0x00405bf0/0x00405bf2..0x00405bf9
            thisPtr->lpszPasswordA = dup;      // 0x00405bfe - EVEN WHEN dup == NULL
            if (dup != NULL)                   // 0x00405c01 JZ -> 0x00405c35
                strcpy(dup, pass);             // 0x00405c03..0x00405c22 (incl. NUL)
        }
    }

    thisPtr->dwReserved = 0;                   // 0x00405c24 / 0x00405c37
    return thisPtr;                            // 0x00405c3e MOV EAX,EBX
}
RE_REPLACE_SIG(0x00405b70, CNetSessionDesc_CopyCtor, "src/game/net_chat.cpp", "53558b6c24");
