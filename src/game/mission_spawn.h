// The fortress spawn parameter block (0x20 bytes) passed to CFortress_InitFromSpawn
// (0x0042cf50), shared by menu.cpp (Mission_Restart 0x004e4c1c..0x004e4c63) and
// scriptvm.cpp (0x004babb0). Review 4.1 / HC3, work log 11.72; scriptvm.cpp's names.
//
// No #pragma once and no #include here, on purpose (as model_asset.h): menu.cpp
// includes it inside its #pragma pack(push, 1) block, where this struct always was
// (same offsets, alignment 1; a changed alignment changed GCC's code once, work log
// 11.62), scriptvm.cpp at natural alignment. <stdint.h> and <stddef.h> must come
// first. Include it once per file.

struct MissionSpawnParams {
    const char *name;      // +0x00: fortress layout (.f01) base name (scriptvm arg1;
                           //   Mission_Restart: kStrWinss_56c66c "winss")
    float posX;            // +0x04: fortress +0x1fc (scriptvm: pSpawnObj->posWorldX14,
                           //   0.0f when NULL, 0x004babf4)
    float posZ;            // +0x08: fortress +0x200 (0x004babfb)
    float heading;         // +0x0c: fortress +0x20c (0x004babfe)
    int32_t team;          // +0x10: fortress +0x2a0 (scriptvm: arg3 byte AND 0xff after
                           //   the >=4 clamp, 0x004babd3-e0)
    uint32_t spawnType;    // +0x14: scriptvm arg2 full dword (0x004babdc); Mission_Restart
                           //   stores 0x3fd7ef01 (was `f14` in menu.cpp)
    int8_t ownerId;        // +0x18: fortress +0x12d; ONE byte (0x004bac34/3d)
    uint8_t pad_19[3];     // +0x19..0x1b: never written by either original (the callee
                           //   reads only +0x18 as a byte)
    int32_t aiScript1c;    // +0x1c: scriptvm arg6 as a pointer value (0x004babe4-e8);
                           //   Mission_Restart stores 0 (was `zero1c` in menu.cpp)
};
static_assert(offsetof(MissionSpawnParams, posX)       == 0x04 &&
              offsetof(MissionSpawnParams, team)       == 0x10 &&
              offsetof(MissionSpawnParams, spawnType)  == 0x14 &&
              offsetof(MissionSpawnParams, ownerId)    == 0x18 &&
              offsetof(MissionSpawnParams, aiScript1c) == 0x1c &&
              sizeof(MissionSpawnParams) == 0x20, "MissionSpawnParams");
