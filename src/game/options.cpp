// Rebuilt from strat.exe v1.00: options.cpp (0x004f42a0 - 0x004f5020).
//
// Handles game configuration settings and keyboard scancode bindings:
//  - Default.str / Current.str: 340-byte (0x154) binary options format.
//  - Key mappings: 256-byte DirectInput scan code remap table (0x28..0x128).
//  - Configuration fields: sound quality, shadows, resolution, color depth, etc.
//  - Integration with the game's internal VFS (virtual file system) at 0x005eaec0,
//    with fallback to standard file I/O if running outside the engine.

#include "options.h"
#include "sky.h" // fog/weather globals + 0x004d4e30 used by GameOptions_ApplyToEngineGlobals
#include <stdio.h>
#include <string.h>

namespace {

// Internal VFS interface function types matching strat.exe
typedef void *(__thiscall *VFS_OpenFileFn)(void *vfs, const char *path, const char *mode,
                                           const char *src_file, int line);
typedef void (__thiscall *VFS_CloseFileFn)(void *vfs, void **file_ptr);
typedef void (__fastcall *VFS_NotifyWriteFn)(void *file, int bytes);
typedef void (__fastcall *VFS_NotifyReadFn)(void *file, int bytes);

typedef int (__thiscall *FileReadFn)(void *file, void *buf, int elem_size, int count);
typedef int (__thiscall *FileWriteFn)(void *file, const void *buf, int elem_size, int count);

// Original source file string embedded in strat.exe for file operations
static const char *s_options_src = "C:\\strat\\strat\\esource\\options.cpp";

// Read 340-byte Options struct from file using VFS or stdio fallback.
static bool VFS_ReadOptions(const char *filename, Options *out, int line)
{
    if (!filename || !*filename || !out)
        return false;

    void *vfs = g_pFileManager_5eaec0;
    if (vfs) {
        auto open_fn = RE_FUNC(VFS_OpenFileFn, 0x004dbcf0);
        auto close_fn = RE_FUNC(VFS_CloseFileFn, 0x004dbd80);
        auto notify_read_fn = RE_FUNC(VFS_NotifyReadFn, 0x004de290);

        void *file = open_fn(vfs, filename, "rb", s_options_src, line);
        if (!file)
            return false;

        void **vtable = *(void ***)file;
        auto read_fn = (FileReadFn)vtable[0x20 / 4];

        int bytes_read = read_fn(file, out, 1, sizeof(Options));
        notify_read_fn(file, bytes_read);

        void *file_ptr = file;
        close_fn(vfs, &file_ptr);

        if (bytes_read == 0)
            return false;

        // 127i-7: the version gate is an x87 FCOM C3 test, NOT a C float ==:
        // 004f4df5-4e05 (inside 0x004f4d60) and 004f4a26-4a36 (inside 0x004f4870)
        // do FLD buf.version; FCOMP 1.6f; FNSTSW AX; TEST AH,0x40; JZ fail, so
        // C3 = equal OR unordered passes - a NaN version field ACCEPTS the file
        // (the size gate 004f4e12/004f4a43 stays an exact integer CMP).
        return ((out->version == 1.6f || out->version != out->version)
                && out->size == sizeof(Options));
    } else {
        FILE *f = fopen(filename, "rb");
        if (!f)
            return false;
        size_t n = fread(out, 1, sizeof(Options), f);
        fclose(f);
        if (n != sizeof(Options))
            return false;
        return ((out->version == 1.6f || out->version != out->version)
                && out->size == sizeof(Options));  // NaN gate mirror, see VFS branch
    }
}

// Write 340-byte Options struct to file using VFS or stdio fallback.
static bool VFS_WriteOptions(const char *filename, const Options *in, int line)
{
    if (!filename || !*filename || !in)
        return false;

    void *vfs = g_pFileManager_5eaec0;
    if (vfs) {
        auto open_fn = RE_FUNC(VFS_OpenFileFn, 0x004dbcf0);
        auto close_fn = RE_FUNC(VFS_CloseFileFn, 0x004dbd80);
        auto notify_write_fn = RE_FUNC(VFS_NotifyWriteFn, 0x004de2c0);

        void *file = open_fn(vfs, filename, "wb", s_options_src, line);
        if (!file)
            return false;

        void **vtable = *(void ***)file;
        auto write_fn = (FileWriteFn)vtable[0x2c / 4];

        int bytes_written = write_fn(file, in, 1, sizeof(Options));
        notify_write_fn(file, bytes_written);

        void *file_ptr = file;
        close_fn(vfs, &file_ptr);

        return bytes_written > 0;
    } else {
        FILE *f = fopen(filename, "wb");
        if (!f)
            return false;
        size_t n = fwrite(in, 1, sizeof(Options), f);
        fclose(f);
        return n == sizeof(Options);
    }
}

// Check if a file exists using VFS or stdio fallback.
static bool VFS_FileExists(const char *filename, int line)
{
    if (!filename || !*filename)
        return false;

    void *vfs = g_pFileManager_5eaec0;
    if (vfs) {
        auto open_fn = RE_FUNC(VFS_OpenFileFn, 0x004dbcf0);
        auto close_fn = RE_FUNC(VFS_CloseFileFn, 0x004dbd80);

        void *file = open_fn(vfs, filename, "rb", s_options_src, line);
        if (file) {
            void *file_ptr = file;
            close_fn(vfs, &file_ptr);
            return true;
        }
        return false;
    } else {
        FILE *f = fopen(filename, "rb");
        if (f) {
            fclose(f);
            return true;
        }
        return false;
    }
}

} // namespace

// 0x004f5020 (hook GameOptions_InitDefaultGraphicsSettings, defined with the
// other init helpers near the end of this file, sig bytes ba02000000): forward
// declaration so the Options::Load prefill helper below can call it.
void __attribute__((thiscall)) GameOptions_InitDefaultGraphicsSettings(Options *self);

// M138a (session 449): prefill one 340-byte Options buffer exactly the way
// 0x004f4870 does INLINE for BOTH of its stack buffers - the reference buffer
// at E-0x154 (stores 004f48ae-004f4927, helper CALLs 004f491b/004f4932) and the
// read buffer at E-0x2a8 (004f4962-004f49c9, CALLs 004f49b5/004f49c9). This is
// NOT Options::SetDefaults (0x004f42b0): no CALL 0x004f42b0 appears anywhere in
// 0x004f4870, and after the inline stores the buffer is handed to 0x004f5020
// GameOptions_InitDefaultGraphicsSettings (ECX = buffer start, 004f4920 LEA
// ECX,[ESP+0x168] / 004f49ba LEA ECX,[ESP+0x14]). All addresses/bytes below
// were read from decomp/strat_all.asm (asm.py) this session.
static void Options_LoadPrefill(Options *b)
{
    b->version = 1.6f;                                // 004f48ae MOV [ESP+0x168],0x3fcccccd
    b->size = sizeof(Options);                        // 004f48b9 MOV [ESP+0x16c],0x154
    memcpy(b->profile_name, "Default Settings", 17);  // 004f48d6 SCASB 0x0056c9ec ("Default
                                                      // Settings", Ghidra read_memory this
                                                      // session) then REP MOVSD/MOVSB; the
                                                      // compiler copies the same 17 bytes a
                                                      // second time per buffer (004f48eb-
                                                      // 004f48f9 / 004f4989-004f499f)
    b->val1 = 7;                                      // 004f4902 MOV [ESP+0x184],EBX (MOV
                                                      // EBX,7 at 004f48e4)
    b->val2 = 7;                                      // 004f4909 MOV [ESP+0x188],EBX
    b->val3 = 5;                                      // 004f4910 MOV [ESP+0x18c],0x5
    Keymap_InitDefault(b->keymap);                    // 004f491b CALL 0x004f42a0 with
                                                      // ECX = b+0x28 (004f48fb LEA)
    b->unknown_150 = 1;                               // 004f4927 MOV [ESP+0x2b8],1
    GameOptions_InitDefaultGraphicsSettings(b);       // 004f4932 CALL 0x004f5020
}

// 0x004f42a0: Keymap_InitDefault
// Fills keymap array with 1:1 identity mapping (key[i] = i) for 256 DirectInput key codes.
void Keymap_InitDefault(uint8_t *keymap)
{
    if (!keymap)
        return;
    for (int i = 0; i < 256; ++i) {
        keymap[i] = (uint8_t)i;
    }
}

// 0x004f42b0 / 0x004f4f40: Options::SetDefaults
// Reinitializes all options and keyboard mappings to factory defaults.
void Options::SetDefaults()
{
    version = 1.6f;
    size = sizeof(Options);
    // Original copies 17 bytes only (no memset of the 20-byte field); 0x4f42b0
    memcpy(profile_name, "Default Settings", 17);
    val1 = 7;
    val2 = 7;
    val3 = 5;
    Keymap_InitDefault(keymap);
    sound_quality = 1;      // 0x128: 1 (medium)
    unknown_12c = 0;        // 0x12C: 0
    shadows = 2;            // 0x130: 2 (high/full)
    color_depth = 1;        // 0x134: 1 (16 bpp)
    unknown_138 = 0;        // 0x138: 0
    resolution = 2;         // 0x13C: 2 (640x480)
    screen_mode = 0;        // 0x140: 0 (fullscreen)
    unknown_144 = 8;        // 0x144: 8
    unknown_148 = 0;        // 0x148: 0
    unknown_14c = 0;        // 0x14C: 0
    unknown_150 = 1;        // 0x150: 1
}

// 0x004f4710: Options::SetCurrentSettingsName
// Sets the profile name to "Current Settings" when an option is customized.
void Options::SetCurrentSettingsName()
{
    // Original copies 17 bytes only, no memset (0x4f4710)
    memcpy(profile_name, "Current Settings", 17);
}

// 0x004f4740: Options::Save
// Writes the options buffer (340 bytes) to the specified filename.
// Additionally verifies that "Default.str" exists; if missing, creates it from this config
// with profile_name replaced by "Default Settings". Always returns 1.
int Options::Save(const char *filename)
{
    // Write current settings to requested file
    VFS_WriteOptions(filename, this, 0x10e);

    // Ensure Default.str exists on disk; if missing, create it
    if (!VFS_FileExists("Default.str", 0x114)) {
        Options default_opt = *this;
        memcpy(default_opt.profile_name, "Default Settings", 17);
        VFS_WriteOptions("Default.str", &default_opt, 0x117);
    }

    return 1;
}

// 0x004f4870: Options::Load (__thiscall, ECX = this, arg1 = filename, RET 0x4).
// Frame SUB ESP,0x2ac + PUSH EBX/EBP/ESI/EDI (004f4870-004f487d); this stored at
// E-0x2ac (004f4879). Two 340-byte stack blocks (slots measured M137c, one site per
// line): the reference block starts at E-0x154 (prefill 004f4920 LEA ECX,[ESP+0x168]),
// its profile_name at E-0x14c (004f488a LEA EDX,[ESP+0x170]),
// and the read block at E-0x2a8 (004f49ba LEA ECX,[ESP+0x14], read target at
// 004f4a01); its profile_name E-0x2a0 comes from
// 004f4941 LEA EDX,[ESP+0x1c].
// Both are prefilled by Options_LoadPrefill above (004f48ae-
// 004f4932 / 004f4962-004f49c9). VFS_Open 0x004dbcf0 runs with ECX =
// g_pFileManager_5eaec0 (004f49e5) and pushes (0x12f, 0x0056ca20 = the
// options.cpp source path, "rb" 0x005414a4, filename) at 004f49d5-004f49e4;
// handle NULL -> straight to the XOR EAX,EAX / RET 0x4 tail (004f49f2 JZ
// 004f4a90). The read goes through the stream vtable slot +0x20 (004f4a0a CALL
// dword [EDX + 0x20]) with (buffer E-0x2a8, 1, 0x154), then VFS_NotifyRead
// 0x004de290 (004f4a13). Zero bytes read -> close + return 0 (004f4a18).
// Gate: FLD dword [E-0x2a8]; FCOMP dword [E-0x154]; FNSTSW AX; TEST AH,0x40;
// JZ 004f4a7c (004f4a26-004f4a36) - C3 = equal OR unordered, so a NaN version
// ACCEPTS the file (the 127i-7 x87 rule; a plain C float == would wrongly
// reject); then exact dword CMP [E-0x2a4] vs [E-0x16c] (004f4a3c-004f4a45).
// Success: REP MOVSD of 0x55 dwords from E-0x2a8 into this (004f4a4b-004f4a58),
// VFS_Close 0x004dbd80 (004f4a65), MOV EAX,1, RET 0x4 (004f4a6a-004f4a79).
// M138a fixes the prefill (the old body called SetDefaults, which zeroes
// +0x148/+0x14C unconditionally and skips the 0x004f5020 call on both buffers -
// the task-line claim "calls 0x004f42b0" was never in the asm) and makes the
// success copy dword-exact. The gate constants used inside VFS_ReadOptions
// (1.6f / 340) equal the reference buffer's prefilled version/size, and
// 0x004f5020 writes neither field (its body's stores run +0x128..+0x14C), so
// the accepted set is unchanged; VFS_ReadOptions' close now runs before the
// copy where the original copies first - the stream is gone either way, so the
// observable result is identical.
int Options::Load(const char *filename)
{
    // The original prefills two STACK buffers it never zeroed: +0x148/+0x14C
    // hold the bytes that feed 0x004f5020's conditional reset. Per the no-uninit
    // rule both buffers get the fixed value zero here (Options x = {}); those
    // bytes can only reach *this through the success copy when the read served
    // fewer than 0x154 bytes, and the 1998 loader only ever sees a full
    // 340-byte .str file or a failure, so no real path depends on the choice.
    Options ref = {};    // 004f488a: reference buffer at E-0x154
    Options loaded = {}; // 004f4941: read buffer at E-0x2a8
    Options_LoadPrefill(&ref);    // 004f48ae-004f4932
    Options_LoadPrefill(&loaded); // 004f4962-004f49c9
    if (VFS_ReadOptions(filename, &loaded, 0x12f)) { // 004f49d5 PUSH 0x12f; gate
                                                     // 004f4a26-004f4a45 (NaN
                                                     // version accepts: see the
                                                     // 127i-7 rule quoted there)
        memcpy(this, &loaded, sizeof(Options));      // 004f4a58 REP MOVSD, 0x55
                                                     // dwords (004f4a4b MOV
                                                     // ECX,0x55) - a dword copy,
                                                     // NOT *this = loaded: a
                                                     // struct assignment
                                                     // float-copies the file's
                                                     // raw version dword and can
                                                     // quiet a signalling NaN
        return 1;                                    // 004f4a6a MOV EAX,1
    }
    return 0;                                        // 004f4a93 XOR EAX,EAX path
}

// 0x004f4f40 (hook GameOptions_InitDefaultsInternal, defined further below,
// RE_REPLACE_SIG "53568bd157"): forward decl so Options::LoadDefault and
// Options::LoadCurrentOrDefault can use it.
void __attribute__((thiscall)) GameOptions_InitDefaultsInternal(Options *self);

// 0x004f4aa0: Options::LoadCurrentOrDefault
// Attempts to load Current.str; if not found or invalid, tries Default.str;
// if neither can be loaded, resets to factory defaults.
// M138a (session 449): whole body re-read IN FULL (004f4aa0-004f4d58). The two
// attempts open 0x0056c6d0 "Current.str" (004f4af4) then 0x0056ca14
// "Default.str" (004f4bdc) with the ref/loaded buffers prefilled through
// CALL 0x004f4f40 after +0x148/+0x14C were explicitly zeroed (004f4ab5-
// 004f4ac3 / 004f4acc-004f4ada, again 004f4b9d-004f4bc2), the same
// FCOMP-C3-accepts-NaN gate (004f4b35-004f4b54 / 004f4c1d-004f4c3c) and the
// same REP MOVSD 0x55 success copy (004f4b65 / 004f4c4d). Delegating to
// Options::Load therefore stays observationally identical (its inline +
// 0x004f5020 prefill writes exactly the fields 0x004f4f40 writes, and the
// buffers here are pinned to zero like the original's +0x148/+0x14C stores).
void Options::LoadCurrentOrDefault()
{
    if (Load("Current.str"))
        return;
    if (Load("Default.str"))
        return;
    // 127i-8 REAL fix: the failure tail 004f4c7e-004f4d48 (asm read IN FULL this
    // session) is again the 0x004f4f40 form, NOT Options::SetDefaults (0x004f42b0):
    // 004f4d10 MOV EAX,[EBX+0x14c]; 004f4d16 CMP EAX,ECX(=0); the flags survive the
    // stores 004f4d18-004f4d3c and gate the JNZ at 004f4d40, which skips 004f4d42/
    // 004f4d48 (the +0x148/+0x14C zeroing). With this+0x14C already non-zero the
    // original keeps BOTH fields: SetDefaults() zeroed them -> the 127i-8 diff
    // dwords 1005cb80/84 (heap this+0x148/+0x14C: orig <prior bytes>, new 0).
    GameOptions_InitDefaultsInternal(this);    // 004f4c7e-004f4d48 == 0x004f4f40
}

// 0x004f4d60: Options::LoadDefault
// Attempts to load Default.str; if missing or invalid, resets to factory defaults.
// M138a (session 449): body re-read IN FULL (004f4d60-004f4f30): ONE attempt
// opening 0x0056ca14 "Default.str" (004f4db4), buffers via CALL 0x004f4f40 with
// +0x148/+0x14C zeroed first (004f4d75-004f4d83 / 004f4d8c-004f4d9a), gate
// 004f4df5-004f4e14, REP MOVSD 0x55 success (004f4e25); the old "task line 234
// still calls SetDefaults" claim was stale - the 127i-7 form below is what the
// asm has always had.
// 127i-7 REAL fix: the 1998 failure tail (LAB_004f4e56, 004f4e56-004f4f30 read
// IN FULL this session) is byte-identical to 0x004f4f40 (004f4f45-004f5018),
// which differs from Options::SetDefaults (0x004f42b0): the +0x148/+0x14C reset
// is CONDITIONAL - 004f4ee8 MOV EAX,[EBX+0x14c], 004f4eee CMP EAX,ECX(=0), the
// flags survive the stores at 004f4ef0-004f4f0e (none touches +0x148/+0x14C)
// and gate the JNZ at 004f4f18 that skips 004f4f1a/004f4f20. With a non-zero
// this+0x14C BOTH fields keep their old bytes - that was the 127i-7 diff dword
// (heap this+0x14C: orig 00000003, new 00000000).
void Options::LoadDefault()
{
    if (Load("Default.str"))
        return;
    GameOptions_InitDefaultsInternal(this);    // 004f4e56-004f4f26 == 0x004f4f40
}

// ---- Rebuild Hook Wrappers ----

// 0x004f42a0: Keymap_InitDefault (__thiscall, ECX = keymap)
static void __thiscall Hook_Keymap_InitDefault(uint8_t *keymap)
{
    Keymap_InitDefault(keymap);
}
RE_REPLACE(0x004f42a0, Hook_Keymap_InitDefault, "options");

// 0x004f42b0: Options::SetDefaults (__thiscall, ECX = this)
static Options *__thiscall Hook_Options_SetDefaults(Options *self)
{
    self->SetDefaults();
    return self; // original returns EAX=this (0x4f4398)
}
RE_REPLACE(0x004f42b0, Hook_Options_SetDefaults, "options");

// 0x004f4710: Options::SetCurrentSettingsName (__thiscall, ECX = this)
static void __thiscall Hook_Options_SetCurrentSettingsName(Options *self)
{
    self->SetCurrentSettingsName();
}
RE_REPLACE(0x004f4710, Hook_Options_SetCurrentSettingsName, "options");

// 0x004f4740: Options::Save (__thiscall, ECX = this, arg1 = filename)
static int __thiscall Hook_Options_Save(Options *self, const char *filename)
{
    return self->Save(filename);
}
RE_REPLACE(0x004f4740, Hook_Options_Save, "options");

// 0x004f4870: Options::Load (__thiscall, ECX = this, arg1 = filename)
static int __thiscall Hook_Options_Load(Options *self, const char *filename)
{
    return self->Load(filename);
}
RE_REPLACE(0x004f4870, Hook_Options_Load, "options");

// 0x004f4aa0: Options::LoadCurrentOrDefault (__thiscall, ECX = this)
static void __thiscall Hook_Options_LoadCurrentOrDefault(Options *self)
{
    self->LoadCurrentOrDefault();
}
RE_REPLACE(0x004f4aa0, Hook_Options_LoadCurrentOrDefault, "options");

// 0x004f4d60: Options::LoadDefault (__thiscall, ECX = this)
static void __thiscall Hook_Options_LoadDefault(Options *self)
{
    self->LoadDefault();
}
RE_REPLACE(0x004f4d60, Hook_Options_LoadDefault, "options");

// ---- I24 part 4 (session 67): options-page state object ------------------

// 0x004f40a0: OptionsMenuState_Constructor. thiscall(ECX = this), RET 0
// (0x4f40ba). Two CSpriteSurface members constructed via 0x00502ef0
// (thiscall ctor, RET 0 - the one menu.cpp calls CSpriteSurface_Ctor), at
// +0x08 (0x4f40a3 LEA ECX,[ESI+0x08]) and +0x44 (0x4f40ab LEA ECX,[ESI+0x44]);
// state byte +0x01 zeroed (0x4f40b3); EAX = this returned (0x4f40b7).
// Struct per M039_reply ("COptionsMenuState: 0x80 bytes") - offsets +0x01/+0x08/
// +0x44 and size re-verified against this session's disassembly above. The
// surfaces stay opaque (0x3c = sizeof CSpriteSurface) until the members' users
// (0x4f40c0 Dtor etc., next I24 chunk) are integrated.
typedef void (__attribute__((thiscall)) *SpriteSurfaceCtorFn)(void *self);

struct COptionsMenuState {
    uint8_t  unk_00;        // +0x00
    uint8_t  state;         // +0x01
    uint8_t  unk_02[6];     // +0x02
    uint8_t  sprite1[0x3c]; // +0x08 CSpriteSurface
    uint8_t  sprite2[0x3c]; // +0x44 CSpriteSurface
};
static_assert(offsetof(COptionsMenuState, state)   == 0x01, "COptionsMenuState.state");
static_assert(offsetof(COptionsMenuState, sprite1) == 0x08, "COptionsMenuState.sprite1");
static_assert(offsetof(COptionsMenuState, sprite2) == 0x44, "COptionsMenuState.sprite2");
static_assert(sizeof(COptionsMenuState) == 0x80, "COptionsMenuState size (reply claim, ctor-only view)");

COptionsMenuState *__attribute__((thiscall)) OptionsMenuState_Constructor(
        COptionsMenuState *self)
{
    auto ctor = RE_FUNC(SpriteSurfaceCtorFn, 0x00502ef0);
    ctor(self->sprite1);                                      // 0x4f40a6
    ctor(self->sprite2);                                      // 0x4f40ae
    self->state = 0;                                          // 0x4f40b3
    return self;                                              // 0x4f40b7
}
RE_REPLACE_SIG(0x004f40a0, OptionsMenuState_Constructor, "options", "568bf18d4e");

// 0x004f40c0: OptionsMenuState_Destructor. thiscall(ECX = this), RET 0
// (0x4f40d4). PUSH ESI/MOV ESI,ECX (56 8b f1), then the two CSpriteSurface
// dtors (0x00502f30, thiscall RET 0 - same shape as the 0x00502ef0 ctor above)
// run +0x44 FIRST (0x4f40c6 LEA ECX,[ESI+0x44]) then +0x08 (0x4f40ce).
// Unlike the constructor it returns void (no MOV EAX,ESI before the RET).
typedef void (__attribute__((thiscall)) *SpriteSurfaceDtorFn)(void *self);

void __attribute__((thiscall)) OptionsMenuState_Destructor(COptionsMenuState *self)
{
    auto dtor = RE_FUNC(SpriteSurfaceDtorFn, 0x00502f30);
    dtor(self->sprite2);                                      // 0x4f40c6
    dtor(self->sprite1);                                      // 0x4f40ce
}
RE_REPLACE_SIG(0x004f40c0, OptionsMenuState_Destructor, "options", "568bf18d4e");

// ---- I24 part 5 (session 68, M039_reply.txt 18/18): options -> engine globals.
// Names are the canonical/digest ones (docs/rebuild_replies_digest.md):
//   GameOptions_ApplyToEngineGlobals (0x4f43a0), GameOptions_InitDefaultsInternal
//   (0x4f4f40), GameOptions_InitDefaultGraphicsSettings (0x4f5020).
// The resolution.cpp wrapper hook at 0x4f43a0 is retired this session; the
// STRAT_RES / ini forced-resolution override moves into the body below.

// The fog / render-state globals written by 0x4f43a0 are in src/data/globals.h
// (D8 task; g_ViewportWidth_5749a8renamed g_ViewportWidth_5749a8). Operand sites:
// MOV ECX,0x5be1b8 @0x4f43c8, MOV ECX,0x5e2308 @0x4f4452, fog stores
// 0x4f4475/0x4f44fe/0x4f4513/0x4f4568, PUSH [0x566d0c]/[0x566d10]
// 0x4f4461/0x4f445c, resolution cases 0x4f45df..0x4f4655 (0x005749a8/ac),
// 8/16 bpp 0x4f45b7/0x4f45bf, unknown_12c 0x4f4597/0x4f459f, unknown_138
// 0x4f4688/0x4f4690, screen_mode 0x4f46ac/0x4f46cc, pixel doubling
// 0x4f45f9..0x4f46c4 (0x00544ea0/a4), MOV CL,[0x5ba2dc] @0x4f441d, MOV byte
// [0x558e88],1 @0x4f43be/0x4f43f3/0x4f4407.

#define CLODThresholdTable_SetQualityPreset RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x004d47d0) // sites PUSH 1 arg + ECX=0x5be1b8, no ADD ESP -> RET 4; stores the preset at [ECX+0]
#define Fortress_RebuildAllActiveMeshes     RE_FUNC(void (__cdecl *)(void), 0x00430a40)                             // 0x4f4413, no args/no ADD ESP
#define GroundTileMap_SetRenderMode        RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint32_t, uint32_t, int32_t), 0x0045fe70) // RET 0xc: PUSH mode/groundArg/d3d2 (0x4f444f-0x4f4452), ECX=0x5e2308
#define Render_RebuildAllFortressAndObjectLighting RE_FUNC(void (__cdecl *)(void), 0x004d0bd0)                      // 0x4f452e/0x4f4579

// resolution.cpp (kept there; the override below replaces its old RE_WRAP)
extern int Res_ForcedWidth();
extern int Res_ForcedHeight();

// 0x004f43a0: GameOptions_ApplyToEngineGlobals (sig 83ec0c5355 = SUB ESP,0xc /
// PUSH EBX / PUSH EBP). thiscall(ECX = this = g_Options 0x5ef048), RET 0
// (0x4f46fa, plain RET). Applies the loaded config to the engine's render/
// world globals and (0x4f46d2) to the input remap tables. Branch structure
// and every store re-read against decomp/strat_all.asm 0x4f43a0..0x4f46fa
// THIS session. The M039 reply had the game-mode-8 test inverted; the asm at
// 0x4f442e is SETNZ AL (mode != 8) / DEC EAX (0 -> -1 mask) / AND EAX,ECX,
// i.e. groundArg = (mode == 8) ? [0x5fd490] : 0 (display_map.md §10 agrees).
void __attribute__((thiscall)) GameOptions_ApplyToEngineGlobals(Options *self)
{
    // ---- sound_quality (+0x128) -> LOD/quality preset table 0x5be1b8 ------
    // all four paths set the mesh-detail byte first, then call 0x4d47d0;
    // preset 0/1 for quality 1/2; quality 0 additionally rebuilds meshes;
    // out-of-range quality: preset 0 AND self-heal sound_quality = 1 (0x4f43d7).
    g_MeshDetailFlag_558e88 = 1;                  // 0x4f43be/0x4f43f3/0x4f4407
    switch (self->sound_quality) {
    case 0:                                       // 0x4f4401
        CLODThresholdTable_SetQualityPreset(g_LODTableInstance, 2);
        Fortress_RebuildAllActiveMeshes();        // 0x4f4413
        break;
    case 1:                                       // 0x4f43ed
        CLODThresholdTable_SetQualityPreset(g_LODTableInstance, 0);
        break;
    case 2:                                       // 0x4f43df
        CLODThresholdTable_SetQualityPreset(g_LODTableInstance, 1);
        break;
    default:                                      // 0x4f43c7 (>2 or negative)
        CLODThresholdTable_SetQualityPreset(g_LODTableInstance, 0);
        self->sound_quality = 1;                  // 0x4f43d7
        break;
    }

    // ---- shadows (+0x130) -> ground-tile render mode + fog + weather ------
    // groundArg (3rd stack arg of 0x45fe70): g_pRenderContext_5fd490 only in game mode 8,
    // else 0 (0x4f441d-0x4f4432).
    uint32_t groundArg = (g_GameMode_5ba2dc == 8)
                             ? (uint32_t)(uintptr_t)g_pRenderContext_5fd490   // [0x005fd490] sky.h
                             : 0;
    uint32_t d3d2 = (uint32_t)(uintptr_t)g_pWorldParam_5fd484;                   // [0x005fd484] sky.h
    switch (self->shadows) {
    default:                                      // >= 2 or negative (0x4f4449)
        GroundTileMap_SetRenderMode(g_GroundTileMapInstance, d3d2, groundArg, 0);
        g_FogModeGlobal = 2;                      // 0x4f4475
        CFogTableManager_SetFogParametersIfChanged(
            g_FogTableManager_5be600, g_FogMode_00566d18,
            g_FogStart_00566d0c, g_FogEnd_00566d10);              // 0x4f447b
        if (g_ActiveWeatherSystem_5e0a44 != NULL) {      // 0x4f4480-0x4f44a1
            g_ActiveWeatherSystem_5e0a44->enabled = 1;   // 0x4f448d [EAX+4]
            if (g_pCameraController_5bde80 != NULL && *(void **)g_pCameraController_5bde80 != NULL) {
                float *fort = *(float **)g_pCameraController_5bde80;
                float pos[3] = { fort[0x1fc / 4], g_DefaultWeatherCamY_589a84,
                                 fort[0x200 / 4] };               // 0x4f44af/0x4f44a7/0x4f44bd
                void **vtbl = *(void ***)g_ActiveWeatherSystem_5e0a44;
                ((void (__attribute__((thiscall)) *)(CWeatherParticleSystem *,
                        float *, float *))vtbl[2])(              // CALL [EDX+8] 0x4f44d9
                            g_ActiveWeatherSystem_5e0a44, &g_ViewMat_00558e08, pos);
            }
        }
        break;
    case 1:                                       // 0x4f44e1
        if (g_IsSoftwareRenderer_5fdc74 != 0) {          // [0x005fdc74] sky.h
            GroundTileMap_SetRenderMode(g_GroundTileMapInstance, d3d2, groundArg, 0);
            g_FogModeGlobal = 2;                  // 0x4f44fe
        } else {
            GroundTileMap_SetRenderMode(g_GroundTileMapInstance, d3d2, groundArg, 1);
            g_FogModeGlobal = 1;                  // 0x4f4513
        }
        CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600, 0, -1.0f, -1.0f); // 0x4f4519 (0xbf800000 x2 + 0)
        Render_RebuildAllFortressAndObjectLighting();            // 0x4f452e
        if (g_ActiveWeatherSystem_5e0a44 != NULL)
            g_ActiveWeatherSystem_5e0a44->enabled = 0;   // 0x4f4587 [EAX+4]
        break;
    case 0:                                       // 0x4f453e
        GroundTileMap_SetRenderMode(g_GroundTileMapInstance, d3d2, groundArg, 2);
        g_FogModeGlobal = (g_IsSoftwareRenderer_5fdc74 != 0) ? 2 : 1;   // SETNZ/INC 0x4f4556-0x4f4568
        CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600, 0, -1.0f, -1.0f); // 0x4f456e
        Render_RebuildAllFortressAndObjectLighting();            // 0x4f4579
        if (g_ActiveWeatherSystem_5e0a44 != NULL)
            g_ActiveWeatherSystem_5e0a44->enabled = 0;   // 0x4f4587
        break;
    }

    // ---- unknown_12c (+0x12C) -> texture filtering [0x574b70] -------------
    if (self->unknown_12c == 1)      g_FilteringEnabled = 1;     // 0x4f4597
    else if (self->unknown_12c == 0) g_FilteringEnabled = 0;     // 0x4f459f
    // other values: unchanged (0x4f4595 JNZ)

    // ---- color_depth (+0x134) -> bits per pixel [0x5749b0] ----------------
    if (self->color_depth == 1)      g_TextureDepthBits = 16;    // 0x4f45b7
    else if (self->color_depth == 0) g_TextureDepthBits = 8;     // 0x4f45bf

    // ---- resolution (+0x13C) -> viewport + low-res target + doubling ------
    // jump table [EAX*4+0x4f46fc] after CMP EAX,4 / JA (0x4f45d2): values >4
    // AND negatives (unsigned compare) skip the whole switch.
    switch (self->resolution) {
    case 0:                                       // 0x4f45df
        g_ViewportWidth_5749a8= 640;  g_ViewportHeight = 480;
        g_UseLowResRenderTarget = 1;              // 0x4f45f3
        g_544ea0 = 2;  g_544ea4 = 2;              // 0x4f45f9/0x4f45ff (pixel doubling 2x2)
        break;
    case 1:                                       // 0x4f4607
        g_ViewportWidth_5749a8= 640;  g_ViewportHeight = 480;
        g_UseLowResRenderTarget = 1;              // 0x4f461b
        g_544ea0 = 2;  g_544ea4 = 1;              // 0x4f4621 / 0x4f4675
        break;
    case 2:                                       // 0x4f4629
        g_ViewportWidth_5749a8= 640;  g_ViewportHeight = 480;
        g_UseLowResRenderTarget = 0;              // 0x4f4669
        g_544ea0 = 1;  g_544ea4 = 1;              // 0x4f466f / 0x4f4675
        break;
    case 3:                                       // 0x4f463f
        g_ViewportWidth_5749a8= 800;  g_ViewportHeight = 600;
        g_UseLowResRenderTarget = 0;
        g_544ea0 = 1;  g_544ea4 = 1;
        break;
    case 4:                                       // 0x4f4655
        g_ViewportWidth_5749a8= 1024; g_ViewportHeight = 768;
        g_UseLowResRenderTarget = 0;
        g_544ea0 = 1;  g_544ea4 = 1;
        break;
    default:
        break;                                    // 0x4f467b (JA tail)
    }

    // ---- unknown_138 (+0x138) -> [0x574b74] -------------------------------
    if (self->unknown_138 == 1)      g_Accel3DEnabled = 1;       // 0x4f4688
    else if (self->unknown_138 == 0) g_Accel3DEnabled = 0;       // 0x4f4690

    // ---- screen_mode (+0x140) ---------------------------------------------
    if (self->screen_mode == 0) {                 // 0x4f46cc
        g_RenderFlag78 = 1;
    } else if (self->screen_mode > 0 && self->screen_mode <= 2) { // 0x4f46a0/0x4f46a4 gate
        g_TextureDepthBits = 16;                  // 0x4f46a6
        g_RenderFlag78 = 0;                       // 0x4f46ac
        g_Accel3DEnabled = 0;                     // 0x4f46b2
        g_UseLowResRenderTarget = 0;              // 0x4f46b8
        g_544ea0 = 1;  g_544ea4 = 1;              // 0x4f46be/0x4f46c4
    }                                             // negative or >2: unchanged

    // ---- input: keymap -> DirectInput remap table, mouse-invert byte ------
    memcpy(g_ActiveKeymap, self->keymap, 0x100); // REP MOVSD 0x40 dwords 0x4f46d2-0x4f46e1 (input.h g_KeyRemapTable)
    g_JoystickInputObj = (uint8_t)(self->unknown_150 != 0); // 0x4f46e9 MOV byte [0x5eee30]
        // 0x4f46e3-0x4f46f1; menu.cpp g_JoystickInputObj (CJoystickInput) +0x00

    // ---- Remaster addition (replaces the wrapper hook that lived in
    // resolution.cpp until this session): STRAT_RES / modern_patch.ini force.
    // Runs after every original store, exactly like the old wrapper-after pass.
    int forcedW = Res_ForcedWidth();
    if (forcedW) {
        g_ViewportWidth_5749a8= forcedW;
        g_ViewportHeight = Res_ForcedHeight();
        g_544ea0 = 1;                             // no pixel doubling
        g_544ea4 = 1;
        g_UseLowResRenderTarget = 0;              // no separate low-res render target
    }
}
RE_REPLACE_SIG(0x004f43a0, GameOptions_ApplyToEngineGlobals, "options", "83ec0c5355");

// 0x004f4f40: GameOptions_InitDefaultsInternal (sig 53568bd157 = PUSH EBX /
// PUSH ESI / MOV EDX,ECX / PUSH EDI). thiscall(ECX = Options*), RET 0.
// Second factory-defaults factory, near-duplicate of the rebuilt
// Options::SetDefaults (0x004f42b0 above): same values, but the keymap fill is
// inlined (no 0x4f42a0 call) and the +0x148/+0x14C reset is conditional on the
// PREVIOUS +0x14C (read before the stores). Its original call sites (0x4f4aa0
// body) are inside functions already replaced in this TU, so this hook exists
// for coverage of any not-yet-rebuilt caller; label: asm-checked, builds, not
// separately run in game.
void __attribute__((thiscall)) GameOptions_InitDefaultsInternal(Options *self)
{
    uint32_t prev_14c = self->unknown_14c;        // read before the stores below
    self->version = 1.6f;
    self->size = sizeof(Options);
    memcpy(self->profile_name, "Default Settings", 17); // 0x4f4f5f/0x4f4f81: rep movsbs strlen+1 (17)
    self->val1 = 7;
    self->val2 = 7;
    self->val3 = 5;
    for (int i = 0; i < 256; ++i)                 // keymap filled inline
        self->keymap[i] = (uint8_t)i;
    self->unknown_150 = 1;
    self->sound_quality = 1;
    self->color_depth = 1;
    self->shadows = 2;
    self->unknown_12c = 0;
    self->unknown_138 = 0;
    self->resolution = 2;
    self->screen_mode = 0;
    self->unknown_144 = 8;
    if (prev_14c == 0) {                          // conditional reset (differs from 0x4f42b0)
        self->unknown_148 = 0;
        self->unknown_14c = 0;
    }
}
RE_REPLACE_SIG(0x004f4f40, GameOptions_InitDefaultsInternal, "options", "53568bd157");

// 0x004f5020: GameOptions_InitDefaultGraphicsSettings (sig ba02000000 =
// MOV EDX,2 - the shadows default through EDX). thiscall(ECX = Options*),
// RET 0. Graphics-only subset of GameOptions_InitDefaultsInternal (no
// version/size/name/keymap/val1-3/+0x150). Its two original call sites
// (0x4f4932/0x4f49c9) are inside the already-replaced Options::Load
// (0x004f4870), so the hook is installed for coverage; label: asm-checked,
// builds, not separately run in game.
void __attribute__((thiscall)) GameOptions_InitDefaultGraphicsSettings(Options *self)
{
    uint32_t prev_14c = self->unknown_14c;
    self->shadows = 2;
    self->resolution = 2;
    self->sound_quality = 1;
    self->unknown_12c = 0;
    self->color_depth = 1;
    self->unknown_138 = 0;
    self->screen_mode = 0;
    self->unknown_144 = 8;
    if (prev_14c == 0) {
        self->unknown_148 = 0;
        self->unknown_14c = 0;
    }
}
RE_REPLACE_SIG(0x004f5020, GameOptions_InitDefaultGraphicsSettings, "options", "ba02000000");
