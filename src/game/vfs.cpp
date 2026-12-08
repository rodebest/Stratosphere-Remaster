// VFS layer small functions (strat.exe). All verified against disassembly.
// Struct/field names now come from src/game/vfs.h (milestone I2); this pass only
// replaced byte-offset accesses with typed named-field accesses - the logic and
// the hook calling conventions are unchanged from the asm-verified versions.
// VFS_Close (0x4dbd80) is included below with its observer-iterator objects.
#include "../core/re.h"
#include "strat.h"
#include "../data/globals.h"
#include "vfs.h"
#include "observer.h"   // I11 chunk 1: CObserverList/Iterator methods are rebuilt there
#include <cstring>
#include <cstdlib>
#include <cstdarg>      // I11 chunk 1: LZH_FatalError va_list

typedef void *(__attribute__((fastcall)) *Fn_This4)(void *self, void *edx, int a, int b, int c, int d);
typedef void *(__attribute__((fastcall)) *Fn_This1)(void *self, void *edx, void *a);
typedef void (__attribute__((fastcall)) *Fn_Listener)(void *self, void *edx, int flag, int a, int b);

static inline void **vt(void *obj) { return *(void ***)obj; }

// 0x4de290: fastcall(ECX=stream, EDX=count), plain RET.
// Calls vtable[0] (thiscall, RET 0xc) of each non-null listener in 0x5e94d8..0x5e94e8
// (4 slots) with (1, stream->filename, count). `count` is the item count, not bytes.
static void __attribute__((fastcall)) VFS_NotifyRead(CVirtualFile *stream, int count) {
    void **p = g_VFSReadListeners_5e94d8;
    for (; p < (g_VFSReadListeners_5e94d8 + 4); p++) {
        void *l = *p;
        if (l) ((Fn_Listener)vt(l)[0])(l, 0, 1, (int)(uintptr_t)stream->filename, count);
    }
}
RE_REPLACE(0x4de290, VFS_NotifyRead, "vfs");

// 0x4de2c0: fastcall(ECX=stream, EDX=count), plain RET.
// Same as read notify but over listeners 0x5e5d18..0x5e5d28 and flag 0.
static void __attribute__((fastcall)) VFS_NotifyWrite(CVirtualFile *stream, int count) {
    void **p = g_VFSWriteListeners_5e5d18;
    for (; p < (g_VFSWriteListeners_5e5d18 + 4); p++) {
        void *l = *p;
        if (l) ((Fn_Listener)vt(l)[0])(l, 0, 0, (int)(uintptr_t)stream->filename, count);
    }
}
RE_REPLACE(0x4de2c0, VFS_NotifyWrite, "vfs");

// 0x4dbcf0: thiscall(this=CFileManager, a0..a3), RET 0x10.
// r = this->vt[+0x14](a0..a3) = CFileManager openFile4 (0x004dba70); arg semantics:
// a0 = path, a1 = mode ("rb"/"wb"...), a2/a3 = source .cpp file/line of the open call
// (CArchiveFile ctor 0x004dc3c0 stores them at stream +0x10/+0x14, see vfs.h).
// On success calls openFiles.vt[+0x0c](0x004de430, "add") with &r (may rewrite r);
// returns r (0 if open failed).
static void *__attribute__((fastcall)) VFS_Open(CFileManager *self, void *edx, int a0, int a1, int a2, int a3) {
    (void)edx;
    if (a0 && a1 && getenv("STRAT_RE_FORCE_RADAR_GEN")) {
        const char *path = (const char *)a0;
        const char *mode = (const char *)a1;
        if (strstr(path, "radar.lbm") && strcmp(mode, "rb") == 0) {
            re_log("VFS_Open: STRAT_RE_FORCE_RADAR_GEN active, simulating missing %s", path);
            return NULL;
        }
    }
    void *r = ((Fn_This4)self->vtable->openFile4)(self, 0, a0, a1, a2, a3);
    if (r) {
        CObserverList *openFiles = &self->openFiles;
        ((Fn_This1)vt(openFiles)[0xc / 4])(openFiles, 0, &r);
    }
    return r;
}
RE_REPLACE(0x4dbcf0, VFS_Open, "vfs");

// 0x4dbd30: thiscall(this=CFileManager, a0..a4), RET 0x14.
// Same shape as VFS_Open but through vt[+0x10] (0x004ddaa0, 5 stack args).
typedef void *(__attribute__((fastcall)) *Fn_This5)(void *self, void *edx, int a, int b, int c, int d, int e);
static void *__attribute__((fastcall)) VFS_Open5(CFileManager *self, void *edx, int a0, int a1, int a2, int a3, int a4) {
    (void)edx;
    void *r = ((Fn_This5)self->vtable->openFile5)(self, 0, a0, a1, a2, a3, a4);
    if (r) {
        CObserverList *openFiles = &self->openFiles;
        ((Fn_This1)vt(openFiles)[0xc / 4])(openFiles, 0, &r);
    }
    return r;
}
RE_REPLACE(0x4dbd30, VFS_Open5, "vfs");

// 0x4dbf40: CDiskFile::isOpen (vtable slot CVirtualFileVtbl::isOpen, +0x04 on
// vftable 0x0053d5c0). thiscall(this), plain RET. Returns (this->hFile != 0).
static int __attribute__((fastcall)) VFS_HasField18(CDiskFile *self) { return self->hFile != 0; }
RE_REPLACE(0x4dbf40, VFS_HasField18, "vfs");

// 0x4dc210: CMemMappedFile::isOpen (slot +0x04 on vftable 0x0053d5f8).
// thiscall(this), plain RET. Returns (this->mapView != 0).
static int __attribute__((fastcall)) VFS_HasField28(CMemMappedFile *self) { return self->mapView != 0; }
RE_REPLACE(0x4dc210, VFS_HasField28, "vfs");

// 0x4de2f0: thiscall(this=listener), plain RET. Stores listener in first null slot of
// 0x5e94d8..0x5e94e8 (no dedupe, silently ignored if full).
static void __attribute__((fastcall)) VFS_AddListener(void *l) {
    void **p = g_VFSReadListeners_5e94d8;
    for (; p < (g_VFSReadListeners_5e94d8 + 4); p++)
        if (!*p) { *p = l; return; }
}
RE_REPLACE(0x4de2f0, VFS_AddListener, "vfs");

// 0x4de310: thiscall(this=listener), plain RET. Clears first slot equal to listener.
static void __attribute__((fastcall)) VFS_RemoveListener(void *l) {
    void **p = g_VFSReadListeners_5e94d8;
    for (; p < (g_VFSReadListeners_5e94d8 + 4); p++)
        if (*p == l) { *p = 0; return; }
}
RE_REPLACE(0x4de310, VFS_RemoveListener, "vfs");

// ---------------------------------------------------------------------------------------
// VFS close (0x4dbd80) and its two small callees (CObserverList / CObserverListIterator
// machinery from vfs.h; the observer class itself belongs to milestone M032).

// 0x4dec60: thiscall(this=node, a, b), RET 0x8. Initialises a CObserverChainNode:
// prev(+0x00)=0, iterator(+0x04)=[ESP+4], next(+0x08)=[ESP+8] (0x004dec6a-73).
// Returns node in EAX (0x004dec64 MOV EAX,ECX). Convention re-verified for T1
// chunk 2 (session 87): the only caller 0x004dbde3 does PUSH ECX / PUSH EDX /
// CALL 0x004dec60 with NO ADD ESP after, and the callee ends RET 0x8 at
// 0x004dec76 - callee cleans. Declared __thiscall so GCC emits ret $0x8
// (the previous fastcall + dummy-EDX form ended in a plain RET). The only
// in-tree caller is the rebuilt VFS_Close below (0x4dbd80 is replaced, so no
// original code relies on the leftover ECX/EDX values either).
static CObserverChainNode *__attribute__((thiscall)) VFS_NodeInit(CObserverChainNode *node,
                                                                 CObserverListIterator *iter,
                                                                 CObserverChainNode *next) {
    node->prev = 0;
    node->iterator = iter;
    node->next = next;
    return node;
}
RE_REPLACE(0x4dec60, VFS_NodeInit, "vfs");

// 0x4dea60: thiscall(this=iterator, mode), RET 4. Iterator reset.
// direction=mode; if list != 0: current = mode ? head : tail. Then if current != 0:
// index = mode ? 0 : count-1, atEol=0, atBol=0; else index=-1, atEol=atBol=1.
static void __attribute__((fastcall)) VFS_IterReset(CObserverListIterator *self, void *edx, int mode) {
    (void)edx;
    CObserverList *c = self->list;
    self->direction = mode;
    if (c) self->current = mode ? c->head : c->tail;
    if (self->current) {
        self->index = mode ? 0 : c->count - 1;
        self->atEol = 0;
        self->atBol = 0;
    } else {
        self->index = -1;
        self->atEol = 1;
        self->atBol = 1;
    }
}
RE_REPLACE(0x4dea60, VFS_IterReset, "vfs");

typedef void (__attribute__((fastcall)) *Fn_Virt0)(void *self);
typedef void (__attribute__((fastcall)) *Fn_Virt1)(void *self, void *edx, int a);

// 0x4dbd80: thiscall(this=CFileManager, void **pp), RET 4, returns 0 (EAX).
// Builds a stack CObserverListIterator (vtable 0x0053d558 unregistered, list =
// &this->openFiles, index=-1, rest 0). If openFiles and its +0x04 flag are nonzero,
// a CObserverChainNode holding &it is allocated and pushed on openFiles.iteratorsHead
// (new->next = old head; the old head's prev is NOT updated); only stored if the
// allocation succeeded. Then vtable=0x0053d580, IterReset(it,1), it->vt[1]() (init).
// If !atEol, loop while current->data != *pp: it->vt[2]() (step) until atEol. If
// still !atEol, it->vt[8]() (found-cleanup). If *pp != 0 its vt[0](obj,1) is called
// (scalar deleting dtor, delete flag); *pp=0. Then vtable=0x0053d558 and, if
// registered, the chain node whose iterator==&it is searched in openFiles.iteratorsHead;
// if found it is unlinked (head fix, prev/next patching) and freed.
// Not-found / not-registered just returns 0.
static int __attribute__((fastcall)) VFS_Close(CFileManager *self, void *edx, void **pp) {
    (void)edx;
    CObserverListIterator it;
    CObserverList *openFiles = &self->openFiles;
    it.isRegistered = 0;
    it.list = openFiles;
    it.current = 0;
    it.index = -1;
    it.atBol = 0;
    it.atEol = 0;
    it.direction = 0;
    it.vtable = g_ObserverIterVftable_53d558;
    uint32_t reg = (openFiles != 0 && openFiles->unk_04 != 0) ? 1 : 0;
    it.isRegistered = reg;
    if (reg) {
        CObserverChainNode *node = (CObserverChainNode *)Mem_Alloc(0xc);
        if (node) {
            node = VFS_NodeInit(node, &it, openFiles->iteratorsHead);
            if (node) openFiles->iteratorsHead = node;
        }
    }
    it.vtable = g_ObserverIterRegVftable_53d580;
    VFS_IterReset(&it, 0, 1);
    ((Fn_Virt0)((void **)it.vtable)[1])(&it);
    if (it.atEol == 0) {
        while (it.atEol == 0 && it.current->data != *pp)
            ((Fn_Virt0)((void **)it.vtable)[2])(&it);
    }
    if (it.atEol == 0) ((Fn_Virt0)((void **)it.vtable)[8])(&it);
    void *obj = *pp;
    if (obj) ((Fn_Virt1)(*(void ***)obj)[0])(obj, 0, 1);
    reg = it.isRegistered;
    *pp = 0;
    it.vtable = g_ObserverIterVftable_53d558;
    if (reg) {
        CObserverChainNode *n = openFiles->iteratorsHead;
        while (n) {
            if (n->iterator == &it) {
                if (n == openFiles->iteratorsHead) openFiles->iteratorsHead = n->next;
                CObserverChainNode *prev = n->prev;
                if (prev) prev->next = n->next;
                CObserverChainNode *next = n->next;
                if (next) next->prev = n->prev;
                Mem_Free(n);
                break;
            }
            n = n->next;
        }
    }
    return 0;
}
RE_REPLACE(0x4dbd80, VFS_Close, "vfs");

// ---------------------------------------------------------------------------------------
// Milestone I10 chunk 2 (reply M030): CFileManager / CVirtualFile / CDiskFile small
// layer, 0x004db930..0x004dc0c0. All verified line-by-line against decomp/strat_all.asm
// in session 28 (2026-10-28); structs/fields come from src/game/vfs.h (milestone I2).
// Dtor-hook naming follows the repo convention (`*_ScalarDeletingDtor`, cf.
// observer.cpp / RE_NOTES "Ghidra renames"); the M030 reply's
// "..._ScalarDeletingDestructor" names are the same functions.

// ---- callees / IAT (conventions verified at the call sites in this chunk's asm) ----
// 0x004dd8e0 CFileManager_Destruct is REBUILT in this file (Milestone I11 chunk 1,
// below). Forward-declared here for CFileManager_ScalarDeletingDtor, whose asm calls
// it at 0x004dba93 (thiscall, RET 0 - no ADD ESP after the CALL).
static void __attribute__((thiscall)) CFileManager_Destruct(CFileManager *self);
// 0x004ddd90: thiscall(this, pArchiveSearchTable, nPass), RET 8 (PUSH pass then table,
// no ADD ESP after any of the five CALLs at 0x004db97a..0x004db9b2). REBUILT in this
// file since Milestone I11 chunk 2 (below); forward declaration for the ctor.
static void __attribute__((thiscall)) CFileManager_MountZprArchivesPass(CFileManager *self, const CZprMountSpec *specs, int32_t pass);
// Win32 import thunks: the asm calls the POINTER stored in the IAT slot
// (`CALL dword ptr [0x00600584/0x00600590/0x00600594]` - Ghidra resolves CloseHandle /
// CreateFileA / ReadFile at those sites), so load the slot and call through it.
// (RE_GLOBAL's generic `*(type *)addr` form does not parse for these function-pointer
// types, hence the explicit typedefs.)
// M128-fix-1 (standalone): 0x00600584/590/594 are slots in strat.exe's .idata; in
// build/strat_re.exe that range is our own .text (crtexe.c), so calling through the
// slot faults at launch (the intro died in CDiskFile_OpenWin32Handle at CreateFileA,
// VA 0x830084f8 execute fault). In the exe build the macros name cast wrappers
// (precedent: PropertySheetA_iat in d3dapp.cpp:451); their parameter lists match the
// typedefs below exactly, so every call site stays unchanged. kernel32 is always
// linked. The #else branch (proxy DLL) is byte-identical to the code before this fix.
#ifdef STRAT_STANDALONE
static inline int32_t CloseHandle_iat(void *h) { return (int32_t)CloseHandle((HANDLE)h); }
static inline void *CreateFileA_iat(const char *name, uint32_t access, uint32_t share, void *sec, uint32_t disp, uint32_t attrs, void *templ) {
    return CreateFileA(name, (DWORD)access, (DWORD)share, (LPSECURITY_ATTRIBUTES)sec, (DWORD)disp, (DWORD)attrs, (HANDLE)templ);
}
static inline int32_t ReadFile_iat(void *h, void *buf, uint32_t n, uint32_t *rd, void *ov) {
    return (int32_t)ReadFile((HANDLE)h, buf, (DWORD)n, (LPDWORD)rd, (LPOVERLAPPED)ov);
}
#define IAT_CloseHandle  CloseHandle_iat
#define IAT_CreateFileA  CreateFileA_iat
#define IAT_ReadFile     ReadFile_iat
#else
typedef int32_t (__stdcall *FnIATCloseHandle)(void *);
typedef void *(__stdcall *FnIATCreateFileA)(const char *, uint32_t, uint32_t, void *, uint32_t, uint32_t, void *);
typedef int32_t (__stdcall *FnIATReadFile)(void *, void *, uint32_t, uint32_t *, void *);
#define IAT_CloseHandle  (*(FnIATCloseHandle  *)(uintptr_t)0x00600584)
#define IAT_CreateFileA  (*(FnIATCreateFileA  *)(uintptr_t)0x00600590)
#define IAT_ReadFile     (*(FnIATReadFile     *)(uintptr_t)0x00600594)
#endif
// CRT helpers (game's own thunks; _strchr is Ghidra-named at 0x005291f0, and 0x0052a470
// is the case-insensitive compare also used as CRT_stricmp in image_dispatch.cpp).
#define CRT_strchr crt_strchr  // M124i bridge (was RE_FUNC at 0x005291f0)
#define CRT_stricmp crt_stricmp  // M124i bridge (was RE_FUNC at 0x0052a470)

// 0x004db930: cdecl, RET 0. Allocates the 0x2c-byte CFileManager via Mem_Alloc
// (PUSH 0x2c / CALL 0x00523420 at 0x004db931), zero/field-inits it (vtable 0x0053d4d8
// at 0x004db974, openFiles sub-object vtable 0x0053d4f0 + openFiles.unk_04 = 1 at
// 0x004db95a/0x004db94d), mounts .ZPR archives with 5 passes (table at 0x00567b50),
// then stores the singleton at 0x005eaec0 (0x004db9b7, or NULL on alloc failure at
// 0x004db9bf).
static void __cdecl CFileManager_CreateGlobalInstance() {
    CFileManager *pMgr = (CFileManager *)Mem_Alloc(sizeof(CFileManager));
    if (pMgr == 0) {
        g_pFileManager = 0;
        return;
    }
    pMgr->openFiles.unk_04 = 1;                        // [ESI+0x8]=0 then =1, 0x004db943/4d
    pMgr->openFiles.count = 0;                         // 0x004db947
    pMgr->openFiles.iteratorsHead = 0;                 // 0x004db94a
    pMgr->openFiles.head = 0;                          // 0x004db954
    pMgr->openFiles.tail = 0;                          // 0x004db957
    pMgr->openFiles.vtable = g_OpenFilesListVftable_53d4f0;       // 0x004db95a
    pMgr->archives = 0;                                // 0x004db968
    pMgr->numArchives = 0;                             // 0x004db96b
    pMgr->entries = 0;                                 // 0x004db96e
    pMgr->numEntries = 0;                              // 0x004db971
    pMgr->vtable = g_CFileManagerVftable_53d4d8;     // 0x004db974

    const CZprMountSpec *pArchiveSearchTable = g_ArchiveSearchTable_567b50;
    CFileManager_MountZprArchivesPass(pMgr, pArchiveSearchTable, 0);
    CFileManager_MountZprArchivesPass(pMgr, pArchiveSearchTable, 1);
    CFileManager_MountZprArchivesPass(pMgr, pArchiveSearchTable, 2);
    CFileManager_MountZprArchivesPass(pMgr, pArchiveSearchTable, 3);
    CFileManager_MountZprArchivesPass(pMgr, pArchiveSearchTable, 4);

    g_pFileManager = pMgr;
}
RE_REPLACE_SIG(0x004db930, CFileManager_CreateGlobalInstance, "vfs", "566a2ce8e8");

// 0x004db9d0: thiscall(this, pszFilename), RET 0x4. Inline strcmp (0x004db9df..0x004dba0a)
// against the literal "error.txt" (verified via Ghidra read_memory at 0x00567ca4) skips
// the lookup; else scan the 0x28-stride entries table (this+0x24, count this+0x28) with
// the game's _stricmp (0x0052a470, PUSH/PUSH/CALL/ADD ESP,8). On a match returns the
// entry's non-null-ness (LEA+SETNZ at 0x004dba3e..0x004dba4e), else 0.
static int32_t __attribute__((thiscall)) CFileManager_FileExistsInArchives(CFileManager *self, const char *pszFilename) {
    if (strcmp(pszFilename, STR_ErrorTxt) != 0) {
        int32_t i = 0;
        for (; i < self->numEntries; ++i) {
            if (CRT_stricmp(self->entries[i].filename, pszFilename) == 0)
                break;
        }
        if (i < self->numEntries)
            // LEA EAX,[base+i*0x28] + TEST EAX,EAX (0x004dba3e-49): the computed
            // address is tested, so do the sum as an integer; GCC folds a pointer
            // form (&entries[i] != 0) to true.
            return ((uintptr_t)self->entries + (uintptr_t)i * 0x28u != 0) ? 1 : 0;
    }
    return 0;
}
RE_REPLACE_SIG(0x004db9d0, CFileManager_FileExistsInArchives, "vfs", "538b5c2408");

// 0x004dba90: thiscall(this, flags), RET 0x4 (vftable 0x0053d4d8 slot +0x00).
// Destructs via 0x004dd8e0 (ECX=this, no stack args), frees this only if flags & 1
// (TEST byte [ESP+0x8],1 at 0x004dba98), returns this in EAX.
static CFileManager *__attribute__((thiscall)) CFileManager_ScalarDeletingDtor(CFileManager *self, uint32_t flags) {
    CFileManager_Destruct(self);
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;
}
RE_REPLACE_SIG(0x004dba90, CFileManager_ScalarDeletingDtor, "vfs", "568bf1e848");

// 0x004dbab0: cdecl, RET 0. If the singleton exists, invokes vtable slot +0x00
// (CALL dword [EAX] at 0x004dbabe, PUSH 0x1 = delete flag) and always clears
// 0x005eaec0 (0x004dbac0).
static void __cdecl CFileManager_DestroyGlobalInstance() {
    CFileManager *pMgr = g_pFileManager;
    if (pMgr != 0)
        ((CFileManager *(__attribute__((thiscall)) *)(CFileManager *, uint32_t))pMgr->vtable->slot_00)(pMgr, 1);
    g_pFileManager = 0;
}
RE_REPLACE_SIG(0x004dbab0, CFileManager_DestroyGlobalInstance, "vfs", "8b0dc0ae5e");

// 0x004dbad0: thiscall(this, flags), RET 0x4 (abstract CVirtualFile vftable 0x0053d508
// slot +0x00). Restores the base vtable at 0x004dbad6, frees the strdup'd strings at
// +0x04/+0x08/+0x10 via Mem_Free (0x00523220) - never +0x0c subMode (no store in the
// asm) - then conditionally frees this (flags & 1), returns this.
static CVirtualFile *__attribute__((thiscall)) CVirtualFile_ScalarDeletingDtor(CVirtualFile *self, uint32_t flags) {
    self->vtable = g_CVirtualFileVftable_53d508;
    if (self->filename != 0)
        Mem_Free(self->filename);
    if (self->mode != 0)
        Mem_Free(self->mode);
    if (self->sourceFile != 0)
        Mem_Free(self->sourceFile);
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;
}
RE_REPLACE_SIG(0x004dbad0, CVirtualFile_ScalarDeletingDtor, "vfs", "568bf18b46");

// 0x004dbbe0: thiscall(this, pszStr), RET 0x4 (vftable +0x24 writeString slot; the
// concrete vftables override it - CDiskFile uses 0x004dbe00). strlen is an inline
// SCASB loop (0x004dbbea..0x004dbbf7); calls vtable +0x2c Write(self, str, strlen, 1)
// (CALL [EAX + 0x2c] at 0x004dbbfc) and returns 0 iff exactly 1 item was written
// (DEC/NEG/SBB at 0x004dbbff..0x004dbc05 -> written == 1 ? 0 : -1).
static int32_t __attribute__((thiscall)) CVirtualFile_WriteString(CVirtualFile *self, const char *pszStr) {
    uint32_t len = (uint32_t)strlen(pszStr);
    int32_t written = self->vtable->Write(self, pszStr, (int32_t)len, 1);
    return (written == 1) ? 0 : -1;
}
RE_REPLACE_SIG(0x004dbbe0, CVirtualFile_WriteString, "vfs", "568b742408");

// 0x004dbed0: thiscall(this, flags), RET 0x4 (CDiskFile vftable 0x0053d5c0 slot +0x00).
// Sets the CDiskFile vtable (0x004dbed6), CloseHandle's the win32 handle +0x18 via IAT
// [0x00600584] and zeroes it, then the base teardown (vtable -> 0x0053d508 at
// 0x004dbef1, free +0x04/+0x08/+0x10, not +0x0c), conditional delete of this,
// returns this (same shape documented for CMemMappedFile's dtor 0x004dc180 in RE_NOTES).
static CDiskFile *__attribute__((thiscall)) CDiskFile_ScalarDeletingDtor(CDiskFile *self, uint32_t flags) {
    self->vtable = g_CDiskFileVftable_53d5c0;
    if (self->hFile != 0) {
        IAT_CloseHandle(self->hFile);
        self->hFile = 0;
    }
    self->vtable = g_CVirtualFileVftable_53d508;
    if (self->filename != 0)
        Mem_Free(self->filename);
    if (self->mode != 0)
        Mem_Free(self->mode);
    if (self->sourceFile != 0)
        Mem_Free(self->sourceFile);
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;
}
RE_REPLACE_SIG(0x004dbed0, CDiskFile_ScalarDeletingDtor, "vfs", "568bf18b46");

// 0x004dc000: thiscall(this, pBuffer, elemSize, elemCount), RET 0xc (CDiskFile vftable
// +0x20 Read). ReadFile via IAT [0x00600594] at 0x004dc027 with bytes = elemSize *
// elemCount (IMUL 0x004dc010); result = bytes-read iff ReadFile returned TRUE (0x004dc02d).
// eof (+0x1c) is set ONLY when the result is 0 AND elemSize > 0 AND elemCount > 0
// (0x004dc035..0x004dc041) - NOT on a short read (digest M030 correction, confirmed in
// the asm). Returns elemSize == 0 ? 0 : result / elemSize (unsigned DIV 0x004dc04e).
static uint32_t __attribute__((thiscall)) CDiskFile_Read(CDiskFile *self, void *pBuffer, uint32_t elemSize, uint32_t elemCount) {
    uint32_t bytesToRead = elemCount * elemSize;
    uint32_t bytesRead = bytesToRead;
    uint32_t result = (uint32_t)IAT_ReadFile(self->hFile, pBuffer, bytesToRead, &bytesRead, 0);
    if (result != 0)
        result = bytesRead;
    if (result == 0 && (int32_t)elemSize > 0 && (int32_t)elemCount > 0)
        self->eof = 1;
    if (elemSize == 0)
        return 0;
    return result / elemSize;
}
RE_REPLACE_SIG(0x004dc000, CDiskFile_Read, "vfs", "538b5c2410");

// 0x004dc0c0: thiscall(this, pszFilename, pszMode, shareFlag), RET 0xc. Clears eof
// (+0x1c, 0x004dc0cb) and append (+0x20, 0x004dc0d2); parses mode via game _strchr
// (0x005291f0): 'w' -> GENERIC_WRITE 0x40000000 + CREATE_ALWAYS 2; 'a' -> append=1
// (0x004dc100) + 0x40000000 + OPEN_ALWAYS 4; else '+' -> 0xc0000000 else 0x80000000,
// OPEN_EXISTING 3. shareFlag 0x20->1, 0x30->2, 0x40->3 (arithmetic form at
// 0x004dc13f..0x004dc14b), else 0. CreateFileA via IAT [0x00600590] (attrs 0x80, sec
// attrs/overlapped NULL); INVALID_HANDLE_VALUE maps to NULL (0x004dc170). RETURNS the
// handle in EAX - the +0x18 store is done by the callers (0x004ddc5b/0x004ddd2b).
static void *__attribute__((thiscall)) CDiskFile_OpenWin32Handle(CDiskFile *self, const char *pszFilename, const char *pszMode, int32_t shareFlag) {
    self->eof = 0;
    self->append = 0;

    uint32_t dwDesiredAccess;
    uint32_t dwCreationDisposition;
    if (CRT_strchr(pszMode, 'w') != 0) {
        dwDesiredAccess = 0x40000000;
        dwCreationDisposition = 2;
    } else if (CRT_strchr(pszMode, 'a') != 0) {
        self->append = 1;
        dwDesiredAccess = 0x40000000;
        dwCreationDisposition = 4;
    } else {
        dwDesiredAccess = (CRT_strchr(pszMode, '+') != 0) ? 0xc0000000 : 0x80000000;
        dwCreationDisposition = 3;
    }

    uint32_t dwShareMode;
    if (shareFlag == 0x20)
        dwShareMode = 1;
    else if (shareFlag == 0x30)
        dwShareMode = 2;
    else if (shareFlag == 0x40)
        dwShareMode = 3;
    else
        dwShareMode = 0;

    void *hFile = IAT_CreateFileA(pszFilename, dwDesiredAccess, dwShareMode, 0, dwCreationDisposition, 0x80, 0);
    if (hFile == (void *)(intptr_t)-1)
        hFile = 0;
    return hFile;
}
RE_REPLACE_SIG(0x004dc0c0, CDiskFile_OpenWin32Handle, "vfs", "56578b7c24");

// ---------------------------------------------------------------------------------------
// Milestone I11 chunk 1 (reply M031): .ZPR archive streams and the pmarc-5.x-style "LZH"
// decompressor. 12 of the 20 M031 functions are integrated here: 0x004dc180, 0x004dc330,
// 0x004dc3c0, 0x004dc570, 0x004dc750, 0x004dc790, 0x004dcb20, 0x004dcfc0, 0x004dd3d0,
// 0x004dd660, 0x004dd8e0, 0x004dda80 - every body re-verified line-by-line against
// decomp/strat_all.asm in this session (2026-10-28). The other eight M031 VAs
// (0x004ddaa0, 0x004ddd90, 0x004de340, 0x004de430, 0x004de520, 0x004de590, 0x004de6f0,
// 0x004de7c0) are integrated in the Milestone I11 chunk 2 section at the end of this
// file (also asm-re-verified in this session). Naming follows the repo convention
// (`*_ScalarDeletingDtor`, not the reply's "..._ScalarDeletingDestructor").
//
// Calling conventions (asm RET n; OPUS_MORNING_AUDIT 3.1: the bundled GCC's
// fastcall/thiscall/stdcall all callee-pop their stack args, matching MSVC /Gr):
//   0x004dc180 CMemMappedFile_ScalarDeletingDtor    thiscall(self, flags)      RET 4
//   0x004dc330 CMemMappedFile_CreateMapping         thiscall(self)             RET
//   0x004dc3c0 CArchiveFile_Construct               thiscall + 5 stack args    RET 0x14
//   0x004dc570 CArchiveFile_ScalarDeletingDtor      thiscall(self, flags)      RET 4
//   0x004dc750 LZH_FatalError                       cdecl varargs              RET
//   0x004dc790 LZH_ReadPtLenTable                   fastcall ECX=nn, EDX=nbit,
//                                                    stack: i_special           RET 4
//   0x004dcb20 LZH_DecodeBlock                      fastcall ECX=count,
//                                                    EDX=buffer                 RET
//   0x004dcfc0 LZH_ReadCLenTable                    fastcall()                 RET
//   0x004dd3d0 LZH_MakeDecodeTable                  fastcall ECX=nchar, EDX=bitlen,
//                                                    stack: tablebits, table    RET 8
//   0x004dd660 CArchiveFile_FillBufferOrDecompress  thiscall(self, flag)       RET 4
//   0x004dd8e0 CFileManager_Destruct                thiscall(self)             RET
//   0x004dda80 CZprArchiveEntry_Construct           thiscall(self)             RET

// ---- additional Win32 IAT thunks (FF 15 [0x006005xx] call sites in this chunk's asm) ----
// M128-fix-1 (standalone): same split as the block above (0x0060059c/598/548/544/520 are
// .idata slots in the 1998 image, .text in build/strat_re.exe; wrappers call the real
// APIs, call sites unchanged, #else byte-identical to the proxy code before this fix).
#ifdef STRAT_STANDALONE
static inline int32_t SetFilePointer_iat(void *h, int32_t dist, void *hi, uint32_t method) {
    return (int32_t)SetFilePointer((HANDLE)h, (LONG)dist, (PLONG)hi, (DWORD)method);
}
static inline int32_t WriteFile_iat(void *h, const void *buf, uint32_t n, uint32_t *wr, void *ov) {
    return (int32_t)WriteFile((HANDLE)h, (LPCVOID)buf, (DWORD)n, (LPDWORD)wr, (LPOVERLAPPED)ov);
}
static inline void *CreateFileMappingA_iat(void *h, void *sec, uint32_t protect, uint32_t sizeHi, uint32_t sizeLo, const char *name) {
    return CreateFileMappingA((HANDLE)h, (LPSECURITY_ATTRIBUTES)sec, (DWORD)protect, (DWORD)sizeHi, (DWORD)sizeLo, name);
}
static inline void *MapViewOfFile_iat(void *h, uint32_t access, uint32_t offHi, uint32_t offLo, uint32_t size) {
    return MapViewOfFile((HANDLE)h, (DWORD)access, (DWORD)offHi, (DWORD)offLo, (SIZE_T)size);
}
static inline int32_t UnmapViewOfFile_iat(void *pv) { return (int32_t)UnmapViewOfFile((LPCVOID)pv); }
#define IAT_SetFilePointer     SetFilePointer_iat
#define IAT_WriteFile          WriteFile_iat
#define IAT_CreateFileMappingA CreateFileMappingA_iat
#define IAT_MapViewOfFile      MapViewOfFile_iat
#define IAT_UnmapViewOfFile    UnmapViewOfFile_iat
#else
typedef int32_t (__stdcall *FnIATSetFilePointer)(void *, int32_t, void *, uint32_t);
typedef int32_t (__stdcall *FnIATWriteFile)(void *, const void *, uint32_t, uint32_t *, void *);
typedef void   *(__stdcall *FnIATCreateFileMappingA)(void *, void *, uint32_t, uint32_t, uint32_t, const char *);
typedef void   *(__stdcall *FnIATMapViewOfFile)(void *, uint32_t, uint32_t, uint32_t, uint32_t);
typedef int32_t (__stdcall *FnIATUnmapViewOfFile)(void *);
#define IAT_SetFilePointer     (*(FnIATSetFilePointer     *)(uintptr_t)0x0060059c)
#define IAT_WriteFile          (*(FnIATWriteFile          *)(uintptr_t)0x00600598)
#define IAT_CreateFileMappingA (*(FnIATCreateFileMappingA *)(uintptr_t)0x00600548)
#define IAT_MapViewOfFile      (*(FnIATMapViewOfFile      *)(uintptr_t)0x00600544)
#define IAT_UnmapViewOfFile    (*(FnIATUnmapViewOfFile    *)(uintptr_t)0x00600520)
#endif

// ---- CRT thunks called by this chunk (game's own cdecl wrappers; Ghidra names) ----
#define CRT_strdup crt_strdup  // M124i bridge (was RE_FUNC at 0x00536e60)
#define CRT_strpbrk crt_strpbrk  // M124i bridge (was RE_FUNC at 0x00529320)
#define CRT_fseek crt_fseek  // M124i bridge (was RE_FUNC at 0x00529800)
#define CRT_fread crt_fread  // M124i bridge (was RE_FUNC at 0x00529680)
#define CRT_fclose crt_fclose  // M124i bridge (was RE_FUNC at 0x005298e0)
#define CRT_fputc crt_fputc  // M124i bridge (was RE_FUNC at 0x00529580)
#define CRT_vfprintf crt_vfprintf  // M124i bridge (was RE_FUNC at 0x005294d0)
#define CRT_exit crt_exit  // M124i bridge (was RE_FUNC at 0x00529390)
#ifndef CRT_malloc // (msound.h defines the same token for 0x005230f0)
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
#endif

// ---- statics referenced by this chunk ----
// In src/data/globals.h: Strat_Stderr (0x0056fd80 - LZH_FatalError's first instruction is
// PUSH 0x0056fd80, sig bytes 6880fd5600, so the CRT stderr FILE object ITSELF, a static
// _iob entry, not a pointer slot; this file used to call it STRAT_STDERR),
// STR_WriteAppendChars (0x00567cb0 = "wa+", the CRT_strpbrk mode chars CArchiveFile_Construct
// refuses) and STR_LzhBadTable (0x00567cb4 = "Bad table", the LZH_MakeDecodeTable fatal
// message) - contents read with Ghidra read_memory 0x00567ca4 on 2026-10-30.

// 0x004de520: thiscall(self), RET - no ADD ESP at the call sites 0x004dd967/0x004dda5b.
// REBUILT in this file since Milestone I11 chunk 2 (below); forward declaration for
// CFileManager_Destruct.
static void __attribute__((thiscall)) CObserverListIterator_Destruct(CObserverListIterator *self);

// ---- LZH decompressor state (BSS globals; every address appears as a direct memory
// operand in this chunk's asm, e.g. 66 8B 15 D0 94 5E 00 = MOV DX,[0x005e94d0] at the
// 0x004dcfc0 entry). The trees/tables are plain static buffers, no heap. All of the
// g_Lzh* names are in src/data/globals.h, together with the read/write notify listener
// arrays g_VFSReadListeners_5e94d8 and g_VFSWriteListeners_5e5d18. ----

// ---- forward declarations for cross-references inside this chunk ----
static void __attribute__((thiscall)) CArchiveFile_FillBufferOrDecompress(CArchiveFile *self, int32_t doDecompress);
static void __attribute__((thiscall)) CZprArchiveEntry_Construct(CZprArchiveEntry *self);
static void __attribute__((fastcall)) LZH_ReadPtLenTable(int32_t nn, int32_t nbit, int32_t iSpecial);
static void __attribute__((fastcall)) LZH_DecodeBlock(int32_t count, uint8_t *buffer);
static void __attribute__((fastcall)) LZH_ReadCLenTable(void);
static void __attribute__((fastcall)) LZH_MakeDecodeTable(int32_t nchar, uint8_t *bitlen, int32_t tablebits, uint16_t *table);

// scalar deleting dtor of the CVirtualFile subclasses, vtable slot +0x00 (thiscall,
// RET 4); indirect through file->vtable->slot_00 in CFileManager_Destruct 0x004dd938.
typedef CVirtualFile *(__attribute__((thiscall)) *FileDeletingDtorFn)(CVirtualFile *, uint32_t);

// 0x004dc180: thiscall(self, flags), RET 4. Layered CMemMappedFile/CDiskFile/CVirtualFile
// destructor compiled inline (vtable stores 0x0053d5f8 at 0x004dc186, 0x0053d5c0 before
// the hFile close, 0x0053d508 before the string frees - the CDiskFile dtor 0x004dbed0
// above is the same shape). UnmapViewOfFile(+0x28) via IAT [0x00600520];
// CloseHandle(+0x24) via IAT [0x00600584] WITHOUT zeroing +0x24 (re-verified this
// session: no MOV [ESI+0x24],0 between the CALL and the next vtable store);
// CloseHandle(+0x18) and zeroes +0x18. Then the base teardown frees +0x04/+0x08/+0x10
// (never +0x0c) and conditionally frees self (flags & 1), returning self in EAX.
static CMemMappedFile *__attribute__((thiscall)) CMemMappedFile_ScalarDeletingDtor(CMemMappedFile *self, uint32_t flags) {
    self->vtable = g_CMemMappedFileVftable_53d5f8;
    if (self->mapView != 0)
        IAT_UnmapViewOfFile(self->mapView);
    if (self->hMapping != 0)
        IAT_CloseHandle(self->hMapping);          // +0x24 NOT zeroed (0x004dc1a2 site)
    self->vtable = g_CDiskFileVftable_53d5c0;
    if (self->hFile != 0) {
        IAT_CloseHandle(self->hFile);
        self->hFile = 0;
    }
    self->vtable = g_CVirtualFileVftable_53d508;
    if (self->filename != 0)
        Mem_Free(self->filename);
    if (self->mode != 0)
        Mem_Free(self->mode);
    if (self->sourceFile != 0)
        Mem_Free(self->sourceFile);
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;
}
RE_REPLACE_SIG(0x004dc180, CMemMappedFile_ScalarDeletingDtor, "vfs", "568bf1578b");

// 0x004dc330: thiscall(self), RET. Zeroes +0x2c/+0x24/+0x28 (0x004dc338/40/47), then
// only when mode(+0x08) contains 'r' AND NOT '+': with hFile != 0 does
// fileSize = SetFilePointer(hFile,0,0,FILE_END=2) via IAT [0x0060059c] (0x004dc388),
// vtable Seek(self,0,0) (+0x10 slot, CALL [EAX+0x10] at 0x004dc395), and
// CreateFileMappingA(hFile,0,PAGE_READONLY=2,0,0,0) via IAT [0x00600548] -> +0x24.
// Outside the hFile guard: if +0x24 != 0, mapView = MapViewOfFile(+0x24,
// FILE_MAP_READ=4,0,0,0) via IAT [0x00600544] (0x004dc3bb).
static void __attribute__((thiscall)) CMemMappedFile_CreateMapping(CMemMappedFile *self) {
    self->hMapping = 0;
    self->mapView = 0;
    self->fileSize = 0;
    if (CRT_strchr(self->mode, 'r') != 0 && CRT_strchr(self->mode, '+') == 0) {
        if (self->hFile != 0) {
            self->fileSize = (uint32_t)IAT_SetFilePointer(self->hFile, 0, 0, 2); // FILE_END
            self->vtable->Seek(self, 0, 0);
            self->hMapping = IAT_CreateFileMappingA(self->hFile, 0, 2 /*PAGE_READONLY*/, 0, 0, 0);
        }
        if (self->hMapping != 0)
            self->mapView = IAT_MapViewOfFile(self->hMapping, 4 /*FILE_MAP_READ*/, 0, 0, 0);
    }
}
RE_REPLACE_SIG(0x004dc330, CMemMappedFile_CreateMapping, "vfs", "568bf16a72");

// 0x004dc3c0: thiscall(self, entry, mode, shareFlags, sourceFile, sourceLine), RET 0x14
// (5 stack args; PUSH/arg layout seen at the 0x004dba70-side call sites). Base init
// first (vtable 0x0053d508, strdup of entry->filename / mode / sourceFile, sourceLine
// stored; subMode = mode after an in-place-truncated '~' - 0x004dc415..0x004dc435),
// then the CArchiveFile vtable 0x0053d630 (0x004dc440) and zeroing +0x18/+0x1c/+0x20/
// +0x24 (0x004dc446..0x004dc45b). Accept path (all guards from 0x004dc461..0x004dc4a2):
// entry != 0, mode has none of the 0x00567cb0 chars (CRT_strpbrk), mode contains 'r',
// entry->shareFlags (+0x24) not 0x30 and not 0x10, and (entry->refCount == 0 ||
// entry->shareFlags == shareFlags). Then entry stored +0x18, refCount++ (0x004dc4ae,
// INC dword [ESI+0x20]), entry->shareFlags = shareFlags, bufferSize = method==0 ?
// 0x2000 : method==1 ? entry->uncompressedSize (0x004dc4c5/cd; method 2 leaves the
// field 0), buffer = Mem_Alloc(bufferSize), and CArchiveFile_FillBufferOrDecompress
// (self, 1) at 0x004dc4e7. Returns self (MOV EAX,EDI before RET).
static CArchiveFile *__attribute__((thiscall)) CArchiveFile_Construct(CArchiveFile *self, CZprArchiveEntry *entry, const char *mode, int32_t shareFlags, const char *sourceFile, int32_t sourceLine) {
    const char *entryName = (entry != 0) ? entry->filename : 0;
    self->vtable = g_CVirtualFileVftable_53d508;
    self->filename = (entryName != 0) ? CRT_strdup(entryName) : 0;
    self->mode = (mode != 0) ? CRT_strdup(mode) : 0;
    char *tilde = (self->mode != 0) ? CRT_strchr(self->mode, '~') : 0;
    self->subMode = tilde;
    if (tilde != 0) {
        *tilde = '\0';
        self->subMode = self->subMode + 1;
    }
    self->sourceFile = (sourceFile != 0) ? CRT_strdup(sourceFile) : 0;
    self->sourceLine = sourceLine;

    self->vtable = g_CArchiveFileVftable_53d630;
    self->entry = 0;
    self->position = 0;
    self->buffer = 0;
    self->bufferPos = 0;
    if (entry != 0) {
        if (CRT_strpbrk(self->mode, STR_WriteAppendChars) == 0) {
            if (CRT_strchr(self->mode, 'r') != 0) {
                int32_t curShare = entry->shareFlags;
                if (curShare != 0x30 && curShare != 0x10 && (entry->refCount == 0 || curShare == shareFlags)) {
                    self->entry = entry;
                    entry->refCount++;
                    self->entry->shareFlags = shareFlags;
                    int32_t compType = self->entry->compressionType;
                    if (compType == 0)
                        self->bufferSize = 0x2000;
                    else if (compType == 1)
                        self->bufferSize = (uint32_t)self->entry->uncompressedSize;
                    self->buffer = Mem_Alloc(self->bufferSize);
                    CArchiveFile_FillBufferOrDecompress(self, 1);
                }
            }
        }
    }
    return self;
}
RE_REPLACE_SIG(0x004dc3c0, CArchiveFile_Construct, "vfs", "5356578b7c");

// 0x004dc570: thiscall(self, flags), RET 4. CArchiveFile vtable 0x0053d630 (0x004dc576),
// free +0x20 buffer, entry->refCount-- and entry->shareFlags = 0 when it reaches 0
// (0x004dc588..0x004dc59c), then the CVirtualFile base teardown (vtable -> 0x0053d508,
// free +0x04/+0x08/+0x10, not +0x0c), conditional delete of self, returns self.
static CArchiveFile *__attribute__((thiscall)) CArchiveFile_ScalarDeletingDtor(CArchiveFile *self, uint32_t flags) {
    self->vtable = g_CArchiveFileVftable_53d630;
    if (self->buffer != 0)
        Mem_Free(self->buffer);
    if (self->entry != 0) {
        self->entry->refCount--;
        if (self->entry->refCount == 0)
            self->entry->shareFlags = 0;
    }
    self->vtable = g_CVirtualFileVftable_53d508;
    if (self->filename != 0)
        Mem_Free(self->filename);
    if (self->mode != 0)
        Mem_Free(self->mode);
    if (self->sourceFile != 0)
        Mem_Free(self->sourceFile);
    if ((flags & 1u) != 0)
        Mem_Free(self);
    return self;
}
RE_REPLACE_SIG(0x004dc570, CArchiveFile_ScalarDeletingDtor, "vfs", "568bf18b46");

// 0x004dc750: cdecl varargs, RET. Entry bytes 68 80 FD 56 00 = PUSH 0x0056fd80 (the
// static stderr FILE object). Body (0x004dc750..0x004dc78e): CRT_fputc('\n', stderr),
// CRT_vfprintf(stderr, fmt, ap), CRT_fputc('\n', stderr), then CRT_exit(1) - the
// va_start is just the caller-slot read; va_end is a no-op in both ABIs.
static void __cdecl LZH_FatalError(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    CRT_fputc('\n', Strat_Stderr);
    CRT_vfprintf(Strat_Stderr, fmt, ap);
    CRT_fputc('\n', Strat_Stderr);
    va_end(ap);
    CRT_exit(1);
}
RE_REPLACE_SIG(0x004dc750, LZH_FatalError, "vfs", "6880fd5600");

// LZH bit reader, inlined at 0x004dcba4..0x004dcc12 (FillBuf) and 0x004dcb44
// (GetBits) in the DecodeBlock dump this session: bitbuf/subbitbuf/bitcount as globals,
// input byte pulled from *inptr while compSize != 0, else subbitbuf stays 0.
static inline void LZH_FillBuf(int16_t n) {
    uint16_t bitbuf = g_LzhBitBuf << n;
    int16_t bitcount = g_LzhBitCount;
    while (n > bitcount) {
        n = (int16_t)(n - bitcount);
        bitbuf |= (uint16_t)(g_LzhSubBitBuf << n);
        g_LzhBitBuf = bitbuf;
        if (g_LzhCompSize != 0) {
            g_LzhCompSize--;
            g_LzhSubBitBuf = *g_LzhInPtr++;
        } else {
            g_LzhSubBitBuf = 0;
        }
        bitcount = 8;
        g_LzhBitCount = 8;
    }
    bitcount = (int16_t)(bitcount - n);
    g_LzhBitCount = bitcount;
    g_LzhBitBuf = bitbuf | (uint16_t)(g_LzhSubBitBuf >> bitcount);
}

static inline uint16_t LZH_GetBits(int16_t n) {
    uint16_t x = g_LzhBitBuf >> (16 - n);
    LZH_FillBuf(n);
    return x;
}

// 0x004dc790: fastcall(ECX=nn, EDX=nbit, stack: i_special), RET 4. n = GetBits(nbit);
// n == 0 -> single code c = GetBits(nbit) broadcast: memset(pt_len, 0, nn) then all
// 256 ptTable entries := c (0x004dc7d6..0x004dc7ff), return. Main loop
// (0x004dc806..): c = bitbuf >> 13; c == 7 -> extend by testing bits 0x1000.. down
// (c++ per set bit); FillBuf(c < 7 ? 3 : c - 3); ptLen[i++] = c; when i reaches
// i_special: zeros = GetBits(2) - 1 and that many (>= 0) ptLen entries are zeroed
// (i_special = 3 for the code-length alphabet, -1 for the distance alphabet so the
// comparison i == -1 never fires). Tail memset to nn, then
// LZH_MakeDecodeTable(nn, ptLen, 8, ptTable) at 0x004dc95a.
static void __attribute__((fastcall)) LZH_ReadPtLenTable(int32_t nn, int32_t nbit, int32_t iSpecial) {
    // M145-32 (aistudio review row CALLER_REG_WIDTH_MISMATCH): the 1998 code
    // stores nn as a WORD (0x004dc7a0 `66894c240c MOV word ptr [ESP+0xc],CX`)
    // and reloads it as a word for the memset/tail gates (0x004dc8fb MOVSX and
    // the CMP word [E-0x8] group at 0x004dcae2), so the incoming ECX upper half
    // is DISCARDED. Both callers set it with full 32-bit immediates
    // (0x004dcc29 MOV ECX,0x13 / 0x004dcc4e MOV ECX,0xe, read THIS session),
    // so no shipped caller diverges - the truncation just mirrors the word.
    nn = (int16_t)nn;
    int16_t n = (int16_t)LZH_GetBits((int16_t)nbit);
    if (n == 0) {
        int16_t c = (int16_t)LZH_GetBits((int16_t)nbit);
        if (nn > 0)
            memset(g_LzhPtLen, 0, (size_t)nn);
        for (int i = 0; i < 256; i++)
            g_LzhPtTable[i] = (uint16_t)c;
        return;
    }

    int16_t i = 0;
    while (i < n) {
        int c = g_LzhBitBuf >> 13;
        if (c == 7) {
            uint16_t mask = 0x1000;
            while ((mask & g_LzhBitBuf) != 0) {
                mask >>= 1;
                c++;
            }
        }
        LZH_FillBuf((int16_t)((c < 7) ? 3 : (c - 3)));
        g_LzhPtLen[i++] = (uint8_t)c;
        if (i == (int16_t)iSpecial) {
            int16_t zeros = (int16_t)LZH_GetBits(2) - 1;
            while (zeros >= 0) {
                g_LzhPtLen[i++] = 0;
                zeros--;
            }
        }
    }
    if (i < nn)
        memset(g_LzhPtLen + i, 0, (size_t)(nn - i));
    LZH_MakeDecodeTable(nn, g_LzhPtLen, 8, g_LzhPtTable);
}
RE_REPLACE_SIG(0x004dc790, LZH_ReadPtLenTable, "vfs", "83ec0c5355");

// 0x004dcb20: fastcall(ECX=count, EDX=buffer), RET. Full body spot-checked against the
// 240-line dump this session. Copies a pending match run first (decodeCount, wrap
// 0x1fff); when the block header expires (blockSize == 0) reads the three tables:
// pt-alphabet (19,5,special 3), c_len, pt-alphabet (14,4,special -1), then block--.
// Literal/length: j = cTable[bitbuf >> 4]; j >= 0x1fe walks the left/right tree
// (mask 0x0008 down); FillBuf(cLen[j]); j <= 0xff is a literal, else
// decodeCount = j - (0x100 - 3), distance code pt = ptTable[bitbuf >> 8] with the
// same walk at threshold 14 / mask 0x0080 reusing the pt_tbl/pt_len decode, and
// p = pt == 0 ? 0 : (1 << (pt - 1)) + GetBits(pt - 1); decodeIndex = (r - p - 1) &
// 0x1fff; copy loop with the same wrap, returning early when r == count.
static void __attribute__((fastcall)) LZH_DecodeBlock(int32_t count, uint8_t *buffer) {
    uint16_t r = 0;
    // The early-return compares the 16-bit count only: 004dcb34 MOV word [ESP+0x12],CX
    // and CMP BP,CX / JZ return at 004dcb67-70 (also 004dcb.. in both copy loops). An
    // int32 count with a set upper half is never equal to r(ushort), so the C copied
    // past the buffer (diff_emulate end 5/200 WRITE_UNMAPPED at newcode body+0x180;
    // 127i-17 session 406).
    const uint16_t n = (uint16_t)count;

    while (--g_LzhDecodeCount >= 0) {
        buffer[r] = buffer[g_LzhDecodeIndex];
        g_LzhDecodeIndex = (uint16_t)((g_LzhDecodeIndex + 1) & 0x1fff);
        if (++r == n)
            return;
    }

    for (;;) {
        if (g_LzhBlockSize == 0) {
            g_LzhBlockSize = LZH_GetBits(16);
            LZH_ReadPtLenTable(19, 5, 3);
            LZH_ReadCLenTable();
            LZH_ReadPtLenTable(14, 4, -1);
        }
        g_LzhBlockSize--;
        uint16_t j = g_LzhCTable[g_LzhBitBuf >> 4];
        if (j >= 0x1fe) {
            uint16_t mask = 0x0008;
            do {
                if ((g_LzhBitBuf & mask) != 0)
                    j = g_LzhRight[j];
                else
                    j = g_LzhLeft[j];
                mask >>= 1;
            } while (j >= 0x1fe);
        }
        LZH_FillBuf(g_LzhCLen[j]);

        if (j <= 0xff) {
            buffer[r] = (uint8_t)j;
            if (++r == n)
                return;
        } else {
            g_LzhDecodeCount = (int16_t)(j - (0x100 - 3));
            uint16_t pt = g_LzhPtTable[g_LzhBitBuf >> 8];
            if (pt >= 14) {
                uint16_t mask = 0x0080;
                do {
                    if ((g_LzhBitBuf & mask) != 0)
                        pt = g_LzhRight[pt];
                    else
                        pt = g_LzhLeft[pt];
                    mask >>= 1;
                } while (pt >= 14);
            }
            LZH_FillBuf(g_LzhPtLen[pt]);
            uint16_t p = pt;
            if (pt != 0)
                p = (uint16_t)((1U << (pt - 1)) + LZH_GetBits((int16_t)(pt - 1)));
            g_LzhDecodeIndex = (uint16_t)((r - p - 1) & 0x1fff);
            while (--g_LzhDecodeCount >= 0) {
                buffer[r] = buffer[g_LzhDecodeIndex];
                g_LzhDecodeIndex = (uint16_t)((g_LzhDecodeIndex + 1) & 0x1fff);
                if (++r == n)
                    return;
            }
        }
    }
}
RE_REPLACE_SIG(0x004dcb20, LZH_DecodeBlock, "vfs", "83ec105355");

// 0x004dcfc0: fastcall(), RET. Entry 83 EC 0C / 66 8B 15 D0 94 5E 00 (MOV DX,[bitcount])
// - the body re-reads bitcount through FillBuf, so the C matches. n = GetBits(9);
// n == 0 -> single 9-bit code broadcast into all 4096 cTable entries after
// memset(cLen, 0, 0x1fe). Else decode 510-symbol code lengths through the pt table
// (threshold 19, mask 0x0080, FillBuf(ptLen[c])); c <= 2 are repeat-zero runs
// (0 -> 1 zero, 1 -> GetBits(4)+3, 2 -> GetBits(9)+20), else length c-2. Tail memset,
// then LZH_MakeDecodeTable(0x1fe, cLen, 12, cTable) at 0x004dd3b5.
static void __attribute__((fastcall)) LZH_ReadCLenTable(void) {
    int16_t n = (int16_t)LZH_GetBits(9);
    if (n == 0) {
        uint16_t c = LZH_GetBits(9);
        memset(g_LzhCLen, 0, 0x1fe);
        for (int i = 0; i < 4096; i++)
            g_LzhCTable[i] = c;
        return;
    }

    int16_t i = 0;
    while (i < n) {
        int16_t c = (int16_t)g_LzhPtTable[g_LzhBitBuf >> 8];
        if (c >= 19) {
            uint16_t mask = 0x0080;
            do {
                if ((g_LzhBitBuf & mask) != 0)
                    c = (int16_t)g_LzhRight[c];
                else
                    c = (int16_t)g_LzhLeft[c];
                mask >>= 1;
            } while (c >= 19);
        }
        LZH_FillBuf(g_LzhPtLen[c]);
        if (c <= 2) {
            if (c == 0)
                c = 1;
            else if (c == 1)
                c = (int16_t)(LZH_GetBits(4) + 3);
            else
                c = (int16_t)(LZH_GetBits(9) + 20);
            while (--c >= 0)
                g_LzhCLen[i++] = 0;
        } else {
            g_LzhCLen[i++] = (uint8_t)(c - 2);
        }
    }
    if (i < 0x1fe)
        memset(g_LzhCLen + i, 0, (size_t)(0x1fe - i));
    LZH_MakeDecodeTable(0x1fe, g_LzhCLen, 12, g_LzhCTable);
}
RE_REPLACE_SIG(0x004dcfc0, LZH_ReadCLenTable, "vfs", "83ec0c668b");

// 0x004dd3d0: fastcall(ECX=nchar, EDX=bitlen, stack: tablebits, table), RET 8.
// Canonical-Huffman builder (frame locals count[17]/weight[17]/start[18] after
// SUB ESP,0x60 at entry 83 EC 60). Over-complete code -> start[17] != 0 test at
// 0x004dd4a5 calls LZH_FatalError(0x00567cb4 "Bad table") (exit, so no return here).
// Direct part start[tablebits+1] >> jutbits .. 1<<tablebits pre-zeroed (both guards
// from 0x004dd505..0x004dd521); codes longer than tablebits allocate tree nodes into
// left/right (avail starts at nchar, node = avail++ with both children 0, descend by
// k & mask with mask = 1 << (15 - tablebits), k <<= 1 per level) and store the symbol
// at the leaf; start[len] = nextcode advances the canonical code.
static void __attribute__((fastcall)) LZH_MakeDecodeTable(int32_t nchar, uint8_t *bitlen, int32_t tablebits, uint16_t *table) {
    uint16_t count[17];
    uint16_t weight[17];
    uint16_t start[18];

    // The original reads BOTH count args as 16-bit signed: nchar via 004dd3d8 MOV DX,CX
    // + 004dd3eb MOVSX ESI,DX (loop gates 004dd3f7 TEST/JLE and 004dd416 CMP EAX,ESI/JL,
    // EAX = i & 0xffff), tablebits via 004dd461 MOV EAX,[ESP+0x74] + 004dd46a MOVSX
    // EBX,AX. The shifts derived from them (SUB ECX,EAX then SHL/SHR) only use the low
    // 5 bits, so masking agrees either way. With a seeded upper half set in ECX the
    // int32 C looped past a bitlen[] read on unmapped EDX (diff_emulate end 31/200,
    // fault at newcode body+0xf0; 127i-17 session 406).
    nchar = (int16_t)nchar;
    tablebits = (int16_t)tablebits;

    for (int i = 1; i <= 16; i++)
        count[i] = 0;
    for (int i = 0; i < nchar; i++)
        count[bitlen[i]]++;

    start[1] = 0;
    for (int i = 1; i <= 16; i++)
        start[i + 1] = (uint16_t)(start[i] + (count[i] << (16 - i)));
    if (start[17] != 0)
        LZH_FatalError(STR_LzhBadTable);

    int jutbits = 16 - tablebits;
    int idx = 1;
    for (; idx <= tablebits; idx++) {
        start[idx] = (uint16_t)(start[idx] >> jutbits);
        weight[idx] = (uint16_t)(1U << (tablebits - idx));
    }
    while (idx <= 16) {
        weight[idx] = (uint16_t)(1U << (16 - idx));
        idx++;
    }

    uint16_t fill_start = (uint16_t)(start[tablebits + 1] >> jutbits);
    if (fill_start != 0) {
        uint16_t fill_end = (uint16_t)(1U << tablebits);
        if (fill_start != fill_end) {
            for (uint16_t k = fill_start; k < fill_end; k++)
                table[k] = 0;
        }
    }

    uint16_t avail = (uint16_t)nchar;
    uint16_t mask = (uint16_t)(1U << (15 - tablebits));
    for (int ch = 0; ch < nchar; ch++) {
        int len = bitlen[ch];
        if (len == 0)
            continue;
        uint16_t nextcode = (uint16_t)(start[len] + weight[len]);
        if (len <= tablebits) {
            for (uint16_t k = start[len]; k < nextcode; k++)
                table[k] = (uint16_t)ch;
        } else {
            uint16_t k = start[len];
            uint16_t *p = &table[k >> jutbits];
            int i = len - tablebits;
            while (i != 0) {
                if (*p == 0) {
                    g_LzhLeft[avail] = 0;
                    g_LzhRight[avail] = 0;
                    *p = avail++;
                }
                if ((k & mask) != 0)
                    p = &g_LzhRight[*p];
                else
                    p = &g_LzhLeft[*p];
                k <<= 1;
                i--;
            }
            *p = (uint16_t)ch;
        }
        start[len] = nextcode;
    }
}
RE_REPLACE_SIG(0x004dd3d0, LZH_MakeDecodeTable, "vfs", "83ec605355");

// 0x004dd660: thiscall(self, doDecompress), RET 4. Full spot-check of both paths in
// this session's dump. method 0 (0x004dd675 CMP byte [ESI+0x10],0): bufferPos = 0 and,
// when position(+0x1c) < entry->uncompressedSize, fseek(header->stream,
// header->data_start_ofs + entry->dataOffset + position, SEEK_SET) (0x004dd687..0x69e)
// and fread(buffer, 1, bufferSize, stream) (0x004dd6b1).
// method 1: with doDecompress, Mem_Free's + reallocates + malloc's (CRT_malloc
// 0x005230f0) compressedSize bytes for compBuf and outBufAlloc - the 1998 original
// malloc's via the CRT and frees via the game heap 0x00523220; kept verbatim, the
// allocator mismatch is the original behaviour, not a remaster choice. fseek to
// data_start_ofs + dataOffset and fread compressedSize bytes into compBuf - the fread
// is UNCONDITIONAL even when compBuf is NULL (no TEST before the CALL at 0x004dd775).
// Then the decode state re-init (inPtr/outBufPtr, origSize = uncompressedSize,
// subBitBuf/compSize/bitCount/bitBuf, FillBuf(16), blockSize = 0, bufferPos = 0),
// and the chunk loop: chunk = min(origSize, 0x2000), LZH_DecodeBlock(chunk, dictBuf
// 0x005e74d0), memcpy(buffer + bufferPos, dictBuf, chunk & 0xffff),
// origSize -= n, bufferPos += n; both heap globals freed (+NULL) afterwards.
// Method 1 ends with bufferPos = position on BOTH paths (0x004dd8d1 - the same store
// is reached from the doDecompress block and from its skip).
static void __attribute__((thiscall)) CArchiveFile_FillBufferOrDecompress(CArchiveFile *self, int32_t doDecompress) {
    CZprArchiveEntry *entry = self->entry;
    if (entry->compressionType == 0) {
        self->bufferPos = 0;
        if (self->position < entry->uncompressedSize) {
            CZprArchiveHeader *hdr = entry->archive;
            CRT_fseek(hdr->stream, hdr->data_start_ofs + entry->dataOffset + self->position, 0);
            CRT_fread(self->buffer, 1, self->bufferSize, hdr->stream);
        }
    } else if (entry->compressionType == 1) {
        if (doDecompress != 0) {
            uint32_t compSize = (uint32_t)entry->compressedSize;
            if (g_LzhCompBuf != 0) {
                Mem_Free(g_LzhCompBuf);
                g_LzhCompBuf = 0;
            }
            g_LzhCompBuf = (uint8_t *)CRT_malloc(compSize);
            if (g_LzhCompBuf != 0) {
                if (g_LzhOutBufAlloc != 0) {
                    Mem_Free(g_LzhOutBufAlloc);
                    g_LzhOutBufAlloc = 0;
                }
                g_LzhOutBufAlloc = (uint8_t *)CRT_malloc(compSize);
                if (g_LzhOutBufAlloc != 0) {
                    g_LzhOutBufPtr = g_LzhOutBufAlloc;
                    g_LzhInPtr = g_LzhCompBuf;
                }
            }
            CZprArchiveHeader *hdr = self->entry->archive;
            CRT_fseek(hdr->stream, hdr->data_start_ofs + self->entry->dataOffset, 0);
            CRT_fread(g_LzhCompBuf, 1, compSize, hdr->stream);
            g_LzhInPtr = g_LzhCompBuf;
            g_LzhOutBufPtr = g_LzhOutBufAlloc;
            g_LzhOrigSize = (uint32_t)self->entry->uncompressedSize;
            g_LzhSubBitBuf = 0;
            g_LzhCompSize = self->entry->compressedSize;
            g_LzhBitCount = 0;
            g_LzhBitBuf = 0;
            LZH_FillBuf(16);
            g_LzhBlockSize = 0;
            self->bufferPos = 0;

            while (g_LzhOrigSize > 0) {
                uint32_t chunk = (g_LzhOrigSize > 0x2000) ? 0x2000 : g_LzhOrigSize;
                LZH_DecodeBlock((int32_t)chunk, g_LzhDictBuf);
                uint32_t n = chunk & 0xffff;
                memcpy((uint8_t *)self->buffer + self->bufferPos, g_LzhDictBuf, n);
                g_LzhOrigSize -= n;
                self->bufferPos += (int32_t)n;
            }

            if (g_LzhCompBuf != 0) {
                Mem_Free(g_LzhCompBuf);
                g_LzhCompBuf = 0;
            }
            if (g_LzhOutBufAlloc != 0) {
                Mem_Free(g_LzhOutBufAlloc);
                g_LzhOutBufAlloc = 0;
            }
        }
        self->bufferPos = self->position;
    }
}
RE_REPLACE_SIG(0x004dd660, CArchiveFile_FillBufferOrDecompress, "vfs", "53558be933");

// 0x004dd8e0: thiscall(self), RET. Full 0x4dd8e0 dump this session. The layered
// CFileManager/CFileListManager/CObserverList destructor chain compiled inline:
//   pass 1 (vtable 0x0053d4d8 at 0x004dd8f1): stack iterator on &self->openFiles
//     (CObserverListIterator_Construct 0x004de9f0, vtable then forced to the
//     registered 0x0053d580 at 0x004dd90b), reset (0x004dea60 VFS_IterReset here)
//     with mode 1, and per open file: virtual deleting dtor (CALL [EAX], PUSH 1 at
//     0x004dd938) then, gated on it.isRegistered != 0 && it.current != 0
//     (0x004dd93e..0x004dd948), CObserverList_RemoveNode(it.list, it.current) at
//     0x004dd94f - the loop condition is it.list->count > 0 (0x004dd914; the
//     iterator layout resolves via the frame: locals start at ESP+0x10 after the
//     SUB ESP,0x24 + four pushes, and each LEA ECX,[ESP+0x18] is evaluated after
//     the call's own PUSH, giving object base ESP+0x14 while ESP is stable).
//     Then vtable store again + 0x004de520 dtor.
//   archives (0x004dd96b..0x004dd9ae): per header, CRT_fclose +0x00 stream then
//     Mem_Free(header); then Mem_Free(archives array).
//   entries (0x004dd9b2..0x004dd9ed): the array is one int32 count-prefixed block
//     (alloc 0x28n+4): block = entries - 4, count = *block, guard is JS on the
//     count ITSELF (0x004dd9ca; the M031 draft's `count - 1 >= 0` is wrong), loop
//     `for (k = count; --k; )` style with EDI = block+1 (0x004dd9cc LEA EDI,[EAX+1])
//     as the one-past pointer: free [ESI-0x24] (= entry +0x04 filename) and call
//     CZprArchiveEntry_Construct (0x004dd9e4) on each entry backwards, then
//     Mem_Free(block).
//   pass 2 (vtable 0x0053d5a8 at 0x004dda03 - the store sits between the PUSH of
//     Construct's args and the CALL; reordering it is unobservable): fresh iterator,
//     same loop, but RemoveCurrent (0x004dda47) with NO inline isRegistered gate
//     (the callee itself gates), then 0x004de520 dtor, openFiles.vtable :=
//     0x0053d540 and openFiles.unk_04 := 0 (0x004dda60/66, the CObserverList layer).
static void __attribute__((thiscall)) CFileManager_Destruct(CFileManager *self) {
    self->vtable = g_CFileManagerVftable_53d4d8;                    // 0x004dd8f1
    CObserverList *open_files = &self->openFiles;                     // 0x004dd8e8
    CObserverListIterator it;
    CObserverListIterator_Construct(&it, open_files);                 // 0x004dd8fb
    it.vtable = g_ObserverIterRegVftable_53d580;                                   // 0x004dd90b
    VFS_IterReset(&it, 0, 1);                                         // 0x004dd90f
    while (it.list->count > 0) {                                      // 0x004dd914
        VFS_IterReset(&it, 0, 1);                                     // 0x004dd925
        CVirtualFile *file = (CVirtualFile *)it.current->data;        // 0x004dd92a
        if (file != 0)
            ((FileDeletingDtorFn)file->vtable->slot_00)(file, 1);     // 0x004dd938
        if (it.isRegistered != 0 && it.current != 0)                  // 0x004dd93e..0x004dd948
            CObserverList_RemoveNode(it.list, it.current);            // 0x004dd94f
    }
    it.vtable = g_ObserverIterRegVftable_53d580;                                   // 0x004dd963
    CObserverListIterator_Destruct(&it);                              // 0x004dd967

    if (self->archives != 0) {
        for (int32_t i = 0; i < self->numArchives; ++i) {             // 0x004dd977
            CZprArchiveHeader *hdr = self->archives[i];
            if (hdr != 0) {
                if (hdr->stream != 0)
                    CRT_fclose(hdr->stream);                          // 0x004dd98d
                Mem_Free(hdr);                                      // 0x004dd996
            }
        }
        Mem_Free(self->archives);                                   // 0x004dd9ae
    }

    if (self->entries != 0) {                                         // 0x004dd9b2
        int32_t *block = (int32_t *)((char *)self->entries - 0x04);   // 0x004dd9c0
        int32_t count = *block;                                       // 0x004dd9bd
        if (count >= 0) {                                             // 0x004dd9ca (JS on count)
            CZprArchiveEntry *p = self->entries + count;              // 0x004dd9c7
            for (int32_t k = count; k != 0; --k) {                    // 0x004dd9cc/0x004dd9e9
                --p;
                if (p->filename != 0)
                    Mem_Free(p->filename);                          // 0x004dd9da [ESI-0x24]
                CZprArchiveEntry_Construct(p);                        // 0x004dd9e4
            }
        }
        Mem_Free(block);                                            // 0x004dd9ed
    }

    self->vtable = g_CFileManagerBaseVftable_53d5a8;                    // 0x004dda03
    CObserverListIterator_Construct(&it, open_files);                 // 0x004dda09
    it.vtable = g_ObserverIterRegVftable_53d580;                                   // 0x004dda14
    VFS_IterReset(&it, 0, 1);                                         // 0x004dda18
    while (it.list->count > 0) {                                      // 0x004dda1e
        VFS_IterReset(&it, 0, 1);                                     // 0x004dda2e
        CVirtualFile *file = (CVirtualFile *)it.current->data;        // 0x004dda33
        if (file != 0)
            ((FileDeletingDtorFn)file->vtable->slot_00)(file, 1);     // 0x004dda41
        CObserverListIterator_RemoveCurrent(&it);                     // 0x004dda47 (no inline gate)
    }
    CObserverListIterator_Destruct(&it);                              // 0x004dda5b
    open_files->vtable = g_CObserverListVftable_53d540;                          // 0x004dda60
    open_files->unk_04 = 0;                                           // 0x004dda66
}
RE_REPLACE_SIG(0x004dd8e0, CFileManager_Destruct, "vfs", "83ec24538b");

// 0x004dda80: thiscall(self), RET, EAX = 0 on exit (XOR EAX,EAX at entry 33 C0 - the
// nine 0x00 stores below are against that register). Zero-initialises a 0x28-byte
// CZprArchiveEntry: nine dword stores +0x00..+0x24 (0x0053d... see dump) but the
// +0x10 method byte is cleared as a BYTE ONLY (MOV byte ptr [ECX+0x10],0 at 0x004ddaa4
// - +0x11..0x13 keep their old bytes; matches the struct's int8 + pad_11[3] layout,
// re-verified this session). Called on the entries table backwards from the manager
// destructor (0x004dd9e4).
static void __attribute__((thiscall)) CZprArchiveEntry_Construct(CZprArchiveEntry *self) {
    self->archive = 0;
    self->filename = 0;
    self->unk_08 = 0;
    self->unk_0c = 0;
    self->compressionType = 0;   // byte store, +0x11..0x13 untouched (0x004ddaa4)
    self->dataOffset = 0;
    self->compressedSize = 0;
    self->uncompressedSize = 0;
    self->refCount = 0;
    self->shareFlags = 0;
}
RE_REPLACE_SIG(0x004dda80, CZprArchiveEntry_Construct, "vfs", "33c0890189");

// =======================================================================================
// Milestone I11 chunk 2 (reply M031, the last 8 of the 20 M031 VAs): CFileManager file
// open + .ZPR mount passes, and the CObserverList / CObserverListIterator core
// (0x004ddaa0, 0x004ddd90, 0x004de340, 0x004de430, 0x004de520, 0x004de590, 0x004de6f0,
// 0x004de7c0). Every body re-verified line-by-line against decomp/strat_all.asm in this
// session (2026-10-28). The M032 container functions (0x004de8a0..) stay in observer.cpp.
//
// Calling conventions (asm RET n; the bundled GCC's thiscall callee-pops stack args,
// matching MSVC /Gr - OPUS_MORNING_AUDIT 3.1):
//   0x004ddaa0 CFileManager_OpenFileInternal          thiscall + 5 args, RET 0x14
//   0x004ddd90 CFileManager_MountZprArchivesPass      thiscall + 2 args, RET 0x8
//   0x004de340 CObserverList_PushFront                thiscall + 1 arg,  RET 0x4
//   0x004de430 CObserverList_PushBack                 thiscall + 1 arg,  RET 0x4
//   0x004de520 CObserverListIterator_Destruct         thiscall,          RET
//   0x004de590 CObserverListIterator_RewindToHead     thiscall,          RET
//   0x004de6f0 CObserverListIterator_InsertBeforeCurrent thiscall + 1 arg, RET 0x4
//   0x004de7c0 CObserverListIterator_InsertAfterCurrent  thiscall + 1 arg, RET 0x4
//
// CRT thunks / log stub / qsort comparator taken from the CALL operands of the asm
// bodies above (0x004ddaa0..0x004de250 region of decomp/strat_all.asm):
#define CRT_strstr crt_strstr  // M124i bridge (was RE_FUNC at 0x00529990)
#define CRT_fopen crt_fopen  // M124i bridge (was RE_FUNC at 0x00529f40)
#define CRT_ftell crt_ftell  // M124i bridge (was RE_FUNC at 0x00529a10)
#define CRT_access crt_access  // M124i bridge (was RE_FUNC at 0x00529190)
#define CRT_findfirst crt_findfirst  // M124i bridge (was RE_FUNC at 0x00529bf0)
#define CRT_findnext crt_findnext  // M124i bridge (was RE_FUNC at 0x00529d20)
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)
#define CRT_qsort crt_qsort  // M124i bridge (was RE_FUNC at 0x00528530)

// CrtFindData - the 0x118-byte _finddata_t record the mount pass puts on its stack at
// ESP+0x130 and passes to findfirst/findnext; the name at +0x14 is what the mount asm
// fopen's (LEA EAX,[ESP+0x144], 0x004ddf91).
struct CrtFindData {
    uint32_t attrib;       // +0x00
    int32_t  time_create;  // +0x04
    int32_t  time_access;  // +0x08
    int32_t  time_write;   // +0x0c
    uint32_t size;         // +0x10
    char     name[260];    // +0x14
};
static_assert(offsetof(CrtFindData, name) == 0x14, "CrtFindData::name");
static_assert(sizeof(CrtFindData) == 0x118, "CrtFindData size must be 0x118");

// Strings and globals read from the operands of the asm bodies (contents byte-verified
// with Ghidra read_memory 0x00567ca4 on 2026-10-30) now live in src/data/globals.h:
// STR_ErrorTxt, STR_UnableToOpenFmt, STR_IgnoreExt1, STR_IgnoreExt2, STR_DuplicateFileFmt,
// STR_CdSetupPathFmt, g_cdRomDriveReady_5f00bc (this file called it g_CdRomAvailable),
// g_CdDriveLetter and g_StrModeRb_5414a4 (STR_RbMode).
#define CDRom_InitAndVerifyGameDisc RE_FUNC(void (__cdecl *)(void), 0x00522bd0)
// M127d-4: rebuilt qsort comparator 0x004de250 (asm LAB_004de250; Ghidra made no
// function: every reference is a PUSH imm operand). asm 004de250-8b, cdecl RET 0,
// uses one PUSH ESI/POP ESI (ESI = second arg):
//   EDX=[ESP+4], ESI=[ESP+8];
//   unsigned CMP of +0x0c:  below -> -1 (004de261 JNC not taken, OR EAX,0xffffffff),
//     above -> +1 (004de268 JBE not taken); equal (JBE taken) ->
//   signed CMP of +0x08:  JGE 004de271 not taken -> -1; taken -> SETG (004de284)
//     result, i.e. 1 when above, 0 when equal.
// NOT HOOKED: check_hooks.py rule (a) (no functions.tsv/extra_entries.tsv row; the TSV is
// owner-only, see RE_NOTES "Checker proposals"). The callers below call the C function by
// name; original code paths keep running the 1998 machine code, which this body reproduces.
int __cdecl CZprArchiveEntry_Compare(const void *a0, const void *b0)
{
    const CZprArchiveEntry *a = (const CZprArchiveEntry *)a0;
    const CZprArchiveEntry *b = (const CZprArchiveEntry *)b0;
    if ((uint32_t)a->unk_0c < (uint32_t)b->unk_0c) return -1;   // 004de25f-67
    if ((uint32_t)a->unk_0c > (uint32_t)b->unk_0c) return 1;    // 004de268-70
    if (a->unk_08 < b->unk_08) return -1;                       // 004de271-7f signed
    return (a->unk_08 > b->unk_08) ? 1 : 0;                     // 004de280-8a SETG
}
#define NullSub_DebugLogStub RE_FUNC(void (__cdecl *)(const char *, ...), 0x00404200)

// vtable-slot call shapes used by the two Insert fns (virtual exactly as in asm:
// list->vtable +0x04/+0x0c and iterator->vtable +0x04/+0x10).
typedef int32_t (__attribute__((thiscall)) *ObserverListPushFn)(CObserverList *, void **);
typedef void (__attribute__((thiscall)) *IteratorRewindFn)(CObserverListIterator *);

// 0x004ddaa0 (CFileManager::openFile5, vtable +0x10): thiscall(this, filename, mode,
// shareFlags, sourceFile, sourceLine), RET 0x14. Three open attempts, in order:
//   1) archive member: entry scan unless filename == "error.txt" (inline strcmp at
//      0x004ddac3; scan loop stricmps CZprArchiveEntry::filename, break/store at
//      0x004ddaeb..0x004ddaf4), then CArchiveFile_Construct (CALL 0x004dc3c0 at
//      0x004ddbb0) into a 0x2c-byte CArchiveFile. If isOpen (vtable +0x04) says
//      closed: strpbrk(mode, "wa+"), and for read-only modes the ".H0"/".m1" strstr
//      probes at 0x004ddb8a..0x004ddb9d whose results are NEVER used (dead code in
//      1998, kept), then scalar deleting dtor CALL [vtable+0] with push 1 (0x004ddbb2).
//   2) memory-mapped file, 0x34 bytes: vtable 0x0053d508 (CVirtualFile layer: guarded
//      strdup filename/mode, '~' split into subMode at 0x004ddc00..), guarded strdup
//      sourceFile + sourceLine; vtable 0x0053d5c0 (CDiskFile layer) +
//      CDiskFile_OpenWin32Handle with share flag FIXED 0x10 (PUSH 0x10 at 0x004ddc4d,
//      NOT the caller's shareFlags); vtable 0x0053d5f8 (CMemMappedFile layer) +
//      CMemMappedFile_CreateMapping (CALL 0x004dc330 at 0x004ddc72); hFile stored by
//      this caller at +0x18 (0x004ddc62).
//   3) plain CDiskFile, 0x24 bytes: same base init, then OpenWin32Handle DOES pass the
//      caller's shareFlags (PUSH [ESP+0x1c] at 0x004ddd2d).
// The stage-2/stage-3 isOpen checks (0x004ddc78, 0x004ddd3b) are TOP-LEVEL, after
// each stage block - NOT inside the if (result == 0) blocks (fixed with A953c,
// session 529): JNZ 0x004ddbc2 and JNZ 0x004ddc8f route a live earlier-stage result
// into them, so isOpen is evaluated after every stage; a stage-1 result failing at
// 0x004ddc78 dtors and goes to the STAGE-3 block (0x004ddc95), skipping stage 2.
// isOpen is side-effect-free so the re-evaluations cannot flip the outcome; the
// call structure is kept faithful.
// If all three fail and the name contains neither ".H0" nor ".m1" (0x004ddd54..0x004ddd7a),
// log "Error: Unable to open %s...\n". Returns the file in EAX or 0.
static CVirtualFile *__attribute__((thiscall)) CFileManager_OpenFileInternal(
        CFileManager *self, const char *filename, const char *mode, int32_t shareFlags,
        const char *sourceFile, int32_t sourceLine) {
    CVirtualFile *result = 0;

    CArchiveFile *archiveFile = (CArchiveFile *)Mem_Alloc(sizeof(CArchiveFile)); // 0x2c
    if (archiveFile != 0) {
        CZprArchiveEntry *entry = 0;
        if (strcmp(filename, STR_ErrorTxt) != 0) {   // "error.txt" is never an archive member
            int32_t idx = 0;
            while (idx < self->numEntries &&
                   CRT_stricmp(self->entries[idx].filename, filename) != 0)
                idx++;
            if (idx < self->numEntries)
                entry = &self->entries[idx];
        }
        result = CArchiveFile_Construct(archiveFile, entry, mode, shareFlags,
                                        sourceFile, sourceLine);
    }
    if (result != 0 && result->vtable->isOpen(result) == 0) {
        if (CRT_strpbrk(mode, STR_WriteAppendChars) == 0) {
            if (CRT_strstr(filename, STR_IgnoreExt2) == 0) {   // ".H0"
                CRT_strstr(filename, STR_IgnoreExt1);          // ".m1" - result unused
            }
        }
        ((FileDeletingDtorFn)result->vtable->slot_00)(result, 1);
        result = 0;
    }

    if (result == 0) {
        CMemMappedFile *mappedFile = (CMemMappedFile *)Mem_Alloc(sizeof(CMemMappedFile)); // 0x34
        if (mappedFile != 0) {
            mappedFile->vtable = g_CVirtualFileVftable_53d508;
            mappedFile->filename = (filename != 0) ? CRT_strdup(filename) : 0;
            mappedFile->mode = (mode != 0) ? CRT_strdup(mode) : 0;
            char *tilde = (mappedFile->mode != 0) ? CRT_strchr(mappedFile->mode, '~') : 0;
            mappedFile->subMode = tilde;
            if (tilde != 0) {
                *tilde = 0;
                mappedFile->subMode = tilde + 1;
            }
            mappedFile->sourceFile = (sourceFile != 0) ? CRT_strdup(sourceFile) : 0;
            mappedFile->sourceLine = sourceLine;
            mappedFile->vtable = g_CDiskFileVftable_53d5c0;
            mappedFile->hFile = CDiskFile_OpenWin32Handle(mappedFile, mappedFile->filename,
                                                          mappedFile->mode, 0x10);
            mappedFile->vtable = g_CMemMappedFileVftable_53d5f8;
            CMemMappedFile_CreateMapping(mappedFile);
            result = mappedFile;
        }
    }
    // 0x004ddc78: the isOpen check is NOT inside the stage-2 block. Asm at
    // 0x004ddbc0 TEST ESI,ESI / JNZ 0x004ddc78 routes a LIVE stage-1 result
    // here too (stage 2 skipped), so this block re-evaluates isOpen after every
    // stage; on failure the dtor runs and the code falls through to the stage-3
    // block only (0x004ddc95) - a stage-1 result that fails here skips stage 2.
    if (result != 0 && result->vtable->isOpen(result) == 0) {
        ((FileDeletingDtorFn)result->vtable->slot_00)(result, 1);
        result = 0;
    }

    if (result == 0) {
        CDiskFile *diskFile = (CDiskFile *)Mem_Alloc(sizeof(CDiskFile)); // 0x24
        if (diskFile != 0) {
            diskFile->vtable = g_CVirtualFileVftable_53d508;
            diskFile->filename = (filename != 0) ? CRT_strdup(filename) : 0;
            diskFile->mode = (mode != 0) ? CRT_strdup(mode) : 0;
            char *tilde = (diskFile->mode != 0) ? CRT_strchr(diskFile->mode, '~') : 0;
            diskFile->subMode = tilde;
            if (tilde != 0) {
                *tilde = 0;
                diskFile->subMode = tilde + 1;
            }
            diskFile->sourceFile = (sourceFile != 0) ? CRT_strdup(sourceFile) : 0;
            diskFile->sourceLine = sourceLine;
            diskFile->vtable = g_CDiskFileVftable_53d5c0;
            diskFile->hFile = CDiskFile_OpenWin32Handle(diskFile, diskFile->filename,
                                                        diskFile->mode, shareFlags);
            result = diskFile;
        }
    }
    // 0x004ddd3b (guarded by TEST ESI / JZ 0x004ddd54 at 0x004ddd37/39): also
    // reached by the JNZ at 0x004ddc8f after check2, so a live stage-1/2 result
    // gets its isOpen evaluated here as well (isOpen has no side effects and
    // returns the same answer; the extra calls are original behaviour, kept).
    if (result != 0 && result->vtable->isOpen(result) == 0) {
        ((FileDeletingDtorFn)result->vtable->slot_00)(result, 1);
        result = 0;
    }

    if (result == 0) {
        if (CRT_strstr(filename, STR_IgnoreExt2) == 0 &&
            CRT_strstr(filename, STR_IgnoreExt1) == 0)
            NullSub_DebugLogStub(STR_UnableToOpenFmt, filename);
    }
    return result;
}
RE_REPLACE_SIG(0x004ddaa0, CFileManager_OpenFileInternal, "vfs", "535556578b");

// 0x004ddd90: thiscall(this, pArchiveSearchTable, nPass), RET 0x8 (the ctor at
// 0x004db97a..0x004db9b2 pushes pass + table and never ADD ESPs). Jump table
// 0x004de234: pass 0 -> 0x004dddb3 (CDRom_InitAndVerifyGameDisc 0x00522bd0, then falls
// into the pass-1 scan counting only), 1 -> 0x004dddb8, 2 AND 3 -> 0x004de045,
// 4 -> 0x004de19b; CMP nPass,4 / JA exits, so passes > 4 (and negative ones) do
// nothing. Table rows are 0x08 apart (ADD EDI,8 at 0x004de011), NULL path terminates
// (0x004dddc6); the table itself is .rdata at 0x00567b50.
// Pass semantics: 0 = count + Mem_Alloc(numArchives*4) (0x004de01e gates the alloc
// on pass 0); 1 = open each .ZPR, fread version/numEntries (2 bytes each, 0x004ddfb5/
// 0x004ddfc8) into a 0x0c header, store archives[numArchives] (NULL when the alloc
// failed: the JZ at 0x004ddf8f lands on XOR ESI,ESI then the store at 0x004ddfd4);
// 2 = count all entries and allocate the count-prefixed table (*raw = total, 0x004de147,
// arr = raw+4, inline per-entry zero-init guarded on total-1 >= 0 at 0x004de156 - the
// same field pattern as CZprArchiveEntry_Construct, so call that fn); 3 = fread each
// 0x95-byte CZprDiskEntry (PUSH 0x95 at 0x004de086), map to CZprArchiveEntry, then
// hdr->data_start_ofs = ftell(stream) per archive (0x004de0f6..0x004de10c); 4 = qsort
// (0x004de19b) + duplicate pass (adjacent equal unk_0c -> log, poison the OLDER
// entry's unk_0c and unk_08 to -1, count) + re-qsort + numEntries -= dupCount.
// spec->type: 0 = glob via findfirst/findnext (fopen findData.name, LEA ESP+0x144 at
// 0x004ddf91); 1 = direct, access(path,4) only (0x004ddede - NO CD fallback);
// 2 = direct else CD-ROM fallback "%c:\setup\%s" when g_CdRomAvailable (0x004dde6f
// MOV AL,[0x5f00bc], 0x004dde7c MOVSX [0x5f00c0], sprintf 0x00528320, stack cdPath
// at ESP+0xac = 0x84 bytes below the findData at ESP+0x130).
static void __attribute__((thiscall)) CFileManager_MountZprArchivesPass(
        CFileManager *self, const CZprMountSpec *specs, int32_t pass) {
    char cdPath[0x84];
    CrtFindData findData;

    switch (pass) {
    case 0:
        CDRom_InitAndVerifyGameDisc();   // 0x004dddb3 CALL, then falls into the pass-1 walk
        // fall through
    case 1: {
        self->numArchives = 0;
        for (const CZprMountSpec *spec = specs; spec->path != 0; spec++) {
            switch (spec->type) {
            case 0: {
                int32_t hFind = CRT_findfirst(spec->path, &findData);
                if (hFind != -1) {
                    do {
                        if (pass == 1) {
                            CZprArchiveHeader *hdr =
                                (CZprArchiveHeader *)Mem_Alloc(sizeof(CZprArchiveHeader));
                            if (hdr != 0) {
                                hdr->stream = CRT_fopen(findData.name, g_StrModeRb_5414a4);
                                if (hdr->stream != 0) {
                                    CRT_fread(&hdr->version, 2, 1, hdr->stream);
                                    CRT_fread(&hdr->numEntries, 2, 1, hdr->stream);
                                }
                            }
                            self->archives[self->numArchives] = hdr;
                        }
                        self->numArchives++;
                    } while (CRT_findnext(hFind, &findData) != -1);
                }
                break;
            }
            case 1:
                if (CRT_access(spec->path, 4) == 0) {
                    if (pass == 1) {
                        CZprArchiveHeader *hdr =
                            (CZprArchiveHeader *)Mem_Alloc(sizeof(CZprArchiveHeader));
                        if (hdr != 0) {
                            hdr->stream = CRT_fopen(spec->path, g_StrModeRb_5414a4);
                            if (hdr->stream != 0) {
                                CRT_fread(&hdr->version, 2, 1, hdr->stream);
                                CRT_fread(&hdr->numEntries, 2, 1, hdr->stream);
                            }
                        }
                        self->archives[self->numArchives] = hdr;
                    }
                    self->numArchives++;
                }
                break;
            case 2:
                if (CRT_access(spec->path, 4) == 0) {
                    if (pass == 1) {
                        CZprArchiveHeader *hdr =
                            (CZprArchiveHeader *)Mem_Alloc(sizeof(CZprArchiveHeader));
                        if (hdr != 0) {
                            hdr->stream = CRT_fopen(spec->path, g_StrModeRb_5414a4);
                            if (hdr->stream != 0) {
                                CRT_fread(&hdr->version, 2, 1, hdr->stream);
                                CRT_fread(&hdr->numEntries, 2, 1, hdr->stream);
                            }
                        }
                        self->archives[self->numArchives] = hdr;
                    }
                    self->numArchives++;
                } else if (g_cdRomDriveReady_5f00bc != 0) {
                    CRT_sprintf(cdPath, STR_CdSetupPathFmt, (int)g_CdDriveLetter, spec->path);
                    if (CRT_access(cdPath, 4) == 0) {
                        if (pass == 1) {
                            CZprArchiveHeader *hdr =
                                (CZprArchiveHeader *)Mem_Alloc(sizeof(CZprArchiveHeader));
                            if (hdr != 0) {
                                hdr->stream = CRT_fopen(cdPath, g_StrModeRb_5414a4);
                                if (hdr->stream != 0) {
                                    CRT_fread(&hdr->version, 2, 1, hdr->stream);
                                    CRT_fread(&hdr->numEntries, 2, 1, hdr->stream);
                                }
                            }
                            self->archives[self->numArchives] = hdr;
                        }
                        self->numArchives++;
                    }
                }
                break;
            default:
                break;
            }
        }
        if (pass == 0)
            self->archives = (CZprArchiveHeader **)Mem_Alloc((uint32_t)(self->numArchives * 4));
        break;
    }
    case 2:
    case 3: {
        self->numEntries = 0;
        for (int32_t i = 0; i < self->numArchives; i++) {
            if (pass == 3) {
                CZprArchiveEntry *dst = &self->entries[self->numEntries];
                CZprArchiveHeader *hdr = self->archives[i];
                for (int32_t j = 0; j < hdr->numEntries; j++) {
                    CZprDiskEntry disk;
                    CRT_fread(&disk, sizeof(CZprDiskEntry), 1, hdr->stream);
                    dst->archive = hdr;
                    dst->filename = CRT_strdup(disk.filename);
                    dst->compressionType = (int8_t)disk.compressionType; // BYTE at disk+0x80 (0x004de0b1)
                    dst->unk_08 = (int32_t)disk.unk_8d;                  // disk+0x8d -> +0x08
                    dst->unk_0c = (int32_t)disk.unk_81;                  // disk+0x81 -> +0x0c
                    dst->uncompressedSize = disk.uncompressedSize;       // disk+0x89 -> +0x1c
                    dst->dataOffset = disk.dataOffset;                   // disk+0x91 -> +0x14
                    dst->compressedSize = disk.compressedSize;           // disk+0x85 -> +0x18
                    dst->refCount = 0;                                   // 0x004de0e1/0x004de0e4
                    dst->shareFlags = 0;
                    dst++;
                }
                hdr->data_start_ofs = CRT_ftell(hdr->stream);
            }
            self->numEntries += self->archives[i]->numEntries;
        }
        if (pass == 2) {
            int32_t total = self->numEntries;
            int32_t *raw = (int32_t *)Mem_Alloc(
                (uint32_t)(total * (int32_t)sizeof(CZprArchiveEntry) + 4)); // total*0x28+4
            CZprArchiveEntry *arr = 0;
            if (raw != 0) {
                *raw = total;                                  // count prefix (0x004de147)
                arr = (CZprArchiveEntry *)(raw + 1);
                for (int32_t k = 0; k < total; k++)
                    CZprArchiveEntry_Construct(&arr[k]);      // inline zero-init 0x004de15e..
            }
            self->entries = arr;                               // NULL stays NULL (0x004de18b)
        }
        break;
    }
    case 4: {
        CRT_qsort(self->entries, (uint32_t)self->numEntries,
                  sizeof(CZprArchiveEntry), CZprArchiveEntry_Compare);
        int32_t dupCount = 0;
        for (int32_t i = 1; i < self->numEntries; i++) {       // JLE skips when count <= 1
            if (self->entries[i - 1].unk_0c == self->entries[i].unk_0c) {
                NullSub_DebugLogStub(STR_DuplicateFileFmt, self->entries[i - 1].filename);
                dupCount++;
                self->entries[i - 1].unk_0c = -1;              // OR reg,-1 (0x004de1f3..)
                self->entries[i - 1].unk_08 = -1;
            }
        }
        CRT_qsort(self->entries, (uint32_t)self->numEntries,
                  sizeof(CZprArchiveEntry), CZprArchiveEntry_Compare);
        self->numEntries -= dupCount;
        break;
    }
    default:
        break;
    }
}
RE_REPLACE_SIG(0x004ddd90, CFileManager_MountZprArchivesPass, "vfs", "81ec380200");

// 0x004de340: thiscall(this, pItem), RET 0x4. Insert at the head of the doubly-linked
// element list (asm-checked this session, 0x004de34c..0x004de3c0):
// node = Mem_Alloc(0xc); node->data = *pItem; node->prev = oldHead ? oldHead->prev : 0
// (the head's prev is the tail side of the ring); node->next = oldHead;
// if (node->prev) node->prev->next = node; if (oldHead) oldHead->prev = node; then on
// success this->head = node and count++ (0x004de39b..0x004dea02 region), and whenever
// tail == 0 the tail takes head (0x004de3ad). Returns (node != 0) in EAX.
static int32_t __attribute__((thiscall)) CObserverList_PushFront(CObserverList *self, void **pItem) {
    CObserverListNode *node = (CObserverListNode *)Mem_Alloc(sizeof(CObserverListNode));
    if (node != 0) {
        CObserverListNode *oldHead = self->head;
        node->data = *pItem;
        node->prev = (oldHead != 0) ? oldHead->prev : 0;
        node->next = oldHead;
        if (node->prev != 0)
            node->prev->next = node;
        if (oldHead != 0)
            oldHead->prev = node;
    }
    if (node != 0) {
        self->head = node;
        self->count++;
    }
    if (self->tail == 0)
        self->tail = self->head;
    return (node != 0);
}
RE_REPLACE_SIG(0x004de340, CObserverList_PushFront, "vfs", "568bf16a0c");

// 0x004de430: mirror of PushFront at the tail (thiscall, RET 0x4): node->next =
// oldTail ? oldTail->next : 0; node->prev = oldTail; if (node->next) node->next->prev =
// node; if (oldTail) oldTail->next = node; on success tail = node, count++; when
// head == 0 the head takes tail. Returns (node != 0).
static int32_t __attribute__((thiscall)) CObserverList_PushBack(CObserverList *self, void **pItem) {
    CObserverListNode *node = (CObserverListNode *)Mem_Alloc(sizeof(CObserverListNode));
    if (node != 0) {
        CObserverListNode *oldTail = self->tail;
        node->data = *pItem;
        node->next = (oldTail != 0) ? oldTail->next : 0;
        node->prev = oldTail;
        if (node->next != 0)
            node->next->prev = node;
        if (oldTail != 0)
            oldTail->next = node;
    }
    if (node != 0) {
        self->tail = node;
        self->count++;
    }
    if (self->head == 0)
        self->head = self->tail;
    return (node != 0);
}
RE_REPLACE_SIG(0x004de430, CObserverList_PushBack, "vfs", "568bf16a0c");

// 0x004de520: thiscall(this), RET. The unregistered-iterator vtable 0x0053d558 is
// stored first (MOV [ESI],0x53d558 at 0x004de526), then when isRegistered: walk the
// registered-iterator chain at list->iteratorsHead for the CObserverChainNode whose
// ->iterator == this; if the walk falls off the end, isRegistered = 0 and RETURN early
// (0x004de548 - no free). A match equal to the chain head relists iteratorsHead
// (0x004de564), then the usual prev/next relink and Mem_Free(node); finally
// isRegistered = 0.
static void __attribute__((thiscall)) CObserverListIterator_Destruct(CObserverListIterator *self) {
    self->vtable = g_ObserverIterVftable_53d558;
    if (self->isRegistered != 0) {
        CObserverChainNode *chain = self->list->iteratorsHead;
        CObserverChainNode *node = chain;
        if (node != 0) {
            while (node->iterator != self) {
                node = node->next;
                if (node == 0) {
                    self->isRegistered = 0;
                    return;
                }
            }
            if (node == chain)
                self->list->iteratorsHead = chain->next;
            if (node->prev != 0)
                node->prev->next = node->next;
            if (node->next != 0)
                node->next->prev = node->prev;
            Mem_Free(node);
        }
        self->isRegistered = 0;
    }
}
RE_REPLACE_SIG(0x004de520, CObserverListIterator_Destruct, "vfs", "568bf18b46");

// 0x004de590: thiscall(this), RET. direction = 1 (forward, 0x004de596); when list != 0
// current = list->head; with a node: index = 0, atEol = 0, atBol = 0; with none:
// index = -1, atEol = 1, atBol = 1.
static void __attribute__((thiscall)) CObserverListIterator_RewindToHead(CObserverListIterator *self) {
    self->direction = 1;
    if (self->list != 0)
        self->current = self->list->head;
    if (self->current != 0) {
        self->index = 0;
        self->atEol = 0;
        self->atBol = 0;
    } else {
        self->index = -1;
        self->atEol = 1;
        self->atBol = 1;
    }
}
RE_REPLACE_SIG(0x004de590, CObserverListIterator_RewindToHead, "vfs", "8b410833d2");

// 0x004de6f0: thiscall(this, pItem), RET 0x4. Works only for registered iterators
// (isRegistered test 0x004de6f6). When current == list->head the insert is VIRTUAL:
// CALL [list->vtable + 0x04] (0x004de718; +0x04 is purecall on the plain CObserverList
// table 0x0053d540 and 0x004de340 on openFiles' specialised 0x0053d4f0 - keep the vtable
// indirection exactly), and on success CALL [self->vtable + 0x04] = RewindToHead
// (0x004de723), on failure current = 0 and atBol = 1. Otherwise link a fresh node
// BEFORE current with the same ring wiring as PushFront; this->current becomes the node
// (NULL on OOM), result = (node != 0), atBol = !node, and list->count++ only on this
// manual path (the virtual PushFront already counted). index = -1 whenever current ends
// up 0 (shared tail 0x004de7a8). Returns result in EAX.
static int32_t __attribute__((thiscall)) CObserverListIterator_InsertBeforeCurrent(
        CObserverListIterator *self, void **pItem) {
    int32_t result = 0;
    if (self->isRegistered != 0) {
        CObserverList *list = self->list;
        if (list->head == self->current) {
            result = ((ObserverListPushFn)((void **)list->vtable)[1])(list, pItem);
            if (result != 0) {
                ((IteratorRewindFn)((void **)self->vtable)[1])(self);
            } else {
                self->current = 0;
                self->atBol = 1;
            }
        } else {
            CObserverListNode *node = (CObserverListNode *)Mem_Alloc(sizeof(CObserverListNode));
            if (node != 0) {
                CObserverListNode *curr = self->current;
                node->data = *pItem;
                node->prev = (curr != 0) ? curr->prev : 0;
                node->next = curr;
                if (node->prev != 0)
                    node->prev->next = node;
                if (curr != 0)
                    curr->prev = node;
            }
            self->current = node;
            result = (node != 0);
            self->atBol = (node == 0);
            if (result != 0)
                list->count++;
        }
        if (self->current == 0)
            self->index = -1;
    }
    return result;
}
RE_REPLACE_SIG(0x004de6f0, CObserverListIterator_InsertBeforeCurrent, "vfs", "568bf15733");

// 0x004de7c0: thiscall(this, pItem), RET 0x4. Mirror of InsertBeforeCurrent for
// current == list->tail: VIRTUAL CALL [list->vtable + 0x0c] = PushBack (0x004de430 on
// 0x0053d4f0), success -> CALL [self->vtable + 0x10] = RewindToTail (0x004de6b0, NOT
// rebuilt - stays behind the vtable), failure -> current = 0, atEol = 1. Manual path
// links the node AFTER current (node->prev = curr, node->next = curr->next, relink
// both neighbours); atEol = !node, and unlike InsertBeforeCurrent this path bumps BOTH
// list->count and self->index on success (0x004de878/0x004de887). index = -1 when
// current ends up 0.
static int32_t __attribute__((thiscall)) CObserverListIterator_InsertAfterCurrent(
        CObserverListIterator *self, void **pItem) {
    int32_t result = 0;
    if (self->isRegistered != 0) {
        CObserverList *list = self->list;
        if (list->tail == self->current) {
            result = ((ObserverListPushFn)((void **)list->vtable)[3])(list, pItem);
            if (result != 0) {
                ((IteratorRewindFn)((void **)self->vtable)[4])(self);
            } else {
                self->current = 0;
                self->atEol = 1;
            }
        } else {
            CObserverListNode *node = (CObserverListNode *)Mem_Alloc(sizeof(CObserverListNode));
            if (node != 0) {
                CObserverListNode *curr = self->current;
                node->data = *pItem;
                node->prev = curr;
                node->next = (curr != 0) ? curr->next : 0;
                if (curr != 0)
                    curr->next = node;
                if (node->next != 0)
                    node->next->prev = node;
            }
            self->current = node;
            result = (node != 0);
            self->atEol = (node == 0);
            if (result != 0) {
                list->count++;
                self->index++;
            }
        }
        if (self->current == 0)
            self->index = -1;
    }
    return result;
}
RE_REPLACE_SIG(0x004de7c0, CObserverListIterator_InsertAfterCurrent, "vfs", "568bf15733");

// ---------------------------------------------------------------------------------------
// VFS / CFileManager / CVirtualFile / CDiskFile / CMemMappedFile / CArchiveFile vtable
// methods left as LAB_ entries by Ghidra (standalone exe Fixups point these slots here).

// 0x004dba70: CFileManager::OpenFile4 (vtable 0x0053d4d8 +0x14), thiscall, RET 0x10.
// Forwards to this->vt[+0x10](a0, a1, 0x40, a2, a3).
static CVirtualFile *__attribute__((thiscall)) CFileManager_OpenFile4(
        CFileManager *self, const char *filename, const char *mode,
        const char *sourceFile, int32_t sourceLine) {
    typedef CVirtualFile *(__attribute__((thiscall)) *Open5Fn)(
            CFileManager *, const char *, const char *, int32_t, const char *, int32_t);
    return ((Open5Fn)self->vtable->openFile5)(self, filename, mode, 0x40, sourceFile, sourceLine);
}
RE_REPLACE_SIG(0x004dba70, CFileManager_OpenFile4, "vfs", "8b5424108b");

// 0x004dbb20: CVirtualFile::GetChar (vtable +0x1c), thiscall, RET.
static int32_t __attribute__((thiscall)) CVirtualFile_GetChar(CVirtualFile *self) {
    uint8_t ch = 0;
    if (self->vtable->Read(self, &ch, 1, 1) == 1)
        return (int32_t)ch;
    return -1;
}
RE_REPLACE_SIG(0x004dbb20, CVirtualFile_GetChar, "vfs", "518b016a01");

// 0x004dbb50: CVirtualFile::PutChar (vtable +0x28), thiscall, RET 4.
// Note MOVSX EAX, byte ptr [ESP+4] at 0x004dbb6b sign-extends the byte on success.
static int32_t __attribute__((thiscall)) CVirtualFile_PutChar(CVirtualFile *self, int8_t ch) {
    int8_t b = ch;
    if (self->vtable->Write(self, &b, 1, 1) == 1)
        return (int32_t)b;
    return -1;
}
RE_REPLACE_SIG(0x004dbb50, CVirtualFile_PutChar, "vfs", "8a4424048b");

// 0x004dbb80: CVirtualFile::GetString (vtable +0x18), thiscall, RET 8.
static char *__attribute__((thiscall)) CVirtualFile_GetString(CVirtualFile *self, char *buf, int32_t maxCount) {
    typedef int32_t (__attribute__((thiscall)) *VoidIntFn)(CVirtualFile *);
    int32_t limit = maxCount - 1;
    int32_t i = 0;
    while (i < limit) {
        int32_t ch = ((VoidIntFn)self->vtable->slot_1c)(self);
        if (ch == -1)
            break;
        buf[i] = (char)ch;
        if (ch == '\n') {
            i++;
            break;
        }
        i++;
    }
    buf[i] = '\0';
    if (((VoidIntFn)self->vtable->isEOF)(self) == 0 &&
        ((VoidIntFn)self->vtable->slot_34)(self) == 0)
        return buf;
    return 0;
}
RE_REPLACE_SIG(0x004dbb80, CVirtualFile_GetString, "vfs", "8b44240853");

// 0x004dbf50: CDiskFile::Tell (vtable +0x0c), thiscall, RET.
static int32_t __attribute__((thiscall)) CDiskFile_Tell(CDiskFile *self) {
    return IAT_SetFilePointer(self->hFile, 0, 0, 1 /* FILE_CURRENT */);
}
RE_REPLACE_SIG(0x004dbf50, CDiskFile_Tell, "vfs", "8b41186a01");

// 0x004dbf70: CDiskFile::Printf (vtable +0x14), thiscall, RET 8 (takes fmt + va_list).
static int32_t __attribute__((thiscall)) CDiskFile_Printf(CDiskFile *self, const char *fmt, void *argptr) {
    char buf[1024];
    // M143k #28: the formatted length lives in slot E-0x408 (0x004dbf9a
    // `MOV dword ptr [ESP + 0x4],EAX` ; slot E-0x408) and the ADDRESS of that same slot is
    // passed as lpNumberOfBytesWritten (0x004dbf96 `LEA ECX,[ESP + 0x4]` ; slot E-0x408,
    // `PUSH ECX` at 0x004dbfa4), with nNumberOfBytesToWrite = EAX = the same length
    // (`PUSH EAX` 0x004dbfa5). The return value is the RE-READ slot
    // (0x004dbfb1 `MOV EAX,dword ptr [ESP + 0x4]` ; slot E-0x408), i.e. the bytes WriteFile
    // actually wrote (the formatted length when WriteFile leaves the out-param untouched).
    uint32_t written = (uint32_t)crt_vsprintf(buf, fmt, argptr);
    IAT_WriteFile(self->hFile, buf, written, &written, 0);
    return (int32_t)written;
}
RE_REPLACE_SIG(0x004dbf70, CDiskFile_Printf, "vfs", "81ec080400");

// 0x004dbfc0: CDiskFile::Seek (vtable +0x10), thiscall, RET 8.
static int32_t __attribute__((thiscall)) CDiskFile_Seek(CDiskFile *self, int32_t offset, int32_t origin) {
    self->eof = 0;
    uint32_t moveMethod = (uint32_t)origin;
    if (origin == 0)
        moveMethod = 0;
    else if (origin == 1)
        moveMethod = 1;
    else if (origin == 2)
        moveMethod = 2;
    IAT_SetFilePointer(self->hFile, offset, 0, moveMethod);
    return 0;
}
RE_REPLACE_SIG(0x004dbfc0, CDiskFile_Seek, "vfs", "8b542408c7");

// 0x004dc060: CDiskFile::Write (vtable +0x2c), thiscall, RET 0xc.
static uint32_t __attribute__((thiscall)) CDiskFile_Write(
        CDiskFile *self, const void *buf, uint32_t elemSize, uint32_t elemCount) {
    if (self->append != 0)
        self->vtable->Seek(self, 0, 2);
    uint32_t bytesToWrite = elemCount * elemSize;
    uint32_t bytesWritten = bytesToWrite;
    uint32_t result = (uint32_t)IAT_WriteFile(self->hFile, buf, bytesToWrite, &bytesWritten, 0);
    if (result != 0)
        result = bytesWritten;
    if (elemSize == 0)
        return 0;
    return result / elemSize;
}
RE_REPLACE_SIG(0x004dc060, CDiskFile_Write, "vfs", "51568bf157");

// 0x004dc220: CMemMappedFile::Tell (vtable +0x0c), thiscall, RET (4B + 1B NOP pad).
static int32_t __attribute__((thiscall)) CMemMappedFile_Tell(CMemMappedFile *self) {
    return self->position;
}
RE_REPLACE_SIG(0x004dc220, CMemMappedFile_Tell, "vfs", "8b4130c390");

// 0x004dc230: CMemMappedFile::Seek (vtable +0x10), thiscall, RET 8.
static int32_t __attribute__((thiscall)) CMemMappedFile_Seek(CMemMappedFile *self, int32_t offset, int32_t origin) {
    self->eof = 0;
    if (origin == 0)
        self->position = offset;
    else if (origin == 1)
        self->position += offset;
    else if (origin == 2)
        self->position = (int32_t)self->fileSize + offset;
    return 0;
}
RE_REPLACE_SIG(0x004dc230, CMemMappedFile_Seek, "vfs", "8b442408c7");

// 0x004dc280: CMemMappedFile::Read (vtable +0x20), thiscall, RET 0xc.
static uint32_t __attribute__((thiscall)) CMemMappedFile_Read(
        CMemMappedFile *self, void *buf, int32_t elemSize, int32_t elemCount) {
    int32_t req = elemCount * elemSize;
    int32_t avail = (int32_t)self->fileSize - self->position;
    int32_t toCopy = (req < avail) ? req : avail;
    // M143-C2 (owner ruling 2026-11-27): 1998 copies with no test (0x004dc2ac SHR ECX,2 /
    // REP MOVSD / REP MOVSB). toCopy == 0 copies nothing on both sides; a negative toCopy
    // (position > fileSize) is a huge unsigned count that faults like the REP MOVSD.
    if (toCopy != 0)
        memcpy(buf, (const uint8_t *)self->mapView + self->position, (size_t)toCopy);
    self->position += toCopy;
    if (toCopy == 0 && elemSize > 0 && elemCount > 0)
        self->eof = 1;
    if (elemSize == 0)
        return 0;
    return (uint32_t)toCopy / (uint32_t)elemSize;
}
RE_REPLACE_SIG(0x004dc280, CMemMappedFile_Read, "vfs", "8bd1538b4c");

// 0x004dc2f0: CMemMappedFile::GetChar (vtable +0x1c), thiscall, RET.
static int32_t __attribute__((thiscall)) CMemMappedFile_GetChar(CMemMappedFile *self) {
    if (self->position < (int32_t)self->fileSize)
        return (int32_t)((const uint8_t *)self->mapView)[self->position++];
    self->eof = 1;
    return -1;
}
RE_REPLACE_SIG(0x004dc2f0, CMemMappedFile_GetChar, "vfs", "8b41308b51");

// 0x004dc320: CMemMappedFile::IsEOF (vtable +0x30), thiscall, RET (4B + 1B NOP pad).
static int32_t __attribute__((thiscall)) CMemMappedFile_IsEOF(CMemMappedFile *self) {
    return self->eof;
}
RE_REPLACE_SIG(0x004dc320, CMemMappedFile_IsEOF, "vfs", "8b411cc390");

// 0x004dc500: CArchiveFile::IsOpen (vtable +0x04), thiscall, RET.
static int32_t __attribute__((thiscall)) CArchiveFile_IsOpen(CArchiveFile *self) {
    return (self->entry != 0 && self->buffer != 0) ? 1 : 0;
}
RE_REPLACE_SIG(0x004dc500, CArchiveFile_IsOpen, "vfs", "8b411885c0");

// 0x004dc520: CArchiveFile::Flush / ReturnZero (vtable +0x08/+0x34), thiscall, RET (3B + 2B NOP pad).
static int32_t __attribute__((thiscall)) CArchiveFile_Flush(CArchiveFile *self) {
    (void)self;
    return 0;
}
RE_REPLACE_SIG(0x004dc520, CArchiveFile_Flush, "vfs", "33c0c39090");

// 0x004dc530: CArchiveFile::Tell (vtable +0x0c), thiscall, RET (4B + 1B NOP pad).
static int32_t __attribute__((thiscall)) CArchiveFile_Tell(CArchiveFile *self) {
    return self->position;
}
RE_REPLACE_SIG(0x004dc530, CArchiveFile_Tell, "vfs", "8b411cc390");

// 0x004dc540: CArchiveFile/CFileManager slot returning -1 (RET 8).
static int32_t __attribute__((thiscall)) VFS_RetNeg1_8(void *self, int32_t a, int32_t b) {
    (void)self; (void)a; (void)b;
    return -1;
}
RE_REPLACE_SIG(0x004dc540, VFS_RetNeg1_8, "vfs", "83c8ffc208");

// 0x004dc550: CArchiveFile::Write (vtable +0x2c), thiscall, RET 0xc (returns 0).
static int32_t __attribute__((thiscall)) CArchiveFile_Write(
        CArchiveFile *self, const void *buf, int32_t elemSize, int32_t elemCount) {
    (void)self; (void)buf; (void)elemSize; (void)elemCount;
    return 0;
}
RE_REPLACE_SIG(0x004dc550, CArchiveFile_Write, "vfs", "33c0c20c00");

// 0x004dc560: CArchiveFile/CFileManager slot returning -1 (RET 4).
static int32_t __attribute__((thiscall)) VFS_RetNeg1_4(void *self, int32_t a) {
    (void)self; (void)a;
    return -1;
}
RE_REPLACE_SIG(0x004dc560, VFS_RetNeg1_4, "vfs", "83c8ffc204");

// 0x004dc600: CArchiveFile::Seek (vtable +0x10), thiscall, RET 8.
static int32_t __attribute__((thiscall)) CArchiveFile_Seek(CArchiveFile *self, int32_t offset, int32_t origin) {
    typedef int32_t (__attribute__((thiscall)) *IsEOFFn)(CVirtualFile *);
    if (origin == 0)
        self->position = offset;
    else if (origin == 1)
        self->position += offset;
    else if (origin == 2)
        self->position = self->entry->uncompressedSize + offset;
    CArchiveFile_FillBufferOrDecompress(self, 0);
    if (self->position >= 0 && ((IsEOFFn)self->vtable->isEOF)(self) == 0)
        return 0;
    return -1;
}
RE_REPLACE_SIG(0x004dc600, CArchiveFile_Seek, "vfs", "8b44240856");

// 0x004dc660: CArchiveFile::Read (vtable +0x20), thiscall, RET 0xc.
static int32_t __attribute__((thiscall)) CArchiveFile_Read(
        CArchiveFile *self, void *buf, int32_t elemSize, int32_t elemCount) {
    int32_t req = elemCount * elemSize;
    int32_t avail = self->entry->uncompressedSize - self->position;
    if (req > avail)
        req = avail;
    int32_t itemsRead = (elemSize != 0) ? (req / elemSize) : 0;
    uint8_t *dst = (uint8_t *)buf;
    int32_t bufAvail = (int32_t)self->bufferSize - self->bufferPos;
    while (req > bufAvail) {
        // M144-43: the 1998 copy is UNCONDITIONAL - 004dc6bc `SHR ECX,0x2` +
        // 004dc6bf REP MOVSD + 004dc6cc MOVSB remainder, no TEST/JZ (asm.py
        // 0x004dc660 read IN FULL THIS session). ECX == 0 is a no-op, so the
        // old `if (bufAvail > 0)` guard differed only for bufferPos > bufferSize
        // (a huge unsigned REP MOVSD in 1998), which the invariant prevents:
        // FillBufferOrDecompress sets bufferPos = 0 (method 0) / = position
        // (method 1) and the tail below adds req <= bufAvail. Guard removed to
        // mirror the asm; memcpy(dst, src, 0) is the no-op the REP MOVSD is.
        memcpy(dst, (const uint8_t *)self->buffer + self->bufferPos, (size_t)bufAvail);
        dst += bufAvail;
        self->position += bufAvail;
        req -= bufAvail;
        CArchiveFile_FillBufferOrDecompress(self, 0);
        bufAvail = (int32_t)self->bufferSize - self->bufferPos;
    }
    if (req > 0) {
        memcpy(dst, (const uint8_t *)self->buffer + self->bufferPos, (size_t)req);
        self->position += req;
        self->bufferPos += req;
    }
    return itemsRead;
}
RE_REPLACE_SIG(0x004dc660, CArchiveFile_Read, "vfs", "538bd98b4c");

// 0x004dc730: CArchiveFile::IsEOF (vtable +0x30), thiscall, RET.
static int32_t __attribute__((thiscall)) CArchiveFile_IsEOF(CArchiveFile *self) {
    return (self->position >= self->entry->uncompressedSize) ? 1 : 0;
}
RE_REPLACE_SIG(0x004dc730, CArchiveFile_IsEOF, "vfs", "8b41188b49");

// 0x00530b70: shared 3-byte ReturnZero virtual stub (CDiskFile/CMemMappedFile +0x08/+0x34,
// +2B NOP pad), thiscall, RET.
static int32_t __attribute__((thiscall)) VFS_ReturnZero(void *self) {
    (void)self;
    return 0;
}
RE_REPLACE_SIG(0x00530b70, VFS_ReturnZero, "vfs", "33c0c39090");
