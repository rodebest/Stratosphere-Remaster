// FILE: src/game/scriptvm.cpp
// Script VM rebuilds (milestone I39). Bodies verified against decomp/strat_all.asm
// in session 149 (chunk 1: 0x004b0990, 0x004b0b70, 0x004b1020, 0x004b1080, 0x004b3db0).
#include "scriptvm.h"

#include <string.h>
#include "../core/re.h"
#include "../data/globals.h"   // g_MapViewActive_5b7158, g_bMultiplayerMode_5b8868,
                               // g_GameStats_5bc4a8, g_NetSession_574644
#include "strat.h"             // Mem_Alloc (0x00523420) / Mem_Free (0x00523220)
#include "savegame.h"          // g_pUIWindowRoot1 (0x005b70dc, savegame.h:159) - same
                               // pattern as camera.cpp:10
#include "projectile.h"        // g_TickCounter (0x005bd94c) / g_TickInFrame (0x00574cd0) and
                               // the rebuilt FastMath_* prototypes (0x004ad920..0x004adb20),
                               // used by CScriptVM_ExecuteSlice below
#include <math.h>              // sqrt (80-bit FSQRT parity at opcode 0x47 op 2)
#include "x87.h"               // x87_fsqrt / x87_ftol

// ---- original callees (canonical names from other files; asm calls seen in the ctor) ----
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)
                              // CALL 0x004b0dec, ADD ESP,0xc (0x004b0df8)
#define NullSub_DebugLogStub RE_FUNC(void (__cdecl *)(const char *, ...), 0x00404200)
                              // CALL 0x004b0f75, ADD ESP,0xc; same as vfs.cpp:1205
#define CNetWorldSync_GetPlayerNumberBySlot \
        RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t), 0x0041ca30)
                              // CALL 0x004b0f56 (ECX=[0x574644], one stack arg);
                              // mpsetup.cpp:280 (RET 4, -1 when slot inactive)

// ---- string constants (.rdata, contents read via Ghidra 0x005661d0, session 149) ----

// ---- script-block globals: the ctor copies five dwords of one of these two groups
// into VM +0xa0..+0xac and +0xb0 (pCodeBase). Their producer is not yet reversed;
// neutral names until the D task (I39, session 149; reads 0x004b0bbb..0x004b0c63). ----

// net/session globals read in the ctor (session 149, 0x004b0f1b..0x004b0f46)

// ---- views used only by the ctor (offsets from its asm, session 149) ----
// g_GameStats_5bc4a8 (globals.h): player info. +0x02 = player number byte
// (MOV byte [ECX+2],AL 0x004b0f61; MOVSX reads 0x004b0f6a/0x004b0f86/0x004b0f96),
// +0x28 = player table, entries 0xb4 (LEA *5/*9 chain 0x004b0f9a-9d), byte at +0x55
// (MOVSX 0x004b0fa3).
struct CPlayerInfo {
    uint8_t unk_00[2];
    int8_t nPlayerNumber;   // +0x02
    uint8_t unk_03[0x25];
    uint8_t *pPlayerTable;  // +0x28
    uint8_t unk_2c[0x34 - 0x2c];
    uint8_t *pTable34;      // +0x34: second per-player table, entries 0x4c
                            // (SetStringRegister reg 0x17, 0x004b4767/774, session 152)
};
static_assert(offsetof(CPlayerInfo, nPlayerNumber) == 0x02, "pi 2");
static_assert(offsetof(CPlayerInfo, pPlayerTable) == 0x28, "pi 28");
static_assert(offsetof(CPlayerInfo, pTable34) == 0x34, "pi 34");

// The object at [0x00574644] holds a pointer to a block; the table used by the ctor is
// that block + 4 (EDI here: MOV EDI,[ECX]; ADD EDI,4 at 0x004b0ecf-0x004b0ed1).
// Slots are 0x20 bytes (ADD EAX,0x20 0x004b0f00), id at +0x00 (CMP EDX,[EAX] 0x004b0ef7).
struct NetSyncPlayerSlot {
    int32_t id;             // +0x00
    uint8_t unk_04[0x1c];
};
static_assert(sizeof(NetSyncPlayerSlot) == 0x20, "slot 0x20");

struct NetSyncPlayerTable {       // = block + 4
    uint8_t unk_00[0x08];
    NetSyncPlayerSlot *pSlots;    // +0x08 (0x004b0ef4)
    uint8_t unk_0c[0x10 - 0x0c];
    int32_t nSlots;               // +0x10 (0x004b0ee8)
    uint8_t unk_14[0x28 - 0x14];
    int32_t targetId;             // +0x28 (CMP 0x004b0ed9)
    int32_t resultIndex;          // +0x2c (CMP 0x004b0ed4, store 0x004b0f16, read 0x004b0f4c)
    CRITICAL_SECTION cs;          // +0x30 (LEA EAX,[EDI+0x30]; CALL IAT [0x0060058c]/[0x00600618])
};
static_assert(offsetof(NetSyncPlayerTable, pSlots) == 0x08, "nt 8");
static_assert(offsetof(NetSyncPlayerTable, nSlots) == 0x10, "nt 10");
static_assert(offsetof(NetSyncPlayerTable, targetId) == 0x28, "nt 28");
static_assert(offsetof(NetSyncPlayerTable, resultIndex) == 0x2c, "nt 2c");
static_assert(offsetof(NetSyncPlayerTable, cs) == 0x30, "nt 30");

// ---- 0x004b0990 ----
void __attribute__((thiscall)) CCameraController_ExitBuildModeIfMapViewActive(CCameraController *self)
{
    if (g_MapViewActive_5b7158 == 0) {   // 0x004b0990 MOV EAX,[0x5b7158] / TEST / JZ
        return;
    }
    if (self->mode38 == 0) {             // 0x004b0999 MOV EAX,[ECX+0x38] / TEST / JZ
        return;
    }
    if (g_bMultiplayerMode_5b8868 != 0) { // 0x004b09a0 MOV DL,[0x5b8868] / TEST / JNZ
        return;
    }
    self->field3c = self->mode38;        // 0x004b09aa MOV dword ptr [ECX+0x3c],EAX
    self->mode38 = 0;                    // 0x004b09b3 MOV dword ptr [ECX+0x38],0
    if (self->field40 == 2) {            // 0x004b09ad/0x004b09b0 read+cmp [ECX+0x40] (the
                                         // cmp precedes the +0x38 clear in asm; +0x38 does
                                         // not alias +0x40, so order is not observable)
        self->field40 = 1;               // 0x004b09bc MOV dword ptr [ECX+0x40],1
    }
}
RE_REPLACE_SIG(0x004b0990, CCameraController_ExitBuildModeIfMapViewActive, "scriptvm", "a158715b00");

// ---- 0x004b0b70 ----
// zero n dwords (n <= 0 does nothing); original inlines the same loop
// (e.g. 0x004b0d0b..0x004b0d1e: MOV [p + i*4 - 4],0 while i < n).
static void CScriptVM_ZeroDwords(int32_t *p, int32_t n)
{
    int32_t i;
    for (i = 0; i < n; ++i) {
        p[i] = 0;
    }
}

// copy a C string INCLUDING its NUL: strlen+1 bytes (SCASB + NOT + MOVSD/MOVSB,
// e.g. 0x004b0e09..0x004b0e44).
static void CScriptVM_CopyCString(char *dst, const char *src)
{
    memcpy(dst, src, strlen(src) + 1);
}

CScriptVM *__attribute__((thiscall)) CScriptVM_ctor(CScriptVM *self, CFortress *pOwner)
{
    int32_t i;

    self->pOwnerFortress = pOwner;       // 0x004b0b7e MOV [EBP+0xf4],EAX (raw stack arg)

    if (pOwner == NULL) {                // 0x004b0b7b CMP EAX,EBX / JNZ 0x004b0c01
        self->nRegsB = 0x10;             // 0x004b0b8b [EBP+0xd0]
        self->nRegsC = 0x10;             // 0x004b0b91 [EBP+0xd8]
        self->nRegsD = 0x10;             // 0x004b0b97 [EBP+0xe0]
        self->nRegsE = 4;                // 0x004b0b9d [EBP+0xe8]
        self->nRegsF = 8;                // 0x004b0ba7 [EBP+0xf0]
        self->nRegsA = 0x40;             // 0x004b0bb1 [EBP+0xb8]
        // globals.h types these script-block slots as void*/int32_t (dword contents);
        // the VM fields are int32_t slots: store the pointer value through uintptr_t.
        self->unk_a0 = (int32_t)(uintptr_t)g_5bdeb8;   // 0x004b0bbb/0x004b0bc0
        self->unk_a4 = g_5bdea0;         // 0x004b0bc6/0x004b0bcc
        self->unk_a8 = (int32_t)(uintptr_t)g_5bded4;   // 0x004b0bd2/0x004b0bd8
        self->unk_ac = (int32_t)(uintptr_t)g_5bdebc;   // 0x004b0bde/0x004b0be3
        self->pCodeBase = (uint8_t *)(uintptr_t)g_5bded8; // 0x004b0be9/0x004b0bef
        self->bGlobalVM = 1;             // 0x004b0bf5 [EBP+0xbc]=1
    } else {
        self->nRegsB = 4;                // 0x004b0c0b
        self->nRegsC = 4;                // 0x004b0c11
        self->nRegsD = 4;                // 0x004b0c17
        self->nRegsE = 4;                // 0x004b0c23
        self->nRegsF = 4;                // 0x004b0c29
        self->nRegsA = 0x10;             // 0x004b0c1d
        self->unk_a0 = (int32_t)(uintptr_t)g_5bde8c;   // 0x004b0c2f/0x004b0c35
        self->unk_a4 = g_5bdeb4;         // 0x004b0c3b/0x004b0c40
        self->unk_a8 = (int32_t)(uintptr_t)g_5bdea4;   // 0x004b0c46/0x004b0c4c
        self->unk_ac = (int32_t)(uintptr_t)g_5bdec4;   // 0x004b0c52/0x004b0c58
        self->pCodeBase = (uint8_t *)(uintptr_t)g_5bdec8; // 0x004b0c5e/0x004b0c63
        self->bGlobalVM = 0;             // 0x004b0c69 [EBP+0xbc]=0
    }

    // six register arrays, allocated in the order b4, cc, d4, dc, e4, ec
    // (sizes re-read from the count fields and <<2; 0x004b0c6f..0x004b0d02)
    self->pRegsA = (int32_t *)Mem_Alloc((size_t)((uint32_t)self->nRegsA << 2)); // 0x004b0c8b
    self->pRegsB = (int32_t *)Mem_Alloc((size_t)((uint32_t)self->nRegsB << 2)); // 0x004b0c96
    self->pRegsC = (int32_t *)Mem_Alloc((size_t)((uint32_t)self->nRegsC << 2)); // 0x004b0cbb
    self->pRegsD = (int32_t *)Mem_Alloc((size_t)((uint32_t)self->nRegsD << 2)); // 0x004b0cd3
    self->pRegsE = (int32_t *)Mem_Alloc((size_t)((uint32_t)self->nRegsE << 2)); // 0x004b0cde
    self->pRegsF = (int32_t *)Mem_Alloc((size_t)((uint32_t)self->nRegsF << 2)); // 0x004b0cfc
    CScriptVM_ZeroDwords(self->pRegsA, self->nRegsA);  // 0x004b0d05..0x004b0d1e
    CScriptVM_ZeroDwords(self->pRegsB, self->nRegsB);  // 0x004b0d20..0x004b0d3f
    CScriptVM_ZeroDwords(self->pRegsC, self->nRegsC);  // 0x004b0d41..0x004b0d60
    CScriptVM_ZeroDwords(self->pRegsD, self->nRegsD);  // 0x004b0d62..0x004b0d81
    CScriptVM_ZeroDwords(self->pRegsE, self->nRegsE);  // 0x004b0d83..0x004b0da2
    CScriptVM_ZeroDwords(self->pRegsF, self->nRegsF);  // 0x004b0da4..0x004b0dc3

    self->consoleWriteIdx = 0;                     // 0x004b0dc5
    for (i = 0; i < 16; ++i) {             // count = ESI (0x10 in BOTH branches,
                                           // 0x004b0b86/0x004b0c06; loop 0x004b0dd3)
        self->consoleLines[i][0] = 0;
    }
    for (i = 0; i < 4; ++i) {              // 0x004b0de5..0x004b0e02
        self->bButtonFlags[i] = 0;         // 0x004b0dec MOV byte [ESI+EBP+0x1131],0
        CRT_sprintf(self->szButtonLabel[i], kStrButtonFmt_566218, i); // 0x004b0dec CALL
    }

    self->bFlag1130 = 0;                   // 0x004b0e0e
    self->bFlag1135 = 0;                   // 0x004b0e14
    self->bUnk_c8 = 0;                     // 0x004b0e1a
    CScriptVM_CopyCString(self->szObjective1, kStrObjective1_56620c); // 0x004b0e04..
    CScriptVM_CopyCString(self->szObjective2, kStrObjective2_566200); // 0x004b0e46..
    CScriptVM_CopyCString(self->szObjective3, kStrObjective3_5661f4); // 0x004b0e6e..

    self->bResetEntryPoint = 1;            // 0x004b0e97 MOV [EBP],1
    self->nEntryIndex = 0;                 // 0x004b0e9e
    self->pIp = self->pCodeBase;           // 0x004b0e91 load, 0x004b0ea1 store +0x18
    self->uWaitUntilTick = 0;              // 0x004b0ea4
    self->unk_14 = 5;                      // 0x004b0ea7
    self->pStackPtr = self->abStack;       // 0x004b0e82 LEA +0x1c, 0x004b0eae store +0x9c

    // player slot: find the net slot whose id == targetId, cache its index, mask the
    // three session globals, then look up the player number (0x004b0eb4..0x004b0fae)
    if (g_GameStats_5bc4a8 != NULL) {      // 0x004b0eb4 MOV EAX,[0x5bc4a8] / JZ 0x004b0fb0
        void *pNet = g_NetSession_574644;  // 0x004b0ec1 / JZ 0x004b0f82
        if (pNet != NULL) {
            uint8_t *pBlock = *(uint8_t **)pNet;              // 0x004b0ecf MOV EDI,[ECX]
            NetSyncPlayerTable *t = (NetSyncPlayerTable *)(pBlock + 4); // 0x004b0ed1 ADD 4
            if (t->resultIndex < 0 && t->targetId != 0) {     // 0x004b0ed4 JGE, 0x004b0ed9 JZ
                int32_t j = 0;
                EnterCriticalSection(&t->cs);                 // 0x004b0ee2 IAT [0x0060058c]
                int32_t n = t->nSlots;     // 0x004b0ee8 [EDI+0x10]
                if (n > 0) {                                  // 0x004b0eed JLE 0x004b0f07
                    int32_t id = t->targetId;                 // 0x004b0ef1 [EDI+0x28]
                    NetSyncPlayerSlot *slots = t->pSlots;     // 0x004b0ef4 [EDI+0x8]
                    for (j = 0; j < n; ++j) {                 // 0x004b0ef7..0x004b0f05
                        if (id == slots[j].id) {              // CMP EDX,[EAX]
                            break;                          // JZ 0x004b1007 (leave, keep j)
                        }
                    }
                }
                if (j >= n) {
                    j = -1;                                 // 0x004b0f11 OR ESI,-1 (both
                                                          // non-found paths)
                }
                LeaveCriticalSection(&t->cs);                 // 0x004b0f0b/0x004b100b [0x00600618]
                t->resultIndex = j;                           // 0x004b0f16 MOV [EDI+0x2c],ESI
                if (j >= 0) {                                 // 0x004b0f14 JGE.. store first
                    uint32_t mask = g_PeerSlotClearMask_5423b8[j];    // 0x004b0f1b
                    g_5745b4 &= mask;                         // 0x004b0f22..0x004b0f3a
                    g_5745b8 &= mask;                         // 0x004b0f28..0x004b0f40
                    g_5745bc &= mask;                         // 0x004b0f2e..0x004b0f46
                }
            }
            // 0x004b0f4c MOV EDI,[EDI+0x2c] (resultIndex, also on the skip path),
            // 0x004b0f4f reload ECX=[0x574644]
            ((CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8)->nPlayerNumber =
                (int8_t)CNetWorldSync_GetPlayerNumberBySlot(g_NetSession_574644,
                                                            t->resultIndex); // 0x004b0f61 MOV byte
            NullSub_DebugLogStub(kStrSetPlayerPin_5661d0, t->resultIndex,
                                 (int32_t)((CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8)
                                     ->nPlayerNumber);        // 0x004b0f6a MOVSX, 0x004b0f75
        }
        if (g_GameStats_5bc4a8 != NULL) {  // 0x004b0f7a re-read / 0x004b0f82 JZ 0x004b0fb0
            self->nPlayerNumber = (int32_t)
                ((CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8)->nPlayerNumber; // MOVSX +0xc0
            self->unk_c4 = (int32_t)(int8_t)          // (int8_t): 004b0fa3 MOVSX, pPlayerTable is uint8_t*
                ((CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8)->pPlayerTable[
                    (int32_t)((CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8)->nPlayerNumber
                    * 0xb4 + 0x55];        // 0x004b0f9a-0x004b0fa3 (x5,x9 then *4+0x55, MOVSX)
        } else {
            self->nPlayerNumber = 0;       // 0x004b0fb0
            self->unk_c4 = 0;              // 0x004b0fb6
        }
    } else {
        self->nPlayerNumber = 0;           // 0x004b0fb0
        self->unk_c4 = 0;                  // 0x004b0fb6
    }

    self->pFortressReg2 = NULL;            // 0x004b0fbd
    self->pCurFortress = NULL;             // 0x004b0fc3
    self->unk_104 = 0;                     // 0x004b0fc9
    self->pCurEditorObj = NULL;            // 0x004b0fcf
    self->unk_10c = 0;                     // 0x004b0fd5
    self->pCurComponent = NULL;            // 0x004b0fdb
    self->unk_114 = 0;                     // 0x004b0fe1
    self->unk_110 = 0;                     // 0x004b0fe7
    self->unk_118 = 0;                     // 0x004b0fed
    self->unk_127c = 0;                    // 0x004b0ff3
    self->unk_1280 = 0;                    // 0x004b0ff9
    return self;                           // 0x004b0fff MOV EAX,EBP; RET 0x4 0x004b1004
}
RE_REPLACE_SIG(0x004b0b70, CScriptVM_ctor, "scriptvm", "8b44240453");

// ---- 0x004b1020 ----
void __attribute__((thiscall)) CScriptVM_dtor(CScriptVM *self)
{
    Mem_Free(self->pRegsA);             // 0x004b1023/0x004b102a
    Mem_Free(self->pRegsB);             // 0x004b102f/0x004b1039
    Mem_Free(self->pRegsC);             // 0x004b103e/0x004b1048
    Mem_Free(self->pRegsD);             // 0x004b104d/0x004b1057
    Mem_Free(self->pRegsE);             // 0x004b105c/0x004b1066
    Mem_Free(self->pRegsF);             // 0x004b106b/0x004b1075
    // pointers NOT nulled (0x004b107a only ADD ESP/POP ESI/RET)
}
RE_REPLACE_SIG(0x004b1020, CScriptVM_dtor, "scriptvm", "568bf18b86");

// ---- 0x004b1080 ----
void __attribute__((thiscall)) CScriptVM_SetEntryPoint(CScriptVM *self, int32_t entryIndex)
{
    self->uWaitUntilTick = 0;             // 0x004b1084 MOV dword [ECX+0x8],0
    self->bResetEntryPoint = 1;           // 0x004b108b MOV dword [ECX],1
    self->nEntryIndex = entryIndex;       // 0x004b1091 MOV [ECX+0x4],EAX (arg 0x004b1080)
}
RE_REPLACE_SIG(0x004b1080, CScriptVM_SetEntryPoint, "scriptvm", "8b442404c7");

// ---- 0x004b3db0 ----
int __attribute__((fastcall)) ScriptVM_WildcardStringMatch(const char *s1, const char *s2)
{
    int32_t len1;
    int32_t len2;
    int32_t n;
    int32_t i;

    if (s1 == NULL) {                      // 0x004b3db6 TEST ESI,ESI / JZ 0x004b3e58
        return (s2 == NULL) ? 1 : 0;       // 0x004b3e5a TEST EDX,EDX / SETZ AL
    }
    if (s2 == NULL) {                      // 0x004b3dbf TEST EDX,EDX / JZ 0x004b3e50
        return 0;
    }
    len1 = (int32_t)strlen(s1);            // 0x004b3dce SCASB / NOT / DEC -> EBP
    len2 = (int32_t)strlen(s2);            // 0x004b3dda SCASB / NOT / DEC -> ECX
    n = (len1 > len2) ? len1 : len2;       // 0x004b3de3 CMP / JG / else store ECX

    for (i = 0; i < n; ++i) {              // 0x004b3df1 TEST EDI,EDI / JLE 0x004b3e45
        if (i < len1) {                    // 0x004b3df9 CMP EAX,EBP / JGE 0x004b3e13
            char c = s1[i];                // 0x004b3e00 MOV BL,[ESI+EDI] (s1 via s2+i delta)
            if (c == '*') {                // 0x004b3e03 CMP BL,0x2a / JZ 0x004b3e45
                return 1;                  // BUG kept: '*' anywhere in s1 = match
            }
            if (c == '?') {                // 0x004b3e08 CMP BL,0x3f / JNZ 0x004b3e13
                if (i >= len2) {           // 0x004b3e0d CMP EAX,ECX / JGE 0x004b3e50
                    return 0;
                }
                continue;
            }
        }
        if (i < len2) {                    // 0x004b3e13 CMP EAX,ECX / JGE 0x004b3e2a
            char c = s2[i];                // 0x004b3e17 MOV BL,[EAX+EDX]
            if (c == '*') {                // 0x004b3e1a CMP BL,0x2a / JZ 0x004b3e45
                return 1;                  // BUG kept: '*' anywhere in s2 = match
            }
            if (c == '?') {                // 0x004b3e1f CMP BL,0x3f / JNZ 0x004b3e2a
                if (i >= len1) {           // 0x004b3e24 CMP EAX,EBP / JGE 0x004b3e50
                    return 0;
                }
                continue;
            }
        }
        if (i >= len1 || i >= len2) {      // 0x004b3e2a / 0x004b3e2e both JGE 0x004b3e50
            return 0;
        }
        if (s1[i] != s2[i]) {              // 0x004b3e35/0x004b3e38 CMP BL,[ESI] / JNZ
            return 0;
        }
    }
    return 1;                              // 0x004b3e45 MOV EAX,1
}
RE_REPLACE_SIG(0x004b3db0, ScriptVM_WildcardStringMatch, "scriptvm", "515355568b");

// ---- callees of the register setters (session 150; RET n from the CALL sites below,
// which push n/4 args and do no ADD ESP) ----
#define CCameraController_SetTargetFortress \
        RE_FUNC(void (__attribute__((thiscall)) *)(CCameraController *, CFortress *, int32_t), \
                0x004adfe0) /* RET 8 (camera.cpp:165, 0x004ae00d c20800); CALL 0x004b4005 */
#define CCameraController_ResetStateForFortress \
        RE_FUNC(void (__attribute__((thiscall)) *)(CCameraController *), 0x004ade70) \
                              /* RET 0 (camera.cpp:69); CALL 0x004b4019 (ECX reloaded) */
#define UiTree_DeselectTree \
        RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x00481220) \
                              /* RET 4; ECX=[0x005b70dc] 0x004b4027, PUSH 1, CALL 0x004b402f;
                                 canonical macro (menu.cpp:342, camera.cpp:163) */
#define UiTree_DestroyWorldAndBuildTrees RE_FUNC(void (__cdecl *)(void), 0x00489c10)
                              /* RET 0; CALL 0x004b4038 (camera.cpp:181-185) */
#define CEditorPlacedObject_FindObjectLinkingToThis \
        RE_FUNC(CEditorPlacedObject *(__attribute__((thiscall)) *)(CEditorPlacedObject *), \
                0x0044fd70)   /* RET 0 (CALL 0x004b41bf, no stack adjust; result CMP EAX,0
                                 0x004b41c4); name from component.h:27/527, +0x158 walk */

// ---- 0x004b3e70: __thiscall CScriptVM::SetFortressRegister(uint32_t regByte,
// uint32_t value), RET 8 every path (c20800). Asm 0x004b3e70..0x004b403e re-read this
// session; the register index is the low byte of arg1 (CMP AL sites), index math ANDs
// 0xff. Jump table for 0x13..0x18 at [EAX*4+0x004b4044] (JMP 0x004b3f33). ----
void __attribute__((thiscall)) CScriptVM_SetFortressRegister(CScriptVM *self, uint32_t regArg, uint32_t value)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b3e77
        self->pOwnerFortress = (CFortress *)(uintptr_t)value;  // 0x004b3e7f [ECX+0xf4]
        return;
    }
    if (reg == 1) {                                        // 0x004b3e89
        self->pCurFortress = (CFortress *)(uintptr_t)value;    // 0x004b3e91 [ECX+0xfc]
        return;
    }
    if (reg == 2) {                                        // 0x004b3e9b
        self->pFortressReg2 = (CFortress *)(uintptr_t)value;   // 0x004b3ea3 [ECX+0xf8]
        if (self->bGlobalVM == 0) {                        // JNZ exit 0x004b3eb1
            // NO null test on pOwnerFortress (loads 0x004b3eb7/0x004b3ec3; fault parity)
            self->pOwnerFortress->scriptDirty1b60 = 0;     // 0x004b3ebd [EDX+0x1b60]
            self->pOwnerFortress->scriptDirty1b64 = 0;     // 0x004b3ec9 [EAX+0x1b64]
        }
        return;
    }
    if (reg < 0x13) {                                      // JNC 0x004b3efe at 0x004b3ed3
        int32_t idx = (int32_t)(reg - 3);                  // AND 0xff 0x004b3edd, ADD -3 e2
        if (idx < self->nRegsB) {                          // CMP signed; JGE exit 0x004b3ee7
            self->pRegsB[idx] = (int32_t)value;            // 0x004b3ef7 [[ECX+0xcc]+idx*4]
        }
        return;
    }
    if (reg < 0x19) {                                      // JNC 0x004b3fb1 at 0x004b3efe
        CFortress *fort = self->pCurFortress;              // 0x004b3f06 [ECX+0xfc]
        if (fort == NULL) {                                // 0x004b3f0c
            return;
        }
        CFortressRegBlock *rb =
            (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34;  // 0x004b3f14 [EDX+0x1b34]
        if (rb == NULL) {                                  // 0x004b3f1a
            return;
        }
        if ((uint32_t)(reg - 0x13) > 5) {                  // 0x004b3f22..2d (ADD/CMP/JA)
            return;
        }
        switch (reg) {                                     // 0x004b3f33 JMP table
        case 0x13: rb->fieldFC  = value; return;           // 0x004b3f3e [EDX+0xfc]
        case 0x14: rb->arrCC[0] = value; return;           // 0x004b3f52 [[EDX+0xcc]]
        case 0x15: rb->arrCC[1] = value; return;           // 0x004b3f62 +4
        case 0x16: rb->arrCC[2] = value; return;           // 0x004b3f73 +8
        case 0x17: rb->arrCC[3] = value; return;           // 0x004b3f84 +0xc
        case 0x18:                                         // 0x004b3f8b
            rb->fieldF8 = value;                           // [EDX+0xf8] 0x004b3f8f
            self->pCurFortress->scriptDirty1b60 = 0;       // reload 0x004b3f95, 0x004b3f9b
            self->pCurFortress->scriptDirty1b64 = 0;       // reload 0x004b3fa1, 0x004b3fa7
            return;
        default:
            return;                                        // unreachable past the JA guard
        }
    }
    if (reg < 0x1b) {                                      // JNC 0x004b3fe8 at 0x004b3fb1
        CFortressComponent *comp = self->pCurComponent;    // 0x004b3fb5 [ECX+0x108]
        if (comp == NULL) {                                // 0x004b3fbb
            return;
        }
        if (reg == 0x19) {                                 // SUB 0x19 + JZ 0x004b3fda
            comp->fortress = (CFortress *)(uintptr_t)value;        // 0x004b3fde [ECX+0x3f0]
        } else {                                           // DEC/JNZ exit = reg 0x1a
            comp->ownerFortress = (CFortress *)(uintptr_t)value;   // 0x004b3fd0 [ECX+0x3f4]
        }
        return;
    }
    if (reg < 0x1c) {                                      // JNC exit at 0x004b3fe8/ea
        CCameraController *cam =
            (CCameraController *)(uintptr_t)g_pCameraController_5bde80; // 0x004b3fec
        if (cam == NULL) {                                 // 0x004b3ff2
            return;
        }
        if (reg != 0x1b) {                                 // redundant re-test 0x004b3ff6
            return;
        }
        if (value != 0) {                                  // 0x004b3ffe
            CCameraController_SetTargetFortress(cam, (CFortress *)(uintptr_t)value, 1);
                                                           // PUSH 1/PUSH EAX/CALL 0x004b4002-05
            return;
        }
        cam->targetFortress = cam->homeFortress;           // 0x004b400e/11 [ECX]=[ECX+4]
        cam = (CCameraController *)(uintptr_t)g_pCameraController_5bde80; // reload 0x004b4013
        CCameraController_ResetStateForFortress(cam);      // CALL 0x004b4019 (RET 0)
        cam = (CCameraController *)(uintptr_t)g_pCameraController_5bde80; // 0x004b401e,
                                                           // NO null test before CMP [EAX]
        if (cam->targetFortress != NULL) {                 // 0x004b4023
            UiTree_DeselectTree(g_pUIWindowRoot1, 1);      // ECX 0x004b4027, CALL 0x004b402f
        } else {
            UiTree_DestroyWorldAndBuildTrees();            // CALL 0x004b4038
        }
    }
}
RE_REPLACE_SIG(0x004b3e70, CScriptVM_SetFortressRegister, "scriptvm", "8b44240453");

// ---- 0x004b4060: __thiscall CScriptVM::SetWorldObjectRegister(uint32_t regByte,
// uint32_t value), RET 8 every path; asm 0x004b4060..0x004b41e3 re-read this session.
// PUSH EBX + PUSH ESI, so value = [ESP+0x10] at every site. Jump table for 0x12..0x18
// at [EAX*4+0x004b41e8] (JMP 0x004b4115). No camera path: regs >= 0x1b fall out at
// 0x004b41bd. ----
void __attribute__((thiscall)) CScriptVM_SetWorldObjectRegister(CScriptVM *self, uint32_t regArg, uint32_t value)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b4068
        self->pCurEditorObj =
            (CEditorPlacedObject *)(uintptr_t)value;       // 0x004b4070 [ECX+0x100]
        return;
    }
    if (reg == 1) {                                        // 0x004b407b
        self->unk_104 = value;                             // 0x004b408b [ECX+0x104], the
                                                           // store precedes the bGlobalVM
                                                           // test JNZ 0x004b4091
        if (self->bGlobalVM == 0) {
            self->pOwnerFortress->scriptDirty1b60 = 0;     // 0x004b409d, NO null test
            self->pOwnerFortress->scriptDirty1b64 = 0;     // 0x004b40a9
        }
        return;
    }
    if (reg < 0x12) {                                      // JNC 0x004b40e0 at 0x004b40b4
        int32_t idx = (int32_t)(reg - 2);                  // AND 0xff 0x004b40be, ADD -2 c3
        if (idx < self->nRegsC) {                          // CMP signed, JGE 0x004b40c6/c8
            self->pRegsC[idx] = (int32_t)value;            // 0x004b40d8 [[ECX+0xd4]+idx*4]
        }
        return;
    }
    if (reg < 0x19) {                                      // JNC 0x004b41a8 at 0x004b40e0
        CFortress *fort = self->pCurFortress;              // 0x004b40e8 [ECX+0xfc]
        if (fort == NULL) {                                // 0x004b40ee
            return;
        }
        CFortressRegBlock *rb =
            (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34;  // 0x004b40f6 [ESI+0x1b34]
        if (rb == NULL) {                                  // 0x004b40fc
            return;
        }
        if ((uint32_t)(reg - 0x12) > 6) {                  // 0x004b4109..0f (JA exit)
            return;
        }
        switch (reg) {                                     // 0x004b4115 JMP table
        case 0x12: rb->field100 = value; return;           // 0x004b4120 [EDX+0x100]
        case 0x13: rb->arrD4[0] = value; return;           // 0x004b4135 [[EDX+0xd4]]
        case 0x14: rb->arrD4[1] = value; return;           // 0x004b4146 +4
        case 0x15: rb->arrD4[2] = value; return;           // 0x004b4158 +8
        case 0x16: rb->arrD4[3] = value; return;           // 0x004b416a +0xc
        case 0x17: fort->field1c00 = value; return;        // 0x004b4176 [ESI+0x1c00]
        case 0x18:                                         // 0x004b4181
            rb->field104 = value;                          // [EDX+0x104] 0x004b4185
            self->pCurFortress->scriptDirty1b60 = 0;       // reload 0x004b418b, store 91
            self->pCurFortress->scriptDirty1b64 = 0;       // reload 0x004b4197, store 9d
            return;
        default:
            return;                                        // unreachable past the JA guard
        }
    }
    // regs 0x1b..0xff exit at 0x004b41bd (SUB 0x19 then DEC/JNZ)
    CEditorPlacedObject *obj = self->pCurEditorObj;        // 0x004b41a8 [ECX+0x100]
    if (obj == NULL) {                                     // 0x004b41ae
        return;
    }
    if (reg == 0x19) {                                     // SUB 0x19, JZ 0x004b41d7
        obj->linkedObject =
            (CEditorPlacedObject *)(uintptr_t)value;       // 0x004b41db [ECX+0x158]
    } else if (reg == 0x1a) {                              // DEC EAX / JNZ exit 0x004b41bc
        CEditorPlacedObject *link =
            CEditorPlacedObject_FindObjectLinkingToThis(obj);  // thiscall CALL 0x004b41bf
        if (link != NULL) {                                // 0x004b41c4
            link->linkedObject =
                (CEditorPlacedObject *)(uintptr_t)value;   // 0x004b41cc [EAX+0x158]
        }
    }
}
RE_REPLACE_SIG(0x004b4060, CScriptVM_SetWorldObjectRegister, "scriptvm", "8b44240453");

#define Comp_RemoveFromTargetQueue \
        RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *, CFortressComponent *), \
                0x00445110)   /* RET 4 (component.cpp:192); CALL 0x004b436b/0x004b43f0 */
#define Comp_PushTargetQueueFront \
        RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *, CFortressComponent *), \
                0x00445160)   /* RET 4 (component.cpp:199); CALL 0x004b4373/0x004b43fc */

// ---- 0x004b4210: __thiscall CScriptVM::SetComponentRegister(uint32_t regByte,
// uint32_t value), RET 8 every path; asm 0x004b4210..0x004b4405 re-read this session.
// PUSH EBX/EBP/ESI/EDI, so value = [ESP+0x18] and EBP = self. Jump table for 0x12..0x17
// at [EAX*4+0x004b4408] (JMP 0x004b429b). The reg 0x12..0x17 cases load
// [fort+0x1b34] WITHOUT a NULL test (0x004b42a2/2b9/328/4328/4388) - fault parity kept.
// Regs 0x18..0x1a return at once (JA guard 0x004b4295, digest line 740). ----
void __attribute__((thiscall)) CScriptVM_SetComponentRegister(CScriptVM *self, uint32_t regArg, uint32_t value)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b4217
        self->pCurComponent =
            (CFortressComponent *)(uintptr_t)value;        // 0x004b4222 [EBP+0x108]
        return;
    }
    if (reg == 1) {                                        // 0x004b422f
        self->unk_10c = value;                             // 0x004b4237 [EBP+0x10c], NO
        return;                                            // bGlobalVM side effect here
    }
    if (reg < 0x12) {                                      // JNC 0x004b4272 at 0x004b4244
        int32_t idx = (int32_t)(reg - 2);                  // AND 0xff 0x004b424e, ADD -2 4253
        if (idx < self->nRegsD) {                          // CMP signed, JGE 0x004b4256/58
            self->pRegsD[idx] = (int32_t)value;            // 0x004b4268 [[EBP+0xdc]+idx*4]
        }
        return;
    }
    if (reg < 0x1b) {                                      // JNC 0x004b43d9 at 0x004b4272
        CFortress *fort = self->pCurFortress;              // 0x004b427a [EBP+0xfc]
        if (fort == NULL) {                                // 0x004b4282 (EDX = 0 here)
            return;
        }
        if ((uint32_t)(reg - 0x12) > 5) {                  // 0x004b428f..95
            return;
        }
        CFortressRegBlock *rb =
            (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34; // loaded per case, NO test
        switch (reg) {                                     // 0x004b429b JMP table
        case 0x12: rb->field108 = value; return;           // 0x004b42ac [[fort+1b34]+0x108]
        case 0x13: rb->arrDC[0] = value; return;           // 0x004b42c9 [[fort+1b34]+0xdc]
        case 0x14: rb->arrDC[1] = value; return;           // 0x004b42e2 +4
        case 0x15: rb->arrDC[2] = value; return;           // 0x004b42fc +8
        case 0x16: rb->arrDC[3] = value; return;           // 0x004b4316 +0xc
        case 0x17: {                                       // 0x004b4320
            int32_t i;
            if (value != 0) {                              // CMP EBX,EDX JZ 0x004b4388
                rb->field10C = value;                      // 0x004b4330 +0x10c
                int32_t count =
                    self->pCurFortress->componentCount;    // reload 0x004b4336..3c; the
                                                           // count is cached into the arg
                                                           // slot at 0x004b4344
                if (count <= 0) {                          // CMP/JLE exit 0x004b4342/48
                    return;
                }
                for (i = 0; i < count; ++i) {              // re-read cache 0x004b4378,
                                                           // INC/CMP/JL 0x004b437c..7f
                    CFortress *f = self->pCurFortress;     // reload EVERY iteration 434e
                    CFortressComponent *comp =
                        (i < f->componentCount) ? f->components3d90[i]
                                                : NULL;    // 0x004b4354..66 (out of range
                                                           // -> XOR EDI,EDI, CALL anyway)
                    Comp_RemoveFromTargetQueue(comp,
                        (CFortressComponent *)(uintptr_t)value);  // 0x004b436b (ECX=comp)
                    Comp_PushTargetQueueFront(comp,
                        (CFortressComponent *)(uintptr_t)value);  // 0x004b4373
                }
            } else {
                rb->field10C = 0;                          // 0x004b438e (EDX = 0)
                int32_t count =
                    self->pCurFortress->componentCount;    // 0x004b4394..9a
                if (count <= 0) {                          // CMP/JLE exit 0x004b43a0/a2
                    return;
                }
                for (i = 0; i < count; ++i) {              // INC/CMP/JL 0x004b43c6..d0
                    CFortress *f = self->pCurFortress;     // reload 0x004b43a4
                    CFortressComponent *comp =
                        (i < f->componentCount) ? f->components3d90[i]
                                                : NULL;    // 0x004b43aa..bc
                    // zero the 8-slot target queue: LEA EDI,[comp+0x160] 0x004b43be,
                    // MOV ECX,8 + REP STOSD 0x004b43c7/ce (NULL comp faults at 0x160,
                    // same as the original)
                    memset((uint8_t *)comp + 0x160, 0, 8 * sizeof(CFortressComponent *));
                }
            }
            return;
        }
        default:
            return;                                        // unreachable past the JA guard
        }
    }
    if (reg == 0x1b) {                                     // 0x004b43d9 loads +0x108 first;
                                                           // CMP AL,0x1b JNZ exit 0x004b43e3
        CFortressComponent *comp = self->pCurComponent;    // 0x004b43d9 [EBP+0x108]
        if (comp == NULL) {                                // 0x004b43df
            return;
        }
        if (value == 0) {                                  // TEST ESI,ESI 0x004b43eb
            return;
        }
        Comp_RemoveFromTargetQueue(comp,
            (CFortressComponent *)(uintptr_t)value);       // PUSH+CALL 0x004b43ef/f0
        comp = self->pCurComponent;                        // reload 0x004b43f5
        Comp_PushTargetQueueFront(comp,
            (CFortressComponent *)(uintptr_t)value);       // PUSH ESI (same cached value)
                                                           // +CALL 0x004b43fb/fc
    }
}
RE_REPLACE_SIG(0x004b4210, CScriptVM_SetComponentRegister, "scriptvm", "8b44240453");

// ---- 0x004b4420: __thiscall CScriptVM::SetProjectileRegister(uint32_t regByte,
// uint32_t value), RET 8 every path; asm 0x004b4420..0x004b455a re-read this session.
// PUSH EBX only, so value = [ESP+0xc]. Jump table for 0x06..0x0b at
// [EAX*4+0x004b4560] (JMP 0x004b44bb); regblock loaded WITHOUT a NULL test (0x004b44c2). ----
void __attribute__((thiscall)) CScriptVM_SetProjectileRegister(CScriptVM *self, uint32_t regArg, uint32_t value)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b4427
        self->unk_110 = value;                             // 0x004b442f [ECX+0x110]
        return;
    }
    if (reg == 1) {                                        // 0x004b4439
        self->unk_114 = value;                             // 0x004b4449 [ECX+0x114], the
                                                           // store precedes the bGlobalVM
                                                           // test JNZ 0x004b444f
        if (self->bGlobalVM == 0) {
            self->pOwnerFortress->scriptDirty1b60 = 0;     // 0x004b445b, NO null test
            self->pOwnerFortress->scriptDirty1b64 = 0;     // 0x004b4467
        }
        return;
    }
    if (reg < 6) {                                         // JNC 0x004b449c at 0x004b4471
        int32_t idx = (int32_t)(reg - 2);                  // AND 0xff 0x004b447b, ADD -2 80
        if (idx < self->nRegsE) {                          // CMP signed, JGE 0x004b4483/85
            self->pRegsE[idx] = (int32_t)value;            // 0x004b4495 [[ECX+0xe4]+idx*4]
        }
        return;
    }
    {
        CFortress *fort = self->pCurFortress;              // 0x004b449c [ECX+0xfc]
        if (fort == NULL) {                                // 0x004b44a2
            return;
        }
        if ((uint32_t)(reg - 0x06) > 5) {                  // 0x004b44af..b5 (JA exit)
            return;
        }
        CFortressRegBlock *rb =
            (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34; // 0x004b44c2, NO test
        switch (reg) {                                     // 0x004b44bb JMP table
        case 0x06: rb->field110 = value; return;           // 0x004b44cc [[fort+1b34]+0x110]
        case 0x07: rb->arrE4[0] = value; return;           // 0x004b44e6 [[fort+1b34]+0xe4]
        case 0x08: rb->arrE4[1] = value; return;           // 0x004b44fc +4
        case 0x09: rb->arrE4[2] = value; return;           // 0x004b4513 +8
        case 0x0a: rb->arrE4[3] = value; return;           // 0x004b452a +0xc
        case 0x0b:                                         // 0x004b4531
            rb->field114 = value;                          // 0x004b453b +0x114
            self->pCurFortress->scriptDirty1b60 = 0;       // reload 0x004b4541, store 47
            self->pCurFortress->scriptDirty1b64 = 0;       // reload 0x004b454d, store 53
            return;                                        // falls into POP/RET 0x004b4559
        default:
            return;                                        // unreachable past the JA guard
        }
    }
}
RE_REPLACE_SIG(0x004b4420, CScriptVM_SetProjectileRegister, "scriptvm", "8b44240453");

// ===================================================================================
// 0x004b10a0 CScriptVM_ExecuteSlice - the bytecode interpreter (session 151).
// Size 10729: 0x004b10a0 .. 0x004b3a88 RET (no pop), so __thiscall(self), RET 0.
// Body re-read from decomp/strat_all.asm lines 227769..231200 THIS session; each case
// carries the address it came from. The reply's opcode list was checked against the
// switch jump table 0x004b3a8c (helpers printed caseD_0 .. caseD_96, all 151, in order)
// and every operand offset/callee against the instruction stream (scratch/helper.py
// map / ops / calls). One correction to M053b_reply.txt: opcode 0x04 branches on
// g_bMultiplayerMode_5b8868 (0x004b11e3 MOV CL,[0x005b8868]), not a "map suppress" flag.
// ===================================================================================

// ---- globals (values confirmed by Ghidra read_memory this session) ----

// The script print opcodes sprintf into the same buffer globals.h calls
// g_MissionFileNameBuf_5bbd60 (0x004b141f/0x004b144d/0x004b14e0...).
#define kScriptFmtBuf_5bbd60 g_MissionFileNameBuf_5bbd60
// SetStringRegister (0x004b4580) globals, session 152 asm:
                                                         // +0x11d4 (0x004b4861) and +0x12d4
#define g_pUnk5bbe64u   ((uint8_t *)g_pScreen5bbe64)     // globals.h typed view; byte+1 gate,
                                                         // byte+2 set (0x004b4893/a1)
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)  // // caller pops:
    // ADD ESP,0xc at 0x004b465c/0x004b4916 (cursor.h:213 same thunk)

// ---- not-yet-rebuilt callees; RET n read from the callee's own RET instruction ----
// All five register getters 0x004b49e0 / 0x004b4b50 / 0x004b4cc0 / 0x004b4e80 /
// 0x004b4f70 rebuilt in I40 (M054_reply chunk 1): the macros are gone, the ExecuteSlice
// sites above call the C++ functions directly (their RE_REPLACE_SIGs keep the original
// VAs usable for the still-original callers 0x004b1b6e..).
// (When another macro below is later rebuilt into this file: drop the macro, call the
// C++ function. Done for CScriptVM_SetStringRegister 0x004b4580 in session 152: the
// opcode 0x2e / 0x2f / 0x34 / 0x94 sites now call it directly.)
// CScriptVM_SetPropertyFloat 0x004b51b0 REBUILT below (I40 chunk 2, session 157): the
// macro is gone; the ExecuteSlice sites call the C++ function (the RE_REPLACE_SIG keeps
// the VA live for the still-original caller 0x004b9f46.. in 0x004b9f10).
// CScriptVM_GetPropertyFloat 0x004b7920 REBUILT below (I40 chunk 3, session 158): the
// macro is gone; the 54 ExecuteSlice sites call the C++ function directly (its
// RE_REPLACE_SIG keeps the VA live for the still-original callers in 0x004b9xxx).
// long double return kept: the original leaves the x87 result in ST(0) and callers
// compare it against float memory operands with no intermediate store (0x004b18b6
// CALL; 0x004b18d7 FCOMP [ESP+0x10]).
// CScriptVM_GetFortressToFortressDistance 0x004b9b00 REBUILT at the end of this file
// (I41 chunk 1, session 161): the ExecuteSlice site 0x004b2c4a and the GetPropertyFloat
// site 0x004b7d87 now call the C++ function directly (RE_REPLACE_SIG keeps the VA live
// for any other original caller). mode = ip[1] (read as a BYTE), then the ip[4] and
// ip[5] fortress getters (0x004b2c40-4a).
long double __attribute__((thiscall)) CScriptVM_GetFortressToFortressDistance(
    CScriptVM *self, uint32_t mode, CFortress *pFort1, CFortress *pFort2);
// CScriptVM_GetObjectToFortressDistance 0x004b9c50 REBUILT at the end of this file
// (I41 chunk 1, session 161): the ExecuteSlice site 0x004b2ca0 (obj from ip[4], fort
// from ip[5]) calls the C++ function directly.
long double __attribute__((thiscall)) CScriptVM_GetObjectToFortressDistance(
    CScriptVM *self, uint32_t mode, CEditorPlacedObject *pObj, CFortress *pFort);
// CScriptVM_GetFortressToObjectDistance 0x004b9d40 REBUILT at the end of this file
// (I41 chunk 1, session 161): ExecuteSlice site 0x004b2c75 and GetPropertyFloat site
// 0x004b7e64 call the C++ function directly.
long double __attribute__((thiscall)) CScriptVM_GetFortressToObjectDistance(
    CScriptVM *self, uint32_t mode, CFortress *pFort, CEditorPlacedObject *pObj);
// CScriptVM_GetObjectToObjectDistance 0x004b9e30 REBUILT at the end of this file
// (I41 chunk 1, session 161): the ExecuteSlice site 0x004b2ccb calls the C++ function
// directly.
long double __attribute__((thiscall)) CScriptVM_GetObjectToObjectDistance(
    CScriptVM *self, uint32_t mode, CEditorPlacedObject *pObj1, CEditorPlacedObject *pObj2);
// CScriptVM_ApplyCompoundAssignment 0x004b9f10 REBUILT at the end of this file
// (I41 chunk 1, session 161): the four ExecuteSlice sites 0x004b1e3f/e63/e7e/ea5
// (push order value, ip[1] op, ip[2] propId - 0x004b1e3d-3f) call the C++ function
// directly.
void __attribute__((thiscall)) CScriptVM_ApplyCompoundAssignment(
    CScriptVM *self, uint32_t propId, uint32_t op, float val);
// CScriptVM_PrintMessageToLog 0x004b9ff0 REBUILT at the end of this file (I41 chunk 1,
// session 161): the ten ExecuteSlice sites 0x004b1435..0x004b1698 and the two
// CNetChatManager_FormatAndDisplayChat (0x00403f70) sites 0x00403fa4/0x004041e5
// (color PUSHed first, then msg -
// 0x004b142e-35) call the C++ function directly (RE_REPLACE_SIG keeps the VA live).
void __attribute__((thiscall)) CScriptVM_PrintMessageToLog(
    CScriptVM *self, const char *msg, int32_t color);
#define CScriptVM_SendNetworkScriptVars \
    RE_FUNC(void (__attribute__((thiscall)) *)(CScriptVM *, uint32_t mask, const float *pVars), 0x004ba370)
    // RET 8 (0x004ba471); 0x004b1400-04. The original PUSHes ECX after only setting CL
    // (0x004b13f2), so its upper 24 bits are stale in the exe; we pass the clean byte.
// CScriptVM_SpawnFortressFromScript (0x004babb0) REBUILT at the end of this file
// (I41 chunk 3, session 163): the ExecuteSlice sites call it directly; RET 0x18
// (0x004bac7c) = six stack args; case 0x5e shows the order 0x004b2d97-9a.
void __attribute__((thiscall)) CScriptVM_SpawnFortressFromScript(
    CScriptVM *self, const char *f01Name, uint32_t spawnType, int32_t playerNum,
    void *pSpawnObj, uint32_t dstReg, const char *aiScript);
// CFortress_ExecuteAIManeuverTowardFortress (0x004bbe80) and
// CFortress_ExecuteAIManeuverTowardPoint (0x004bc0f0) REBUILT in
// src/game/fortress_ai.cpp (I41 chunk 6, session 166): RET 4 / RET 0xc, thiscall;
// the opcode 0x7d-0x80 sites 0x004b3540/0x004b35ce call the C++ functions directly.
uint32_t __attribute__((thiscall)) CFortress_ExecuteAIManeuverTowardFortress(
    CFortress *fort, uint32_t maneuver);
uint32_t __attribute__((thiscall)) CFortress_ExecuteAIManeuverTowardPoint(
    CFortress *fort, uint32_t maneuver, const void *pPoint, uint32_t heading);
#define CFortress_ComputeAISteeringTurnCommand \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x004bce30)
    // RET 0 (0x004bcf24); site 0x004b3608 inside opcode 0x81
#define NetOpcode_GetWireByte \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *self, int32_t logicalOpcode), 0x00401d60)
    // RET 4 (0x00401d7b); ECX = 0x00573d1c, result AND 0xff at 0x004b1238
#define CNetCommandQueue_PeekFront \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pOut), 0x0040e080)
    // RET 4; site 0x004b126a with pOut = &netVars[0]
#define CNetCommandQueue_PopFront \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self, void *pOut), 0x0040e020)
    // RET 4; site 0x004b132c
#define CNetPacketDispatcher_FindHandlerObjectByOpcode \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *self, uint32_t wireOpcode), 0x00412c80)
    // RET 4; sites 0x004b124c / 0x004b130e
#define Fortress_SaveFortFile \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(CFortress *, const char *fileName), 0x0042a520)
    // RET 4 (0x0042a60c); same name/VA as dialogs.cpp:797; site 0x004b3404
#define SoundAccumChannel \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005221c0)
    // RET 4 (0x005221d9); REBUILT as SoundAccumChannel in msound.cpp:2330; site 0x004b3716
#define SoundSetChannelPos \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self, int32_t chanIdx, float x, float y, float z, int32_t flag), 0x005223c0)
    // RET 0x14 (0x00522754); REBUILT in msound.cpp:2422; sites 0x004b3774/37b5/3874
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)  // // RET 0 (0x005283cc)

// The queue object cached at [g_NetSession_574644 + 0x88] is reached through the
// sub-object at +0x00, whose +0x8c is the packet dispatcher (0x004b123f-41).
struct NetSessionScriptView {
    void *pSub00;                 // +0x00
    uint8_t unk04[0x84];
    void *pScriptCmdQueue;        // +0x88, cached here by opcodes 0x06/0x07
};
static_assert(offsetof(NetSessionScriptView, pSub00) == 0x00, "nsv 0");
static_assert(offsetof(NetSessionScriptView, pScriptCmdQueue) == 0x88, "nsv 88");

static void *NetSession_GetScriptCmdQueue(NetSessionScriptView *pNet)
{
    if (pNet->pScriptCmdQueue == NULL && pNet->pSub00 != NULL) {   // 0x004b1220..2a
        int32_t wire = NetOpcode_GetWireByte(g_pNetOpcodeTable_573d1c, 0x36) & 0xff;
            // 0x004b122c-38 (PUSH 0x36; MOV ECX,0x00573d1c; AND EAX,0xff)
        void *pDisp = *(void **)((uint8_t *)pNet->pSub00 + 0x8c);  // 0x004b123f-41
        pNet->pScriptCmdQueue = pDisp != NULL
            ? CNetPacketDispatcher_FindHandlerObjectByOpcode(pDisp, (uint32_t)wire)
            : NULL;                                                // 0x004b1247-55
    }
    return pNet->pScriptCmdQueue;                                  // 0x004b125b
}

// x87 FCOM status bits the interpreter reads after every compare: AH bit 0 = C0
// ("ST(0) < operand", also set when UNORDERED) and AH bit 6 = C3 ("equal", also set when
// UNORDERED). Decoded once here; the handlers then use the same TEST forms as the asm.
struct X87Flags { int c0, c3; };
static inline X87Flags X87Compare(long double lhs, long double rhs)
{
    X87Flags f;
    int unordered = (lhs != lhs) || (rhs != rhs);
    f.c0 = (lhs < rhs) || unordered;
    f.c3 = (lhs == rhs) || unordered;
    return f;
}

// Condition opcodes 0x1d..0x20, op field = ip[1] & 0xff (sub-switch jump tables
// 0x004b3ce8 / 0x004b3d00 / 0x004b3d18 / 0x004b3d30, handlers 0x004b18d7..0x004b1941 and
// the shared tails 0x004b1b47 / 0x004b1b5f). op > 5 pops the value and is false.
static inline int ScriptVM_CompareFloat(long double lhs, long double rhs, uint32_t op)
{
    X87Flags f;
    if (op > 5) return 0;                       // 0x004b1b5f FSTP ST0 / XOR EAX,EAX
    f = X87Compare(lhs, rhs);
    switch (op) {
    case 0: return f.c3;                        // TEST AH,0x40; JZ -> false  (==, NaN too)
    case 1: return !f.c3;                       // TEST AH,0x40; JNZ -> false
    case 2: return !f.c0;                       // TEST AH,0x1;  JNZ -> false  (>=)
    case 3: return f.c3 || f.c0;                // TEST AH,0x41; JZ -> false   (<=, NaN too)
    case 4: return !(f.c3 || f.c0);             // TEST AH,0x41; JNZ -> false  (>)
    default: return f.c0;                       // 5: TEST AH,0x1; JZ -> false (<, NaN too)
    }
}

// Unary math opcodes 0x47..0x4a, op field = ip[1] & 0xff (sub-switch 0x004b3d48,
// handlers 0x004b2068..0x004b212c, shared store 0x004b29de/0x004b29e2).
static inline float ScriptVM_EvalUnaryMath(uint32_t op, float val)
{
    float a;
    switch (op) {
    case 0: return FastMath_Cos(val);                                  // 0x004b2068-72
    case 1:                                                            // 0x004b207f-98
        // pi*0.5 stays in 80-bit, ONE rounding to float before Cos (sin as cos(x-pi/2))
        return FastMath_Cos((float)((long double)val
                                    - (long double)g_fPi_53d0e8 * (long double)g_fHalf_53d0f4));
    case 2: return (float)x87_fsqrt((long double)val);                 // 0x004b20a5-0ab FSQRT (M142f: opcode, not _sqrtl CALL)
    case 3: return FastMath_Tan(val);                                  // 0x004b20b8-0c2
    case 4: a = val; FastMath_NormalizeAngleRadians(&a); return a;     // 0x004b20cf..0e1
    case 5: {                                                         // 0x004b20f8..0f:
        int32_t r = Crt_Rand();                                       // CALL 0x005283a0
        int32_t d = x87_ftol((long double)val);                                     // __ftol 0x005283d0
        return (float)(r % d);                                        // IDIV: #DE when d == 0
    }
    default: return 0.0f;                                             // 0x004b2124 (op > 5)
    }
}

// Binary angle opcodes 0x4b..0x54, op field = ip[1] & 0xff (branches 0x004b246a..0x4b,
// 0x004b248d Atan2, 0x004b24b9 normalize-then-AngleDelta; shared store 0x004b29da..0x004b29ed).
static inline float ScriptVM_EvalAngleOp(uint32_t op, float a1, float a2)
{
    if (op == 0) {                                       // 0x004b24b9..
        float n1 = a1, n2 = a2;
        FastMath_NormalizeAngleRadians(&n1);             // 0x004b24cc (ECX = &slot)
        FastMath_NormalizeAngleRadians(&n2);             // 0x004b24dc
        return FastMath_AngleDeltaRadians(n1, n2);       // 0x004b24ee (PUSH n2; PUSH n1)
    }
    if (op == 1) return FastMath_Atan2(a1, a2);          // 0x004b248d-9c (PUSH a2; PUSH a1)
    return 0.0f;                                         // 0x004b2473 (propId still consumed)
}

// 0x004b10a0: __thiscall(self), RET 0. Instruction lengths for the advance and for the
// "skip the following instruction" path come from the int8 table at 0x00565e00.
void __attribute__((thiscall)) CScriptVM_ExecuteSlice(CScriptVM *self)
{
    float netVars[5] = {};                       // the original's [ESP+0x50 .. 0x60] block.
                                                 // M143h #24: with no queue entry opcodes 6/7
                                                 // read it un-written; 1998 sees stack residue,
                                                 // pinned to 0.0f here per the repo rule.

    if (self->pOwnerFortress != NULL) {          // 0x004b10b4..10be
        self->pCurFortress = self->pOwnerFortress;
    }
    for (int32_t i = 0; i < self->nRegsF; ++i) { // 0x004b10c4..10e3 (nRegsF signed)
        self->pRegsF[i] = 0;
    }
    self->unk_118 = 0;                           // 0x004b10e5
    self->nYieldFlag = 0;                        // 0x004b10eb

    for (;;) {
        if (self->uWaitUntilTick != 0) {                     // 0x004b10ee..10f3
            uint32_t now = (uint32_t)((uint32_t)g_TickCounter + (uint32_t)g_TickInFrame);
            if (self->uWaitUntilTick > now) break;           // JA 0x004b3a51 (0x004b1105)
        }
        if (self->nYieldFlag != 0) break;                    // 0x004b110b..110e
        if (self->bResetEntryPoint != 0) {                   // 0x004b1114..113d
            uint8_t *code = self->pCodeBase;
            self->pIp = code + *(uint16_t *)(code + self->nEntryIndex * 2);
            self->pStackPtr = self->abStack;                 // LEA EDX,[ESI+0x1c] 0x004b1127
            self->bResetEntryPoint = 0;
            self->pCurFortress = self->pOwnerFortress;       // no NULL test, 0x004b113d
        }

        uint8_t *ip = self->pIp;                             // 0x004b1143
        uint32_t opcode = ip[0];                             // 0x004b1148 XOR/MOV CL
        if (opcode > 0x96) continue;                         // 0x004b114a JA loop
        // 0x004b1152 JMP dword [ECX*4 + 0x004b3a8c]: 151 handlers, every one of them
        // re-checked below. Operand fetches use the dispatch-time `ip`; the original
        // re-reads [ESI+0x18] after several calls (0x004b126f, 0x004b1331, ...) and no
        // callee writes +0x18, so the two are equivalent here.
        switch (opcode) {
        case 0x00:                                           // 0x004b1159 jmp absolute
            self->pIp = self->pCodeBase + *(uint16_t *)(ip + 1);
            continue;
        case 0x01:                                           // 0x004b116c call: push return
            *(uint16_t *)self->pStackPtr =
                (uint16_t)((uint16_t)(uintptr_t)ip - (uint16_t)(uintptr_t)self->pCodeBase + 3);
            self->pStackPtr += 2;                            // 0x004b118f
            self->pIp = self->pCodeBase + *(uint16_t *)(ip + 1);   // 0x004b119d
            continue;
        case 0x02: {                                         // 0x004b11ab ret
            uint8_t *sp = self->pStackPtr - 2;
            uint16_t retOff = *(uint16_t *)sp;
            self->pStackPtr = sp;                            // 0x004b11bf
            self->pIp = self->pCodeBase + retOff;            // 0x004b11c5
            continue;
        }
        case 0x03:                                           // 0x004b11cf yield
            self->nYieldFlag = 1;
            break;
        case 0x04:                                           // 0x004b11db yield + mission end
            self->nYieldFlag = 1;
            if (g_bMultiplayerMode_5b8868 != 0) {            // 0x004b11e3 (not "map suppress")
                g_pGameModeState_5b78d0[0x17] = 1;           // 0x004b11ed-11f2
                break;
            }
            g_bInstantEndTrigger_574b80 = 1;                    // 0x004b11fb
            continue;                                        // no advance, 0x004b1200
        case 0x05:                                           // 0x004b1205 skip-by-table
            self->pIp = ip + (int32_t)g_bOpcode5Length_565e05;
            continue;
        case 0x06: {                                         // 0x004b1216 net var receive (peek)
            NetSessionScriptView *pNet = (NetSessionScriptView *)(uintptr_t)g_NetSession_574644;
            if (pNet != NULL) {                              // 0x004b121c
                void *q = NetSession_GetScriptCmdQueue(pNet);
                if (q != NULL) CNetCommandQueue_PeekFront(q, netVars);   // 0x004b125b-6a
            }
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 1), netVars[0]);  // 0x004b1277
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 3), netVars[1]);
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 5), netVars[2]);
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 7), netVars[3]);
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 9), netVars[4]);
            break;
        }
        case 0x07: {                                         // 0x004b12d8 same, popping the queue
            NetSessionScriptView *pNet = (NetSessionScriptView *)(uintptr_t)g_NetSession_574644;
            if (pNet != NULL) {
                void *q = NetSession_GetScriptCmdQueue(pNet);
                if (q != NULL) CNetCommandQueue_PopFront(q, netVars);     // 0x004b131d-2c
            }
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 1), netVars[0]);
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 3), netVars[1]);
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 5), netVars[2]);
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 7), netVars[3]);
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 9), netVars[4]);
            break;
        }
        case 0x08:                                           // 0x004b139a send five net vars
            netVars[0] = (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 1));
            netVars[1] = (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3));
            netVars[2] = (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 5));
            netVars[3] = (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 7));
            netVars[4] = (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 9));
            CScriptVM_SendNetworkScriptVars(self, g_bNetPlayerMask_5bdea8, netVars);
            break;
        case 0x09:                                           // 0x004b140e console print
            CRT_sprintf(kScriptFmtBuf_5bbd60, kFmtPctD_54a758, (int32_t)*(int8_t *)(ip + 1));
            CScriptVM_PrintMessageToLog(self, kScriptFmtBuf_5bbd60, 6);
            break;
        case 0x0a:                                           // 0x004b1415 (shares the tail above)
            CRT_sprintf(kScriptFmtBuf_5bbd60, kFmtPctD_54a758, (int32_t)*(int16_t *)(ip + 1));
            CScriptVM_PrintMessageToLog(self, kScriptFmtBuf_5bbd60, 6);
            break;
        case 0x0b:                                           // 0x004b143f float literal
            CRT_sprintf(kScriptFmtBuf_5bbd60, kFmtFloat_566268, (double)*(float *)(ip + 1));
            CScriptVM_PrintMessageToLog(self, kScriptFmtBuf_5bbd60, 6);
            break;
        case 0x0c:                                           // 0x004b146d script string
            CScriptVM_PrintMessageToLog(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1), 6);
            break;
        case 0x0d:                                           // 0x004b148a string register
            if (CScriptVM_GetStringRegister(self, ip[1]) == NULL) {
                CScriptVM_PrintMessageToLog(self, kStrNull_5585a4, 6);   // "NULL" 0x004b14b6
            } else {
                CScriptVM_PrintMessageToLog(self,
                    CScriptVM_GetStringRegister(self, self->pIp[1]), 6); // 0x004b149b-a4
            }
            break;
        case 0x0e: {                                         // 0x004b14c7 one property
            double v = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 1));
            CRT_sprintf(kScriptFmtBuf_5bbd60, kFmtFloat_566268, v);
            CScriptVM_PrintMessageToLog(self, kScriptFmtBuf_5bbd60, 6);
            break;
        }
        case 0x0f: {                                         // 0x004b1500 "%s %.2f"
            double v = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3));
            CRT_sprintf(kScriptFmtBuf_5bbd60, kFmtStr1Float_566260,
                        (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1), v);
            CScriptVM_PrintMessageToLog(self, kScriptFmtBuf_5bbd60, 6);
            break;
        }
        case 0x10: {                                         // 0x004b1549 two properties
            double v2 = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 5));
            double v1 = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3));
            CRT_sprintf(kScriptFmtBuf_5bbd60, kFmtStr2Float_566250,
                        (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1), v1, v2);
            CScriptVM_PrintMessageToLog(self, kScriptFmtBuf_5bbd60, 6);
            break;
        }
        case 0x11: {                                         // 0x004b15a7 three properties
            double v3 = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 7));
            double v2 = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 5));
            double v1 = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3));
            CRT_sprintf(kScriptFmtBuf_5bbd60, kFmtStr3Float_56623c,
                        (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1), v1, v2, v3);
            CScriptVM_PrintMessageToLog(self, kScriptFmtBuf_5bbd60, 6);
            break;
        }
        case 0x12: {                                         // 0x004b161a four properties
            double v4 = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 9));
            double v3 = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 7));
            double v2 = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 5));
            double v1 = (double)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3));
            CRT_sprintf(kScriptFmtBuf_5bbd60, kFmtStr4Float_566224,
                        (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                        v1, v2, v3, v4);
            CScriptVM_PrintMessageToLog(self, kScriptFmtBuf_5bbd60, 6);
            break;
        }
        case 0x13:                                          // 0x004b16a2 random 2-way jump
            self->pIp = self->pCodeBase
                        + *(uint16_t *)(ip + 1 + ((uint32_t)Crt_Rand() & 2u));
            continue;
        case 0x14:                                          // 0x004b16ac random 4-way jump
            self->pIp = self->pCodeBase
                        + *(uint16_t *)(ip + 1 + ((uint32_t)Crt_Rand() & 6u));
            continue;
        case 0x15:                                          // 0x004b16b6 random 8-way jump
            self->pIp = self->pCodeBase
                        + *(uint16_t *)(ip + 1 + ((uint32_t)Crt_Rand() & 0xeu));
            continue;
        case 0x16: case 0x17: case 0x18: case 0x19:          // 0x004b16d8 .. 0x004b185a:
        case 0x1a: case 0x1b: case 0x1c: {                   // switch on a property value
            int32_t maxIdx = (int32_t)opcode - 0x15;         // CMP EAX,n / JLE clamp path
            int32_t idx = x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 1)));
                                                 // M143h #24: FLD + CALL __ftol 0x005283d0
                                                 // (004b16e4..004b1866, one per opcode 0x16-0x1c)
            if (idx > maxIdx) idx = maxIdx;                  // 0x004b16f2 (MOV EAX,n)
            if (idx < 0) idx = 0;                            // 0x004b1875..79 (XOR EAX,EAX)
            self->pIp = self->pCodeBase + *(uint16_t *)(ip + 3 + idx * 2);  // 0x004b187b-8b
            continue;
        }
        case 0x1d: {                                        // 0x004b1895 int8 compare
            long double rhs = (float)(int32_t)*(int8_t *)(ip + 4);  // FILD/FSTP float 0x004b18a5-b2
            long double lhs = CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 2));
            if (!ScriptVM_CompareFloat(lhs, rhs, ip[1] & 0xff)) goto skipNext;
            break;
        }
        case 0x1e: {                                        // 0x004b1946 int16 compare
            long double rhs = (float)(int32_t)*(int16_t *)(ip + 4);
            long double lhs = CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 2));
            if (!ScriptVM_CompareFloat(lhs, rhs, ip[1] & 0xff)) goto skipNext;
            break;
        }
        case 0x1f: {                                        // 0x004b19f7 float compare
            long double rhs = *(float *)(ip + 4);
            long double lhs = CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 2));
            if (!ScriptVM_CompareFloat(lhs, rhs, ip[1] & 0xff)) goto skipNext;
            break;
        }
        case 0x20: {                                        // 0x004b1a9f property/property
            // M143h #24: the asm spills the FIRST operand to a float slot (0x004b1aae
            // FSTP dword [ESP+0x10]) and every caseD_x compares ST0 against that slot
            // (FCOMP dword [ESP+0x10], e.g. 0x004b1ae4). A volatile float local forces the
            // 32-bit round: at -fexcess-precision=fast a plain (float) cast feeding a long
            // double gets folded away by GCC.
            volatile float rhs32 = (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4));
            long double rhs = rhs32;
            long double lhs = CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 2));
            if (!ScriptVM_CompareFloat(lhs, rhs, ip[1] & 0xff)) goto skipNext;
            break;
        }
        case 0x21: case 0x22: case 0x23: case 0x24: {        // 0x004b1b68 .. 0x004b1bf5:
            // pointer compare: rhs register (ip[3]) is fetched FIRST (saved EDI at
            // 0x004b1b73), then ip[1] (op) and ip[2] (lhs register); op > 1 is false
            // (0x004b1c21..46: SETZ for 0, SETNZ for 1, XOR EAX,EAX otherwise).
            uint32_t op = ip[1] & 0xff;
            void *lhs, *rhs;
            switch (opcode) {
            case 0x21:
                rhs = (void *)CScriptVM_GetFortressRegister(self, ip[3]);
                lhs = (void *)CScriptVM_GetFortressRegister(self, ip[2]);
                break;
            case 0x22:
                rhs = (void *)CScriptVM_GetWorldObjectRegister(self, ip[3]);
                lhs = (void *)CScriptVM_GetWorldObjectRegister(self, ip[2]);
                break;
            case 0x23:
                rhs = (void *)CScriptVM_GetComponentRegister(self, ip[3]);
                lhs = (void *)CScriptVM_GetComponentRegister(self, ip[2]);
                break;
            default:
                rhs = (void *)CScriptVM_GetProjectileRegister(self, ip[3]);
                lhs = (void *)CScriptVM_GetProjectileRegister(self, ip[2]);
                break;
            }
            if (op > 1) goto skipNext;
            if ((op == 0) != (lhs == rhs)) goto skipNext;
            break;
        }
        case 0x25: {                                        // 0x004b1c48 wildcard match
            uint32_t op = ip[1] & 0xff;
            char *rhs = CScriptVM_GetStringRegister(self, ip[3]);   // fetched first (EDI)
            char *lhs = CScriptVM_GetStringRegister(self, ip[2]);
            if (op > 1) goto skipNext;
            if ((op == 0) != (ScriptVM_WildcardStringMatch(lhs, rhs) != 0)) goto skipNext;
            // 0x004b1c8e-92 NEG/SBB/INC turns a 1 into 0 for op == 1
            break;
        }
        case 0x26:                                          // 0x004b1cab set = int8
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 1),
                                       (float)(int32_t)*(int8_t *)(ip + 3));
            break;
        case 0x27:                                          // 0x004b1ccc set = int16
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 1),
                                       (float)(int32_t)*(int16_t *)(ip + 3));
            break;
        case 0x28:                                          // 0x004b1ced set = float
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 1), *(float *)(ip + 3));
            break;
        case 0x29:                                          // 0x004b1d05 set = property
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 1),
                (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3)));
            break;
        case 0x2a:                                          // 0x004b1d16 register copy
            CScriptVM_SetFortressRegister(self, ip[1],
                (uint32_t)(uintptr_t)CScriptVM_GetFortressRegister(self, ip[2]));
            break;
        case 0x2b:                                          // 0x004b1d35
            CScriptVM_SetWorldObjectRegister(self, ip[1],
                (uint32_t)(uintptr_t)CScriptVM_GetWorldObjectRegister(self, ip[2]));
            break;
        case 0x2c:                                          // 0x004b1d54
            CScriptVM_SetComponentRegister(self, ip[1],
                (uint32_t)(uintptr_t)CScriptVM_GetComponentRegister(self, ip[2]));
            break;
        case 0x2d:                                          // 0x004b1d73
            CScriptVM_SetProjectileRegister(self, ip[1],
                (uint32_t)(uintptr_t)CScriptVM_GetProjectileRegister(self, ip[2]));
            break;
        case 0x2e:                                          // 0x004b1d92 (0x004b4580, RET 8)
            CScriptVM_SetStringRegister(self, ip[1], CScriptVM_GetStringRegister(self, ip[2]));
            break;
        case 0x2f:                                          // 0x004b1db1 string table -> reg
            CScriptVM_SetStringRegister(self, ip[1],
                    (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 2));
            break;
        case 0x30:                                          // 0x004b1dd0 clear register
            CScriptVM_SetFortressRegister(self, ip[1], 0);
            break;
        case 0x31:                                          // 0x004b1de1
            CScriptVM_SetWorldObjectRegister(self, ip[1], 0);
            break;
        case 0x32:                                          // 0x004b1df2
            CScriptVM_SetComponentRegister(self, ip[1], 0);
            break;
        case 0x33:                                          // 0x004b1e03
            CScriptVM_SetProjectileRegister(self, ip[1], 0);
            break;
        case 0x34:                                          // 0x004b1e14
            CScriptVM_SetStringRegister(self, ip[1], NULL);
            break;
        case 0x35:                                          // 0x004b1e25 prop op= int8
            CScriptVM_ApplyCompoundAssignment(self, ip[2], ip[1],
                (float)(int32_t)*(int8_t *)(ip + 4));
            break;
        case 0x36:                                          // 0x004b1e49 prop op= int16
            CScriptVM_ApplyCompoundAssignment(self, ip[2], ip[1],
                (float)(int32_t)*(int16_t *)(ip + 4));
            break;
        case 0x37:                                          // 0x004b1e6d prop op= float
            CScriptVM_ApplyCompoundAssignment(self, ip[2], ip[1], *(float *)(ip + 4));
            break;
        case 0x38:                                          // 0x004b1e88 prop op= prop
            CScriptVM_ApplyCompoundAssignment(self, ip[2], ip[1],
                (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4)));
            break;
        case 0x39:                                          // 0x004b1eaf x = x - (-1.0f)
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 1),
                (float)(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 1))
                        - (long double)g_fNegOne_53d0fc));   // FSUB 0x004b1ebb
            break;
        case 0x3a:                                          // 0x004b1ec3 x = x - 1.0f
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 1),
                (float)(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 1))
                        - (long double)g_fOne_53d100));      // FSUB 0x004b1ecf
            break;
        case 0x3b:                                          // 0x004b1eed skip when == 0.0f
            { X87Flags f = X87Compare(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 1)),
                                      (long double)g_fZero_53d104);
              if (f.c3) goto skipNext; }                    // TEST AH,0x40; JNZ 0x004b2017
            break;
        case 0x3c:                                          // 0x004b1f0f skip when != 0.0f
            { X87Flags f = X87Compare(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 1)),
                                      (long double)g_fZero_53d104);
              if (!f.c3) goto skipNext; }                   // JZ 0x004b2017
            break;
        case 0x3d:                                          // 0x004b1f31 skip when reg NULL
            if (CScriptVM_GetFortressRegister(self, ip[1]) == NULL) goto skipNext;
            break;
        case 0x3e:                                          // 0x004b1f49 skip when reg set
            if (CScriptVM_GetFortressRegister(self, ip[1]) != NULL) goto skipNext;
            break;
        case 0x3f:                                          // 0x004b1f61
            if (CScriptVM_GetWorldObjectRegister(self, ip[1]) == NULL) goto skipNext;
            break;
        case 0x40:                                          // 0x004b1f79
            if (CScriptVM_GetWorldObjectRegister(self, ip[1]) != NULL) goto skipNext;
            break;
        case 0x41:                                          // 0x004b1f91
            if (CScriptVM_GetComponentRegister(self, ip[1]) == NULL) goto skipNext;
            break;
        case 0x42:                                          // 0x004b1fa5
            if (CScriptVM_GetComponentRegister(self, ip[1]) != NULL) goto skipNext;
            break;
        case 0x43:                                          // 0x004b1fb9
            if (CScriptVM_GetProjectileRegister(self, ip[1]) == NULL) goto skipNext;
            break;
        case 0x44:                                          // 0x004b1fcd
            if (CScriptVM_GetProjectileRegister(self, ip[1]) != NULL) goto skipNext;
            break;
        case 0x45: {                                        // 0x004b1fe1 skip when unset/empty
            char *s = CScriptVM_GetStringRegister(self, ip[1]);
            if (s == NULL || s[0] == '\0') goto skipNext;
            break;
        }
        case 0x46: {                                        // 0x004b1ffb skip when set/non-empty
            char *s = CScriptVM_GetStringRegister(self, ip[1]);
            if (s != NULL && s[0] != '\0') goto skipNext;
            break;
        }
        case 0x47:                                          // 0x004b202f prop -> math -> prop
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalUnaryMath(ip[1] & 0xff,
                    (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4))));
            break;
        case 0x48:                                          // 0x004b2135 int8 operand
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalUnaryMath(ip[1] & 0xff, (float)(int32_t)*(int8_t *)(ip + 4)));
            break;
        case 0x49:                                          // 0x004b2238 int16 operand
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalUnaryMath(ip[1] & 0xff, (float)(int32_t)*(int16_t *)(ip + 4)));
            break;
        case 0x4a:                                          // 0x004b2332 float operand
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalUnaryMath(ip[1] & 0xff, *(float *)(ip + 4)));
            break;
        case 0x4b:                                          // 0x004b242c prop,prop (0x004b298f)
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4)),
                    (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 6))));
            break;
        case 0x4c:                                          // 0x004b2510 int8,prop
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4)),
                    (float)(int32_t)*(int8_t *)(ip + 6)));
            break;
        case 0x4d:                                          // 0x004b25c4 int16,prop
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4)),
                    (float)(int32_t)*(int16_t *)(ip + 6)));
            break;
        case 0x4e:                                          // 0x004b26ae float,prop
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4)),
                    *(float *)(ip + 6)));
            break;
        case 0x4f:                                          // 0x004b278f prop,int8
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    (float)(int32_t)*(int8_t *)(ip + 4),
                    (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 5))));
            break;
        case 0x50:                                          // 0x004b2873 prop,int16
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    (float)(int32_t)*(int16_t *)(ip + 4),
                    (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 6))));
            break;
        case 0x51:                                          // 0x004b294e prop,float
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    *(float *)(ip + 4),
                    (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 8))));
            break;
        case 0x52:                                          // 0x004b29f7 int8,int8
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    (float)(int32_t)*(int8_t *)(ip + 4),
                    (float)(int32_t)*(int8_t *)(ip + 5)));
            break;
        case 0x53:                                          // 0x004b2ac6 int16,int16
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    (float)(int32_t)*(int16_t *)(ip + 4),
                    (float)(int32_t)*(int16_t *)(ip + 6)));
            break;
        case 0x54:                                          // 0x004b2b80 float,float
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                ScriptVM_EvalAngleOp(ip[1] & 0xff,
                    *(float *)(ip + 4), *(float *)(ip + 8)));
            break;
        case 0x55:                                          // 0x004b2c26 fort-fort distance
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                (float)CScriptVM_GetFortressToFortressDistance(self, ip[1],
                    CScriptVM_GetFortressRegister(self, ip[4]),
                    CScriptVM_GetFortressRegister(self, ip[5])));
            break;
        case 0x56:                                          // 0x004b2c51 fort-object
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                (float)CScriptVM_GetFortressToObjectDistance(self, ip[1],
                    CScriptVM_GetFortressRegister(self, ip[4]),
                    CScriptVM_GetWorldObjectRegister(self, ip[5])));
            break;
        case 0x57:                                          // 0x004b2c7c object-fort
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                (float)CScriptVM_GetObjectToFortressDistance(self, ip[1],
                    CScriptVM_GetWorldObjectRegister(self, ip[4]),
                    CScriptVM_GetFortressRegister(self, ip[5])));
            break;
        case 0x58:                                          // 0x004b2ca7 object-object
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 2),
                (float)CScriptVM_GetObjectToObjectDistance(self, ip[1],
                    CScriptVM_GetWorldObjectRegister(self, ip[4]),
                    CScriptVM_GetWorldObjectRegister(self, ip[5])));
            break;
        case 0x59:                                          // 0x004b2ce8 sleep int8 ticks
            self->uWaitUntilTick = (uint32_t)(int32_t)*(int8_t *)(ip + 1)
                                   + (uint32_t)g_TickCounter + (uint32_t)g_TickInFrame;
            break;
        case 0x5a:                                          // 0x004b2cee sleep int16 ticks
            self->uWaitUntilTick = (uint32_t)(int32_t)*(int16_t *)(ip + 1)
                                   + (uint32_t)g_TickCounter + (uint32_t)g_TickInFrame;
            break;
        case 0x5b:                                          // 0x004b2cf4 sleep float ticks
            self->uWaitUntilTick = (uint32_t)x87_ftol((long double)*(float *)(ip + 1))
                                                 // M143h #24: 004b2cf4 FLD + 004b2cf7 CALL __ftol
                                   + (uint32_t)g_TickCounter + (uint32_t)g_TickInFrame;
            break;
        case 0x5c:                                          // 0x004b2d14 sleep property ticks
            // ORIGINAL QUIRK (reply table row, confirmed at 0x004b2d18/2d2b): only
            // g_TickCounter is added, g_TickInFrame (0x00574cd0) is NOT - kept as-is.
            self->uWaitUntilTick =
                (uint32_t)x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 1)))
                                                 // M143h #24: 004b2d26 CALL __ftol
                + (uint32_t)g_TickCounter;
            break;
        case 0x5d:                                          // 0x004b2d35 sleep fortress clock
            if (self->pCurFortress != NULL) {
                self->uWaitUntilTick = (uint32_t)self->pCurFortress->scriptAccelTime1b68
                                       + (uint32_t)g_TickCounter + (uint32_t)g_TickInFrame;
            }
            break;
        // ---- 0x5e..0x75: CScriptVM_SpawnFortressFromScript (0x004babb0, RET 0x18). ----
        // Eighteen variants of the same call, differing only in where the six operands
        // come from: the f01 name is the script string table (VM +0xac) plus a word
        // operand, or string register ip[1] (0x004b3391-339d); the spawn type is
        // g_adwSpawnTable_565e98[packed & 0xf] with packed = one packed byte; the player
        // number is packed >> 4 or (int)GetProp(word); the spawn object is the world
        // object table (VM +0xa8) indexed by a byte, or a world-object register; the
        // destination register and the AI script (table word / string register / NULL)
        // follow the offsets in each comment.
        case 0x5e: {                                        // 0x004b2d61 (0x004b2d97-9a)
            void **objs = (void **)(uintptr_t)self->unk_a8;  // 0x004b2d64
            uint8_t packed = ip[3];
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                objs[ip[4]], ip[5], NULL);                   // PUSH EBP = 0 aiScript
            break;
        }
        case 0x5f: {                                        // 0x004b2da4 (0x004b2de9-dec)
            void **objs = (void **)(uintptr_t)self->unk_a8;  // 0x004b2da7
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[ip[3] & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4))),
                objs[ip[6]], ip[7], NULL);
            break;
        }
        case 0x60:                                          // 0x004b2df6 -> 0x004b2fb2
        {
            void **objs = (void **)(uintptr_t)self->unk_a8;  // 0x004b2fb5
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),   // 0x004b3391-339d
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                objs[ip[3]], ip[4], NULL);
            break;
        }
        case 0x61: {                                        // 0x004b2dff -> 0x004b2fb2 tail
            void **objs = (void **)(uintptr_t)self->unk_a8;
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3))),
                objs[ip[5]], ip[6], NULL);
            break;
        }
        case 0x62: {                                        // 0x004b2e4e -> 0x004b325a
            uint8_t packed = ip[3];
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[4]), ip[5], NULL);
            break;
        }
        case 0x63: {                                        // 0x004b2e5a (0x004b2e9e-a2)
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[ip[3] & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4))),
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[6]), ip[7], NULL);
            break;
        }
        case 0x64: {                                        // 0x004b2eac -> 0x004b335f
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[3]), ip[4], NULL);
            break;
        }
        case 0x65: {                                        // 0x004b2eec -> 0x004b335f
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3))),
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[5]), ip[6], NULL);
            break;
        }
        case 0x66: {                                        // 0x004b2ef5: + AI script word +6
            void **objs = (void **)(uintptr_t)self->unk_a8;
            uint8_t packed = ip[3];
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                objs[ip[4]], ip[5],
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 6));
            break;
        }
        case 0x67: {                                        // 0x004b2f40: + AI script word +8
            void **objs = (void **)(uintptr_t)self->unk_a8;
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[ip[3] & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4))),
                objs[ip[6]], ip[7],
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 8));
            break;
        }
        case 0x68: {                                        // 0x004b2fa0 (tail 0x004b2fb2)
            void **objs = (void **)(uintptr_t)self->unk_a8;
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                objs[ip[3]], ip[4],
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 5));
            break;
        }
        case 0x69: {                                        // 0x004b2fde -> 0x004b31f7
            void **objs = (void **)(uintptr_t)self->unk_a8;
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3))),
                objs[ip[5]], ip[6],
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 7));
            break;
        }
        case 0x6a: {                                        // 0x004b2ff5: AI word +6
            uint8_t packed = ip[3];
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[4]), ip[5],
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 6));
            break;
        }
        case 0x6b: {                                        // 0x004b3046: AI word +8
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[ip[3] & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4))),
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[6]), ip[7],
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 8));
            break;
        }
        case 0x6c: {                                        // 0x004b30a6: AI word +5
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[3]), ip[4],
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 5));
            break;
        }
        case 0x6d: {                                        // 0x004b30e0: AI word +7
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3))),
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[5]), ip[6],
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 7));
            break;
        }
        case 0x6e: {                                        // 0x004b30f7: AI = string reg +6
            void **objs = (void **)(uintptr_t)self->unk_a8;
            uint8_t packed = ip[3];
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                objs[ip[4]], ip[5], CScriptVM_GetStringRegister(self, ip[6]));
            break;
        }
        case 0x6f: {                                        // 0x004b3148: AI = string reg +8
            void **objs = (void **)(uintptr_t)self->unk_a8;
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[ip[3] & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4))),
                objs[ip[6]], ip[7], CScriptVM_GetStringRegister(self, ip[8]));
            break;
        }
        case 0x70: {                                        // 0x004b3194: f01+AI string regs
            void **objs = (void **)(uintptr_t)self->unk_a8;
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                objs[ip[3]], ip[4], CScriptVM_GetStringRegister(self, ip[5]));
            break;
        }
        case 0x71: {                                        // 0x004b31e2: AI = string reg +7
            void **objs = (void **)(uintptr_t)self->unk_a8;
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3))),
                objs[ip[5]], ip[6], CScriptVM_GetStringRegister(self, ip[7]));
            break;
        }
        case 0x72: {                                        // 0x004b3242: AI = string reg +6
            uint8_t packed = ip[3];
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[4]), ip[5],
                CScriptVM_GetStringRegister(self, ip[6]));
            break;
        }
        case 0x73: {                                        // 0x004b3296: AI = string reg +8
            CScriptVM_SpawnFortressFromScript(self,
                (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1),
                g_adwSpawnTable_565e98[ip[3] & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 4))),
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[6]), ip[7],
                CScriptVM_GetStringRegister(self, ip[8]));
            break;
        }
        case 0x74: {                                        // 0x004b32f9: AI = string reg +5
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f], (uint32_t)packed >> 4,
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[3]), ip[4],
                CScriptVM_GetStringRegister(self, ip[5]));
            break;
        }
        case 0x75: {                                        // 0x004b334a: AI = string reg +7
            uint8_t packed = ip[2];
            CScriptVM_SpawnFortressFromScript(self,
                CScriptVM_GetStringRegister(self, ip[1]),
                g_adwSpawnTable_565e98[packed & 0x0f],
                x87_ftol(CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 3))),
                (void *)CScriptVM_GetWorldObjectRegister(self, ip[5]), ip[6],
                CScriptVM_GetStringRegister(self, ip[7]));
            break;
        }
        case 0x76: case 0x77: {                             // 0x004b33aa / 0x004b33cb save .f01
            const char *fileName;
            uint32_t fortReg;
            if (opcode == 0x76) {
                fileName = (const char *)(uintptr_t)self->unk_ac + *(uint16_t *)(ip + 1);
                fortReg = ip[3];
            } else {
                fileName = CScriptVM_GetStringRegister(self, ip[1]);   // 0x004b33db
                fortReg = ip[2];
            }
            CFortress *fort = CScriptVM_GetFortressRegister(self, fortReg);  // 0x004b33ec
            if (fort == NULL || fileName == NULL) break;    // 0x004b33f1-33fb
            Fortress_SaveFortFile(fort, fileName);          // 0x004b3404 (RET 4, result unused)
            break;
        }
        case 0x78: {                                        // 0x004b340e table object -> reg
            void **objs = (void **)(uintptr_t)self->unk_a8;
            if (objs != NULL) {
                CScriptVM_SetWorldObjectRegister(self, ip[1], (uint32_t)(uintptr_t)objs[ip[2]]);
            } else {                                        // 0x004b3431..38 stores 0
                CScriptVM_SetWorldObjectRegister(self, ip[1], 0);
            }
            break;
        }
        case 0x79: case 0x7b: {                             // 0x004b3442 / 0x004b34af reveal bit
            CFortress *fort = CScriptVM_GetFortressRegister(self, ip[1]);
            CEditorPlacedObject *obj = CScriptVM_GetWorldObjectRegister(self, ip[2]);
            if (fort == NULL || obj == NULL) break;         // 0x004b345d-467
            uint32_t bit = g_adwBitMask_558ef8[obj->revealBitIdx178];  // NO bounds test here
            if (opcode == 0x79) fort->scriptRevealMask1c04 |= bit;     // 0x004b3480-82
            else fort->scriptRevealMask1c04 &= ~bit;                    // 0x004b34ed-f1
            break;
        }
        case 0x7a: {                                        // 0x004b348d reveal all
            CFortress *fort = CScriptVM_GetFortressRegister(self, ip[1]);
            if (fort != NULL) fort->scriptRevealMask1c04 = 0xffffffffu;
            break;
        }
        case 0x7c: {                                        // 0x004b34fc reveal none
            CFortress *fort = CScriptVM_GetFortressRegister(self, ip[1]);
            if (fort != NULL) fort->scriptRevealMask1c04 = 0;
            break;
        }
        case 0x7d: {                                        // 0x004b351a AI maneuver -> fort
            CFortress *fort = self->pCurFortress;
            if (fort == NULL) break;
            // the register block is dereferenced WITHOUT a null test (0x004b3528-52e):
            // a fortress with regBlock1b34 == 0 faults in the original too.
            CFortressRegBlock *rb = (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34;
            if (rb->fieldF8 == 0) break;                    // 0x004b352e-534
            uint32_t res = CFortress_ExecuteAIManeuverTowardFortress(fort, ip[1]);
            self->pCurFortress->scriptManeuverResult1b7c = res;   // reload 0x004b3545
            break;
        }
        case 0x7e: {                                        // 0x004b3556 maneuver -> world obj
            CFortress *fort = self->pCurFortress;
            if (fort == NULL) break;
            CFortressRegBlock *rb = (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34;
            uint8_t *pTarget = (uint8_t *)(uintptr_t)rb->field104;   // no rb test (0x004b356a)
            if (pTarget == NULL) break;
            uint32_t heading = *(uint32_t *)(pTarget + 0x24);        // 0x004b3578
            uint32_t res = CFortress_ExecuteAIManeuverTowardPoint(
                fort, ip[1], pTarget + 0x14, heading);               // 0x004b357b/35c7-ce
            self->pCurFortress->scriptManeuverResult1b7c = res;      // 0x004b35d3-5d9
            break;
        }
        case 0x7f: {                                        // 0x004b3581 maneuver -> projectile
            CFortress *fort = self->pCurFortress;
            if (fort == NULL) break;
            CFortressRegBlock *rb = (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34;
            uint8_t *pTarget = (uint8_t *)(uintptr_t)rb->field114;   // 0x004b3595
            if (pTarget == NULL) break;
            uint32_t res = CFortress_ExecuteAIManeuverTowardPoint(
                fort, ip[1], pTarget + 0x16c, 0);                    // 0x004b35a3-a4
            self->pCurFortress->scriptManeuverResult1b7c = res;
            break;
        }
        case 0x80: {                                        // 0x004b35ac maneuver -> own point
            CFortress *fort = self->pCurFortress;
            if (fort == NULL) break;
            uint32_t res = CFortress_ExecuteAIManeuverTowardPoint(
                fort, ip[1], fort->scriptAiPoint1be8, fort->scriptAiHeading1bf4);
            self->pCurFortress->scriptManeuverResult1b7c = res;
            break;
        }
        case 0x81: {                                        // 0x004b35e4 turn/accel control
            CFortress *f = self->pCurFortress;
            long double delta, targetVel, curVel, diff;
            if (f == NULL) break;                           // 0x004b35ea
            if ((f->flags & 0x200u) == 0) break;            // 0x004b35f2-5f8 (TEST AH,0x2)
            if (f->scriptManeuverMode1b78 != 0) {           // 0x004b35fe
                CFortress_ComputeAISteeringTurnCommand(f);  // 0x004b3608
                delta = (long double)FastMath_AngleDeltaRadians(f->heading,
                                                                f->scriptTargetHeading1b84);
                    // 0x004b360d-1b (PUSH 0x1b84; PUSH 0x20c), RET 8
                if (f->scriptManeuverGate1b74 == 0) break;  // 0x004b3620 (value popped unused)
                if (!(delta >= (long double)g_fZero_53d104)) delta = -delta; // FCHS 0x004b3639
                f->scriptAccelCmdSel1b6c = 0;               // 0x004b3641 (before the TEST)
                if (delta >= (long double)f->scriptTurnLimit1b5c) break; // 0x004b363b-4c
            } else {
                if (f->scriptManeuverGate1b74 == 0) break;  // 0x004b3654
                f->scriptAccelCmdSel1b6c = 0;               // 0x004b3660
            }
            targetVel = (long double)f->scriptTargetVel1b80;              // FLD 0x004b3666
            curVel = (long double)f->f250;                                // FCOMP 0x004b366c
            diff = targetVel - curVel;                                    // 0x004b3672-78
            // FCOMPP at 0x004b36a8/0x004b36df pops the two topmost values, which after
            // the FXCH are |diff| (pushed back by the earlier FCOM 0.0) and the threshold:
            // the test is (|diff| >= threshold) ordered, since TEST AH,1; JNZ jumps to skip
            // on < OR NaN, and TEST AH,1 at 0x004b3686 routes targetVel < curVel OR NaN to decel.
            if (targetVel >= curVel) {                      // C0 clear of FCOMP (0x004b368b JNZ)
                long double thr;
                if (!(diff >= (long double)g_fZero_53d104)) diff = -diff; // 0x004b368d-92
                thr = (long double)f->scriptAccelTime1b68                 // FILD 0x004b3694
                      * (long double)f->accelRate25c                      // FMUL 0x004b369a
                      * (long double)g_fHalf_53d0f4;                      // FMUL 0x004b36a0
                if (diff >= thr) f->scriptAccelCmdSel1b6c = 1;            // 0x004b36ac-b5
            } else {
                long double thr;
                if (!(diff >= (long double)g_fZero_53d104)) diff = -diff; // 0x004b36c4-6c9
                thr = (long double)f->scriptAccelTime1b68                 // FILD 0x004b36cb
                      * (long double)f->decelRate264                      // FMUL 0x004b36d1
                      * (long double)g_fHalf_53d0f4;                      // FMUL 0x004b36d7
                if (diff >= thr) f->scriptAccelCmdSel1b6c = 2;            // 0x004b36e3-ec
            }
            break;
        }
        case 0x82:                                          // 0x004b3702 play channel cue
            SoundAccumChannel(g_SoundMgr_5b78c8,
                              (int32_t)g_awSoundCueTable_565eb0[ip[1]]);
            break;
        case 0x83: {                                        // 0x004b3720 3D at a fortress
            CFortress *fort = CScriptVM_GetFortressRegister(self, ip[2]);
            if (fort == NULL) break;
            SoundSetChannelPos(g_SoundMgr_5b78c8, (int32_t)g_awSoundCueTable_565eb0[ip[1]],
                               fort->posX, g_DefaultWeatherCamY_589a84, fort->posZ, 0);
            break;
        }
        case 0x84: {                                        // 0x004b377e 3D at a placed object
            CEditorPlacedObject *obj = CScriptVM_GetWorldObjectRegister(self, ip[2]);
            if (obj == NULL) break;
            SoundSetChannelPos(g_SoundMgr_5b78c8, (int32_t)g_awSoundCueTable_565eb0[ip[1]],
                               obj->posWorldX14, obj->posWorldY18, obj->posWorldZ1c, 0);
            break;
        }
        case 0x85: {                                        // 0x004b37bf 3D at a component
            CFortressComponent *comp = CScriptVM_GetComponentRegister(self, ip[2]);
            if (comp == NULL) break;
            CFortress *fort = comp->fortress;               // 0x004b37d4 (+0x3f0)
            float heading = fort->heading;                  // 0x004b37da
            volatile float cosH = FastMath_Cos(heading);    // 0x004b37fe FSTP [ESP+0x10]
            volatile float sinH = FastMath_Cos((float)((long double)heading
                                    - (long double)g_fPi_53d0e8 * (long double)g_fHalf_53d0f4));
                // 0x004b37e6-3806: sin as cos(heading - pi/2); 0x004b3811 FST [ESP+0x14]
            SoundSetChannelPos(g_SoundMgr_5b78c8, (int32_t)g_awSoundCueTable_565eb0[ip[1]],
                (float)(((long double)sinH * (long double)comp->localPos.z
                       + (long double)cosH * (long double)comp->localPos.x)
                      + (long double)fort->posX),
                (float)((long double)fort->posY + (long double)comp->localPos.y),
                (float)(((long double)cosH * (long double)comp->localPos.z
                       - (long double)sinH * (long double)comp->localPos.x)
                      + (long double)fort->posZ),
                0);
            break;
        }
        case 0x86:                                          // 0x004b387e push int8 as float
            *(float *)self->pStackPtr = (float)(int32_t)*(int8_t *)(ip + 1);
            self->pStackPtr += 4;                           // 0x004b38ab
            break;
        case 0x87:                                          // 0x004b388c push int16 as float
            *(float *)self->pStackPtr = (float)(int32_t)*(int16_t *)(ip + 1);
            self->pStackPtr += 4;
            break;
        case 0x88:                                          // 0x004b389a push float literal
            *(float *)self->pStackPtr = *(float *)(ip + 1);
            self->pStackPtr += 4;
            break;
        case 0x89:                                          // 0x004b38b3 push property
            *(float *)self->pStackPtr =
                (float)CScriptVM_GetPropertyFloat(self, *(uint16_t *)(ip + 1));  // FSTP dword
            self->pStackPtr += 4;
            break;
        case 0x8a:                                          // 0x004b38d5 push register
            *(void **)self->pStackPtr = CScriptVM_GetFortressRegister(self, ip[1]);
            self->pStackPtr += 4;
            break;
        case 0x8b:                                          // 0x004b38e2
            *(void **)self->pStackPtr = CScriptVM_GetWorldObjectRegister(self, ip[1]);
            self->pStackPtr += 4;
            break;
        case 0x8c:                                          // 0x004b38ef
            *(void **)self->pStackPtr = CScriptVM_GetComponentRegister(self, ip[1]);
            self->pStackPtr += 4;
            break;
        case 0x8d:                                          // 0x004b38fc
            *(void **)self->pStackPtr = CScriptVM_GetProjectileRegister(self, ip[1]);
            self->pStackPtr += 4;
            break;
        case 0x8e:                                          // 0x004b3909
            *(char **)self->pStackPtr = CScriptVM_GetStringRegister(self, ip[1]);
            self->pStackPtr += 4;
            break;
        case 0x8f: {                                        // 0x004b392a pop -> property
            uint8_t *sp = self->pStackPtr - 4;
            float val = *(float *)sp;
            self->pStackPtr = sp;                           // 0x004b3938
            CScriptVM_SetPropertyFloat(self, *(uint16_t *)(ip + 1), val);
            break;
        }
        case 0x90: {                                        // 0x004b3959 pop -> fort register
            uint8_t *sp = self->pStackPtr - 4;
            uint32_t val = *(uint32_t *)sp;
            self->pStackPtr = sp;
            CScriptVM_SetFortressRegister(self, ip[1], val);
            break;
        }
        case 0x91: {                                        // 0x004b397e pop -> world register
            uint8_t *sp = self->pStackPtr - 4;
            uint32_t val = *(uint32_t *)sp;
            self->pStackPtr = sp;
            CScriptVM_SetWorldObjectRegister(self, ip[1], val);
            break;
        }
        case 0x92: {                                        // 0x004b39a3 pop -> component reg
            uint8_t *sp = self->pStackPtr - 4;
            uint32_t val = *(uint32_t *)sp;
            self->pStackPtr = sp;
            CScriptVM_SetComponentRegister(self, ip[1], val);
            break;
        }
        case 0x93: {                                        // 0x004b39c5 pop -> projectile reg
            uint8_t *sp = self->pStackPtr - 4;
            uint32_t val = *(uint32_t *)sp;
            self->pStackPtr = sp;
            CScriptVM_SetProjectileRegister(self, ip[1], val);
            break;
        }
        case 0x94: {                                        // 0x004b39e7 pop -> string register
            uint8_t *sp = self->pStackPtr - 4;
            const char *val = *(const char **)sp;
            self->pStackPtr = sp;
            CScriptVM_SetStringRegister(self, ip[1], val);
            break;
        }
        case 0x95:                                          // 0x004b3a09 drop a call return
            self->pStackPtr -= 2;
            break;
        case 0x96:                                          // 0x004b3a30 reset the stack
            self->pStackPtr = self->abStack;
            break;

        skipNext:                                           // 0x004b2017..27: the FALSE path
            // of every conditional opcode: step over the FOLLOWING instruction, then
            // fall into the normal advance at 0x004b3a3c.
            self->pIp = self->pIp + (int32_t)g_abOpcodeLengths_565e00[self->pIp[0]];
            break;
        }

        // 0x004b3a39..4c: advance by the instruction length of the CURRENT opcode byte
        self->pIp = self->pIp + (int32_t)g_abOpcodeLengths_565e00[self->pIp[0]];
    }

    // 0x004b3a51..7b: a fortress VM copies its steering commands into the fortress
    if (self->bGlobalVM == 0 && self->pOwnerFortress != NULL) {
        CFortress *owner = self->pOwnerFortress;
        owner->scriptVelCmd2a8 = owner->scriptVelCmd1b70;   // 0x004b3a63-69
        owner = self->pOwnerFortress;                       // re-read, 0x004b3a6f
        owner->scriptAccelCmd2b4 = owner->scriptAccelCmdSel1b6c;  // 0x004b3a75-7b
    }
}
RE_REPLACE_SIG(0x004b10a0, CScriptVM_ExecuteSlice, "scriptvm", "558bec83e4");

// ===================================================================================
// 0x004b4580 CScriptVM_SetStringRegister - I39 last chunk (M053b_reply; asm read THIS
// session, decomp/strat_all.asm lines 231868..232274).
// __thiscall(self, regByte, value), RET 8 (every exit c2 0800; the callee pops its two
// pushed args). reg = LOW BYTE of arg1. Register map, each line confirmed at the
// cited store:
//   0        self->unk_118 = value RAW (pointer slot, no copy; 0x004b458f-593)
//   1..8     self->pRegsF[reg-1] when (reg-1) < nRegsF signed (JGE exit 0x004b45b3)
//   9        [pCurFortress+0x1b34] +0x118 = value RAW (0x004b4603-60d, no rb NULL test)
//   0x0a..d  regBlockVM->pRegsF[reg-0x0a] (0x004b4629: [[rb+0xec] + reg*4 - 0x28],
//            NO bounds test)
//   0x0e     nothing (byte table 0x004b49a8 maps it to the plain exit; the Ghidra
//            label caseD_e at 0x004b498f)
//   0x0f..12 regBlockVM->szButtonLabel[reg-0x0f] (rb + 0x1019 + reg*0x20, 0x11f9 for
//            0x0f): value != 0 -> CRT_strncpy(dst, value, 0x20) (0x004b4651) then
//            dst[0x1f] = 0 with pCurFortress and rb RE-READ (0x004b4656/65f);
//            value == 0 -> dst[0] = 0 (0x004b467b)
//   0x13     nothing (JNZ exit 0x004b469c after pCurEditorObj was loaded at 0x004b468c)
//   0x14     CEditorPlacedObject->szName17c: value != 0 -> inline strlen+1 copy
//            (SCASB/MOVSD/MOVSB block = strcpy, 0x004b46aa-6cb), else one 0 byte
//   0x15     nothing (JC exit 0x004b46e1)
//   0x16/18/19 CPlayerInfo(+0x28 table)[nPlayerNumber*0xb4 + 0x5d/0x71/0x91]
//            (0x004b4715/47a5/47ed; LEA *5,*9 then *4 = 0xb4 stride, sessions 149/152)
//   0x17     CPlayerInfo(+0x34 table)[unk_c4*0x4c + 0x10] (0x004b475d-79b)
//            (NULL CPlayerInfo returns 0x004b46f7; sub-index >3 returns 0x004b4708)
//   0x1a     [0x005b6dfc]+0x11d4 string; when value != 0, ALSO
//            ([0x005bc1f8][1] != 0 -> [0x005bc1f8][4] = 1) and
//            ([0x005bbe64][1] != 0 -> [0x005bbe64][2] = 1)   (0x004b4884-8a1, both view
//            pointers read WITHOUT NULL test); NULL value writes one 0 byte (0x004b48aa)
//   0x1b     [0x005b6dfc]+0x12d4 string, no dirty flags (0x004b48be/8f3)
//   0x1c/1d/1e self->szObjective1/2/3: CRT_strncpy(dst, value, 0x40) then dst[0x3f] = 0
//            (0x004b4907-97d); NULL -> dst[0] = 0 (0x004b4925/957/989)
//   >=0x1f   nothing (JA exit 0x004b4846)
// The per-fortress register block at CFortress+0x1b34 is the fortress CScriptVM object
// (0x1284 bytes, scriptvm.h header note / digest line 1248), so regs 9, 0x0a-0x0d and
// 0x0f-0x12 are exactly its unk_118, pRegsF(+0xec) and szButtonLabel(+0x11f9) fields -
// same offsets the ctor initialised (session 149).
// NOT self-tested: writes nested VM objects and the player/screen global state;
// NOT run in game. asm-checked.
void __attribute__((thiscall)) CScriptVM_SetStringRegister(CScriptVM *self,
                                                           uint32_t regArg, const char *value)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b458d
        self->unk_118 = (uint32_t)(uintptr_t)value;        // 0x004b4593, RAW
        return;
    }
    if (reg < 9) {                                         // 0x004b459f
        int32_t idx = (int32_t)(uint32_t)reg - 1;          // AND 0xff 0x004b45a9
        if (idx < self->nRegsF) {                          // JGE exit 0x004b45b3
            self->pRegsF[idx] = (int32_t)(uintptr_t)value; // 0x004b45c3, RAW
        }
        return;
    }
    if (reg < 0x13) {                                      // 0x004b45cd
        CFortress *fort = self->pCurFortress;              // 0x004b45d5
        if (fort == NULL) {
            return;                                        // 0x004b45dd
        }
        // EDI = reg-9 must be <= 9 (JA exit 0x004b45ee); sub-index byte table
        // 0x004b49a8, switch table 0x004b4998. 127i-14: rb (=[fort+0x1b34]) loads
        // INSIDE each case body only (0x004b4603/4619/4640/4672; values loaded via
        // Ghidra read_memory THIS session: byte table 0x004b49a8 = 00 01 01 01 01 03
        // 02 02 02 02, jump table 0x004b4998 = 0x004b4603, 0x004b4619, 0x004b4633,
        // 0x004b498f): reg 0x0e -> index 5 -> value 3 -> 0x004b498f plain exit, the
        // 1998 code NEVER reads [fort+0x1b34] for it. The old pre-switch load deref'd
        // harness-random fort -> the repro end mismatch (orig ret / new fault at
        // newcode body+0x21). rb values are used WITHOUT NULL test (unchanged).
        switch (reg) {                                     // 0x004b45fc JMP table
        case 0x09: {                                       // 0x004b4603
            CScriptVM *rb = (CScriptVM *)(uintptr_t)fort->regBlock1b34;
            rb->unk_118 = (uint32_t)(uintptr_t)value;      // 0x004b460d, RAW
            return;
        }
        case 0x0a: case 0x0b: case 0x0c: case 0x0d: {      // 0x004b4619
            CScriptVM *rb = (CScriptVM *)(uintptr_t)fort->regBlock1b34;
            rb->pRegsF[reg - 0x0a] = (int32_t)(uintptr_t)value;   // 0x004b4629, RAW
            return;
        }
        case 0x0f: case 0x10: case 0x11: case 0x12: {      // 0x004b4633
            if (value != NULL) {                           // 0x004b4637/639
                CRT_strncpy(((CScriptVM *)(uintptr_t)fort->regBlock1b34)
                                ->szButtonLabel[reg - 0x0f],    // 0x004b4640 + LEA
                                                            // 0x1019+reg*0x20 0x4649
                            value, 0x20);                  // 0x004b4651
                // pCurFortress + rb re-read for the truncation (0x004b4656/65f):
                ((CScriptVM *)(uintptr_t)self->pCurFortress->regBlock1b34)
                    ->szButtonLabel[reg - 0x0f][0x1f] = 0; // 0x004b4665
            } else {
                ((CScriptVM *)(uintptr_t)fort->regBlock1b34)   // 0x004b4672
                    ->szButtonLabel[reg - 0x0f][0] = 0;         // 0x004b467b
            }
            return;
        }
        default:                                           // 0x0e -> 0x004b498f
            return;
        }
    }
    if (reg < 0x15) {                                      // 0x004b4688
        CEditorPlacedObject *obj = self->pCurEditorObj;    // 0x004b468c
        if (obj != NULL && reg == 0x14) {                  // 0x004b4692/69a
            char *dst = obj->szName17c;                    // +0x17c
            if (value != NULL) {
                strcpy(dst, value);                        // inline strlen+1, 0x004b46b5
            } else {
                dst[0] = 0;                                // 0x004b46d3
            }
        }
        return;
    }
    if (reg < 0x16) {                                      // 0x004b46df JC
        return;
    }
    if (reg < 0x1a) {                                      // 0x004b46e7
        CPlayerInfo *pi = (CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8; // 0x004b46ef
        if (pi == NULL || (uint32_t)((int32_t)reg - 0x16) > 3) {   // 0x004b46f7, 0x004b4708
            return;
        }
        char *dst;
        if (reg == 0x17) {                                 // 0x004b475d
            dst = (char *)(pi->pTable34 + self->unk_c4 * 0x4c + 0x10);  // 0x004b4767/774
        } else {                                           // 0x004b4715/47a5/47ed
            int off = (reg == 0x16) ? 0x5d : (reg == 0x18) ? 0x71 : 0x91;
            dst = (char *)(pi->pPlayerTable + self->nPlayerNumber * 0xb4 + off);
        }
        if (value != NULL) {
            strcpy(dst, value);                            // inline strlen+1 copy
        } else {
            dst[0] = 0;
        }
        return;
    }
    switch (reg) {                                         // 0x004b483b: reg-0x1a > 4 exits at
                                                           // 0x004b4846 JA 0x004b498f (= default below)
    case 0x1a: {                                           // 0x004b4853
        if (value != NULL) {
            strcpy((char *)((uint8_t *)g_HudState_5b6dfc + 0x11d4), value);   // 0x004b4861-882
            uint8_t *v = (uint8_t *)g_pWorldTerrain_5bc1f8;                  // no NULL test, 0x004b4884
            if (v[1] != 0) {
                v[4] = 1;                                  // 0x004b4890
            }
            uint8_t *s = g_pUnk5bbe64u;                    // 0x004b4893
            if (s[1] != 0) {
                s[2] = 1;                                  // 0x004b48a1
            }
        } else {
            ((uint8_t *)g_HudState_5b6dfc)[0x11d4] = 0;         // 0x004b48aa
        }
        return;
    }
    case 0x1b:                                             // 0x004b48b6
        if (value != NULL) {
            strcpy((char *)((uint8_t *)g_HudState_5b6dfc + 0x12d4), value);   // 0x004b48be-8e5
        } else {
            ((uint8_t *)g_HudState_5b6dfc)[0x12d4] = 0;         // 0x004b48f3
        }
        return;
    case 0x1c: case 0x1d: case 0x1e: {                     // 0x004b48ff/4931/4963
        char *dst = (reg == 0x1c) ? self->szObjective1
                    : (reg == 0x1d) ? self->szObjective2 : self->szObjective3;
        if (value != NULL) {
            CRT_strncpy(dst, value, 0x40);                 // 0x004b4911/4943/4975
            dst[0x3f] = 0;                                 // 0x004b4919/494b/497d
        } else {
            dst[0] = 0;                                    // 0x004b4925/4957/4989
        }
        return;
    }
    default:
        return;
    }
}
RE_REPLACE_SIG(0x004b4580, CScriptVM_SetStringRegister, "scriptvm", "8b44240453");

// 0x004b49e0: __thiscall CScriptVM::GetFortressRegister(uint32_t regByte), RET 4 at
// every exit (c20400). Fortress-typed register reader, mirror of SetFortressRegister
// 0x004b3e70; index = low byte of the stack arg (TEST AL 0x004b49e4), AND 0xff before
// the index math (0x004b4a15/4a47/4ad2). Asm 0x004b49e0..0x004b4b33 re-read in session
// 156; 0x13..0x18 jump table [EAX*4+0x004b4b38] (JMP 0x004b4a58). UNLIKE the setter,
// [fort+0x1b34] is dereferenced with NO null test (no TEST between 0x004b4a5f and
// 0x004b4a65 etc.) - fault parity kept.
CFortress *__attribute__((thiscall)) CScriptVM_GetFortressRegister(CScriptVM *self,
                                                                   uint32_t regArg)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b49e4
        return self->pOwnerFortress;                       // 0x004b49e8 [ECX+0xf4]
    }
    if (reg == 1) {                                        // 0x004b49f1 CMP AL,1
        return self->pCurFortress;                         // 0x004b49f5 [ECX+0xfc]
    }
    if (reg == 2) {                                        // 0x004b49fe CMP AL,2
        return self->pFortressReg2;                        // 0x004b4a02 [ECX+0xf8]
    }
    if (reg < 0x13) {                                      // JNC 0x004b4a31 at 0x004b4a0d
        int32_t idx = (int32_t)reg - 3;                    // AND 0xff 4a15, ADD -3 4a1a
        if (idx < self->nRegsB)                            // CMP signed, JGE -> 0x004b4b29
            return (CFortress *)(uintptr_t)self->pRegsB[idx];  // 0x004b4a2b [[ECX+0xcc]+i*4]
        return NULL;                                       // 0x004b4b29 XOR EAX
    }
    if (reg < 0x19) {                                      // JNC 0x004b4ac4 at 0x004b4a33
        CFortress *fort = self->pCurFortress;              // 0x004b4a39 [ECX+0xfc]
        if (fort == NULL) {                                // 0x004b4a41 TEST/JZ 4b29
            return NULL;
        }
        CFortressRegBlock *rb =
            (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34;  // loaded per case, no TEST
        switch (reg) {                                     // 0x004b4a58 JMP table
        case 0x13: return (CFortress *)(uintptr_t)rb->fieldFC;    // 0x004b4a65 [rb+0xfc]
        case 0x14: return (CFortress *)(uintptr_t)rb->arrCC[0];   // 0x004b4a74/7a [[rb+0xcc]]
        case 0x15: return (CFortress *)(uintptr_t)rb->arrCC[1];   // 0x004b4a85/8b +4
        case 0x16: return (CFortress *)(uintptr_t)rb->arrCC[2];   // 0x004b4a97/9d +8
        case 0x17: return (CFortress *)(uintptr_t)rb->arrCC[3];   // 0x004b4aa9/af +0xc
        case 0x18: return (CFortress *)(uintptr_t)rb->fieldF8;    // 0x004b4abb [rb+0xf8]
        default: return NULL;                              // guard 0x004b4a4f JA (4a52);
                                                           // unreachable: reg in 0x13..0x18
        }
    }
    if (reg < 0x1b) {                                      // JNC 0x004b4af1 at 0x004b4ac6
        CFortressComponent *comp = self->pCurComponent;    // 0x004b4ac8 [ECX+0x108]
        if (comp == NULL) {                                // 0x004b4ad0
            return NULL;
        }
        if (reg == 0x19) {                                 // SUB 0x19 JZ 0x004b4ae8
            return comp->fortress;                         // 0x004b4ae8 [ECX+0x3f0]
        }
        if (reg == 0x1a) {                                 // DEC EAX JZ 0x004b4adf
            return comp->ownerFortress;                    // 0x004b4adf [ECX+0x3f4]
        }
        return NULL;                                       // JNZ 0x004b4b29 at 0x004b4add
    }
    if (reg < 0x1c) {                                      // JNC 0x004b4b08 at 0x004b4af3
        CCameraController *cam =
            (CCameraController *)(uintptr_t)g_pCameraController_5bde80;  // 0x004b4af5
        if (cam == NULL || reg != 0x1b) {                  // TEST 0x004b4afb / re-test 4aff
            return NULL;
        }
        return cam->targetFortress;                        // 0x004b4b03 MOV EAX,[ECX] (+0x00)
    }
    if (reg == 0x1c) {                                     // AND 4b08/SUB 0x1c JZ 0x004b4b2e
        return g_pEntityListHead_574c80;                           // 0x004b4b2e MOV EAX,[0x00574c80]
                                                           // (projectile.h typed view)
    }
    if (reg == 0x1d) {                                     // DEC EAX JZ 0x004b4b1a
        CFortress *fort = self->pCurFortress;              // 0x004b4b1a [ECX+0xfc]
        if (fort != NULL) {                                // 0x004b4b20
            return fort->next;                             // 0x004b4b24 [ECX] (+0x00)
        }
    }
    return NULL;                                           // 0x004b4b15 / 0x004b4b29
}
RE_REPLACE_SIG(0x004b49e0, CScriptVM_GetFortressRegister, "scriptvm", "8b44240484");

// 0x004578f0 WorldEditor_GetFirstObjectInLayers: __attribute__((fastcall)) ECX =
// filter/layer kind, EDX = &layer counter, RET 0 both exits (0x00457919/0x0045792a c3,
// asm re-read session 156; same finding as scenevis.cpp:679 "no PUSHes -> RET 0").
// Canonical name; the former aliases WorldEditor_FirstObj (menu.cpp) and
// WorldEditor_GetFirstObject (scenevis.cpp) were unified to it in the H1 sweep (2026-11-13).
#define WorldEditor_GetFirstObjectInLayers \
    RE_FUNC(CEditorPlacedObject *(__attribute__((fastcall)) *)(int32_t filterMode, \
                                                               int32_t *pLayerIdx), \
            0x004578f0)
// 0x00457930 WorldEditor_GetNextObjectInLayers: same ECX/EDX fastcall prefix PLUS one
// stack arg (the current object, read [ESP+4] at 0x00457930) that the CALLEE pops -
// every RET is c20400 (0x00457961/0x00457974/0x0045797b) and the original call site
// 0x004b4c7e..7f is PUSH EAX; CALL with no ADD ESP. GCC has no attribute for
// ECX+EDX + one callee-popped stack arg, so use the naked-stub pattern of
// explore.cpp:1652 / fastkey.cpp:100. WARNING flagged in RE_NOTES session 156: the
// fastcall prototypes at menu.cpp:340 / scenevis.cpp:680 make GCC ALSO clean that arg
// at the caller (add esp,4) -> double pop per iteration at menu.cpp:445 and
// scenevis.cpp:827 (latent, not in this chunk).
__attribute__((naked)) static CEditorPlacedObject *WorldEditor_GetNextObjectInLayers(
    int32_t filterMode, int32_t *pLayerIdx, CEditorPlacedObject *pCur)
{
    (void)filterMode; (void)pLayerIdx; (void)pCur;
        // NOT "call 0x00457930": that encodes a PC-RELATIVE rel32 whose displacement
        // was linked against the DLL's preferred base; when ASLR rebases dinput.dll
        // (self-test process: DLL at 0x72fa0000) the call lands at base+0x187930 off
        // and faults (T17 session 237: st_scriptvm 004b4b50 case 2, EIP 0x06137930).
        // Load the absolute target into EAX first (PC-independent, like RE_FUNC):
#ifdef STRAT_STANDALONE
    // M127i-1: no operand in a naked function: GCC loaded the target into EDX
    // and "movl 8(%esp), %edx" overwrote it, so the call went to &layerIdx.
    // Load the generated pointer by symbol instead: nm build/strat_re.exe
    // "R _strat_re_callee_0x00457930" (world_editor.cpp hook). No operands ->
    // basic asm, single % like the proxy body below.
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // filterMode  (0x004b4c7b MOV ECX,[self+0x14])
        "movl 8(%esp), %edx\n\t"      // &layerIdx   (0x004b4c78 LEA EDX,[self+0x10])
        "pushl 12(%esp)\n\t"          // pCur        (0x004b4c7e PUSH EAX)
        "movl _strat_re_callee_0x00457930, %eax\n\t"
        "call *%eax\n\t"              // RET 4 at every exit: pops the pushed pCur
        "ret\n\t");
#else
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // filterMode  (0x004b4c7b MOV ECX,[self+0x14])
        "movl 8(%esp), %edx\n\t"      // &layerIdx   (0x004b4c78 LEA EDX,[self+0x10])
        "pushl 12(%esp)\n\t"          // pCur        (0x004b4c7e PUSH EAX)
        "movl $0x00457930, %eax\n\t"
        "call *%eax\n\t"              // RET 4 at every exit: pops the pushed pCur
        "ret\n\t");
#endif
}

// 0x004b4b50: __thiscall CScriptVM::GetWorldObjectRegister(uint32_t regByte), RET 4
// every exit; mirror of SetWorldObjectRegister 0x004b4060. Asm 0x004b4b50..0x004b4c97
// re-read session 156; 0x12..0x18 jump table [EAX*4+0x004b4c9c] (JMP 0x004b4bbb);
// rb = [pCurFortress+0x1b34] dereferenced with NO null test (like the fortress getter).
// +0x104 stays uint32_t in scriptvm.h (the setter stores a raw value); cast here.
CEditorPlacedObject *__attribute__((thiscall)) CScriptVM_GetWorldObjectRegister(
    CScriptVM *self, uint32_t regArg)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b4b54
        return self->pCurEditorObj;                        // 0x004b4b58 [ECX+0x100]
    }
    if (reg == 1) {                                        // 0x004b4b61
        return (CEditorPlacedObject *)(uintptr_t)self->unk_104;  // 0x004b4b65 [ECX+0x104]
    }
    if (reg < 0x12) {                                      // JNC 0x004b4b94 at 0x004b4b70
        int32_t idx = (int32_t)reg - 2;                    // AND 0xff 4b78, ADD -2 4b7d
        if (idx < self->nRegsC)                            // JGE -> 0x004b4b82/4c87
            return (CEditorPlacedObject *)(uintptr_t)self->pRegsC[idx];  // 0x004b4b8e
        return NULL;                                       // 0x004b4c87 XOR EAX
    }
    if (reg < 0x19) {                                      // JNC 0x004b4c30 at 0x004b4b96
        CFortress *fort = self->pCurFortress;              // 0x004b4b9c [ECX+0xfc]
        if (fort == NULL) {                                // 0x004b4ba4
            return NULL;
        }
        CFortressRegBlock *rb =
            (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34;  // per-case loads, no TEST
        switch (reg) {                                     // 0x004b4bbb JMP table
        case 0x12: return (CEditorPlacedObject *)(uintptr_t)rb->field100;    // 0x004b4bc8
        case 0x13: return (CEditorPlacedObject *)(uintptr_t)rb->arrD4[0];    // 0x004b4bd7/dd
        case 0x14: return (CEditorPlacedObject *)(uintptr_t)rb->arrD4[1];    // 0x004b4be8/ee
        case 0x15: return (CEditorPlacedObject *)(uintptr_t)rb->arrD4[2];    // 0x004b4bfa/00
        case 0x16: return (CEditorPlacedObject *)(uintptr_t)rb->arrD4[3];    // 0x004b4c0c/12
        case 0x17: return (CEditorPlacedObject *)(uintptr_t)fort->field1c00; // 0x004b4c18
                                                           // [fort+0x1c00], NOT the rb
        case 0x18: return (CEditorPlacedObject *)(uintptr_t)rb->field104;    // 0x004b4c27
        default: return NULL;                              // guard JA 0x004b4bb5; unreachable
        }
    }
    if (reg < 0x1b) {                                      // JNC 0x004b4c5c at 0x004b4c32
        CEditorPlacedObject *obj = self->pCurEditorObj;    // 0x004b4c34 [ECX+0x100]
        if (obj == NULL) {                                 // 0x004b4c3c
            return NULL;
        }
        if (reg == 0x19) {                                 // SUB 0x19 JZ 0x004b4c53
            return obj->linkedObject;                      // 0x004b4c53 [ECX+0x158]
        }
        if (reg == 0x1a) {                                 // DEC EAX JZ 0x004b4c4b
            return CEditorPlacedObject_FindObjectLinkingToThis(obj);  // CALL 0x004b4c4b
        }
        return NULL;                                       // JNZ 0x004b4c87 at 0x004b4c49
    }
    if (reg == 0x1b) {                                     // AND 4c5c/SUB 0x1b JZ 0x004b4c8c
        return WorldEditor_GetFirstObjectInLayers(self->unk_14, &self->unk_10);
                                                           // 0x004b4c8c..92 (NO obj guard)
    }
    if (reg == 0x1c) {                                     // DEC EAX JZ 0x004b4c6e
        CEditorPlacedObject *obj = self->pCurEditorObj;    // 0x004b4c6e [ECX+0x100]
        if (obj == NULL) {                                 // 0x004b4c76
            return NULL;
        }
        return WorldEditor_GetNextObjectInLayers(self->unk_14, &self->unk_10, obj);
                                                           // 0x004b4c78..7f
    }
    return NULL;                                           // 0x004b4c87
}
RE_REPLACE_SIG(0x004b4b50, CScriptVM_GetWorldObjectRegister, "scriptvm", "8b44240484");

// 0x004bdba0 CFortress_SelectBestEnemyComponentTarget: __thiscall(CFortress *fort in
// ECX, int32_t category on stack), stack arg POPPED BY THE CALLEE - RET 0x4 verified
// THIS session (0x004bdc8b c20400, after POP EDI/POP EBX/ADD ESP,0x14), and the only
// call site seen is this getter's 0x004b4dae PUSH EAX / 0x004bdbb1 CALL (the getter's
// entry PUSH ESI 0x004b4cc4 + exit POP ESI 0x004b4db6 keep its RET 4 aligned). That is
// exactly GCC __attribute__((thiscall)) with one stack argument - no naked stub needed.
// Body (not rebuilt): walks fort->components3d90[0..componentCount), scores each with
// sqrt(x0^2+z8^2) + rand-byte*0.01953125 + range table lookups, returns the LOWEST
// (Ghidra decompile 0x004bdc71..88 loop exit; name from M054_reply/digest).
#define CFortress_SelectBestEnemyComponentTarget \
    RE_FUNC(CFortressComponent *(__attribute__((thiscall)) *)(CFortress *, int32_t), \
            0x004bdba0)

// 0x004b4cc0: __thiscall CScriptVM::GetComponentRegister(uint32_t regByte), RET 4 every
// exit; mirror of SetComponentRegister 0x004b4210. Asm 0x004b4cc0..0x004b4e4a re-read
// session 156 (PUSH ESI at entry, POP ESI before every RET); 0x12..0x1a jump table
// [EAX*4+0x004b4e50] (JMP 0x004b4d2f); rb = [pCurFortress+0x1b34] dereferenced with NO
// null test; +0x10c/+0x160/+0x1a8 stay the shared-header fields (targetQueue[0] is the
// slot the reply called "linked component", powerTimer1a8 the slot used as the
// iteration cursor 0x004b4de0 [EAX+0x1a8]=EDX).
CFortressComponent *__attribute__((thiscall)) CScriptVM_GetComponentRegister(
    CScriptVM *self, uint32_t regArg)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b4cc5
        return self->pCurComponent;                        // 0x004b4cc9 [ECX+0x108]
    }
    if (reg == 1) {                                        // 0x004b4cd3
        return (CFortressComponent *)(uintptr_t)self->unk_10c;  // 0x004b4cd7 [ECX+0x10c]
    }
    if (reg < 0x12) {                                      // JNC 0x004b4d08 at 0x004b4ce3
        int32_t idx = (int32_t)reg - 2;                    // AND 0xff 4ceb, ADD -2 4cf0
        if (idx < self->nRegsD)                            // JGE -> 0x004b4cf5/4e47
            return (CFortressComponent *)(uintptr_t)self->pRegsD[idx];  // 0x004b4d01
        return NULL;                                       // 0x004b4e47 XOR EAX
    }
    if (reg < 0x1b) {                                      // JNC 0x004b4e2f at 0x004b4d0a
        CFortress *fort = self->pCurFortress;              // 0x004b4d10 [ECX+0xfc] (ESI)
        if (fort == NULL) {                                // 0x004b4d18
            return NULL;
        }
        // 127i-14: the exe loads rb=[fort+0x1b34] INSIDE the case bodies that use it
        // (strat_all.asm THIS session: caseD_14 004b4d58, caseD_15 004b4d6b, caseD_16
        // 004b4d7e, caseD_17 004b4d91 all MOV EX,[ESI+0x1b34]) and NEVER for caseD_18
        // (004b4da1 goes straight to [ECX+0xb4]) or cases 0x19/0x1a (which use the
        // +0x3d8c/+0x3d90 fields). The old pre-switch rb load deref'd harness-random
        // fort (repro fort=6 -> new-only fault at newcode body+0x5c, end:ret/fault).
        // rb values are still used WITHOUT a NULL test (no TEST after the loads).
        switch (reg) {                                     // 0x004b4d2f JMP table
        case 0x12: return (CFortressComponent *)(uintptr_t) // 0x004b4d36/3c
            ((CFortressRegBlock *)(uintptr_t)fort->regBlock1b34)->field108;
        case 0x13: return (CFortressComponent *)(uintptr_t) // 0x004b4d46/4c/52
            ((CFortressRegBlock *)(uintptr_t)fort->regBlock1b34)->arrDC[0];
        case 0x14: return (CFortressComponent *)(uintptr_t) // 0x004b4d58/5e/64
            ((CFortressRegBlock *)(uintptr_t)fort->regBlock1b34)->arrDC[1];
        case 0x15: return (CFortressComponent *)(uintptr_t) // 0x004b4d6b/71/77
            ((CFortressRegBlock *)(uintptr_t)fort->regBlock1b34)->arrDC[2];
        case 0x16: return (CFortressComponent *)(uintptr_t) // 0x004b4d7e/84/8a
            ((CFortressRegBlock *)(uintptr_t)fort->regBlock1b34)->arrDC[3];
        case 0x17: return (CFortressComponent *)(uintptr_t) // 0x004b4d91/97
            ((CFortressRegBlock *)(uintptr_t)fort->regBlock1b34)->field10C;
        case 0x18: {                                       // 0x004b4da1..
            // 127i-14: the old C memcpy'd the POINTER dword at self+0xb4 and trunc'd
            // with (int32_t)f -> cvttsd2si, which SATURATES (repro new arg 0x80000000)
            // and read the wrong dword. Asm THIS session (strat_all.asm 232568-72):
            // 004b4da1 MOV EAX,[ECX+0xb4] = pRegsA (int32_t* per scriptvm.h:31),
            // 004b4da7 FLD dword ptr [EAX] = float pRegsA[0] (DEREFERENCED),
            // 004b4da9 CALL 0x005283d0 __ftol (80-bit truncate toward zero, FISTP
            // qword, return LOW DWORD -> wraps mod 2^32; repro orig arg 0x46372100),
            // 004b4dae PUSH EAX, 004b4daf MOV ECX,ESI, 004b4db1 CALL 0x004bdba0.
            // Same __ftol fix as 127i-10 (stats.cpp:1167): x87.h x87_ftol.
            uint32_t bits = (uint32_t)self->pRegsA[0];     // one view (memory rule)
            float f0;
            memcpy(&f0, &bits, 4);                         // 004b4da7 FLD [EAX]
            return CFortress_SelectBestEnemyComponentTarget(
                fort, x87_ftol((ld)f0));
        }
        case 0x19: {                                       // 0x004b4dba..
            int32_t count = fort->componentCount;          // 0x004b4dba [ESI+0x3d8c] -> ESI
            for (int32_t i = 0; i < count; ++i) {          // TEST 4dc4 JLE; CMP/JL 4de7/db
                CFortress *cur = self->pCurFortress;       // RE-READ 0x004b4dc6 [ECX+0xfc]
                CFortressComponent *slot =
                    (i < cur->componentCount) ? cur->components3d90[i] : NULL;
                                                           // guard re-read 0x004b4dd1,
                                                           // XOR EAX at 0x004b4dde -> store
                                                           // at [NULL+0x1a8] faults; only
                                                           // reachable if componentCount
                                                           // shrinks mid-loop (no call in
                                                           // the loop body, so it cannot)
                slot->powerTimer1a8 = i;                   // 0x004b4de0 [EAX+0x1a8]=EDX
            }
            CFortress *cur = self->pCurFortress;           // 0x004b4deb [ECX+0xfc]
            if (cur->componentCount > 0)                   // TEST 4dfa, JLE -> 4e47 NULL
                return cur->components3d90[0];             // 0x004b4e01 [[+8]+0]
            break;                                         // -> return NULL below
        }
        case 0x1a: {                                       // 0x004b4e07..
            CFortressComponent *comp = self->pCurComponent; // 0x004b4e07 [ECX+0x108]
            if (comp != NULL) {                            // 0x004b4e0f
                int32_t next = comp->powerTimer1a8 + 1;    // 0x004b4e11 + INC 4e1d
                if (next < fort->componentCount)           // CMP [ESI+0x3d8c] 4e1e, JGE exit
                    return fort->components3d90[next];     // 0x004b4e28 [[ESI+0x3d90]+i*4]
            }
            break;                                         // -> return NULL below
        }
        default: return NULL;                              // guard 0x004b4d29 JA (CMP 8);
                                                           // unreachable: reg in 0x12..0x1a
        }
        return NULL;                                       // 0x004b4e47 via break
    }
    // 0x004b4e2f: regs >= 0x1b (0x1c..0xff exit at the 0x004b4e3b re-test)
    CFortressComponent *comp = self->pCurComponent;        // 0x004b4e2f [ECX+0x108]
    if (comp == NULL || reg != 0x1b) {                     // 0x004b4e35 / 0x004b4e3b
        return NULL;
    }
    return comp->targetQueue[0];                           // 0x004b4e3d [ECX+0x160]
                                                           // (reply: "linked component")
}
RE_REPLACE_SIG(0x004b4cc0, CScriptVM_GetComponentRegister, "scriptvm", "8b44240456");

// 0x004b4e80: __thiscall CScriptVM::GetProjectileRegister(uint32_t regByte), RET 4 every
// exit; mirror of SetProjectileRegister 0x004b4420. Asm 0x004b4e80..0x004b4f49 re-read
// session 156: NO PUSH ESI, only groups 0..2, 3..5 (bounded), and the pCurFortress rb
// group 6..0xb; regs >= 0xc fall out at the guard 0x004b4ed9 (ADD -6 / CMP 5 / JA).
// rb again dereferenced with NO null test. +0x110/+0x114 stay uint32_t (setter stores
// raw), cast here.
CProjectileOrEffect *__attribute__((thiscall)) CScriptVM_GetProjectileRegister(
    CScriptVM *self, uint32_t regArg)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b4e84
        return (CProjectileOrEffect *)(uintptr_t)self->unk_110;  // 0x004b4e88 [ECX+0x110]
    }
    if (reg == 1) {                                        // 0x004b4e91
        return (CProjectileOrEffect *)(uintptr_t)self->unk_114;  // 0x004b4e95 [ECX+0x114]
    }
    if (reg < 6) {                                         // JNC 0x004b4ec4 at 0x004b4ea0
        int32_t idx = (int32_t)reg - 2;                    // AND 0xff 4ea8, ADD -2 4ead
        if (idx < self->nRegsE)                            // JGE -> 0x004b4eb2/4f47
            return (CProjectileOrEffect *)(uintptr_t)self->pRegsE[idx];  // 0x004b4ebe
        return NULL;                                       // 0x004b4f47 XOR EAX
    }
    CFortress *fort = self->pCurFortress;                  // 0x004b4ec4 [ECX+0xfc]
    if (fort == NULL) {                                    // 0x004b4eca TEST/JZ 4f47
        return NULL;
    }
    if ((uint32_t)(reg - 6) > 5) {                         // AND 4ece, ADD -6, JA 0x004b4ed9
        return NULL;                                       // regs 0xc..0xff exit here
    }
    CFortressRegBlock *rb =
        (CFortressRegBlock *)(uintptr_t)fort->regBlock1b34;  // per-case loads, no TEST
    switch (reg) {                                         // 0x004b4edb JMP table
    case 0x6:  return (CProjectileOrEffect *)(uintptr_t)rb->field110;  // 0x004b4ee8 [rb+0x110]
    case 0x7:  return (CProjectileOrEffect *)(uintptr_t)rb->arrE4[0];  // 0x004b4ef7/fd
    case 0x8:  return (CProjectileOrEffect *)(uintptr_t)rb->arrE4[1];  // 0x004b4f08/0e
    case 0x9:  return (CProjectileOrEffect *)(uintptr_t)rb->arrE4[2];  // 0x004b4f1a/20
    case 0xa:  return (CProjectileOrEffect *)(uintptr_t)rb->arrE4[3];  // 0x004b4f2c/32
    case 0xb:  return (CProjectileOrEffect *)(uintptr_t)rb->field114;  // 0x004b4f3e [rb+0x114]
    default:   return NULL;                               // unreachable past the JA guard
    }
}
RE_REPLACE_SIG(0x004b4e80, CScriptVM_GetProjectileRegister, "scriptvm", "8b44240484");

// The 64-entry char* name table indexed by CEditorPlacedObject->record154 here
// (0x004b504f MOV EAX,[EDX*4+0x0058bc80]); component.h:601 documents the same field
// as an index into the 28-byte records at 0x0058b194 (one id, several tables).
#define g_apszWorldObjectTypeNames_58bc80 ((char *const *)(uintptr_t)0x0058bc80)

// 0x004b4f70: __thiscall CScriptVM::GetStringRegister(uint32_t regByte), RET 4 every
// exit; mirror reader of SetStringRegister 0x004b4580 (same register map; the setter's
// full per-register notes are above it). Asm 0x004b4f70..0x004b5160 re-read session 156
// (PUSH ESI entry; POP ESI + RET 4 at every exit; 0x9..0x12 byte table at 0x004b5178
// = 00 01 01 01 01 02 03 03 03 03, read with Ghidra read_memory THIS session, feeds
// switch table 0x004b5164: 0x09 -> rb+0x118, 0x0a-0x0d -> rb->pRegsF, 0x0e -> the
// fortress name at fort+0x2ed, 0x0f-0x12 -> rb->szButtonLabel; the switch(reg) below
// encodes that mapping directly, the tables are compiler artifacts). rb is dereferenced
// with NO null test (caseD_9/a/f: no TEST between [fort+0x1b34] and the field use).
char *__attribute__((thiscall)) CScriptVM_GetStringRegister(CScriptVM *self, uint32_t regArg)
{
    uint8_t reg = (uint8_t)regArg;

    if (reg == 0) {                                        // 0x004b4f75
        return (char *)(uintptr_t)self->unk_118;           // 0x004b4f79 [ECX+0x118]
    }
    if (reg < 9) {                                         // JNC 0x004b4fa8 at 0x004b4f85
        int32_t idx = (int32_t)reg - 1;                    // AND 0xff 4f8d, DEC 4f92
        if (idx < self->nRegsF)                            // JGE -> 0x004b4f95/515d
            return (char *)(uintptr_t)self->pRegsF[idx];   // 0x004b4fa1
        return NULL;                                       // 0x004b515d XOR EAX
    }
    if (reg < 0x13) {                                      // JNC 0x004b501c at 0x004b4faa
        CFortress *fort = self->pCurFortress;              // 0x004b4fac [ECX+0xfc]
        if (fort == NULL) {                                // 0x004b4fb4
            return NULL;
        }
        if ((uint32_t)(reg - 9) > 9) {                     // LEA -9 4fbf, CMP 9 JA 0x4fc5
            return NULL;
        }
        CScriptVM *rb =
            (CScriptVM *)(uintptr_t)fort->regBlock1b34;    // no TEST (I39 cast, same block)
        switch (reg) {                                     // byte table + 0x004b5164
        case 0x09:                                         // table[0] -> 0x004b4fda
            return (char *)(uintptr_t)rb->unk_118;         // 0x004b4fe0 [rb+0x118]
        case 0x0a: case 0x0b: case 0x0c: case 0x0d:        // table[1..4] -> 0x004b4fea
            return (char *)(uintptr_t)rb->pRegsF[reg - 0x0a];  // 0x004b4ff6 +reg*4-0x28,
                                                               // NO bounds test
        case 0x0e:                                         // table[5] -> 0x004b4ffe
            return (char *)(uintptr_t)fort + 0x2ed;        // LEA [ECX+0x2ed]: fortress name
                                                           // (reply m_szName_2ed; length
                                                           // not reversed - stays in
                                                           // component.h pad_2e4..0x42c)
        case 0x0f: case 0x10: case 0x11: case 0x12:        // table[6..9] -> 0x004b5008
            return rb->szButtonLabel[reg - 0x0f];          // SHL 5 0x004b500e,
                                                           // LEA rb+reg*0x20+0x1019 0x5011
        default:
            return NULL;                                   // unreachable: reg 9..0x12
        }
    }
    if (reg < 0x15) {                                      // JNC 0x004b505a at 0x004b501e
        CEditorPlacedObject *obj = self->pCurEditorObj;    // 0x004b5020 [ECX+0x100]
        if (obj == NULL) {                                 // 0x004b5028
            return NULL;
        }
        if (reg == 0x13) {                                 // SUB 0x13 JZ 0x004b5049
            return g_apszWorldObjectTypeNames_58bc80[obj->record154];  // 0x004b5049/4f
        }
        if (reg == 0x14) {                                 // DEC EAX JZ 0x004b503f
            return obj->szName17c;                         // LEA [ECX+0x17c]
        }
        return NULL;                                       // JNZ 0x004b515d at 0x004b5039
    }
    if (reg < 0x16) {                                      // JNC 0x004b5080 at 0x004b505c
        CFortressComponent *comp = self->pCurComponent;    // 0x004b505e [ECX+0x108]
        if (comp == NULL || reg != 0x15) {                 // TEST 0x004b5064 / 0x004b506c
            return NULL;
        }
        return comp->def->pszName0;                        // 0x004b5074/7a, NO null test
                                                           // on def (fault parity)
    }
    if (reg < 0x1a) {                                      // JNC 0x004b510d at 0x004b5082
        CPlayerInfo *pi = (CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8;  // 0x004b5088
        if (pi == NULL || (uint32_t)((int32_t)reg - 0x16) > 3) {  // 0x004b5090, 50a1
            return NULL;
        }
        if (reg == 0x17) {                                 // 0x004b50c5..
            return (char *)(pi->pTable34 + self->unk_c4 * 0x4c + 0x10);  // team name
        }                                                  // 0x004b4715/47a5/47ed idiom:
        int off = (reg == 0x16) ? 0x5d : (reg == 0x18) ? 0x71 : 0x91;
        return (char *)(pi->pPlayerTable + self->nPlayerNumber * 0xb4 + off);
    }
    if ((uint32_t)(reg - 0x1a) > 4) {                      // AND 0x510d, ADD -0x1a 5112,
        return NULL;                                       // CMP 4 JA 0x004b5118/515d
    }
    switch (reg) {                                         // jump table 0x004b5194
    case 0x1a: return (char *)((uint8_t *)g_HudState_5b6dfc + 0x11d4);  // 0x004b5127 LEA [EDX+0x11d4]
    case 0x1b: return (char *)((uint8_t *)g_HudState_5b6dfc + 0x12d4);  // 0x004b5136 ADD 0x12d4
    case 0x1c: return self->szObjective1;                  // 0x004b513f LEA [ECX+0x1139]
    case 0x1d: return self->szObjective2;                  // 0x004b5149 LEA [ECX+0x1179]
    default:   return self->szObjective3;                  // 0x004b5153 LEA [ECX+0x11b9]
                                                           // (only 0x1e left past the guard)
    }
}
RE_REPLACE_SIG(0x004b4f70, CScriptVM_GetStringRegister, "scriptvm", "8b44240456");

// ===================================================================================
// 0x004b51b0 CScriptVM_SetPropertyFloat - the float register/property setter
// (I40 chunk 2, M054_reply.txt). Body re-read from decomp/strat_all.asm lines
// 232862..236112 THIS session. Size 9173 (0x004b51b0..0x004b75a5; its AX-keyed jump
// tables live in the tail). Prologue 0x004b51b0: MOV EAX,[ESP+4]; SUB ESP,0xC;
// CMP AX,0x40; PUSH EBX/EBP/ESI/EDI; MOV ESI,ECX (self). Epilogue at EVERY exit:
// POP EDI/ESI/EBP/EBX; ADD ESP,0xC; RET 8 (0x004b51ea, 0x004b52f0, 0x004b7582...).
// Boundaries: CMP AX,0x40 JNC 0x004b51ed; there CMP AX,0xbb JNC 0x004b63c4 (high
// groups), else the fortress switch ADD EAX,-0x40 / CMP 0x7a / JA (0x004b5213-1e,
// table 0x004b7588); 0x004b6a84 CMP AX,0xe0 splits the camera if-chain (dd/de/df via
// SUB/CMP 0x004b6a9d-0x004b6aa8) from the engine switch (0x004b6b04); 0x004b6afa
// CMP AX,0x103 JNC splits engine 0xe0..0x102 from the stats switch. Shared bare
// return (label caseD_5c) at 0x004b757b serves missing 0x5c/0x5e, defaults and the
// camera-snap JNZ targets. Float->int = CALL 0x005283d0 (CRT __ftol, truncation).
// M054_reply.txt held against the asm EXCEPT:
//   * the 0xd3 fire-table CALL pushes THREE dwords: PUSH 0 at 0x004b68c9 (0x004b6993 in
//     the twin branch), set apart from the others by the slot-pointer arithmetic, then
//     PUSH EDI=def+0x214 at 0x004b6901 and PUSH EAX=subType at 0x004b6902, CALL
//     [EDX*4+0x00546a88] at 0x004b6903 (0x004b69cd), ECX=[ESI+0x108], no ADD ESP after:
//     the handlers are RET 0xc. (Until PT9 this said "EXACTLY 2 dwords"; with 2 pushed
//     every handler popped 4 bytes of the caller's frame and the reload of
//     self->pCurComponent at 0x004b690a read garbage -> CRASH reading [0+0x590], seen
//     when a career Training Mission 1 script fired a weapon.)
//   * 0x101 cutscene enter/exit take NO args: no ECX load at 0x004b6fae/0x004b6fbd,
//     RET 0 at 0x004bddd4/0x004bdf11 (the reply passed "self").
//   * case 0xcc stores 3dc/3e4/3e0/444 = 1 but NOT +0x3ec (0x6e stores 5 fields incl
//     3ec = 0; Ghidra + asm agree).
// ===================================================================================

// ---- new globals (Ghidra read_memory / store sites seen THIS session) ----
    // byte written at g_nHudScriptIndex_5b6f58 by property 0xfd
    // (adjacent g_FogMode_00566d18 = globals.h:279 is a DIFFERENT mode copy)
typedef uint32_t (__attribute__((stdcall)) *RE_TimeGetTimeFn)(void);
#define g_pfnTimeGetTime_6007b0   timeGetTime
#include <mmsystem.h>   // M126a: declaration for the direct timeGetTime call
    // cursor.h:177 imp_timeGetTime, same IAT slot; CALL EDI / CALL [0x006007b0]

// ---- new callees (RET n read at the callee RET and the caller's no-ADD-ESP THIS
// session; group names kept where the function is already rebuilt elsewhere) ----
#define CCameraController_SnapToTargetFortress \
    RE_FUNC(void (__attribute__((thiscall)) *)(CCameraController *), 0x004adf50)
    // RET 0 (0x004adfd8); REBUILT camera.cpp:158; CALLs 0x004b54ed/0x004b552a
#define CFortress_RefreshActiveStateFlags \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00433550)
    // RET 0 (0x0043357c); explore.cpp:1198 same name; ECX reloaded before each CALL
    // (0x004b5b70-76 and the 25 sibling sites)
#define CFortress_Shutdown \
    RE_FUNC(CFortress *(__attribute__((thiscall)) *)(CFortress *), 0x0042d870)
    // RET 0 (0x0042daed); returns the next fortress; menu.cpp:334 same name;
    // loop 0x004b6e34-43 (store +0x1f8 = 0 BEFORE the call)
#define UiTree_ShutdownAll RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x00489ad0)
    // RET 0 (0x00489c03); site 0x004b6e45; menu.cpp:346 same name
#define UiTree_InitAll RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x00488d90)
    // RET 0 (0x0048999c); site 0x004b6e4a; menu.cpp:345 same name
#define Projectile_DestroyChain \
    RE_FUNC(void (__attribute__((thiscall)) *)(CProjectileOrEffect *), 0x004e4920)
    // RET 0 (0x004e4931, wrapper: TEST ECX / PUSH 0 / CALL 0x00466590 loop); ECX =
    // list-head global (0x004b6e4f/5a/65); REBUILT menu.cpp:1053 same name
#define CUiTreeNode_CollapseEntireTree \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00481240)
    // RET 0 (0x00481273); ECX = tree-root global (0x004b6f73/88)
void __attribute__((thiscall)) CScriptVM_SetTutorialCursorTarget(
        CScriptVM *self, int32_t targetId, int32_t stackTopUnused);
    // REBUILT 0x004badb0 at the end of this file (session 164; former RE_FUNC macro,
    // direct call like PrintMessageToLog). RET 8 (0x004bb228); original site
    // 0x004b6dc9-e3: PUSH (int)fregA[0] first, PUSH (int)val, MOV ECX,ESI(self)
    // -> arg1 = val = targetId, arg2 = script stack top (never read by the callee).
void __attribute__((cdecl)) ScriptVM_EnterCutsceneMode(void);
    // REBUILT at the end of this file (I42 chunk, 0x004bdc90; former RE_FUNC macro,
    // direct call like CScriptVM_SetTutorialCursorTarget above). RET 0 (0x004bddd4);
    // original site 0x004b6fae; loads [0x005bde80] itself, no args.
void __attribute__((cdecl)) ScriptVM_ExitCutsceneMode(void);
    // REBUILT at the end of this file (0x004bdde0). RET 0 (0x004bdf11); original
    // site 0x004b6fbd; 0x004bdf20 (also rebuilt) tail-JMPs here.
#define CFortressComponent_ApplyDamage \
    RE_FUNC(long double (__attribute__((thiscall)) *)(CFortressComponent *, float, uint32_t), 0x00442e30)
    // RET 8 (0x00442fa3, returns FLD [ESI+0x550]); menu.cpp:382 same pattern: the
    // 2nd arg is PUSH EDX after MOV DL,[comp+0x3f9] (0x004b56aa-b4, upper bits stale);
    // ST0 stays 80-bit for the FCOMP [0x0053d104] at 0x004b56bd
#define CFortressComponent_RepairHealth \
    RE_FUNC(float (__attribute__((thiscall)) *)(CFortressComponent *, float, int32_t), 0x00442fb0)
    // RET 8 (0x00443167); caller FCHS/FSTP + FSTP ST0 discards the result (0x004b56e4-0x004b56f0)
#define SetActiveWeatherSystem \
    RE_FUNC(void (__attribute__((fastcall)) *)(int32_t), 0x004d82c0)
    // RET 0 (0x004d8475); REBUILT sky.cpp:1196; weatherType in ECX
    // (FLD/ftol/MOV ECX,EAX at 0x004b6c49-54)
struct CWeatherParticleSystem;               // sky.h:231 (not included here); globals.h:720
                                             // g_ActiveWeatherSystem_5e0a44 must expand
#define CWeatherParticleSystem_SetParticleDensity \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, float), 0x004d8480)
    // RET 4 (0x004d84ae/0x004d84b3); REBUILT sky.cpp:1225; site 0x004b6c86
#define CFogTableManager_SetFogParametersIfChanged \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, float, float), 0x004d4e30)
    // RET 0xc (0x004d4e66); sky.h:373 same name; ECX = 0x005be600 (0x004b6cad);
    // the mode int PUSHed is the SAME value just stored to [0x00566d14] (0x004b6cb2)
// CGameStatsScreen statistics setters [0x005bc4a8]: all thiscall ECX = stats global,
// 2 stack args (idx, int val), RET 8 (c20800 at 0x0051b1ca/0x0051b22b/0x0051b6f0 seen;
// the dump shows the same prologue/epilogue across 0x0051b1a0..0x0051b6c0). Bodies
// also notify the net layer via 0x00574644 gates (CALL 0x0040d970/0x0040dae0 seen).
// Names per M054_reply (hypothesis labels; args verified).
#define CGameStatsScreen_SetEnemyUnitsKilled \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b1a0)
#define CGameStatsScreen_SetEnemyUnitValueKilled \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b1d0)
#define CGameStatsScreen_SetEnemyFortsKilled \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b200)
#define CGameStatsScreen_SetEnemyFortValueKilled \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b230)
#define CGameStatsScreen_SetOwnUnitsLost \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b260)
#define CGameStatsScreen_SetOwnUnitValueLost \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b290)
#define CGameStatsScreen_SetOwnFortsLost \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b2c0)
#define CGameStatsScreen_SetOwnFortValueLost \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b2f0)
#define CGameStatsScreen_SetShotsFired \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b320)
#define CGameStatsScreen_SetShotsHit \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b350)
#define CGameStatsScreen_SetFloatstoneGathered \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b380)
#define CGameStatsScreen_SetOreGathered \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b3b0)
#define CGameStatsScreen_SetCrystalGathered \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b3e0)
#define CGameStatsScreen_SetObjective1Status \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b420)
#define CGameStatsScreen_SetObjective2Status \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b4a0)
#define CGameStatsScreen_SetObjective3Status \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b520)
#define CGameStatsScreen_SetPlayerVictoryFlag \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b5a0)
#define CGameStatsScreen_SetPlayerMissionTime \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b5d0)
#define CGameStatsScreen_SetTeamEnemyUnitsKilled \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b600)
#define CGameStatsScreen_SetTeamEnemyFortsKilled \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b640)
#define CGameStatsScreen_SetTeamOwnUnitsLost \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b680)
#define CGameStatsScreen_SetTeamOwnFortsLost \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0051b6c0)

// the 0x00546a88 table entry as CALLED FROM 0x004b51b0: ECX + 3 stack args, RET 0xc
// (PUSH 0 / PUSH def+0x214 / PUSH subType, see the header comment; PT9)
typedef void (__attribute__((thiscall)) *CompFireFnSite4b51b0)(CFortressComponent *,
                                                               int32_t, void *, int32_t);

void __attribute__((thiscall)) CScriptVM_SetPropertyFloat(CScriptVM *self,
                                                          uint32_t propIdArg, float val)
{
    uint16_t propId = (uint16_t)propIdArg;

    if (propId < 0x40) {                                   // 0x004b51b7/0x004b51c1
        if (self->nRegsA <= (int32_t)(uint32_t)propId)     // 0x004b51c3-0x004b51d0 JGE
            return;
        ((float *)(void *)self->pRegsA)[propId] = val;     // 0x004b51d6-0x004b51e0 FLD/FSTP
        return;
    }
    if (propId <= 0xba) {                                  // 0x004b51ed/0x004b51f1
        CFortress *fort = self->pCurFortress;              // 0x004b51f7 [ESI+0xfc]
        if (fort == NULL)                                  // 0x004b51ff-0x004b5201
            return;
        if (fort->isActive == 0)                           // 0x004b5207 CMP [+0x4700],0
            return;
        switch (propId) {                                  // 0x004b5213-24, tbl 0x004b7588
        case 0x40: fort->scriptF1b38 = val; return;        // 0x004b522f
        case 0x41: fort->scriptF1b3c = val; return;        // 0x004b5243
        case 0x42: fort->scriptF1b40 = val; return;        // 0x004b5257
        case 0x43: fort->scriptF1b44 = val; return;
        case 0x44: fort->scriptF1b48 = val; return;
        case 0x45: fort->scriptF1b4c = val; return;
        case 0x46: fort->scriptF1b50 = val; return;
        case 0x47: fort->scriptF1b54 = val; return;
        case 0x48: fort->scriptF1b58 = val; return;
        case 0x49: fort->scriptTurnLimit1b5c = val; return;
        case 0x4a: fort->scriptAccelTime1b68 = x87_ftol(val); return;    // 0x004b52f7-0xfc
        case 0x4b: fort->scriptManeuverResult1b7c = x87_ftol(val); return; // 0x004b5315
        case 0x4c:                                                     // 0x004b5325-3a
            fort->scriptAccelCmdSel1b6c = x87_ftol(val);
            self->pCurFortress->scriptManeuverGate1b74 = 0;
            return;
        case 0x4d: fort->scriptManeuverGate1b74 = x87_ftol(val); return;  // 0x004b5353
        case 0x4e:
            fort->scriptTargetVel1b80 = val;
            self->pCurFortress->scriptManeuverGate1b74 = 1;
            return;
        case 0x4f:
            fort->scriptVelCmd1b70 = x87_ftol(val);
            self->pCurFortress->scriptManeuverMode1b78 = 0;
            return;
        case 0x50: fort->scriptManeuverMode1b78 = x87_ftol(val); return;
        case 0x51:
            fort->scriptTargetHeading1b84 = val;
            self->pCurFortress->scriptManeuverMode1b78 = 1;
            return;
        case 0x52: fort->f1bf8 = val; return;
        case 0x53: fort->f1bfc = val; return;
        case 0x54:
            fort->scriptAiPoint1be8[0] = val;
            self->pCurFortress->scriptDirty1b60 = 0;       // LAB_004b5433 (0x54/0x55/0x56)
            self->pCurFortress->scriptDirty1b64 = 0;
            return;
        case 0x55:
            fort->scriptAiPoint1be8[1] = val;
            self->pCurFortress->scriptDirty1b60 = 0;
            self->pCurFortress->scriptDirty1b64 = 0;
            return;
        case 0x56:
            fort->scriptAiPoint1be8[2] = val;
            self->pCurFortress->scriptDirty1b60 = 0;
            self->pCurFortress->scriptDirty1b64 = 0;
            return;
        case 0x57:                                         // float BITS into a uint32
            *(float *)(void *)&fort->scriptAiHeading1bf4 = val;
            return;
        case 0x58: fort->f1d68 = val; return;              // reply "floatstone"
        case 0x59: fort->floatstone = val; return;         // reply "ore"
        case 0x5a: fort->f1d6c = val; return;              // reply "wood"
        case 0x5b:
            fort->heading = val;                          // 0x004b54cf MOV [EDI+0x20c]
            self->pCurFortress->prevHeading210 = val;     // (0x210 store)
            goto snapPath;
        case 0x5d:
            fort->posX = val;                             // 0x004b54d1 [+0x1fc]
            self->pCurFortress->prevPosX204 = val;        // [+0x204]
            goto snapPath;
        case 0x5f:
            fort->posZ = val;                             // LAB_004b5514 [+0x200]
            self->pCurFortress->prevPosZ208 = val;        // [+0x208]
snapPath:   {
            CCameraController *cam =
                (CCameraController *)(uintptr_t)g_pCameraController_5bde80;
            if (cam->targetFortress == self->pCurFortress)     // 0x004b54e3-4e7 / 0x004b5520-24
                CCameraController_SnapToTargetFortress(cam);   // 0x004b54ed / 0x004b552a
            return;                                          // JNZ -> 0x004b757b
        }
        case 0x60: {
            // 0x004b5539-0x004b5584: FLD [0x0053d0e8]; FMUL [0x0053d0f4] (x87 product),
            // FLD heading; FSUBP -> cos(heading - pi*0.5) * val at +0x23c, then
            // cos([+0xfc]->heading) * val at +0x240 (re-read +0xfc)
            float c1 = FastMath_Cos((float)((long double)fort->heading
                                    - (long double)g_fPi_53d0e8
                                    * (long double)g_fHalf_53d0f4));
            self->pCurFortress->velX23c = c1 * val;         // 0x004b5562 FSTP [ECX+0x23c]
            float c2 = FastMath_Cos(self->pCurFortress->heading); // 0x004b556e-75
            self->pCurFortress->velZ240 = c2 * val;         // 0x004b5584 FSTP [ECX+0x240]
            return;
        }
        case 0x61: fort->scriptF1b88 = val; return;
        case 0x62: fort->scriptF1b8c = val; return;
        case 0x63: fort->scriptF1b90 = val; return;
        case 0x64: fort->scriptF1b94 = val; return;
        case 0x65: fort->scriptF1b98 = val; return;
        case 0x66: fort->scriptF1b9c = val; return;
        case 0x67: fort->scriptF1ba0 = val; return;
        case 0x68: fort->scriptF1ba4 = val; return;
        case 0x6c: fort->scriptF1bb4 = val; return;
        case 0x6d: fort->scriptF1bb8 = val; return;
        case 0x6e: {
            // damage-fraction over all components; count snapshot for the outer bound,
            // re-read per iteration for the array bound (NULL = fault parity, as original)
            int32_t n = fort->componentCount;
            for (int32_t i = 0; i < n; ++i) {
                CFortress *cf = self->pCurFortress;
                CFortressComponent *c = (i < cf->componentCount)
                                            ? cf->components3d90[i] : NULL;
                long double delta87 = (long double)c->curHealth550
                                      - (long double)c->def->maxHealth28 * (long double)val;
                volatile float delta = (float)delta87;
                if (delta87 > (long double)g_fZero_53d104) {
                    long double hp = CFortressComponent_ApplyDamage(c, delta,
                                                                    c->ownerPlayer);
                    // 004b56bd FCOMP 0.0 + 004b56c5 TEST AH,0x40 (C3): the death block
                    // runs when hp == 0.0 OR UNORDERED (M144-56, M143h gap).
                    if (x87_c3(hp, 0.0L)) {                // FCOMP [0x0053d104] 0x004b56bd
                        CCameraController *cam =
                            (CCameraController *)(uintptr_t)g_pCameraController_5bde80;
                        CFortress *tf = cam->targetFortress;
                        float y = tf->posY;                // [+0x294]
                        float s1 = FastMath_Cos((float)((long double)tf->heading
                                       - (long double)g_fPi_53d0e8
                                       * (long double)g_fHalf_53d0f4));
                        float c1 = FastMath_Cos(tf->heading);
                        float x = (float)(((long double)s1 * (long double)c->localPos.z
                                         + (long double)c1 * (long double)c->localPos.x)
                                        + (long double)tf->posX);
                        float s2 = FastMath_Cos((float)((long double)tf->heading
                                       - (long double)g_fPi_53d0e8
                                       * (long double)g_fHalf_53d0f4));
                        float c2 = FastMath_Cos(tf->heading);
                        float z = (float)(((long double)c2 * (long double)c->localPos.z
                                         + (long double)tf->posZ)
                                        - (long double)s2 * (long double)c->localPos.x);
                        int32_t cue;
                        // 004b57ad/004b57c1 FCOMP 6.0 + TEST AH,0x41 and
                        // 004b57e5../004b57bf TEST AH,0x41 (M144-56): each JNZ takes
                        // the arm for "<= OR UNORDERED" -> NaN fSize0c yields cue 2.
                        if (x87_c0c3((long double)c->def->fSize0c, 6.0L))
                            cue = x87_c0c3((long double)c->def->fSize0c, 3.0L) ? 2 : 1;
                        else
                            cue = 0;
                        SoundSetChannelPos(g_SoundMgr_5b78c8, cue, x, y, z, 0); // ECX 0x004b57d2
                        c->unk3dc = 1;                     // 0x004b5825-..: 1.4e-45 =
                        c->unk3e4 = 1;                     // DWORD 1 float stores
                        c->unk3e0 = 1;
                        c->unk3ec = 0;                     // 0x6e ONLY (not 0xcc)
                        c->unk444 = 1;
                        return;                            // death breaks the loop
                    }
                } else if (x87_c0((long double)delta, 0.0L)) {
                    // 004b56cc FLD slot; FCOMP 0.0; 004b56d8 TEST AH,0x1 + JZ: the
                    // repair runs when delta < 0.0 OR UNORDERED (M144-56); the delta87
                    // gate at 004b56a5 TEST AH,0x41 routes a NaN delta87 here too.
                    CFortressComponent_RepairHealth(c, -delta, 0);   // 0x004b56eb
                }
            }
            return;
        }
        case 0x6f: {
            int32_t n = fort->componentCount;
            for (int32_t i = 0; i < n; ++i) {
                CFortress *cf = self->pCurFortress;
                CFortressComponent *c = (i < cf->componentCount)
                                            ? cf->components3d90[i] : NULL;
                c->energy = c->unk554 * val;
            }
            return;
        }
        case 0x70: fort->team = x87_ftol(val); return;
        case 0x71: fort->i1bbc = x87_ftol(val); return;
        case 0x72: fort->f1bc0 = val; return;
        case 0x73: fort->aiTargetType1bc4 = x87_ftol(val); return;
        case 0x74: fort->i1bc8 = x87_ftol(val); return;
        case 0x80: {
            CScriptVM *rb = (CScriptVM *)(uintptr_t)fort->regBlock1b34; // NO null test
            rb->bResetEntryPoint = 1;
            ((CScriptVM *)(uintptr_t)self->pCurFortress->regBlock1b34)->nEntryIndex
                = x87_ftol(val);                            // [ECX+0xfc] re-read (Ghidra)
            return;
        }
        case 0x81: fort->avoidTerrain1bcc = x87_ftol(val); return;
        case 0x82: fort->avoidFortresses1bd0 = x87_ftol(val); return;
        case 0x83: fort->avoidHazards1bd4 = x87_ftol(val); return;
        case 0x84: {
            int32_t iv = x87_ftol(val);
            fort->i1be4 = iv;
            int32_t n = self->pCurFortress->componentCount;
            for (int32_t i = 0; i < n; ++i) {
                CFortress *cf = self->pCurFortress;
                CFortressComponent *c = (i < cf->componentCount)
                                            ? cf->components3d90[i] : NULL;
                c->i180 = iv;
                c->i190 = 0;
            }
            return;
        }
        case 0x85: {
            uint32_t f2 = fort->flags2e0;
            if (x87_c3(val, 0.0f)) {                        // FCOMP+TEST AH,0x40 pattern:
                fort->flags2e0 = f2 & ~0x800u;
                return;
            }
            if ((f2 & 0x800u) == 0) {
                fort->flags2e0 = f2 | 0x800u;
                CFortress *fortReload = self->pCurFortress; // re-read [ESI+0xfc] 0x004b5a3b
                SoundSetChannelPos(g_SoundMgr_5b78c8, 0x9a, fortReload->posX, g_DefaultWeatherCamY_589a84,
                                   fortReload->posZ, 0);    // 0x004b5a2d-44
                uint32_t t1 = (g_ClockPauseCount_5bd960 != 0)
                                  ? (uint32_t)g_ClockPausedAt_5bd964
                                  : ((uint32_t)g_pfnTimeGetTime_6007b0()
                                     - (uint32_t)g_ClockBaseTick_5bd968);
                self->pCurFortress->timer310 = (int32_t)t1;  // 0x004b5a67
                uint32_t t2 = (g_ClockPauseCount_5bd960 != 0)
                                  ? (uint32_t)g_ClockPausedAt_5bd964
                                  : ((uint32_t)g_pfnTimeGetTime_6007b0()
                                     - (uint32_t)g_ClockBaseTick_5bd968);
                self->pCurFortress->timer314 = (int32_t)t2;
                return;
            }
            return;                                         // bit already set: no-op
        }
        case 0x86: {
            int32_t now = (g_ClockPauseCount_5bd960 != 0)
                              ? g_ClockPausedAt_5bd964
                              : (int32_t)((uint32_t)g_pfnTimeGetTime_6007b0()
                                          - (uint32_t)g_ClockBaseTick_5bd968);
            int32_t intVal = x87_ftol(val);
            self->pCurFortress->timer310
                = (int32_t)((uint32_t)now - (uint32_t)intVal + 10000u);
            return;
        }
        case 0x87: fort->i514 = x87_ftol(val); return;
        case 0x88: fort->race_1d78 = (int8_t)x87_ftol(val); return;
        case 0x89: fort->techLevel_1d74 = val; return;
        // M143h #58: all flags10 cases 0x92-0x96/0x98-0xa9 test FCOMP 0.0 + TEST AH,0x40
        // (first site 0x004b5b5a/0x004b5b62): set only when ordered AND != 0; NaN -> C3 -> clear arm.
        case 0x92:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x100u; else fort->flags10 &= ~0x100u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x93:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x200u; else fort->flags10 &= ~0x200u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x94:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x400u; else fort->flags10 &= ~0x400u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x95:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x800u; else fort->flags10 &= ~0x800u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x96:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x1u; else fort->flags10 &= ~0x1u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x97: fort->i174 = x87_ftol(val); return;
        case 0x98:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x2000u; else fort->flags10 &= ~0x2000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x99:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x4000u; else fort->flags10 &= ~0x4000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x9a:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x8000u; else fort->flags10 &= ~0x8000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x9b:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x10000u; else fort->flags10 &= ~0x10000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x9c:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x20000u; else fort->flags10 &= ~0x20000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x9d:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x40000u; else fort->flags10 &= ~0x40000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x9e:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x80000u; else fort->flags10 &= ~0x80000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0x9f:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x200000u; else fort->flags10 &= ~0x200000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa0:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x400000u; else fort->flags10 &= ~0x400000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa1:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x800000u; else fort->flags10 &= ~0x800000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa2:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x2000000u; else fort->flags10 &= ~0x2000000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa3:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x4000000u; else fort->flags10 &= ~0x4000000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa4:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x8000000u; else fort->flags10 &= ~0x8000000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa5:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x10000000u; else fort->flags10 &= ~0x10000000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa6:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x20000000u; else fort->flags10 &= ~0x20000000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa7:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x2u; else fort->flags10 &= ~0x2u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa8:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x4u; else fort->flags10 &= ~0x4u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xa9:
            if (!x87_c3(val, 0.0f)) fort->flags10 |= 0x80000000u; else fort->flags10 &= ~0x80000000u;
            CFortress_RefreshActiveStateFlags(self->pCurFortress);
            return;
        case 0xaa: fort->i1f4 = x87_ftol(val); return;
        case 0xab: fort->field1f8 = x87_ftol(val); return;
        case 0xac: fort->f218 = val; return;
        case 0xad: fort->f21c = val; return;
        case 0xb0: case 0xb1: case 0xb2: case 0xb3: {
            CScriptVM *rb = (CScriptVM *)(uintptr_t)fort->regBlock1b34; // NO null test
            ((float *)(void *)rb->pRegsA)[propId - 0xb0] = val;
            return;
        }
        case 0xb4: case 0xb5: case 0xb6: case 0xb7: case 0xb8: {
            CScriptVM *rb = (CScriptVM *)(uintptr_t)fort->regBlock1b34; // NO null test
            int8_t b = (int8_t)x87_ftol(val);
            switch (propId) {                              // [rb+0x1130..0x1134]
            case 0xb4: rb->bFlag1130 = b; break;
            case 0xb5: rb->bButtonFlags[0] = b; break;     // 0x1131
            case 0xb6: rb->bButtonFlags[1] = b; break;
            case 0xb7: rb->bButtonFlags[2] = b; break;
            default:   rb->bButtonFlags[3] = b; break;     // 0x1134
            }
            return;
        }
        case 0xba: fort->b12c = (int8_t)x87_ftol(val); return;
        default:
            return;                                        // 0x5c/0x5e/0x69-0x6b/0x75-0x7f/
        }                                                  // 0x8a-0x91/0xae/0xaf/0xb9
    }
    if (propId < 0xc9) {                                   // 0x004b63c4 group 2
        CEditorPlacedObject *obj = self->pCurEditorObj;    // [ECX+0x100], NULL gate
        if (obj == NULL)
            return;
        switch (propId) {
        case 0xbf:
            if (x87_c3(val, 0.0f)) obj->value168 &= ~1u; else obj->value168 |= 1;  // C3: ==0 or NaN
            return;
        case 0xc0: obj->f16c = val; return;
        case 0xc1: obj->f170 = obj->f16c * val; return;
        case 0xc2:
            if (x87_c3(val, 0.0f)) obj->value168 &= ~2u; else obj->value168 |= 2;  // C3: ==0 or NaN
            return;
        case 0xc3: obj->i174 = x87_ftol(val); return;
        case 0xc4: obj->revealBitIdx178 = x87_ftol(val); return;
        case 0xc5: *(float *)(void *)&obj->dw19c[0] = val; return;
        case 0xc6: *(float *)(void *)&obj->dw19c[1] = val; return;
        case 0xc7: *(float *)(void *)&obj->dw19c[2] = val; return;
        case 0xc8: *(float *)(void *)&obj->dw19c[3] = val; return;
        default: return;                                   // 0xbb-0xbe, 0xc5.. ok above
        }
    }
    if (propId < 0xdd) {
        CFortressComponent *comp = self->pCurComponent;    // [ECX+0x108], NULL gate
        if (comp == NULL)
            return;
        switch (propId) {
        case 0xcc: {                                       // single-component damage
            long double delta87 = (long double)comp->curHealth550
                                  - (long double)comp->def->maxHealth28 * (long double)val;
            volatile float delta = (float)delta87;
            if (delta87 > (long double)g_fZero_53d104) {
                long double hp = CFortressComponent_ApplyDamage(comp, delta,
                                                                comp->ownerPlayer);
                // 004b6589 FCOMP 0.0 + 004b6591 TEST AH,0x40; JZ e757b skips the death
                // block only when NOT C3 -> hp == 0.0 OR NaN enters it (M144-56).
                if (x87_c3(hp, 0.0L)) {
                    CCameraController *cam =
                        (CCameraController *)(uintptr_t)g_pCameraController_5bde80;
                    CFortressComponent *c = self->pCurComponent;   // re-read [ESI+0x108]
                    CFortress *tf = cam->targetFortress;           // iVar9 = *DAT_5bde80
                    float y = tf->posY;
                    float s1 = FastMath_Cos((float)((long double)tf->heading
                                   - (long double)g_fPi_53d0e8
                                   * (long double)g_fHalf_53d0f4));
                    float c1 = FastMath_Cos(tf->heading);
                    float x = (float)(((long double)s1 * (long double)c->localPos.z
                                     + (long double)c1 * (long double)c->localPos.x)
                                    + (long double)tf->posX);
                    float s2 = FastMath_Cos((float)((long double)tf->heading
                                   - (long double)g_fPi_53d0e8
                                   * (long double)g_fHalf_53d0f4));
                    float c2 = FastMath_Cos(tf->heading);
                    float z = (float)(((long double)c2 * (long double)c->localPos.z
                                     + (long double)tf->posZ)
                                    - (long double)s2 * (long double)c->localPos.x);
                    int32_t cue;
                    // 004b6649 FCOMP 6.0 + 004b6662 TEST AH,0x41 JNZ and
                    // 004b6689 FCOMP 3.0 + 004b6699 TEST AH,0x41 JNZ: "<= OR
                    // UNORDERED" arms -> NaN fSize0c yields cue 2 (M144-56).
                    if (x87_c0c3((long double)c->def->fSize0c, 6.0L))
                        cue = x87_c0c3((long double)c->def->fSize0c, 3.0L) ? 2 : 1;
                    else
                        cue = 0;
                    SoundSetChannelPos(g_SoundMgr_5b78c8, cue, x, y, z, 0);
                    c->unk3dc = 1; c->unk3e4 = 1; c->unk3e0 = 1;
                    c->unk444 = 1;                         // NO +0x3ec store here
                    return;
                }
            } else if (x87_c0((long double)delta, 0.0L)) {
                // 004b6700 FLD slot; FCOMP 0.0; 004b670c TEST AH,0x1 + JZ e757b:
                // repair on delta < 0.0 OR UNORDERED; the gate 004b656d TEST AH,0x41
                // JNZ routes NaN delta87 into this arm (M144-56).
                CFortressComponent_RepairHealth(comp, -delta, 0);
            }
            return;
        }
        case 0xcd: comp->energy = comp->unk554 * val; return;
        case 0xce:
            if (x87_c3(val, 0.0f)) comp->specialFlags &= ~0x20u; else comp->specialFlags |= 0x20u;
            return;
        case 0xcf:                                         // INVERTED vs 0xce
            if (!x87_c3(val, 0.0f)) comp->specialFlags &= ~4u; else comp->specialFlags |= 4u;
            return;
        case 0xd0:
            if (x87_c3(val, 0.0f)) comp->stateFlags &= ~4u; else comp->stateFlags |= 4u;
            return;
        case 0xd1: comp->powerPriority5c0 = x87_ftol(val); return;
        case 0xd2:
            comp->i180 = x87_ftol(val);
            self->pCurComponent->i190 = 0;
            return;
        case 0xd3: {                                       // fire one shot (reload math)
            if ((comp->stateFlags & 1u) == 0)
                return;
            CComponentDef *def = comp->def;
            if ((def->flags0e4 & 0xc00000u) != 0xc00000u)
                return;
            // 004b6870 FCOMP 0.0 + TEST AH,0x41 JNZ e951: gate <= 0 OR NaN picks the
            // unk554 arm. The three return gates are FCOMP + TEST AH,0x1 + JNZ e757b
            // (004b6887/688f energy vs shotEnergy, 004b6951/6959 energy vs unk554,
            // 004b689e/68a6 and 004b6968/6970 unk590 vs unk58c): return when C0 =
            // BELOW **or UNORDERED** -> a NaN value never fires (M144-56).
            if (def->energyGate1b4 > 0.0f) {
                if (x87_c0((long double)comp->energy, (long double)comp->shotEnergy)) // [+0x598]
                    return;
            } else {
                if (x87_c0((long double)comp->energy, (long double)comp->unk554))
                    return;
            }
            if (x87_c0((long double)comp->unk590, (long double)comp->unk58c))
                return;
            if (def->fireFnIndex != 0) {
                comp->curSlot = 7;                         // [+0x3d8] = 7
                CFortressComponent *cc = self->pCurComponent;    // re-read
                cc->slotData = (BehaviorWord *)&cc->slotBlock[cc->curSlot][0];
                                             // 0x004b68d4 LEA +0x1d8
                CFortressComponent *fc = self->pCurComponent;    // 0x004b68e1 ECX re-read
                CComponentDef *fd = fc->def;               // 0x004b68e7 [+0x54c]
                ((CompFireFnSite4b51b0 *)g_ComponentFireFnTable_546a88)[
                    (int32_t)fd->fireFnIndex]              // MOVSX [+0x226]
                    (fc, (int32_t)fd->fireFnArg,           // PUSH EAX MOVSX [+0x227]
                     fd->fireData214,                      // PUSH EDI def+0x214
                     0);                                   // 0x004b68c9 PUSH 0x0
            }
            CFortressComponent *r = self->pCurComponent;   // 0x004b690a reload
            r->unk590 = (float)((long double)r->unk590 - (long double)r->unk58c);
            r = self->pCurComponent;                       // 0x004b691f reload
            r->unk590 = (float)((long double)r->unk590
                              - (long double)x87_ftol((long double)r->unk590));  // ftol fraction removal
            return;
        }
        case 0xd4: comp->i194 = x87_ftol(val); return;
        case 0xd9: comp->f52c = val; return;
        case 0xda: comp->f530 = val; return;
        case 0xdb: comp->f534 = val; return;
        case 0xdc: comp->f538 = val; return;
        default: return;                                   // 0xc9-0xcb, 0xd5-0xd8
        }
    }
    if (propId > 0xdf) {                                   // 0x004b6a84 CMP AX,0xe0 JNC
        if (propId <= 0x102) {                             // 0x004b6afa CMP AX,0x103 JNC
                    switch (propId) {                      // switch 0x004b6b04
                    case 0xe2: g_5b89bc = x87_ftol(val); return;
                    case 0xe3: case 0xe4: case 0xe5: case 0xe6:
                    case 0xe7: case 0xe8: case 0xe9: case 0xea: {
                        CScriptVM *mvm =                   // [0x005bdeac] NO null test
                            (CScriptVM *)(uintptr_t)g_MissionScriptVM_5bdeac;
                        ((float *)(void *)mvm->pRegsA)[propId - 0xe3] = val;
                        return;
                    }
                    case 0xeb: self->unk_14 = x87_ftol(val); return;  // "iter filter mode"
                    case 0xec: self->unk_10 = x87_ftol(val); return;  // "iter layer idx"
                    case 0xed: {
                        int32_t weatherType = x87_ftol(val);
                        self->unk_127c = weatherType;      // 0x004b6c54
                        SetActiveWeatherSystem(weatherType); // ECX = same value, 0x004b6c5a
                        return;
                    }
                    case 0xee:
                        *(float *)(void *)&self->unk_1280 = val;  // RAW store 0x004b6c6d
                        if (g_ActiveWeatherSystem_5e0a44 != NULL) // 0x004b6c73-7b
                            CWeatherParticleSystem_SetParticleDensity(
                                g_ActiveWeatherSystem_5e0a44, val);  // 0x004b6c86
                        return;
                    case 0xef: {
                        int32_t fogMode = x87_ftol(val);
                        g_nFogMode_566d14 = fogMode;       // MOV [0x00566d14] 0x004b6cb2
                        CFogTableManager_SetFogParametersIfChanged(
                            g_FogTableManager_5be600, fogMode,
                            g_FogStart_00566d0c, g_FogEnd_00566d10);  // 0x004b6cb7
                        return;
                    }
                    case 0xf0: g_FogStart_00566d0c = val; return;
                    case 0xf1: g_FogEnd_00566d10 = val; return;
                    case 0xf2: self->bFlag1135 = (int8_t)x87_ftol(val); return;
                    case 0xf3: self->unk_1136[0] = (int8_t)x87_ftol(val); return;
                    case 0xf4: self->unk_1136[1] = (int8_t)x87_ftol(val); return;
                    case 0xf5: self->unk_1136[2] = (int8_t)x87_ftol(val); return;
                    case 0xf6: g_bUseAltInputBuffer = x87_ftol(val); return;
                    case 0xf7: g_AltInputLive[0] = (uint8_t)x87_ftol(val); return; // AL
                    case 0xf8: g_AltInputLive[1] = (uint8_t)x87_ftol(val); return; // stores
                    case 0xf9: g_AltInputLive[2] = (uint8_t)x87_ftol(val); return; // 0x004b6d72..
                    case 0xfa: g_AltInputLive[3] = (uint8_t)x87_ftol(val); return; // 0x004b6d..
                    case 0xfb:
                        CScriptVM_SetTutorialCursorTarget(
                            self, x87_ftol(val),
                            x87_ftol((long double)*(float *)(void *)self->pRegsA));  // 0x004b6dc9-0de3:
                            // PUSH fregA0 then (int)val, MOV ECX,ESI
                        return;
                    case 0xfc: g_nHudScriptIndex_5b6f58 = x87_ftol(val); return;
                    case 0xfd:
                        g_abSlotStates_5b6ea8[g_nHudScriptIndex_5b6f58]
                            = (uint8_t)x87_ftol(val);
                        return;
                    case 0xfe: {
                        CFortress *f = g_pEntityListHead_574c80;     // 0x004b6e29 [0x00574c80]
                        if (f != NULL) {
                            do {
                                f->field1f8 = 0;           // store BEFORE call 0x004b6e36
                                f = CFortress_Shutdown(f); // returns next 0x004b6e3c
                            } while (f != NULL);
                        }
                        UiTree_ShutdownAll();              // 0x004b6e45
                        UiTree_InitAll();                  // 0x004b6e4a
                        Projectile_DestroyChain(g_pObjListA_5acc40); // ECX 0x004b6e4f-55
                        Projectile_DestroyChain(g_pObjListB_5acc08); // 0x004b6e5a-60
                        Projectile_DestroyChain(g_pObjListC_5acbd8); // 0x004b6e65-6b
                        self->consoleWriteIdx = 0;                 // 0x004b6e76
                        for (int i = 0; i < 16; ++i)       // consoleLines[i][0] = 0 loop
                            self->consoleLines[i][0] = '\0';
                        *(uint16_t *)((uint8_t *)g_HudState_5b6dfc + 0x13e4) = 1;
                        g_bShowRangeRings_5b9cd0 = 1;
                        self->consoleWriteIdx = 0;                 // the whole block runs twice
                        for (int i = 0; i < 16; ++i)
                            self->consoleLines[i][0] = '\0';
                        *(uint16_t *)((uint8_t *)g_HudState_5b6dfc + 0x13e4) = 1;
                        g_dwMapView_5b7194 = 0;
                        g_5b7198 = 0;
                        g_5b89bc = 0;
                        return;
                    }
                    case 0xff: {
                        CCameraController_ResetStateForFortress(
                            (CCameraController *)(uintptr_t)g_pCameraController_5bde80);
                            // ECX = [0x005bde80] 0x004b6ee5/004b6eeb
                        int32_t n = self->pCurFortress->componentCount;
                        for (int32_t i = 0; i < n; ++i) {
                            CFortress *cf = self->pCurFortress;
                            CFortressComponent *c = (i < cf->componentCount)
                                        ? cf->components3d90[i] : NULL;
                            c->i154 = 0;                   // 0x154 before 0x150 (Ghidra)
                            c->i150 = 0;
                            c->unk590 = 5000.0f;           // FLD/FSTP 0x459C4000
                        }
                        g_nProjCounter_5acbbc = g_uDefault_589928;
                        g_nProjCounter_5acc04 = g_uDefault_589938;
                        g_nProjCounter_5acc20 = g_uDefault_589948;
                        return;
                    }
                    case 0x100: {
                        CCameraController *cam2 =
                            (CCameraController *)(uintptr_t)g_pCameraController_5bde80;
                        if (cam2->mode38 == 0)             // 0x004b6f6c TEST [ECX+0x38]
                            CUiTreeNode_CollapseEntireTree(g_pUIWindowRoot1);
                                                         // [0x005b70dc] 0x004b6f73-79
                        else
                            CUiTreeNode_CollapseEntireTree((CUIWindow *)g_uiBuildTree2);
                                                         // [0x005b6f5c] 0x004b6f88-8e
                        return;
                    }
                    case 0x101: {
                        if (x87_c3(val, 0.0f))             // FCOMP 0.0 + TEST AH,0x40 (0x004b6fa1
                            ScriptVM_ExitCutsceneMode();   // -6fa9): ==0 OR NaN -> exit; 0x004b6fbd
                        else
                            ScriptVM_EnterCutsceneMode();  // 0x004b6fae
                        return;
                    }
                    case 0x102:
                        self->bUnk_c8 = x87_c3(val, 0.0f) ? 0 : 1;   // byte store [+0xc8]; C3: ==0 or NaN
                        return;
                    default:
                        return;                           // 0xe0/0xe1
                    }
                }
                {
                    if (g_GameStats_5bc4a8 == NULL)       // stats-object gate
                        return;
                    CPlayerInfo *st = (CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8;
                    switch (propId) {
                    case 0x103: CGameStatsScreen_SetEnemyUnitsKilled(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x104: CGameStatsScreen_SetEnemyUnitValueKilled(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x105: CGameStatsScreen_SetEnemyFortsKilled(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x106: CGameStatsScreen_SetEnemyFortValueKilled(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x107: CGameStatsScreen_SetOwnUnitsLost(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x108: CGameStatsScreen_SetOwnUnitValueLost(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x109: CGameStatsScreen_SetOwnFortsLost(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x10a: CGameStatsScreen_SetOwnFortValueLost(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x10b: {                         // [stats+0x28]+player*0xb4+0x48
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        *(int32_t *)(ent + 0x48) = x87_ftol(val);
                        return;
                    }
                    case 0x10c: CGameStatsScreen_SetShotsFired(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x10d: CGameStatsScreen_SetShotsHit(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x10e:
                        if (g_NetSession_574644 == NULL)
                            CGameStatsScreen_SetFloatstoneGathered(
                                g_GameStats_5bc4a8, self->nPlayerNumber, x87_ftol(val));
                        return;
                    case 0x10f:
                        if (g_NetSession_574644 == NULL)
                            CGameStatsScreen_SetOreGathered(
                                g_GameStats_5bc4a8, self->nPlayerNumber, x87_ftol(val));
                        return;
                    case 0x110:
                        if (g_NetSession_574644 == NULL)
                            CGameStatsScreen_SetCrystalGathered(
                                g_GameStats_5bc4a8, self->nPlayerNumber, x87_ftol(val));
                        return;
                    case 0x111: CGameStatsScreen_SetObjective1Status(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x112: CGameStatsScreen_SetObjective2Status(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x113: CGameStatsScreen_SetObjective3Status(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x114: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        *(int32_t *)(ent + 0x50) = x87_ftol(val);
                        return;
                    }
                    case 0x115: CGameStatsScreen_SetPlayerMissionTime(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x116: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        *(int32_t *)(ent + 0x4c) = x87_ftol(val);
                        return;
                    }
                    case 0x117: CGameStatsScreen_SetPlayerVictoryFlag(
                                    g_GameStats_5bc4a8, self->nPlayerNumber,
                                    x87_ftol(val)); return;
                    case 0x118: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        ent[0x55] = (uint8_t)x87_ftol(val);
                        return;
                    }
                    case 0x119: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        ent[0x56] = (uint8_t)x87_ftol(val);
                        return;
                    }
                    case 0x11a: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        ent[0x57] = (uint8_t)x87_ftol(val);
                        return;
                    }
                    case 0x11b: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        ent[0x58] = (uint8_t)x87_ftol(val);
                        return;
                    }
                    case 0x11c: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        ent[0x59] = (uint8_t)x87_ftol(val);
                        return;
                    }
                    case 0x11d: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        ent[0x5a] = (uint8_t)x87_ftol(val);
                        return;
                    }
                    case 0x11e: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        ent[0x5b] = (uint8_t)x87_ftol(val);
                        return;
                    }
                    case 0x11f: {
                        uint8_t *ent = st->pPlayerTable
                                     + (uint32_t)self->nPlayerNumber * 0xb4;
                        ent[0x5c] = (uint8_t)x87_ftol(val);
                        return;
                    }
                    case 0x120: CGameStatsScreen_SetTeamEnemyUnitsKilled(
                                    g_GameStats_5bc4a8, self->unk_c4,
                                    x87_ftol(val)); return;
                    case 0x121: CGameStatsScreen_SetTeamEnemyFortsKilled(
                                    g_GameStats_5bc4a8, self->unk_c4,
                                    x87_ftol(val)); return;
                    case 0x122: CGameStatsScreen_SetTeamOwnUnitsLost(
                                    g_GameStats_5bc4a8, self->unk_c4,
                                    x87_ftol(val)); return;
                    case 0x123: CGameStatsScreen_SetTeamOwnFortsLost(
                                    g_GameStats_5bc4a8, self->unk_c4,
                                    x87_ftol(val)); return;
                    case 0x124: {                         // [stats+0x34]+team*0x4c+0x38
                        uint8_t *ent = st->pTable34 + (uint32_t)self->unk_c4 * 0x4c;
                        *(int32_t *)(ent + 0x38) = x87_ftol(val);
                        return;
                    }
                    case 0x125: {
                        uint8_t *ent = st->pTable34 + (uint32_t)self->unk_c4 * 0x4c;
                        *(int32_t *)(ent + 0x3c) = x87_ftol(val);
                        return;
                    }
                    case 0x12c: g_bNetPlayerMask_5bdea8 = (uint8_t)x87_ftol(val); return;
                    case 0x12d: g_fField_5bde90 = val; return;    // RAW 0x004b7544
                    case 0x12e: self->nPlayerNumber = x87_ftol(val); return; // [ESI+0xc0]
                    case 0x130: self->unk_c4 = x87_ftol(val); return;        // [ESI+0xc4]
                    default:
                        return;
                    }
                }
        }                                                  // end if (propId > 0xdf)
    {
        CCameraController *cam = (CCameraController *)(uintptr_t)g_pCameraController_5bde80;
        if (cam == NULL)                                   // 0x004b6a90 TEST/JZ: gate
            return;                                        // ONLY for dd/de/df
        if (propId == 0xdd) {                              // 0x004b6add-af7
            cam->distance = val;
            cam->presetPitch1c = val;
            return;
        }
        if (propId == 0xde) {                              // 0x004b6abf-dd
            cam->pitch = val;
            cam->preset24 = val;
            return;
        }
        cam->yawOffset = val;                              // 0xdf: 0x004b6ab2 [+0x08]
        return;                                            // dd/de returned above
    }
}
RE_REPLACE_SIG(0x004b51b0, CScriptVM_SetPropertyFloat, "scriptvm", "8b44240483");

// ---- 0x004b7920 CScriptVM_GetPropertyFloat (M054_reply chunk 3, session 158) ----
// __thiscall(CScriptVM *self, uint32_t propId), RET 0x4 at every exit (c20400, e.g.
// 0x004b7957 float-register return and the shared tail at 0x004b971f/0x004b9725).
// size 7706 (0x004b7920..0x004b973A). propId is the stack arg [ESP+0x28], compared as a
// WORD only (CMP CX) and AND-ed 0xffff before every jump table. The maps:
//   0x00-0x3f float registers (0x004b792d CMP CX,0x40), 0x40-0xba fortress
//   (0x004b795a CMP CX,0xbb; EDI=[ESI+0xfc] NULL gate 0x004b796b - NO isActive gate
//   unlike the setter; jump table 0x004b7985 [ECX*4+0x004b973c]), 0xbb-0xc8 world
//   object (0x004b88aa ESI=[ESI+0x100], table 0x004b88cd), 0xc9-0xdc component
//   (0x004b89ea ESI=[ESI+0x108], table 0x004b8a0d; NO 0xd3 case), 0xdd-0xdf camera
//   (0x004b8bb8), 0xe0-0x102 globals (0x004b8c16, table 0x004b8c2b; NO 0xfe/0xff/0x100
//   cases), 0x103-0x130 stats/net (gate 0x004b8f1e MOV EAX,[0x005bc4a8], NULL ->
//   default; table 0x004b8f40). Default return everywhere: 0x004b971f FLD [0x0053d104].
#define CFortress_CanAffordComponent \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(CFortress *fort, uint32_t compType), \
            0x00429f10)
    // __thiscall ECX=fort, one stack arg POPPED BY THE CALLEE: RET 0x4 verified THIS
    // session at 0x00429f64/0x00429f6c; caller 0x004b7bed PUSH ECX, 0x004b7bf0 CALL,
    // 0x004b7bf5 TEST EAX with no ADD ESP. Body (Ghidra, not rebuilt): checks the
    // fortress resources [+0x1d68]/[+0x1d70]/[+0x1d6c] against the def costs
    // [typeRecord+0x10/0x14/0x18], CFortress_CanAffordResourceCost (0x0043aec0) fallback. Result 0/1.
#define CFortress_EvaluateTargetQuery \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(CFortress *fort, CScriptVM *self), \
            0x004398c0)
    // RET 0x4 (caller 0x004b7d59 PUSH ESI(self) / 0x004b7d5c CALL / 0x004b7d61 MOV EAX
    // with NO ADD ESP). Body (Ghidra, not rebuilt): switch [fort+0x1bc4] over the VM
    // register target lists; may STORE a chosen target into [fort+0xfc]. Result 0/1.
// 0x004bb2b0 AI_ComputeWaypointPathDistance is REBUILT in this file (I41 chunk 5,
// session 165); declared below with its definition near the end. RET 0x18: the
// caller builds two 12-byte float triples with SUB ESP,0xc twice (0x004b7f62/
// 0x004b7f7d) and the epilogue after CALL 0x004b7f9e is POPx4 + ADD ESP,0x18 +
// RET 0x4 with NO separate arg-area pop, so the callee pops its 6 floats (GCC
// thiscall with stack args; ECX = self but never read - see the definition).
float __attribute__((thiscall)) AI_ComputeWaypointPathDistance(
        CScriptVM *self, float x1, float y1, float z1, float x2, float y2, float z2);
#define NetOpcodeTable_Initialize  RE_FUNC(void (__cdecl *)(void), 0x00407520)
    // gate CALL at 0x004b94db, after TEST [0x00573d38] 0x004b94d2-4d9
    // MOV BL,[ECX+0x36] 0x004b94f0 (byte [0x573d3c][0x36] -> EBX target wire opcode)
#define CRT_qsort crt_qsort  // M124i bridge (was RE_FUNC at 0x00528530)
    // 0x004b95b3 PUSH cmp; PUSH 0xc; PUSH count; PUSH base; CALL; ADD ESP,0x10 (0x004b95bb)
// M127d-4: comparator 0x00407850 rebuilt in d3dapp.cpp, called by name (no hook:
// check_hooks.py rule (a), see that file). H1: was NetOpcodeEntry_Compare.
int __cdecl CNetHandlerEntry_Compare(const void *a, const void *b);
    // PUSH 0x00407850 at 0x004b95aa; same comparator as mpsetup.cpp:845
extern int HasDemoCursorReachedTarget(void);  // 0x004e6c70 rebuilt in menu.cpp:1386;
    // CALL at 0x004b8ea2 with no args, FILD of EAX at 0x004b8eab

// The table-maintenance object the getter reaches at [[g_NetSession_574644+0x00]+0x8c]
// (0x004b94e0/0x004b94ea). Offsets read THIS session: +0x00 source array, +0x04 entry
// base (from source[0]), +0x08 count (source[1]), +0x0c dirty, +0x10/+0x14 handler
// dwords +8/+0xc scan flags (0x004b9518-2e, 0x004b9631-53, 0x004b965d).
struct NetOpcodeEntry {
    int32_t wireOpcode;                // +0x00: search key (0x004b9677 unsigned compare)
    void *pfnFactory;                  // +0x04: CALL [EAX+4] handler factory (0x004b95d5)
    void *pHandler;                    // +0x08: handler object (dtor slot 0 at +0x00)
};
static_assert(sizeof(NetOpcodeEntry) == 0x0c, "net opcode entry 0xc");
struct NetOpcodeTableMgr {
    int32_t *pSourceArray;             // +0x00
    NetOpcodeEntry *pEntries;          // +0x04
    int32_t nCount;                    // +0x08
    int32_t bDirty;                    // +0x0c
    int32_t bHandlersDword8;           // +0x10
    int32_t bHandlersDwordC;           // +0x14
};

// 0x12b: virtual scalar deleting destructor of a cached handler object -
// MOV EDX,[ECX]; PUSH 1; CALL [EDX] (0x004b954c-50), ECX = object; RET 4.
typedef void (__attribute__((thiscall)) *ScalarDeletingDtorFn)(void *self, int32_t flags);

// Shared shape of the six category-count cases 0x8b..0x90 of 0x004b7920 (asm bodies
// 0x004b8259/8a2/8ee/93a/986/9d2, identical except the target value compared against
// def byte [+0x3e] & 7: 0/1/4/5/2/3).
static int32_t CountComponentsOfCategory(CFortress *fort, int32_t targetCat)
{
    int32_t n = fort->componentCount;                        // MOV EDX,[EDI+0x3d8c]
    int32_t matches = 0;
    if (n > 0) {                                             // TEST/JLE skips the loop
        int32_t limit = n;                                   // 0x004b826b MOV ESI,EDX
        for (int32_t i = 0; i < n; ++i) {                    // INC; CMP EAX,EDX; JL
            CFortressComponent *comp =
                (i < limit) ? fort->components3d90[i] : NULL; // 0x004b826d-7c
            if (((comp->def->subType3e & 0x7u) == (uint8_t)targetCat))
                ++matches;                                   // 0x004b8284-8a etc.
        }
    }
    return matches;
}

long double __attribute__((thiscall)) CScriptVM_GetPropertyFloat(CScriptVM *self,
                                                                 uint32_t propId)
{
    const uint16_t id = (uint16_t)propId;  // CX compare + AND 0xffff at every map
    const long double fZero = (long double)g_fZero_53d104;   // default [0x0053d104]
    const long double fOne  = (long double)g_fOne_53d100;    // [0x0053d100]

    if (id < 0x40) {                        // 0x004b792d CMP CX,0x40
        // 0x004b7933-41: nRegsA [ESI+0xb8], signed JGE -> out of range
        if ((int32_t)(uint32_t)id < self->nRegsA)
            return ((const float *)(const void *)self->pRegsA)[id]; // FLD [+0xb4][ECX*4]
        return fZero;
    }
    if (id < 0xbb) {                        // 0x004b795a CMP CX,0xbb
        CFortress *fort = self->pCurFortress;     // 0x004b7965 MOV EDI,[ESI+0xfc]
        if (fort == NULL)                         // 0x004b796b-6d TEST/JZ
            return fZero;
        switch (id) {                             // 0x40..0xba (0x004b7979-7f)
        case 0x40: return (long double)fort->scriptF1b38;   // FLD [+0x1b38] 0x004b798c
        case 0x41: return (long double)fort->scriptF1b3c;   // 0x004b799c
        case 0x42: return (long double)fort->scriptF1b40;   // 0x004b79ac
        case 0x43: return (long double)fort->scriptF1b44;   // 0x004b79bc
        case 0x44: return (long double)fort->scriptF1b48;   // 0x004b79cc
        case 0x45: return (long double)fort->scriptF1b4c;   // 0x004b79dc
        case 0x46: return (long double)fort->scriptF1b50;   // 0x004b79ec
        case 0x47: return (long double)fort->scriptF1b54;   // 0x004b79fc
        case 0x48: return (long double)fort->scriptF1b58;   // 0x004b7a0c
        case 0x49: return (long double)fort->scriptTurnLimit1b5c;  // [+0x1b5c] 0x004b7a1c
        case 0x4a: return (long double)fort->scriptAccelTime1b68;  // FILD 0x004b7a2c
        case 0x4b: return (long double)fort->scriptManeuverResult1b7c;   // 0x004b7a3c
        case 0x4c: return (long double)fort->scriptAccelCmdSel1b6c;       // 0x004b7a4c
        case 0x4d: return (long double)fort->scriptManeuverGate1b74;      // 0x004b7a5c
        case 0x4e: return (long double)fort->scriptTargetVel1b80;         // 0x004b7a6c
        case 0x4f: return (long double)fort->scriptVelCmd1b70;            // 0x004b7a7c
        case 0x50: return (long double)fort->scriptManeuverMode1b78;      // 0x004b7a8c
        case 0x51: return (long double)fort->scriptTargetHeading1b84;     // 0x004b7a9c
        case 0x52: return (long double)fort->f1bf8;                       // 0x004b7aac
        case 0x53: return (long double)fort->f1bfc;                       // 0x004b7abc
        case 0x54: return (long double)fort->scriptAiPoint1be8[0];        // 0x004b7acc
        case 0x55: return (long double)fort->scriptAiPoint1be8[1];        // 0x004b7adc
        case 0x56: return (long double)fort->scriptAiPoint1be8[2];        // 0x004b7aec
        // 0x57 loads the RAW dword at +0x1bf4 as a float (0x004b7afc); the header
        // stores it as uint32 (setter 0x57 wrote float BITS), so view it as float.
        case 0x57: return (long double)*(const float *)(const void *)&fort->scriptAiHeading1bf4;
        case 0x58: return (long double)fort->f1d68;             // 0x004b7b0c
        case 0x59: return (long double)fort->floatstone;        // [+0x1d70] 0x004b7b1c
        case 0x5a: return (long double)fort->f1d6c;             // 0x004b7b2c
        case 0x5b: return (long double)fort->heading;           // [+0x20c] 0x004b7b3c
        case 0x5c: return (long double)fort->radius;            // [+0x1c18] 0x004b7b4c
        case 0x5d: return (long double)fort->posX;              // [+0x1fc] 0x004b7b5c
        case 0x5e: return (long double)g_DefaultWeatherCamY_589a84;                // FLD [0x00589a84] 0x004b7b6c
        case 0x5f: return (long double)fort->posZ;              // [+0x200] 0x004b7b7c
        case 0x60: return (long double)fort->f250;              // [+0x250] 0x004b7b8c
        case 0x61: return (long double)fort->scriptF1b88;       // 0x004b7b9c
        case 0x62: return (long double)fort->scriptF1b8c;       // 0x004b7bac
        case 0x63: return (long double)fort->scriptF1b90;       // 0x004b7bbc
        case 0x64: {                                           // build queue 0x004b7bcc
            int32_t qn = fort->queueCount528;                   // MOV EAX,[EDI+0x528]
            if (qn == 0)
                return fOne;                                   // JZ 0x004b93b4 FLD 1.0
            if (qn < 0)
                return fZero;                                  // JLE 0x004b971f
            for (int32_t i = 0; i < fort->queueCount528; ++i) { // CMP re-reads [EDI+0x528]
                uint32_t compType =
                    *(const uint32_t *)(fort->queue530 + (uintptr_t)i * 0x58);
                    // MOV ECX,[EBP+EDI+0x530]; ADD EBP,0x58 (0x004b7be6/0x004b7c04)
                if (CFortress_CanAffordComponent(fort, compType) != 0)  // 0x004b7bf0
                    return fOne;                               // JNZ 0x004b93b4
                fort = self->pCurFortress;                     // 0x004b7bfd re-read
            }
            return fZero;                                      // 0x004b7c0f FLD 0.0
        }
        case 0x65: return (long double)fort->scriptF1b98;       // 0x004b7c1f
        case 0x66: return (long double)fort->scriptF1b9c;       // 0x004b7c2f
        case 0x67: return (long double)fort->scriptF1ba0;       // 0x004b7c3f
        case 0x68: return (long double)fort->scriptF1ba4;       // 0x004b7c4f
        case 0x69: return (long double)fort->scriptI1ba8;       // FILD 0x004b7c5f
        case 0x6a: return (long double)fort->scriptI1bac;       // 0x004b7c6f
        case 0x6b: return (long double)fort->scriptI1bb0;       // 0x004b7c7f
        case 0x6c: return (long double)fort->scriptF1bb4;       // 0x004b7c8f
        case 0x6d: return (long double)fort->scriptF1bb8;       // 0x004b7c9f
        case 0x6e:                                           // 0x004b7caf
            // M144-50: 004b7cb5 `FCOMP dword [0x0053d104]` + 004b7cbd `TEST AH,0x40` +
            // 004b7cc0 `JNZ 0x004b971f` (FLD [0x0053d104]) = C3: divisor EQUAL-OR-NaN
            // returns 0.0f; a plain `== g_fZero_53d104` missed the NaN leg.
            if (x87_c3((ld)fort->sum4f8, 0.0f))
                return fZero;
            return (long double)fort->sum4fc / (long double)fort->sum4f8;
        case 0x6f:                                           // 0x004b7cdc
            if (x87_c3((ld)fort->sum4dc, 0.0f))                // FCOMP [+0x4dc] -> same C3 gate
                return fZero;
            return (long double)fort->sum500 / (long double)fort->sum4dc;
                // FLD [+0x500]; FDIV [+0x4dc] (0x004b7cf3-f9)
        case 0x70: return (long double)fort->team;             // FILD [+0x2a0] 0x004b7d09
        case 0x71: return (long double)fort->i1bbc;            // 0x004b7d19
        case 0x72: return (long double)fort->f1bc0;            // 0x004b7d29
        case 0x73: return (long double)fort->aiTargetType1bc4; // 0x004b7d39
        case 0x74: return (long double)fort->i1bc8;            // 0x004b7d49
        case 0x75:                                           // 0x004b7d59
            return (long double)CFortress_EvaluateTargetQuery(fort, self);
        case 0x76:                                           // 0x004b7d73
            if (self->pFortressReg2 != NULL)                  // [ESI+0xf8]
                return CScriptVM_GetFortressToFortressDistance(self, 0, fort,
                                                               self->pFortressReg2);
            return fZero;
        case 0x77: {                                          // 0x004b7d96
            CFortress *tgt = self->pFortressReg2;
            if (tgt != NULL) {
                // FSTP pattern -> FastMath_Atan2(y=dx, x=dz) (0x004b7da4-0x004b7dc6:
                // dz=tgt+0x200-fort+0x200, dx=tgt+0x1fc-fort+0x1fc, FXCH, last push =
                // first arg). Angle folded by 0x004adac0, delta vs fort heading.
                float angle = FastMath_Atan2(tgt->posX - fort->posX,
                                             tgt->posZ - fort->posZ);
                FastMath_NormalizeAngleRadians(&angle);       // 0x004b7dd3
                return (long double)FastMath_AngleDeltaRadians(angle, fort->heading);
            }
            return fZero;
        }
        case 0x78: {                                          // 0x004b7df3
            CFortress *tgt = self->pFortressReg2;
            if (tgt != NULL) {
                float angle = FastMath_Atan2(fort->posX - tgt->posX,
                                             fort->posZ - tgt->posZ);  // 0x004b7e01-23
                FastMath_NormalizeAngleRadians(&angle);       // 0x004b7e30
                return (long double)FastMath_AngleDeltaRadians(angle, tgt->heading);
            }
            return fZero;
        }
        case 0x79:                                           // 0x004b7e50
            if (self->unk_104 != 0)                           // [ESI+0x104] (uint32_t field)
                return CScriptVM_GetFortressToObjectDistance(
                    self, 0, fort, (CEditorPlacedObject *)(uintptr_t)self->unk_104);
            return fZero;
        case 0x7a: {                                          // 0x004b7e73
            CEditorPlacedObject *obj = (CEditorPlacedObject *)(uintptr_t)self->unk_104;
            if (obj != NULL) {
                float angle = FastMath_Atan2(obj->posWorldX14 - fort->posX,
                                             obj->posWorldZ1c - fort->posZ); // 0x004b7e7d-99
                FastMath_NormalizeAngleRadians(&angle);       // 0x004b7ea6
                return (long double)FastMath_AngleDeltaRadians(angle, fort->heading);
            }
            // obj NULL: JZ 0x004b7ec6 = case 0x7b entry (original fallthrough)
        }
        /* FALLTHROUGH */
        case 0x7b: {                                          // 0x004b7ec6
            CEditorPlacedObject *obj = (CEditorPlacedObject *)(uintptr_t)self->unk_104;
            if (obj != NULL) {
                float angle = FastMath_Atan2(fort->posX - obj->posWorldX14,
                                             fort->posZ - obj->posWorldZ1c); // 0x004b7ed0-ec
                FastMath_NormalizeAngleRadians(&angle);       // 0x004b7ef9
                return (long double)FastMath_AngleDeltaRadians(angle, obj->yaw24);
            }
            // obj NULL: JZ 0x004b7f16 = case 0x7c entry (original fallthrough)
        }
        /* FALLTHROUGH */
        case 0x7c: {                                          // 0x004b7f16
            CProjectileOrEffect *prj =
                (CProjectileOrEffect *)(uintptr_t)self->unk_114;   // [ESI+0x114]
            if (prj == NULL)
                return fZero;
            if (fort->i1bc8 != 0)                             // 0x004b7f24-2c
                return AI_ComputeWaypointPathDistance(
                    self, fort->posX, g_DefaultWeatherCamY_589a84, fort->posZ,
                    prj->pos.x, g_DefaultWeatherCamY_589a84, prj->pos.y);        // proj +0x16c, +0x170
            // direct branch 0x004b7fad..0x004b7fc5: dx = fort posX - proj+0x16c,
            // dz = fort posZ - proj+0x174, then the SHARED tail at 0x004b80c0:
            // FLD ST1; FMULP -> dx*dx; FSTP dz; FADD dz; FADD dz; FSQRT.
            // The original adds dz TWICE LINEARLY and never squares it (exe bug kept).
            long double dx = (long double)fort->posX - (long double)prj->pos.x;
            volatile float dz_f = (float)((long double)fort->posZ - (long double)prj->pos.z);
            return x87_fsqrt((dx * dx + (long double)dz_f) + (long double)dz_f);
        }
        case 0x7d: {                                          // 0x004b7fca
            CProjectileOrEffect *prj =
                (CProjectileOrEffect *)(uintptr_t)self->unk_114;
            if (prj != NULL) {
                float angle = FastMath_Atan2(prj->pos.x - fort->posX,
                                             prj->pos.z - fort->posZ);  // 0x004b7fd8-ff8
                FastMath_NormalizeAngleRadians(&angle);       // 0x004b8005
                return (long double)FastMath_AngleDeltaRadians(angle, fort->heading);
            }
            return fZero;
        }
        case 0x7e:                                            // 0x004b8025
            if (fort->i1bc8 != 0)
                return AI_ComputeWaypointPathDistance(
                    self, fort->posX, g_DefaultWeatherCamY_589a84, fort->posZ,
                    fort->scriptAiPoint1be8[0], g_DefaultWeatherCamY_589a84, fort->scriptAiPoint1be8[2]);
            // 0x004b80a8: dx = +0x1fc - +0x1be8, dz = +0x200 - +0x1bf0, shared
            // 0x004b80c0 tail: sqrt(dx*dx + dz + dz) again.
            {
                long double dx = (long double)fort->posX - (long double)fort->scriptAiPoint1be8[0];
                volatile float dz_f = (float)((long double)fort->posZ - (long double)fort->scriptAiPoint1be8[2]);
                return x87_fsqrt((dx * dx + (long double)dz_f) + (long double)dz_f);
            }
        case 0x7f: {                                          // 0x004b80dc
            float angle = FastMath_Atan2(fort->scriptAiPoint1be8[0] - fort->posX,
                                         fort->scriptAiPoint1be8[2] - fort->posZ);
            FastMath_NormalizeAngleRadians(&angle);           // 0x004b8109
            return (long double)FastMath_AngleDeltaRadians(angle, fort->heading);
        }
        case 0x80:                                           // 0x004b8129
            // FILD [[EDI+0x1b34]+0x04], NO null test (setter style)
            return (long double)((CScriptVM *)(uintptr_t)fort->regBlock1b34)
                       ->nEntryIndex;
        case 0x81: return (long double)fort->avoidTerrain1bcc;            // 0x004b813c
        case 0x82: return (long double)fort->avoidFortresses1bd0;            // 0x004b814c
        case 0x83: return (long double)fort->avoidHazards1bd4;            // 0x004b815c
        case 0x84: return (long double)fort->i1be4;            // 0x004b816c
        case 0x85:                                           // 0x004b817c
            if ((fort->flags2e0 & 0x800u) != 0)                // TEST AH,0x8 = bit 0x800
                return fOne;
            return fZero;
        case 0x86: {                                          // 0x004b819b
            uint32_t t = (g_ClockPauseCount_5bd960 != 0)
                             ? (uint32_t)g_ClockPausedAt_5bd964
                             : ((uint32_t)g_pfnTimeGetTime_6007b0()
                                - (uint32_t)g_ClockBaseTick_5bd968);
            int32_t diff = (int32_t)((uint32_t)self->pCurFortress->timer310 - t + 10000u);
            // MOV ECX,[ESI+0xfc] re-read + [+0x310]; SUB ECX,EAX; ADD ECX,0x2710
            if ((long double)diff <= fZero)                   // FCOM [0x53d104] 0x004b81d3
                return fZero;
            if (diff < 10000)                                 // 0x004b81f2 CMP 0x2710 JL
                return (long double)diff;
            return (long double)g_f10000_53d110;              // FLD [0x0053d110]
        }
        case 0x87: return (long double)fort->i514;             // FILD [+0x514] 0x004b8210
        case 0x88: return (long double)(int32_t)fort->race_1d78;   // MOVSX [+0x1d78] 0x004b8220
        case 0x89: return (long double)fort->techLevel_1d74;   // 0x004b8239
        case 0x8a: return (long double)fort->componentCount;   // FILD [+0x3d8c] 0x004b8249
        // 0x8b-0x90: six byte-identical inlined loops (0x004b8259..0x004b841b, one per
        // category 0/1/4/5/2/3 at CMP AL - 0x8b uses TEST byte[+0x3e],0x7 == 0), each
        // counting components whose def byte [+0x3e] & 7 equals the target. Index NULL
        // path (0x004b827c) unreachable while count is stable; kept for parity, and
        // comp NULL still faults on the [+0x54c] load exactly like the original.
        case 0x8b: return (long double)CountComponentsOfCategory(fort, 0);
        case 0x8c: return (long double)CountComponentsOfCategory(fort, 1);
        case 0x8d: return (long double)CountComponentsOfCategory(fort, 4);
        case 0x8e: return (long double)CountComponentsOfCategory(fort, 5);
        case 0x8f: return (long double)CountComponentsOfCategory(fort, 2);
        case 0x90: return (long double)CountComponentsOfCategory(fort, 3);
        case 0x91: {                                          // 0x004b841e
            int32_t cat = x87_ftol((long double)*(const float *)(const void *)self->pRegsA);
                // FLD [regs[0]] 0x004b8424; CALL __ftol 0x004b8426 (truncate)
            CFortressComponent *best =
                CFortress_SelectBestEnemyComponentTarget(fort, cat);   // 0x004b842e
            if (best != NULL)
                return (long double)(int32_t)((best->def->subType3e & 7u) + 1u);
            return (long double)g_fTen_53d114;                // FLD [0x0053d114]
        }
        case 0x92: return (fort->flags & 0x100u) != 0 ? fOne : fZero;  // [EDI+0x14] 0x004b8466
        case 0x93: return (fort->flags & 0x200u) != 0 ? fOne : fZero;  // 0x004b8482
        case 0x94: return (fort->flags & 0x400u) != 0 ? fOne : fZero;  // 0x004b849e
        case 0x95: return (fort->flags & 0x800u) != 0 ? fOne : fZero;  // 0x004b84ba
        case 0x96: return (fort->flags & 0x1u) != 0 ? fOne : fZero;    // TEST byte 1 0x004b84d6
        case 0x97: return (fort->i174 != 0) ? fOne : fZero;            // 0x004b84f0
        case 0x98: return (fort->flags & 0x2000u) != 0 ? fOne : fZero; // 0x004b850e
        case 0x99: return (fort->flags & 0x4000u) != 0 ? fOne : fZero; // 0x004b852a
        case 0x9a: return (fort->flags & 0x8000u) != 0 ? fOne : fZero; // 0x004b8546
        case 0x9b: return (fort->flags & 0x10000u) != 0 ? fOne : fZero;// TEST dword 0x004b8562
        case 0x9c: return (fort->flags & 0x20000u) != 0 ? fOne : fZero; // 0x004b857f
        case 0x9d: return (fort->flags & 0x40000u) != 0 ? fOne : fZero; // 0x004b859c
        case 0x9e: return (fort->flags & 0x80000u) != 0 ? fOne : fZero; // 0x004b85b9
        case 0x9f: return (fort->flags & 0x200000u) != 0 ? fOne : fZero;// 0x004b85d6
        case 0xa0: return (fort->flags & 0x400000u) != 0 ? fOne : fZero;// 0x004b85f3
        case 0xa1: return (fort->flags & 0x800000u) != 0 ? fOne : fZero;// 0x004b8610
        case 0xa2: return (fort->flags & 0x2000000u) != 0 ? fOne : fZero;// 0x004b862d
        case 0xa3: return (fort->flags & 0x4000000u) != 0 ? fOne : fZero;// 0x004b864a
        case 0xa4: return (fort->flags & 0x8000000u) != 0 ? fOne : fZero;// 0x004b8667
        case 0xa5: return (fort->flags & 0x10000000u) != 0 ? fOne : fZero;// 0x004b8684
        case 0xa6: return (fort->flags & 0x20000000u) != 0 ? fOne : fZero;// 0x004b86a1
        case 0xa7: return (fort->flags10 & 0x2u) != 0 ? fOne : fZero;  // [+0x10] 0x004b86be
        case 0xa8: return (fort->flags10 & 0x4u) != 0 ? fOne : fZero;  // 0x004b86d8
        case 0xa9: return (fort->flags & 0x80000000u) != 0 ? fOne : fZero;// 0x004b86f2
        case 0xaa: return (long double)fort->i1f4;             // FILD [+0x1f4] 0x004b870f
        case 0xab: return (long double)fort->field1f8;         // 0x004b871f
        case 0xac: return (long double)fort->f218;             // 0x004b872f
        case 0xad: return (long double)fort->f21c;             // 0x004b873f
        case 0xae: return (long double)fort->isActive;         // FILD [+0x4700] 0x004b874f
        case 0xaf: return (long double)fort->f4704;            // FLD [+0x4704] 0x004b875f
        case 0xb0: case 0xb1: case 0xb2: case 0xb3: {          // 0x004b876f..0x004b87c5
            CScriptVM *ai = (CScriptVM *)(uintptr_t)fort->regBlock1b34;   // NO null test
            return ((const float *)(const void *)ai->pRegsA)[id - 0xb0];  // [+0xb4][k]
        }
        case 0xb4: {                                          // 0x004b87d2
            CScriptVM *ai = (CScriptVM *)(uintptr_t)fort->regBlock1b34;
            return (long double)(int32_t)(int8_t)ai->bFlag1130;  // MOVSX [+0x1130] 0x004b87d8
        }
        case 0xb5: case 0xb6: case 0xb7: case 0xb8: {          // 0x004b87f1..0x004b885b
            CScriptVM *ai = (CScriptVM *)(uintptr_t)fort->regBlock1b34;
            return (long double)(int32_t)(int8_t)ai->bButtonFlags[id - 0xb5];  // MOVSX [+0x1131..34]
        }
        case 0xb9: return (long double)(int32_t)fort->ownerId; // MOVSX [+0x12d] 0x004b886d
        case 0xba: return (long double)(int32_t)fort->b12c;    // MOVSX [+0x12c] 0x004b8886
        default:
            return fZero;                                     // 0x004b797f JA -> 0x004b971f
        }
    }
    if (id < 0xc9) {                        // 0x004b889f CMP CX,0xc9
        CEditorPlacedObject *obj = self->pCurEditorObj;       // 0x004b88aa [ESI+0x100]
        if (obj == NULL)                                      // 0x004b88b0-4b2
            return fZero;
        switch (id) {                         // 0xbb..0xc8 (0x004b88be-8c7)
        case 0xbb: return (long double)obj->posWorldX14;      // FLD [ESI+0x14] 0x004b88d4
        case 0xbc: return (long double)obj->posWorldY18;      // 0x004b88e1
        case 0xbd: return (long double)obj->posWorldZ1c;      // 0x004b88ee
        case 0xbe: return (long double)obj->yaw24;            // FLD [ESI+0x24] 0x004b88fb
        case 0xbf: return (obj->value168 & 1u) != 0 ? fOne : fZero;  // 0x004b8908
        case 0xc0: return (long double)obj->f16c;             // 0x004b8925
        case 0xc1:                                           // 0x004b8935
            // M144-50: C3 gate again (004b893b FCOMP [0x0053d104]; 004b8943 TEST AH,0x40;
            // 004b8946 JNZ 0x004b971f): NaN divisor -> 0.0f, not NaN/0.
            if (x87_c3((ld)obj->f16c, 0.0f))
                return fZero;
            return (long double)obj->f170 / (long double)obj->f16c;  // FDIV 0x004b8952
        case 0xc2: return (obj->value168 & 2u) != 0 ? fOne : fZero;  // 0x004b8962
        case 0xc3: return (long double)obj->i174;             // FILD [ESI+0x174] 0x004b897f
        case 0xc4: return (long double)(int32_t)obj->revealBitIdx178; // [+0x178] 0x004b898f
        // FLD dword (float bit pattern), NOT FILD: dw19c is uint32_t but holds
        // floats (the setter cases 0xc5-0xc8 at 0x004b8xxx stores *(float*)&dw19c[k]).
        case 0xc5: return (long double)*(const float *)(const void *)&obj->dw19c[0]; // FLD [+0x19c] 0x004b899f
        case 0xc6: return (long double)*(const float *)(const void *)&obj->dw19c[1]; // FLD [+0x1a0] 0x004b89af
        case 0xc7: return (long double)*(const float *)(const void *)&obj->dw19c[2]; // FLD [+0x1a4] 0x004b89bf
        case 0xc8: return (long double)*(const float *)(const void *)&obj->dw19c[3]; // FLD [+0x1a8] 0x004b89cf
        default:
            return fZero;
        }
    }
    if (id < 0xdd) {                        // 0x004b89df CMP CX,0xdd
        CFortressComponent *comp = self->pCurComponent;       // 0x004b89ea [ESI+0x108]
        if (comp == NULL)                                     // 0x004b89f0-4f2
            return fZero;
        switch (id) {                         // 0xc9..0xdc (0x004b89fe-8a07); NO 0xd3
        case 0xc9: return (long double)comp->localPos.x;      // FLD [ESI] 0x004b8a14
        case 0xca: return (long double)comp->localPos.z;      // [ESI+8] 0x004b8a20
        case 0xcb: return (long double)comp->localYaw10;      // [ESI+0x10] 0x004b8a2d
        case 0xcc:                                           // 0x004b8a3a
            // M144-50: C3 gate (004b8a43 FCOMP [0x0053d104]; 004b8a4b TEST AH,0x40;
            // 004b8a4e JNZ 0x004b971f)
            if (x87_c3((ld)comp->def->maxHealth28, 0.0f))
                return fZero;
            return (long double)comp->curHealth550
                 / (long double)comp->def->maxHealth28;       // FDIV 0x004b8a5a
        case 0xcd:                                           // 0x004b8a67
            if (x87_c3((ld)comp->unk554, 0.0f))                // C3 gate 004b8a6d/a75/a78
                return fZero;
            return (long double)comp->energy / (long double)comp->unk554;  // 0x004b8a84
        case 0xce: return (comp->specialFlags & 0x20u) == 0 ? fOne : fZero; // JNZ 0x004b8a94
        case 0xcf: return (comp->specialFlags & 0x4u) == 0 ? fOne : fZero;  // 0x004b8ab1
        case 0xd0: return (comp->stateFlags & 0x4u) != 0 ? fOne : fZero;    // 0x004b8ace
        case 0xd1: return (long double)comp->powerPriority5c0;            // FILD [+0x5c0] 0x004b8aeb
        case 0xd2: return (long double)comp->i180;            // [+0x180] 0x004b8afb
        case 0xd4: return (long double)comp->i194;            // [+0x194] 0x004b8b0b
        case 0xd5: return (long double)comp->i5d4;            // FILD [+0x5d4] 0x004b8b1b
        case 0xd6:                                           // 0x004b8b2b
            // MOV CL,[def+0x3e]; AND CL,7; MOVSX -> (int8) of the masked byte
            return (long double)(int32_t)(int8_t)(comp->def->subType3e & 0x7u);
        case 0xd7: return (long double)comp->def->fSize0c;    // FLD [def+0xc] 0x004b8b4c
        case 0xd8:                                           // 0x004b8b5f
            // FLD [def+0x18]; FADD [+0x14]; FADD [+0x10] - 80-bit chain
            return (long double)comp->def->cost18
                 + (long double)comp->def->cost14
                 + (long double)comp->def->cost10;
        case 0xd9: return (long double)comp->f52c;            // [+0x52c] 0x004b8b78
        case 0xda: return (long double)comp->f530;            // 0x004b8b88
        case 0xdb: return (long double)comp->f534;            // 0x004b8b98
        case 0xdc: return (long double)comp->f538;            // [+0x538] 0x004b8ba8
        default:
            return fZero;                                     // incl. 0xd3
        }
    }
    if (id < 0xe0) {                        // 0x004b8bb8 CMP CX,0xe0
        CCameraController *cam = (CCameraController *)(uintptr_t)g_pCameraController_5bde80;
        if (cam == NULL)                                      // 0x004b8bc4-4bc6
            return fZero;
        if (id == 0xdd) return (long double)cam->distance;    // FLD [EAX+0xc] 0x004b8bfe
        if (id == 0xde) return (long double)cam->pitch;       // [EAX+0x10] 0x004b8bf1
        if (id == 0xdf) return (long double)cam->yawOffset;   // [EAX+0x8]  0x004b8be4
        return fZero;                                         // 0x004b8bde JNZ
    }
    if (id < 0x103) {                       // 0x004b8c0b CMP CX,0x103
        switch (id) {                       // 0xe0..0x102 (0x004b8c1c-8c25); no fe/ff/100
        case 0xe0: {                                          // 0x004b8c32
            uint32_t t = (g_ClockPauseCount_5bd960 != 0)
                             ? (uint32_t)g_ClockPausedAt_5bd964
                             : ((uint32_t)g_pfnTimeGetTime_6007b0()
                                - (uint32_t)g_ClockBaseTick_5bd968);
            // hi dword forced 0 (0x004b8c52) then FILD qword -> ZERO-extended 32-bit
            return (long double)(int64_t)(uint64_t)(uint32_t)t;
        }
        case 0xe1:                                           // 0x004b8c68
            return (long double)(int64_t)(uint64_t)(uint32_t)g_TickCounter;
        case 0xe2: return (long double)g_5b89bc;              // FILD [0x005b89bc] 0x004b8c87
        case 0xe3: case 0xe4: case 0xe5: case 0xe6:
        case 0xe7: case 0xe8: case 0xe9: case 0xea: {          // 0x004b8c97..0x004b8d4e
            CScriptVM *mvm =                                  // [0x005bdeac] NO null test
                (CScriptVM *)(uintptr_t)g_MissionScriptVM_5bdeac;
            return ((const float *)(const void *)mvm->pRegsA)[id - 0xe3];
        }
        case 0xeb: return (long double)self->unk_14;          // FILD [ESI+0x14] 0x004b8d5b
        case 0xec: return (long double)self->unk_10;          // [ESI+0x10] 0x004b8d68
        case 0xed: return (long double)(int32_t)self->unk_127c;   // [+0x127c] 0x004b8d75
        case 0xee: return (long double)*(const float *)(const void *)&self->unk_1280;
        case 0xef: return (long double)g_nFogMode_566d14;     // 0x004b8d95
        case 0xf0: return (long double)g_FogStart_00566d0c;   // 0x004b8da5
        case 0xf1: return (long double)g_FogEnd_00566d10;     // 0x004b8db5
        case 0xf2: return (long double)(int32_t)(int8_t)self->bFlag1135;    // MOVSX 0x004b8dc5
        case 0xf3: return (long double)(int32_t)(int8_t)self->unk_1136[0];  // MOVSX [+0x1136] 0x004b8dde
        case 0xf4: return (long double)(int32_t)(int8_t)self->unk_1136[1];  // MOVSX [+0x1137] 0x004b8df7
        case 0xf5: return (long double)(int32_t)(int8_t)self->unk_1136[2];  // MOVSX [+0x1138] 0x004b8e10
        case 0xf6: return (long double)g_bUseAltInputBuffer;   // FILD [0x005eeffc] 0x004b8e29
        case 0xf7: return (long double)(int32_t)(uint8_t)g_AltInputLive[0];
            // MOV EAX,[0x005eefdc]; AND EAX,0xff (0x004b8e39-3e) = low byte
        case 0xf8: return (long double)(int32_t)(uint8_t)g_AltInputLive[1]; // 0x004b8e55
        case 0xf9: return (long double)(int32_t)(uint8_t)g_AltInputLive[2]; // 0x004b8e6f
        case 0xfa: return (long double)(int32_t)(uint8_t)g_AltInputLive[3]; // 0x004b8e89
        case 0xfb: return (long double)HasDemoCursorReachedTarget();  // CALL 0x004e6c70
        case 0xfc: return (long double)g_nHudScriptIndex_5b6f58;      // 0x004b8eb9
        case 0xfd: return (long double)(int32_t)(int8_t)
                     g_abSlotStates_5b6ea8[g_nHudScriptIndex_5b6f58];  // MOVSX 0x004b8ec9
        case 0x101: return (long double)(int32_t)(uint8_t)g_bSkipTerrainRender_5b7888;
            // MOV EAX,[0x005b7888]; AND EAX,0xff (0x004b8ee8-ed)
        case 0x102: return (long double)(int32_t)(uint8_t)self->bUnk_c8;  // 0x004b8f04
        default:
            return fZero;                        // table entries 0xfe/0xff/0x100 = default
        }
    }
    CPlayerInfo *stats = (CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8;  // 0x004b8f1e
    if (stats == NULL)                                          // 0x004b8f23-4f25
        return fZero;
    // Player stats table: stats->+0x28, entry stride 0xb4 (LEA *5 then *9 chain,
    // e.g. 0x004b8f50-53), row index [ESI+0xc0]; team table: stats->+0x34, stride
    // 0x4c (0x004b92e0-2e3), row index [ESI+0xc4]. 127i-13 REAL FIX: the 1998 code
    // computes each row pointer INSIDE its case body (case 0x103's own
    // MOV [ESI+0xc0] + IMUL 0xb4 + ADD [stats+0x28] are 0x004b8f47-56, 0x104 is
    // 0x004b8f72, ...; 0x120's [ESI+0xc4]/0x4c pair is 0x004b92d7-2e6) and the
    // range gate 0x004b8f31-3a (CMP EAX,0x103 / JA -> 0x004b971f FLD 0) is evaluated
    // BEFORE any of those loads. The old C hoisted stats+0x28, self+0xc0 and
    // self+0xc4 above the switch, so id > 0x130 (and 0x12a..0x12f) dereferenced them
    // on garbage self/stats while the original returns 0.0 with NO deref (objdump
    // of the pre-fix build: `mov 0xc0(%ecx),%edx` at body+0x159e and
    // `mov 0x28(%ebx),%esi` at body+0x15a4, both before `cmp $0x2d,%eax; ja` at
    // body+0x1625; 37/200 diff_emulate runs, all bad ids > 0x130). The loads now
    // sit inside the case groups that use them; 0x126-0x129 already did.
    switch (id) {                               // 0x103..0x130 (0x004b8f31-8f3a)
    case 0x103: case 0x104: case 0x105: case 0x106: case 0x107: case 0x108:
    case 0x109: case 0x10a: case 0x10b: case 0x10c: case 0x10d: case 0x10e:
    case 0x10f: case 0x110: case 0x111: case 0x112: case 0x113: case 0x114:
    case 0x115: case 0x116: case 0x117: case 0x118: case 0x119: case 0x11a:
    case 0x11b: case 0x11c: case 0x11d: case 0x11e: case 0x11f: {
        const uint8_t *pb = (const uint8_t *)(const void *)(stats->pPlayerTable
            + (uintptr_t)(uint32_t)self->nPlayerNumber * 0xb4);     // 0x004b8f47-56
        const int32_t *pl = (const int32_t *)(const void *)pb;
        switch (id) {
        case 0x103: return (long double)pl[0];                  // FILD [EAX+EDX*4]
        case 0x104: return (long double)pl[1];                  // +0x04 0x004b8f72
        case 0x105: return (long double)pl[2];                  // +0x08 0x004b8f8f
        case 0x106: return (long double)pl[3];                  // +0x0c 0x004b8fac
        case 0x107: return (long double)pl[4];                  // +0x10 0x004b8fc9
        case 0x108: return (long double)pl[5];                  // +0x14 0x004b8fe6
        case 0x109: return (long double)pl[6];                  // +0x18 0x004b9003
        case 0x10a: return (long double)pl[7];                  // +0x1c 0x004b9020
        case 0x10b: return (long double)pl[0x48 / 4];           // +0x48 0x004b903d
        case 0x10c: return (long double)pl[8];                  // +0x20 0x004b905a
        case 0x10d: return (long double)pl[9];                  // +0x24 0x004b9077
        case 0x10e: return (long double)pl[10];                 // +0x28 0x004b9094
        case 0x10f: return (long double)pl[11];                 // +0x2c 0x004b90b1
        case 0x110: return (long double)pl[12];                 // +0x30 0x004b90ce
        case 0x111: return (long double)pl[13];                 // +0x34 0x004b90eb
        case 0x112: return (long double)pl[14];                 // +0x38 0x004b9108
        case 0x113: return (long double)pl[15];                 // +0x3c 0x004b9125
        case 0x114: return (long double)pl[0x50 / 4];           // +0x50 0x004b9142
        case 0x115: return (long double)pl[0x44 / 4];           // +0x44 0x004b915f
        case 0x116: return (long double)pl[0x4c / 4];           // +0x4c 0x004b917c
        case 0x117: return (long double)pl[0x40 / 4];           // +0x40 0x004b9199
        case 0x118: return (long double)(int32_t)*(const int8_t *)(pb + 0x55);  // 0x004b91b6
        case 0x119: return (long double)(int32_t)*(const int8_t *)(pb + 0x56);  // 0x004b91dc
        case 0x11a: return (long double)(int32_t)*(const int8_t *)(pb + 0x57);  // 0x004b9202
        case 0x11b: return (long double)(int32_t)*(const int8_t *)(pb + 0x58);  // 0x004b9228
        case 0x11c: return (long double)(int32_t)*(const int8_t *)(pb + 0x59);  // 0x004b924e
        case 0x11d: return (long double)(int32_t)*(const int8_t *)(pb + 0x5a);  // 0x004b9274
        case 0x11e: return (long double)(int32_t)*(const int8_t *)(pb + 0x5b);  // 0x004b929a
        case 0x11f: return (long double)(int32_t)*(const int8_t *)(pb + 0x5c);  // 0x004b92c0
        }
        break;                                                  // id is in this group
    }
    case 0x120: case 0x121: case 0x122: case 0x123: case 0x124: case 0x125: {
        const int32_t *tl = (const int32_t *)(const void *)(stats->pTable34
            + (uintptr_t)(uint32_t)self->unk_c4 * 0x4c);        // 0x004b92d7-2e6
        switch (id) {
        case 0x120: return (long double)tl[0];                  // +0x00 0x004b92e6
        case 0x121: return (long double)tl[1];                  // +0x04 0x004b9302
        case 0x122: return (long double)tl[2];                  // +0x08 0x004b931f
        case 0x123: return (long double)tl[3];                  // +0x0c 0x004b933c
        case 0x124: return (long double)tl[0x38 / 4];           // +0x38 0x004b9359
        case 0x125: return (long double)tl[0x3c / 4];           // +0x3c 0x004b9376
        }
        break;                                                  // id is in this group
    }
    case 0x126: {                                              // 0x004b9384
        const uint8_t *q = stats->pPlayerTable + 0x55;   // ADD EAX,0x55 0x004b938f
        for (int32_t i = 0; i < 4; ++i, q += 0xb4)               // loop 0x004b9392-43a2
            if ((int32_t)*(const int8_t *)q == self->unk_c4)
                return fOne;                                   // JZ 0x004b93b4 FLD 1.0
        return fZero;                                          // 0x004b93a4 FLD 0.0
    }
    case 0x127: {                                              // 0x004b93c4
        const uint8_t *q = stats->pPlayerTable + 0x109;  // start of ROW 1's +0x55
        int32_t mask = 0;                                      // 0x004b93d4
        for (int32_t i = 1; i < 4; ++i, q += 0xb4)             // 0x004b93dd-43f6
            if ((int32_t)*(const int8_t *)q == self->unk_c4)   // same team
                mask |= (1 << i);                              // 0x004b93e4-eb
        return (long double)mask;
    }
    case 0x128: {                                              // 0x004b940a
        const uint8_t *q = stats->pPlayerTable + 0x109;
        int32_t mask = 0;
        for (int32_t i = 1; i < 4; ++i, q += 0xb4)             // 0x004b9423-443c
            if ((int32_t)*(const int8_t *)q != self->unk_c4)   // INVERTED vs 0x127
                mask |= (1 << i);
        return (long double)mask;
    }
    case 0x129: {                                              // 0x004b9450
        const uint8_t *q = stats->pPlayerTable + 0x55;
        int32_t count = 0;
        for (int32_t i = 0; i < 4; ++i, q += 0xb4)             // 0x004b9467-4475
            if ((int32_t)*(const int8_t *)q == self->unk_c4)
                ++count;
        return (long double)count;
    }
    case 0x12a: return (g_NetSession_574644 != NULL) ? fOne : fZero;  // 0x004b9489-4491
    case 0x12b: {                                              // 0x004b94a8
        NetSessionScriptView *pNet =
            (NetSessionScriptView *)(uintptr_t)g_NetSession_574644;
        if (pNet == NULL)                                      // MOV EAX,[0x574644]; TEST; JZ fZero
            return fZero;                                      // 0x004b94a8-4af -> 0x004b971f
        if (pNet->pScriptCmdQueue == NULL) {                   // [ESI+0x88] 0x004b94bb-4bc3
            if (pNet->pSub00 != NULL) {                       // CMP [ESI],0 0x004b94c9
                if (g_bNetOpcodeTableInit_573d38 == 0)
                    NetOpcodeTable_Initialize();              // 0x004b94d2-4ddb
                // MOV EAX,[ESI] (=pSub00); MOV ESI,[EAX+0x8c]: LOAD the pointer
                // value stored at pSub00+0x8c, not its address (TEST ESI,ESI JZ
                // 0x004b969b at 0x004b94f3-4f9 can actually fire).
                NetOpcodeTableMgr *mgr = *(NetOpcodeTableMgr **)(void *)(
                    (uint8_t *)pNet->pSub00 + 0x8c);          // 0x004b94e0/4ea
                uint32_t wire = (uint32_t)g_abyWireOpcodeTable_573d3c[0x36];
                    // XOR EBX; MOV BL,[ECX+0x36] 0x004b94e8-4f0
                void *handler = NULL;                          // [ESP+0x2c] 0x004b94f5
                if (mgr != NULL) {                            // JZ 0x004b969b 0x004b94f9
                    if (mgr->bDirty != 0) {                   // [ESI+0xc] 0x004b94ff-504
                        int32_t *src = mgr->pSourceArray;
                        // entries = src ? src[0] : 0; count = src ? src[1] : 0 (0x004b950a-528)
                        mgr->pEntries = src != NULL
                            ? (NetOpcodeEntry *)(uintptr_t)src[0] : NULL;
                        mgr->nCount = src != NULL ? src[1] : 0;
                        mgr->bHandlersDword8 = 0;             // [ESI+0x10] 0x004b952b
                        mgr->bHandlersDwordC = 0;             // [ESI+0x14] 0x004b952e
                        if (mgr->nCount > 0) {                // JLE 0x004b95a4 0x004b9531
                            for (int32_t i = 0; i < mgr->nCount; ++i) {
                                src = mgr->pSourceArray;      // re-read 0x004b9535
                                NetOpcodeEntry *ents = src != NULL
                                    ? (NetOpcodeEntry *)(uintptr_t)src[0] : NULL;
                                mgr->pEntries = ents;         // 0x004b953f
                                if (ents == NULL)             // 0x004b9542 JZ continue
                                    continue;
                                void *h = ents[i].pHandler;   // [EAX+EDI+8] 0x004b9544
                                if (h == NULL)                // 0x004b954a JZ continue
                                    continue;
                                // scalar deleting destructor: MOV EDX,[ECX]; PUSH 1;
                                // CALL [EDX] (0x004b954c-50), object in ECX
                                ScalarDeletingDtorFn dtor = *(ScalarDeletingDtorFn *)h;
                                dtor(h, 1);
                                ents[i].pHandler = NULL;      // 0x004b9555
                                src = mgr->pSourceArray;      // re-read 0x004b955d
                                mgr->nCount = src != NULL ? src[1] : 0;  // 0x004b956c
                                for (int32_t j = 0; j < mgr->nCount; ++j)
                                    if (ents[j].pfnFactory == ents[i].pfnFactory)
                                        ents[j].pHandler = NULL;      // 0x004b9582
                            }
                        }
                        CRT_qsort((void *)(uintptr_t)mgr->pEntries, mgr->nCount, 0x0c,
                                  CNetHandlerEntry_Compare);    // 0x004b95a7-5bb
                        if (mgr->nCount > 0) {                // JLE 0x004b961d 0x004b95be
                            for (int32_t i = 0; i < mgr->nCount; ++i) {
                                NetOpcodeEntry *e = &mgr->pEntries[i];
                                if (e->pHandler == NULL) {    // 0x004b95ce-d3
                                    // CALL [EAX+4]: factory __cdecl(void), EAX = object
                                    e->pHandler =
                                        ((void *(*)(void))(uintptr_t)e->pfnFactory)();
                                    for (int32_t j = i + 1; j < mgr->nCount; ++j)
                                        if (mgr->pEntries[j].pfnFactory == e->pfnFactory)
                                            mgr->pEntries[j].pHandler = e->pHandler;
                                            // 0x004b95f8-5fc
                                }
                            }
                            const uint8_t *hb =
                                (const uint8_t *)mgr->pEntries + 0x08;  // 0x004b9626-629
                            for (int32_t k = 0; k < mgr->nCount; ++k, hb += 0x0c) {
                                const uint8_t *ho = (const uint8_t *)*(const void **)hb;
                                if (*(const int32_t *)(ho + 0x08) != 0)
                                    mgr->bHandlersDword8 = 1; // 0x004b9639
                                if (*(const int32_t *)(ho + 0x0c) != 0)
                                    mgr->bHandlersDwordC = 1; // 0x004b9644
                                if (mgr->bHandlersDword8 != 0 && mgr->bHandlersDwordC != 0)
                                    break;                    // 0x004b9647-453
                            }
                        }
                        mgr->bDirty = 0;                      // 0x004b965d
                    }
                    // binary search over the sorted 0xc-stride entries, UNSIGNED key
                    // compare (JNC 0x004b967c): [entry+0x00] vs wire
                    int32_t lo = 0;
                    int32_t hi = mgr->nCount - 1;             // DEC EDX; JS 0x004b9690
                    NetOpcodeEntry *found = NULL;
                    while (hi >= lo) {                        // JGE 0x004b966f 0x004b968c
                        int32_t mid = (hi + lo) >> 1;         // SAR EAX,1 0x004b9672
                        uint32_t key = (uint32_t)mgr->pEntries[mid].wireOpcode;
                        if (key == wire) {                    // JZ 0x004b972f
                            found = &mgr->pEntries[mid];
                            break;
                        }
                        if (key < wire)
                            lo = mid + 1;                     // 0x004b9684
                        else
                            hi = mid - 1;                     // 0x004b9689
                    }
                    handler = (found != NULL) ? found->pHandler : NULL;  // 0x004b9692-469b
                }
                pNet->pScriptCmdQueue = handler;              // [ESI+0x88] 0x004b969d-46a3
            }
        }
        const void *cached = pNet->pScriptCmdQueue;           // 0x004b96a9
        if (cached == NULL)                                   // 0x004b96af-46b1
            return fZero;
        return (long double)*(const int32_t *)((const uint8_t *)cached + 0x18);
            // FILD [EAX+0x18] 0x004b96b3
    }
    case 0x12c: return (long double)(int32_t)(int8_t)g_bNetPlayerMask_5bdea8;  // MOVSX 0x004b96c0
    case 0x12d: return (long double)g_fField_5bde90;          // FLD [0x005bde90] 0x004b96d9
    case 0x12e: return (long double)self->nPlayerNumber;      // FILD [ESI+0xc0] 0x004b96e9
    case 0x12f: return (long double)(int32_t)stats->nPlayerNumber;  // MOVSX [EAX+2] 0x004b96f9
    case 0x130: return (long double)self->unk_c4;             // FILD [ESI+0xc4] 0x004b970f
    default:
        return fZero;                                         // 0x004b8f3a JA -> 0x004b971f
    }
    return fZero;   // unreachable: every case returns; the two group `break`s only
                    // keep the inner switches closed (the ids cannot reach them)
}
RE_REPLACE_SIG(0x004b7920, CScriptVM_GetPropertyFloat, "mission_vm", "83ec185355");

// ==================== I41 / M055_reply chunk 1 (session 161) ====================
// The four script-VM distance getters 0x004b9b00/c50/d40/e30, the compound-assignment
// helper 0x004b9f10 and PrintMessageToLog 0x004b9ff0. All thiscall with the stack args
// popped by the callee (RET 0xc / RET 8); long double return kept, the originals leave
// the x87 result in ST(0) (FLD [0x0053d104] on every zero path) and the ExecuteSlice
// sites compare it against float slots with no intermediate store. The waypoint branch
// passes the fortress/object x,z with the global water-level Y [0x00589a84] (g_DefaultWeatherCamY_589a84)
// and calls 0x004bb2b0 with ECX = self, untouched through the whole body.

// 0x004b9b00: __thiscall(CScriptVM *self, uint32_t mode, CFortress *pFort1,
// CFortress *pFort2), RET 0xc (0x004b9b82). mode (ip[1]) is tested as a BYTE
// (MOV BL,[ESP+0x24] / TEST BL at 0x004b9b1d); nonzero returns 0.0 like the NULL args.
// 0x004b9b29-43: pFort1 has NO 0x200000 in flags2e0, pFort2 has bit0 but not bit1 of
// flags2e0 -> the distance is multiplied by 10.0 (FMUL [0x0053d114] 0x004b9b77):
// a non-stealth fortress measuring an active-but-not-something (bit1) target sees it
// "far". pFort1->i1bc8 != 0 (MOV ESI,[EAX+0x1bc8] 0x004b9b85) routes both Y through
// g_DefaultWeatherCamY_589a84 into the waypoint-path search 0x004bb2b0 (CALL 0x004b9bf5). Plain
// sqrt(dz^2+dx^2) otherwise (0x004b9c02..32 - same FST/FMUL-through-float chain as the
// 0x004b7920 cases 0x10b/0x10c rebuilt in session 158).
long double __attribute__((thiscall)) CScriptVM_GetFortressToFortressDistance(
        CScriptVM *self, uint32_t mode, CFortress *pFort1, CFortress *pFort2) {
    if (pFort1 == NULL || pFort2 == NULL || (uint8_t)mode != 0) {
        return (long double)0.0;                      // FLD [0x0053d104] 0x004b9c3c
    }
    if ((pFort1->flags2e0 & 0x200000) == 0            // TEST 0x004b9b29
        && (pFort2->flags2e0 & 1) != 0                // MOV EBX,[EDX+0x2e0]; TEST BL,1
        && (pFort2->flags2e0 & 2) == 0) {             // TEST BL,2 0x004b9b40
        long double dx = (long double)pFort1->posX - (long double)pFort2->posX;
        long double dz = (long double)pFort1->posZ - (long double)pFort2->posZ;
        volatile float dxr = (float)dx;   // FST dword [ESP+0x24] 0x004b9b61; x term = raw*dx * dxr (FMUL m32 0x004b9b69), z raw*raw
        return x87_fsqrt(dz * dz + dx * (long double)dxr) * (long double)g_fTen_53d114;
    }
    if (pFort1->i1bc8 != 0) {                         // 0x004b9b85
        return AI_ComputeWaypointPathDistance(self, pFort1->posX, g_DefaultWeatherCamY_589a84,
                                              pFort1->posZ, pFort2->posX, g_DefaultWeatherCamY_589a84,
                                              pFort2->posZ);          // CALL 0x004b9bf5
    }
    long double dx = (long double)pFort1->posX - (long double)pFort2->posX;
    long double dz = (long double)pFort1->posZ - (long double)pFort2->posZ;
    volatile float dxr = (float)dx;   // FST dword [ESP+0x24] 0x004b9c1e; FMUL m32 0x004b9c26
    return x87_fsqrt(dz * dz + dx * (long double)dxr);    // 0x004b9c02..32
}
RE_REPLACE_SIG(0x004b9b00, CScriptVM_GetFortressToFortressDistance, "mission_vm", "8b44240883");

// 0x004b9c50: __thiscall(CScriptVM *self, uint32_t mode, CEditorPlacedObject *pObj,
// CFortress *pFort), RET 0xc (0x004b9ced). Same NULL/byte-mode guard (0x004b9c57/65/71);
// NO stealth *10 branch. The waypoint gate is the FORTRESS' i1bc8
// (MOV ESI,[EAX+0x1bc8] 0x004b9c79); the object only contributes +0x14/+0x1c
// (posWorldX14/Z1c). Plain sqrt tail 0x004b9cf0..1a.
long double __attribute__((thiscall)) CScriptVM_GetObjectToFortressDistance(
        CScriptVM *self, uint32_t mode, CEditorPlacedObject *pObj, CFortress *pFort) {
    if (pObj == NULL || pFort == NULL || (uint8_t)mode != 0) {
        return (long double)0.0;                      // FLD [0x0053d104] 0x004b9d24
    }
    if (pFort->i1bc8 != 0) {                          // 0x004b9c79
        return AI_ComputeWaypointPathDistance(self, pObj->posWorldX14, g_DefaultWeatherCamY_589a84,
                                              pObj->posWorldZ1c, pFort->posX, g_DefaultWeatherCamY_589a84,
                                              pFort->posZ);           // CALL 0x004b9ce3
    }
    long double dx = (long double)pObj->posWorldX14 - (long double)pFort->posX;
    long double dz = (long double)pObj->posWorldZ1c - (long double)pFort->posZ;
    volatile float dxr = (float)dx;   // FST dword [ESP+0x24] 0x004b9d06; FMUL m32 0x004b9d0e
    return x87_fsqrt(dz * dz + dx * (long double)dxr);    // 0x004b9cf0..1a
}
RE_REPLACE_SIG(0x004b9c50, CScriptVM_GetObjectToFortressDistance, "mission_vm", "8b54240883");

// 0x004b9d40: __thiscall(CScriptVM *self, uint32_t mode, CFortress *pFort,
// CEditorPlacedObject *pObj), RET 0xc (0x004b9ddd). Mirror of 0x004b9c50 with the two
// object args swapped: pObj is the 3rd stack arg (MOV EDX,[ESP+0xc] 0x004b9d40, tested
// first), the fortress the 2nd (MOV EAX,[ESP+0x28] after the frame shift). Waypoint gate
// again the FORTRESS i1bc8 (0x004b9d69); plain sqrt tail 0x004b9de0..0a.
long double __attribute__((thiscall)) CScriptVM_GetFortressToObjectDistance(
        CScriptVM *self, uint32_t mode, CFortress *pFort, CEditorPlacedObject *pObj) {
    if (pObj == NULL || pFort == NULL || (uint8_t)mode != 0) {
        return (long double)0.0;                      // FLD [0x0053d104] 0x004b9e14
    }
    if (pFort->i1bc8 != 0) {                          // 0x004b9d69
        return AI_ComputeWaypointPathDistance(self, pObj->posWorldX14, g_DefaultWeatherCamY_589a84,
                                              pObj->posWorldZ1c, pFort->posX, g_DefaultWeatherCamY_589a84,
                                              pFort->posZ);           // CALL 0x004b9dd3
    }
    long double dx = (long double)pObj->posWorldX14 - (long double)pFort->posX;
    long double dz = (long double)pObj->posWorldZ1c - (long double)pFort->posZ;
    volatile float dxr = (float)dx;   // FST dword [ESP+0x24] 0x004b9df6; FMUL m32 0x004b9dfe
    return x87_fsqrt(dz * dz + dx * (long double)dxr);    // 0x004b9de0..0a
}
RE_REPLACE_SIG(0x004b9d40, CScriptVM_GetFortressToObjectDistance, "mission_vm", "8b54240c83");

// 0x004b9e30: __thiscall(CScriptVM *self, uint32_t mode, CEditorPlacedObject *pObj1,
// CEditorPlacedObject *pObj2), RET 0xc (0x004b9ed1). Both args are world objects
// (+0x14/+0x1c); EDX = 2nd stack arg (0x004b9e35), EAX = 3rd. NO fortress involved: the
// waypoint branch instead asks the VM's CURRENT fortress: self->pCurFortress (+0xfc)
// non-NULL AND its i1bc8 non-zero (MOV ESI,[ECX+0xfc] 0x004b9e59, MOV EBX,[ESI+0x1bc8]
// 0x004b9e63) - this is the only place in the four getters where ECX=self is read.
// Plain sqrt(obj1-obj2) otherwise (0x004b9ed4..f8).
long double __attribute__((thiscall)) CScriptVM_GetObjectToObjectDistance(
        CScriptVM *self, uint32_t mode, CEditorPlacedObject *pObj1, CEditorPlacedObject *pObj2) {
    if (pObj1 == NULL || pObj2 == NULL || (uint8_t)mode != 0) {
        return (long double)0.0;                      // FLD [0x0053d104] 0x004b9f02
    }
    if (self->pCurFortress != NULL && self->pCurFortress->i1bc8 != 0) {   // 0x004b9e59/63
        return AI_ComputeWaypointPathDistance(self, pObj1->posWorldX14, g_DefaultWeatherCamY_589a84,
                                              pObj1->posWorldZ1c, pObj2->posWorldX14,
                                              g_DefaultWeatherCamY_589a84, pObj2->posWorldZ1c);  // CALL 0x004b9ec7
    }
    long double dx = (long double)pObj1->posWorldX14 - (long double)pObj2->posWorldX14;
    long double dz = (long double)pObj1->posWorldZ1c - (long double)pObj2->posWorldZ1c;
    volatile float dxr = (float)dx;   // FST dword [ESP+0x24] 0x004b9ee4; FMUL m32 0x004b9eec
    return x87_fsqrt(dz * dz + dx * (long double)dxr);    // 0x004b9ed4..f8
}
RE_REPLACE_SIG(0x004b9e30, CScriptVM_GetObjectToObjectDistance, "mission_vm", "8b54240883");

// 0x004b9f10: __thiscall(CScriptVM *self, uint32_t propId, uint32_t op, float val),
// RET 0xc (0x004b9f4d). The compound float assignment helper (+ =, -, *, /) used by
// four ExecuteSlice opcodes. propId is the FIRST stack arg, taken as a byte and
// zero-extended to a WORD (MOVZX DI,byte [ESP+0xc] 0x004b9f2d), and is pushed in EDI
// to both callees. op is the 2nd arg AND 0xff (0x004b9f15), switch through the table
// at 0x004b9fe0; op > 3 does nothing (JA 0x004b9fda -> shared epilogue). Every case is
// Get/val-op/Set with the x87 chain 80-bit (FADD/FSUB/FMUL/FDIV dword [val] right after
// CALL 0x004b7920, e.g. 0x004b9f3b) and ONE rounding to float via FSTP dword before
// CALL 0x004b51b0 (0x004b9f42) - the float parameter does that rounding for us.
// case 3 first compares val with 0.0 in x87 (FLD val; FCOMP [0x0053d104]; TEST AH,0x40
// 0x004b9f96-a5): EQUAL -> SetPropertyFloat(propId, 0.0f) with NO getter call
// (PUSH 0x0 0x004b9fd0); otherwise the division.
void __attribute__((thiscall)) CScriptVM_ApplyCompoundAssignment(
        CScriptVM *self, uint32_t propId, uint32_t op, float val) {
    uint32_t id = (uint8_t)propId;                    // MOVZX byte 0x004b9f2d
    long double cur;
    switch (op & 0xff) {                              // 0x004b9f1b / 0x004b9fe0
    case 0:
        cur = CScriptVM_GetPropertyFloat(self, id);
        CScriptVM_SetPropertyFloat(self, id, (float)(cur + (long double)val));
        break;                                        // FADD 0x004b9f3b
    case 1:
        cur = CScriptVM_GetPropertyFloat(self, id);
        CScriptVM_SetPropertyFloat(self, id, (float)(cur - (long double)val));
        break;                                        // FSUB 0x004b9f5e
    case 2:
        cur = CScriptVM_GetPropertyFloat(self, id);
        CScriptVM_SetPropertyFloat(self, id, (float)(cur * (long double)val));
        break;                                        // FMUL 0x004b9f81
    case 3:
        // x87 ZF set = equal OR unordered, so NaN also takes the set-0 path
        if (val != 0.0f && val == val) {              // FCOMP [0x0053d104] 0x004b9f9a
            cur = CScriptVM_GetPropertyFloat(self, id);
            CScriptVM_SetPropertyFloat(self, id, (float)(cur / (long double)val));
        } else {
            CScriptVM_SetPropertyFloat(self, id, 0.0f);   // PUSH 0x0 0x004b9fd0
        }
        break;
    default:                                          // JA 0x004b9fda
        break;
    }
}
RE_REPLACE_SIG(0x004b9f10, CScriptVM_ApplyCompoundAssignment, "mission_vm", "8b44240856");

// ---- globals/callees needed only by CScriptVM_PrintMessageToLog (session 161) ----
    // HUD text-layout block, reloaded before every field read (0x004ba0c9/0ee/16f/184):
    // signed byte +0x0b = font index, signed word +0x116 = wrap width, signed byte
    // +0x3f = console line count (MOVSX sites there).
    // colour byte for message types 0..3: LEA EAX,[EAX+EAX*2]; MOV BL,[EAX*8+0x005b702b]
    // at 0x004ba00c (entries 0-3 of the jump table 0x004ba260 verified this session).
    // (bytes 2d*16 + 00 read from Ghidra at 0x00566270 this session); the separator row
    // strcpy'd into the console line ABOVE every message (0x004ba108-38 SCASB/REP MOVSD).
#define CBitmapFont_CountWrappedLines \
    RE_FUNC(int (__attribute__((fastcall)) *)(int fontIdx, int maxWidth, const char *szText), 0x00471fa0)
    // RET 4 (callee pops the one stack arg: no ADD ESP at 0x004ba0df): ECX=fontIdx,
    // EDX=maxWidth MOVSX'd at 0x004ba0d6/d9. M070/M073 BitmapFont convention.
#define CBitmapFont_ExtractWrappedLineByIndex \
    RE_FUNC(void (__attribute__((fastcall)) *)(int fontIdx, int maxWidth, const char *szText, \
            char *szOutBuf, int lineIdx), 0x00472050)
    // RET 0xc (no ADD ESP at 0x004ba17f+3): stack args (msg, outBuf, lineIdx) pushed
    // 0x004ba162-6e, ECX/EDX again MOVSX fontIdx/maxWidth.
#define CHudManager_InvalidateStatusPanel \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x0047e980)
    // RET 0; ECX = [0x005b6dfc] value loaded at 0x004ba094, CALL 0x004ba0a4.

// 0x004b9ff0: __thiscall(CScriptVM *self, const char *msg, int32_t color), RET 8
// (0x004ba1f0). Appends one message to the VM's 16-line console buffer
// (consoleLines/consoleWriteIdx/consoleLineColors, renamed in scriptvm.h on this asm).
// Colour (arg2, unsigned switch, table 0x004ba260): types 0-3 read the byte table at
// 0x005b702b stride 0x18, 4..8 the six fixed bytes 0x00576958-61, >8 (JA 0x004b9ffd,
// negatives included) the default 0x00576958.
// HUD mode = self->bGlobalVM != 0 (MOV EAX,[EBP+0xbc] 0x004ba046; the MISSION VM) AND
// g_HudState_5b6dfc != 0. It saves/forces the HUD tab, stamps the message-expiry time from
// the pause-aware clock (g_ClockPauseCount_5bd960 gate, [0x006007b0] timeGetTime minus
// g_ClockBaseTick_5bd968, else g_ClockPausedAt_5bd964; +5000 ms), invalidates the
// status panel, plays voice cue 0xc4 in game mode 8, then word-wraps msg with the HUD
// layout's font/wrap pair and writes: first a "----------------" separator line at the
// NEXT ring index, then every wrapped line from LAST to first (loop 0x004ba154,
// DEC/JNS), each time INC + signed wrap at layout byte +0x3f, strncpy 0xff + explicit
// NUL at [0xff] and the colour byte. Non-HUD mode just INCs the index, wraps at 16
// (CMP 0x10 JL 0x004ba20d), and strncpy's msg raw. numLines <= 0 skips the wrap loop
// but the separator row and colour are still written (JL 0x004ba251 at 0x004ba14e).
void __attribute__((thiscall)) CScriptVM_PrintMessageToLog(
        CScriptVM *self, const char *msg, int32_t color) {
    uint8_t colorByte;
    switch ((uint32_t)color) {
    case 0: case 1: case 2: case 3:
        colorByte = kConsoleMsgColors_5b702b[color * 0x18];        // 0x004ba00c
        break;
    case 4: colorByte = g_uColor4_576959; break;                   // 0x004ba018
    case 5: colorByte = g_uColor5_57695f; break;                   // 0x004ba020
    case 6: colorByte = g_uColor6_57695d; break;                   // 0x004ba028
    case 7: colorByte = g_uColor7_57695b; break;                   // 0x004ba030
    case 8: colorByte = g_uColor8_576961; break;                   // 0x004ba038
    default: colorByte = g_uAlertColorLo_576958; break;            // 0x004ba040
    }

    if (self->bGlobalVM != 0 && g_HudState_5b6dfc != NULL) {            // 0x004ba046-5c
        g_nPrevHudTab_5b6f60 = g_nCurHudTab_5b6f50;                // 0x004ba067-6f
        g_nCurHudTab_5b6f50 = 1;                                   // 0x004ba075
        int32_t now;
        if (g_ClockPauseCount_5bd960 != 0) {                       // 0x004ba062-7f
            now = (int32_t)g_ClockPausedAt_5bd964;                 // 0x004ba081
        } else {
            now = (int32_t)g_pfnTimeGetTime_6007b0() - (int32_t)g_ClockBaseTick_5bd968;
        }                                                          // 0x004ba088-8e
        g_nHudMessageExpireTime_5b70f8 = now + 5000;               // ADD EAX,0x1388
        CHudManager_InvalidateStatusPanel(g_HudState_5b6dfc);           // 0x004ba0a4
        if (g_GameMode_5ba2dc == 8) {                              // 0x004ba0a9
            SoundAccumChannel(g_SoundMgr_5b78c8, 0xc4);            // PUSH 0xc4 0x004ba0b8
        }

        uint8_t *pHud = g_pHudLayout_5b6e10;                       // 0x004ba0c9
        int32_t numLines = CBitmapFont_CountWrappedLines(
            (int)*(const int8_t *)(pHud + 0x0b),                   // MOVSX ECX 0x004ba0d6
            (int)*(const int16_t *)(pHud + 0x116),                 // MOVSX EDX 0x004ba0cf
            msg);
        self->consoleWriteIdx++;                                   // 0x004ba0e1-8
        pHud = g_pHudLayout_5b6e10;                                // 0x004ba0ee
        if (self->consoleWriteIdx >= (int32_t)*(const int8_t *)(pHud + 0x3f)) {
            self->consoleWriteIdx = 0;                             // 0x004ba0fc
        }
        int32_t idx = self->consoleWriteIdx;
        strcpy(self->consoleLines[idx], kStrConsoleDashes_566270); // 0x004ba108-38
        self->consoleLineColors[idx] = colorByte;                  // 0x004ba147

        char lineBuf[256];                                         // frame buffer [ESP+0x18]
        for (int32_t lineIdx = numLines - 1; lineIdx >= 0; lineIdx--) {
            // 0x004ba140-4e: LEA ESI,[numLines-1]; JL 0x004ba251 when numLines <= 0
            self->consoleWriteIdx++;                               // 0x004ba154-63
            pHud = g_pHudLayout_5b6e10;                            // 0x004ba16f
            CBitmapFont_ExtractWrappedLineByIndex(
                (int)*(const int8_t *)(pHud + 0x0b),
                (int)*(const int16_t *)(pHud + 0x116),
                msg, lineBuf, lineIdx);                            // CALL 0x004ba17f
            pHud = g_pHudLayout_5b6e10;                            // 0x004ba184
            if (self->consoleWriteIdx >= (int32_t)*(const int8_t *)(pHud + 0x3f)) {
                self->consoleWriteIdx = 0;                         // 0x004ba198
            }
            idx = self->consoleWriteIdx;
            CRT_strncpy(self->consoleLines[idx], lineBuf, 0xff);   // CALL 0x004ba1b9
            self->consoleLines[idx][0xff] = '\0';                  // 0x004ba1cb
            self->consoleLineColors[idx] = colorByte;              // 0x004ba1d9
        }
    } else {
        self->consoleWriteIdx++;                                   // 0x004ba1f3-8
        if (self->consoleWriteIdx >= 16) {                         // CMP 0x10 JL 0x004ba20d
            self->consoleWriteIdx = 0;                             // 0x004ba207
        }
        int32_t idx = self->consoleWriteIdx;
        CRT_strncpy(self->consoleLines[idx], msg, 0xff);           // CALL 0x004ba22b
        self->consoleLines[idx][0xff] = '\0';                      // 0x004ba23c
        self->consoleLineColors[idx] = colorByte;                  // 0x004ba24a
    }
}
RE_REPLACE_SIG(0x004b9ff0, CScriptVM_PrintMessageToLog, "mission_vm", "8b44240881");

// ---- globals needed only by CScriptVM_RenderConsoleLines (session 162) ----
typedef void (__attribute__((fastcall)) *RenderTextFn_5b3fb0)(
        int fontIdx, uint32_t color, int x, int y, const char *szText, void *pClipRect);
// (D11 s160) globals.h now typedefs DrawText2DFn itself; the old
// `typedef RenderTextFn_5b3fb0 DrawText2DFn;` alias was deleted (conflicting typedef).
    // GCC fastcall: fontIdx in ECX, colour in EDX (callee reads DL), the four tail args
    // on the stack, callee pops (0x004ba2c7-0f2 pushes clip, text, y, x, no ADD ESP).
    // font-render function slot, CALL [0x005b3fb0] at 0x004ba2f2/004ba34f.
    // static clip rectangle always passed as the last arg (PUSH 0x5b3f98 0x004ba2c7).

// 0x004ba290: __thiscall(CScriptVM *self, int16_t x, int16_t y), RET 0x8 (0x004ba30b).
// Draws the console ring buffer at screen (x,y) (both stack args MOVSX'd as signed
// words, 0x004ba2b9/004ba30e). HUD mode = self->bGlobalVM (+0xbc) != 0: maxLines =
// MOVSX byte [layout+0x3f]; nothing is drawn when it is <= 0 (JLE 0x004ba35c). lineIdx
// starts at +0x11c; at the loop head a negative lineIdx jumps to maxLines-1
// (LEA ESI,[ECX-0x1] 0x004ba2c2). Row height = MOVSX byte [layout+0x3e] * row + y;
// the layout pointer is reloaded after every draw (0x004ba2f8) and its +0x3f re-read
// for the row test, +0x0b (font idx, MOVSX) and +0x3e for the next draw. Colour byte
// from consoleLineColors[lineIdx] (MOV DL 0x004ba2e1), text from consoleLines[lineIdx].
// Non-HUD mode: draws all 16 slots starting at consoleWriteIdx+1 with the index wrapped
// by signed CMP 0x10/JL (0x004ba316-1b), loop fixed at 16 rows (CMP EBX,0x10 0x004ba357).
void __attribute__((thiscall)) CScriptVM_RenderConsoleLines(
        CScriptVM *self, int16_t x, int16_t y) {
    int32_t lineIdx = self->consoleWriteIdx;              // 0x004ba29c
    if (self->bGlobalVM != 0) {                           // 0x004ba296-2a4
        uint8_t *pHud = g_pHudLayout_5b6e10;              // 0x004ba2a6
        int32_t maxLines = (int32_t)*(const int8_t *)(pHud + 0x3f);   // MOVSX 0x004ba2ad
        if (maxLines > 0) {
            for (int32_t row = 0; ; ) {
                if (lineIdx < 0) {                        // 0x004ba2be
                    lineIdx = maxLines - 1;               // 0x004ba2c2
                }
                int32_t drawY = (int32_t)*(const int8_t *)(pHud + 0x3e) * row
                                + (int32_t)y;             // 0x004ba2d6-dd
                (*(RenderTextFn_5b3fb0 *)&g_pfnDrawText_5b3fb0)(
                        (int32_t)*(const int8_t *)(pHud + 0x0b),      // MOVSX 0x004ba2ee
                        self->consoleLineColors[lineIdx], // MOV DL 0x004ba2e1
                        (int32_t)x, drawY,
                        self->consoleLines[lineIdx],
                        g_ScreenClipRect_5b3f98);         // CALL [0x005b3fb0] 0x004ba2f2
                pHud = g_pHudLayout_5b6e10;               // 0x004ba2f8
                row++;                                    // 0x004ba2fd
                lineIdx--;                                // 0x004ba2fe
                maxLines = (int32_t)*(const int8_t *)(pHud + 0x3f);   // 0x004ba2ff
                if (row >= maxLines) {                    // CMP/JL 0x004ba305
                    break;
                }
            }
        }
    } else {
        lineIdx++;                                        // 0x004ba313
        for (int32_t row = 0; row < 16; row++, lineIdx++) {
            if (lineIdx >= 16) {                          // CMP ESI,0x10 0x004ba316
                lineIdx = 0;                              // 0x004ba31b
            }
            uint8_t *pHud = g_pHudLayout_5b6e10;          // 0x004ba336
            int32_t drawY = (int32_t)*(const int8_t *)(pHud + 0x3e) * row
                            + (int32_t)y;                 // 0x004ba33b-42
            (*(RenderTextFn_5b3fb0 *)&g_pfnDrawText_5b3fb0)(
                    (int32_t)*(const int8_t *)(pHud + 0x0b),          // 0x004ba34b
                    self->consoleLineColors[lineIdx],     // MOV DL 0x004ba32e
                    (int32_t)x, drawY,
                    self->consoleLines[lineIdx],
                    g_ScreenClipRect_5b3f98);             // CALL [0x005b3fb0] 0x004ba34f
        }
    }
}
RE_REPLACE_SIG(0x004ba290, CScriptVM_RenderConsoleLines, "mission_vm", "535556578b");

// ---- callees/globals needed only by ScriptVM_SendNetworkScriptVars (session 162) ----
#define CNetPacketDispatcher_RebuildAndSortHandlerTable \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x00410660)
    // RET 0 (fnctx 0x00410660 "returns: RET", qsort callee 0x00528530); site 0x004ba3c2
    // with ECX = dispatcher and no stack args. Digest name (rebuild_replies_digest:2556).
#define CNetPacketDispatcher_BinarySearchHandlerByOpcode \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *self, int32_t wireOpcode), 0x00410fb0)
    // RET 4; same name/VA as mpsetup.cpp:749; site 0x004ba3d4, wire AND 0xff 0x004ba3cd.
#define CNetWorldSyncManager_FindSlotByPlayerNumber \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *pNetWorldSyncManager, \
            int32_t playerNumber), 0x0041c9b0)
    // RET 4; same name/VA as mpsetup.cpp:963; site 0x004ba430, -1 when absent (JL 0x004ba44c).
#define NetSend_CommandPacket_36 \
    RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *pTransport, void *pPeerMask, \
            void *pCmdData), 0x0040df10)
    // GCC fastcall: transport ECX (digest:1500 "Ghidra missed ECX"), pPeerMask EDX,
    // pCmdData stack; RET 0x4 (fnctx 0x0040df10 "returns: RET 0x4"; no ADD ESP 0x004ba469).
    // net-slot -> peer bitmask table, stride 0x10 (SHL EAX,4; MOV EDX,[EAX+0x5422c4] 0x004ba43c).

// 0x004ba370: __stdcall(uint8_t playerMask, void *pVars), RET 0x8 (0x004ba471).
// Sends script variables (opcode 0x36 wire map) to the players selected by the byte
// mask. No ECX this (PUSH ECX 0x004ba370 only saves it). Gate on g_NetSession_574644;
// the cached command handler at [obj+0x88] (NetSessionScriptView::pScriptCmdQueue) is
// filled on demand exactly like NetSession_GetScriptCmdQueue above, except via the
// standalone dispatcher helpers CALL 0x00410660/0x00410fb0 and the handler OBJECT at
// [entry+0x8] (0x004ba3dd; the 0x12b getter stored [handler+0x18] instead).
// Mask handling: 0x0f means "everybody" -> g_5745bc (0x004ba400-40a); otherwise walk
// the bits with ARITHMETIC SAR BL,0x1 (0x004ba44c, so int8_t >>=1), skip the local
// player (MOVSX [g_GameStats_5bc4a8+0x02] 0x004ba41a) and OR the slot bitmask table
// at 0x005422c4 + (slot << 4). Finally fastcall 0x0040df10 with ECX = [[574644]],
// EDX = &destMask, stack pVars; its result is the return value (MOV EBX,EAX 0x004ba469).
int32_t __attribute__((stdcall)) ScriptVM_SendNetworkScriptVars(
        uint8_t playerMask, void *pVars) {
    NetSessionScriptView *pNet =
        (NetSessionScriptView *)(uintptr_t)g_NetSession_574644;   // 0x004ba374
    if (pNet == NULL) {                                    // JZ 0x004ba46b
        return 0;
    }
    if (pNet->pScriptCmdQueue == NULL) {                   // [EDI+0x88] 0x004ba384-38c
        if (pNet->pSub00 != NULL) {                        // CMP [EDI],0 0x004ba38e
            if (g_bNetOpcodeTableInit_573d38 == 0)         // 0x004ba393-39a
                NetOpcodeTable_Initialize();               // CALL 0x00407520 0x004ba39c
            int32_t wire = (int32_t)g_abyWireOpcodeTable_573d3c[0x36]; // MOV CL 0x004ba3a6
            void *pDisp = *(void **)((uint8_t *)pNet->pSub00 + 0x8c); // 0x004ba3af
            void *handler = NULL;                          // (JZ 0x004ba3e2 path)
            if (pDisp != NULL) {                           // 0x004ba3b7
                if (*(int32_t *)((uint8_t *)pDisp + 0x0c) != 0)      // 0x004ba3b9-3be
                    CNetPacketDispatcher_RebuildAndSortHandlerTable(pDisp); // 0x004ba3c2
                void *pEntry =
                    CNetPacketDispatcher_BinarySearchHandlerByOpcode(pDisp, wire); // 0x004ba3d4
                if (pEntry != NULL)                        // JZ 0x004ba3e2 0x004ba3db
                    handler = *(void **)((uint8_t *)pEntry + 0x08); // 0x004ba3dd
            }
            pNet->pScriptCmdQueue = handler;               // 0x004ba3e4
        }
        if (pNet->pScriptCmdQueue == NULL)                 // re-read 0x004ba3ea-3f2
            return 0;
    }

    uint32_t destMask = 0;                                 // local [ESP+0xc] 0x004ba3f8
    int8_t mask = (int8_t)playerMask;                      // MOV BL 0x004ba3f4
    if (mask == 0x0f) {                                    // CMP BL,0xf 0x004ba400
        destMask = g_5745bc;                               // MOV EAX,[0x005745bc]
    } else {
        int32_t localPlayer = (int32_t)
            ((CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8)->nPlayerNumber; // MOVSX +0x02
        for (int32_t playerIdx = 0; mask != 0; mask >>= 1, playerIdx++) { // SAR/JNZ 0x004ba44c-451
            if ((mask & 1) != 0 && playerIdx != localPlayer) {           // 0x004ba420-427
                // M144-21: 0x004ba429 reloads ECX from the GLOBAL [0x00574644] on every
                // iteration (the cached entry value is not used); if an earlier callee
                // changed the session pointer, 1998 calls the next slot lookup on the new one.
                int32_t slot = CNetWorldSyncManager_FindSlotByPlayerNumber(
                        (NetSessionScriptView *)(uintptr_t)g_NetSession_574644, // MOV ECX,[0x00574644] 0x004ba429
                        playerIdx);                  // CALL 0x004ba430
                if (slot >= 0)                             // JL 0x004ba44c
                    destMask |= kNetSlotPeerMasks_5422c4[slot * 4];      // 0x004ba43c-48
            }
        }
    }
    // M144-21: 0x004ba453 reloads ECX from [0x00574644] and 0x004ba462 takes ECX = [ECX],
    // so the fastcall `this` is the CURRENT global session's pSub00, not the entry cache.
    return NetSend_CommandPacket_36(
            ((NetSessionScriptView *)(uintptr_t)g_NetSession_574644)->pSub00, // 0x004ba453/462
            &destMask, pVars); // CALL 0x004ba464
}
RE_REPLACE_SIG(0x004ba370, ScriptVM_SendNetworkScriptVars, "mission_vm", "515356578b");

// ---- globals/callees/strings needed only by Mission_LoadMissionScriptFile (162) ----
    // bytes 2e 62 69 6e 00 read from the image at 0x0056635c THIS session (the reply
    // guessed ".smf"; the exe appends ".bin" at 0x004ba51c).
    // "C:\strat\strat\asource\..." debug src-file name pushed at 0x004ba4bb.
    // "Couldn't load mission script data file - %s.\n"        (fnctx strings 0x004ba561)
    // "Error reading mission script data file header - %s.\n" (0x004ba590)
    // "Error mission script version is not identical is %f,should be %f.\n" (0x004ba5bf)
    // "Error reading mission script data - %s.\n"             (0x004ba6e6)
    // 0x3FCF5C29 = 1.62f (bytes read THIS session); the version-error sprintf's second
    // arg 0x3FF9EB85_20000000 (pushed 0x004ba5af-b4) is exactly (double)k_fScriptVer.
#define VFS_Open \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was VFS_Open
    // same name/VA/conventions as explore.cpp:2195; site 0x004ba54f (line = 0xf61).
#define VFS_CloseFile \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)
    // explore.cpp:2198; site 0x004ba717 (callee pops: no ADD ESP at 0x004ba71c).
#define VFS_NotifyRead \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *stream, int32_t n), 0x004de290)
    // explore.cpp:2200; sites 0x004ba581/68c/6b1/6d6.
#define Stratosphere_FatalErrorBox RE_FUNC(void (__cdecl *)(const char *, ...), 0x00425cb0)
#define App_Shutdown   RE_FUNC(void (__cdecl *)(void), 0x00425b00)
typedef int32_t (__attribute__((thiscall)) *VFile_ReadFn)(
        void *self, void *pBuf, int32_t elemSize, int32_t count);
    // CVirtualFile vtable slot +0x20 (CALL [EDX+0x20] 0x004ba578/683/6a8/6cd; RET 0xc,
    // the vtable pointer is RELOADED before every read: MOV EDX,[ESI] each site).
struct ScriptFileHeader {                     // read 0x14 bytes (PUSH 0x14 0x004ba573)
    float version_00;
    int32_t size1_04;                         // bytecode size
    int32_t size2_08;                         // string table size
    int32_t size3_0c;                         // object-name block size
    int32_t numObjects_10;
};
static_assert(sizeof(ScriptFileHeader) == 0x14, "sfh 0x14");

// 0x004ba480: __thiscall(const char *szMissionName in ECX), RET 0 at
// 0x004ba5f2/0x004ba707/0x004ba821. Loads <g_ActiveAIScriptDirBuf>\<name>.bin via
// debug name/line "C:\strat\...\mission.cpp",0xf61 (0x004ba549-54f), reads the 0x14
// header through the stream vtable +0x20, and every payload read is followed by
// VFS_NotifyRead. Every failure path: Stratosphere_FatalErrorBox(fmt, path) + App_Shutdown +
// return 1. Version check 0x004ba59a-a9 is x87 FCOMP + TEST AH,0x40 (ZF): a NaN
// version counts as EQUAL and CONTINUES; only an ordered unequal version errors.
// Old bytecode/string-table/obj-names are Mem_Free'd + NULLed (0x004ba5f3-62f),
// then malloc'd per non-zero size; three raw reads follow (elem size 1, count = sizeN;
// zero counts read into NULL buffers harmlessly - the exe does the same). Success
// (0x004ba708): close the stream through its POINTER (0x004ba708-717), store
// numObjects_10 into g_5bdea0, free+NULL g_5bded4,
// and when obj-names exist: Mem_Alloc(count*4) EVEN for count <= 0 (0x004ba74f),
// then for each i resolve the name by scanning world-editor layers kind 6
// (WorldEditor_GetFirst/NextObjectInLayers, ECX=6 0x004ba785/7cf) comparing
// szName17c, storing NULL when unmatched; the layerIdx scratch reuses the dead path
// buffer slot ([ESP+0x28] E-0x104 at 0x004ba77e - keep a plain local). Return 0.
int32_t __attribute__((thiscall)) Mission_LoadMissionScriptFile(
        const char *szMissionName) {
    char path[0x100];
    strcpy(path, g_ActiveAIScriptDirBuf);          // 0x004ba491-4b8
    strcat(path, kStrBackslash_54527c);            // 0x004ba4c5-4f1 ("\\" globals.h:204)
    strcat(path, szMissionName);                   // 0x004ba4f3-51a
    strcat(path, kStrMissionBinExt_56635c);        // 0x004ba51c-547 (".bin")
    void *pFile = VFS_Open(g_pFileManager_5eaec0, path, g_StrModeRb_5414a4,
                               kStrMissionCpp_566364, 0xf61);   // CALL 0x004ba54f
    if (pFile == NULL) {                           // 0x004ba558-55a
        Stratosphere_FatalErrorBox(kStrErrNoMissionFile_56632c, path);      // 0x004ba55c-6eb
        App_Shutdown();                                          // 0x004ba6f3
        return 1;                                                // 0x004ba6f8
    }

    ScriptFileHeader hdr;                          // frame [ESP+0x14]
    int32_t itemsRead = (*(VFile_ReadFn *)(*(uintptr_t *)pFile + 0x20))(
            pFile, &hdr, 0x14, 1);                 // CALL [EDX+0x20] 0x004ba578
    VFS_NotifyRead(pFile, itemsRead);              // 0x004ba581
    if (itemsRead != 1) {                          // CMP EDI,1 JNZ 0x004ba586-89
        Stratosphere_FatalErrorBox(kStrErrMissionHdr_5662f4, path);          // 0x004ba58b-6eb
        App_Shutdown();
        return 1;
    }
    // x87 FCOMP [0x0053d118]; TEST AH,0x40; JNZ OK (0x004ba5a4-a9): unordered counts
    // as equal, so a NaN version continues loading like the exe does.
    if (hdr.version_00 != k_fScriptVer_53d118 &&
        hdr.version_00 == hdr.version_00) {
        CRT_sprintf(kScriptFmtBuf_5bbd60, kStrErrMissionVer_5662b0,
                    (double)hdr.version_00, (double)k_fScriptVer_53d118); // 0x004ba5c9
        Stratosphere_FatalErrorBox(kScriptFmtBuf_5bbd60);      // 1 arg, ADD ESP,4 0x004ba5d6-db
        App_Shutdown();                            // 0x004ba5de
        return 1;                                  // 0x004ba5e3
    }

    Mem_Free(g_5bded8);         g_5bded8 = NULL;
    Mem_Free(g_5bdebc);      g_5bdebc = NULL;
    Mem_Free(g_5bdeb8);         g_5bdeb8 = NULL;
        // free/free/free interleaved with the three NULL stores (0x004ba5f3-62f);
        // no aliasing, order is not observable.
    if (hdr.size1_04 != 0)                         // CMP/JZ 0x004ba62d-635
        g_5bded8 = Mem_Alloc((size_t)hdr.size1_04);   // 0x004ba638
    if (hdr.size2_08 != 0)
        g_5bdebc = Mem_Alloc((size_t)hdr.size2_08);// 0x004ba64e
    if (hdr.size3_0c != 0)
        g_5bdeb8 = (char *)Mem_Alloc((size_t)hdr.size3_0c); // 0x004ba664

    int32_t got = (*(VFile_ReadFn *)(*(uintptr_t *)pFile + 0x20))(
            pFile, g_5bded8, 1, hdr.size1_04);  // 0x004ba683
    VFS_NotifyRead(pFile, got);                    // 0x004ba68c
    if (got == hdr.size1_04) {                     // 0x004ba691-695
        got = (*(VFile_ReadFn *)(*(uintptr_t *)pFile + 0x20))(
                pFile, g_5bdebc, 1, hdr.size2_08);   // 0x004ba6a8
        VFS_NotifyRead(pFile, got);                // 0x004ba6b1
        if (got == hdr.size2_08) {                 // 0x004ba6b6-6ba
            got = (*(VFile_ReadFn *)(*(uintptr_t *)pFile + 0x20))(
                    pFile, g_5bdeb8, 1, hdr.size3_0c);  // 0x004ba6cd
            VFS_NotifyRead(pFile, got);            // 0x004ba6d6
            if (got == hdr.size3_0c) {             // 0x004ba6db-6df
                void *fileLocal = pFile;           // slot [ESP+0x14] (E-0x11c) 0x004ba713
                VFS_CloseFile(g_pFileManager_5eaec0, &fileLocal);        // 0x004ba717
                g_5bdea0 = hdr.numObjects_10;           // 0x004ba726
                Mem_Free(g_5bded4);                    // 0x004ba72c
                g_5bded4 = NULL;                         // 0x004ba739
                if (g_5bdeb8 != NULL) {     // CMP/JZ 0x004ba73b-741
                    g_5bded4 = (CEditorPlacedObject **)
                        Mem_Alloc((size_t)(g_5bdea0 * 4)); // 0x004ba757
                    const char *pCurName = (const char *)g_5bdeb8;  // EBP
                    for (int32_t i = 0; i < g_5bdea0; i++) { // 0x004ba772/80f
                        ((CEditorPlacedObject **)g_5bded4)[i] = NULL;  // 0x004ba782
                        int32_t layerIdx;                    // exe reuses dead path slot
                        CEditorPlacedObject *pObj = WorldEditor_GetFirstObjectInLayers(
                                6, &layerIdx);              // ECX=6 0x004ba785-8a
                        while (pObj != NULL) {
                            if (strcmp(pObj->szName17c, pCurName) == 0) {  // 0x004ba797-c8
                                ((CEditorPlacedObject **)g_5bded4)[i] = pObj;  // 0x004ba7e1
                                break;
                            }
                            pObj = WorldEditor_GetNextObjectInLayers(
                                    6, &layerIdx, pObj);    // CALL 0x00457930 0x004ba7d4
                        }
                        pCurName += strlen(pCurName) + 1;   // 0x004ba7f0-803
                    }
                }
                return 0;                                  // XOR EAX 0x004ba818
            }
        }
    }
    Stratosphere_FatalErrorBox(kStrErrMissionData_566284, path);        // 0x004ba6e1-6eb
    App_Shutdown();                                         // 0x004ba6f3
    return 1;                                               // 0x004ba6f8
}
RE_REPLACE_SIG(0x004ba480, Mission_LoadMissionScriptFile, "mission_vm", "81ec1c0100");

// ---- globals/strings needed only by Mission_LoadAIScriptFile (session 163) ----
    // ".\aiscript\ai_fort\" (image bytes 2e 5c 61 ... 5c 00 read via Ghidra THIS session)
    // "Couldn't load ai script data file - %s.\n"           (PUSH 0x004ba8e5)
    // "Error reading ai script data file header - %s.\n"    (PUSH 0x004ba914)
    // "Error ai script version is not identical is %f,should be %f.\n" (PUSH 0x004ba943)
// The five "current AI script block" globals: the ctor loads them into fortress-VM
// +0xa0..+0xac and +0xb0 (0x004b0bc0..0x004b0c63); this function is their producer.
// (Neutral g_5bdeXX aliases at the top of this file stay for the ctor read sites,
// same pattern as g_5bded8 vs g_5bded8 above.)

// 0x004ba830: __thiscall(const char *szAiName in ECX), RET 0 at 0x004ba976/0x004baa8b/
// 0x004baba9, size 890. path = ".\aiscript\ai_fort\" + name + ".bin" (0x004ba841-8cb,
// extension VA 0x0056635c same as Mission_LoadMissionScriptFile). Open through
// VFS_Open with debug name 0x00566364, line 0xfbb (PUSH 0x004ba850). Same
// header/stream machinery as 0x004ba480 but writing the AI script-block globals; the
// final "data read" error reuses the MISSION string 0x00566284 (PUSH 0x004baa6a).
// Allocs (CORRECTED W11 session 5): 0x004ba9aa MOV EAX,[ESP+0x1c] runs BEFORE the
// ADD ESP,4 of the third free, so it reads frame +0x18 = header.size1_04 (the same
// bytes as 0x004ba626 in 0x004ba480). The bytecode buffer is size1_04, alloc 2
// (0x004ba9c9, after the ADD) is size2_08, alloc 3 (0x004ba9df) size3_0c. The old
// "size2 quirk" reading under-allocated the bytecode and read size1 bytes into it:
// heap overflow that crashed Single Mission (AI opponents) during model preload.
// Free order 0x004ba977-9b3: free [5bdec8], [5bdec4], [5bde8c] interleaved with the
// three NULL stores. Version gate FLD hdr + FCOMP [0x0053d118] + TEST AH,0x40 (ZF) ->
// NaN version counts EQUAL and loading CONTINUES (0x004ba91e-2d), exactly as 0x004ba480.
// Success 0x004baa8c: VFS_CloseFile through a stack copy of pFile; g_5bdeb4
// = hdr.numObjects_10 UNCONDITIONALLY (store before the test 0x004baaab); g_pAiObjects
// free+NULL only WHEN NON-NULL (CMP/JZ 0x004baaab/0x004baab1). Name scan only when
// g_5bde8c != NULL (0x004baac2): Mem_Alloc(count*4) EVEN for count <= 0
// (LEA EAX,[EDX*4] 0x004baad7; loop skipped by JLE 0x004baafa); GetFirst ECX=6 gets a
// fresh scratch [ESP+0x28] (0x004bab06); CORRECTED W11 session 5: GetNext's [ESP+0x2c]
// at 0x004bab53 comes right after 0x004bab52 PUSH EDI, so it is the SAME slot (one shared
// layer index, as in 0x004ba480). The old reading below ignored that PUSH: "IS THE STILL-
// LIVE PATH BUFFER (0x004bab53) = bytes ".\ai" = 0x69615C2E: GetNext 0x00457930
// returns *pCur (the object's +0 next) when non-NULL and only advances the layerIdx
// when *pCur == 0, where idx >= 5 makes it return 0 - so the original layer walk never
// continues from the scratch; keep that faithfully. Match = inlined strcmp on
// szName17c (byte-compare loop 0x004bab25-4e, SBB pair = "equal" result 0).
int32_t __attribute__((thiscall)) Mission_LoadAIScriptFile(const char *szAiName) {
    char path[0x100];
    strcpy(path, kStrAiFortDir_566424);           // 0x004ba841-464
    strcat(path, szAiName);                        // 0x004ba872-89e
    strcat(path, kStrMissionBinExt_56635c);        // 0x004ba8a0-8cb (".bin")
    void *pFile = VFS_Open(g_pFileManager_5eaec0, path, g_StrModeRb_5414a4,
                               kStrMissionCpp_566364, 0xfbb);   // CALL 0x004ba8d3
    if (pFile == NULL) {                           // 0x004ba8da-8de
        Stratosphere_FatalErrorBox(kStrErrNoAiFile_5663f8, path);           // 0x004ba8e0-ea
        App_Shutdown();                                         // 0x004baa77
        return 1;                                               // 0x004baa7c
    }

    ScriptFileHeader hdr;                          // frame [ESP+0x18] (E-0x118) at 0x004ba8f3
    int32_t itemsRead = (*(VFile_ReadFn *)(*(uintptr_t *)pFile + 0x20))(
            pFile, &hdr, 0x14, 1);                 // CALL [EDX+0x20] 0x004ba8fc
    VFS_NotifyRead(pFile, itemsRead);              // 0x004ba905
    if (itemsRead != 1) {                          // CMP EDI,1 JNZ 0x004ba90a-0d
        Stratosphere_FatalErrorBox(kStrErrAiHdr_5663c8, path);              // 0x004ba90f-19
        App_Shutdown();
        return 1;
    }
    if (hdr.version_00 != k_fScriptVer_53d118 &&
        hdr.version_00 == hdr.version_00) {        // FCOMP/TEST AH,0x40 0x004ba91e-2d
        CRT_sprintf(kScriptFmtBuf_5bbd60, kStrErrAiVer_566388,
                    (double)hdr.version_00, (double)k_fScriptVer_53d118); // 0x004ba94d
        Stratosphere_FatalErrorBox(kScriptFmtBuf_5bbd60);      // ADD ESP,4 0x004ba95f
        App_Shutdown();                            // 0x004ba962
        return 1;                                  // 0x004ba967
    }

    Mem_Free(g_5bdec8);    g_5bdec8 = NULL;    // 0x004ba977-8a
    Mem_Free(g_5bdec4); g_5bdec4 = NULL; // 0x004ba982-9e
    Mem_Free(g_5bde8c);    g_5bde8c = NULL;    // 0x004ba996-9b3
    if (hdr.size1_04 != 0)                         // MOV EAX,[ESP+0x1c] 0x004ba9aa (PUSH in flight = +0x18)
        g_5bdec8 = Mem_Alloc((size_t)hdr.size1_04);        // 0x004ba9bc
    if (hdr.size2_08 != 0)                         // 0x004ba9c9
        g_5bdec4 = Mem_Alloc((size_t)hdr.size2_08);     // 0x004ba9d2
    if (hdr.size3_0c != 0)                         // 0x004ba9df
        g_5bde8c = (char *)Mem_Alloc((size_t)hdr.size3_0c);// 0x004ba9e8

    int32_t got = (*(VFile_ReadFn *)(*(uintptr_t *)pFile + 0x20))(
            pFile, g_5bdec8, 1, hdr.size1_04);     // 0x004ba9f5-a07
    VFS_NotifyRead(pFile, got);                    // 0x004baa10
    if (got == hdr.size1_04) {                     // CMP EDI,[ESP+0x18] 0x004baa15
        got = (*(VFile_ReadFn *)(*(uintptr_t *)pFile + 0x20))(
                pFile, g_5bdec4, 1, hdr.size2_08);        // 0x004baa1b-2c
        VFS_NotifyRead(pFile, got);                // 0x004baa35
        if (got == hdr.size2_08) {                 // 0x004baa3a
            got = (*(VFile_ReadFn *)(*(uintptr_t *)pFile + 0x20))(
                    pFile, g_5bde8c, 1, hdr.size3_0c);       // 0x004baa40-51
            VFS_NotifyRead(pFile, got);            // 0x004baa5a
            if (got == hdr.size3_0c) {             // 0x004baa5f
                void *fileLocal = pFile;           // [ESP+0x10] 0x004baa92-9b
                VFS_CloseFile(g_pFileManager_5eaec0, &fileLocal);        // 0x004baa9b
                g_5bdeb4 = hdr.numObjects_10;               // 0x004baaab
                if (g_5bdea4 != NULL) { // 0x004baab1
                    Mem_Free(g_5bdea4);                    // 0x004baab4
                    g_5bdea4 = NULL;                         // 0x004baabc
                }
                if (g_5bde8c != NULL) {        // CMP/JZ 0x004baac2-c9
                    g_5bdea4 = (CEditorPlacedObject **)
                        Mem_Alloc((size_t)(g_5bdeb4 * 4)); // 0x004baadf
                    const char *pCurName = (const char *)g_5bde8c;  // EBP 0x004baad5
                    for (int32_t i = 0; i < g_5bdeb4; i++) { // 0x004baafa
                        ((CEditorPlacedObject **)g_5bdea4)[i] = NULL;  // 0x004bab0d
                        int32_t layerIdx;          // scratch [ESP+0x28], shared with GetNext
                        CEditorPlacedObject *pObj = WorldEditor_GetFirstObjectInLayers(
                                6, &layerIdx);     // ECX=6 CALL 0x004578f0 0x004bab12
                        while (pObj != NULL) {
                            if (strcmp(pObj->szName17c, pCurName) == 0) { // 0x004bab25-4e
                                ((CEditorPlacedObject **)g_5bdea4)[i] = pObj;  // 0x004bab73
                                break;
                            }
                            pObj = WorldEditor_GetNextObjectInLayers(
                                    6, &layerIdx, pObj);                  // 0x004bab5c ([ESP+0x2c] after PUSH EDI)
                        }
                        pCurName += strlen(pCurName) + 1;  // SCASB+1 0x004bab76-8b
                    }
                }
                return 0;                          // XOR EAX,EAX 0x004baba0
            }
        }
    }
    Stratosphere_FatalErrorBox(kStrErrMissionData_566284, path);        // 0x004baa65-6a
    App_Shutdown();                                         // 0x004baa77
    return 1;                                               // 0x004baa7c
}
RE_REPLACE_SIG(0x004ba830, Mission_LoadAIScriptFile, "mission_vm", "81ec1c0100");

// ---- 0x004babb0 support (session 163) ----
// The 0x20-byte parameter block for CFortress_InitFromSpawn: mission_spawn.h (one definition
// with menu.cpp, work log 11.72). +0x1c holds the aiScript POINTER here, +0x14 the spawnType
// word from g_adwSpawnTable_565e98.
#include "mission_spawn.h"
#define CFortress_InitFromSpawn \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, MissionSpawnParams *, \
                                               float, int), 0x0042cf50)
    // menu.cpp:335 same name/conventions; site 0x004bac65-72 pushes (0, float, &sp) and
    // the callee pops 0xc (no ADD ESP at 0x004bac77).

// 0x004babb0: __thiscall(CScriptVM *self in ESI, arg1..arg6 on stack), RET 0x18
// (0x004bac7c). team = byte(arg3); if (unsigned)team >= 4 -> 0xff (MOV CL/CMP/JC +
// OR CL,0xff + byte-store back into the arg slot 0x004babb6-c3, not observable).
// Builds MissionSpawnParams (stack [ESP+8]) as above; playerSlot byte =
// spawnType bit 0x1000000 ? ((CPlayerInfo *)g_GameStats_5bc4a8)->nPlayerNumber
// (MOV ECX,[0x5bc4a8]; MOV DL,[ECX+2] 0x004bac2b-34) : (team byte | 0x10)
// (OR CL,0x10 0x004bac3a-3d; 0xff stays 0xff). pFort = g_FortressFreeList head is
// stored into self->pCurFortress BEFORE the register call (0x004bac4c), then
// SetFortressRegister(self, arg5=dstReg, value=pFort) (PUSH pFort; PUSH reg; CALL
// 0x004b3e70 0x004bac52-56). The setter may rewrite +0xfc, so the if-test RE-READS
// [ESI+0xfc] (0x004bac5b) - do not test pFort directly. Init: CFortress_InitFromSpawn
// (this = the re-read +0xfc, &sp, (float)[0x005bde90] pushed RAW via MOV EAX/PUSH EAX
// 0x004bac65, 0).
void __attribute__((thiscall)) CScriptVM_SpawnFortressFromScript(
        CScriptVM *self, const char *f01Name, uint32_t spawnType, int32_t playerNum,
        void *pSpawnObj, uint32_t dstReg, const char *aiScript) {
    uint8_t team = (uint8_t)playerNum;            // MOV CL,[ESP+0x30] 0x004babb6
    if (team >= 4) team = 0xff;                   // CMP CL,4 JC / OR CL,0xff 0x004babbb-c0

    MissionSpawnParams sp;                        // struct [ESP+8] .. [ESP+0x27]
    sp.name = f01Name;                            // 0x004babcf
    sp.spawnType = spawnType;                     // 0x004babdc
    sp.team = (int32_t)team;                      // AND 0xff 0x004babd3-e0
    sp.aiScript1c = (int32_t)(uintptr_t)aiScript; // 0x004babe4-e8
    if (pSpawnObj != NULL) {                      // TEST/JZ 0x004babf0-f2
        CEditorPlacedObject *o = (CEditorPlacedObject *)pSpawnObj;
        sp.posX = o->posWorldX14;                 // [EAX+0x14] 0x004babf4
        sp.posZ = o->posWorldZ1c;                 // [EAX+0x1c] 0x004babfb
        sp.heading = o->yaw24;                    // [EAX+0x24] 0x004babfe
    } else {                                      // three MOV dword 0x0 0x004bac0b-1b
        sp.posX = 0.0f;
        sp.posZ = 0.0f;
        sp.heading = 0.0f;
    }
    if ((spawnType & 0x1000000u) != 0)            // TEST EDX,0x1000000 0x004bac23
        sp.ownerId = (int8_t)((CPlayerInfo *)(uintptr_t)g_GameStats_5bc4a8)
                        ->nPlayerNumber;          // MOV DL,[ECX+0x2] 0x004bac31
    else
        sp.ownerId = (int8_t)(team | 0x10);       // OR CL,0x10 0x004bac3a

    CFortress *pFort = g_FortressFreeList;        // MOV EAX,[0x00574cc0] 0x004bac41
    self->pCurFortress = pFort;                   // 0x004bac4c
    CScriptVM_SetFortressRegister(self, dstReg, (uint32_t)(uintptr_t)pFort); // 0x004bac56
    if (self->pCurFortress != NULL) {             // RE-READ [ESI+0xfc] 0x004bac5b-63
        CFortress_InitFromSpawn(self->pCurFortress, &sp, g_fField_5bde90, 0); // 0x004bac72
    }
}
RE_REPLACE_SIG(0x004babb0, CScriptVM_SpawnFortressFromScript, "mission_vm", "83ec20568b");

// ---- I41 chunk 3, session 163: the three VM-reference clearers 0x004bac80/0x004bacf0/
// 0x004bad50. Identical shape: __thiscall(self in ECX, pDead on the stack), RET 4 at
// 0x004baced / 0x004bad4b / 0x004badab (callee pops the one arg). Named slots first,
// then the typed register array, with a SIGNED count guard (XOR idx / TEST count / JLE
// skips for count <= 0; loop exit CMP idx,count / JL re-reads [ECX+count] every step -
// plain i < count with int32). The array base is re-read at [ECX+base] each iteration;
// no aliasing, a plain loop is equivalent.
// projectile.h:179 has `#define CScriptVM_ClearProjectileReferences RE_FUNC(ThisArg1Fn,
// 0x004bad50)` for its own call sites (projectile.h is included by this file); that
// macro would swallow the definition below, so drop it in THIS TU only - the other TUs
// keep calling the VA, and RE_REPLACE_SIG keeps the VA pointed at this implementation.
#undef CScriptVM_ClearProjectileReferences

// 0x004bac80: check/clear order +0xf4 pOwnerFortress (loaded first at 0x004bac80, NOT
// +0xcc-array-last-only), +0xfc pCurFortress, +0xf8 pFortressReg2, then scan fortress
// registers pRegsB[0..nRegsB) (+0xcc/+0xd0). Callers: CFortress_Shutdown 0x0042d870
// site 0x0042d966 and CFortress_OnOtherFortressDestroyed (0x00436050) site 0x0043609f (fortress destroy paths).
void __attribute__((thiscall)) CScriptVM_ClearFortressReferences(
        CScriptVM *self, CFortress *pFort) {
    if (self->pOwnerFortress == pFort) self->pOwnerFortress = NULL;  // 0x004bac8c-95
    if (self->pCurFortress == pFort)   self->pCurFortress = NULL;    // 0x004bac9a-a6
    if (self->pFortressReg2 == pFort)  self->pFortressReg2 = NULL;   // 0x004bacac-bb8
    for (int32_t i = 0; i < self->nRegsB; i++) {           // TEST/JLE 0x004bacbe-c8
        if (self->pRegsB[i] == (int32_t)(uintptr_t)pFort)
            self->pRegsB[i] = 0;                          // 0x004bacd6-da
    }
}
RE_REPLACE_SIG(0x004bac80, CScriptVM_ClearFortressReferences, "mission_vm", "8b81f40000");

// 0x004bacf0: same for components: +0x108 pCurComponent, +0x10c unk_10c, then the
// component registers pRegsD[0..nRegsD) (+0xdc/+0xe0). Callers 0x00435ed0/0x0043f730
// (component destroy paths).
void __attribute__((thiscall)) CScriptVM_ClearComponentReferences(
        CScriptVM *self, CFortressComponent *pComp) {
    if (self->pCurComponent == pComp) self->pCurComponent = NULL;    // 0x004bacfc-8bad05
    if (self->unk_10c == (uint32_t)(uintptr_t)pComp)
        self->unk_10c = 0;                                           // 0x004bad0a-17
    for (int32_t i = 0; i < self->nRegsD; i++) {           // TEST/JLE 0x004bad1c-26
        if (self->pRegsD[i] == (int32_t)(uintptr_t)pComp)
            self->pRegsD[i] = 0;                          // 0x004bad34-38
    }
}
RE_REPLACE_SIG(0x004bacf0, CScriptVM_ClearComponentReferences, "mission_vm", "8b81080100");

// 0x004bad50: same for projectiles/effects: +0x110 unk_110, +0x114 unk_114, then the
// projectile registers pRegsE[0..nRegsE) (+0xe4/+0xe8). Callers 0x00435f80, 0x00466590,
// 0x0046e0e0 + 2 more (xref.py). projectile.h:179 (ThisArg1Fn RE_FUNC) calls the VA.
void __attribute__((thiscall)) CScriptVM_ClearProjectileReferences(
        CScriptVM *self, CProjectileOrEffect *pProj) {
    if (self->unk_110 == (uint32_t)(uintptr_t)pProj)
        self->unk_110 = 0;                                           // 0x004bad5c-65
    if (self->unk_114 == (uint32_t)(uintptr_t)pProj)
        self->unk_114 = 0;                                           // 0x004bad6a-77
    for (int32_t i = 0; i < self->nRegsE; i++) {           // TEST/JLE 0x004bad7c-86
        if (self->pRegsE[i] == (int32_t)(uintptr_t)pProj)
            self->pRegsE[i] = 0;                          // 0x004bad94-98
    }
}
RE_REPLACE_SIG(0x004bad50, CScriptVM_ClearProjectileReferences, "mission_vm", "8b81100100");

// ---- I41 chunk 4, session 164: 0x004badb0 support (globals/tables/callees) ----
    // same canonical name as explore.cpp:788; resolution.cpp:126/128 install this
    // together with g_pHudLayout_5b6e10 (28-byte button records here, layout words there)
    // targetId -> button-record index (MOVSX EAX,word [EDI*2+0x566078] 0x004badc2);
    // the 42 words were read from the image THIS session: six 0s, 08 0A 08 0A, two
    // 0s, then 44 46 4A 4E F2 76 7C 80 82 86 8A 8E 92 96 9A 9E A2 A6 AA AE B0 B4
    // B5 B6, then F5 F6 F1 F4 and two 0s (rest of the block zeros).
// Hex-grid placement parameters: runtime-initialized (the .data range
// 0x005bde80..0x005bdef7 is all zero in the image, Ghidra read_memory THIS session;
// g_5bdeb4 in the same band was named in session 163).
                                                                      // = 2.50854146f
                                                                      // = 32.0f
#define Mat4_Multiply RE_FUNC(void (__attribute__((fastcall)) *)(float *dst, const float *a, const float *b), 0x00427560)
    // component.cpp:33/58 same name/conventions: GCC fastcall ECX=dst, EDX=a, b on
    // the stack, RET 4 (callee pops: ESP back to pre-PUSH at 0x004bb186, no ADD ESP);
    // site 0x004bb171-181 (PUSH 0x5b7598, ECX = dst stack slot, EDX = pFort->matrix).
#define CMatrix4x4_ProjectPointToScreen RE_FUNC(void (__attribute__((fastcall)) *)(const void *pMatrix, const void *pPoint, int32_t *pOut, const void *pViewport), 0x004a6cd0)
    // ALREADY REBUILT (explore.cpp:1997, order (matrix, worldVec, OUT, VIEWPORT),
    // RET 8). sky.h:358 declares the same macro for other TUs; this file does not
    // include sky.h. Calling the patched VA keeps the ABI identical. Site
    // 0x004bb1e9-0x004bb1fd (ECX=mat, EDX=point, PUSH out, PUSH 0x005b71a8).
#define CUiTreeNode_BoxSelectTreeNodes RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *pTree, int32_t *pScoreInOut, int32_t targetId, int32_t *pOutXY), 0x004818f0)
    // NOT rebuilt (fnctx THIS session: size 133, RET 0xc = c2 0c 00 at
    // 0x0048195b/0x00481968/0x00481972; only callers are the two 0x004badb0 sites).
    // Name from docs/rebuild_replies_digest.md:1043. Walks the tree's child list
    // [ECX+0xc] (next at +8), calling child vtable+0x1c with a width computed as
    // [[0x005b6e10]+0x4c] - [[sel]+0x10], where [sel] is [0x005b6eb8] when
    // [g_pCameraController_5bde80+0x38] != 0 else [0x005b6eb0]; the loop stops when
    // *pScoreInOut > 1000 (CMP/JG 0x00481945-4b). The return EAX is discarded by
    // the caller (no TEST after CALL 0x004baf33 / 0x004baf78).

// 0x004badb0: __thiscall(CScriptVM *self in ECX, int32_t targetId, int32_t arg2),
// RET 0x8 at 0x004bb228 (size 1147; SUB ESP,0x60 + PUSH EBX/ESI/EDI 0x004badb0-b6).
// Computes the demo/tutorial pointer position into g_DemoCursorTargetX_5eefb4 /
// g_DemoCursorTargetY_5eefb0 (canonical globals.h names; the reply called them
// g_nTutorialCursor*). arg1 (EDI) indexes the int16 table at 0x00566078; its value
// selects a 28-byte UI record in the layout 0x005b1a5c (SHL 3/SUB/LEA *4 =
// btnIdx*7*4, 0x004badcc-dd). The pointer is built BEFORE the bounds test
// CMP EDI,0x29 / JA exit (0x004badd1-d7), so an out-of-range targetId performs the
// same harmless table read as the exe - kept. arg2 is never read; arg1's own STACK
// SLOT is reused as scratch by the tree cases (outCoord, LEA [ESP+0x70] 0x004baf28)
// and by case 41 (oddRow store 0x004bb18d). The original dispatch is the byte table
// 0x004bb280 indexed by targetId feeding the dword jump table 0x004bb22c (both read
// THIS session, 20 entries): walking them gives exactly the case groups below
// (Ghidra caseD_N labels = targetId, matching the table pairing).
// Script-stack values are read as FLOAT through pRegsA(+0xb4); the exe converts
// with CALL __ftol 0x005283d0 (truncate) = the (int32_t)float precedent at
// scriptvm.cpp:939. The FILD/FMUL/FIMUL products of cases 7/40/41 stay 80-bit until
// the truncating FISTP (x87.h x87_ftol spelling (int32_t)(int64_t)(long double),
// round-toward-zero via the SSE cvtt precedent in this build). All 16-bit button
// arithmetic is word-exact (MOV CX / SAR / ADD / SUB 16-bit ops = C int promoted,
// int16_t store).
void __attribute__((thiscall)) CScriptVM_SetTutorialCursorTarget(
        CScriptVM *self, int32_t targetId, int32_t unusedArg2) {
    (void)unusedArg2;
    // 127i-14: pStack (float pRegsA[0]) is loaded INSIDE the cases that use it
    // (caseD_0 0x004baf04, caseD_8 0x004bb002, caseD_26 0x004bb093, caseD_27
    // 0x004bb0b6, caseD_28 0x004bb0f4, caseD_29 0x004bb156; asm THIS session).
    // The button/HUD cases (3-25, 30-37) never read +0xb4. The old top-of-function
    // load ran for every case and faulted on harness-random self where the 1998
    // body did not (repro end:ret/fault, new fault site objdump THIS session:
    // "mov 0xb4(%ecx),%edi" at newcode body+0x35).
    uint8_t *pUi = g_pUiLayoutData_5b1a5c;                               // 0x004badba
    // 127i-14: the exe reads the table at 004badc2 (MOVSX EAX,word [EDI*2+0x00566078])
    // BEFORE the CMP EDI,0x29 / JA 0x004bb222 gate at 0x004badd1/d7 (asm read THIS
    // session, strat_all.asm 240872-240882), so a random targetId genuinely faults the
    // ORIGINAL at that read (158/200 orig-faults). The plain array read let GCC sink
    // the load into the cases behind the gate (no C-abstract-machine effect), so the
    // new side returned where the original faulted. volatile pins the load to the asm
    // position; the table bytes at 0x00566078 are mirrored in the new exe (data.c:11138
    // kTutorialCursorBtnIdx_566078), so in-range ids read identical words on both sides.
    int16_t btnIdx = ((const volatile int16_t *)(uintptr_t)0x00566078)  // 0x004badc2
                     [(uintptr_t)targetId];
    int16_t *pBtn = (int16_t *)(pUi + (int32_t)btnIdx * 28);             // 0x004badcc-dd
    if ((uint32_t)targetId > 0x29) {                                     // 0x004badd1
        return;                                                          // JA 0x004bb222
    }
    switch (targetId) {
    case 0: case 1: case 2: {                  // 0x004baf04 (tree 1) / 0x004baf67 (2)
        const float *pStack = (const float *)(void *)self->pRegsA; // 0x004baf04
        int32_t score = x87_ftol((ld)pStack[0]); // FLD 0x004baf0a, CALL __ftol
                                                 // 0x004baf0c (wrap, 127i-14)
        int32_t outCoord = targetId;           // the exe passes the ADDRESS of arg1's
            // stack slot, which still holds targetId (LEA EDX,[ESP+0x70] 0x004baf28)
        if (*(const uint32_t *)((const uint8_t *)g_pCameraController_5bde80 + 0x38) == 0)
            CUiTreeNode_BoxSelectTreeNodes(g_pUIWindowRoot1, &score, targetId, &outCoord);
        else
            CUiTreeNode_BoxSelectTreeNodes(g_uiBuildTree2, &score, targetId, &outCoord);
        if (score > 1000) {                    // CMP [score],0x3e8/JLE 0x004baf40/85
            g_DemoCursorTargetX_5eefb4 = (int16_t)outCoord;               // [ESP+0x70]
            g_DemoCursorTargetY_5eefb0 = (int16_t)((uint32_t)outCoord >> 16); // +0x72
        }
        break;
    }
    case 3: case 4: case 11: case 12:          // block 0x004badec + LAB_0x004bae57
    case 14: case 15: case 16: case 17: case 18: case 19: case 20: case 21:
    case 22: case 23: case 24: case 25: case 26: case 27: case 28: case 29:
    case 35:
        g_DemoCursorTargetX_5eefb4 = (int16_t)((pBtn[4] >> 1) + pBtn[0]);
        g_DemoCursorTargetY_5eefb0 = (int16_t)((pBtn[5] >> 1) + pBtn[1]);
        break;
    case 5:                                    // 0x004bae79
        g_DemoCursorTargetX_5eefb4 = (int16_t)((pBtn[4] >> 1) + pBtn[0]);
        g_DemoCursorTargetY_5eefb0 = (int16_t)(pBtn[1] + (pBtn[5] >> 1) + pBtn[5]);
        break;
    case 6:                                    // 0x004baeac
        g_DemoCursorTargetX_5eefb4 = (int16_t)((pBtn[4] >> 1) + pBtn[0]);
        g_DemoCursorTargetY_5eefb0 = (int16_t)(pBtn[1] - (pBtn[5] >> 1));
        break;
    case 7: {                                  // 0x004bafab (HUD slider)
        uint8_t *pHud = g_pHudLayout_5b6e10;
        g_DemoCursorTargetX_5eefb4 = *(const int16_t *)(pHud + 0xf0);     // 0x004bafb0
        int32_t hi = *(const int16_t *)(pHud + 0xea);                     // 0x004bafbe
        int32_t lo = *(const int16_t *)(pHud + 0xe8);                     // 0x004bafc5
        int32_t diff = hi - lo;                                          // 0x004bafce
        int32_t mid = (diff >> 1) + hi;                                  // 0x004bafd4-6
        // FILD mid; FLD stack0; FIMUL diff; FSUBP; CALL 0x005283d0; store AX.
        const float *pStack = (const float *)(void *)self->pRegsA; // in-body load
        g_DemoCursorTargetY_5eefb0 = (int16_t)(int32_t)(int64_t)(
                (long double)mid - (long double)pStack[0] * (long double)diff);
        break;
    }
    case 8: {                                  // 0x004bb002 (quick-slot row)
        const float *pStack = (const float *)(void *)self->pRegsA; // 0x004bb002
        int32_t slotIdx = x87_ftol((ld)pStack[0]) + 0x13;                      // 0x004bb00f
        int16_t *pSlot = (int16_t *)(pUi + slotIdx * 28);                 // 0x004bb014-1e
        g_DemoCursorTargetX_5eefb4 = (int16_t)((pSlot[4] >> 1) + pSlot[0]);
        int8_t halfTop = (int8_t)g_pHudLayout_5b6e10[0xe0]; // MOV CL; SAR CL,1 0x004bb034
        g_DemoCursorTargetY_5eefb0 = (int16_t)((halfTop >> 1) + pSlot[1]);
        break;
    }
    case 9:                                    // 0x004bae24
        g_DemoCursorTargetX_5eefb4 = (int16_t)(pBtn[4] + pBtn[0] - 2);
        g_DemoCursorTargetY_5eefb0 = (int16_t)(pBtn[1] + 2);
        break;
    case 10: case 33: case 34: case 36:        // 0x004badf8
        g_DemoCursorTargetX_5eefb4 = (int16_t)((pBtn[4] >> 1) + pBtn[0]);
        g_DemoCursorTargetY_5eefb0 = (int16_t)(pBtn[5] + pBtn[1] - 2);
        break;
    case 13:                                   // 0x004baeda
        g_DemoCursorTargetX_5eefb4 = (int16_t)((pBtn[4] >> 2) + pBtn[0]);
        g_DemoCursorTargetY_5eefb0 = (int16_t)(pBtn[5] + pBtn[1]);
        break;
    case 30: case 31: case 32:                 // 0x004bae4d + LAB_0x004bae57
        g_DemoCursorTargetX_5eefb4 = (int16_t)(pBtn[4] + pBtn[0] - 2);
        g_DemoCursorTargetY_5eefb0 = (int16_t)((pBtn[5] >> 1) + pBtn[1]);
        break;
    case 37:                                   // 0x004bb054
        g_DemoCursorTargetX_5eefb4 = (int16_t)g_CursorX_5b7874;
        g_DemoCursorTargetY_5eefb0 = (int16_t)g_CursorY_5b7878;
        break;
    case 38: {                                 // 0x004bb077; pRegsA loaded in-body
        const float *pStack = (const float *)(void *)self->pRegsA; // 2nd 0x004bb093
        g_DemoCursorTargetX_5eefb4 = (int16_t)(g_CursorX_5b7874 + x87_ftol((ld)pStack[0]));
        g_DemoCursorTargetY_5eefb0 = (int16_t)(g_CursorY_5b7878 + x87_ftol((ld)pStack[1]));
    }
        break;
    case 39: {                                 // 0x004bb0b6 (ADD word [global],AX)
        const float *pStack = (const float *)(void *)self->pRegsA; // 0x004bb0b6
                                                            // reload 0x004bb0ca
        g_DemoCursorTargetX_5eefb4 =
            (int16_t)(g_DemoCursorTargetX_5eefb4 + x87_ftol((ld)pStack[0]));
        g_DemoCursorTargetY_5eefb0 =
            (int16_t)(g_DemoCursorTargetY_5eefb0 + x87_ftol((ld)pStack[1]));
    }
        break;
    case 40: {                                 // 0x004bb0e8 (viewport fraction)
        int32_t left = g_ClipLeft_5b6d50;
        int32_t width = g_ClipRight_5b6d58 - left;                   // 0x004bb0fa
        int32_t top = g_ClipTop_5b6d54;
        int32_t height = g_ClipBottom_5b6d5c - top;                  // 0x004bb125
        const float *pStack = (const float *)(void *)self->pRegsA; // 0x004bb0f4,
                                                        // reload 0x004bb11f
        // FILD m32; FMUL [EAX]; CALL 0x005283d0; ADD EAX,left/top: 80-bit product,
        // truncated toward zero, then int32 add, int16 store.
        g_DemoCursorTargetX_5eefb4 = (int16_t)((int32_t)(int64_t)(
                (long double)width * (long double)pStack[0]) + left);
        g_DemoCursorTargetY_5eefb0 = (int16_t)((int32_t)(int64_t)(
                (long double)height * (long double)pStack[1]) + top);
        break;
    }
    case 41: {                                 // 0x004bb148 (fortress hex cell)
        CFortress *pFort = self->pCurFortress;  // +0xfc; TEST/JZ 0x004bb150 -> exit
        if (pFort != NULL) {
            const float *pStack = (const float *)(void *)self->pRegsA; // 0x004bb156
            int32_t hexX = x87_ftol((ld)pStack[0]); // FLD [ESI] 0x004bb15c,
                                                    // CALL 0x004bb15e (wrap);
                                                    // slot [ESP+0xc] 0x004bb166
            int32_t hexY = x87_ftol((ld)pStack[1]); // FLD [ESI+4] 0x004bb163,
                                                    // CALL 0x004bb16a; slot
                                                    // [ESP+0x10] 0x004bb16f
            float matCombined[16];              // ECX slot [ESP+0x2c] 0x004bb179
            Mat4_Multiply(matCombined, pFort->matrix,
                          (const float *)g_ViewProjMatrix);              // 0x004bb181
            // oddRow = hexY & 1 (AND ESI,1 0x004bb186). hexY is stored at 0x004bb17d
            // (PUSH 0x5b7598 still in flight -> frame slot SP0+0x10) and read back by
            // FILD [ESP+0x14] at 0x004bb1ba (PUSH 0x5b71a8 in flight) - same slot.
            // The three FSTP at 0x004bb1f1/f5/f9 store the x87 stack
            // {A+B-C, 0.0, D-G} into the point array (SP0+0x14/18/1c) with
            // A=oddRow*g_fHexHalfWidth_5bdeb0 (0x004bb1a6), B=hexX*g_fHexStepX_53d0f0
            // (0x004bb1b4), C=g_fHexHalfWidth_5bdeb0 * 32.0f (0x004bb1c0),
            // G=hexY*g_fHexRowStepZ_5bdee8 (0x004bb1d0),
            // D=g_fHexGridExtentZ_5bde88 * 32.0f (0x004bb1c8); every product/sum is
            // 80-bit, rounded once per FSTP. FSUBP ST3,ST0 (0x004bb1e6) is
            // ST(3)=ST(3)-ST(0): ST(3)=D, ST(0)=G at that point (FXCH ST3 d9cb
            // 0x004bb1e0, FADDP d9cc->dec1, FXCH d9c9 0x004bb1e4), so slot 2 is D-G
            // (FPU stack walked push-by-push this session; an earlier "G-D" note
            // here was wrong - A941j fixes it). pOut=LEA EAX [ESP+0x20] (SP0+0x20,
            // PUSH EAX 0x004bb1e8) is the int screenOut, read back at 0x004bb202-0f.
            int32_t oddRow = hexY & 1;
            float localPt[3];                   // LEA EAX [ESP+0x20] = pOut, point
                                                // base [ESP+0x14] 0x004bb189/0x004bb1e9
            localPt[0] = (float)(
                    (long double)oddRow * (long double)g_fHexHalfWidth_5bdeb0
                  + (long double)hexX * (long double)g_fHexStepX_53d0f0
                  - (long double)g_fHexHalfWidth_5bdeb0 * (long double)g_fThirtyTwo_53d11c);
            localPt[1] = g_fZero_53d104;        // FLD [0x0053d104] 0x004bb1da
            localPt[2] = (float)(
                    (long double)g_fHexGridExtentZ_5bde88 * (long double)g_fThirtyTwo_53d11c
                  - (long double)hexY * (long double)g_fHexRowStepZ_5bdee8);  // D-G, 0x004bb1e6
            int32_t screenOut[3];               // PUSH EAX [ESP+0x20] 0x004bb1e8
            CMatrix4x4_ProjectPointToScreen(matCombined, localPt, screenOut,
                                            g_ViewportParams);           // 0x004bb1fd
            if (screenOut[2] > 0) {             // 0x004bb202 TEST/JLE -> exit
                g_DemoCursorTargetX_5eefb4 = (int16_t)screenOut[0];
                g_DemoCursorTargetY_5eefb0 = (int16_t)screenOut[1];
            }
        }
        break;
    }
    default: break;                             // unreachable: bounds test above
    }
}
RE_REPLACE_SIG(0x004badb0, CScriptVM_SetTutorialCursorTarget, "mission_vm", "83ec605356");

// ==== I41 chunk 5 (session 165): M055 0x004bb2b0 AI_ComputeWaypointPathDistance ====
// ---- new canonical names (every access re-read in decomp/strat_all.asm THIS session) ----
    // MOV EAX,[0x0058a018] 0x004bb2da; NULL gate TEST 0x004bb2ee / JZ 0x004bb2fb;
    // byte next-hop table: *(byte *)(nWp*wpB + base + wpA) != wpA tests at
    // 0x004bbd7f-ish (Ghidra: g_NavNextHop_58a018 reads in the final block).
    // MOV ECX,[0x0058a028] 0x004bb54a; array of nWp world-object pointers
    // (x=+0x14, z=+0x1c; same object shape as camera.cpp's obstacle elements).
    // FLD dword [EDX + ECX*4] with base from [0x0058a0cc] (0x004bbe24-26 in the
    // neither-visible pair case, same idiom in the other three branches): float
    // [nWp*wpB + wpA] precomputed waypoint-to-waypoint path lengths.
    // MOV EBP,[0x005b7540] 0x004bb301, re-read after EVERY raycast call
    // (0x004bb50b no-hit, 0x004bb52e hit); same dynamic-array header as the
    // rebuilt camera.cpp:898-973 (digest:717): {data +0, count +4, stride +8},
    // element = *(data + i*stride) = world-object*; object+0x28 = collision mesh
    // (vtable[6]=+0x18 raycast, ECX=mesh, RET 0xc - CALL 0x004bb504, ECX loaded
    // 0x004bb372 and never overwritten before it), inverse world matrix float[16]
    // column-major at +0xb0 (x-coeffs b0/b4/b8, y c0/c4/c8, z d0/d4/d8,
    // translation e0/e4/e8), forward matrix +0x70..0x98 + translation +0xa0..0xa8.
// I92 chunk 2: 0x00494080 is REBUILT (world.cpp Matrix4x4_TransformPoint_Duplicate,
// RE_REPLACE_SIG) - this prototype takes over the RE_FUNC macro that was here, the
// calls below bind directly.
void __attribute__((stdcall)) Matrix4x4_TransformPoint_Duplicate(const float *pSrc, const float *pMat, float *pDst);
    // CALL 0x004bb529: PUSH dst/matrix/src, NO ADD ESP at 0x004bb52e -> RET 0xc
    // (callee pops). Ghidra body THIS session: dst[k] = src[0]*mat[k] +
    // src[1]*mat[4+k] + src[2]*mat[8+k] + mat[12+k]. Result stored in the exe to
    // the fStack_114 slots and NEVER read again -> dead store (faithful call kept).

// 0x004bb2b0 (fnctx THIS session: size 3010, RET 0x18 = c2 18 00 at 0x004bbe4e /
// 0x004bbe5f, frame popped by ADD ESP,0x158 0x004bbe48/59). thiscall-style: callers
// pass ECX = self (0x004b9bf5 and the session-161 "tail-call with ECX=self intact"
// note) but the body NEVER reads ECX - the prologue is SUB ESP,0x158 + FLD of the
// six float args from [ESP+0x15c..0x170] (0x004bb2b0-bd) and ECX is reloaded as a
// memset counter at 0x004bb307. Returns float in ST(0): both return paths re-FLD a
// float stack slot (directDist [ESP+0x34] 0x004bbe51, best total [ESP+0x10]
// 0x004bbe40), so every value is 32-bit rounded. Semantics: flat dx/dz distance
// when the p1->p2 segment hits no obstacle mesh; otherwise the 9 nearest waypoints
// (2D dz^2+dx^2) to each endpoint, endpoint->waypoint segment visibility against
// the same obstacle list with waypoint Y = g_DefaultWeatherCamY_589a84, then the
// dist-matrix/next-hop combination through 4 branch shapes (all association orders
// below read from the Ghidra FADDP schedule; the neither-visible one confirmed in
// asm: FLD dist; FADD [ESP+0x90]; FADD [ESP+0xd8] at 0x004bbe26-29).
// Reply corrections: (1) __stdcall -> thiscall(self); (2) block 1 hit transform is
// a CALL 0x00494080 (reply inlined it) and its result is DEAD; (3) reply's uniform
// (x,y,z,t) association is wrong per-block.
// M143i (review 1126 #25) corrects (3) again: Ghidra printed EVERY 3-term chain in
// reverse operand order, so the schedules listed below are re-taken THIS session from
// `python tools/scripts/x87expr.py 0x004bb2b0` (each store site quoted at its code).
// The product SET per component (m[c],m[c+4],m[c+8] and m[c+12] over the point's
// x,y,z) is unchanged; only the FADDP summation order differs, per block AND per
// component. The two inline forward transforms of a hit (0x004bb94a/972/99a in side A,
// 0x004bbbe2/c0a/c32 in side B) are listed there as well; block 1's hit transform is the
// CALL 0x00494080, whose own body is not part of this row.
static inline uint8_t *ObstacleArray_Slot(uint8_t *pList, int32_t idx) {
    // exe inlined idiom 0x004bb351-70 / 0x004bbe62-6b: header NULL -> slot 0;
    // idx < 0 -> data + stride*(count-1) (dead: callers use idx >= 0);
    // idx >= CURRENT count -> slot 0, the caller's load from address 0 then
    // crashes exactly like the exe (MOV ESI,[EAX] EAX=0 at 0x004bb370).
    if (pList == NULL)
        return NULL;                                            // 0x004bb357 XOR EAX
    if (idx < 0)
        return *(uint8_t **)pList
             + (uintptr_t)*(int32_t *)(pList + 8) * (uint32_t)(*(int32_t *)(pList + 4) - 1);
    if (idx >= *(int32_t *)(pList + 4))
        return NULL;                                            // 0x004bbe62-6b
    return *(uint8_t **)pList
         + (uintptr_t)*(int32_t *)(pList + 8) * (uint32_t)idx;  // 0x004bb367-6d
}

typedef int32_t (__attribute__((thiscall)) *WaypointObstacleRaycastFn)(
        void *self, const float *start, const float *end, float *outHit);
    // vtable[6] CALL 0x004bb504 with ECX=mesh, RET 0xc: same ABI as camera.cpp:915
    // (ObstacleRaycastFn there, verified against 0x004b0744-63).

float __attribute__((thiscall)) AI_ComputeWaypointPathDistance(
        CScriptVM *self, float x1, float y1, float z1, float x2, float y2, float z2) {
    (void)self;                                    // ECX never read (see above)
    // 0x004bb2b6-2f5: FLD z1/x1, FSUB x2, FXCH, FSUB z2 (80-bit ddx, ddz), FST
    // ddx to float [ESP+0x4] (0x004bb2d6), FLD ST1/FXCH, FMUL dword [ESP+0x8]
    // (0x004bb2e4, = the same slot after PUSH EBX: 80-bit ddx * float(ddx)),
    // FXCH, FMUL ST2 (0x004bb2ea: ddz purely 80-bit), FADDP, FSQRT,
    // FSTP float [ESP+0x34]; the saved float is what every "return directDist"
    // re-FLDs (0x004bbe51).
    long double ddx = (long double)x1 - (long double)x2;
    long double ddz = (long double)z1 - (long double)z2;
    volatile float ddx32 = (float)ddx;            // FST [ESP+0x4] 0x004bb2d6
    volatile float directDist = (float)x87_fsqrt(ddz * ddz + ddx * (long double)ddx32);

    if (g_NavNextHop_58a018 == NULL)    // 0x004bb2da/2ee/2fb
        return directDist;                         // 0x004bbe51 FLD [ESP+0x34]

    uint8_t *pList = (uint8_t *)g_pObstacleList_5b7540;       // 0x004bb301
    int32_t startIdx[9], endIdx[9];                // STOSD -1 x9: [ESP+0xfc] and
    // M143i (review 1126 #25, K1_UNINIT_LOCAL): the exe STOSD-initializes ONLY the two
    // index arrays ([ESP+0xfc]/[ESP+0xb4] = -1 at 0x004bb307-27); the distance arrays
    // ([ESP+0xd8] start side, [ESP+0x90] end side) keep caller-frame garbage, and the
    // SQRT pass still roots all nine slots of both unconditionally (004bb6f2
    // slot[E-0x90] = sqrt(slot[E-0x90]) and 004bb702 slot[E-0xd8] = sqrt(slot[E-0xd8])
    // from x87expr THIS session). Every READ of a distance is gated by its index != -1:
    // both scans stop at the first -1 (0x004bb5d1/0x004bb635 CMP [sentinel],ESI / JZ), the
    // shift loops (0x004bb600/0x004bb666) move index and distance together so the filled
    // prefix stays compact, and the final combination (0x004bbd11/0x004bbd5a/0x004bbdee/
    // 0x004bbe37) reads them only for index != -1. A seeded constant therefore cannot
    // reach anything the exe compares or returns; the repo rule (no uninitialized locals,
    // build.ps1 -Wmaybe-uninitialized) needs the seed, so kDistSlotSeed = 0.0f and the
    // unconditional sqrt stays well-defined (+0.0 instead of the exe's sqrt(garbage)).
    const float kDistSlotSeed = 0.0f;
    float startDist[9], endDist[9];                // [ESP+0xd8] / [ESP+0x90]
    int32_t startVis[9], endVis[9];
    for (int32_t k = 0; k < 9; k++) {              // 0x004bb307-27 (index arrays only)
        startIdx[k] = -1;
        endIdx[k] = -1;
        startDist[k] = kDistSlotSeed;              // seeded, not exe garbage
        endDist[k] = kDistSlotSeed;
    }
    int32_t nWp = g_NavCount_58be1c;         // [ESP+0x18] 0x004bb329/336
    float defaultY = g_DefaultWeatherCamY_589a84;  // [ESP+0x24] 0x004bb32e/33a
    int32_t nObs = (pList != NULL) ? *(int32_t *)(pList + 4) : 0;  // 0x004bb33e-45

    // first raycast loop 0x004bb347-536 (bound EDX? no: EBX=nObs fixed; the
    // header is re-read every iteration but the count bound is NOT).
    int32_t i = 0;                                 // EDI 0x004bb347
    if (nObs > 0) {                                // TEST/JLE 0x004bb349-4b
        for (; i < nObs; i++) {
            uint8_t *volatile slot = ObstacleArray_Slot(pList, i);
            uint8_t *pObj = *(uint8_t **)(uintptr_t)slot;   // 0x004bb370
            void *mesh = *(void **)(pObj + 0x28);           // 0x004bb372-77
            if (mesh != NULL) {
                const float *m = (const float *)(pObj + 0xb0);
                float ls[3], le[3], hit[3];        // [ESP+0x44]/+0x50?/dead-frame
                // M143i (review 1126 #25): FADDP schedule per component c is
                // ((m[c]*p + m[c+4]*q) + m[c+8]*r) + m[c+12], quoted from x87expr:
                //   004bb3ec slot[E-0x130] = (((slot[E+0x4]*[ESI+0xb0])
                //                            + ([ESI+0xc0]*slot[E+0x8]) + ([ESI+0xd0]*slot[E+0xc]))
                //                            + [ESI+0xe0]);   (x1,y1,z1 -> m[0],m[4],m[8],m[12])
                //   004bb429 (E-0x12c: m[1],m[5],m[9],m[13]), 004bb465 (E-0x128: m[2],m[6],m[10],m[14])
                //   004bb4a2/004bb4fa/004bb4fe: same shape with (x2,y2,z2) into E-0x124/120/11c.
                // (Ghidra printed the chain as z+y+x+t; that ordering is what this row fixes.)
                ls[0] = (float)((((long double)m[0] * (long double)x1
                                + (long double)m[4] * (long double)y1)
                                + (long double)m[8] * (long double)z1)
                                + (long double)m[12]);
                ls[1] = (float)((((long double)m[1] * (long double)x1
                                + (long double)m[5] * (long double)y1)
                                + (long double)m[9] * (long double)z1)
                                + (long double)m[13]);
                ls[2] = (float)((((long double)m[2] * (long double)x1
                                + (long double)m[6] * (long double)y1)
                                + (long double)m[10] * (long double)z1)
                                + (long double)m[14]);
                le[0] = (float)((((long double)m[0] * (long double)x2
                                + (long double)m[4] * (long double)y2)
                                + (long double)m[8] * (long double)z2)
                                + (long double)m[12]);
                le[1] = (float)((((long double)m[1] * (long double)x2
                                + (long double)m[5] * (long double)y2)
                                + (long double)m[9] * (long double)z2)
                                + (long double)m[13]);
                le[2] = (float)((((long double)m[2] * (long double)x2
                                + (long double)m[6] * (long double)y2)
                                + (long double)m[10] * (long double)z2)
                                + (long double)m[14]);
                WaypointObstacleRaycastFn raycast =
                        (WaypointObstacleRaycastFn)(*(uintptr_t **)mesh)[6];
                        // 0x004bb502-04: MOV EAX,[mesh]; CALL [EAX+0x18] =
                        // vtable slot 6, NOT dword at mesh+0x18
                if (raycast(mesh, ls, le, hit) != 0) {
                    // 0x004bb51b-29: CALL 0x00494080(hit, pObj+0x70, dst); dst
                    // slots never read again -> dead, kept faithfully.
                    float dead[3];
                    Matrix4x4_TransformPoint_Duplicate(hit, (const float *)(pObj + 0x70), dead);
                    (void)dead;
                    pList = (uint8_t *)g_pObstacleList_5b7540;          // 0x004bb52e
                    break;
                }
                pList = (uint8_t *)g_pObstacleList_5b7540;              // 0x004bb50b
            }
        }
    }
    if (i == nObs)                                  // 0x004bb534-36 CMP/JZ
        return directDist;                          // (nObs<0: 0!=nObs -> proceed)

    // nearest-9 waypoint collection per endpoint 0x004bb53c-6b0 (Ghidra matches
    // the reply exactly: slot scan stops at first empty or first dist > new,
    // shift-up k=8..slot+1, overwrite slot 8 when slot==8, skip when slot==9).
    if (nWp > 0) {                                  // TEST/JLE 0x004bb542-44
        for (int32_t w = 0; w < nWp; w++) {
            uint8_t *pWp = *(uint8_t **)((uint8_t *)g_NavWaypointObjs_58a028
                                         + (uintptr_t)w * 4);
            float wpX = *(float *)(pWp + 0x14);     // 0x004bb55c
            float wpZ = *(float *)(pWp + 0x1c);     // 0x004bb560
            long double dSx = (long double)wpX - (long double)x1;
            long double dSz = (long double)wpZ - (long double)z1;
            long double dEx = (long double)wpX - (long double)x2;
            long double dEz = (long double)wpZ - (long double)z2;
            // Each delta is squared as (80-bit delta) * float(delta): the four
            // deltas are FST-spilled to [ESP+0x14/0x2c/0x30/0x1c] at
            // 0x004bb595-5a7, then FMUL'd against those slots at 0x004bb5ad-5c1.
            // M143i (review 1126 #25): the two scans test the flags DIFFERENTLY, and the
            // difference is NaN polarity (asm read THIS session, decomp/strat_all.asm
            // 241435-241516):
            //  start side 0x004bb5d1..e6: CMP [sentinel EDX*4+0xfc],ESI / JZ insert;
            //    004bb5da FCOM dword [ESP+EDX*4+0xd8] with ST0 = dS (the sum is NOT spilled),
            //    FNSTSW AX / TEST AH,0x1 (C0) / JNZ 0x004bb5f2 insert -> advance while
            //    C0 clear = dS >= dist, exit on NaN -> C's `dist <= dS` is exact, kept;
            //  end side   0x004bb635..4e: CMP [sentinel EDX*4+0xb4],ESI / JZ insert;
            //    004bb63e FLD dword [ESP+EDX*4+0x90] (the stored endDist float),
            //    004bb645 FCOMP dword [ESP+0x1c] (the dE32 spill at 004bb5cd FSTP [ESP+0x1c]),
            //    FNSTSW AX / TEST AH,0x41 (C3|C0) / JZ 0x004bb658 insert -> the scan STOPS
            //    only on the ordered endDist > dE32; equal AND unordered both advance, so a
            //    NaN dE32 walks the scan past the filled slots (to 9 -> no insert) where
            //    `endDist <= dE32` would stop at slot 0 and overwrite it. Test = !(a > b).
            volatile float fSx = (float)dSx, fSz = (float)dSz;
            volatile float fEx = (float)dEx, fEz = (float)dEz;
            long double dS = dSz * (long double)fSz + dSx * (long double)fSx;
            volatile float dE32 = (float)(dEz * (long double)fEz + dEx * (long double)fEx);
            int32_t slot2;
            slot2 = 0;
            while (slot2 < 9 && startIdx[slot2] != -1
                   && (long double)startDist[slot2] <= dS)     // 0x004bb5d1 FCOM
                slot2++;
            if (slot2 < 9) {                        // 8 < slot -> skip insert
                for (int32_t k = 8; k > slot2; k--) {
                    startIdx[k] = startIdx[k - 1];
                    startDist[k] = startDist[k - 1];
                }
                startDist[slot2] = (float)dS;
                startIdx[slot2] = w;
            }
            slot2 = 0;
            // M143i (K3): !(a > b), NOT (a <= b): 0x004bb645 FCOMP + 0x004bb64b TEST AH,0x41
            // + 0x004bb64e JZ 0x004bb658 stop, so equal AND unordered advance the scan
            // (a NaN dE32 runs to slot 9 and the insert is skipped at 0x004bb656);
            // C's `endDist[slot2] <= dE32` would stop at slot 0 and overwrite it.
            while (slot2 < 9 && endIdx[slot2] != -1
                   && !(endDist[slot2] > dE32))
                slot2++;
            if (slot2 < 9) {
                for (int32_t k = 8; k > slot2; k--) {
                    endIdx[k] = endIdx[k - 1];
                    endDist[k] = endDist[k - 1];
                }
                endDist[slot2] = dE32;                         // FSTP of the spilled float
                endIdx[slot2] = w;
            }
        }
    }

    int32_t bAnyStartVis = 0, bHasStart = 0, bHasEnd = 0, bAnyEndVis = 0; // iStack_118,
                                                      // bVar8/9/10: 0 at 0x004bb6b5-ish
    // k = 0..8: SQRT both distance arrays (stored floats in, float out), clear
    // visibilities, then the visibility raycasts (waypoint endpoint Y = defaultY).
    for (int32_t k = 0; k < 9; k++) {
        startDist[k] = (float)x87_fsqrt((long double)startDist[k]);  // FSQRT 0x004bb6e0-ish
        endDist[k] = (float)x87_fsqrt((long double)endDist[k]);
        startVis[k] = 0;
        endVis[k] = 0;
        if (startIdx[k] != -1) {
            bHasStart = 1;
            uint8_t *pWp = *(uint8_t **)((uint8_t *)g_NavWaypointObjs_58a028
                                         + (uintptr_t)startIdx[k] * 4);
            float wpX = *(float *)(pWp + 0x14);
            float wpZ = *(float *)(pWp + 0x1c);
            int32_t n2 = (pList != NULL) ? *(int32_t *)(pList + 4) : 0; // piVar16 reload
            int32_t j = 0;
            for (; j < n2; j++) {
                uint8_t *volatile slot = ObstacleArray_Slot(pList, j);
                uint8_t *pObj = *(uint8_t **)(uintptr_t)slot;   // LAB_004bb76b
                void *mesh = *(void **)(pObj + 0x28);
                if (mesh != NULL) {
                    const float *m = (const float *)(pObj + 0xb0);
                    float ls[3], le[3], hit[3];
                    // side A (M143i order, x87expr THIS session; frame slots verified at
                    // 0x004bb722-2c: E-0x148 = wpX (+0x14), E-0x140 = wpZ (+0x1c), and
                    // E-0x144 = defaultY ([ESP+0x24]): start triple (z,y,x,t), waypoint
                    // comp0 (y,z,x,t), comp1/2 (x,y,z,t):
                    //   004bb7e9 slot[E-0xe4] = ((([ESI+0xd0]*slot[E+0xc] + [ESI+0xc0]*slot[E+0x8])
                    //                            + (slot[E+0x4]*[ESI+0xb0])) + [ESI+0xe0])
                    //   004bb829 (E-0xe0: m[9],m[5],m[1]), 004bb864 (E-0xdc: m[10],m[6],m[2])
                    //   004bb89d slot[E-0xf0] = ((([ESI+0xc0]*slot[E-0x144] + [ESI+0xd0]*slot[E-0x140])
                    //                            + (slot[E-0x148]*[ESI+0xb0])) + [ESI+0xe0])
                    //   004bb8eb (E-0xec: m[1],m[5],m[9]), 004bb8f2 (E-0xe8: m[2],m[6],m[10])
                    ls[0] = (float)((((long double)m[8] * (long double)z1
                                    + (long double)m[4] * (long double)y1)
                                    + (long double)m[0] * (long double)x1)
                                    + (long double)m[12]);
                    ls[1] = (float)((((long double)m[9] * (long double)z1
                                    + (long double)m[5] * (long double)y1)
                                    + (long double)m[1] * (long double)x1)
                                    + (long double)m[13]);
                    ls[2] = (float)((((long double)m[10] * (long double)z1
                                    + (long double)m[6] * (long double)y1)
                                    + (long double)m[2] * (long double)x1)
                                    + (long double)m[14]);
                    le[0] = (float)((((long double)m[4] * (long double)defaultY
                                    + (long double)m[8] * (long double)wpZ)
                                    + (long double)m[0] * (long double)wpX)
                                    + (long double)m[12]);
                    le[1] = (float)((((long double)m[1] * (long double)wpX
                                    + (long double)m[5] * (long double)defaultY)
                                    + (long double)m[9] * (long double)wpZ)
                                    + (long double)m[13]);
                    le[2] = (float)((((long double)m[2] * (long double)wpX
                                    + (long double)m[6] * (long double)defaultY)
                                    + (long double)m[10] * (long double)wpZ)
                                    + (long double)m[14]);
                    WaypointObstacleRaycastFn raycast =
                            (WaypointObstacleRaycastFn)(*(uintptr_t **)mesh)[6];
                            // 0x004bb8f9/97 and 0x004bbb95/97: MOV EAX,[mesh];
                            // CALL [EAX+0x18] = vtable slot 6, NOT dword at mesh+0x18
                    if (raycast(mesh, ls, le, hit) != 0) {
                        // inline forward transform in the exe here (NOT a call to
                        // 0x00494080); M143i order (x87expr): hit (x,y,z,t) for all three:
                        //   004bb94a slot[E-0x114] = (((slot[E-0x124]*[ESI+0x70] + [ESI+0x80]*slot[E-0x120])
                        //                            + ([EAX+0x20]*slot[E-0x11c])) + [EAX+0x30])
                        //   004bb972 (E-0x110: fw[1],fw[5],fw[9],fw[13]),
                        //   004bb99a (E-0x10c: fw[2],fw[6],fw[10],fw[14])   (ESI = pObj,
                        //   EAX = pObj + 0x70); result dead again.
                        float dead[3];
                        const float *fw = (const float *)(pObj + 0x70);
                        dead[0] = (float)((((long double)fw[0] * (long double)hit[0]
                                          + (long double)fw[4] * (long double)hit[1])
                                          + (long double)fw[8] * (long double)hit[2])
                                          + (long double)fw[12]);
                        dead[1] = (float)((((long double)fw[1] * (long double)hit[0]
                                          + (long double)fw[5] * (long double)hit[1])
                                          + (long double)fw[9] * (long double)hit[2])
                                          + (long double)fw[13]);
                        dead[2] = (float)((((long double)fw[2] * (long double)hit[0]
                                          + (long double)fw[6] * (long double)hit[1])
                                          + (long double)fw[10] * (long double)hit[2])
                                          + (long double)fw[14]);
                        (void)dead;
                        pList = (uint8_t *)g_pObstacleList_5b7540;
                        break;
                    }
                    pList = (uint8_t *)g_pObstacleList_5b7540;
                }
            }
            if (j == n2) {
                startVis[k] = 1;                   // 0x004bbba? aiStack_24
                bAnyStartVis = 1;                  // iStack_118 = 1
            }
        }
        if (endIdx[k] != -1) {
            bHasEnd = 1;
            uint8_t *pWp = *(uint8_t **)((uint8_t *)g_NavWaypointObjs_58a028
                                         + (uintptr_t)endIdx[k] * 4);
            float wpX = *(float *)(pWp + 0x14);
            float wpZ = *(float *)(pWp + 0x1c);
            int32_t n2 = (pList != NULL) ? *(int32_t *)(pList + 4) : 0;
            int32_t j = 0;
            for (; j < n2; j++) {
                uint8_t *volatile slot = ObstacleArray_Slot(pList, j);
                uint8_t *pObj = *(uint8_t **)(uintptr_t)slot;   // LAB_004bba1e
                void *mesh = *(void **)(pObj + 0x28);
                if (mesh != NULL) {
                    const float *m = (const float *)(pObj + 0xb0);
                    float ls[3], le[3], hit[3];
                    // side B (M143i order, x87expr THIS session): start comp0 (x,z,y,t),
                    // comp1/2 (z,x,y,t); waypoint comp0 (x,y,z,t), comp1/2 (y,x,z,t):
                    //   004bba97 slot[E-0xfc] = (((slot[E+0x10]*[ESI+0xb0] + [ESI+0xd0]*slot[E+0x18])
                    //                            + ([ESI+0xc0]*slot[E+0x14])) + [ESI+0xe0])
                    //   004bbad4 (E-0xf8: m[9],m[1],m[5]), 004bbb10 (E-0xf4: m[10],m[2],m[6])
                    //   004bbb44 slot[E-0x108] = (((slot[E-0x148]*[ESI+0xb0] + [ESI+0xc0]*slot[E-0x144])
                    //                            + ([ESI+0xd0]*slot[E-0x140])) + [ESI+0xe0])
                    //   004bbb8d (E-0x104: m[5],m[1],m[9]), 004bbb91 (E-0x100: m[6],m[2],m[10])
                    ls[0] = (float)((((long double)m[0] * (long double)x2
                                    + (long double)m[8] * (long double)z2)
                                    + (long double)m[4] * (long double)y2)
                                    + (long double)m[12]);
                    ls[1] = (float)((((long double)m[9] * (long double)z2
                                    + (long double)m[1] * (long double)x2)
                                    + (long double)m[5] * (long double)y2)
                                    + (long double)m[13]);
                    ls[2] = (float)((((long double)m[10] * (long double)z2
                                    + (long double)m[2] * (long double)x2)
                                    + (long double)m[6] * (long double)y2)
                                    + (long double)m[14]);
                    le[0] = (float)((((long double)m[0] * (long double)wpX
                                    + (long double)m[4] * (long double)defaultY)
                                    + (long double)m[8] * (long double)wpZ)
                                    + (long double)m[12]);
                    le[1] = (float)((((long double)m[5] * (long double)defaultY
                                    + (long double)m[1] * (long double)wpX)
                                    + (long double)m[9] * (long double)wpZ)
                                    + (long double)m[13]);
                    le[2] = (float)((((long double)m[6] * (long double)defaultY
                                    + (long double)m[2] * (long double)wpX)
                                    + (long double)m[10] * (long double)wpZ)
                                    + (long double)m[14]);
                    WaypointObstacleRaycastFn raycast =
                            (WaypointObstacleRaycastFn)(*(uintptr_t **)mesh)[6];
                            // 0x004bb8f9/97 and 0x004bbb95/97: MOV EAX,[mesh];
                            // CALL [EAX+0x18] = vtable slot 6, NOT dword at mesh+0x18
                    if (raycast(mesh, ls, le, hit) != 0) {
                        // inline forward transform of the hit (this block's outHit slots
                        // are the exe's local_130/12c/128); M143i order (x87expr):
                        // comp0 (x,z,y,t), comp1/2 (z,x,y,t); result dead:
                        //   004bbbe2 slot[E-0x114] = (((slot[E-0x130]*[ESI+0x70] + [ESI+0x90]*slot[E-0x128])
                        //                            + ([EAX+0x10]*slot[E-0x12c])) + [EAX+0x30])
                        //   004bbc0a (E-0x110: fw[9],fw[1],fw[5],fw[13]),
                        //   004bbc32 (E-0x10c: fw[10],fw[2],fw[6],fw[14])
                        float dead[3];
                        const float *fw = (const float *)(pObj + 0x70);
                        dead[0] = (float)((((long double)fw[0] * (long double)hit[0]
                                          + (long double)fw[8] * (long double)hit[2])
                                          + (long double)fw[4] * (long double)hit[1])
                                          + (long double)fw[12]);
                        dead[1] = (float)((((long double)fw[9] * (long double)hit[2]
                                          + (long double)fw[1] * (long double)hit[0])
                                          + (long double)fw[5] * (long double)hit[1])
                                          + (long double)fw[13]);
                        dead[2] = (float)((((long double)fw[10] * (long double)hit[2]
                                          + (long double)fw[2] * (long double)hit[0])
                                          + (long double)fw[6] * (long double)hit[1])
                                          + (long double)fw[14]);
                        (void)dead;
                        pList = (uint8_t *)g_pObstacleList_5b7540;
                        break;
                    }
                    pList = (uint8_t *)g_pObstacleList_5b7540;
                }
            }
            if (j == n2) {
                endVis[k] = 1;                     // local_6c[9..17] band
                bAnyEndVis = 1;                    // bVar10
            }
        }
    }

    // final combination (bHasStart && bHasEnd, four branch shapes; the next-hop
    // test u == v || nextHop[nWp*v + u] != u kept exactly):
    if (bHasStart != 0 && bHasEnd != 0) {
        volatile float bestDist = 0.0f;            // [ESP+0x10]
        int32_t bestWp = -1;                       // uVar17
        if (bAnyStartVis != 0) {
            for (int32_t i2 = 0; i2 < 9; i2++) {
                int32_t u = startIdx[i2];
                if (u != -1 && startVis[i2] != 0) {
                    if (bAnyEndVis != 0) {
                        for (int32_t j2 = 0; j2 < 9; j2++) {
                            int32_t v = endIdx[j2];
                            if (v != -1 && endVis[j2] != 0
                                && (u == v || (int32_t)g_NavNextHop_58a018[
                                       (uintptr_t)(nWp * v + u)] != u)) {
                                long double d = (long double)g_NavDistMatrix_58a0cc[
                                        nWp * v + u]
                                              + (long double)endDist[j2]
                                              + (long double)startDist[i2];
                                if (bestWp == -1 || d < (long double)bestDist) {
                                    bestDist = (float)d;
                                    bestWp = u;
                                }
                            }
                        }
                    } else {
                        int32_t v = endIdx[0];
                        long double d = (long double)g_NavDistMatrix_58a0cc[
                                nWp * v + u]
                                      + (long double)startDist[i2]
                                      + (long double)endDist[0];
                        if (bestWp == -1 || d < (long double)bestDist) {
                            bestDist = (float)d;
                            bestWp = u;
                        }
                    }
                }
            }
        } else if (bAnyEndVis != 0) {
            int32_t u = startIdx[0];
            for (int32_t j2 = 0; j2 < 9; j2++) {
                int32_t v = endIdx[j2];
                if (v != -1 && endVis[j2] != 0
                    && (u == v || (int32_t)g_NavNextHop_58a018[
                           (uintptr_t)(nWp * v + u)] != u)) {
                    long double d = (long double)g_NavDistMatrix_58a0cc[
                            nWp * v + u]
                                  + (long double)endDist[j2]
                                  + (long double)startDist[0];
                    if (bestWp == -1 || d < (long double)bestDist) {
                        bestDist = (float)d;
                        bestWp = u;
                    }
                }
            }
        } else {
            int32_t v = endIdx[0];
            int32_t u = startIdx[0];
            bestWp = u;
            // asm order confirmed THIS session 0x004bbe26-29: FLD dist; FADD
            // [ESP+0x90] (endDist[0]); FADD [ESP+0xd8] (startDist[0]).
            bestDist = (float)((long double)g_NavDistMatrix_58a0cc[nWp * v + u]
                             + (long double)endDist[0]
                             + (long double)startDist[0]);
        }
        if (bestWp != -1)
            return bestDist;                       // FLD [ESP+0x10] 0x004bbe40
    }
    return directDist;                             // 0x004bbe51
}
// sig = first 5 exe bytes at 0x004bb2b0 ("81 ec 58 01 00" SUB ESP,0x158; the reply's
// 6-byte "81ec58010000" rejected by check_hooks per the >5-byte rule).

// ===== I42 chunk 2 (session 173): cutscene mode 0x004bdc90 / 0x004bdde0 / 0x004bdf20 ====
// Saved-state block 0x005b788c..0x005b78c0 sits right after g_bSkipTerrainRender_5b7888
// (globals.h:610; Enter sets it, Exit clears it - the scenevis.cpp "skip terrain render"
// byte IS the in-cutscene flag) and is streamed WHOLE by the savegame at
// savegame.cpp:279 (Stream_Write(stream, (const void *)0x005b7888, 0x3c, 1)).
// Callers (all still original, patched CALLs reach these bodies): 0x004b6fae and
// 0x004b6fbd inside 0x004b51b0 (script property setter), and 0x00477e04 in 0x00477e00.

#define CFortress_RefreshActiveStateFlags \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *), 0x00433550)
    // same define as explore.cpp:1197-1198; CALL sites 0x004bdd47 / 0x004bde23 with
    // ECX = the fortress (MOV ECX,ESI there).

// 0x004bdc90  ScriptVM_EnterCutsceneMode, __cdecl, RET 0 (0x004bddd4), size 325.
// Saves the viewed fortress' placement/flags/velocity/cos-sin cache and the camera
// distance/pitch/yawOffset + two HUD indices into 0x005b7888..0x005b78c0, parks the
// fortress at (10000,10000) heading 0 with flags10 = 0x3fd7ef01, and forces
// hudScriptIndex = -1, cam->mode38 = 1, hudTab = 1.
// REPLY NAMING FIXES: the flag is g_bSkipTerrainRender_5b7888 (globals.h canonical);
// the camera slots are the canonical component.h fields (+0x0c distance - the reply
// called it pitch, +0x10 pitch, +0x08 yawOffset - the reply's m_fDistance), the
// +0x1c/+0x24 writes on Exit go to presetPitch1c/preset24, +0x2a4 is the canonical
// buildActive2a4 (reply "m_nCutsceneFrozen"), +0x218/+0x21c the f218/f21c cache (set
// to 1.0/0.0f here right after heading was zeroed: cos/sin(0)). The reply's code
// otherwise matches the asm store-for-store.
void __attribute__((cdecl)) ScriptVM_EnterCutsceneMode(void)
{
    CCameraController *cam =
        (CCameraController *)(uintptr_t)g_pCameraController_5bde80; // MOV EAX,
                                                      // [0x005bde80] 0x004bdc90
    g_bSkipTerrainRender_5b7888 = 1;                // MOV EBX,1 0x004bdc96; MOV byte
                                                      // [0x005b7888],BL 0x004bdc9d
    CFortress *fort = cam->targetFortress;          // MOV ESI,[EAX] 0x004bdca3
    if (fort != 0) {                                // XOR EDI,EDI; CMP ESI,EDI;
                                                      // JZ 0x004bdca5-0x004bdca9
        // M145-19 (session 594): the 1998 save block is ALL raw dword MOVs
        // (asm dump THIS session: 8b86fc010000/a38c785b00 0x004bdcaf-b5,
        // 8b8e00020000/..90785b00 bcba-c0, 8b960c020000/..94785b00 cc6-cc,
        // 8b4610/a398785b00 cd2-c5, 8b8e3c020000/..9c785b00 cda-df,
        // 8b9640020000/..a0785b00 ce6-ec, 8b8644020000/a3a4785b00 dcf2-f8,
        // 8b8e18020000/..a8785b00 cfd-d03, 8b961c020000/..ac785b00 d09-d14).
        // A C++ float assignment goes through fld/fstp and QUIETS a signalling
        // NaN (sets bit 22): the 3/4 fort arm of the self-test hit exactly
        // that on case 98 (byte 0x005b78a6: original 0x8d vs rebuilt 0xcd).
        // Copy the bits, not the value (same rule as the dword-copy notes in
        // memory: float assignment CAN differ from MOV for sNaN fills).
        memcpy(&g_fSavedFortPosX_5b788c, &fort->posX, 4);       // posX
        memcpy(&g_fSavedFortPosZ_5b7890, &fort->posZ, 4);       // posZ
        memcpy(&g_fSavedFortHeading_5b7894, &fort->heading, 4); // heading
        g_uSavedFortFlags_5b7898 = fort->flags10;   // uint field, 0x004bdcd2-c5
        memcpy(&g_fSavedFortVelX_5b789c, &fort->velX23c, 4);    // velX23c
        memcpy(&g_fSavedFortVelZ_5b78a0, &fort->velZ240, 4);    // velZ240
        memcpy(&g_fSavedFortF244_5b78a4, &fort->f244, 4);       // f244
        memcpy(&g_fSavedFortF218_5b78a8, &fort->f218, 4);       // f218
        memcpy(&g_fSavedFortF21c_5b78ac, &fort->f21c, 4);       // f21c
        fort->posX = 10000.0f;                      // MOV EAX,0x461c4000 0x004bdd0f;
        fort->posZ = 10000.0f;                      // stores +0x1fc/+0x200 0x004bdd1c-22
        fort->heading = 0.0f;                       // EDI = 0 stores 0x004bdd28-3a
        fort->velX23c = 0.0f;
        fort->velZ240 = 0.0f;
        fort->f244 = 0.0f;
        fort->flags10 = 0x3fd7ef01u;                // 0x004bdd40
        CFortress_RefreshActiveStateFlags(fort);    // MOV ECX,ESI 0x004bdd1a (before
                                                      // the stores, still fort); CALL
                                                      // 0x00433550 0x004bdd47
        fort->f218 = 1.0f;                          // MOV [ESI+0x218],0x3f800000
                                                      // 0x004bdd4c
        fort->f21c = 0.0f;                          // 0x004bdd56
        fort->buildActive2a4 = 1;                   // MOV [ESI+0x2a4],EBX 0x004bdd5c
        cam = (CCameraController *)(uintptr_t)
              g_pCameraController_5bde80;           // tail reload 0x004bdd62 (the JZ
                                                      // path reuses the 0x004bdc90 load)
    }
    // M145-19: also raw MOVs on both ends (0x004bdd67 8b480c / 0x004bdd6a
    // 890db0785b00; 0x004bdd70 8b5010 / 0x004bdd79 8915b4785b00; 0x004bdd7f
    // 8b4008 / 0x004bdd88 a3b8785b00) - dword-copy for the same sNaN reason
    // as the fort saves above (the Exit mirror at 0x004bde71+ DOES use
    // FLD/FSTP per session 173 - there the float assignment is faithful).
    memcpy(&g_fSavedCamDist_5b78b0, &cam->distance, 4);     // distance
    memcpy(&g_fSavedCamPitch_5b78b4, &cam->pitch, 4);       // pitch
    memcpy(&g_fSavedCamYawOff_5b78b8, &cam->yawOffset, 4);  // yawOffset
    g_nSavedHudTab_5b78bc = g_nHudScriptIndex_5b6f58;   // MOV ECX,[0x005b6f58]
                                                      // 0x004bdd73; store 0x004bdd92
    g_nSavedHudMode_5b78c0 = g_nCurHudTab_5b6f50;      // MOV EDX,[0x005b6f50]
                                                      // 0x004bdd82; store 0x004bdd98
    *(uint16_t *)((uint8_t *)g_HudState_5b6dfc + 0x13e6) = 1;  // MOV EAX,[0x005b6dfc] 0x004bdd8d;
                                                      // MOV word [EAX+0x13e6],BX 0x9e
    ((CCameraController *)(uintptr_t)g_pCameraController_5bde80)->yawOffset = 0.0f;
                                                      // reload 0x004bdda5; MOV
                                                      // [ECX+8],EDI (0) 0x004bddab
    CCameraController_SnapToTargetFortress(         // MOV ECX,[0x005bde80] 0x004bddae;
        (CCameraController *)(uintptr_t)            // CALL 0x004adf50 0x004bddb4
        g_pCameraController_5bde80);                // (rebuilt camera.cpp:158; the
                                                      // RE_FUNC macro at 0x2601 goes
                                                      // through the patched jmp)
    cam = (CCameraController *)(uintptr_t)g_pCameraController_5bde80; // 0x004bddb9
    g_nHudScriptIndex_5b6f58 = -1;                  // MOV [0x005b6f58],-1 0x004bddbe
    cam->mode38 = 1;                                // MOV [EAX+0x38],EBX 0x004bddca
    g_nCurHudTab_5b6f50 = 1;                        // MOV [0x005b6f50],EBX 0x004bddcd
}
RE_REPLACE_SIG(0x004bdc90, ScriptVM_EnterCutsceneMode, "scriptvm", "a180de5b00");
    // first 5 exe bytes a1 80 de 5b 00 (MOV EAX,[0x005bde80]); reply sig already 5.

// 0x004bdde0  ScriptVM_ExitCutsceneMode, __cdecl, RET 0 (0x004bdf11), size 306.
// Exact inverse of Enter; also restores the two camera preset slots from the saved
// pair, re-snapshots the camera, and at the tail copies the DEFAULT camera angles
// 0x00589a70/0x00589a74 (g_defaultPitch/g_defaultYaw, globals.h:537-538) into the live
// 0x005bde68/0x005bde6c (g_camAnglePitch/g_camAngleYaw) while clearing the active UI
// node 0x005b6ed8 and script value 0x005b89bc (property 0xe2).
void __attribute__((cdecl)) ScriptVM_ExitCutsceneMode(void)
{
    CCameraController *cam =
        (CCameraController *)(uintptr_t)g_pCameraController_5bde80; // 0x004bdde0
    g_bSkipTerrainRender_5b7888 = 0;                // XOR EBX,EBX 0x004bdde6; MOV byte
                                                      // [0x005b7888],BL 0x004bdde9
    CFortress *fort = cam->targetFortress;          // MOV ESI,[EAX] 0x004bddef
    if (fort != 0) {                                // CMP ESI,EBX; JZ 0x004bddf1-f3
        fort->posX = g_fSavedFortPosX_5b788c;       // 0x004bddf5-fb
        fort->posZ = g_fSavedFortPosZ_5b7890;       // 0x004bde01-07
        fort->heading = g_fSavedFortHeading_5b7894; // 0x004bde0d-12
        fort->flags10 = g_uSavedFortFlags_5b7898;   // 0x004bde18-1e
        CFortress_RefreshActiveStateFlags(fort);    // MOV ECX,ESI; CALL 0x00433550
                                                      // 0x004bde21-23
        fort->velX23c = g_fSavedFortVelX_5b789c;    // 0x004bde28-2e
        fort->velZ240 = g_fSavedFortVelZ_5b78a0;    // 0x004bde34-39
        fort->f244 = g_fSavedFortF244_5b78a4;       // 0x004bde3f-45
        fort->f218 = g_fSavedFortF218_5b78a8;       // 0x004bde4b-51
        fort->f21c = g_fSavedFortF21c_5b78ac;       // 0x004bde57-5c
        fort->buildActive2a4 = 0;                   // MOV [ESI+0x2a4],EBX 0x004bde62
    }
    cam = (CCameraController *)(uintptr_t)g_pCameraController_5bde80; // 0x004bde68
    cam->mode38 = 0;                                // MOV [ECX+0x38],EBX 0x004bde6e
    ((CCameraController *)(uintptr_t)g_pCameraController_5bde80)->distance =
        g_fSavedCamDist_5b78b0;                     // FLD [0x005b78b0]; FSTP [EDX+0xc]
                                                      // 0x004bde71-7d (pure dword copy)
    ((CCameraController *)(uintptr_t)g_pCameraController_5bde80)->presetPitch1c =
        g_fSavedCamDist_5b78b0;                     // FLD again 0x004bde80; FSTP
                                                      // [EAX+0x1c] 0x004bde8b
    ((CCameraController *)(uintptr_t)g_pCameraController_5bde80)->pitch =
        g_fSavedCamPitch_5b78b4;                    // 0x004bde8e-9a: FLD [0x005b78b4]
                                                      // -> [ECX+0x10]
    ((CCameraController *)(uintptr_t)g_pCameraController_5bde80)->preset24 =
        g_fSavedCamPitch_5b78b4;                    // FLD again 0x004bde9d; FSTP
                                                      // [EDX+0x24] 0x004bdea9
    ((CCameraController *)(uintptr_t)g_pCameraController_5bde80)->yawOffset =
        g_fSavedCamYawOff_5b78b8;                   // 0x004bdeac-b7: -> [EAX+8]
    CCameraController_SnapToTargetFortress(         // MOV ECX,[0x005bde80] 0x004bdeba;
        (CCameraController *)(uintptr_t)            // CALL 0x004adf50 0x004bdec0
        g_pCameraController_5bde80);
    g_nHudScriptIndex_5b6f58 = g_nSavedHudTab_5b78bc;   // 0x004bdec5 / store 0x004bded6
    g_nCurHudTab_5b6f50 = g_nSavedHudMode_5b78c0;      // 0x004bdecb / store 0x004bdedc
    *(uint16_t *)((uintptr_t)g_HudState_5b6dfc + 0x13e6) = 1; // MOV EAX,[0x005b6dfc]
                                                      // 0x004bded1; MOV word
                                                      // [EAX+0x13e6],1 0x004bdee3
    float defPitch = g_defaultPitch;                // MOV ECX,[0x00589a70] 0x004bdeec
    float defYaw = g_defaultYaw;                    // MOV EDX,[0x00589a74] 0x004bdef2
    g_pActiveUiNode_5b6ed8 = 0;                     // MOV [0x005b6ed8],EBX 0x004bdef8
    g_5b89bc = 0;                                   // MOV [0x005b89bc],EBX 0x004bdefe
    g_camAnglePitch = defPitch;                     // MOV [0x005bde68],ECX 0x004bdf04
    g_camAngleYaw = defYaw;                         // MOV [0x005bde6c],EDX 0x004bdf0a
}
RE_REPLACE_SIG(0x004bdde0, ScriptVM_ExitCutsceneMode, "scriptvm", "a180de5b00");
    // first 5 exe bytes a1 80 de 5b 00 (MOV EAX,[0x005bde80]); reply sig already 5.

// 0x004bdf20  ScriptVM_CheckAndExitCutsceneIfBuildClosed, __cdecl, RET 0, size 27.
// Single caller 0x00477e04 (in 0x00477e00, not rebuilt). Exit-cutsene when the flag is
// set and cam->mode38 == 0 (build mode closed); the exe TAIL-JMPs to 0x004bdde0
// (0x004bdf35), the C call is equivalent.
void __attribute__((cdecl)) ScriptVM_CheckAndExitCutsceneIfBuildClosed(void)
{
    if (g_bSkipTerrainRender_5b7888 == 0)           // MOV AL,[0x005b7888]; TEST AL,AL
        return;                                     // JZ 0x004bdf20-27
    if (((CCameraController *)(uintptr_t)           // MOV EAX,[0x005bde80];
         g_pCameraController_5bde80)->mode38 != 0)  // MOV ECX,[EAX+0x38]; TEST;
        return;                                     // JNZ 0x004bdf29-33
    ScriptVM_ExitCutsceneMode();                    // tail JMP 0x004bdf35
}
RE_REPLACE_SIG(0x004bdf20, ScriptVM_CheckAndExitCutsceneIfBuildClosed, "scriptvm", "a088785b00");
    // first 5 exe bytes a0 88 78 5b 00 (MOV AL,[0x005b7888]); reply sig already 5.
RE_REPLACE_SIG(0x004bb2b0, AI_ComputeWaypointPathDistance, "mission_vm", "81ec580100");
