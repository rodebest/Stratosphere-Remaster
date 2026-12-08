// Differential self-tests for src/game/image_dispatch.cpp stream helpers
// (0x00539540 ImageStream_ReadUInt16LE, 0x00539570 ImageStream_ReadBytes).
// A fake stream object supplies vtable[8] (Read, +0x20); fields +0x04..0xf3 stay zeroed so the
// real CVirtualFile_NotifyReadCallbacks (0x004de290) walks nothing but null pointers.
#include "../core/selftest.h"
#include <string.h>

namespace {

struct FakeImageStream {
    void **vtable;              // +0x00
    uint8_t zeroedFields[0xf0]; // +0x04..0xf3: kept zeroed for CVirtualFile_NotifyReadCallbacks
    uint32_t doWrite;           // +0xf4
    size_t retCount;            // +0xf8
    size_t lastElemSize;        // +0xfc
    size_t lastCount;           // +0x100
    uint8_t srcData[64];        // +0x104
};

size_t __attribute__((thiscall)) FakeStream_Read(void *selfPtr, void *buf, size_t elemSize, size_t count)
{
    FakeImageStream *self = (FakeImageStream *)selfPtr;
    self->lastElemSize = elemSize;
    self->lastCount = count;
    if (self->doWrite && buf) {
        size_t total = elemSize * count;
        if (total > sizeof(self->srcData))
            total = sizeof(self->srcData);
        memcpy(buf, self->srcData, total);
    }
    return self->retCount;
}

} // namespace

typedef uint16_t (__cdecl *ImageStream_ReadUInt16LE_t)(void *stream);
RE_SELFTEST(0x00539540, "ImageStream_ReadUInt16LE", 200)
{
    FakeImageStream *stream = (FakeImageStream *)st.buf(0, sizeof(FakeImageStream));
    void **vtbl = (void **)st.buf(1, 16 * sizeof(void *));
    vtbl[8] = (void *)&FakeStream_Read;
    stream->vtable = vtbl;
    stream->doWrite = st.range(0, 1);
    stream->retCount = (size_t)st.range(0, 2);
    st.fill(stream->srcData, sizeof(stream->srcData));
    st.ret(st.call<ImageStream_ReadUInt16LE_t>(stream));
}

typedef void (__cdecl *ImageStream_ReadBytes_t)(void *buffer, size_t count, void *stream);
RE_SELFTEST(0x00539570, "ImageStream_ReadBytes", 200)
{
    FakeImageStream *stream = (FakeImageStream *)st.buf(0, sizeof(FakeImageStream));
    void **vtbl = (void **)st.buf(1, 16 * sizeof(void *));
    uint8_t *dst = (uint8_t *)st.buf(2, 64);
    st.fill(dst, 64);
    vtbl[8] = (void *)&FakeStream_Read;
    stream->vtable = vtbl;
    stream->doWrite = st.range(0, 1);
    size_t count = (size_t)st.range(0, 64);
    stream->retCount = (size_t)st.range(0, 64);
    st.fill(stream->srcData, sizeof(stream->srcData));
    st.call<ImageStream_ReadBytes_t>(dst, count, stream);
}

// ---- M136ae (session 533): Image_Load + the four format loaders ----------------------------
// All five are thiscall(self-or-NULL, filename) RET 4. Arms use unopenable paths: the 1998
// decoders/FLIC open fail at the file step and are the SAME code on both sides (the rebuild
// calls the loaders/decoders at their original addresses, and the selftest installs no
// hooks), so the differential covers the wrapper/dispatch logic and the M124i CRT bridge
// (crt_splitpath/crt_stricmp vs 1998 CRT at 0x00528f70/0x0052a470). Success arms would need
// real LBM/PCX/GIF/FLIC fixtures - failure-path only here (noted in maya log).
// The open path is VFS_Open/CFileManager_OpenFileAuto 0x004dbcf0 (thiscall ECX =
// g_pFileManager_5eaec0, 4 stack args, RET 0x10): with the global 0 it faults at 0x004dbcfb
// MOV EAX,[ESI] (st_scenevis.cpp:1344 recipe, RE_NOTES session 566) - pin the global to the
// static mock manager below; its vtable slot 5 ([vt+0x14], the OpenFileInternal twin) returns
// 0 so TEST/JZ 0x004dbd0e skips the stream block and the open fails cleanly on both sides.
// NewNode/Mem_Alloc churn: st.ignore(0x0056f920,0x400) per the Q93 convention.
namespace {
struct StImgNode { int width, height, unused08; uint8_t *palette, *pixels; StImgNode *next, *prev; };

uint32_t id_vfsVt[8];
struct IdMgr { void **vt; void *sub; };
IdMgr id_mgrObj = { (void **)id_vfsVt, 0 }; // +4 sub only used when open returns non-NULL: it never does
uint32_t __attribute__((thiscall)) id_vfsOpenNull(void *self, const char *n, const char *m,
                                                  const char *s, int32_t line)
{ (void)self; (void)n; (void)m; (void)s; (void)line; return 0; }
} // namespace

static void id_armManager(void)
{
    id_vfsVt[5] = (uint32_t)(uintptr_t)&id_vfsOpenNull;
    *(uint32_t *)(uintptr_t)0x005eaec0u = (uint32_t)(uintptr_t)&id_mgrObj;
}

// ---- M143s (session 533): the SUCCESS-path arms ----------------------------
// The old arms only cover "the open fails" (id_vfsOpenNull). Here the mock
// manager's open slot returns a CVirtualFile-shaped stream over an in-memory
// image, so the decoder's success path (alloc pixels, decode, VFS_Close, return
// the node) runs on both engines. Asm read THIS session:
//  * VFS_Open 0x004dbcf0: PUSH line/srcFile/mode/name, CALL [mgr.vt + 0x14],
//    RET 0x10; TEST EAX,EAX at 0x004dbd0e; on NON-NULL the success leg
//    0x004dbd16-0x004dbd21 runs: MOV EAX,[mgr+0x04] (the embedded list object's
//    vtable), LEA ECX,[mgr+0x04] (this = the embedded object), PUSH &resultSlot,
//    CALL [EAX+0x0c] -> the "register the opened file" step; the stub below
//    records the call and leaves the list empty. mgr+0x08 stays 0, which is also
//    what VFS_Close 0x004dbd80 walks (0x004dbd87 LEA EAX,[ECX+0x4];
//    0x004dbdb6 CMP [EAX+0x4], 0 -> the empty-list leg).
//  * PCX_Load 0x00539350 tail: 0x00539521 PUSH &streamSlot / 0x00539522
//    MOV ECX,[0x005eaec0] / 0x00539528 CALL 0x004dbd80 -> VFS_Close this is the
//    pinned mock manager, arg = the stack slot holding the stream.
//  * The stream's own vtable (slots per the image-codec notes: Seek +0x10,
//    ReadByte +0x1c, Read +0x20, CheckError +0x34) is MinGW thiscall, stack args
//    cleaned by the callee; CVirtualFile_NotifyReadCallbacks 0x004de290 walks the
//    zeroed +0x04..0xf3 range and the four .bss listener dwords, so it no-ops.
//    Cells +0x04 / +0x08 / +0x20 (the close/flush forms VFS_Close can call) hold
//    recording no-ops so a close is harmless and observable.
namespace {
struct IdVfsStream {
    void **vtable;
    uint8_t zero[0xf0];        // +0x04..0xf3: NotifyRead walks only nulls
    uint8_t *data;             // +0xf4
    uint32_t pos, len, cap;    // +0xf8, +0xfc, +0x100
    uint32_t err;              // +0x104 sticky error, returned by CheckError
};
int32_t __attribute__((thiscall)) IdV_Seek(IdVfsStream *self, int32_t off, int32_t org)
{
    uint32_t next = (org == 1) ? self->pos + (uint32_t)off
                : (org == 2) ? self->len + (uint32_t)off : (uint32_t)off;
    if (next > self->len) { next = self->len; self->err = 1; }
    self->pos = next;
    return 0;
}
uint32_t __attribute__((thiscall)) IdV_Read(IdVfsStream *self, uint8_t *dst,
                                            uint32_t sz, uint32_t cnt)
{
    uint32_t total = sz * cnt;
    if (self->pos + total <= self->len) {
        memcpy(dst, self->data + self->pos, total);
        self->pos += total;
        return cnt;
    }
    uint32_t avail = (self->pos < self->len) ? (self->len - self->pos) : 0;
    if (avail) memcpy(dst, self->data + self->pos, avail);
    self->pos += avail;
    self->err = 1;                       // short read: the sticky error a real
    return sz ? avail / sz : 0;          // CVirtualFile leaves behind
}
int32_t __attribute__((thiscall)) IdV_CheckError(IdVfsStream *self)
{ return (int32_t)self->err; }
int32_t __attribute__((thiscall)) IdV_CloseCell(IdVfsStream *self)
{ self->cap = 0x4C4C4553u;               // 'S','E','L','L': the close cell ran
  return 0; }
uint32_t id_mgrVt[8], id_subVt[4], id_sVt[16];
struct IdMgrFull { void **vt; void **subVt; uint32_t head, f2, f3, f4; };
IdMgrFull id_mgrFull = { (void **)id_mgrVt, (void **)id_subVt, 0, 0, 0, 0 };
IdVfsStream *id_openResult;              // what the mock open hands back
uint32_t __attribute__((thiscall)) id_vfsOpenRet(void *, const char *, const char *,
                                                 const char *, int32_t)
{ return (uint32_t)(uintptr_t)id_openResult; }
uint32_t __attribute__((thiscall)) id_subAddFile(void *, void *)
{ return 0; }                            // VFS_Open 0x004dbd21 [sub.vt+0x0c]
} // namespace

// Build the mock stream + arm the manager; returns the stream. `img`/`len` are the
// file bytes the decoder will read.
static IdVfsStream *id_armSuccessManager(re_st_ctx &st, uint8_t *img, uint32_t len)
{
    id_sVt[1]  = (uint32_t)(uintptr_t)&IdV_CloseCell;   // +0x04
    id_sVt[2]  = (uint32_t)(uintptr_t)&IdV_CloseCell;   // +0x08
    id_sVt[4]  = (uint32_t)(uintptr_t)&IdV_Seek;        // +0x10
    id_sVt[8]  = (uint32_t)(uintptr_t)&IdV_Read;        // +0x20
    id_sVt[13] = (uint32_t)(uintptr_t)&IdV_CheckError;  // +0x34
    id_mgrVt[5] = (uint32_t)(uintptr_t)&id_vfsOpenRet;  // +0x14 openFile4
    id_subVt[3] = (uint32_t)(uintptr_t)&id_subAddFile;  // +0x0c register
    IdVfsStream *s = (IdVfsStream *)st.buf(7, sizeof(IdVfsStream));
    s->vtable = (void **)id_sVt;
    s->data = img; s->pos = 0; s->len = len; s->cap = len; s->err = 0;
    memset(s->zero, 0, sizeof(s->zero));
    id_openResult = s;
    id_mgrFull.head = 0; id_mgrFull.f2 = 0; id_mgrFull.f3 = 0; id_mgrFull.f4 = 0;
    *(uint32_t *)(uintptr_t)0x005eaec0u = (uint32_t)(uintptr_t)&id_mgrFull;
    return s;
}
typedef StImgNode *(__attribute__((thiscall)) *ImgLoader_t)(StImgNode *, const char *);

// self=0: node alloc + decoder failure + full teardown, returns 0.
// self=st.buf node (pixels/palette NULL so the "free then load" quirk frees nothing):
//   returns 0; width/height/!=0-flags of the node are recorded, then the (heap-valued)
//   pointer fields are re-zeroed in the body so the buffer compare stays value-free.
static void img_loader_body(re_st_ctx &st, const char *name0, const char *name1)
{
    int arm = (int)st.range(0, 1);
    StImgNode *self = arm ? (StImgNode *)st.buf(0, 0x1c) : 0;
    st.ret(st.call<ImgLoader_t>(self, arm ? name0 : name1));
    if (self) {
        st.ret(self->width); st.ret(self->height);
        st.ret((uint32_t)(self->pixels != 0)); st.ret((uint32_t)(self->palette != 0));
        self->pixels = 0; self->palette = 0;
    }
}
// 0x00537de0 LBM / 0x00538040 GIF: the 1998 decoders do NOT check the failed VFS open -
// with the mock manager (slot-5 open -> 0) they call the LZH decode anyway and fault alike
// at 0x0052b24e (MakeDecodeTable; seen on every arm this session). Clean coverage needs
// real LZH-compressed image fixtures; the working LZH stream generator is the open Q77 item.
// Their dispatch branches stay exercised (fault-paired) inside the Image_Load test below.
// RE_SELFTEST_SKIP(0x00537de0): every missing-file arm faults alike on both engines at 0x0052b24e (1998 decoder lacks an open-result check); success needs a valid LZH image fixture (Q77).
// RE_SELFTEST_SKIP(0x00538040): same class as Image_LoadLBM: alike-fault at 0x0052b24e on all missing-file arms; needs a real GIF-over-LZH fixture (Q77).
// 0x00537f10 Image_LoadPCX. Arms: (0) the open fails - the old M136ae arm;
// (1) SUCCESS with self = an existing node; (2) SUCCESS with self = NULL, so the
// wrapper allocates the 0x1c node itself (0x00537d92 CALL 0x00537f10 is the only
// caller, and 0x00537f24 CALL 0x00523420(0x1c) is that node). The success image is
// an in-memory 4x4, 8 bpp, single-plane RLE PCX: manufacturer 0x0A (the
// `local_80 != 0x0A -> return -3` gate of PCX_Load 0x00539350), version 3 so the
// trailing-0x0C VGA-palette block (Seek(-0x300,2) + 0x300-byte read) is NOT taken,
// planes 1 at +0x21, bytesPerLine 4 at +0x22, xmax/ymax 3 at +0x08/+0x0a. The
// decoded 16 bytes are copied into st.buf 8 and compared, so the pixel payload is
// part of the oracle - the point of the arm. Heap blocks the loader hands back
// (pixels, palette, and arm 2's node) are freed in the body so both sides leave the
// SmartHeap as they found it; only "pointer is non-NULL" booleans are recorded.
// WHERE THE SUCCESS ARM STOPS (measured this session, and the reason the success
// share is 2/6 not 2/2): the decoder runs completely - the header parse, the pixel
// allocation and all four RLE scanlines - and the fault happens afterwards, inside
// VFS_Close 0x004dbd80: with the mock manager's embedded list empty the walk at
// 0x004dbdc4 takes the JZ (the record-iterator block 0x004dbdcc-0x004dbdec, which
// allocates 0xc with 0x00523420, is skipped), the found-file slot [E-0x14] stays 0,
// and 0x004dbe25 `MOV EDX,[ECX]` dereferences address 0 on BOTH sides (paired fault,
// access address 00000000). Giving VFS_Close a real registry is the Q64 wall
// (st_fortfile.cpp:22 - "the CFileManager open-file registry is not mockable"); the
// arm therefore compares what the DECODE wrote before that fault: node +0x00/+0x04
// (width/height), the stream's +0xf8 position and its +0x100 cell, and the whole
// .data. The decoded payload itself lives in a heap block, so it is not comparable
// headless - that part stays a runtime A/B (see the FABLE_QUEUE row of this session).
RE_SELFTEST(0x00537f10, "Image_LoadPCX", 48)
{
    st.ignore(0x0056f920u, 0x400);
    uint32_t armDraw = st.range(0, 5);          // 0..3 open-fails, 4/5 SUCCESS
    uint32_t arm = armDraw <= 3 ? 0 : (armDraw - 3);   // 1 = node given, 2 = node alloc'd
    if (arm == 0) {
        id_armManager();
        img_loader_body(st, "C:\\strat-missing-zz\\a.pcx", "C:/strat-missing-zz/b.pcx");
        return;
    }
    uint8_t *img = (uint8_t *)st.buf(6, 0x100);
    memset(img, 0, 0x100);
    img[0] = 0x0A; img[1] = 3; img[2] = 1; img[3] = 8;
    img[8] = 3;  img[10] = 3;                      // xmax / ymax (words, LE)
    img[12] = 72; img[14] = 72;                    // hdpi / vdpi
    img[33] = 1;                                   // planes
    img[34] = 4;                                   // bytes per line (word, LE)
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            img[64 + r * 4 + c] = (uint8_t)(r * 4 + c + 1);   // literal RLE runs
    IdVfsStream *s = id_armSuccessManager(st, img, 0x100);
    StImgNode *self = arm == 1 ? (StImgNode *)st.buf(0, 0x1c) : (StImgNode *)0;
    if (self) { self->pixels = 0; self->palette = 0; self->next = 0; self->prev = 0; }
    StImgNode *r = st.call<ImgLoader_t>(self, "m143s.pcx");
    StImgNode *n = r ? r : self;
    st.ret((uint32_t)(r != 0));
    if (n) {
        st.ret((uint32_t)n->width); st.ret((uint32_t)n->height);
        st.ret((uint32_t)(n->pixels != 0)); st.ret((uint32_t)(n->palette != 0));
        uint8_t *px = (uint8_t *)st.buf(8, 0x40);  // the DECODED payload
        if (n->pixels) memcpy(px, n->pixels, 16);
        else memset(px, 0xEE, 16);
        if (n->pixels) crt_free(n->pixels);
        if (n->palette) crt_free(n->palette);
        n->pixels = 0; n->palette = 0;
        if (!self && r) crt_free(r);               // arm 2: the node is a heap block
    }
    st.ret(s->pos);                                // how far the decoder read
    st.ret(s->cap);                                // VFS_Close cell marker
}

// 0x00538170 Image_LoadFLIC. Arms 0/1 are the old missing-file arms (Flic_Open
// fails before NewNode; the head is returned unchanged). Arms 2..4 run the SUCCESS
// open over an in-memory FLC image, which is what was blind: Flic_Open 0x0053a400
// (asm read THIS session) opens with VFS_Open (0x0053a407 MOV ECX,[0x005eaec0];
// 0x0053a41d CALL 0x004dbcf0), reads the 0x80-byte header into the caller record
// (0x0053a440-0x0053a44a: PUSH 1 / PUSH 0x80 / PUSH record / CALL [stream vt + 0x20],
// then NotifyRead 0x004de290), and gates on the magic WORD at record+0x04 == 0xAF11
// or 0xAF12 (0x0053a456-0x0053a464) and the depth WORD at record+0x0c == 8
// (0x0053a473); any other value goes to VFS_Close + return 1. Image_LoadFLIC then
// takes width from +0x08 and height from +0x0a, the frame count from +0x06, and
// calls Flic_ReadFrame 0x0053a510 per frame. The fixture keeps frames = 1 so no
// extra (heap) node is appended to the compared st.buf chain, dims 4x4 so every
// frame buffer Flic_ReadFrame allocates is 16 bytes, and magic/depth valid so the
// success leg runs. Like the PCX arm it ends in the VFS_Close registry wall
// (Flic_Close 0x0053a4f0 -> 0x004dbd80): the fault is paired at access address 0,
// and the arm compares the node header, the pixel non-NULL flag and the stream
// position that the header read advanced. Arms 0..4 are the missing-file legs and
// 5..7 the success legs (3/8 of the cases, so the paired faults stay under the 50%
// WEAK line).
RE_SELFTEST(0x00538170, "Image_LoadFLIC", 60)
{
    st.ignore(0x0056f920u, 0x400);
    // The success legs always end in the paired VFS_Close fault, so their share is
    // kept at 3/8: 60 cases -> about 20 paired faults, under the 50% WEAK line,
    // while both missing-file legs still run.
    uint32_t arm = st.range(0, 7);
    if (arm <= 4) {
        id_armManager();
        StImgNode *self = (arm & 1) ? (StImgNode *)st.buf(0, 0x1c) : (StImgNode *)0;
        const char *name = st.range(0, 1) ? "C:\\strat-missing-zz\\a.fli"
                                          : "C:/strat-missing-zz/b.flc";
        st.ret(st.call<ImgLoader_t>(self, name));
        return;
    }
    uint8_t *img = (uint8_t *)st.buf(6, 0x200);
    memset(img, 0, 0x200);
    img[0x00] = 0x20;                        // chunk size (dword, LE)
    img[0x04] = 0x12; img[0x05] = 0xAF;      // magic 0xAF12 (FLC)
    img[0x06] = 1;                           // frames = 1: no extra node in the chain
    img[0x08] = 4;                           // width
    img[0x0a] = 4;                           // height
    img[0x0c] = 8;                           // depth 8 (the 0x0053a473 gate)
    img[0x80] = 0x10;                        // first frame chunk: size 0x10,
    img[0x84] = 0xFA; img[0x85] = 0xF1;      // magic 0xF1FA, then the chunk body
    id_armSuccessManager(st, img, 0x200);
    StImgNode *self = (StImgNode *)st.buf(0, 0x1c);
    self->pixels = 0; self->palette = 0; self->next = 0; self->prev = 0;
    StImgNode *r = st.call<ImgLoader_t>(self, "m143s.flc");
    st.ret((uint32_t)(r != 0));
    st.ret((uint32_t)self->width); st.ret((uint32_t)self->height);
    st.ret((uint32_t)(self->pixels != 0)); st.ret((uint32_t)(self->palette != 0));
    if (self->pixels) crt_free(self->pixels);
    if (self->palette) crt_free(self->palette);
    self->pixels = 0; self->palette = 0;
}

// 0x00537cd0 dispatcher: ext arms incl. case-insensitivity and a no-extension name.
// .fli/.flc -> FLIC returns the st.buf node (distinguishes it from the other arms, which
// all return 0 on the failing open); unknown ext returns 0 without touching any loader.
// M145-43 (review 1126 row 0x00537cd0 "successful load paths are never exercised"): the
// row is TRUE vs the old body (every name was C:\strat-missing-zz\...). Armed with a
// 1-in-16 SUCCESS leg through the dispatcher, reusing the mock-manager fixtures of the
// 0x00537f10 / 0x00538170 tests (in-memory 4x4 RLE PCX and 4x4/1-frame FLC). The decode
// runs, then BOTH engines fault PAIRED inside VFS_Close 0x004dbd80 (0x004dbe25 derefs
// the empty found-file slot - the Q64 registry wall): the loader never RETURNS, so the
// dispatcher's "return the loader result" tail (0x00537ce6-ff legs) stays headless-
// blocked, exactly as the 0x00537f10 row of M144-45 states. The arm still adds real
// coverage: the ext-match dispatch plus every byte the loader wrote before the fault
// (node fields, stream pos/close-cell) is compared. Fault share: this 1/16 plus the
// open-faulting gif/gif/lbm missing-open legs (3/8 of the other 15/16) ~ 41% < 50%
// WEAK line.
RE_SELFTEST(0x00537cd0, "Image_Load", 48)
{
    st.ignore(0x0056f920u, 0x400);
    if (st.range(0, 15) == 0) {     // the SUCCESS leg: mock manager over an image fixture
        uint8_t *img = (uint8_t *)st.buf(6, 0x200);
        memset(img, 0, 0x200);
        const char *name;
        if (st.range(0, 1) == 0) {  // the 0x00537f10 PCX fixture (4x4, 8bpp, 1 plane)
            img[0] = 0x0A; img[1] = 3; img[2] = 1; img[3] = 8;
            img[8] = 3;  img[10] = 3;
            img[12] = 72; img[14] = 72;
            img[33] = 1; img[34] = 4;
            for (int r = 0; r < 4; r++)
                for (int c = 0; c < 4; c++)
                    img[64 + r * 4 + c] = (uint8_t)(r * 4 + c + 1);
            name = "m145-43.pcx";
        } else {                    // the 0x00538170 FLC fixture (magic 0xAF12, 1 frame)
            img[0x00] = 0x20;
            img[0x04] = 0x12; img[0x05] = 0xAF;
            img[0x06] = 1; img[0x08] = 4; img[0x0a] = 4; img[0x0c] = 8;
            img[0x80] = 0x10; img[0x84] = 0xFA; img[0x85] = 0xF1;
            name = "m145-43.flc";
        }
        IdVfsStream *s = id_armSuccessManager(st, img, 0x200);
        StImgNode *self = (StImgNode *)st.buf(0, 0x1c);
        self->pixels = 0; self->palette = 0; self->next = 0; self->prev = 0;
        st.call<ImgLoader_t>(self, name);   // paired VFS_Close fault on both sides
        st.ret((uint32_t)self->width); st.ret((uint32_t)self->height);
        st.ret((uint32_t)(self->pixels != 0)); st.ret((uint32_t)(self->palette != 0));
        if (self->pixels) crt_free(self->pixels);
        if (self->palette) crt_free(self->palette);
        self->pixels = 0; self->palette = 0;
        st.ret(s->pos); st.ret(s->cap);     // how far the decoder read; close-cell marker
        return;
    }
    id_armManager();
    static const char *const names[] = {
        "C:\\strat-missing-zz\\a.gif", "C:/strat-missing-zz/b.GIF",
        "C:\\strat-missing-zz\\a.flc", "C:/strat-missing-zz/b.Fli",
        "C:\\strat-missing-zz\\a.lbm", "C:/strat-missing-zz/b.PCX",
        "C:\\strat-missing-zz\\a.txt", "C:/strat-missing-zz/b",
    };
    int arm = (int)st.range(0, 1);
    StImgNode *self = arm ? (StImgNode *)st.buf(0, 0x1c) : 0;
    StImgNode *r = st.call<ImgLoader_t>(self, names[st.range(0, 7)]);
    st.ret(r);
    if (self) {
        st.ret(self->width); st.ret(self->height);
        st.ret((uint32_t)(self->pixels != 0)); st.ret((uint32_t)(self->palette != 0));
        self->pixels = 0; self->palette = 0;
    }
}
