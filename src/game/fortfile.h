// Stratosphere rebuild - fortress definition file (.f01) serializer data classes.
// Original source file: C:\strat\strat\asource\fortfile.cpp
//
// The serializer object (0x41dc bytes) is what Fortress_SaveFortFile 0x0042a520
// heap-allocates and Fortress_LoadFortFile 0x0042a610 / FortFile_Check 0x0042a7c0
// put on the stack. Field offsets below were checked against decomp/strat_all.asm
// at 0x0042a910/0x0042ab00 (session 543).
#pragma once
#include <stddef.h>
#include <stdint.h>

struct CFortress;            // src/game/component.h
struct CFortressComponent;   // src/game/component.h
struct CComponentDef;        // src/game/component.h

#pragma pack(push, 1)

// One .f01 unit record, 0xa0 bytes; FortFileData::sub_buffer holds `unit_count` of
// them (Mem_Alloc at 0x0042aa56/0x0042aa5c). Only 0x90..0x9c (0xd bytes) are
// serialized by FortFile_Write 0x0042ab00 (LEA ECX,[EAX+EBP+0x90]; PUSH 0xd).
struct FortUnitRecord {
    // 0x00..0x8f: model/parameter workspace. The first 0x18 bytes are the
    // v1.0/v1.1 record fields, pinned THIS session (548) by the unpack block of
    // CFortFileUnitRecord_Deserialize 0x0042c3c0 at 0x0042c53f..0x0042c572:
    // MOV CL,[EBX+0x4]->+0x91, MOV AL,[EBX]->+0x90, MOV DL,[EBX+0x8]->+0x92,
    // MOV AX,[EBX+0xc]->word +0x93, dwords [EBX+0x10]/[EBX+0x14]->+0x95/+0x99;
    // the v1.1 scan writes its def index to [EBX+0xc] (0x0042c53c).
    int32_t legacyFacing00;      // 0x00
    int32_t legacyHexX04;        // 0x04
    int32_t legacyHexY08;        // 0x08
    int32_t legacyUnitType0c;    // 0x0c: dword def index (v1.1 scan / v1.0 file value)
    char legacyCode10[8];        // 0x10..0x17: unit code (strncpy 8, 0x0042c4d2)
    uint8_t workspace18[0x90 - 0x18]; // 0x18..0x8f: rest of the workspace (unreversed)
    uint8_t facing90;            // 0x90: MOV DL,[comp+0x5c8] / MOV [rec+0x90] 0x0042aa96/aa
    uint8_t hexX91;              // 0x91: byte [comp+0x5cc] 0x0042aab5
    uint8_t hexY92;              // 0x92: byte [comp+0x5d0] 0x0042aac1
    int16_t unitType93;          // 0x93: MOVSX byte [comp+0x5d4] -> word 0x0042aacc/ad;
                                 // types 8..12 = citadel cores (FortFile_Validate 0x0042b0f7)
    char code95[8];              // 0x95: strncpy(def+0x08 string, 8) 0x0042aade-83
    uint8_t pad_9d[3];           // 0x9d..0x9f (write length ends at 0x9d)
};
static_assert(sizeof(FortUnitRecord) == 0xa0, "FortUnitRecord size");
static_assert(offsetof(FortUnitRecord, legacyFacing00) == 0x00, "FortUnitRecord legacyFacing00");
static_assert(offsetof(FortUnitRecord, legacyHexX04) == 0x04, "FortUnitRecord legacyHexX04");
static_assert(offsetof(FortUnitRecord, legacyHexY08) == 0x08, "FortUnitRecord legacyHexY08");
static_assert(offsetof(FortUnitRecord, legacyUnitType0c) == 0x0c, "FortUnitRecord legacyUnitType0c");
static_assert(offsetof(FortUnitRecord, legacyCode10) == 0x10, "FortUnitRecord legacyCode10");
static_assert(offsetof(FortUnitRecord, facing90) == 0x90, "FortUnitRecord facing90");
static_assert(offsetof(FortUnitRecord, hexX91) == 0x91, "FortUnitRecord hexX91");
static_assert(offsetof(FortUnitRecord, hexY92) == 0x92, "FortUnitRecord hexY92");
static_assert(offsetof(FortUnitRecord, unitType93) == 0x93, "FortUnitRecord unitType93");
static_assert(offsetof(FortUnitRecord, code95) == 0x95, "FortUnitRecord code95");

// The fortress-definition serializer object (0x41dc). Moved out of fortfile.cpp's
// anonymous namespace (session 543) so the new FortFile_* rebuilds and the
// self-test share one layout; the legacy 0x08..0x9f block names are checked
// against FortFile_Read 0x0042ac30 asm.
struct FortFileData {
    void *sub_buffer;           // 0x0000: dynamically allocated FortUnitRecord array
                                // (unit_count * 0xa0; Mem_Alloc 0x0042aa57)
    float version;              // 0x0004: file format version (1.0f/1.1f/1.2f;
                                // InitFromFortress writes 1.2f = 0x3f99999a 0x0042a91f)

    // --- legacy v1.0/v1.1 header block (0x98 bytes read at +0x08 by 0x0042ac30) ---
    float legacyTech08;         // 0x0008: legacy tech float -> copied to stat_height 0xa0
    float legacyPower0c;        // 0x000c: -> stat_power 0xa4 (dword copy)
    float legacyCrew10;         // 0x0010: -> stat_crew 0xa8
    float legacyEnergy14;       // 0x0014: -> stat_energy 0xac
    uint32_t unk18;             // 0x0018
    int8_t legacyCount1c;       // 0x001c: unit count byte -> unit_count 0xb0
    uint8_t pad_1d[3];          // 0x001d..0x001f
    int32_t legacyTier20;       // 0x0020: budget tier -> (int8)tech_level 0xb1
    char legacyName24[32];      // 0x0024: name -> copied (32 B) to name 0xb2
    int32_t legacyBudget44;     // 0x0044: -> remainingBudget_d2 0xd2
    uint8_t pad_48[0xa0 - 0x48];// 0x0048..0x009f: rest of the legacy record block

    // --- active (v1.2) header; 0x36 bytes from stat_height to remainingBudget_d2
    //     are written/read as one block by FortFile_Write/Read ---
    float stat_height;          // 0x00a0: fortress height stat
    float stat_power;           // 0x00a4: fortress power allocation
    float stat_crew;            // 0x00a8: fortress crew allocation
    float stat_energy;          // 0x00ac: fortress energy allocation
    uint8_t unit_count;         // 0x00b0: number of unit records in sub_buffer
                                // (INIT signed-byte semantics: size = (int8_t)count * 0xa0,
                                // MOVSX EAX,DL 0x0042aa47; Write loop bound MOVSX 0x0042abf8)
    uint8_t tech_level;         // 0x00b1: budget tier 0..5 (FortFile_Validate clamps)
    char name[32];              // 0x00b2..0x00d1: fortress name (strncpy 0x20 of CFortress+0x2ed)
    int32_t remainingBudget_d2; // 0x00d2..0x00d5: point budget left after validation
                                // (was "fort_type"; InitFromFortress copies CFortress+0x318,
                                // Validate stores its computed remainder 0x0042b1d1)
    uint16_t pad_d6;            // 0x00d6..0x00d7 (inside the 0x36-byte block)

    uint32_t grid[32 * 32];     // 0x00d8..0x10d7: 32x32 tile grid, row-major [row*32+col]
                                // bit 0x10000 = tile present, 0x80000 = fortified,
                                // 0x100000 = junction/bridge allowed (0x0042b290 asm)
    uint32_t mask1[32];         // 0x10d8..0x1157: per-COLUMN present bitmask (bit = row)
    uint32_t mask2[32];         // 0x1158..0x11d7: per-COLUMN fortified bitmask (bit = row)

    uint32_t gridSaved[32 * 32];// 0x11d8..0x21d7: grid backup taken by 0x0042b290
                                // (0042b2ca..0042b2fc) and read back during validation
    int32_t neighborMask[32 * 32]; // 0x21d8..0x31d7: per-tile 6-bit neighbor-connection
                                // mask; [16*32+16] = +0x2a18 (0x0042b4ff
                                // "MOV EAX,[ESI+0x2a18]" - digest:1298, RE_NOTES:19376)
    uint32_t occupancy[32 * 32];    // 0x31d8..0x41d7: component-occupancy grid,
                                    // flat [hx*32+hy] like grid. 0x0042bf10 marks
                                    // footprint cells =1 and tests !=0;
                                    // 0x0042bbf0 zeroes the 32x32 block at entry
                                    // (V093: "occupancy +0x31d8", M093 asm).
    float maxRadius_41d8;       // 0x41d8: citadel radius (FortFile_Validate 0x0042b1a3
                                // FSTP from the 0x00577df8 table - check vs asm)
};
static_assert(sizeof(FortFileData) == 0x41dc, "FortFileData size must be exactly 0x41dc (16860 bytes)");
static_assert(offsetof(FortFileData, legacyTech08) == 0x08, "legacyTech08");
static_assert(offsetof(FortFileData, legacyCount1c) == 0x1c, "legacyCount1c");
static_assert(offsetof(FortFileData, legacyTier20) == 0x20, "legacyTier20");
static_assert(offsetof(FortFileData, legacyName24) == 0x24, "legacyName24");
static_assert(offsetof(FortFileData, legacyBudget44) == 0x44, "legacyBudget44");
static_assert(offsetof(FortFileData, stat_height) == 0xa0, "stat_height");
static_assert(offsetof(FortFileData, unit_count) == 0xb0, "unit_count");
static_assert(offsetof(FortFileData, tech_level) == 0xb1, "tech_level");
static_assert(offsetof(FortFileData, name) == 0xb2, "name");
static_assert(offsetof(FortFileData, remainingBudget_d2) == 0xd2, "remainingBudget_d2");
static_assert(offsetof(FortFileData, grid) == 0xd8, "grid");
static_assert(offsetof(FortFileData, mask1) == 0x10d8, "mask1");
static_assert(offsetof(FortFileData, mask2) == 0x1158, "mask2");
static_assert(offsetof(FortFileData, gridSaved) == 0x11d8, "gridSaved");
static_assert(offsetof(FortFileData, neighborMask) == 0x21d8, "neighborMask");
static_assert(offsetof(FortFileData, occupancy) == 0x31d8, "occupancy");
static_assert(offsetof(FortFileData, maxRadius_41d8) == 0x41d8, "maxRadius_41d8");

#pragma pack(pop)
