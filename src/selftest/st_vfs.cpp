// Differential self-tests for the VFS / LZH code (src/game/vfs.cpp). See src/core/selftest.h.
#include "../core/selftest.h"
#include "../game/vfs.h"
#include "../data/globals.h"

// Random canonical Huffman code lengths that form a complete code (a bad table would make both
// sides call LZH_FatalError, which ends the process).
static void random_code_lengths(re_st_ctx &st, uint8_t *bitlen, int nchar)
{
    uint8_t depth[1024];
    int leaves = 2, want = (int)st.range(2, (uint32_t)nchar);
    depth[0] = depth[1] = 1;
    for (int tries = 0; leaves < want && tries < 100000; tries++) {
        int i = (int)st.range(0, (uint32_t)leaves - 1);
        if (depth[i] >= 16)
            continue;
        depth[i]++;
        depth[leaves++] = depth[i];
    }
    uint16_t sym[1024];
    for (int i = 0; i < nchar; i++)
        sym[i] = (uint16_t)i;
    for (int i = nchar - 1; i > 0; i--) {
        int j = (int)st.range(0, (uint32_t)i);
        uint16_t t = sym[i];
        sym[i] = sym[j];
        sym[j] = t;
    }
    for (int i = 0; i < leaves; i++)
        bitlen[sym[i]] = depth[i];
}

typedef void(__attribute__((fastcall)) * MakeDecodeTable_t)(int32_t, uint8_t *, int32_t, uint16_t *);
RE_SELFTEST(0x004dd3d0, "LZH_MakeDecodeTable", 300)
{
    static const int32_t shapes[4][2] = {{510, 12}, {19, 8}, {14, 8}, {17, 8}}; // NC/CBIT, NT and NP tables
    const int32_t *s = shapes[st.range(0, 3)];
    uint8_t *bitlen = (uint8_t *)st.buf(0, (size_t)s[0]);
    random_code_lengths(st, bitlen, s[0]);
    uint16_t *table = (uint16_t *)st.buf(1, (size_t)2 << s[1]);
    st.fill(table, (size_t)2 << s[1]); // stale entries: the function must clear what it reads
    st.call<MakeDecodeTable_t>(s[0], bitlen, s[1], table);
}

// ---------------------------------------------------------------------------
// T1a (session 86): CMemMappedFile::isOpen and the ZPR entry constructor.
// ---------------------------------------------------------------------------

typedef int (__attribute__((fastcall)) *HasField28_t)(CMemMappedFile *);
// 0x004dc210 (CMemMappedFile vftable slot +0x04): MOV EDX,[ECX+0x28] / XOR EAX,EAX
// / TEST EDX,EDX / SETNZ AL / RET - EAX is exactly 0 or 1, no stack args.
// Rebuilt as VFS_HasField28(CMemMappedFile *self) returning self->mapView != 0.
RE_SELFTEST(0x004dc210, "VFS_HasField28", 400)
{
    uint8_t *obj = (uint8_t *)st.buf(0, 0x40); // only +0x28 is read
    st.fill(obj, 0x40);
    if (st.range(0, 1)) *(uint32_t *)(obj + 0x28) = 0; // exercise both sides
    st.ret(st.call<HasField28_t>((CMemMappedFile *)obj));
}

typedef void (__attribute__((thiscall)) *ZprEntryCtor_t)(CZprArchiveEntry *);
// 0x004dda80: XOR EAX,EAX then dword stores at +0x00/+0x04/+0x08/+0x0c, ONE BYTE
// at +0x10 (MOV byte ptr [ECX+0x10],AL at 0x004dda9a - +0x11..+0x13 keep their
// old bytes, so the random fill must survive there), then dwords at +0x14..+0x24.
// Plain RET; the original also leaves EAX=0 but the rebuild is `void`, so only
// the entry bytes are compared (caller 0x004dd9e4 ignores the return value).
RE_SELFTEST(0x004dda80, "CZprArchiveEntry_Construct", 200)
{
    uint8_t *e = (uint8_t *)st.buf(0, 0x28);
    st.fill(e, 0x28);
    st.call<ZprEntryCtor_t>((CZprArchiveEntry *)e);
    // buffer +0x00..+0x27 is compared by the runner (the +0x11..+0x13 gap must survive)
}

// ---------------------------------------------------------------------------
// T1 chunk 2 (session 87): the listener slot array and the observer-list
// chain-node / iterator helpers. All four are leaves; the .data/.bss compare
// catches every global write, so the listener-array tests record no return.
// ---------------------------------------------------------------------------

typedef void (__attribute__((fastcall)) *AddListener_t)(void *);
// 0x004de2f0: thiscall(this=listener in ECX), plain RET, no stack args. EDX=0; scan
// the 4 DWORDs 0x005e94d8/0x5e94dc/0x5e94e0/0x5e94e4 (0x004de2f7 CMP [EAX],0,
// 0x004de300 CMP EAX,0x5e94e8 + JL 0x004de2f7); store ECX into the FIRST null slot
// (0x004de308 MOV [EDX*4+0x5e94d8],ECX) and return; array full -> no-op. No dedupe.
// The body pre-fills the slots identically on both sides (.data/.bss is reset before
// each side); the whole-array compare after the call shows WHICH slot (if any) was
// taken. Sentinels 0x11xxxxxx never collide with a buffer address.
RE_SELFTEST(0x004de2f0, "VFS_AddListener", 300)
{
    void *listener = st.buf(0, 4);
    void **slots = g_VFSReadListeners_5e94d8;
    for (int i = 0; i < 4; i++)
        slots[i] = (void *)((uintptr_t)(st.range(0, 1) ? 0x11110000 : 0)
                            | (st.range(0, 1) ? 0 : (uint32_t)i));
    if (st.range(0, 3) == 0) listener = 0; // ECX=0: stored into the first null slot
    st.call<AddListener_t>(listener);
}

typedef void (__attribute__((fastcall)) *RemoveListener_t)(void *);
// 0x004de310: same array, same walk (0x004de317 CMP [EAX],ECX), but the FIRST slot
// equal to ECX is zeroed (0x004de327 MOV [EDX*4+0x5e94d8],0x0) and it returns;
// later duplicates survive; not found -> plain RET at 0x004de326.
RE_SELFTEST(0x004de310, "VFS_RemoveListener", 300)
{
    void *listener = st.buf(0, 4);
    void **slots = g_VFSReadListeners_5e94d8;
    for (int i = 0; i < 4; i++)
        slots[i] = (st.range(0, 2) == 0) ? listener : (void *)(uintptr_t)(0x22220000 + i);
    if (st.range(0, 1)) slots[st.range(0, 3)] = listener; // force/duplicate a match
    if (st.range(0, 3) == 0) listener = 0;                 // remove a null slot
    st.call<RemoveListener_t>(listener);
}

typedef void (__attribute__((thiscall)) *RewindToHead_t)(CObserverListIterator *);
// 0x004de590: thiscall(this), RET, no stack args. 0x004de590 MOV EAX,[ECX+0x8] (list),
// XOR EDX,EDX, 0x004de597 C7 [ECX+0x1c]=1 (direction, UNCONDITIONAL before the branch);
// list != 0: 0x004de5a0 MOV EAX,[EAX+0x10] (list->head), 0x004de5a3 MOV [ECX+0xc]=EAX
// (current - overwrites any old value). Then 0x004de5a6 CMP [ECX+0xc],EDX tests the
// possibly-overwritten current: node (0x004de5ab-b1) index(+0x10)=0, atBol(+0x14)=0,
// atEol(+0x18)=0; none (0x004de5b5-b3c) +0x10=-1, +0x14=1, +0x18=1. list == 0 leaves
// the random current in place - both branches stay reachable. No dereference beyond
// [list+0x10], so random head values are safe.
RE_SELFTEST(0x004de590, "CObserverListIterator_RewindToHead", 400)
{
    CObserverListIterator *self = (CObserverListIterator *)st.buf(0, 0x20);
    st.fill(self, sizeof(*self));
    CObserverList *list = (CObserverList *)st.buf(1, 0x18);
    st.fill(list, 0x18);
    self->list = st.range(0, 2) ? list : 0; // 1/3 with no list at all
    // M145-33 (review t3_s0728): the random fill almost never left current == 0, so the
    // 0x004de5b5-bc arm (index=-1, atBol=1, atEol=1) never ran. Pin it two ways:
    // list->head = 0 (1/4 of the list arms) and current = 0 with list == 0 (1/4 of the
    // no-list arms). st.buf slots are zeroed per request, so the pins stick.
    if (self->list) {
        int hsel = (int)st.range(0, 3);
        if (hsel == 0)
            self->list->head = (CObserverListNode *)st.buf(2, 0x10); // real node pointer
        else if (hsel == 1)
            self->list->head = 0;   // rewind lands on the current=0 arm
        // hsel 2/3: head keeps the random fill (almost surely != 0 -> node branch)
    } else if (st.range(0, 3) == 0) {
        self->current = 0;          // no list AND current pinned 0
    }
    st.call<RewindToHead_t>(self);
}

typedef CObserverChainNode *(__attribute__((thiscall)) *NodeInit_t)(CObserverChainNode *,
                                                                    CObserverListIterator *,
                                                                    CObserverChainNode *);
// 0x004dec60: thiscall(this=node in ECX, iter=[ESP+4], next=[ESP+8]), RET 0x8
// (0x004dec76; the caller 0x004dbde3 PUSH ECX/PUSH EDX/CALL with no ADD ESP).
// 0x004dec6a MOV [EAX],0; 0x004dec70 [EAX+4]=[ESP+4]; 0x004dec73 [EAX+8]=[ESP+8];
// EAX = node (0x004dec64 MOV EAX,ECX). The rebuild was changed from the fastcall +
// dummy-EDX form to __thiscall so its epilogue is ret $0x8 like the original -
// a plain-RET epilogue unbalances the stack against a RET-0x8 callee when both
// sides are called through one pointer type.
RE_SELFTEST(0x004dec60, "VFS_NodeInit", 300)
{
    CObserverChainNode *node = (CObserverChainNode *)st.buf(0, 0x0c);
    st.fill(node, 0x0c);
    CObserverListIterator *it = (CObserverListIterator *)st.buf(1, 0x20);
    st.fill(it, sizeof(*it));
    CObserverChainNode *next = st.range(0, 1) ? (CObserverChainNode *)st.buf(2, 0x0c) : 0;
    st.ret(st.call<NodeInit_t>(node, it, next)); // buffer holds prev=0/iter/next
}

// M127d-4: 0x004de250 CZprArchiveEntry_Compare rebuilt in vfs.cpp, no RE_SELFTEST (the
// address cannot be RE_REPLACE'd: check_hooks.py rule (a), see st_d3dapp.cpp note). When
// the extra_entries.tsv row lands: st.buf(0/1,0x28), fill(+0x10), st.ret via
// int(__cdecl*)(const void*,const void*) with forced-equal +0x0c/+0x08 draws.

// ---------------------------------------------------------------------------
// Differential self-tests for VFS / CObserverList vtable methods.
// RE_SELFTEST_SKIP(0x004dba70): CFileManager_OpenFile4 dispatches through openFile5 (file I/O).
// RE_SELFTEST_SKIP(0x004dbb20): CVirtualFile_GetChar dispatches through vtable->Read.
// RE_SELFTEST_SKIP(0x004dbb50): CVirtualFile_PutChar dispatches through vtable->Write.
// RE_SELFTEST_SKIP(0x004dbb80): CVirtualFile_GetString dispatches through GetChar/IsEOF/slot_34.
// RE_SELFTEST_SKIP(0x004dbc10): CFileObserverList_ScalarDeletingDtor deletes live objects and calls Mem_Free.
// RE_SELFTEST_SKIP(0x004dbf50): CDiskFile_Tell calls Win32 SetFilePointer on hFile.
// RE_SELFTEST_SKIP(0x004dbf70): CDiskFile_Printf formats and calls Win32 WriteFile on hFile.
// RE_SELFTEST_SKIP(0x004dbfc0): CDiskFile_Seek calls Win32 SetFilePointer on hFile.
// RE_SELFTEST_SKIP(0x004dc060): CDiskFile_Write calls Win32 WriteFile on hFile.
// (0x004dc600 armed by 140z-V5b session 544 below - the 0x004dd660 fixture makes the
//  FillBuffer call RETURN (compressionType 1 / method 0 with position >= size); only the
//  method-0 position<size arm still pairs at the 1998 fseek with stream = 0.)
// (0x004dc660 armed by M144-43 - the FillBufferOrDecompress arms pair at the 1998 fseek.)
// (0x004de3c0/0x004de4b0/0x004de920/0x004deac0 armed by 140z-V5b in st_observer.cpp:
//  the 136d heap recipe + mock list/iterator vtables cover the frees and notifications.)
// ---------------------------------------------------------------------------

typedef int32_t (__attribute__((thiscall)) *MemTell_t)(CMemMappedFile *);
RE_SELFTEST(0x004dc220, "CMemMappedFile_Tell", 200)
{
    CMemMappedFile *f = (CMemMappedFile *)st.buf(0, sizeof(CMemMappedFile));
    st.fill(f, sizeof(*f));
    st.ret(st.call<MemTell_t>(f));
}

typedef int32_t (__attribute__((thiscall)) *MemSeek_t)(CMemMappedFile *, int32_t, int32_t);
RE_SELFTEST(0x004dc230, "CMemMappedFile_Seek", 300)
{
    CMemMappedFile *f = (CMemMappedFile *)st.buf(0, sizeof(CMemMappedFile));
    st.fill(f, sizeof(*f));
    int32_t offset = (int32_t)st.range(0, 64) - 16;
    int32_t origin = (int32_t)st.range(0, 3);
    st.ret(st.call<MemSeek_t>(f, offset, origin));
}

typedef uint32_t (__attribute__((thiscall)) *MemRead_t)(CMemMappedFile *, void *, int32_t, int32_t);
RE_SELFTEST(0x004dc280, "CMemMappedFile_Read", 400)
{
    CMemMappedFile *f = (CMemMappedFile *)st.buf(0, sizeof(CMemMappedFile));
    st.fill(f, sizeof(*f));
    uint8_t *view = (uint8_t *)st.buf(1, 64);
    st.fill(view, 64);
    uint8_t *dst = (uint8_t *)st.buf(2, 64);
    st.fill(dst, 64);
    f->mapView = view;
    f->fileSize = st.range(0, 64);
    f->position = (int32_t)st.range(0, f->fileSize);
    static const int32_t esizes[4] = {0, 1, 4, 8};
    int32_t elemSize = esizes[st.range(0, 3)];
    int32_t maxCnt = (elemSize > 0) ? (64 / elemSize) : 16;
    int32_t elemCount = (int32_t)st.range(0, (uint32_t)maxCnt);
    st.ret((int32_t)st.call<MemRead_t>(f, dst, elemSize, elemCount));
}

typedef int32_t (__attribute__((thiscall)) *MemGetChar_t)(CMemMappedFile *);
RE_SELFTEST(0x004dc2f0, "CMemMappedFile_GetChar", 300)
{
    CMemMappedFile *f = (CMemMappedFile *)st.buf(0, sizeof(CMemMappedFile));
    st.fill(f, sizeof(*f));
    uint8_t *view = (uint8_t *)st.buf(1, 32);
    st.fill(view, 32);
    f->mapView = view;
    f->fileSize = st.range(0, 32);
    f->position = (int32_t)st.range(0, f->fileSize + 2);
    st.ret(st.call<MemGetChar_t>(f));
}

typedef int32_t (__attribute__((thiscall)) *MemIsEOF_t)(CMemMappedFile *);
RE_SELFTEST(0x004dc320, "CMemMappedFile_IsEOF", 200)
{
    CMemMappedFile *f = (CMemMappedFile *)st.buf(0, sizeof(CMemMappedFile));
    st.fill(f, sizeof(*f));
    st.ret(st.call<MemIsEOF_t>(f));
}

typedef int32_t (__attribute__((thiscall)) *ArchIsOpen_t)(CArchiveFile *);
RE_SELFTEST(0x004dc500, "CArchiveFile_IsOpen", 300)
{
    CArchiveFile *f = (CArchiveFile *)st.buf(0, sizeof(CArchiveFile));
    st.fill(f, sizeof(*f));
    if (st.range(0, 2) == 0) f->entry = 0;
    if (st.range(0, 2) == 0) f->buffer = 0;
    st.ret(st.call<ArchIsOpen_t>(f));
}

typedef int32_t (__attribute__((thiscall)) *ArchFlush_t)(CArchiveFile *);
RE_SELFTEST(0x004dc520, "CArchiveFile_Flush", 100)
{
    CArchiveFile *f = (CArchiveFile *)st.buf(0, sizeof(CArchiveFile));
    st.fill(f, sizeof(*f));
    st.ret(st.call<ArchFlush_t>(f));
}

typedef int32_t (__attribute__((thiscall)) *ArchTell_t)(CArchiveFile *);
RE_SELFTEST(0x004dc530, "CArchiveFile_Tell", 200)
{
    CArchiveFile *f = (CArchiveFile *)st.buf(0, sizeof(CArchiveFile));
    st.fill(f, sizeof(*f));
    st.ret(st.call<ArchTell_t>(f));
}

typedef int32_t (__attribute__((thiscall)) *RetNeg1_8_t)(void *, int32_t, int32_t);
RE_SELFTEST(0x004dc540, "VFS_RetNeg1_8", 100)
{
    void *obj = st.buf(0, 16);
    st.fill(obj, 16);
    st.ret(st.call<RetNeg1_8_t>(obj, (int32_t)st.rand(), (int32_t)st.rand()));
}

typedef int32_t (__attribute__((thiscall)) *ArchWrite_t)(CArchiveFile *, const void *, int32_t, int32_t);
RE_SELFTEST(0x004dc550, "CArchiveFile_Write", 100)
{
    CArchiveFile *f = (CArchiveFile *)st.buf(0, sizeof(CArchiveFile));
    void *buf = st.buf(1, 16);
    st.fill(f, sizeof(*f));
    st.ret(st.call<ArchWrite_t>(f, buf, 1, 16));
}

typedef int32_t (__attribute__((thiscall)) *RetNeg1_4_t)(void *, int32_t);
RE_SELFTEST(0x004dc560, "VFS_RetNeg1_4", 100)
{
    void *obj = st.buf(0, 16);
    st.fill(obj, 16);
    st.ret(st.call<RetNeg1_4_t>(obj, (int32_t)st.rand()));
}

typedef int32_t (__attribute__((thiscall)) *ArchIsEOF_t)(CArchiveFile *);
RE_SELFTEST(0x004dc730, "CArchiveFile_IsEOF", 300)
{
    CArchiveFile *f = (CArchiveFile *)st.buf(0, sizeof(CArchiveFile));
    CZprArchiveEntry *e = (CZprArchiveEntry *)st.buf(1, sizeof(CZprArchiveEntry));
    st.fill(f, sizeof(*f));
    st.fill(e, sizeof(*e));
    f->entry = e;
    e->uncompressedSize = (int32_t)st.range(0, 100);
    f->position = (int32_t)st.range(0, 110);
    st.ret(st.call<ArchIsEOF_t>(f));
}

typedef int32_t (__attribute__((thiscall)) *RetZero_t)(void *);
RE_SELFTEST(0x00530b70, "VFS_ReturnZero", 100)
{
    void *obj = st.buf(0, 16);
    st.fill(obj, 16);
    st.ret(st.call<RetZero_t>(obj));
}

typedef void (__attribute__((thiscall)) *IterStep_t)(CObserverListIterator *);
RE_SELFTEST(0x004de5d0, "CObserverListIterator_Next", 400)
{
    CObserverListIterator *self = (CObserverListIterator *)st.buf(0, 0x20);
    st.fill(self, sizeof(*self));
    CObserverList *list = (CObserverList *)st.buf(1, 0x18);
    st.fill(list, 0x18);
    CObserverListNode *n1 = (CObserverListNode *)st.buf(2, 0x10);
    st.fill(n1, 0x10);
    if (st.range(0, 1)) n1->next = 0;
    self->list = st.range(0, 2) ? list : 0;
    self->current = (st.range(0, 1) == 0) ? 0 : n1;
    if (self->list && st.range(0, 1)) self->list->head = n1;
    if (self->list && st.range(0, 3) == 0) self->list->head = 0;
    st.call<IterStep_t>(self);
}

RE_SELFTEST(0x004de640, "CObserverListIterator_Prev", 400)
{
    CObserverListIterator *self = (CObserverListIterator *)st.buf(0, 0x20);
    st.fill(self, sizeof(*self));
    CObserverList *list = (CObserverList *)st.buf(1, 0x18);
    st.fill(list, 0x18);
    CObserverListNode *n1 = (CObserverListNode *)st.buf(2, 0x10);
    st.fill(n1, 0x10);
    if (st.range(0, 1)) n1->prev = 0;
    self->list = st.range(0, 2) ? list : 0;
    self->current = (st.range(0, 1) == 0) ? 0 : n1;
    if (self->list && st.range(0, 1)) self->list->tail = n1;
    if (self->list && st.range(0, 3) == 0) self->list->tail = 0;
    st.call<IterStep_t>(self);
}

RE_SELFTEST(0x004de6b0, "CObserverListIterator_RewindToTail", 400)
{
    CObserverListIterator *self = (CObserverListIterator *)st.buf(0, 0x20);
    st.fill(self, sizeof(*self));
    CObserverList *list = (CObserverList *)st.buf(1, 0x18);
    st.fill(list, 0x18);
    self->list = st.range(0, 2) ? list : 0;
    if (self->list && st.range(0, 2) == 0)
        self->list->tail = (CObserverListNode *)st.buf(2, 0x10);
    st.call<IterStep_t>(self);
}

typedef void (__attribute__((thiscall)) *ListOnUnlink_t)(CObserverList *, CObserverListNode *);
RE_SELFTEST(0x004de9c0, "CObserverList_OnNodeUnlink", 300)
{
    CObserverList *list = (CObserverList *)st.buf(0, 0x18);
    st.fill(list, 0x18);
    CObserverListNode *node = (CObserverListNode *)st.buf(1, 0x10);
    st.fill(node, 0x10);
    CObserverListNode *other = (CObserverListNode *)st.buf(2, 0x10);
    st.fill(other, 0x10);
    list->head = st.range(0, 1) ? node : (st.range(0, 1) ? other : 0);
    list->tail = st.range(0, 1) ? node : (st.range(0, 1) ? other : 0);
    st.call<ListOnUnlink_t>(list, node);
}

// ---------------------------------------------------------------------------
// M136r chunk 1 (session 527): the CFileManager/CVirtualFile lifecycle pair and
// VFS_Open/VFS_Open5 (8 blind functions). All asm cited below read THIS session
// from the context pack listings.
//
// Mock-vtable pattern (as in the M136q blit tests): the object and its vtable
// are st.bufs whose slot entries hold the addresses of file-scope mock
// functions - identical addresses on both sides, because no hook is installed
// (selftest.h header: side 0 calls the original VA, side 1 the registry
// pointer; callees run 1998 code on both sides).
//
// Heap-touching arms follow the 136d recipe (st_net_transport.cpp:5135):
// blocks come from the crt_malloc thunk 0x005230f0, which is NOT a hook, so
// both sides run identical 1998 code; DllMain called crt_compat_set_lib_live(1)
// (loader/dinput_proxy.cpp:96), so the rebuilt bodies' Mem_Free -> crt_free
// (src/core/crt_compat.cpp:305: RE_FUNC 0x00523220 when live) reaches the same
// SmartHeap engine. Only DERIVED values are recorded (a fresh heap pointer is
// never st.ret'ed nor written into a compared buffer), st.ignore covers the
// SmartHeap control block 0x0056f920..0x56FD1F (Q52 recipe), and case counts
// stay small (the control block resets before every side, so each case-side
// recreates the 0x40000 arena -> the Q52 arena-slot diet).
// ---------------------------------------------------------------------------

#define ST_VFS_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0) // crt_malloc thunk (st_net_transport.cpp:5156)

// Shared recorder: the body points this at an st.buf; the mock functions write
// their arguments there, so the buffer comparison sees every call the two sides
// made through the fake vtables.
static void *s_vfs_rec;

// --- 0x004dbab0 CFileManager_DestroyGlobalInstance (cdecl, RET 0) ---
// ASM (pack listing): MOV ECX,[0x005eaec0]; TEST ECX,ECX; JZ 0x004dbac0;
// MOV EAX,[ECX]; PUSH 0x1; CALL [EAX] (vtable slot +0x00 = thiscall + 1 stack
// arg, callee pops: RET 4); the global is cleared on BOTH arms (0x004dbac0).
static int32_t __attribute__((thiscall)) st_vfs_mgrdtor_mock(void *self, uint32_t flags)
{
    uint32_t *rec = (uint32_t *)s_vfs_rec;
    rec[0] = 0x4DBA90u;                      // "slot +0x00 reached" marker
    rec[1] = (uint32_t)(uintptr_t)self;      // the st.buf address (same both sides)
    rec[2] = flags;                          // PUSH 0x1 at 0x004dbabc
    return 0;
}

typedef void (__attribute__((cdecl)) *DestroyMgrFn_t)(void);
RE_SELFTEST(0x004dbab0, "CFileManager_DestroyGlobalInstance", 150)
{
    uint32_t *rec = (uint32_t *)st.buf(2, 0x20);
    st.fill(rec, 0x20);
    s_vfs_rec = rec;
    if (st.range(0, 2) == 0) {
        g_pFileManager = 0;                      // TEST/JZ arm: no call at all
    } else {
        CFileManager *mgr = (CFileManager *)st.buf(0, 0x2c);
        st.fill(mgr, 0x2c);
        uint32_t *vft = (uint32_t *)st.buf(1, 0x18);
        st.fill(vft, 0x18);
        vft[0] = (uint32_t)(uintptr_t)&st_vfs_mgrdtor_mock;   // slot +0x00
        mgr->vtable = (CFileManagerVtbl *)vft;
        g_pFileManager = mgr;
    }
    st.call<DestroyMgrFn_t>();
    st.ret(g_pFileManager == 0);                 // the always-clear store (0x004dbac0)
    // the whole global write is also caught by the .data compare; the st.ret
    // keeps the intent visible and discriminates a side that skipped the store.
}

// --- 0x004dba90 CFileManager_ScalarDeletingDtor (thiscall, RET 0x4) ---
// ASM (pack listing): PUSH ESI; MOV ESI,ECX; CALL 0x004dd8e0 (CFileManager_
// Destruct, ECX=this, no stack args; runs as 1998 code on BOTH sides here);
// TEST byte [ESP+0x8],0x1; JZ 0x004dbaa8; PUSH ESI; CALL 0x00523220 (Mem_Free);
// ADD ESP,0x4; MOV EAX,ESI; POP ESI; RET 0x4.
// Destruct arm: the manager is kept exactly as CFileManager_CreateGlobalInstance
// leaves it (empty openFiles list, archives/entries NULL), so every loop and
// free in 0x004dd8e0 (vfs.cpp:1135-1194, callee 1998 code) is skipped: the only
// writes are self->vtable at 0x004dd8f1/0x004dda03 and openFiles.vtable/unk_04
// at 0x004dda60/66. A populated openFiles list would need real nodes made by
// 0x004de430 (heap) -> out of scope for this chunk.
// Mem_Free(self) (flags bit 0) runs only with a heap-allocated self; with an
// st.buf self the bit is forced clear (0x00523220 would free harness memory).
typedef CFileManager *(__attribute__((thiscall)) *MgrDtorFn_t)(CFileManager *, uint32_t);
RE_SELFTEST(0x004dba90, "CFileManager_ScalarDeletingDtor", 20)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 1) == 0);
    CFileManager *m;
    if (heapSelf) {
        m = (CFileManager *)ST_VFS_MALLOC(0x2c);
        st.ret(m != 0);
    } else {
        m = (CFileManager *)st.buf(0, 0x2c);
        st.fill(m, 0x2c);
    }
    // ctor-shaped field values (0x004db943..0x004db974 stores from T1's dump)
    m->vtable = g_CFileManagerVftable_53d4d8;
    m->openFiles.vtable = g_OpenFilesListVftable_53d4f0;
    m->openFiles.unk_04 = 1;
    m->openFiles.count = 0;
    m->openFiles.iteratorsHead = 0;
    m->openFiles.head = 0;
    m->openFiles.tail = 0;
    m->archives = 0;
    m->numArchives = 0;
    m->entries = 0;
    m->numEntries = 0;
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    CFileManager *r = st.call<MgrDtorFn_t>(m, flags);
    st.ret(r == m);                            // MOV EAX,ESI at 0x004dbaa8 (derived)
}

// --- 0x004dbad0 CVirtualFile_ScalarDeletingDtor (thiscall, RET 0x4) ---
// ASM (pack listing): PUSH ESI; MOV ESI,ECX; MOV EAX,[ESI+0x4];
// MOV [ESI],0x0053d508 (abstract-base vftable); TEST; JZ; PUSH EAX; CALL
// 0x00523220; ADD ESP,4; same pair for +0x08 and +0x10; NEVER +0x0c (matches
// vfs.h:117); TEST byte [ESP+0x8],0x1; JZ; PUSH ESI; CALL 0x00523220;
// MOV EAX,ESI; POP ESI; RET 0x4.
// Family A (self = st.buf): the vftable store and the surviving field pointers
// land in the compared buffer; string fields are real heap blocks so the three
// conditional frees run; flags bit 0 forced clear (Mem_Free(st.buf) faults).
// Family B (self = heap): exercises Mem_Free(self); all stores then land on the
// heap block and only the return equality is comparable.
typedef CVirtualFile *(__attribute__((thiscall)) *VFileDtorFn_t)(CVirtualFile *, uint32_t);
RE_SELFTEST(0x004dbad0, "CVirtualFile_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 2) == 0);
    CVirtualFile *self;
    if (heapSelf) {
        self = (CVirtualFile *)ST_VFS_MALLOC(0x18);
        st.ret(self != 0);
    } else {
        self = (CVirtualFile *)st.buf(0, 0x18);
        st.fill(self, sizeof(*self));
    }
    self->vtable = (CVirtualFileVtbl *)0xA5A5A5A5u;   // overwritten at 0x004dbad6
    self->subMode = (char *)0xC0C0C0C0u;              // never touched (no +0x0c arm)
    self->sourceLine = (int32_t)st.rand();
    char **slot[3] = { &self->filename, &self->mode, &self->sourceFile };
    for (int i = 0; i < 3; i++) {
        if (st.range(0, 1)) {
            char *p = (char *)ST_VFS_MALLOC(4);
            st.ret(p != 0);
            *(uint32_t *)p = st.rand();               // content: free() never reads it
            *slot[i] = p;
        } else {
            *slot[i] = 0;
        }
    }
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    CVirtualFile *r = st.call<VFileDtorFn_t>(self, flags);
    st.ret(r == self);                                // MOV EAX,ESI at 0x004dbb19
}

// --- 0x004db9d0 CFileManager_FileExistsInArchives (thiscall, RET 0x4) ---
// ASM (pack listing): inline strcmp of the arg against the literal at
// 0x00567ca4 (Ghidra read_memory THIS session: "error.txt", = STR_ErrorTxt,
// globals.h:3778); JZ 0x004dba57 (equal -> the second return arm, EAX=0) when
// equal. Then loop i (ESI) over entries [EBP+0x24] while i < numEntries
// [EBP+0x28] (JLE at 004dba15 skips the loop for <= 0): stricmp(entry+0x04, arg)
// via 0x0052a470 (side 1 goes through the CRT_stricmp bridge - same engine);
// JZ breaks with the FOUND index, else INC ESI / ADD EDI,0x28 / CMP-CHECK JL.
// At 004dba39 CMP ESI,numEntries / JGE -> EAX=0; else LEA EDX,[ESI+ESI*4];
// LEA EAX,[entries+EDX*8]; TEST EAX,EAX; SETNZ -> the rebuilt integer-sum form
// (vfs.cpp:325). Entries are NULL only when numEntries <= 0 (004dba19 then
// never runs; NULL entries with count > 0 would fault [0x4] on both sides and
// only feed the WEAK class).
typedef int32_t (__attribute__((thiscall)) *ExistsFn_t)(CFileManager *, const char *);
RE_SELFTEST(0x004db9d0, "CFileManager_FileExistsInArchives", 250)
{
    // slot 6 (offset 96) is the scratch copy for the forced-match entry
    // M145-32: the copy used to run at stride 12 while every lookup below
    // indexes at stride 16, so slots 1-5 became "L.LBM"/"m"/"zzz"(at 48)/
    // empty/empty - the pool strings were sliced and two slots unwritten
    // (review row t3_s0716_vfs, confirmed against this body). Now 16: the
    // six pool names really are the query/entry candidates and the
    // stricmp case-insensitive pair MODEL.LBM/model.lbm is exercised.
    static const char kPool[6][16] = { "error.txt", "MODEL.LBM", "model.lbm",
                                       "Data\\File.bin", "zzz", "" };
    char *strs = (char *)st.buf(2, 7 * 16);
    // copy the pool into the buffer (plain loop)
    for (int i = 0; i < 6; i++) {
        char *d = strs + i * 16;
        const char *p = kPool[i];
        do { *d++ = *p++; } while (p[-1]);
    }
    CFileManager *mgr = (CFileManager *)st.buf(0, 0x2c);
    st.fill(mgr, 0x2c);
    int32_t n = (int32_t)st.range(0, 4);
    if (st.range(0, 5) == 0)
        n = -(int32_t)st.range(0, 3);        // negative count: 004dba15 JLE arm
    CZprArchiveEntry *ent = 0;
    if (n > 0) {
        ent = (CZprArchiveEntry *)st.buf(1, 0x28 * 4);
        st.fill(ent, 0x28 * 4);
    }
    // query: 1/6 the "error.txt" early-out, else another pool string
    const char *name = strs + 16 * (int)st.range(0, 5);
    // EVERY entry gets a pool string: the st.fill bytes of the entry array are
    // garbage pointers and 004dba1d would hand them to _stricmp (0x0052a470
    // faults reading them - such cases fault on both sides and only add noise).
    for (int i = 0; i < n; i++)
        ent[i].filename = (char *)(strs + 16 * (int)st.range(0, 5));
    if (st.range(0, 1) && ent) {            // force a matching entry (stricmp:
        int j = (int)st.range(0, (uint32_t)n - 1);   // "MODEL.LBM" == "model.lbm")
        const char *m = strs + 16 * (int)st.range(0, 5);
        char *d = strs + 96;                // scratch slot 6 (+96..111)
        const char *p = m;
        do { *d++ = *p++; } while (p[-1]);
        ent[j].filename = strs + 96;        // matches `name` iff m equals the query
    }
    mgr->entries = ent;
    mgr->numEntries = n;
    st.ret(st.call<ExistsFn_t>(mgr, name));
}

// --- 0x004db930 CFileManager_CreateGlobalInstance (cdecl, RET 0) ---
// ASM (pack listing): PUSH 0x2c; CALL 0x00523420 (Mem_Alloc) + ADD ESP,4;
// NULL arm stores 0 into [0x005eaec0] (0x004db9bf); else the openFiles stores
// 0x004db943..0x004db95a ([ESI+8]=0 then =1 -> only 1 observable), +0x1c/0x20/
// 0x24/0x28 = 0, [ESI]=0x53d4d8, then FIVE CALLs of 0x004ddd90 with
// (ECX=ESI, PUSH 0x567b50, PUSH pass 0..4) and MOV [0x005eaec0],ESI.
// The callee runs as 1998 code on both sides. selftest.ps1 runs the private
// copy in build\selftest with that as CWD (selftest.ps1:35,123): the mount
// table at 0x00567b50 (Ghidra read_memory THIS session: rows (0x567c94,0),
// (0x567c80,2), then (path,1) rows naming "DATA\DATA000x.ZPR" strings at
// 0x00567be0..) finds no .ZPR files there -> pass 0 counts 0 specs, pass 2
// Mem_Alloc(0*0x28+4), passes 3/4 no-ops. Everything left in the block is the
// ctor constants + heap pointers (in the heap block, not compared).
// Pass 0 also calls CDRom_InitAndVerifyGameDisc (writes 0x005f00bc/0x005f00c0;
// machine-deterministic, the NONDET probe checks exactly that).
// g_pFileManager holds a fresh block address -> st.ignore on the global; the
// body re-reads the block through the pointer and st.ret's only the derived,
// constant fields. 12 cases per the Q52 diet (3 Mem_Alloc runs per case-side).
typedef void (__attribute__((cdecl)) *CreateMgrFn_t)(void);
RE_SELFTEST(0x004db930, "CFileManager_CreateGlobalInstance", 12)
{
    st.ignore(0x005eaec0, 4);
    st.ignore(0x0056f920, 0x400);
    g_pFileManager = (CFileManager *)0xDEADBEEFu;   // sentinel: must be overwritten
    st.call<CreateMgrFn_t>();
    CFileManager *m = g_pFileManager;
    st.ret(m != 0);                                 // the alloc-fail arm can't run here
    st.ret((uint32_t)(uintptr_t)m->vtable);          // 0x53d4d8 (0x004db974)
    st.ret((uint32_t)(uintptr_t)m->openFiles.vtable);// 0x53d4f0 (0x004db95a)
    st.ret(m->openFiles.unk_04);                     // 1 (004db943 store then 004db94d)
    st.ret(m->openFiles.count);                      // 0
    st.ret(m->openFiles.iteratorsHead == 0);
    st.ret(m->openFiles.head == 0);
    st.ret(m->openFiles.tail == 0);
    st.ret(m->archives != 0);                        // pass 0: Mem_Alloc(numArchives*4)
    st.ret(m->numArchives);                          // 0 without archives on disk
    st.ret(m->entries != 0);                         // pass 2: raw[0]=total, entries=raw+1
    st.ret(m->numEntries);                           // 0
}

// --- 0x004dbbe0 CVirtualFile_WriteString (thiscall, RET 0x4) ---
// ASM (pack listing): PUSH ESI; ESI=[ESP+8] (arg); MOV EDX,ECX; PUSH EDI;
// OR ECX,-1 / XOR EAX,EAX / SCASB.REPNE / NOT ECX / DEC ECX  (strlen(arg));
// PUSH 1; PUSH len; PUSH ESI; MOV ECX,EDX; CALL [EAX+0x2c] (vtable Write,
// thiscall + 3 stack args, callee pops RET 0xc); DEC EAX; NEG EAX; SBB EAX,EAX
// -> EAX = (written == 1) ? 0 : -1; POP EDI/ESI; RET 4.
static int32_t s_vfs_wret;
static int32_t __attribute__((thiscall)) st_vfs_write_mock(void *self, const void *buf,
                                                           int32_t elemSize, int32_t count)
{
    uint32_t *rec = (uint32_t *)s_vfs_rec;
    rec[0] = 0x4DBBE0u;                          // "Write slot reached" marker
    rec[1] = (uint32_t)(uintptr_t)self;
    rec[2] = (uint32_t)(uintptr_t)buf;           // st.buf address (same both sides)
    rec[3] = (uint32_t)elemSize;                 // the strlen result
    rec[4] = (uint32_t)count;                    // always 1 (PUSH 1 at 0x004dbbef)
    return s_vfs_wret;
}
typedef int32_t (__attribute__((thiscall)) *WriteStrFn_t)(CVirtualFile *, const char *);
RE_SELFTEST(0x004dbbe0, "CVirtualFile_WriteString", 200)
{
    uint32_t *rec = (uint32_t *)st.buf(3, 0x18);
    st.fill(rec, 0x18);
    s_vfs_rec = rec;
    static const int32_t wvals[5] = { 0, 1, 2, -1, 0x7fffffff };
    s_vfs_wret = wvals[st.range(0, 4)];
    CVirtualFile *f = (CVirtualFile *)st.buf(0, 0x18);
    st.fill(f, 0x18);
    uint32_t *vft = (uint32_t *)st.buf(1, 0x38);
    st.fill(vft, 0x38);
    vft[0x2c / 4] = (uint32_t)(uintptr_t)&st_vfs_write_mock;   // slot +0x2c = Write
    f->vtable = (CVirtualFileVtbl *)vft;
    char *str = (char *)st.buf(2, 32);            // zero init; bytes up to a drawn
    int len = (int)st.range(0, 24);               // length; a random 0 byte may
    for (int i = 0; i < len; i++) {               // end the string earlier
        uint8_t c = (uint8_t)st.rand();
        str[i] = (char)c;
    }
    st.ret(st.call<WriteStrFn_t>(f, str));        // (written==1)?0:-1
}

// --- 0x004dbcf0 VFS_Open / 0x004dbd30 VFS_Open5 ---
// ASM (pack listings): VFS_Open = ECX=self, 4 stack args (E+0x4..E+0x10),
// RET 0x10: it pushes them (reversed) and CALLs mgr vtable [EAX+0x14]
// (openFile4: thiscall ECX=self + 4 stack, callee pops RET 0x10); the result
// is stored to the E+0x10 stack slot (0x004dbd10 - an IN slot becomes the OUT
// variable), TEST; JZ skips the registry call; else LEA ECX,[ESI+0x4]
// (openFiles), PUSH LEA EDX,[ESP+0x14] (& the slot holding r), CALL
// [openFiles.vt +0x0c] (CObserverList add 0x004de430: ECX=list + 1 stack
// RET 4 - the callee MAY rewrite r through the pointer, hence the reload at
// 0x004dbd24), EAX = that (possibly rewritten) slot. VFS_Open5 = same with 5
// stack args (RET 0x14) through vtable slot +0x10 (openFile5, callee pops
// RET 0x14). No hook is installed, so the REAL openFile4/openFile5 (0x004dba70
// / 0x004ddaa0, file I/O) are never entered: the fake vtable gives the mock
// slots, and that is the whole point - these two dispatchers are testable.
// NOTE: the rebuilt body also tests getenv("STRAT_RE_FORCE_RADAR_GEN")
// (vfs.cpp:52-58, a remaster-only switch absent from the 1998 code); it is
// inert unless that variable is set, and then a0/a1 are real st.buf strings
// below so the strstr/strcmp arms stay safe.
static void *s_vfs_open_ret;   // what the open-slot mock returns (same draw both sides)
static void *s_vfs_add_mod;    // if != 0: the add-slot mock writes it through &r
static void * __attribute__((fastcall)) st_vfs_open4_mock(void *self, void *edx_unused,
                                                          int32_t a0, int32_t a1,
                                                          int32_t a2, int32_t a3)
{
    (void)edx_unused;   // side 0 leaves a stack arg in EDX, side 1 passes 0 -> not recorded
    uint32_t *rec = (uint32_t *)s_vfs_rec;
    rec[0] = 0x4DBCF0u;
    rec[1] = (uint32_t)(uintptr_t)self;
    rec[2] = (uint32_t)a0;
    rec[3] = (uint32_t)a1;
    rec[4] = (uint32_t)a2;
    rec[5] = (uint32_t)a3;
    return s_vfs_open_ret;
}
static void * __attribute__((fastcall)) st_vfs_open5_mock(void *self, void *edx_unused,
                                                          int32_t a0, int32_t a1,
                                                          int32_t a2, int32_t a3,
                                                          int32_t a4)
{
    (void)edx_unused;
    uint32_t *rec = (uint32_t *)s_vfs_rec;
    rec[0] = 0x4DBD30u;
    rec[1] = (uint32_t)(uintptr_t)self;
    rec[2] = (uint32_t)a0;
    rec[3] = (uint32_t)a1;
    rec[4] = (uint32_t)a2;
    rec[5] = (uint32_t)a3;
    rec[6] = (uint32_t)a4;
    return s_vfs_open_ret;
}
static void __attribute__((fastcall)) st_vfs_addfile_mock(void *listSelf, void *edx_unused,
                                                          void **ppr)
{
    (void)edx_unused;   // side 0: EDX=&r; side 1 (Fn_This1): EDX=0 -> not recorded
    uint32_t *rec = (uint32_t *)s_vfs_rec;
    rec[8] = 0xADD00001u;                       // (rec[0..6] belong to the open mock)
    rec[9] = (uint32_t)(uintptr_t)listSelf;     // must be mgr+0x04 (openFiles)
    rec[10] = (uint32_t)(uintptr_t)*ppr;        // r as the open arm returned it
    if (s_vfs_add_mod)
        *ppr = s_vfs_add_mod;                   // 0x004dbd10/24: r is reloaded after this
}
typedef void *(__attribute__((fastcall)) *VfsOpen4Fn_t)(CFileManager *, void *,
                                                        int, int, int, int);
typedef void *(__attribute__((fastcall)) *VfsOpen5Fn_t)(CFileManager *, void *,
                                                        int, int, int, int, int);
static CFileManager *vfs_open_fixture(re_st_ctx &st)
{
    CFileManager *mgr = (CFileManager *)st.buf(0, 0x2c);
    st.fill(mgr, 0x2c);
    uint32_t *vft = (uint32_t *)st.buf(1, 0x40);   // mgr vtable (needs slot +0x10/+0x14)
    st.fill(vft, 0x40);
    uint32_t *ovt = (uint32_t *)st.buf(2, 0x40);   // openFiles vtable (slot +0x0c)
    st.fill(ovt, 0x40);
    vft[0x14 / 4] = (uint32_t)(uintptr_t)&st_vfs_open4_mock;
    vft[0x10 / 4] = (uint32_t)(uintptr_t)&st_vfs_open5_mock;
    ovt[0x0c / 4] = (uint32_t)(uintptr_t)&st_vfs_addfile_mock;
    mgr->vtable = (CFileManagerVtbl *)vft;
    mgr->openFiles.vtable = ovt;
    // readable path/mode strings (only the remaster getenv switch would use them)
    char *path = (char *)st.buf(4, 32);
    char *mode = (char *)st.buf(5, 16);
    static const char kPath[] = "model.lbm", kMode[] = "rb";
    for (int i = 0; i < (int)sizeof(kPath); i++) path[i] = kPath[i];
    for (int i = 0; i < (int)sizeof(kMode); i++) mode[i] = kMode[i];
    // what the open slot returns: NULL (no registry call), a buf "stream", or
    // a constant handle (the add mock must not deref it - it only stores)
    switch (st.range(0, 2)) {
    case 0:  s_vfs_open_ret = 0; break;
    case 1:  s_vfs_open_ret = (char *)st.buf(6, 0x18); break;
    default: s_vfs_open_ret = (void *)0x33333333u; break;
    }
    // does the list-add mock rewrite r (the real 0x004de430 may)?
    s_vfs_add_mod = (st.range(0, 2) == 0) ? (void *)0x44444444u : 0;
    return mgr;
}
RE_SELFTEST(0x004dbcf0, "VFS_Open", 40)
{
    uint32_t *rec = (uint32_t *)st.buf(3, 0x40);
    st.fill(rec, 0x40);
    s_vfs_rec = rec;
    CFileManager *mgr = vfs_open_fixture(st);
    char *path = (char *)st.buf(4, 32), *mode = (char *)st.buf(5, 16);
    void *r = st.call<VfsOpen4Fn_t>(mgr, (void *)0, (int)(uintptr_t)path, (int)(uintptr_t)mode,
                                    (int)(uintptr_t)"st_vfs.cpp", (int)0x9b7);
    st.ret(r != 0);
    st.ret((uint32_t)(uintptr_t)r);            // 0 / buf6 address / 0x33333333 / 0x44444444
}
RE_SELFTEST(0x004dbd30, "VFS_Open5", 40)
{
    uint32_t *rec = (uint32_t *)st.buf(3, 0x40);
    st.fill(rec, 0x40);
    s_vfs_rec = rec;
    CFileManager *mgr = vfs_open_fixture(st);
    char *path = (char *)st.buf(4, 32), *mode = (char *)st.buf(5, 16);
    void *r = st.call<VfsOpen5Fn_t>(mgr, (void *)0, (int)(uintptr_t)path, (int)(uintptr_t)mode,
                                    (int)(uintptr_t)"st_vfs.cpp", (int)0x9b8,
                                    (int)st.range(0, 4));
    st.ret(r != 0);
    st.ret((uint32_t)(uintptr_t)r);
}

// ---------------------------------------------------------------------------
// M136r chunk 2 (session 528): VFS_Close, the CDiskFile/CMemMappedFile pair
// (dtors, isOpen, Read, OpenWin32Handle, CreateMapping) and
// CArchiveFile_Construct. All asm cited below read THIS session from the
// context pack listings; vftables decoded THIS session with Ghidra read_memory.
//
// Live Win32 policy for this chunk: kernel32 calls (ReadFile/CreateFileA/
// CloseHandle/SetFilePointer/CreateFileMappingA/UnmapViewOfFile via the IAT
// slots the asm uses) are driven ONLY with guaranteed-invalid handles
// (NULL, INVALID_HANDLE_VALUE, a buffer address, or a random value ORed with
// 0x80000000 - never a small value that could name a live handle, and never
// the -10/-11/-12 pseudo-handles). Both sides make the identical failing call,
// so behaviour is deterministic; only the stores around the failure are
// compared. CreateFileA always gets an unresolvable UNC-ish name so it can
// never create or read a real file.
//
// 0x0053d558 (Ghidra read_memory THIS session): +0x00 = 0x004deb60, all other
// slots purecall 0x00528770 - the UNREGISTERED iterator table (the vfs.h
// comment had the slots shifted by one group; the read above is authoritative).
// 0x0053d580: +0x04 = 0x004de590 RewindToHead, +0x08 = 0x004de5d0 Next,
// +0x10 = 0x004de640 Prev, +0x14 = 0x004de6b0 RewindToTail,
// +0x18 = 0x004de6f0, +0x20 = 0x004de8a0 RemoveCurrent, +0x24 = 0x004de7c0
// InsertAfterCurrent, +0x2c = 0x004dea c0. 0x0053d4f0: +0x00 0x004de920,
// +0x04 0x004de340, +0x08 0x004de3c0, +0x0c 0x004de430, +0x10 0x004de4b0,
// +0x14 0x004de9c0 OnNodeUnlink. These helpers run as 1998 code on BOTH sides
// (no hooks in selftest), reached through the real vftables.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// M145-32 REAL-FILE arms (supersedes the chunk-2 invalid-handle-only policy
// for 0x004dc000 / 0x004dc0c0 / 0x004dc330 / 0x004dd660): the review rows say
// those tests could never take their Win32-success legs. The body now creates
// a small fixed-content temp file in the run's CWD (selftest.ps1 runs the
// private copy under build\selftest, that is the CWD - see the 0x004db930
// note), with a per-PID suffix so a parallel lane's file never collides.
// CreateFileA/WriteFile/SetFilePointer/CloseHandle are kernel32 imports of
// dinput.dll itself (its own MinGW CRT is initialized - the Q117 "no CRT
// start-up" problem is the EXE's CRT, not this DLL's). Handle and view
// addresses differ between sides/runs: record the derived facts with st.ret,
// then ZERO the handle cells (st.buf cells are memcmp'd raw and cannot be
// st.ignore'd - see memory stbuf-cells-not-ignorable).
// ---------------------------------------------------------------------------
// Session 540 (M140l-1 gate): the name now also carries st.index. With ONE name per
// process, a handle left open by an earlier case (a faulting body, or a close the
// kernel has not finished - these arms open with FILE_SHARE_DELETE) made the NEXT
// case's CREATE_ALWAYS truncate fail with ERROR_SHARING_VIOLATION. The first st.ret
// value of the 0x004dc000 test is exactly `make_tmp != 0`, so that flipped between two
// identical runs -> "FAIL/NONDET 004dc000 ... st.ret() values differ at byte 0"
// (gate run 2026-12-01: case 55 FAIL; my repro runs: case 43, case 12).
static void st_vfs_tmp_name(char *out, int idx)   // out >= 26 bytes
{
    static const char kHex[] = "0123456789abcdef";
    const char *p = "st_vfs_";
    while (*p) *out++ = *p++;
    uint32_t pid = GetCurrentProcessId();
    for (int sh = 28; sh >= 0; sh -= 4) *out++ = kHex[(pid >> sh) & 0xF];
    *out++ = '_';
    for (int sh = 12; sh >= 0; sh -= 4) *out++ = kHex[(idx >> sh) & 0xF];
    const char *q = ".tmp";
    while (*q) *out++ = *q++;
    *out = 0;
}

// 64 bytes of fixed content, position 0; returns 0 if the filesystem failed
// (then the caller falls back to the invalid-handle arms). Opens with FULL sharing
// and retries: a transient sharing lock (the just-closed handle of the previous run,
// an AV/indexer scan) must not decide which arm a case takes.
static int st_vfs_make_tmp(const char *path)
{
    uint8_t data[64];
    for (int i = 0; i < 64; i++) data[i] = (uint8_t)(i * 7 + 1);
    for (int attempt = 0; attempt < 8; attempt++) {
        HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD wr = 0;
            int ok = WriteFile(h, data, 64, &wr, 0) && wr == 64;
            CloseHandle(h);
            if (ok) {
                // Settle: a real-time scanner/indexer opens a freshly written file for
                // a few tens of ms. The arm under test then calls CreateFileA with the
                // SHARE mode the game computes (0 for most cases) and transiently gets
                // ERROR_SHARING_VIOLATION -> the 004dc0c0 `h == 0` record flips between
                // the two identical runs / between the two sides (seen 2026-12-02:
                // case 63 original 00 / rebuilt 01). Waiting removes the race window.
                Sleep(120);
                return 1;
            }
        }
        Sleep(25);
    }
    return 0;
}

// --- 0x004dbd80 VFS_Close (thiscall ECX=mgr + 1 stack arg, RET 0x4) ---
// ASM (pack): stack CObserverListIterator at E-0x20 (vtable/isRegistered/list/
// current/index/atBol/atEol/direction, matches vfs.h); isRegistered =
// (openFiles->unk_04 != 0) (0x004dbdb6); if set: new 0xc via 0x00523420 +
// VFS_NodeInit(node, &it, iteratorsHead) (0x004dec60) + iteratorsHead store.
// it.vtable=0x0053d580 (0x004dbdfd); CALL VFS_IterReset(&it,...,1); CALL
// [vt+4] RewindToHead; search loop while atEol==0: CMP [current],*pp (0x004dbe29),
// else CALL [vt+8] Next; found (atEol still 0) -> CALL [vt+0x20] RemoveCurrent
// (0x004dbe4c). Then *pp != 0 -> CALL [obj+0](obj, PUSH 1) (0x004dbe59), *pp=0,
// it.vtable back to 0x0053d558, and if isRegistered the iteratorsHead chain is
// walked for node+4 == &it, unlinked (prev/next patch) and Mem_Free'd
// (0x00523220 at 0x004dbebd). Returns 0 (XOR EAX at both RET sites, RET 0x4).
// RemoveCurrent itself (Ghidra decompile THIS session) no-ops unless
// it.isRegistered && current && list, then calls list->vtable+0x14 OnNodeUnlink,
// notifies every chain iterator vtable+0x24, unlinks current and crt_free's it,
// and decrements list->count -> the "found+registered" arm MUST use a heap data
// node; "found, reg=0" keeps the st.buf node (RemoveCurrent returns at the gate).
static void __attribute__((thiscall)) st_vfs_objdtor_mock(void *self, uint32_t flags)
{
    uint32_t *rec = (uint32_t *)s_vfs_rec;
    rec[0] = 0x4DBD80u;                      // "obj slot +0x00 reached" marker
    rec[1] = (uint32_t)(uintptr_t)self;      // the st.buf obj address
    rec[2] = flags;                          // PUSH 0x1 at 0x004dbe57
}

typedef int (__attribute__((fastcall)) *VfsCloseFn_t)(CFileManager *, void *, void **);
RE_SELFTEST(0x004dbd80, "VFS_Close", 80)
{
    st.ignore(0x0056f920, 0x400);
    uint32_t *rec = (uint32_t *)st.buf(6, 0x10);
    st.fill(rec, 0x10);
    s_vfs_rec = rec;

    CFileManager *mgr = (CFileManager *)st.buf(0, 0x2c);
    st.fill(mgr, 0x2c);
    mgr->openFiles.vtable = g_OpenFilesListVftable_53d4f0;  // real: OnNodeUnlink 1998 code
    int arm = (int)st.range(0, 3);
    // arm 0 empty, 1 st.buf 2-node not-found, 2 st.buf 1-node found (reg forced 0),
    // 3 heap 1-node found (reg forced 1 -> RemoveCurrent frees the node)
    mgr->openFiles.unk_04 = (arm == 2) ? 0 : (arm == 3) ? 1 : (int32_t)st.range(0, 1);
    mgr->openFiles.count = (int32_t)st.range(0, 2);
    mgr->openFiles.iteratorsHead = 0;

    // the object *pp refers to (deleted through a fake vtable slot 0)
    void *objvft = st.buf(5, 0x08);
    st.fill(objvft, 0x08);
    *(uint32_t *)objvft = (uint32_t)(uintptr_t)&st_vfs_objdtor_mock;
    uint8_t *obj = (uint8_t *)st.buf(4, 0x08);
    st.fill(obj, 0x08);
    *(void **)obj = objvft;
    void *ppval = (st.range(0, 2) == 0) ? 0 : obj;

    CObserverListNode *n1 = 0, *n2 = 0;
    if (arm == 1) {
        n1 = (CObserverListNode *)st.buf(1, 0x0c);
        n2 = (CObserverListNode *)st.buf(2, 0x0c);
        st.fill(n1, 0x0c); st.fill(n2, 0x0c);
        n1->data = (void *)0x77777777u; n1->prev = 0; n1->next = n2;
        n2->data = (void *)0x66666666u; n2->prev = n1; n2->next = 0;
        mgr->openFiles.head = n1;
        mgr->openFiles.tail = n2;
    } else if (arm == 2 || arm == 3) {
        if (arm == 2)
            n1 = (CObserverListNode *)st.buf(1, 0x0c);
        else
            n1 = (CObserverListNode *)ST_VFS_MALLOC(0x0c);   // freed by RemoveCurrent
        st.ret(n1 != 0);
        n1->data = ppval; n1->prev = 0; n1->next = 0;        // "found" iff *pp == data
        mgr->openFiles.head = n1;
        mgr->openFiles.tail = n1;
    } else {
        mgr->openFiles.head = 0;
        mgr->openFiles.tail = 0;
    }

    void **pp = (void **)st.buf(3, 4);
    *pp = ppval;
    st.ret(st.call<VfsCloseFn_t>(mgr, (void *)0, pp));       // always 0
    st.ret(*pp == 0);                                        // MOV [ESI],EDI at 0x004dbe5f
    st.ret(mgr->openFiles.iteratorsHead == 0);               // registered node unlinked
}

// --- 0x004dbed0 CDiskFile_ScalarDeletingDtor (thiscall, RET 0x4) ---
// ASM (pack): MOV EAX,[ESI+0x18]; MOV [ESI],0x0053d5c0; if hFile: CALL
// [0x00600584] CloseHandle + [ESI+0x18]=0 (0x004dbee7); MOV [ESI],0x0053d508;
// conditional frees +0x04/+0x08/+0x10 (0x00523220), never +0x0c; TEST byte
// [E+0x4],1 -> free self; MOV EAX,ESI; RET 0x4. CloseHandle gets a
// guaranteed-invalid handle: the failing call is identical on both sides and
// the zero store is visible in the compared buffer.
typedef CDiskFile *(__attribute__((thiscall)) *DiskDtorFn_t)(CDiskFile *, uint32_t);
RE_SELFTEST(0x004dbed0, "CDiskFile_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 2) == 0);
    CDiskFile *self;
    if (heapSelf) {
        self = (CDiskFile *)ST_VFS_MALLOC(0x24);
        st.ret(self != 0);
    } else {
        self = (CDiskFile *)st.buf(0, 0x24);
        st.fill(self, sizeof(*self));
    }
    self->vtable = (CVirtualFileVtbl *)0xA5A5A5A5u;   // overwritten at 0x004dbed6
    self->subMode = (char *)0xC0C0C0C0u;              // never freed (+0x0c arm)
    self->sourceLine = (int32_t)st.rand();
    char **slot[3] = { &self->filename, &self->mode, &self->sourceFile };
    for (int i = 0; i < 3; i++) {
        if (st.range(0, 1)) {
            char *p = (char *)ST_VFS_MALLOC(4);
            st.ret(p != 0);
            *(uint32_t *)p = st.rand();
            *slot[i] = p;
        } else {
            *slot[i] = 0;
        }
    }
    // invalid hFile arms only (see the chunk-2 policy block above)
    uint32_t pick = st.range(0, 3);
    uint32_t hv = (pick == 0) ? 0u : (pick == 1) ? 0xFFFFFFFFu
              : (pick == 2) ? (uint32_t)(uintptr_t)st.buf(2, 4)
                            : (st.rand() | 0x80000000u);
    self->hFile = (void *)(uintptr_t)hv;
    st.ret(self->hFile != 0);
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    CDiskFile *r = st.call<DiskDtorFn_t>(self, flags);
    st.ret(r == self);                                // MOV EAX,ESI at 0x004dbf34
}

// --- 0x004dbf40 VFS_HasField18 (vtable slot +0x04 on 0x0053d5c0) ---
// ASM (pack): MOV EDX,[ECX+0x18]; XOR EAX,EAX; TEST EDX,EDX; SETNZ AL; RET -
// exactly (this->hFile != 0), no stack args (same shape as VFS_HasField28 T1a).
typedef int (__attribute__((fastcall)) *DiskIsOpen_t)(CDiskFile *);
RE_SELFTEST(0x004dbf40, "VFS_HasField18", 250)
{
    CDiskFile *f = (CDiskFile *)st.buf(0, sizeof(CDiskFile));
    st.fill(f, sizeof(*f));
    if (st.range(0, 1)) f->hFile = 0;                 // both arms
    st.ret(st.call<DiskIsOpen_t>(f));                 // 0 or 1 (SETNZ)
}

// --- 0x004dc000 CDiskFile_Read (thiscall, RET 0xc) ---
// ASM (pack): bytes = elemCount(EBX)*elemSize(ESI) (0x004dc010 IMUL); the
// bytesRead slot is PRE-STORED with `bytes` (0x004dc01d MOV [ESP+0x20],EAX -
// and reuses the elemCount incoming slot, safe because EBX/ESI hold copies);
// ReadFile via IAT [0x00600594]; TRUE arm reloads the slot (0x004dc031);
// result==0 && (int32)elemSize>0 && (int32)elemCount>0 -> [EDI+0x1c]=1
// (0x004dc035-41, signed JLE arms - NOT on a short read); elemSize==0 ->
// JZ -> EAX=0 (0x004dc058), else XOR EDX,EDX / DIV ESI (0x004dc04e).
// hFile was always an invalid handle -> ReadFile failed identically on both
// sides and the success branch (0x004dc02f..0x004dc031), the eof store
// (0x004dc037) and the division were never taken on a working stream.
// M145-32: half the cases pin hFile to a real read handle on the 64-byte
// temp file: arm 3 reads the whole file (bytesRead = request), arm 4 seeks to
// EOF first (ReadFile TRUE, bytesRead 0 -> the eof=1 store and return 0), arm
// 5 seeks to 32 (short read -> r = 32/esize, NO eof store "not on a short
// read"). The handle value is process state: CloseHandle + zero f->hFile
// after the call, and esize/ecount are capped (sizes {0,1,4}, counts
// {0,1,4,16}, max 64 bytes) so a real ReadFile never overruns the st.buf.
typedef uint32_t (__attribute__((thiscall)) *DiskReadFn_t)(CDiskFile *, void *, uint32_t, uint32_t);
RE_SELFTEST(0x004dc000, "CDiskFile_Read", 200)
{
    CDiskFile *f = (CDiskFile *)st.buf(0, sizeof(CDiskFile));
    st.fill(f, sizeof(*f));
    void *buf = st.buf(1, 64);
    st.fill(buf, 64);
    static const uint32_t esizes[5] = { 0, 1, 4, 8, 0xFFFFFFFFu };  // last = (int32)-1
    static const uint32_t ecounts[5] = { 0, 1, 4, 16, 0x80000000u };
    int realArm = 0;
    if (st.range(0, 1) == 0) {                       // 1/2 of the cases real
        char tname[32];
        st_vfs_tmp_name(tname, st.index);
        st.ret(st_vfs_make_tmp(tname) != 0);
        HANDLE h = CreateFileA(tname, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                               0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
        realArm = (h != INVALID_HANDLE_VALUE);
        st.ret(realArm);
        if (realArm) {
            f->hFile = h;
            if (st.range(0, 2) == 1) SetFilePointer(h, 0, 0, FILE_END);  // read-past-EOF
            else if (st.range(0, 2) == 2) SetFilePointer(h, 32, 0, FILE_BEGIN); // short
        }
    }
    if (!realArm) {
        uint32_t pick = st.range(0, 3);
        f->hFile = (void *)(uintptr_t)((pick == 0) ? 0u : (pick == 1) ? 0xFFFFFFFFu
                                      : (pick == 2) ? (uint32_t)(uintptr_t)st.buf(2, 4)
                                                    : (st.rand() | 0x80000000u));
    }
    uint32_t esize, ecount;
    if (realArm) { esize = esizes[st.range(0, 2)]; ecount = ecounts[st.range(0, 3)]; }
    else {
        int useRandom = (st.range(0, 3) == 0);
        esize = useRandom ? st.rand() : esizes[st.range(0, 4)];
        ecount = useRandom ? st.rand() : ecounts[st.range(0, 4)];
    }
    uint32_t r = st.call<DiskReadFn_t>(f, buf, esize, ecount);
    st.ret(r);
    st.ret(f->eof);                                   // [EDI+0x1c] arm (buffer compares too)
    if (realArm) {
        st.ret(*(uint32_t *)buf);                     // first word (also raw-compared)
        CloseHandle((HANDLE)f->hFile);
        f->hFile = 0;                                 // process-state handle: zero out
    }
}

// --- 0x004dc0c0 CDiskFile_OpenWin32Handle (thiscall, RET 0xc) ---
// ASM (pack): _strchr (0x005291f0, live 1998 CRT on both sides) mode 'w'(0x77)
// -> access 0x40000000 / disposition 2; else 'a'(0x61) -> [ESI+0x20]=1 (append)
// + 0x40000000/4; else '+'(0x2b) decides 0xc0000000 vs 0x80000000, disposition
// 3. shareFlag: 0x20->1, 0x30->2, 0x40->3 (the SUB/NEG/SBB/AND-0xFD/ADD-3
// group at 0x004dc13f yields 0 for everything else), else 0. +0x1c eof = 0
// (0x004dc0cb). CreateFileA via IAT [0x00600590] with attrs 0x80, security 0,
// template 0; CMP EAX,-1 -> 0 (0x004dc170). The function itself never stores
// hFile (the callers 0x004ddc5b/0x004ddd2b do). The filename is an
// unresolvable UNC-ish path -> CreateFileA fails with no filesystem side
// effect, so the visible stores were +0x1c/+0x20 and EAX=0: the computed
// dwDesiredAccess / dwCreationDisposition / dwShareMode groups and the
// JNZ success return (0x004dc173) were blind. M145-32: half the cases pass
// the temp-file path instead - the file already exists, so "r"/"rb"/"r+"
// (OPEN_EXISTING), "w"/"wb" (CREATE_ALWAYS) and "a"/"ab" (OPEN_ALWAYS, the
// append store) all SUCCEED; the returned handle is process state, so the
// body records `h == 0` (the derived flag), Closes it and never stores it in
// the compared buffer. The UNC arm (and the never-matching mode "x") keep
// the failure legs.
typedef void *(__attribute__((thiscall)) *OpenHandleFn_t)(CDiskFile *, const char *,
                                                          const char *, int32_t);
RE_SELFTEST(0x004dc0c0, "CDiskFile_OpenWin32Handle", 120)
{
    CDiskFile *f = (CDiskFile *)st.buf(0, sizeof(CDiskFile));
    st.fill(f, sizeof(*f));
    char *name = (char *)st.buf(1, 32);
    static const char kBad[] = "\\\\st_vfs_nx\\y";     // UNC: never resolves, never creates
    int realPath = (st.range(0, 1) == 0);              // 1/2 of the cases: real file
    if (realPath) {
        st_vfs_tmp_name(name, st.index);              // 24 chars + NUL < 32
        st.ret(st_vfs_make_tmp(name) != 0);           // exists before the call
    } else {
        for (int i = 0; i < (int)sizeof(kBad); i++) name[i] = kBad[i];
        for (int i = (int)sizeof(kBad); i < 31; i++) name[i] = (char)st.range(1, 255);
        name[31] = 0;
    }
    char *modes = (char *)st.buf(4, 8 * 8);
    static const char kModes[8][8] = { "w", "wb", "a", "ab", "rb", "r+b", "r", "x" };
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 8; j++)
            modes[i * 8 + j] = kModes[i][j];
    if (st.range(0, 7) == 0) modes[7 * 8] = 0;         // empty mode: all strchr arms miss
    static const int32_t shares[7] = { 0, 0x10, 0x20, 0x30, 0x40, 0x50, 0x41 };
    int32_t share = (st.range(0, 5) == 0) ? (int32_t)st.rand() : shares[st.range(0, 6)];
    void *h = st.call<OpenHandleFn_t>(f, name, modes + 8 * (int)st.range(0, 7), share);
    st.ret(h == 0);                                    // INVALID mapped to 0 at 0x004dc175
    if (h != 0) CloseHandle((HANDLE)h);                // success leg: drop the handle
    st.ret(f->append);                                 // +0x20: 0 (0x004dc0d2) or 1 (0x004dc100)
    st.ret(f->eof);                                    // +0x1c: always 0 here
}

// --- 0x004dc180 CMemMappedFile_ScalarDeletingDtor (thiscall, RET 0x4) ---
// ASM (pack): MOV EAX,[ESI+0x28]; MOV [ESI],0x0053d5f8; if mapView: CALL
// [0x00600520] UnmapViewOfFile (NO store back); MOV EAX,[ESI+0x24]; if: CALL
// [0x00600584] CloseHandle - +0x24 NOT zeroed (no store at the 0x004dc1a6
// site); MOV [ESI],0x0053d5c0; hFile+0x18: CloseHandle + zero (0x004dc1b8);
// MOV [ESI],0x0053d508; frees +0x04/+0x08/+0x10, never +0x0c; flags&1 free
// self; MOV EAX,ESI; RET 0x4. mapView/hMapping get an invalid buffer address
// or INVALID_HANDLE_VALUE; UnmapViewOfFile/CloseHandle fail identically.
typedef CMemMappedFile *(__attribute__((thiscall)) *MemDtorFn_t)(CMemMappedFile *, uint32_t);
RE_SELFTEST(0x004dc180, "CMemMappedFile_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 2) == 0);
    CMemMappedFile *self;
    if (heapSelf) {
        self = (CMemMappedFile *)ST_VFS_MALLOC(0x34);
        st.ret(self != 0);
    } else {
        self = (CMemMappedFile *)st.buf(0, 0x34);
        st.fill(self, sizeof(*self));
    }
    self->vtable = (CVirtualFileVtbl *)0xA5A5A5A5u;
    self->subMode = (char *)0xC0C0C0C0u;
    self->sourceLine = (int32_t)st.rand();
    char **slot[3] = { &self->filename, &self->mode, &self->sourceFile };
    for (int i = 0; i < 3; i++) {
        if (st.range(0, 1)) {
            char *p = (char *)ST_VFS_MALLOC(4);
            st.ret(p != 0);
            *(uint32_t *)p = st.rand();
            *slot[i] = p;
        } else {
            *slot[i] = 0;
        }
    }
    uint32_t hv = (st.range(0, 2) == 0) ? 0 : (st.range(0, 1) ? 0xFFFFFFFFu
                                                             : (uint32_t)(uintptr_t)st.buf(2, 4));
    self->hFile = (void *)(uintptr_t)hv;               // zeroed after the failing Close
    self->hMapping = (void *)(uintptr_t)((hv && st.range(0, 1)) ? 0x33330000u : hv);
    self->mapView = (st.range(0, 2) == 0) ? 0 : st.buf(3, 16);  // not a mapped view: fails
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    CMemMappedFile *r = st.call<MemDtorFn_t>(self, flags);
    st.ret(r == self);                                 // MOV EAX,ESI at 0x004dc205
}

// --- 0x004dc330 CMemMappedFile_CreateMapping (thiscall, RET 0) ---
// ASM (pack): zeroes +0x24/+0x28/+0x2c (0x004dc338/40/47); gate
// strchr(mode,'r') != 0 (0x004dc356) && strchr(mode,'+') == 0 (0x004dc36a);
// hFile +0x18 != 0 (0x004dc36f): SetFilePointer(+0x18,0,0,2) via IAT
// [0x0060059c] -> +0x2c (0x004dc388); virtual Seek(this,0,0) via [self vt +0x10]
// (0x004dc38b; 0x0053d5f8 +0x10 = 0x004dc230 - pure position/eof math);
// CreateFileMappingA(+0x18,0,2,0,0,0) via IAT [0x00600548] -> +0x24
// (0x004dc3a2). OUTSIDE the hFile guard: +0x24 != 0 -> MapViewOfFile(+0x24,
// 4,0,0,0) via IAT [0x00600544] -> +0x28 (0x004dc3bb).
// M145-32: the review row is right that the mapping leg was unreachable -
// every case fed an invalid handle. About a third of the cases (mode 'rb'
// or 'r' = the only modes that pass the strchr gates anyway) now pin hFile
// to a real GENERIC_READ handle on the 64-byte temp file: SetFilePointer
// returns 64 into +0x2c, the vtable Seek runs (1998 code, position/eof
// math), CreateFileMappingA(dwProtect 2 = PAGE_READONLY - a read handle is
// enough) and MapViewOfFile both succeed. Mapping/view/handle VALUES are
// process state: record the derived flags with st.ret, then CloseHandle and
// zero +0x18/+0x24/+0x28 in the st.buf before the case-side compare.
typedef void (__attribute__((thiscall)) *CreateMapFn_t)(CMemMappedFile *);
RE_SELFTEST(0x004dc330, "CMemMappedFile_CreateMapping", 120)
{
    CMemMappedFile *f = (CMemMappedFile *)st.buf(0, sizeof(CMemMappedFile));
    st.fill(f, sizeof(*f));
    f->vtable = (CVirtualFileVtbl *)(uintptr_t)g_CMemMappedFileVftable_53d5f8; // slot +0x10 Seek
    char *modes = (char *)st.buf(1, 8 * 8);
    static const char kModes[8][8] = { "rb", "r", "r+b", "w", "wb", "r~b", "", "x" };
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 8; j++)
            modes[i * 8 + j] = kModes[i][j];
    int modeIdx = (int)st.range(0, 7);
    f->mode = modes + 8 * modeIdx;
    int realArm = 0;
    if ((modeIdx == 0 || modeIdx == 1) && st.range(0, 1) == 0) {
        char tname[32];
        st_vfs_tmp_name(tname, st.index);
        st.ret(st_vfs_make_tmp(tname) != 0);
        HANDLE h = CreateFileA(tname, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                               0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
        realArm = (h != INVALID_HANDLE_VALUE);
        st.ret(realArm);
        if (realArm) f->hFile = h;
    }
    if (!realArm) {
        // invalid hFile (0x80000000-set values cannot name a live handle;
        // 0xFFFFFFFF deliberately NOT used: CreateFileMappingA treats it as a
        // pagefile request instead of ERROR_INVALID_HANDLE)
        uint32_t hv = (st.range(0, 2) == 0) ? 0
                    : (st.range(0, 1) ? (uint32_t)(uintptr_t)st.buf(2, 4)
                                      : (st.rand() | 0x80000000u));
        f->hFile = (void *)(uintptr_t)hv;
    }
    st.call<CreateMapFn_t>(f);
    st.ret(f->hMapping == 0);
    st.ret(f->fileSize == 0xFFFFFFFFu);   // failed SetFilePointer, only invalid hv != 0
    st.ret(f->mapView == 0);
    if (realArm) {
        st.ret(f->fileSize == 64);        // SetFilePointer(h,0,0,FILE_END) at 0x004dc388
        // The mapped VIEW keeps the file open: without unmapping, the NEXT
        // case's CREATE_ALWAYS truncate fails sharing-violation -> the
        // 004dc330 NONDET seen at the first M145-32 gate run (case 13).
        if (f->mapView) UnmapViewOfFile(f->mapView);
        if (f->hMapping) CloseHandle((HANDLE)f->hMapping);
        f->hMapping = 0; f->mapView = 0;  // handle/view addresses: zero before compare
        CloseHandle((HANDLE)f->hFile);
        f->hFile = 0;
    }
}

// --- 0x004dc3c0 CArchiveFile_Construct (thiscall, RET 0x14) ---
// ASM (pack): strdup trio via 0x00536e60 (entry? entry->+4 : 0; mode; source
// file +0x10), '+'-split of the strdup'd mode at '~'(0x7e) 0x004dc40c-28
// (*tilde=0, subMode=tilde+1); +0x14 = sourceLine; vtable 0x0053d630 at
// 0x004dc44c; +0x18/+0x1c/+0x20/+0x24 = 0; entry==0 -> RET 0x14 (0x004dc45e).
// strpbrk(strdup'd mode, 0x00567cb0) - Ghidra read_memory THIS session: the
// literal is "wa+" - != 0 -> skip; strchr(mode,'r') == 0 -> skip;
// entry+0x24 == 0x30 or 0x10 -> skip; entry+0x20 != 0 && entry+0x24 != arg3 ->
// skip; else +0x18=entry, INC entry+0x20, entry+0x24 = arg3; MOVSX byte
// [entry+0x10]: 0 -> bufferSize 0x2000, 1 -> [entry+0x1c], other -> the STALE
// +0x28 (never stored before the read at 0x004dc4d4 - the rebuild leaves the
// field alone and both sides see the same pre-filled value); Mem_Alloc
// (0x00523420) -> +0x20; CALL 0x004dd660 FillBufferOrDecompress(self,1).
// Heap pointers (filename/mode/subMode/sourceFile/buffer) are recorded as
// derived bools + content prefixes, then zeroed in the buffer so the raw
// allocation addresses never enter the comparison. entry->archive is pinned 0
// so the callee faults deterministically (or returns) on both sides in the
// entering arms - kept to a minority of the cases via the shareFlags guards.
typedef CArchiveFile *(__attribute__((thiscall)) *ArchCtorFn_t)(CArchiveFile *,
                                                                CZprArchiveEntry *,
                                                                const char *, int32_t,
                                                                const char *, int32_t);
RE_SELFTEST(0x004dc3c0, "CArchiveFile_Construct", 40)
{
    st.ignore(0x0056f920, 0x400);
    CArchiveFile *f = (CArchiveFile *)st.buf(0, sizeof(CArchiveFile));
    st.fill(f, sizeof(*f));
    char *strs = (char *)st.buf(2, 8 * 16);
    static const char kStr[8][16] = { "st_ent.bin", "model.lbm", "r", "rb", "w", "r~b", "r+", "" };
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 16; j++)
            strs[i * 16 + j] = kStr[i][j];

    // SIZING POLICY (session 528, two killed runs): every entry/fixture SIZE
    // that can reach a heap allocation MUST be capped. The 1998
    // 0x004dd660 compType-1 arm crt_malloc's entry->compressedSize TWICE
    // (g_LzhCompBuf/g_LzhOutBufAlloc at 0x004dd6a5-0x004dd6c7) and the ctor
    // Mem_Alloc's the stale +0x28 when compType > 1 - a random ~4 GB request
    // spins SmartHeap and the whole run HUNG. The 12-arm ladder proved:
    // - entry->archive = 0 makes the 1998 fseek/fread stream read fault at
    //   0x004dd687 (read of address 0); that fault pairs cleanly on both
    //   sides ("2 of them faulted the same way"), so compType 0 (with
    //   uncompressedSize > 0) and compType 1 ENTER arms are arm-able;
    // - with capped sizes all 12 arms PASS.
    CZprArchiveEntry *e = (st.range(0, 3) == 0) ? 0 : (CZprArchiveEntry *)st.buf(1, 0x28);
    f->bufferSize = (int32_t)((st.range(0, 3) == 3) ? st.range(0, 0x400u)   // stale +0x28 arm
                                                    : 16u * st.range(0, 8u));
    if (e) {
        st.fill(e, 0x28);
        e->archive = 0;                                // never a FILE*
        e->filename = strs + 16 * (int)st.range(0, 1); // REAL strings (strdup derefs)
        // capped: compressedSize feeds the callee's two mallocs (compType 1);
        // uncompressedSize feeds the ctor bufferSize store and the loop bound
        e->compressedSize = (int32_t)st.range(0, 64);
        e->uncompressedSize = (int32_t)(st.range(0, 3) == 3 ? 4u * st.range(0, 0x400u)
                                                            : 16u * st.range(0, 4u));
        e->compressionType = (int8_t)(st.range(0, 3) == 3 ? st.rand() : st.range(0, 2));
        int g = (int)st.range(0, 3);                   // guard arm, see the ASM block above
        e->shareFlags = (g == 0) ? 0x30 : (g == 1) ? 0x10 : 0x20;
        e->refCount = (int32_t)((g == 2) ? st.range(1, 5)
                                         : (st.range(0, 2) == 0 ? 0 : st.range(1, 5)));
    }
    const char *mode = (st.range(0, 5) == 0) ? 0 : strs + 16 * (2 + (int)st.range(0, 5));
    int32_t argShare;
    if (e) {
        int g = (e->shareFlags == 0x30) ? 0 : (e->shareFlags == 0x10) ? 1
                : (st.range(0, 3) == 2) ? 2 : 3;
        argShare = (g == 2) ? 0x21                        // 0x004dc4a5 mismatch-skip arm
                            : (int32_t)e->shareFlags;     // equal arm (entry block reached)
    } else {
        argShare = (int32_t)st.rand();
    }
    const char *srcFile = (st.index & 1) ? "st_vfs.cpp" : 0;
    int32_t srcLine = 0x1234 + st.index;

    CArchiveFile *r = st.call<ArchCtorFn_t>(f, e, mode, argShare, srcFile, srcLine);
    st.ret(r == f);                                    // MOV EAX,ESI at 0x004dc4ec
    st.ret((uint32_t)(uintptr_t)f->vtable == 0x0053d630u); // 0x004dc44c store
    // derived content of the strdup'd fields, then clear the raw heap pointers
    st.ret(f->filename != 0);
    if (f->filename) { st.ret((uint16_t)*(uint16_t *)f->filename); f->filename = 0; }
    st.ret(f->mode != 0);
    if (f->mode) { st.ret((uint8_t)*f->mode); f->mode = 0; } // 1 byte: the pool has "" (block=1)
    st.ret(f->subMode != 0);
    if (f->subMode) { st.ret((uint8_t)*f->subMode); f->subMode = 0; }
    st.ret(f->sourceFile != 0);
    if (f->sourceFile) { st.ret((uint16_t)*(uint16_t *)f->sourceFile); f->sourceFile = 0; }
    st.ret(f->entry == 0 || f->entry == e);            // +0x18 (either 0 or the st.buf entry)
    if (f->entry && f->entry != e) f->entry = 0;       // keep +0x18 comparable when bogus
    st.ret(f->buffer != 0);                            // Mem_Alloc(+0x28) result
    if (f->buffer) f->buffer = 0;
    st.ret(f->position);                               // +0x1c = 0
    st.ret(f->bufferPos);                              // +0x24 = 0
}

// --- 0x004dc570 CArchiveFile_ScalarDeletingDtor (thiscall, RET 0x4) ---
// ASM (pack): PUSH ESI/MOV ESI,ECX; MOV EAX,[ESI+0x20]; MOV [ESI],0x0053d630;
// buffer(+0x20) != 0 -> CALL 0x00523220, NO store back (0x004dc581); entry(+0x18)
// != 0 -> DEC [EAX+0x20], re-load +0x20 (0x004dc597), TEST -> JNZ; zero ->
// MOV [EAX+0x24],0 (0x004dc5a1). MOV [ESI],0x0053d508; conditional frees
// +0x04/+0x08/+0x10 via 0x00523220, NEVER +0x0c (subMode); TEST byte [E+0x4],1
// -> PUSH ESI; CALL 0x00523220 (0x004dc5e6); MOV EAX,ESI; POP ESI; RET 0x4.
// Chunk-2 heap recipe: self heap (flags bit 0 allowed) or st.buf (bit forced
// clear - Mem_Free(st.buf) would fault the harness pool); string fields real
// heap blocks (freed); entry lives in an st.buf so the DEC refCount and the
// shareFlags zero store are compared by the buffer diff. buffer(+0x20) gets a
// heap block or 0 (Mem_Free of an st.buf address never armed).
typedef CArchiveFile *(__attribute__((thiscall)) *ArchDtorFn_t)(CArchiveFile *, uint32_t);
RE_SELFTEST(0x004dc570, "CArchiveFile_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 2) == 0);
    CArchiveFile *self;
    if (heapSelf) {
        self = (CArchiveFile *)ST_VFS_MALLOC(0x2c);
        st.ret(self != 0);
    } else {
        self = (CArchiveFile *)st.buf(0, 0x2c);
        st.fill(self, sizeof(*self));
    }
    self->vtable = (CVirtualFileVtbl *)0xA5A5A5A5u;    // overwritten at 0x004dc576
    self->subMode = (char *)0xC0C0C0C0u;               // never freed (+0x0c arm)
    self->sourceLine = (int32_t)st.rand();
    char **slot[3] = { &self->filename, &self->mode, &self->sourceFile };
    for (int i = 0; i < 3; i++) {
        if (st.range(0, 1)) {
            char *p = (char *)ST_VFS_MALLOC(4);
            st.ret(p != 0);
            *(uint32_t *)p = st.rand();
            *slot[i] = p;
        } else {
            *slot[i] = 0;
        }
    }
    self->buffer = (st.range(0, 1)) ? ST_VFS_MALLOC(8) : 0;   // +0x20 freed, not cleared
    CZprArchiveEntry *e = (CZprArchiveEntry *)st.buf(1, 0x28);
    st.fill(e, 0x28);
    e->refCount = (int32_t)st.range(0, 3);            // 1 reaches the shareFlags zero
    e->shareFlags = (int32_t)st.range(0, 2);
    self->entry = (st.range(0, 3) == 0) ? 0 : e;      // +0x18
    st.ret(self->entry == 0);
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    CArchiveFile *r = st.call<ArchDtorFn_t>(self, flags);
    st.ret(r == self);                                // MOV EAX,ESI at 0x004dc5ee
}

// RE_SELFTEST_SKIP(0x004dc750): LZH_FatalError always ends PUSH 1 / CALL 0x00529390
// (CRT exit, 0x004dc785-87) and terminates the process; there is no setjmp/longjmp
// bridge in src/core/crt_compat.h, so no body can arm it without killing the run.
// Its stderr writes (fputc/vfprintf on 0x0056fd80) are pure-1998-CRT side effects.

// ---------------------------------------------------------------------------
// M136r chunk 3 (session 529): the LZH bitstream readers. BIT MODEL (checked
// THIS session against the inline GetBits of the pack asm: MOV CX,BP + SHL DI,CL
// with DI=bitbuf, then OR (subbitbuf<<shift) at the bottom; GetBits = SHR AX,16-n):
// bits are CONSUMED from the TOP of the 16-bit window and refilled at the
// bottom, one input byte at a time MSB-first. The bodies pin g_LzhBitBuf to the
// FIRST 16 bits of the stream, g_LzhInPtr = stream+2, g_LzhCompSize = len-2,
// subbitbuf = bitcount = 0, so the stream bits are consumed in generation order.
// Every arm encodes a COMPLETE ptLen/cLen code: an incomplete one would make
// MakeDecodeTable 0x004dd3d0 call LZH_FatalError (exit(1), process death - see
// the file-top comment; the Q52 lesson about unbounded walks applies too).
// ---------------------------------------------------------------------------

// --- 0x004dc790 LZH_ReadPtLenTable (fastcall ECX=nn, EDX=nbit, stack iSpecial, RET 0x4) ---
// ASM (pack): GetBits(nbit) -> n (the iSpecial arg slot is reused for n at
// 0x004dc881); n==0 path (0x004dc862 JNZ skips it): c = GetBits(nbit), memset
// ptLen(0x005e34b8) nn bytes (0x004dc913 REP STOSD), ptTable(0x005e6fa0) = c in
// 0x80 STOSD dwords (0x004dc926-3c: DX=(c<<16)|c per dword), RET 0x4, NO
// MakeDecodeTable. Main loop (0x004dc952): while i(BP) < n: c = bitbuf>>13
// (0x004dc959 CMP BX,7; c==7 -> SHR word[E-0xc] 0x1000.. mask loop 0x004dc972,
// CH,0x10 gate 0x004dc96d); FillBuf((c<7)?3:(c-3)) (0x004dc987-91); ptLen[i++]
// = BL (0x004dca17); if i==iSpecial: zeros=GetBits(2)-1 then zeros+1 zero bytes
// (0x004dca23..0x004dcac7); tail memset ptLen[i..nn) (0x004dcad2); CALL
// 0x004dd3d0 MakeDecodeTable(nn, ptLen, 8, ptTable) (0x004dcb0a).
// Arm streams are generated by scratch/tmp.py (MSB-first serial): complete
// codes {1:2}, {2:4}, {3:8}, {4:16}, the 9-entry mix 1,2,3,4,5,6,7,8,8 (the
// c==7 "1110" / c==8 "11110" extensions), iSpecial runs (-1 and 2 zeros), and
// both n==0 specials.
typedef void (__attribute__((fastcall)) *PtReadFn_t)(int32_t, int32_t, int32_t);
struct StPtArm { uint16_t win; uint8_t len; int8_t nn, nbit, spec; uint8_t in[8]; };
static const StPtArm st_pt_arms[] = {
    { 0x01C0, 0, 19, 5, -1, { 0 } },                          // n==0, c=7
    { 0x0900, 0, 14, 4, -1, { 0 } },                          // n==0, c=9, nbit=4
    { 0x1120, 0, 19, 5, -1, { 0 } },                          // {len1:2}
    { 0x2249, 1, 19, 5, -1, { 0x00 } },                       // {len2:4}
    { 0x436D, 2, 19, 5, -1, { 0xB6, 0xD8 } },                 // {len3:8}
    { 0x8492, 5, 19, 5, -1, { 0x49, 0x24, 0x92, 0x49, 0x20 } },// {len4:16}
    { 0x436D, 2, 19, 5,  4, { 0x8D, 0xB6 } },                 // 8x3, spec i==4, run 00 -> no zeros
    { 0x536D, 2, 19, 5,  7, { 0xB6, 0xE6 } },                 // 8x3, spec i==7, (2,2)->1 run
    { 0x494E, 3, 19, 5, -1, { 0x5D, 0xDE, 0xF0 } },           // mix incl. c==7/8 ext
    { 0x0924, 5, 19, 4, -1, { 0x92, 0x49, 0x24, 0x92, 0x40 } },// {len4:16}, nbit=4
    { 0x4492, 0, 19, 4, -1, { 0 } },                          // {len2:4}, nbit=4
    { 0x86DB, 2, 14, 4, -1, { 0x6D, 0xB0 } },                 // nn=14 {len3:8}
};
static void st_pt_run(re_st_ctx &st, const StPtArm &a)
{
    uint8_t *in = (uint8_t *)st.buf(0, 16);
    st.fill(in, 16);                                   // slack tail: never consumed
    // M145-32: the window global holds stream[0..1], so the tail bytes to be
    // pulled must sit at in[2..] (the old code wrote them at in[0..] where
    // inPtr = in+2 never reads them - refill saw the zero fill instead; this
    // offset bug + the stale subbitbuf upper half explain session 529's
    // "the generator model does not match" probe).
    for (int i = 0; i < (int)a.len; i++) in[2 + i] = a.in[i];
    g_LzhInPtr = in + 2;                               // window holds stream[0..1]
    g_LzhCompSize = (int32_t)a.len;
    g_LzhBitBuf = a.win;
    g_LzhSubBitBuf = 0;
    g_LzhBitCount = 0;
    // M145-32, the Q77 mystery RESOLVED: the engine handles subbitbuf as a
    // DWORD (0x004dcc5a MOV EAX,[0x005e5d28]; the refill stores keep its UPPER
    // half via CONCAT22; the merge shifts it (dword << n) with n up to 31 -
    // (byte)count & 0x1f). The g_LzhSubBitBuf C name is a 16-bit VIEW, so a
    // stale bits-16..31 value left by an earlier test body (0x005e5d18 is the
    // g_VFSWriteListeners array the Notify tests poke - it overlaps the upper
    // half) enters the window as "stream" bits on BOTH engines: the ptLen then
    // decodes to an incomplete set and MakeDecodeTable 0x004dd3d0 calls
    // LZH_FatalError (exit -> paired fault at 0x0052b24e). Session 529 read
    // that as "the generator model does not match"; with the FULL dwords
    // pinned here the serial MSB-first model is exact (scratch/tmp.py
    // re-simulated all 12 arms THIS session: every stream decodes to the
    // intended ptLen and every MakeDecodeTable sum is 0 except the old arm 6,
    // which really was 7 len-3 codes - regenerated to 8x3 + run-00 above).
    *(uint32_t *)(uintptr_t)0x005e6d3c = (uint32_t)a.win;  // bitbuf: full dword
    *(uint32_t *)(uintptr_t)0x005e5d28 = 0;                // subbitbuf: full dword
    for (int k = 0; k < 0x1c; k++)                     // stale ptLen (memset arms show)
        g_LzhPtLen[k] = (uint8_t)st.rand();
    for (int k = 0; k < 256; k++)
        g_LzhPtTable[k] = (uint16_t)st.rand();
    st.call<PtReadFn_t>(a.nn, a.nbit, a.spec);         // .data/.bss compare: ptLen,
}                                                      // ptTable, window state, InPtr

// PER-ARM PROBE RESULT (session 529, kept as evidence of how the set was
// trimmed - the 12 rows were removed from the build after that finding): with
// only the 16-bit views pinned, arms 0,1,2,9,10 ran clean and the rest paired-
// faulted at 0x0052b24e. That was the stale-subbitbuf-upper-half effect above,
// not the stream model. M145-32 re-runs ALL 12 arms with the dword pins (and
// the regenerated complete arm 6).
RE_SELFTEST(0x004dc790, "LZH_ReadPtLenTable", 48)
{
    st.ignore(0x0056f920, 0x400);   // stdio bookkeeping (the whole vfs suite does)
    const StPtArm &a = st_pt_arms[st.index % (int)(sizeof(st_pt_arms) / sizeof(st_pt_arms[0]))];
    st_pt_run(st, a);
}

// --- 0x004dcfc0 LZH_ReadCLenTable (fastcall, no args, RET 0x0) ---
// ASM (pack): n = GetBits(9) (0x004dd064 CMP BX,DI / 0x004dd06e JNZ): n==0 path
// c=GetBits(9), cLen(0x005e72c8) memset 0x1fe (0x004dd0dd-ef: 0x7F STOSD + STOSW),
// cTable(0x005e3510) = c over 0x800 dwords (0x004dd0fd-1b), RET. Loop i<n
// (0x004dd134): c = ptTable(0x005e6fa0)[bitbuf>>8] (0x004dd145); c>=19 -> mask
// 0x80 walk right[0x005e5518]/left[0x005e24b8] (0x004dd153..0x004dd187);
// FillBuf(ptLen[c]) (0x004dd18c-94); c<=2 (0x004dd204 JG skips): c==0 -> 1 zero,
// c==1 -> GetBits(4)+3 zeros (0x004dd2a8 LEA ECX,[EDI+3]), c==2 -> GetBits(9)+20
// (0x004dd331 LEA +0x14); c>2 -> cLen[i++] = c-2 (0x004dd364 SUB BL,2). Tail
// memset i..0x1fe (0x004dd389), then MakeDecodeTable(0x1fe, cLen, 12, cTable)
// at 0x004dd3c1. The pt tree is PINNED by the body (ptTable = 3, ptLen[c] = 2;
// walk arm: ptTable = 25 with left[25]=right[25]=3) - no MakeDecodeTable runs
// for it here, and every cLen output is the complete code {len1:2} (literal
// symbols 0/1, all other lengths 0) so the tail MakeDecodeTable cannot fatal.
typedef void (__attribute__((fastcall)) *CLenReadFn_t)(void);
// M145-32: pin lists let an arm vary ptTable by PATTERN (de-blinding the
// bitbuf>>8 indexing) and ptLen by SYMBOL (de-blinding g_LzhPtLen[c] and the
// variable-bit consumption); ptPat/ptVal pin those table entries and plIx/
// plVal override g_LzhPtLen. The patterns/streams were computed and verified
// with the scratch/tmp.py serial-bit simulator (complete cLen -> the tail
// MakeDecodeTable(0x1fe, cLen, 12, cTable) cannot fatal).
struct StCLenArm { uint16_t win; uint8_t len; uint8_t walk; uint8_t in[8];
    uint8_t npt; uint8_t ptPat[5], ptVal[5]; uint8_t npL; uint8_t plIx[5], plVal[5]; };
// The c==0 single-zero leg stays OUT: session 529's probe showed the 1998 path
// (c==0, 0x004dd215..21f/33e) reads uninitialised stack (the a5/5a UNINIT
// probe wrote 0x01fe at g_LzhLeft+0x1c (0x005e24d4) under one pattern and a 0
// under the other, and under a5 the rebuilt code did not write it at all) -
// that one is a genuine rebuild-vs-1998 question for the owner, Q77-adjacent.
static const StCLenArm st_clen_arms[] = {
    { 0x0048, 1,  3, { 0xC0 } },                       // n==0, c=0x123
    { 0x0178, 0,  3, { 0 } },                          // n=2: 3,3 -> cLen{1,1}
    { 0x0178, 0, 25, { 0 } },                          // c==25 walk -> 3
    // n=3 c=3,4,4: lookup patterns are 0xE0, 0x00, 0x00 (bits 9..16, 11..18,
    // 13..20) - M145-32 pins them instead of the old uniform walk=3, which
    // actually gave cLen {1,1,1} (incomplete -> the 8 paired faults in
    // session 529's gate line). Pins keep the cLen set 1,2,2 = COMPLETE.
    { 0x01E0, 0,  3, { 0 }, 2, { 0xE0, 0x00, 0 }, { 3, 4, 0 } },
    // Run-leg arm (M145-32, scratch/tmp.py validated): n=7 gate, iters
    // 3,4,1(run4=0001 -> 4 zeros),4 with ptLen {1:3,3:5,4:2}: nonzero cLen
    // {0:1, 1:2, 6:2} COMPLETE; patterns 0x5A/0x50/0x42/0x52 pinned per
    // iteration (de-blinds ptTable>>8 and ptLen[c]), the c==1 GetBits(4)+3
    // zero-RUN loop (0x004dd2a8..) runs; i jumps past n exactly once the
    // run is done (do-while gate counts ENTRIES, 0x004dd134 JG path).
    { 0x03AD, 2,  3, { 0x42, 0xA4 },
      4, { 0x5A, 0x50, 0x42, 0x52 }, { 3, 4, 1, 4 },
      3, { 1, 3, 4 }, { 3, 5, 2 } },
};
RE_SELFTEST(0x004dcfc0, "LZH_ReadCLenTable", 48)
{
    st.ignore(0x0056f920, 0x400);   // stdio bookkeeping (the whole vfs suite does)
    const StCLenArm &a = st_clen_arms[st.index % (sizeof(st_clen_arms) / sizeof(st_clen_arms[0]))];
    uint8_t *in = (uint8_t *)st.buf(0, 16);
    st.fill(in, 16);
    for (int i = 0; i < (int)a.len; i++) in[2 + i] = a.in[i];  // (M145-32: tail
    g_LzhInPtr = in + 2;                                       // lives past win)
    g_LzhCompSize = (int32_t)a.len;
    g_LzhBitBuf = a.win;
    g_LzhSubBitBuf = 0;
    g_LzhBitCount = 0;
    *(uint32_t *)(uintptr_t)0x005e6d3c = (uint32_t)a.win;  // full dwords (Q77)
    *(uint32_t *)(uintptr_t)0x005e5d28 = 0;
    for (int k = 0; k < 256; k++) g_LzhPtTable[k] = a.walk;
    for (int k = 0; k < 0x1c; k++) g_LzhPtLen[k] = 2;  // default: every code consumes 2 bits
    g_LzhLeft[25] = g_LzhRight[25] = 3;                // walk lands on a valid code
    for (int k = 0; k < (int)a.npt; k++) g_LzhPtTable[a.ptPat[k]] = a.ptVal[k];
    for (int k = 0; k < (int)a.npL; k++) g_LzhPtLen[a.plIx[k]] = a.plVal[k];
    for (int k = 0; k < 0x1fe; k++) g_LzhCLen[k] = (uint8_t)st.rand(); // memset arms
    st.call<CLenReadFn_t>();
}

// --- 0x004dcb20 LZH_DecodeBlock (fastcall ECX=count, EDX=buffer, RET 0x0) ---
// ASM (pack): entry (0x004dcb27) DEC word g_LzhDecodeCount(0x005eaec4), JS ->
// main loop; copy loop 0x004dcb43: buffer[r]=buffer[g_LzhDecodeIndex(0x005e71a0)],
// index=(index+1)&0x1fff (0x004dcb61), CMP BP,CX JZ 0x004dcfaf exit (16-bit CX -
// the vfs.cpp comment on the (uint16_t)count). Main (0x004dcb95): blockSize==0
// -> GetBits(16) + ReadPtLenTable(19,5,3)/ReadCLenTable/ReadPtLenTable(14,4,-1)
// (0x004dcba4-55); DEC blockSize (0x004dcc6c); j = cTable[bitbuf>>4]
// (0x004dcc7e); j>=0x1fe walk mask 8 (0x004dcc9c..cb, right 0x005e5518 /
// left 0x005e24b8); FillBuf(cLen[j]) (0x004dccd5 SHL word[bitbuf],CL); j<=0xff
// -> buffer[r]=BL (0x004dcd76); else decodeCount=j-253 (0x004dcd96 ADD 0xffffff03),
// pt=ptTable[bitbuf>>8] (0x004dcdae), pt>=14 walk mask 0x80 (0x004dcdcb),
// FillBuf(ptLen[pt]), pt==0 -> p=0 else p=(1<<(pt-1))+GetBits(pt-1)
// (0x004dcf29 SHL/mov), index=(r-p-1)&0x1fff (0x004dcf36), copy loop capped by
// CX (0x004dcf83).
// FIXTURE: arms 0-5 pin blockSize above the symbol count and set cTable to a
// single jval (never >=0x1fe except the walk arms, where the tree nodes are
// pinned to a valid leaf); buffer = g_LzhDictBuf (0x005e74d0, the real
// 0x2000-byte window: the (r-p-1)&0x1fff wrap stays inside it and every store
// lands in the compared .bss). n=0 would spin (r is never 0 again before the
// 64k wrap), so CX >= 1 on every arm.
// M145-32 (review row: uniform tables blinded the >>4 / >>8 indexing, and the
// blockSize==0 header refill never ran):
// - arm 6: NON-UNIFORM tables - cTable splits by pattern (0x41 / 0x42 / the
//   0x1FF walk node), ptTable splits by pattern (2 direct / 20 walk->5),
//   ptLen varies by symbol: successive symbols depend on the stream bits at
//   bitbuf>>4 and bitbuf>>8, so a table-indexing or per-symbol cLen/ptLen
//   bug in the rebuild now changes the output.
// - arm 7: the FULL header chain (0x004dcba4-0x004dcc65): blockSize pinned 0
//   -> GetBits(16)=4 + ReadPtLenTable(19,5,3) + ReadCLenTable +
//   ReadPtLenTable(14,4,-1) + 3 literal symbols. The 88-bit stream is the
//   scratch/tmp.py hdr-chain design: all three MakeDecodeTable calls decode
//   to COMPLETE codes (pt 8x3, cLen 1+1, pt 4x2), so nothing FATALS and the
//   nested table readers run DIFFERENTIALLY (1998 callees on the original
//   side, rebuilt ones on the new side). The window globals are re-pinned
//   inside the arm (chain starts at bit 0).
typedef void (__attribute__((fastcall)) *DecodeFn_t)(int32_t, uint8_t *);
RE_SELFTEST(0x004dcb20, "LZH_DecodeBlock", 80)
{
    int arm = (int)(st.index % 8);
    uint8_t *in = (uint8_t *)st.buf(0, 0x80);
    st.fill(in, 0x80);
    g_LzhInPtr = in;
    g_LzhCompSize = 0x80;                              // input never exhausts
    g_LzhBitBuf = (uint16_t)st.rand();
    g_LzhSubBitBuf = (uint16_t)st.rand();
    g_LzhBitCount = (int16_t)st.range(0, 8);
    *(uint32_t *)(uintptr_t)0x005e6d3c = g_LzhBitBuf;  // full dwords (Q77 fix:
    *(uint32_t *)(uintptr_t)0x005e5d28 = g_LzhSubBitBuf;  // keep upper halves 0)
    uint8_t *dict = g_LzhDictBuf;
    for (int k = 0; k < 0x2000; k++) dict[k] = (uint8_t)st.rand();
    for (int k = 0; k < 0x1fe; k++) g_LzhCLen[k] = (uint8_t)st.range(0, 16);
    for (int k = 0; k < 0x1c; k++) g_LzhPtLen[k] = (uint8_t)st.range(0, 8);
    uint16_t jval; int32_t n, dec; uint16_t bs;
    switch (arm) {
    case 0:  jval = 0x41; bs = 10; n = 3; dec = -1;    g_LzhCLen[0x41] = 4; break;
    case 1:  jval = 0x105; bs = 20; n = 4; dec = -1;   g_LzhCLen[0x105] = 12;
             for (int k = 0; k < 256; k++) g_LzhPtTable[k] = 2;  g_LzhPtLen[2] = 3; break;
    case 2:  jval = 0x41; bs = 7;  n = 6; dec = 2;     g_LzhCLen[0x41] = 4;
             g_LzhDecodeIndex = (uint16_t)st.range(0, 0x1fff); break;
    case 3:  jval = (uint16_t)st.range(0, 0xff); bs = 6; n = (int32_t)st.range(1, 5);
             dec = -1; g_LzhCLen[jval & 0xff] = (uint8_t)st.range(0, 16); break;
    case 4:  jval = 0x1ff; bs = 10; n = 3; dec = -1;   // both walks, one step
             g_LzhLeft[0x1ff] = g_LzhRight[0x1ff] = 0x106; g_LzhCLen[0x106] = 6;
             for (int k = 0; k < 256; k++) g_LzhPtTable[k] = 20;
             g_LzhLeft[20] = g_LzhRight[20] = 2; g_LzhPtLen[2] = 3; break;
    case 5:  jval = 0x42; bs = 8;  n = 4; dec = 3;     g_LzhCLen[0x42] = 5;
             g_LzhDecodeIndex = (uint16_t)st.range(0, 0x1fff); break;
    case 6:  jval = 0; bs = 20; n = 5; dec = -1;
             g_LzhCLen[0x41] = 4; g_LzhCLen[0x42] = 9;
             g_LzhCLen[0x105] = 12; g_LzhCLen[0x106] = 6;
             for (int k = 0; k < 4096; k++)
                 g_LzhCTable[k] = (k >= 0xC00) ? 0x1FF : ((k & 0x100) ? 0x42 : 0x41);
             g_LzhLeft[0x1FF] = g_LzhRight[0x1FF] = 0x106;
             for (int k = 0; k < 256; k++) g_LzhPtTable[k] = (k & 0x80) ? 20 : 2;
             g_LzhPtLen[2] = 3; g_LzhPtLen[5] = 4;
             g_LzhLeft[20] = g_LzhRight[20] = 5;
             break;
    default: {  // arm 7: full block-header chain (validated in scratch/tmp.py)
             static const uint8_t kHdrChain[9] =
                 { 0x43, 0x6C, 0x6D, 0xB6, 0x02, 0x6D, 0x12, 0x49, 0x00 };
             jval = 0; bs = 0; n = 3; dec = -1;
             for (int k = 0; k < 9; k++) in[k] = kHdrChain[k];
             g_LzhCompSize = 9;
             g_LzhBitBuf = 0x0004; g_LzhSubBitBuf = 0; g_LzhBitCount = 0;
             *(uint32_t *)(uintptr_t)0x005e6d3c = 0x0004;
             *(uint32_t *)(uintptr_t)0x005e5d28 = 0;
             break; }
    }
    if (arm < 6)
        for (int k = 0; k < 4096; k++) g_LzhCTable[k] = jval;
    g_LzhBlockSize = bs;
    g_LzhDecodeCount = (int16_t)dec;                   // entry DEC/JS at 0x004dcb27
    if (arm != 2 && arm != 5)
        g_LzhDecodeIndex = (uint16_t)st.range(0, 0x1fff);
    st.call<DecodeFn_t>(n, dict);
}

// --- 0x004dd660 CArchiveFile_FillBufferOrDecompress (thiscall, stack doDecompress, RET 0x4) ---
// ASM (pack): CL = byte [entry+0x10] method (signed CMP BL/1). Method 0:
// bufferPos=0 (0x004dd675); position [EBP+0x1c] >= [entry+0x1c] -> JGE
// 0x004dd8cc RET; else fseek(stream=[hdr+0], hdr+8 + entry+0x14 + position, 0)
// via 0x00529800 (0x004dd681-92) + fread(f->buffer, 1, f->bufferSize, stream)
// via 0x00529680 (0x004dd6a4-b1). Method 1: doDecompress==0 -> 0x004dd8c6
// bufferPos=position; else crt_malloc(compressedSize) twice (0x004dd6ea /
// 0x004dd714 -> g_LzhCompBuf 0x005e74c8 / g_LzhOutBufAlloc 0x005e249c;
// g_LzhOutBufPtr 0x005e2cb0 + g_LzhInPtr 0x005e6d38 only if BOTH succeed),
// then the same fseek/fread pair onto g_LzhCompBuf (0x004dd736-69), the LZH
// global init (0x004dd76a-1b), inline FillBuf(16), blockSize=0 + bufferPos=0
// (0x004dd81b-2c) and the DecodeBlock/g_LzhDictBuf chunk loop (0x004dd839-94)
// + the two frees. Any other method: RET at 0x004dd8cc.
// FIXTURE (session-528 sizing lesson: compressedSize feeds TWO SmartHeap
// mallocs - cap it). M145-32: the review row (every case fed stream = 0, so
// the 1998 fseek at 0x004dd692 / 0x004dd748 faults and the CRT_fread calls
// 0x004dd6ac / 0x004dd765 never run) is TRUE. Real-FILE* arms were BUILT:
// per-case fopen (1998 thunk 0x00529f40) on "C:/Windows/System32/
// kernel32.dll", fclose 0x005298e0 after the call, hdr->stream derived and
// zeroed (CRT-pool address). MEASURED OUTCOME: the gate is UNCHANGED at
// 24/60 paired faults, the last one inside kernel32 (0x76ec2700) exactly as
// in session 529 - the exe-CRT stdio state (_fseek/_fread lock tables and
// the _iob buffer machinery) is not initialized when the self-test suite
// runs at DINPUT.dll attach (the Q117 root fact: the same start-up gap that
// hangs the %f conversions). So the method-0 read leg and the compType-1
// malloc/fseek/fread/init leg CANNOT be armed headless today; the arms stay
// for the day the owner re-times the suite (Q117(a)) and the stream-0 arms
// keep the paired-fault coverage. compType-1 + doDecompress=1 additionally
// pins uncompressedSize = 0 so even a working stream never feeds random PE
// bytes into the DecodeBlock/table path (that stream is the LZH tests' job).
// bufferPos (compType 1 + doDecompress==0/1 -> = position, method 0 -> 0) is
// st.ret'd; the heap-valued globals are st.ignore'd.
typedef void (__attribute__((thiscall)) *FillFn_t)(CArchiveFile *, int32_t);
// The 1998 CRT fopen (same thunk as s_vfs_fopen at the bottom of this file;
// defined separately so this test does not depend on that later block).
static void *(*const s_fill_fopen)(const char *, const char *) =
    (void *(*)(const char *, const char *))(uintptr_t)0x00529f40u;
static int (*const s_fill_fclose)(void *) =
    (int (*)(void *))(uintptr_t)0x005298e0u;   // the crt_fclose bridge target
RE_SELFTEST(0x004dd660, "CArchiveFile_FillBufferOrDecompress", 60)
{
    st.ignore(0x0056f920, 0x400);
    st.ignore(0x005e74c8, 4);  st.ignore(0x005e249c, 4);
    st.ignore(0x005e2cb0, 4);  st.ignore(0x005e6d38, 4);
    CArchiveFile *f = (CArchiveFile *)st.buf(0, sizeof(CArchiveFile));
    st.fill(f, sizeof(*f));
    CZprArchiveEntry *e = (CZprArchiveEntry *)st.buf(1, sizeof(CZprArchiveEntry));
    st.fill(e, sizeof(*e));
    CZprArchiveHeader *hdr = (CZprArchiveHeader *)st.buf(2, sizeof(CZprArchiveHeader));
    st.fill(hdr, sizeof(*hdr));
    // M145-32: fopen PER CASE and fclose after the call (1998 thunk
    // 0x005298e0): the exe-CRT _iob pool has only ~20 slots and nothing
    // else recycles them, so a cached FILE* exhausts the pool mid-suite and
    // the stream arms silently die (the first M145-32 gate run still showed
    // exactly the old 24/60 stream-0 faults with the cached design).
    void *stream = 0;
    if (st.range(0, 1) == 0 && st.range(0, 3) != 3)  // ~3/8 of cases: real FILE*
        stream = s_fill_fopen("C:/Windows/System32/kernel32.dll", "rb");
    hdr->stream = stream;
    st.ret(hdr->stream != 0);
    e->archive = hdr;
    f->entry = e;
    f->buffer = st.buf(3, 0x40);
    f->bufferSize = 0x40;
    e->dataOffset = (int32_t)st.range(0, 0x100);
    hdr->data_start_ofs = (int32_t)st.range(0, 0x100);
    e->compressedSize = (int32_t)st.range(0, 64);      // capped: two mallocs
    e->uncompressedSize = (int32_t)st.range(0, 0x400);
    int pick = (int)(st.index % 5);
    int32_t dec;
    switch (pick) {
    case 0: e->compressionType = 2; dec = (int32_t)st.range(0, 1); break;
    case 1: e->compressionType = 1; dec = 0; f->position = (int32_t)st.rand(); break;
    case 2: e->compressionType = 0; dec = (int32_t)st.range(0, 1);
            f->position = e->uncompressedSize + (int32_t)st.range(0, 8); break;
    case 3: e->compressionType = 0; dec = (int32_t)st.range(0, 1);
            f->position = (int32_t)st.range(0, (uint32_t)(e->uncompressedSize > 0 ? e->uncompressedSize - 1 : 0));
            break;                                     // < size: fseek+fread run
    default: e->compressionType = 1; dec = 1;
            e->compressedSize = (int32_t)st.range(1, 64);
            e->uncompressedSize = 0;                   // skip the decode loop
            f->position = (int32_t)st.range(0, 0x40); break;
    }
    st.call<FillFn_t>(f, dec);
    st.ret(f->bufferPos);                              // kept on non-fault arms
    st.ret(hdr->stream != 0);
    if (hdr->stream) s_fill_fclose(hdr->stream);       // recycle the _iob slot
    hdr->stream = 0;   // FILE* is a CRT-pool address (per-side heap order):
                       // derive above, zero the compared cell (st.buf cells
                       // cannot be st.ignore'd)
}

// --- 0x004dc600 CArchiveFile_Seek (thiscall(self, offset, origin), RET 8) ---
// ASM read THIS session (asm.py 0x004dc600): origin 0 -> position = offset (004dc62e),
// 1 -> position += offset (004dc623), 2 -> position = entry->uncompressedSize + offset
// (004dc612, entry = [self+0x18]); any other origin falls through (004dc610 JNZ -> 635).
// Then CALL 0x004dd660 FillBufferOrDecompress(self, 0); position >= 0 and the vtable
// isEOF slot +0x30 returning 0 -> RET 0 (004dc650), else OR EAX,-1 RET (0x004dc654).
// FIXTURE: the 0x004dd660 recipe (session-528 sizing lesson applies to its compType-1
// malloc pair). compType 1 with doDecompress=0 and unknown methods RETURN cleanly;
// compType 0 with position >= uncompressedSize takes the 0x004dd8cc JGE RET; only the
// minority compType-0 read arm (stream = 0) faults at the 1998 fseek - paired, like the
// 0x004dd660/0x004dc660 rows. isEOF is a mock-vtable slot: two thiscall stubs returning
// 0/1 (selftest installs no hooks, so BOTH sides call the same stub bytes - the
// selftest-stub-can-be-vtable-target recipe).
typedef int32_t (__attribute__((thiscall)) *ArchSeek_t)(CArchiveFile *, int32_t, int32_t);
static int32_t __attribute__((thiscall)) s_vfs_isEOF_0(CVirtualFile *) { return 0; }
static int32_t __attribute__((thiscall)) s_vfs_isEOF_1(CVirtualFile *) { return 1; }
RE_SELFTEST(0x004dc600, "CArchiveFile_Seek", 60)
{
    st.ignore(0x0056f920, 0x400);
    CArchiveFile *f = (CArchiveFile *)st.buf(0, sizeof(CArchiveFile));
    st.fill(f, sizeof(*f));
    CZprArchiveEntry *e = (CZprArchiveEntry *)st.buf(1, sizeof(CZprArchiveEntry));
    st.fill(e, sizeof(*e));
    CZprArchiveHeader *hdr = (CZprArchiveHeader *)st.buf(2, sizeof(CZprArchiveHeader));
    st.fill(hdr, sizeof(*hdr));
    hdr->stream = 0;                       // read arms fault at the 1998 fseek (paired)
    e->archive = hdr;
    f->entry = e;
    uint8_t *vt = (uint8_t *)st.buf(3, 0x40);         // mock CVirtualFile vtable
    f->vtable = (CVirtualFileVtbl *)vt;
    f->buffer = st.buf(4, 0x40);
    f->bufferSize = 0x40;
    e->dataOffset = (int32_t)st.range(0, 0x100);
    hdr->data_start_ofs = (int32_t)st.range(0, 0x100);
    e->compressedSize = (int32_t)st.range(0, 64);
    switch ((int)(st.index % 5)) {
    case 0: e->compressionType = 1;
            e->uncompressedSize = (int32_t)st.range(0, 0x400);
            break;                                    // doDecompress=0 -> RET
    case 1: e->compressionType = 2; break;            // unknown method -> RET
    case 2: e->compressionType = 0;
            e->uncompressedSize = (int32_t)st.range(0, 0x40);
            f->position = e->uncompressedSize;        // 004dd67c JGE -> RET, no fseek
            break;
    case 3: e->compressionType = 0;
            e->uncompressedSize = (int32_t)st.range(1, 0x100);
            f->position = 0;                          // fseek(stream=0) faults paired
            break;
    default: e->compressionType = (uint8_t)st.range(3, 6); break;
    }
    int32_t org = (int32_t)(st.index % 3);            // SET / CUR / END
    if (st.range(0, 5) == 0) org = (int32_t)st.range(3, 9);   // no position update
    int32_t off = (st.range(0, 3) == 0) ? -(int32_t)st.range(1, 0x4000)
                                        : (int32_t)st.range(0, 0x400);
    *(void **)(vt + 0x30) = (st.range(0, 2) == 0) ? (void *)&s_vfs_isEOF_1
                                                   : (void *)&s_vfs_isEOF_0;
    int32_t r = st.call<ArchSeek_t>(f, off, org);
    st.ret(r);
    st.ret(f->position);
}

// --- 0x004dc660 CArchiveFile_Read (thiscall, RET 0xc) - armed by M144-43 ---
// ASM read IN FULL THIS session (asm.py 0x004dc660): req = elemCount*elemSize
// (004dc677 IMUL), clamped to entry->uncompressedSize [+0x1c] - position
// [+0x1c] (004dc67e-88, signed); itemsRead = clamped/elemSize via CDQ/IDIV
// with the TEST ECX / JZ -> 0 guard for elemSize == 0 (004dc689-99). Refill
// loop LAB_004dc6ad copies UNCONDITIONALLY (004dc6bc SHR ECX,0x2 / REP MOVSD
// / MOVSB remainder) - the M144-43 row's claim; the old `if (bufAvail > 0)`
// was removed (ECX==0 memcpy is the same no-op, and bufferPos > bufferSize
// is unreachable: FillBuffer sets bufferPos 0 [method 0] / = position
// [method 1], the tail adds req <= bufAvail). The loop advances dst and
// position by bufAvail but NOT bufferPos (004dc6ce-d9), then CALL
// 0x004dd660(self, 0). Tail 0x004dc6ef: req > 0 -> copy + position/bufferPos
// += req; return itemsRead.
// FIXTURE: the 0x004dd660 recipe. compressionType pinned 0 in EVERY case:
// a loop entered with method 1 makes bufferPos = position (bufAvail = 0
// after, req still > 0 -> the 1998 loop NEVER progresses -> hang) and with
// any other method FillBuffer just RETs - both unarmable. Method 0 with
// hdr->stream = 0 faults at the 1998 fseek inside FillBuffer on BOTH sides
// (M145-32: exe-CRT stdio not initialised at attach), with the bufAvail
// bytes already copied into the compared dst buffer.
typedef int32_t (__attribute__((thiscall)) *ArchRead_t)(CArchiveFile *, void *,
                                                        int32_t, int32_t);
RE_SELFTEST(0x004dc660, "CArchiveFile_Read", 60)
{
    st.ignore(0x0056f920, 0x400);
    CArchiveFile *f = (CArchiveFile *)st.buf(0, sizeof(CArchiveFile));
    st.fill(f, sizeof(*f));
    CZprArchiveEntry *e = (CZprArchiveEntry *)st.buf(1, sizeof(CZprArchiveEntry));
    st.fill(e, sizeof(*e));
    CZprArchiveHeader *hdr = (CZprArchiveHeader *)st.buf(2, sizeof(CZprArchiveHeader));
    st.fill(hdr, sizeof(*hdr));
    hdr->stream = 0;
    e->archive = hdr;
    e->compressionType = 0;                 // method 0 (loop arms fault, never hang)
    f->entry = e;
    f->buffer = st.buf(3, 0x80);
    f->bufferSize = 0x40;
    f->bufferPos = (int32_t)st.range(0, 0x3c);
    int32_t bufAvail = 0x40 - f->bufferPos;             // >= 4 in every case
    uint8_t *dst = (uint8_t *)st.buf(4, 0x200);
    int32_t elem, cnt;
    switch ((int)(st.index % 4)) {
    case 0:                                             // tail copy only: req <= bufAvail
        e->uncompressedSize = (int32_t)st.range(0x400, 0x800);
        f->position = (int32_t)st.range(0, 0x3fc);
        elem = (int32_t)st.range(1, 4);
        cnt = (int32_t)st.range(0, (uint32_t)(bufAvail / elem));
        break;
    case 1:                                             // clamp bites; avail may be negative
        e->uncompressedSize = (int32_t)st.range(0, 0x40);
        f->position = (int32_t)st.range(0, 0x48);
        elem = (int32_t)st.range(1, 4);
        cnt = (int32_t)st.range(0, 0x40);               // req may exceed bufAvail -> loop arm
        break;
    case 2:                                             // elemSize 0 -> itemsRead 0, no divide
        e->uncompressedSize = (int32_t)st.range(0, 0x100);
        f->position = (int32_t)st.range(0, 0x40);
        elem = 0;
        cnt = (int32_t)st.range(0, 0x10);
        break;
    default:                                            // refill loop -> paired fseek fault
        e->uncompressedSize = 0x400;
        f->position = (int32_t)st.range(0, 0x20);
        elem = (int32_t)st.range(1, 4);
        cnt = (int32_t)st.range((uint32_t)(bufAvail + 1), 0x80);
        break;
    }
    st.ret(st.call<ArchRead_t>(f, dst, elem, cnt));
}

// --- 0x004dd8e0 CFileManager_Destruct (thiscall ECX=mgr, RET 0x0) ---
// ASM (pack): [EBX]=0x0053d4d8 (0x004dd8f1); stack iterator at E-0x20; CALL
// 0x004de9f0 Construct(&it, &openFiles) (0x004dd8fb: chain node registered iff
// openFiles.unk_04 != 0, heap via 0x00523420); it.vtable=0x0053d580; CALL
// 0x004dea60 VFS_IterReset(&it, 1); while [it.list+0x08] > 0 (0x004dd914):
// IterReset, file = it.current->data (0x004dd92e/30), file != 0 -> CALL
// [file.vt+0](file, PUSH 1) (0x004dd938); it.isRegistered (0x004dd942) &&
// current (0x004dd946) -> CALL 0x004de950 RemoveNode (unlinks + frees the node,
// count--). it.vtable=0x0053d580; CALL 0x004de520 iterator Destruct.
// archives [EBX+0x1c] != 0: i < [EBX+0x20] (JLE skips): hdr=archives[i]:
// stream [hdr+0] != 0 -> fclose 0x005298e0; Mem_Free(hdr); Mem_Free(archives).
// entries [EBX+0x24] != 0: count = [entries-4] (0x004dd9bd); EBP=entries-4;
// count < 0 -> JS 0x004dd9ec (block STILL freed); per entry free [p-0x24]
// (= filename +0x04, 0x004dd9da) + CALL 0x004dda80 ctor; Mem_Free(entries-4).
// [EBX]=0x0053d5a8 (0x004dda03), Construct/IterReset loop again (count is 0 by
// now), this time CALL 0x004de8a0 RemoveCurrent unconditionally (self-gated),
// iterator Destruct, openFiles.vtable=0x0053d540 + openFiles.unk_04=0
// (0x004dda60/66). All those callees run as 1998 code on both sides.
// HANG RULE: with count>0 the iterator registers (unk_04 pinned 1) and
// RemoveNode ALWAYS runs (current=head!=0) -> list nodes MUST be heap
// (ST_VFS_MALLOC); reg=0 with count>0 would never decrement -> never armed.
// File data: 0, or a heap CVirtualFile with the REAL 0x0053d508 vtable (slot
// +0 = 0x004dbad0, chunk-2 armed: frees +0x04/+0x08/+0x10 strings and self on
// flags&1). fclose never reached (stream pinned 0). entries block: heap with
// header count in {-1, k}. mgr stays an st.buf: the vtable stores, the
// iteratorsHead round-trip and openFiles' final stores are buffer-compared.
typedef void (__attribute__((thiscall)) *MgrDestructFn_t)(CFileManager *);
RE_SELFTEST(0x004dd8e0, "CFileManager_Destruct", 32)
{
    st.ignore(0x0056f920, 0x400);
    CFileManager *m = (CFileManager *)st.buf(0, 0x2c);
    st.fill(m, 0x2c);
    m->openFiles.vtable = g_OpenFilesListVftable_53d4f0;
    m->openFiles.unk_04 = 1;
    m->openFiles.iteratorsHead = 0;
    int listArm = (int)(st.index % 4);
    if (listArm == 0) {
        m->openFiles.count = 0;
        m->openFiles.head = m->openFiles.tail = 0;
    } else {
        CObserverListNode *n1 = (CObserverListNode *)ST_VFS_MALLOC(0x0c);
        st.ret(n1 != 0);
        n1->prev = 0; n1->next = 0; n1->data = 0;
        m->openFiles.head = n1;
        m->openFiles.tail = n1;
        m->openFiles.count = 1;
        if (listArm == 3) {
            CObserverListNode *n2 = (CObserverListNode *)ST_VFS_MALLOC(0x0c);
            st.ret(n2 != 0);
            n2->prev = n1; n2->next = 0; n2->data = 0;
            n1->next = n2;
            m->openFiles.tail = n2;
            m->openFiles.count = 2;
        }
        if (listArm == 2) {
            CVirtualFile *fv = (CVirtualFile *)ST_VFS_MALLOC(0x18);
            st.ret(fv != 0);
            fv->vtable = g_CVirtualFileVftable_53d508;
            fv->filename = (st.range(0, 1)) ? (char *)ST_VFS_MALLOC(4) : 0;
            fv->mode = (st.range(0, 2) == 0) ? (char *)ST_VFS_MALLOC(4) : 0;
            fv->subMode = (char *)0xC0C0C0C0u;         // never freed
            fv->sourceLine = (int32_t)st.rand();
            fv->sourceFile = (st.range(0, 1)) ? (char *)ST_VFS_MALLOC(4) : 0;
            n1->data = fv;
        }
    }
    if (st.index % 2) {                                // archives loop + frees
        CZprArchiveHeader **arr = (CZprArchiveHeader **)ST_VFS_MALLOC(8);
        st.ret(arr != 0);
        CZprArchiveHeader *h = (CZprArchiveHeader *)ST_VFS_MALLOC(0x0c);
        st.ret(h != 0);
        h->stream = 0;                                 // fclose gate at 0x004dd98a
        arr[0] = 0; arr[1] = h;
        m->archives = arr;
        m->numArchives = 2;
    } else {
        m->archives = 0; m->numArchives = 0;
    }
    int entArm = (int)(st.index % 3);
    if (entArm) {
        int k = (entArm == 2) ? 2 : 1;
        int32_t *raw = (int32_t *)ST_VFS_MALLOC(4 + (size_t)k * 0x28);
        st.ret(raw != 0);
        raw[0] = (st.index % 6 == 5) ? -1 : k;         // JS skip arm (0x004dd9ca)
        CZprArchiveEntry *ents = (CZprArchiveEntry *)(raw + 1);
        for (int i = 0; i < k; i++) {
            ents[i].filename = (st.range(0, 2) == 0) ? (char *)ST_VFS_MALLOC(4) : 0;
            ents[i].archive = 0;
        }
        m->entries = ents;
    } else {
        m->entries = 0;
    }
    m->numEntries = 0;
    st.call<MgrDestructFn_t>(m);
    // no st.ret: void; the whole mgr buffer (vtable stores 0x0053d4d8 ->
    // 0x0053d5a8, openFiles.vtable -> 0x0053d540, unk_04 -> 0, chain cleared)
    // is compared by the runner.
}

// --- 0x004ddaa0 CFileManager_OpenFileInternal (thiscall + 6 stack args, RET 0x14) ---
// ASM (pack): stage 1: Mem_Alloc(0x2c) (0x004ddaa8); NULL -> ESI=0 (0x004ddb51);
// inline strcmp(arg, 0x00567ca4="error.txt") (0x004ddac3-ae SBB pair): equal ->
// skip the entry scan (0x004ddb2f XOR); else stricmp scan of entries[EBX+0x24]
// (0x004ddafb: entry+0x04, step 0x28) while i < [EBP+0x28]; found ->
// EAX=entries+i*0x28 (0x004ddb24); CALL 0x004dc3c0 CArchiveFile_Construct
// (0x004ddb48, ECX=block + 5 pushes). result != 0 -> CALL [vt+4] isOpen
// (0x004ddb63); false: strpbrk(mode, 0x00567cb0="wa+") (0x004ddb70), ==0 ->
// strstr(name, 0x00567ce4) and 0x00567ce0 result-unused (0x004ddb86-98), then
// deleting dtor (CALL [vt+0], PUSH 1) and ESI=0. 0x004ddbc0 TEST ESI: live
// stage-1 result SKIPS stage 2 (mapped file, Mem_Alloc 0x34 + strdup trio +
// strchr '~' split + OpenWin32Handle(mode,0x10) + CreateMapping). The isOpen
// check at 0x004ddc78 runs for BOTH (live result re-checked too), dtor on
// false -> 0x004ddc95 stage 3 (CDiskFile, Mem_Alloc 0x24, same trio,
// OpenWin32Handle(mode, shareFlags-arg)), isOpen check 0x004ddd3b (dtor -> 0),
// and only if still 0: strstr 0x00567ce4 / 0x00567ce0 both == 0 -> CALL
// 0x00404200 log stub (0x004ddd7e). Returns EAX=ESI.
// FIXTURE: every filename is an unresolvable UNC-ish string (chunk-2 rule:
// CreateFileA fails on both sides, nothing created/read); "error.txt" (the
// strcmp-equal arm) is paired only with r/rb modes (OPEN_EXISTING on a
// missing file, the run dir has none). Entry matches use the same pool, so
// stage 1 can reach the ENTERING Construct: entry shareFlags pinned to the
// arg (not 0x10/0x30), refCount small, compressionType 0 and
// uncompressedSize 0 -> FillBufferOrDecompress takes the position>=size RET
// (archive never touched) -> f->entry set, refCount++ visible in the compared
// entry array, isOpen result decides whether stage 2/3 run (both sides
// identical either way). The dtors free the heap strdups; a live result is
// returned unfree (leak, heap not compared). mode==0 arms the strpbrk fault
// (1998 CRT derefs NULL on both sides) - kept to 1/6 of the cases.
typedef CVirtualFile *(__attribute__((thiscall)) *OpenIntFn_t)(CFileManager *, const char *,
                                                               const char *, int32_t,
                                                               const char *, int32_t);
// M145-33 (review t3_s0723): the old fixture never had a '~' in a mode, so the
// subMode split (0x004ddbe1-ff stage-2 trio, 0x004ddcf3-0x004ddd11 stage-3 trio:
// strchr(mode,0x7e) -> *p='\0' -> subMode=+1) never ran. The split is only
// OBSERVABLE through CDiskFile_OpenWin32Handle 0x004dc0c0, whose parser scans the
// mode for 'w'/'a'/'+' only (asm read this session: 0x004dc0c8 strchr 'w' ->
// 0x40000000/CREATE_ALWAYS, 0x004dc0f1 'a' -> disposition 4, 0x004dc113 '+' else
// 0x80000000/OPEN_EXISTING): a mode whose ONLY mode char sits AFTER the '~'
// ("q~w", "r~w") opens a missing file iff the split is missing. The scratch arm
// (1/4 of the cases) deletes an exe-dir "st_vfs_open_scratch.dat" right before the
// call so both sides see it absent: the 1998 split makes every open fail (r==0 on
// both sides) and a no-split rebuild would hit CREATE_ALWAYS, create the file and
// return non-zero - the st.ret flips.
RE_SELFTEST(0x004ddaa0, "CFileManager_OpenFileInternal", 48)
{
    st.ignore(0x0056f920, 0x400);
    CFileManager *mgr = (CFileManager *)st.buf(0, 0x2c);
    st.fill(mgr, 0x2c);
    char *strs = (char *)st.buf(1, 10 * 32);
    static const char kStr[10][32] = {
        "error.txt",                       // [0] STR_ErrorTxt strcmp gate
        "\\\\st_vfs_nx\\model.lbm",        // [1] entry-match candidate
        "\\\\st_vfs_nx\\a.H0",             // [2] strstr 0x00567ce4 gate
        "\\\\st_vfs_nx\\b.m1",             // [3] strstr 0x00567ce0 gate
        "\\\\st_vfs_nx\\z",                // [4] plain miss
        "r", "rb", "w",                    // [5..7] mode pool
        "q~w", "r~w"                       // [8..9] subMode-split modes (M145-33)
    };
    for (int i = 0; i < 10 * 32; i++) strs[i] = kStr[i / 32][i % 32];
    // scratch name: <exe dir>\st_vfs_open_scratch.dat (absolute, deleted pre-call)
    int scratch = (st.index % 4 == 3);
    char *scr = scratch ? (char *)st.buf(5, 0x110) : 0;
    if (scratch) {
        DWORD plen = GetModuleFileNameA(0, scr, 0x110);
        int cut = -1;
        for (DWORD i = 0; i < plen && i < 0x110; i++)
            if (scr[i] == '\\') cut = (int)i;
        static const char kTail[] = "st_vfs_open_scratch.dat";
        if (plen == 0 || plen >= 0x100 || cut < 0) {
            scratch = 0;                       // fallback: ordinary fixture
        } else {
            scr[cut + 1] = 0;
            int j = cut + 1;
            for (int i = 0; kTail[i]; i++) scr[j++] = kTail[i];
            DeleteFileA(scr);                  // absent for BOTH engine calls
        }
    }
    int32_t ne = (int32_t)st.range(0, 3);
    CZprArchiveEntry *ent = (ne && !scratch) ? (CZprArchiveEntry *)st.buf(2, 0x28 * 3) : 0;
    if (ent) {
        st.fill(ent, 0x28 * 3);
        for (int i = 0; i < ne; i++)
            ent[i].filename = strs + 32 * (int)st.range(0, 4);
    }
    mgr->entries = ent;
    mgr->numEntries = scratch ? 0 : ne;
    int ni = (int)st.range(0, 4);
    const char *name = scratch ? scr : strs + 32 * ni;
    int mi = (int)st.range(0, 2);
    if (ni == 0 && mi == 2) mi = 1;                    // never "w" + error.txt
    const char *mode = scratch ? strs + 32 * (8 + (int)st.range(0, 1))
                               : ((st.range(0, 5) == 0) ? 0 : strs + 32 * (5 + mi));
    int32_t share = (int32_t)st.range(0, 3);
    if (ent && st.index % 2 == 0) {                    // force a matching ENTERING entry
        ent[0].filename = (char *)name;
        ent[0].shareFlags = share;                     // != 0x10/0x30
        ent[0].refCount = (int32_t)st.range(0, 2);
        ent[0].compressionType = 0;
        ent[0].uncompressedSize = 0;                   // FillBuffer RETs, no stream
        ent[0].archive = 0;
        ne = 1; mgr->numEntries = 1;                   // query hits index 0
    }
    const char *srcF = (st.index & 1) ? "st_vfs.cpp" : 0;
    CVirtualFile *r = st.call<OpenIntFn_t>(mgr, name, mode, share, srcF,
                                           (int32_t)(0x1200 + st.index));
    st.ret(r == 0);
}

// ===========================================================================
// M136r chunk 4 (session 530): the notify walk, the observer list and its
// iterator, and the .ZPR mount pass. selftest installs NO hooks, so every
// vtable-dispatched callee (list PushFront/PushBack 0x004de340/0x004de430,
// iterator rewinds 0x004de590/0x004de6b0, the qsort comparator 0x004de250 and
// CDRom_InitAndVerifyGameDisc 0x00522bd0) runs as the SAME 1998 code on both
// sides; the fixture uses the real .rdata vftables for exactly that.
// ===========================================================================

// --- 0x004de290 VFS_NotifyRead / 0x004de2c0 VFS_NotifyWrite ---
// ASM (pack listings, identical shape): PUSH EBX/ESI/EDI; EDI=EDX (count),
// EBX=ECX (stream); 0x004de297 MOV ESI,0x5e94d8 (write: 0x004de2c7 ->
// 0x005e5d18). Per slot 0x004de29c: ECX=[ESI]; TEST JZ skip; EDX=[EBX+4]
// (stream->filename); EAX=[ECX] (vft); PUSH EDI; PUSH EDX; PUSH 1 (write: PUSH
// 0 at 0x004de2d9); CALL [EAX] -> slot +0x00, thiscall RET 0xc. 0x004de2b0 CMP
// ESI,0x5e94e8 (write bound 0x005e5d28) JL loop; RET (no stack popped -
// __fastcall ECX=stream, EDX=count).
// FIXTURE: the slot arrays are .data (reset per side, prefilled identically by
// the body); a listener is one DWORD pointing at a mock vft whose slot 0 is the
// native recording stub below - the stub runs as the SAME code on both sides,
// so the record buffer proves WHICH listeners were called with WHAT.
// Unreachable listeners (sentinel addresses) are never armed: the slot-0 fetch
// would fault and the case is only noise. The findnext/fopen success loop of
// the mount pass below keeps its own arms.
static uint32_t *s_vfs_nrec;
static uint8_t  *s_vfs_nbase;
static void __attribute__((thiscall)) st_vfs_notify_mock(void *self, int32_t flag,
                                                         char *name, int32_t count)
{
    uint32_t idx = (uint32_t)((uint8_t *)self - s_vfs_nbase) / 4;   // 0..3
    uint32_t *r = s_vfs_nrec + idx * 5;
    r[0] = 0x4DE200u;                          // "vtable slot 0 reached"
    r[1] = (uint32_t)(uintptr_t)self;          // listener address (st.buf)
    r[2] = (uint32_t)(uintptr_t)name;          // stream->filename (st.buf)
    r[3] = (uint32_t)flag;                     // 1 = read notify, 0 = write
    r[4] = (uint32_t)count;                    // EDI = the EDX argument
}

typedef void (__attribute__((fastcall)) *NotifyFn_t)(CVirtualFile *, int32_t);
RE_SELFTEST(0x004de290, "VFS_NotifyRead", 32)
{
    CVirtualFile *f = (CVirtualFile *)st.buf(0, 0x18);
    st.fill(f, 0x18);
    char *strs = (char *)st.buf(1, 4 * 16);
    static const char kStr[4][16] = { "rd0.bin", "rd1.lbm", "rd2", "" };
    for (int i = 0; i < 4 * 16; i++) strs[i] = kStr[i / 16][i % 16];
    f->filename = strs + 16 * (int)st.range(0, 3);
    uint32_t *vft = (uint32_t *)st.buf(2, 0x40);
    st.fill(vft, 0x40);
    vft[0] = (uint32_t)(uintptr_t)&st_vfs_notify_mock;    // slot +0x00
    uint8_t *lbase = (uint8_t *)st.buf(3, 16);
    for (int i = 0; i < 4; i++)
        *(uint32_t *)(lbase + 4 * i) = (uint32_t)(uintptr_t)vft;
    s_vfs_nrec = (uint32_t *)st.buf(4, 4 * 5 * 4);
    st.fill(s_vfs_nrec, 4 * 5 * 4);
    s_vfs_nbase = lbase;
    void **slots = g_VFSReadListeners_5e94d8;             // .data, reset per side
    for (int i = 0; i < 4; i++)
        slots[i] = (st.range(0, 1)) ? (void *)(lbase + 4 * i) : 0;
    if (st.range(0, 7) == 0) for (int i = 0; i < 4; i++) slots[i] = 0; // no listeners
    int32_t cnt = (int32_t)st.range(0, 40);
    st.call<NotifyFn_t>(f, cnt);   // no st.ret: record buffer + .data decide
}

RE_SELFTEST(0x004de2c0, "VFS_NotifyWrite", 32)
{
    CVirtualFile *f = (CVirtualFile *)st.buf(0, 0x18);
    st.fill(f, 0x18);
    char *strs = (char *)st.buf(1, 4 * 16);
    static const char kStr[4][16] = { "wr0.bin", "wr1.lbm", "wr2", "" };
    for (int i = 0; i < 4 * 16; i++) strs[i] = kStr[i / 16][i % 16];
    f->filename = strs + 16 * (int)st.range(0, 3);
    uint32_t *vft = (uint32_t *)st.buf(2, 0x40);
    st.fill(vft, 0x40);
    vft[0] = (uint32_t)(uintptr_t)&st_vfs_notify_mock;    // slot +0x00
    uint8_t *lbase = (uint8_t *)st.buf(3, 16);
    for (int i = 0; i < 4; i++)
        *(uint32_t *)(lbase + 4 * i) = (uint32_t)(uintptr_t)vft;
    s_vfs_nrec = (uint32_t *)st.buf(4, 4 * 5 * 4);
    st.fill(s_vfs_nrec, 4 * 5 * 4);
    s_vfs_nbase = lbase;
    void **slots = g_VFSWriteListeners_5e5d18;            // 0x004de2c7 walk
    for (int i = 0; i < 4; i++)
        slots[i] = (st.range(0, 1)) ? (void *)(lbase + 4 * i) : 0;
    if (st.range(0, 7) == 0) for (int i = 0; i < 4; i++) slots[i] = 0;
    int32_t cnt = (int32_t)st.range(0, 40);
    st.call<NotifyFn_t>(f, cnt);   // flag recorded 0 (PUSH 0 at 0x004de2d9)
}

// --- 0x004de340 CObserverList_PushFront (thiscall, RET 0x4) ---
// ASM (pack): new(0xc) 0x004de345; node fields (0x004de35c-0x004de37a):
// +0x00 = *pItem, +0x04 = (head ? head->prev : 0), +0x08 = head;
// node->prev != 0 -> prev->next = node (0x004de37f); head != 0 -> head->prev =
// node (0x004de386); on node: self->head(+0x10) = node and count(+0x08)++
// (0x004de391-98); tail(+0x14) == 0 -> tail = head (0x004de3a2); return
// SETNZ(node) (0x004de3ad); RET 0x4. The new node is a heap block, so its
// ADDRESS lands in the compared buffers (self->head, oldHead->prev,
// prevNode->next, maybe tail): the body st.ret's the relations through the
// pointer, then zeroes those words so both sides compare (same idiom as the
// 0x004dc3c0 test's f->buffer). The malloc-fail arm cannot be forced (real
// heap) -> the head=0-kept / return-0 path is not covered.
typedef int32_t (__attribute__((thiscall)) *PushFn_t)(CObserverList *, void **);
RE_SELFTEST(0x004de340, "CObserverList_PushFront", 48)
{
    st.ignore(0x0056f920, 0x400);   // stdio bookkeeping (the whole vfs suite does)
    CObserverList *L = (CObserverList *)st.buf(0, 0x18);
    st.fill(L, 0x18);
    L->count = (int32_t)st.range(0, 5);
    L->iteratorsHead = 0;
    uint32_t item = st.rand();
    uint32_t *itemSlot = (uint32_t *)st.buf(1, 4);
    *itemSlot = item;
    CObserverListNode *A = st.range(0, 1) ? (CObserverListNode *)st.buf(2, 0x0c) : 0;
    CObserverListNode *B = st.range(0, 1) ? (CObserverListNode *)st.buf(3, 0x0c) : 0;
    if (A) { st.fill(A, 0x0c); A->data = (void *)0xA5A50000u; }
    if (B) { st.fill(B, 0x0c); B->data = (void *)0xB4B40000u; }
    int arm = (int)(st.index % 4);           // tail/head seeds (st.buf addrs)
    if (arm == 0)      { L->head = A; L->tail = A; }
    else if (arm == 1) { L->head = L->tail = 0; }
    else if (arm == 2) { L->head = A; L->tail = B; }
    else               { L->head = A; L->tail = 0; }
    if (A) A->prev = B;                      // head->prev arm (0 when B = 0)
    if (B) B->next = A;                      // node->prev->next arm
    uint32_t preCount = (uint32_t)L->count;
    CObserverListNode *oldHead = L->head, *oldTail = L->tail;
    uint32_t expPrev = oldHead ? (uint32_t)(uintptr_t)oldHead->prev : 0u;
    int32_t r = st.call<PushFn_t>(L, (void **)itemSlot);
    CObserverListNode *h = L->head;          // the fresh heap node (or kept old)
    st.ret(r == (h != 0));
    st.ret(L->count == (int32_t)(preCount + (h != 0 ? 1u : 0u)));
    st.ret(h != oldHead);                    // head always moves on success
    if (h != oldHead) {
        st.ret((uint32_t)(uintptr_t)h->data == item);        // +0x00 = *pItem
        st.ret((uint32_t)(uintptr_t)h->prev == expPrev);     // head->prev arm
        st.ret((uint32_t)(uintptr_t)h->next == (uint32_t)(uintptr_t)oldHead);
        if (oldHead) {
            st.ret((uint32_t)(uintptr_t)oldHead->prev == (uint32_t)(uintptr_t)h);
            oldHead->prev = 0;               // heap pointer in a compared buffer
        }
        CObserverListNode *p = h->prev;      // fresh node's prev is heap-adjacent
        if (p && p != oldHead) {
            st.ret((uint32_t)(uintptr_t)p->next == (uint32_t)(uintptr_t)h);
            p->next = 0;
        }
        if (L->tail == h) { st.ret(oldTail == 0); L->tail = 0; }   // 0x004de3a2
        L->head = 0;
    } else {
        st.ret(r == 0 && h == 0);            // unreachable in practice
    }
}

// --- 0x004de430 CObserverList_PushBack (thiscall, RET 0x4) ---
// ASM (pack): mirror of PushFront - new(0xc); +0x00 = *pItem, +0x04 = tail
// (0x004de467 MOV [EAX+4],ECX), +0x08 = (tail ? tail->next : 0) (0x004de45e);
// node->next != 0 -> next->prev = node (0x004de46f); tail != 0 -> tail->next =
// node (0x004de476); self->tail(+0x14) = node, count++ (0x004de481-88);
// head(+0x10) == 0 -> head = tail (0x004de492); SETNZ return; RET 0x4.
RE_SELFTEST(0x004de430, "CObserverList_PushBack", 48)
{
    st.ignore(0x0056f920, 0x400);   // stdio bookkeeping (the whole vfs suite does)
    CObserverList *L = (CObserverList *)st.buf(0, 0x18);
    st.fill(L, 0x18);
    L->count = (int32_t)st.range(0, 5);
    L->iteratorsHead = 0;
    uint32_t item = st.rand();
    uint32_t *itemSlot = (uint32_t *)st.buf(1, 4);
    *itemSlot = item;
    CObserverListNode *A = st.range(0, 1) ? (CObserverListNode *)st.buf(2, 0x0c) : 0;
    CObserverListNode *B = st.range(0, 1) ? (CObserverListNode *)st.buf(3, 0x0c) : 0;
    if (A) { st.fill(A, 0x0c); A->data = (void *)0xA5A50000u; }
    if (B) { st.fill(B, 0x0c); B->data = (void *)0xB4B40000u; }
    int arm = (int)(st.index % 4);
    if (arm == 0)      { L->head = A; L->tail = A; }
    else if (arm == 1) { L->head = L->tail = 0; }
    else if (arm == 2) { L->head = B; L->tail = A; }
    else               { L->head = 0; L->tail = A; }
    if (A) A->next = B;                      // tail->next arm (0 when B = 0)
    if (B) B->prev = A;                      // node->next->prev arm
    uint32_t preCount = (uint32_t)L->count;
    CObserverListNode *oldTail = L->tail, *oldHead = L->head;
    uint32_t expNext = oldTail ? (uint32_t)(uintptr_t)oldTail->next : 0u;
    int32_t r = st.call<PushFn_t>(L, (void **)itemSlot);
    CObserverListNode *h = L->tail;
    st.ret(r == (h != 0));
    st.ret(L->count == (int32_t)(preCount + (h != 0 ? 1u : 0u)));
    st.ret(h != oldTail);
    if (h != oldTail) {
        st.ret((uint32_t)(uintptr_t)h->data == item);        // +0x00 = *pItem
        st.ret((uint32_t)(uintptr_t)h->prev == (uint32_t)(uintptr_t)oldTail);
        st.ret((uint32_t)(uintptr_t)h->next == expNext);     // tail->next arm
        if (oldTail) {
            st.ret((uint32_t)(uintptr_t)oldTail->next == (uint32_t)(uintptr_t)h);
            oldTail->next = 0;               // heap pointer in a compared buffer
        }
        CObserverListNode *p = h->next;
        if (p && p != oldTail) {
            st.ret((uint32_t)(uintptr_t)p->prev == (uint32_t)(uintptr_t)h);
            p->prev = 0;
        }
        if (L->head == h) { st.ret(oldHead == 0); L->head = 0; }   // 0x004de492
        L->tail = 0;
    } else {
        st.ret(r == 0 && h == 0);            // unreachable in practice
    }
}

// --- 0x004de520 CObserverListIterator_Destruct (thiscall, plain RET) ---
// ASM (pack): PUSH ESI; [ESI] = 0x0053d558 (0x004de526, UNCONDITIONAL); if
// isRegistered(+0x04): EDX=list(+0x08), ECX=[EDX+0xc] (chain head - a NULL
// list faults at 0x004de533 on BOTH sides: arm-able minority); walk (0x004de53c
// CMP [EAX+4],ESI; JZ found; EAX=[EAX+8], if 0 -> [ESI+4]=0 and RET early);
// found: node == chain head -> list+0xc = node->next (0x004de551); node->prev
// -> prev->next = node->next; node->next -> next->prev = node->prev; free the
// node via 0x00523220; then [ESI+4]=0. vft 0x0053d558 +0x04 is THIS function
// (vfs.h table note; CFileManager_Destruct's dtor calls) - the store is a raw
// VA, equal on both sides, so the buffer compare proves it.
// CHAIN NODES MUST BE HEAP: 0x00523220 is the real free() and Mem_Free(st.buf)
// faults the harness pool (chunk-2 rule). With the fresh heap head freed the
// list's iteratorsHead ends at 0 = comparable; the 2-node arm keeps a heap
// address in iteratorsHead -> st.ret != 0 then zero it (the surviving node's
// next=0 store lives in the heap block, not compared).
typedef void (__attribute__((thiscall)) *IterDtorFn_t)(CObserverListIterator *);
// M145-33 (review t3_s0720): every old matching arm removed a TAIL node, so the
// neighbour-relink stores (prev->next = node->next at 0x004de560-567 with a non-null
// prev, next->prev = node->prev at 0x004de567-570) and the head relist with a NON-NULL
// value (0x004de551-554, old arm 0 stored 0) never ran. New arms: 8 = head match with
// next != 0 (head := n2, n2->prev := 0), 9 = middle match (both relinks, head kept),
// 10 = tail match in a 3-chain (n2->next := 0), 11 = 3-chain no match (walk to NULL
// early-out 0x004de543-54a). Relink results are read from the LIVE heap nodes only
// (never from the freed one), then iteratorsHead is nulled so no heap value enters
// the compared st.buf.
RE_SELFTEST(0x004de520, "CObserverListIterator_Destruct", 48)
{
    st.ignore(0x0056f920, 0x400);
    CObserverListIterator *it = (CObserverListIterator *)st.buf(0, 0x20);
    st.fill(it, 0x20);
    it->vtable = (void *)0xA5A5A5A5u;        // overwritten at 0x004de526
    CObserverList *L = (CObserverList *)st.buf(1, 0x18);
    st.fill(L, 0x18);
    L->iteratorsHead = 0;
    int arm = (int)(st.index % 12);
    it->isRegistered = (arm == 7) ? 0 : 1;   // arm 7: unregistered (vft store only)
    it->list = (arm == 6) ? 0 : L;           // arm 6: NULL list -> 0x004de533 fault
    CObserverChainNode *n1 = 0, *n2 = 0, *n3 = 0;
    if (arm <= 3 || arm >= 8) {
        n1 = (CObserverChainNode *)ST_VFS_MALLOC(0x0c);
        st.ret(n1 != 0);
        n1->iterator = (arm == 0 || arm == 8) ? it
                                              : (CObserverListIterator *)0x12121212u;
        n1->prev = 0;
        n1->next = 0;
        if (arm >= 1) {
            n2 = (CObserverChainNode *)ST_VFS_MALLOC(0x0c);
            st.ret(n2 != 0);
            n2->prev = n1; n2->next = 0;
            n2->iterator = (arm == 1 || arm == 9) ? it
                                                  : (CObserverListIterator *)0x32323232u;
            n1->next = n2;                   // heap pointer inside a heap block
        }
        if (arm >= 9) {                      // arm 9: n2 must be a MIDDLE node
            n3 = (CObserverChainNode *)ST_VFS_MALLOC(0x0c);
            st.ret(n3 != 0);
            n3->prev = n2; n3->next = 0;
            n3->iterator = (arm == 10) ? it : (CObserverListIterator *)0x43434343u;
            n2->next = n3;
        }
        L->iteratorsHead = n1;
    }
    st.call<IterDtorFn_t>(it);
    st.ret((uint32_t)(uintptr_t)it->vtable == 0x0053d558u);
    if (arm <= 3) {                          // iteratorsHead outcome (+0xc stores)
        st.ret(L->iteratorsHead == (arm == 0 ? 0 : n1));   // arm 0 frees n1 -> 0
        L->iteratorsHead = 0;                // heap survivor -> comparable
    } else if (arm < 6) {
        st.ret(L->iteratorsHead == 0);       // arms 4/5: chain stayed empty
    } else if (arm >= 8) {
        if (arm == 8) {                      // freed n1; n2 survived
            st.ret(L->iteratorsHead == n2);  // 0x004de551 store lands on a live node
            st.ret(n2->prev == 0);           // 0x004de56b store: was n1
        } else if (arm == 9) {               // freed n2; n1/n3 survived
            st.ret(L->iteratorsHead == n1);  // head NOT relisted (node != head)
            st.ret(n1->next == n3);          // 0x004de562 prev->next = node->next
            st.ret(n3->prev == n1);          // 0x004de56b next->prev = node->prev
        } else if (arm == 10) {              // freed n3; n1/n2 survived
            st.ret(L->iteratorsHead == n1);
            st.ret(n2->next == 0);           // 0x004de562 store of a NULL next
        } else {                             // arm 11: no match, chain intact
            st.ret(L->iteratorsHead == n1);
            st.ret(n1->next == n2 && n2->next == n3);
            st.ret(n2->prev == n1 && n3->prev == n2);
        }
        L->iteratorsHead = 0;                // heap survivor -> comparable
    }
    st.ret(it->isRegistered == 0);           // every registered arm lands +0x04=0
}

// --- 0x004de6f0 CObserverListIterator_InsertBeforeCurrent (thiscall, RET 0x4) ---
// ASM (pack): EDI=0; gate isRegistered(+0x04) JZ 0x004de7b1 (returns 0, no
// change). ESI+0x08 = list, +0x0c = current; CMP [list+0x10] (head), current
// (0x004de70a): head branch -> PUSH pItem; CALL [list->vft+0x04] (specialised
// vft 0x0053d4f0: +0x04 = 0x004de340 PushFront, 1998 code on BOTH sides);
// result != 0 -> CALL [self->vft+0x04] (registered iter vft 0x0053d580 slot
// 0x004de590 RewindToHead); else current=0 and atBol(+0x14)=1 (0x004de727).
// Manual branch (0x004de737): new(0xc); +0x00 = *pItem, +0x04 =
// (current ? current->prev : 0), +0x08 = current (0x004de76b/6e);
// node->prev -> prev->next = node; current -> current->prev = node;
// self->current = node (0x004de783); atBol = (node == 0) (0x004de796);
// result = (node != 0); on result list->count++ (INC [EAX+8] 0x004de7a0 - no
// index touch). Shared tail 0x004de7a3: current == 0 -> index(+0x10) = -1.
// NOT COVERED: the current=0/atBol=1 stores (0x004de727) need the nested
// PushFront to return 0, and the manual node=0 arm needs new() to fail - the
// real heap serves both in this process, so those stores only pair inside the
// fault arm. Fresh heap node addresses are st.ret'd and zeroed.
typedef int32_t (__attribute__((thiscall)) *IterInsFn_t)(CObserverListIterator *, void **);
RE_SELFTEST(0x004de6f0, "CObserverListIterator_InsertBeforeCurrent", 48)
{
    st.ignore(0x0056f920, 0x400);
    CObserverListIterator *it = (CObserverListIterator *)st.buf(0, 0x20);
    st.fill(it, 0x20);
    it->vtable = g_ObserverIterRegVftable_53d580;   // +0x04 = RewindToHead
    it->index = (int32_t)st.range(0, 9);
    it->atBol = (int32_t)st.range(0, 1);            // rewritten by the arms
    it->atEol = (int32_t)st.range(0, 1);
    it->direction = (int32_t)st.range(0, 1);
    CObserverList *L = (CObserverList *)st.buf(1, 0x18);
    st.fill(L, 0x18);
    L->vtable = g_OpenFilesListVftable_53d4f0;      // +0x04 = 0x004de340 (1998)
    L->count = (int32_t)st.range(0, 5);
    L->iteratorsHead = 0;
    uint32_t item = st.rand();
    uint32_t *itemSlot = (uint32_t *)st.buf(2, 4);
    *itemSlot = item;
    CObserverListNode *X = (CObserverListNode *)st.buf(3, 0x0c);   // list head
    CObserverListNode *A = (CObserverListNode *)st.buf(4, 0x0c);   // current != head
    CObserverListNode *B = (CObserverListNode *)st.buf(5, 0x0c);   // A->prev
    st.fill(X, 0x0c); st.fill(A, 0x0c); st.fill(B, 0x0c);
    X->data = (void *)0xA5A50000u; A->data = (void *)0xB6B60000u;
    B->data = (void *)0xC7C70000u;
    int arm = (int)(st.index % 6);
    // arm 0: unregistered -> result 0, state unchanged (gate 0x004de6f9)
    // arm 1: head branch, head = current = X != 0, tail = A (0x004de3a2 skipped)
    // arm 2: head branch, head = current = tail = 0 (empty; list tail := head)
    // arm 3: manual, current = A != head with A->prev = B (prev->next link arm)
    // arm 4: manual, current = 0 != head (node->prev = node->next = 0)
    // arm 5: manual, current = A, A->prev = 0, tail = X
    it->isRegistered = (arm == 0) ? 0 : 1;
    it->list = L;
    X->prev = 0; X->next = 0;
    A->prev = (arm == 3) ? B : (CObserverListNode *)0;
    A->next = 0;
    B->next = (arm == 3) ? A : (CObserverListNode *)0;
    if (arm <= 2) {                          // head-branch arms (incl. arm 0)
        L->head = (arm == 2) ? 0 : X;
        L->tail = (arm == 1) ? A : (CObserverListNode *)0;
        it->current = L->head;
    } else {                                 // manual arms: current != head
        L->head = X;
        L->tail = (arm == 5) ? X : (CObserverListNode *)0;
        it->current = (arm == 4) ? 0 : A;
    }
    uint32_t preCount = (uint32_t)L->count, preIndex = (uint32_t)it->index;
    CObserverListNode *oldHead = L->head, *oldTail = L->tail;
    int32_t r = st.call<IterInsFn_t>(it, (void **)itemSlot);
    if (arm == 0) {
        st.ret(r == 0);
        st.ret(L->count == (int32_t)preCount);
        st.ret(it->index == (int32_t)preIndex);   // nothing written at all
        return;
    }
    st.ret(r == 1);
    st.ret(L->count == (int32_t)(preCount + 1));
    CObserverListNode *h = it->current;
    st.ret(h != 0);
    if (!h) return;                            // not reached (malloc never fails)
    if (arm <= 2) {                            // PushFront + RewindToHead
        st.ret(h == L->head);                  // current = list->head after rewind
        st.ret(it->index == 0);                // 0x004de5ab node arm of RewindToHead
        st.ret(it->atBol == 0 && it->atEol == 0 && it->direction == 1);
        if (oldHead) {
            st.ret((uint32_t)(uintptr_t)oldHead->prev == (uint32_t)(uintptr_t)h);
            oldHead->prev = 0;
        }
        if (L->tail == h) L->tail = 0;         // arm 2 only: tail was 0
        else st.ret(L->tail == oldTail);
        L->head = 0;
    } else {                                   // manual insert (node = h)
        st.ret(it->index == (int32_t)preIndex);// INC only in InsertAfter's twin
        st.ret(it->atBol == 0);                // 0x004de796 (node != 0)
        st.ret((uint32_t)(uintptr_t)h->data == item);
        st.ret((uint32_t)(uintptr_t)h->prev ==
               (arm == 3 ? (uint32_t)(uintptr_t)B : 0u));
        st.ret((uint32_t)(uintptr_t)h->next ==
               (arm == 4 ? 0u : (uint32_t)(uintptr_t)A));
        if (arm == 3) {
            st.ret((uint32_t)(uintptr_t)A->prev == (uint32_t)(uintptr_t)h);
            A->prev = 0;
            st.ret((uint32_t)(uintptr_t)B->next == (uint32_t)(uintptr_t)h);
            B->next = 0;
        }
    }
    it->current = 0;
}

// --- 0x004de7c0 CObserverListIterator_InsertAfterCurrent (thiscall, RET 0x4) ---
// ASM (pack): twin of InsertBeforeCurrent. Gate +0x04; CMP [list+0x14] (tail,
// 0x004de7d7), current: tail branch -> PUSH pItem; CALL [list->vft+0x0c]
// (0x0053d4f0 +0x0c = 0x004de430 PushBack, 1998 code both sides); result != 0
// -> CALL [self->vft+0x10] (0x0053d580 slot 0x004de6b0 RewindToTail); else
// current = 0, atEol(+0x18) = 1 (0x004de7fa). Manual branch (0x004de80a):
// new(0xc); +0x00 = *pItem, +0x04 = current (0x004de83e), +0x08 =
// (current ? current->next : 0) (0x004de835); current != 0 -> current->next =
// node (0x004de846); node->next != 0 -> next->prev = node (0x004de84d);
// self->current = node, atEol = (node == 0) (0x004de869); on result list->count++
// AND index(+0x010)++ (0x004de870-7e - the twin has no index INC). Shared tail
// 0x004de881: current == 0 -> index = -1 (only via the fault/failed arms).
RE_SELFTEST(0x004de7c0, "CObserverListIterator_InsertAfterCurrent", 48)
{
    st.ignore(0x0056f920, 0x400);
    CObserverListIterator *it = (CObserverListIterator *)st.buf(0, 0x20);
    st.fill(it, 0x20);
    it->vtable = g_ObserverIterRegVftable_53d580;   // +0x10 = RewindToTail
    it->index = (int32_t)st.range(0, 9);
    it->atBol = (int32_t)st.range(0, 1);
    it->atEol = (int32_t)st.range(0, 1);            // rewritten by the arms
    it->direction = (int32_t)st.range(0, 1);
    CObserverList *L = (CObserverList *)st.buf(1, 0x18);
    st.fill(L, 0x18);
    L->vtable = g_OpenFilesListVftable_53d4f0;      // +0x0c = 0x004de430 (1998)
    L->count = (int32_t)st.range(0, 5);
    L->iteratorsHead = 0;
    uint32_t item = st.rand();
    uint32_t *itemSlot = (uint32_t *)st.buf(2, 4);
    *itemSlot = item;
    CObserverListNode *X = (CObserverListNode *)st.buf(3, 0x0c);   // list tail
    CObserverListNode *A = (CObserverListNode *)st.buf(4, 0x0c);   // current != tail
    CObserverListNode *B = (CObserverListNode *)st.buf(5, 0x0c);   // A->next
    st.fill(X, 0x0c); st.fill(A, 0x0c); st.fill(B, 0x0c);
    X->data = (void *)0xA5A50000u; A->data = (void *)0xB6B60000u;
    B->data = (void *)0xC7C70000u;
    int arm = (int)(st.index % 6);
    // arm 0: unregistered -> result 0, state unchanged (gate 0x004de7cb)
    // arm 1: tail branch, tail = current = X != 0, head = A (0x004de492 skipped)
    // arm 2: tail branch, tail = current = head = 0 (empty; list head := tail)
    // arm 3: manual, current = A != tail with A->next = B (next->prev link arm)
    // arm 4: manual, current = 0 != tail (node->prev = node->next = 0)
    // arm 5: manual, current = A, A->next = 0, head = 0
    it->isRegistered = (arm == 0) ? 0 : 1;
    it->list = L;
    X->prev = 0; X->next = 0;
    A->next = (arm == 3) ? B : (CObserverListNode *)0;
    A->prev = 0;
    B->prev = (arm == 3) ? A : (CObserverListNode *)0;
    if (arm <= 2) {                          // tail-branch arms (incl. arm 0)
        L->tail = (arm == 2) ? 0 : X;
        L->head = (arm == 1) ? A : (CObserverListNode *)0;
        it->current = L->tail;
    } else {                                 // manual arms: current != tail
        L->tail = X;
        L->head = (arm == 5) ? (CObserverListNode *)0 : A;
        it->current = (arm == 4) ? 0 : A;
    }
    uint32_t preCount = (uint32_t)L->count, preIndex = (uint32_t)it->index;
    CObserverListNode *oldTail = L->tail, *oldHead = L->head;
    int32_t r = st.call<IterInsFn_t>(it, (void **)itemSlot);
    if (arm == 0) {
        st.ret(r == 0);
        st.ret(L->count == (int32_t)preCount);
        st.ret(it->index == (int32_t)preIndex);   // nothing written at all
        return;
    }
    st.ret(r == 1);
    st.ret(L->count == (int32_t)(preCount + 1));
    CObserverListNode *h = it->current;
    st.ret(h != 0);
    if (!h) return;                            // not reached (malloc never fails)
    if (arm <= 2) {                            // PushBack + RewindToTail
        st.ret(h == L->tail);                  // current = list->tail after rewind
        st.ret(it->atEol == 0 && it->atBol == 0);  // RewindToTail node arm
        if (oldTail) {
            st.ret((uint32_t)(uintptr_t)oldTail->next == (uint32_t)(uintptr_t)h);
            oldTail->next = 0;
        }
        if (L->head == h) L->head = 0;         // arm 2 only: head was 0
        else st.ret(L->head == oldHead);
        L->tail = 0;
    } else {                                   // manual insert (node = h)
        st.ret(it->index == (int32_t)(preIndex + 1));   // 0x004de87a index++
        st.ret(it->atEol == 0);                // 0x004de869 (node != 0)
        st.ret((uint32_t)(uintptr_t)h->data == item);
        st.ret((uint32_t)(uintptr_t)h->prev ==
               (arm == 4 ? 0u : (uint32_t)(uintptr_t)A));
        st.ret((uint32_t)(uintptr_t)h->next ==
               (arm == 3 ? (uint32_t)(uintptr_t)B : 0u));
        if (arm == 3) {
            st.ret((uint32_t)(uintptr_t)A->next == (uint32_t)(uintptr_t)h);
            A->next = 0;
            st.ret((uint32_t)(uintptr_t)B->prev == (uint32_t)(uintptr_t)h);
            B->prev = 0;
        }
    }
    it->current = 0;
}

// --- 0x004ddd90 CFileManager_MountZprArchivesPass (thiscall, RET 0x8) ---
// ASM (pack): SUB ESP,0x238 + 4 pushes; 0x004dddac switch table [ESI*4+0x4de234]
// after CMP ESI,4 / JA 0x004de224. case 0: CALL 0x00522bd0
// CDRom_InitAndVerifyGameDisc (1998 code on both sides; the 0x004db930 test's
// NONDET probe proves the CD probe machine-stable) and FALLS INTO the case-1
// walk. Walk 0x004de00e (stride 8, NULL path terminates): type 0 = glob via
// findfirst 0x00529bf0 + findnext 0x00529d20 loop; type 1 = access 0x00529190
// (mode 4); type 2 = access, else if [0x005f00bc] != 0 sprintf(cdPath,
// 0x00567d28, (int)g_CdDriveLetter via MOVSX 0x004dde7c, path) 0x00528320 then
// access again; other types no-op. A hit INCs numArchives(+0x20); pass == 1
// additionally new(0xc) 0x00523420, fopen(path, 0x005414a4 "rb") 0x00529f40 ->
// hdr+0x00, two 2-byte freads 0x00529680 -> hdr+0x04/+0x06, store hdr into
// archives[numArchives] (+0x1c). malloc fail -> XOR ESI,ESI stores 0
// (0x004dde51/0x004ddf44); fopen fail -> stream 0, no freads.
// Cases 2/3 share 0x004de045: numEntries(+0x28) = 0, loop archives: MOVSX WORD
// [hdr+6]; pass 3 reads 0x95-byte CZprDiskEntry per entry (strdup 0x00536e60)
// and ftell 0x00529a10 - with stream = 0 those fault in the 1998 fread/ftell on
// BOTH sides (same pairing class as the 0x004dd660 fseek arms), pass 2 does
// Mem_Alloc(total*0x28+4), raw[0] = total, in-place entry construct, entries
// (+0x24) = raw+1 (heap - sanitized). Case 4 (0x004de19b): qsort 0x00528530
// with comparator 0x004de250 (original side; 1998 code) vs the rebuilt
// CZprArchiveEntry_Compare, dup scan over +0x0c pairs (log stub 0x00404200 +
// OR reg,-1 into +0x0c/+0x08, 0x004de1e8-0x004de1f6), qsort again, numEntries
// -= dupCount (+0x28 store at 0x004de221).
// FIXTURE: 5-row spec table with UNC "forward-slash" names that never resolve
// (type 0 therefore only arms the findfirst-fail exit - the success loop would
// need a matching file in CWD build\selftest) plus one REAL-file row
// "C:/Windows/System32/kernel32.dll": any Windows PE starts 4D 5A 90 00, so
// the two freads give a machine-stable version/numEntries pair (the fopen
// success path stays a small case share; stream != 0 is st.ret'd as a bool).
// The CD-fallback SUCCESS arm is not coverable (the composed "%c:\..." path is
// machine-specific), the malloc-fail arms are not forceable. Heap addresses
// (archives/entries/hdr) are st.ret'd by content then zeroed in the compared
// buffers. Pass-4 dup arm uses a BYTE-IDENTICAL entry pair (all 9 fields + the
// +0x11..0x13 pad equal) so a stable sort is not required: the sorted array is
// byte-unique regardless of which equal-key record qsort keeps first.
typedef void (__attribute__((thiscall)) *MountFn_t)(CFileManager *,
                                                    const CZprMountSpec *, int32_t);
static const char kVfsRealPE[] = "C:/Windows/System32/kernel32.dll";
static const char kVfsGlobs[][32] = { "//st_vfs_nx/*.zpr", "//st_vfs_nx/miss.zpr",
                                      "//st_vfs_nx/z2", "//st_vfs_nx/z3" };
// 1998 CRT fopen (vfs.h: the fopen thunk the mount pass itself calls). Called
// from the BODY to give the pass-3 arm a real FILE*: the _iob table is the
// static 20-slot block at 0x0056f920 (st.ignore'd), reset to its start-up
// (zero) contents before each side, so the slot chosen is the same address on
// both sides and the FILE* stored into the fixture header compares.
static void *(*const s_vfs_fopen)(const char *, const char *) =
    (void *(*)(const char *, const char *))(uintptr_t)0x00529f40;
RE_SELFTEST(0x004ddd90, "CFileManager_MountZprArchivesPass", 40)
{
    st.ignore(0x0056f920, 0x400);            // 1998 CRT stdio bookkeeping
    CFileManager *m = (CFileManager *)st.buf(0, 0x2c);
    st.fill(m, 0x2c);
    CZprMountSpec *specs = (CZprMountSpec *)st.buf(1, 5 * 8);
    char *strs = (char *)st.buf(2, 4 * 32);
    for (int i = 0; i < 4 * 32; i++) strs[i] = kVfsGlobs[i / 32][i % 32];
    void **arr = (void **)st.buf(3, 4 * 4);  // archives array (pass-1 stores)
    st.fill(arr, 4 * 4);
    uint8_t *hdrs = (uint8_t *)st.buf(4, 4 * 0x0c);   // fixture CZprArchiveHeaders
    st.fill(hdrs, 4 * 0x0c);
    CZprArchiveEntry *ents = (CZprArchiveEntry *)st.buf(5, 4 * 0x28);
    st.fill(ents, 4 * 0x28);
    int arm = (int)(st.index % 8);
    int dup = (int)st.range(0, 1), n4 = 3 + (int)st.range(0, 1);
    int pass = (arm <= 1) ? 0 : (arm <= 3) ? 1 : (arm == 4) ? 2 : (arm <= 6) ? 3 : 4;
    specs[0].path = strs;          specs[0].type = 0;   // glob, never matches
    specs[1].path = (arm == 1 || arm == 2) ? kVfsRealPE : strs + 32;
    specs[1].type = 1;                                   // hit on the real PE
    specs[2].path = strs + 2 * 32; specs[2].type = 2;    // access fails; CD arm
    specs[3].path = strs + 3 * 32; specs[3].type = 3;    // unknown type no-op
    specs[4].path = 0;             specs[4].type = 0;    // walk terminator
    g_cdRomDriveReady_5f00bc = (uint8_t)((arm == 3) ? 1 : 0); // CD fallback runs
    g_CdDriveLetter = (int8_t)'C';
    m->archives = (CZprArchiveHeader **)arr;
    m->numArchives = (arm == 4) ? 2 : (arm == 5) ? 1 : 0;
    if (arm == 4) {                               // pass 2: entry counts 2 + 0
        arr[0] = hdrs; arr[1] = hdrs + 0x0c;
        *(uint32_t *)hdrs = 0;                    // stream never read in pass 2
        *(uint32_t *)(hdrs + 0x0c) = 0;
        *(uint16_t *)(hdrs + 6) = 2; *(uint16_t *)(hdrs + 0x0c + 6) = 0;
        m->entries = ents;                        // pass 2 replaces it
        m->numEntries = 0x7777;                   // reset at 0x004de04e
    }
    if (arm == 5) {                    // pass 3 with a REAL 1998-CRT FILE*
        arr[0] = hdrs;
        *(uint32_t *)hdrs = (uint32_t)(uintptr_t)s_vfs_fopen(kVfsRealPE, "rb");
        st.ret(*(uint32_t *)hdrs != 0);           // fopen of the PE must succeed
        *(uint16_t *)(hdrs + 6) = 2;              // two 0x95-byte records read
        m->entries = ents;                        // pass 3 fills it in place
        m->numEntries = 0x5555;                   // reset at 0x004de04e
    }
    if (arm == 7) {
        static const char *const kNmDup[4] = { "aaa", "bbb", "bbb", "ddd" };
        static const char *const kNmNo[4]  = { "aaa", "bbb", "ccc", "ddd" };
        static const int32_t kVDup[4] = { 1, 7, 7, 4 }, kVNo[4] = { 1, 7, 8, 4 };
        static const int32_t kOff[4] = { 0x100, 0x200, 0x200, 0x300 };
        static const int32_t kCs[4]  = { 0x40, 0x50, 0x50, 0x60 };
        static const int32_t kUs[4]  = { 0x80, 0x90, 0x90, 0xA0 };
        const char *const *nm = dup ? kNmDup : kNmNo;
        const int32_t *vv = dup ? kVDup : kVNo;
        for (int j = 0; j < 4; j++) {
            ents[j].archive = 0;
            ents[j].filename = (char *)nm[j];
            ents[j].unk_08 = vv[j]; ents[j].unk_0c = vv[j];
            ents[j].compressionType = (int8_t)(j == 3 ? 2 : 1);
            ents[j].pad_11[0] = ents[j].pad_11[1] = ents[j].pad_11[2] = 0;
            ents[j].dataOffset = kOff[j]; ents[j].compressedSize = kCs[j];
            ents[j].uncompressedSize = kUs[j];
            ents[j].refCount = j; ents[j].shareFlags = 0x20 + j;
        }
        m->entries = ents;
        m->numEntries = n4;
    }
    st.call<MountFn_t>(m, specs, pass);
    if (arm == 0 || arm == 1) {               // pass 0: archives := Mem_Alloc
        st.ret(m->archives != (CZprArchiveHeader **)arr); // fresh heap block
        m->archives = 0;
        st.ret(m->numArchives == (arm == 1 ? 1 : 0));  // hit counts only
    } else if (arm == 2) {                    // pass 1 hit: new + fopen + freads
        void *hp = arr[0];
        st.ret(hp != 0);
        if (hp) {
            st.ret(((CZprArchiveHeader *)hp)->stream != 0);
            if (((CZprArchiveHeader *)hp)->stream) {
                st.ret(((CZprArchiveHeader *)hp)->version);      // bytes 0..1 'MZ'
                st.ret(((CZprArchiveHeader *)hp)->numEntries);   // bytes 2..3 0x90
            }
        }
        arr[0] = 0; arr[1] = 0;               // heap pointer in compared buffer
        st.ret(m->numArchives == 1);
    } else if (arm == 3) {                    // pass 1 all-miss + CD fallback
        st.ret(arr[0] == 0 && m->numArchives == 0);
    } else if (arm == 4) {                    // pass 2: entries := heap block
        st.ret(m->entries != ents && m->entries != 0);
        m->entries = 0;
        st.ret(m->numEntries == 2);           // +6 counts 2 + 0 accumulated
    } else if (arm == 5) {                    // pass 3: clean real-stream arm
        st.ret(m->numEntries == 2);
        st.ret(*(uint32_t *)(hdrs + 8) == 2 * 0x95u);  // ftell store 0x004de10c
        for (int j = 0; j < 2; j++) {
            st.ret(ents[j].filename != 0);    // strdup'd (heap) -> zero below
            ents[j].filename = 0;
            st.ret(ents[j].archive == (CZprArchiveHeader *)hdrs);   // 0x004de098
            st.ret(ents[j].refCount == 0 && ents[j].shareFlags == 0); // 0x004de0e1
        }
    } else if (arm == 6) {                    // pass 3, numArchives = 0
        st.ret(m->numEntries == 0);           // loop skipped (JLE 0x004de055)
    }
    if (arm == 7) {
        int marked = 0;
        for (int j = 0; j < 4; j++)
            if (ents[j].unk_0c == -1) { marked++; st.ret(ents[j].unk_08 == -1); }
        st.ret(marked == (dup ? 1 : 0));      // the pair marks only its first
        st.ret(m->numEntries == n4 - (dup ? 1 : 0));   // 0x004de21f SUB EBX
    }
}

// --- 0x004dea60 VFS_IterReset (ECX = self, ONE stack arg mode, RET 0x4) ---
// ASM (pack, read THIS session): 0x004dea60 MOV EAX,[ECX+0x8] (list); 0x004dea63 PUSH ESI;
// 0x004dea64 MOV ESI,[ESP+0x8] = mode (slot E+0x4); 0x004dea68 TEST EAX,EAX;
// 0x004dea6a MOV [ECX+0x1c],ESI - direction is stored UNCONDITIONALLY, before the branch;
// list != 0 (JZ 0x004dea7e skips the store): mode != 0 -> 0x004dea73 EDX,[EAX+0x10] (head),
// mode == 0 -> 0x004dea78 EDX,[EAX+0x14] (tail); 0x004dea7b MOV [ECX+0xc],EDX (current).
// list == 0 leaves the OLD current in place. 0x004dea7e then RE-READS current: != 0 ->
// mode != 0: 0x004dea89 XOR EAX,EAX (index 0); mode == 0: 0x004dea8d-90 MOV EAX,[EAX+0x8]
// DEC EAX where EAX is STILL the list, i.e. index = count-1 - with list == 0 and a live
// stale current that is a load from address 0x8, so the original FAULTS there; then
// +0x18 = +0x14 = 0 (0x004dea94/9b). current == 0 -> 0x004deaa6-b5 index = -1, +0x18 = 1,
// +0x14 = 1. RET 0x4 at 0x004deaa3 and 0x004deab9.
// Hook check (tools/mingw32/bin/objdump -d build/obj/game__vfs.o, symbol
// _ZL13VFS_IterResetP21CObserverListIteratorPvi@12 at +0x18a0): reads self from %ecx, mode
// from [ESP+0x4] (MinGW fastcall = Microsoft: param1 ECX, param2 EDX, the rest on the stack,
// callee pops them), epilogue `ret $0x4` = the original's RET 0x4; the mode==0 count read is
// at +0x18bc (the same fault for list==0), and the head==0 case is folded into `cmp $0x1,%eax
// / sbb` at +0x18d3, storing the same -1 / 1 / 1 triple as 0x004deaa6. No code change needed.
typedef void (__attribute__((fastcall)) *IterReset_t)(CObserverListIterator *, void *, int);
RE_SELFTEST(0x004dea60, "VFS_IterReset", 48)
{
    CObserverListIterator *it = (CObserverListIterator *)st.buf(0, 0x20);
    st.fill(it, 0x20);
    CObserverList *L = (CObserverList *)st.buf(1, 0x18);
    st.fill(L, 0x18);
    CObserverListNode *node = (CObserverListNode *)st.buf(2, 0x10);
    int mode = (int)st.range(0, 1);
    int arm = (int)st.range(0, 3);
    if (arm <= 1) {                          // list present; head/tail/count keep the fill
        it->list = L;
        if (arm == 1) {                      // the taken end is a real node, the other 0
            L->head = mode ? node : 0;
            L->tail = mode ? 0 : node;
        }
    } else if (arm == 2) {                   // no list, current = the fill value (live)
        it->list = 0;                        // mode == 0 -> paired fault at address 0x8
    } else {                                 // no list, no current -> pure null path
        it->list = 0;
        it->current = 0;
    }
    st.call<IterReset_t>(it, (void *)0, mode);
    st.ret(it->direction == mode);                               // 0x004dea6a
    if (arm == 1) {
        st.ret(it->current == node);                             // head/tail pick
        st.ret((uint32_t)it->index == (mode ? 0u : (uint32_t)L->count - 1u));
        st.ret(it->atBol == 0 && it->atEol == 0);                // 0x004dea94/9b
    } else if (arm >= 2) {
        st.ret(it->current != 0);                                // list==0: NOT overwritten
        if (arm == 3)
            st.ret(it->index == -1 && it->atBol == 1 && it->atEol == 1);  // 0x004deaa6-b5
    }
}
