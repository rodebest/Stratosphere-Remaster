// Differential self-tests for the model manager (src/game/modelmgr.cpp). See src/core/selftest.h.
// Raw st.buf() structs: CDynArray = pData +0x00, nCount +0x04, nElemSize +0x08
// (asm 0x004ce795-0x004ce7a3, 0x004cead6-0x004ceae5). Modelmgr: directory +0x04,
// entries +0x90 (modelmgr.h:108-118, re-read from asm above).
#include "../core/selftest.h"
#include <string.h>

typedef int32_t (__attribute__((thiscall)) *SetDir_t)(void *, const char *);
// 0x004ce360: thiscall(self, dir), RET 4. NULL or empty dir -> byte 0 at self+0x04
// (0x004ce39a) and return 1; else SCASB strlen + REP MOVSD/MOVSB copies
// strlen+1 bytes (NUL included) to self+0x04 with NO bounds check
// (0x004ce36f-0x004ce392). EAX=1 on both paths (0x004ce38a / 0x004ce39e).
RE_SELFTEST(0x004ce360, "Modelmgr_SetDirectory", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x98);   // sizeof(Modelmgr); writes +0x04..
    st.fill(self, 0x98);
    char *dir = (char *)st.buf(1, 0x40);
    st.fill(dir, 0x40);
    const char *arg;
    uint32_t pick = st.range(0, 3);
    if (pick == 0) {
        arg = NULL;
    } else if (pick == 1) {
        dir[0] = 0;                                // empty -> clears byte +0x04
        arg = dir;
    } else {
        dir[st.range(0, 0x1f)] = 0;                // <= 0x1f chars + NUL: stays in self
        arg = dir;
    }
    st.ret(st.call<SetDir_t>(self, arg));
}

typedef int32_t (__attribute__((fastcall)) *SetAt_t)(void *, int32_t, const void *);
// 0x004ce780: fastcall(ECX = CDynArray*, EDX = index, stack src), RET 4.
// self NULL -> 0 (0x004ce786). index < 0 -> index = nCount-1 (0x004ce791-4);
// index >= nCount -> 0 (0x004ce7c2). Else copies nElemSize (arr+8) bytes from src
// to pData + index*stride with REP MOVSD/MOVSB (0x004ce795-0x004ce7b6), returns 1.
// stride may be 0 (both REP loops then copy nothing); pData is never NULL-checked
// in the original, so always point it at a real buffer here.
RE_SELFTEST(0x004ce780, "Modelmgr_SetAt", 500)
{
    uint8_t *arr = (uint8_t *)st.buf(0, 12);
    uint8_t *data = (uint8_t *)st.buf(1, 0x100);
    st.fill(data, 0x100);
    uint8_t *srcp = (uint8_t *)st.buf(2, 0x40);
    st.fill(srcp, 0x40);
    *(uint32_t *)(arr + 0x00) = (uint32_t)(uintptr_t)data;
    int32_t nCount = (int32_t)st.range(0, 8);
    int32_t stride = (int32_t)st.range(0, 0x10);
    *(int32_t *)(arr + 0x04) = nCount;
    *(int32_t *)(arr + 0x08) = stride;
    int32_t index;
    if (st.range(0, 2) == 0)
        index = -(int32_t)st.range(0, 5);                     // negative wraps
    else
        index = (int32_t)st.range(0, (uint32_t)nCount + 1) - 1; // -1..nCount: in- and out-of-range
    void *self = st.range(0, 7) == 0 ? NULL : (void *)arr;
    st.ret(st.call<SetAt_t>(self, index, srcp));
}

typedef void *(__attribute__((thiscall)) *GetModel_t)(void *, int32_t);
// 0x004ceac0: thiscall(self, index), RET 4. index < 0 -> 0 (0x004ceac6);
// arr = self+0x90, NULL -> 0 (0x004ceace); index >= arr nCount (+4) -> 0
// (0x004cead6); entry = pData + index*stride (+8) (0x004ceadf-0x004ceae5);
// entry == 0 -> 0 (0x004ceae7, tests the ADDRESS); else return *(entry + 0x30).
RE_SELFTEST(0x004ceac0, "Modelmgr_GetModel", 500)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x98);
    st.fill(self, 0x98);
    uint8_t *arr = (uint8_t *)st.buf(1, 12);
    uint8_t *data = (uint8_t *)st.buf(2, 0x100);   // entry+0x30 stays inside
    st.fill(data, 0x100);
    *(uint32_t *)(arr + 0x00) = (uint32_t)(uintptr_t)data;
    int32_t nCount = (int32_t)st.range(0, 8);
    int32_t stride = (int32_t)st.range(1, 0x10);   // stride >= 1: in-range idx*stride < 0x90
    *(int32_t *)(arr + 0x04) = nCount;
    *(int32_t *)(arr + 0x08) = stride;
    // entries pointer: usually the array, sometimes NULL (0x004ceace path)
    *(void **)(self + 0x90) = st.range(0, 5) == 0 ? NULL : (void *)arr;
    int32_t index = (int32_t)st.range(0, (uint32_t)nCount + 3) - 3; // -3..nCount: all three fails
    st.ret(st.call<GetModel_t>(self, index));
}

typedef int32_t (__attribute__((fastcall)) *BuildCacheName_t)(const float *, char *, int32_t);
// 0x004ceff0 Modelmgr_BuildCacheName: fastcall(ECX = float matrix[16], EDX = out char[64],
// stack: mode, RET 4 @0x004cf1ca). asm read 2026-11-14 (decomp line 267766): v1/v2 =
// CALL 0x005283d0 (__ftol, FISTP with the CW forced to TRUNCATE) of m[12] (0x004ceff8)
// and m[14] (0x004cf005), v3 = __ftol at 0x004cf08c of the 80-bit FABS/FADDP sum of
// |m[8]|..|m[0]| (0x004cf00f..0x004cf05d, no FSTP anywhere) scaled by FMUL dword 8.0
// while sum < 10.0 (FCOM/TEST AH,0x1) and sum != 0.0 (TEST AH,0x40); then three
// CRT_itoa radix 16 (0x005373c0), PadOrTruncateHex and CRT_sprintf "%s%s.p%s"/"%s%s.m%s".
// This catches both H3 deviations: the old `double` sum (53-bit rounding of every
// partial) and the old bare (int) casts (nearest-even, differs on every fractional
// m[12]/m[14]). Exponents are pinned to 0x70..0x82 so there is no inf/NaN (the scaling
// loop then always ends) and m[12]/m[14] fall in +/-16 with fractions.
RE_SELFTEST(0x004ceff0, "Modelmgr_BuildCacheName", 300)
{
    float *m = (float *)st.buf(0, 0x40);
    for (int i = 0; i < 16; ++i) {
        uint32_t bits = st.rand() & 0x807fffffu;             // sign + mantissa only
        bits |= st.range(0x70, 0x82) << 23;                  // |value| ~ 3e-5 .. 16
        memcpy(m + i, &bits, 4);
    }
    char *out = (char *)st.buf(1, 64);
    st.ret(st.call<BuildCacheName_t>(m, out, (int32_t)st.range(0, 1)));
}

typedef int32_t (__attribute__((thiscall)) *FindIndex_t)(void *, const char *, int32_t);
// 0x004ce830 Modelmgr_FindIndex (asm dump this session): thiscall(self, name
// [E+4], id [E+8]), RET 8. arr = self+0x90 (0x004ce836); NULL -> EBX=0 -> -1
// (0x004ce83e/45/4b, OR EAX,0xffffffff exits at 0x004ce88d/0x004ce8a0).
// Entry = pData + i*stride (IMUL 0x004ce86c); index >= nCount gives entry 0
// (0x004ce8aa-0x004ce8af, XOR EAX,EAX - the CMP at 0x004ce871 then reads
// [0x20]: only reachable via that quirk, armed below with a NULL pData).
// Match = CMP [entry+0x20],id (0x004ce871) then CALL 0x0052a470 (CRT stricmp,
// same thunk both sides) over (entry, name); on 0 return i. The data buffer
// is tail-zeroed at +0x180 so any stricmp run stops inside the slot. The
// NULL-name arm is paired with pinning every id so no id can match (the
// stricmp CALL must not be reached with a NULL arg1).
RE_SELFTEST(0x004ce830, "Modelmgr_FindIndex", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x98);
    memset(self, 0, 0x98);
    uint8_t *arr = (uint8_t *)st.buf(1, 12);
    uint8_t *data = (uint8_t *)st.buf(2, 0x200);
    st.fill(data, 0x200);
    memset(data + 0x180, 0, 0x80);                       // stricmp always stops
    int32_t nCount = (int32_t)st.range(0, 6);
    int32_t stride = (int32_t)st.range(0, 4) == 0 ? 0 : (int32_t)st.range(0x24, 0x29);
    uint32_t pick = st.range(0, 5);
    *(uint32_t *)(arr + 0x00) = (pick == 5) ? 0u : (uint32_t)(uintptr_t)data;
    *(int32_t *)(arr + 0x04) = nCount;
    *(int32_t *)(arr + 0x08) = stride;
    *(void **)(self + 0x90) = st.range(0, 5) == 0 ? NULL : (void *)arr;
    int32_t hitIdx = (int32_t)st.range(0, (uint32_t)nCount + 1);  // == nCount: miss
    int32_t hitId  = (int32_t)st.range(0, 300) + 100;
    if (hitIdx < nCount && stride >= 0x24)
        *(int32_t *)(data + (uint32_t)hitIdx * (uint32_t)stride + 0x20) = (uint32_t)hitId;
    char name[8];
    static const char kBase[5] = { 'M', 'o', 'd', 'x', '\0' };
    for (int i = 0; i < 4; ++i) {
        char c = kBase[i];
        if (st.range(0, 1)) c = (c <= 'Z') ? (char)(c + 32) : (char)(c - 32);
        name[i] = c;
    }
    name[4] = 0;
    if (hitIdx < nCount && stride >= 0x24 && st.range(0, 3) != 0)
        memcpy(data + (uint32_t)hitIdx * (uint32_t)stride, name, 5);
    if (st.range(0, 3) == 0) name[st.range(0, 4)] = 0;   // truncate / empty arms
    int32_t argId = (st.range(0, 1) && hitIdx < nCount) ? hitId
                                                        : (int32_t)st.range(500, 600);
    const char *argName = name;
    if (st.range(0, 5) == 0) {
        // no-name arm: the stricmp CALL may only run with a valid entry, so
        // pin all ids far from any argId and use an out-of-band id.
        argName = NULL;
        argId = -12345;
        for (int32_t i = 0; i < nCount && stride >= 0x24; ++i)
            *(uint32_t *)(data + (uint32_t)i * (uint32_t)stride + 0x20) = 0x7f1e0000u + (uint32_t)i;
        if (hitIdx < nCount && stride >= 0x24)
            *(uint32_t *)(data + (uint32_t)hitIdx * (uint32_t)stride + 0x20) = 0x7f1e0000u + (uint32_t)hitIdx;
    }
    st.ret(st.call<FindIndex_t>(self, argName, argId));
}

// mock COM instance for the +0xd8 release: CALL [vtbl] with PUSH 1 and no
// ADD ESP -> thiscall, one stack arg (callee RET 4), ECX = instance.
static uint32_t g_stMmReleaseHits = 0;
static uint32_t __attribute__((thiscall)) st_mm_release0(void *, uint32_t)
{ ++g_stMmReleaseHits; return 1; }

typedef void *(__attribute__((thiscall)) *FreeSub_t)(void *, uint32_t);
// 0x004ce7d0 Modelmgr_FreeSubObject (asm dump this session): thiscall(ECX =
// record >= 0xf8 bytes), stack flags BYTE [E+4] (MOV AL at 0x004ce808),
// RET 4. If [rec+0xd8] != 0: ECX = instance, CALL [[instance]] with PUSH 1
// (0x004ce7d3-0x004ce7e1, vtable slot 0 = the stub above), then rec+0xd8 = 0
// (0x004ce7e9). CRT free (CALL 0x00523220, same thunk both sides) of rec+0xec
// (0x004ce7f4) and rec+0xf4 (0x004ce803) - fields NOT cleared; when AL & 1
// (0x004ce80f) free(rec) itself (0x00523220 at 0x004ce814). EAX = rec.
// Fixture: flags&1 == 0 -> rec is an st.buf record (heap free of an st.buf
// address would corrupt the pool - repo rule); flags&1 == 1 -> rec is a real
// crt_malloc block so the self-free is faithful, and only the EAX == rec bool
// is checked afterwards (the block is freed; reading it would be use-after-
// free). The +0xd8 mock instance is always an st.buf object with a mock
// vtable; the +0xec/+0xf4 blocks are crt_malloc'ed and freed by the call in
// the free arms, NULL in the skip arm (CRT free(NULL) is safe - the original
// passes the field unchecked).
RE_SELFTEST(0x004ce7d0, "Modelmgr_FreeSubObject", 200)
{
    st.ignore(0x0056f920u, 0x400);
    uint32_t selfFlags = st.range(0, 1);
    void *rec;
    uint8_t *recBuf = NULL;
    if (selfFlags & 1) {
        rec = crt_malloc(0x100);                          // self-free arm
        recBuf = (uint8_t *)rec;
    } else {
        recBuf = (uint8_t *)st.buf(0, 0x100);
        memset(recBuf, 0, 0x100);
        rec = recBuf;
    }
    memset(recBuf + 0xd8, 0, 0x20);
    uint8_t *vt = (uint8_t *)st.buf(1, 8);
    memset(vt, 0, 8);
    *(void **)(vt + 0) = (void *)&st_mm_release0;
    uint8_t *inst = (uint8_t *)st.buf(2, 8);
    *(void **)(inst + 0) = vt;
    g_stMmReleaseHits = 0;
    if (st.range(0, 1))
        *(void **)(recBuf + 0xd8) = inst;                 // release arm
    void *blk1 = st.range(0, 1) ? crt_malloc(0x20) : NULL;
    void *blk2 = st.range(0, 1) ? crt_malloc(0x20) : NULL;
    *(void **)(recBuf + 0xec) = blk1;
    *(void **)(recBuf + 0xf4) = blk2;
    uint32_t flags = selfFlags | (st.rand() & 0xfffffff0u);   // bit0 follows selfFlags
    void *out = st.call<FreeSub_t>(rec, flags);
    st.ret(out == rec);                                   // EAX = rec (0x004ce81c)
    if (!(selfFlags & 1)) {
        st.ret(*(uint32_t *)(recBuf + 0xd8) == 0);        // cleared at 0x004ce7e9
        st.ret(*(void **)(recBuf + 0xec) == blk1);        // NOT cleared
        st.ret(*(void **)(recBuf + 0xf4) == blk2);
    }
    st.ret(g_stMmReleaseHits);
}

typedef uint32_t *(__attribute__((fastcall)) *GrayPal_t)(const float *,
        const float *, int32_t, float, float);
// 0x004cfe60 Modelmgr_BuildGrayPalette (asm dump this session): fastcall
// ECX = lightDir (3 floats, fields [EBP],[EBP+4],[EBP+8]), EDX = normals
// (stride 0x0c, walk starts at +8 -> first dot reads [ESI-8..ESI] after
// ADD ESI,8 at 0x004cfe9e), stack count [E+4] (JLE gate 0x004cfe99), valMin
// [E+8], valMax [E+0xc], RET 0xc. malloc(count*4) 0x004cfe74; range =
// (valMax - valMin) rounded ONCE to the arg-slot FSTP 0x004cfe95; dot =
// fabs of the FADDP-grouped sum (0x004cfea1-0x004cfec0); clamp FCOMP valMax
// unordered-true (0x004cfed0-d7); x87_ftol *255.0f [0x0053d244] via CALL
// 0x005283d0 (0x004cfee5); CMP 0xff JLE clamp (0x004cfeea); gray dword pack
// OR 0xffffff00/SHL8/OR/SHL8/OR (0x004cfefb-0c). count pinned 0..16 (a
// negative count makes LEA [EBX*4] a ~4 GB malloc - huge-fixture rule).
// Palette is heap-valued: content compared through the returned pointer, then
// freed with the shared free thunk; st.ignore the heap-residue cell.
RE_SELFTEST(0x004cfe60, "Modelmgr_BuildGrayPalette", 300)
{
    st.ignore(0x0056f920u, 0x400);
    float *ld3 = (float *)st.buf(0, 0x10);
    st.fill(ld3, 0x10);
    float *nrm = (float *)st.buf(1, 16 * 12 + 16);
    st.fill(nrm, 16 * 12 + 16);
    int32_t count = (int32_t)st.range(0, 17);
    uint32_t minB = (st.rand() & 0x807fffffu) | (st.range(0x70, 0x82) << 23);
    uint32_t maxB = (st.rand() & 0x807fffffu) | (st.range(0x70, 0x82) << 23);
    float vmin, vmax;
    memcpy(&vmin, &minB, 4);
    memcpy(&vmax, &maxB, 4);
    uint32_t *out = st.call<GrayPal_t>(ld3, nrm, count, vmin, vmax);
    if (out && count > 0)
        st.ret_bytes(out, (size_t)count * 4);
    if (out) crt_free(out);
}

typedef void *(__attribute__((thiscall)) *Init_t)(void *, uint32_t);
// 0x004ce200 Modelmgr_Init (asm dump this session): thiscall(ECX = mgr),
// stack arg [E+4] -> dword at mgr+0x00 (0x004ce20b), RET 4 (0x004ce26d).
// malloc(0x18) container header (0x004ce20d); on NULL -> mgr+0x90 = 0.
// Else malloc(0x1a0) data (0x004ce226) stored at c+0x00 (0x004ce230); on
// NULL the header is freed (CALL 0x00523220 at 0x004ce235) and mgr+0x90 = 0.
// Success path writes c+0x04 = 0, c+0x08 = 0x34, c+0x0c = c+0x10 = 8,
// c+0x14 = 0 (0x004ce246-0x004ce256); mgr+0x90 = container, +0x94 = 0,
// byte +0x04 = 0 (0x004ce25f-65); EAX = mgr. The OOM arms cannot be forced
// (no malloc-fail hook) - arms shipped: header+data both succeed (normal
// selftest heap). Container/data pointers are heap-valued, so only their
// equality-with-derived-pattern and the fixed header fields are compared;
// the blocks are freed through the shared thunk (no leaks).
RE_SELFTEST(0x004ce200, "Modelmgr_Init", 200)
{
    st.ignore(0x0056f920u, 0x400);
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x98);
    st.fill(mgr, 0x98);
    *(void **)(mgr + 0x90) = (void *)0xE5E5E5E5u;         // must be overwritten
    uint32_t arg = st.rand();
    void *out = st.call<Init_t>(mgr, arg);
    st.ret(out == mgr);
    st.ret_bytes(mgr, 0x90);                             // +0x00 = arg, +0x04 = 0
    void *cont = *(void **)(mgr + 0x90);
    st.ret(cont != 0);                                   // heap-valued: bool only
    st.ret(*(uint32_t *)(mgr + 0x94) == 0);
    if (cont) {
        st.ret(*(uint32_t *)((uint8_t *)cont + 0x0c) == 8u);
        st.ret(*(uint32_t *)((uint8_t *)cont + 0x10) == 8u);
        st.ret(*(uint32_t *)((uint8_t *)cont + 0x14) == 0u);
        st.ret(*(uint32_t *)((uint8_t *)cont + 0x08) == 0x34u);
        void *data = *(void **)(cont);
        st.ret(data != 0);
        *(uint32_t *)((uint8_t *)cont + 0x04) = 0;        // expected-zero field
        st.ret_bytes((uint8_t *)cont + 0x04, 0x14);       // header body (0x34,8,8,0)
        crt_free(data);
        crt_free(cont);
        *(void **)(mgr + 0x90) = 0;                      // no dangling pointer in buffer
    }
}

typedef void (__attribute__((thiscall)) *Destroy_t)(void *);
// 0x004ce270 Modelmgr_Destroy (asm dump this session): thiscall(ECX = mgr),
// plain RET. Gate: [mgr+0x00] == 0 -> return at once (0x004ce279, tail at
// 0x004ce321). count = (mgr+0x90 ? +0x04 : 0) (0x004ce282-0x004ce295); loop
// i < count: entry = container walk like FindIndex (0x004ce2b3-0x004ce2c5);
// if entry+0x30 != 0 COM release CALL [[obj]] PUSH 1 (0x004ce2ce-0x004ce2d2,
// vtbl slot 0 = st_mm_release0); if entry+0x24 != 0 the FreeSubObject body is
// INLINED (release +0xd8 at 0x004ce2e5-0x004ce2e9, zero +0xd8 at 0x004ce2f1,
// CRT free +0xec/+0xf4/self via 0x00523220 at 0x004ce2f8/0x004ce307/
// 0x004ce310). Tail ALWAYS frees container->data then the container itself
// when mgr+0x90 != 0 (0x004ce32b-0x004ce340) -> container AND data must be
// real crt_malloc blocks (freeing an st.buf address faults the pool), and
// everything they hold is unreadable after the call (freed): the test checks
// the release-stub hit count (pre-computed expectation) and mgr's own bytes.
// mgr+0x90 (heap-valued) is zeroed by the body right after the call so the
// st.buf comparison ignores it; the leak arms (gate 0 / container NULL ->
// the function frees nothing) free the blocks in the body instead.
RE_SELFTEST(0x004ce270, "Modelmgr_Destroy", 200)
{
    st.ignore(0x0056f920u, 0x400);
    g_stMmReleaseHits = 0;
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x98);
    memset(mgr, 0, 0x98);
    uint32_t gate = st.range(0, 3) == 0 ? 0u : 1u;        // mgr[0]==0 -> early return
    *(uint32_t *)(mgr + 0x00) = gate;
    uint8_t *cont = (uint8_t *)crt_malloc(0x18);
    memset(cont, 0, 0x18);
    int32_t nCount = (gate && st.range(0, 1)) ? (int32_t)st.range(0, 4) : 0;
    uint8_t *edata = (uint8_t *)crt_malloc(0x120);
    memset(edata, 0, 0x120);
    uint32_t keepData = st.range(0, 9) == 0 ? 0u : (uint32_t)(uintptr_t)edata;
    *(uint32_t *)(cont + 0x00) = keepData;
    *(int32_t *)(cont + 0x04) = nCount;
    *(int32_t *)(cont + 0x08) = 0x40;                     // entry stride >= 0x34
    uint32_t haveCont = (gate && st.range(0, 3) != 0);
    *(void **)(mgr + 0x90) = haveCont ? cont : NULL;
    uint8_t *instA = (uint8_t *)st.buf(1, 8);             // entry+0x30 COM obj
    uint8_t *vt = (uint8_t *)st.buf(2, 8);
    *(void **)(vt + 0) = (void *)&st_mm_release0;
    *(void **)(instA + 0) = vt;
    uint8_t *instB = (uint8_t *)st.buf(3, 8);             // sub-object +0xd8 obj
    *(void **)(instB + 0) = vt;
    void *blks[4];
    uint32_t expHits = 0;
    for (int i = 0; i < 4; ++i) {
        uint8_t *e = edata + 0x40 * i;
        blks[i] = st.range(0, 1) ? crt_malloc(0x100) : NULL;   // freed by the call
        if (blks[i]) {
            memset(blks[i], 0, 0x100);
            if (st.range(0, 1)) *(void **)((uint8_t *)blks[i] + 0xd8) = instB;
        }
        *(void **)(e + 0x24) = blks[i];
        *(void **)(e + 0x30) = st.range(0, 1) ? instA : NULL;
    }
    if (gate && haveCont && keepData)
        for (int i = 0; i < nCount; ++i) {
            uint8_t *e = edata + 0x40 * i;
            if (*(uint32_t *)(e + 0x30)) ++expHits;
            if (*(uint32_t *)(e + 0x24))
                expHits += (*(uint32_t *)((uint8_t *)blks[i] + 0xd8)) ? 1u : 0u;
        }
    st.call<Destroy_t>(mgr);
    st.ret(g_stMmReleaseHits == expHits);                 // which releases ran
    // after the call: cont/edata/blks[i>=processed] are FREED when haveCont -
    // read nothing there. The skip arms freed nothing - clean up manually so
    // the heap returns to its found state.
    if (!haveCont) {
        crt_free(edata); crt_free(cont);
        for (int i = 0; i < 4; ++i) if (blks[i]) crt_free(blks[i]);
    } else if (!keepData) {
        crt_free(cont);                                   // tail freed only cont
        for (int i = 0; i < nCount; ++i) if (blks[i]) crt_free(blks[i]);
    }
    // (keepData != 0 && haveCont: the function already freed edata + cont;
    //  blks were freed via the inlined FreeSubObject for i < nCount; for
    //  i >= nCount they leak - the 0x56f920 ignore covers the residue cell.)
    *(void **)(mgr + 0x90) = 0;                           // heap-valued: exclude
}

// mock IDirect3DExecuteBuffer for 0x004cfa50: vtable [4]=Lock [5]=Unlock
// [7]=GetExecuteData (all stdcall self + out struct). g_stExecMode picks the
// arm: bit0 GetExecuteData fails, bit1 Lock fails, bit2 lpData = NULL.
#include "../game/dx_raw.h"          // D3DExecuteDataRaw
#include "../game/shared_structs.h"  // D3DExecuteBufferDescRaw
static uint32_t g_stExecMode = 0;
static int32_t g_stExecVertexCount = 0;
static void *g_stExecLpData = nullptr;
static uint32_t g_stExecUnlockCalls = 0;
static int32_t __attribute__((stdcall)) st_exec_getdata(void *, D3DExecuteDataRaw *out)
{
    if (g_stExecMode & 1u) return 1;
    out->dwVertexOffset = 0;
    out->dwVertexCount = (uint32_t)g_stExecVertexCount;
    return 0;
}
static int32_t __attribute__((stdcall)) st_exec_lock(void *, D3DExecuteBufferDescRaw *out)
{
    if (g_stExecMode & 2u) return 1;
    out->lpData = (g_stExecMode & 4u) ? nullptr : g_stExecLpData;
    return 0;
}
static int32_t __attribute__((stdcall)) st_exec_unlock(void *)
{ ++g_stExecUnlockCalls; return 0; }

typedef int32_t (__attribute__((fastcall)) *ReadFixed_t)(void *, const float *,
        uint32_t, float, float, float, float, float, float);
// 0x004cfa50 Modelmgr_ReadFixedVertices (rebuild contract modelmgr.cpp:1133,
// M140i-7 x87-verified; hook layout re-checked in the modelmgr.cpp comment
// this session): fastcall ECX = execBuf (NULL -> RET 0 BEFORE reading the
// matrix, 0x004cfa58), EDX = float m[16]; stack seed, xMin, xMax, yMin, yMax,
// zMin, zMax, RET 0x1c. srand(seed) once (CALL 0x00528390) then per vertex
// THREE Crt_Rand draws (0x005283d0/0x00528390 family - same CRT sequence on
// both sides; Crt_Rand determinism per Q51). GetExecuteData vtbl+0x1c != 0 ->
// return 0 with NO unlock; Lock vtbl+0x10 != 0 -> return 0 no unlock;
// lpData + dwVertexOffset == 0 -> return 0 STILL LOCKED (1998 quirk, the only
// Unlock site is vtbl+0x14 at 0x004cfca9). Success rewrites v[0],v[1],v[2] of
// each 0x20-stride vertex: v = ((rand/32767 * span_slot) + off_slot) + v_old,
// all 80-bit with the six FSTP-rounded float slots (volatile) - exponent-
// pinned ranges keep results finite. Vertex buffer is an st.buf slot ->
// compared wholesale by the harness.
RE_SELFTEST(0x004cfa50, "Modelmgr_ReadFixedVertices", 200)
{
    uint8_t *obj = (uint8_t *)st.buf(0, 8);
    uint8_t *vt = (uint8_t *)st.buf(1, 0x20);
    memset(vt, 0, 0x20);
    *(void **)(vt + 0x10) = (void *)&st_exec_lock;     // vtbl[4]
    *(void **)(vt + 0x14) = (void *)&st_exec_unlock;   // vtbl[5]
    *(void **)(vt + 0x1c) = (void *)&st_exec_getdata;  // vtbl[7]
    *(void **)(obj + 0) = vt;
    float *m = (float *)st.buf(2, 0x40);
    for (int i = 0; i < 16; ++i) {
        uint32_t bits = st.rand() & 0x807fffffu;
        bits |= st.range(0x7e, 0x7f) << 23;            // |m| ~ 0.06..0.9 (no NaN)
        memcpy(m + i, &bits, 4);
    }
    float *verts = (float *)st.buf(3, 0x200);          // 16 vertices max
    st.fill(verts, 0x200);
    g_stExecLpData = verts;
    g_stExecMode = (uint32_t)st.range(0, 16);          // bits: 1 GetData fails,
                                                      // 2 Lock fails, 4 lpData 0,
                                                      // 8 NULL execBuf gate arm
    g_stExecUnlockCalls = 0;
    int32_t vc = (st.range(0, 2) == 0) ? (int32_t)st.range(0, 4)
                                       : -(int32_t)st.range(0, 3);
    g_stExecVertexCount = vc;
    uint32_t seed = st.rand();
    auto fl = [&]() -> float {
        uint32_t b = (st.rand() & 0x807fffffu) | (st.range(0x7a, 0x7e) << 23);
        float f; memcpy(&f, &b, 4); return f;
    };
    float xMin = fl(), xMax = fl(), yMin = fl(), yMax = fl(), zMin = fl(), zMax = fl();
    void *buf = (g_stExecMode & 8u) ? (void *)0 : (void *)obj;   // NULL-execBuf arm
    if (buf == 0) g_stExecMode = 0;                               // gate FIRST
    int32_t r = st.call<ReadFixed_t>(buf, m, seed, xMin, xMax, yMin, yMax, zMin, zMax);
    st.ret(r);
    st.ret(g_stExecUnlockCalls);
    (void)xMin; // args already consumed by the call
}
