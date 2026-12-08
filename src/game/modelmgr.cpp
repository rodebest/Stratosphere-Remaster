// Stratosphere rebuild - Milestone I12 chunk 1: the M027 model-manager functions.
// Status: asm-checked (every body below was re-read from decomp/strat_all.asm with
// tools/scripts/asm.py in the 2026-10-28 session), builds, NOT run in game.
//
// All 20 functions of Modelmgr.cpp (0x004ce200..0x004cfe60) are rebuilt here;
// the shared types live in src/game/modelmgr.h. Chunk 2 (2026-10-28 session, every
// body re-read from the asm) added SaveFile 0x004cef00, BuildCacheName 0x004ceff0,
// CacheSaveRecords 0x004cf200, CacheLoadMesh 0x004cf330, CacheSaveArray 0x004cf5e0,
// CacheLoadArray 0x004cf750, ReadFixedVertices 0x004cfa50, BuildGrayPalette 0x004cfe60.
//
//  - Cache writers keep the 1998 "continue the loop after ok became 0" shape (only the
//    writes are skipped), CacheLoadMesh stores the NULL malloc result into *out_records,
//    and ReadFixedVertices aborts (without Unlock) when lpData+dwVertexOffset is NULL.
// 1998 behaviour kept on purpose (marked again at each site):
//  - The entry-address quirk: a NULL container or an index >= nCount hands back a NULL
//    entry that the caller still dereferences (0x004ce2c7, 0x004ce871, 0x004ce924) -
//    the original faults there.
//  - AddRecord: strncpy(dst, src, 0x1f) leaves name[0x1f] uninitialised; the fresh
//    clone's field initialisation is overwritten straight away by a 0x3f-dword copy of
//    the source; the insert position is nCount, so the memmove shift it emits is dead
//    code; a failed realloc returns 1 and leaks the clone; a failed buffer malloc stores
//    NULL while the matching count stays non-zero.
//  - Destroy releases the container even when init_flag == 0.
//  - LoadAll/LoadP3/LoadM3 test directory[0] twice; FileToModel deletes the file when the
//    magic is wrong but not when a later read fails.
// Known deviation: the 1998 stack buffers cannot be sized exactly from the asm frame
// slots (tailBuf/nameBuf 0x10 B, fullPath 0x78..0x8c B), so the locals here are
// 0x10/0x100. A long name+id still overruns the tail buffer, but not into a neighbour
// at a fixed offset.
#include "modelmgr.h"
#include <string.h>
#include <math.h>
#include "../data/globals.h"
#include "x87.h" // ld locals + x87_fsqrt for Modelmgr_AddRecord (F5/A967a)

// ---------------------------------------------------------------------------
// External callees. Calling conventions from the call sites in decomp/strat_all.asm
// (callee "RET n" or caller "ADD ESP,n" read this session; address of the CALL quoted).
// ---------------------------------------------------------------------------
#ifndef CRT_malloc // (msound.h defines the same token for 0x005230f0)
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#endif
// 0x005231c0/0x00527ee0/0x00528220/0x0052a470/0x005373c0: CRT thunks inside strat.exe.
#define CRT_realloc crt_realloc  // M124i bridge (was RE_FUNC at 0x005231c0)  // // ADD ESP,8 @0x004ce677
#define CRT_memmove crt_memmove  // M124i bridge (was RE_FUNC at 0x00527ee0)  // // ADD ESP,0xc @0x004ce6d5
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)  // // ADD ESP,0xc @0x004ce3e9
#define CRT_stricmp crt_stricmp  // M124i bridge (was RE_FUNC at 0x0052a470)  // // ADD ESP,8 @0x004ce5ec, 0x004ce881
#define CRT_itoa crt_itoa  // M124i bridge (was RE_FUNC at 0x005373c0)  // // ADD ESP,0xc @0x004ce9a7
// 0x00528780: delete wrapper - Ghidra shows DeleteFileA + GetLastError, returns -1 on
// failure. Called with PUSH name / ADD ESP,4 @0x004ceee8.
#define CRT_remove crt_unlink  // M124i bridge (was RE_FUNC at 0x00528780)

// CDynArray element lookup: ECX=array, EDX=index, no stack args (0x004ce5d1, 0x004ce70f).
#define CDynArray_GetElementPtr \
    RE_FUNC(ModelEntry *(__attribute__((fastcall)) *)(CDynArray *self, int32_t index), 0x004352b0)

#define ModelProto_Dtor \
    RE_FUNC(void (__attribute__((thiscall)) *)(ModelProto *self), 0x00450320)          // ECX, no ADD ESP @0x004ce616
#define MeshColliderBuilder_Ctor \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, uint32_t, uint32_t), 0x00461780) // RET 0x8 @0x004cebdb (terrain.cpp:2615)
#define LedgeBuilder_Ctor \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *mem, ModelProto *proto, int32_t arg2), 0x00464cb0) // RET 0x8 @0x004ced37
#define Model_Read \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *self, CVirtualFile *file), 0x00495650)           // RET 0x4 @0x004ceea4
#define ModelType2_Ctor \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *mem), 0x004970b0)                                // EAX=obj @0x004cee74
#define HF_BottomCtorDefault \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *mem), 0x004975c0)                                // EAX=obj @0x004cee92
#define C3DModelInstance_TransformVerticesToWorld \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *self), 0x004a2960)                                // ECX, no ADD ESP @0x004ce519, 0x004ceb15
#define VFS_Open \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was VFS_Open; RET 0x10 @0x004cea29, 0x004cedde
#define VFS_CloseFile \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80) // RET 0x4 @0x004cea41, 0x004cee4d
#define VFS_NotifyRead \
    RE_FUNC(void (__attribute__((fastcall)) *)(CVirtualFile *file, int32_t count), 0x004de290)         // no ADD ESP @0x004cee03
#define VFS_NotifyWrite \
    RE_FUNC(void (__attribute__((fastcall)) *)(CVirtualFile *file, int32_t count), 0x004de2c0)         // no ADD ESP @0x004cef52
#define Model_Write \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *self, CVirtualFile *file), 0x00495620)         // PUSH file, no ADD ESP @0x004cefbb -> callee RETs it

// CRT thunks inside strat.exe, used by the chunk-2 functions:
#define CRT_srand crt_srand  // M124i bridge (was RE_FUNC at 0x00528390)  // // PUSH seed @0x004cfaa2, CALL @0x004cfb42, ADD ESP,4 @0x004cfb49
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)  // // CALL @0x004cfc41/0x004cfc62/0x004cfc83, FILD result
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)  // // ADD ESP,0x14 @0x004cf1c0
#define CRT_ftol crt_ftol  // M124i bridge (was RE_FUNC at 0x005283d0)  // // (int) ST(0), called after FLD of the double

// The float constants and file-mode/format strings used below are named in
// src/data/globals.h (moved by the D1 task 2026-10-30: FLT_SCALE_10..FLT_255,
// g_ModelmgrSrcPath, g_CacheFmtP/g_CacheFmtM, and the "rb"/"wb" mode strings
// g_StrModeRb_5414a4/g_StrModeWb_5414cc - modelmgr used to call those two
// g_StrModeRb_5414a4/g_StrModeWb_5414cc; the Ghidra read_memory notes are there).

// The model/cache file magic: CMP dword [ESP+0xc],0x7ff474a @0x004cee11.
#define MODEL_FILE_MAGIC 0x07ff474au

// ---------------------------------------------------------------------------
// M027 chunk 2 prototypes. The six names the chunk-1 code calls were RE_FUNC stubs
// until their hooks landed in this session (LoadAll's call at 0x004cea6f is fastcall
// ECX=path, EDX=model with RET 0; LoadP3/LoadM3 call the cache writers with one/two
// stack args, RET 4/8 - all re-verified against the chunk-2 asm dumps below).
// ---------------------------------------------------------------------------
static int32_t __attribute__((fastcall)) Modelmgr_SaveFile(const char *path, void *model);
static int32_t __attribute__((fastcall)) Modelmgr_BuildCacheName(const float *m, char *outBuf,
                                                                 int32_t mode);
static int32_t __attribute__((fastcall)) Modelmgr_CacheSaveRecords(const char *path,
                                                                   const float *m,
                                                                   const void *records,
                                                                   const int32_t *pCount);
static int32_t __attribute__((fastcall)) Modelmgr_CacheLoadMesh(const char *path, const float *m,
                                                                void **ppRecords, int32_t *pCount);
static int32_t __attribute__((fastcall)) Modelmgr_CacheSaveArray(const char *path, const float *m,
                                                                 const ModelCacheArray *arr);
static int32_t __attribute__((fastcall)) Modelmgr_CacheLoadArray(const char *path, const float *m,
                                                                 ModelCacheArray *outArr);
static int32_t __attribute__((fastcall)) Modelmgr_ReadFixedVertices(
    void *execBuf, const float *m, uint32_t seed,
    float xMin, float xMax, float yMin, float yMax, float zMin, float zMax);
static uint32_t *__attribute__((fastcall)) Modelmgr_BuildGrayPalette(const float *lightDir,
                                                                     const float *normals,
                                                                     int32_t count,
                                                                     float valMin, float valMax);

// ---------------------------------------------------------------------------
// File-local helpers
// ---------------------------------------------------------------------------
typedef void (__attribute__((thiscall)) *DeletingDtorFn)(void *self, uint32_t flags);

// MSVC scalar deleting destructor: vtable slot +0x00 called with the flags pushed.
// Sites: 0x004ce2d2 (model), 0x004ce2e9 (render instance), 0x004ce721/0x004cec1a/
// 0x004ced88 (builder), 0x004ceeb3 (model load failure).
static void CallDeletingDtor(void *obj, uint32_t flags)
{
    void **vtbl = *(void ***)obj;
    ((DeletingDtorFn)vtbl[0])(obj, flags);
}

// CVirtualFile::Read (vtable slot +0x20, RET 0xc) plus the read accounting call the
// original makes after every read (0x004cedfa/0x004cee2b then 0x004dee03/0x004cee34).
static int32_t CallFileRead(CVirtualFile *file, void *dst, int32_t elemSize, int32_t count)
{
    int32_t res = file->vtable->Read(file, dst, elemSize, count);
    VFS_NotifyRead(file, res);
    return res;
}

// Twin of CallFileRead for the write path: CVirtualFile::Write (vtable slot +0x2c,
// call sites CALL dword ptr [EAX + 0x2c] at 0x004cef49/0x004cf247) plus the write
// accounting call at 0x004de2c0 after every write (0x004cef4e..0x004cef52).
static int32_t CallFileWrite(CVirtualFile *file, const void *src, int32_t elemSize, int32_t count)
{
    int32_t res = file->vtable->Write(file, src, elemSize, count);
    VFS_NotifyWrite(file, res);
    return res;
}

// Twin of the entry address computation the original inlines at 0x004ce2a3..0x004ce2c7
// (and again at 0x004ce851 and 0x004ce900): NULL container -> NULL, index < 0 ->
// nCount-1, index >= nCount -> NULL. The callers dereference the result either way.
static char *EntryAddrQuirk(CDynArray *arr, int32_t index)
{
    if (arr == 0)
        return 0;
    if (index < 0)
        index = arr->nCount - 1;
    else if (index >= arr->nCount)
        return 0;
    return (char *)arr->pData + (size_t)arr->nElemSize * (size_t)index;
}

// Read a field through a possibly-NULL entry pointer, the way the asm does
// (MOV ECX,[ESI+0x30] / CMP EBP,[EAX+0x20] with ESI/EAX == 0). The uintptr_t cast keeps
// the compiler from folding the NULL case away, so the rebuild faults like the original.
#define FIELD_AT(entry, off, type) (*(type *)(uintptr_t)((char *)(entry) + (off)))

// directory + (backslash if missing) + name, as the strcpy/append sequences at
// 0x004ce9c1..0x004ce9f2 (LoadAll) and 0x004ceb4d..0x004ceb9b (LoadP3/LoadM3) do.
static void JoinDirPath(char *outPath, const char *dir, const char *name)
{
    size_t dirLen = strlen(dir);

    strcpy(outPath, dir);
    if (outPath[dirLen - 1] != '\\')
        outPath[dirLen++] = '\\';
    strcpy(outPath + dirLen, name);
}

// ---------------------------------------------------------------------------
// 0x004ce200 - create the entry container (CRT_malloc 0x18 header + 0x1a0 element
// buffer, 8 entries of 0x34 bytes) and reset the manager. SIG "8b44240453".
// ---------------------------------------------------------------------------
static Modelmgr *__attribute__((thiscall)) Modelmgr_Init(Modelmgr *self, int32_t flag)
{
    CDynArray *container;
    void *base;

    self->init_flag = flag;                       // 0x004ce20b MOV [EDI],EAX
    container = (CDynArray *)CRT_malloc(0x18);    // 0x004ce20d
    if (container == 0) {
        container = 0;                            // 0x004ce21d
    } else {
        base = CRT_malloc(0x1a0);                 // 0x004ce226
        container->pData = base;                  // 0x004ce230 stores NULL on failure too
        if (base == 0) {
            Mem_Free(container);                // 0x004ce235
            container = 0;                        // 0x004ce23d
        } else {
            container->nCount = 0;                // 0x004ce246
            container->nElemSize = 0x34;          // 0x004ce249
            container->nCapacity = 8;             // 0x004ce250
            container->nGrowBy = 8;               // 0x004ce253
            container->bZeroInit = 0;             // 0x004ce256
        }
    }
    self->entries = container;                    // 0x004ce259
    self->loaded = 0;                             // 0x004ce25f
    self->directory[0] = 0;                       // 0x004ce265
    return self;                                  // 0x004ce268 MOV EAX,EDI
}
RE_REPLACE_SIG(0x004ce200, Modelmgr_Init, "modelmgr", "8b44240453");

// ---------------------------------------------------------------------------
// 0x004ce270 - release every entry (model object + proto sub-objects), then the
// container. The teardown at 0x004ce321 runs even when init_flag == 0.
// SIG "5153558be9".
// ---------------------------------------------------------------------------
static void __attribute__((thiscall)) Modelmgr_Destroy(Modelmgr *self)
{
    int32_t count;
    int32_t i;
    char *entry;
    void *model;
    ModelProto *proto;

    if (self->init_flag != 0) {                                     // 0x004ce279/0x004ce27c
        CDynArray *arr = self->entries;
        count = (arr != 0) ? arr->nCount : 0;                       // 0x004ce282..0x004ce295
        for (i = 0; i < count; i++) {                               // 0x004ce29f JLE / 0x004ce31f
            entry = EntryAddrQuirk(self->entries, i);
            model = FIELD_AT(entry, 0x30, void *);                  // faults if entry == 0
            if (model != 0)
                CallDeletingDtor(model, 1);                         // 0x004ce2d2
            proto = FIELD_AT(entry, 0x24, ModelProto *);
            if (proto != 0) {
                if (proto->render_inst != 0)
                    CallDeletingDtor(proto->render_inst, 1);        // 0x004ce2e9
                proto->render_inst = 0;                             // 0x004ce2f1
                Mem_Free(proto->buf_ec);                          // 0x004ce2f8
                Mem_Free(proto->buf_f4);                          // 0x004ce307
                Mem_Free(proto);                                  // 0x004ce310
            }
        }
    }
    {
        CDynArray *arr = self->entries;                             // 0x004ce321
        if (arr != 0) {
            if (arr->pData != 0)
                Mem_Free(arr->pData);                             // 0x004ce332
            Mem_Free(arr);                                        // 0x004ce33b
        }
    }
}
RE_REPLACE_SIG(0x004ce270, Modelmgr_Destroy, "modelmgr", "5153558be9");

// ---------------------------------------------------------------------------
// 0x004ce360 - set the cache/model directory; NULL or empty clears it. Always returns 1.
// SIG "56578b7c24".
// ---------------------------------------------------------------------------
static int32_t __attribute__((thiscall)) Modelmgr_SetDirectory(Modelmgr *self, const char *dir)
{
    if (dir == 0 || dir[0] == 0) {                  // 0x004ce366 / 0x004ce36a
        self->directory[0] = 0;                     // 0x004ce39a
        return 1;
    }
    strcpy(self->directory, dir);                   // 0x004ce375..0x004ce392 (SCASB + REP MOVSD/
                                                    // MOVSB: strlen+1 bytes, no bounds check -
                                                    // a longer directory smashes the manager)
    return 1;
}
RE_REPLACE_SIG(0x004ce360, Modelmgr_SetDirectory, "modelmgr", "56578b7c24");

// ---------------------------------------------------------------------------
// 0x004ce780 - overwrite the element at `index` (negative index wraps to nCount-1).
// Returns 1 on success, 0 when the array is NULL or the index is out of range.
// SIG "8bc15685c0".
// ---------------------------------------------------------------------------
static int32_t __attribute__((fastcall)) Modelmgr_SetAt(CDynArray *self, int32_t index, const ModelEntry *src)
{
    if (self == 0)                                  // 0x004ce785
        return 0;
    if (index < 0)
        index = self->nCount - 1;                   // 0x004ce791
    else if (index >= self->nCount)                 // 0x004ce7bd
        return 0;
    memcpy((char *)self->pData + (size_t)self->nElemSize * (size_t)index,
           src, (size_t)self->nElemSize);           // 0x004ce7a7..0x004ce7b6
    return 1;
}
RE_REPLACE_SIG(0x004ce780, Modelmgr_SetAt, "modelmgr", "8bc15685c0");

// ---------------------------------------------------------------------------
// 0x004ce7d0 - release a proto's render instance and its two record buffers; flags & 1
// also frees the proto itself (0x00523220 = Mem_Free).
// SIG "568bf18b8e".
// ---------------------------------------------------------------------------
static ModelProto *__attribute__((thiscall)) Modelmgr_FreeSubObject(ModelProto *self, uint32_t flags)
{
    if (self->render_inst != 0)
        CallDeletingDtor(self->render_inst, 1);     // 0x004ce7e1
    self->render_inst = 0;                          // 0x004ce7e9
    Mem_Free(self->buf_ec);                       // 0x004ce7f4
    Mem_Free(self->buf_f4);                       // 0x004ce803
    if ((flags & 1u) != 0) {                        // 0x004ce80f TEST AL,0x1 (byte of the arg)
        Mem_Free(self);                           // 0x004ce814
    }
    return self;                                    // 0x004ce81c
}
RE_REPLACE_SIG(0x004ce7d0, Modelmgr_FreeSubObject, "modelmgr", "568bf18b8e");

// ---------------------------------------------------------------------------
// 0x004ce830 - scan the entries for id + case-insensitive name. Returns the index, or -1.
// Note the argument order: name first, then id ([ESP+0x18] read as the id at
// 0x004ce84d, the name at 0x004ce87b). SIG "535556578b".
// ---------------------------------------------------------------------------
static int32_t __attribute__((thiscall)) Modelmgr_FindIndex(Modelmgr *self, const char *name, int32_t id)
{
    int32_t count;
    int32_t i;
    char *entry;

    {
        CDynArray *arr = self->entries;             // 0x004ce836
        count = (arr != 0) ? arr->nCount : 0;       // 0x004ce840/0x004ce845
    }
    if (count <= 0)                                 // 0x004ce84b
        return -1;
    for (i = 0; i < count; i++) {
        entry = EntryAddrQuirk(self->entries, i);
        if (FIELD_AT(entry, 0x20, int32_t) == id) { // faults if entry == 0 (0x004ce871)
            if (CRT_stricmp(name, entry) == 0)      // 0x004ce87c (entry doubles as the name)
                return i;                           // 0x004ce897
        }
    }
    return -1;                                      // 0x004ce88d / 0x004ce8a3
}
RE_REPLACE_SIG(0x004ce830, Modelmgr_FindIndex, "modelmgr", "535556578b");

// ---------------------------------------------------------------------------
// 0x004ceac0 - the model object of entry `index`, or NULL.
// SIG "8b54240485".
// ---------------------------------------------------------------------------
static void *__attribute__((thiscall)) Modelmgr_GetModel(Modelmgr *self, int32_t index)
{
    CDynArray *arr;
    char *entry;

    if (index < 0)                                  // 0x004ceac6
        return 0;
    arr = self->entries;                            // 0x004ceac8
    if (arr == 0)
        return 0;
    if (index >= arr->nCount)                       // 0x004cead6
        return 0;
    entry = (char *)arr->pData + (size_t)arr->nElemSize * (size_t)index;  // 0x004ceadf
    if (entry == 0)                                 // 0x004ceae9 (pData NULL)
        return 0;
    return *(void **)(entry + 0x30);                // 0x004ceaeb
}
RE_REPLACE_SIG(0x004ceac0, Modelmgr_GetModel, "modelmgr", "8b54240485");

// ---------------------------------------------------------------------------
// 0x004cedc0 - load a .H model file. ECX is the path string (no real object pointer),
// so thiscall-with-no-stack-args is used. Bad magic deletes the file (0x00528780).
// SIG "83ec0c5356".
// ---------------------------------------------------------------------------
static void *__attribute__((thiscall)) Modelmgr_FileToModel(const char *path)
{
    CVirtualFile *file;
    uint32_t magic;
    uint32_t type;
    void *model;

    file = (CVirtualFile *)VFS_Open(g_pFileManager, path, g_StrModeRb_5414a4, g_ModelmgrSrcPath, 0x1db);
    if (file == 0)                                  // 0x004cede7 -> 0x004ceef1
        return 0;

    if (CallFileRead(file, &magic, 4, 1) != 1       // 0x004cedfa (vtable +0x20) + notify
        || magic != MODEL_FILE_MAGIC) {             // 0x004cee11
        VFS_CloseFile(g_pFileManager, (void **)&file);       // 0x004ceee3
        CRT_remove(path);                           // 0x004ceee9 - a bad file is dropped
        return 0;
    }

    if (CallFileRead(file, &type, 4, 1) != 1) {     // 0x004cee2b
        VFS_CloseFile(g_pFileManager, (void **)&file);       // 0x004cee4d (no remove on this path)
        return 0;
    }

    model = 0;
    if (type == 2) {
        void *mem = Mem_Alloc(0x68);              // 0x004cee66
        if (mem != 0)
            model = ModelType2_Ctor(mem);           // 0x004cee74
    } else if (type == 3) {
        void *mem = Mem_Alloc(0x68);              // 0x004cee84
        if (mem != 0)
            model = HF_BottomCtorDefault(mem);      // 0x004cee92
    }

    if (model != 0) {
        if (Model_Read(model, file) == 0) {         // 0x004ceea4
            CallDeletingDtor(model, 1);             // 0x004ceeb3
            model = 0;
        }
    }
    VFS_CloseFile(g_pFileManager, (void **)&file);           // 0x004ceec6
    return model;                                   // 0x004ceecb
}
RE_REPLACE_SIG(0x004cedc0, Modelmgr_FileToModel, "modelmgr", "83ec0c5356");
// RE_SELFTEST_SKIP(0x004cedc0): (M136ac s531, CALL sites grepped this session)
// opens a real archive: CALL 0x004dbcf0 at 0x004cedde, record reads via the
// CArchiveFile vtable CALL [EAX+0x20] at 0x004cedfa / CALL [EDX+0x20] at
// 0x004cee2b plus VFS_NotifyRead CALL 0x004de290 at 0x004cee03/0x004cee34,
// header read CALL 0x004dbd80 at 0x004cee4d, model part ctors CALL 0x004970b0
// at 0x004cee74, CALL 0x004975c0 at 0x004cee92, CALL 0x00495650 at 0x004ceea4
// and more record reads at 0x004ceec6/0x004ceee3 - the Q77 stream gap again.

// ---------------------------------------------------------------------------
// 0x004cef00 - write a .H model file (the twin of FileToModel, chunk 2). ECX = path,
// EDX = model; the subtype dword comes from [model+4] (MOV EAX,[EBX+4] @0x004cef83).
// Open uses the write-mode FortFile descriptor 0x005414cc ("wb" confirmed with Ghidra
// read_memory this session) and line 0x215. Any failed write or a failing
// Model_Write deletes the file again (0x00528780). Returns 0/1. SIG "83ec0c5355".
// ---------------------------------------------------------------------------
static int32_t __attribute__((fastcall)) Modelmgr_SaveFile(const char *path, void *model)
{
    CVirtualFile *file;
    uint32_t magic;
    uint32_t type;
    int32_t ok;

    file = (CVirtualFile *)VFS_Open(g_pFileManager, path, g_StrModeWb_5414cc,
                        g_ModelmgrSrcPath, 0x215);   // 0x004cef07..0x004cef21
    if (file == 0)                                   // 0x004cef28
        return 0;

    magic = MODEL_FILE_MAGIC;                        // MOV [ESP+0x14],0x7ff474a @0x004cef3a
    if (CallFileWrite(file, &magic, 4, 1) != 1) {
        VFS_CloseFile(g_pFileManager, (void **)&file);        // 0x004cef6b
        CRT_remove(path);                           // 0x004cef71
        return 0;
    }

    type = *(const uint32_t *)((char *)model + 0x04);               // 0x004cef83
    ok = (CallFileWrite(file, &type, 4, 1) == 1);                   // 0x004cef97, SETZ @0x004cefaa
    if (ok != 0)
        ok = Model_Write(model, file);              // 0x004cefb6 (thiscall ECX=model, file pushed)

    VFS_CloseFile(g_pFileManager, (void **)&file);           // 0x004cefcc
    if (ok == 0)                                    // 0x004cefd1
        CRT_remove(path);                           // 0x004cefd6
    return ok;                                      // 0x004cefde
}
RE_REPLACE_SIG(0x004cef00, Modelmgr_SaveFile, "modelmgr", "83ec0c5355");
// RE_SELFTEST_SKIP(0x004cef00): (M136ac s531, CALL sites grepped this session)
// writes files for real: CALL 0x004dbcf0 at 0x004cef21 (open), record writes
// through the CArchiveFile vtable CALL [EAX+0x2c] at 0x004cef49 / CALL
// [EDX+0x2c] at 0x004cef97 with VFS_NotifyWrite CALL 0x004de2c0 at
// 0x004cef52/0x004cefa0 - every arm mutates the user's disk (same class as
// the 0x00502030 mkdir/unlink skips in image_util.cpp).

// ---------------------------------------------------------------------------
// 0x004ce8c0 - build/load the model of every entry. `factory` is thiscall with ECX =
// entry (0x004ce92f CALL [ESP+0xc8]). Always returns 1 and sets loaded = 1, even for an
// empty container. SIG "81ecb40000".
// ---------------------------------------------------------------------------
static int32_t __attribute__((thiscall)) Modelmgr_LoadAll(Modelmgr *self, ModelFactoryFn factory)
{
    char tailBuf[0x10];                             // 0x004ce967 (name tail + ".H" + id)
    char fullPath[0x100];                           // 0x004ce9bf
    int32_t count;
    int32_t i;
    ModelEntry *entry;
    size_t len;
    size_t off;
    size_t tailLen;

    {
        CDynArray *arr = self->entries;             // 0x004ce8cb
        count = (arr != 0) ? arr->nCount : 0;       // 0x004ce8dc/0x004ce8e5
    }
    for (i = 0; i < count; i++) {                   // 0x004ce8f3 JLE / 0x004cea87 JL
        entry = (ModelEntry *)EntryAddrQuirk(self->entries, i);
        if (self->directory[0] == 0) {              // 0x004ce928
            entry->model = factory(entry);          // 0x004ce936 stores even when entry == 0
            continue;
        }
        // "<name tail>.H<hex id>" - 0x004ce947..0x004ce9a7. The tail starts at len-8
        // for names longer than 8 characters, otherwise at 0.
        len = strlen(entry->name);                  // 0x004ce94c
        off = (len > 8) ? len - 8 : 0;              // 0x004ce953..0x004ce95c
        strcpy(tailBuf, entry->name + off);         // 0x004ce982
        tailLen = strlen(tailBuf);                  // 0x004ce96b (scan of name+off)
        tailBuf[tailLen] = '.';                     // 0x004ce98e
        tailBuf[tailLen + 1] = 'H';                 // 0x004ce993
        CRT_itoa(entry->id, &tailBuf[tailLen + 2], 0x10);   // 0x004ce9a2, radix 16

        JoinDirPath(fullPath, self->directory, tailBuf);
        {
            CVirtualFile *file = (CVirtualFile *)VFS_Open(g_pFileManager, fullPath, g_StrModeRb_5414a4,
                                             g_ModelmgrSrcPath, 0x1c8);   // 0x004cea29
            if (file != 0) {
                VFS_CloseFile(g_pFileManager, (void **)&file);       // 0x004cea41 (closed unread: the
                                                            // probe only checks the file exists)
                entry->model = Modelmgr_FileToModel(fullPath);  // 0x004cea4a ECX = path
            }
        }
        if (entry->model == 0) {                    // 0x004cea55
            void *model = factory(entry);           // 0x004cea5b
            entry->model = model;                   // 0x004cea64
            if (model != 0)
                Modelmgr_SaveFile(fullPath, model); // 0x004cea6f (chunk 2)
        }
    }
    self->loaded = 1;                               // 0x004cea95
    return 1;
}
RE_REPLACE_SIG(0x004ce8c0, Modelmgr_LoadAll, "modelmgr", "81ecb40000");
// RE_SELFTEST_SKIP(0x004ce8c0): (M136ac s531, CALL sites grepped this session)
// live archive I/O: CArchiveFile open CALL 0x004dbcf0 at 0x004cea29, read
// CALL 0x004dbd80 at 0x004cea41, the model parse leg CALL 0x004cedc0 at
// 0x004cea4a and the write-back CALL 0x004cef00 (SaveFile - a SKIP below) at
// 0x004cea6f, plus an indirect CALL [ESP+0xc8] callback. The archive stream
// chain is the open Q77 gap; the SaveFile leg writes to the user disk.

// ---------------------------------------------------------------------------
// 0x004ceb00 - the "P3" (collider) record array: try the .m cache file, else build it
// with the ColliderBuilder object and store it. Returns 1 when an array was produced
// (or zeroed by a failed build), 0 only when the builder could not be allocated.
// SIG "81ec9c0000".
// ---------------------------------------------------------------------------
static int32_t __attribute__((thiscall)) Modelmgr_LoadP3(Modelmgr *self, ModelProto *proto,
                                                         int32_t arg2, int32_t arg3,
                                                         ModelCacheArray *outArr)
{
    char nameBuf[0x10];                             // 0x004ceb2c (BuildCacheName output)
    char fullPath[0x100];                           // 0x004ceb3f
    const float *m;
    void *builder;

    typedef void *(__attribute__((thiscall)) *ColliderBuildFn)(void *self, int32_t arg3,
                                                               ModelCacheArray *outArr,
                                                               int32_t flag);

    C3DModelInstance_TransformVerticesToWorld(proto);            // 0x004ceb15
    m = (const float *)((char *)proto->obj3d + 0x0e);            // 0x004ceb24 + ADD 0xe (0x004ceb30)
    if (self->directory[0] != 0) {                // 0x004ceb20
        Modelmgr_BuildCacheName(m, nameBuf, 1);   // 0x004ceb33; mode 1 = the ".m%s" format,
                                                  // the ".p%s" branch is never used here
        JoinDirPath(fullPath, self->directory, nameBuf);
    }
    if (self->directory[0] != 0) {                // 0x004ceb9d re-tests the same byte
        if (Modelmgr_CacheLoadArray(fullPath, m, outArr) != 0)  // 0x004cebb6 (chunk 2)
            return 1;
    }

    builder = Mem_Alloc(0x98);                  // 0x004cebc4
    if (builder != 0)
        builder = MeshColliderBuilder_Ctor(builder, (uint32_t)(uintptr_t)proto, (uint32_t)arg2);   // 0x004cebdb
    else
        builder = 0;                              // 0x004cebe4
    if (builder == 0)                             // 0x004cebe8
        return 0;

    // vtable slot +0x0c, three stack args, flag = 1 (0x004cec08 CALL [EDX+0xc]).
    if (((ColliderBuildFn)(*(void ***)builder)[3])(builder, arg3, outArr, 1) == 0) {
        outArr->count = 0;                        // 0x004cec0f (EAX == 0)
        outArr->items = 0;                        // 0x004cec11
    }
    CallDeletingDtor(builder, 1);                 // 0x004cec1a
    if (self->directory[0] != 0)                  // 0x004cec1c
        Modelmgr_CacheSaveArray(fullPath, m, outArr);           // 0x004cec2f (chunk 2)
    return 1;
}
RE_REPLACE_SIG(0x004ceb00, Modelmgr_LoadP3, "modelmgr", "81ec9c0000");
// RE_SELFTEST_SKIP(0x004ceb00): (M136ac s531, CALL sites grepped this session)
// container-create CALL 0x004a2960 at 0x004ceb15, cache-name build CALL
// 0x004ceff0 at 0x004ceb33, cache-array load CALL 0x004cf750 (Q77 archive-
// stream chain, see its SKIP) at 0x004cebb6, Mem_Alloc CALL 0x00523420 at
// 0x004cebc4, model helper CALL 0x00461780 at 0x004cebdb and the vtable legs
// CALL [EDX+0xc] at 0x004cec08 / CALL [EDX] at 0x004cec1a; on cache miss it
// also CALLs SaveFile 0x004cef00 (disk write). No deterministic fixture.

// ---------------------------------------------------------------------------
// 0x004cec50 - the "M3" (ledge) mesh records: same shape as LoadP3 but with the
// LedgeBuilder object (vtable slot +0x08, flag 0) and separate record/count pointers.
// SIG "81ec9c0000" (same five bytes as LoadP3; check_hooks disambiguates by address).
// ---------------------------------------------------------------------------
static int32_t __attribute__((thiscall)) Modelmgr_LoadM3(Modelmgr *self, ModelProto *proto,
                                                         int32_t arg2, int32_t arg3,
                                                         void **ppRecords, int32_t *pCount)
{
    char nameBuf[0x10];                             // 0x004cec7c
    char fullPath[0x100];                           // 0x004cec8f
    const float *m;
    void *builder;

    typedef void *(__attribute__((thiscall)) *LedgeBuildFn)(void *self, int32_t arg3,
                                                            void **ppRecords, int32_t *pCount,
                                                            int32_t flag);

    C3DModelInstance_TransformVerticesToWorld(proto);            // 0x004cec65
    m = (const float *)((char *)proto->obj3d + 0x0e);            // 0x004cec74 + ADD 0xe (0x004cec80)
    if (self->directory[0] != 0) {                // 0x004cec70
        Modelmgr_BuildCacheName(m, nameBuf, 1);   // 0x004cec83
        JoinDirPath(fullPath, self->directory, nameBuf);
    }
    if (self->directory[0] != 0) {                // 0x004ceced re-test
        if (Modelmgr_CacheLoadMesh(fullPath, m, ppRecords, pCount) != 0)  // 0x004ced0e (chunk 2)
            return 1;
    }

    builder = Mem_Alloc(0x98);                  // 0x004ced20
    if (builder != 0)
        builder = LedgeBuilder_Ctor(builder, proto, arg2);       // 0x004ced37
    else
        builder = 0;                              // 0x004ced40
    if (builder == 0)                             // 0x004ced44
        return 0;

    // vtable slot +0x08, four stack args, flag = 0 (0x004ced6c CALL [EAX+0x8]).
    if (((LedgeBuildFn)(*(void ***)builder)[2])(builder, arg3, ppRecords, pCount, 0) == 0) {
        *pCount = 0;                              // 0x004ced73 (EAX == 0)
        *ppRecords = 0;                           // 0x004ced7c
    }
    CallDeletingDtor(builder, 1);                 // 0x004ced88
    if (self->directory[0] != 0)                  // 0x004ced8a
        Modelmgr_CacheSaveRecords(fullPath, m, *ppRecords, pCount);          // 0x004ceda7 (chunk 2)
    return 1;
}
RE_REPLACE_SIG(0x004cec50, Modelmgr_LoadM3, "modelmgr", "81ec9c0000");
// RE_SELFTEST_SKIP(0x004cec50): (M136ac s531, CALL sites grepped this session)
// same chain as LoadP3: CALL 0x004a2960 at 0x004cec65, BuildCacheName CALL
// 0x004ceff0 at 0x004cec83, CacheLoadMesh CALL 0x004cf330 (archive stream,
// Q77) at 0x004ced0e, Mem_Alloc CALL 0x00523420 at 0x004ced20, model ctor
// CALL 0x00464cb0 at 0x004ced37, vtable legs CALL [EAX+0x8] at 0x004ced6c /
// CALL [EDX] at 0x004ced88, and the miss path CALLs CacheSaveRecords
// 0x004cf200 (disk write) at 0x004ceda7.

// ---------------------------------------------------------------------------
// 0x004ceff0 helpers + body. __fastcall(ECX = matrix float[16], EDX = out_buf,
// stack: mode, RET 0x4): turns the transform into a deterministic hex cache name
// "ssss.ffff.ff" (mode 0 -> "%s%s.p%s" @0x00566a80, else "%s%s.m%s" @0x00566a8c).
// The two int parts are (int)m[12] and (int)m[14] (FLD + __ftol; negative values
// get AND 0xffff), the third is (int) of the summed absolute rotation-part floats
// scaled by 8.0 until >= 10.0. Pad/truncate sites 0x004cf0e7/0x004cf128/0x004cf169.
// ---------------------------------------------------------------------------

// Zero-fills on the LEFT (the asm inserts '0' at buf[0] and shifts) and chops from
// the right - keep the 1998 do/for loop shape exactly.
static void PadOrTruncateHex(char *buf, int32_t target_len)
{
    int32_t len = (int32_t)strlen(buf);
    if (len > target_len) {
        while (len > target_len) {
            --len;
            buf[len] = '\0';
        }
    } else if (len < target_len) {
        do {
            buf[len + 1] = '\0';
            for (int32_t i = len; i > 0; --i)
                buf[i] = buf[i - 1];
            ++len;
            buf[0] = '0';
        } while (len < target_len);
    }
}

static int32_t __attribute__((fastcall)) Modelmgr_BuildCacheName(const float *m, char *outBuf,
                                                                 int32_t mode)
{
    // H3 2026-11-14 (asm re-read at decomp line 267766): the rotation-part floats are
    // summed on the x87 stack in 80 bits - FLD/FABS/FADDP chain 0x004cf00f..0x004cf05d
    // with no FSTP anywhere before the last __ftol (0x004cf08c), so the running value
    // is `ld` (the old `double` rounded every partial sum to 53 bits). The three int
    // parts go through CALL 0x005283d0 (__ftol: FISTP with the CW forced to truncate)
    // at 0x004ceff0, 0x004cf00a and 0x004cf08c - a bare (int) cast FISTs with the
    // CURRENT control word (nearest-even) and differs on every fractional m[12]/m[14].
    // Each __ftol pops its operand, so the original net x87-stack change is 0: FLD x11
    // - FADDP x8 - FISTP x3.
    ld sum = ((((((((fabsl((ld)m[8]) + fabsl((ld)m[9])) + fabsl((ld)m[10]))
                   + fabsl((ld)m[1])) + fabsl((ld)m[2])) + fabsl((ld)m[4]))
                 + fabsl((ld)m[5])) + fabsl((ld)m[6])) + fabsl((ld)m[0]));
    int32_t v1 = x87_ftol((ld)m[12]);          // 0x004ceff8 FLD m[12] -> 0x004cf000 CALL
    int32_t v2 = x87_ftol((ld)m[14]);          // 0x004cf005 FLD m[14] -> 0x004cf00a CALL
    char s1[32], s2[32], s3[32];

    // 0x004cf05f: FCOM 10.0, TEST AH,0x1 (C0 = < or unordered), JZ exits; at
    // 0x004cf06c FCOM 0.0, TEST AH,0x40 (C3 = == or unordered), JNZ exits; the
    // FMUL/FCOM 0x004cf079..0x004cf08a loops back while sum*8 is still < 10.0.
    // NaN takes neither exit differently from the C form below (both skip the loop).
    while (sum < (ld)FLT_SCALE_10 && sum != (ld)FLT_ZERO)
        sum *= (ld)FLT_SCALE_8;
    int32_t v3 = x87_ftol(sum);               // 0x004cf08c CALL __ftol

    if (v1 < 0)
        v1 &= 0xffff;                           // CMP/JGE + AND EDI,0xffff
    if (v2 < 0)
        v2 &= 0xffff;

    CRT_itoa(v1, s1, 0x10);                     // ADD ESP,0xc @0x004cf0d5 (radix 16)
    CRT_itoa(v2, s2, 0x10);
    CRT_itoa(v3, s3, 0x10);

    PadOrTruncateHex(s1, 4);
    PadOrTruncateHex(s2, 4);
    PadOrTruncateHex(s3, 2);

    if (mode != 0)
        return CRT_sprintf(outBuf, g_CacheFmtM, s1, s2, s3);   // ADD ESP,0x14 @0x004cf1c0
    return CRT_sprintf(outBuf, g_CacheFmtP, s1, s2, s3);
}
RE_REPLACE_SIG(0x004ceff0, Modelmgr_BuildCacheName, "modelmgr", "83ec645355");

// ---------------------------------------------------------------------------
// 0x004cf200 - write a .m cache file: magic, the 0x40-byte matrix (EDX, @0x004cf285),
// *count_ptr, then count_ptr[0] records of 0x0c bytes.
// __fastcall(ECX = path, EDX = matrix, stack: records, count_ptr; RET 0x8).
// ---------------------------------------------------------------------------
static int32_t __attribute__((fastcall)) Modelmgr_CacheSaveRecords(const char *path,
                                                                   const float *m,
                                                                   const void *records,
                                                                   const int32_t *pCount)
{
    CVirtualFile *file;
    uint32_t magic;
    int32_t res;
    int32_t ok;

    file = (CVirtualFile *)VFS_Open(g_pFileManager, path, g_StrModeWb_5414cc, g_ModelmgrSrcPath, 0x283);
    if (file == 0)
        return 0;

    magic = MODEL_FILE_MAGIC;
    if (CallFileWrite(file, &magic, 4, 1) != 1) {
        VFS_CloseFile(g_pFileManager, (void **)&file);
        CRT_remove(path);
        return 0;
    }

    res = CallFileWrite(file, m, 0x40, 1);
    ok = (res == 1);
    if (ok != 0) {
        res = CallFileWrite(file, pCount, 4, 1);
        ok = (res == 1);
    }
    if (ok != 0 && *pCount != 0) {
        res = CallFileWrite(file, records, 0x0c, (uint32_t)*pCount);
        ok = (res == *pCount);
    }

    VFS_CloseFile(g_pFileManager, (void **)&file);
    if (ok == 0)
        CRT_remove(path);
    return ok;
}
RE_REPLACE_SIG(0x004cf200, Modelmgr_CacheSaveRecords, "modelmgr", "5153555657");
// RE_SELFTEST_SKIP(0x004cf200): (M136ac s531, CALL sites grepped this session)
// archive open CALL 0x004dbcf0 at 0x004cf21f, record WRITES through the
// CArchiveFile vtable CALL [EAX+0x2c] at 0x004cf247/0x004cf28a/0x004cf2b3/
// 0x004cf2e1 with VFS_NotifyWrite CALL 0x004de2c0 at 0x004cf250/0x004cf293/
// 0x004cf2bc/0x004cf2ea - live disk mutation on every arm.

// The 12-float (4x3 subset) matrix compare the two cache loaders make - 0x004cf3d1..
// 0x004cf4a2 (CacheLoadMesh) and 0x004cf7e9..0x004cf8ba (CacheLoadArray), read THIS session:
// per element FLD dword [hdr+i*4]; FCOMP dword [m+i*4]; FNSTSW AX; TEST AH,0x40;
// JZ <unwind> (0x004cf593 / 0x004cf9c5). C3 (0x40) is set on EQUAL *or UNORDERED*, so the
// unwind happens only on an ORDERED !=: a NaN in either operand counts as equal and keeps
// the cache. Plain == would call NaN unequal and discard the cache (M144-33, both rows).
// Column-major skip of +3/+7/+11/+15 (asm offsets +0,4,8,0x10,0x14,0x18,0x20,0x24,0x28,
// 0x30,0x34,0x38).
static bool Matrix4x3Equal(const float *a, const float *b)
{
    return x87_c3((ld)a[0], (ld)b[0]) && x87_c3((ld)a[1], (ld)b[1]) &&
           x87_c3((ld)a[2], (ld)b[2]) && x87_c3((ld)a[4], (ld)b[4]) &&
           x87_c3((ld)a[5], (ld)b[5]) && x87_c3((ld)a[6], (ld)b[6]) &&
           x87_c3((ld)a[8], (ld)b[8]) && x87_c3((ld)a[9], (ld)b[9]) &&
           x87_c3((ld)a[10], (ld)b[10]) && x87_c3((ld)a[12], (ld)b[12]) &&
           x87_c3((ld)a[13], (ld)b[13]) && x87_c3((ld)a[14], (ld)b[14]);
}

// ---------------------------------------------------------------------------
// 0x004cf330 - load a .m cache written by CacheSaveRecords.
// __fastcall(ECX = path, EDX = matrix, stack: ppRecords, pCount; RET 0x8).
// 1998 quirk: the malloc result is stored into *ppRecords even when NULL, and the
// caller never learns the allocation failed separately from a short read.
// ---------------------------------------------------------------------------
static int32_t __attribute__((fastcall)) Modelmgr_CacheLoadMesh(const char *path, const float *m,
                                                                void **ppRecords, int32_t *pCount)
{
    CVirtualFile *file;
    uint32_t magic;
    float hdr[16];
    void *buf;
    int32_t res;
    int32_t ok;

    file = (CVirtualFile *)VFS_Open(g_pFileManager, path, g_StrModeRb_5414a4, g_ModelmgrSrcPath, 0x2af);
    if (file == 0)
        return 0;

    res = CallFileRead(file, &magic, 4, 1);
    if (res != 1 || magic != MODEL_FILE_MAGIC) {
        VFS_CloseFile(g_pFileManager, (void **)&file);
        CRT_remove(path);
        return 0;
    }

    res = CallFileRead(file, hdr, 0x40, 1);
    if (res != 1 || !Matrix4x3Equal(hdr, m)) {
        VFS_CloseFile(g_pFileManager, (void **)&file);
        return 0;
    }

    res = CallFileRead(file, pCount, 4, 1);
    if (res != 1) {
        VFS_CloseFile(g_pFileManager, (void **)&file);
        return 0;
    }

    if (*pCount == 0) {                         // 0x004cf4c0: empty cache -> success,
        *ppRecords = 0;                         // *ppRecords stays NULL
        VFS_CloseFile(g_pFileManager, (void **)&file);
        return 1;
    }

    buf = CRT_malloc((size_t)(*pCount) * 0x0c);
    *ppRecords = buf;                           // stored before the NULL test (asm)
    if (buf == 0) {
        VFS_CloseFile(g_pFileManager, (void **)&file);
        return 0;
    }

    res = CallFileRead(file, buf, 0x0c, (uint32_t)*pCount);
    ok = (res == *pCount);
    VFS_CloseFile(g_pFileManager, (void **)&file);
    return ok;
}
RE_REPLACE_SIG(0x004cf330, Modelmgr_CacheLoadMesh, "modelmgr", "83ec445355");
// RE_SELFTEST_SKIP(0x004cf330): (M136ac s531, CALL sites grepped this session)
// archive open CALL 0x004dbcf0 at 0x004cf351, magic+header reads through the
// CArchiveFile vtable CALL [EAX+0x20] at 0x004cf36d / CALL [EDX+0x20] at
// 0x004cf39e/0x004cf4b5/0x004cf55a with VFS_NotifyRead CALL 0x004de290 at
// 0x004cf376/0x004cf3a7/0x004cf4be/0x004cf563, record reads CALL 0x004dbd80
// at 0x004cf3c0/0x004cf4d7/0x004cf503/0x004cf53f/0x004cf582/0x004cf5a2/
// 0x004cf5c2 plus malloc 0x005230f0 at 0x004cf51e - needs a valid .M cache
// stream (the Q77 LZH/header gap; the vfs lane armed only stream=0 /
// fault-pair arms of this chain).

// ---------------------------------------------------------------------------
// 0x004cf5e0 - write a .P/.p cache: magic, matrix, arr->count, then for each of the
// arr->count ModelCacheSubArray items its count and (if nonzero) count records of
// 0x0c bytes. __fastcall(ECX = path, EDX = matrix, stack: arr; RET 0x4).
// 1998 quirk kept: after ok turns 0 the loop still runs all iterations (the writes
// are just skipped), mirroring the unconditional LEA/loop at 0x004cf6a0..0x004cf717.
// ---------------------------------------------------------------------------
static int32_t __attribute__((fastcall)) Modelmgr_CacheSaveArray(const char *path, const float *m,
                                                                 const ModelCacheArray *arr)
{
    CVirtualFile *file;
    uint32_t magic;
    int32_t res;
    int32_t ok;
    int32_t i;
    const ModelCacheSubArray *sub;

    file = (CVirtualFile *)VFS_Open(g_pFileManager, path, g_StrModeWb_5414cc, g_ModelmgrSrcPath, 0x2f8);
    if (file == 0)
        return 0;

    magic = MODEL_FILE_MAGIC;
    if (CallFileWrite(file, &magic, 4, 1) != 1) {
        VFS_CloseFile(g_pFileManager, (void **)&file);
        CRT_remove(path);
        return 0;
    }

    res = CallFileWrite(file, m, 0x40, 1);
    ok = (res == 1);
    if (ok != 0) {
        res = CallFileWrite(file, &arr->count, 4, 1);
        ok = (res == 1);
    }

    for (i = 0; i < arr->count; i++) {
        sub = &arr->items[i];                   // LEA EDI,[ECX+EBP*8] @0x004cf6c1
        if (ok != 0) {
            res = CallFileWrite(file, &sub->count, 4, 1);   // @0x004cf6cf
            ok = (res == 1);
            if (ok != 0 && sub->count != 0) {
                res = CallFileWrite(file, sub->data, 0x0c, (uint32_t)sub->count); // @0x004cf6fc
                ok = (res == sub->count);
            }
        }
    }

    VFS_CloseFile(g_pFileManager, (void **)&file);
    if (ok == 0)
        CRT_remove(path);
    return ok;
}
RE_REPLACE_SIG(0x004cf5e0, Modelmgr_CacheSaveArray, "modelmgr", "83ec085355");
// RE_SELFTEST_SKIP(0x004cf5e0): (M136ac s531, CALL sites grepped this session)
// archive open CALL 0x004dbcf0 at 0x004cf605, array WRITES through the
// CArchiveFile vtable CALL [EAX+0x2c] at 0x004cf62f/0x004cf674/0x004cf69b/
// 0x004cf6cf/0x004cf6fc with VFS_NotifyWrite CALL 0x004de2c0 at 0x004cf638/
// 0x004cf67d/0x004cf6a4/0x004cf6d8/0x004cf705 - live disk mutation.

// ---------------------------------------------------------------------------
// 0x004cf750 - load a cache written by CacheSaveArray back into out_arr.
// __fastcall(ECX = path, EDX = matrix, stack: out_arr; RET 0x4).
// 1998 quirks kept: out_arr->items/count are pre-zeroed; a NULL malloc result is
// stored anyway, and the unwind loop then dereferences out_arr->items[i] with
// items == NULL for count > 0 (faults exactly like the original); sub-array data
// pointers are stored NULL on malloc failure.
// ---------------------------------------------------------------------------
static int32_t __attribute__((fastcall)) Modelmgr_CacheLoadArray(const char *path, const float *m,
                                                                 ModelCacheArray *outArr)
{
    CVirtualFile *file;
    uint32_t magic;
    float hdr[16];
    size_t itemsBytes;
    ModelCacheSubArray *items;
    ModelCacheSubArray *sub;
    void *data;
    int32_t res;
    int32_t i;

    outArr->count = 0;                          // 0x004cf76e/75 before the open
    outArr->items = 0;

    file = (CVirtualFile *)VFS_Open(g_pFileManager, path, g_StrModeRb_5414a4, g_ModelmgrSrcPath, 0x333);
    if (file == 0)
        return 0;                               // 0x004cfa41

    res = CallFileRead(file, &magic, 4, 1);
    if (res != 1 || magic != MODEL_FILE_MAGIC) {        // 0x004cf7af/7b8
        VFS_CloseFile(g_pFileManager, (void **)&file);   // 0x004cfa20..2f
        CRT_remove(path);                       // 0x004cfa39
        return 0;
    }

    res = CallFileRead(file, hdr, 0x40, 1);     // 0x004cf7d2
    if (res != 1 || !Matrix4x3Equal(hdr, m))    // twelve FCOMPs 0x004cf7e9..0x004cf8ba
        goto unwind;

    res = CallFileRead(file, &outArr->count, 4, 1);     // 0x004cf8c8
    if (res != 1)
        goto unwind;

    if (outArr->count == 0) {                   // 0x004cf8e3: empty -> success
        VFS_CloseFile(g_pFileManager, (void **)&file);   // 0x004cf9aa
        return 1;
    }

    itemsBytes = (size_t)outArr->count * sizeof(ModelCacheSubArray);   // LEA EBX,[EAX*8] @0x004cf8f2
    items = (ModelCacheSubArray *)CRT_malloc(itemsBytes);
    outArr->items = items;                      // 0x004cf906 (stores NULL too)
    if (items == 0)
        goto unwind;                            // faults in the unwind loop below - 1998
    memset(items, 0, itemsBytes);               // STOSD zero-fill @0x004cf920

    for (i = 0; i < outArr->count; i++) {       // 0x004cf92f loop
        sub = &outArr->items[i];
        res = CallFileRead(file, &sub->count, 4, 1);    // 0x004cf942
        if (res != 1)
            goto unwind;
        if (sub->count == 0) {
            sub->data = 0;                      // 0x004cf95b
        } else {
            data = CRT_malloc((size_t)sub->count * 0x0c);   // 0x004cf967
            sub->data = data;                   // 0x004cf96f (NULL too)
            if (data == 0)
                goto unwind;
            res = CallFileRead(file, data, 0x0c, (uint32_t)sub->count);  // 0x004cf980
            if (res != sub->count)
                goto unwind;
        }
    }

    VFS_CloseFile(g_pFileManager, (void **)&file);       // 0x004cf9a2..b1
    return 1;

unwind:                                         // 0x004cf9c5: free items[0..count).data
    for (i = 0; i < outArr->count; i++)         // 0x004cf9ce..e4, then the items block
        Mem_Free(outArr->items[i].data);      // 0x00523220
    outArr->count = 0;                          // 0x004cf9e9
    Mem_Free(outArr->items);                  // 0x004cf9f1
    outArr->items = 0;                          // 0x004cf9fd
    VFS_CloseFile(g_pFileManager, (void **)&file);
    return 0;
}
RE_REPLACE_SIG(0x004cf750, Modelmgr_CacheLoadArray, "modelmgr", "83ec485355");
// RE_SELFTEST_SKIP(0x004cf750): (M136ac s531, CALL sites grepped this session)
// archive open CALL 0x004dbcf0 at 0x004cf785, header/array reads through the
// CArchiveFile vtable CALL [EAX+0x20] at 0x004cf7a1 / CALL [EDX+0x20] at
// 0x004cf7d2 with VFS_NotifyRead CALL 0x004de290 at 0x004cf7aa/0x004cf7db and
// the record-read chain into the Q77 gap (same refusal as CacheLoadMesh).

// ---------------------------------------------------------------------------
// 0x004ce3b0 - add or replace a model record. `proto` is the definition to clone, `id`
// tags the record and `unk_28` is stored in the entry (never read by the chunk-1 code).
// Returns 0 when the manager already loaded (entry+0x94), else 1. SIG "83ec408b81".
// ---------------------------------------------------------------------------
static int32_t __attribute__((thiscall)) Modelmgr_AddRecord(Modelmgr *self, ModelProto *proto,
                                                            int32_t id, int32_t unk_28)
{
    ModelEntry entry;                               // SUB ESP,0x40 frame (0x004ce3b0)
    ModelProto *clone;
    CDynArray *arr;
    const float *m;
    volatile float radius;   // FSTP dword [ESP+0x48] @0x004ce5b0: rounded once here, reloaded
                             // for the compare at 0x004ce758 (F5/A967a)
    int32_t count;
    int32_t i;
    int32_t found;
    int32_t keep;

    if (self->loaded != 0)                          // 0x004ce3b3 / 0x004ce3c2
        return 0;

    // Name comes from *(char **)proto->obj3d; faults if obj3d is NULL (no check in the
    // asm @0x004ce3da). strncpy count 0x1f: name[0x1f] keeps its stack garbage.
    CRT_strncpy(entry.name, *(const char **)proto->obj3d, 0x1f);   // 0x004ce3e4
    // M140g-6 (session 595): byte [name+0x1f] is OUTSIDE the strncpy count (0x1f) - the
    // 1998 leaves it as stack residue, and the 0x34-byte whole-entry copy (REP MOVSD
    // 0x004ce7aa orig / CRT_memcpy here) ships that residue into the model-records array.
    // The deep replay of build/snaprec/v2_campaign_1_1500 snap 838 showed the residues
    // differ (1998 frame: 0x00, rebuild frame: 0x3F -> the record dword at +0x1c reads
    // 00000000 vs 3F000000, live 0x03d12390) and the gate FAILed on it. Repo rule "never
    // leave a local uninitialised": pin the byte to 0, the value the recorded 1998
    // residue holds; no string operation can observe it (a NUL-terminated name shorter
    // than 31 chars ends earlier, and strncpy NUL-pads 5..0x1e exactly like the 1998).
    entry.name[0x1f] = 0;
    entry.id = id;                                  // 0x004ce3f0

    clone = (ModelProto *)Mem_Alloc(0xfc);        // 0x004ce3f9
    if (clone == 0) {
        clone = 0;                                  // 0x004ce473
    } else {
        clone->unk_40 = 0;                          // 0x004ce414
        clone->unk_84 = 0;                          // 0x004ce417
        clone->unk_85 = 0;                          // 0x004ce41d
        clone->unk_88 = 0;                          // 0x004ce423
        clone->unk_8c = 0;                          // 0x004ce429
        memset(clone->unk_94, 0, sizeof(clone->unk_94));           // 0x004ce42f (0x11 dwords)
        clone->obj3d = 0;                           // 0x004ce431
        clone->render_inst = 0;                     // 0x004ce437
        clone->unk_e0 = 0;                          // 0x004ce43d
        clone->unk_e4 = 0;                          // 0x004ce443
        clone->unk_dc = 0;                          // 0x004ce449
        clone->unk_e8 = -1;                         // 0x004ce44f
        clone->buf_ec = 0;                          // 0x004ce459
        clone->count_f0 = 0;                        // 0x004ce45f
        clone->buf_f4 = 0;                          // 0x004ce465
        clone->count_f8 = 0;                        // 0x004ce46b
    }
    entry.proto = clone;                            // 0x004ce47e
    // 1998 quirk kept: the initialisation above is thrown away by the whole-object copy
    // of the source record (0x004ce482 REP MOVSD, 0x3f dwords = 0xfc bytes).
    memcpy(clone, proto, sizeof(ModelProto));
    clone->render_inst = 0;                         // 0x004ce48a (the instance is not shared)

    // Deep copies of the two record buffers, sized from the copied counts; on a failed
    // malloc the pointer becomes NULL while the count stays (0x004ce4a7, 0x004ce4e5).
    {
        size_t sz0 = (size_t)clone->count_f0 * 0x0c;
        void *buf0 = (sz0 != 0) ? CRT_malloc(sz0) : 0;           // 0x004ce496 skips malloc for 0
        clone->buf_ec = buf0;
        if (buf0 != 0)
            memcpy(buf0, proto->buf_ec, sz0);       // 0x004ce4c2 (source is the argument)

        size_t sz1 = (size_t)clone->count_f8 * 4;
        void *buf1 = (sz1 != 0) ? CRT_malloc(sz1) : 0;           // 0x004ce4d4
        clone->buf_f4 = buf1;
        if (buf1 != 0)
            memcpy(buf1, proto->buf_f4, sz1);       // 0x004ce500
    }

    entry.unk_28 = unk_28;                          // 0x004ce511
    entry.model = 0;                                // 0x004ce515
    C3DModelInstance_TransformVerticesToWorld(clone);            // 0x004ce519 (ECX = clone)

    // Bounding radius from the object's matrix at obj3d+0x0e: sqrt of two column sums of
    // squares multiplied (floats at m[0],m[4],m[8] and m[2],m[6],m[10]; 0x004ce537..0x004ce5b0).
    m = (const float *)((char *)clone->obj3d + 0x0e);            // 0x004ce526 / ADD 0xe 0x004ce532
    // The whole chain is x87 80-bit: FMUL/FADDP of float dword operands, FSQRT on the
    // 80-bit sum (0x004ce59c and 0x004ce5a0) and FMULP of the two sqrt results; ONE float
    // rounding happens at the FSTP [ESP+0x48] @0x004ce5b0 (F5/A967a: the reply used
    // sqrtf, which rounds the sums and each sqrt to float). The FST [ESP+0x54] spills at
    // 0x004ce5a4/0x004ce5aa are never reloaded (no FLD of that slot before FMULP; M140i-7
    // session 496 read the raw asm: [ESP+0x54]'s only later reader is the integer
    // MOV EDX,[ESP+0x54] @0x004ce6ad, and 0x004ce655 MOV [ESP+0x54],nCount overwrites it
    // first). Every FST-slot reload (FMUL dword 0x004ce56c..0x004ce586) re-reads a value
    // that was FLD'd from a float32 field, so those round trips are no-ops (M140i-7).
    // x87expr THIS session pins the association: ((m[4]^2+m[8]^2)+m[0]^2) and
    // ((m[2]^2+m[6]^2)+m[10]^2) (each square = field value x itself, exact in 80-bit).
    radius = (float)(x87_fsqrt(((ld)m[4] * (ld)m[4] + (ld)m[8] * (ld)m[8]) + (ld)m[0] * (ld)m[0])
                   * x87_fsqrt((ld)m[2] * (ld)m[2] + (ld)m[6] * (ld)m[6] + (ld)m[10] * (ld)m[10]));
    entry.radius = radius;                          // FSTP [ESP+0x48] @0x004ce5b0

    arr = self->entries;                            // 0x004ce52c, tested at 0x004ce5b6
    count = (arr != 0) ? arr->nCount : 0;           // 0x004ce5b8/0x004ce5bd
    found = -1;
    keep = 1;
    for (i = 0; i < count; i++) {                   // 0x004ce5c3 JLE / 0x004ce5fa JL
        ModelEntry *e = CDynArray_GetElementPtr(arr, i);         // 0x004ce5d1
        if (e->id == entry.id && CRT_stricmp(entry.name, e->name) == 0) {  // 0x004ce5dc, 0x004ce5e7
            found = i;
            // Keep the new record only when its radius is strictly larger (0x004ce758
            // FLD [ESP+0x48] = the STORED entry.radius, FCOMP [EDI+0x2c] + TEST AH,0x41:
            // JZ -> keep). Equal or smaller discards this clone; NaN -> keep=0 (C0|C3 set).
            keep = (entry.radius > e->radius) ? 1 : 0;
            break;
        }
    }
    // No match (or count <= 0) left found = -1 and keep = 1 in the asm (0x004ce5fc,
    // 0x004ce5ff), which the loop above already produces.
    if (keep == 0) {
        if (clone != 0) {                           // 0x004ce60c
            ModelProto_Dtor(clone);                 // 0x004ce616
            Mem_Free(clone);                      // 0x004ce61c
        }
        return 1;                                   // 0x004ce624 (old record stays)
    }

    if (found >= 0) {                               // replace in place (0x004ce703)
        ModelEntry *e = CDynArray_GetElementPtr(arr, found);     // 0x004ce70f
        if (e->model != 0)
            CallDeletingDtor(e->model, 1);          // 0x004ce721
        if (e->proto != 0)
            Modelmgr_FreeSubObject(e->proto, 1);    // 0x004ce72e (in-chunk direct call)
        Modelmgr_SetAt(arr, found, &entry);         // 0x004ce744 (in-chunk direct call)
        return 1;
    }

    // Append (0x004ce63b). A NULL container means nothing to add: return 1.
    if (arr == 0)
        return 1;                                   // 0x004ce647 -> 0x004ce749

    if (arr->nCount == arr->nCapacity) {            // 0x004ce653
        int32_t oldCap = arr->nCapacity;
        size_t newBytes = (size_t)(arr->nGrowBy + oldCap) * (size_t)arr->nElemSize;  // 0x004ce665
        size_t oldBytes = (size_t)oldCap * (size_t)arr->nElemSize;                   // 0x004ce668
        void *p = CRT_realloc(arr->pData, newBytes);            // 0x004ce670
        if (p == 0)                                 // 0x004ce67c -> 0x004ce749
            return 1;                               // 1998 leak: the clone is never freed
        arr->pData = p;                             // 0x004ce68f
        arr->nCapacity = oldCap + arr->nGrowBy;     // 0x004ce692
        if (arr->bZeroInit != 0)                    // 0x004ce695
            memset((char *)p + oldBytes, 0, newBytes - oldBytes);   // 0x004ce6a4 STOSD/STOSB
    }

    // The insert position the asm uses is nCount itself (EDX from [ESP+0x54], 0x004ce6ad),
    // so the shift it emits (0x004ce6be SUB EAX,EDX -> 0 -> JLE) is dead code; reproduced
    // instead of "fixed" because it shows what the original source asked for.
    {
        int32_t pos = arr->nCount;
        char *dst = (char *)arr->pData + (size_t)arr->nElemSize * (size_t)pos;  // 0x004ce6b6
        if (arr->nCount - pos > 0)                  // 0x004ce6c5
            CRT_memmove(dst, dst + arr->nElemSize,
                        (size_t)(arr->nCount - pos) * (size_t)arr->nElemSize);  // 0x004ce6d0
        memcpy(dst, &entry, (size_t)arr->nElemSize);// 0x004ce6e4
        arr->nCount = pos + 1;                      // 0x004ce6f1
    }
    return 1;
}
RE_REPLACE_SIG(0x004ce3b0, Modelmgr_AddRecord, "modelmgr", "83ec408b81");
// RE_SELFTEST_SKIP(0x004ce3b0): (M136ac s531, CALL sites from this session's
// strat_all.asm walk of 0x004ce3b0-0x004ce7d0) unconditional record clone
// via CALL 0x00523420 (Mem_Alloc 0xfc) at 0x004ce3f9 plus deep-array copies
// through CALL 0x005230f0 at 0x004ce49d/0x004ce4db, the container-fill chain
// CALL 0x004a2960 at 0x004ce519 and helper CALLs 0x004352b0 at 0x004ce5d1/
// 0x004ce70f, 0x00450320 at 0x004ce616, realloc 0x005231c0 at 0x004ce670 and
// the teardown legs CALL 0x004ce7d0/0x004ce780 - the heap nodes (data
// pointers stored into the container) are heap-valued on both sides and no
// deterministic fixture pins all of it (same refusal class as dialogs.cpp
// 0x004fd390 "unconditional Mem_Alloc + SKIP-chain callee").

// ---------------------------------------------------------------------------
// 0x004cfa50 - randomise the vertex positions of a locked D3D5 execute buffer.
// __fastcall(ECX = IDirect3DExecuteBuffer *, EDX = matrix float[16],
//            stack: seed, x_min, x_max, y_min, y_max, z_min, z_max; RET 0x1c).
// COM slots read from the asm (all stdcall with the callee popping):
//   GetExecuteData  CALL [EDX+0x1c] @0x004cfb67, arg = &D3DExecuteDataRaw (dwSize
//                   0x30 stored @0x004cfb5f after a 12-dword zeroing @0x004cfb50)
//   Lock            CALL [ECX+0x10] @0x004cfba7, arg = &D3DExecuteBufferDescRaw
//                   (dwSize 0x14 @0x004cfb9b after the zero stores @0x004cfb85..;
//                   failure returns at 0x004cfbae WITHOUT Unlock)
//   Unlock          PUSH EBX / CALL [ECX+0x14] @0x004cfcad - the ONLY Unlock site
//                   (vtable reloaded @0x004cfcaa; loop and vertex_count<=0 both
//                   reach it, RET 1 @0x004cfcb0)
// Vertex pointer = desc.lpData + exec_data.dwVertexOffset (@0x004cfbb9); a NULL
// result of that addition returns WITHOUT calling Unlock (1998 quirk, TEST/JZ
// @0x004cfbc1 - the buffer stays locked).
// ---------------------------------------------------------------------------
typedef int32_t (__attribute__((stdcall)) *ExecBufGetDataFn)(void *self, D3DExecuteDataRaw *out);
typedef int32_t (__attribute__((stdcall)) *ExecBufLockFn)(void *self, D3DExecuteBufferDescRaw *out);
typedef int32_t (__attribute__((stdcall)) *ExecBufUnlockFn)(void *self);

static int32_t __attribute__((fastcall)) Modelmgr_ReadFixedVertices(
    void *execBuf, const float *m, uint32_t seed,
    float xMin, float xMax, float yMin, float yMax, float zMin, float zMax)
{
    D3DExecuteDataRaw execData;
    D3DExecuteBufferDescRaw desc;
    void **vtbl;
    char *vertsBase;
    float *v;
    int32_t vertexCount;
    int32_t i;
    // H3 2026-11-14 (asm read THIS session at decomp lines 268781-268990): all nine
    // values are 32-bit float slots in the original - the three 1/sqrt reciprocals are
    // FSTP dword at 0x004cfac3/0x004cfb38/0x004cfb3c, the six range/offset values at
    // 0x004cfbfe/0x004cfc1c/0x004cfc28/0x004cfc2e/0x004cfc34/0x004cfc38, and the vertex
    // loop reloads them with dword operands every iteration (FLD/FMUL/FADD dword
    // 0x004cfc4a..0x004cfca5). `volatile` forces that store+reload: this TU is compiled
    // WITHOUT excess-precision=standard, so plain float locals may keep the unrounded
    // 80-bit value in a register (the `double` the code used before rounded the running
    // sums to 53 bits instead - see the ld expressions below).
    volatile float invX, invY, invZ;
    volatile float dx, dy, dz, ox, oy, oz;

    // The check runs BEFORE m is ever read: 0x004cfa58 TEST EBX,EBX / JNZ 0x004cfa67,
    // and the first reference to m (EDX) is the FLD [EDX+0x20] AT 0x004cfa67. A NULL
    // execBuf returns 0 (RET 0x1c @0x004cfa64) without touching the matrix, so it
    // must not fault even when m is NULL.
    if (execBuf == 0)                           // 0x004cfa58
        return 0;

    // The three inverse basis lengths (FLT_ONE 1.0f @0x0053d228 FDIVR'd at
    // 0x004cfabd/0x004cfb28/0x004cfb30 over the FSQRT (0x004cfab7/0x004cfb14/0x004cfb18)
    // of a sum of three squared matrix floats, 0x004cfa67..0x004cfb40). Everything up to
    // the FSTP dword stays 80-bit: each square is an exact 80-bit product of two float
    // loads, and the sqrt argument is NOT rounded to float first (0x004cfab9 FST stores
    // the sqrt but the FDIVR at 0x004cfabd divides with ST0, the 80-bit value).
    invX = (float)((ld)FLT_ONE / x87_fsqrt((((ld)m[4] * (ld)m[4]) + ((ld)m[8] * (ld)m[8])) + ((ld)m[0] * (ld)m[0])));
    invY = (float)((ld)FLT_ONE / x87_fsqrt((((ld)m[1] * (ld)m[1]) + ((ld)m[5] * (ld)m[5])) + ((ld)m[9] * (ld)m[9])));
    invZ = (float)((ld)FLT_ONE / x87_fsqrt((((ld)m[2] * (ld)m[2]) + ((ld)m[6] * (ld)m[6])) + ((ld)m[10] * (ld)m[10])));

    // PAIRING RESOLVED (M140i-7, session 496): x87expr.py 0x004cfa50 replays the FXCH
    // shuffle at 0x004cfa67..0x004cfb40 and prints the three sqrt arguments exactly as
    // ((m[4]^2+m[8]^2)+m[0]^2), ((m[1]^2+m[5]^2)+m[9]^2) and ((m[2]^2+m[6]^2)+m[10]^2)
    // - the per-column pairing of the code above, INCLUDING the addition nesting (the
    // third factor's m[9]^2 comes from FMUL dword [ESP+0x10] @0x004cfafe; the slot
    // 0x004cfa9e MOV wrote as [EDX+0x24]). The old deviation note's two hand decodes
    // were wrong, as they said. The rounding structure is re-confirmed THIS session:
    // 80-bit sums/FSQRT/FDIVR, three FSTP-dword reciprocals (0x004cfac3/0x004cfb38/
    // 0x004cfb3c), six FSTP-dword range/offset slots reloaded as dwords in the vertex
    // loop, and the loop terms (((randint * [0x0053d22c]) * span) + offset) + v
    // (x87expr 0x004cfc5f/0x004cfc80/0x004cfca5) - mirrored in the `ld` expressions
    // and the volatile float slots; FLD/FST of a float32 field value does not round.
    CRT_srand(seed);                            // the seed PUSH happens early
                                                // (MOV ECX,[ESP+0x60] @0x004cfa73,
                                                // PUSH ECX @0x004cfaa2), single
                                                // CALL 0x00528390 @0x004cfb42 with
                                                // ADD ESP,4 @0x004cfb49

    memset(&execData, 0, sizeof(execData));     // 12 zeroed dwords @0x004cfb50
    execData.dwSize = sizeof(execData);         // 0x30 @0x004cfb5f
    vtbl = *(void ***)execBuf;
    if (((ExecBufGetDataFn)vtbl[7])(execBuf, &execData) != 0)   // CALL [EDX+0x1c] @0x004cfb67
        return 0;

    vertexCount = (int32_t)execData.dwVertexCount;              // @0x004cfb7d
    vertsBase = 0;                                              // (offset added below)

    memset(&desc, 0, sizeof(desc));             // 5 zeroed dwords @0x004cfb85
    desc.dwSize = sizeof(desc);                 // 0x14 @0x004cfb9b
    vtbl = *(void ***)execBuf;                  // vtable reloaded @0x004cfb7b
    if (((ExecBufLockFn)vtbl[4])(execBuf, &desc) != 0)          // CALL [ECX+0x10] @0x004cfba7
        return 0;

    vertsBase = (char *)desc.lpData + execData.dwVertexOffset;  // @0x004cfbb9
    if (vertsBase == 0)                         // @0x004cfbc1: NO Unlock on this exit -
        return 0;                               // original keeps the buffer locked

    // Per axis (x shown, 0x004cfbcc..0x004cfc38): FLD xMax, FSUB dword xMin -> the
    // difference is 80-bit, FMUL dword with the float reciprocal slot, FSTP dword back
    // into the slot pair (the asm reuses the xMin/xMax arg slots as the dx/ox slots).
    dx = (float)(((ld)xMax - (ld)xMin) * (ld)invX);
    dy = (float)(((ld)yMax - (ld)yMin) * (ld)invY);
    dz = (float)(((ld)zMax - (ld)zMin) * (ld)invZ);
    ox = (float)((ld)invX * (ld)xMin);          // FMUL of the two float slots
    oy = (float)((ld)invY * (ld)yMin);
    oz = (float)((ld)invZ * (ld)zMin);

    if (vertexCount > 0) {                      // 0x004cfc3c JLE
        v = (float *)vertsBase;
        for (i = 0; i < vertexCount; i++) {     // stride 0x20 = 8 floats @0x004cfc8c
            // rand()*FLT_1_OVER_32767 (0x38000100 @0x0053d22c)*scale + offset + old:
            // FILD dword (the rand() result stored at 0x004cfc46), FMUL dword [0x0053d22c],
            // FMUL dword [dx slot], FADD dword [ox slot], FADD dword [vertex], FSTP dword
            // 0x004cfc4a..0x004cfc5f - one rounding to float at the very end, every
            // intermediate 80-bit (x87expr THIS session: (((r * s) * dx) + ox) + v).
            v[0] = (float)(((((ld)Crt_Rand() * (ld)FLT_1_OVER_32767) * (ld)dx) + (ld)ox) + (ld)v[0]);
            v[1] = (float)(((((ld)Crt_Rand() * (ld)FLT_1_OVER_32767) * (ld)dy) + (ld)oy) + (ld)v[1]);
            v[2] = (float)(((((ld)Crt_Rand() * (ld)FLT_1_OVER_32767) * (ld)dz) + (ld)oz) + (ld)v[2]);
            v += 8;
        }
    }

    vtbl = *(void ***)execBuf;                  // @0x004cfcaa
    ((ExecBufUnlockFn)vtbl[5])(execBuf);        // CALL [ECX+0x14]
    return 1;                                   // 0x004cfcb0
}
RE_REPLACE_SIG(0x004cfa50, Modelmgr_ReadFixedVertices, "modelmgr", "83ec50538b"); // 6-byte reply sig truncated to 5 (83 ec 50 53 8b [d9])

// ---------------------------------------------------------------------------
// 0x004cfe60 - grayscale palette from normal/light dot products.
// __fastcall(ECX = light dir float[3], EDX = normals (stride 0x0c),
//            stack: count, val_min, val_max; RET 0xc). Returns a malloc'd
// count-dword table of 0xffgggggg colors, or NULL when the allocation fails.
// SIG note: the reply's 6-byte sig "51538b5c240c" is PUSH ECX / PUSH EBX /
// MOV EBX,[ESP+0x0c] - the 0x0c is that instruction's disp8. Truncated to 5 bytes
// ("51538b5c24") because check_hooks demands sig length == patch length (5).
// ---------------------------------------------------------------------------
static uint32_t *__attribute__((fastcall)) Modelmgr_BuildGrayPalette(const float *lightDir,
                                                                     const float *normals,
                                                                     int32_t count,
                                                                     float valMin, float valMax)
{
    uint32_t *palette;
    const float *n;
    int32_t i;
    int32_t v;
    uint32_t c;

    palette = (uint32_t *)CRT_malloc((size_t)count * 4);        // LEA EAX,[EBX*4] @0x004cfe68
    if (palette == 0)
        return 0;

    // range = valMax - valMin rounded ONCE to a 32-bit float slot: FLD [ESP+0x1c] (valMax),
    // FSUB [ESP+0x18] (valMin), FSTP dword [ESP+0x14] @0x004cfe95 (the slot is the stack arg
    // E+0x4), and every later use is a FMUL/FADD of that FLOAT dword from memory
    // (0x004cfec6). volatile forces the store+reload under -fexcess-precision=fast (F5/A967b).
    volatile float range = valMax - valMin;
    if (count > 0) {                            // TEST EBX,JLE @0x004cfe99
        n = normals;
        for (i = 0; i < count; i++) {
            // dot = fabs(n.L) on the 80-bit FPU stack, the asm's FADDP grouping
            // ((n0*L0 + L2*n2) + n1*L1): FMUL/FADD of float dword operands + FABS,
            // 0x004cfea1..0x004cfec0. intensity = dot*range + valMin (0x004cfec6..).
            // The clamp: FXCH @0x004cfece puts valMax in ST0, FCOMP ST(1) @0x004cfed0,
            // TEST AH,0x1 (C0 = valMax < intensity OR unordered) @0x004cfed4: the
            // NOT-jz path clamps (FSTP + FLD valMax @0x004cfed9/0x004cfedb); a C
            // "valMax < intensity" would leave NaN unclamped (F5/A967b).
            ld dot = fabsl(((ld)n[0] * (ld)lightDir[0] + (ld)lightDir[2] * (ld)n[2]) +
                           (ld)n[1] * (ld)lightDir[1]);
            ld intensity = dot * (ld)range + (ld)valMin;
            if (!(intensity <= (ld)valMax))
                intensity = (ld)valMax;

            v = x87_ftol(intensity * (ld)FLT_255);  // FMUL float [0x0053d244] + CALL 0x005283d0
            if (v > 0xff)                       // CMP 0xff / JLE @0x004cfeea
                v = 0xff;
            // 0x004cfefb..0x004cff0c: OR ECX,0xffffff00; SHL 8; OR v; SHL 8; OR v
            c = ((uint32_t)v | 0xffffff00u) << 8;
            c |= (uint32_t)v;
            c = (c << 8) | (uint32_t)v;
            palette[i] = c;
            n += 3;                             // stride 0x0c
        }
    }
    return palette;
}
RE_REPLACE_SIG(0x004cfe60, Modelmgr_BuildGrayPalette, "modelmgr", "51538b5c24");
