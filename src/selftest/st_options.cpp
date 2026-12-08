// Differential self-tests for the options/keymap code (src/game/options.cpp). See src/core/selftest.h.
// T8 chunk 1 (session 232). Prototypes match the RE_REPLACE declarations in options.cpp
// (all __thiscall; SetDefaults/OptionsMenuState_Constructor return EAX = self).
#include "../core/selftest.h"
#include "../game/options.h"
#include "../data/globals.h" // g_pFileManager_5eaec0 for the M138a mock VFS

// 0x004f40a0: OptionsMenuState_Constructor: thiscall(ECX = this), RET 0, returns
// self (options.cpp:291-323). Zeroes state byte +0x01 and runs the two
// CSpriteSurface ctors (0x00502ef0: zeroes 15 dwords, heap-free) at +0x08 and +0x44.
// The self buffer is filled random; the ctor must zero exactly +0x01, +0x08..+0x44
// and +0x44..+0x80, leaving +0x00 and +0x02..+0x07 untouched.
typedef void *(__attribute__((thiscall)) *OptionsMenuStateCtor_t)(void *);
RE_SELFTEST(0x004f40a0, "OptionsMenuState_Constructor", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x80);
    st.fill(self, 0x80);
    st.ret(st.call<OptionsMenuStateCtor_t>(self));
}

// 0x004f42a0: Hook_Keymap_InitDefault: thiscall(ECX = keymap), void.
// Fills keymap[i] = i for 256 entries (options.cpp:139-146).
typedef void (__attribute__((thiscall)) *KeymapInitDefault_t)(uint8_t *);
RE_SELFTEST(0x004f42a0, "Hook_Keymap_InitDefault", 100)
{
    uint8_t *km = (uint8_t *)st.buf(0, 256);
    st.fill(km, 256);
    st.call<KeymapInitDefault_t>(km);
}

// 0x004f42b0: Hook_Options_SetDefaults: thiscall(ECX = this), returns EAX = this
// (0x4f4398). Stores version 1.6f, size 0x154, "Default Settings" (17 bytes),
// val1=7 val2=7 val3=5, identity keymap, and the +0x128..+0x150 defaults
// (options.cpp:150-171). Random self covers the untouched tail of profile_name.
typedef void *(__attribute__((thiscall)) *OptionsSetDefaults_t)(void *);
RE_SELFTEST(0x004f42b0, "Hook_Options_SetDefaults", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, sizeof(Options));
    st.fill(self, sizeof(Options));
    st.ret(st.call<OptionsSetDefaults_t>(self));
}

// 0x004f4710: Hook_Options_SetCurrentSettingsName: thiscall(ECX = this), void.
// memcpy(profile_name, "Current Settings", 17) only - no memset (options.cpp:175-179).
typedef void (__attribute__((thiscall)) *OptionsSetCurName_t)(void *);
RE_SELFTEST(0x004f4710, "Hook_Options_SetCurrentSettingsName", 100)
{
    uint8_t *self = (uint8_t *)st.buf(0, sizeof(Options));
    st.fill(self, sizeof(Options));
    st.call<OptionsSetCurName_t>(self);
}

// 0x004f4f40: GameOptions_InitDefaultsInternal: thiscall(ECX = Options*), RET 0.
// Near-duplicate of SetDefaults (values identical, keymap inline) but the
// +0x148/+0x14C reset is conditional on the PREVIOUS +0x14C, read before the
// stores (options.cpp:533-557). Random self exercises both branches.
typedef void (__attribute__((thiscall)) *GameOptionsInitDefaults_t)(void *);
RE_SELFTEST(0x004f4f40, "GameOptions_InitDefaultsInternal", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, sizeof(Options));
    st.fill(self, sizeof(Options));
    st.call<GameOptionsInitDefaults_t>(self);
}

// 0x004f5020: GameOptions_InitDefaultGraphicsSettings: thiscall(ECX = Options*), RET 0.
// Graphics-only subset (no version/size/name/keymap/val/+0x150), same conditional
// +0x148/+0x14C reset (options.cpp:567-582).
typedef void (__attribute__((thiscall)) *GameOptionsInitGraphics_t)(void *);
// 140z-V5b (session 543): st.fill makes [self+0x14c] a random dword, so `CMP EDX,EAX /
// JNZ 0x004f5079` (0x004f5043/0x004f506b) almost never fell through and the block
// 0x004f506d-0x004f5073 (reset +0x148 and +0x14c to 0) was the unreached 3rd of 3. Half the
// cases pin that field to 0 now; the two stores it guards are inside the compared buffer.
RE_SELFTEST(0x004f5020, "GameOptions_InitDefaultGraphicsSettings", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, sizeof(Options));
    st.fill(self, sizeof(Options));
    if (st.range(0, 1) == 0) {
        *(uint32_t *)(self + 0x14c) = 0;   // -> 0x004f506d leg
    }
    st.call<GameOptionsInitGraphics_t>(self);
}

// ==================== M138a (session 449): the three Options loaders ========
// Mock-VFS fixture driving the REAL original VFS trio in the self-test process
// (hooks are not installed there, so both sides call the intact 1998 code at
// 0x004dbcf0 / 0x004de290 / 0x004dbd80). Call-shape facts read from
// decomp/strat_all.asm via asm.py THIS session:
//  * VFS_Open 0x004dbcf0: thiscall ECX = manager + 4 stack args (path, mode,
//    srcFile, line), RET 0x10 (004dbd29 c2 1000). It PUSHes (line,src,mode,path)
//    and CALLs [mgr->vtable + 0x14] (004dbd0b ff 5014) with no stack adjust
//    after -> the callee cleans 0x10 (our StOpt_OpenStub). The result is stored
//    into the line-arg slot (004dbd10 MOV [ESP+0x14],EAX); if non-NULL the
//    openFiles list at mgr+0x04 (004dbd16 MOV EAX,[ESI+0x4] / 004dbd19 LEA
//    ECX,[ESI+0x4]) is entered through ITS vtable slot +0x0c (004dbd21 CALL
//    [EAX+0xc]) with one pushed arg &result and no adjust after -> callee
//    cleans 4 (StOpt_AddStub, which leaves *ppResult alone, as VFS_Open re-reads
//    the slot at 004dbd24).
//  * the loaders read through the stream vtable slot +0x20 (004f4a0a /
//    004f4b19 / 004f4dd9 `ff 5x20`: thiscall ECX = stream, pushed
//    (buffer, 1, 0x154), no adjust after -> RET 0xc, EAX = bytes).
//  * VFS_NotifyRead 0x004de290 (004f4a13 CALL): fastcall ECX = stream, EDX =
//    count; it walks the 4 listener slots 0x005e94d8..0x005e94e8, all zero in
//    the never-initialised self-test process, so its body only returns.
//  * VFS_Close 0x004dbd80: 004dbdb6 CMP dword [EAX+0x4],0 -> openFiles.unk_04
//    == 0 leaves the iterator UNREGISTERED (no Mem_Alloc at 004dbdd0), the
//    empty list (head [mgr+0x14]=0) makes IterReset 0x004dea60 set atEol, the
//    search loop 004dbe21 is skipped (index == -1 at 004dbe15/004dbe1f), the
//    found-cleanup 004dbe4c is skipped, then the stream's vtable slot +0x00 is
//    called (004dbe55-004dbe59: MOV EAX,[stream], PUSH 1, CALL [EAX] with no
//    stack adjust at 004dbe5b -> thiscall RET 4 = StOpt_DtorStub) and the
//    caller's handle slot is zeroed (004dbe5f MOV [ESI],EDI).
//  * strings (Ghidra read_memory 0x0056c6d0 len 0x420 this session):
//    0x0056c6d0 "Current.str", 0x0056c9ec "Default Settings", 0x0056ca14
//    "Default.str", 0x0056ca20 "C:\strat\strat\esource\options.cpp".
// The manager uses the asm-checked layouts of src/game/vfs.h (CFileManager
// vtable +0x00 / openFiles +0x04, CObserverList vtable +0x00, unk_04 +0x04,
// count +0x08, iteratorsHead +0x0c, head +0x10, tail +0x14; CVirtualFile +0x00
// vtable, +0x04 filename). The two dwords at fx+0x2c/0x30 are fixture fields
// only StOpt_OpenStub reads (past the real 0x2c-byte manager). Every fixture
// byte sits in a compared st.buf, so a rogue store shows up as a FAIL.
// Fixture carve of the 0x100-byte fx slot:
//   +0x00 manager (+0x2c) | +0x2c stream-C | +0x30 stream-D
//   +0x40 manager vtable (6 slots)          | +0x58 openFiles vtable (4 slots)
//   +0x68 stream "Current" (0x20)           | +0x88 stream "Default" (0x20)
//   +0xa8 stream-C vtable (9 slots, +0x20 read) | +0xd0 stream-D vtable
//   +0xf8 shared fake filename bytes ("m")
struct StOpt_Stream {
    void       *vtable;       // +0x00 CVirtualFile::vtable
    char       *filename;     // +0x04
    char       *mode;         // +0x08
    char       *subMode;      // +0x0c
    char       *sourceFile;   // +0x10
    int32_t     sourceLine;   // +0x14
    const uint8_t *image;     // +0x18 fixture: bytes the Read stub serves
    int32_t      imageLen;    // +0x1c fixture: bytes available (0 -> empty file)
};

// manager vtable +0x14 OpenFile4 stand-in (thiscall, 4 stack args, RET 0x10)
static void *__attribute__((thiscall)) StOpt_OpenStub(void *self, const char *path,
                                                      const char *mode, const char *srcFile, int line)
{
    (void)mode; (void)srcFile; (void)line;
    uint8_t *mgr = (uint8_t *)self;
    if (path && path[0] == 'C')          // "Current.str" (0x0056c6d0 / rebuilt literal)
        return *(void **)(mgr + 0x2c);
    return *(void **)(mgr + 0x30);       // "Default.str" (0x0056ca14)
}

// openFiles vtable +0x0c add stand-in (thiscall, 1 stack arg, RET 4): leave r
// exactly as VFS_Open stored it (004dbd24 re-reads the same slot).
static void __attribute__((thiscall)) StOpt_AddStub(void *self, void **ppResult)
{
    (void)self; (void)ppResult;
}

// stream vtable +0x20 Read (thiscall: ECX = stream, pushed buf/elem/count,
// RET 0xc): serve min(requested, imageLen) bytes, return the count.
static int __attribute__((thiscall)) StOpt_ReadStub(void *self, void *buf, int elemSize, int count)
{
    StOpt_Stream *s = (StOpt_Stream *)self;
    int n = elemSize * count;
    if (n > s->imageLen) n = s->imageLen;
    if (n > 0) memcpy(buf, s->image, (size_t)n);
    return n;
}

// stream vtable +0x00 scalar deleting dtor (thiscall, PUSH 1, RET 4): the mock
// is an st.buf, nothing to free.
static void __attribute__((thiscall)) StOpt_DtorStub(void *self, int deleteFlag)
{
    (void)self; (void)deleteFlag;
}

static void StOpt_PutF(uint8_t *p, float v)   { memcpy(p, &v, 4); }    // no float aliasing
static void StOpt_PutU32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

// Fill one 340-byte file image and set the gate fields. gk: 0 valid, 1 bad
// version, 2 bad size, 3 both bad, 4 NaN version (004f4a26-004f4a36 /
// 004f4b35-004f4b45 / 004f4df5-004f4e05: FCOMP C3 is equal-OR-unordered, so a
// NaN version ACCEPTS the file - a plain C float == would reject it).
static void StOpt_ImageCase(re_st_ctx &st, uint8_t *img, int gk)
{
    st.fill(img, sizeof(Options));
    if (gk == 0 || gk == 2)      StOpt_PutF(img, 1.6f);
    else if (gk == 1 || gk == 3) StOpt_PutF(img, (float)st.range(2, 9) + 0.375f);
    else                         { uint32_t q = 0x7fc00000u; StOpt_PutU32(img, q); }
    if (gk == 0 || gk == 1)      StOpt_PutU32(img + 4, sizeof(Options));
    else                         StOpt_PutU32(img + 4, (uint32_t)sizeof(Options) + st.range(1, 4));
}

static void StOpt_StreamInit(uint8_t *fx, uint32_t soff, uint32_t voff,
                             const uint8_t *img, int len, int open)
{
    StOpt_Stream *s = (StOpt_Stream *)(fx + soff);
    s->vtable = (void *)(fx + voff);
    ((void **)(fx + voff))[0] = (void *)&StOpt_DtorStub;        // vtable +0x00 (VFS_Close)
    ((void **)(fx + voff))[0x20 / 4] = (void *)&StOpt_ReadStub; // vtable +0x20 (004f4a0a)
    s->filename = (char *)(fx + 0xf8);
    s->mode = s->filename;
    s->subMode = s->filename;
    s->sourceFile = s->filename;
    s->sourceLine = 0;
    s->image = img;
    s->imageLen = open ? len : 0;
    *(void **)(fx + (soff == 0x68 ? 0x2c : 0x30)) = open ? (void *)s : (void *)0;
}

static void StOpt_MockSetup(uint8_t *fx, const uint8_t *imgCur, int lenCur, int openCur,
                            const uint8_t *imgDef, int lenDef, int openDef)
{
    memset(fx, 0, 0x100);
    fx[0xf8] = 'm';                                           // fake filename bytes
    *(void **)(fx + 0x00) = (void *)(fx + 0x40);              // manager vtable +0x00
    ((void **)(fx + 0x40))[0x14 / 4] = (void *)&StOpt_OpenStub; // OpenFile4 (004dbd0b)
    *(void **)(fx + 0x04) = (void *)(fx + 0x58);              // openFiles.vtable (004dbd16)
    ((void **)(fx + 0x58))[0x0c / 4] = (void *)&StOpt_AddStub;   // list add (004dbd21)
    // openFiles.unk_04/count/head/tail/iteratorsHead stay 0: VFS_Close takes the
    // unregistered empty-list path (no heap, atEol straight away).
    StOpt_StreamInit(fx, 0x68, 0xa8, imgCur, lenCur, openCur);
    StOpt_StreamInit(fx, 0x88, 0xd0, imgDef, lenDef, openDef);
    g_pFileManager_5eaec0 = (void *)fx;                       // 004f49e5 MOV ECX,[0x005eaec0]
}

// 0x004f4870: Options::Load: thiscall(ECX = this, arg1 = filename), RET 0x4,
// returns EAX = 1 on the loaded-and-gated path (options.cpp, M138a rewrite).
// Read sizes are only ever FULL (0x154) or NONE: the original's stack buffers
// keep pattern bytes at +0x148/+0x14C and profile_name[17..19] (the inline
// prefill never writes them), and a 1..339-byte read would copy those
// stack-pattern-dependent bytes into `this` - the harness would report UNINIT
// and the rebuilt C pins them to 0 (options.cpp Load comment), so a short read
// is not a valid comparison for THIS function. LoadCurrentOrDefault/LoadDefault
// below DO pin their buffers (004f4b96/004f4bb0 zero +0x148/+0x14C before the
// 0x004f4f40 call), so there a full read is what keeps the name-tail bytes out.
typedef int (__attribute__((thiscall)) *OptionsLoadFn)(void *, const char *);
RE_SELFTEST(0x004f4870, "Options::Load", 240)
{
    Options *self = (Options *)st.buf(0, sizeof(Options));
    uint8_t *fx   = (uint8_t *)st.buf(1, 0x100);
    uint8_t *img  = (uint8_t *)st.buf(2, sizeof(Options));
    st.fill(self, sizeof(Options));
    StOpt_ImageCase(st, img, (int)st.range(0, 4));
    int openOk   = (int)st.range(0, 1);
    int readFull = (int)st.range(0, 1);
    StOpt_MockSetup(fx, img, readFull ? (int)sizeof(Options) : 0, openOk, 0, 0, 0);
    st.ret(st.call<OptionsLoadFn>(self, "Current.str"));
}

// 0x004f4aa0: Options::LoadCurrentOrDefault: thiscall(ECX = this), RET 0.
// Attempts Current.str then Default.str through buffers prefilled by
// GameOptions_InitDefaultsInternal 0x004f4f40 (004f4ac3/004f4ada and
// 004f4bab/004f4bc2 - +0x148/+0x14C explicitly zeroed first at 004f4b9d/
// 004f4ba4), and on total failure runs the inlined 0x004f4f40 tail 004f4c7e-
// 004f4d4e on `this`: the conditional reset 004f4d10 MOV EAX,[EBX+0x14c] /
// 004f4d16 CMP EAX,ECX / 004f4d40 JNZ keeps +0x148/+0x14C when the PREVIOUS
// +0x14C is non-zero. The st.fill'ed `this` covers both branches; half the
// cases pin +0x14C to 0 explicitly so the reset branch is not luck-dependent.
typedef void (__attribute__((thiscall)) *OptionsNoArgFn)(void *);
RE_SELFTEST(0x004f4aa0, "Options::LoadCurrentOrDefault", 240)
{
    Options *self = (Options *)st.buf(0, sizeof(Options));
    uint8_t *fx   = (uint8_t *)st.buf(1, 0x100);
    uint8_t *cur  = (uint8_t *)st.buf(2, sizeof(Options));
    uint8_t *def  = (uint8_t *)st.buf(3, sizeof(Options));
    st.fill(self, sizeof(Options));
    if (st.range(0, 1)) StOpt_PutU32((uint8_t *)self + 0x14c, 0);
    StOpt_ImageCase(st, cur, (int)st.range(0, 4));
    StOpt_ImageCase(st, def, (int)st.range(0, 4));
    StOpt_MockSetup(fx, cur, st.range(0, 1) ? (int)sizeof(Options) : 0, (int)st.range(0, 1),
                       def, st.range(0, 1) ? (int)sizeof(Options) : 0, (int)st.range(0, 1));
    st.call<OptionsNoArgFn>(self);
}

// 0x004f4d60: Options::LoadDefault: thiscall(ECX = this), RET 0. Single attempt
// on Default.str (open at 004f4db4 PUSH 0x0056ca14), same buffers via 0x004f4f40
// (004f4d83/004f4d9a), and on failure the inlined 0x004f4f40 tail 004f4e56-
// 004f4f26 on `this` (conditional reset 004f4ee8/004f4eee/004f4f18).
RE_SELFTEST(0x004f4d60, "Options::LoadDefault", 240)
{
    Options *self = (Options *)st.buf(0, sizeof(Options));
    uint8_t *fx   = (uint8_t *)st.buf(1, 0x100);
    uint8_t *def  = (uint8_t *)st.buf(2, sizeof(Options));
    st.fill(self, sizeof(Options));
    if (st.range(0, 1)) StOpt_PutU32((uint8_t *)self + 0x14c, 0);
    StOpt_ImageCase(st, def, (int)st.range(0, 4));
    StOpt_MockSetup(fx, 0, 0, 0, def, st.range(0, 1) ? (int)sizeof(Options) : 0, (int)st.range(0, 1));
    st.call<OptionsNoArgFn>(self);
}
