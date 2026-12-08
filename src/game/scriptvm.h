// FILE: src/game/scriptvm.h
// Script VM (CScriptVM) and its register accessors - milestone I39 (M053 + M053b replies).
// One mission VM instance: Mem_Alloc(0x1284) -> [0x005bdeac] at 0x004d6f80
// (RE_NOTES:3234-3235, g_MissionScriptVM_5bdeac in src/data/globals.h); one fortress VM
// per fortress inside the 0x1284-byte block at CFortress+0x1b34 (digest line 1248).
// Field offsets verified in session 149 against the ctor asm 0x004b0b70..0x004b1004
// (decomp/strat_all.asm).
#pragma once

#include <stdint.h>
#include <windows.h>
#include "../core/re.h"
#include "component.h"   // CCameraController (mode38/field3c/field40), CFortress

struct CScriptVM {
    int32_t bResetEntryPoint;     // +0x00: 1 = restart at nEntryIndex (ctor 0x004b0e97,
                                  // SetEntryPoint 0x004b108b)
    int32_t nEntryIndex;          // +0x04: ctor 0 (0x004b0e9e), SetEntryPoint arg
    uint32_t uWaitUntilTick;      // +0x08: ctor 0 (0x004b0ea4), SetEntryPoint 0 (0x004b1084)
    int32_t nYieldFlag;           // +0x0c (not touched by the ctor; hypothesis from M053)
    int32_t unk_10;               // +0x10
    int32_t unk_14;               // +0x14: ctor 5 (0x004b0ea7)
    uint8_t *pIp;                 // +0x18: bytecode pointer (ctor = +0xb0 at 0x004b0ea1)
    uint8_t abStack[0x80];        // +0x1c .. +0x9b (pStackPtr base, 0x004b0e82)
    uint8_t *pStackPtr;           // +0x9c: ctor = abStack (0x004b0eae)
    int32_t unk_a0;               // +0xa0: script-block global (ctor 0x004b0bc0/0x004b0c35)
    int32_t unk_a4;               // +0xa4: (0x004b0bcc/0x004b0c40)
    int32_t unk_a8;               // +0xa8: (0x004b0bd8/0x004b0c4c)
    int32_t unk_ac;               // +0xac: (0x004b0be3/0x004b0c58)
    uint8_t *pCodeBase;           // +0xb0: bytecode base (ctor 0x004b0bef/0x004b0c63)
    int32_t *pRegsA;              // +0xb4: allocated nRegsA*4 (0x004b0c8b), zeroed
    int32_t nRegsA;               // +0xb8: mission 0x40 / fortress 0x10 (0x004b0bb1/0x004b0c1d)
    int32_t bGlobalVM;            // +0xbc: 1 = mission VM (0x004b0bf5), 0 = fortress VM (0x004b0c69)
    int32_t nPlayerNumber;        // +0xc0: MOVSX byte [0x5bc4a8]+2 (0x004b0f86/0x004b0fb0)
    int32_t unk_c4;               // +0xc4: MOVSX table[player*0xb4+0x55] (0x004b0fa3)
    uint8_t bUnk_c8;              // +0xc8: ctor 0 (0x004b0e1a)
    uint8_t unk_c9[3];
    int32_t *pRegsB;              // +0xcc: fortress regs (alloc 0x004b0c96)
    int32_t nRegsB;               // +0xd0: mission 0x10 / fortress 4
    int32_t *pRegsC;              // +0xd4: world-object regs (alloc 0x004b0cbb)
    int32_t nRegsC;               // +0xd8
    int32_t *pRegsD;              // +0xdc: component regs (alloc 0x004b0cd3)
    int32_t nRegsD;               // +0xe0
    int32_t *pRegsE;              // +0xe4: projectile regs (alloc 0x004b0cde)
    int32_t nRegsE;               // +0xe8: mission 4 / fortress 4
    int32_t *pRegsF;              // +0xec: (alloc 0x004b0cfc)
    int32_t nRegsF;               // +0xf0: mission 8 / fortress 4
    CFortress *pOwnerFortress;    // +0xf4: ctor stack arg stored RAW (0x004b0b7e);
                                  // NULL for the mission VM
    CFortress *pFortressReg2;     // +0xf8: ctor 0 (0x004b0fbd)
    CFortress *pCurFortress;      // +0xfc: ctor 0 (0x004b0fc3)
    CEditorPlacedObject *pCurEditorObj; // +0x100: ctor 0 (0x004b0fcf)
    uint32_t unk_104;             // +0x104: ctor 0 (0x004b0fc9)
    CFortressComponent *pCurComponent;  // +0x108: ctor 0 (0x004b0fdb)
    uint32_t unk_10c;             // +0x10c: ctor 0 (0x004b0fd5)
    uint32_t unk_110;             // +0x110: ctor 0 (0x004b0fe7)
    uint32_t unk_114;             // +0x114: ctor 0 (0x004b0fe1)
    uint32_t unk_118;             // +0x118: ctor 0 (0x004b0fed)
    int32_t consoleWriteIdx;      // +0x11c: ctor 0 (0x004b0dc5); ring index over
                                  // consoleLines[]: CScriptVM_PrintMessageToLog 0x004b9ff0
                                  // INCs it and wraps (signed CMP) at the layout row count
                                  // or 16; reset 0 at 0x004b6e76 (session 161 asm)
    char consoleLines[16][0x100]; // +0x120: first byte of each line zeroed in the ctor
                                  // (loop 0x004b0dcb..0x004b0ddb, stride 0x100, ESI=0x10)
    uint8_t consoleLineColors[16]; // +0x1120: per-consoleLine[] text colour byte, stored
                                  // with every printed line (0x004ba147/004ba1d9/004ba24a)
    uint8_t bFlag1130;            // +0x1130: ctor 0 (0x004b0e0e)
    uint8_t bButtonFlags[4];      // +0x1131: ctor 0 in the sprintf loop (0x004b0dec)
    uint8_t bFlag1135;            // +0x1135: ctor 0 (0x004b0e14); menu.cpp SScriptVMRawKeys
                                  // rawSpace_1135 writes this byte
    uint8_t unk_1136[3];          // +0x1136..: rawLButton_1136/rawEscape_1137/
                                  // rawBackspace_1138 (menu.cpp:891-897)
    char szObjective1[0x40];      // +0x1139: "Objective 1" from 0x0056620c (copy 0x004b0e26)
    char szObjective2[0x40];      // +0x1179: "Objective 2" from 0x00566200 (0x004b0e32)
    char szObjective3[0x40];      // +0x11b9: "Objective 3" from 0x005661f4 (0x004b0e5a)
    char szButtonLabel[4][0x20];  // +0x11f9: sprintf "Button %d" (loop 0x004b0de5..0x004b0e02)
    uint8_t unk_1279[3];
    uint32_t unk_127c;            // +0x127c: ctor 0 (0x004b0ff3)
    uint32_t unk_1280;            // +0x1280: ctor 0 (0x004b0ff9)
};
static_assert(offsetof(CScriptVM, pIp) == 0x18, "vm pIp");
static_assert(offsetof(CScriptVM, pStackPtr) == 0x9c, "vm pStackPtr");
static_assert(offsetof(CScriptVM, pCodeBase) == 0xb0, "vm pCodeBase");
static_assert(offsetof(CScriptVM, pRegsA) == 0xb4, "vm pRegsA");
static_assert(offsetof(CScriptVM, nRegsA) == 0xb8, "vm nRegsA");
static_assert(offsetof(CScriptVM, bGlobalVM) == 0xbc, "vm bGlobalVM");
static_assert(offsetof(CScriptVM, nPlayerNumber) == 0xc0, "vm nPlayerNumber");
static_assert(offsetof(CScriptVM, unk_c4) == 0xc4, "vm unk_c4");
static_assert(offsetof(CScriptVM, pRegsB) == 0xcc, "vm pRegsB");
static_assert(offsetof(CScriptVM, pRegsC) == 0xd4, "vm pRegsC");
static_assert(offsetof(CScriptVM, pRegsD) == 0xdc, "vm pRegsD");
static_assert(offsetof(CScriptVM, pRegsE) == 0xe4, "vm pRegsE");
static_assert(offsetof(CScriptVM, pRegsF) == 0xec, "vm pRegsF");
static_assert(offsetof(CScriptVM, pOwnerFortress) == 0xf4, "vm pOwnerFortress");
static_assert(offsetof(CScriptVM, consoleWriteIdx) == 0x11c, "vm wrIdx");
static_assert(offsetof(CScriptVM, consoleLines) == 0x120, "vm consoleLines");
static_assert(offsetof(CScriptVM, consoleLineColors) == 0x1120, "vm colors");
static_assert(offsetof(CScriptVM, bFlag1130) == 0x1130, "vm bFlag1130");
static_assert(offsetof(CScriptVM, bFlag1135) == 0x1135, "vm bFlag1135");
static_assert(offsetof(CScriptVM, szObjective1) == 0x1139, "vm obj1");
static_assert(offsetof(CScriptVM, szObjective2) == 0x1179, "vm obj2");
static_assert(offsetof(CScriptVM, szObjective3) == 0x11b9, "vm obj3");
static_assert(offsetof(CScriptVM, szButtonLabel) == 0x11f9, "vm buttons");
static_assert(offsetof(CScriptVM, unk_1280) == 0x1280, "vm 1280");
static_assert(sizeof(CScriptVM) == 0x1284, "CScriptVM size 0x1284 (digest line 1248)");

// Per-fortress register block, stored at CFortress +0x1b34 (component.h regBlock1b34;
// stored 0x0042cde1). The register setters 0x004b3e70/0x004b4060/0x004b4210/0x004b4420
// read it at [fort+0x1b34] (0x004b3f14, session 150) and write the named registers
// below; the four uint32_t arrays each hold the four "extra" registers of one register
// kind. Offsets proven by the setter stores cited per field.
struct CFortressRegBlock {
    uint8_t unk_0000[0xcc];
    uint32_t *arrCC;      // 0xcc: SetFortressRegister regs 0x14..0x17 (0x004b3f52/5f62/69/7a)
    uint8_t gap00d0[4];
    uint32_t *arrD4;      // 0xd4: SetWorldObjectRegister regs 0x13..0x16
    uint8_t gap00d8[4];
    uint32_t *arrDC;      // 0xdc: SetComponentRegister regs 0x13..0x16
    uint8_t gap00e0[4];
    uint32_t *arrE4;      // 0xe4: SetProjectileRegister regs 0x07..0x0a
    uint8_t gap00e8[0x10];
    uint32_t fieldF8;     // 0xf8: SetFortressRegister reg 0x18 (0x004b3f8f)
    uint32_t fieldFC;     // 0xfc: SetFortressRegister reg 0x13 (0x004b3f3e)
    uint32_t field100;    // 0x100: SetWorldObjectRegister reg 0x12
    uint32_t field104;    // 0x104: SetWorldObjectRegister reg 0x18
    uint32_t field108;    // 0x108: SetComponentRegister reg 0x12
    uint32_t field10C;    // 0x10c: SetComponentRegister reg 0x17
    uint32_t field110;    // 0x110: SetProjectileRegister reg 0x06
    uint32_t field114;    // 0x114: SetProjectileRegister reg 0x0b
};
static_assert(offsetof(CFortressRegBlock, arrCC) == 0xcc, "rb cc");
static_assert(offsetof(CFortressRegBlock, arrD4) == 0xd4, "rb d4");
static_assert(offsetof(CFortressRegBlock, arrDC) == 0xdc, "rb dc");
static_assert(offsetof(CFortressRegBlock, arrE4) == 0xe4, "rb e4");
static_assert(offsetof(CFortressRegBlock, fieldF8) == 0xf8, "rb f8");
static_assert(offsetof(CFortressRegBlock, fieldFC) == 0xfc, "rb fc");
static_assert(offsetof(CFortressRegBlock, field100) == 0x100, "rb 100");
static_assert(offsetof(CFortressRegBlock, field104) == 0x104, "rb 104");
static_assert(offsetof(CFortressRegBlock, field108) == 0x108, "rb 108");
static_assert(offsetof(CFortressRegBlock, field10C) == 0x10c, "rb 10c");
static_assert(offsetof(CFortressRegBlock, field110) == 0x110, "rb 110");
static_assert(offsetof(CFortressRegBlock, field114) == 0x114, "rb 114");

// The four register setters (session 150 asm, 0x004b3e70..0x004b403e, RET 8 = two pushed
// args; the register index is the LOW BYTE of arg1, CMP AL..., with the arithmetic index
// AND 0xff). Script opcodes reach them only through ExecuteSlice 0x004b10a0 (not yet
// rebuilt), so every path stays asm-checked, not ran-in-game.
// 0x004b3e70: fortress-typed regs: 0=pOwnerFortress(+0xf4), 1=pCurFortress(+0xfc),
//   2=pFortressReg2(+0xf8, plus owner +0x1b60/64 clear when bGlobalVM==0), 3..0x12 ->
//   pRegsB[reg-3] bounded by nRegsB, 0x13..0x18 -> regblock fieldFC/arrCC[0..3]/fieldF8
//   (+0x1b60/64 clear of pCurFortress), 0x19/0x1a -> pCurComponent(+0x108)+0x3f0/+0x3f4,
//   0x1b -> camera [0x005bde80]: SetTargetFortress(cam,value,1) when value!=0, else
//   targetFortress=homeFortress, ResetStateForFortress, then DeselectTree([0x005b70dc],1)
//   or DestroyWorldAndBuildTrees by cam->+0x00.
void __attribute__((thiscall)) CScriptVM_SetFortressRegister(CScriptVM *self, uint32_t reg, uint32_t value);
void __attribute__((thiscall)) CScriptVM_SetWorldObjectRegister(CScriptVM *self, uint32_t reg, uint32_t value);
void __attribute__((thiscall)) CScriptVM_SetComponentRegister(CScriptVM *self, uint32_t reg, uint32_t value);
void __attribute__((thiscall)) CScriptVM_SetProjectileRegister(CScriptVM *self, uint32_t reg, uint32_t value);

// 0x004b0990: __thiscall CCameraController::ExitBuildModeIfMapViewActive(void), RET 0.
// If the map view is open (g_MapViewActive_5b7158 != 0), mode38 is set and
// g_bMultiplayerMode_5b8868 == 0: move mode38 into field3c, clear mode38, and turn
// field40 from 2 into 1. Asm (session 149): gates 0x004b0990/99/a0; store
// [ECX+0x3c] 0x004b09aa; [ECX+0x38]=0 0x004b09b3; [ECX+0x40]: read/CMP 2
// 0x004b09ad/b0 then =1 0x004b09bc; RET 0x004b09c3.
void __attribute__((thiscall)) CCameraController_ExitBuildModeIfMapViewActive(CCameraController *self);

// 0x004b0b70: __thiscall CScriptVM::CScriptVM(CFortress *pOwner), RET 4 (0x004b1004).
// pOwner stored raw at +0xf4; NULL = mission VM (bGlobalVM 1). Returns this in EAX
// (0x004b0fff). menu.cpp:357 / sky.h:363 call it through RE_FUNC with the same name.
CScriptVM *__attribute__((thiscall)) CScriptVM_ctor(CScriptVM *self, CFortress *pOwner);

// 0x004b1020: __thiscall CScriptVM::~CScriptVM(void), RET 0 (0x004b107e). Frees
// +0xb4/cc/d4/dc/e4/ec in that order (Mem_Free 0x00523220), pointers NOT nulled.
void __attribute__((thiscall)) CScriptVM_dtor(CScriptVM *self);

// 0x004b1080: __thiscall CScriptVM::SetEntryPoint(int), RET 4 (0x004b1094).
// +0x08=0 (0x004b1084), +0x00=1 (0x004b108b), +0x04=arg (0x004b1091).
void __attribute__((thiscall)) CScriptVM_SetEntryPoint(CScriptVM *self, int32_t entryIndex);

// 0x004b3db0: __fastcall (ECX=s1, EDX=s2), RET 0. Returns 1 on match.
// ORIGINAL BUG kept (digest §1.3 / line 33): '*' matches immediately when seen in
// EITHER string (0x004b3e03-06, 0x004b3e1a-1d), not only as an end-of-pattern suffix;
// '?' matches one char but fails if the other string is exhausted (0x004b3e0d, 0x004b3e24).
int __attribute__((fastcall)) ScriptVM_WildcardStringMatch(const char *s1, const char *s2);

// 0x004b10a0: __thiscall(CScriptVM *self), RET 0 (0x004b3a88), size 10729.
// Runs the bytecode of this VM's script block until it yields, the sleep timer
// (+0x08) is still in the future, or the instruction table rejects the opcode.
// 151 opcodes (jump table 0x004b3a8c, `CMP ECX,0x96 / JA loop` at 0x004b114a);
// instruction lengths come from the int8 table at 0x00565e00 and every conditional
// opcode skips the FOLLOWING instruction when its test fails (0x004b2017).
// Full per-opcode notes with asm sites: RE_NOTES.md "Session 151".
void __attribute__((thiscall)) CScriptVM_ExecuteSlice(CScriptVM *self);

// 0x004b4580: __thiscall(CScriptVM *self, uint32_t regByte, const char *value), RET 8
// (every exit C2 0800). Sets string register `regByte` (0..0x1e; full map with asm
// sites at the definition in scriptvm.cpp). reg 0 / 1..8 store the POINTER RAW; the
// 0x09-0x12 group addresses the fortress CScriptVM block at CFortress+0x1b34.
void __attribute__((thiscall)) CScriptVM_SetStringRegister(CScriptVM *self,
                                                           uint32_t regArg, const char *value);

// ---- The five register GETTERS (I40, M054_reply; asm 0x004b49e0..0x004b4f70 re-read
// session 156): __thiscall(CScriptVM *self, uint32_t regArg), RET 4 at every exit.
// Index = LOW BYTE of regArg (TEST AL / CMP AL), AND 0xff before index math. The maps
// mirror the setters above: 0..2 named slots, then reg-k arrays bounded by their counts,
// then the group that reads pCurFortress(+0xfc)'s nested block [fort+0x1b34] (DEREFERENCED
// WITH NO rb null test in the getters, unlike the setters), then typed-field groups.
// Full per-register notes with asm sites at the definitions in scriptvm.cpp. ----
CFortress *__attribute__((thiscall)) CScriptVM_GetFortressRegister(CScriptVM *self,
                                                                   uint32_t regArg);
CEditorPlacedObject *__attribute__((thiscall)) CScriptVM_GetWorldObjectRegister(CScriptVM *self,
                                                                                uint32_t regArg);
CFortressComponent *__attribute__((thiscall)) CScriptVM_GetComponentRegister(CScriptVM *self,
                                                                             uint32_t regArg);
CProjectileOrEffect *__attribute__((thiscall)) CScriptVM_GetProjectileRegister(CScriptVM *self,
                                                                               uint32_t regArg);
char *__attribute__((thiscall)) CScriptVM_GetStringRegister(CScriptVM *self, uint32_t regArg);

// 0x004b51b0: __thiscall(CScriptVM *self, uint32_t propId, float val), RET 8 at every
// exit (C2 0800; e.g. 0x004b51ea/0x004b52f0/0x004b7582). propId is compared as a WORD
// (CMP AX / AX-keyed jump tables). Full per-property map with asm sites at the
// definition in scriptvm.cpp (I40 chunk 2, session 157).
void __attribute__((thiscall)) CScriptVM_SetPropertyFloat(CScriptVM *self, uint32_t propId,
                                                          float val);

// 0x004b7920: __thiscall(CScriptVM *self, uint32_t propId), RET 4 at every exit (C2 0400;
// e.g. 0x004b7957 / 0x004b972c). propId is compared as a WORD (CMP CX / CX-keyed jump
// tables, AND 0xffff before indexing): 0x00-0x3f VM float registers, 0x40-0xba fortress,
// 0xbb-0xc8 world object, 0xc9-0xdc component, 0xdd-0xdf camera, 0xe0-0x102 globals,
// 0x103-0x130 stats/net. The value is left in ST(0) as an x87 long double (the original
// never narrows to float - the sqrt/ratio cases return full 80-bit), hence the return
// type. Full per-property map with asm sites at the definition in scriptvm.cpp
// (I40 chunk 3, session 158).
long double __attribute__((thiscall)) CScriptVM_GetPropertyFloat(CScriptVM *self,
                                                                 uint32_t propId);
