// Rebuilt from strat.exe v1.00: image-format dispatcher and per-format "image node" loaders
// (original source: C:\strat\strat\image\ - dispatcher file unknown).
//
// An image node is a 0x1c-byte record allocated with Mem_Alloc (0x00523420):
//   +0x00 width   +0x04 height   +0x08 (unused, zeroed)   +0x0c palette ptr   +0x10 pixel ptr
//   +0x14 next    +0x18 prev     (doubly linked list; FLIC files produce one node per frame)
// All functions here are __thiscall with ECX = existing node/list head (or NULL) and one stack
// argument (filename), RET 4.
//
//   0x00537cd0 Image_Load        dispatcher by extension, RET 4
//   0x00537de0 Image_LoadLBM     LBM_Load (0x00538340) wrapper, RET 4
//   0x00537f10 Image_LoadPCX     PCX_Load (0x00539350) wrapper, RET 4
//   0x00538040 Image_LoadGIF     Gif_Load (0x00539a10) wrapper, RET 4
//   0x00538170 Image_LoadFLIC    Flic_Open/ReadFrame/Close (0x0053a400/510/4f0) multi-frame, RET 4
//
// Loaders are called through their ORIGINAL addresses so STRAT_RE_DISABLE keeps working.
#include "../core/re.h"
#include "strat.h"
#include "image_flic.h"
#include <string.h>

namespace {

struct ImageNode {
    int       width;    // +0x00
    int       height;   // +0x04
    int       unused08; // +0x08
    uint8_t  *palette;  // +0x0c
    uint8_t  *pixels;   // +0x10
    ImageNode *next;    // +0x14
    ImageNode *prev;    // +0x18
};
static_assert(sizeof(ImageNode) == 0x1c, "ImageNode must be 0x1c bytes");

typedef int(__cdecl *ImgLoaderFn)(const char *filename, uint8_t **out_pixels, uint8_t **out_palette,
                                  int *out_width, int *out_height);
// 0x00476f70: image node destructor, __thiscall(this, flags) RET 4 (flags bit0 = free memory).
typedef void *(__thiscall *NodeDtorFn)(ImageNode *self, int flags);
#define Node_Dtor RE_FUNC(NodeDtorFn, 0x00476f70)
// 0x0052a470: CRT case-insensitive compare (the game's own), cdecl.
// H1 session 184: Game_StrICmp renamed to the canonical CRT_stricmp used by the other
// files; body inlined so the macro text is identical everywhere (StrICmpFn kept, unused).
typedef int(__cdecl *StrICmpFn)(const char *a, const char *b);
#define CRT_stricmp crt_stricmp  // M124i bridge (was RE_FUNC at 0x0052a470)
// 0x00528f70: CRT _splitpath, cdecl(path, drive, dir, fname, ext).
typedef void(__cdecl *SplitPathFn)(const char *path, char *drive, char *dir, char *fname, char *ext);
#define CRT_splitpath crt_splitpath  // M124i bridge (was RE_FUNC at 0x00528f70)
// 0x004de290: CVirtualFile notify-read-callbacks, __fastcall ECX=file EDX=bytesRead, plain RET
// (same define pattern as font.cpp/msound.h/screens.cpp).
#define CVirtualFile_NotifyReadCallbacks RE_FUNC(void (__fastcall *)(void *, int32_t), 0x004de290)

typedef int(__cdecl *FlicOpenFn)(const char *, void **, FlicHeader *);
#define Orig_FlicOpen RE_FUNC(FlicOpenFn, 0x0053a400)
typedef int(__cdecl *FlicReadFrameFn)(void *, FlicHeader, const uint8_t *, const uint8_t *, uint8_t **, uint8_t **);
#define Orig_FlicReadFrame RE_FUNC(FlicReadFrameFn, 0x0053a510)
typedef int(__cdecl *FlicCloseFn)(void *);
#define Orig_FlicClose RE_FUNC(FlicCloseFn, 0x0053a4f0)

ImageNode *NewNode()
{
    ImageNode *n = (ImageNode *)Mem_Alloc(0x1c);
    if (n) { // asm order: +8,+c,+10,+18,+14,+4,+0
        n->unused08 = 0; n->palette = 0; n->pixels = 0; n->prev = 0; n->next = 0; n->height = 0; n->width = 0;
    }
    return n;
}

// Shared body of the three identical single-image wrappers.
ImageNode *LoadSingle(ImageNode *self, const char *filename, uintptr_t loader)
{
    ImageNode *node = self;
    if (!node) {
        node = NewNode();
        if (!node) return 0;
    }
    // quirk: existing buffers are freed but the pointers are NOT cleared before loading
    if (node->pixels) Mem_Free(node->pixels);
    if (node->palette) Mem_Free(node->palette);
    // RE_FN_VAR, not RE_FUNC: `loader` is a function-pointer variable, not an original VA
    // (M127b: RE_FUNC's address argument resolves by name in the standalone build).
    int rc = RE_FN_VAR(ImgLoaderFn, loader)(filename, &node->pixels, &node->palette, &node->width, &node->height);
    if (rc == 0) return node;
    if (!self && node) { // failed on a node we allocated: tear it down
        if (node->pixels) Mem_Free(node->pixels);
        if (node->palette) Mem_Free(node->palette);
        node->pixels = 0; node->palette = 0; node->height = 0; node->width = 0;
        if (node->next) {
            node->next->prev = 0;
            if (node->next) Node_Dtor(node->next, 1);
        }
        if (node->prev) {
            node->prev->next = 0;
            if (node->prev) Node_Dtor(node->prev, 1);
        }
        Mem_Free(node);
    }
    return 0;
}

// 0x00537de0 __thiscall RET 4: LBM loader wrapper. Returns node, or 0 on failure.
ImageNode *__thiscall Image_LoadLBM(ImageNode *self, const char *filename)
{
    return LoadSingle(self, filename, (uintptr_t)RE_FUNC(void *, 0x00538340));
}
// 0x00537f10 __thiscall RET 4: PCX loader wrapper.
ImageNode *__thiscall Image_LoadPCX(ImageNode *self, const char *filename)
{
    return LoadSingle(self, filename, (uintptr_t)RE_FUNC(void *, 0x00539350));
}
// 0x00538040 __thiscall RET 4: GIF loader wrapper.
ImageNode *__thiscall Image_LoadGIF(ImageNode *self, const char *filename)
{
    return LoadSingle(self, filename, (uintptr_t)RE_FUNC(void *, 0x00539a10));
}

void AppendNode(ImageNode *&head, ImageNode *node)
{
    if (!head) { head = node; return; }
    ImageNode *tail = head;
    while (tail->next) tail = tail->next;
    tail->next = node;
    node->prev = tail;
}

// 0x00538170 __thiscall RET 4: FLIC loader, one node per frame appended to the list `self`.
// Returns the list head (self if non-NULL). On Flic_Open failure returns self unchanged; on
// allocation failure returns 0 for the first node or the head so far (stream is leaked, as in
// the original).
ImageNode *__thiscall Image_LoadFLIC(ImageNode *self, const char *filename)
{
    void *stream;
    FlicHeader hdr;
    ImageNode *head = self;
    if (Orig_FlicOpen(filename, &stream, &hdr) != 0) return head;

    ImageNode *node = NewNode();
    if (!node) return 0;
    Orig_FlicReadFrame(stream, hdr, 0, 0, &node->pixels, &node->palette);
    node->width = hdr.width;
    node->height = hdr.height;
    AppendNode(head, node);
    ImageNode *cur = node;
    for (int i = 1; i < (int)hdr.frames; i++) {
        ImageNode *n = NewNode();
        if (!n) return head;
        n->width = hdr.width;
        n->height = hdr.height;
        Orig_FlicReadFrame(stream, hdr, cur->pixels, cur->palette, &n->pixels, &n->palette);
        AppendNode(head, n);
        cur = n;
    }
    Orig_FlicClose(stream);
    return head;
}

// 0x00537cd0 __thiscall RET 4: dispatch by file extension (case-insensitive via the game's
// 0x0052a470; extension taken from the game's _splitpath incl. the dot).
// .gif -> GIF, .flc -> FLIC, .lbm -> LBM, .pcx -> PCX, .fli -> FLIC; anything else returns 0.
ImageNode *__thiscall Image_Load(ImageNode *self, const char *filename)
{
    // original frame: ext buffer at +0, drive/dir/fname all share the buffer at +8
    char buf[0x108];
    CRT_splitpath(filename, buf + 8, buf + 8, buf + 8, buf);
    if (CRT_stricmp(buf, ".gif") == 0) return RE_FUNC(ImageNode *(__thiscall *)(ImageNode *, const char *), 0x00538040)(self, filename);
    if (CRT_stricmp(buf, ".flc") == 0) return RE_FUNC(ImageNode *(__thiscall *)(ImageNode *, const char *), 0x00538170)(self, filename);
    if (CRT_stricmp(buf, ".lbm") == 0) return RE_FUNC(ImageNode *(__thiscall *)(ImageNode *, const char *), 0x00537de0)(self, filename);
    if (CRT_stricmp(buf, ".pcx") == 0) return RE_FUNC(ImageNode *(__thiscall *)(ImageNode *, const char *), 0x00537f10)(self, filename);
    if (CRT_stricmp(buf, ".fli") == 0) return RE_FUNC(ImageNode *(__thiscall *)(ImageNode *, const char *), 0x00538170)(self, filename);
    return 0;
}

// ---- stream byte helpers (P111a; these two ARE __cdecl, unlike the loaders above) ----

// Virtual Read on the CVirtualFile/stream object: vtable slot +0x20 (index 8),
// (this, buf, elemSize, count) -> count actually read.
typedef size_t (__attribute__((thiscall)) *StreamReadFn)(void *thisPtr, void *buf, size_t elemSize, size_t count);

// 0x00539540: __cdecl(void *stream), RET 0.
// Reads a 16-bit little-endian integer via vtable[8] (+0x20) into the stack slot of `stream`
// and notifies read callbacks on the stream.
uint16_t __cdecl ImageStream_ReadUInt16LE(void *stream)
{
    // 0x00539541: MOV ESI, [ESP+0x8]
    void *s = stream;
    // 0x00539545-0x00539552: LEA ECX, [ESP+0xc] reuses the `stream` argument slot on the stack as the destination buffer
    void **vtable = *(void ***)s;
    StreamReadFn readFn = (StreamReadFn)vtable[8];
    size_t countRead = readFn(s, &stream, 2, 1);
    // 0x00539555-0x00539559: MOV EDX, EAX; MOV ECX, ESI; CALL 0x004de290
    CVirtualFile_NotifyReadCallbacks(s, countRead);
    // 0x0053955e: MOV AX, word ptr [ESP+0x8]
    return (uint16_t)(uintptr_t)stream;
}

// 0x00539570: __cdecl(void *buffer, size_t count, void *stream), RET 0.
// Reads `count` bytes into `buffer` via vtable[8] (+0x20) and notifies read callbacks on the stream.
void __cdecl ImageStream_ReadBytes(void *buffer, size_t count, void *stream)
{
    // 0x00539570-0x00539585: call vtable[8](stream, buffer, 1, count)
    void **vtable = *(void ***)stream;
    StreamReadFn readFn = (StreamReadFn)vtable[8];
    size_t countRead = readFn(stream, buffer, 1, count);
    // 0x00539588-0x0053958c: MOV EDX, EAX; MOV ECX, ESI; CALL 0x004de290
    CVirtualFile_NotifyReadCallbacks(stream, countRead);
}

} // namespace

RE_REPLACE(0x00537cd0, Image_Load, "image");
RE_REPLACE(0x00537de0, Image_LoadLBM, "image");
RE_REPLACE(0x00537f10, Image_LoadPCX, "image");
RE_REPLACE(0x00538040, Image_LoadGIF, "image");
RE_REPLACE(0x00538170, Image_LoadFLIC, "image");
RE_REPLACE_SIG(0x00539540, ImageStream_ReadUInt16LE, "src/game/image_dispatch.cpp", "568b742408")
RE_REPLACE_SIG(0x00539570, ImageStream_ReadBytes, "src/game/image_dispatch.cpp", "8b4c24088b")
