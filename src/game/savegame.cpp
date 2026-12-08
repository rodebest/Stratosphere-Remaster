// Rebuilt from strat.exe v1.00: "savegame.cpp" - Savegame serialization, validation & chunk management.
// Original source path: C:\strat\strat\asource\savegame.cpp
//
// Functions rebuilt:
//   - 0x004be140: Savegame_Save (size 1044)
//       Serializes the live game state to disk: opens the output stream, writes savegame chunks
//       (version 1.04f / 0x3f851eb8, chunk 1 header, chunk 11 world state, fortresses, unit lists,
//       parts, chunk 10 grid data, chunk 14 tech/mission data, chunk 15 player name, chunk 16 campaign state,
//       embedded CFD/campaign files, and chunk 0 terminator).
//   - 0x004be5e0: Savegame_Load (size 652)
//       Reads and validates savegame chunks from stream: verifies version 1.04f, reads chunk 1 header (0x44 bytes)
//       into the context buffer, checks and validates expected chunk IDs and element sizes, skipping chunks
//       until chunk 0 (terminator) is reached.
//   - 0x004c6b50: Savegame_WriteEmbeddedFile (size 408)
//       Embeds an external file (e.g. CFD/CFF0..3 or campaign fort) into the save stream as chunk 13 (0x0d):
//       opens file in read mode, reads content into memory, writes 16-byte chunk 13 header, 6-byte metadata
//       (name_len + file_size), filename, and file content.
//   - 0x004c6cf0: Savegame_ExtractEmbeddedFile (size 319)
//       Extracts an embedded file from chunk 13 in the save stream: reads 6-byte metadata (name_len + file_size),
//       reads filename, opens destination file in binary write mode, reads file payload from save stream,
//       writes it to the destination file, and cleans up.
#include "../core/re.h"
#include "strat.h"
#include "projectile.h" // g_pEntityListHead_574c80 / g_SoundMgr_5b78c8 / g_MissionScriptVM_5bdeac / g_pObjListA_5acc40 (via globals.h)
#include "savegame.h"   // CSaveGameManager / CUIWindow / CSavePointerFixupTable + the
                        // SpecialPlacedObjArray8 / UIFontPtrArray typedefs (D7: all the
                        // former savegame.h global defines now live in globals.h)
#include "scriptvm.h"   // CScriptVM (I43: script-VM save records 0x004c0d40 / 0x004c0fe0)
#include <cstring>

namespace {

// Original source path string embedded in strat.exe for VFS logging/diagnostics
static const char s_savegame_src[] = "C:\\strat\\strat\\asource\\savegame.cpp";

// Version magic for savegame chunks: float 1.04f (0x3f851eb8)
static const uint32_t SAVEGAME_VERSION_RAW = 0x3f851eb8;
static const float SAVEGAME_VERSION = 1.04f;

// ============================================================================
// VFS (Virtual File System) and Stream I/O helpers
// ============================================================================
// (g_pFileManager_5eaec0 removed, D7: globals.h g_pFileManager_5eaec0)
typedef void *(__thiscall *VFS_OpenFileFn)(void *vfs, const char *filename, const char *mode,
                                           const char *src_file, int src_line);
typedef void (__thiscall *VFS_CloseFileFn)(void *vfs, void **p_stream);
typedef void (__fastcall *VFS_NotifyReadFn)(void *stream, int count);
typedef void (__fastcall *VFS_NotifyWriteFn)(void *stream, int count);

static int Stream_Write(void *stream, const void *buf, uint32_t size, uint32_t count = 1)
{
    if (!stream)
        return 0;
    auto vtable = *(void ***)stream;
    typedef int (__thiscall *WriteFn)(void *stream, const void *buf, uint32_t size, uint32_t count);
    auto write_fn = (WriteFn)vtable[0x2c / 4];
    int written = write_fn(stream, buf, size, count);
    auto notify_fn = RE_FUNC(VFS_NotifyWriteFn, 0x004de2c0);
    notify_fn(stream, written);
    return written;
}

static int Stream_Read(void *stream, void *buf, uint32_t size, uint32_t count = 1)
{
    if (!stream)
        return 0;
    auto vtable = *(void ***)stream;
    typedef int (__thiscall *ReadFn)(void *stream, void *buf, uint32_t size, uint32_t count);
    auto read_fn = (ReadFn)vtable[0x20 / 4];
    int read_count = read_fn(stream, buf, size, count);
    auto notify_fn = RE_FUNC(VFS_NotifyReadFn, 0x004de290);
    notify_fn(stream, read_count);
    return read_count;
}

static int Stream_Seek(void *stream, int offset, int origin)
{
    if (!stream)
        return -1;
    auto vtable = *(void ***)stream;
    typedef int (__thiscall *SeekFn)(void *stream, int offset, int origin);
    auto seek_fn = (SeekFn)vtable[0x10 / 4];
    return seek_fn(stream, offset, origin);
}

static int Stream_Tell(void *stream)
{
    if (!stream)
        return -1;
    auto vtable = *(void ***)stream;
    typedef int (__thiscall *TellFn)(void *stream);
    auto tell_fn = (TellFn)vtable[0x0c / 4];
    return tell_fn(stream);
}

// World editor layer-walk helpers used by CSaveGameManager_AssignSequentialSaveIds
// (call sites 0x004beb07-0c / 0x004beb25-2e, ECX=6, EDX=&layerIdx). Canonical convention
// from scriptvm.cpp:2202-2230 (asm sessions 156 + 174): 0x004578f0 is fastcall
// ECX=filter, EDX=&layer counter, RET 0; 0x00457930 adds ONE pushed arg that the CALLEE
// pops (every exit RET 4) - a plain fastcall prototype would double-pop at the caller,
// so the second one is a naked stub.
#define WorldEditor_GetFirstObjectInLayers \
    RE_FUNC(CEditorPlacedObject *(__attribute__((fastcall)) *)(int32_t filterMode, \
                                                               int32_t *pLayerIdx), \
            0x004578f0)
__attribute__((naked)) static CEditorPlacedObject *WorldEditor_GetNextObjectInLayers(
    int32_t filterMode, int32_t *pLayerIdx, CEditorPlacedObject *pCur)
{
    (void)filterMode; (void)pLayerIdx; (void)pCur;
#ifdef STRAT_STANDALONE
    // M127i-1: no operand in a naked function: GCC loaded the target into EDX
    // and "movl 8(%esp), %edx" overwrote it, so the call went to &layerIdx
    // (crash on every save). Load the generated pointer by symbol instead: nm
    // build/strat_re.exe "R _strat_re_callee_0x00457930" (world_editor.cpp hook).
    // No operands -> basic asm, single % like the proxy body below.
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // filterMode (0x004beb29 MOV ECX,6)
        "movl 8(%esp), %edx\n\t"      // &layerIdx  (0x004beb25 LEA EDX,[ESP+0x20])
        "pushl 12(%esp)\n\t"          // pCur       (0x004beb19 PUSH EAX)
        "movl _strat_re_callee_0x00457930, %eax\n\t"
        "call *%eax\n\t"              // RET 4 at every exit: pops the pushed pCur
        "ret\n\t");
#else
    __asm__ volatile(
        "movl 4(%esp), %ecx\n\t"      // filterMode (0x004beb29 MOV ECX,6)
        "movl 8(%esp), %edx\n\t"      // &layerIdx  (0x004beb25 LEA EDX,[ESP+0x20])
        "pushl 12(%esp)\n\t"          // pCur       (0x004beb19 PUSH EAX)
        "movl $0x00457930, %eax\n\t"  // absolute target: a rel32 "call 0x.." breaks when ASLR rebases the DLL (W11 s5)
        "call *%eax\n\t"         // RET 4 at every exit: pops the pushed pCur
        "ret\n\t");
#endif
}

// timeGetTime IAT slot (cursor.h:177 imp_timeGetTime; call site 0x004be9c1 CALL [0x006007b0])
typedef uint32_t (__stdcall *RE_TimeGetTimeFn)(void);
#define g_pfnTimeGetTime_6007b0 timeGetTime
#include <mmsystem.h>   // M126a: declaration for the direct timeGetTime call
#include "x87.h"   // M142e: x87_ftol mirrors CALL 0x005283d0

// (D7: g_abSlotStates_5b6ea8 / g_nHudScriptIndex_5b6f58 (the old g_wHudIndex_5b6f58,
// loaded as a WORD here at 0x004be9a7 from a DWORD slot) and the pause-aware clock
// triple g_ClockPauseCount_5bd960/5bd964/5bd968 all live in globals.h now.)

} // anonymous namespace

// ============================================================================
// 0x004be140: Savegame_Save (size 1044)
// Calling convention: __thiscall, ECX = this (SavegameContext / 0x74-byte buffer)
// Arg1 (stack): const char *filename
// ============================================================================
uint8_t __thiscall Savegame_Save(void *this_ptr, const char *filename)
{
    // 0x004be146 MOV EAX,[ESP+0x52c] then the open CALL 0x004dbcf0 at 0x004be168:
    // the original never tests this_ptr or filename (audit A932a - entry guard
    // removed). Only the open result is checked (0x004be16f TEST EBP,EBP).
    void *vfs = g_pFileManager_5eaec0;
    auto open_fn = RE_FUNC(VFS_OpenFileFn, 0x004dbcf0);
    auto close_fn = RE_FUNC(VFS_CloseFileFn, 0x004dbd80);

    // Open savegame file for binary writing
    void *stream = open_fn(vfs, filename, "wb", s_savegame_src, 0x2c);
    if (!stream)
        return 0;

    // 1. Index all world objects and populate context metadata
    auto index_fn = RE_FUNC(void (__thiscall *)(void *), 0x004bea40);
    index_fn(this_ptr);

    // 2. Write Chunk 1: Savegame Header (0x44 bytes)
    auto write_header_fn = RE_FUNC(bool (__thiscall *)(void *, void *), 0x004be8b0);
    bool ok = write_header_fn(this_ptr, stream);

    if (ok) {
        // 3. Write Chunk 11 (0x0b): World state (size 0x12e1)
        SavegameChunkHeader hdr11;
        hdr11.version = SAVEGAME_VERSION;
        hdr11.id = 11;
        hdr11.count = 1;
        hdr11.size = 0x12e1;

        int written = Stream_Write(stream, &hdr11, sizeof(hdr11), 1);
        if (written == 0)
            ok = false;

        // 0x004be1e4 CALL 0x00523420 (Mem_Alloc), result NOT checked:
        // 0x004be1ef reloads [0x005bdeac], 0x004be1f5 CALL 0x004c0fe0 with it,
        // and the free at 0x004be214 is unconditional (audit A932a).
        void *world_buf = Mem_Alloc(0x12e1);
        // 0x005bdeac is THE mission CScriptVM (scriptvm.h); 0x004c0fe0 is
        // CScriptVM_SerializeMissionScriptToRecord (rebuilt in I43 below - this
        // RE_FUNC site hits the hook). Chunk 11 = its 0x12e1-byte record.
        void *world = g_MissionScriptVM_5bdeac;
        auto prep_world_fn = RE_FUNC(void (__thiscall *)(void *, void *), 0x004c0fe0);
        prep_world_fn(world, world_buf);

        if (ok) {
            written = Stream_Write(stream, world_buf, 0x12e1, 1);
            if (written == 0)
                ok = false;
        }
        Mem_Free(world_buf);

        // 4. Write Chunk 2 (0x02): Fortress list
        if (ok) {
            for (void *fort = g_pEntityListHead_574c80; fort != nullptr; fort = *(void **)fort) {
                auto save_fort_fn = RE_FUNC(char (__thiscall *)(void *, void *), 0x004bec70);
                if (!save_fort_fn(fort, stream)) {
                    ok = false;
                    break;
                }
            }
        }

        // 5. Write Chunks 5, 4, 6, 8, 9: unit and entity lists
        if (ok) {
            auto save_list_fn = RE_FUNC(char (__thiscall *)(void *, void *, int, void *), 0x004c3060);
            if (!save_list_fn(this_ptr, g_pObjListB_5acc08, 5, stream))
                ok = false;
            if (ok && !save_list_fn(this_ptr, g_pObjListA_5acc40, 4, stream))
                ok = false;
            if (ok && !save_list_fn(this_ptr, g_pObjListC_5acbd8, 6, stream))
                ok = false;

            if (ok) {
                auto save_parts_fn = RE_FUNC(bool (__thiscall *)(void *, void *), 0x004c3a40);
                if (!save_parts_fn(this_ptr, stream))
                    ok = false;
            }

            if (ok) {
                auto save_extra_fn = RE_FUNC(char (__thiscall *)(void *, void *), 0x004c5cb0);
                if (!save_extra_fn(this_ptr, stream))
                    ok = false;
            }
        }

        // 6. Write Chunk 10 (0x0a): Grid data (4 elements * 0x9a bytes)
        if (ok) {
            SavegameChunkHeader hdr10;
            hdr10.version = SAVEGAME_VERSION;
            hdr10.id = 10;
            hdr10.count = 4;
            hdr10.size = 0x9a;

            written = Stream_Write(stream, &hdr10, sizeof(hdr10), 1);
            if (written == 0)
                ok = false;

            // 0x004be306-13: PUSH 0x9a / CALL 0x00523420, result NOT checked;
            // the loop 0x004be317..4a reloads [0x005bde7c] EVERY iteration and
            // CALLs 0x004c3ea0 with it; free 0x004be34d unconditional (A932a).
            void *buf = Mem_Alloc(0x9a);
            auto prep_grid_fn = RE_FUNC(void (__thiscall *)(void *, void *), 0x004c3ea0);
            for (int i = 0; i < 0x3f0; i += 0xfc) {
                uintptr_t base = (uintptr_t)g_pCameraBase_5bde7c; // 0x004be317
                prep_grid_fn((void *)(base + i), buf);
                if (ok) {
                    written = Stream_Write(stream, buf, 0x9a, 1);
                    if (written == 0)
                        ok = false;
                }
            }
            Mem_Free(buf);
        }

        // 7. Write Chunk 14 (0x0e): Player / mission records (size 0x401)
        if (ok) {
            SavegameChunkHeader hdr14;
            hdr14.version = SAVEGAME_VERSION;
            hdr14.id = 14;
            hdr14.count = 1;
            hdr14.size = 0x401;

            written = Stream_Write(stream, &hdr14, sizeof(hdr14), 1);
            if (written == 0)
                ok = false;

            uint8_t buf401[0x401];
            uintptr_t p = (uintptr_t)g_GameStats_5bc4a8;
            buf401[0] = *(uint8_t *)(p + 2);
            memcpy(&buf401[1], *(void **)(p + 0x28), 0xb4 * 4);
            memcpy(&buf401[1 + 0xb4 * 4], *(void **)(p + 0x34), 0x4c * 4);

            if (ok) {
                written = Stream_Write(stream, buf401, sizeof(buf401), 1);
                if (written == 0)
                    ok = false;
            }
        }

        // 8. Write Chunk 15 (0x0f): Fortress name / customization (size 0x100)
        if (ok) {
            SavegameChunkHeader hdr15;
            hdr15.version = SAVEGAME_VERSION;
            hdr15.id = 15;
            hdr15.count = 1;
            hdr15.size = 0x100;

            written = Stream_Write(stream, &hdr15, sizeof(hdr15), 1);
            if (written == 0)
                ok = false;

            uint8_t buf100[0x100];
            memset(buf100, 0, sizeof(buf100));
            uintptr_t fort = (uintptr_t)g_HudState_5b6dfc;
            if (fort != 0) {
                memcpy(buf100, (void *)(fort + 0x11d4), 0x100);
            }

            if (ok) {
                written = Stream_Write(stream, buf100, sizeof(buf100), 1);
                if (written == 0)
                    ok = false;
            }
        }

        // 9. Write Chunk 16 (0x10): Campaign status + embedded files (size 0x3c)
        if (ok) {
            SavegameChunkHeader hdr16;
            hdr16.version = SAVEGAME_VERSION;
            hdr16.id = 16;
            hdr16.count = 1;
            hdr16.size = 0x3c;

            written = Stream_Write(stream, &hdr16, sizeof(hdr16), 1);
            if (written == 0)
                ok = false;

            if (ok) {
                written = Stream_Write(stream, (const void *)&g_bSkipTerrainRender_5b7888, 0x3c, 1);
                if (written == 0)
                    ok = false;
            }

            if (ok) {
                auto save_campaign_fn = RE_FUNC(char (__thiscall *)(void *, void *), 0x004c6e30);
                if (!save_campaign_fn(this_ptr, stream))
                    ok = false;
            }

            if (ok) {
                auto save_footer_fn = RE_FUNC(bool (__thiscall *)(void *, void *), 0x004c6f30);
                if (!save_footer_fn(this_ptr, stream))
                    ok = false;
            }
        }
    }

    // 10. Write Chunk 0: Terminator chunk
    if (ok) {
        SavegameChunkHeader term_hdr;
        term_hdr.version = SAVEGAME_VERSION;
        term_hdr.id = 0;
        term_hdr.count = 0;
        term_hdr.size = 0;

        int written = Stream_Write(stream, &term_hdr, sizeof(term_hdr), 1);
        if (written == 0)
            ok = false;
    }

    // Close savegame stream
    void *p_file = stream;
    close_fn(vfs, &p_file);

    return ok ? 1 : 0;
}

// ============================================================================
// 0x004be5e0: Savegame_Load (size 652)
// Calling convention: __thiscall, ECX = this (SavegameContext / 0x74-byte buffer)
// Arg1 (stack): const char *filename
// ============================================================================
uint8_t __thiscall Savegame_Load(void *this_ptr, const char *filename)
{
    // 0x004be5e3 MOV EAX,[ESP+0x18] (filename) then the open CALL 0x004dbcf0 at
    // 0x004be600: no this_ptr/filename test anywhere at entry (audit A932a);
    // only the open result is checked (0x004be607 TEST ESI,ESI).
    void *vfs = g_pFileManager_5eaec0;
    auto open_fn = RE_FUNC(VFS_OpenFileFn, 0x004dbcf0);
    auto close_fn = RE_FUNC(VFS_CloseFileFn, 0x004dbd80);

    // Open savegame file for binary reading
    void *stream = open_fn(vfs, filename, "rb", s_savegame_src, 0x68);
    if (!stream)
        return 0;

    bool done = false;
    bool has_header = false;
    bool error = false;

    while (!done) {
        SavegameChunkHeader hdr;
        int count = Stream_Read(stream, &hdr, sizeof(hdr), 1);
        if (count != 1) {
            void *p_file = stream;
            close_fn(vfs, &p_file);
            return 0;
        }

        // Validate version magic: 1.04f. M143p: the 1998 test is x87 - 004be647 FLD
        // hdr.version, 004be64b FCOMP dword [0x0053d150] (bytes b8 1e 85 3f = 1.04f,
        // Ghidra read_memory THIS session), 004be653 TEST AH,0x40 / 004be656 JZ
        // 0x004be811: it leaves the loop iff C3 clear = ORDERED !=, so a NaN version
        // falls through into the chunk switch as "equal". The old raw-bit compare
        // (uint32 vs 0x3f851eb8) rejected it instead.
        if (!x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {
            void *p_file = stream;
            close_fn(vfs, &p_file);
            return 0;
        }

        switch (hdr.id) {
        case 0:
            // Chunk 0: Terminator
            done = true;
            break;

        case 1:
            // Chunk 1: Savegame Header (0x44 bytes)
            if (hdr.size != 0x44) {
                error = true;
                Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            } else {
                Stream_Read(stream, this_ptr, 0x44, 1);
                has_header = true;
            }
            break;

        case 2:
            // Chunk 2: Fortress record (0x38cf bytes)
            if (hdr.size != 0x38cf)
                error = true;
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        case 3:
            // Chunk 3: (0x47a bytes)
            if (hdr.size != 0x47a)
                error = true;
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        case 4:
        case 5:
        case 6:
        case 7:
            // Chunks 4..7: Entity records (0x12a bytes each)
            if (hdr.size != 0x12a)
                error = true;
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        case 8:
            // Chunk 8: (0x72 bytes)
            if (hdr.size != 0x72)
                error = true;
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        case 9:
            // Chunk 9: (0xed bytes)
            if (hdr.size != 0xed)
                error = true;
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        case 10:
            // Chunk 10: Grid data (4 elements of 0x9a bytes)
            if (hdr.size != 0x9a || hdr.count != 4)
                error = true;
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        case 11:
            // Chunk 11: World state (skip payload)
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        case 14:
            // Chunk 14: Player / mission records (0x401 bytes)
            if (hdr.size != 0x401)
                error = true;
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        case 15:
            // Chunk 15: Fortress customization (0x100 bytes)
            if (hdr.size != 0x100)
                error = true;
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        case 16:
            // Chunk 16: Campaign status (0x3c bytes)
            if (hdr.size != 0x3c)
                error = true;
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;

        default:
            // Any other chunk (e.g. 12, 13): skip payload
            Stream_Seek(stream, (int)(hdr.count * hdr.size), 1);
            break;
        }
    }

    void *p_file = stream;
    close_fn(vfs, &p_file);

    return (has_header && !error) ? 1 : 0;
}

// ============================================================================
// 0x004c6b50: Savegame_WriteEmbeddedFile (size 408)
// Calling convention: __stdcall, arg0 = filename, arg1 = out_stream
// (Referred to as Savegame_GetHeader / Savegame_GetInfo in early RE notes)
// ============================================================================
uint8_t __stdcall Savegame_WriteEmbeddedFile(const char *filename, void *out_stream)
{
    // 0x004c6b50: entry forwards filename to VFS_OpenFile directly, no guards on
    // filename or out_stream (MOV BL,1 then CALL 0x4dbcf0).
    void *vfs = g_pFileManager_5eaec0;
    auto open_fn = RE_FUNC(VFS_OpenFileFn, 0x004dbcf0);
    auto close_fn = RE_FUNC(VFS_CloseFileFn, 0x004dbd80);

    // Open source file to embed
    void *in_file = open_fn(vfs, filename, "rb", s_savegame_src, 0xb51);
    if (!in_file)
        return 0;

    // Determine file size via seek to end
    int orig_pos = Stream_Tell(in_file);
    Stream_Seek(in_file, 0, 2); // SEEK_END
    int file_size = Stream_Tell(in_file);
    Stream_Seek(in_file, orig_pos, 0); // SEEK_SET

    // Include the null terminator, but MIRROR the 1998 width (M144-33): SCASB gives
    // ECX = strlen+1 at 0x004c6bbf, yet 0x004c6bc2 stores only the WORD
    // (MOV word ptr [ESP+0x18],CX) and both users reload it with MOVSX -
    // 0x004c6bf3 -> 0x004c6c02 (LEA ECX,[EAX+EDX*1+0x6] = hdr.size) and
    // 0x004c6c6e -> 0x004c6c7f (the filename Stream_Write length). So name_len is
    // (int16_t)(strlen+1) sign-extended: a 32767+ char name wraps/turns negative in
    // 1998 exactly as here.
    int name_len = (int)(int16_t)((int)strlen(filename) + 1);

    void *buf = Mem_Alloc((size_t)file_size); // 0x004c6bc7: alloc result goes straight into Read, no NULL check
    int bytes_read = Stream_Read(in_file, buf, (uint32_t)file_size, 1);
    bool ok = (bytes_read != 0);

    // Write Chunk 13 (0x0d) header
    SavegameChunkHeader hdr;
    hdr.version = SAVEGAME_VERSION;
    hdr.id = 13;
    hdr.count = 1;
    hdr.size = (uint32_t)(file_size + name_len + 6);

    if (ok) {
        int written = Stream_Write(out_stream, &hdr, sizeof(hdr), 1);
        if (written == 0)
            ok = false;
    }

    // Write 6-byte metadata header (name_len + file_size)
    EmbeddedFileMeta meta;
    meta.name_len = (int16_t)name_len;
    meta.file_size = file_size;

    if (ok) {
        int written = Stream_Write(out_stream, &meta, sizeof(meta), 1);
        if (written == 0)
            ok = false;
    }

    // Write filename string
    if (ok) {
        int written = Stream_Write(out_stream, filename, (uint32_t)name_len, 1);
        if (written == 0)
            ok = false;
    }

    // Write file payload
    if (ok) {
        int written = Stream_Write(out_stream, buf, (uint32_t)file_size, 1);
        if (written == 0)
            ok = false;
    }

    Mem_Free(buf);
    void *p_in = in_file;
    close_fn(vfs, &p_in);

    return ok ? 1 : 0;
}

// ============================================================================
// 0x004c6cf0: Savegame_ExtractEmbeddedFile (size 319)
// Calling convention: __stdcall, arg0 = stream
// (Referred to as Savegame_Delete in early RE notes)
// ============================================================================
uint8_t __stdcall Savegame_ExtractEmbeddedFile(void *stream)
{
    // 0x004c6cfb: stream is dereferenced at entry (MOV EAX,[ESI] -> Read vtable),
    // no NULL test. M144-33: Stream_Read's `if (!stream) return 0` guard
    // (savegame.cpp:65) made a NULL stream return 0 while the original raised the
    // access violation at [ESI]=0 (diff_emulate "orig-fault-only") - keep the crash.
    if (!stream)
        Strat_Fault(0x004c6cfb);
    // Read 6-byte metadata (name_len + file_size)
    EmbeddedFileMeta meta;
    int bytes = Stream_Read(stream, &meta, sizeof(meta), 1);
    if (bytes == 0)
        return 0;

    bool ok = true;
    char *name = (char *)Mem_Alloc((size_t)meta.name_len); // 0x004c6d2f: no NULL check

    // Read filename string
    bytes = Stream_Read(stream, name, (uint32_t)meta.name_len, 1);
    if (bytes == 0)
        ok = false;

    if (ok) {
        auto open_fn = RE_FUNC(VFS_OpenFileFn, 0x004dbcf0);
        auto close_fn = RE_FUNC(VFS_CloseFileFn, 0x004dbd80);

        // Open destination file in write mode. Review 1126 CHECK 0x004c6cf0: the
        // file manager is loaded FRESH at each use - 0x004c6d6d `MOV ECX,[0x005eaec0]`
        // before CALL 0x004dbcf0 and AGAIN at 0x004c6e09 before CALL 0x004dbd80
        // (a cached copy would diverge if open/Read/Notify mutate the global).
        void *out_file = open_fn(g_pFileManager_5eaec0, name, "wb", s_savegame_src, 0xb7a);
        if (!out_file) {
            ok = false;
        } else {
            void *buf = Mem_Alloc((size_t)meta.file_size); // 0x004c6d9f: no NULL check
            bytes = Stream_Read(stream, buf, (uint32_t)meta.file_size, 1);
            if (bytes == 0)
                ok = false;

            if (ok) {
                int written = Stream_Write(out_file, buf, (uint32_t)meta.file_size, 1);
                if (written == 0)
                    ok = false;
            }
            Mem_Free(buf);
            void *p_out = out_file;
            close_fn(g_pFileManager_5eaec0, &p_out); // 0x004c6e09: fresh load again
        }
    }

    Mem_Free(name);
    return ok ? 1 : 0;
}

// ============================================================================
// 0x004c55e0: SavePointerFixupTable_ResolveAllPendingFixups (size 591, RET 0)
// Calling convention: __cdecl, no args, returns void.
// g_SavePointerFixupTable_5bdef0 (0x005bdef0) holds a pointer to the savegame
// pointer-fixup table:
//   +0x00..+0x20  five CDynArray fixup queues (pData @+0, nCount @+4, nElemSize @+8)
//   +0x28..+0x38  five resolved-value tables (uint32_t *), one per queue
// Each queue element is a pointer to a fixup record {int16 index; void **target;}
// whose target dword gets patched with table[index] once the referenced entity
// has been resolved during the chunk load. Queue k patches from table k.
// ============================================================================
// (types shared with savegame.h; see CSavePointerFixupTable there)
typedef void *(__fastcall *CDynArray_GetElementPtrFn)(CDynArray *arr, int idx);

void __cdecl SavePointerFixupTable_ResolveAllPendingFixups(void)
{
    // Session 237: from its first commit (33b237b) up to session 236 this function
    // COMPILED TO AN EMPTY 'ret' (nm/objdump on build/dinput.dll THIS session: the
    // symbol __Z45SavePointerFixupTable_ResolveAllPendingFixupsv was 1 byte, with
    // the anonymous-namespace helper body gone too), so NO save fixup was ever
    // applied by the rebuilt code - the st_savegame 0x004c55e0 differential FAIL
    // caught it. The body below is byte-identical in logic to the helper version
    // but inlined (no static helper function), which restores real codegen.
    //
    // The original re-reads g_SavePointerFixupTable_5bdef0 (0x005bdef0) before
    // each queue (0x4c55fc/0x4c564a/
    // 0x4c565a/0x4c5698/0x4c5714/0x4c57b6) and resolves queue 2 (+0x10, table
    // +0x30, 0x4c5652/0x4c5688) BEFORE queue 1 (+0x8, +0x2c, 0x4c569e/0x4c5706);
    // queues 3/4 follow as +0x18/+0x34 and +0x20/+0x38. Each queue element is a
    // POINTER to an 8-byte fixup record {int16 nTargetId; void **ppFieldToPatch}
    // (0x4c560b/0x4c5612/0x4c5628/0x4c562d; 0x4c5660/0x4c5665/0x4c568c/0x4c5694;
    // 0x4c56da/0x4c56e5/0x4c570a/0x4c5712; 0x4c5758/0x4c575e/0x4c578e/0x4c5790;
    // 0x4c57de/0x4c57e4/0x4c5814/0x4c5816): *ppFieldToPatch = table_k[nTargetId].
    // get_elem (0x004352b0 Container_GetAt, Ghidra-verified session 207) returns
    // the element SLOT = base + idx*nElemSize, itself guarded: NULL array or
    // out-of-range index return 0, negative index clamps to nCount-1 (Ghidra
    // decompile THIS session - the body is exactly the guard the compiler then
    // INLINED into passes 2-5 of this function).
    //
    // M135g (session 507) rewrite. The OLD form cached the queue and table per
    // pass and looped `i < queue->nCount` with the CURRENT count; the asm does
    // neither: it reloads the table global, the queue slot, the table slot and
    // (in the guards) the queue's nCount INSIDE every iteration (0x004c5604/
    // 0x004c560d/0x004c5615/0x004c5617, 0x004c564a/0x004c5652/0x004c565a/
    // 0x004c5662/0x004c5688, 0x004c5698/0x004c56b2/0x004c5706/0x004c5714,
    // 0x004c5730/0x004c5784/0x004c5792, 0x004c579a/0x004c57b6/0x004c580a) while
    // the LOOP BOUND stays the count read at the pass start (EBX/EBP; the JL at
    // 0x004c562f/0x004c5696/0x004c571a/0x004c5798/0x004c5818 compares against
    // the register, not memory). Passes 2-5 inline the GetAt guard (shape at
    // 0x004c56b9-0x004c56d8: NULL queue slot -> NULL slot pointer; idx<0 ->
    // element nCount-1 (dead: the loop counts up from 0); idx >= the RE-READ
    // nCount -> NULL slot pointer), and the next MOV dereferences that NULL
    // (0x004c5660/0x004c56da/0x004c5686/0x004c5704/0x004c5758/0x004c5782/
    // 0x004c57de/0x004c5808): when a previous iteration's *ppFieldToPatch store
    // zeroed the queue-pointer slot (struct +0x08/+0x18/+0x20) or the queue's
    // nCount (queue+4), the pass faults on address 0 and the WHOLE function
    // aborts - later passes never run. The old form completed every pass and
    // could not match that (st_savegame differential fault cases, session 507).
    // The guard's second copy in passes 3-5 (0x004c56de-0x004c5702, 0x004c575c-
    // 0x004c5780, 0x004c57e2-0x004c5806) re-tests the same registers with no
    // store between the two lookups, so it always agrees with the first.
    auto get_elem = RE_FUNC(CDynArray_GetElementPtrFn, 0x004352b0);

    // Pass order and slots straight from the asm heads 0x004c55e0 / 0x004c5631 /
    // 0x004c5698 / 0x004c571c / 0x004c579a. shape: 0 = element slot comes from
    // CALL 0x004352b0 twice (0x004c5606 and 0x004c561c); 1 = GetAt for the id
    // load (0x004c5655) and the inline guard for the record reload (0x004c5672/
    // 0x004c581f); 2 = the inline guard twice.
    struct SPass { uint32_t qoff, toff; int shape; };
    static const SPass passes[5] = {
        { 0x00, 0x28, 0 }, { 0x10, 0x30, 1 }, { 0x08, 0x2c, 2 },
        { 0x18, 0x34, 2 }, { 0x20, 0x38, 2 },
    };
    for (int p = 0; p < 5; ++p) {
        const SPass &ps = passes[p];
        CSavePointerFixupTable *t = g_SavePointerFixupTable_5bdef0;
        // The slot VALUE is what the original loads (MOV EAX,[EAX]/[EAX+0x10]/
        // [EBP+0x8]/[EBP+0x18]/[EBP+0x20] at each pass head) - NOT the slot
        // address.
        CDynArray *q = *(CDynArray **)((uint8_t *)t + ps.qoff);
        int32_t cnt = q ? q->nCount : 0;          // 0x004c55eb-0x004c55f4 shape
        if (cnt <= 0)                             // TEST reg,reg / JLE per pass
            continue;
        for (int32_t i = 0; i < cnt; ++i) {       // fixed bound (EBX/EBP)
            t = g_SavePointerFixupTable_5bdef0;   // per-iteration reloads
            q = *(CDynArray **)((uint8_t *)t + ps.qoff);
            void **slotA;
            if (ps.shape < 2) {
                slotA = (void **)get_elem(q, i);
            } else {
                slotA = NULL;                     // guard arm: NULL queue slot
                if (q != NULL) {                  // or out-of-range index
                    if (i < 0)
                        slotA = (void **)((uint8_t *)q->pData +
                                          (int32_t)q->nElemSize * (q->nCount - 1));
                    else if (i < q->nCount)
                        slotA = (void **)((uint8_t *)q->pData +
                                          (int32_t)q->nElemSize * i);
                }
            }
            if (slotA == NULL)                    // the original faults on the MOV
                Strat_Fault(0x00000000);          // [EAX]/[ECX] at address 0
            SSavePointerFixupEntry *rec = *(SSavePointerFixupEntry **)slotA;
            int32_t id = (int32_t)rec->nTargetId; // MOVSX word [EDX]/[ECX]

            t = g_SavePointerFixupTable_5bdef0;   // reload (0x004c560d/0x004c565a/
            void **slotB;                         // 0x004c5714 shape)
            if (ps.shape == 0) {
                // 0x004c5615/0x004c561c: the queue slot is loaded again and
                // passed to the second CALL; nothing stores in between, so the
                // value equals the iteration's q above.
                slotB = (void **)get_elem(q, i);
            } else {
                // The inline guard's second copy keeps the FIRST copy's queue
                // register (TEST EAX,EAX at 0x004c56de/0x004c5761/0x004c57e2
                // re-tests the same EAX, no reload) - use q unchanged.
                slotB = NULL;
                if (q != NULL) {
                    if (i < 0)
                        slotB = (void **)((uint8_t *)q->pData +
                                          (int32_t)q->nElemSize * (q->nCount - 1));
                    else if (i < q->nCount)
                        slotB = (void **)((uint8_t *)q->pData +
                                          (int32_t)q->nElemSize * i);
                }
            }
            if (slotB == NULL)
                Strat_Fault(0x00000000);
            rec = *(SSavePointerFixupEntry **)slotB;
            void **tab = *(void ***)((uint8_t *)t + ps.toff); // table slot re-read
            *rec->ppFieldToPatch = tab[id];       // no bounds test on id
        }
    }
}

// ============================================================================
// 0x004c5830: SavePointerFixupTable_Ctor (size 668, RET 0x14)
// Calling convention: __thiscall, ECX = this (CSavePointerFixupTable, 0x3c bytes),
// stack args: 5 table capacities arg1..arg5. Returns this.
// Allocates the five CDynArray fixup queues (0x18-byte array object + 0x20-byte
// element buffer: pData @+0, nCount=0 @+4, nElemSize=4 @+8, nCapacity=8 @+0xc,
// nGrowBy=8 @+0x10, bZeroInit=0 @+0x14) with the interleaved "owns array" flags,
// then the
// five zero-filled resolved-value tables (arg_k * 4 bytes each; a 0 capacity
// leaves the table pointer NULL).
// ============================================================================
CSavePointerFixupTable *__thiscall SavePointerFixupTable_Ctor(
    CSavePointerFixupTable *this_ptr, int tbl0_count, int tbl1_count, int tbl2_count,
    int tbl3_count, int tbl4_count)
{
    auto malloc_fn = crt_malloc;
    auto free_fn   = crt_free;
    auto new_fn    = crt_operator_new;

    static const int queue_offs[5] = { 0x00, 0x08, 0x10, 0x18, 0x20 };
    for (int q = 0; q < 5; ++q) {
        CDynArray *arr = (CDynArray *)malloc_fn(0x18);
        if (arr) {
            uint32_t *buf = (uint32_t *)malloc_fn(0x20);
            if (!buf) {
                free_fn(arr);
                arr = NULL;
            } else {
                arr->pData     = buf;
                arr->nCount    = 0;
                arr->nElemSize = 4;
                arr->nCapacity = 8;
                arr->nGrowBy   = 8;
                arr->bZeroInit = 0;
            }
        }
        uint32_t *member = (uint32_t *)((uint8_t *)this_ptr + queue_offs[q]);
        member[0] = (uint32_t)arr;
        member[1] = 1;
    }

    static const int table_offs[5] = { 0x28, 0x2c, 0x30, 0x34, 0x38 };
    // Prologue is PUSH EBX/EBP/ESI/EDI (RET 0x14, 5 stack args), so args sit at
    // [ESP+0x14..0x24]. The original sizes the tables in SWAPPED order:
    // +0x28 <- [ESP+0x14] (tbl0, 0x4c59bb), +0x2c <- [ESP+0x1c] (tbl2!, 0x4c59f4),
    // +0x30 <- [ESP+0x18] (tbl1!, 0x4c5a26), +0x34 <- [ESP+0x20] (tbl3, 0x4c5a58),
    // +0x38 <- [ESP+0x24] (tbl4, 0x4c5a8a), each via CALL 0x00523420 + zero-fill.
    const int counts[5] = { tbl0_count, tbl2_count, tbl1_count, tbl3_count, tbl4_count };
    for (int k = 0; k < 5; ++k) {
        uint32_t **member = (uint32_t **)((uint8_t *)this_ptr + table_offs[k]);
        int n = counts[k];
        if (n == 0) {
            *member = NULL;
        } else {
            uint32_t *tbl = (uint32_t *)new_fn((size_t)n * 4);
            *member = tbl;
            for (int i = 0; i < n; ++i)
                tbl[i] = 0;
        }
    }
    return this_ptr;
}

// ============================================================================
// 0x004c5ad0: SavePointerFixupTable_Dtor (size 472, RET 0)
// Calling convention: __thiscall, ECX = this. Returns void.
// Frees the five resolved-value tables, then the queues in reverse order
// (q4..q0): each heap-allocated fixup record, the element buffer and finally the
// CDynArray object itself. The record-free loop only runs when the queue's
// "owns array" flag is set (and the array is non-NULL); the buffer and the array
// object are always freed when non-NULL.
// ============================================================================
void __thiscall SavePointerFixupTable_Dtor(CSavePointerFixupTable *this_ptr)
{
    auto free_fn = crt_free;

    free_fn(this_ptr->pLookupTable0);
    free_fn(this_ptr->pLookupTable1);
    free_fn(this_ptr->pLookupTable2);
    free_fn(this_ptr->pLookupTable3);
    free_fn(this_ptr->pLookupTable4);

    CDynArray *arrs[5] = { this_ptr->pQueue4, this_ptr->pQueue3, this_ptr->pQueue2,
                           this_ptr->pQueue1, this_ptr->pQueue0 };
    int flags[5] = { this_ptr->bOwnsElements4, this_ptr->bOwnsElements3, this_ptr->bOwnsElements2,
                     this_ptr->bOwnsElements1, this_ptr->bOwnsElements0 };
    for (int q = 0; q < 5; ++q) {
        CDynArray *arr = arrs[q];
        int count = arr ? arr->nCount : 0;
        if (flags[q]) {
            // elements hold pointers to the heap fixup records; the original
            // dereferences the element buffer even when pData is NULL (same crash
            // if nCount > 0 and pData == NULL), so keep that behaviour.
            void **elem = (void **)(arr ? arr->pData : NULL);
            for (int i = 0; i < count; ++i)
                free_fn(elem[i]);
        }
        if (arr) {
            if (arr->pData)
                free_fn(arr->pData);
            free_fn(arr);
        }
    }
}

// ============================================================================
// 0x004c5f50: CUIWindow_WriteWindowTreeRecursive (size 96, RET 0x8)
// Calling convention: __thiscall, ECX = CUIWindow* node,
// stack args: arg1 = 0xed-byte record buffer, arg2 = CVirtualFile* stream.
// Returns uint8_t ok. Serializes this node's record via node->vtable[+4]
// (pRecordBuf), writes the 0xed-byte record to the stream, then recurses into
// each child (node+0x0c), following sibling links (node+0x08). On a write
// failure the remaining subtree is skipped but the sibling walk continues.
// ============================================================================
uint8_t __thiscall CUIWindow_WriteWindowTreeRecursive(CUIWindow *this_ptr, void *pRecordBuf,
                                                      void *pFile)
{
    typedef void (__thiscall *FillRecordFn)(CUIWindow *window, void *pRecord);
    auto fill_fn = (FillRecordFn)(*(void ***)this_ptr)[1]; // vtable +0x04
    fill_fn(this_ptr, pRecordBuf);

    int written = Stream_Write(pFile, pRecordBuf, 0xed, 1);
    uint8_t ok = written ? 1 : 0;

    for (CUIWindow *child = this_ptr->pFirstChild; child; child = child->pNextSibling) {
        if (ok)
            ok = CUIWindow_WriteWindowTreeRecursive(child, pRecordBuf, pFile);
    }
    return ok;
}

// ============================================================================
// 0x004c5cb0: CSaveGameManager_WriteUIWindowHierarchyChunk (size 657, RET 0x4)
// Calling convention: __thiscall, ECX = CSaveGameManager*,
// stack args: arg1 = CVirtualFile* stream. Returns uint8_t ok.
// Writes savegame chunk 9 (UI window hierarchy):
//   header {1.04f, id 9, count = this->nUIWindowCount (+0x54), size 0xed}, then
//   the six UI window tree roots (g_pUIWindowRoot0..5, in that order): each root's
//   record is filled by root->vtable[+4] into a 0xed-byte scratch buffer and
//   written, followed by the root's child subtree records
//   (CUIWindow_WriteWindowTreeRecursive). Each root block resets ok to 1 first;
//   a failure aborts the remaining roots. The last root's record is written
//   through the FileStream_WriteBlocks helper (0x0049f6e0) instead of the stream
//   vtable, with no VFS write notification.
//   If nUIWindowCount is 0 nothing is written and the function returns success.
// ============================================================================
uint8_t __thiscall CSaveGameManager_WriteUIWindowHierarchyChunk(CSaveGameManager *this_ptr,
                                                                void *pFile)
{
    if (this_ptr->nUIWindowCount == 0)
        return 1; // original returns success with no chunk 9 at all

    // 0x4c5ccb CALL 0x00523420 (Mem_Alloc, pairs the 0x00523220 free at the
    // tail), NOT the CRT malloc at 0x005230f0.
    auto alloc_fn = crt_operator_new;
    auto free_fn = crt_free;
    typedef int (__fastcall *WriteBlocksFn)(const void *buf, int size, int count, void *pFile);
    auto write_blocks_fn = RE_FUNC(WriteBlocksFn, 0x0049f6e0);

    typedef void (__thiscall *FillRecordFn)(CUIWindow *window, void *pRecord);

    uint8_t *rec = (uint8_t *)alloc_fn(0xed); // 0xed-byte record scratch buffer
    uint8_t ok = 1;

    // Chunk 9 header: version, id 9, count = nUIWindowCount, record size 0xed
    {
        uint32_t hdr[4];
        hdr[0] = SAVEGAME_VERSION_RAW;
        hdr[1] = 9;
        hdr[2] = (uint32_t)this_ptr->nUIWindowCount;
        hdr[3] = 0xed;
        int written = Stream_Write(pFile, hdr, 0x10, 1);
        if (!written)
            ok = 0;
    }

    // roots 0..4: identical block shape. M144-32 (row r2_s0255 LOAD_ORDER_HOISTED_
    // GLOBALS): the asm loads each root global at the START of its own block, only
    // after the `ok` gate - i.e. AFTER the previous root's fill/write/recursive
    // calls (loads read THIS session: 0x005b6f5c at 004c5d21, 0x005b70dc at 004c5d7d,
    // 0x005b6ec4 at 004c5dd9, 0x005b7088 at 004c5e35, 0x005b70d4 at 004c5e91; root 5
    // 0x005b6e8c at 004c5ee9) and keeps it in one register (EBP) for the vt[+4] call,
    // the +0xc child seed and the +0x8 chain. The old hoisted roots04[] snapshot
    // (taken once before the loop) would go stale if those calls replaced a pointer.
    static const uint32_t rootGlobal[5] = { 0x005b6f5c, 0x005b70dc, 0x005b6ec4,
                                            0x005b7088, 0x005b70d4 };
    for (int r = 0; r < 5 && ok; ++r) {
        CUIWindow *root = (CUIWindow *)(uintptr_t)RE_GLOBAL(uint32_t, rootGlobal[r]);
        ok = 1; // MOV BL,1 right after the load (0x004c5d2a), every root block
        auto fill_fn = (FillRecordFn)(*(void ***)root)[1];
        fill_fn(root, rec);
        int written = Stream_Write(pFile, rec, 0xed, 1);
        if (!written)
            ok = 0;
        for (CUIWindow *child = root->pFirstChild; child; child = child->pNextSibling) {
            if (ok)
                ok = CUIWindow_WriteWindowTreeRecursive(child, rec, pFile); // MOV BL,AL 004c5f23
        }
    }

    // root 5: written through FileStream_WriteBlocks, no VFS write notification
    if (ok) {
        // M144-32 (row r2_s0255 CONTROL_FLOW_MISSING_RESET): 0x004c5ee9 loads the
        // root-5 global only after the ok gate, and 0x004c5ef2 MOV BL,0x1 RESETS ok
        // exactly like roots 0..4. CUIWindow_WriteWindowTreeRecursive's return is
        // copied raw (MOV BL,AL), so without this reset the stale byte from root 4's
        // last child survived into the root-5 block (returned as-is when root 5 has
        // no children and the write succeeds).
        CUIWindow *root5 = g_pUIWindowRoot5;             // 0x004c5ee9 (one load, EBP)
        ok = 1;                                          // 0x004c5ef2
        auto fill_fn = (FillRecordFn)(*(void ***)root5)[1];
        fill_fn(root5, rec);
        // 0x4c5f09 TEST EAX,EAX / 0x4c5f0b JNZ / 0x4c5f0d XOR BL,BL: ok was set
        // to 1 at 0x4c5ef2 and is ONLY cleared when the call returns 0 - a
        // uint8_t cast of the 32-bit return would truncate non-boolean values.
        if (!write_blocks_fn(rec, 0xed, 1, pFile))
            ok = 0;
        for (CUIWindow *child = root5->pFirstChild; child; child = child->pNextSibling) {
            if (ok)
                ok = CUIWindow_WriteWindowTreeRecursive(child, rec, pFile);
        }
    }

    free_fn(rec);
    return ok;
}

// ============================================================================
// 0x004c5fb0: CUIWindow_DeserializeBaseFromSaveRecord (size 858, RET 0x4)
// Calling convention: __thiscall, ECX = CUIWindow* window (uninitialized memory),
// stack arg: arg1 = const SUIWindowSaveRecord* pRec (0xed bytes). Returns window.
// Fills a window from a chunk-9 record:
//   - installs the CUIWindow base vtable (0x0053c610),
//   - nWindowId (rec+0x01, sign-extended) into +0x14 and registers the window in
//     the fixup table's lookup table 4 (pLookupTable4[nWindowId] = window),
//   - resolves the 4 link fields (pParent +0x04, pNextSibling +0x08,
//     pFirstChild +0x0c, pLink10 +0x10) from record ids: -1 -> NULL; an id whose
//     window is already registered links directly; otherwise a heap
//     SSavePointerFixupEntry {id, &field} is appended to pQueue4 so
//     SavePointerFixupTable_ResolveAllPendingFixups patches the field once the
//     referenced window loads (unbounded lookup index and unchecked
//     operator-new NULL kept from the original),
//   - copies the scalar fields, szName (20 bytes) and szText (128 bytes),
//     nX/nY/nWidth/nHeight, nFontIndex (sign-extended byte) and the font pointer
//     g_apUIFonts[nFontIndex], unk_e0 and unk_e4[4], and unk_f4.
// The pFirstChild append path is an inlined copy of CDynArray_InsertAt (same
// grow-on-full / append-at-tail behaviour), so all four inserts go through the
// original helper 0x00409c40 here.
// ============================================================================

// CDynArray::InsertAt (0x00409c40): inserts *pElement (nElemSize bytes) at
// nIndex, growing the array when nCount == nCapacity (appends when -1).
typedef int (__fastcall *CDynArray_InsertAtFn)(CDynArray *arr, const void *pElement,
                                               int nIndex);

namespace {

// Resolve one deserialized window link field against pLookupTable4 / pQueue4.
static void DeserializeWindowRef(CSavePointerFixupTable *fixups, void **ppField,
                                 int16_t ref_id, CDynArray_InsertAtFn insert_fn)
{
    if (ref_id == -1) {
        *ppField = NULL;
        return;
    }
    // no bounds check in the original: the lookup table has as many slots as
    // there are windows, and records never carry ids beyond that
    CUIWindow *target = (CUIWindow *)fixups->pLookupTable4[ref_id];
    if (target) {
        *ppField = target;
        return;
    }
    SSavePointerFixupEntry *entry =
        (SSavePointerFixupEntry *)crt_operator_new(
            sizeof(SSavePointerFixupEntry));
    entry->nTargetId = ref_id;
    entry->ppFieldToPatch = ppField;
    insert_fn(fixups->pQueue4, &entry, -1); // NULL queue -> the entry is dropped
}

} // anonymous namespace

CUIWindow *__thiscall CUIWindow_DeserializeBaseFromSaveRecord(CUIWindow *this_ptr,
                                                              const SUIWindowSaveRecord *pRec)
{
    auto insert_fn = RE_FUNC(CDynArray_InsertAtFn, 0x00409c40);
    CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;

    *(void **)this_ptr = CUIWindow_VTABLE;

    this_ptr->nWindowId = (int32_t)pRec->nWindowId; // sign-extended int16
    fixups->pLookupTable4[this_ptr->nWindowId] = this_ptr;

    DeserializeWindowRef(fixups, (void **)&this_ptr->pParent, pRec->nParentId, insert_fn);
    DeserializeWindowRef(fixups, (void **)&this_ptr->pNextSibling, pRec->nNextSiblingId,
                         insert_fn);
    DeserializeWindowRef(fixups, (void **)&this_ptr->pFirstChild, pRec->nFirstChildId,
                         insert_fn);
    DeserializeWindowRef(fixups, (void **)&this_ptr->pLink10, pRec->nLink10Id, insert_fn);

    this_ptr->unk_20 = pRec->unk_0b;
    this_ptr->unk_28 = pRec->unk_0f;
    for (int i = 0; i < 5; ++i) // record +0x13..+0x17 -> window +0x18..+0x1c
        this_ptr->unk_18[i] = pRec->unk_13[i];
    for (int i = 0; i < 10; ++i) // record +0x18..+0x21 -> window +0x2c..+0x35
        this_ptr->unk_2c[i] = pRec->unk_18[i];
    this_ptr->unk_cc = pRec->unk_b6;

    for (int i = 0; i < 20; ++i)
        this_ptr->szName[i] = pRec->szName[i];
    for (int i = 0; i < 128; ++i)
        this_ptr->szText[i] = pRec->szText[i];

    this_ptr->nX = pRec->nX;
    this_ptr->nY = pRec->nY;
    this_ptr->nWidth = pRec->nWidth;
    this_ptr->nHeight = pRec->nHeight;

    this_ptr->nFontIndex = (int32_t)pRec->nFontIndex; // sign-extended int8
    this_ptr->pFont = g_apUIFonts[this_ptr->nFontIndex];
    this_ptr->unk_e0 = (int32_t)pRec->unk_c3; // sign-extended int8
    for (int i = 0; i < 4; ++i)
        this_ptr->unk_e4[i] = pRec->unk_c4[i];
    this_ptr->unk_f4 = (int32_t)pRec->unk_d4; // sign-extended int16

    return this_ptr;
}

// ============================================================================
// 0x004c6310: CUIWindow_SerializeBaseToSaveRecord (size 372, RET 0x4)
// Calling convention: __thiscall, ECX = CUIWindow* window,
// stack arg: arg1 = SUIWindowSaveRecord* pRec (0xed bytes). Returns void.
// The inverse of CUIWindow_DeserializeBaseFromSaveRecord: record subtype byte 0,
// window ids of the parent/sibling/first-child/link10 pointers (-1 when NULL),
// the scalar fields, szName (20 bytes), szText (128 bytes), nX/nY/nWidth/nHeight,
// nFontIndex and unk_e0 (low bytes), unk_e4[4] and unk_f4. The record's
// unk_d6[0x17] tail is left to the per-subtype serializers.
// ============================================================================
void __thiscall CUIWindow_SerializeBaseToSaveRecord(CUIWindow *this_ptr,
                                                    SUIWindowSaveRecord *pRec)
{
    pRec->nWindowSubtype = 0;
    pRec->nWindowId = (int16_t)this_ptr->nWindowId;
    pRec->nParentId = this_ptr->pParent ? (int16_t)this_ptr->pParent->nWindowId : -1;
    pRec->nNextSiblingId =
        this_ptr->pNextSibling ? (int16_t)this_ptr->pNextSibling->nWindowId : -1;
    pRec->nFirstChildId =
        this_ptr->pFirstChild ? (int16_t)this_ptr->pFirstChild->nWindowId : -1;
    pRec->nLink10Id = this_ptr->pLink10 ? (int16_t)this_ptr->pLink10->nWindowId : -1;

    pRec->unk_0b = this_ptr->unk_20;
    pRec->unk_0f = this_ptr->unk_28;
    for (int i = 0; i < 5; ++i) // window +0x18..+0x1c -> record +0x13..+0x17
        pRec->unk_13[i] = this_ptr->unk_18[i];
    for (int i = 0; i < 10; ++i) // window +0x2c..+0x35 -> record +0x18..+0x21
        pRec->unk_18[i] = this_ptr->unk_2c[i];
    pRec->unk_b6 = this_ptr->unk_cc;

    for (int i = 0; i < 20; ++i)
        pRec->szName[i] = this_ptr->szName[i];
    for (int i = 0; i < 128; ++i)
        pRec->szText[i] = this_ptr->szText[i];

    pRec->nX = this_ptr->nX;
    pRec->nY = this_ptr->nY;
    pRec->nWidth = this_ptr->nWidth;
    pRec->nHeight = this_ptr->nHeight;

    pRec->nFontIndex = (int8_t)this_ptr->nFontIndex; // low byte
    pRec->unk_c3 = (int8_t)this_ptr->unk_e0;         // low byte
    for (int i = 0; i < 4; ++i)
        pRec->unk_c4[i] = this_ptr->unk_e4[i];
    pRec->unk_d4 = (int16_t)this_ptr->unk_f4; // low word
}

// ============================================================================
// M142l-7 (session 575): the subtype record overrides 1-5 (0x004c6490..
// 0x004c6639) and 7-0xc (0x004c6660..0x004c677d); subtype 6 was rebuilt in
// M136m. All are thiscall ECX = window + pRec, RET 4: CALL the base serializer
// at 0x004c6310, store the subtype byte at record +0, then write the
// derived-window tail (fields above the base CUIWindow's 0xf8 - read through a
// byte pointer, the struct keeps its 0xf8 static_assert) into the record's
// unk_d6[0x17] tail at +0xd6..+0xec. Every tail width per subtype is disjoint
// (and disjoint from the base fields), so the dword/word casts cannot alias.
// The asm bytes are original/strat.exe objdump output read THIS session
// (the VAs have no strat_all.asm lines; only 24 lines exist in 0x004c64xx-67xx).
// ============================================================================

// 0x004c6490: CUIWindowType1_SerializeToSaveRecord (size 71, RET 0x4)
// Tail: +0xd6 WORD = link(self+0xfc) ? [link+0x28] : -1 (004c64a1-64b3);
// +0xda DWORD = raw self+0x100 (004c64ba/64c0); +0xde DWORD = raw self+0x104
// (004c64c6/64cc). The raw dwords store the pointer VALUES; the chunk-9 fixup
// pass rewrites them on load - mirrored as the original stored them.
void __thiscall CUIWindowType1_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c6499 CALL 0x004c6310
    const uint8_t *self = (const uint8_t *)this_ptr;
    pRec->nWindowSubtype = 1;                              // 004c649e MOV BYTE [EDI],1
    void *link = *(void *const *)(self + 0xfc);            // 004c64a1 MOV EAX,[ESI+0xfc]
    *(int16_t *)(pRec->unk_d6 + 0x00) = link               // 004c64b3 MOV [EDI+0xd6],AX
        ? (int16_t)*(const int32_t *)((const uint8_t *)link + 0x28)  // 004c64ab
        : (int16_t)-1;                                     // 004c64b0 OR EAX,0xffffffff
    *(int32_t *)(pRec->unk_d6 + 0x04) = *(const int32_t *)(self + 0x100); // 004c64ba/64c0
    *(int32_t *)(pRec->unk_d6 + 0x08) = *(const int32_t *)(self + 0x104); // 004c64c6/64cc
}

// 0x004c64e0: CUIWindowType2_SerializeToSaveRecord (size 57, RET 0x4)
// Tail: only +0xd6 WORD = link(self+0xfc) ? [link+0x28] : -1. The original
// stores it on both branches (RET 4 at 004c6507 and at 004c6516) - one store.
void __thiscall CUIWindowType2_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c64e9 CALL 0x004c6310
    const uint8_t *self = (const uint8_t *)this_ptr;
    pRec->nWindowSubtype = 2;                              // 004c64ee MOV BYTE [EDI],2
    void *link = *(void *const *)(self + 0xfc);            // 004c64f1 MOV ESI,[ESI+0xfc]
    *(int16_t *)(pRec->unk_d6 + 0x00) = link               // 004c64fe/004c650d stores
        ? (int16_t)*(const int32_t *)((const uint8_t *)link + 0x28)  // 004c64fb
        : (int16_t)-1;                                     // 004c650a OR ESI,-1
}

// 0x004c6520: CUIWindowType3_SerializeToSaveRecord (size 137, RET 0x4)
// Tail: +0xd6 WORD = self+0x100 ? [..+0x14c] : -1 (004c6531-6546); +0xd8 WORD =
// self+0xfc ? [..+0x28] : -1 (004c654d-655f); +0xda/+0xde/+0xe2/+0xe6 DWORD =
// raw self+0x104/0x108/0x10c/0x110 (004c6566-6590; M140m-1 fix - the old body
// read +0x100..+0x10c, one dword early; the loader at 004c4f46 always matched
// the asm); +0xeb WORD = WORD
// self+0x114 (004c6596 MOV CX,[ESI+0x114] / 004c659d MOV [EDI+0xeb],CX - a
// 16-bit store, so record +0xec comes from self+0x115 too).
void __thiscall CUIWindowType3_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c6529 CALL 0x004c6310
    const uint8_t *self = (const uint8_t *)this_ptr;
    pRec->nWindowSubtype = 3;                              // 004c652e MOV BYTE [EDI],3
    void *l100 = *(void *const *)(self + 0x100);           // 004c6531 MOV EAX,[ESI+0x100]
    *(int16_t *)(pRec->unk_d6 + 0x00) = l100               // 004c6546 MOV [EDI+0xd6],AX
        ? (int16_t)*(const int32_t *)((const uint8_t *)l100 + 0x14c)  // 004c653b
        : (int16_t)-1;                                     // 004c6543 OR EAX,-1
    void *lfc = *(void *const *)(self + 0xfc);             // 004c654d MOV EAX,[ESI+0xfc]
    *(int16_t *)(pRec->unk_d6 + 0x02) = lfc                // 004c655f MOV [EDI+0xd8],AX
        ? (int16_t)*(const int32_t *)((const uint8_t *)lfc + 0x28)    // 004c6557
        : (int16_t)-1;                                     // 004c655c OR EAX,-1
    *(int32_t *)(pRec->unk_d6 + 0x04) = *(const int32_t *)(self + 0x104); // 004c6566/656c MOV EAX,[ESI+0x104]->[EDI+0xda]
    *(int32_t *)(pRec->unk_d6 + 0x08) = *(const int32_t *)(self + 0x108); // 004c6572/6578 [ESI+0x108]->0xde
    *(int32_t *)(pRec->unk_d6 + 0x0c) = *(const int32_t *)(self + 0x10c); // 004c657e/6584 [ESI+0x10c]->0xe2
    *(int32_t *)(pRec->unk_d6 + 0x10) = *(const int32_t *)(self + 0x110); // 004c658a/6590 [ESI+0x110]->0xe6
    *(int16_t *)(pRec->unk_d6 + 0x15) = *(const int16_t *)(self + 0x114); // 004c6596/659d
}

// 0x004c65b0: CUIWindowType4_SerializeToSaveRecord (size 71, RET 0x4)
// Tail: +0xeb WORD = LOW WORD of the raw pointer self+0xfc (004c65c1 MOV
// AX,[ESI+0xfc] / 004c65c8 MOV [EDI+0xeb],AX - the pointer's own low word goes
// into the record); +0xd6 WORD = self+0x100 ? [..+0x28] : -1 (004c65cf-65f4,
// again two RET branches).
void __thiscall CUIWindowType4_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c65b9 CALL 0x004c6310
    const uint8_t *self = (const uint8_t *)this_ptr;
    pRec->nWindowSubtype = 4;                              // 004c65be MOV BYTE [EDI],4
    *(int16_t *)(pRec->unk_d6 + 0x15) =                    // 004c65c8 MOV [EDI+0xeb],AX
        *(const int16_t *)(self + 0xfc);                   // 004c65c1 MOV AX,[ESI+0xfc]
    void *l100 = *(void *const *)(self + 0x100);           // 004c65cf MOV ESI,[ESI+0x100]
    *(int16_t *)(pRec->unk_d6 + 0x00) = l100               // 004c65dc/004c65eb stores
        ? (int16_t)*(const int32_t *)((const uint8_t *)l100 + 0x28)   // 004c65d9
        : (int16_t)-1;                                     // 004c65e8 OR ESI,-1
}

// 0x004c6600: CUIWindowType5_SerializeToSaveRecord (size 60, RET 0x4)
// Tail: only +0xd6 WORD = link(self+0xfc) ? [link+0x164] : -1
// (004c6611-6630; both branches RET 4 at 004c662a / 004c6639).
void __thiscall CUIWindowType5_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c6609 CALL 0x004c6310
    const uint8_t *self = (const uint8_t *)this_ptr;
    pRec->nWindowSubtype = 5;                              // 004c660e MOV BYTE [EDI],5
    void *link = *(void *const *)(self + 0xfc);            // 004c6611 MOV ESI,[ESI+0xfc]
    *(int16_t *)(pRec->unk_d6 + 0x00) = link               // 004c6621/004c6630 stores
        ? (int16_t)*(const int32_t *)((const uint8_t *)link + 0x164)  // 004c661b
        : (int16_t)-1;                                     // 004c662d OR ESI,-1
}

// ============================================================================
// 0x004c6640: CUIWindowType6_SerializeToSaveRecord (size 18, RET 0x4)
// Calling convention: __thiscall, ECX = window, stack arg: arg1 = pRec.
// Subtype-6 override: base serializer, then record subtype byte = 6.
// ============================================================================
void __thiscall CUIWindowType6_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);
    pRec->nWindowSubtype = 6;
}

// 0x004c6660: CUIWindowType7_SerializeToSaveRecord (size 36, RET 0x4)
// M142l-7: tail = +0xeb WORD = LOW WORD of the raw pointer self+0xfc (004c6671
// MOV AX,[ESI+0xfc] / 004c6678 MOV [EDI+0xeb],AX). Types 8-0xb (0x004c6690,
// 0x004c66c0, 0x004c66f0, 0x004c6720) are byte-identical apart from the
// subtype byte 8, 9, 0xa, 0xb (verified: the same 12 insns at each VA).
void __thiscall CUIWindowType7_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c6669 CALL 0x004c6310
    pRec->nWindowSubtype = 7;                              // 004c666e MOV BYTE [EDI],7
    *(int16_t *)(pRec->unk_d6 + 0x15) =                    // 004c6678 MOV [EDI+0xeb],AX
        *(const int16_t *)((const uint8_t *)this_ptr + 0xfc);          // 004c6671
}

// 0x004c6690: CUIWindowType8_SerializeToSaveRecord (size 36, RET 0x4), see 7.
void __thiscall CUIWindowType8_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c6699 CALL 0x004c6310
    pRec->nWindowSubtype = 8;                              // 004c669e MOV BYTE [EDI],8
    *(int16_t *)(pRec->unk_d6 + 0x15) =                    // 004c66a8 MOV [EDI+0xeb],AX
        *(const int16_t *)((const uint8_t *)this_ptr + 0xfc);          // 004c66a1
}

// 0x004c66c0: CUIWindowType9_SerializeToSaveRecord (size 36, RET 0x4), see 7.
void __thiscall CUIWindowType9_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                     SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c66c9 CALL 0x004c6310
    pRec->nWindowSubtype = 9;                              // 004c66ce MOV BYTE [EDI],9
    *(int16_t *)(pRec->unk_d6 + 0x15) =                    // 004c66d8 MOV [EDI+0xeb],AX
        *(const int16_t *)((const uint8_t *)this_ptr + 0xfc);          // 004c66d1
}

// 0x004c66f0: CUIWindowType10_SerializeToSaveRecord (size 36, RET 0x4), see 7.
// Subtype byte is 0xa (004c66fe MOV BYTE [EDI],0xa).
void __thiscall CUIWindowType10_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                      SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c66f9 CALL 0x004c6310
    pRec->nWindowSubtype = 0xa;                            // 004c66fe MOV BYTE [EDI],0xa
    *(int16_t *)(pRec->unk_d6 + 0x15) =                    // 004c6708 MOV [EDI+0xeb],AX
        *(const int16_t *)((const uint8_t *)this_ptr + 0xfc);          // 004c6701
}

// 0x004c6720: CUIWindowType11_SerializeToSaveRecord (size 36, RET 0x4), see 7.
// Subtype byte 0xb (004c672e MOV BYTE [EDI],0xb).
void __thiscall CUIWindowType11_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                      SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c6729 CALL 0x004c6310
    pRec->nWindowSubtype = 0xb;                            // 004c672e MOV BYTE [EDI],0xb
    *(int16_t *)(pRec->unk_d6 + 0x15) =                    // 004c6738 MOV [EDI+0xeb],AX
        *(const int16_t *)((const uint8_t *)this_ptr + 0xfc);          // 004c6731
}

// 0x004c6750: CUIWindowType12_SerializeToSaveRecord (size 48, RET 0x4)
// Subtype byte 0xc (004c675e). Tail: +0xeb WORD = LOW WORD of self+0xfc
// (004c6761/004c6768) AND +0xea BYTE = byte at self+0x100
// (004c676f MOV CL,[ESI+0x100] / 004c6775 MOV [EDI+0xea],CL).
void __thiscall CUIWindowType12_SerializeToSaveRecord(CUIWindow *this_ptr,
                                                      SUIWindowSaveRecord *pRec)
{
    CUIWindow_SerializeBaseToSaveRecord(this_ptr, pRec);   // 004c6759 CALL 0x004c6310
    const uint8_t *self = (const uint8_t *)this_ptr;
    pRec->nWindowSubtype = 0xc;                            // 004c675e MOV BYTE [EDI],0xc
    *(int16_t *)(pRec->unk_d6 + 0x15) =                    // 004c6768 MOV [EDI+0xeb],AX
        *(const int16_t *)(self + 0xfc);                   // 004c6761 MOV AX,[ESI+0xfc]
    pRec->unk_d6[0x14] = self[0x100];                      // 004c676f/004c6775
}

// ============================================================================
// 0x004c6780: SaveGame_CheckSaveFileValid (size 118, RET 0)
// Calling convention: __fastcall, ECX = const char* filename. Returns uint8_t.
// Copies the filename INCLUDING its terminating NUL into g_szCurrentSaveFilename
// (the compiler inlined strcpy at 0x4c6786-0x4c67a6: NOT ECX = strlen+1 bytes
// copied via MOVSD/MOVSB to 0x005749d8),
// allocates a 0x74-byte scratch manager into g_pSaveGameManager, validates the
// file through Savegame_Load, stores the result byte in g_SkipInitialScriptSlice_574b3c, frees
// the scratch manager, clears g_pSaveGameManager and returns the result.
// ============================================================================
uint8_t __fastcall SaveGame_CheckSaveFileValid(const char *filename)
{
    auto new_fn = crt_operator_new;
    auto free_fn = crt_free;
    auto load_fn =
        RE_FUNC(uint8_t (__thiscall *)(CSaveGameManager *, const char *), 0x004be5e0);

    // Inlined strcpy (0x4c678b SCASB, 0x4c678d NOT ECX -> strlen+1, 0x4c679f/
    // 0x4c67a6 MOVSD/MOVSB into 0x005749d8): the terminating NUL is copied too.
    // memcpy of strlen would leave the tail of a previously longer filename.
    strcpy(g_szCurrentSaveFilename, filename);

    CSaveGameManager *mgr = (CSaveGameManager *)new_fn(0x74);
    g_pSaveGameManager = mgr;
    uint8_t ok = load_fn(mgr, g_szCurrentSaveFilename);
    g_SkipInitialScriptSlice_574b3c = ok;
    free_fn(g_pSaveGameManager); // re-read of the global, like the original
    g_pSaveGameManager = NULL;
    return ok;
}

// ============================================================================
// 0x004c6800: SaveGame_LoadGameAndSwitchLevelIfNeeded (size 846, RET 0)
// Calling convention: __fastcall, ECX = const char* filename. Returns uint8_t.
// Copies the filename into g_szCurrentSaveFilename, allocates a scratch manager
// and validates through Savegame_Load. On failure returns 0 immediately (the
// original leaves the scratch manager allocated). On success compares the seven
// saved context bytes (level id, mission id, biome, game mode, game type,
// multiplayer, single-skirmish) with the live globals:
//   - all match: hot reload — shut down the active fortress list (0x0042d870
//     returns the next fortress), reset HUD trees (0x00489ad0, 0x004899a0),
//     empty the three projectile lists (0x004e4920), destroy the old mission
//     VM, rebuild the mission script name, re-load mission + AI scripts,
//     construct a new 0x1284-byte VM, re-read the save (0x004c4460), free the
//     manager, restore weather system + particle density, return 1.
//   - any differs: copy the saved bytes over the globals, free the manager,
//     fade out the two sound streams (0x00520d00), shut down and re-init the
//     game world (0x004acac0, 0x004aa6c0), reset the mouse hook (0x004e19e0),
//     restart the music stream (0x005208a0, pause it again when music is
//     disabled), rebuild the wind grid (0x0045c4e0), restore weather, free the
//     loading progress bar, return 1.
// ============================================================================
uint8_t __fastcall SaveGame_LoadGameAndSwitchLevelIfNeeded(const char *filename)
{
    auto new_fn = crt_operator_new;
    auto free_fn = crt_free;
    auto load_fn =
        RE_FUNC(uint8_t (__thiscall *)(CSaveGameManager *, const char *), 0x004be5e0);

    // 0x4c6804-0x4c6824: inlined strcpy into 0x005749d8 (OR ECX,-1 / REPNE SCASB /
    // NOT ECX = strlen+1, REP MOVSD+MOVSB) - the terminating NUL is copied, same
    // pattern as 0x004c6780. The PUSH 0x74 at 0x4c6809 is the scratch-manager size
    // already on the stack when CALL 0x00523420 runs at 0x4c6826.
    strcpy(g_szCurrentSaveFilename, filename);

    CSaveGameManager *mgr = (CSaveGameManager *)new_fn(0x74);
    g_pSaveGameManager = mgr;
    uint8_t ok = load_fn(mgr, g_szCurrentSaveFilename);
    if (!ok) {
        // original returns 0 with the scratch manager still allocated
        return 0;
    }

    CSaveGameManager *mgr2 = (CSaveGameManager *)g_pSaveGameManager;
    bool same_context =
        (int32_t)(int8_t)mgr2->nLevelId0 == g_WorldId_544e94 &&
        (int32_t)(int8_t)mgr2->nMissionId == g_MissionNumber_574b30 &&
        (int32_t)(int8_t)mgr2->nBiomeId == g_wCurrentBiomeId &&
        (int32_t)(int8_t)mgr2->nGameMode3 == g_nGameMode3 &&
        (int32_t)(int8_t)mgr2->nGameType == g_nGameType_5b9a1c &&
        (int32_t)(int8_t)mgr2->bIsMultiplayer == g_IsMultiplayer_574b38 &&
        (int32_t)(int8_t)mgr2->bIsSingleSkirmish == g_IsSinglePlayerCustom_574b34;

    if (same_context) {
        // ---- hot reload: the mission world stays resident ----
        auto shutdown_fort_fn = RE_FUNC(void *(__thiscall *)(void *), 0x0042d870);
        for (void *fort = g_pEntityListHead_574c80; fort; fort = shutdown_fort_fn(fort))
            *(int32_t *)((uint8_t *)fort + 0x1f8) = 0;

        RE_FUNC(void (__cdecl *)(void), 0x00489ad0)();     // HUD trees shutdown
        RE_FUNC(void (__cdecl *)(void), 0x004899a0)();     // minimal trees + radar

        auto destroy_proj_fn = RE_FUNC(void (__fastcall *)(void *), 0x004e4920);
        g_5b1220 = 0;
        g_5b1224 = 0;
        g_5b1228 = 0;
        destroy_proj_fn(g_pObjListA_5acc40);                     // 0x005acc40
        destroy_proj_fn(g_pObjListB_5acc08);
        destroy_proj_fn(g_pObjListC_5acbd8);

        auto vm_dtor_fn = RE_FUNC(void (__thiscall *)(void *), 0x004b1020);
        if (g_MissionScriptVM_5bdeac) {
            vm_dtor_fn(g_MissionScriptVM_5bdeac);
            free_fn(g_MissionScriptVM_5bdeac);
        }

        auto sprintf_fn = crt_sprintf;
        // 0x4c694c/0x4c6962/0x4c6970 PUSH the literal ADDRESSES (read_memory
        // 0x0054a5f0: "mission%d"@0x54a5f8, "multi%d"@0x54a604, "single%d"@0x54a60c)
        const char *fmt = g_IsSinglePlayerCustom_574b34 ? kStrFmtSingle
                          : g_IsMultiplayer_574b38      ? kStrFmtMulti
                                                        : kStrFmtMission;
        sprintf_fn(g_MissionFileNameBuf_5bbd60, fmt, g_MissionNumber_574b30);

        RE_FUNC(int32_t (__attribute__((thiscall)) *)(const char *), 0x004ba480)(g_MissionFileNameBuf_5bbd60);
        RE_FUNC(int32_t (__attribute__((thiscall)) *)(const char *), 0x004ba830)(
            kStrFortai);       // 0x4c698c MOV ECX,0x566678 "fortai"
                                             // (= globals.h:309 kStrFortai)

        auto vm_ctor_fn = RE_FUNC(void *(__thiscall *)(void *, int), 0x004b0b70);
        void *vm = new_fn(0x1284);
        g_MissionScriptVM_5bdeac = vm ? vm_ctor_fn(vm, 0) : NULL;

        RE_FUNC(uint8_t (__thiscall *)(CSaveGameManager *, const char *), 0x004c4460)(
            (CSaveGameManager *)g_pSaveGameManager, g_szCurrentSaveFilename);

        mgr2 = (CSaveGameManager *)g_pSaveGameManager;
        g_5b89bc = 0;
        g_5b7e40 = (int32_t)mgr2->nHdrElapsedMs3e;  // +0x3e (renamed s174)
        g_5b9e5c = 1;
        free_fn(mgr2);
        g_pSaveGameManager = NULL;
        g_SkipInitialScriptSlice_574b3c = 0;

        uint8_t *vm_bytes = (uint8_t *)g_MissionScriptVM_5bdeac;
        auto set_weather_fn = RE_FUNC(void (__fastcall *)(int), 0x004d82c0);
        set_weather_fn(*(int *)(vm_bytes + 0x127c));
        auto set_density_fn = RE_FUNC(int32_t (__thiscall *)(void *, float), 0x004d8480);
        if (g_ActiveWeatherSystem_5e0a44)
            set_density_fn(g_ActiveWeatherSystem_5e0a44, *(float *)(vm_bytes + 0x1280));
        return 1;
    }

    // ---- full switch: overwrite the globals and reload the world ----
    g_WorldId_544e94 = (int32_t)(int8_t)mgr2->nLevelId0;
    g_MissionNumber_574b30 = (int32_t)(int8_t)mgr2->nMissionId;
    g_wCurrentBiomeId = (int16_t)(int8_t)mgr2->nBiomeId;
    g_nGameMode3 = (int32_t)(int8_t)mgr2->nGameMode3;
    g_nGameType_5b9a1c = (int32_t)(int8_t)mgr2->nGameType;
    g_IsMultiplayer_574b38 = (int32_t)(int8_t)mgr2->bIsMultiplayer;
    g_IsSinglePlayerCustom_574b34 = (int32_t)(int8_t)mgr2->bIsSingleSkirmish;
    g_SkipInitialScriptSlice_574b3c = 1;
    free_fn(mgr2);
    g_pSaveGameManager = NULL;

    auto fade_fn = RE_FUNC(void (__thiscall *)(void *, void *), 0x00520d00);
    // 0x4c6a93/0x4c6aa9 PUSH 0x5bb408 / 0x5b7a60: the handle OBJECT addresses
    // themselves (the macros in globals.h are address casts, not RE_GLOBAL derefs)
    fade_fn(g_SoundMgr_5b78c8, (void *)g_hGameMusicA_5bb408);  // globals.h g_hGameMusicA_5bb408
    fade_fn(g_SoundMgr_5b78c8, (void *)g_hGameMusicB_5b7a60);  // globals.h g_hGameMusicB_5b7a60

    RE_FUNC(void (__cdecl *)(void), 0x004acac0)();         // Explore_ShutdownGameWorld
    RE_FUNC(void (__cdecl *)(void), 0x004aa6c0)();         // Explore_InitGameWorld

    RE_FUNC(int (__cdecl *)(void), 0x004e19e0)(); // 0x4c6abd MOV ECX,0x5b9cdc (unused by 0x004e19e0)

    auto start_music_fn = RE_FUNC(void (__thiscall *)(void *, void *, int), 0x005208a0);
    start_music_fn(g_SoundMgr_5b78c8, g_hMusicStream, -1);
    if (g_MusicVolumeIdx_5ef06c == 0)
        RE_FUNC(void (__thiscall *)(void *, void *), 0x00520930)(
            g_SoundMgr_5b78c8, (void *)g_hMenuMusic_5bc1f0);   // 0x4c6ae8 PUSH (globals.h g_hMenuMusic_5bc1f0)

    RE_FUNC(void (__cdecl *)(void), 0x0045c4e0)();         // wind grid rebuild

    uint8_t *vm_bytes = (uint8_t *)g_MissionScriptVM_5bdeac;
    auto set_weather_fn = RE_FUNC(void (__fastcall *)(int), 0x004d82c0);
    set_weather_fn(*(int *)(vm_bytes + 0x127c));
    auto set_density_fn = RE_FUNC(int32_t (__thiscall *)(void *, float), 0x004d8480);
    if (g_ActiveWeatherSystem_5e0a44)
        set_density_fn(g_ActiveWeatherSystem_5e0a44, *(float *)(vm_bytes + 0x1280));

    if (g_pLoadingProgressBar) {
        RE_FUNC(void (__thiscall *)(void *), 0x0051c090)(g_pLoadingProgressBar);
        free_fn(g_pLoadingProgressBar);
    }
    g_pLoadingProgressBar = NULL;
    return 1;
}

// ============================================================================
// 0x004c6e30: CSaveGameManager_WriteCustomFortressFiles (size 256, RET 0x4)
// Calling convention: __thiscall, ECX = manager (unused), stack arg: arg1 =
// CVirtualFile* stream. RETURNS uint8_t ok in AL (W11 session 5: was void, but
// 0x004be4de MOV BL,AL and savegame.cpp:318 gate the footer write on it):
// AL = 1 from 0x004c6e39 for other game types, the last write result / 0 on a failed
// write for type 2, and the ok byte [ESP+0x13] for type 1 (0x004c6ef6/0x004c6f17). Game type (g_nGameType_5b9a1c) 2: embeds the four CFD_CFF0..3
// string-constant files, aborting on the first failure. Game type 1: reads the
// selected fort index from the fort table (0x005bc4a8: byte at +2, name array
// pointer at +0x28, names at +0x71 + index*0xb4) and embeds each of the two
// savegame\sdr1967* strings (slots at 0x0056d664/0x0056d668) whose constant
// equals the fort name, only while the previous write succeeded. Other game
// types write nothing.
// ============================================================================
uint8_t __thiscall CSaveGameManager_WriteCustomFortressFiles(CSaveGameManager *this_ptr,
                                                             void *pFile)
{
    (void)this_ptr;
    if (g_nGameType_5b9a1c == 2) {
        static const uint32_t files[4] = { 0x005666a4, 0x00566698, 0x0056668c,
                                           0x00566680 };
        uint8_t r = 1;
        for (int i = 0; i < 4; ++i) {
            r = Savegame_WriteEmbeddedFile((const char *)(uintptr_t)files[i], pFile);
            if (i < 3 && !r)
                return 0; // 0x004c6e61/76/8b JZ with AL = 0: abort the remaining writes
        }
        return r;         // AL of the 4th CALL 0x004c6b50 (0x004c6e99)
    }
    if (g_nGameType_5b9a1c != 1)
        return 1;         // AL = 1 from 0x004c6e39

    uint8_t ok = 1;
    const char *const *slots = (const char *const *)(uintptr_t)0x0056d664;
    for (int i = 0; i < 2; ++i) {
        // fort table is re-read every iteration, like the original
        uint8_t *table = (uint8_t *)g_GameStats_5bc4a8;
        int idx = (int8_t)table[2];
        const uint8_t *names = *(uint8_t **)(table + 0x28);
        const char *fort_name = (const char *)(names + 0x71 + idx * 0xb4);
        const char *str = slots[i];
        if (strcmp(fort_name, str) == 0 && ok)
            ok = Savegame_WriteEmbeddedFile(str, pFile);
    }
    return ok;            // AL = [ESP+0x13] (0x004c6ef6) or the call result stored there
}

// ============================================================================
// 0x004c6f30: CSaveGameManager_WriteTerrainModificationChunk (size 238, RET 0x4)
// Calling convention: __thiscall, ECX = manager (unused), stack arg: arg1 =
// CVirtualFile* stream. Returns uint8_t ok.
// Queries the terrain modification tracker (terrain+0x19c of g_pWorldTerrain_5bc1f8,
// 0x005bc1f8) via 0x00504270 and writes chunk 12:
//   header {1.04f, id 12, count 1, size = 0xc + 8*nSpanCount}, then the
//   0xc-byte payload {unk_04, unk_08, nSpanCount}, then nSpanCount*8 bytes of
//   span data. A failed write skips the remaining ones; the span data and the
//   result struct are freed at the end.
// ============================================================================
uint8_t __thiscall CSaveGameManager_WriteTerrainModificationChunk(CSaveGameManager *this_ptr,
                                                                  void *pFile)
{
    (void)this_ptr;
    auto free_fn = crt_free;
    auto serialize_fn = RE_FUNC(SFogOfWarSerializedSpans *(__thiscall *)(void *),
                                0x00504270);

    uint8_t ok = 1;
    void *terrain = g_pWorldTerrain_5bc1f8;
    void *tracker = *(void **)((uint8_t *)terrain + 0x19c);
    SFogOfWarSerializedSpans *spans = serialize_fn(tracker);

    uint32_t payload_size = 0xC + 8u * (uint32_t)spans->nSpanCount;
    uint32_t hdr[4] = { SAVEGAME_VERSION_RAW, 0xC, 1, payload_size };
    if (!Stream_Write(pFile, hdr, 0x10, 1))
        ok = 0;

    if (ok) {
        uint32_t payload[3] = { spans->unk_04, spans->unk_08,
                                (uint32_t)spans->nSpanCount };
        if (!Stream_Write(pFile, payload, 0xC, 1))
            ok = 0;
    }

    if (ok) {
        uint32_t span_bytes = 8u * (uint32_t)spans->nSpanCount;
        if (!Stream_Write(pFile, spans->pSpanData, span_bytes, 1))
            ok = 0;
    }

    if (spans) {
        free_fn(spans->pSpanData);
        free_fn(spans);
    }
    return ok;
}

// ============================================================================
// RE Hook Registrations
// ============================================================================
RE_REPLACE(0x004be140, Savegame_Save, "asource/savegame.cpp");
RE_REPLACE(0x004be5e0, Savegame_Load, "asource/savegame.cpp");
RE_REPLACE(0x004c6b50, Savegame_WriteEmbeddedFile, "asource/savegame.cpp");
RE_REPLACE(0x004c6cf0, Savegame_ExtractEmbeddedFile, "asource/savegame.cpp");
RE_REPLACE_SIG(0x004c55e0, SavePointerFixupTable_ResolveAllPendingFixups, "asource/savegame.cpp",
               "a1f0de5b00");
RE_REPLACE_SIG(0x004c5830, SavePointerFixupTable_Ctor, "asource/savegame.cpp",
               "535556578b");
RE_REPLACE_SIG(0x004c5ad0, SavePointerFixupTable_Dtor, "asource/savegame.cpp",
               "538bd95657");
RE_REPLACE_SIG(0x004c5cb0, CSaveGameManager_WriteUIWindowHierarchyChunk,
               "asource/savegame.cpp", "83ec105356");
RE_REPLACE_SIG(0x004c5f50, CUIWindow_WriteWindowTreeRecursive, "asource/savegame.cpp",
               "53558b6c24");
RE_REPLACE_SIG(0x004c5fb0, CUIWindow_DeserializeBaseFromSaveRecord, "asource/savegame.cpp",
               "83ec0c5355");
RE_REPLACE_SIG(0x004c6310, CUIWindow_SerializeBaseToSaveRecord, "asource/savegame.cpp",
               "8b5424048b");
// M142l-7 (session 575): the 11 remaining subtype overrides; all 12 insns at
// each VA start 56 57 8b 7c 24 (objdump original/strat.exe THIS session), so
// every sig is the same - the addresses differ (see the bodies above).
RE_REPLACE_SIG(0x004c6490, CUIWindowType1_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c64e0, CUIWindowType2_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c6520, CUIWindowType3_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c65b0, CUIWindowType4_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c6600, CUIWindowType5_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c6640, CUIWindowType6_SerializeToSaveRecord, "asource/savegame.cpp",
               "568b742408");
RE_REPLACE_SIG(0x004c6660, CUIWindowType7_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c6690, CUIWindowType8_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c66c0, CUIWindowType9_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c66f0, CUIWindowType10_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c6720, CUIWindowType11_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c6750, CUIWindowType12_SerializeToSaveRecord, "asource/savegame.cpp",
               "56578b7c24");
RE_REPLACE_SIG(0x004c6780, SaveGame_CheckSaveFileValid, "asource/savegame.cpp",
               "515356578b");
RE_REPLACE_SIG(0x004c6800, SaveGame_LoadGameAndSwitchLevelIfNeeded, "asource/savegame.cpp",
               "56578bf983");
RE_REPLACE_SIG(0x004c6e30, CSaveGameManager_WriteCustomFortressFiles, "asource/savegame.cpp",
               "83ec085355");
RE_REPLACE_SIG(0x004c6f30, CSaveGameManager_WriteTerrainModificationChunk,
               "asource/savegame.cpp", "83ec1ca1f8");

// ============================================================================
// 0x004be560  CSaveGameManager_ValidateAndApplyHeader (I42 chunk 2, session 173)
// __thiscall(CSaveGameManager *self in ECX, const char *szFileName at [ESP+4]),
// RET 0x4 (c20400 at 0x004be5cb / 0x004be5db), size 126. Calls 0x004be5e0 with the
// SAME ECX and the path PUSHed (0x004be568; callee pops its arg: no ADD ESP at the
// site - matches savegame.cpp:1023's load_fn declaration). On AL != 0 it copies
// eight SIGNED header bytes of the 0x74-byte manager object into the game-state
// globals, sets g_SkipInitialScriptSlice_574b3c = 1 and returns 1; the fail path writes 0 and
// returns 0.
// ABI note: the old dialogs.cpp comment ("ECX ONLY, no path arg, RET 0") was wrong
// - the arg is the PENDING PUSH at 0x00507fa6 consumed by the CALL at 0x00507fc2
// (and 0x004244e5 PUSH 0x005749d8; CALL 0x004244ea). Fixed there in the same commit.
// The globals keep the canonical savegame.h names (the reply's g_nSaveBiome_* names
// map: byte[0] -> g_WorldId_544e94 (NOT a biome), byte[2] -> g_wCurrentBiomeId,
// byte[0x43] -> g_FogMode_00566d18 per globals.h:298).
uint8_t __attribute__((thiscall)) CSaveGameManager_ValidateAndApplyHeader(
        CSaveGameManager *self, const char *szFileName)
{
    auto readHeader = RE_FUNC(uint8_t (__thiscall *)(CSaveGameManager *, const char *),
                              0x004be5e0);     // CALL 0x004be568; not rebuilt yet
    if (readHeader(self, szFileName) == 0) {   // TEST AL,AL; JZ 0x004be56d-6f
        g_SkipInitialScriptSlice_574b3c = 0;                  // MOV dword [0x00574b3c],0
                                               // 0x004be5ce
        return 0;                              // XOR AL,AL; POP ESI; RET 4
                                               // 0x004be5d8-db
    }
    g_WorldId_544e94 = self->nLevelId0;      // MOVSX ECX,[ESI] -> [0x00544e94]
                                               // 0x004be571-74
    g_MissionNumber_574b30 = self->nMissionId;    // [ESI+1] -> [0x00574b30]
                                               // 0x004be57a-7e
    g_wCurrentBiomeId = self->nBiomeId;        // MOVSX AX,[ESI+2]; MOV
                                               // [0x005bb400],AX: 16-bit store of the
                                               // sign-extended byte 0x004be584-89
    g_nGameMode3 = self->nGameMode3;           // [ESI+3] -> [0x005b9a14] 0x004be58f-93
    g_nGameType_5b9a1c = self->nGameType;            // [ESI+4] -> [0x005b9a1c] 0x004be599-9d
    g_IsMultiplayer_574b38 = self->bIsMultiplayer;   // [ESI+5] -> [0x00574b38] 0x004be5a3-a7
    g_IsSinglePlayerCustom_574b34 = self->bIsSingleSkirmish; // [ESI+6] -> [0x00574b34]
                                               // 0x004be5b1-b5 (MOV EAX,1 interleaved
                                               // at 0x004be5ac, stored below)
    g_FogMode_00566d18 = self->nFogMode43; // [ESI+0x43] -> g_FogMode
                                               // (globals.h:298) 0x004be5bb-bf
    g_SkipInitialScriptSlice_574b3c = 1;                      // MOV EAX,1 0x004be5ac;
                                               // MOV [0x00574b3c],EAX 0x004be5c5
    return 1;                                  // POP ESI; RET 4 0x004be5ca-db
}
RE_REPLACE_SIG(0x004be560, CSaveGameManager_ValidateAndApplyHeader,
               "asource/savegame.cpp", "8b44240456");
    // first 5 exe bytes 8b 44 24 04 56 (MOV EAX,[ESP+4]; PUSH ESI); reply sig already 5.

// ============================================================================
// 0x004bea40  CSaveGameManager_AssignSequentialSaveIds (I42 chunk 3, session 174)
// __thiscall(CSaveGameManager *self in ECX), RET 0 (0x004bec60 c3), size 545.
// Assigns the sequential save-record ids used by every chunk writer that follows:
// fortress list 0x00574c80 -> entityId28, component arrays -> saveId14c (loop bound
// cached at 0x004bea72 but the guard RE-READS [ECX+0x3d8c] each iteration and takes
// the XOR-EDX branch storing to NULL+0x14c at 0x004bea98 if it shrank mid-loop -
// unreachable, kept faithful like the explore.cpp NULL quirk), then fortress-local
// projList0d4 and the three global lists IN ORDER 0x005acc40, 0x005acc08, 0x005acbd8
// (0x004beac1/ad7/aed; the projectile counter carries across all lists) -> saveId1c8,
// then the editor layer walk with filter 6 -> saveId164, then 0x0047fa50 six times
// (thiscall ECX=root, RET 4 stack arg int32*: nWindowId = *pIdx++ then children +0x0c
// / siblings +0x08; V074 evidence, no NULL test at any site). Finally the 6 root ids
// and 8 special-object ids are stored as WORDs (-1 when absent, OR reg,0xffffffff ->
// low half 0xFFFF) and the five counters into +0x44..+0x54.
void __attribute__((thiscall)) CSaveGameManager_AssignSequentialSaveIds(CSaveGameManager *self)
{
    int32_t nUiNode = 0;     // [ESP+0x10]
    int32_t nFort = 0;       // [ESP+0x14]
    int32_t nWorld = 0;      // [ESP+0x18]
    int32_t nComponent = 0;  // EBX
    int32_t nProjectile = 0; // EDI

    for (CFortress *fort = g_pEntityListHead_574c80; fort != NULL; fort = fort->next) {
        fort->entityId28 = nFort++;                          // 0x004bea6f-79
        int32_t cachedCount = fort->componentCount;          // MOV ESI,[ECX+0x3d8c] 0x004bea72
        if (cachedCount > 0) {                               // TEST/JLE 0x004bea7f-81
            for (int32_t i = 0; i < cachedCount; ++i) {      // CMP EAX,ESI; JL 0x004beaa0-a2
                CFortressComponent *comp =
                    (i < fort->componentCount)               // guard RE-READS [ECX+0x3d8c]
                    ? fort->components3d90[i]                // (JGE -> XOR EDX,EDX, store
                    : NULL;                                  //  at NULL+0x14c: dead path)
                comp->saveId14c = nComponent++;              // 0x004bea98-9e (increments
            }                                                //  even for the NULL path)
        }
        for (CProjectileOrEffect *p = fort->projList0d4; p != NULL; p = p->next) {
            p->saveId1c8 = nProjectile++;                    // 0x004beaae-b6
        }
    }

    {   // three global lists, asm order 0x005acc40 / 0x005acc08 / 0x005acbd8
        CProjectileOrEffect *heads[3] = {
            g_pObjListA_5acc40,    // 0x004beac1
            g_pObjListB_5acc08,    // 0x004bead7
            g_pObjListC_5acbd8,    // 0x004beaed
        };
        for (int k = 0; k < 3; ++k)
            for (CProjectileOrEffect *p = heads[k]; p != NULL; p = p->next)
                p->saveId1c8 = nProjectile++;
    }

    int32_t layerIdx = 0;  // [ESP+0x1c]: UNINITIALIZED in the original frame; GetFirst
                           // overwrites it before GetNext reads it (scriptvm.cpp:2202
                           // "EDX = &layer counter"), so 0 is not observable
    for (CEditorPlacedObject *obj = WorldEditor_GetFirstObjectInLayers(6, &layerIdx);
         obj != NULL;
         obj = WorldEditor_GetNextObjectInLayers(6, &layerIdx, obj))
        obj->saveId164 = nWorld++;                           // 0x004beb15-21

    auto assignIds = RE_FUNC(void (__attribute__((thiscall)) *)(CUIWindow *, int32_t *),
                             0x0047fa50);                    // CALLs 0x004beb42..004beb92
    CUIWindow *roots[6] = { (CUIWindow *)g_uiBuildTree2, g_pUIWindowRoot1, g_pUIWindowRoot2,
                            g_pUIWindowRoot3, g_pUIWindowRoot4, g_pUIWindowRoot5 };
    for (int k = 0; k < 6; ++k)
        assignIds(roots[k], &nUiNode);                       // no NULL test at any site
    for (int k = 0; k < 6; ++k)                              // 0x004beb97..004bec11
        self->wUiRootId58[k] = roots[k] ? (int16_t)roots[k]->nWindowId : (int16_t)-1;

    for (int i = 0; i < 8; ++i) {                            // loop bound 0x004bec37
        CEditorPlacedObject *obj = g_apSpecialPlacedObjs_5b6f28[i];
        self->wObjId64[i] = obj ? (int16_t)obj->saveId164 : (int16_t)-1;   // 0x004bec1d-2e
    }

    self->projectileCount0x4c = (uint32_t)nProjectile;       // MOV [EBP+0x4c],EDI 0x004bec4a
    self->fortressCount0x44   = (uint32_t)nFort;             // 0x004bec4e
    self->componentCount0x48  = (uint32_t)nComponent;        // 0x004bec51
    self->worldObjCount0x50   = (uint32_t)nWorld;            // 0x004bec54
    self->nUIWindowCount      = nUiNode;                     // 0x004bec57
}
RE_REPLACE_SIG(0x004bea40, CSaveGameManager_AssignSequentialSaveIds,
               "asource/savegame.cpp", "83ec105355");
    // first 5 exe bytes 83 ec 10 53 55 (SUB ESP,0x10; PUSH EBX; PUSH EBP); reply sig ok.

// ============================================================================
// 0x004be8b0  CSaveGameManager_WriteHeaderChunk (I42 chunk 3, session 174)
// __thiscall(CSaveGameManager *self in ECX at 0x004be8b9, CVirtualFile *pFile at
// [ESP+0x1c] -> RET 0x4 0x004bea30), size 387. Writes the 16-byte chunk-1 header
// (1.04f / type 1 / count 1 / item 0x44, 0x004be8c8-e0) through vtable slot +0x2c
// and notifies 0x004de2c0 (the header write result is NOT tested, only passed as
// EDX at 0x004be8eb), then copies the header fields IN PLACE into self->0x00..0x43
// and writes those 0x44 bytes (PUSH 1/0x44/ESI interleaved with the camera maths
// at 0x004be9e3..004bea05). Return = second write != 0 (TEST/SETNZ 0x004bea26-2b).
// +0x42 reproduces the ORIGINAL DOUBLE BUG (digest 1.3): the byte span
// g_pCameraController(0x005bde80) - base(0x005bde7c) is divided by 0xFC twice -
// first signed (IMUL 0x82082083 / ADD / SAR 7, magic = ceil(2^39/252)), then the
// quotient divided again by 0xFC in the unsigned form (0x4104105 magic; verified
// numerically this session: 504->2, 503->1, 252->1, 251->0). The C expression
// below compiles to exactly that pair.
uint8_t __attribute__((thiscall)) CSaveGameManager_WriteHeaderChunk(
        CSaveGameManager *self, void *pFile)
{
    SavegameChunkHeader hdr;
    hdr.version = SAVEGAME_VERSION;                 // raw 0x3f851eb8 (0x004be8c8)
    hdr.id    = 1;                                  // 0x004be8d0: chunk type 1
    hdr.count = 1;                                  // 0x004be8d8
    hdr.size  = 0x44;                               // 0x004be8e0
    Stream_Write(pFile, &hdr, 0x10, 1);             // CALL [EAX+0x2c] 0x004be8e8; result
                                                    //  only reaches 0x004de2c0 (EDX)

    self->nLevelId0    = (int8_t)g_WorldId_544e94;     // eight BYTE global copies
    self->nMissionId   = (int8_t)g_MissionNumber_574b30;    // 0x004be8f4..004be943
    self->nBiomeId     = (int8_t)g_wCurrentBiomeId;      // byte load of the int16 global
    self->nGameMode3   = (int8_t)g_nGameMode3;
    self->nGameType    = (int8_t)g_nGameType_5b9a1c;
    self->bIsMultiplayer    = (int8_t)g_IsMultiplayer_574b38;
    self->bIsSingleSkirmish = (int8_t)g_IsSinglePlayerCustom_574b34;

    self->uHdrFortressCount07   = (uint8_t)self->fortressCount0x44;    // 0x004be924
    self->wHdrComponentCount08  = (int16_t)self->componentCount0x48;   // 0x004be92a
    self->wHdrProjectileCount0a = (int16_t)self->projectileCount0x4c;  // 0x004be946
    self->wHdrWorldObjCount0c   = (int16_t)self->worldObjCount0x50;    // 0x004be937
    self->wHdrUiNodeCount0e     = (int16_t)self->nUIWindowCount;       // 0x004be93f
    for (int i = 0; i < 6; ++i)
        self->wHdrUiRootId10[i] = self->wUiRootId58[i];  // 0x004be94e..004be982 (interleaved
                                                         //  MOV order; values independent)
    for (int i = 0; i < 8; ++i) {                        // one loop 0x004be98b-a5: obj ids
        self->wHdrObjId1c[i] = self->wObjId64[i];        //  at +0x1c+2i, HUD byte MOVSX-ed
        self->wHdrSlotState2c[i] = g_abSlotStates_5b6ea8[i];  //  to +0x2c+2i
    }

    self->wHdrHudIndex3c = (int16_t)g_nHudScriptIndex_5b6f58;  // MOV AX,[0x005b6f58] WORD 0x004be9a7

    if (g_ClockPauseCount_5bd960 != 0)                   // TEST/JZ 0x004be9b1-b8
        self->nHdrElapsedMs3e = g_ClockPausedAt_5bd964;  // MOV EAX,[0x005bd964] 0x004be9ba
    else
        self->nHdrElapsedMs3e =
            (uint32_t)g_pfnTimeGetTime_6007b0() - g_ClockBaseTick_5bd968;  // 0x004be9c1-c7
                                                         // store MOV [ESI+0x3e],EAX 0x004be9cd

    uintptr_t cam  = (uintptr_t)g_pCameraController_5bde80;   // 0x004be9d0-9e1
    uintptr_t base = (uintptr_t)g_pCameraBase_5bde7c;
    self->bHdrCameraIdx42 =
        (uint8_t)((uint32_t)((int32_t)(cam - base) / 0xFC) / 0xFC);  // double bug, see header

    self->nFogMode43 = (int8_t)g_FogMode_00566d18;       // byte load 0x004bea0b

    int res = Stream_Write(pFile, self, 0x44, 1);        // CALL [EAX+0x2c] 0x004bea18;
                                                         //  notify 0x004de2c0 0x004bea21
    return res != 0;                                     // TEST ESI,ESI; SETNZ AL 0x004bea26-2b
}
RE_REPLACE_SIG(0x004be8b0, CSaveGameManager_WriteHeaderChunk,
               "asource/savegame.cpp", "83ec105657");
    // first 5 exe bytes 83 ec 10 56 57 (SUB ESP,0x10; PUSH ESI; PUSH EDI); reply sig ok.

// ============================================================================
// 0x004bec70  CFortress_WriteSaveChunks (I42 chunk 3, session 174)
// __thiscall(CFortress *self in ECX at 0x004bec77, void *pFile at [ESP+0x24+4] ->
// RET 0x4 0x004bed58), size 235. Allocates a 0x38cf-byte fortress save record
// (Mem_Alloc = 0x00523420, size PUSHed at 0x004bec79), zeroes record dwords
// +0x1718/+0x171c/+0x1720 when the alloc succeeded (EBP = 0 passed to serialize
// when it failed - NULL record allowed), calls 0x004bed60 to fill it (thiscall
// self + record, RET 4; the save-bug carrier of digest 1.3, now rebuilt as
// CFortress_SerializeToSaveRecord below), writes chunk type 2
// (count 1, item 0x38cf) + the record through the pFile vtable +0x2c with 0x004de2c0
// notify each, then the components chunk 0x004c22d0 (thiscall self+pFile, RET 4,
// writes type 3 inside) and the fortress-LOCAL projectile chunk through
// 0x004c3060 = thiscall(g_pSaveGameManager 0x005bdf1c, self->[0xd4] chain, chunk
// id 7, pFile) (three stack args, site 0x004bed3f has no ADD ESP). The [EAX+0xd4]
// load at 0x004bed32 is the offset evidence for the new CFortress::projList0d4
// field. Record freed via 0x00523220 (= Mem_Free, PUSH EBP even when 0).
// Return = AL of the last executed step (BL starts 1, cleared by any failed
// Write, replaced by AL at 0x004bed25/0x004bed44).
// REPLY DIFFERENCE: the reply's SSaveFortressRecord m_uField_1d5c/1d60/1d64 zero
// stores are really record +0x1718/+0x171c/+0x1720 (asm 0x004bec92-9e); its
// struct used different interior offsets. Those three are
// SSaveFortressRecord::i1d5c/i1d60/i1d64 (savegame.h, session 175).
uint8_t __attribute__((thiscall)) CFortress_WriteSaveChunks(CFortress *self, void *pFile)
{
    uint8_t ok = 1;                                   // MOV BL,1 0x004bec82
    void *rec = Mem_Alloc(0x38cf);                  // 0x004bec79-84
    if (rec != NULL) {                                // CMP EAX,EBP; JZ 0x004beca6
        *(uint32_t *)((uint8_t *)rec + 0x1718) = 0;   // 0x004bec92
        *(uint32_t *)((uint8_t *)rec + 0x171c) = 0;   // 0x004bec98
        *(uint32_t *)((uint8_t *)rec + 0x1720) = 0;   // 0x004bec9e
    }
    // record pointer = NULL when the alloc failed; serialize still runs (EBP=0)
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, void *),
            0x004bed60)(self, rec);                   // PUSH EBP; CALL 0x004beca9 (RET 4;
                                                      //  pFile re-read at 0x004becae)

    SavegameChunkHeader hdr;
    hdr.version = SAVEGAME_VERSION;                   // 0x004becbf
    hdr.id    = 2;                                    // 0x004becc7: chunk 2 = this record
    hdr.count = 1;                                    // 0x004beccf
    hdr.size  = 0x38cf;                               // 0x004becd7
    if (Stream_Write(pFile, &hdr, 0x10, 1) == 0)      // CALL [EAX+0x2c] 0x004becdf + notify
        ok = 0;                                       // TEST EDI/JNZ XOR BL,BL 0x004becef-f1

    if (ok != 0) {
        if (Stream_Write(pFile, rec, 0x38cf, 1) == 0) // CALL [EDX+0x2c] 0x004bed03 + notify
            ok = 0;                                   // 0x004bed15
        if (ok != 0) {
            // components chunk (type 3 written inside; not rebuilt yet)
            auto writeComps = RE_FUNC(
                uint8_t (__attribute__((thiscall)) *)(CFortress *, void *),
                0x004c22d0);                          // PUSH ESI(pFile); CALL 0x004bed20
            ok = writeComps(self, pFile) != 0;        // MOV BL,AL 0x004bed25
            if (ok != 0) {
                auto writeProjChunk = RE_FUNC(
                    char (__attribute__((thiscall)) *)(CSaveGameManager *,
                                                       CProjectileOrEffect *, int, void *),
                    0x004c3060);                      // PUSH pFile/7/list; ECX=mgr
                                                      //  CALL 0x004bed3f
                ok = writeProjChunk((CSaveGameManager *)g_pSaveGameManager, self->projList0d4, 7, pFile) != 0;
            }                                         //  MOV BL,AL 0x004bed44
        }
    }

    Mem_Free(rec);                                  // PUSH EBP; CALL 0x00523220
                                                      //  0x004bed46-4c (c4 04 -> cdecl)
    return ok;                                        // MOV AL,BL; RET 4 0x004bed4f-58
}
RE_REPLACE_SIG(0x004bec70, CFortress_WriteSaveChunks,
               "asource/savegame.cpp", "83ec145355");
    // first 5 exe bytes 83 ec 14 53 55 (SUB ESP,0x14; PUSH EBX; PUSH EBP); reply sig ok.

// ============================================================================
// 0x004bed60  CFortress_SerializeToSaveRecord  (I42 chunk 4, session 175)
// __thiscall(CFortress *self in ECX -> EBP at 0x004bed67, SSaveFortressRecord *
// pRec at [ESP+0xC] -> EBX at 0x004bed62; RET 0x4 0x004bf707), size 2474
// (0x004bed60..0x004bf709). Packs a fortress into the 0x38cf-byte chunk-2 record
// that CFortress_WriteSaveChunks 0x004bec70 allocated. The record is FULLY packed:
// dwords land at +0x001/+0x00b/+0x11a/... - every offset of the new
// SSaveFortressRecord comes from the stores in this session's full asm dump.
// Faithful quirks (all visible in the asm; digest 1.3 "save bugs" kept):
//  - record +0x01d..+0x02a written only while fort buildActive14c != 0
//    (guard reads the FULL dword: TEST 0x004bee71, JZ 0x004beed6; the byte store
//    at +0x1c takes only the low byte, MOV DL 0x004bee62).
//  - guided-id loop re-reads [EBP+0x1d4] as bound every iteration (0x004bee12) with
//    NO cap at 8: a larger count walks past guided[8] and overwrites record +0x061
//    and further (loop 0x004bedfe-0x004bee21).
//  - repair-queue loop bound = MOVSX of the count byte, snapshotted (stored
//    [ESP+0x10], DEC/JNZ 0x004bf361-0x004bf44a); source entry stride 0x58, record
//    entry stride 0x48; count > 64 writes past the entries into the tail below.
//  - COPY-PASTE BUG: record +0x363 stores fort +0x51c a SECOND time (MOV AX,
//    [EBP+0x51c] 0x004bf32f -> store 0x004bf336); fort +0x520 is never serialized.
//    The deserialize 0x004bf710 (next chunk) mirrors this on load (digest 1.3).
//  - the byte at record +0x156b and the 0x32-dword block at +0x156c are written
//    AFTER the queue loop (0x004bf450-0x004bf46d) and sit immediately after the
//    64 entries (queue base +0x36b + 64*0x48 = +0x156b; session 176 corrected the
//    entry base - the def WORD store is [ECX-4] with ECX = +0x36f + 0x48*i).
//  - only the second grid (hexFlags @ fort +0x5784) is saved, 1024 dwords at
//    record +0x173a (nested 32x32 loop 0x004bf6db-0x004bf6ee); hexGrid @ +0x2d88
//    is NOT serialized.
//  - tail CALL 0x004c0d40 (CScriptVM_SerializeAIScriptToRecord, size 659, RET 4 per
//    fnctx): ECX = regBlock1b34 (0x004bf6f0), one stack arg = rec+0x273a
//    (ADD EBX,0x273a; PUSH EBX 0x004bf6f6-fc).
// REPLY CHECK (M056_reply 0x004bed60): field order, truncations (byte / low WORD /
// FILD-float at record +0x18), the /0x268 def-index magic (IMUL 0x3531dec1 + SAR 7
// signed), the -1 (OR reg,0xffffffff) NULL paths, the queue count MOVSX snapshot and
// the two-block memcpy spans all match the asm; the reply's m_nField_520->+0x363
// claim is WRONG for the write source (asm re-reads +0x51c) - kept as the original
// bug. Fort +0x204/0x208 keep the canonical src names prevPosX204/prevPosZ208 (the
// reply's "m_fPosY" guess is not adopted).
//
// REAL REBUILD BUG FOUND BY THE DIFFERENTIAL (session 237, st 004bed60 case 95):
// the original copies these record floats with plain dword MOVs (0x004bef3d-
// 0x004bef94, 0x004bfe04/07 seen THIS session), but GCC on i386/x87 turns
// `float = float;` into `flds`+`fstps` (objdump of the rebuilt body THIS session:
// 6d305a70 flds 0x20c -> 6d305a76 fstps 0x7c) and the FPU QUIETS any SNaN source
// (sets the mantissa MSB): rec+0x7e original 0x9e vs rebuilt 0xde = exactly the
// +0x40 quieting bit. Copy the raw bits so codegen stays a MOV pair.
static inline void SaveCopyFloatRaw(float *dst, const float *src)
{
    uint32_t u;
    __builtin_memcpy(&u, src, 4);
    __builtin_memcpy(dst, &u, 4);
}

#define COPY_FLOAT_RAW(d, s) SaveCopyFloatRaw(&(d), &(s))

void __attribute__((thiscall)) CFortress_SerializeToSaveRecord(CFortress *self,
                                                               SSaveFortressRecord *pRec)
{
    pRec->bEntityId = (uint8_t)self->entityId28;             // 0x004bed6b-6e
    pRec->flags10 = self->flags10;                           // 0x004bed70
    pRec->wHud18Id = self->hud18                             // 0x004bed76-0x004bed85
        ? (int16_t)*(const int32_t *)((const uint8_t *)self->hud18 + 0x14)
        : (int16_t)-1;
    pRec->wHud1cId = self->hud1c                             // 0x004bed89-0x004bed98
        ? (int16_t)*(const int32_t *)((const uint8_t *)self->hud1c + 0x14)
        : (int16_t)-1;
    pRec->b12c = (uint8_t)self->b12c;                        // 0x004beda2
    pRec->bOwnerId = (uint8_t)self->ownerId;                 // 0x004beda5
    pRec->i130 = self->field130;                             // 0x004bedae
    pRec->b13c = self->byte13c;                              // 0x004bee3e
    pRec->i140 = self->field140;                             // 0x004bee47
    pRec->i144 = self->field144;                             // 0x004bee50
    pRec->f148 = (float)self->field148;                      // FILD/FSTP 0x004bee59-5f
    pRec->bBuildActive14c = (uint8_t)self->buildActive14c;   // 0x004bee62
    if (self->buildActive14c != 0) {                         // TEST 0x004bee71
        pRec->b150 = self->byte150;                          // 0x004bee75
        pRec->i154 = self->field154;                         // 0x004bee7e
        pRec->i158 = self->field158;                         // 0x004bee87
        pRec->b15c = self->byte15c;                          // 0x004bee90
        pRec->wBuildDefIdx = self->buildDef160               // 0x004beea3-0x004beec0:
            ? (int16_t)(((intptr_t)self->buildDef160         // SUB 0x576988, IMUL
                         - (intptr_t)g_unitRecordBlock_576988) / 0x268)    // 0x3531dec1, SAR 7 = /616
            : (int16_t)-1;
        pRec->b168 = self->byte168;                          // asm stores +0x2a (0x004beec4)
        pRec->b164 = self->byte164;                          // before +0x29 (0x004beecd)
    }
    pRec->aw16c[0] = (int16_t)self->field16c;                // nine-word loop 0x004beee4:
    pRec->aw16c[1] = (int16_t)self->field170;                // fort 0x16c,0x170,0x174..0x18c
    pRec->aw16c[2] = (int16_t)self->i174;                    // low WORDs
    for (int i = 0; i < 6; ++i)
        pRec->aw16c[3 + i] = (int16_t)self->field178[i];
    pRec->i190 = self->field190;                             // 0x004beef3
    pRec->i194 = self->field194;                             // 0x004beefc
    pRec->b19c = (uint8_t)self->deathStage19c;               // 0x004bef05 (byte copy)
    pRec->w1a0 = (int16_t)self->deathTimer1a0;               // WORD load 0x004bef0e
    pRec->i1a4 = self->deathRandSeed1a4;                     // 0x004bef19
    pRec->b1a8 = (uint8_t)self->deathFloatstoneTier1a8;      // 0x004bef22 (byte copy)
    pRec->wProj1acId = self->proj1ac                         // 0x004bedb7-0x004bedcc
        ? (int16_t)self->proj1ac->saveId1c8 : (int16_t)-1;
    pRec->wProj1b0Id = self->proj1b0                         // 0x004bedd0-0x004bede5
        ? (int16_t)self->proj1b0->saveId1c8 : (int16_t)-1;
    {   // guided ids, record +0x51: bound re-read every iteration, no cap at 8
        CProjectileOrEffect *const *g = self->guided;        // 0x004bedf8 LEA ESI,[EBP+0x1b4]
        int16_t *dst = &pRec->awGuidedIds[0];                // 0x004bedf5 LEA ECX,[EBX+0x51]
        for (int i = 0; i < self->guidedCount; ++i)          // 0x004bee12 re-read; JL 0x004bee21
            dst[i] = g[i] ? (int16_t)g[i]->saveId1c8 : (int16_t)-1;
    }
    pRec->bGuidedCount = (uint8_t)self->guidedCount;         // 0x004bee23-29
    pRec->i1ec = self->field1ec;                             // 0x004bee2c
    pRec->i1f0 = self->field1f0;                             // 0x004bee35
    pRec->b1f4 = (uint8_t)self->i1f4;                        // 0x004bef2b
    pRec->b1f8 = (uint8_t)self->field1f8;                    // 0x004bef34
    COPY_FLOAT_RAW(pRec->posX, self->posX);                  // 0x004bef3d
    COPY_FLOAT_RAW(pRec->posZ, self->posZ);                  // 0x004bef46
    COPY_FLOAT_RAW(pRec->prevPosX204, self->prevPosX204);    // 0x004bef4f (canonical
    COPY_FLOAT_RAW(pRec->prevPosZ208, self->prevPosZ208);    // 0x004bef58  names, not reply "PosY")
    COPY_FLOAT_RAW(pRec->heading, self->heading);            // 0x004bef61
    COPY_FLOAT_RAW(pRec->prevHeading210, self->prevHeading210); // 0x004bef6a
    COPY_FLOAT_RAW(pRec->f218, self->f218);                  // 0x004bef76
    COPY_FLOAT_RAW(pRec->f21c, self->f21c);                  // 0x004bef82
    COPY_FLOAT_RAW(pRec->f220, self->f220);                  // 0x004bef8e
    memcpy(pRec->block224, (const uint8_t *)self + 0x224,    // 31 dword copies
           0x7c);                                            // 0x004bf058-0x004bf1c6
    pRec->bAC = self->byteAC;                                // 0x004bf1cc
    pRec->bTeam = (uint8_t)self->team;                       // 0x004bf1d8
    pRec->b2a4 = (uint8_t)self->buildActive2a4;              // 0x004bf1e4
    pRec->b2a8 = (uint8_t)self->scriptVelCmd2a8;             // 0x004bf1f0
    pRec->i2ac = self->turnThrustBits2ac;                             // 0x004bf1fc
    pRec->i2b0 = self->passiveTurnThrustBits2b0;                             // 0x004bf208
    pRec->b2b4 = (uint8_t)self->scriptAccelCmd2b4;           // 0x004bf214
    pRec->b2b8 = self->byte2b8;                              // 0x004bf220
    pRec->i2bc = self->fwdThrustBits2bc;                             // 0x004bf22c
    pRec->i2c0 = self->brakeThrustBits2c0;                             // 0x004bf238
    pRec->i2c4 = self->boostThrustBits2c4;                             // 0x004bf244
    pRec->i2c8 = self->passiveFwdThrustBits2c8;                             // 0x004bf250
    pRec->b2cc = self->byte2cc;                              // 0x004bf25c
    pRec->b2d0 = self->byte2d0;                              // 0x004bf268
    pRec->i2d4 = self->field2d4;                             // 0x004bf274
    pRec->i2d8 = self->field2d8;                             // 0x004bf280
    pRec->i2dc = self->field2dc;                             // 0x004bf28c
    pRec->flags2e0 = self->flags2e0;                         // 0x004bf298
    pRec->i2e8 = self->field2e8;                             // 0x004bf2a4 (fort +0x2e4 gap)
    for (int i = 0; i < 0x21; ++i)                           // byte loop 0x004bf2b2-c4
        pRec->name2ed[i] = self->name2ed[i];
    pRec->timer310 = (uint32_t)self->timer310;               // 0x004bf2c6
    pRec->timer314 = (uint32_t)self->timer314;               // 0x004bf2d8
    memcpy(&pRec->au31c[0], (const uint8_t *)self + 0x31c,   // one loop copies both
           0x100);                                           // 0x004bef9a-0x004befbd
    // 0x41c..0x433 (incl f42c/f430 bits): asm 004befbf-0x004bf007 copies SIX independent
    // dwords; do the same per field (M144-55: the old 0x18-byte memcpy ran past
    // field41c[4] into f42c/f430 - a cross-subobject copy, UB though behaviourally equal).
    pRec->i41c = self->field41c[0];                          // 004befbf/cb
    pRec->i420 = self->field41c[1];                          // 004befd1/d7
    pRec->i424 = self->field41c[2];                          // 004befdd/e3
    pRec->i428 = self->field41c[3];                          // 004befe9/ef
    memcpy(&pRec->i42c, &self->f42c, 4);                     // 004beff5/fb float bits
    memcpy(&pRec->i430, &self->f430, 4);                     // 004bf001/07 float bits
    memcpy(&pRec->au434[0], (const uint8_t *)self + 0x434,   // 0x434..0x493 -> +0x281/
           0x60);                                            // +0x2c1 pair loop 0x004bf027
    pRec->b494 = (uint8_t)self->histRingIdx494;              // 0x004bf04c: BYTE load of the DWORD
    pRec->i318 = self->field318;                             // 0x004bf2e4 (after 0x314)
    pRec->b498 = self->byte498;                              // 0x004bf2f0
    memcpy(pRec->au49c, (const uint8_t *)self + 0x49c,       // REP MOVSD 0x004bf307
           0x78);
    pRec->b514 = (uint8_t)self->i514;                        // 0x004bf309
    pRec->b518 = self->byte518;                              // 0x004bf315
    pRec->w51c = (int16_t)self->field51c;                    // 0x004bf321-28
    pRec->w520 = (int16_t)self->field51c;                    // 0x004bf32f-36: ORIGINAL
                                                             // copy-paste bug, fort +0x51c
                                                             // read again; +0x520 unused
    pRec->b524 = self->byte524;                              // 0x004bf33d
    pRec->i52c = *(const uint32_t *)                        // 0x004bf349 (pad_52c unnamed)
        ((const uint8_t *)self + 0x52c);
    pRec->bQueueCount = (uint8_t)self->queueCount528;        // 0x004bf355
    {   // repair/build queue: MOVSX'd snapshotted bound (0x004bf361/0x004bf43b-4a)
        int queueN = (int)(int8_t)self->queueCount528;
        const SRepairQueueItem *q = (const SRepairQueueItem *)self->queue530;
        SSaveRepairQueueItem *d = &pRec->queue[0];
        for (int i = 0; i < queueN; ++i) {
            d[i].wDefIdx = q[i].compDef                      // 0x004bf37c-0x004bf3a0
                ? (int16_t)(((intptr_t)q[i].compDef - (intptr_t)g_unitRecordBlock_576988) / 0x268)
                : (int16_t)-1;
            d[i].u04 = q[i].u04;                             // 0x004bf3a4
            d[i].b08 = q[i].b08;                             // 0x004bf3a8
            d[i].u0c = q[i].u0c;                             // 0x004bf3ae
            d[i].u10 = q[i].u10;                             // 0x004bf3b4
            d[i].u14 = q[i].u14;                             // dword 0x004bf3ba/3bd
            d[i].b18 = q[i].b18;                             // byte  0x004bf3c0/3c3
            d[i].u1c = q[i].u1c;                             // dword 0x004bf3c6/3c9
            d[i].b20 = q[i].b20;                             // byte  0x004bf3cc/3cf
            for (int j = 0; j < 8; ++j)                      // 0x004bf3e0-0x004bf403
                d[i].awCompIds[j] = q[i].apComps[j]
                    ? (int16_t)q[i].apComps[j]->saveId14c : (int16_t)-1;
            for (int j = 0; j < 4; ++j)                      // 0x004bf413-0x004bf426
                d[i].au34[j] = q[i].au44[j];
            d[i].wUiNodeId = q[i].node54                     // 0x004bf428-0x004bf437
                ? (int16_t)*(const int32_t *)((const uint8_t *)q[i].node54 + 0x14)
                : (int16_t)-1;
        }
    }
    *(uint8_t *)((uint8_t *)pRec + 0x156b)                   // 0x004bf450-5c: immediately
        = (uint8_t)self->selectedCount1b30;                  // after the 64 queue entries
    memcpy((uint8_t *)pRec + 0x156c,                         // REP MOVSD 0x004bf46d:
           (const uint8_t *)self + 0x1b38, 0x32 * 4);        // fort 0x1b38..0x1bff
    {   // AI world-object register: DWORD saveId164 (not WORD), -1 when NULL
        CEditorPlacedObject *wo = (CEditorPlacedObject *)(intptr_t)self->field1c00;
        pRec->aiWorldObjId = wo ? (wo->saveId164) : -1;      // 0x004bf46f-0x004bf484
    }
    pRec->u1c04 = self->scriptRevealMask1c04;                // 0x004bf48a
    pRec->b1c08 = (uint8_t)self->weaponCount1c08;            // 0x004bf496
    pRec->b1c0c = (uint8_t)self->poweredWeaponCount1c0c;     // 0x004bf4a2
    memcpy(&pRec->attract1c10, &self->attract, 4);           // float bits 0x004bf4ae
    pRec->b1c14 = (uint8_t)self->field1c14;                  // 0x004bf4ba
    pRec->i1c28 = self->field1c28;                           // 0x004bf4c6
    pRec->i1c2c = self->field1c2c;                           // 0x004bf4d2
    pRec->i1c30 = self->normMassBits1c30;                           // 0x004bf4de
    pRec->i1c34 = self->controlsLocked1c34;                           // 0x004bf4ea
    {   // target fortress list 1 (+0x1c38 = primaryFortress entry 0; MOVSX bound
        // snapshot DEC/JNZ 0x004bf538-3a; byte ids, -1 = 0xff): 0x004bf4f6-0x004bf53a
        int n = (int)(int8_t)self->targetFortCount1d38;
        pRec->bCount1d38 = (uint8_t)self->targetFortCount1d38;
        CFortress *const *list = &self->primaryFortress;
        const uint32_t *src = &self->auTargetFortData1_1c58[0];
        int8_t *ids = &pRec->anTargetFortIds1[0];
        uint32_t *dat = &pRec->auTargetFortData1[0];
        for (int i = 0; i < n; ++i) {
            ids[i] = list[i] ? (int8_t)list[i]->entityId28 : (int8_t)-1; // [ECX+0x28] 0x004bf51e
            dat[i] = src[i];                                           // 0x004bf52f
        }
    }
    {   // list 2 (0x004bf53c-0x004bf580)
        int n = (int)(int8_t)self->targetFortCount1d3c;
        pRec->bCount1d3c = (uint8_t)self->targetFortCount1d3c;
        CFortress *const *list = (CFortress *const *)&self->apTargetFortList2_1c78[0];
        const uint32_t *src = &self->auTargetFortData2_1c98[0];
        int8_t *ids = &pRec->anTargetFortIds2[0];
        uint32_t *dat = &pRec->auTargetFortData2[0];
        for (int i = 0; i < n; ++i) {
            ids[i] = list[i] ? (int8_t)list[i]->entityId28 : (int8_t)-1; // 0x004bf564
            dat[i] = src[i];                                            // 0x004bf573
        }
    }
    {   // placed-object list 1 (0x004bf582-0x004bf5ca): WORD saveId164 ids
        int n = (int)(int8_t)self->targetObjCount1d40;
        pRec->bCount1d40 = (uint8_t)self->targetObjCount1d40; // store between TEST/JLE
        CEditorPlacedObject *const *list =
            (CEditorPlacedObject *const *)&self->apTargetObjList1_1cb8[0];
        const uint32_t *src = &self->auTargetObjData1_1cd8[0];
        int16_t *ids = &pRec->awTargetObjIds1[0];
        uint32_t *dat = &pRec->auTargetObjData1[0];
        for (int i = 0; i < n; ++i) {
            ids[i] = list[i] ? (int16_t)list[i]->saveId164 : (int16_t)-1; // 0x004bf5ae
            dat[i] = src[i];                                              // 0x004bf5be
        }
    }
    {   // placed-object list 2 (0x004bf5cc-0x004bf614)
        int n = (int)(int8_t)self->targetObjCount1d44;
        pRec->bCount1d44 = (uint8_t)self->targetObjCount1d44;
        CEditorPlacedObject *const *list =
            (CEditorPlacedObject *const *)&self->apTargetObjList2_1cf8[0];
        const uint32_t *src = &self->auTargetObjData2_1d18[0];
        int16_t *ids = &pRec->awTargetObjIds2[0];
        uint32_t *dat = &pRec->auTargetObjData2[0];
        for (int i = 0; i < n; ++i) {
            ids[i] = list[i] ? (int16_t)list[i]->saveId164 : (int16_t)-1; // 0x004bf5f8
            dat[i] = src[i];                                              // 0x004bf608
        }
    }
    pRec->b1d48 = (uint8_t)self->field1d48;                  // 0x004bf616
    pRec->i1d50 = self->field1d50;                           // stored BEFORE i1d4c
    pRec->i1d4c = self->field1d4c;                           // (0x004bf627 / 0x004bf633)
    pRec->i1d58 = self->field1d58;                           // BEFORE i1d54
    pRec->i1d54 = self->field1d54;                           // (0x004bf63f / 0x004bf64b)
    pRec->i1d5c = self->sensorScanMs1d5c;                           // 0x004bf657 (WriteSaveChunks
    pRec->i1d60 = self->nextSensorScanMs1d60;                           // pre-zeroed +0x1718..+0x1720
    pRec->i1d64 = self->field1d64;                           // before the call, 0x004bec92)
    // 0x1d68..0x1d74 floats -> record dwords: asm 004bf67b-0x004bf6a5 = FOUR independent
    // dword MOVs (verified M144-55); one 0x10-byte memcpy crossed the f1d68/f1d6c/
    // floatstone/techLevel_1d74 members, UB though equal. Copy each dword in its object.
    memcpy(&pRec->i1d68, &self->f1d68, 4);                   // 004bf67b/81
    memcpy(&pRec->i1d6c, &self->f1d6c, 4);                   // 004bf687/8d
    memcpy(&pRec->i1d70, &self->floatstone, 4);              // 004bf693/99
    memcpy(&pRec->i1d74, &self->techLevel_1d74, 4);          // 004bf69f/a5
    pRec->b1d78 = (uint8_t)self->race_1d78;                  // 0x004bf6ab
    pRec->b1d79 = self->byte1d79;                            // 0x004bf6b7
    pRec->flags1d7c = self->flags1d7c;                       // 0x004bf6c3
    memcpy(&pRec->grid5784[0][0], &self->hexFlags[0][0],     // nested 32x32 dword loop
           0x1000);                                          // 0x004bf6cf-0x004bf6ee
    auto serializeAiScript = RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *),
                                     0x004c0d40);            // ECX = regBlock1b34
    serializeAiScript(self->regBlock1b34, pRec->aiScript);   // 0x004bf6f0-0x004bf6fd, RET 4
}
RE_REPLACE_SIG(0x004bed60, CFortress_SerializeToSaveRecord,
               "asource/savegame.cpp", "51538b5c24");
    // first 5 exe bytes 51 53 8b 5c 24 (PUSH ECX; PUSH EBX; MOV EBX,[ESP+0xC]); reply sig
    // "51538b5c240c" trimmed to 5 per the check_hooks rule (memory note).

// ---------- 0x004c0d40 / 0x004c0fe0 (M057, I43 chunk 1) ----------
// Id-snapshot helper for the script-VM save records: every register entry / singleton is
// TEST reg,reg / JZ -> OR reg,0xffffffff / else MOV reg,[X+idOff], and only the LOW WORD
// is stored (66 89). NULL therefore saves as 0xffff, and a DWORD id is truncated.
static inline uint16_t VmIdOrFFFF(const void *p, int idOff) {
    if (p == NULL) return (uint16_t)0xffff;
    return (uint16_t)*(const uint32_t *)((const uint8_t *)p + idOff);
}

// 0x004c0d40: CScriptVM_SerializeAIScriptToRecord - __thiscall(CScriptVM *self,
// uint8_t *rec), RET 4 (c2 04 00 at 0x004c0fd0, caller does not clean; RE_FUNC call site
// above and 0x004c12b0's twin both use it). self = the per-fortress script VM
// (CFortress+0x1b34 regBlock1b34, CScriptVM size 0x1284 - scriptvm.h), rec = the
// 0x1195-byte aiScript blob at SSaveFortressRecord+0x273a. Body read COMPLETE this
// session: decomp/strat_all.asm lines 248130-248349; every offset below is asm-verified
// (reply M057 checked: matches the asm everywhere).
void __attribute__((thiscall)) CScriptVM_SerializeAIScriptToRecord(CScriptVM *self,
                                                                   uint8_t *rec) {
    rec[0x00] = (uint8_t)self->bResetEntryPoint;              // 0x004c0d48 low byte only
    rec[0x01] = (uint8_t)self->nEntryIndex;                   // 0x004c0d4e
    *(uint32_t *)(rec + 0x02) = self->uWaitUntilTick;         // 0x004c0d54
    rec[0x06] = (uint8_t)self->nYieldFlag;                    // 0x004c0d5a
    *(uint16_t *)(rec + 0x07) = (uint16_t)self->unk_10;       // 0x004c0d60 WORD only
    rec[0x09] = (uint8_t)self->unk_14;                        // 0x004c0d68
    // byte-code offset: MOV CX,[EAX+0x18]; SUB CX,[EAX+0xb0] (0x004c0d6e-0x004c0d72)
    *(uint16_t *)(rec + 0x0a) = (uint16_t)(self->pIp - self->pCodeBase);
    memcpy(rec + 0x0c, self->abStack, 0x80);                  // LEA pair + REP MOVSD 0x20
                                                              // dwords 0x004c0d79-0x004c0d88
    // eval-stack pointer delta, byte-truncated (SUB DL,AL; SUB DL,0x1C
    // 0x004c0d8a-0x004c0d97)
    rec[0x8c] = (uint8_t)(self->pStackPtr - (uint8_t *)self - 0x1c);
    // pRegsA: 16 dwords copied UNCONDITIONALLY (loop bound 0x40 bytes, NOT nRegsA;
    // ESI = [EAX+0xb4] re-read every iteration at 0x004c0da3)
    for (int off = 0; off < 0x40; off += 4)
        *(uint32_t *)(rec + 0x8d + off) = (uint32_t)self->pRegsA[off >> 2]; // 0x004c0da3-0x004c0db9
    // four pointer-array registers, 4 ENTRIES each (CMP ECX,0x10 with ECX += 4; the
    // fortress VM's arrays hold exactly 4). Entry id fields: fortress entityId28,
    // world-object saveId164, component saveId14c, projectile saveId1c8.
    const void *const *regs;
    regs = (const void *const *)self->pRegsB;                 // 0x004c0dc3 LAB
    for (int i = 0; i < 4; ++i)
        *(uint16_t *)(rec + 0xcd + i * 2) = VmIdOrFFFF(regs[i], 0x28);
    regs = (const void *const *)self->pRegsC;                 // 0x004c0dee LAB
    for (int i = 0; i < 4; ++i)
        *(uint16_t *)(rec + 0xd5 + i * 2) = VmIdOrFFFF(regs[i], 0x164);
    regs = (const void *const *)self->pRegsD;                 // 0x004c0e1c LAB
    for (int i = 0; i < 4; ++i)
        *(uint16_t *)(rec + 0xdd + i * 2) = VmIdOrFFFF(regs[i], 0x14c);
    regs = (const void *const *)self->pRegsE;                 // 0x004c0e4a LAB
    for (int i = 0; i < 4; ++i)
        *(uint16_t *)(rec + 0xe5 + i * 2) = VmIdOrFFFF(regs[i], 0x1c8);
    // singleton register pointers 0x004c0e70-0x004c0f5c (+0xf4..+0x114, CScriptVM
    // scriptvm.h; the plain uint32_t slots are pointer views here per the derefs)
    *(uint16_t *)(rec + 0xed) = VmIdOrFFFF(self->pOwnerFortress, 0x28);
    *(uint16_t *)(rec + 0xef) = VmIdOrFFFF(self->pFortressReg2, 0x28);
    *(uint16_t *)(rec + 0xf1) = VmIdOrFFFF(self->pCurFortress, 0x28);
    *(uint16_t *)(rec + 0xf3) = VmIdOrFFFF(self->pCurEditorObj, 0x164);
    *(uint16_t *)(rec + 0xf5) = VmIdOrFFFF((const void *)(uintptr_t)self->unk_104, 0x164);
    *(uint16_t *)(rec + 0xf7) = VmIdOrFFFF(self->pCurComponent, 0x14c);
    *(uint16_t *)(rec + 0xf9) = VmIdOrFFFF((const void *)(uintptr_t)self->unk_10c, 0x14c);
    *(uint16_t *)(rec + 0xfb) = VmIdOrFFFF((const void *)(uintptr_t)self->unk_110, 0x1c8);
    *(uint16_t *)(rec + 0xfd) = VmIdOrFFFF((const void *)(uintptr_t)self->unk_114, 0x1c8);
    rec[0xff] = (uint8_t)self->consoleWriteIdx;               // 0x004c0f63 low byte only
    memcpy(rec + 0x100, self->consoleLines, 0x1000);          // REP MOVSD 0x400 dwords
                                                              // 0x004c0f6f-0x004c0f80
    memcpy(rec + 0x1100, self->consoleLineColors, 0x10);      // 4 explicit DWORDs
                                                              // 0x004c0f82-0x004c0fa1
    // FAITHFUL BUG (reply claim CONFIRMED at 0x004c0fa6-0x004c0fb8): the byte loop copies
    // vm+0x1131..0x1134 (bButtonFlags) -> rec+0x1110..0x1113; rec[0x1114] (vm+0x1130,
    // bFlag1130) is NEVER written, although the twin deserialize 0x004c12b0 reads it.
    for (int i = 0; i < 4; ++i)
        rec[0x1110 + i] = self->bButtonFlags[i];
    memcpy(rec + 0x1115, self->szButtonLabel, 0x80);          // REP MOVSD 0x20 dwords
                                                              // 0x004c0fba-0x004c0fcb
}
RE_REPLACE_SIG(0x004c0d40, CScriptVM_SerializeAIScriptToRecord,
               "asource/savegame.cpp", "8bc1558b6c");
    // first 5 exe bytes 8b c1 55 8b 6c (MOV EAX,ECX; PUSH EBP; MOV EBP,[ESP+8]); reply
    // sig "8bc1558b6c2408" trimmed to 5 per the check_hooks rule (memory note).

// 0x004c0fe0: CScriptVM_SerializeMissionScriptToRecord - __thiscall(CScriptVM *self,
// uint8_t *rec), RET 4 (c2 04 00 at 0x004c12a6; caller does not clean). Packs the one
// mission VM (0x005bdeac, CScriptVM) into a 0x12E1-byte record. Same head as 0x004c0d40
// but the mission arrays: pRegsA 64 dwords (CMP 0x100), pRegsB/C/D 16 entries each,
// pRegsE 4; NO bButtonFlags copy (single rec[0x1218] = bFlag1135 instead) and the three
// objective strings instead of the button labels. Body read COMPLETE this session:
// decomp/strat_all.asm lines 248350-248575 (reply M057 matches the asm everywhere).
void __attribute__((thiscall)) CScriptVM_SerializeMissionScriptToRecord(CScriptVM *self,
                                                                        uint8_t *rec) {
    rec[0x00] = (uint8_t)self->bResetEntryPoint;              // 0x004c0fe8
    rec[0x01] = (uint8_t)self->nEntryIndex;                   // 0x004c0fed
    *(uint32_t *)(rec + 0x02) = self->uWaitUntilTick;         // 0x004c0ff3
    rec[0x06] = (uint8_t)self->nYieldFlag;                    // 0x004c0ff9
    *(uint16_t *)(rec + 0x07) = (uint16_t)self->unk_10;       // 0x004c0fff WORD only
    rec[0x09] = (uint8_t)self->unk_14;                        // 0x004c1007
    *(uint16_t *)(rec + 0x0a) = (uint16_t)(self->pIp - self->pCodeBase); // SUB CX 0x004c100d-0x004c1011
    memcpy(rec + 0x0c, self->abStack, 0x80);                  // REP MOVSD 0x20 dwords
                                                              // 0x004c1018-0x004c1027
    rec[0x8c] = (uint8_t)(self->pStackPtr - (uint8_t *)self - 0x1c); // byte delta
                                                              // 0x004c1029-0x004c1036
    // pRegsA: 64 dwords (mission nRegsA = 0x40; ESI re-read from +0xb4 per iteration)
    for (int off = 0; off < 0x100; off += 4)                  // 0x004c1042-0x004c105b
        *(uint32_t *)(rec + 0x8d + off) = (uint32_t)self->pRegsA[off >> 2];
    // register pointer arrays: fortress ids (+0x28) x16, world-object ids (+0x164) x16,
    // component ids (+0x14c) x16, projectile ids (+0x1c8) x4
    const void *const *regs;
    regs = (const void *const *)self->pRegsB;                 // 0x004c1065 LAB
    for (int i = 0; i < 16; ++i)
        *(uint16_t *)(rec + 0x18d + i * 2) = VmIdOrFFFF(regs[i], 0x28);
    regs = (const void *const *)self->pRegsC;                 // 0x004c1090 LAB
    for (int i = 0; i < 16; ++i)
        *(uint16_t *)(rec + 0x1ad + i * 2) = VmIdOrFFFF(regs[i], 0x164);
    regs = (const void *const *)self->pRegsD;                 // 0x004c10be LAB
    for (int i = 0; i < 16; ++i)
        *(uint16_t *)(rec + 0x1cd + i * 2) = VmIdOrFFFF(regs[i], 0x14c);
    regs = (const void *const *)self->pRegsE;                 // 0x004c10ec LAB
    for (int i = 0; i < 4; ++i)
        *(uint16_t *)(rec + 0x1ed + i * 2) = VmIdOrFFFF(regs[i], 0x1c8);
    // singleton register pointers 0x004c1112-0x004c11fe (same fields as 0x004c0d40)
    *(uint16_t *)(rec + 0x1f5) = VmIdOrFFFF(self->pOwnerFortress, 0x28);
    *(uint16_t *)(rec + 0x1f7) = VmIdOrFFFF(self->pFortressReg2, 0x28);
    *(uint16_t *)(rec + 0x1f9) = VmIdOrFFFF(self->pCurFortress, 0x28);
    *(uint16_t *)(rec + 0x1fb) = VmIdOrFFFF(self->pCurEditorObj, 0x164);
    *(uint16_t *)(rec + 0x1fd) = VmIdOrFFFF((const void *)(uintptr_t)self->unk_104, 0x164);
    *(uint16_t *)(rec + 0x1ff) = VmIdOrFFFF(self->pCurComponent, 0x14c);
    *(uint16_t *)(rec + 0x201) = VmIdOrFFFF((const void *)(uintptr_t)self->unk_10c, 0x14c);
    *(uint16_t *)(rec + 0x203) = VmIdOrFFFF((const void *)(uintptr_t)self->unk_110, 0x1c8);
    *(uint16_t *)(rec + 0x205) = VmIdOrFFFF((const void *)(uintptr_t)self->unk_114, 0x1c8);
    rec[0x207] = (uint8_t)self->consoleWriteIdx;              // 0x004c1205 low byte only
    memcpy(rec + 0x208, self->consoleLines, 0x1000);          // REP MOVSD 0x400 dwords
                                                              // 0x004c1211-0x004c1222
    memcpy(rec + 0x1208, self->consoleLineColors, 0x10);      // 4 explicit DWORDs
                                                              // 0x004c1224-0x004c124f
    memcpy(rec + 0x1219, self->szObjective1, 0x40);           // REP MOVSD 0x10 dwords
                                                              // 0x004c1246-0x004c1257
    memcpy(rec + 0x1259, self->szObjective2, 0x40);           // 0x004c1259-0x004c126a
    memcpy(rec + 0x1299, self->szObjective3, 0x40);           // 0x004c126c-0x004c127d
    rec[0x1218] = self->bFlag1135;                            // single byte 0x004c127f
    *(uint32_t *)(rec + 0x12d9) = self->unk_127c;             // 0x004c128c
    *(uint32_t *)(rec + 0x12dd) = self->unk_1280;             // 0x004c1298
}
RE_REPLACE_SIG(0x004c0fe0, CScriptVM_SerializeMissionScriptToRecord,
               "asource/savegame.cpp", "8bc1538b5c");
    // first 5 exe bytes 8b c1 53 8b 5c (MOV EAX,ECX; PUSH EBX; MOV EBX,[ESP+8]); reply
    // sig "8bc1538b5c2408" trimmed to 5 per the check_hooks rule (memory note).

// ============================================================================
// 0x004bf710  CFortress_DeserializeFromSaveRecord  (I42 chunk 5, session 176)
// __thiscall(CFortress *self in ECX -> EBP at 0x004bf719, SSaveFortressRecord *
// pRec: MOV EBX,[ESP+0x28] 0x004bf714; RET 0x4 at 0x004c0d3d, size 5677 per
// fnctx). Unpacks the 0x38cf-byte chunk-2 record back into a CFortress; the sole
// caller is the still-original CFortress_LoadFromSaveStream 0x0042d690
// (CALL 0x004bf710 at 0x0042d77f, fnctx callers this session).
// Pointer fields resolve through the save-fixup manager 0x005bdef0; the original
// INLINES the resolve/queue logic at every site (12 blocks, same shape - the
// grow-on-full / memmove / append tail is the inlined CDynArray_InsertAt
// 0x00409c40, same factoring decision as CUIWindow_DeserializeBaseFromSaveRecord
// above, so all appends here call the real helper):
//   id == -1        -> store NULL                       (CMP SI,-0x1 0x004bf740)
//   table[id] != 0  -> store table[id]                  (0x004bf75a-64)
//   else 8-byte SSavePointerFixupEntry via Mem_Alloc 0x00523420 (NO NULL test),
//   entry.nTargetId = WORD id (MOV [EAX],SI 0x004bf772 - entry bytes 2..3 stay
//   uninitialised), entry.ppFieldToPatch = target, append to the queue (NULL
//   queue or realloc failure -> entry dropped, the field keeps its old value).
// queue / lookup pairs per entity kind (MOV EDX,[ECX+N] / MOV ESI,[ECX+M], seen
// this session): ui nodes pQueue4 +0x20 / pLookupTable4 +0x38 (0x004bf755-5a,
// 0x004bf785); projectiles pQueue1 +0x08 / pLookupTable1 +0x2c (0x004bf986,
// 0x004bf9b0). Fortress registration uses pLookupTable0 +0x28 (0x004bf729).
// Faithful quirks (all visible in the asm this session):
//  - entityId28 = MOVSX of the record BYTE +0x00 (0x004bf71b), registered into
//    pLookupTable0 with that sign-extended value (0x004bf733 MOV [EDX+EAX*4],EBP).
//  - guided loop: bound = MOVSX of the record BYTE +0x61 RE-READ every iteration
//    (MOVSX 0x004bfcb8 / JL 0x004bfcb8), NO cap at 8: ids past +0x061 read record
//    garbage and pointers past guided[8] are written (into guidedCount 0x1d4 and
//    further) - mirrors the serialize overflow bug.
//  - EBP (= self) is clobbered by the queue pointer inside the guided block and
//    restored from the [ESP+0x14] stack slot (0x004bfbe6 / 0x004bfcbe); the C
//    helper factoring keeps that invisible.
//  - MOVSX byte/WORD record fields are stored as full DWORDs into fort BYTE+pad
//    slots (0x13c, 0x150, 0x15c, 0x164, 0x168, 0x19c, 0x1a8: e.g. 0x004bfce2),
//    overwriting the pad exactly like the original.
//  - COPY-PASTE mirror (digest 1.3): see the 51c/520 stores below.
// REPLY CHECK (M056_reply 0x004bf710, verified slice by slice): all 12 fixup
// blocks have the same shape (reply table note CORRECT); but the reply read
// m_nSaveId as int32 (record is BYTE+MOVSX), used m_nProjCount_1d4 as the guided
// bound (it is bGuidedCount byte re-read), read m_nField_13c as int32 from a
// record BYTE, and invented separate resolved-tables/queues per entity (the
// manager's 5 queue/lookup pairs are indexed as above). Fort field names follow
// the canonical src (hud18/hud1c/prevPosX204/prevPosZ208/guided/guidedCount),
// not the reply's m_ guesses.
// ============================================================================

namespace {

// One inline fixup block of 0x004bf710 (and shape-twins of the 0x004c5fb0
// window version above): resolve id against ppTable, else queue an entry on
// pQueue. insert_fn = CDynArray_InsertAt 0x00409c40 (append via index -1).
static void SaveFixup_ResolveOrQueue(int16_t nId, void **ppField, void **ppTable,
                                     CDynArray *pQueue, CDynArray_InsertAtFn insert_fn)
{
    if (nId == -1) {                                   // CMP SI,-0x1 0x004bf740
        *ppField = NULL;
        return;
    }
    void *pResolved = ppTable[nId];                    // 0x004bf75a-60 (no bounds check)
    if (pResolved != NULL) {
        *ppField = pResolved;
        return;
    }
    SSavePointerFixupEntry *pEntry =
        (SSavePointerFixupEntry *)crt_operator_new(8);
    pEntry->nTargetId = nId;                           // MOV word [EAX],SI 0x004bf772
    pEntry->ppFieldToPatch = ppField;                  // 0x004bf775
    insert_fn(pQueue, &pEntry, -1);                    // inlined append at nCount
}

} // anonymous namespace

void __attribute__((thiscall)) CFortress_DeserializeFromSaveRecord(CFortress *self,
                                                                   const SSaveFortressRecord *pRec)
{
    auto insert_fn = RE_FUNC(CDynArray_InsertAtFn, 0x00409c40);
    CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;

    self->entityId28 = (int32_t)(int8_t)pRec->bEntityId;          // MOVSX 0x004bf71b,
    fixups->pLookupTable0[self->entityId28] = self;               // store 0x004bf71e,
                                                                  // reg 0x004bf721-33
    self->flags10 = pRec->flags10;                                // 0x004bf736-39
    SaveFixup_ResolveOrQueue(pRec->wHud18Id, (void **)&self->hud18,       // block 0x004bf73c
                             fixups->pLookupTable4, fixups->pQueue4, insert_fn);
    SaveFixup_ResolveOrQueue(pRec->wHud1cId, (void **)&self->hud1c,       // block 0x004bf83d
                             fixups->pLookupTable4, fixups->pQueue4, insert_fn);
    *(uint32_t *)((uint8_t *)self + 0x20) = 0;                    // 0x004bf940
    self->b12c = (int8_t)pRec->b12c;                              // byte 0x004bf947-4a
    self->ownerId = (int8_t)pRec->bOwnerId;                       // byte 0x004bf950-53
    self->field130 = pRec->i130;                                  // 0x004bf959-5c
    SaveFixup_ResolveOrQueue(pRec->wProj1acId, (void **)&self->proj1ac,   // block 0x004bf962
                             fixups->pLookupTable1, fixups->pQueue1, insert_fn);
    SaveFixup_ResolveOrQueue(pRec->wProj1b0Id, (void **)&self->proj1b0,   // block 0x004bfa68
                             fixups->pLookupTable1, fixups->pQueue1, insert_fn);
    // guided[]: bound = MOVSX record byte +0x61 RE-READ every iteration (0x004bfcb8),
    // NO cap at 8 (the original walks guided past its end like the serialize side
    // walked the record - faithful bug, header quirk above)
    for (int32_t i = 0; i < (int32_t)(int8_t)pRec->bGuidedCount; ++i)      // 0x004bfb6c-0x004bfcb8
        SaveFixup_ResolveOrQueue(pRec->awGuidedIds[i], (void **)&self->guided[i],
                                 fixups->pLookupTable1, fixups->pQueue1, insert_fn);
    self->guidedCount = (int32_t)(int8_t)pRec->bGuidedCount;      // MOVSX 0x004bfcc2-cc
    self->field1ec = pRec->i1ec;                                  // 0x004bfccc-cf
    self->field1f0 = pRec->i1f0;                                  // 0x004bfcd5-d8
    *(int32_t *)((uint8_t *)self + 0x13c)
        = (int32_t)(int8_t)pRec->b13c;                            // MOVSX+dword 0x004bfcde-e2
    self->field140 = pRec->i140;                                  // 0x004bfce8-eb
    self->field144 = pRec->i144;                                  // 0x004bfcf1-f4
    self->field148 = x87_ftol((long double)pRec->f148);                         // FLD+__ftol 0x004bfcfa-0202
    self->buildActive14c = (int32_t)(int8_t)pRec->bBuildActive14c; // MOVSX+dword 0x004bfd08-0e
    if (self->buildActive14c != 0) {                              // TEST 0x004bfd0c
        *(int32_t *)((uint8_t *)self + 0x150)
            = (int32_t)(int8_t)pRec->b150;                        // 0x004bfd16-1a
        self->field154 = pRec->i154;                              // 0x004bfd20-23
        self->field158 = pRec->i158;                              // 0x004bfd29-2c
        *(int32_t *)((uint8_t *)self + 0x15c)
            = (int32_t)(int8_t)pRec->b15c;                        // 0x004bfd32-36
        if (pRec->wBuildDefIdx == -1) {                           // CMP AX,0xffff 0x004bfd40
            self->buildDef160 = NULL;                             // XOR 0x004bfd46
        } else {                                                  // LEA 9x/19x/77x/*8 chain
            self->buildDef160 = (CComponentDef *)                 // = idx*0x268 + base
                (g_unitRecordBlock_576988
                 + (uint32_t)(int32_t)pRec->wBuildDefIdx * 0x268); // 0x004bfd4a-5d
        }
        *(int32_t *)((uint8_t *)self + 0x168)
            = (int32_t)(int8_t)pRec->b168;                        // 0x004bfd63-67 (BEFORE 164)
        *(int32_t *)((uint8_t *)self + 0x164)
            = (int32_t)(int8_t)pRec->b164;                        // 0x004bfd6d-71
    }
    {   // nine low WORDs -> DWORDS at fort +0x16c..+0x18c (loop 0x004bfd77-0x004bfd91)
        int32_t *dst = (int32_t *)&self->field16c;
        for (int32_t i = 0; i < 9; ++i)
            dst[i] = (int32_t)pRec->aw16c[i];
    }
    self->field190 = pRec->i190;                                  // 0x004bfd93-96
    self->field194 = pRec->i194;                                  // 0x004bfd9c-9f
    *(int32_t *)((uint8_t *)self + 0x19c)
        = (int32_t)(int8_t)pRec->b19c;                            // MOVSX+dword 0x004bfda5-a9
    self->deathTimer1a0 = (int32_t)pRec->w1a0;                    // MOVSX WORD 0x004bfdb3
    self->deathRandSeed1a4 = pRec->i1a4;                          // 0x004bfdb9-bc
    *(int32_t *)((uint8_t *)self + 0x1a8)
        = (int32_t)(int8_t)pRec->b1a8;                            // MOVSX+dword 0x004bfdc2-c6
    self->i1f4 = (int32_t)(int8_t)pRec->b1f4;                     // MOVSX byte 0x004bfdcc-d0
    self->field1f8 = (int32_t)(int8_t)pRec->b1f8;                 // MOVSX byte 0x004bfdd6-da
    COPY_FLOAT_RAW(self->posX, pRec->posX);                       // 0x004bfde0-e3
    COPY_FLOAT_RAW(self->posZ, pRec->posZ);                       // 0x004bfde9-ec
    COPY_FLOAT_RAW(self->prevPosX204, pRec->prevPosX204);         // 0x004bfdf2-f5
    COPY_FLOAT_RAW(self->prevPosZ208, pRec->prevPosZ208);         // 0x004bfdfb-fe
    COPY_FLOAT_RAW(self->heading, pRec->heading);                 // 0x004bfe04-07
    COPY_FLOAT_RAW(self->prevHeading210, pRec->prevHeading210);   // 0x004bfe0d-13
    COPY_FLOAT_RAW(self->f218, pRec->f218);                       // 0x004bfe19-1f
    COPY_FLOAT_RAW(self->f21c, pRec->f21c);                       // 0x004bfe25-2b
    COPY_FLOAT_RAW(self->f220, pRec->f220);                       // 0x004bfe31-37
    for (int32_t i = 0; i < 0x20; ++i) {  // interleaved pair loop 0x004bfe3d-0x004bfe60
        ((uint32_t *)((uint8_t *)self + 0x31c))[i] = pRec->au31c[i]; // [EAX-0x80]->[ECX-0x80]
        ((uint32_t *)((uint8_t *)self + 0x39c))[i] = pRec->au39c[i]; // [EAX-4]->[ECX]
    }
    self->field41c[0] = pRec->i41c;                               // 0x004bfe62-6e
    self->field41c[1] = pRec->i420;                               // 0x004bfe74-7a
    self->field41c[2] = pRec->i424;                               // 0x004bfe80-86
    self->field41c[3] = pRec->i428;                               // 0x004bfe8c-92
    *(uint32_t *)&self->f42c = pRec->i42c;                        // dword bits 0x004bfe98-9e
    *(uint32_t *)&self->f430 = pRec->i430;                        // 0x004bfea4-aa
    for (int32_t i = 0; i < 8; ++i) {  // pair loop 0x004bfec2-0x004bfeed (EDX=[EBX+0x2c1])
        ((uint32_t *)((uint8_t *)self + 0x434))[i * 2]     = pRec->au434[i * 2];
        ((uint32_t *)((uint8_t *)self + 0x434))[i * 2 + 1] = pRec->au434[i * 2 + 1];
        ((uint32_t *)((uint8_t *)self + 0x474))[i]         = pRec->au474[i];
    }
    *(int32_t *)((uint8_t *)self + 0x494)
        = (int32_t)(int8_t)pRec->b494;                            // MOVSX+dword 0x004bfef6
    for (int32_t k = 0; k < 31; ++k)   // unrolled 1:1 dword block, ascends 0x224..0x29c
        ((uint32_t *)((uint8_t *)self + 0x224))[k] = pRec->block224[k];
                                                   // 0x004bfefc-0x004c006a
    *(int32_t *)((uint8_t *)self + 0xac)
        = (int32_t)(int8_t)pRec->bAC;                             // MOVSX+dword 0x004c0070-77
    self->team = (int32_t)(int8_t)pRec->bTeam;                    // MOVSX 0x004c007d-84
    self->buildActive2a4 = (int32_t)(int8_t)pRec->b2a4;           // 0x004c008a-91
    self->scriptVelCmd2a8 = (int32_t)(int8_t)pRec->b2a8;          // 0x004c0097-9e
    self->turnThrustBits2ac = pRec->i2ac;                                  // 0x004c00a4-aa
    self->passiveTurnThrustBits2b0 = pRec->i2b0;                                  // 0x004c00b0-b6
    self->scriptAccelCmd2b4 = (int32_t)(int8_t)pRec->b2b4;        // MOVSX 0x004c00bc-c3
    *(int32_t *)((uint8_t *)self + 0x2b8)
        = (int32_t)(int8_t)pRec->b2b8;                            // byte+pad dword 0x004c00c9-d0
    self->fwdThrustBits2bc = pRec->i2bc;                                  // 0x004c00d6-dc
    self->brakeThrustBits2c0 = pRec->i2c0;                                  // 0x004c00e2-e8
    self->boostThrustBits2c4 = pRec->i2c4;                                  // 0x004c00ee-f4
    self->passiveFwdThrustBits2c8 = pRec->i2c8;                                  // 0x004c00fa-0x004c0100
    *(int32_t *)((uint8_t *)self + 0x2cc)
        = (int32_t)(int8_t)pRec->b2cc;                            // 0x004c0106-0d
    *(int32_t *)((uint8_t *)self + 0x2d0)
        = (int32_t)(int8_t)pRec->b2d0;                            // 0x004c0113-1a
    self->field2d4 = pRec->i2d4;                                  // 0x004c0120-26
    self->field2d8 = pRec->i2d8;                                  // 0x004c012c-32
    self->field2dc = pRec->i2dc;                                  // 0x004c0138-3e
    self->flags2e0 = pRec->flags2e0;                              // 0x004c0144-4a
    self->field2e8 = pRec->i2e8;                                  // 0x004c0150-56
    for (int32_t i = 0; i < 0x21; ++i)                            // byte loop 0x004c015c-70
        self->name2ed[i] = pRec->name2ed[i];
    self->timer310 = pRec->timer310;                              // 0x004c0172-7e
    self->timer314 = pRec->timer314;                              // 0x004c0184-8a
    self->field318 = pRec->i318;                                  // 0x004c0190-96
    self->byte498 = pRec->b498;                                   // byte 0x004c019c-ad
    memcpy((uint8_t *)self + 0x49c, pRec->au49c, 30 * 4);         // REP MOVSD 0x004c01b3
    self->i514 = (int32_t)(int8_t)pRec->b514;                     // MOVSX 0x004c01b5-bc
    *(int32_t *)((uint8_t *)self + 0x518)
        = (int32_t)(int8_t)pRec->b518;                            // MOVSX+dword 0x004c01c2-c9
    // COPY-PASTE mirror of the store bug (digest 1.3), asm 0x004c01cf-0x004c01e3:
    // fort +0x51c AND +0x520 both get the sign-extended record WORD +0x361; the
    // record word +0x363 is never read on load and fort +0x520's original value is
    // always lost.
    *(int32_t *)((uint8_t *)self + 0x51c) = (int32_t)pRec->w51c;  // 0x004c01cf-d6
    *(int32_t *)((uint8_t *)self + 0x520) = (int32_t)pRec->w51c;  // 0x004c01dc-e3
    *(int32_t *)((uint8_t *)self + 0x524)
        = (int32_t)(int8_t)pRec->b524;                            // MOVSX+dword 0x004c01e9-f0
    *(uint32_t *)((uint8_t *)self + 0x52c) = pRec->i52c;          // pad_52c 0x004c01f6-fc
    self->queueCount528 = (int32_t)(int8_t)pRec->bQueueCount;     // MOVSX+dword 0x004c0202-11
    {   // build/repair queue entries: bound = MOVSX snapshot of record byte +0x366
        // (TEST/JLE 0x004c0209-11; DEC/JNZ tail). Record entries start at +0x36b
        // (def WORD first - see SSaveRepairQueueItem note in savegame.h), stride
        // 0x48; fort entries at +0x530 (SRepairQueueItem), stride 0x58.
        int32_t n = (int32_t)(int8_t)pRec->bQueueCount;
        SRepairQueueItem *q = (SRepairQueueItem *)self->queue530;
        const SSaveRepairQueueItem *d = &pRec->queue[0];
        for (int32_t i = 0; i < n; ++i) {
            if (d[i].wDefIdx == -1) {                             // CMP DX,-1 0x004c0241
                q[i].compDef = NULL;                              // XOR 0x004c0247
            } else {                                              // LEA 9x/19x/77x/*8 chain
                q[i].compDef = (CComponentDef *)                  // = idx*0x268 + base
                    (g_unitRecordBlock_576988
                     + (uint32_t)(int32_t)d[i].wDefIdx * 0x268);  // 0x004c024b-5e
            }
            q[i].u04 = d[i].u04;                                  // dword 0x004c0261-63
            *(int32_t *)((uint8_t *)&q[i] + 0x08)
                = (int32_t)(int8_t)d[i].b08;                      // MOVSX+dword 0x004c0268-6c
            q[i].u0c = d[i].u0c;                                  // 0x004c026f-72
            q[i].u10 = d[i].u10;                                  // 0x004c0275-78
            q[i].u14 = d[i].u14;                                  // dword 0x004c027b-7e
            // Session 237 (st_savegame 0x004bed60 FAIL at rec+0x380) corrected the
            // field split for +0x14..+0x23: the record holds u14 DWORD @0x14,
            // b18 BYTE @0x18, u1c DWORD @0x1c, b20 BYTE @0x20. The original
            // MOVSX-writes the two record BYTES into fort entry DWORDS (bytes
            // +0x19..+0x1b / +0x21..+0x23 become the sign extension):
            *(int32_t *)((uint8_t *)&q[i] + 0x18)
                = (int32_t)(int8_t)d[i].b18;                      // 0x004c0285-89
            q[i].u1c = d[i].u1c;                                  // dword 0x004c028c-8f
            *(int32_t *)((uint8_t *)&q[i] + 0x20)
                = (int32_t)(int8_t)d[i].b20;                      // 0x004c029a-9e
            for (int32_t j = 0; j < 8; ++j)                       // fixed 8, DEC/JNZ
                SaveFixup_ResolveOrQueue(d[i].awCompIds[j],       // 0x004c02a8-0x004c03c3
                                         (void **)&q[i].apComps[j],
                                         fixups->pLookupTable2, fixups->pQueue2, insert_fn);
            for (int32_t j = 0; j < 4; ++j)                       // 0x004c03dc-e7
                q[i].au44[j] = d[i].au34[j];
            SaveFixup_ResolveOrQueue(d[i].wUiNodeId,              // 0x004c03e9-0x004c04dd
                                     (void **)&q[i].node54,
                                     fixups->pLookupTable4, fixups->pQueue4, insert_fn);
        }
    }
    // record tail, written right after the queue loop in serialize; here read back
    // AFTER the entry loop (0x004c0502-0x004c0524):
    self->selectedCount1b30                                       // MOVSX BYTE +0x156b
        = (int32_t)(int8_t)*(const uint8_t *)((const uint8_t *)pRec + 0x156b);
    memcpy((uint8_t *)self + 0x1b38,                              // REP MOVSD 0x32 dwords
           (const uint8_t *)pRec + 0x156c, 0x32 * 4);             //   0x004c0524
    self->scriptDirty1b60 = 0;                                    // 0x004c052e (XOR)
    self->scriptDirty1b64 = 0;                                    // 0x004c0534
    // AI world-object register: the record holds the object's saveId164 as a DWORD
    // (+0x1634) but the loader only reads its LOW WORD (MOV SI,word 0x004c053a);
    // queue3 / lookup3 (manager +0x18 / +0x34, 0x004c0556/0x004c0581):
    SaveFixup_ResolveOrQueue((int16_t)(uint16_t)pRec->aiWorldObjId,
                             (void **)&self->field1c00,
                             fixups->pLookupTable3, fixups->pQueue3, insert_fn);
    self->scriptRevealMask1c04 = pRec->u1c04;                     // 0x004c063c-42
    self->weaponCount1c08 = (int32_t)(int8_t)pRec->b1c08;         // MOVSX 0x004c0648-4f
    self->poweredWeaponCount1c0c = (int32_t)(int8_t)pRec->b1c0c;  // MOVSX 0x004c0655-5c
    memcpy(&self->attract, &pRec->attract1c10, 4);                // dword bits 0x004c0662-68
    self->field1c14 = (int32_t)(int8_t)pRec->b1c14;               // MOVSX 0x004c066e-75
    self->field1c28 = pRec->i1c28;                                // 0x004c067b-81
    self->field1c2c = pRec->i1c2c;                                // 0x004c0687-8d
    self->normMassBits1c30 = pRec->i1c30;                                // 0x004c0693-99
    self->controlsLocked1c34 = pRec->i1c34;                                // 0x004c069f-a5
    {   // target fortress list 1 (loop 0x004c06de-0x004c0801): id BYTE MOVSX'd,
        // queue0 / lookup0 (manager +0x00 / +0x28, 0x004c0700/0x004c072e); entry 0
        // is primaryFortress (stride 4 walk from +0x1c38), data dwords land at
        // +0x1c58+i*4 ([ECX+0x1c] after the +4 step, 0x004c07e7). Bound = MOVSX
        // snapshot of record byte +0x1703, NO cap at 8 (faithful overflow).
        int32_t n = (int32_t)(int8_t)pRec->bCount1d38;
        self->targetFortCount1d38 = n;                            // 0x004c06ba
        CFortress **list = &self->primaryFortress;
        for (int32_t i = 0; i < n; ++i) {
            SaveFixup_ResolveOrQueue((int16_t)(int8_t)pRec->anTargetFortIds1[i],
                                     (void **)&list[i],
                                     fixups->pLookupTable0, fixups->pQueue0, insert_fn);
            self->auTargetFortData1_1c58[i] = pRec->auTargetFortData1[i]; // 0x004c07e2-e7
        }
    }
    {   // target fortress list 2 (0x004c080b-0x004c096a): same shape; ids +0x167b
        // BYTE, data +0x1683 -> fort +0x1c98, list walk from +0x1c78, count
        // byte +0x1704 -> fort+0x1d3c (0x004c081c), queue0/lookup0 (0x004c0860/0x88e)
        int32_t n = (int32_t)(int8_t)pRec->bCount1d3c;
        self->targetFortCount1d3c = n;
        void **list = &self->apTargetFortList2_1c78[0];
        for (int32_t i = 0; i < n; ++i) {
            SaveFixup_ResolveOrQueue((int16_t)(int8_t)pRec->anTargetFortIds2[i],
                                     (void **)&list[i],
                                     fixups->pLookupTable0, fixups->pQueue0, insert_fn);
            self->auTargetFortData2_1c98[i] = pRec->auTargetFortData2[i]; // [ECX+0x1c]
        }
    }
    {   // placed-object target list 1 (loop 0x004c09a5-0x004c0ad0): ids are WORDs at
        // +0x16a3 (stride 2), data dwords +0x16b3 land at fort +0x1cd8 ([EAX+0x1c]
        // after the +4 step, 0x004c0abd), list walks from +0x1cb8, queue3/lookup3
        // (manager +0x18 / +0x34, 0x004c09c6/0x004c09f4); bound = MOVSX snapshot of
        // record byte +0x1705, DEC/JNZ tail 0x004c0ac3 (count -> fort+0x1d40 is
        // stored BEFORE the guard, 0x004c0977/7d).
        int32_t n = (int32_t)(int8_t)pRec->bCount1d40;
        self->targetObjCount1d40 = n;
        void **list = &self->apTargetObjList1_1cb8[0];
        for (int32_t i = 0; i < n; ++i) {
            SaveFixup_ResolveOrQueue(pRec->awTargetObjIds1[i], (void **)&list[i],
                                     fixups->pLookupTable3, fixups->pQueue3, insert_fn);
            self->auTargetObjData1_1cd8[i] = pRec->auTargetObjData1[i];
        }
    }
    {   // placed-object target list 2 (0x004c0ada-0x004c0c46): same shape; ids
        // +0x16d3 WORD, data +0x16e3 -> fort auTargetObjData2_1d18, list walk from
        // +0x1cf8, queue3/lookup3 (0x004c0b32/0x004c0b60); count byte +0x1706 ->
        // fort +0x1d44 before the guard (0x004c0ae1/ae3).
        int32_t n = (int32_t)(int8_t)pRec->bCount1d44;
        self->targetObjCount1d44 = n;
        void **list = &self->apTargetObjList2_1cf8[0];
        for (int32_t i = 0; i < n; ++i) {
            SaveFixup_ResolveOrQueue(pRec->awTargetObjIds2[i], (void **)&list[i],
                                     fixups->pLookupTable3, fixups->pQueue3, insert_fn);
            self->auTargetObjData2_1d18[i] = pRec->auTargetObjData2[i];
        }
    }
    // 0x004c0c46-0x004c0cf5: the +0x1d48 block. The asm writes +0x1d50 BEFORE
    // +0x1d4c (0x004c0c53/0x004c0c5f) and +0x1d58 BEFORE +0x1d54 (0x004c0c6b/77)
    // (order kept; values land in their own slots anyway); b1d48 is MOVSX'd into
    // the dword, while +0x1d78/+0x1d79 are plain BYTE stores (0x004c0cdd/0x004c0ce9).
    self->field1d48 = (uint32_t)(int32_t)(int8_t)pRec->b1d48;     // MOVSX 0x004c0c46-4d
    self->field1d50 = pRec->i1d50;                                // 0x004c0c53-59
    self->field1d4c = pRec->i1d4c;                                // 0x004c0c5f-65
    self->field1d58 = pRec->i1d58;                                // 0x004c0c6b-71
    self->field1d54 = pRec->i1d54;                                // 0x004c0c77-7d
    self->sensorScanMs1d5c = pRec->i1d5c;                                // 0x004c0c83-89
    self->nextSensorScanMs1d60 = pRec->i1d60;                                // 0x004c0c8f-95
    self->field1d64 = pRec->i1d64;                                // 0x004c0c9b-a1
    *(uint32_t *)&self->f1d68 = pRec->i1d68;                      // dword bits 0x004c0ca7-ad
    *(uint32_t *)&self->f1d6c = pRec->i1d6c;                      // 0x004c0cb3-b9
    *(uint32_t *)&self->floatstone = pRec->i1d70;                 // 0x004c0cbf-c5
    *(uint32_t *)&self->techLevel_1d74 = pRec->i1d74;             // 0x004c0ccb-d1
    self->race_1d78 = (int8_t)pRec->b1d78;                        // byte 0x004c0cd7-dd
    self->byte1d79 = pRec->b1d79;                                 // byte 0x004c0ce3-e9
    self->flags1d7c = pRec->flags1d7c;                            // 0x004c0cef-f5
    memcpy(self->hexFlags, pRec->grid5784, 0x400 * 4);            // nested 32x32 loop
                                                   // 0x004c0cfb-0x004c0d1f (only hexFlags
                                                   // @+0x5784, hexGrid @+0x2d88 untouched)
    {   // AI script blob: CScriptVM_DeserializeAIScriptFromRecord 0x004c12b0,
        // thiscall ECX = fort regBlock1b34 (MOV ECX,[EBP+0x1b34] 0x004c0d21), one
        // stack arg = record +0x273a (ADD EBX,0x273a; PUSH EBX 0x004c0d27-2d),
        // RET 4 (the caller does NOT clean the arg - POPs follow the CALL
        // directly at 0x004c0d33). Mirror twin of serialize's 0x004c0d40; REBUILT in
        // I43 chunk 2 (below this function) - the RE_FUNC address now hits the hook.
        auto deserializeAiScript =
            RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x004c12b0);
        deserializeAiScript(self->regBlock1b34, (void *)pRec->aiScript);
    }
    // RET 0x4: 0x004c0d3a; stack pops 5f/5e/5d/5b + ADD ESP,0x20 at 0x004c0d33-37.
}
RE_REPLACE_SIG(0x004bf710, CFortress_DeserializeFromSaveRecord,
               "asource/savegame.cpp", "83ec20538b");
    // first 5 exe bytes 83 ec 20 53 8b (SUB ESP,0x20; PUSH EBX; ...) 0x004bf710;
    // reply sig "83ec20538b5c2428" trimmed to 5 per the check_hooks rule.

// ---------- 0x004c12b0 (M057, I43 chunk 2) ----------
// 0x004c12b0: CScriptVM_DeserializeAIScriptFromRecord - __thiscall(CScriptVM *self,
// const uint8_t *rec), RET 4 (c2 04 00 at 0x004c185f, caller does not clean; sole caller
// is CFortress_DeserializeFromSaveRecord 0x004bf710 above, whose RE_FUNC call site now
// hits this hook - I42/I43-chunk-1 precedent). Twin of CScriptVM_SerializeAIScriptToRecord
// 0x004c0d40; restores the 0x1195-byte SSaveFortressRecord+0x273a aiScript blob into the
// fortress VM (CFortress+0x1b34, CScriptVM 0x1284 - scriptvm.h). Body read COMPLETE this
// session: decomp/strat_all.asm lines 248577-249030; reply M057 verified correct against
// the asm everywhere, EXCEPT one I43-chunk-3 follow-up: the 0x004c1fd0 call sites.
// The asm loads EDX = &field (LEA EDX,[EBX+0x110] 0x004c17b2) and CX = id
// (MOV CX,word [rec+0xfb] 0x004c17b8). MinGW __fastcall maps arg1->ECX, arg2->EDX
// (PROVEN this session by objdump of build/dinput.dll: lea %ecx = &field for the
// first RE_FUNC arg), so the RE_FUNC type must declare (int16_t nId, void **ppField).
// Chunk 3's committed (ppField, nId) order put ppField in ECX - SWAPPED vs the
// original; corrected in chunk 4 (objdump probe, not hypothesis).
void __attribute__((thiscall)) CScriptVM_DeserializeAIScriptFromRecord(CScriptVM *self,
                                                                       const uint8_t *rec) {
    auto insert_fn = RE_FUNC(CDynArray_InsertAtFn, 0x00409c40);
    CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;
    auto resolveProjectile =
        RE_FUNC(void (__fastcall *)(int16_t nId, void **ppField), 0x004c1fd0);

    self->bResetEntryPoint = (int32_t)(int8_t)rec[0x00];   // MOVSX byte 0x004c12b7, store 0x004c12bf
    self->nEntryIndex = (int32_t)(int8_t)rec[0x01];        // 0x004c12c2/0x004c12c6
    self->uWaitUntilTick = *(const uint32_t *)(rec + 0x02); // dword 0x004c12c9/cc
    self->nYieldFlag = (int32_t)(int8_t)rec[0x06];         // 0x004c12d2/d6
    self->unk_10 = (int32_t)(int16_t)*(const uint16_t *)(rec + 0x07); // MOVSX WORD 0x004c12dc/e0
    self->unk_14 = (int32_t)(int8_t)rec[0x09];             // 0x004c12e5/e9
    // bytecode offset restored RELATIVE to pCodeBase, record WORD ZERO-extended
    // (XOR EAX,EAX; MOV AX,[EDX+0xa] 0x004c12e3/0x004c12ec; ADD [EBX+0xb0] 0x004c12f0-
    // 0x004c12f6; store 0x004c12f8) - the twin serialise SUB'd the two pointers to CX.
    self->pIp = self->pCodeBase + (uint32_t)*(const uint16_t *)(rec + 0x0a);
    memcpy(self->abStack, rec + 0x0c, 0x80);              // LEA pair + REP MOVSD 0x20 dwords
                                                          // 0x004c12cf-0x004c1300
    // eval-stack pointer: self-relative byte offset (MOVSX byte [EDX+0x8c] 0x004c1302,
    // LEA ECX,[EAX+EBX+0x1c] 0x004c1309, store +0x9c 0x004c130f)
    self->pStackPtr = (uint8_t *)self + 0x1c + (int8_t)rec[0x8c];
    // pRegsA: 16 dwords UNCONDITIONALLY (loop bound CMP EAX,0x40 bytes, NOT nRegsA;
    // [EBX+0xb4] re-read every iteration at 0x004c131b) - mirror of the serialise side
    for (int32_t off = 0; off < 0x40; off += 4)
        self->pRegsA[off >> 2] = (int32_t)*(const uint32_t *)(rec + 0x8d + off); // 0x004c131b-0x004c132f
    // four pointer-array registers, 4 entries each (loop counters EBP 0..0x10 step 4):
    // id WORD from the record; -1 -> NULL, else resolve through the fixup manager's
    // lookup table, else queue an 8-byte SSavePointerFixupEntry on its queue (identical
    // inline shape as CFortress_DeserializeFromSaveRecord: MOVSX index, TEST, Mem_Alloc
    // 0x00523420, MOV word [EAX],DI, CDynArray_InsertAt append with index -1).
    // Pair per array: fortress pLookupTable0/pQueue0 (asm +0x28/+0x00), world-object
    // 3/3 (+0x34/+0x18), component 2/2 (+0x30/+0x10), projectile 1/1 (+0x2c/+0x08).
    for (int32_t i = 0; i < 4; ++i) {                     // 0x004c133d-0x004c13a5 LAB_004c133d
        void **arr = (void **)self->pRegsB;               // re-read [EBX+0xcc] 0x004c133d
        SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xcd + i * 2),
                                 &arr[i], fixups->pLookupTable0, fixups->pQueue0, insert_fn);
    }
    for (int32_t i = 0; i < 4; ++i) {                     // 0x004c13b7-0x004c1426
        void **arr = (void **)self->pRegsC;               // re-read [EBX+0xd4] 0x004c13bb
        SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xd5 + i * 2),
                                 &arr[i], fixups->pLookupTable3, fixups->pQueue3, insert_fn);
    }
    for (int32_t i = 0; i < 4; ++i) {                     // 0x004c1438-0x004c14a7
        void **arr = (void **)self->pRegsD;               // re-read [EBX+0xdc] 0x004c143c
        SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xdd + i * 2),
                                 &arr[i], fixups->pLookupTable2, fixups->pQueue2, insert_fn);
    }
    for (int32_t i = 0; i < 4; ++i) {                     // 0x004c14b9-0x004c1528
        void **arr = (void **)self->pRegsE;               // re-read [EBX+0xe4] 0x004c14bd
        SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xe5 + i * 2),
                                 &arr[i], fixups->pLookupTable1, fixups->pQueue1, insert_fn);
    }
    // singleton register pointers, same inline shape (0x004c152e-0x004c17ae):
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xed),       // 0x004c152e-0x004c1586
                             (void **)&self->pOwnerFortress,
                             fixups->pLookupTable0, fixups->pQueue0, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xef),       // 0x004c1586-0x004c15e2
                             (void **)&self->pFortressReg2,
                             fixups->pLookupTable0, fixups->pQueue0, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xf1),       // 0x004c15e2-0x004c163d
                             (void **)&self->pCurFortress,
                             fixups->pLookupTable0, fixups->pQueue0, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xf3),       // 0x004c163d-0x004c169a
                             (void **)&self->pCurEditorObj,
                             fixups->pLookupTable3, fixups->pQueue3, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xf5),       // 0x004c169a-0x004c16f6
                             (void **)&self->unk_104,
                             fixups->pLookupTable3, fixups->pQueue3, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xf7),       // 0x004c16f6-0x004c1752
                             (void **)&self->pCurComponent,
                             fixups->pLookupTable2, fixups->pQueue2, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0xf9),       // 0x004c1752-0x004c17ae
                             (void **)&self->unk_10c,
                             fixups->pLookupTable2, fixups->pQueue2, insert_fn);
    // ... EXCEPT the last two (+0x110/+0x114, projectile regs): CALL helper 0x004c1fd0
    // (EDX = &field, CX = record WORD; plain RET, no stack args at the site). 0x004c1fd0
    // does the identical shape with pLookupTable1/pQueue1 (+0x2c/+0x08; Ghidra body
    // re-read this session); a later I43 chunk rebuilds it under
    // CSavePointerFixupTable_ResolveOrQueueProjectilePtr.
    resolveProjectile((int16_t)*(const uint16_t *)(rec + 0xfb),              // CX = id
                      (void **)&self->unk_110);                              // EDX = &field 0x004c17ae-0x004c17bf
    resolveProjectile((int16_t)*(const uint16_t *)(rec + 0xfd),              // CX = id
                      (void **)&self->unk_114);                              // EDX = &field 0x004c17c4-0x004c17d5
    self->consoleWriteIdx = (int32_t)(int8_t)rec[0xff];   // MOVSX byte 0x004c17da, store 0x004c17f2
    memcpy(self->consoleLines, rec + 0x100, 0x1000);      // REP MOVSD 0x400 dwords 0x004c17e1-0x004c17f8
    memcpy(self->consoleLineColors, rec + 0x1100, 0x10);  // 4 explicit DWORD copies
                                                          // 0x004c17fa-0x004c1819
    // FAITHFUL BUG twin note (serialise side 0x004c0fa6-0x004c0fb8 never writes
    // rec[0x1114]): this byte load/store at 0x004c181c/0x004c1822 restores vm+0x1130 from
    // a record byte nothing produced (initialised blob -> 0). Kept as-is per Rule 1.
    self->bFlag1130 = rec[0x1114];
    for (int32_t i = 0; i < 4; ++i)
        self->bButtonFlags[i] = rec[0x1110 + i];          // byte loop 0x004c182a-0x004c183c
    self->bFlag1135 = 0;                                  // constant store 0x004c184f (NOT from
                                                          // the record)
    memcpy(self->szButtonLabel, rec + 0x1115, 0x80);      // REP MOVSD 0x20 dwords 0x004c183e-0x004c1856
}
RE_REPLACE_SIG(0x004c12b0, CScriptVM_DeserializeAIScriptFromRecord,
               "asource/savegame.cpp", "8b54240483");
    // first 5 exe bytes 8b 54 24 04 83 (MOV EDX,[ESP+0x4]; SUB ESP,0x8 start) 0x004c12b0;
    // reply sig "8b54240483ec08" trimmed to 5 per the check_hooks rule (memory note).

// ============================================================================
// 0x004c1870  CScriptVM_DeserializeMissionScriptFromRecord
// __thiscall(CScriptVM *self in ECX -> MOV EBX,ECX 0x004c187b, const uint8_t *rec:
// MOV EDX,[ESP+0x4] 0x004c1870; RET 4 (c2 04 00 at 0x004c1ea2), size 1589 per
// fnctx). Mission-VM twin of 0x004c12b0 above: restores the 0x12E1-byte record
// produced by CScriptVM_SerializeMissionScriptToRecord 0x004c0fe0 (rebuilt above;
// the sole caller of 0x004c1870 is CSaveGameManager_LoadGameFromFile 0x004c4460,
// CALL 0x004c1870 at 0x004c52dc
// per fnctx this session). Body read COMPLETE this session: decomp/strat_all.asm
// lines 249033-249182 / 249183-249332 / 249450-249565; reply M057 verified
// correct against the asm everywhere (AI audit "OK" held), including the
// 0x004c1fd0 call convention EDX = &field (LEA EDX,[EBX+0x114] 0x004c1dce) /
// CX = record WORD (MOV CX,[ECX+0x205] 0x004c1dd4, CALL 0x004c1ddb).
// Differences from the AI twin (all seen in the asm this session):
//  - pIp offset WORD is SIGN-extended: MOVSX EAX,word [EDX+0xa] 0x004c18b0,
//    ADD ECX (= [EBX+0xb0] pCodeBase) 0x004c18b4, store +0x18 0x004c18b6 -
//    the AI twin zero-extends (XOR/MOV AX 0x004c12e3/0x004c12ec).
//  - pRegsA copy: 64 dwords (loop CMP EAX,0x100 0x004c18ea, [EBX+0xb4] re-read
//    every iteration 0x004c18d9); arrays 16/16/16/4 entries (loop counters
//    CMP EBP,0x40 / 0x40 / 0x40 / 0x10 at 0x004c195e/0x004c19df/0x004c1a60/
//    0x004c1ae1) instead of the AI 4x4.
//  - mission tail (0x004c1e32-0x004c1e96): bButtonFlags cleared as ONE DWORD
//    store at +0x1131 (0x004c1e32), bFlag1130 = 0 CONSTANT (0x004c1e3c - this
//    twin does NOT read the faithful-bug record byte; that was the AI twin),
//    bFlag1135 = rec[0x1218] (MOV DL 0x004c1e43, store 0x004c1e4e - a proper
//    round-trip: the mission serialiser writes rec[0x1218] at 0x004c127f),
//    three 0x40-byte objective strings instead of szButtonLabel, and finally
//    self->bUnk_c8 = 1 (MOV byte [EBX+0xc8],0x1 0x004c1e96).
// ============================================================================
void __attribute__((thiscall)) CScriptVM_DeserializeMissionScriptFromRecord(
        CScriptVM *self, const uint8_t *rec) {
    auto insert_fn = RE_FUNC(CDynArray_InsertAtFn, 0x00409c40);
    // M144-50: the original loads MOV EAX,[0x005bdef0] INSIDE the id != -1 leg of
    // every fixup site (0x004c1918/1920 for the first loop; the twins at
    // 0x004c199f/a20/aa1/b12/b71/bcd/c29/c85/ce1/d3d/d99 per fnctx range
    // 0x004c1918..0x004c1db4), after the CMP DI,-0x1 + JNZ 0x004c1918 (004c190a/0e).
    // With g_SavePointerFixupTable_5bdef0 == NULL and every record id -1 the
    // original never touches the table; the old single hoist at function entry
    // dereferenced fixups->pLookupTableN at EVERY call site. The loads now happen
    // per branch, exactly like the asm.
    // MinGW __fastcall = arg1 ECX, arg2 EDX (objdump-proven), so (nId, ppField)
    // matches the asm's CX = id / EDX = &field at 0x004c1dce-0x004c1ddb.
    auto resolveProjectile =
        RE_FUNC(void (__fastcall *)(int16_t nId, void **ppField), 0x004c1fd0);

    self->bResetEntryPoint = (int32_t)(int8_t)rec[0x00];   // MOVSX 0x004c1877, store 0x004c187f
    self->nEntryIndex = (int32_t)(int8_t)rec[0x01];        // 0x004c1882/0x004c1886
    self->uWaitUntilTick = *(const uint32_t *)(rec + 0x02); // 0x004c1889/0x004c188c
    self->nYieldFlag = (int32_t)(int8_t)rec[0x06];         // 0x004c1892/0x004c1896
    self->unk_10 = (int32_t)(int16_t)*(const uint16_t *)(rec + 0x07); // MOVSX WORD 0x004c189c/a0
    self->unk_14 = (int32_t)(int8_t)rec[0x09];             // 0x004c18a3/a7
    // bytecode offset RELATIVE to pCodeBase, record WORD SIGN-extended (see header).
    self->pIp = self->pCodeBase + (int32_t)*(const int16_t *)(rec + 0x0a); // 0x004c18aa-0x004c18b6
    memcpy(self->abStack, rec + 0x0c, 0x80);              // LEA pair 0x004c188f/0x004c1899,
                                                          // REP MOVSD 0x20 dwords 0x004c18b9/be
    // eval-stack pointer: self-relative byte offset (MOVSX byte [EDX+0x8c] 0x004c18c0,
    // LEA ECX,[EAX+EBX+0x1c] 0x004c18c7, store +0x9c 0x004c18cd)
    self->pStackPtr = (uint8_t *)self + 0x1c + (int8_t)rec[0x8c];
    // pRegsA: 64 dwords UNCONDITIONALLY (bound CMP EAX,0x100 0x004c18ea, NOT nRegsA)
    for (int32_t off = 0; off < 0x100; off += 4)          // LAB_004c18d9-0x004c18ef
        self->pRegsA[off >> 2] = (int32_t)*(const uint32_t *)(rec + 0x8d + off);
    // register pointer arrays, same inline fixup shape as the AI twin above;
    // queue/table loads seen this session: fortress [fix+0x00]/[fix+0x28]
    // (0x004c194b/0x004c1920), worldobj +0x18/+0x34 (0x004c19cb/0x004c199f),
    // component +0x10/+0x30 (0x004c1a4c/0x004c1a20), projectile +0x08/+0x2c
    // (0x004c1acd/0x004c1aa1).
    for (int32_t i = 0; i < 16; ++i) {                    // LAB_004c18fd, CMP EBP,0x40 0x004c195e
        void **arr = (void **)self->pRegsB;               // re-read [EBX+0xcc] 0x004c18fd
        int16_t id = (int16_t)*(const uint16_t *)(rec + 0x18d + i * 2);   // MOV DI 004c1903
        if (id == -1) {                                   // 004c190a / JNZ 004c1918
            arr[i] = NULL;                                // 004c1910
            continue;
        }
        CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;  // MOV EAX,[5bdef0] 004c1918
        SaveFixup_ResolveOrQueue(id, &arr[i], fixups->pLookupTable0, fixups->pQueue0, insert_fn);
    }
    for (int32_t i = 0; i < 16; ++i) {                    // LAB_004c1977, CMP EBP,0x40 0x004c19df
        void **arr = (void **)self->pRegsC;               // re-read [EBX+0xd4] 0x004c197b
        int16_t id = (int16_t)*(const uint16_t *)(rec + 0x1ad + i * 2);
        if (id == -1) { arr[i] = NULL; continue; }        // twin shape at 0x004c199f
        CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;
        SaveFixup_ResolveOrQueue(id, &arr[i], fixups->pLookupTable3, fixups->pQueue3, insert_fn);
    }
    for (int32_t i = 0; i < 16; ++i) {                    // LAB_004c19f8, CMP EBP,0x40 0x004c1a60
        void **arr = (void **)self->pRegsD;               // re-read [EBX+0xdc] 0x004c19fc
        int16_t id = (int16_t)*(const uint16_t *)(rec + 0x1cd + i * 2);
        if (id == -1) { arr[i] = NULL; continue; }        // twin shape at 0x004c1a20
        CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;
        SaveFixup_ResolveOrQueue(id, &arr[i], fixups->pLookupTable2, fixups->pQueue2, insert_fn);
    }
    for (int32_t i = 0; i < 4; ++i) {                     // LAB_004c1a79, CMP EBP,0x10 0x004c1ae1
        void **arr = (void **)self->pRegsE;               // re-read [EBX+0xe4] 0x004c1a7d
        int16_t id = (int16_t)*(const uint16_t *)(rec + 0x1ed + i * 2);
        if (id == -1) { arr[i] = NULL; continue; }        // twin shape at 0x004c1aa1
        CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;
        SaveFixup_ResolveOrQueue(id, &arr[i], fixups->pLookupTable1, fixups->pQueue1, insert_fn);
    }
    // singleton register pointers 0x004c1aee-0x004c1dc5 (fields rec offsets seen
    // at 0x004c1aee/0x1f5, 0x004c1b4a/0x1f7, 0x004c1ba6/0x1f9, 0x004c1c01/0x1fb,
    // 0x004c1d8d/0x203; middle three per this session's Ghidra decompile):
    // M144-50: same shape as the loops - [0x005bdef0] is loaded only in the
    // id != -1 leg (MOV EAX,[5bdef0] right after each JNZ, e.g. 0x004c1aee-0x004c1af6).
    auto fixSingleton = [&](uint32_t recOff, void **pp,
                            void ** (CSavePointerFixupTable::*pTbl),
                            CDynArray * (CSavePointerFixupTable::*pQ)) {
        int16_t id = (int16_t)*(const uint16_t *)(rec + recOff);
        if (id == -1) { *pp = NULL; return; }
        CSavePointerFixupTable *fx = g_SavePointerFixupTable_5bdef0;
        SaveFixup_ResolveOrQueue(id, pp, fx->*pTbl, fx->*pQ, insert_fn);
    };
    fixSingleton(0x1f5, (void **)&self->pOwnerFortress,                  // vm+0xf4
                 &CSavePointerFixupTable::pLookupTable0, &CSavePointerFixupTable::pQueue0);
    fixSingleton(0x1f7, (void **)&self->pFortressReg2,                   // vm+0xf8
                 &CSavePointerFixupTable::pLookupTable0, &CSavePointerFixupTable::pQueue0);
    fixSingleton(0x1f9, (void **)&self->pCurFortress,                    // vm+0xfc
                 &CSavePointerFixupTable::pLookupTable0, &CSavePointerFixupTable::pQueue0);
    fixSingleton(0x1fb, (void **)&self->pCurEditorObj,                   // vm+0x100
                 &CSavePointerFixupTable::pLookupTable3, &CSavePointerFixupTable::pQueue3);
    fixSingleton(0x1fd, (void **)&self->unk_104,                         // vm+0x104
                 &CSavePointerFixupTable::pLookupTable3, &CSavePointerFixupTable::pQueue3);
    fixSingleton(0x1ff, (void **)&self->pCurComponent,                   // vm+0x108
                 &CSavePointerFixupTable::pLookupTable2, &CSavePointerFixupTable::pQueue2);
    fixSingleton(0x201, (void **)&self->unk_10c,                         // vm+0x10c
                 &CSavePointerFixupTable::pLookupTable2, &CSavePointerFixupTable::pQueue2);
    fixSingleton(0x203, (void **)&self->unk_110,                         // vm+0x110
                 &CSavePointerFixupTable::pLookupTable1, &CSavePointerFixupTable::pQueue1);
    // ... EXCEPT the last (+0x114, projectile): CALL helper 0x004c1fd0 with
    // EDX = &field, CX = record WORD (0x004c1dce/0x004c1dd4/0x004c1ddb; plain
    // RET). 0x004c1fd0 does the identical shape with pLookupTable1/pQueue1; a
    // later I43 chunk rebuilds it as CSavePointerFixupTable_ResolveOrQueue-
    // ProjectilePtr (digest §"CSavePointerFixupTable::ResolveOrQueue*Ptr").
    resolveProjectile((int16_t)*(const uint16_t *)(rec + 0x205),              // CX = id
                      (void **)&self->unk_114);                               // EDX = &field 0x004c1dce-0x004c1ddb
    self->consoleWriteIdx = (int32_t)(int8_t)rec[0x207];   // MOVSX byte 0x004c1def, store 0x004c1dfc
    memcpy(self->consoleLines, rec + 0x208, 0x1000);       // REP MOVSD 0x400 dwords
                                                           // 0x004c1de4/0x004c1e02
    memcpy(self->consoleLineColors, rec + 0x1208, 0x10);   // 4 explicit DWORD copies
                                                           // 0x004c1e04-0x004c1e2f
    // one unaligned DWORD store clears bButtonFlags[0..3] (0x004c1e32), then the
    // CONSTANT bFlag1130 = 0 (0x004c1e3c) - the serialiser wrote neither, unlike
    // the AI twin (see header comment).
    *(uint32_t *)(void *)((uint8_t *)self + 0x1131) = 0;
    self->bFlag1130 = 0;
    self->bFlag1135 = rec[0x1218];                         // 0x004c1e43/0x004c1e4e
    memcpy(self->szObjective1, rec + 0x1219, 0x40);        // REP MOVSD 0x10 dwords 0x004c1e49/e54
    memcpy(self->szObjective2, rec + 0x1259, 0x40);        // 0x004c1e56/e67
    memcpy(self->szObjective3, rec + 0x1299, 0x40);        // 0x004c1e69/e7a
    self->unk_127c = *(const uint32_t *)(rec + 0x12d9);    // 0x004c1e7c/0x004c1e83
    self->unk_1280 = *(const uint32_t *)(rec + 0x12dd);    // 0x004c1e89/0x004c1e90
    self->bUnk_c8 = 1;                                     // 0x004c1e96
}
RE_REPLACE_SIG(0x004c1870, CScriptVM_DeserializeMissionScriptFromRecord,
               "asource/savegame.cpp", "8b54240483");
    // first 5 exe bytes 8b 54 24 04 83 (MOV EDX,[ESP+0x4] 0x004c1870; SUB ESP,0x8
    // 0x004c1874); reply sig "8b54240483ec08" trimmed to 5 per the check_hooks
    // rule (memory note).

// ============================================================================
// 0x004c1eb0  SaveGame_GetUnitTypeDefById  (I43 chunk 4, session 183)
// __fastcall(int16_t id in CX), RET (no stack args; asm 0x004c1eb0-0x004c1ecc,
// size 0x1d, next fn 0x004c1ed0). id==-1 -> NULL (CMP CX,-0x1 0x004c1eb0,
// XOR EAX 0x004c1eb6, RET 0x004c1eb8); else MOVSX EAX,CX + LEA 9x/19x/77x/*8
// chain 0x004c1eb9-0x004c1ec5 = 0x00576988 + id*0x268, the unit/component-def
// table (component.h:87 "index = (p-0x00576988)/0x268"; the same stride chain
// seen in explore.cpp 0x004a5acf). Reply row OK; SELF-TESTED st_savegame.cpp.
// ============================================================================
void *__attribute__((fastcall)) SaveGame_GetUnitTypeDefById(int16_t nId) {
    if (nId == -1)                          // CMP CX,-0x1 / XOR EAX / RET 0x004c1eb0-eb8
        return NULL;                        // EAX = 0
    return g_unitRecordBlock_576988 + (int32_t)nId * 0x268;  // MOVSX + LEA chain 0x004c1eb9-c5;
}                                          // pointer returned in EAX, like the original
RE_REPLACE_SIG(0x004c1eb0, SaveGame_GetUnitTypeDefById,
               "asource/savegame.cpp", "6683f9ff75");
    // first 5 exe bytes 66 83 f9 ff 75 (CMP CX,-0x1; JNZ) 0x004c1eb0; reply sig
    // "6683f9ff7503" trimmed to 5 per the check_hooks rule.

// ============================================================================
// 0x004c1ed0 / 0x004c1fd0 / 0x004c20d0 / 0x004c21d0
// CSavePointerFixupTable_ResolveOrQueue{Fortress,Projectile,Component,
// WorldObject}Ptr  (I43 chunk 4, session 183; digest M057.1 names)
// Free __fastcall(int16_t id in CX, void **ppOut in EDX), plain RET (no stack
// args; digest M057.1 refutation of the "member with this in ECX" claim).
// 0x004c1ed0 body read COMPLETE this session (strat_all.asm 249534-249644,
// 0xF4 bytes): SI=CX 0x004c1ed4, EDI=EDX 0x004c1edc; id==-1 -> *ppOut=0 RET
// (0x004c1ed8-eb); else MOVSX index into [0x005bdef0]->table (no bounds test,
// 0x004c1eec-f8), nonzero -> *ppOut=resolved RET (0x004c1eff); else entry =
// Mem_Alloc 0x00523420 of 8 (0x004c1f07-09), [EAX].w=id / +4=ppOut
// (0x004c1f0e-11), then pQueue = [0x005bdef0]+OFF with TEST queue != NULL
// (0x004c1f20-24 - entry LEAKS if NULL, faithful), inline CDynArray append at
// nCount: grow when nCount==nCapacity via Strat_Realloc 0x005231c0(old,
// (cap+growBy)*elemSize) with realloc-fail -> return without inserting
// (0x004c1f46-54), capacity += growBy (0x004c1f60), bZeroInit tail memset
// (REP STOSD/STOSB 0x004c1f6a-7e), memmove gap shift via 0x00527ee0 when
// nCount-idx > 0 (dead for these callers, idx==nCount; kept per asm
// 0x004c1f8c-0x004c1fa3), copy nElemSize bytes of the &entry stack slot
// (0x004c1fa6-b9; the queues hold entry POINTERS, nElemSize 4 - larger strides
// would have the original read stack bytes past the slot, unreproducible in C
// and never exercised), INC [pQueue+4] (0x004c1fbb). Twins 0x004c1fd0/
// 0x004c20d0/0x004c21d0 are byte-identical except the table/queue pair
// (verified prologue-through-queue-load in each this session, same 0xF4 size):
//   0x004c1ed0 fortress    table +0x28 (0x004c1ef5) queue +0x00 (0x004c1f20)
//   0x004c1fd0 projectile  table +0x2c (0x004c1ff5) queue +0x08 (0x004c2020)
//   0x004c20d0 component   table +0x30 (0x004c20f5) queue +0x10 (0x004c2120)
//   0x004c21d0 worldobject table +0x34 (0x004c21f5) queue +0x18 (0x004c2220)
// The deserialisers above call these (e.g. CALL 0x004c1fd0 at 0x004c1ddb) -
// with the hooks installed those RE_FUNC call sites now land here; same shape
// inline is still duplicated in 0x004c12b0/0x004c1870 as the original has it.
// Sigs "5153555666" = first 5 exe bytes (PUSH ECX/EBX/EBP/ESI + 66 of MOV SI,CX)
// verified at all four sites. Self-tested: 5 arms each (st_savegame.cpp), arm 5 =
// NULL table with id == -1 (M144-19, see the wrappers).
// One documented difference the tests cannot reach: 1998 RE-LOADS [0x005bdef0]
// after the entry Mem_Alloc (0x004c1f18, queue at [EAX]+0x00/08/10/18 0x004c1f20)
// while the wrapper reads the members once before it. Nothing between can change
// that global (the alloc is the SmartHeap call 0x00523420), so no observable
// divergence; a C "reload" would need the field offset instead of the pointer.
// ============================================================================
namespace {

static void Fixup_ResolveOrQueue_Inline(int16_t nId, void **ppOut,
                                        void **ppTable, CDynArray *pQueue)
{
    if (nId == -1)                                 // CMP SI,-0x1 0x004c1ed8
    {                                              // the original ends these branches
        *ppOut = NULL;                             // with an epilogue-jump; C `return`
        return;                                    // is the same observable behaviour
    }
    void *pResolved = ppTable[(int32_t)nId];       // MOVSX + [table+EAX*4], no bounds
    if (pResolved != NULL) {                       // TEST/JZ 0x004c1efb-fd
        *ppOut = pResolved;
        return;
    }
    SSavePointerFixupEntry *pEntry =
        (SSavePointerFixupEntry *)Mem_Alloc(8);  // PUSH 8; CALL 0x00523420 0x004c1f07
    pEntry->nTargetId = nId;                       // MOV word [EAX],SI 0x004c1f0e
    pEntry->ppFieldToPatch = ppOut;                // 0x004c1f11
    if (pQueue == NULL)                            // TEST EBX,EBX JZ epilogue 0x004c1f22
        return;                                    // entry leaks; original jumps to RET
    int32_t idx = pQueue->nCount;                  // MOV EBP,[EBX+4] 0x004c1f2a
    int32_t stride = pQueue->nElemSize;            // MOV ECX,[EBX+8] 0x004c1f37
    if (idx == pQueue->nCapacity) {                // CMP EBP,[EBX+0xc]; JNZ 0x004c1f30-32
        int32_t oldBytes = stride * idx;           // IMUL EDI,EAX 0x004c1f41
        int32_t newBytes = (pQueue->nGrowBy + idx) * stride;  // IMUL ESI,ECX 0x004c1f3e
        void *pNew = crt_realloc(
            pQueue->pData, (size_t)newBytes);      // PUSH newBytes,old; CALL 0x005231c0
        if (pNew == NULL)                          // TEST EDX JZ epilogue 0x004c1f52
            return;                                //   (no insert, count unchanged)
        pQueue->pData = pNew;                      // 0x004c1f5e
        pQueue->nCapacity = idx + pQueue->nGrowBy; // 0x004c1f60
        if (pQueue->bZeroInit != 0)                // TEST [EBX+0x14]; JZ 0x004c1f66-68
            memset((uint8_t *)pNew + oldBytes, 0,
                   (size_t)(newBytes - oldBytes)); // REP STOSD/STOSB 0x004c1f6a-7e
    }
    uint8_t *dst = (uint8_t *)pQueue->pData + (int32_t)idx * stride;  // 0x004c1f80-8a
    int32_t rem = pQueue->nCount - idx;            // 0x004c1f8c-f0 (0 for these callers)
    if (rem > 0)                                   // TEST/JLE 0x004c1f91-93
        crt_memmove(
            dst + stride, dst, (size_t)rem * stride);  // CALL 0x00527ee0 0x004c1f9e
    // vector slot copy 0x004c20a7-ba (projectile twin; 0x004c1fa6-b9 here): the asm
    // re-reads nElemSize (0x004c20a7 MOV ECX,[EBX+0x8]) and REP MOVSD/MOVSB copies
    // nElemSize BYTES from the stack slot that holds the entry pointer
    // (0x004c2014 MOV [ESP+0x14],EAX at ESP=E-24 writes the malloc result into the
    // PUSH ECX slot at E-4; 0x004c20aa LEA ESI,[ESP+0x10] at ESP=E-20 = that same
    // E-4 slot). Game queues have nElemSize 4 -> the pointer copy below. Fuzzed
    // queues with nElemSize 0..3 must copy exactly that many bytes (m127i-29 repro:
    // zeroed queue -> 0 bytes, the fixed 4-byte store wrote 0x11000000 at 0x11004000
    // where the original wrote nothing). nElemSize > 4 reads the 1998 stack bytes
    // past the slot (retaddr at E+0x0) - unreproducible in C; keep the pointer word.
    uint32_t nCopy = (uint32_t)pQueue->nElemSize;  // re-read 0x004c20a7
    if (nCopy <= 4u)
        memcpy(dst, &pEntry, nCopy);               // REP MOVSD (n>>2 dwords) + MOVSB (n&3)
    else
        *(void **)dst = pEntry;                    // low dword of the source slot
    pQueue->nCount++;                              // INC [EBX+4] 0x004c20bc
}

} // anonymous namespace

void __attribute__((fastcall)) CSavePointerFixupTable_ResolveOrQueueFortressPtr(
        int16_t nId, void **ppOut) {
    // M144-19: the 1998 order is CMP SI,-0x1 (0x004c1ed8) -> MOV dword [EDI],0
    // (0x004c1ee0) -> RET (0x004c1eea-eb) WITHOUT ever reading [0x005bdef0]; the
    // global is first loaded at 0x004c1eec. Taking pFix->pLookupTable0/pQueue0 as
    // call arguments dereferenced a NULL table on the id == -1 arm (the self-test
    // arm 5 proves it: rebuilt side faulted, original stored 0 and returned).
    if (nId == -1) { *ppOut = NULL; return; }                // 0x004c1ed8-eb
    CSavePointerFixupTable *pFix = g_SavePointerFixupTable_5bdef0;   // 0x004c1eec
    Fixup_ResolveOrQueue_Inline(nId, ppOut, pFix->pLookupTable0, pFix->pQueue0);
}
RE_REPLACE_SIG(0x004c1ed0, CSavePointerFixupTable_ResolveOrQueueFortressPtr,
               "asource/savegame.cpp", "5153555666");

void __attribute__((fastcall)) CSavePointerFixupTable_ResolveOrQueueProjectilePtr(
        int16_t nId, void **ppOut) {
    // M144-19: same early-out order as 0x004c1ed0 - CMP SI,-0x1 0x004c1fd8,
    // MOV [EDI],0 0x004c1fe0, global first read at 0x004c1fec.
    if (nId == -1) { *ppOut = NULL; return; }                // 0x004c1fd8-eb
    CSavePointerFixupTable *pFix = g_SavePointerFixupTable_5bdef0;   // 0x004c1fec
    Fixup_ResolveOrQueue_Inline(nId, ppOut, pFix->pLookupTable1, pFix->pQueue1);
}
RE_REPLACE_SIG(0x004c1fd0, CSavePointerFixupTable_ResolveOrQueueProjectilePtr,
               "asource/savegame.cpp", "5153555666");

void __attribute__((fastcall)) CSavePointerFixupTable_ResolveOrQueueComponentPtr(
        int16_t nId, void **ppOut) {
    // M144-19: CMP SI,-0x1 0x004c20d8, MOV [EDI],0 0x004c20e0, global first read
    // at 0x004c20ec (table field +0x30 at 0x004c20f5).
    if (nId == -1) { *ppOut = NULL; return; }                // 0x004c20d8-eb
    CSavePointerFixupTable *pFix = g_SavePointerFixupTable_5bdef0;   // 0x004c20ec
    Fixup_ResolveOrQueue_Inline(nId, ppOut, pFix->pLookupTable2, pFix->pQueue2);
}
RE_REPLACE_SIG(0x004c20d0, CSavePointerFixupTable_ResolveOrQueueComponentPtr,
               "asource/savegame.cpp", "5153555666");

void __attribute__((fastcall)) CSavePointerFixupTable_ResolveOrQueueWorldObjectPtr(
        int16_t nId, void **ppOut) {
    // M144-19: CMP SI,-0x1 0x004c21d8, MOV [EDI],0 0x004c21e0, global first read
    // at 0x004c21ec (table field +0x34 at 0x004c21f5).
    if (nId == -1) { *ppOut = NULL; return; }                // 0x004c21d8-eb
    CSavePointerFixupTable *pFix = g_SavePointerFixupTable_5bdef0;   // 0x004c21ec
    Fixup_ResolveOrQueue_Inline(nId, ppOut, pFix->pLookupTable3, pFix->pQueue3);
}
RE_REPLACE_SIG(0x004c21d0, CSavePointerFixupTable_ResolveOrQueueWorldObjectPtr,
               "asource/savegame.cpp", "5153555666");

// ============================================================================
// 0x004c22d0  CFortress_WriteComponentsChunk  (I43 chunk 4, session 183)
// __thiscall(CFortress *self in ECX, void *pFile on stack), RET 4 (c20400
// 0x004c23b6; digest M056.2 proves ECX=CFortress via caller 0x004bec70). Body
// read COMPLETE this session (strat_all.asm 249986-250071, 0xF0 bytes): count =
// [ECX+0x3d8c] cached at entry (0x004c22d4, slot [ESP+8]); ok flag byte=1
// (0x004c22e0); count==0 skips everything and returns 1 (JZ 0x004c23ae). Else
// buf = Mem_Alloc 0x00523420(0x47a) (0x004c22f2-04c22fc; NULL accepted, the
// original serialises/writes with it), chunk header on stack {1.04f, type 3,
// count, 0x47a} written via vtable +0x2c + NotifyWriteCallbacks 0x004de2c0
// (0x004c230b-0x004c233b), header-write failure -> ok=0 (0x004c2340); loop
// i < cached count ([ESP+0x14] slot constant; trip test + INC/CMP 0x004c2345-
// 0x004c23a0): the SLOT guard RE-READS [this+0x3d8c] per iteration (0x004c2353,
// JGE -> XOR ECX = NULL component, the reply-table row "Ghidra missed" claim
// verified: 0x004c235b-68 EDX=[EAX+0x3d90], ECX=[EDX+i*4]); serialise ALWAYS
// runs - CALL 0x004c23c0 (CFortressComponent_SerializeToSaveRecord, RET 4,
// comp may be NULL 0x004c2366-69) - but the record write is gated on ok
// (TEST AL JZ 0x004c2374); failed record write -> ok=0 (0x004c2394); buf freed
// via Mem_Free 0x00523220 (0x004c23a2-a8). Return = ok byte (AL 0x004c23ae,
// RET 4 0x004c23b6). Sig "83ec1c568b" = SUB ESP,0x1c; PUSH ESI; 8b... verified.
// NOT self-tested (needs a fortress + open stream).
// ============================================================================
uint8_t __attribute__((thiscall)) CFortress_WriteComponentsChunk(CFortress *self,
                                                                 void *pFile) {
    uint8_t ok = 1;                                   // MOV byte [ESP+7],1 0x004c22e0
    int32_t count = self->componentCount;             // cached at entry 0x004c22d4/22e5
    if (count != 0) {                                 // TEST ESI JZ 0x004c23ae 0x004c22da/e9
        uint8_t *buf = (uint8_t *)Mem_Alloc(0x47a); // 0x004c22f2-f7
        SavegameChunkHeader hdr;
        hdr.version = SAVEGAME_VERSION;               // 0x3f851eb8 0x004c2312
        hdr.id    = 3;                                // chunk type 3 0x004c231a
        hdr.count = (uint32_t)count;                  // cached count 0x004c2322
        hdr.size  = 0x47a;                            // 0x004c2326
        if (Stream_Write(pFile, &hdr, 0x10, 1) == 0)  // CALL [vtable+0x2c] + notify
            ok = 0;                                   // 0x004c232e-40
        for (int32_t i = 0; i < count; ++i) {         // 0x004c2345-4f, 0x004c2399-a0
            CFortressComponent *comp =
                (i < self->componentCount)            // guard RE-READS +0x3d8c 0x004c2353
                    ? self->components3d90[i]         // 0x004c235b-61
                    : NULL;                           // XOR ECX 0x004c2366
            RE_FUNC(void (__attribute__((thiscall)) *)(CFortressComponent *, uint8_t *),
                    0x004c23c0)(comp, buf);           // PUSH EBP; CALL 0x004c2369 (RET 4)
            if (ok != 0) {                            // serialize ran anyway; write gated
                if (Stream_Write(pFile, buf, 0x47a, 1) == 0)   // 0x004c2376-8b
                    ok = 0;                           // 0x004c2394
            }
        }
        Mem_Free(buf);                              // CALL 0x00523220 0x004c23a2-a8
    }
    return ok;                                        // MOV AL,[ESP+7]; RET 4 0x004c23ae-b6
}
RE_REPLACE_SIG(0x004c22d0, CFortress_WriteComponentsChunk,
               "asource/savegame.cpp", "83ec1c568b");

// ============================================================================
// 0x004c23c0  CFortressComponent_SerializeToSaveRecord  (I43 chunk 5, session 184)
// __thiscall(CFortressComponent *self in ECX, uint8_t *rec on stack), RET 4
// (c20400 0x004c2875; size 1208 per fnctx this session; sole caller =
// CFortress_WriteComponentsChunk 0x004c22d0 CALL 0x004c2369 - with this hook
// installed that RE_FUNC call site lands here, I42 precedent).
// Body read COMPLETE this session (full asm dump 0x004c23c0-0x004c2875 via
// fnctx.py): EBX=self 0x004c23c1, EBP=rec [ESP+0xc] 0x004c23c4. NO NULL test on
// self (faithful: a NULL comp from the caller's slot guard faults, as original).
// own saveId14c WORD 0x23c8-23d1; 8x targetQueue[i] saveId14c WORD / 0xffff
// loop 0x23d5-0x23fe; [comp+0x188]->+0x14c and [comp+0x18c]->+0x164 WORD
// 0x2400-0x242e; obj_144->+0x14 WORD 0x2432-0x2444; ownerFortress->entityId28
// BYTE / 0xff 0x2448-0x245a; comp 0x3f8/0x3f9 bytes + 0x3fc dword 0x245d-0x2475;
// 4x [comp+0x400+i*4]->+0x28 BYTE / 0xff 0x2478-0x2499. Two identical switch
// blocks (0x249b-0x24ec on [comp+0x410] = target, 0x24f0-0x2541 on [comp+0x424]
// = second CAttackTarget in pad_424): byte type at rec+0x23/0x24 (MOV CL,BYTE
// of the dword), jump tables 0x004c2878/0x004c288c with CMP type,4 + JA ->
// default; type 1 reads obj+0x14c (comp saveId), 2 obj+0x28 (fort entityId28),
// 4 obj+0x1c8 (proj saveId); type 0/3/>4 and NULL obj all land on
// OR EAX,0xffffffff (0x24e9/0x253e) -> WORD 0xffff. memcpy pairs: t1/t2 pos
// 12B -> rec 0x29/0x35 (0x2545-0x257a), then six 12-byte blocks comp 0x00,
// 0x0c, 0x18, 0x24 -> rec 0x41, 0x4d, 0x59, 0x65 and comp 0x3c -> rec 0x7d
// BEFORE comp 0x30 -> rec 0x71 (0x2575-0x2600; non-overlapping, kept asm
// order). def 0x54c: NULL -> -1 else (p-0x00576988)/0x268 signed
// (SUB/IMUL 0x3531dec1/SAR 7 0x2603-0x2627) stored WORD rec+0x89. Bytes/dwords
// 0xcc,0xcd / 0xd0,0xd4 in pad_08c (0x2631-0x265b); 0x44-byte REP MOVSD
// comp+0xdc -> rec+0x95 (0x2661-0x2672, covers animChannel+pad_11c). i150/i154
// BYTEs, +0x158 DWORD (pad_158), selectionFlags DWORD -> rec 0xd9/0xda/0xdb/
// 0xdf (0x2674-0x26a4); BYTEs i180, gunnerSkill, i190, i194, powered198,
// weapon19c, [0x1a0], [0x1a4] (pad_1a0), pulseState1ac -> rec 0xe3..0xeb
// (0x26aa-0x2710). Callback search 0x2716-0x275d: for each behaviorTick[i]
// (8, counter in a stack slot) walk the NULL-terminated table at [0x00566448]
// (MOVSX EAX,CX index - truncation irrelevant below 32768 entries); match ->
// index, none/NULL fn/empty table -> -1; store WORD rec+0xec+i*2. slotBlock
// 0x200 REP MOVSD -> rec+0xfc (0x275f-0x2770). BYTEs unk3dc/e0/e4, [0x3e8]
// (pad_3e8) -> rec 0x2fc..0x2ff; unk3ec, stateFlags dwords -> 0x300/0x304;
// 2x low WORD of dwords [0x43c],[0x440] (pad_43c) -> 0x308/0x30a (0x27ba-
// 0x27d8); BYTE unk444, DWORD [0x448] (pad_448), specialFlags DWORD, BYTE of
// stepCounter, DWORD [0x528] (pad_526) -> rec 0x30c..0x316; 16 bytes f52c..
// f538 -> 0x31a (0x2816-0x2841); 0xd0 REP MOVSD comp+0x550 (curHealth550..
// i5d4) -> 0x32a; matWorld 0x40 -> 0x3fa; matScreen 0x40 -> 0x43a
// (0x2844-0x286f). Record fully covered: 0x43a+0x40 = 0x47a = the caller's
// element size. Reply verified correct everywhere (AI audit "OK" held).
// Sig "538bd9558b" = first 5 exe bytes (PUSH EBX; MOV EBX,ECX; PUSH EBP; 8b...)
// 0x004c23c0; reply sig "538bd9558b6c240c" trimmed to 5 per the check_hooks
// rule (memory note).
// ============================================================================
void __attribute__((thiscall)) CFortressComponent_SerializeToSaveRecord(
        CFortressComponent *self, uint8_t *rec) {
    const uint8_t *comp = (const uint8_t *)self;  // MOV EBX,ECX 0x004c23c1

    *(uint16_t *)(rec + 0x00) = (uint16_t)self->saveId14c;  // 0x004c23c8-23d1

    for (int32_t i = 0; i < 8; ++i) {                        // 0x004c23e3-23fe
        const CFortressComponent *p = self->targetQueue[i];
        *(uint16_t *)(rec + 0x02 + i * 2) = p ? (uint16_t)p->saveId14c : 0xffff;
    }

    const void *p;
    p = *(const void *const *)(comp + 0x188);                // pad_188 ref 0x2400
    *(uint16_t *)(rec + 0x12) = p ? (uint16_t)*(const uint32_t *)((const uint8_t *)p + 0x14c)
                                  : 0xffff;                  // 0x004c2400-2415
    p = *(const void *const *)(comp + 0x18c);                // pad_188 ref 0x2419
    *(uint16_t *)(rec + 0x14) = p ? (uint16_t)*(const uint32_t *)((const uint8_t *)p + 0x164)
                                  : 0xffff;                  // 0x004c2419-242e
    p = self->obj_144;
    *(uint16_t *)(rec + 0x16) = p ? (uint16_t)*(const uint32_t *)((const uint8_t *)p + 0x14)
                                  : 0xffff;                  // 0x004c2432-2444
    p = self->ownerFortress;
    rec[0x18] = p ? (uint8_t)((const CFortress *)p)->entityId28 : 0xff;  // 0x2448-245a

    rec[0x19] = self->pad_3f8;                               // 0x004c245d-2463
    rec[0x1a] = self->ownerPlayer;                           // 0x004c2466-246c
    *(uint32_t *)(rec + 0x1b) = *(const uint32_t *)(comp + 0x3fc);  // pad_3fa 0x246f

    for (int32_t i = 0; i < 4; ++i) {                        // pad_3fa ptrs 0x2480
        p = *(const void *const *)(comp + 0x400 + i * 4);
        rec[0x1f + i] = p ? (uint8_t)*(const uint32_t *)((const uint8_t *)p + 0x28)
                          : 0xff;                            // 0x004c2478-2499
    }

    const CAttackTarget *t1 = &self->target;                 // 0x410 0x004c249b
    rec[0x23] = (uint8_t)t1->type;                           // MOV CL,BYTE 0x249b
    uint16_t v1 = 0xffff;                                    // default OR EAX,0xff..
    if (t1->obj != NULL) {                                   // JZ -> default 0x24be
        if (t1->type == 1)                                   //   caseD_1: +0x14c
            v1 = (uint16_t)*(const uint32_t *)((const uint8_t *)t1->obj + 0x14c);
        else if (t1->type == 2)                              //   caseD_2: +0x28
            v1 = (uint16_t)*(const uint32_t *)((const uint8_t *)t1->obj + 0x28);
        else if (t1->type == 4)                              //   caseD_4: +0x1c8
            v1 = (uint16_t)*(const uint32_t *)((const uint8_t *)t1->obj + 0x1c8);
    }                                                        // types 0/3/>4: default
    *(uint16_t *)(rec + 0x25) = v1;                          // 0x004c24ec

    const CAttackTarget *t2 = (const CAttackTarget *)(comp + 0x424);  // pad_424 0x24f0
    rec[0x24] = (uint8_t)t2->type;
    uint16_t v2 = 0xffff;
    if (t2->obj != NULL) {                                   // JZ -> default 0x2513
        if (t2->type == 1)
            v2 = (uint16_t)*(const uint32_t *)((const uint8_t *)t2->obj + 0x14c);
        else if (t2->type == 2)
            v2 = (uint16_t)*(const uint32_t *)((const uint8_t *)t2->obj + 0x28);
        else if (t2->type == 4)
            v2 = (uint16_t)*(const uint32_t *)((const uint8_t *)t2->obj + 0x1c8);
    }
    *(uint16_t *)(rec + 0x27) = v2;                          // 0x004c2541

    memcpy(rec + 0x29, &t1->pos, 0x0c);                      // comp+0x418 0x2545
    memcpy(rec + 0x35, &t2->pos, 0x0c);                      // comp+0x42c 0x2561
    memcpy(rec + 0x41, comp + 0x00, 0x0c);                   // localPos 0x2575
    memcpy(rec + 0x4d, comp + 0x0c, 0x0c);                   // pad_00c+yaw 0x258e
    memcpy(rec + 0x59, comp + 0x18, 0x0c);                   // pad_014 0x25aa
    memcpy(rec + 0x65, comp + 0x24, 0x0c);                   // pad_014 0x25c1
    memcpy(rec + 0x7d, comp + 0x3c, 0x0c);                   // asm writes 0x7d first
    memcpy(rec + 0x71, comp + 0x30, 0x0c);                   //        then 0x71

    const uint8_t *pDef = (const uint8_t *)self->def;        // [EBX+0x54c] 0x2603
    *(int16_t *)(rec + 0x89) = pDef
        ? (int16_t)(((intptr_t)pDef - (intptr_t)g_unitRecordBlock_576988) / 0x268)   // SUB/IMUL magic 0x260d-25
        : (int16_t)-1;                                       // OR EDX,-1 0x004c2627

    rec[0x8b] = comp[0xcc];                                  // pad_08c 0x004c2631
    rec[0x8c] = comp[0xcd];                                  // 0x004c263d
    *(uint32_t *)(rec + 0x8d) = *(const uint32_t *)(comp + 0xd0);  // 0x004c2649
    *(uint32_t *)(rec + 0x91) = *(const uint32_t *)(comp + 0xd4);  // 0x004c2655
    memcpy(rec + 0x95, comp + 0xdc, 0x44);                   // REP MOVSD 0x11 0x2661

    rec[0xd9] = (uint8_t)self->i150;                         // MOV DL,BYTE 0x004c2674
    rec[0xda] = (uint8_t)self->i154;                         // 0x004c2686
    *(uint32_t *)(rec + 0xdb) = *(const uint32_t *)(comp + 0x158);  // pad_158 0x2692
    *(uint32_t *)(rec + 0xdf) = self->selectionFlags;        // 0x004c269e
    rec[0xe3] = (uint8_t)self->i180;                         // 0x004c26aa
    rec[0xe4] = (uint8_t)self->gunnerSkill;                  // 0x004c26b6
    rec[0xe5] = (uint8_t)self->i190;                         // 0x004c26c2
    rec[0xe6] = (uint8_t)self->i194;                         // 0x004c26ce
    rec[0xe7] = (uint8_t)self->powered198;                   // 0x004c26da
    rec[0xe8] = (uint8_t)self->weapon19c;                    // 0x004c26e6
    rec[0xe9] = comp[0x1a0];                                 // pad_1a0 0x004c26f2
    rec[0xea] = comp[0x1a4];                                 // 0x004c26fe
    rec[0xeb] = (uint8_t)self->pulseState1ac;                // 0x004c270a

    void **const pCbTable = g_BehaviorTickCbTable_566448;  // MOV EAX,[...] 0x272a
    for (int32_t i = 0; i < 8; ++i) {                        // stack counter 8 0x271c
        void *fn = (void *)(uintptr_t)self->behaviorTick[i];
        int16_t nIdx = -1;                                   // OR ECX,0xffffffff 0x2748
        if (fn != NULL) {                                    // TEST/JZ 0x004c2726-28
            int32_t cur = 0;                                 // XOR ECX 0x004c272f
            void *entry = pCbTable[0];
            while (entry != NULL) {                          // 0x004c2731-0x004c2746
                if (fn == entry) { nIdx = (int16_t)cur; break; }  // CMP/JZ 0x2735-37
                ++cur;
                entry = pCbTable[cur];  // MOVSX EAX,CX: 16-bit index wrap is
            }                                               // moot for < 32768 slots
        }
        *(int16_t *)(rec + 0xec + i * 2) = nIdx;             // MOV word [ESI],CX 0x274f
    }

    memcpy(rec + 0xfc, comp + 0x1d8, 0x200);                 // slotBlock 0x275f-2770
    rec[0x2fc] = (uint8_t)self->unk3dc;                      // 0x004c2772
    rec[0x2fd] = (uint8_t)self->unk3e0;                      // 0x004c277e
    rec[0x2fe] = (uint8_t)self->unk3e4;                      // 0x004c278a
    rec[0x2ff] = comp[0x3e8];                                // pad_3e8 0x004c2796
    *(uint32_t *)(rec + 0x300) = self->unk3ec;               // 0x004c27a2
    *(uint32_t *)(rec + 0x304) = self->stateFlags;           // 0x004c27ae
    for (int32_t i = 0; i < 2; ++i)                          // WORD of dwords
        *(uint16_t *)(rec + 0x308 + i * 2) =                 //   [comp+0x43c+i*4]
            (uint16_t)*(const uint32_t *)(comp + 0x43c + i * 4);  // 0x004c27cb-27d8
    rec[0x30c] = (uint8_t)self->unk444;                      // 0x004c27da
    *(uint32_t *)(rec + 0x30d) = *(const uint32_t *)(comp + 0x448);  // pad_448 0x27ec
    *(uint32_t *)(rec + 0x311) = self->specialFlags;         // 0x004c27f8
    rec[0x315] = (uint8_t)self->stepCounter;                 // MOV CL,BYTE 0x004c2804
    *(uint32_t *)(rec + 0x316) = *(const uint32_t *)(comp + 0x528);  // pad_526 0x2810
    memcpy(rec + 0x31a, comp + 0x52c, 0x10);                 // f52c..f538 0x2816-2841
    memcpy(rec + 0x32a, comp + 0x550, 0xd0);                 // REP MOVSD 0x34 0x2844
    memcpy(rec + 0x3fa, comp + 0x490, 0x40);                 // matWorld 0x004c284b
    memcpy(rec + 0x43a, comp + 0x4d0, 0x40);                 // matScreen 0x285e; +0x40
                                                             // = 0x47a, record full
}
RE_REPLACE_SIG(0x004c23c0, CFortressComponent_SerializeToSaveRecord,
               "asource/savegame.cpp", "538bd9558b");

// ============================================================================
// 0x004c28a0  CFortressComponent_DeserializeFromSaveRecord  (I43 chunk 6, session 185)
// Twin of CFortressComponent_SerializeToSaveRecord (chunk 5): unpacks the
// 0x47a-byte component record back into this CFortressComponent.
// __thiscall(CFortressComponent *self in ECX, const uint8_t *rec [ESP+0xc]),
// RET 4 (c20400 0x004c3030; size 1909 per fnctx THIS session; sole caller =
// 0x0043ec70 CALL 0x0043f6db - the component "load from record" ctor, NOT yet
// rebuilt, so once installed the hook fires from original code).
// Body read COMPLETE this session (fnctx asm dump 0x004c28a0-0x004c3014 plus
// tail slice strat_all.asm 250964-250972): EBX=self 0x004c28a9, EBP=rec
// 0x004c28a5. NO NULL test on self. Head 0x004c28ad-28ce: MOVSX WORD rec+0 ->
// DWORD comp+0x14c, then UNCONDITIONAL fixups->pLookupTable2[id] = comp - a
// -1 id would write slot -1 (faithful, no guard). The fixup sites below are
// the INLINE shape (CMP -1 / lookup / Mem_Alloc 0x00523420(8) / entry WORD
// id + ppField / CALL CDynArray_InsertAt 0x00409c40 index -1), NOT calls to
// the 0x004c1ed0.. free fns -> reuse SaveFixup_ResolveOrQueue (I42 helper).
// 8x WORD rec+2+i*2 -> comp+0x160+i*4 targetQueue (component table2/queue2,
// loop 0x28d8-2941); WORD 0x12 -> +0x188 comp (0x2943); WORD 0x14 -> +0x18c
// worldobj table3/queue3 (0x299a); WORD 0x16 -> +0x144 UIWindow table4/queue4
// (0x29ef); BYTE 0x18 MOVSX -> +0x3f4 ownerFortress table0/queue0 (0x2a46);
// 4x BYTE 0x1f+i -> comp+0x400+i*4 fortress (loop 0x2aa7-2b07); bytes 0x3f8/
// 0x3f9 + dword 0x3fc from rec 0x19/0x1a/0x1b (0x2b09-2b1e). Switch blocks
// 0x2b24-2c19 and 0x2c19-2d0d: MOVSX BYTE rec 0x23/0x24 -> DWORD comp+0x410/
// 0x424 type; WORD id rec 0x25/0x27; CMP 4/JA -> no obj store; jump tables
// 0x004c3034/0x004c3048 read via Ghidra read_memory THIS session: entry[3] =
// the caseD_0 store-NULL block (0x004c2c00/0x004c2cf4), so types 0 AND 3 ->
// obj=NULL (reply's "case 0/case 3" CONFIRMED); case 1 -> inline component
// fixup on comp+0x414/0x428, case 2 -> fortress, case 4 -> CALL 0x004c1fd0
// (0x2c14/0x2d08: CX=id, EDX=ppField - hits the chunk-4 projectile hook).
// 12B pos copies rec 0x29/0x35 -> comp+0x418/0x42c (0x2d0d-2d42); six 12B
// blocks rec 0x41/4d/59/65 -> comp 0x00/0c/18/24, then rec 0x7d -> comp 0x3c
// BEFORE rec 0x71 -> comp 0x30 (0x2d42-2dc6, asm order kept). def 0x54c
// 0x2dc9-2ded: MOV AX; CMP AX,0xffff -> NULL, else MOVSX + LEA 9x/19x/77x,
// *8 chain = (int32)id * 0x268 + 0x00576988 (same magic as 0x004c1eb0).
// Bytes 0xcc/0xcd + dwords 0xd0/0xd4 from rec 0x8b..0x94 (pad_08c, unaligned
// loads); 0x44-byte REP MOVSD rec+0x95 -> comp+0xdc (0x11 0x2e23). MOVSX
// BYTEs -> DWORD i150/i154 (rec 0xd9/0xda), pad_158 DWORD, selectionFlags
// DWORD (0x2e36-2e67); 9 MOVSX BYTEs -> comp 0x180,0x184,0x190,0x194,0x198,
// 0x19c,0x1a0,0x1a4,0x1ac (rec 0xe3..0xeb). Callback RESTORE (inverse of
// chunk 5's walk): 8x WORD rec+0xec+i*2, -1 -> NULL else direct index
// [idx*4 + 0x00566448] (0x2ee8-2f0e, no table search), stored into
// behaviorTick[8] at comp+0x1b4. 0x200 slot block rec+0xfc -> comp+0x1d8
// (0x2f10). MOVSX BYTEs -> DWORD 0x3dc/e0/e4/0x3e8 (rec 0x2fc..ff; 0x3e8 is a
//   sign-extended DWORD STORE 0x2f4a, not a byte store - chunk 5 only READ a
//   byte there; the self-test caught my first byte-store version);
// dwords 0x3ec/0x438; 2x MOVSX WORD -> DWORD comp+0x43c/0x440 (loop 0x2f7b);
// MOVSX BYTE -> DWORD 0x444; pad_448/specialFlags dwords (0x448/0x520);
// MOVSX BYTE -> WORD stepCounter 0x524 (2-byte store 0x2fc1, unlike chunk 5's
// 1-byte read); pad_526 DWORD 0x528; 16B rec 0x31a -> comp+0x52c (unrolled
// 4 dwords); 0xd0 REP MOVSD rec+0x32a -> comp+0x550 (0x34 0x2ffc); matWorld
// 0x40 rec+0x3fa -> comp+0x490; matScreen 0x40 rec+0x43a -> comp+0x4d0
// (0x3016-3027). Record consumption 0x43a+0x40 = 0x47a, exactly chunk 5's
// size. Reply verified correct everywhere (AI audit "OK" held); sig
// "83ec085355" = first 5 exe bytes (83 ec 08 / 53 / 55 at 0x004c28a0).
// ============================================================================
void __attribute__((thiscall)) CFortressComponent_DeserializeFromSaveRecord(
        CFortressComponent *self, const uint8_t *rec) {
    uint8_t *comp = (uint8_t *)self;                     // MOV EBX,ECX 0x004c28a9
    auto insert_fn = RE_FUNC(CDynArray_InsertAtFn, 0x00409c40);
    CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;

    self->saveId14c = (int32_t)*(const int16_t *)(rec + 0x00);  // MOVSX 0x004c28ad
    fixups->pLookupTable2[self->saveId14c] = self;      // 0x004c28b7-28ce, no guard

    for (int32_t i = 0; i < 8; ++i) {                   // 0x004c28d8-2941
        SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0x02 + i * 2),
                                 (void **)&self->targetQueue[i],
                                 fixups->pLookupTable2, fixups->pQueue2, insert_fn);
    }

    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0x12),  // 0x004c2943
                             (void **)(comp + 0x188),
                             fixups->pLookupTable2, fixups->pQueue2, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0x14),  // 0x004c299a
                             (void **)(comp + 0x18c),
                             fixups->pLookupTable3, fixups->pQueue3, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0x16),  // 0x004c29ef
                             &self->obj_144,
                             fixups->pLookupTable4, fixups->pQueue4, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)(int8_t)rec[0x18],               // 0x004c2a46
                             (void **)&self->ownerFortress,
                             fixups->pLookupTable0, fixups->pQueue0, insert_fn);

    for (int32_t i = 0; i < 4; ++i) {                   // 0x004c2aa7-2b07
        SaveFixup_ResolveOrQueue((int16_t)(int8_t)rec[0x1f + i],
                                 (void **)(comp + 0x400 + i * 4),
                                 fixups->pLookupTable0, fixups->pQueue0, insert_fn);
    }

    self->pad_3f8 = rec[0x19];                          // 0x004c2b09-2b12
    self->ownerPlayer = rec[0x1a];                      // 0x004c2b12-2b15
    *(uint32_t *)(comp + 0x3fc) = *(const uint32_t *)(rec + 0x1b);  // pad_3fa 0x2b1b

    CAttackTarget *t1 = &self->target;                  // 0x410; 0x004c2b24
    t1->type = (int32_t)(int8_t)rec[0x23];              // MOVSX -> DWORD 0x2b2a
    int16_t nId1 = *(const int16_t *)(rec + 0x25);      // 0x004c2b30
    switch (t1->type) {                                 // CMP 4/JA + table 0x004c3034
    case 0:
    case 3:                                             // entry[3] = caseD_0 block
        t1->obj = NULL;                                 // 0x004c2c00
        break;
    case 1:                                             // 0x004c2b53 component
        SaveFixup_ResolveOrQueue(nId1, (void **)&t1->obj,
                                 fixups->pLookupTable2, fixups->pQueue2, insert_fn);
        break;
    case 2:                                             // 0x004c2bad fortress
        SaveFixup_ResolveOrQueue(nId1, (void **)&t1->obj,
                                 fixups->pLookupTable0, fixups->pQueue0, insert_fn);
        break;
    case 4:                                             // CALL 0x004c1fd0 0x004c2c14
        CSavePointerFixupTable_ResolveOrQueueProjectilePtr(nId1, (void **)&t1->obj);
        break;
    default:                                            // JA 0x004c2c19: obj untouched
        break;
    }

    CAttackTarget *t2 = (CAttackTarget *)(comp + 0x424);  // pad_424; 0x004c2c19
    t2->type = (int32_t)(int8_t)rec[0x24];              // MOVSX -> DWORD 0x2c1f
    int16_t nId2 = *(const int16_t *)(rec + 0x27);      // 0x004c2c25
    switch (t2->type) {                                 // table 0x004c3048, entry[3] = 0x004c2cf4
    case 0:
    case 3:
        t2->obj = NULL;                                 // 0x004c2cf4
        break;
    case 1:                                             // 0x004c2c48 component
        SaveFixup_ResolveOrQueue(nId2, (void **)&t2->obj,
                                 fixups->pLookupTable2, fixups->pQueue2, insert_fn);
        break;
    case 2:                                             // 0x004c2ca1 fortress
        SaveFixup_ResolveOrQueue(nId2, (void **)&t2->obj,
                                 fixups->pLookupTable0, fixups->pQueue0, insert_fn);
        break;
    case 4:                                             // CALL 0x004c1fd0 0x004c2d08
        CSavePointerFixupTable_ResolveOrQueueProjectilePtr(nId2, (void **)&t2->obj);
        break;
    default:                                            // JA 0x004c2d0d
        break;
    }

    memcpy(&t1->pos, rec + 0x29, 0x0c);                 // comp+0x418 0x004c2d0d-2d29
    memcpy(&t2->pos, rec + 0x35, 0x0c);                 // comp+0x42c 0x2d2c-2d3f
    memcpy(comp + 0x00, rec + 0x41, 0x0c);              // 0x004c2d42
    memcpy(comp + 0x0c, rec + 0x4d, 0x0c);              // 0x004c2d59
    memcpy(comp + 0x18, rec + 0x59, 0x0c);              // 0x004c2d67
    memcpy(comp + 0x24, rec + 0x65, 0x0c);              // 0x004c2d7e
    memcpy(comp + 0x3c, rec + 0x7d, 0x0c);              // asm copies 0x7d first 0x2d95
    memcpy(comp + 0x30, rec + 0x71, 0x0c);              // then 0x71           0x2dac

    int16_t nDefId = *(const int16_t *)(rec + 0x89);    // MOV AX 0x004c2dc9
    self->def = (nDefId == -1) ? NULL                   // CMP AX,0xffff -> XOR EAX
        : (CComponentDef *)(uintptr_t)                  // MOVSX + 9x/19x/77x *8 LEA
              ((uintptr_t)g_unitRecordBlock_576988 + (int32_t)nDefId * 0x268);   // 0x004c2dda-2de6

    comp[0xcc] = rec[0x8b];                             // pad_08c 0x004c2df3
    comp[0xcd] = rec[0x8c];                             // 0x004c2dff
    *(uint32_t *)(comp + 0xd0) = *(const uint32_t *)(rec + 0x8d);  // 0x004c2e0b
    *(uint32_t *)(comp + 0xd4) = *(const uint32_t *)(rec + 0x91);  // 0x004c2e17
    memcpy(comp + 0xdc, rec + 0x95, 0x44);              // REP MOVSD 0x11 0x004c2e23

    self->i150 = (int32_t)(int8_t)rec[0xd9];            // MOVSX 0x004c2e36
    self->i154 = (int32_t)(int8_t)rec[0xda];            // 0x004c2e48
    *(uint32_t *)(comp + 0x158) = *(const uint32_t *)(rec + 0xdb);  // pad_158 0x2e55
    self->selectionFlags = *(const uint32_t *)(rec + 0xdf);         // 0x004c2e61
    self->i180 = (int32_t)(int8_t)rec[0xe3];            // 0x004c2e6d
    self->gunnerSkill = (int32_t)(int8_t)rec[0xe4];     // 0x004c2e7a
    self->i190 = (int32_t)(int8_t)rec[0xe5];            // 0x004c2e87
    self->i194 = (int32_t)(int8_t)rec[0xe6];            // 0x004c2e94
    self->powered198 = (int32_t)(int8_t)rec[0xe7];      // 0x004c2ea1
    self->weapon19c = (int32_t)(int8_t)rec[0xe8];       // 0x004c2eae
    *(int32_t *)(comp + 0x1a0) = (int32_t)(int8_t)rec[0xe9];  // pad_1a0 0x004c2ebb
    *(int32_t *)(comp + 0x1a4) = (int32_t)(int8_t)rec[0xea];  // 0x004c2ece
    self->pulseState1ac = (int32_t)(int8_t)rec[0xeb];   // 0x004c2edb

    void **const pCbTable = g_BehaviorTickCbTable_566448;  // 0x004c2efe
    for (int32_t i = 0; i < 8; ++i) {                   // ESI=8 counter 0x004c2e43
        int16_t nIdx = *(const int16_t *)(rec + 0xec + i * 2);   // MOV CX 0x2eee
        void *pFn = (nIdx == -1) ? NULL : pCbTable[nIdx];        // XOR / direct index
        self->behaviorTick[i] = (uint32_t)(uintptr_t)pFn;        // 0x004c2f05
    }

    memcpy(comp + 0x1d8, rec + 0xfc, 0x200);            // REP MOVSD 0x80 0x004c2f10
    self->unk3dc = (int32_t)(int8_t)rec[0x2fc];         // MOVSX 0x004c2f23
    self->unk3e0 = (int32_t)(int8_t)rec[0x2fd];         // 0x004c2f30
    self->unk3e4 = (int32_t)(int8_t)rec[0x2fe];         // 0x004c2f3d
    *(int32_t *)(comp + 0x3e8) =                        // MOVSX BYTE + DWORD store
        (int32_t)(int8_t)rec[0x2ff];                    //   0x004c2f4a-2f51 (pad_3e8)
    self->unk3ec = *(const uint32_t *)(rec + 0x300);    // 0x004c2f57
    self->stateFlags = *(const uint32_t *)(rec + 0x304);           // 0x004c2f63
    for (int32_t i = 0; i < 2; ++i)                     // MOVSX WORD -> DWORD
        *(int32_t *)(comp + 0x43c + i * 4) =            // loop 0x004c2f7b-2f8c
            (int32_t)*(const int16_t *)(rec + 0x308 + i * 2);
    self->unk444 = (int32_t)(int8_t)rec[0x30c];         // 0x004c2f8e
    *(uint32_t *)(comp + 0x448) = *(const uint32_t *)(rec + 0x30d);  // pad_448 0x2f9b
    self->specialFlags = *(const uint32_t *)(rec + 0x311);          // 0x004c2fa7
    self->stepCounter = (uint16_t)(int8_t)rec[0x315];   // MOVSX DX, WORD store 0x2fb9
    *(uint32_t *)(comp + 0x528) = *(const uint32_t *)(rec + 0x316);  // pad_526 0x2fc8
    memcpy(comp + 0x52c, rec + 0x31a, 0x10);            // 4 dwords 0x2fd4-2ff9
    memcpy(comp + 0x550, rec + 0x32a, 0xd0);            // REP MOVSD 0x34 0x004c2ffc
    memcpy(comp + 0x490, rec + 0x3fa, 0x40);            // matWorld 0x3003-3014
    memcpy(comp + 0x4d0, rec + 0x43a, 0x40);            // matScreen 0x3016-3027
}
RE_REPLACE_SIG(0x004c28a0, CFortressComponent_DeserializeFromSaveRecord,
               "asource/savegame.cpp", "83ec085355");

// ============================================================================
// 0x004c3060  CSaveGameManager_WriteProjectileListChunk  (I43 chunk 7, session 186)
// __thiscall(CSaveGameManager *self in ECX (unused), CProjectileOrEffect *pHead,
// int32_t chunkType, void *pFile on stack), RET 0xc (c20c00 0x004c3156; size
// 249). Body read COMPLETE this session (fnctx asm dump 0x004c3060-0x004c3156):
// EBX = pHead [ESP+0x1c] (0x004c3064); ok flag byte = 1 (MOV byte [ESP+0xb],1
// 0x004c306d); pHead NULL -> return 1 straight away (JZ 0x004c314d). Count loop
// 0x004c307e-0x004c3083 walks [node+0] links (ECX = element count); chunkType
// read [ESP+0x2c] and pFile [ESP+0x30] at 0x004c3085/89. Stack chunk header
// (LEA EAX,[ESP+0x18] E-0x10 at 0x004c3095) = { 1.04f ([ESP+0x20] E-0x10 at 0x004c30a2), chunkType ([ESP+0x18] E-0xc at 0x004c308d),
// count (0x004c3099), 0x12a (0x004c30aa) }, written vtable +0x2c Write(this,
// hdr,0x10,1) + NotifyWriteCallbacks 0x004de2c0 (0x004c30b2-bb); written==0 ->
// ok=0 (0x004c30c0-c4). buf = Mem_Alloc 0x00523420(0x12a) (0x004c30ce); NULL
// is ACCEPTED (EBP stays 0, still passed as rec 0x004c3112) and the block is
// NEVER freed - the original leaks 0x12a bytes per call; kept per Rule 1. Alloc
// OK -> 9 scratch dwords zeroed at +0xf6,0xfa,0xfe,0x10e,0x112,0x116,0x11e,
// 0x122,0x126 (0x004c30da-0x004c3110). Per node (loop 0x004c3112-0x004c314b):
// serialise CALL 0x004c3160 ALWAYS runs (0x004c3115) but the record write is
// gated on ok (TEST AL / JZ 0x004c311a-20); failed write -> ok=0 (0x004c313c-40);
// next = [node+0] (0x004c3145). Return = ok byte (MOV AL,[ESP+0xb] 0x004c314d,
// RET 0xc 0x004c3156). Existing callers (Savegame_Save 0x004be140 x3 + 1 more,
// and the
// RE_FUNC at savegame.cpp:207) reach the hook transparently.
// Sig "83ec14538b" = SUB ESP,0x14; PUSH EBX; 8b (0x004c3060-67, seen in the asm
// above); reply sig "83ec14538b5c241c" trimmed to 5 per the check_hooks rule.
// NOT self-tested: needs a real VFS stream (original NotifyWriteCallbacks 0x4de2c0).
// ============================================================================
void __attribute__((thiscall)) CProjectileOrEffect_SerializeToSaveRecord(
        CProjectileOrEffect *self, uint8_t *rec);   // body below (0x004c3160)

uint8_t __attribute__((thiscall)) CSaveGameManager_WriteProjectileListChunk(
        void *self, CProjectileOrEffect *pHead, int32_t chunkType, void *pFile) {
    (void)self;                                       // ECX never dereferenced
    uint8_t ok = 1;                                   // 0x004c306d
    if (pHead != NULL) {                              // 0x004c306b-72
        int32_t count = 0;                            // count loop 0x004c307a-83
        for (const CProjectileOrEffect *cur = pHead; cur != NULL; cur = cur->next)
            ++count;
        SavegameChunkHeader hdr;                      // stack header 0x004c3095
        hdr.version = SAVEGAME_VERSION;               // 0x3f851eb8 0x004c30a2
        hdr.id      = (uint32_t)chunkType;            // 0x004c308d
        hdr.count   = (uint32_t)count;                // 0x004c3099
        hdr.size    = 0x12a;                          // 0x004c30aa
        if (Stream_Write(pFile, &hdr, 0x10, 1) == 0)  // vtable+0x2c + notify 0x4de2c0
            ok = 0;                                   // 0x004c30c0-c4
        uint8_t *buf = (uint8_t *)Mem_Alloc(0x12a); // 0x004c30ce; never freed (faithful)
        if (buf != NULL) {                            // 0x004c30d6-38
            *(uint32_t *)(buf + 0xf6)  = 0;           // 0x004c30da
            *(uint32_t *)(buf + 0xfa)  = 0;           // 0x004c30e0
            *(uint32_t *)(buf + 0xfe)  = 0;           // 0x004c30e6
            *(uint32_t *)(buf + 0x10e) = 0;           // 0x004c30ec
            *(uint32_t *)(buf + 0x112) = 0;           // 0x004c30f2
            *(uint32_t *)(buf + 0x116) = 0;           // 0x004c30f8
            *(uint32_t *)(buf + 0x11e) = 0;           // 0x004c30fe
            *(uint32_t *)(buf + 0x122) = 0;           // 0x004c3104
            *(uint32_t *)(buf + 0x126) = 0;           // 0x004c310a
        }
        for (CProjectileOrEffect *cur = pHead; cur != NULL; cur = cur->next) {
            CProjectileOrEffect_SerializeToSaveRecord(cur, buf);  // CALL 0x004c3115
            if (ok != 0) {                            // write gated; serialise ran anyway
                if (Stream_Write(pFile, buf, 0x12a, 1) == 0)   // 0x004c3122-37
                    ok = 0;                           // 0x004c313c-40
            }
        }
    }
    return ok;                                        // MOV AL,[ESP+0xb] 0x004c314d
}
RE_REPLACE_SIG(0x004c3060, CSaveGameManager_WriteProjectileListChunk,
               "asource/savegame.cpp", "83ec14538b");

// ============================================================================
// 0x004c3160  CProjectileOrEffect_SerializeToSaveRecord  (I43 chunk 7, session 186)
// __thiscall(CProjectileOrEffect *self in ECX -> EBX 0x004c3166, uint8_t *rec
// [ESP+0xc] -> EBP 0x004c3162), RET 0x4 (c20400 0x004c34f6; size 921). Sole
// caller = 0x004c3115 in CSaveGameManager_WriteProjectileListChunk 0x004c3060.
// Legacy RE_NOTES name "CProjectileOrEffect_WriteSaveRecord" (RE_NOTES:2246, and
// the "RET 0xc" note in component.h:19/795) - the asm this session shows RET 0x4
// (c20400 0x004c34f6); canonical name per this reply/digest = ..._SerializeToSave-
// Record, twin of chunk 5/6's component pair.
// Body read COMPLETE this session (fnctx asm dump 0x004c3160-0x004c34f6); NO NULL
// test on self or rec (faithful). WORD rec+0x00 <- saveId1c8 (0x004c316a/7f);
// 17 floats anim (0x44) -> rec+0x02 REP MOVSD ECX=0x11 (0x004c3171-83); BYTE
// ownerId -> rec+0x46 (0x004c3185-8b); ownerFort/sourceFort/attachedFort ->
// entityId28 low WORD else 0xffff (0x004c318e-1cc); BYTE target.type -> rec+0x4d
// (0x004c31d0); target switch (0x004c31d9-0x004c3221; jump table 0x004c34fc read
// via Ghidra read_memory this session: [0]=[3]=0x004c321e (OR EAX,-1), [1]=
// 0x004c31eb obj+0x14c, [2]=0x004c31fd obj+0x28, [4]=0x004c320c obj+0x1c8; CMP 4
// / JA 0x004c321e handles >4; MOVSX? no - type read as full DWORD EAX) -> WORD
// rec+0x4f; BYTE source.type -> rec+0x4e (0x004c3225-2b); same switch on the
// 0x004c3510 table (verified same shape) over source obj [EBX+0x134] -> WORD
// rec+0x51; 3 dwords target.pos -> rec+0x53 and source.pos -> rec+0x5f
// (0x004c3276-2ad). arch [EBX+0x144]: NULL -> 0xffff, ELSE the 16-bit quirk
// (0x004c32ba-0x004c32d2): SUB AX,CX with CX = 0xcc70 (LOW HALVES ONLY of arch
// and table base 0x005acc70), MOVSX ECX,AX, then UNSIGNED magic divide by 0x9c
// (EAX=0xa41a41a5; MUL ECX; SUB ECX,EDX; SHR ECX,1; ADD ECX,EDX; SHR ECX,7 -
// checked on this session's inputs: 156 -> 1). A negative 16-bit diff therefore
// divides as a huge unsigned value: faithful, reproduced exactly -> WORD rec+0x6b.
// Then the fixed copies in asm order: 0x148,0x14c,0x150 -> rec 0x6d,0x71,0x75;
// 0x154..0x15f (vel) -> 0x79; 0x160..0x16b (prevPos) -> 0x85; 0x16c..0x177 (pos)
// -> 0x91; 0x178 (prevVelY) -> 0x9d; 0x17c (gravity) -> 0xa1; 0x188,0x18c,0x190,
// 0x194,0x198,0x19c,0x1a0,0x1a4,0x1a8,0x1ac,0x1b0 -> rec 0xa5,0xa9,0xad,0xb1,
// 0xb5,0xb9,0xbd,0xc1,0xc5,0xc9,0xcd (0x180/0x184 i180/i184 are NOT read);
// [0x1b4],[0x1b8] (unk_1b4) -> 0xd1,0xd5; 0x1bc (damage) -> 0xd9; BYTE [0x1c0]
// (pendingDestroy low byte ONLY) -> rec+0xdd (MOV AL 0x004c3412-18); [0x1c4]
// (unk_1c4) -> 0xde; 0x1cc (cruiseStage) -> 0xe2; 0x1d0 (cruiseTimer) -> 0xe6;
// 0x1d4..0x1df (terrCheckPos) -> 0xea; 0x1e0,0x1e4,0x1e8 -> 0xf6,0xfa,0xfe;
// 0x1ec..0x1f7 (fortCheckPos) -> 0x102; 0x1f8,0x1fc,0x200,0x204,0x208,0x20c,
// 0x210 -> 0x10e,0x112,0x116,0x11a,0x11e,0x122,0x126. Record exactly consumed:
// 0x126+4 = 0x12a = the caller's element size. POP EDI/ESI sit between stores
// (0x004c3490/91) - no semantic effect.
// Sig "53558b6c24" = PUSH EBX; PUSH EBP; MOV EBP,[ESP+0xc] (0x004c3160-64);
// reply sig "53558b6c240c" trimmed to 5 per the check_hooks rule.
// ============================================================================
void __attribute__((thiscall)) CProjectileOrEffect_SerializeToSaveRecord(
        CProjectileOrEffect *self, uint8_t *rec) {
    const uint8_t *proj = (const uint8_t *)self;      // MOV EBX,ECX 0x004c3166

    *(uint16_t *)(rec + 0x00) = (uint16_t)self->saveId1c8;  // 0x004c316a/7f
    memcpy(rec + 0x02, self->anim, 0x44);             // REP MOVSD x0x11 0x004c3171-83
    rec[0x46] = (uint8_t)self->ownerId;               // 0x004c3185-8b
    // 3 fortress ids (0x004c318e-1cc): TEST p / JZ -> OR -1, else [p+0x28] low WORD
    *(uint16_t *)(rec + 0x47) = VmIdOrFFFF(self->ownerFort, 0x28);
    *(uint16_t *)(rec + 0x49) = VmIdOrFFFF(self->sourceFort, 0x28);
    *(uint16_t *)(rec + 0x4b) = VmIdOrFFFF(self->attachedFort, 0x28);

    const CAttackTarget *t1 = &self->target;          // +0x11c 0x004c31d0
    rec[0x4d] = (uint8_t)t1->type;                    // MOV DL,BYTE 0x004c31d0
    uint16_t v1 = 0xffff;                             // default OR EAX,0xffffffff
    if (t1->obj != NULL) {                            // JZ -> 0x004c321e
        if (t1->type == 1)                            //   caseD_1: +0x14c
            v1 = (uint16_t)*(const uint32_t *)((const uint8_t *)t1->obj + 0x14c);
        else if (t1->type == 2)                       //   caseD_2: +0x28
            v1 = (uint16_t)*(const uint32_t *)((const uint8_t *)t1->obj + 0x28);
        else if (t1->type == 4)                       //   caseD_4: +0x1c8
            v1 = (uint16_t)*(const uint32_t *)((const uint8_t *)t1->obj + 0x1c8);
    }                                                 // types 0/3/>4: default 0xffff
    *(uint16_t *)(rec + 0x4f) = v1;                   // 0x004c3221

    const CAttackTarget *t2 = &self->source;          // +0x130 0x004c3225
    rec[0x4e] = (uint8_t)t2->type;                    // 0x004c3225-2b
    uint16_t v2 = 0xffff;
    if (t2->obj != NULL) {                            // JZ -> 0x004c3273
        if (t2->type == 1)
            v2 = (uint16_t)*(const uint32_t *)((const uint8_t *)t2->obj + 0x14c);
        else if (t2->type == 2)
            v2 = (uint16_t)*(const uint32_t *)((const uint8_t *)t2->obj + 0x28);
        else if (t2->type == 4)
            v2 = (uint16_t)*(const uint32_t *)((const uint8_t *)t2->obj + 0x1c8);
    }
    *(uint16_t *)(rec + 0x51) = v2;                   // 0x004c327c

    memcpy(rec + 0x53, &t1->pos, 0x0c);               // target.pos +0x124 0x276-293
    memcpy(rec + 0x5f, &t2->pos, 0x0c);               // source.pos +0x138 0x296-2ad

    const ProjArchetype *arch = self->arch;           // 0x004c32b0
    if (arch != NULL) {                               // 16-bit quirk 0x004c32ba-d5:
        int16_t diff16 = (int16_t)((uint16_t)(uintptr_t)arch
                                  - (uint16_t)(uintptr_t)PROJ_ARCHETYPES);  // SUB AX,CX
        *(uint16_t *)(rec + 0x6b)                    // MOVSX then UNSIGNED /0x9c
            = (uint16_t)((uint32_t)(int32_t)diff16 / 0x9cu);
    } else {
        *(uint16_t *)(rec + 0x6b) = 0xffff;           // OR ECX,-1 0x004c32d7
    }

    *(uint32_t *)(rec + 0x6d) = self->collisionFlags;          // 0x148 0x004c32de
    *(uint32_t *)(rec + 0x71) = *(const uint32_t *)(proj + 0x14c);  // unk_14c 0x32e7
    *(uint32_t *)(rec + 0x75) = *(const uint32_t *)(proj + 0x150);  // unk_14c 0x32f0
    memcpy(rec + 0x79, &self->vel, 0x0c);             // 0x154 0x004c32f6-315
    memcpy(rec + 0x85, &self->prevPos, 0x0c);         // 0x160 0x004c3318-335
    memcpy(rec + 0x91, &self->pos, 0x0c);             // 0x16c 0x004c3338-34f
    *(uint32_t *)(rec + 0x9d) = *(const uint32_t *)(proj + 0x178);  // prevVelY 0x3352
    *(uint32_t *)(rec + 0xa1) = *(const uint32_t *)(proj + 0x17c);  // gravity 0x335e
    *(uint32_t *)(rec + 0xa5) = *(const uint32_t *)(proj + 0x188);  // animStep 0x336a
    *(uint32_t *)(rec + 0xa9) = *(const uint32_t *)(proj + 0x18c);  // animMin 0x3376
    *(uint32_t *)(rec + 0xad) = *(const uint32_t *)(proj + 0x190);  // animMax 0x3382
    *(uint32_t *)(rec + 0xb1) = *(const uint32_t *)(proj + 0x194);  // animEnd 0x338e
    *(uint32_t *)(rec + 0xb5) = *(const uint32_t *)(proj + 0x198);  // animLoops 0x339a
    *(uint32_t *)(rec + 0xb9) = *(const uint32_t *)(proj + 0x19c);  // age 0x33a6
    *(uint32_t *)(rec + 0xbd) = *(const uint32_t *)(proj + 0x1a0);  // maxAge 0x33b2
    *(uint32_t *)(rec + 0xc1) = *(const uint32_t *)(proj + 0x1a4);  // expireAge 0x33be
    *(uint32_t *)(rec + 0xc5) = *(const uint32_t *)(proj + 0x1a8);  // matrixInit 0x33ca
    *(uint32_t *)(rec + 0xc9) = *(const uint32_t *)(proj + 0x1ac);  // accX 0x33d6
    *(uint32_t *)(rec + 0xcd) = *(const uint32_t *)(proj + 0x1b0);  // accZ 0x33e2
    *(uint32_t *)(rec + 0xd1) = *(const uint32_t *)(proj + 0x1b4);  // unk_1b4 0x33ee
    *(uint32_t *)(rec + 0xd5) = *(const uint32_t *)(proj + 0x1b8);  // unk_1b4 0x33fa
    *(uint32_t *)(rec + 0xd9) = *(const uint32_t *)(proj + 0x1bc);  // damage 0x3406
    rec[0xdd] = (uint8_t)self->pendingDestroy;        // BYTE ONLY 0x004c3412-18
    *(uint32_t *)(rec + 0xde) = *(const uint32_t *)(proj + 0x1c4);  // unk_1c4 0x341e
    *(uint32_t *)(rec + 0xe2) = *(const uint32_t *)(proj + 0x1cc);  // cruiseStage 0x342a
    *(uint32_t *)(rec + 0xe6) = *(const uint32_t *)(proj + 0x1d0);  // cruiseTimer 0x3436
    memcpy(rec + 0xea, &self->terrCheckPos, 0x0c);    // 0x1d4 0x004c343c-45b
    *(uint32_t *)(rec + 0xf6)  = *(const uint32_t *)(proj + 0x1e0);  // 0x345e
    *(uint32_t *)(rec + 0xfa)  = *(const uint32_t *)(proj + 0x1e4);  // 0x346a
    *(uint32_t *)(rec + 0xfe)  = *(const uint32_t *)(proj + 0x1e8);  // 0x347c
    memcpy(rec + 0x102, &self->fortCheckPos, 0x0c);   // 0x1ec 0x004c3470-49d
    *(uint32_t *)(rec + 0x10e) = *(const uint32_t *)(proj + 0x1f8);  // 0x34a0
    *(uint32_t *)(rec + 0x112) = *(const uint32_t *)(proj + 0x1fc);  // 0x34ac
    *(uint32_t *)(rec + 0x116) = *(const uint32_t *)(proj + 0x200);  // 0x34b8
    *(uint32_t *)(rec + 0x11a) = *(const uint32_t *)(proj + 0x204);  // spawnTick 0x34c4
    *(uint32_t *)(rec + 0x11e) = *(const uint32_t *)(proj + 0x208);  // mineCheckMs 0x34d0
    *(uint32_t *)(rec + 0x122) = *(const uint32_t *)(proj + 0x20c);  // 0x34dc
    *(uint32_t *)(rec + 0x126) = *(const uint32_t *)(proj + 0x210);  // 0x34e8
}
RE_REPLACE_SIG(0x004c3160, CProjectileOrEffect_SerializeToSaveRecord,
               "asource/savegame.cpp", "53558b6c24");

// ============================================================================
// 0x004c3530  CProjectileOrEffect_DeserializeFromSaveRecord  (I43 chunk 8, session 187)
// __thiscall(CProjectileOrEffect *self in ECX -> EBX 0x004c3536, const uint8_t *rec
// [ESP+0xc] -> EBP 0x004c3532), RET 0x4 (c20400 at 0x004c3a13; Ghidra size 1234).
// Sole caller 0x00466579 inside CProjectileOrEffect_ActivateAndInitModel 0x00466540
// (M066, already REBUILT in src - it calls this by address, so the hook matters).
// Body read COMPLETE this session (fnctx asm dump 0x004c3530-0x004c3a13); NO NULL
// test on self or rec (faithful). Twin of the 0x004c3160 packer, exact inverse.
// WORD rec+0 MOVSX -> DWORD [EBX+0x1c8] (0x004c353a-44: writes THROUGH the 2-byte
// pad 0x1ca/b with the sign), then UNCONDITIONAL fixup-table insert
// g_pSaveFixupTable->pLookupTable1[id] = self ([ECX+0x2c], MOV [EDX+EAX*4] 0x004c3553-5b,
// same shape as the 0x004c28ce component twin). 17 anim floats rec+0x02 -> +0xa4
// REP MOVSD ECX=0x11 (0x004c355e). BYTE rec+0x46 -> ownerId +0x10c (0x3560-69).
// Three fortress id WORDs rec+0x47/49/4b -> ownerFort/sourceFort/attachedFort
// (+0x110/114/118) via the INLINE resolve-or-queue (table +0x28 = pLookupTable0,
// queue +0x00 = pQueue0, CDynArray_InsertAt 0x00409c40 index -1: 0x004c356f-0x3663)
// - same helper shape as chunk 6. Then MOV EDI,[EDI] reloads the FINAL attachedFort
// value (0x004c3668): non-NULL -> parentMatrix +0x50 = attachedFort + 0x2c, NULL ->
// +0x50 NOT written (0x004c366a-76).
// MOVSX BYTE rec+0x4d -> DWORD target.type +0x11c (0x004c3676-7c); WORD rec+0x4f in
// SI; CMP 4/JA + jump table 0x004c3a18 read via Ghidra read_memory THIS session:
// [0]=[3]=0x004c36fd (store 0 -> target.obj NULL), [1]=0x004c369e (INLINE resolve/
// queue, table +0x30 pLookupTable2, queue +0x10 pQueue2), [2]=0x004c36ee CALL 0x004c1ed0
// (fortress), [4]=0x004c3705 CALL 0x004c1fd0 (projectile); negative types unsigned->JA
// default. Same for BYTE rec+0x4e -> source.type +0x130 and WORD rec+0x51 -> source.obj
// +0x134 with table 0x004c3a2c: [0]=[3]=0x004c3758 NULL, [1]=0x004c373e CALL 0x004c20d0
// (component, the FREE fn, not inline), [2]=0x004c374b CALL 0x004c1ed0, [4]=0x004c3764
// CALL 0x004c1fd0, JA default (0x004c3712-76f). Reply's two switches match exactly.
// target.pos rec+0x53 and source.pos rec+0x5f, 3 dwords each (0x004c376f-79f).
// arch id WORD rec+0x6b: 16-bit CMP AX,-1 (0x004c37a2-a6) -> NULL, else MOVSX +
// LEA-chain (*5, SHL 3, SUB, *4 = *0x9c) base 0x005acc70 (0x004c37b0-bb) - the full
// 32-bit sign-extended multiply here, NOT the 16-bit low-half quirk of the packer.
// DWORD rec+0x6d -> collisionFlags +0x148 (0x004c37c8-cb). Then UNCONDITIONAL
// MOVSX BYTE [arch+1] (arch->modelId) SHL 5 + 0x005bb558 -> CALL 0x004599d0
// (thiscall ECX) and MOV EAX,[EAX] with NO arch NULL test (0x004c37d1-e3): an id of
// -1 leaves EAX=0 and the ORIGINAL dereferences address 0x1 -> reproduced faithfully
// (same pattern as projectile.cpp:150). i180 +0x180 = 0xf, model +0xa0 = *handle,
// i184 +0x184 = 0 (0x004c37e5-ef, store order kept).
// Remaining fixed DWORD stores in asm order (0x004c37ff-0x004c3a11): +0x14c<-0x71,
// +0x150<-0x75 (inside unk_14c[8], raw), vel<-0x79, prevPos<-0x85, pos<-0x91,
// prevVelY<-0x9d, gravity<-0xa1, animStep..accZ<-0xa5..0xcd, +0x1b4/+0x1b8 (raw
// unk_1b4)<-0xd1/0xd5, damage<-0xd9, MOVSX BYTE rec+0xdd -> DWORD pendingDestroy
// +0x1c0 (0x004c392e-35), raw +0x1c4<-0xde (unk_1c4), cruiseStage<-0xe2,
// cruiseTimer<-0xe6, terrCheckPos<-0xea, terrCheckMs/Next/Shift<-0xf6/0xfa/0xfe,
// fortCheckPos<-0x102, fortCheckMs/Next/Shift<-0x10e/0x112/0x116, spawnTick<-0x11a,
// mineCheckMs/Next/Shift<-0x11e/0x122/0x126. Record fully consumed: 0x126+4 = 0x12a
// = the packer's element size. POP EDI/ESI sit inside the terrCheckPos copies
// (0x004c396d/70) - no semantic effect.
// Sig "53558b6c24" = PUSH EBX; PUSH EBP; MOV EBP,[ESP+0xc] (0x004c3530-36; identical
// to the 0x004c3160 packer's first 5 bytes); reply sig "53558b6c240c" trimmed to 5.
// ============================================================================
void __attribute__((thiscall)) CProjectileOrEffect_DeserializeFromSaveRecord(
        CProjectileOrEffect *self, const uint8_t *rec) {
    uint8_t *proj = (uint8_t *)self;                    // MOV EBX,ECX 0x004c3536
    auto insert_fn = RE_FUNC(CDynArray_InsertAtFn, 0x00409c40);
    CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;

    int32_t nId = *(const int16_t *)(rec + 0x00);       // MOVSX 0x004c353a
    *(int32_t *)(proj + 0x1c8) = nId;                   // DWORD store incl. pad 0x353e
    fixups->pLookupTable1[nId] = self;                  // 0x004c3553-5b, no guard

    memcpy(self->anim, rec + 0x02, 0x44);               // REP MOVSD x0x11 0x004c355e
    self->ownerId = (int8_t)rec[0x46];                  // BYTE 0x004c3560-69

    // 0x004c356f-0x004c3663: three inline resolve-or-queue blocks (table +0x28,
    // queue +0x00), then the FINAL attachedFort value feeds +0x50 (0x004c3668-76).
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0x47),
                             (void **)&self->ownerFort,
                             fixups->pLookupTable0, fixups->pQueue0, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0x49),
                             (void **)&self->sourceFort,
                             fixups->pLookupTable0, fixups->pQueue0, insert_fn);
    SaveFixup_ResolveOrQueue((int16_t)*(const uint16_t *)(rec + 0x4b),
                             (void **)&self->attachedFort,
                             fixups->pLookupTable0, fixups->pQueue0, insert_fn);
    if (self->attachedFort != NULL)                     // MOV EDI,[EDI]; TEST 0x004c366a
        self->parentMatrix = (float *)((uint8_t *)self->attachedFort + 0x2c);
                                                        // ADD EDI,0x2c 0x004c3670-73

    CAttackTarget *t1 = &self->target;                  // +0x11c 0x004c3676
    t1->type = (int32_t)(int8_t)rec[0x4d];              // MOVSX -> DWORD 0x004c367c
    int16_t nId1 = *(const int16_t *)(rec + 0x4f);      // MOV SI 0x004c3682
    switch (t1->type) {                                 // CMP 4/JA + table 0x004c3a18
    case 0:
    case 3:                                             // entries [0]=[3]=0x004c36fd
        t1->obj = NULL;                                 // 0x004c36fd
        break;
    case 1:                                             // 0x004c369e component, INLINE
        SaveFixup_ResolveOrQueue(nId1, (void **)&t1->obj,
                                 fixups->pLookupTable2, fixups->pQueue2, insert_fn);
        break;
    case 2:                                             // CALL 0x004c1ed0 0x004c36f6
        CSavePointerFixupTable_ResolveOrQueueFortressPtr(nId1, (void **)&t1->obj);
        break;
    case 4:                                             // CALL 0x004c1fd0 0x004c370d
        CSavePointerFixupTable_ResolveOrQueueProjectilePtr(nId1, (void **)&t1->obj);
        break;
    default:                                            // JA 0x004c3712: obj untouched
        break;
    }

    CAttackTarget *t2 = &self->source;                  // +0x130 0x004c3712
    t2->type = (int32_t)(int8_t)rec[0x4e];              // MOVSX -> DWORD 0x004c3716
    int16_t nId2 = *(const int16_t *)(rec + 0x51);      // MOV CX 0x004c3722
    switch (t2->type) {                                 // CMP 4/JA + table 0x004c3a2c
    case 0:
    case 3:                                             // entries [0]=[3]=0x004c3758
        t2->obj = NULL;                                 // 0x004c3758
        break;
    case 1:                                             // CALL 0x004c20d0 0x004c3744
        CSavePointerFixupTable_ResolveOrQueueComponentPtr(nId2, (void **)&t2->obj);
        break;
    case 2:                                             // CALL 0x004c1ed0 0x004c3751
        CSavePointerFixupTable_ResolveOrQueueFortressPtr(nId2, (void **)&t2->obj);
        break;
    case 4:                                             // CALL 0x004c1fd0 0x004c376a
        CSavePointerFixupTable_ResolveOrQueueProjectilePtr(nId2, (void **)&t2->obj);
        break;
    default:                                            // JA 0x004c376f: obj untouched
        break;
    }

    memcpy(&t1->pos, rec + 0x53, 0x0c);                 // target.pos 0x004c376f-78b
    memcpy(&t2->pos, rec + 0x5f, 0x0c);                 // source.pos 0x004c378e-79f

    int16_t nArchId = *(const int16_t *)(rec + 0x6b);   // MOV AX 0x004c37a2
    ProjArchetype *arch;                                // CMP AX,-1 0x004c37a6
    if (nArchId == -1)
        arch = NULL;                                    // XOR EAX,EAX 0x004c37ac
    else
        arch = (ProjArchetype *)((uint8_t *)PROJ_ARCHETYPES
                                 + (int32_t)nArchId * 0x9c);   // LEA chain 0x37b0-bb
    self->arch = arch;                                  // 0x004c37c2
    self->collisionFlags = *(const uint32_t *)(rec + 0x6d);   // 0x004c37c8-cb

    // 0x004c37d1-e3: NO arch NULL test - the original MOVSX-reads [arch+1] even when
    // id==-1 left arch = 0 (deref of address 0x1 -> the original crashes); faithful.
    ProjModelData *model = (ProjModelData *)*CEditorModelDescriptor_GetOrLoadModelPtr(
        PROJ_MODEL_DESCS + (int8_t)arch->modelId * 0x20);  // SHL 5 + 0x005bb558, CALL
    self->i180 = 0xf;                                   // 0x004c37e5
    self->model = model;                                // 0x004c37ef
    self->i184 = 0;                                     // 0x004c37f5

    *(uint32_t *)(proj + 0x14c) = *(const uint32_t *)(rec + 0x71);  // 0x004c37ff
    *(uint32_t *)(proj + 0x150) = *(const uint32_t *)(rec + 0x75);  // 0x004c380b
    memcpy(&self->vel, rec + 0x79, 0x0c);               // +0x154 0x004c3814-31
    memcpy(&self->prevPos, rec + 0x85, 0x0c);           // +0x160 0x004c3834-51
    memcpy(&self->pos, rec + 0x91, 0x0c);               // +0x16c 0x004c3854-6b
    // ALL float slots below move as DWORDs through integer registers exactly like
    // the asm (MOV ECX,[EBP+x]; MOV [EBX+y],ECX). A C `float` load/store goes
    // through x87 and QUIETS a signalling NaN (bit 22 gets set) - the self-test
    // caught that at +0x194 on case 25 (0xff9d... -> 0xffdd...), so keep every one
    // of these bit-exact with uint32_t (same choice as the 0x004c3160 packer).
    *(uint32_t *)(proj + 0x178) = *(const uint32_t *)(rec + 0x9d);  // prevVelY 0x386e
    *(uint32_t *)(proj + 0x17c) = *(const uint32_t *)(rec + 0xa1);  // gravity 0x004c387a
    *(uint32_t *)(proj + 0x188) = *(const uint32_t *)(rec + 0xa5);  // animStep 0x3886
    *(uint32_t *)(proj + 0x18c) = *(const uint32_t *)(rec + 0xa9);  // animMin 0x004c3892
    *(uint32_t *)(proj + 0x190) = *(const uint32_t *)(rec + 0xad);  // animMax 0x004c389e
    *(uint32_t *)(proj + 0x194) = *(const uint32_t *)(rec + 0xb1);  // animEnd 0x004c38aa
    self->animLoops  = *(const int32_t *)(rec + 0xb5);  // 0x004c38b6
    self->age        = *(const int32_t *)(rec + 0xb9);  // 0x004c38c2
    self->maxAge     = *(const int32_t *)(rec + 0xbd);  // 0x004c38ce
    *(uint32_t *)(proj + 0x1a4) = *(const uint32_t *)(rec + 0xc1);  // expireAge 0x38da
    self->matrixInit = *(const int32_t *)(rec + 0xc5);  // 0x004c38e6
    *(uint32_t *)(proj + 0x1ac) = *(const uint32_t *)(rec + 0xc9);  // accX 0x004c38f2
    *(uint32_t *)(proj + 0x1b0) = *(const uint32_t *)(rec + 0xcd);  // accZ 0x004c38fe
    *(uint32_t *)(proj + 0x1b4) = *(const uint32_t *)(rec + 0xd1);  // 0x004c390a
    *(uint32_t *)(proj + 0x1b8) = *(const uint32_t *)(rec + 0xd5);  // 0x004c3916
    *(uint32_t *)(proj + 0x1bc) = *(const uint32_t *)(rec + 0xd9);  // damage 0x004c3922
    self->pendingDestroy = (int32_t)(int8_t)rec[0xdd];  // MOVSX BYTE 0x004c392e-35
    *(uint32_t *)(proj + 0x1c4) = *(const uint32_t *)(rec + 0xde);  // 0x004c393b
    self->cruiseStage = *(const int32_t *)(rec + 0xe2); // 0x004c3947
    *(uint32_t *)(proj + 0x1d0) = *(const uint32_t *)(rec + 0xe6);  // cruiseTimer 0x3953
    memcpy(&self->terrCheckPos, rec + 0xea, 0x0c);      // 0x004c395f-7a (POP EDI/ESI)
    self->terrCheckMs    = *(const uint32_t *)(rec + 0xf6);   // 0x004c397d
    self->terrCheckNext  = *(const int32_t  *)(rec + 0xfa);   // 0x004c3989
    self->terrCheckShift = *(const int32_t  *)(rec + 0xfe);   // 0x004c3995
    memcpy(&self->fortCheckPos, rec + 0x102, 0x0c);     // 0x004c399b-9ba
    self->fortCheckMs    = *(const uint32_t *)(rec + 0x10e);  // 0x004c39bd
    self->fortCheckNext  = *(const int32_t  *)(rec + 0x112);  // 0x004c39c9
    self->fortCheckShift = *(const int32_t  *)(rec + 0x116);  // 0x004c39d5
    self->spawnTick      = *(const int32_t  *)(rec + 0x11a);  // 0x004c39e1
    self->mineCheckMs    = *(const uint32_t *)(rec + 0x11e);  // 0x004c39ed
    self->mineCheckNext  = *(const int32_t  *)(rec + 0x122);  // 0x004c39f9
    self->mineCheckShift = *(const int32_t  *)(rec + 0x126);  // 0x004c3a05-0b
}
RE_REPLACE_SIG(0x004c3530, CProjectileOrEffect_DeserializeFromSaveRecord,
               "asource/savegame.cpp", "53558b6c24");

// defined below in this chunk (CALL site 0x004c3ac3 is inside the writer)
void __attribute__((thiscall)) CWorldObject_SerializeToSaveRecord(
        CEditorPlacedObject *self, uint8_t *rec);

// ============================================================================
// 0x004c3a40  CSaveGameManager_WriteWorldObjectsChunk  (I43 chunk 8, session 187)
// __thiscall(CSaveGameManager *self in ECX -> ESI 0x004c3a44, void *pFile
// [ESP+4]), RET 0x4 (c20400 0x004c3b19; size 220). Sole caller 0x004be2a1 inside
// Savegame_Save 0x004be140 (our own code: savegame.cpp:216 calls this address, so
// the hook takes over that call too). Body read COMPLETE this session (fnctx asm
// dump 0x004c3a40-0x004c3b19). ok byte at [ESP+7] init 1 (0x004c3a46).
// GUARD: if (self->worldObjCount0x50 == 0) -> JZ 0x004c3b11: NO alloc, no loop,
// return 1 (0x004c3a4b-50). buf = Mem_Alloc(0x00523420)(0x72) (0x004c3a59-60),
// NULL accepted (the Write would then read address 0 in the original - no test).
// ESI is RELOADED with pFile at 0x004c3a65 ([ESP+0x30]) after the alloc: self is
// dead from there; count re-read from [self+0x50] at 0x004c3a62 into hdr.count
// (0x004c3a6c). Stack header {0x3f851eb8, 8, count, 0x72} (0x004c3a7d/85/8d) sent
// via vtable +0x2c Write(pFile,&hdr,0x10,1) (0x004c3a70-95) + NotifyWriteCallbacks
// 0x004de2c0 (0x004c3a9a-9e); written == 0 -> ok = 0 (0x004c3aa3-a7).
// Layer walk: GetFirst 0x004578f0 ECX=6, EDX=&layerIdx ([ESP+0x14], NEVER
// initialised by the original - 0x004c3aac-b5); per object CALL 0x004c3b20
// (thiscall, RET 4: ECX=obj, PUSH buf) BEFORE the ok test (0x004c3ac0-c3), so the
// record is packed even when ok is already 0; the 0x72-byte Write + Notify only
// when ok != 0 (JZ 0x004c3af0 0x004c3ac8-ce), written == 0 -> ok = 0. GetNext
// 0x00457930 ECX=6, EDX=&layerIdx ([ESP+0x18] under the extra PUSH EBP = the SAME
// slot as GetFirst's), PUSH obj; NULL ends the loop (0x004c3b01-03). buf freed via
// Mem_Free 0x00523220 (0x004c3b05-06) on the loop-exit path only (the count==0
// path never allocated). Return MOV AL,[ESP+7] (0x004c3b11).
// Sig "83ec18568b" = SUB ESP,0x18; PUSH ESI; MOV ESI,ECX (0x004c3a40-46); reply
// sig "83ec18568bf1" trimmed to 5 bytes.
// ============================================================================
uint8_t __attribute__((thiscall)) CSaveGameManager_WriteWorldObjectsChunk(
        CSaveGameManager *self, void *pFile) {
    uint8_t ok = 1;                                     // MOV byte [ESP+7],1 0x004c3a46

    if (self->worldObjCount0x50 != 0) {                 // TEST/JZ 0x004c3a4b-50
        uint8_t *buf = (uint8_t *)Mem_Alloc(0x72);    // 0x004c3a59-60, NULL accepted
        SavegameChunkHeader hdr;                        // 0x004c3a6c/7d/85/8d
        hdr.version = SAVEGAME_VERSION;                 // 0x3f851eb8 = 1.04f
        hdr.id      = 8;
        hdr.count   = (int32_t)self->worldObjCount0x50; // 0x004c3a62-6c
        hdr.size    = 0x72;

        if (Stream_Write(pFile, &hdr, 0x10, 1) == 0)    // vtable+0x2c + Notify 0x3a95-9e
            ok = 0;                                     // 0x004c3aa3-a7

        int32_t nLayerIdx;           // [ESP+0x14]: NEVER initialised by the original
        for (CEditorPlacedObject *obj =               // GetFirst 0x004c3ab5
                 WorldEditor_GetFirstObjectInLayers(6, &nLayerIdx);
             obj != NULL;
             obj = WorldEditor_GetNextObjectInLayers(6, &nLayerIdx, obj)) {  // 0x3afa
            CWorldObject_SerializeToSaveRecord(obj, buf);   // CALL 0x004c3ac3, ok-agnostic
            if (ok != 0) {                                // TEST AL JZ 0x004c3ace
                if (Stream_Write(pFile, buf, 0x72, 1) == 0)  // 0x004c3ad0-e2
                    ok = 0;                               // 0x004c3ae7-eb
            }
        }
        Mem_Free(buf);                                  // 0x004c3b05-06
    }
    return ok;                                            // MOV AL,[ESP+7] 0x004c3b11
}
RE_REPLACE_SIG(0x004c3a40, CSaveGameManager_WriteWorldObjectsChunk,
               "asource/savegame.cpp", "83ec18568b");

// ============================================================================
// 0x004c3b20  CWorldObject_SerializeToSaveRecord  (I43 chunk 8, session 187)
// __thiscall(CEditorPlacedObject *self in ECX -> EAX 0x004c3b24, uint8_t *rec
// [ESP+4] -> EDX 0x004c3b20), RET 0x4 (c20400 0x004c3bdf; size 194). Sole caller
// 0x004c3ac3 in CSaveGameManager_WriteWorldObjectsChunk 0x004c3a40 (this chunk).
// Body read COMPLETE this session (fnctx asm dump 0x004c3b20-0x004c3bdf); NO NULL
// test on self or rec. Word for word the reply (audit OK), all offsets map onto
// component.h CEditorPlacedObject.
// WORD rec+0x00 <- LOW HALF of saveId164 (0x004c3b28-2f: MOV CX,[EAX+0x164] reads
// the WORD, even though the field is a DWORD). rec+0x02 <- [self+0x10] (unnamed
// pointer inside pad_004): NULL -> OR ECX,-1 -> 0xffff, else the LOW HALF of the
// DWORD at ptr+0x14 (= posWorldX14, the world-X FLOAT: the fraction bits get
// stored - faithful, 0x004c3b32-41). rec[4]/[5] <- flag0d4/flag0d5 (0x004c3b45-54).
// rec+6 <- field0d8, rec+0xa <- field0dc (DWORDs 0x004c3b57-66). rec+0xe <-
// clear0e4[0x11] REP MOVSD ECX=0x11 = 0x44 bytes (0x004c3b69-77). rec+0x52 <-
// linkedObject ? low half of linkedObject->saveId164 (MOV ECX,[ECX+0x164] then
// WORD store 0x004c3b83-8e) : 0xffff. rec+0x54/0x58/0x5c <- value168/f16c/f170
// (0x004c3b92-baa). rec[0x60] <- BYTE low of i174, rec[0x61] <- BYTE low of
// revealBitIdx178 (MOV CL 0x004c3bad-bbc). Last 0x10 bytes: EAX += 0x19c, EDX +=
// 0x62 (0x004c3bbc/c4, POP EDI/ESI between 0x3bc7/ca: no effect), 4 DWORDs <-
// dw19c[0..3] (0x004c3bc8-bdc). Record exactly 0x62+0x10 = 0x72 = the caller's
// element size; rec+0x66..0x71 (pad_1ac of the object? no: the gap 0x128..0x153
// of the object is NOT in this record) - the record has no other bytes.
// Sig "8b5424048b" = MOV EDX,[ESP+4]; MOV EAX,ECX (0x004c3b20-24); reply sig
// "8b5424048bc1" trimmed to 5 bytes.
// ============================================================================
void __attribute__((thiscall)) CWorldObject_SerializeToSaveRecord(
        CEditorPlacedObject *self, uint8_t *rec) {
    const uint8_t *obj = (const uint8_t *)self;         // MOV EAX,ECX 0x004c3b24

    *(uint16_t *)(rec + 0x00) = (uint16_t)self->saveId164;   // 0x004c3b28-2f
    const uint8_t *p10 = *(const uint8_t *const *)(obj + 0x10);  // unnamed ptr 0x3b32
    *(uint16_t *)(rec + 0x02) =
        p10 ? (uint16_t)*(const uint32_t *)(p10 + 0x14) : 0xffff;  // TEST/OR 0x3b35-41
    rec[0x04] = self->flag0d4;                          // 0x004c3b45-4b
    rec[0x05] = self->flag0d5;                          // 0x004c3b4e-54
    *(uint32_t *)(rec + 0x06) = (uint32_t)self->field0d8;      // 0x004c3b57-5d
    *(uint32_t *)(rec + 0x0a) = (uint32_t)self->field0dc;      // 0x004c3b60-66
    memcpy(rec + 0x0e, self->clear0e4, 0x44);            // REP MOVSD x0x11 0x3b69-77

    CEditorPlacedObject *link = self->linkedObject;     // 0x004c3b79
    *(uint16_t *)(rec + 0x52) =
        link ? (uint16_t)link->saveId164 : 0xffff;      // 0x004c3b7f-8e
    *(uint32_t *)(rec + 0x54) = self->value168;         // 0x004c3b92-98
    *(uint32_t *)(rec + 0x58) = *(const uint32_t *)&self->f16c;  // 0x004c3b9b-a1
    *(uint32_t *)(rec + 0x5c) = *(const uint32_t *)&self->f170;  // 0x004c3ba4-aa
    rec[0x60] = (uint8_t)self->i174;                    // MOV CL 0x004c3bad-b3
    rec[0x61] = (uint8_t)self->revealBitIdx178;         // MOV CL 0x004c3bb6-bc
    memcpy(rec + 0x62, self->dw19c, 0x10);              // ADD EAX/EDX + 4 MOVs 0x3bbc-c0
}
RE_REPLACE_SIG(0x004c3b20, CWorldObject_SerializeToSaveRecord,
               "asource/savegame.cpp", "8b5424048b");

// defined at the end of this chunk; CALL site 0x004c4c9d is in
// CSaveGameManager_LoadGameFromFile 0x004c4460
// (the original LoadGame path, not rebuilt - it will CALL this VA there)
void __attribute__((thiscall)) CWorldObject_DeserializeFromSaveRecord(
        CEditorPlacedObject *self, const uint8_t *rec);

// ============================================================================
// 0x004c3bf0  CWorldObject_DeserializeFromSaveRecord  (I43 chunk, session 213)
// __thiscall(CEditorPlacedObject *self in ECX -> EBP 0x004c3bfa, const uint8_t
// *rec [ESP+0x1c] -> ESI 0x004c3bf6), RET 0x4 (c20400 0x004c3e96; size 681).
// Sole caller 0x004c4c9d inside CSaveGameManager_LoadGameFromFile 0x004c4460
// (chunk 8's record writer
// 0x004c3a40 emits this 0x72-byte element). Body read COMPLETE this session
// (fnctx asm dump 0x004c3bf0-0x004c3e96); reply faithful (audit OK), except the
// two fixup blocks INLINE the CDynArray append exactly like the free fns
// 0x004c1ed0.. (callees are only Mem_Alloc 0x00523420, Strat_Realloc
// 0x005231c0, Strat_Memmove 0x00527ee0 - NO call to 0x00409c40), so the
// existing Fixup_ResolveOrQueue_Inline (session-183 helper, verified there
// against 0x004c1ed0's identical shape) reproduces them bit-for-bit:
// id==-1 -> *ppField=0 (0x004c3c19-1f / 0x004c3d54-5a); resolve through the
// table (0x004c3c33 [+0x38] / 0x004c3d6e [+0x34]); else entry = Mem_Alloc(8)
// with .w=id / +4=ppField BEFORE the queue load (entry leaks when the queue is
// NULL: MOV queue, TEST EBX,EBX, JZ epilogue 0x004c3c55-62 / 0x004c3d8c-9e),
// append at nCount with the 0x004c1f46-54 grow path (realloc-fail -> no insert,
// bZeroInit REP STOSD/STOSB tail) and the dead rem>0 memmove.
// Queue/table pairs (offsets verified at the call sites; pair names from
// savegame.h CSavePointerFixupTable):
//   first fixup: field obj+0x10 (EBX LEA 0x004c3c0c), id word rec+0x02
//     (DI 0x004c3c15), table +0x38, queue +0x20 (= pLookupTable4/pQueue4,
//     same pair the fortress deserialiser used for hud18/hud1c window refs);
//   second fixup: field obj+0x158 = linkedObject (LEA 0x004c3d44), id word
//     rec+0x52 (0x004c3d50), table +0x34, queue +0x18 (the world-object pair
//     of 0x004c21d0 CSavePointerFixupTable_ResolveOrQueueWorldObjectPtr).
// Own-id registration: id = MOVSX word rec+0 (0x004c3bfd), stored to
// obj+0x164 = saveId164 (0x004c3c00) AND into table +0x34 [id] = self
// (0x004c3c06-12, no bounds test). Plain stores after fixup 1 (ESI=rec+0xe
// at 0x004c3d15): obj[0xd4]=rec[4], obj[0xd5]=rec[5], obj+0xd8=dword rec+6,
// obj+0xdc=dword rec+0xa (0x004c3d12-40); memcpy obj+0xe4 <- rec+0x0e,
// REP MOVSD ECX=0x11 = 0x44 bytes (0x004c3d33-4a). After fixup 2 (ESI=rec
// reloaded 0x004c3e42, then ADD ESI,0x62 at 0x004c3e49): obj+0x168=dword
// rec+0x54, +0x16c=rec+0x58, +0x170=rec+0x5c (0x004c3e46-5e);
// obj+0x174/0x178 = MOVSX BYTE (int8 sign-extend, ADD EBP,0x19c +
// [EBP-0x28/-0x24] 0x004c3e64-76) of rec[0x60]/rec[0x61]; last 0x10 bytes
// obj+0x19c..1ac = 4 dwords from rec+0x62 (0x004c3e79-8e). Record exactly
// 0x72 (matches the writer's element size).
// Sig "83ec0c5355" = SUB ESP,0xc; PUSH EBX; PUSH EBP (0x004c3bf0-4), 5 bytes.
// NOT self-tested: needs the live fixup table + a real 0x72-byte record stream.
// ============================================================================
void __attribute__((thiscall)) CWorldObject_DeserializeFromSaveRecord(
        CEditorPlacedObject *self, const uint8_t *rec) {
    uint8_t *obj = (uint8_t *)self;                     // MOV EBP,ECX 0x004c3bfa
    CSavePointerFixupTable *fixups =
        g_SavePointerFixupTable_5bdef0;

    int32_t id = *(const int16_t *)(rec + 0x00);        // MOVSX 0x004c3bfd
    self->saveId164 = id;                               // 0x004c3c00
    fixups->pLookupTable3[id] = self;                   // table +0x34 0x004c3c0f-12

    // fixup 1: obj+0x10 <- UIWindow pair (id rec+0x02) 0x004c3c0c..0x004c3d0f
    Fixup_ResolveOrQueue_Inline((int16_t)*(const uint16_t *)(rec + 0x02),
                                (void **)(obj + 0x10),
                                fixups->pLookupTable4, fixups->pQueue4);

    self->flag0d4 = rec[0x04];                          // 0x004c3d12-18
    self->flag0d5 = rec[0x05];                          // 0x004c3d1e-21
    self->field0d8 = *(const int32_t *)(rec + 0x06);    // 0x004c3d27-2a
    self->field0dc = *(const int32_t *)(rec + 0x0a);    // 0x004c3d30-3e
    memcpy(self->clear0e4, rec + 0x0e, 0x44);           // REP MOVSD x0x11 0x3d39-4a

    // fixup 2: linkedObject (+0x158) <- world-object pair (id rec+0x52)
    // 0x004c3d44..0x004c3e3f
    Fixup_ResolveOrQueue_Inline((int16_t)*(const uint16_t *)(rec + 0x52),
                                (void **)&self->linkedObject,
                                fixups->pLookupTable3, fixups->pQueue3);

    self->value168 = *(const uint32_t *)(rec + 0x54);   // 0x004c3e46-4c
    *(uint32_t *)&self->f16c = *(const uint32_t *)(rec + 0x58);   // 0x004c3e52-55
    *(uint32_t *)&self->f170 = *(const uint32_t *)(rec + 0x5c);   // 0x004c3e5b-5e
    self->i174 = (int32_t)(int8_t)rec[0x60];            // MOVSX byte 0x004c3e6a-6e
    self->revealBitIdx178 = (int32_t)(int8_t)rec[0x61]; // MOVSX byte 0x004c3e72-76
    memcpy(self->dw19c, rec + 0x62, 0x10);              // 4 dwords 0x004c3e79-8e
}
RE_REPLACE_SIG(0x004c3bf0, CWorldObject_DeserializeFromSaveRecord,
               "asource/savegame.cpp", "83ec0c5355");

// ============================================================================
// 0x004c3ea0  CCameraController_SerializeToSaveRecord  (I43 chunk, session 213)
// __thiscall(CCameraController *self in ECX, uint8_t *rec [ESP+4] -> EAX
// 0x004c3ea0), RET 0x4 (c20400 0x004c406e; size 462). Body read COMPLETE this
// session (asm.py dump 0x004c3ea0-0x004c406e). Reply faithful (audit OK); the
// "double store" claim VERIFIED: the original loads [ECX+0x48] TWICE
// (0x004c3fb7/0x004c3fbd) and writes it to BOTH rec+0x71 and rec+0x75.
// rec[0] <- byte cam[0xd8] (0x004c3ea4-ec). rec[1]/rec[2] <- LOW BYTE of the
// DWORD at ptr+0x28 of the pointers at cam+0x00/cam+0x04, 0xff when NULL
// (TEST/JZ + OR EDX,-1 0x004c3eae-0x004c3ecf). Dwords cam+0x08/0x0c/0x10 ->
// rec+0x03/0x07/0x0b (0x004c3ed2-edd); bytes cam[0x14]/[0x18] -> rec[0xf]/
// [0x10] (0x004c3ee4-eed). Loop 2 (0x004c3ef0-0x004c3f0d; interleaved order:
// EDX=cam+0x1c, ESI=rec+0x19, per i store [ESI-8]<-[EDX+8] first):
// rec+0x11+i*4 <- cam+0x24+i*4 AND rec+0x19+i*4 <- cam+0x1c+i*4. Loop 4:
// rec+0x21+i*4 <- cam+0x50+i*4 (0x004c3f0f-25). cam+0x60 -> rec+0x31
// (0x004c3f27-2d); three 12-byte runs (3 dwords each) cam+0x64/0x70/0x7c ->
// rec+0x35/0x41/0x4d (0x004c3f30-0x004c3f72; MOV EDI,7 at 0x004c3f6a is the
// later halfword-loop counter, interleaved). Dwords cam+0x88/0x8c/0x90/0x94
// -> rec+0x59/0x5d/0x61/0x65 (0x004c3f75-96). Bytes: cam[0x40]->rec[0x69],
// cam[0x2c]->rec[0x6a], cam[0x38]->rec[0x6b], cam[0x30]->rec[0x6c]
// (0x004c3f99-0x004c3fae). Dword cam+0x44 -> rec+0x6d (0x004c3fb1-b4);
// dword cam+0x48 -> rec+0x71 AND rec+0x75 (double load, 0x004c3fb7-c0).
// Bytes cam[0x98]/[0x9c] -> rec[0x79]/[0x7a] (0x004c3fc3-d2); dword cam+0xa0
// -> rec+0x7b (0x004c3fd5-db). Loop 7 (0x004c3fde-0x004c3ff4): rec+0x7f+i*2
// <- WORD at cam+0xa4+i*4 (MOV BX,word [EDX]; stride 4 src / 2 dst - takes
// the LOW HALF of each dword, faithfully). Bytes cam[0xc0]/[0xc4]/[0x34]/
// [0xc8] -> rec[0x8d]/[0x8e]/[0x8f]/[0x90] (0x004c3ff6-0x004c401e); dword
// cam+0xcc -> rec+0x91 (0x004c4024-2a); bytes cam[0xd0]/[0xdc]/[0xe0]/[0xe4]/
// [0xe8] -> rec[0x95]/[0x96]/[0x97]/[0x98]/[0x99] (0x004c4030-0x004c4067).
// Record exactly 0x9a bytes. Byte arithmetic kept (component.h
// CCameraController canonical fields not re-read this session; offsets cite
// the asm directly).
// Sig "8b4424048a" = MOV EAX,[ESP+4]; MOV DL,[ECX+0xd8] first byte (0x004c3ea0-
// a4); reply sig "8b4424048a91d8000000" trimmed to 5 bytes (check_hooks rule).
// Self-tested (st_savegame.cpp 0x004c3ea0, synthetic cam + fake deref buffers);
// the twin deserialize 0x004c4080 hooked in the next chunk (session 214).
// ============================================================================
void __attribute__((thiscall)) CCameraController_SerializeToSaveRecord(
        CCameraController *self, uint8_t *rec) {
    const uint8_t *cam = (const uint8_t *)self;         // ECX base

    rec[0x00] = cam[0xd8];                              // 0x004c3ea4-ec
    const uint8_t *p = *(const uint8_t *const *)(cam + 0x00);   // 0x004c3eae
    rec[0x01] = p ? (uint8_t)*(const uint32_t *)(p + 0x28) : 0xff;  // 0x3eb0-ebd
    p = *(const uint8_t *const *)(cam + 0x04);          // 0x004c3ec0
    rec[0x02] = p ? (uint8_t)*(const uint32_t *)(p + 0x28) : 0xff;  // 0x3ec3-ecf

    *(uint32_t *)(rec + 0x03) = *(const uint32_t *)(cam + 0x08);  // 0x004c3ed2-d5
    *(uint32_t *)(rec + 0x07) = *(const uint32_t *)(cam + 0x0c);  // 0x004c3ed8-db
    *(uint32_t *)(rec + 0x0b) = *(const uint32_t *)(cam + 0x10);  // 0x004c3ede-e1
    rec[0x0f] = cam[0x14];                              // 0x004c3ee4-e7
    rec[0x10] = cam[0x18];                              // 0x004c3eea-ed

    for (int32_t i = 0; i < 2; ++i) {                   // loop 0x004c3efb-0f
        *(uint32_t *)(rec + 0x11 + i * 4) = *(const uint32_t *)(cam + 0x24 + i * 4);
        *(uint32_t *)(rec + 0x19 + i * 4) = *(const uint32_t *)(cam + 0x1c + i * 4);
    }
    for (int32_t i = 0; i < 4; ++i) {                   // loop 0x004c3f1a-25
        *(uint32_t *)(rec + 0x21 + i * 4) = *(const uint32_t *)(cam + 0x50 + i * 4);
    }

    *(uint32_t *)(rec + 0x31) = *(const uint32_t *)(cam + 0x60);  // 0x004c3f27-2d
    memcpy(rec + 0x35, cam + 0x64, 0x0c);               // 3 dwords 0x004c3f33-41
    memcpy(rec + 0x41, cam + 0x70, 0x0c);               // 3 dwords 0x004c3f4a-57
    memcpy(rec + 0x4d, cam + 0x7c, 0x0c);               // 3 dwords 0x004c3f60-72
    *(uint32_t *)(rec + 0x59) = *(const uint32_t *)(cam + 0x88);  // 0x004c3f75-7b
    *(uint32_t *)(rec + 0x5d) = *(const uint32_t *)(cam + 0x8c);  // 0x004c3f7e-84
    *(uint32_t *)(rec + 0x61) = *(const uint32_t *)(cam + 0x90);  // 0x004c3f87-8d
    *(uint32_t *)(rec + 0x65) = *(const uint32_t *)(cam + 0x94);  // 0x004c3f90-96
    rec[0x69] = cam[0x40];                              // 0x004c3f99-9c
    rec[0x6a] = cam[0x2c];                              // 0x004c3f9f-a2
    rec[0x6b] = cam[0x38];                              // 0x004c3fa5-a8
    rec[0x6c] = cam[0x30];                              // 0x004c3fab-ae
    *(uint32_t *)(rec + 0x6d) = *(const uint32_t *)(cam + 0x44);  // 0x004c3fb1-b4
    *(uint32_t *)(rec + 0x71) = *(const uint32_t *)(cam + 0x48);  // 0x004c3fb7-ba
    *(uint32_t *)(rec + 0x75) = *(const uint32_t *)(cam + 0x48);  // DOUBLE store
                                                      // (2nd load 0x004c3fbd-c0)
    rec[0x79] = cam[0x98];                              // 0x004c3fc3-c9
    rec[0x7a] = cam[0x9c];                              // 0x004c3fcc-d2
    *(uint32_t *)(rec + 0x7b) = *(const uint32_t *)(cam + 0xa0);  // 0x004c3fd5-db

    for (int32_t i = 0; i < 7; ++i) {                   // loop 0x004c3fe7-f4:
        *(uint16_t *)(rec + 0x7f + i * 2) =             // word src stride 4 ->
            *(const uint16_t *)(cam + 0xa4 + i * 4);    // word dst stride 2
    }

    rec[0x8d] = cam[0xc0];                              // 0x004c3ff6-ffd
    rec[0x8e] = cam[0xc4];                              // 0x004c4003-09
    rec[0x8f] = cam[0x34];                              // 0x004c400f-12
    rec[0x90] = cam[0xc8];                              // 0x004c4018-1e
    *(uint32_t *)(rec + 0x91) = *(const uint32_t *)(cam + 0xcc);  // 0x004c4024-2a
    rec[0x95] = cam[0xd0];                              // 0x004c4030-36
    rec[0x96] = cam[0xdc];                              // 0x004c403c-42
    rec[0x97] = cam[0xe0];                              // 0x004c4048-4e
    rec[0x98] = cam[0xe4];                              // 0x004c4054-5a
    rec[0x99] = cam[0xe8];                              // 0x004c4060-67
}
RE_REPLACE_SIG(0x004c3ea0, CCameraController_SerializeToSaveRecord,
               "asource/savegame.cpp", "8b4424048a");

// ============================================================================
// 0x004c4080  CCameraController_DeserializeFromSaveRecord  (I43 chunk, session 214)
// __thiscall(CCameraController *self in ECX -> EBX 0x004c4089, const uint8_t *rec
// [ESP+0x18] -> EBP 0x004c4085), RET 0x4 (c20400 0x004c4456; size 985). Body
// read COMPLETE this session (fnctx 0x004c4080 dump, strat_all.asm). Caller:
// 0x004c5254 in CSaveGameManager_LoadGameFromFile 0x004c4460 (the savegame load
// orchestrator). Reply faithful
// (audit STEP-2 "none"). Head byte rec[0] -> cam+0xd8 sign-extended
// (MOVSX/MOV 0x004c408d-91). TWO fortress-pair fixup blocks (table +0x28 read
// at 0x004c40b6/0x004c41b9, queue +0x00 at 0x004c40e1/0x004c41e3), ids
// MOVSX-BYTE (int8_t)rec[1]/rec[2] (0x004c4097/0x004c4197, CMP SI,-1): targets
// cam+0x00 (NULL store 0x004c40a2, entry ppField=EBX 0x004c40d1) and cam+0x04
// (LEA EDI,[EBX+4] 0x004c41a0, entry store EDI 0x004c41d4). Both blocks INLINE
// the CDynArray append in the session-183 shape (entry Mem_Alloc 0x00523420
// BEFORE TEST queue -> leak on NULL queue JZ 0x004c4197/0x004c429b; grow via
// 0x005231c0, realloc-fail JZ same label; bZeroInit REP STOSD/STOSB; dead
// rem>0 memmove 0x00527ee0; slot copy = the 4-byte ENTRY POINTER, REP
// MOVSD/MOVSB 0x004c417b-94/0x004c427f-98; INC [nCount]) = exactly
// Fixup_ResolveOrQueue_Inline, reused (no new copy, canonical names).
// Dwords rec+0x03/0x07/0x0b -> cam+0x08/0x0c/0x10 (0x004c429b-aa); BYTES
// rec[0xf]/[0x10] sign-extended -> cam+0x14/0x18 (0x004c42b2-c0). Loop 2
// (0x004c42c6-d8: ADD EAX,4 sits BETWEEN the two loads, so iteration i takes
// [EAX-8] = rec+0x11+i*4 -> cam+0x24+i*4 then [EAX-4] = rec+0x19+i*4 ->
// cam+0x1c+i*4): exact inverse of the serialize twin's loop. Loop 4:
// rec+0x21+i*4 -> cam+0x50+i*4 (0x004c42e5-f0). rec+0x31 -> cam+0x60
// (0x004c42f2-f8); three 12-byte runs rec+0x35/0x41/0x4d -> cam+0x64/0x70/0x7c
// (3 dwords each, 0x004c42fe-0x004c4339). Dwords rec+0x59/0x5d/0x61/0x65 ->
// cam+0x88/0x8c/0x90/0x94 (0x004c433c-5a). Bytes rec[0x69]/[0x6a]/[0x6b]/
// [0x6c] -> cam+0x40/0x2c/0x38/0x30 (same swapped order as the serializer,
// 0x004c4360-79). rec+0x6d -> cam+0x44 (0x004c437c-7f); DOUBLE READ CONFIRMED:
// rec+0x71 loaded at 0x004c4382 -> cam+0x48 and AGAIN at 0x004c4388 ->
// cam+0x4c (NOT rec+0x75: the serializer writes cam+0x48 into BOTH rec+0x71
// and rec+0x75, and the loader ignores rec+0x75 entirely - reproduced as-is,
// reply table row cites 004c4382..004c438b, VERIFIED in asm this session).
// Bytes rec[0x79]/[0x7a] -> cam+0x98/0x9c (0x004c438e-a1); dword rec+0x7b ->
// cam+0xa0 (0x004c43a7-aa). Loop 7 (0x004c43b9-c5): MOVSX WORD rec+0x7f+i*2 ->
// dword cam+0xa4+i*4 (undoes the serialize's low-half take). Bytes rec[0x8d]-
// [0x90] -> cam+0xc0/0xc4/0x34/0xc8 (0x004c43c7-f4, 0x34 out of sequence as in
// the serializer); dword rec+0x91 -> cam+0xcc (0x004c43fa-0x004c4400); bytes
// rec[0x95]/[0x96]/[0x97]/[0x98]/[0x99] -> cam+0xd0/0xdc/0xe0/0xe4/0xe8
// (0x004c4406-41). cam+0xec = 0 unconditionally (0x004c4447). POP EDI/ESI sit
// INSIDE the tail store sequence (0x004c43d4/0x004c43e2) - register saves, no
// behavioural effect. Record exactly 0x9a bytes; max cam write +0xf0.
// Sig "83ec0c5355" = SUB ESP,0xc; PUSH EBX; PUSH EBP (bytes at 0x004c4080-84
// from the asm dump), 5 bytes per check_hooks rule.
// ============================================================================
void __attribute__((thiscall)) CCameraController_DeserializeFromSaveRecord(
        CCameraController *self, const uint8_t *rec) {
    uint8_t *cam = (uint8_t *)self;                       // 0x004c4089 MOV EBX,ECX

    *(int32_t *)(cam + 0xd8) = (int8_t)rec[0x00];         // 0x004c408d-91
    // Review 1126 CHECK 0x004c4080: the asm reads the fixup-table POINTER and its
    // pLookupTable0/pQueue0 fields only inside the id != -1 arm - CMP SI,-1 / JNZ
    // 0x004c40a0; the -1 arm is just MOV dword [EBX],0 (0x004c40a2) resp. MOV
    // dword [EDI],0 (0x004c41a5). Table pointer loads at 0x004c40ad/0x004c41b0
    // (one per block, re-read), lookup [ptr+0x28] at 0x004c40b6/0x004c41b9,
    // queue [ptr+0x00] at 0x004c40e1/0x004c41e3. The old code dereferenced
    // g_SavePointerFixupTable_5bdef0 for the call args before the -1 test: a NULL
    // table pointer faulted where the original faulted nowhere.
    int16_t id0 = (int16_t)(int8_t)rec[0x01];             // 0x004c4097 MOVSX SI,byte[EBP+1]
    if (id0 == -1) {
        *(void **)(cam + 0x00) = NULL;                    // 0x004c40a2 MOV [EBX],0
    } else {
        CSavePointerFixupTable *pFix = g_SavePointerFixupTable_5bdef0; // 0x004c40ad
        Fixup_ResolveOrQueue_Inline(id0, (void **)(cam + 0x00),
                                    pFix->pLookupTable0, pFix->pQueue0); // 0x004c40ad-0x004c4197
    }
    int16_t id1 = (int16_t)(int8_t)rec[0x02];             // 0x004c4197 MOVSX SI,byte[EBP+2]
    if (id1 == -1) {
        *(void **)(cam + 0x04) = NULL;                    // 0x004c41a0-41a5 (EDI = cam+4)
    } else {
        CSavePointerFixupTable *pFix = g_SavePointerFixupTable_5bdef0; // 0x004c41b0
        Fixup_ResolveOrQueue_Inline(id1, (void **)(cam + 0x04),
                                    pFix->pLookupTable0, pFix->pQueue0); // 0x004c41b0-0x004c429b
    }

    *(uint32_t *)(cam + 0x08) = *(const uint32_t *)(rec + 0x03);  // 0x004c429b-9e
    *(uint32_t *)(cam + 0x0c) = *(const uint32_t *)(rec + 0x07);  // 0x004c42a1-a4
    *(uint32_t *)(cam + 0x10) = *(const uint32_t *)(rec + 0x0b);  // 0x004c42a7-aa
    *(int32_t *)(cam + 0x14) = (int8_t)rec[0x0f];         // 0x004c42b2-b6
    *(int32_t *)(cam + 0x18) = (int8_t)rec[0x10];         // 0x004c42bc-c0

    for (int32_t i = 0; i < 2; ++i) {                     // loop 0x004c42c6-d8
        *(uint32_t *)(cam + 0x24 + i * 4) = *(const uint32_t *)(rec + 0x11 + i * 4);
        *(uint32_t *)(cam + 0x1c + i * 4) = *(const uint32_t *)(rec + 0x19 + i * 4);
    }
    for (int32_t i = 0; i < 4; ++i) {                     // loop 0x004c42e5-f0
        *(uint32_t *)(cam + 0x50 + i * 4) = *(const uint32_t *)(rec + 0x21 + i * 4);
    }

    *(uint32_t *)(cam + 0x60) = *(const uint32_t *)(rec + 0x31);  // 0x004c42f2-f8
    memcpy(cam + 0x64, rec + 0x35, 0x0c);                 // 0x004c42fe-0x004c430e
    memcpy(cam + 0x70, rec + 0x41, 0x0c);                 // 0x004c4314-25
    memcpy(cam + 0x7c, rec + 0x4d, 0x0c);                 // 0x004c432b-39
    *(uint32_t *)(cam + 0x88) = *(const uint32_t *)(rec + 0x59);  // 0x004c433c-3f
    *(uint32_t *)(cam + 0x8c) = *(const uint32_t *)(rec + 0x5d);  // 0x004c4345-48
    *(uint32_t *)(cam + 0x90) = *(const uint32_t *)(rec + 0x61);  // 0x004c434e-51
    *(uint32_t *)(cam + 0x94) = *(const uint32_t *)(rec + 0x65);  // 0x004c4357-5a
    *(int32_t *)(cam + 0x40) = (int8_t)rec[0x69];         // 0x004c4360-64
    *(int32_t *)(cam + 0x2c) = (int8_t)rec[0x6a];         // 0x004c4367-6b
    *(int32_t *)(cam + 0x38) = (int8_t)rec[0x6b];         // 0x004c436e-72
    *(int32_t *)(cam + 0x30) = (int8_t)rec[0x6c];         // 0x004c4375-79
    *(uint32_t *)(cam + 0x44) = *(const uint32_t *)(rec + 0x6d);  // 0x004c437c-7f
    *(uint32_t *)(cam + 0x48) = *(const uint32_t *)(rec + 0x71);  // 0x004c4382-85
    *(uint32_t *)(cam + 0x4c) = *(const uint32_t *)(rec + 0x71);  // 2nd read of the
                                                      // SAME rec+0x71 (0x004c4388-8b)
    *(int32_t *)(cam + 0x98) = (int8_t)rec[0x79];         // 0x004c438e-92
    *(int32_t *)(cam + 0x9c) = (int8_t)rec[0x7a];         // 0x004c439d-a1
    *(uint32_t *)(cam + 0xa0) = *(const uint32_t *)(rec + 0x7b);  // 0x004c43a7-aa

    for (int32_t i = 0; i < 7; ++i)                       // loop 0x004c43b9-c5:
        *(int32_t *)(cam + 0xa4 + i * 4) =                // MOVSX word, stride 2 src
            *(const int16_t *)(rec + 0x7f + i * 2);       // -> dword stride 4 dst

    *(int32_t *)(cam + 0xc0) = (int8_t)rec[0x8d];         // 0x004c43c7-ce
    *(int32_t *)(cam + 0xc4) = (int8_t)rec[0x8e];         // 0x004c43d5-dc
    *(int32_t *)(cam + 0x34) = (int8_t)rec[0x8f];         // 0x004c43e3-ea
    *(int32_t *)(cam + 0xc8) = (int8_t)rec[0x90];         // 0x004c43ed-f4
    *(uint32_t *)(cam + 0xcc) = *(const uint32_t *)(rec + 0x91);  // 0x004c43fa-4400
    *(int32_t *)(cam + 0xd0) = (int8_t)rec[0x95];         // 0x004c4406-0d
    *(int32_t *)(cam + 0xdc) = (int8_t)rec[0x96];         // 0x004c4413-1a
    *(int32_t *)(cam + 0xe0) = (int8_t)rec[0x97];         // 0x004c4420-27
    *(int32_t *)(cam + 0xe4) = (int8_t)rec[0x98];         // 0x004c442d-34
    *(int32_t *)(cam + 0xe8) = (int8_t)rec[0x99];         // 0x004c443a-41
    *(uint32_t *)(cam + 0xec) = 0;                        // 0x004c4447
}
RE_REPLACE_SIG(0x004c4080, CCameraController_DeserializeFromSaveRecord,
               "asource/savegame.cpp", "83ec0c5355");

// ============================================================================
// 0x004c4460  CSaveGameManager_LoadGameFromFile  (I43 chunk 21/21, session 215)
// __thiscall(CSaveGameManager *self in ECX -> EBP 0x004c4470, const char
// *filename [ESP+0x48] 0x004c4463), RET 0x4 (c20400 0x004c5559; size 4348).
// Body read COMPLETE this session (decomp/strat_all.asm 252498-253816).
// Callers: 0x004ac8f0 (0x004aa6c0 Explore_InitGameWorld) and 0x004c69c7 in
// SaveGame_LoadGameAndSwitch-
// LevelIfNeeded 0x004c6800 (already hooked; calls this address via RE_FUNC at
// savegame.cpp:1193, so the hook takes over that call too).
// Chunk-13 / end-of-function audit claims REFUTED in the asm this session:
// both call sites pass ECX=EBP as dead setup - 0x004c6cf0 (Savegame_Extract-
// EmbeddedFile) reads its stream from the STACK arg only (prologue MOV ESI,
// [ESP+0x18] 0x004c6cf4, never touches ECX; this site PUSHes EBX=pFile at
// 0x004c53a4) and 0x004c55e0 (SavePointerFixupTable_ResolveAllPendingFixups) is
// cdecl-void re-reading the global [0x005bdef0] (prologue MOV EAX,[0x005bdef0]
// 0x004c55e0). Neither audit "fix" (pCurFortress as this) has any effect.
// EBP register chain documented while reading: EBP=self until the case-1 object
// loop LEA EBP,[EDX+0x2c] (0x004c478b, EBP=self+0x2c), restored to self at
// 0x004c4804; cases 3-9/14/15 use EBP as loop counter / record buffer and every
// such case-end RELOADS EBP from the pCurFortress slot [ESP+0x14] right after
// Mem_Free (0x004c492a/49e9/4aa8/4b63/4c2a/4cc2/51ee/526d/5433/54a1) - dead
// per the above, so no behavioural difference in C.
// Stack frame (verified): [T+0x00]=self (PUSHed-then-stored 0x004c4485),
// [T+0x04]=pCurFortress (init 0 0x004c448b, reloaded to ESI at loop edge
// 0x004c44b2, stored by case 2 at 0x004c4865), [T+0x08]=bDone (set by chunk 0
// at 0x004c44e3), header record at [T+0x24..0x33] (version/type/count/elemSize),
// read 0x10 bytes via vtable +0x20 + NotifyRead 0x004de290 (0x004c44b6-cc);
// CMP type,0x10 / JA -> default seek 0x004c54fe. Skip labels 0x004c54aa/0x4c54f1/
// 0x004c54fe are the same Seek(count*elemSize, 1) (vtable +0x10, PUSH offset/1) -
// three compiler copies; reproduced once in C.
// Open: 0x004dbcf0 (vfs [0x005eaec0], filename, mode "rb" 0x005414a4, src file
// string 0x00566654, line 0x802 0x004c446b) - NULL -> return 0 (0x004c4496-9a).
// Close at the end: 0x004dbd80(vfs, &pFile) (LEA/PUSH stack slot, MOV [slot],EBX
// 0x004c553c-4b). Success: MOV AL,1 (0x004c5553).
// Sig "83ec448b44" = first 5 exe bytes SUB ESP,0x44; MOV EAX,[ESP+0x48]
// (0x004c4460-463 above); reply sig "83ec448b442448" (7 bytes) trimmed to 5
// per the check_hooks 5-byte rule (memory note).
// NOT self-tested: live CFileManager (0x005eaec0) + real fortress/component/
// projectile/window/camera objects + fog map - invisible to a .data compare;
// original and rebuilt run the same already-hooked helpers.
// ============================================================================

// (D7: [0x00574cc0] is globals.h g_FortressFreeList - during a load it holds the
// fortress that chunk 2 (0x38cf-byte CFortress record) is deserialized INTO, the
// M057 reply's "g_pLoadingFortress"; the chunk-5 list [0x005acc28] is
// g_pProjectileList_5acc28 - the chunk-4/6 lists are g_ProjFree 0x005acc50 /
// g_EffectFree 0x005acbe8, projectile.h:105/98.)

uint8_t __attribute__((thiscall)) CSaveGameManager_LoadGameFromFile(
        CSaveGameManager *self, const char *filename)
{
    // open (0x004c446b-8f)
    auto open_fn = RE_FUNC(VFS_OpenFileFn, 0x004dbcf0);
    void *pFile = open_fn(g_pFileManager_5eaec0, filename, g_StrModeRb_5414a4,
                          g_szSavegameSrcPath_566654, 0x802);
    if (pFile == NULL) {                       // CMP EBX,EDI JZ 0x004c4496-98
        return 0;                              // XOR AL,AL 0x004c449a
    }

    auto insert_fn = RE_FUNC(CDynArray_InsertAtFn, 0x00409c40);
    void *pCurFortress = NULL;                 // [T+0x04], XOR ESI,ESI + init
    int32_t bDone = 0;                         // [T+0x08] 0x004c44a6
    g_SavePointerFixupTable_5bdef0 = NULL;   // 0x004c44aa

    do {
        struct {
            float    version;      // [T+0x24]
            uint32_t chunkType;    // [T+0x28]
            int32_t  count;        // [T+0x2c]
            int32_t  elemSize;     // [T+0x30]
        } hdr;

        Stream_Read(pFile, &hdr, 0x10, 1);     // vtable[0x20] + Notify 0x004c44b6-cc

        switch (hdr.chunkType) {               // switch table 0x004c555c (17 entries)

        case 0:                                // caseD_0 0x004c44e3
            bDone = 1;
            break;

        case 1: {                              // chunk header, 0x44 bytes (0x004c44f0)
            if (hdr.elemSize != 0x44 || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54f1
                break;
            }
            Stream_Read(pFile, self, 0x44, 1);                     // PUSH EBP 0x004c4517
            CSavePointerFixupTable *rawTable =
                (CSavePointerFixupTable *)Mem_Alloc(0x3c);       // 0x004c4526-28
            CSavePointerFixupTable *fixups;
            if (rawTable != NULL) {                                // CMP EAX,EDI 0x004c4530
                fixups = SavePointerFixupTable_Ctor(               // CALL 0x004c5830 0x004c454f
                    rawTable,
                    (int32_t)(int8_t)self->uHdrFortressCount07,    // MOVSX byte [EBP+7] 0x004c4548
                    (int32_t)self->wHdrComponentCount08,           // MOVSX word 0x004c4542
                    (int32_t)self->wHdrProjectileCount0a,          // MOVSX word 0x004c453e
                    (int32_t)self->wHdrWorldObjCount0c,            // MOVSX word 0x004c4538
                    (int32_t)self->wHdrUiNodeCount0e);             // MOVSX word 0x004c4534
            } else {
                fixups = NULL;                                     // XOR ECX,ECX 0x004c4558
            }
            g_SavePointerFixupTable_5bdef0 = fixups;  // 0x004c455a
            // NO explicit NULL test on fixups: for id != -1 the original derefs
            // [ECX+0x38]/[ECX+0x20] straight away (0x004c458b-91) -> crash if alloc
            // failed. But the id == -1 arm (CMP SI,-0x1 / JNZ 004c457d-81, M144-55)
            // stores 0 to the slot WITHOUT any table access - so the C++ must not
            // evaluate fixups->... on that arm either (see the guarded loops below).

            // active camera = base + (int8)[+0x42] * 0xfc (0x004c4560-73)
            g_pCameraController_5bde80 =
                (CCameraController *)((uint8_t *)(uintptr_t)g_pCameraBase_5bde7c +
                         (int32_t)(int8_t)self->bHdrCameraIdx42 * 0xfc);

            // six UI-root window fixups, ids +0x10..+0x1a (blocks 0x004c4579-0x004c4779);
            // pair = pLookupTable4 (+0x38) / pQueue4 (+0x20), CALL shape 0x00409c40
            CUIWindow **ppRoots[6] = {
                (CUIWindow **)&g_uiBuildTree2,   // id +0x10, globals.h g_uiBuildTree2 (0x005b6f5c)
                &g_pUIWindowRoot1,   // id +0x12, 0x005b70dc
                &g_pUIWindowRoot2,   // id +0x14, 0x005b6ec4
                &g_pUIWindowRoot3,   // id +0x16, 0x005b7088
                &g_pUIWindowRoot4,   // id +0x18, 0x005b70d4
                &g_pUIWindowRoot5,   // id +0x1a, 0x005b6e8c
            };
            // M144-55: guard at the CALL SITE, not only inside the helper: asm
            // 004c4579-83 branches on id == -1 before ever loading [fixups+0x38],
            // so a NULL table (Mem_Alloc(0x3c) failed) survives while ids are -1.
            for (int i = 0; i < 6; ++i) {
                int16_t nId = self->wHdrUiRootId10[i];        // MOV SI,[EBP+0x10] 004c4579
                if (nId == -1) *ppRoots[i] = NULL;            // 004c4583 MOV [g],EDI
                else SaveFixup_ResolveOrQueue(nId, (void **)ppRoots[i],
                                              fixups->pLookupTable4, fixups->pQueue4,
                                              insert_fn);
            }

            // eight special-placed-object fixups, ids +0x1c..+0x26 (loop 0x004c477e-0x004c47fc);
            // pair = pLookupTable3 (+0x34) / pQueue3 (+0x18); flag byte = low byte of
            // the +0x2c+i*2 WORD written back to 0x005b6ea8+i (MOV CL,[EBP] 0x004c47e2)
            for (int i = 0; i < 8; ++i) {
                // M144-55: same branch-before-deref shape in the loop body
                // (004c4792 site; Ghidra case-1 loop: id == -1 -> *piVar11 = 0).
                int16_t nId = self->wHdrObjId1c[i];
                if (nId == -1) g_apSpecialPlacedObjs_5b6f28[i] = NULL;
                else SaveFixup_ResolveOrQueue(nId,
                                              (void **)&g_apSpecialPlacedObjs_5b6f28[i],
                                              fixups->pLookupTable3, fixups->pQueue3,
                                              insert_fn);
                g_abSlotStates_5b6ea8[i] =
                    (int8_t)self->wHdrSlotState2c[i];              // 0x004c47e2-eb
            }

            // HUD tab: MOVSX WORD +0x3c stored as full DWORD (0x004c4806-0a)
            g_nHudScriptIndex_5b6f58 = (int32_t)self->wHdrHudIndex3c;
            break;
        }

        case 2: {                              // fortress record, 0x38cf bytes (0x004c4814)
            if (hdr.elemSize != 0x38cf || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54aa
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);  // PUSH ECX 0x004c4839
            if (buf != NULL) {                                     // CMP/JZ 0x004c4842
                *(uint32_t *)(buf + 0x1718) = 0;                   // 0x004c4846
                *(uint32_t *)(buf + 0x171c) = 0;                   // 0x004c484c
                *(uint32_t *)(buf + 0x1720) = 0;                   // 0x004c4852
            }
            pCurFortress = g_FortressFreeList;                     // 0x004c485e-65
            if (pCurFortress != NULL) {                            // CMP EAX,EDI JZ 0x004c52e1
                Stream_Read(pFile, buf, 0x38cf, 1);                // 0x004c486f-82
                auto fortressLoad =
                    RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *),
                            0x0042d690);                           // MOV ECX,[T+4]; PUSH buf 0x004c4887-8c
                fortressLoad(pCurFortress, buf);
            }
            Mem_Free(buf);                                       // 0x004c52e1-ec (shared with case 11)
            break;
        }

        case 3: {                              // fortress components, 0x47a each (0x004c489f)
            if (hdr.elemSize != 0x47a || pCurFortress == NULL ||
                !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses                 // CMP ESI,EDI JZ 0x004c48af
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);  // NO NULL test (0x004c48cc)
            for (int32_t i = 0; i < hdr.count; ++i) {              // JLE 0x004c4c24 0x004c48dd
                Stream_Read(pFile, buf, 0x47a, 1);                 // 0x004c48e5-f8
                void *comp = Mem_Alloc(0x6a0);                   // 0x004c48fd-907
                if (comp != NULL) {                                // CMP EAX,EDI JZ 0x004c491b
                    auto compFromSave =
                        RE_FUNC(void *(__attribute__((thiscall)) *)(void *, void *, const void *),
                                0x0043ec70);                       // ECX=comp, PUSH fortress+buf 0x004c490e-16
                    compFromSave(comp, pCurFortress, buf);
                }
            }
            Mem_Free(buf);                                       // 0x004c4c24-2e
            break;
        }

        case 4: {                              // projectiles, 0x12a each (0x004c4936)
            if (hdr.elemSize != 0x12a || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54aa
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);
            if (buf != NULL) {                                     // 9 zeroed dwords 0x004c4968-9e
                *(uint32_t *)(buf + 0xf6)  = 0; *(uint32_t *)(buf + 0xfa)  = 0;
                *(uint32_t *)(buf + 0xfe)  = 0; *(uint32_t *)(buf + 0x10e) = 0;
                *(uint32_t *)(buf + 0x112) = 0; *(uint32_t *)(buf + 0x116) = 0;
                *(uint32_t *)(buf + 0x11e) = 0; *(uint32_t *)(buf + 0x122) = 0;
                *(uint32_t *)(buf + 0x126) = 0;
            }
            for (int32_t i = 0; i < hdr.count; ++i) {              // JLE 0x004c4b5d
                Stream_Read(pFile, buf, 0x12a, 1);                 // 0x004c49b2-c5
                if (g_ProjFree != NULL) {                          // MOV ECX,[0x005acc50] 0x004c49ca
                    auto activate =
                        RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *),
                                0x00466540);                       // PUSH buf; ECX=list
                    activate(g_ProjFree, buf);
                }
            }
            Mem_Free(buf);                                       // 0x004c4b5d-67
            break;
        }

        case 5: {                              // same, list [0x005acc28] (0x004c49f5)
            if (hdr.elemSize != 0x12a || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54f1
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);
            if (buf != NULL) {                                     // 0x004c4a27-57
                *(uint32_t *)(buf + 0xf6)  = 0; *(uint32_t *)(buf + 0xfa)  = 0;
                *(uint32_t *)(buf + 0xfe)  = 0; *(uint32_t *)(buf + 0x10e) = 0;
                *(uint32_t *)(buf + 0x112) = 0; *(uint32_t *)(buf + 0x116) = 0;
                *(uint32_t *)(buf + 0x11e) = 0; *(uint32_t *)(buf + 0x122) = 0;
                *(uint32_t *)(buf + 0x126) = 0;
            }
            for (int32_t i = 0; i < hdr.count; ++i) {              // JLE 0x004c4c24
                Stream_Read(pFile, buf, 0x12a, 1);                 // 0x004c4a71-84
                if (g_pProjectileList_5acc28 != NULL) {            // 0x004c4a89
                    auto activate =
                        RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *),
                                0x00466540);
                    activate(g_pProjectileList_5acc28, buf);
                }
            }
            Mem_Free(buf);                                       // 0x004c4c24 (shared with case 3/7)
            break;
        }

        case 6: {                              // same, effect list [0x005acbe8] (0x004c4ab4)
            if (hdr.elemSize != 0x12a || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54aa
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);
            if (buf != NULL) {                                     // 0x004c4ae6-16
                *(uint32_t *)(buf + 0xf6)  = 0; *(uint32_t *)(buf + 0xfa)  = 0;
                *(uint32_t *)(buf + 0xfe)  = 0; *(uint32_t *)(buf + 0x10e) = 0;
                *(uint32_t *)(buf + 0x112) = 0; *(uint32_t *)(buf + 0x116) = 0;
                *(uint32_t *)(buf + 0x11e) = 0; *(uint32_t *)(buf + 0x122) = 0;
                *(uint32_t *)(buf + 0x126) = 0;
            }
            for (int32_t i = 0; i < hdr.count; ++i) {              // JLE 0x004c4b5d
                Stream_Read(pFile, buf, 0x12a, 1);                 // 0x004c4b2c-3f
                if (g_EffectFree != NULL) {                        // MOV ECX,[0x005acbe8] 0x004c4b44
                    auto activate =
                        RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *),
                                0x00466540);
                    activate(g_EffectFree, buf);
                }
            }
            Mem_Free(buf);                                       // 0x004c4b5d-67
            break;
        }

        case 7: {                              // fortress-owned projectile (0x004c4b6f)
            if (hdr.elemSize != 0x12a || pCurFortress == NULL ||
                !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses                 // CMP ESI,EDI JZ 0x004c4b7f
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54f1
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);
            if (buf != NULL) {                                     // 0x004c4ba9-16
                *(uint32_t *)(buf + 0xf6)  = 0; *(uint32_t *)(buf + 0xfa)  = 0;
                *(uint32_t *)(buf + 0xfe)  = 0; *(uint32_t *)(buf + 0x10e) = 0;
                *(uint32_t *)(buf + 0x112) = 0; *(uint32_t *)(buf + 0x116) = 0;
                *(uint32_t *)(buf + 0x11e) = 0; *(uint32_t *)(buf + 0x122) = 0;
                *(uint32_t *)(buf + 0x126) = 0;
            }
            for (int32_t i = 0; i < hdr.count; ++i) {              // JLE 0x004c4c24
                Stream_Read(pFile, buf, 0x12a, 1);                 // 0x004c4bef-02
                // fortress RE-read from the stack slot each iteration (0x004c4c07),
                // its +0xe4 member (the owned projectile/effect list head)
                void *fortProj = *(void **)((uint8_t *)pCurFortress + 0xe4);
                if (fortProj != NULL) {                            // 0x004c4c11-13
                    auto activate =
                        RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *),
                                0x00466540);                       // PUSH buf; ECX=fort+0xe4
                    activate(fortProj, buf);
                }
            }
            Mem_Free(buf);                                       // 0x004c4c24-2e
            break;
        }

        case 8: {                              // world objects, 0x72 each (0x004c4c36)
            if (hdr.elemSize != 0x72 || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54aa
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);  // NO NULL test (0x004c4c58)
            // layer walk like CSaveGameManager_WriteWorldObjectsChunk 0x004c3a40:
            // layerIdx NEVER initialised by the original (0x004c4c61)
            int32_t layerIdx;
            CEditorPlacedObject *obj = WorldEditor_GetFirstObjectInLayers(6, &layerIdx);
            for (int32_t i = 0; i < hdr.count; ++i) {              // JLE 0x004c5267
                Stream_Read(pFile, buf, 0x72, 1);                  // 0x004c4c81-91
                if (obj != NULL) {                                 // TEST ESI,ESI JZ 0x004c4c96
                    CWorldObject_DeserializeFromSaveRecord(obj, buf);  // 0x004c4c9d
                    obj = WorldEditor_GetNextObjectInLayers(6, &layerIdx, obj);  // 0x004c4ca2-b1
                }
            }
            Mem_Free(buf);                                       // 0x004c4cbc-cc
            break;
        }

        case 9: {                              // UI windows, 0xed records (0x004c4cd0)
            if (hdr.elemSize != 0xed || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54f1
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);  // NO NULL test (0x004c4cf5)
            for (int32_t i = 0; i < hdr.count; ++i) {              // JLE 0x004c51e8
                Stream_Read(pFile, buf, 0xed, 1);                  // 0x004c4d10-23
                // the asm reloads [0x005bdef0] at every fixup block (0x004c4d9b/
                // 4dd1/4e4b/4e8a/...); nothing in this loop writes the global, so
                // one reload per record is behaviourally identical.
                CSavePointerFixupTable *pFix =
                    g_SavePointerFixupTable_5bdef0;
                // window subtype dispatch on SIGNED byte buf[0], table 0x004c55a0,
                // type > 0xc (or negative) -> no action (JA 0x004c51d3 0x004c4d2e)
                switch ((int32_t)(int8_t)buf[0x00]) {

                case 0: {                                          // 0x004c4d3b
                    uint8_t *win = (uint8_t *)Mem_Alloc(0xfc);
                    if (win != NULL)
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                    break;                                         // no vtable swap
                }
                case 1: {                                          // 0x004c4d5d
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x108);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053c6f0u;             // 0x004c4d7c
                        // M144-55: 004c4d89-8f CMP BP,-0x1 / -1 arm stores [EDI+0xfc]=0
                        // BEFORE loading [0x5bdef0] at 004c4d9b - no table deref at -1.
                        int16_t nId = (int16_t)*(const uint16_t *)(buf + 0xd6);
                        if (nId == -1) *(void **)(win + 0xfc) = NULL;
                        else SaveFixup_ResolveOrQueue(nId, (void **)(win + 0xfc),
                                                      pFix->pLookupTable0,
                                                      pFix->pQueue0, insert_fn);
                        *(uint32_t *)(win + 0x100) = *(const uint32_t *)(buf + 0xda);  // 0x004c4de2
                        *(uint32_t *)(win + 0x104) = *(const uint32_t *)(buf + 0xde);  // 0x004c4dee
                    }
                    break;
                }
                case 2: {                                          // 0x004c4dff
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x104);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053c7d0u;             // 0x004c4e1e
                        // M144-55: same branch-before-deref (0x004c4e2c site).
                        int16_t nId = (int16_t)*(const uint16_t *)(buf + 0xd6);
                        if (nId == -1) *(void **)(win + 0xfc) = NULL;
                        else SaveFixup_ResolveOrQueue(nId, (void **)(win + 0xfc),
                                                      pFix->pLookupTable0,
                                                      pFix->pQueue0, insert_fn);
                        *(uint32_t *)(win + 0x100) = 0;   // every arm stores 0
                                                          // (0x004c4e3c/4e64/4e9f)
                    }
                    break;
                }
                case 3: {                                          // 0x004c4eae
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x118);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053c840u;             // 0x004c4ecd
                        // M144-55: branch-before-deref (0x004c4eda site; +0xfc is
                        // stored by the fortress-ptr helper call below, not here).
                        int16_t nId = (int16_t)*(const uint16_t *)(buf + 0xd6);
                        if (nId == -1) *(void **)(win + 0x100) = NULL;
                        else SaveFixup_ResolveOrQueue(nId, (void **)(win + 0x100),
                                                      pFix->pLookupTable2,   // +0x30 0x004c4ef5
                                                      pFix->pQueue2,         // +0x10 0x004c4f2a
                                                      insert_fn);
                        CSavePointerFixupTable_ResolveOrQueueFortressPtr(
                            (int16_t)*(const uint16_t *)(buf + 0xd8),            // 0x004c4f34
                            (void **)(win + 0xfc));                               // CALL 0x004c1ed0
                        *(uint32_t *)(win + 0x104) = *(const uint32_t *)(buf + 0xda);  // 0x004c4f46
                        *(uint32_t *)(win + 0x108) = *(const uint32_t *)(buf + 0xde);  // 0x004c4f52
                        *(uint32_t *)(win + 0x10c) = *(const uint32_t *)(buf + 0xe2);  // 0x004c4f5e
                        *(uint32_t *)(win + 0x110) = *(const uint32_t *)(buf + 0xe6);  // 0x004c4f6a
                        *(int32_t *)(win + 0x114) = (int32_t)*(const int16_t *)(buf + 0xeb);  // MOVSX 0x004c4f76
                    }
                    break;
                }
                case 4: {                                          // 0x004c4f88
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x104);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053c8b0u;             // 0x004c4fa7
                        *(int32_t *)(win + 0xfc) = (int32_t)*(const int16_t *)(buf + 0xeb);  // MOVSX 0x004c4fb3
                        // M144-55: branch-before-deref (0x004c4fc7 site).
                        int16_t nId = (int16_t)*(const uint16_t *)(buf + 0xd6);
                        if (nId == -1) *(void **)(win + 0x100) = NULL;
                        else SaveFixup_ResolveOrQueue(nId, (void **)(win + 0x100),
                                                      pFix->pLookupTable0,
                                                      pFix->pQueue0, insert_fn);
                    }
                    break;
                }
                case 5: {                                          // 0x004c501f
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x100);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053c920u;             // 0x004c503e
                        CSavePointerFixupTable_ResolveOrQueueWorldObjectPtr(
                            (int16_t)*(const uint16_t *)(buf + 0xd6),            // 0x004c5044
                            (void **)(win + 0xfc));                               // CALL 0x004c21d0
                    }
                    break;
                }
                case 6: {                                          // 0x004c505b
                    uint8_t *win = (uint8_t *)Mem_Alloc(0xfc);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053c990u;             // 0x004c507a
                    }
                    break;
                }
                case 7: {                                          // 0x004c5085
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x100);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053ca00u;             // 0x004c50a4
                        *(int32_t *)(win + 0xfc) = (int32_t)*(const int16_t *)(buf + 0xeb);  // 0x004c50aa
                    }
                    break;
                }
                case 8: {                                          // 0x004c50bc
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x100);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053c760u;             // 0x004c50db
                        *(int32_t *)(win + 0xfc) = (int32_t)*(const int16_t *)(buf + 0xeb);  // 0x004c50e1
                    }
                    break;
                }
                case 9: {                                          // 0x004c50f3
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x100);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053c680u;             // 0x004c5112
                        *(int32_t *)(win + 0xfc) = (int32_t)*(const int16_t *)(buf + 0xeb);  // 0x004c5118
                    }
                    break;
                }
                case 10: {                                         // 0x004c512a
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x100);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053ca70u;             // 0x004c5149
                        *(int32_t *)(win + 0xfc) = (int32_t)*(const int16_t *)(buf + 0xeb);  // 0x004c514f
                    }
                    break;
                }
                case 11: {                                         // 0x004c515e
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x100);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053cae0u;             // 0x004c5179
                        *(int32_t *)(win + 0xfc) = (int32_t)*(const int16_t *)(buf + 0xeb);  // 0x004c517f
                    }
                    break;
                }
                case 12: {                                         // 0x004c518e
                    uint8_t *win = (uint8_t *)Mem_Alloc(0x108);
                    if (win != NULL) {
                        CUIWindow_DeserializeBaseFromSaveRecord(
                            (CUIWindow *)win, (const SUIWindowSaveRecord *)buf);
                        *(uint32_t *)win = 0x0053cb50u;             // 0x004c51a9
                        *(int32_t *)(win + 0xfc) = (int32_t)*(const int16_t *)(buf + 0xeb);  // 0x004c51af
                        *(int32_t *)(win + 0x100) = (int32_t)(int8_t)buf[0xea];  // MOVSX BYTE 0x004c51bc
                        *(uint32_t *)(win + 0x104) = 0;             // 0x004c51c9
                    }
                    break;
                }
                default:                                           // JA 0x004c51d3
                    break;
                }
            }
            Mem_Free(buf);                                       // 0x004c51e8-ec
            break;
        }

        case 10: {                             // camera controllers (0x004c51fc):
            // THREE-way positive guard, elemSize then count THEN version; on any
            // failure the shared skip 0x004c527b seeks count*elemSize.
            if (hdr.elemSize == 0x9a && hdr.count == 4 &&
                x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {
                uint8_t *buf = (uint8_t *)Mem_Alloc(0x9a);       // literal, 0x004c5222
                for (int32_t off = 0; off < 0x3f0; off += 0xfc) {  // 0x004c5259-65
                    Stream_Read(pFile, buf, 0x9a, 1);              // 0x004c5233-46
                    // camera base RE-read EVERY iteration (0x004c524b)
                    CCameraController_DeserializeFromSaveRecord(
                        (CCameraController *)((uint8_t *)(uintptr_t)
                            (uintptr_t)g_pCameraBase_5bde7c + off), buf);  // 0x004c5254
                }
                Mem_Free(buf);                                   // 0x004c5267
            } else {
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c527b
            }
            break;
        }

        case 11: {                             // mission script VM, one 0x12e1 record (0x004c528d)
            if (hdr.elemSize != 0x12e1 || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54aa
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);  // NO NULL test
            Stream_Read(pFile, buf, 0x12e1, 1);                    // 0x004c52b2-cd
            // ECX=[0x005bdeac] the mission CScriptVM, NO null test (0x004c52d5)
            CScriptVM_DeserializeMissionScriptFromRecord((CScriptVM *)(void *)g_MissionScriptVM_5bdeac, buf);
            Mem_Free(buf);                                       // 0x004c52e1-ec
            break;
        }

        case 12: {                             // fog-of-war spans (0x004c52ef): version ONLY,
            if (!x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses                 // no elemSize check
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54fe
                break;
            }
            uint32_t rawSpanHdr[3];
            SFogOfWarSerializedSpans spanRec;                      // layout VERIFIED against
            spanRec.pSpanData = NULL;                              // the stack slots (0x004c5311)
            Stream_Read(pFile, rawSpanHdr, 0x0c, 1);               // 0x004c5304-1c
            spanRec.unk_04     = rawSpanHdr[0];                    // 0x004c5325-31 (+0x04)
            spanRec.unk_08     = rawSpanHdr[1];                    // 0x004c5321-29 (+0x08)
            spanRec.nSpanCount = (int32_t)rawSpanHdr[2];           // 0x004c532d-35 (+0x0c)
            spanRec.pSpanData = Mem_Alloc((size_t)(spanRec.nSpanCount * 8));  // LEA*8 0x004c5339
            Stream_Read(pFile, spanRec.pSpanData,
                        (uint32_t)spanRec.nSpanCount * 8, 1);      // SHL 3 0x004c5353-5f
            auto fogDeserialize =
                RE_FUNC(uint8_t (__attribute__((thiscall)) *)(
                          void *, const SFogOfWarSerializedSpans *),
                        0x00504340);                               // ECX=[terrain]+0x19c
            fogDeserialize(*(void **)((uint8_t *)(void *)g_pWorldTerrain_5bc1f8 + 0x19c),
                           &spanRec);                              // 0x004c5368-78
            Mem_Free(spanRec.pSpanData);                         // 0x004c537d-87
            break;
        }

        case 13:                             // embedded file (0x004c538f): version only
            if (!x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54fe
                break;
            }
            // PUSH EBX(pFile); MOV ECX,EBP(dead) 0x004c53a4-a7; callee stdcall
            Savegame_ExtractEmbeddedFile(pFile);
            break;

        case 14: {                             // tech/mission stats, 0x401 (0x004c53b1)
            if (hdr.elemSize != 0x401 || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54f1
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);  // NO NULL test
            Stream_Read(pFile, buf, 0x401, 1);                     // 0x004c53dc-f4
            uint8_t *mgr = (uint8_t *)(void *)g_GameStats_5bc4a8;          // [0x005bc4a8] 0x004c53f9
            memcpy(*(void **)(mgr + 0x28), buf + 0x1, 0x2d0);       // REP MOVSD ECX=0xb4 0x004c5401-0c
            memcpy(*(void **)(mgr + 0x34), buf + 0x2d1, 0x130);     // ECX=0x4c 0x004c5412-20
            mgr[0x02] = buf[0x00];                                  // 0x004c5422-2b
            Mem_Free(buf);                                        // arg PUSHed early 0x004c5406
            break;
        }

        case 15: {                             // player name block, 0x100 (0x004c5441)
            if (hdr.elemSize != 0x100 || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54aa
                break;
            }
            uint8_t *buf = (uint8_t *)Mem_Alloc((size_t)hdr.elemSize);  // NO NULL test
            Stream_Read(pFile, buf, 0x100, 1);                     // 0x004c5464-7c
            if (g_HudState_5b6dfc != NULL)                          // CMP EAX,EDI JZ 0x004c5486
                memcpy((uint8_t *)g_HudState_5b6dfc + 0x11d4,
                       buf, 0x100);                                 // REP MOVSD ECX=0x40 0x004c548a-97
            Mem_Free(buf);                                        // 0x004c549b-a5
            break;
        }

        case 16:                              // campaign state, 0x3c (0x004c54bd): read
            if (hdr.elemSize != 0x3c || !x87_c3((ld)hdr.version, (ld)SAVEGAME_VERSION)) {   // M143p C3: NaN version parses   // straight into
                Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);   // 0x004c54f1
                break;                                            // the 0x005b7888 global
            }
            Stream_Read(pFile, (void *)&g_bSkipTerrainRender_5b7888, (uint32_t)hdr.elemSize, 1);  // 0x004c54d7-ea
            break;

        default:                              // 0x004c54fe (JA path too)
            Stream_Seek(pFile, hdr.count * hdr.elemSize, 1);
            break;
        }
    } while (bDone == 0);                      // CMP [T+0x08],0 JZ loop edge 0x004c5511-15

    // fixups resolve + table destroy (0x004c551b-39): MOV ECX,EBP at the
    // ResolveAll call is dead (callee cdecl-void, reads [0x005bdef0] itself);
    // the global is read ONCE into ESI for the NULL test/dtor/free.
    SavePointerFixupTable_ResolveAllPendingFixups();               // CALL 0x004c55e0
    CSavePointerFixupTable *fixups = g_SavePointerFixupTable_5bdef0;
    if (fixups != NULL) {                                          // 0x004c5528-2a
        SavePointerFixupTable_Dtor(fixups);                        // CALL 0x004c5ad0
        Mem_Free(fixups);                                        // 0x004c5533-34
    }

    auto close_fn = RE_FUNC(VFS_CloseFileFn, 0x004dbd80);          // 0x004c553c-4b
    close_fn(g_pFileManager_5eaec0, &pFile);
    return 1;                                                      // MOV AL,1 0x004c5553
}

RE_REPLACE_SIG(0x004c4460, CSaveGameManager_LoadGameFromFile,
               "asource/savegame.cpp", "83ec448b44");
