// Rebuilt from strat.exe v1.00: "fortfile.cpp" - Fortress definition file parser & serializer.
// Original source path: C:\strat\strat\asource\fortfile.cpp
//
// Functions rebuilt:
//   - 0x0042a520: Fortress_SaveFortFile (size 239)
//       Prepares fortress memory structure of size 0x41dc, calculates tech level and power
//       allocation, opens fort file (*.for) in binary write mode, invokes FortFile_Write (0x0042ab00),
//       and restores in-game runtime stats.
//   - 0x0042a610: Fortress_LoadFortFile (size 409)
//       Prepares stack-allocated FortFileData (0x41dc bytes) with default "no name", resolves file path,
//       opens file in binary read mode, invokes FortFile_Read (0x0042ac30), FortFile_Validate (0x0042af40),
//       and FortFile_ApplyToFortress (0x0042c180), handles name overrides and updates stats.
//   - 0x0042a7c0: FortFile_Check (size 336)
//       Companion loader & validator helper: resolves file path, loads and validates fortress definition,
//       returning 0 (load failed), 1 (valid fortress), or 2 (out of bounds / needs repair).
#include "../core/re.h"
#include "../data/globals.h"
#include "component.h"
#include "fortfile.h"
#include "strat.h"
#include "x87.h"      // M143k #32: x87_ftol for the 0x0042b030 __ftol of the unrounded FSUB result
#include <cstring>

namespace {

// ============================================================================
// Fortress file definition data structure (0x41dc): declared in
// src/game/fortfile.h since session 543, so the new FortFile_* rebuilds
// (0x0042a910..0x0042b6e0) and the self-test share one layout. The legacy
// 0x08..0x9f block and the 0x11d8..0x41db workspace were split into named
// fields against the 0x0042a910 / 0x0042ab00 / 0x0042ac30 asm (session 543).
// ============================================================================

// Configuration parameter structure passed to Fortress_LoadFortFile
struct FortLoadConfig {
    const char *filename;       // 0x00: fortress filename (relative path or base name)
    uint8_t pad_04[0x10];       // 0x04..0x13: mission / game setup data
    uint32_t flags;             // 0x14: configuration flags (bit 0x1000000 indicates multiplayer)
    uint8_t pad_18[4];          // 0x18..0x1b: padding
    const char *name_override;  // 0x1c: fortress name override string (optional)
};

// ============================================================================
// Original game globals: in src/data/globals.h
//   g_pFileManager_5eaec0 (this file called it g_VFS), g_WorldId_544e94
//   (g_SearchPathIdx - it indexes g_FortSearchPathTable_566e00), and
//   g_bMultiplayerMode_5b8868 (g_IsMultiplayer).
// ============================================================================

static const char s_fortfile_src[] = "C:\\strat\\strat\\asource\\fortfile.cpp";
static const char s_default_name[] = "no name";

// ============================================================================
// Original helper functions (called via their 1998 addresses)
// ============================================================================

// Memory allocation / free helpers (operator new / delete)
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)

// Virtual File System (VFS) operations on g_pFileManager_5eaec0
typedef void *(__thiscall *VFS_OpenFn)(void *vfs, const char *filename, const char *mode, const char *src_file, int src_line);
typedef void (__thiscall *VFS_CloseFn)(void *vfs, void **p_file);
#define VFS_Open      RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was VFS_Open (VFS_OpenFn)
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)

// Resolves relative/base filename against directories and search extensions (.for, .frt)
typedef void (__fastcall *File_ResolvePathFn)(char *out_path, const char *filename, const void *search_paths, const void *extensions);
#define File_ResolveAssetPath RE_FUNC(File_ResolvePathFn, 0x004d3f90)

// Live Fortress member functions
typedef void (__thiscall *Fortress_VoidFn)(void *this_ptr);
#define Fortress_CalcTechLevel   RE_FUNC(Fortress_VoidFn, 0x0043b7c0)
#define Fortress_NormalizePower  RE_FUNC(Fortress_VoidFn, 0x0043b9e0)
#define Fortress_UpdateStats     RE_FUNC(Fortress_VoidFn, 0x0043b870)

// VFS write-notify observer (0x004de2c0, fastcall ECX=stream EDX=byte count, plain
// RET: no ADD ESP at the 0x004cef52 call site in modelmgr.cpp:79).
#define VFS_NotifyWrite RE_FUNC(void (__attribute__((fastcall)) *)(void *, int32_t), 0x004de2c0)
// Tech-level bound floats in .rdata (used by 0x0042a910 and 0x0042af40 - meanings
// pinned against their asm this session).
// 1<<row table at 0x00558ef8 (same table as scriptvm.cpp:752 / camera.cpp:1495;
// walked 0x0042a9cb..0x0042a9fb as EAX 0x558ef8..0x558f77).
#define g_adwBitMask_558ef8 ((const uint32_t *)(uintptr_t)0x00558ef8u)
// VFS read-notify observer (0x004de290, fastcall ECX=stream EDX=bytes, plain RET -
// image_dispatch.cpp:46-48).
#define VFS_NotifyRead RE_FUNC(void (__attribute__((fastcall)) *)(void *, int32_t), 0x004de290)
// Tile hit-point floats: FLD [0x00589950]/[0x00589954] + _ftol at
// 0x0042ad3d/ad56/ae19/ae2d (asm THIS session); the build-time twins are at
// 0x00589958/0x0058995c (d3dapp.cpp:14151).
// "no name" fallback string in .rdata (PUSH 0x546300 at 0x0042ae68).
#define g_pszNoName_546300 ((const char *)(uintptr_t)0x00546300u)
// Unit-record reader, still original machine code (0x0042c3c0): __thiscall
// ECX = FortUnitRecord*, stack (stream, version float), byte ok flag
// (PUSH [EBP+0x4]; PUSH EBX; ADD ECX,ESI; CALL 0x0042c3c0 at 0x0042aef2-af00).
#define CFortFileUnitRecord_Deserialize \
    RE_FUNC(uint8_t (__attribute__((thiscall)) *)(FortUnitRecord *, void *, float), 0x0042c3c0)
// FortFile_Validate (0x0042af40) globals (call-site disasm THIS session):
// Point-budget caps, indexed by tier (globals.h:296 names element [0] g_budgetTierCap;
// MOV EBP,[EAX*0x4+0x546340] at 0x0042af81).
#define g_anBudgetTable_546340 ((const int32_t *)(uintptr_t)0x00546340u)
// MP per-biome tech float, 0x18-byte entries (FLD [ECX*8+0x56d680] 0x0042b01b with
// ECX = 3*biome; same table as st_screens.cpp:139).
#define g_pBiomeTech_56d680    ((const float *)(uintptr_t)0x0056d680u)
// Tile resource-cost floats used by ..._ValidateTileConnectivityAndCost (P092h
// addresses; body is covered by the 0x0042b290 differential self-test instead of
// a line-by-line asm read).
// Hex junction/bridge rule table (byte at entry*2, bit 0x80 = reject). Same .rdata
// block as the int16 geo words kHexGeoWords_546358 (projectile.cpp:3400); the view
// here is per P092h, exercised by the 0x0042b290 self-test.
#define g_abHexJunctionTable   ((const uint8_t *)(uintptr_t)0x00546358u)
// Default citadel unit-code string POINTER for the minimal reset (MOV ECX,
// [0x00577cd0]; PUSH ECX; CALL 0x00528220 at 0x0042b6b4/0x0042b6c2).

// I106 session 544: 0x0042b780/0x0042ba20/0x0042bb50/0x0042bbf0/0x0042bf10/
// 0x0042c180 are rebuilt IN THIS FILE (M093 tail, bodies after
// CFortFileSerializer_FloodFillAdjacentTiles); the old RE_FUNC macros became the
// forward declarations below (one-name rule - 0x0042c180 keeps the repo-canonical
// FortFile_ApplyToFortress named in this file's header block, not the prep's
// CFortFileSerializer_ApplyToFortress).

// Word view of the hex junction/geo block 0x00546358: 0x0042b780 reads it as
// MOV AX,[EAX*2+0x00546358] (V093), the same block as the byte view above and
// projectile.cpp:3400 kHexGeoWords_546358 (that name reused here for the int16 read).
#define kHexGeoWords_546358 ((const int16_t *)(uintptr_t)0x00546358u)

// Component-footprint tables (0x0042bf10; menu.cpp:671-698 uses the same blocks
// inline, world.cpp:3227/d3dapp.cpp:14146-50/camera.cpp:1494 name the others):
#define g_footprintPairTable_548678 ((const uint8_t *)(uintptr_t)0x00548678u)
#define g_subFootprintMap_549218    ((const int16_t *)(uintptr_t)0x00549218u)
#define g_FootprintOffsetTable      ((const int16_t *)(uintptr_t)0x00576740u)
#define g_acFootprintRotX         ((const int8_t *)(uintptr_t)0x00575b67u)
#define g_acFootprintRotY         ((const int8_t *)(uintptr_t)0x00575567u)
#define g_pFootprintRotationMask_565de0 ((const int8_t *)(uintptr_t)0x00565de0u)
// Citadel def table, 0x268-byte records; entry 0 +0x08 is the code-string pointer
// g_ppszDefaultCitadelCode_577cd0 seen above. Unit table: globals.h
// g_unitRecordBlock_576988.
#define g_citadelRecordBlock_577cc8 ((const uint8_t *)(uintptr_t)0x00577cc8u)
// Mass / capacity-sum float constants in the fort-stats block fileRead to
// 0x005898e8 (explore.cpp:2383; V093 saw 0x005898e8..0x00589904 in 0x0042c180).
// The fortified trio 0x005898fc..04 is already named g_fHexCostFortified0_5898fc/Energy/
// Crystal above - same floats, one name.
// 0x00528220 strncpy CRT thunk (same name/type as cursor.h:214 / modelmgr.cpp:45;
// caller pops, ADD ESP,0xc).
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)
// Rebuilt in other TUs - call through the original address, the hook redirects:
//   projectile.cpp:3983 (thiscall CFortress*, int archIdx, const int32_t *hex, RET 8)
#define Fortress_SpawnAttachedHexEffect \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, const int32_t *), 0x0046dff0)
//   d3dapp.cpp:14416 (thiscall CFortress*, RET 0; hook e69b769)
#define CFortress_UpdateMassAndSpeedMultipliers \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00429b00)
// Still original machine code: 0x0042c590 (V093 / digest:2382: thiscall
// ECX = FortUnitRecord*, stack arg CFortress*, RET 4; integrates in M094a).
#define CFortFileUnitRecord_InstantiateOnFortress \
    RE_FUNC(void (__attribute__((thiscall)) *)(FortUnitRecord *, CFortress *), 0x0042c590)

} // namespace

// I105 session 543: 0x0042a910/0x0042ab00/0x0042ac30/0x0042af40 are rebuilt IN THIS
// FILE (bodies after FortFile_Check); the old RE_FUNC macros are replaced by these
// forward declarations so the callers above keep their call syntax.
FortFileData *__thiscall FortFile_InitFromFortress(FortFileData *fort_data, CFortress *fortress);
uint8_t __thiscall FortFile_Write(FortFileData *fort_data, void *file);
uint8_t __thiscall FortFile_Read(FortFileData *fort_data, void *file);
int __thiscall FortFile_Validate(FortFileData *fort_data, int p1, int p2, int p3);

// I106 session 544: the M093 .f01-serializer tail, replaces the RE_FUNC macros
// that used to sit at :128-135; callers above keep their call syntax.
uint32_t __attribute__((thiscall)) CFortFileSerializer_TryConnectHexTile(FortFileData *self, const int *coord);
void __attribute__((thiscall)) CFortFileSerializer_UpdateNeighborAdjacencyMask(FortFileData *self, const int *coord, int dir);
uint8_t __attribute__((thiscall)) CFortFileSerializer_HasNeighborTileInDirection(FortFileData *self, const int *coord, int dir);
int __attribute__((thiscall)) CFortFileSerializer_ValidateAndPlaceComponents(FortFileData *self, int citadelIdx, int *ioBudget);
int __attribute__((thiscall)) CFortFileSerializer_TryPlaceComponentFootprint(FortFileData *self, const int *coord, int orientation, const uint8_t *typeEntry);
void __thiscall FortFile_ApplyToFortress(FortFileData *fort_data, void *fortress);

// 0x005283d0: MSVC CRT _ftol (ST(0) -> EAX, pops ST(0)); the tile-HP conversions
// at 0x0042ad3d/ad56/ae19/ae2d and 0x0042b02a call it (same helper d3dapp.cpp
// uses for the build-time floats).
static inline int32_t ftol_5283d0(float v)
{
    int32_t r;
    uintptr_t addr = (uintptr_t)(void *)&crt_ftol;  // M124i: crt_compat bridge (was 0x005283d0)
    __asm__ volatile(
        "flds %[v]\n\t"
        "call *%[addr]"
        : "=a"(r)
        : [v] "m"(v), [addr] "r"(addr)
        : "ecx", "edx", "cc", "memory");
    return r;
}

// ============================================================================
// 0x0042a520: Fortress_SaveFortFile
// Saves fortress structure to a definition file (*.for).
// __thiscall: ECX = this (Fortress*)
// ============================================================================
char __thiscall Fortress_SaveFortFile(void *this_ptr, const char *filename)
{
    // Back up in-game runtime fields modified during serialization
    uint8_t saved_tech = *(uint8_t *)((uintptr_t)this_ptr + 0x1d79);
    uint32_t saved_power_1d70 = *(uint32_t *)((uintptr_t)this_ptr + 0x1d70);
    uint32_t saved_power_1d6c = *(uint32_t *)((uintptr_t)this_ptr + 0x1d6c);
    uint32_t saved_power_1d68 = *(uint32_t *)((uintptr_t)this_ptr + 0x1d68);

    // Compute tech level and normalize power allocations for saving
    Fortress_CalcTechLevel(this_ptr);
    Fortress_NormalizePower(this_ptr);

    // Allocate 0x41dc intermediate definition buffer
    FortFileData *temp_fort = (FortFileData *)Mem_Alloc(sizeof(FortFileData));
    if (temp_fort) {
        FortFile_InitFromFortress(temp_fort, (CFortress *)this_ptr);
    }

    // Open fort file for binary writing via VFS
    void *vfs = g_pFileManager_5eaec0;
    void *file = VFS_Open(vfs, filename, "wb", s_fortfile_src, 0x30);

    char success = 0;
    if (file) {
        success = (char)FortFile_Write(temp_fort, file);
        VFS_CloseFile(vfs, &file);
    }

    // Free intermediate definition workspace and its dynamically allocated units buffer.
    // A910a fix (session 193): the original frees the sub-buffer UNCONDITIONALLY once
    // temp_fort is non-null: 0x0042a5c2 TEST EBP,EBP / JZ 0x0042a5db is the only test,
    // then 0x0042a5c6 MOV EAX,[EBP] / PUSH EAX / CALL 0x00523220 (Mem_Free) with no
    // null-check on [EBP] (Mem_Free accepts NULL), and the same for the block itself
    // at 0x0042a5d2-0x0042a5d3.
    if (temp_fort) {
        Mem_Free(temp_fort->sub_buffer);                        // 0x0042a5c6-0x0042a5ca
        Mem_Free(temp_fort);                                    // 0x0042a5d2-0x0042a5d3
    }

    // Restore original runtime stats
    *(uint8_t *)((uintptr_t)this_ptr + 0x1d79) = saved_tech;
    *(uint32_t *)((uintptr_t)this_ptr + 0x1d70) = saved_power_1d70;
    *(uint32_t *)((uintptr_t)this_ptr + 0x1d6c) = saved_power_1d6c;
    *(uint32_t *)((uintptr_t)this_ptr + 0x1d68) = saved_power_1d68;

    return success;
}

// ============================================================================
// 0x0042a610: Fortress_LoadFortFile
// Loads fortress definition file into live fortress object with default "no name" handling.
// __thiscall: ECX = this (Fortress*)
// ============================================================================
char __thiscall Fortress_LoadFortFile(void *this_ptr, const FortLoadConfig *cfg)
{
    FortFileData fort_data;
    std::strncpy(fort_data.name, s_default_name, sizeof(fort_data.name));
    fort_data.stat_height = 0.0f;
    fort_data.stat_power = 0.0f;
    fort_data.stat_crew = 0.0f;
    fort_data.stat_energy = 0.0f;
    fort_data.tech_level = 0;
    fort_data.unit_count = 0;
    fort_data.sub_buffer = nullptr;
    std::memset(fort_data.mask1, 0, sizeof(fort_data.mask1));
    std::memset(fort_data.mask2, 0, sizeof(fort_data.mask2));

    // Resolve file path using configured search paths and extensions (.for, .frt)
    char path[256];
    int path_idx = g_WorldId_544e94;
    const void *search_paths = (const void *)((uintptr_t)g_FortSearchPathTable_566e00 + path_idx * 12);
    const void *extensions = g_FortExtList_566ea8;
    File_ResolveAssetPath(path, cfg->filename, search_paths, extensions);

    // Open file for binary reading via VFS
    void *vfs = g_pFileManager_5eaec0;
    void *file = VFS_Open(vfs, path, "rb", s_fortfile_src, 0x4c);
    if (!file) {
        // A910a fix (session 193): 0x0042a6dc JZ 0x0042a78a jumps straight onto the
        // single unconditional CALL 0x00523220 (Mem_Free) at 0x0042a792; the success
        // path falls through to that same call after CloseFile (0x0042a786). No
        // null-check on the pointer in either case.
        Mem_Free(fort_data.sub_buffer);                         // 0x0042a78a-0x0042a792
        return 0;
    }

    char success = (char)FortFile_Read(&fort_data, file);
    if (success) {
        uint8_t is_mp = g_bMultiplayerMode_5b8868;
        int param2 = (is_mp && (cfg->flags & 0x1000000)) ? 1 : 0;
        int param3 = cfg->flags & 0x1000000;
        FortFile_Validate(&fort_data, 1, param2, param3);
        FortFile_ApplyToFortress(&fort_data, this_ptr);

        // Apply optional fortress name override if specified
        if (cfg->name_override && cfg->name_override[0] != '\0') {
            std::strcpy((char *)this_ptr + 0x2ed, cfg->name_override);
        }
        Fortress_UpdateStats(this_ptr);
    }

    VFS_CloseFile(vfs, &file);

    Mem_Free(fort_data.sub_buffer);                             // 0x0042a78a-0x0042a792 (unconditional)

    return success;
}

// ============================================================================
// 0x0042a7c0: FortFile_Check
// Validates fortress definition file without instantiating full live game fortress.
// Calling convention: __thiscall / fastcall, ECX = filename
// Returns: 0 = load failed, 1 = valid fortress, 2 = out of bounds / repair needed
// ============================================================================
char __thiscall FortFile_Check(const char *filename)
{
    FortFileData fort_data;
    std::strncpy(fort_data.name, s_default_name, sizeof(fort_data.name));
    fort_data.stat_height = 0.0f;
    fort_data.stat_power = 0.0f;
    fort_data.stat_crew = 0.0f;
    fort_data.stat_energy = 0.0f;
    fort_data.tech_level = 0;
    fort_data.unit_count = 0;
    fort_data.sub_buffer = nullptr;
    std::memset(fort_data.mask1, 0, sizeof(fort_data.mask1));
    std::memset(fort_data.mask2, 0, sizeof(fort_data.mask2));

    // Resolve file path
    char path[256];
    int path_idx = g_WorldId_544e94;
    const void *search_paths = (const void *)((uintptr_t)g_FortSearchPathTable_566e00 + path_idx * 12);
    const void *extensions = g_FortExtList_566ea8;
    File_ResolveAssetPath(path, filename, search_paths, extensions);

    // Open file for binary reading via VFS
    void *vfs = g_pFileManager_5eaec0;
    void *file = VFS_Open(vfs, path, "rb", s_fortfile_src, 0x72);
    if (!file) {
        Mem_Free(fort_data.sub_buffer);                     // 0x0042a8f5-92 (JZ target of 0x0042a87f, unconditional)
        return 0;
    }

    char read_ok = (char)FortFile_Read(&fort_data, file);
    VFS_CloseFile(vfs, &file);

    if (!read_ok) {
        Mem_Free(fort_data.sub_buffer);                     // 0x0042a8ac MOV EDX,[ESP+0x110] (slot E-0x41dc) + CALL, fall-through after CMP byte [ESP+0xb],BL at 0x0042a8a6, unconditional
        return 0;
    }

    int fix_needed = FortFile_Validate(&fort_data, 0, 0, 0);

    Mem_Free(fort_data.sub_buffer);                         // 0x0042a8d8-d2 (right after MOV EBX,EAX at 0x0042a8d6, unconditional)

    return (char)(fix_needed + 1);
}

// ============================================================================
// 0x0042a910: FortFile_InitFromFortress (serializer ctor from a live fortress)
// __thiscall(ECX = FortFileData*, stack CFortress*, RET 4), returns self.
// NOT self-testable (live component array + Mem_Alloc) -> ASM-CHECKED IN FULL
// this session (body 0x0042a910..0x0042aafd, size 496; every offset/comment below
// is from the decomp/strat_all.asm listing read this session).
// ============================================================================
FortFileData *__thiscall FortFile_InitFromFortress(FortFileData *self, CFortress *fort)
{
    self->version = 1.2f;                               // 0042a91f MOV [EDI+0x4],0x3f99999a

    // 0042a926-3f: FLD [fort+0x1d74]; FST [EDI+0xa0]; FCOMP dword [0x0053bd14];
    // TEST AH,0x1 / JZ - C0 is LT-or-NaN (x87 rule), so a NaN tech also becomes 1.0f;
    // "!(x >= min)" reproduces that, "x < min" would not.
    float tech = fort->techLevel_1d74;
    self->stat_height = tech;
    if (!(tech >= k_fTechMin_53bd14)) {
        self->stat_height = 1.0f;                       // MOV [EDI+0xa0],0x3f800000
    }

    self->stat_power  = fort->f1d68;                    // 0042a949-51 dword [1d68]->[+0xa4]
    self->stat_crew   = fort->floatstone;               // 0042a957-5d dword [1d70]->[+0xa8]
    self->stat_energy = fort->f1d6c;                    // 0042a963-69 dword [1d6c]->[+0xac]
    self->tech_level  = fort->byte1d79;                 // 0042a96f-75 byte [1d79]->[+0xb1]
    self->remainingBudget_d2 = (int32_t)fort->field318; // 0042a97b-8f dword [318]->[+0xd2]
    std::strncpy(self->name, fort->name2ed, 0x20);      // 0042a981-95 PUSH 0x20; CALL 0x00528220

    for (int col = 0; col < 32; ++col) {                // 0042a99a-0042a9bb: clears both
        self->mask1[col] = 0;                           //   mask arrays (32+32 dwords)
        self->mask2[col] = 0;
    }

    // 0042a9bd-0042aa0c: outer loop over 32 COLUMNS (ESI = hexFlags + 4*col, inner
    // ECX steps +0x80 = hexFlags[row][col]); EAX walks the 0x00558ef8 bit table
    // (CMP EAX,0x558f78 / JL 0042a9d2-9fb).
    for (int col = 0; col < 32; ++col) {
        for (int row = 0; row < 32; ++row) {
            uint32_t flags = fort->hexFlags[row][col];
            if (flags & 0x10000u) {                     // TEST [ECX],0x10000 0042a9d2
                uint32_t bit = g_adwBitMask_558ef8[row];
                self->mask1[col] |= bit;                // OR [EDX-0x80] 0042a9dc
                if (flags & 0x80000u) {                 // TEST EBP,0x80000 0042a9e1
                    self->mask2[col] |= bit;            // OR [EDX] 0042a9eb
                }
            }
        }
    }

    // 0042aa0e-0042aa43: count components whose owner(+0x3f4) == original(+0x3f0).
    // The original bounds-checks the array access (CMP/JGE -> XOR ECX,ECX, then
    // [ECX+0x3f4] would fault); unreachable inside the loop - reproduced verbatim.
    int total = fort->componentCount;
    int nativeCount = 0;
    for (int i = 0; i < total; ++i) {
        CFortressComponent *comp = (i < total) ? fort->components3d90[i] : NULL;
        if (comp->ownerFortress == comp->fortress) {    // 0042aa2f-35 / JNZ 0042aa3e
            ++nativeCount;                              // INC EDX 0042aa3d
        }
    }

    // 0042aa47-5e: allocation size = (int)(int8_t)nativeCount * 0xa0 (MOVSX EAX,DL;
    // LEA EDX,[EAX+EAX*4]; SHL EDX,5; PUSH EDX; CALL 0x00523420) - the sign
    // extension of the stored byte is part of the original behaviour.
    self->unit_count = (uint8_t)nativeCount;            // MOV byte [EDI+0xb0],DL 0042aa4a
    self->sub_buffer = Mem_Alloc(
        (size_t)(int)(int8_t)nativeCount * sizeof(FortUnitRecord));

    // 0042aa61-0042aaee: second pass fills records (stride 0xa0, ESI advances only
    // on a match at 0042aaf4 -> outIdx) from the same native components:
    int outIdx = 0;
    for (int i = 0; i < total; ++i) {
        CFortressComponent *comp = (i < total) ? fort->components3d90[i] : NULL;
        if (comp->ownerFortress == comp->fortress) {    // 0042aa82-90
            FortUnitRecord *rec = (FortUnitRecord *)self->sub_buffer + outIdx++;
            rec->facing90   = (uint8_t)comp->placement5c8;      // MOV DL,[ECX+0x5c8] 0042aa96
            rec->hexX91     = (uint8_t)comp->gridX;             // byte [comp+0x5cc] 0042aab5
            rec->hexY92     = (uint8_t)comp->gridZ;             // byte [comp+0x5d0] 0042aac1
            rec->unitType93 = (int16_t)(int8_t)comp->i5d4;      // MOVSX byte 0042aacc/ad
            std::strncpy(rec->code95, comp->def->name8, 8);     // [def+0x08] 0042aade-83
        }
    }

    return self;                                        // 0042aaf4 MOV EAX,[ESP+0x10]
}

// ============================================================================
// 0x0042ab00: FortFile_Write
// __thiscall(ECX = FortFileData*, stack CVirtualFile stream, RET 4) -> AL 0/1.
// NOT self-testable (needs a VFS stream object) -> ASM-CHECKED IN FULL this
// session (body 0x0042ab00..0x0042ac20, size 291). Stream write method is
// vtable slot [stream+0] +0x2c, called (ECX=stream, buf, size, count=1);
// every result goes to VFS_NotifyWrite (0x004de2c0) BEFORE the zero test.
// ============================================================================
uint8_t __thiscall FortFile_Write(FortFileData *self, void *file)
{
    typedef int (__attribute__((thiscall)) *FortFile_StreamWriteFn)(
        void *stream, const void *buf, int size, int count);
#define STREAM_WRITE(buf_, size_) \
    ((FortFile_StreamWriteFn)(*(void ***)file)[0x2c / 4])(file, (buf_), (size_), 1)

    int res = STREAM_WRITE(&self->version, 4);          // 0042ab0c LEA ECX,[EBX+0x4]
    VFS_NotifyWrite(file, res);                         // 0042ab1b-1f
    if (res == 0) return 0;                             // 0042ab26 CMP EDI,EBP(0)/JNZ

    res = STREAM_WRITE(&self->stat_height, 0x36);       // 0042ab37-42 +0xa0..0xd5 block
    VFS_NotifyWrite(file, res);
    if (res == 0) return 0;

    res = STREAM_WRITE(self->mask1, 0x80);              // 0042ab61-6f
    VFS_NotifyWrite(file, res);
    if (res == 0) return 0;

    res = STREAM_WRITE(self->mask2, 0x80);              // 0042ab8e-9c
    VFS_NotifyWrite(file, res);
    if (res == 0) return 0;

    // 0042abb7-0042ac06: unit records, 0xd bytes each from rec+0x90; the loop bound
    // re-reads MOVSX EDX,byte[EBX+0xb0] every iteration (0042abf8); count <= 0 skips
    // the loop entirely (TEST AL,AL / JLE 0042ac1a -> MOV AL,1).
    FortUnitRecord *recs = (FortUnitRecord *)self->sub_buffer;
    for (int i = 0; i < (int)(int8_t)self->unit_count; ++i) {
        res = STREAM_WRITE(&recs[i].facing90, 0xd);     // 0042abcd LEA ECX,[EAX+EBP+0x90]
        VFS_NotifyWrite(file, res);
        if (res == 0) return 0;                         // SETNZ AL / JZ 0042abe7-ec
    }
    return 1;                                           // 0042ac08 / 0042ac1d MOV AL,1
#undef STREAM_WRITE
}

// ============================================================================
// 0x0042ac30: FortFile_Read
// __thiscall(ECX = FortFileData*, stack CVirtualFile stream, RET 4) -> AL 0/1.
// NOT self-testable (VFS stream vtable + Mem_Alloc + unreversed 0x0042c3c0) ->
// ASM-CHECKED IN FULL this session (body 0x0042ac30..0x0042af32, size 773).
// Stream read method is vtable slot +0x20 (CALL [EAX+0x20], ECX=stream).
// ============================================================================
uint8_t __thiscall FortFile_Read(FortFileData *self, void *file)
{
    typedef int (__attribute__((thiscall)) *FortFile_StreamReadFn)(
        void *stream, void *buf, int size, int count);
#define STREAM_READ(buf_, size_) \
    ((FortFile_StreamReadFn)(*(void ***)file)[0x20 / 4])(file, (buf_), (size_), 1)

    int res = STREAM_READ(&self->version, 4);           // 0042ac3d-47
    VFS_NotifyRead(file, res);                          // 0042ac4c-50
    if (res == 0) return 0;                             // 0042ac55-59

    // 0042ac65-78: only the bit patterns 1.0f/1.1f/1.2f are accepted (integer CMP
    // of the dword, not a float compare).
    uint32_t verBits;
    memcpy(&verBits, &self->version, sizeof(verBits));

    if (verBits == 0x3f99999au) {                       // ---- v1.2 path (0042ac90) ----
        res = STREAM_READ(&self->stat_height, 0x36);    // 0042ac94-a0..d5 block
        VFS_NotifyRead(file, res);
        if (res == 0) return 0;

        res = STREAM_READ(self->mask1, 0x80);           // 0042acbf-cd
        VFS_NotifyRead(file, res);
        if (res == 0) return 0;

        res = STREAM_READ(self->mask2, 0x80);           // 0042aceb-cf
        VFS_NotifyRead(file, res);
        if (res == 0) return 0;

        // 0042ad17-ad96: rebuild grid[row*32+col] from the per-column bitmasks;
        // EAX walks 0x00558ef8..0x558f77 (bit table), inner EBX = mask2[col] with
        // [EBX-0x80] = mask1[col]; HP float -> int via CALL 0x005283d0 IN the loop
        for (int row = 0; row < 32; ++row) {
            uint32_t bit = g_adwBitMask_558ef8[row];
            for (int col = 0; col < 32; ++col) {
                if (self->mask1[col] & bit) {           // 0042ad30-37
                    if (self->mask2[col] & bit) {       // 0042ad39
                        self->grid[row * 32 + col] =
                            (uint32_t)ftol_5283d0(g_fHexMaxHPFortified_589954) | 0x90000u; // 0042ad3d-50
                    } else {
                        self->grid[row * 32 + col] =
                            (uint32_t)ftol_5283d0(g_fHexMaxHPNormal_589950) | 0x10000u;    // 0042ad56-69
                    }
                } else {
                    self->grid[row * 32 + col] = 0;                                // 0042ad6f
                }
            }
        }
    } else if (verBits == 0x3f800000u || verBits == 0x3f8ccccdu) {
        // ---- v1.0 / v1.1 legacy path (0042ada1) ----
        res = STREAM_READ(&self->legacyTech08, 0x98);   // 0042ada3-ae legacy block
        VFS_NotifyRead(file, res);
        if (res == 0) return 0;

        res = STREAM_READ(self->grid, 0x1000);          // 0042adce-de full 32x32 grid
        VFS_NotifyRead(file, res);
        if (res == 0) return 0;

        // 0042adfa-ae56: re-encode the 1024 grid dwords (linear walk, both loops
        // just count 32); HP conversion as above.
        for (int i = 0; i < 32 * 32; ++i) {
            uint32_t tile = self->grid[i];
            if (tile & 0x10000u) {                      // 0042ae0b
                if (tile & 0x80000u) {                  // 0042ae12
                    self->grid[i] = (uint32_t)ftol_5283d0(g_fHexMaxHPFortified_589954) | 0x90000u; // 0042ae19
                } else {
                    self->grid[i] = (uint32_t)ftol_5283d0(g_fHexMaxHPNormal_589950) | 0x10000u;    // 0042ae2d
                }
            } else {
                self->grid[i] = 0;                                                        // 0042ae41
            }
        }

        if (verBits == 0x3f800000u) {                   // 0042ae58: v1.0 defaults
            self->legacyTier20 = 0;                     // MOV [EBP+0x20],0 0042ae6e
            self->legacyBudget44 = 0;                   // MOV [EBP+0x44],0 0042ae71
            std::strncpy(self->legacyName24, g_pszNoName_546300, 0x20); // 0042ae68/74
        }

        // 0042ae7c-aec5: legacy -> active header block. All dword moves verbatim;
        // tech_level/unit_count take only the LOW BYTE of their legacy dword
        // (MOV CL,[EBP+0x20] / MOV AL,[EBP+0x1c]); name = 8 x MOVSD (32 bytes).
        self->stat_height = self->legacyTech08;                       // [08]->[a0]
        self->stat_crew   = self->legacyCrew10;                       // [10]->[a8]
        self->stat_power  = self->legacyPower0c;                      // [0c]->[a4]
        self->tech_level  = (uint8_t)self->legacyTier20;              // byte -> [b1]
        self->stat_energy = self->legacyEnergy14;                     // [14]->[ac]
        self->unit_count  = (uint8_t)self->legacyCount1c;             // byte -> [b0]
        memcpy(self->name, self->legacyName24, 32);                   // 0042aebd-c3
        self->remainingBudget_d2 = self->legacyBudget44;              // [44]->[d2]
    } else {
        return 0;                                                     // 0042ac7a
    }

    // 0042aecb-af32 (both paths): (re)allocate the record array - size =
    // (int)(int8_t)unit_count * 0xa0 (MOVSX at 0042aecb, the FIRST allocation for
    // both Init-created and legacy-created objects here) - then deserialize each
    // record: thiscall ECX = rec, stack (stream, version float); a zero result
    // aborts with 0; count <= 0 skips the loop and returns 1.
    self->sub_buffer = Mem_Alloc(
        (size_t)(int)(int8_t)self->unit_count * sizeof(FortUnitRecord));
    for (int i = 0; i < (int)(int8_t)self->unit_count; ++i) {
        FortUnitRecord *rec = (FortUnitRecord *)self->sub_buffer + i;
        if (!CFortFileUnitRecord_Deserialize(rec, file, self->version)) {
            return 0;                                                 // 0042af21
        }
    }
    return 1;                                                         // 0042af17/af2e
#undef STREAM_READ
}

// Cost cascades of the FortFile_Validate jump tables 0x0042b21c/0x0042b240
// (0042b047-b06a) - levels < 2 or > 8 (and negative as UNSIGNED above) cost 0.
static int FortFile_TechCost(int lvl)
{
    int cost = 0;
    switch (lvl) {
    case 8: cost  = 70000; /* fallthrough */
    case 7: cost += 50000; /* fallthrough */
    case 6: cost += 35000; /* fallthrough */
    case 5: cost += 20000; /* fallthrough */
    case 4: cost += 10000; /* fallthrough */
    case 3: cost +=  9000; /* fallthrough */
    case 2: cost +=  6000; break;
    default: break;
    }
    return cost;
}
// Same for the citadel-core jump tables 0x0042b264/0x0042b278 (0042b149-b158).
static int FortFile_CoreCost(int tier)
{
    int cost = 0;
    switch (tier) {
    case 4: cost  = 75000; /* fallthrough */
    case 3: cost += 45000; /* fallthrough */
    case 2: cost += 35000; /* fallthrough */
    case 1: cost += 30000; break;
    default: break;
    }
    return cost;
}

// 0x0042b290 / 0x0042b540 (rebuilt below; names per the M092 reply / digest:1298)
int __attribute__((thiscall)) CFortFileSerializer_ValidateTileConnectivityAndCost(FortFileData *self, int *ioBudget);
void __attribute__((thiscall)) CFortFileSerializer_ResetToMinimalDefaultFort(FortFileData *self);

// ============================================================================
// 0x0042af40: FortFile_Validate
// __thiscall(ECX = FortFileData*, stack (p1 bResetBranch, p2 bSkipMinimalReset,
// p3 bUseMultiplayerTechOverride), RET 0xc) -> int "modified" flag.
// NOT self-testable (calls into 0x0042bbf0 + heap records) -> ASM-CHECKED IN
// FULL this session (body 0x0042af40..0x0042b217, size 732).
// ============================================================================
int __thiscall FortFile_Validate(FortFileData *self, int p1, int p2, int p3)
{
    int modified = 0;                                   // [ESP+0x10]

    // 0042af48-6f: budget tier must be in [0..5] SIGNED, else 4 + modified
    int8_t tier = (int8_t)self->tech_level;             // MOV AL,[EBX+0xb1]
    if (tier < 0 || tier > 5) {
        self->tech_level = 4;
        modified = 1;
    }
    int budget = g_anBudgetTable_546340[(int)(int8_t)self->tech_level]; // 0042af76-81

    // Gate for the multiplayer tech override (re-tested at 0042af88, 0042b000 and
    // 0042b0c6): p3 != 0 && g_nGameType_5b9a1c == 1 && g_dword_574b88 == 0.
    const int mpGate = (p3 != 0 && g_nGameType_5b9a1c == 1 && g_dword_574b88 == 0);
    const int biomeIdx = (int)(int16_t)g_wCurrentBiomeId;             // MOV DI 0042aff9

    // 0042af88-afeb: tech range test. x87 semantics (memory rule): the "< min"
    // FCOMP's C0 counts NaN as below -> NaN also defaults to 4.0f, so mirror with
    // "!(tech >= min)" instead of "tech < min".
    float tech = self->stat_height;
    if (mpGate) {
        if (!(tech >= k_fTechMinMP_53bd10) || tech > k_fTechMax_53bd18) {
            modified = 1;
            self->stat_height = 4.0f;                   // MOV [EBX+0xa0],0x40800000
        }
    } else {
        if (!(tech >= k_fTechMin_53bd14) || tech > k_fTechMax_53bd18) {
            modified = 1;
            self->stat_height = 4.0f;
        }
    }

    // 0042aff9-b035: tech LEVEL = _ftol((mp ? biomeTech[biomeIdx] : stat_height)
    // - k_fTechBase_53bd1c); FLD dword + FSUB mem + CALL 0x005283d0 verbatim.
    float techFloat = mpGate ? g_pBiomeTech_56d680[biomeIdx * 6] : self->stat_height;
    // M143k #32: the difference is NOT rounded to float before the truncation. The asm
    // selects ST(0) with `FLD dword ptr [ECX*0x8 + 0x56d680]` (0x0042b01b) or
    // `FLD dword ptr [EBX + 0xa0]` (0x0042b024), then 0x0042b02a
    // `FSUB dword ptr [0x0053bd1c]` and 0x0042b030 `CALL 0x005283d0` with no FSTP in
    // between, so __ftol truncates the 80-bit ST value. ftol_5283d0 takes a `float`
    // (it does `flds` of a rounded slot), so pass an `ld` expression to x87_ftol instead.
    int techLevel = x87_ftol((ld)techFloat - (ld)k_fTechBase_53bd1c);
    int techCost = FortFile_TechCost(techLevel);        // 0042b037-70

    // 0042b070-b8: step tech down until affordable (jump table 0x0042b240)
    if (techCost >= budget) {
        modified = 1;
        do {
            --techLevel;
            techCost = FortFile_TechCost(techLevel);
        } while (techCost >= budget);
    }
    budget -= techCost;                                 // 0042b0bc

    // 0042b0be-f7: store the level back. MP: MOV EAX,[0x56d680+24*biome] /
    // MOV [EBX+0xa0],EAX - a DWORD copy (float assignment could quiet an sNaN);
    // otherwise FILD/FSTP of the int level.
    if (mpGate) {
        uint32_t tbits = *(const uint32_t *)(g_pBiomeTech_56d680 + biomeIdx * 6);
        memcpy(&self->stat_height, &tbits, sizeof(tbits));
    } else {
        self->stat_height = (float)techLevel;
    }

    // 0042b0f7-0x0042b217: find the citadel record (unitType93 in [8..12] ->
    // tier = type-8). For count < 0 the original loads ESI = budget instead of a
    // tier (TEST EDI / JLE 0042b102 -> 0042b128 MOV ESI,[ESP+0x24]; 0042b12c
    // CMP EDX(0),EDI(neg) JNZ) - reproduced.
    int count = (int)(int8_t)self->unit_count;          // MOVSX 0042b0f7
    int citadelTier;
    if (count < 0) {
        citadelTier = budget;                           // verbatim oddity (see above)
    } else {
        FortUnitRecord *recs = (FortUnitRecord *)self->sub_buffer;
        int idx = 0;
        int t = 0;
        for (; idx < count; ++idx) {                    // 0042b10c-26
            t = (int)recs[idx].unitType93;              // MOVSX word [rec+0x93]
            if (t >= 8 && t <= 12) break;               // 0042b10f-17
        }
        if (idx < count) {
            citadelTier = t - 8;                        // 0042b214 LEA ESI,[EAX-0x8]
        } else {
            citadelTier = 0;                            // 0042b139 XOR ESI,ESI
            modified = 1;                               // 0042b135
        }
    }

    // 0042b13b-8a: citadel core cost + step-down (jump tables 0x0042b264/0x0042b278)
    int coreCost = FortFile_CoreCost(citadelTier);
    if (coreCost >= budget) {
        modified = 1;
        do {
            --citadelTier;
            coreCost = FortFile_CoreCost(citadelTier);
        } while (coreCost >= budget);
    }
    budget -= coreCost;                                 // 0042b18f

    // 0042b18c-a7: max fortress radius = dword at 0x00577df8 + citadelTier*0x268
    // (LEA chain = tier*77 then [EAX*8+disp]; MOV/MOV dword copy).
    uint32_t rbits = *(const uint32_t *)((uintptr_t)0x00577df8u +
                                         (uint32_t)(citadelTier * 0x268));
    memcpy(&self->maxRadius_41d8, &rbits, sizeof(rbits));

    // 0042b1ad-b8: tile connectivity pass, budget by reference (PUSH EDX @0042b19b)
    if (CFortFileSerializer_ValidateTileConnectivityAndCost(self, &budget) != 0) {
        modified = 1;
    }

    // 0042b1bc-cd: component placement audit (tier, &budget), still original code
    if (CFortFileSerializer_ValidateAndPlaceComponents(self, citadelTier, &budget) != 0) {
        modified = 1;
    }

    self->remainingBudget_d2 = budget;                  // 0042b1d1-db

    // 0042b1e1-0x0042b211: p1 selects the tail; inside it, modified && !p2 resets
    // the whole fortress to the 7-hex default (CALL 0x0042b540 at 0x0042b203).
    if (p1 != 0 && modified != 0 && p2 == 0) {
        CFortFileSerializer_ResetToMinimalDefaultFort(self);
    }
    return modified;
}

// 0x0042b6e0 (rebuilt below)
void __attribute__((thiscall)) CFortFileSerializer_FloodFillAdjacentTiles(FortFileData *self, const int *coord);

// ============================================================================
// 0x0042b290: CFortFileSerializer_ValidateTileConnectivityAndCost
// __thiscall(ECX = FortFileData*, stack int* ioBudget, RET 4) -> "modified".
// Grid/mask convention: 2D [coord[0]][coord[1]] = flat coord[0]*32+coord[1]
// (the [16][16] slot is +0x2a18 for neighborMask - digest:1298 / RE_NOTES:19376,
// which the 0x0042b4ff test below matches).
// SELF-TESTED (st_d3dapp.cpp, 100 random cases) - NOT re-read against asm.
// ============================================================================
int __attribute__((thiscall)) CFortFileSerializer_ValidateTileConnectivityAndCost(FortFileData *self, int *ioBudget)
{
    int modified = 0;

    // 0042b293-2c8: fortified tile cost = cCrystal * 9 + cOre * 4 + cEnergy
    // (P092h; verified by the differential self-test)
    int cOre = (int)g_fHexCostFortified0_5898fc;
    int cEnergy = (int)g_fHexCostFortified1_589900;
    int cCrystal = (int)g_fHexCostFortified2_589904;
    int fortifiedTileCost = cCrystal * 9 + cOre * 4 + cEnergy;

    // 0042b2ca-2fc: back up the grid, clear grid + neighborMask
    for (int i = 0; i < 32 * 32; ++i) {
        self->gridSaved[i] = self->grid[i];
        self->grid[i] = 0;
        self->neighborMask[i] = 0;
    }

    // 0042b2fe-318: the core anchor tile (16,16) must exist in the saved grid
    int coord[2] = {16, 16};
    if ((self->gridSaved[16 * 32 + 16] & 0x10000u) == 0) {
        modified = 1;
    }

    // 0042b320-3a5: place the anchor; its 6-way neighbour-presence mask via the
    // 0x0042bb50 helper (byte result, shifted by direction)
    self->grid[16 * 32 + 16] = 0x10000u;
    uint8_t mask = CFortFileSerializer_HasNeighborTileInDirection(self, coord, 0);
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 1) << 1);
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 2) << 2);
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 3) << 3);
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 4) << 4);
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 5) << 5);
    self->neighborMask[coord[0] * 32 + coord[1]] = (int)(int8_t)mask;

    // 0042b3ac-3bd: tell the 6 neighbours about the anchor (0x0042ba20)
    for (int dir = 0; dir < 6; ++dir) {
        CFortFileSerializer_UpdateNeighborAdjacencyMask(self, coord, dir);
    }

    // 0042b3bf-419: repeat whole-grid passes while any pass connects a tile
    // (0x0042b780); leftover disconnected tiles are only remembered here
    int anyDisconnected;
    uint32_t anyConnected;
    do {
        anyDisconnected = 0;
        anyConnected = 0;
        for (coord[1] = 0; coord[1] < 32; ++coord[1]) {
            for (coord[0] = 0; coord[0] < 32; ++coord[0]) {
                if ((self->gridSaved[coord[0] * 32 + coord[1]] & 0x10000u) != 0 &&
                    (self->grid[coord[0] * 32 + coord[1]] & 0x10000u) == 0) {
                    anyDisconnected = 1;
                    anyConnected |= CFortFileSerializer_TryConnectHexTile(self, coord);
                }
            }
        }
    } while (anyConnected != 0);

    // 0042b41b-41f: a tile that stayed disconnected after the last pass -> modified
    if (anyDisconnected != 0) {
        modified = 1;
    }

    // 0042b427-4f9: per connected tile: keep fortification if the anchor is not
    // this tile and the budget covers it (else modified); junction tile (0x100000)
    // is granted unless the adjacency-mask row in g_abHexJunctionTable rejects it
    for (coord[1] = 0; coord[1] < 32; ++coord[1]) {
        for (coord[0] = 0; coord[0] < 32; ++coord[0]) {
            int idx = coord[0] * 32 + coord[1];
            uint32_t tile = self->grid[idx];
            if (tile & 0x10000u) {
                if (self->gridSaved[idx] & 0x80000u) {
                    if ((coord[0] == 16 && coord[1] == 16) || *ioBudget < fortifiedTileCost) {
                        modified = 1;
                    } else {
                        self->grid[idx] = tile | 0x80000u;
                        *ioBudget -= fortifiedTileCost;
                    }
                }
                if (self->gridSaved[idx] & 0x100000u) {
                    int adjMask = self->neighborMask[idx];
                    if ((g_abHexJunctionTable[adjMask * 2] & 0x80u) == 0) {
                        self->grid[idx] |= 0x100000u;
                    } else {
                        modified = 1;
                    }
                }
            }
        }
    }

    // 0042b4ff-531 (V092-verified, RE_NOTES:19376): if the anchor ended up with an
    // empty neighbour mask, connect its 6 hexes unconditionally and return 1;
    // else return the modified flag. Both exits: ADD ESP,0x10 / RET 4.
    if (self->neighborMask[16 * 32 + 16] == 0) {
        coord[0] = 16;
        coord[1] = 16;
        CFortFileSerializer_FloodFillAdjacentTiles(self, coord);
        return 1;
    }
    return modified;
}

// ============================================================================
// 0x0042b540: CFortFileSerializer_ResetToMinimalDefaultFort
// __thiscall(ECX = FortFileData*, RET 0). NOT self-testable (Mem_Free/Mem_Alloc)
// -> ASM-CHECKED IN FULL this session (body 0x0042b540..0x0042b6d0, size 401).
// The original reuses its two loop-counter slots [ESP+0xc]/[ESP+0x10] as the
// coord[2] array; the coord[0]-major indexing (SHL EDX,5; ADD EDX,coord[1] at
// 0x0042b620-26) pins the [x][y] convention used throughout.
// ============================================================================
void __attribute__((thiscall)) CFortFileSerializer_ResetToMinimalDefaultFort(FortFileData *self)
{
    // 0042b54e-592: zero grid + neighborMask (mask1/mask2 keep their values)
    for (int i = 0; i < 32 * 32; ++i) {
        self->grid[i] = 0;
        self->neighborMask[i] = 0;
    }

    // 0042b5a1: anchor tile grid[16*32+16] = 0x10000 (written before the calls)
    self->grid[16 * 32 + 16] = 0x10000u;
    int coord[2];
    coord[0] = 16;                                      // 0042b5ab / b5af
    coord[1] = 16;

    // 0042b5a1-628: 6-way neighbour mask, same shape as the 0x0042b290 anchor
    uint8_t mask = CFortFileSerializer_HasNeighborTileInDirection(self, coord, 0); // MOV BL,AL
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 1) << 1);
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 2) << 2);
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 3) << 3);
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 4) << 4);
    mask |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 5) << 5);
    self->neighborMask[coord[0] * 32 + coord[1]] = (int)(int8_t)mask;  // MOVSX 0042b623

    // 0042b62f-640: adjacency update for all 6 directions (0x0042ba20)
    for (int dir = 0; dir < 6; ++dir) {
        CFortFileSerializer_UpdateNeighborAdjacencyMask(self, coord, dir);
    }

    // 0042b642-49: connect all 6 neighbours (0x0042b6e0)
    CFortFileSerializer_FloodFillAdjacentTiles(self, coord);

    // 0042b64e-675: tier 0, budget = caps[0], tech 1.0f, ONE record: the
    // tier-0 citadel (type 8) at (16,16); the old record array is freed AFTER
    // the header stores (PUSH EAX loads [ESI] first at 0042b64e)
    self->tech_level = 0;                               // b650: [ESI+0xb1]=0
    self->remainingBudget_d2 = g_anBudgetTable_546340[0]; // b657-5e
    self->stat_height = 1.0f;                           // b664: [ESI+0xa0]=1.0f
    self->unit_count = 1;                               // b66e: [ESI+0xb0]=1
    Mem_Free(self->sub_buffer);                         // b65d/b675 CALL 0x00523220
    self->sub_buffer = Mem_Alloc(sizeof(FortUnitRecord)); // b67d-87 PUSH 0xa0
    FortUnitRecord *rec = (FortUnitRecord *)self->sub_buffer;
    rec->facing90   = 0;                                // b689
    rec->hexX91     = 16;                               // b695: 0x10
    rec->hexY92     = 16;                               // b69e: 0x10
    rec->unitType93 = 8;                                // b6a9: core tier 0
    std::strncpy(rec->code95, g_ppszDefaultCitadelCode_577cd0, 8); // b6b4-c7
}

// ============================================================================
// 0x0042b6e0: CFortFileSerializer_FloodFillAdjacentTiles
// __thiscall(ECX = FortFileData*, stack const int* coord, RET 4).
// NOT self-testable (callee 0x0042b780 unreversed) -> ASM-CHECKED IN FULL this
// session (body 0x0042b6e0..0x0042b760, size 131). Jump table 0x0042b764;
// TEST BL,DL is bit0 of coord[1] (odd/even row). Offsets from the case labels:
//   dir0 dx=-1      dir1 dy=-1,dx=-1 even row   dir2 dy=-1,dx=1 odd row
//   dir3 dx=+1      dir4 dy=+1,dx=-1 even row   dir5 dy=+1,dx=1 odd row
// (this is the "odd-r" layout with the parity of the SECOND coord).
// ============================================================================
void __attribute__((thiscall)) CFortFileSerializer_FloodFillAdjacentTiles(FortFileData *self, const int *coord)
{
    for (int dir = 0; dir < 6; ++dir) {
        int dx = 0;
        int dy = 0;
        const int rowOdd = coord[1] & 1;                // MOV DL,[ESI+4]; TEST BL,DL
        switch (dir) {
        case 0:                                        // caseD_0 0042b728
            dx = -1;
            break;
        case 1:                                        // caseD_1 0042b704-0e
            dy = -1;
            if (!rowOdd) dx = -1;
            break;
        case 2:                                        // caseD_2 0042b713-1d -> caseD_3
            dy = -1;
            if (rowOdd) dx = 1;
            break;
        case 3:                                        // caseD_3 0042b736
            dx = 1;
            break;
        case 4:                                        // caseD_4 0042b71f-26 -> caseD_0
            dy = 1;
            if (!rowOdd) dx = -1;
            break;
        case 5:                                        // caseD_5 0042b72d-34 -> caseD_3
            dy = 1;
            if (rowOdd) dx = 1;
            break;
        default:
            break;
        }
        int neighbor[2];                                // [ESP+0x10] pair 0042b73a-45
        neighbor[0] = coord[0] + dx;                    // ADD ECX,[ESI] 0042b738
        neighbor[1] = coord[1] + dy;                    // ADD EAX,[ESI+4] 0042b741
        CFortFileSerializer_TryConnectHexTile(self, neighbor); // CALL 0x0042b780
    }
}

// ============================================================================
// 0x0042b780: CFortFileSerializer_TryConnectHexTile
// __thiscall(ECX = FortFileData*, stack const int* coord, RET 4) -> 1 when the
// disconnected tile was connected. SELF-TESTED (st_d3dapp.cpp, 300 cases) - body
// not re-read against asm per the chunk rule.
// Flat index coord[0]*32 + coord[1] throughout (V093: "integrate at I106 with a
// flat member/index to silence -Warray-bounds"; layout-correct 1024-dword array).
// QUIRK (V093-confirmed): the dir4/dir5 vectors here are the INVERTED pair of
// 0x0042ba20/0x0042bb50 - reproduced per function, do not "fix".
// ============================================================================
uint32_t __attribute__((thiscall)) CFortFileSerializer_TryConnectHexTile(FortFileData *self, const int *coord)
{
    const int x = coord[0];
    const int y = coord[1];
    const int idx = (x << 5) + y;

    // 0042b797: only tiles already carrying a neighbour mask can connect
    if (self->neighborMask[idx] == 0) {
        return 0;
    }
    // 0042b7a6-15: FLD grid[idx], FCOMP maxRadius_41d8, FNSTSW, TEST AH,0x41,
    // JZ 0x0042b9f0: exit ONLY when AH&0x41 == 0, i.e. ordered AND dist > max.
    // NaN sets C3|C0 (AH&0x41 == 0x41) so the asm CONTINUES on NaN (M144-12:
    // the old !(<=) form rejected NaN - wrong polarity, review row t3_s0587).
    if (g_pHexDistanceGrid_5bc4f0[idx] > self->maxRadius_41d8) {
        return 0;
    }

    // 0042b7be: pre-mark the candidate tile, then walk the six neighbours
    self->grid[idx] |= 0x10000u;

    int dir = 0;
    do {
        int dx = 0;
        int dy = 0;
        // 0042b7dc switch; dir4 = dx-1 on EVEN y, dir5 = dx+1 on ODD y (V093;
        // swapped vs the 0x0042ba20/0x0042bb50 arms below - kept per function)
        switch (dir) {
        case 0:                                   // 0042b7e0
            dx = -1;
            break;
        case 1:
            dy = -1;
            if (!(y & 1)) dx = -1;
            break;
        case 2:
            dy = -1;
            if (y & 1) dx = 1;
            break;
        case 3:
            dx = 1;
            break;
        case 4:
            dy = 1;
            if (!(y & 1)) dx = -1;
            break;
        case 5:
            dy = 1;
            if (y & 1) dx = 1;
            break;
        default:
            break;
        }
        int neighbor[2];                          // 0042b822-27
        neighbor[0] = coord[0] + dx;
        neighbor[1] = coord[1] + dy;
        // 0042b82b-5a: in-bounds and inside the radius gate
        if (neighbor[0] >= 0 && neighbor[0] < 0x20 &&
            neighbor[1] >= 0 && neighbor[1] < 0x20) {
            int nIdx = (neighbor[0] << 5) + neighbor[1];
            // 0042b85a-15: same flag shape (JZ 0x0042b913 skips the block only
            // when ordered dist > max); NaN enters the block (M144-12).
            if (!(g_pHexDistanceGrid_5bc4f0[nIdx] > self->maxRadius_41d8)) {
                // 0042b871-8f: the neighbour's 6-way presence mask
                uint8_t m = CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 0);
                m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 1) << 1);
                m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 2) << 2);
                m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 3) << 3);
                m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 4) << 4);
                m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 5) << 5);
                // 0042b8f0-11: free neighbour -> junction rule MOV AX,[EAX*2+0x546358];
                // break unless bit 0x80 set and bit 0x100 clear (V093)
                if ((self->grid[nIdx] & 0x10000u) == 0) {
                    int16_t geo = kHexGeoWords_546358[(int32_t)(int8_t)m];
                    if ((geo & 0x80) == 0 || (geo & 0x100) != 0) {
                        break;
                    }
                }
            }
        }
        ++dir;
    } while (dir < 6);

    // 0042b91d-db: un-mark the candidate; a broken chain leaves it unconnected
    const int origIdx = (coord[0] << 5) + coord[1];
    self->grid[origIdx] &= ~0x10000u;
    if (dir != 6) {
        return 0;
    }

    // 0042b946-cf: connected - set the tile and its own 6-way mask (MOVSX store)
    self->grid[origIdx] |= 0x10000u;
    uint8_t m = CFortFileSerializer_HasNeighborTileInDirection(self, coord, 0);
    m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 1) << 1);
    m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 2) << 2);
    m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 3) << 3);
    m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 4) << 4);
    m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, coord, 5) << 5);
    self->neighborMask[origIdx] = (int)(int8_t)m;

    // 0042b9d2-eb: tell all six neighbours (0x0042ba20)
    for (int d = 0; d < 6; ++d) {
        CFortFileSerializer_UpdateNeighborAdjacencyMask(self, coord, d);
    }
    return 1;
}

// ============================================================================
// 0x0042ba20: CFortFileSerializer_UpdateNeighborAdjacencyMask
// __thiscall(ECX = FortFileData*, stack (const int* coord, int dir), RET 8).
// Recomputes the neighbour tile's presence mask. SELF-TESTED (300 cases) - body
// not re-read against asm. Dir4/dir5 arms here are the NORMAL pair (0x0042b780
// inverts them - V093).
// ============================================================================
void __attribute__((thiscall)) CFortFileSerializer_UpdateNeighborAdjacencyMask(FortFileData *self, const int *coord, int dir)
{
    const int y = coord[1];
    int dx = 0;
    int dy = 0;
    // 0042ba39 switch
    switch (dir) {
    case 0:                                       // 0042ba3f
        dx = -1;
        break;
    case 1:
        dy = -1;
        if (!(y & 1)) dx = -1;
        break;
    case 2:
        dy = -1;
        if (y & 1) dx = 1;
        break;
    case 3:
        dx = 1;
        break;
    case 4:
        dy = 1;
        if (y & 1) dx = 1;
        break;
    case 5:
        dy = 1;
        if (!(y & 1)) dx = -1;
        break;
    default:
        break;
    }
    int neighbor[2];                              // 0042ba73-78
    neighbor[0] = coord[0] + dx;
    neighbor[1] = coord[1] + dy;
    // 0042ba7c-a9: in-bounds -> store the neighbour's presence mask (MOVSX)
    if (neighbor[0] >= 0 && neighbor[0] < 0x20 &&
        neighbor[1] >= 0 && neighbor[1] < 0x20) {
        uint8_t m = CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 0);
        m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 1) << 1);
        m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 2) << 2);
        m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 3) << 3);
        m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 4) << 4);
        m |= (uint8_t)(CFortFileSerializer_HasNeighborTileInDirection(self, neighbor, 5) << 5);
        self->neighborMask[(neighbor[0] << 5) + neighbor[1]] = (int)(int8_t)m;
    }
}

// ============================================================================
// 0x0042bb50: CFortFileSerializer_HasNeighborTileInDirection
// __thiscall(ECX = FortFileData*, stack (const int* coord, int dir), RET 8) ->
// byte 1 when the neighbour in that direction carries the tile bit 0x10000.
// SELF-TESTED (300 cases) - body not re-read against asm. Same dir table as
// 0x0042ba20 (dir4/dir5 NOT inverted here; V093).
// ============================================================================
uint8_t __attribute__((thiscall)) CFortFileSerializer_HasNeighborTileInDirection(FortFileData *self, const int *coord, int dir)
{
    const int y = coord[1];
    int dx = 0;
    int dy = 0;
    // 0042bb69 switch
    switch (dir) {
    case 0:                                       // 0042bb6f
        dx = -1;
        break;
    case 1:
        dy = -1;
        if (!(y & 1)) dx = -1;
        break;
    case 2:
        dy = -1;
        if (y & 1) dx = 1;
        break;
    case 3:
        dx = 1;
        break;
    case 4:
        dy = 1;
        if (y & 1) dx = 1;
        break;
    case 5:
        dy = 1;
        if (!(y & 1)) dx = -1;
        break;
    default:
        break;
    }
    const int nx = coord[0] + dx;                 // 0042bba4-9b
    const int ny = coord[1] + dy;
    if (nx >= 0 && nx < 0x20 && ny >= 0 && ny < 0x20) {
        if (self->grid[(nx << 5) + ny] & 0x10000u) {
            return 1;
        }
    }
    return 0;
}

// ============================================================================
// 0x0042bbf0: CFortFileSerializer_ValidateAndPlaceComponents
// __thiscall(ECX = FortFileData*, stack (int citadelIdx, int* ioBudget), RET 8)
// -> hadInvalid. NOT self-testable (Mem_Alloc/Mem_Free of the FortUnitRecord
// array on the CRT heap) -> ASM-CHECKED IN FULL this session (body
// 0x0042bbf0..0x0042bf03, size 790). Semantics kept (all seen in the asm):
//  - cost = ftol(f[+0x18])*9 + ftol(f[+0x10])*4 + ftol(f[+0x14]): three FLD
//    dwords + CALL 0x005283d0 at 0042bcd5-ff (V093);
//  - placement FAILURE still subtracts the cost from *ioBudget (0042bdd6/89);
//  - tech gate 0042bd45-6b: x87 FCOMP is CMP-style - ok only when
//    stat_height STRICTLY > reqTech (TEST AH,0x41 == 0), else the 11.0f escape
//    bits 0x41300000, else skip the whole gate when g_nGameType_5b9a1c == 1;
//  - citadel types 8..0xc skip validation entirely (flag stays 0 -> record
//    dropped from the compacted array), typeId == -1 marks invalid
//    (0042bcb2-e4); count > 0x40 SIGNED marks invalid (0042bc7c-84);
//  - unit_count = (byte)validCount stored BEFORE Mem_Free of the old array
//    (0042bee2-ed).
// ============================================================================
int __attribute__((thiscall)) CFortFileSerializer_ValidateAndPlaceComponents(FortFileData *self, int citadelIdx, int *ioBudget)
{
    int hadInvalid = 0;
    int validFlags[64];                                 // [ESP+0x3c] REP STOSD
    memset(validFlags, 0, sizeof(validFlags));

    // 0042bbf6-35: clear occupancy (+0x31d8; the [col]+i*0x80 walk covers all
    // 1024 dwords)
    for (int i = 0; i < 32 * 32; ++i) {
        self->occupancy[i] = 0;
    }

    // 0042bc37-6c: place the citadel core at (16,16), orientation 0
    int centerCoord[2] = { 0x10, 0x10 };
    const uint8_t *citadelEntry = g_citadelRecordBlock_577cc8 + citadelIdx * 0x268;
    CFortFileSerializer_TryPlaceComponentFootprint(self, centerCoord, 0, citadelEntry);

    int validCount = 1;
    int count = (int)(int8_t)self->unit_count;          // MOVSX 0042bc71/bdf6
    if (count > 0x40) {
        hadInvalid = 1;                                 // 0042bc7c-84
    }
    if (count > 0) {                                    // 0042bc88-8e
        for (int idx = 0; idx < count; ++idx) {
            const uint8_t *recPtr = (const uint8_t *)self->sub_buffer + idx * 0xa0;
            int16_t typeId = *(const int16_t *)(recPtr + 0x93);   // MOVSX 0042bcaa
            if (typeId < 8 || typeId > 0xc) {           // 0042bcb2-ba
                if (typeId == -1) {
                    hadInvalid = 1;                     // 0042bcc0-e4
                } else {
                    const uint8_t *typeEntry = g_unitRecordBlock_576988 +
                                               (int32_t)typeId * 0x268;
                    int c0 = ftol_5283d0(*(const float *)(typeEntry + 0x18));
                    int c1 = ftol_5283d0(*(const float *)(typeEntry + 0x10));
                    int c2 = ftol_5283d0(*(const float *)(typeEntry + 0x14));
                    int cost = c0 * 9 + c1 * 4 + c2;    // 0042bce6-ff
                    if (*ioBudget < cost) {
                        hadInvalid = 1;                 // 0042bd0d-0f
                    } else {
                        int catMask = (int)g_pFootprintRotationMask_565de0[
                                          (int32_t)(int8_t)typeEntry[0x3c]]; // bd15
                        int orient = (int)(int8_t)recPtr[0x90];             // bd1c
                        if ((g_adwBitMask_558ef8[orient] & (uint32_t)catMask) == 0) {
                            hadInvalid = 1;             // 0042bd2a-31
                        } else if (typeEntry[0x3f] == 0) {
                            hadInvalid = 1;             // 0042bd37-3f
                        } else {
                            bool techOk = false;
                            if (g_nGameType_5b9a1c == 1) {
                                techOk = true;          // 0042bd45-4c
                            } else {
                                float reqTech = *(const float *)(typeEntry + 0x0c);
                                if (reqTech < self->stat_height) {
                                    techOk = true;      // strict >, FCOMP C0
                                } else if (*(const uint32_t *)(typeEntry + 0x0c) == 0x41300000u) {
                                    techOk = true;      // 11.0f escape 0042bd61
                                }
                            }
                            if (!techOk) {
                                hadInvalid = 1;         // 0042bd6b JNZ
                            } else {
                                int uCoord[2];          // [ESP+0x34/38] bd6d-7f
                                uCoord[0] = (int)(int8_t)recPtr[0x91];
                                uCoord[1] = (int)(int8_t)recPtr[0x92];
                                int uOrient = (int)(int8_t)recPtr[0x90];
                                const uint8_t *tEntry = g_unitRecordBlock_576988 +
                                                        (int32_t)typeId * 0x268;
                                if (CFortFileSerializer_TryPlaceComponentFootprint(
                                        self, uCoord, uOrient, tEntry) != 0) {
                                    ++validCount;       // 0042bdbf
                                    validFlags[idx] = 1;
                                    *ioBudget -= cost;
                                } else {
                                    // placement failure STILL subtracts the cost
                                    hadInvalid = 1;     // 0042bdd2-e2
                                    *ioBudget -= cost;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // 0042be2e-87: allocate the compacted array, write record 0 = the core
    FortUnitRecord *oldUnits = (FortUnitRecord *)self->sub_buffer;
    FortUnitRecord *newUnits = (FortUnitRecord *)Mem_Alloc((size_t)validCount * 0xa0);
    self->sub_buffer = newUnits;
    newUnits[0].facing90 = 0;
    newUnits[0].hexX91 = 0x10;
    newUnits[0].hexY92 = 0x10;
    newUnits[0].unitType93 = (int16_t)(citadelIdx + 8); // 0042be4e ADD ESI,8
    CRT_strncpy(newUnits[0].code95,
                *(const char *const *)(citadelEntry + 0x08), 8); // 0042be74-82

    // 0042be90-ed: copy the validated records over, original order, dst slot
    // advances only on a copy (REP MOVSD 0x28 dwords)
    if (count > 0) {
        uint32_t dstOffset = 0xa0;
        for (int idx = 0; idx < count; ++idx) {
            if (validFlags[idx] != 0) {
                memcpy((uint8_t *)newUnits + dstOffset,
                       (const uint8_t *)oldUnits + idx * 0xa0, 0xa0);
                dstOffset += 0xa0;
            }
        }
    }

    // 0042bee2-ed: count first, THEN free the old array
    self->unit_count = (uint8_t)validCount;
    Mem_Free(oldUnits);
    return hadInvalid;
}

// ============================================================================
// 0x0042bf10: CFortFileSerializer_TryPlaceComponentFootprint
// __thiscall(ECX = FortFileData*, stack (const int* coord, int orientation,
// const uint8_t *typeEntry), RET 0xc) -> 1 when the footprint placed.
// SELF-TESTED (st_d3dapp.cpp, 300 cases) - body not re-read against asm per the
// chunk rule; V093 targeted asm slices confirmed the nibble pair layout
// (flag byte at 0x00548678+1+2i like menu.cpp:671, nibbles at +2i), the
// g_acFootprintRotX/Y LUT index ((low+orientation*16)<<4)+high, and the
// sub-footprint bounds bug being UNREACHABLE (0x0042c0cf JGE / 0x0042c0d4 JL
// both continue the loop; only 0x0042c0dd JGE can fail) - the impossible
// chained condition below is the original's verbatim shape, do not "fix".
// ============================================================================
int __attribute__((thiscall)) CFortFileSerializer_TryPlaceComponentFootprint(FortFileData *self, const int *coord, int orientation, const uint8_t *typeEntry)
{
    int16_t modelIdx = *(const int16_t *)(typeEntry + 0x34);   // MOVSX word
    int32_t fpStart = (int32_t)g_FootprintOffsetTable[modelIdx];
    const uint8_t *fpFlagPtr = g_footprintPairTable_548678 + 1 + fpStart * 2;

    // pass 1: bounds + support/terrain + occupancy collision for every hex of
    // the main footprint; returns 0 on the first bad hex
    if (*fpFlagPtr != 0) {
        int32_t rotBase = orientation << 4;
        int32_t y = coord[1];
        int32_t yOdd = y & 1;
        int32_t x = coord[0];
        const uint8_t *curFlag = fpFlagPtr;
        do {
            uint32_t packed = curFlag[-1];              // low nibble dx, high dy
            int32_t low = (int32_t)(packed & 0xf) - 8;
            int32_t high = (int32_t)(packed >> 4) - 8;
            int32_t lutIdx = ((low + rotBase) << 4) + high;
            int32_t dx = (int32_t)g_acFootprintRotX[lutIdx];
            int32_t dy = (int32_t)g_acFootprintRotY[lutIdx];
            if (yOdd != 0 && (dy & 1) != 0) {
                dx++;
            }
            int32_t hx = dx + x;
            int32_t hy = dy + y;
            if (hx < 0 || hx >= 0x20 || hy < 0 || hy >= 0x20) {
                return 0;
            }
            int32_t fIdx = (hx << 5) + hy;              // flat like grid
            if ((*curFlag & 0x40) != 0) {               // support-exempt hex
                if ((self->grid[fIdx] & 0x10000u) != 0) {
                    return 0;
                }
                if (self->occupancy[fIdx] != 0) {
                    return 0;
                }
            } else {
                uint32_t tileVal = self->grid[fIdx];
                if ((tileVal & 0x10000u) == 0) {
                    return 0;
                }
                if (self->occupancy[fIdx] != 0) {
                    return 0;
                }
                if ((tileVal & 0x80000u) != 0) {
                    return 0;
                }
            }
            curFlag += 2;
        } while (*curFlag != 0);
    }

    // sub-footprint pass (type entry +0x229 byte): bounds check is the
    // original's impossible chained condition (0042c0cf/0042c0d4/0042c0dd)
    int8_t subType = *(const int8_t *)(typeEntry + 0x229);
    if (subType != 0) {
        int16_t subModelIdx = g_subFootprintMap_549218[(int32_t)subType * 2];
        int32_t subFpStart = (int32_t)g_FootprintOffsetTable[subModelIdx];
        if (g_footprintPairTable_548678[1 + subFpStart * 2] != 0) {
            int32_t y = coord[1];
            int32_t x = coord[0];
            int32_t rotBase = orientation << 4;
            int32_t yOdd = y & 1;
            const uint8_t *curEntry = g_footprintPairTable_548678 + subFpStart * 2;
            do {
                uint32_t packed = curEntry[0];
                int32_t low = (int32_t)(packed & 0xf) - 8;
                int32_t high = (int32_t)(packed >> 4) - 8;
                int32_t lutIdx = ((low + rotBase) << 4) + high;
                int32_t dx = (int32_t)g_acFootprintRotX[lutIdx];
                int32_t dy = (int32_t)g_acFootprintRotY[lutIdx];
                if (yOdd != 0 && (dy & 1) != 0) {
                    dx++;
                }
                int32_t hy = dy + y;
                int32_t hx = dx + x;
                // verbatim original bug: always false, no OOB exit here (V093)
                if (hx < 0 && hx >= 0x20 && hy < 0 && hy >= 0x20) {
                    return 0;
                }
                curEntry += 2;
            } while (curEntry[1] != 0);
        }
    }

    // pass 2: mark every main-footprint hex occupied (+0x31d8, flat)
    if (g_footprintPairTable_548678[1 + fpStart * 2] != 0) {
        int32_t rotBase = orientation << 4;
        const uint8_t *curEntry = g_footprintPairTable_548678 + fpStart * 2;
        do {
            uint32_t packed = curEntry[0];
            int32_t low = (int32_t)(packed & 0xf) - 8;
            int32_t high = (int32_t)(packed >> 4) - 8;
            int32_t lutIdx = ((low + rotBase) << 4) + high;
            int32_t dx = (int32_t)g_acFootprintRotX[lutIdx];
            int32_t dy = (int32_t)g_acFootprintRotY[lutIdx];
            int32_t y = coord[1];
            if ((y & 1) != 0 && (dy & 1) != 0) {
                dx++;
            }
            int32_t hx = dx + coord[0];
            self->occupancy[(hx << 5) + (dy + y)] = 1;
            curEntry += 2;
        } while (curEntry[1] != 0);
    }

    return 1;
}

// ============================================================================
// 0x0042c180: FortFile_ApplyToFortress (repo-canonical name, this file's header
// block line 12; NOT the prep's CFortFileSerializer_ApplyToFortress)
// __thiscall(ECX = FortFileData*, stack void* fortress, RET 4).
// NOT self-testable (live CFortress, effect spawn, unit instantiation) ->
// ASM-CHECKED IN FULL this session (body 0x0042c180..0x0042c3b5, size 568).
// Field-copy map verified against the asm: +0xa0->fort+0x1d74, +0xa4->1d68,
// +0xa8->1d70, +0xac->1d6c (a8/ac SWAPPED as V093 noted), +0xb1 byte->1d79,
// +0xd2->0x318, name->strncpy(fort+0x2ed,0x20), fort[0x1d78]/[0x30d]=0,
// +0x1c28=10.0f (dword 0x41200000), +0x4ec/4f0/4f4=0. Grid walk: outer col
// +4, inner row +0x80, so source and dest use the SAME flat [x*32+y] index;
// HP rebuild is (v & 0xfe9f0000) + ftol([0x00589950]/[0x00589954]) (both
// branches CALL 0x005283d0 at 0042c279/0042c2f4 - prep's direct cast replaced);
// hexCoord = {x (inner/+0x80 step), y (outer)} - 0042c29b stores EBP then
// 0042c29f stores EAX: hexCoord[2] sits at [ESP+0x28]/[ESP+0x2c] (E-0x8/E-0x4);
// Fortress_SpawnAttachedHexEffect(fort,0x5b,{x,y}) ONLY in the +0x80000
// fortified branch (0042c2cd); then CALL 0x00429b00 (ECX=fort) and per record
// CALL 0x0042c590 (ECX=record, PUSH fort, RET 4) with MOVSX count.
// ============================================================================
void __thiscall FortFile_ApplyToFortress(FortFileData *self, void *fortress)
{
    uint8_t *fort = (uint8_t *)fortress;
    fort[0x1d78] = 0;                                   // 0042c18d
    // DWORD copies (memory rule: float assignment could quiet an sNaN)
    *(uint32_t *)(fort + 0x1d74) = *(const uint32_t *)&self->stat_height;  // a0
    *(uint32_t *)(fort + 0x1d68) = *(const uint32_t *)&self->stat_power;   // a4
    *(uint32_t *)(fort + 0x1d70) = *(const uint32_t *)&self->stat_crew;    // a8
    *(uint32_t *)(fort + 0x1d6c) = *(const uint32_t *)&self->stat_energy;  // ac
    fort[0x1d79] = self->tech_level;                    // 0042c1ca-d0
    *(uint32_t *)(fort + 0x318) = (uint32_t)self->remainingBudget_d2; // d2->318
    CRT_strncpy((char *)(fort + 0x2ed), self->name, 0x20);        // 0042c1e8
    fort[0x30d] = 0;                                    // 0042c206
    *(uint32_t *)(fort + 0x1c28) = 0x41200000u;         // 10.0f dword 0042c20d
    *(float *)(fort + 0x4ec) = 0.0f;                    // 0042c217-23
    *(float *)(fort + 0x4f0) = 0.0f;
    *(float *)(fort + 0x4f4) = 0.0f;

    uint32_t *dstBase = (uint32_t *)(fort + 0x5784);
    for (int y = 0; y < 0x20; ++y) {                    // outer col (+4)
        for (int x = 0; x < 0x20; ++x) {                // inner row (+0x80)
            int idx = (x << 5) + y;
            uint32_t *dst = &dstBase[idx];
            uint32_t tile = self->grid[idx];
            *dst = tile;                                // 0042c24a
            if ((tile & 0x10000u) == 0) {               // 0042c245-4c
                continue;
            }
            if (tile & 0x80000u) {                      // 0042c252-57
                *(float *)(fort + 0x1c28) =
                    g_fFortMassFortified_5898ec + *(float *)(fort + 0x1c28);
                *dst = (tile & 0xfe9f0000u) + (uint32_t)ftol_5283d0(g_fHexMaxHPFortified_589954);
                int hexCoord[2];                        // [ESP+0x28]/[ESP+0x2c] (E-0x8/E-0x4) at 0042c29b-9f
                hexCoord[0] = x;
                hexCoord[1] = y;
                *(float *)(fort + 0x4ec) = g_fHexCostFortified0_5898fc + *(float *)(fort + 0x4ec);
                *(float *)(fort + 0x4f0) = g_fHexCostFortified1_589900 + *(float *)(fort + 0x4f0);
                *(float *)(fort + 0x4f4) = g_fHexCostFortified2_589904 + *(float *)(fort + 0x4f4);
                Fortress_SpawnAttachedHexEffect(fortress, 0x5b, hexCoord); // c2cd
            } else {
                *(float *)(fort + 0x1c28) =
                    g_fFortMassNormal_5898e8 + *(float *)(fort + 0x1c28);
                *dst = (tile & 0xfe9f0000u) + (uint32_t)ftol_5283d0(g_fHexMaxHPNormal_589950);
                *(float *)(fort + 0x4ec) = g_fFortCapNormal0_5898f0 + *(float *)(fort + 0x4ec);
                *(float *)(fort + 0x4f0) = g_fFortCapNormal1_5898f4 + *(float *)(fort + 0x4f0);
                *(float *)(fort + 0x4f4) = g_fFortCapNormal2_5898f8 + *(float *)(fort + 0x4f4);
            }
        }
    }

    CFortress_UpdateMassAndSpeedMultipliers(fortress);  // 0042c37f ECX=fort

    int count = (int)(int8_t)self->unit_count;          // 0042c384 / c39c MOVSX
    if (count > 0) {
        FortUnitRecord *recs = (FortUnitRecord *)self->sub_buffer;
        for (int i = 0; i < count; ++i) {               // 0042c392-ac
            CFortFileUnitRecord_InstantiateOnFortress(recs + i, (CFortress *)fortress);
        }
    }
}

// Hook registrations
RE_REPLACE(0x0042a520, Fortress_SaveFortFile, "asource/fortfile.cpp");
RE_REPLACE(0x0042a610, Fortress_LoadFortFile, "asource/fortfile.cpp");
RE_REPLACE(0x0042a7c0, FortFile_Check, "asource/fortfile.cpp");
RE_REPLACE_SIG(0x0042a910, FortFile_InitFromFortress, "asource/fortfile.cpp", "51538b5c24");
RE_REPLACE_SIG(0x0042ab00, FortFile_Write, "asource/fortfile.cpp", "53558bd956");
RE_REPLACE_SIG(0x0042ac30, FortFile_Read, "asource/fortfile.cpp", "51538b5c24");
RE_REPLACE_SIG(0x0042af40, FortFile_Validate, "asource/fortfile.cpp", "83ec08538b");
RE_REPLACE_SIG(0x0042b290, CFortFileSerializer_ValidateTileConnectivityAndCost, "asource/fortfile.cpp", "83ec10d905");
RE_REPLACE_SIG(0x0042b540, CFortFileSerializer_ResetToMinimalDefaultFort, "asource/fortfile.cpp", "83ec085356");
RE_REPLACE_SIG(0x0042b6e0, CFortFileSerializer_FloodFillAdjacentTiles, "asource/fortfile.cpp", "83ec085355");
// I106 session 544 (M093 tail; b780 shares the 83ec085355 sig with 0x0042b6e0 -
// allowed, cf. a910/ac30 "51538b5c24"):
RE_REPLACE_SIG(0x0042b780, CFortFileSerializer_TryConnectHexTile, "asource/fortfile.cpp", "83ec085355");
RE_REPLACE_SIG(0x0042ba20, CFortFileSerializer_UpdateNeighborAdjacencyMask, "asource/fortfile.cpp", "83ec088b54");
RE_REPLACE_SIG(0x0042bb50, CFortFileSerializer_HasNeighborTileInDirection, "asource/fortfile.cpp", "8b54240453");
RE_REPLACE_SIG(0x0042bbf0, CFortFileSerializer_ValidateAndPlaceComponents, "asource/fortfile.cpp", "81ec2c0100");
RE_REPLACE_SIG(0x0042bf10, CFortFileSerializer_TryPlaceComponentFootprint, "asource/fortfile.cpp", "83ec148b44");
RE_REPLACE_SIG(0x0042c180, FortFile_ApplyToFortress, "asource/fortfile.cpp", "83ec185355");
