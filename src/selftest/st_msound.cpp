// Differential self-tests for the sound system (src/game/msound.cpp). See src/core/selftest.h.
#include "../core/selftest.h"
#include "../game/msound.h"   // WacDecoderState + SOS_DecompressADPCM (static inline),
                              // SoundManager/SoundNode/SoundStreamInfo layouts, CVirtualFile
                              // types via vfs.h (the unit_tests.cpp precedent compiles it too)

typedef int (__attribute__((stdcall)) *IsPlaying_t)(uint32_t *h);
// 0x00521fa0: stdcall(handle = {node*, tag} pair), RET 4. handle NULL -> 0
// (0x00521fa6); node = handle[0], NULL -> 0 (0x00521fb0); handle[1] must equal
// node+0x28 (0x00521fb6-0x00521fbe SETZ); then return (zero-extended byte) node+0x20
// (0x00521fcc-0x00521fce).
RE_SELFTEST(0x00521fa0, "Sound_IsPlaying", 400)
{
    uint8_t *node = (uint8_t *)st.buf(0, 0x30);   // reads +0x20 (byte), +0x28 (dword)
    st.fill(node, 0x30);
    uint32_t *h = (uint32_t *)st.buf(1, 8);
    uint32_t pick = st.range(0, 3);
    uint32_t tag = *(uint32_t *)(node + 0x28);
    if (pick == 0)
        st.ret(st.call<IsPlaying_t>((uint32_t *)0));
    else {
        h[0] = pick == 1 ? 0u : (uint32_t)(uintptr_t)node;
        h[1] = st.range(0, 1) ? tag : (tag ^ 0x5f375903u); // equal / guaranteed-unequal
        st.ret(st.call<IsPlaying_t>(h));
    }
}

typedef float (__attribute__((thiscall)) *MaxDist_t)(void *, int);
// 0x00522790: thiscall(self, channelIdx as a WORD MOVSX'd from the dword slot
// (0x00522790)), RET 4. EDX = idx*0x1c (0x00522795-7a); table = self+0x394
// (0x0052279c); FLD dword [table + idx*0x1c + 0x0c] = entry.maxDistance
// (0x005227a2, msound.h:82). idx kept in -8..15 so the word read and a full int
// agree; the table pointer sits mid-buffer so negative idx stays mapped.
RE_SELFTEST(0x00522790, "SoundGetChannelMaxDist", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x3a0);
    st.fill(self, 0x3a0);
    uint8_t *table = (uint8_t *)st.buf(1, 0x400);
    st.fill(table, 0x400);
    uint8_t *tbl = table + 0x100;
    *(uint32_t *)(self + 0x394) = (uint32_t)(uintptr_t)tbl;
    int idx = (int)st.range(0, 23) - 8;
    st.ret(st.call<MaxDist_t>(self, idx));   // float popped from ST(0)
}

typedef void (__attribute__((thiscall)) *Accum_t)(void *, int, double, double);
// 0x00522990: thiscall(self, int channelIdx (low word used, 0x0052299a), double
// left, double right), RET 0x14. count = self+0x878; scan rows at self+0x7b8
// stride 0x18 comparing the WORD channel id at row+0 (0x005229a9). Found row i:
// row+8 (left) += left, row+0x10 (right) += right (0x005229fc-0x00522a22; the
// (i+0x53)*0x18 form is exactly row+0x10, 0x53*0x18 = 0x7c8). Not found: count<8
// appends a new row at index count (id, left, right) and count++
// (0x005229ba-0x005229f1); count>=8 writes nothing. count <= 0 skips the scan
// (0x0052299f JLE), and for count < 0 the 0x005229b6 CMP EAX,EDX is never equal,
// so it FADDs into ROW 0. count <= 12 keeps the scan (0x7b8+12*0x18) in the buffer.
RE_SELFTEST(0x00522990, "SoundAccumulate", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x9A0);
    st.fill(self, 0x9A0);
    int32_t count = (int32_t)st.range(0, 14) - 2;   // -2..12 incl. the negative path
    *(int32_t *)(self + 0x878) = count;
    int idx = (int)(int16_t)st.rand();
    if (count > 0 && st.range(0, 1))          // force a row match half the time
        *(uint16_t *)(self + 0x7b8 + (int32_t)st.range(0, (uint32_t)count - 1) * 0x18)
            = (uint16_t)idx;
    double *v = (double *)st.buf(1, 16);      // random bytes incl. NaN/Inf: both
    st.fill(v, 16);                           // sides do the same FADDs
    st.call<Accum_t>(self, idx, v[0], v[1]);
}

// ---------------------------------------------------------------------------
// M138h (Tier A asmc finding at 0x0052046a): the blockBits /4 was verified
// asmc-ok - the pack asm dump shows the GCC signed-division-by-4 idiom
// (00520467 MOV EAX,[ECX+0x44] / 0052046a CDQ / 0052046b AND EDX,3 /
// 0052046f ADD EAX,EDX / 00520471 SAR EAX,2) and the C writes exactly that
// ((blockBits + ((blockBits >> 31) & 3)) >> 2); the neighbouring 0052042b
// MOVSX word [EAX+0x40] matches WacHeader::blockSamples int16_t (msound.h:107)
// and 00520437 IDIV ECX is signed, like the C `/`. Not self-testable:
// RE_SELFTEST_SKIP(0x00520150): SoundCreateNode calls EnterCriticalSection/LeaveCriticalSection through the IAT (00520199/005201a8 in the pack asm dump), the dsound object vtables CreateSoundBuffer [EBX+0xc] / Lock [EDX+0x2c] / Unlock [ECX+0x4c] and DuplicateSoundBuffer [EDX+0x14] (005203e2/00520418/005204cf/005204ec), the atexit registration 0x005284d0 (00520182), and Mem_Alloc 0x00523420 + Mem_Free 0x00523220 on the decompress path (00520441/005204a8) - fresh heap pointers in the compared node (Q63). The node-list walk and priority gates were checked against the asm instead.
// ---------------------------------------------------------------------------

// ===========================================================================
// M136w chunk 1 (2026-11-24, session 556): 8 msound.cpp blind functions:
// 0x004deeb4 and 0x0051eac0 armed below, 0x0051f6f0 armed in the next block
// (separate commit); RE_SELFTEST_SKIP notes for 0x0051ed00/0x0051ef20/
// 0x0051ed50/0x0051f360/0x0051f480 at the end.

// 0x004deeb4 SOS_DecompressADPCM (hooked at 0x004deeb4; body = the static inline
// in msound.h, asm-checked there 2026-10-28). ENTER 0,0 frame + LEAVE/RET: cdecl,
// arg1 = WacDecoderState*, arg2 = block count (WORD read at [EBP+0xc]). Facts seen
// in the asm this session (pack dump): 0x004deeb8 CMP word [EBP+0xc],0 / JZ -> the
// 0-block call touches nothing (not even the state); 0x004deed1 MOV AX,[EBP+0xc]
// then 0x004deed5 PUSH EAX -> the outer 16-bit block counter is the LOW WORD of
// arg2 at slot E-0x34 (0x004defae DEC word [ESP] / 0x004defb2 JNZ; the pair paths
// reload it at 0x004df06a MOV EBX,[ESP+4]); 0x004deedb MOV AX,[ESI+8] seeds the
// 16-bit sample accumulator (the caller's EAX keeps the high half but only AX is
// stored back at 0x004defc1, so the entry register is unobservable); 0x004def05
// MOV BX,[ESI+0xc] / DEC BX gates the extra dwords per block = bytesPerBlock-1
// (0 -> 0xFFFF, which the C reproduces as extra=(uint16_t)(bytesPerBlock-1));
// dispatch 0x004deee7/ef1/efb CMP BX,1/2/4, other -> the 3-bit code (table base
// 0x005689c4, row stride 0x10, AND 0xe index). The table bases
// 0x00567dc4/0x005681c4/0x005689c4 are .rdata immediates of strat.exe -> the same
// bytes on both sides. Bounds: blocks<=4, bytesPerBlock 1..3 -> <=12 dwords read,
// <=4*(24+2*32)=352 words written (bytesPerBlock 0 = 0xFFFF-dword runaway is NOT
// armed). The harness call leaves entry registers equal on both sides anyway: the
// original PUSHAD/POPAD (0x004deec4/0x004defcb) + CLD preserve everything.
RE_SELFTEST(0x004deeb4, "SOS_DecompressADPCM", 300)
{
    WacDecoderState *dec = (WacDecoderState *)st.buf(0, 0x10);
    uint8_t *src = (uint8_t *)st.buf(1, 0x100);
    uint8_t *dst = (uint8_t *)st.buf(2, 0x900);
    st.fill(src, 0x100);
    static const uint16_t kTypes[5] = {1, 2, 3, 4, 5};
    dec->srcPtr = src;
    dec->dstPtr = dst;
    dec->sample = (uint16_t)st.rand();
    dec->delta = (uint16_t)st.rand();
    dec->bytesPerBlock = (uint16_t)st.range(1, 3);
    dec->adpcmType = kTypes[st.range(0, 4)];
    st.call<void (*)(WacDecoderState *, uint16_t)>(dec, (uint16_t)st.range(0, 4));
}

// Mock CVirtualFile vtable stubs for 0x0051eac0. GCC thiscall pops exactly the
// pushed args, matching the original call sites: Read/Write (self,buf,c1,c2) ->
// RET 0xc (0x0051ec0c pushes 3, 0x0051ec3a pushes 3), Seek (self,off,origin) ->
// RET 8 (0x0051ec66 pushes 2), Tell (self) -> RET 0 (0x0051ec16). The bodies are
// the same C on both sides, so what they return is deterministic.
static int32_t __attribute__((thiscall)) StIoProc_Read(CVirtualFile *, void *, int32_t, int32_t c2) { return c2; }
static int32_t __attribute__((thiscall)) StIoProc_Write(CVirtualFile *, const void *, int32_t, int32_t c2) { return c2; }
static int32_t __attribute__((thiscall)) StIoProc_Seek(CVirtualFile *, int32_t, int32_t) { return 0x5345454b; }
static int32_t __attribute__((thiscall)) StIoProc_Tell(CVirtualFile *) { return 0x2c2c2c2c; }
// Manager vtable slot +0x10 = CFileManager_OpenFileInternal (0x004ddaa0); VFS_Open5
// 0x004dbd30 (Ghidra decompile this session) is exactly
// `file = (*[mgr->vtable+0x10](name,mode,share,src,line)); if (file) (*[mgr+4 obj
// list vtable+0xc])(file->...); return file` -> stubbing slot +0x10 with a NULL
// return makes the whole OPEN path deterministic (no heap, no winmm): the
// 1998 wrapper still runs the registration test and returns 0 (RET 0x14, five
// stack args, thiscall).
static int32_t __attribute__((thiscall)) StIoProc_OpenFile5(CFileManager *, const char *, const char *, int, const char *, int) { return 0; }

// 0x0051eac0 StratIOProc: __stdcall(lpmmioinfo, uMsg, lParam1, lParam2), RET 0x10
// (every return in the pack dump is c21000). MMIOINFO slots used: +0x00 dwFlags
// (OPEN only: rwMode = flags&3 -> mode string copied from 0x005414a4 ("rb") /
// 0x005414cc / g_StrModeRPlusB over the 4 bytes of the DEAD FIRST-ARG SLOT
// E+0x4 (= [ESP+0x14] after the 4 entry PUSHes; 0x0051eafa LEA ESI,[ESP+0x14],
// 0x0051eb04 MOV [ESP+0x14],ESI, REP MOVSD+MOVSB 0x0051eb57/5e inline strcpy),
// sharing = (flags&0x70) through the byte table 0x0051ecb0 + switch 0x0051ec98;
// share > 0x40 takes 0x0051eb66 JA -> 0x0051eb97 MOV EAX,[ESP+0x14]: that same
// slot's VALUE (mode bytes, or the pushed lpmmioinfo pointer when rwMode == 3
// skipped the copy) is the sharing int - deterministic slot content, mirrored by
// the msound.cpp:534+ modeSlot seeding), +0x2c position cache (written from
// vtable+0xc Tell after every file op) and +0x30 CVirtualFile*. Switch = raw
// uMsg 0..5 per the 0x0051ec80 table (C fixed to numeric labels this session; the
// MinGW mmiscapi.h names put READ at 1 where the original WRITES); uMsg 6+ ->
// CMP 5 / JA 0x0051ec74 -> return 0. Arms: msgs {0,1,2,5} run on the mock vtable;
// 3 = OPEN with g_pFileManager_5eaec0 pointed at a mock CFileManager whose vtable
// slot +0x10 is StIoProc_OpenFile5 (returns NULL; the 1998 VFS_Open5 wrapper runs
// its registration test and returns 0) -> StratIOProc stores NULL at +0x30,
// zeroes +0x2c and returns 0x103 (0x0051ebcd); 4 = CLOSE with a NULL file slot
// (0x004dbd80's observer-list walk faults on the empty mock - identically on both
// sides, minority); 6 = the return-0 tail. rwMode 3 IS armed since M144-11
// (st.range(0,3) above): the old "harness stack-pattern bytes (UNINIT class)"
// note was a misread - the no-copy leg feeds the CALLER-PUSHED lpmmioinfo dword
// (the mmi slot, an st.buf address equal on both sides), and the share > 0x40
// legs feed that slot's value as shflag; both match the fixed C++ exactly.
// A pinned-but-hollow manager with the REAL vtable (0x0053d4d8)
// was tried first: 0x004ddaa0's disk-open fallback made the outcome flip between
// two identical original runs (NONDET at 0x004dbd66, VFS_Open5's registration
// call site) - stubbing the vtable slot fixes it deterministically.
typedef int32_t (__attribute__((stdcall)) *StratIOProc_t)(void *, uint32_t, int32_t, int32_t);
RE_SELFTEST(0x0051eac0, "StratIOProc", 400)
{
    uint8_t *mmi = (uint8_t *)st.buf(0, 0x40);
    uint8_t *lbuf = (uint8_t *)st.buf(1, 0x100);
    uint8_t *file = (uint8_t *)st.buf(3, 0x18);
    uint8_t *mgr = (uint8_t *)st.buf(4, 0x2c);
    uint8_t *vtbl = (uint8_t *)st.buf(5, 0x40);
    uint8_t *mgrv = (uint8_t *)st.buf(2, 0x20);         // mock manager vtable
    st.fill(lbuf, 0x100);
    *(uint32_t *)file = (uint32_t)(uintptr_t)vtbl;      // CVirtualFile::vtable (+0x00)
    *(uint32_t *)(vtbl + 0x0c) = (uint32_t)(uintptr_t)&StIoProc_Tell;
    *(uint32_t *)(vtbl + 0x10) = (uint32_t)(uintptr_t)&StIoProc_Seek;
    *(uint32_t *)(vtbl + 0x20) = (uint32_t)(uintptr_t)&StIoProc_Read;
    *(uint32_t *)(vtbl + 0x2c) = (uint32_t)(uintptr_t)&StIoProc_Write;
    *(uint32_t *)(uintptr_t)0x005eaec0 = (uint32_t)(uintptr_t)mgr; // g_pFileManager_5eaec0
    *(uint32_t *)mgr = (uint32_t)(uintptr_t)mgrv;       // mock vtable pointer
    *(uint32_t *)(mgrv + 0x10) = (uint32_t)(uintptr_t)&StIoProc_OpenFile5;
    static const char kFakeName[] = "zz_no_such_file.web";
    static const uint32_t kMsgTab[12] = {0, 1, 2, 5, 0, 1, 2, 5, 3, 6, 4, 0};
    uint32_t uMsg = kMsgTab[st.range(0, 11)];
    if (uMsg == 3) {
        // rwMode 0..3 (3 = the no-copy leg 0x0051eaee -> callee sees the mmi slot
        // bytes = st.buf(0) address, equal on both sides) x share 0..0x70 (0x50/
        // 0x60/0x70 arm the 0x0051eb97 slot-value leg) - M144-11.
        *(uint32_t *)mmi = st.range(0, 3) | (st.range(0, 7) << 4);
        st.ret(st.call<StratIOProc_t>(mmi, uMsg, (int32_t)(uintptr_t)kFakeName, 0));
    } else {
        *(uint32_t *)mmi = st.rand();                   // flags: read only at OPEN
        *(uint32_t *)(mmi + 0x30) = uMsg == 4 ? 0u : (uint32_t)(uintptr_t)file;
        st.ret(st.call<StratIOProc_t>(mmi, uMsg,
            uMsg == 4 ? 0 : (int32_t)(uintptr_t)lbuf, (int32_t)st.range(0, 0x100)));
    }
}

// (dsound vtable mocks for 0x0051f6f0: see the ARMING note below - M143s armed
// the Lock-FAIL cell and M145-42 the Lock-OK/Unlock/Play cells; one stdcall stub
// per slot serves both sides, proven by objdump of the rebuilt call sites.)

// dinput-side config (msound.cpp:50). NOT reset by the harness (it lives in the
// DLL, not strat.exe): force 0 so the rebuild-only fix blocks in
// SoundStreamRefill (g_musicStreamFix gates at msound.cpp:805/937, absent from
// the 1998 code) stay off on the rebuilt side, and Msound_StreamFixInit's ini
// read never runs.
extern int g_musicStreamFix;

// 0x0051f6f0 SoundStreamRefill: thiscall(SoundManager*, SoundNode*, uint32_t
// targetOffset), RET 8 (0xc20800 at every exit). The 0x2b144 stack probe
// (0x0051f6f0-0x0051f6fa CALL 0x00528d40 = _alloca) is fine on the harness
// stack. Gates (pack asm): 0x0051f71c-0x51f729 state(byte sinfo+0xc) must be
// 2/4/5 else jump to 0x0051faaa = return g_StreamRefillResult [0x005eff94];
// 0x0051f739 target==sinfo+0x14 bufferSize -> continue, else sinfo+0x14 ==
// soundObj+0x04 dataSize -> writePos += sinfo+0x10 chunkSize, LeaveCS, return 0
// (0x0051f744-756); Lock failure -> 0x0051f7a8 NEG/SBB chain -> NullSub log +
// -1 (0x0051f847 "err" string, RET); bytesToRead clamp 0x0051f868-84
// (g_StreamBytesToRead [0x005eff24]); compressed 0x0051f895: read
// ((bytesToRead>>1)*0xaaaaaaab)>>34 blocks (<<2 bytes) via file vtable+0x20 +
// VFS_NotifyRead 0x004de290 (walks the four global listener dwords
// 0x005e94d8..0x005e94e7 - all .bss, reset to 0 by the harness -> no-op), then
// SOS_DecompressADPCM 0x004deeb4 with srcPtr=tempBuf(stack)/dstPtr=
// g_StreamLockPtr1; nRead<=0 skips SOS and sets the result to nRead
// (0x0051f8cc JLE); result<0 -> Unlock + NullSub + return -1 (0x0051f91c);
// writePos += result and bytesDelivered += result (0x0051f968-7e); EOF block
// when bytesDelivered >= dataSize (0x0051f98c): loopCount>0 + bufferSize<
// dataSize -> file vtable+0x10 Seek(dataStart,0) + decoder sample/delta words
// zeroed + bytesDelivered=0 + g_StreamRefillInProgress=0 (0x0051f9a3-1df),
// then DEC loopCount when >0; loopCount==0 + bufferSize<dataSize -> pad memset
// through the STOSD/STOSB at 0x0051fa0f-1b, stopCursor=-1 -> stopCursor=writePos
// (0x0051fa20-29), writePos += cb - bytesToRead (0x0051fa2c-3f);
// target==bufferSize && loopCount==0 -> state=1, writePos=0, Play (0x0051fa42-
// 5f); final reset block 0x0051fa8a-1fa02: target==bufferSize &&
// g_StreamRefillInProgress -> writePos=0, stopCursor!=-1 -> stopArmed=1.
// The result value 0x0051faaa: ESI=[0x005eff94] -> returned EAX.
// ARMING is partial, and WHY is a finding of this session (sed of
// decomp/strat_all.asm line 371455): the original's DirectSound-buffer vtable
// calls push `this` EXPLICITLY: Lock site 0x0051f79a = CALL [obj->vtable+0x2c]
// after 8 pushes (flags, &pcb2 0x005eff20, &ppb2 0x005effa4, &pcb1 0x005eff7c,
// &ppb1 0x005eff60, cb, offset, obj) so the callee must RET 0x20; Unlock sites
// 0x0051f940/0x0051fa84 = [vtable+0x4c] after 5 pushes (pcb2, ppb2, pcb1, ppb1,
// obj); Play site 0x0051fa5f = [vtable+0x30] after 4 pushes (flags, 0, 0, obj).
// (M145-42 correction of the note above, from objdump of build/obj/game__msound.o
// at 1a53-1a91 THIS session: the rebuilt Lock site pushes EIGHT stack args with
// `this` in slot 0 and calls *0x2c(%ecx) with ECX = vtable - the exact 1998
// shape, not a 7-push C++ virtual. So ONE stdcall stub per slot IS balanced on
// both sides; M143s' pick 6/7 and the new pick 8/9 arm the vtable paths.)
// Paths armed by the older test (pre-M145-42):
//   * state byte sinfo+0x0c not in {2,4,5} -> 0x0051f71c-729 JNZ 0x0051faaa:
//     return g_StreamRefillResult [0x005eff94] (pinned by the body).
//   * state OK && target != sinfo+0x14 bufferSize && soundObj+0x04 dataSize ==
//     bufferSize -> 0x0051f739-756: node writePos += sinfo+0x10 chunkSize,
//     LeaveCS ([0x00600618]), return 0.
//   * reaching the Lock path with node->dsBuffer = 0: 0x0051f796 MOV EDX,[ECX]
//     faults on address 0 on both sides (the C's vtable load too); before the
//     fault both sides stored g_StreamRefillInProgress=1 (0x0051f767) and
//     g_StreamLockBytes (0x0051f785).
// g_musicStreamFix (a dinput .data global the harness does NOT reset) is
// pinned 0: -1 triggers Msound_StreamFixInit's ini read and 1 enables the
// rebuild-only fix blocks (msound.cpp:805/937) that the 1998 code lacks. The
// CRITICAL_SECTION internals the kernel writes into self+0x88c (st.buf,
// compared) are zeroed after each call on both sides (session-530 sanitation).
// M143s: the Lock-FAIL arm reuses the dsound stubs defined further down this file
// (un-parked with the pump test); declared here so the refill body can use them.
static int32_t __attribute__((stdcall)) Msw557_Lock_s(void *, uint32_t, uint32_t, void **,
                                                      uint32_t *, void **, uint32_t *, uint32_t);
static int32_t __attribute__((stdcall)) Msw557_Unlock_s(void *, void *, uint32_t, void *, uint32_t);
// M145-42 (review row 780): the trunk after Lock SUCCESS is now armed (picks 8/9).
// The ABI doubt in the ARMING note above is settled by the rebuild's own machine
// code: objdump of build/obj/game__msound.o at 1a53-1a91 shows the rebuilt Lock
// site stores EIGHT stack args (this in slot 0) then `call *0x2c(%ecx)` with
// ECX = vtable - byte-for-byte the 1998 shape at 0x0051f796-0x0051f79a (MinGW-w64
// compiles these STDMETHOD COM calls exactly that way; Unlock = 5 pushes at
// +0x4c RET 0x14, Play = 4 at +0x30 RET 0x10). One stdcall stub per slot serves
// both sides. pick 8: clean mmio refill (isCompressed 0, no EOF) + the
// target==bufferSize Play arm; pick 9: the EOF block at 0x0051f98c - pad memset
// 0x0051fa0f-1b (loopCount 0, bufferSize 0x20 < dataSize 0x30) or the mmioSeek
// rewind 0x0051f9a3-df (loopCount != 0). The Lock stub hands out st.buf(6) as
// pvAudioPtr1, so every read/memmemset lands in a compared buffer; the HMMIO is
// a REAL winmm handle over a %TEMP% file written through kernel32, opened and
// closed through the exe's own IAT slots (0x006007b8 / 0x006007c8), zeroed from
// sinfo+0x00 after the call (handle value, Q52 class).
static void *g51fLockBuf;
static int32_t __attribute__((stdcall)) Msw557_LockOk_s(void *self, uint32_t, uint32_t cb,
                                                        void **pv1, uint32_t *b1, void **pv2,
                                                        uint32_t *b2, uint32_t)
{
    *(uint32_t *)((uint8_t *)self + 0x44) = 0x4B434F4Cu;   // M557_KLOCK (defined below)
    *pv1 = g51fLockBuf; *b1 = cb; *pv2 = 0; *b2 = 0;
    return 0;
}
static int32_t __attribute__((stdcall)) Msw557_Play_s(void *self, uint32_t, uint32_t, uint32_t)
{ *(uint32_t *)((uint8_t *)self + 0x4c) = 0x504C4159u;     // 'PLAY' marker, dsb+0x4c
  return 0; }
// Msw558_* temp-file/mmio helpers - defined further down this file (the pump
// fixtures); declared here so the refill body can use them.
static void Msw558_TempPath(char *out, unsigned cap, const char *leaf);
static void Msw558_WriteFile(const char *path, const void *bytes, unsigned n);
static void *Msw558_MmioOpen(const char *path);
typedef int32_t (__attribute__((thiscall)) *Refill_t)(void *, void *, uint32_t);
RE_SELFTEST(0x0051f6f0, "SoundStreamRefill", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x900);
    uint8_t *node = (uint8_t *)st.buf(1, 0x40);
    uint8_t *sinfo = (uint8_t *)st.buf(2, 0x60);
    uint8_t *obj = (uint8_t *)st.buf(3, 0x40);
    uint8_t *dsb = (uint8_t *)st.buf(4, 0x60);   // M143s Lock-FAIL mock buffer + vtable
    uint32_t dvt[0x15] = {0};
    st.fill(self, 0x900);
    st.fill(node, 0x40);
    st.fill(sinfo, 0x60);
    st.fill(obj, 0x40);
    g_musicStreamFix = 0;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c)); // 0x0051f709 Enter
    *(uint32_t *)(node + 0x00) = (uint32_t)(uintptr_t)obj;
    *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
    static const uint32_t kDel[3] = {0, 0x60, 0xC0};
    static const uint8_t kBadState[3] = {1, 3, 0};
    static const uint8_t kOkState[3] = {2, 4, 5};
    static const int32_t kLoop[4] = {-1, 0, 1, 2};
    static const uint32_t kWp[2] = {0, 0x80};
    // M143s: two more arms. 0/1 state-exit, 2/3 early-return, 4/5 Lock-path load with
    // dsBuffer = 0 (paired fault), 6/7 Lock FAIL on a real mock buffer.
    // M145-42: 8/9 Lock SUCCESS on the real-mmio read path (clean refill + Play
    // arm / EOF pad-or-rewind arm) - see the stub block above.
    uint32_t pick = st.range(0, 9);
    *(uint32_t *)(sinfo + 0x04) = st.range(0, 1) ? 0x08u : 0u;   // dataStartOffset
    // pick 9 pins bytesDelivered so delivered + the 8 clamped bytes hit dataSize
    // exactly (EOF gate 0x0051f98c); the draw still runs to keep the stream.
    { uint32_t d = kDel[st.range(0, 2)];
      *(uint32_t *)(sinfo + 0x08) = pick == 9 ? 0x28u : d; }     // bytesDelivered
    sinfo[0x0c] = pick <= 1 ? kBadState[st.range(0, 2)] : kOkState[(pick - 2) % 3];
    *(uint32_t *)(sinfo + 0x10) = 0x20;                          // chunkSize
    *(uint32_t *)(sinfo + 0x14) = (pick == 9) ? 0x20u : 0x100u;  // bufferSize
    *(uint32_t *)(sinfo + 0x18) = st.range(0, 1) ? 0xffffffffu
                                                 : (uint32_t)st.range(0x20, 0x90); // stopCursor
    sinfo[0x1c] = (uint8_t)st.range(0, 1);                       // stopArmed
    // pick 2/3: early-return arm (target != bufferSize, dataSize == bufferSize);
    // pick 4/5: reach the Lock-path load with node->dsBuffer = 0 -> paired fault;
    // pick 6/7: Lock FAIL on a mock buffer (below); pick 8/9: Lock OK below.
    *(uint32_t *)(node + 0x1c) = pick <= 3 ? 0x5a5a0000u
                             : (pick <= 5 ? 0u : (uint32_t)(uintptr_t)dsb);
    *(uint32_t *)(obj + 0x04) = (pick == 9) ? 0x30u
                            : ((pick >= 2 && pick <= 3) ? 0x100u : 0x200u); // dataSize
    *(uint32_t *)(obj + 0x28) = (pick >= 8) ? 0u : 1u;           // isCompressed (mmio arm)
    *(int32_t *)(node + 0x14) = kLoop[st.range(0, 3)];           // loopCount
    *(uint32_t *)(node + 0x24) = kWp[st.range(0, 1)];            // writePos
    *(uint32_t *)(uintptr_t)0x005eff70 = st.range(0, 1);         // g_StreamRefillInProgress
    *(uint32_t *)(uintptr_t)0x005eff94 = st.rand();              // g_StreamRefillResult
    uint32_t target = (pick >= 4 && (pick <= 5 || st.range(0, 1))) ? 0x100u : 0x120u;
    // M143s Lock-FAIL arm: 0x0051f796 MOV EDX,[node+0x1c] then 0x0051f79a
    // CALL [EDX+0x2c] with 8 pushes (this last) -> RET 0x20, so the cell holds the
    // stdcall Lock stub (Msw557_Lock_s, msound.cpp calls the same way). It returns 1
    // (a non-zero DSERR) and FILLS ppb1/pcb1/ppb2/pcb2 into the globals
    // [0x005eff60]/[0x005eff7c]/[0x005effa4]/[0x005eff20] so the error tail's later
    // Unlock/log arguments are defined (no UNINIT class); the NEG/SBB chain at
    // 0x0051f7a8 sets g_StreamLockFailed [0x005eff94], the error-code dispatch at
    // 0x0051f7f8 (table 0x0051fae4) picks a log block, NullSub_00403f60 runs and the
    // refill returns -1 (0x0051f865 RET 0x8). The Unlock cell is armed too in case
    // the chosen block unlocks.
    st.fill(dsb, 0x10);
    if (pick >= 6) {
        *(uint32_t *)((uint8_t *)dvt + 0x2c) =
            (pick >= 8) ? (uint32_t)(uintptr_t)&Msw557_LockOk_s
                        : (uint32_t)(uintptr_t)&Msw557_Lock_s;
        *(uint32_t *)((uint8_t *)dvt + 0x4c) = (uint32_t)(uintptr_t)&Msw557_Unlock_s;
    }
    // M145-42 pick 8/9: real mmio stream + armed Play cell + lock buffer.
    void *hmm = 0;
    char mmPath[MAX_PATH];
    if (pick >= 8) {
        *(uint32_t *)((uint8_t *)dvt + 0x30) = (uint32_t)(uintptr_t)&Msw557_Play_s;
        g51fLockBuf = st.buf(6, 0x220);
        Msw558_TempPath(mmPath, sizeof mmPath, ".51f");
        uint8_t pat[0x100];
        for (int i = 0; i < 0x100; i++)
            pat[i] = (uint8_t)(i * 7 + 1);
        Msw558_WriteFile(mmPath, pat, 0x100);
        hmm = Msw558_MmioOpen(mmPath);          // position 0; refill reads from here
        *(uint32_t *)(sinfo + 0x00) = (uint32_t)(uintptr_t)hmm;
    }
    *(uint32_t *)dsb = (uint32_t)(uintptr_t)dvt;
    st.ret(st.call<Refill_t>(self, node, target));
    if (hmm) {
        void (__attribute__((stdcall)) *mclose)(void *, uint32_t) =
            (void (__attribute__((stdcall)) *)(void *, uint32_t))(*(void **)(uintptr_t)0x006007c8);
        mclose(hmm, 0);
        DeleteFileA(mmPath);
        *(uint32_t *)(sinfo + 0x00) = 0;        // handle value differs per side (Q52)
    }
    memset(self + 0x88c, 0, 0x18);
}

// ---------------------------------------------------------------------------
// Concrete skips for the live-DSound/winmm/thread members of this chunk (the
// addresses and IAT slots below are the ones in the pack asm dumps, seen this
// session).
// RE_SELFTEST_SKIP(0x0051ed00): SoundInit does InitializeCriticalSection(self+0x88c) through IAT [0x00600588] (0x0051ed09-0a) and mmioInstallIOProcA(0x20534f44,0x0051eac0,0x10000) through IAT [0x006007c4] (0x0051ed1a-1f) - global winmm IOProc state for the whole test process - then CALL 0x0051ef20 SoundInitDevice (0x0051ed3c), which needs live DirectSound and a real worker thread (its own skip note below); what is left in the body (the self+0x87c=0, [self]=0 stores at 0x0051ed29/36, RET 4) is two .bss-reset stores. Nothing pairable remains.
// RE_SELFTEST_SKIP(0x0051ef20): SoundInitDevice runs DirectSoundCreate through the 0x00527e6c thunk (0x0051ef32; thunk = JMP [0x006004c4] -> DSOUND.dll), then the vtables SetCooperativeLevel [ECX+0x18] (0x0051ef51), CreateSoundBuffer [ECX+0xc] (0x0051efbd) and SetFormat [EDX+0x38] (0x0051f108), plus primary-buffer Play [EDX+0x30] (0x0051f1f5); the create failures call Explore_FatalErrorExit 0x004ad770 (0x0051ef40/0x0051ef5d = CRT exit, kills the runner), and the tail spawns a real OS thread: CreateEventA [0x0060057c] (0x0051f261), Strat_beginthread 0x005287c0 with body 0x00521f40 (0x0051f273-89 ADD ESP,0xc) and SetThreadPriority [0x00600508] (0x0051f29a). No deterministic surface to diff. The pools init was checked against the asm instead: node pool chain at self+0x40 stride 0x38 with +0x34=next/+0x30=prev (0x0051f11c-139, 14 loop + endpoints), queuePool chain self+0x3c4 stride 0x20 (0x0051f188-1a3), the 0x20-entry loop storing self+0x384-based links and [EBX+0x20*... ] (0x0051f1a5-1dd), self+0x3a0=1 (0x0051f150), self+0x388=0 (0x0051f156), self+0x38c=&pool[0] (0x0051f162), +0x398/0x39c/0x390/0x394 = 0 (0x0051f15c-174).
// RE_SELFTEST_SKIP(0x0051ed50): SoundShutdown is worker-thread + heap teardown: SetEvent stopEvent via IAT [0x00600580] (0x0051ed85), then a GetTickCount [0x006007b0] join spin with a 1500 ms deadline (0x0051ed64-9f: ESI=GetTickCount+0x5dc, loop while [self+0x884]==0) - nondeterministic by construction; CloseHandle [0x00600584] (0x0051edac); the activeHead walk with dsBuffer Stop [ECX+0x48] (0x0051ede8) and Sound_ReleaseNode 0x00520ab0 (0x0051edf9); Mem_Free 0x00523220 over each SoundObject's +0x30/+0x2c blocks, the +0x10 chain's two blocks, +0x24 and the object itself plus the heap soundTable/channelTable (0x0051ee29..0x0051eecb - foreign-block frees break the harness pool, and the fresh pointers land in compared buffers: Q63); mmioInstallIOProcA(0x20534f44,NULL,0x20000) through [0x006007c4] (0x0051eedf); primary-buffer Stop/Release + ds Release [ECX+0x8] (0x0051eeec-03); DeleteCriticalSection [0x00600578] (0x0051ef06-0d, EDI+=0x88c first). The walk itself was checked against the asm.
// RE_SELFTEST_SKIP(0x0051f360): SoundWavOpen's loose-file arm is pure winmm IAT (mmioOpenA [0x006007b8] 0x0051f3ad, mmioDescend through [0x006007b4] 0x0051f3d6-ee and 0x0051f3f0-05, both results untested in the original) and the open-failure path ends in Strat_sprintf 0x00528320 + Explore_FatalErrorExit 0x004ad770 (0x0051f3b9-cc = CRT exit, kills the runner); with an existing non-WAVE file mmioDescend fails and 0x0051f407 MOV EAX,[ESP+0x14] reads ckData.cksize off a slot the original never wrote (UNINIT class guaranteed). The .web arm (suffix 0x0055931c = ".web" - Ghidra read_memory this session) needs VFS_Open 0x004dbcf0 to return a live CVirtualFile; the empty pinned mock manager returns NULL and 0x0051f42f MOV EDX,[ESI] faults both sides (tests nothing), and making OpenFile succeed means mounted ZPR archives (the st_vfs lane). Body checked against the asm instead: the 0x15-dword header copy (0x0051f44d-56), *outDataSize = numSamples*2 (0x0051f458-5c LEA EAX,[ECX+ECX] from WacHeader+4), return EAX=EBX file handle, RET 0xc.
// RE_SELFTEST_SKIP(0x0051f480): SoundWaveFormatRead is the same winmm chain (mmioOpenA [0x006007b8] 0x0051f4d5, mmioDescend [0x006007b4] 0x0051f516/0x0051f52d, mmioRead [0x006007bc] 0x0051f55b/0x0051f597/0x0051f61e, mmioClose [0x006007c8] 0x0051f64e) with five Explore_FatalErrorExit 0x004ad770 endpoints (0x0051f4f9/0x0051f54e/0x0051f57a/0x0051f5b6/0x0051f646), and it returns the CRT_malloc 0x005230f0 block (0x0051f5c8, EAX->EDI returned at 0x0051f654) - a fresh heap pointer as the compared result (Q63). The .web arm (0x0051f663) also runs VFS_CloseFile 0x004dbd80 (0x0051f6a5) on the mock file and the Read/Notify sequence (same fault problem as 0x0051f360). Checked against the asm instead: fmt cksize>=0x10 gate (0x0051f52f), wFormatTag==1 -> extraBytes=0 (0x0051f57f-89), malloc size = (extraBytes&0xffff)+0x12 (0x0051f5bf-5c4), the WFX = 4 dword copies + nBlockAlign/bits WORD copies + cbSize at +0x10 (0x0051f5cd-5fa), the extra-bytes mmioRead exact-count check (0x0051f60a-2c), and the .web synthesis {tag=1,ch=2,rate=WacHeader+8,avg=rate<<2,align=4,bits=16,extra=0} at 0x0051f6aa-6db.
// ---------------------------------------------------------------------------

// ===========================================================================
// M136w session 557: the node/handle API chunk 0x005200e0/0x005205a0/0x005208a0/
// 0x00520930/0x00520980/0x00520a60/0x00520ab0 (+0x0051fba0, separate commit).
//
// KEY enabling finding (dsound.h read this session,
// tools/mingw32/i686-w64-mingw32/include/dsound.h:694-715): MinGW's
// IDirectSoundBufferVtbl is the DX3-era layout - GetCaps +0xc,
// GetCurrentPosition +0x10, GetFormat +0x14, GetVolume +0x18, GetPan +0x1c,
// GetFrequency +0x20, GetStatus +0x24, Initialize +0x28, Lock +0x2c, Play +0x30,
// SetCurrentPosition +0x34, SetFormat +0x38, SetVolume +0x3c, SetPan +0x40,
// SetFrequency +0x44, Stop +0x48, Unlock +0x4c, Restore +0x50 - EXACTLY the
// vtable slot numbers the 1998 asm uses (Lock [EDX+0x2c] = 0x00520418 etc.).
// Q85's worry that they are "not the DX7 slots" was wrong. The ONLY difference
// is the convention: the original pushes `this` (Play = 4 pushes -> RET 0x10),
// MinGW C++ uses itcall (3 pushes, ECX=this -> RET 0xc). A mock vtable cell can
// therefore hold TWO twin stubs chosen by st.side (re_st_ctx.side is set in
// normal RE_SELFTEST bodies too): a stdcall-with-this stub for the original
// side and a itcall stub for the rebuilt side, each with identical observable
// effects. This unblocks the dsound arms session 556 had to leave out
// (Q85's "NO single mock vtable stub is stack-balanced on both sides" stands
// for ONE stub, but the body pins the cell per side).
// All dsound calls in this chunk land on st.buf mock objects; each stub writes
// a magic + its args into the buffer at +0x08.., so the compared buffers prove
// "the call happened with these args" on both sides. Return codes are masked to
// (uint8_t) for the byte-returning functions: the original sets only AL
// (MOV AL,1 / OR AL,0xff) and leaves garbage in the high bytes (precedent: the
// Sound_IsPlaying note at the head of this file).
// CRITICAL_SECTION state: EnterCriticalSection/LeaveCriticalSection run for
// real (IAT [0x0060058c]/[0x00600618]) on self+0x88c (st.buf); the kernel writes
// handle/pointer bytes there -> memset after each call on both sides
// (session-556 sanitation pattern).
// MOCK VTABLE LIVES ON THE BODY STACK: st.buf buffers are compared byte for
// byte and are the SAME address on both sides (selftest.cpp:252), so a buffer
// may not hold side-dependent values: the per-side twin stubs have different
// function addresses, and a twin pointer inside a compared buffer is itself a
// FAIL. Every mock vtable array therefore lives in a body-local array (stack,
// never compared; the body runs at the same depth on both sides so its address
// is side-stable where the buffers need it).

// Single-convention stubs: the rebuilt C for the five small handle functions
// calls these vtable slots through explicit stdcall casts that push `this`
// exactly like the 1998 asm (src/game/msound.cpp:172-173 ds_stop/ds_release,
// Sound_Play msound.cpp:233, ResetStreamPos msound.cpp:200 itcall 2-push), so
// the SAME stub is stack-balanced on both sides.

// Stop [vtable+0x48]: 1998 PUSH obj; CALL [ECX+0x48] (0x00520969/0x005209f0/
// 0x00520a94/0x00520b0c), callee RET 4; rebuild ds_stop = stdcall(void*).
static int32_t __attribute__((stdcall)) MswDs_Stop(void *self)
{
    *(uint32_t *)((uint8_t *)self + 0x08) = 0x504F5453u; // 'S','T','O','P'
    return 0;
}
// Release [vtable+0x08]: 0x00520b0b CALL [EDX+0x8] after PUSH EAX -> RET 4;
// rebuild ds_release (msound.cpp:319).
static int32_t __attribute__((stdcall)) MswDs_Release(void *self)
{
    *(uint32_t *)((uint8_t *)self + 0x40) = 0x454C4552u; // 'R','E','L','E'
    return 0;
}
// Play [vtable+0x30]: 1998 pushes (obj,0,0,flags) = 4 pushes RET 0x10
// (0x005208f5-0x00520901); rebuild msound.cpp:233 stdcall(void*,DWORD,DWORD,DWORD).
// Shared stub-cell layout (so one ds buffer can log several methods): Stop +0x08,
// Play +0x0c(flags +0x10), SCP +0x1c(pos +0x20), SetVol +0x24(vol +0x28),
// SetPan +0x2c(pan +0x30), GetVol +0x34, GetStatus +0x38, GetPos +0x3c,
// Release +0x40, Lock +0x44, Unlock +0x48.
static int32_t __attribute__((stdcall)) MswDs_Play(void *self, uint32_t, uint32_t,
                                                   uint32_t flags)
{
    uint8_t *d = (uint8_t *)self;
    *(uint32_t *)(d + 0x0c) = 0x59414C50u;               // 'P','L','A','Y'
    *(uint32_t *)(d + 0x10) = flags;
    return 0;
}
// CVirtualFile::Seek vtable+0x10 in Sound_ResetStreamPos: 0x005200f1-0x005200fb
// MOV ECX,[sinfo+0]; PUSH 0; PUSH [sinfo+4]; CALL [vtable+0x10] -> ECX obj, 2
// pushes, RET 8 = GCC thiscall(self,off,origin); rebuild msound.cpp:200 casts
// the same itcall 3-param type. Same stub both sides.
static int32_t __attribute__((thiscall)) MswFile_Seek(void *self, int32_t off,
                                                      int32_t origin)
{
    uint8_t *d = (uint8_t *)self;
    *(uint32_t *)(d + 0x20) = 0x4B454553u;               // 'S','E','E','K'
    *(uint32_t *)(d + 0x24) = (uint32_t)off;
    *(uint32_t *)(d + 0x28) = (uint32_t)origin;
    return 0;
}

// 0x005200e0 Sound_ResetStreamPos: __stdcall(node), RET 4 (c20400 at both exits).
// Gates (pack asm dump): 0x005200e5-0e7 EAX=[node+0x00] (file), mode=[file+0x28];
// mode!=0: obj=[node+0x18] sinfo; [sinfo+0x00] = stream file object, seek it
// (vtable+0x10) to [sinfo+0x04] with origin 0, then zero WORDs at
// [sinfo+0x24]+0x08/+0x0a (WAVEFORMATEX nAvgBytesPerSec/nBlockAlign area) and
// [sinfo+0x08]=0. mode==0: CALL [0x006007c0] = mmioSeek([sinfo+0x00],[sinfo+0x04],0)
// (3 pushes RET 0xc stdcall) - the rebuild uses the SAME import slot, then
// [sinfo+0x08]=0. Arms: file=0 fault; VFS seek on the mock (log 'SEEK'+off+origin);
// mmio with handle 0 and 1 (both invalid -> winmm returns -1, ignored by the
// original: the CALL has no result test, so both sides only run the tail store);
// VFS with stream object 0 -> fault at the vtable load 0x005200f9. Handles 0/1
// only: an arbitrary garbage handle could fault inside winmm.
typedef void (__attribute__((stdcall)) *MswResetPos_t)(void *);
RE_SELFTEST(0x005200e0, "Sound_ResetStreamPos", 160)
{
    uint8_t *node = (uint8_t *)st.buf(0, 0x28);
    uint8_t *sinfo = (uint8_t *)st.buf(1, 0x30);
    uint8_t *file = (uint8_t *)st.buf(2, 0x30);
    uint8_t *sobj = (uint8_t *)st.buf(3, 0x30);
    uint32_t vtl[8] = {0};                       // mock Seek vtable (stack, not compared)
    uint8_t *vt = (uint8_t *)vtl;
    uint8_t *wfx = (uint8_t *)st.buf(5, 0x10);
    st.fill(sinfo, 0x30);
    st.fill(file, 0x30);
    st.fill(wfx, 0x10);
    *(uint32_t *)(sinfo + 0x24) = (uint32_t)(uintptr_t)wfx;
    *(uint32_t *)node = (uint32_t)(uintptr_t)file;
    *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
    *(uint32_t *)vt = 0;
    *(uint32_t *)(vt + 0x10) = (uint32_t)(uintptr_t)&MswFile_Seek;
    uint32_t pick = st.range(0, 4);
    if (pick == 0) {
        *(uint32_t *)(sinfo + 0x00) = 0u;            // VFS arm, stream obj NULL -> fault
        *(uint32_t *)(file + 0x28) = 1u;
        *(uint32_t *)(sinfo + 0x04) = st.rand();
    } else if (pick <= 2) {
        *(uint32_t *)(file + 0x28) = 1u;             // VFS seek arm
        *(uint32_t *)sobj = (uint32_t)(uintptr_t)vt;
        *(uint32_t *)(sinfo + 0x00) = (uint32_t)(uintptr_t)sobj;
        *(uint32_t *)(sinfo + 0x04) = st.rand();
    } else {
        *(uint32_t *)(file + 0x28) = 0u;             // mmio arm, handle 0 or 1
        *(uint32_t *)(sinfo + 0x00) = pick - 3u;
        *(uint32_t *)(sinfo + 0x04) = st.rand();
    }
    st.call<MswResetPos_t>(pick == 4 ? (void *)0 : (void *)node);
}

// =======================================================================================
// WIP PARKED (session 557, M136w): the tests below all report BAD "all cases faulted
// the same way on both sides" for a cause NOT yet understood (FABLE_QUEUE Q87; full
// evidence in logs/maya_progress.md session 557). The enabling findings they encode
// (MinGW dsound.h = the 1998 vtable slots; twin stdcall/itcall stubs picked by
// st.side; mock vtables on the body stack because compared st.buf buffers hold
// side-dependent twin pointers; node buffers must be 0x38; the Strat_atexit init
// branch faults on the harness heap) ARE verified this session and should be reused.
// =======================================================================================
#if 0
// 0x005208a0 Sound_Play: __thiscall(self unused, handle, loop), RET 8 (c20800).
// valid(h) = h && [h] && [[h]+0x28] == [h+4] (0x005208a0-0x005208be SETZ), then
// node+0x18 (streamInfo) must be != 0 (0x005208ca JZ -> -1); writes node+0x20=1,
// node+0x14=loop (raw dword), streamInfo+0x0c=2; the size gate (DEREF CHAIN FIXED
// in M144-22, session 544) reads soundObj+0x04 = SoundObject::dataSize with
// soundObj = [node+0x00] — 0x005208e4 8b00 reloads node, 0x005208e6 8b10 loads
// node->soundObj, 0x005208e8 CMP [soundObj+0x04],0x2b140 (TWO loads from node;
// the old fixture put the value one deref deeper, at dsBuffer+0x04 — the decoy
// bufObj+0x04 below now catches a regression); flags = (size <= 0x2b140 &&
// loop==0) ? 0 : 1 (0x005208ef JA / 0x005208f3 JNZ -> PUSH 1 arm); Play pair on
// node+0x1c (0x005208f5) as (obj,0,0,flags) RET 0x10 both sides. Return masked.
// Arms: invalid x3; sinfo=0 -> -1 without Play; size<=/>0x2b140 boundary;
// loop 0/nonzero; soundObj=0 -> fault at 0x005208e6 (vtable load of the chain);
// ds(node+0x1c)=0 -> fault at the Play vtable load.
typedef int (__attribute__((thiscall)) *MswPlay_t)(void *, void *, int);
RE_SELFTEST(0x005208a0, "Sound_Play", 200)
{
    uint8_t *h = (uint8_t *)st.buf(0, 8);
    uint8_t *node = (uint8_t *)st.buf(1, 0x38);  // SoundNode is 0x38: +0x28 must be INSIDE
    uint8_t *sinfo = (uint8_t *)st.buf(2, 0x10);
    uint8_t *soundObj = (uint8_t *)st.buf(3, 0x20);
    uint8_t *bufObj = (uint8_t *)st.buf(4, 0x20);
    uint8_t *ds = (uint8_t *)st.buf(5, 0x18);
    uint8_t *selfb = (uint8_t *)st.buf(6, 8);
    uint32_t vtl[13] = {0};                      // Play cell only (stack, not compared)
    uint8_t *vt = (uint8_t *)vtl;
    st.fill(node, 0x38);
    st.fill(sinfo, 0x10);
    st.fill(soundObj, 0x20);
    st.fill(bufObj, 0x20);
    *(uint32_t *)(vt + 0x30) = (uint32_t)(uintptr_t)&MswDs_Play;
    *(uint32_t *)ds = (uint32_t)(uintptr_t)vt;
    uint32_t pick = st.range(0, 9);
    uint32_t tag = *(uint32_t *)(node + 0x28);
    int loop;
    switch (pick) {
    case 0: h[0] = 0; h[1] = st.rand(); loop = 0; break;
    case 1: h[0] = 0; h[1] = st.rand(); loop = st.rand(); break;
    case 2: h[0] = (uint32_t)(uintptr_t)node; h[1] = tag ^ 1u; loop = (int)st.rand(); break;
    case 3: // sinfo NULL -> -1, no writes before the 0x005208ca JZ
        h[0] = (uint32_t)(uintptr_t)node; h[1] = tag; loop = 0;
        *(uint32_t *)(node + 0x18) = 0; break;
    case 4: // chain object node+0x00 = 0 -> fault at 0x005208e6 MOV EDX,[EAX]
        h[0] = (uint32_t)(uintptr_t)node; h[1] = tag; loop = 0;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
        *(uint32_t *)node = 0; break;
    case 5: // Play object node+0x1c = 0 -> fault at the vtable load 0x005208fe
        h[0] = (uint32_t)(uintptr_t)node; h[1] = tag; loop = 0;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
        *(uint32_t *)node = (uint32_t)(uintptr_t)soundObj;
        *(uint32_t *)soundObj = (uint32_t)(uintptr_t)bufObj;   // dsBuffer (deref decoy)
        // gate level = soundObj+0x04 = dataSize (0x005208e8); bufObj+0x04 is one
        // deref too deep - set the two on OPPOSITE sides of the boundary so a
        // re-introduced extra deref flips the flags observable at ds+0x10.
        *(uint32_t *)(soundObj + 0x04) = st.range(0, 0x2b140);
        *(uint32_t *)(bufObj + 0x04) = 0x2b141u;
        *(uint32_t *)(node + 0x1c) = 0; break;
    default: {
        h[0] = (uint32_t)(uintptr_t)node; h[1] = tag;
        loop = (pick & 1) ? (int)st.range(0, 0x7fffffff) : 0;
        if (pick & 1) loop |= 1;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
        *(uint32_t *)node = (uint32_t)(uintptr_t)soundObj;
        *(uint32_t *)soundObj = (uint32_t)(uintptr_t)bufObj;   // dsBuffer (deref decoy)
        // boundary values around 0x2b140 at the ASM level (soundObj+0x04); the
        // too-deep bufObj+0x04 keeps the opposite side (M144-22).
        if (pick & 2) {
            *(uint32_t *)(soundObj + 0x04) = st.range(0x2b141, 0x2b141u + 0x8000u);
            *(uint32_t *)(bufObj + 0x04) = st.range(0, 0x2b140);
        } else {
            *(uint32_t *)(soundObj + 0x04) = st.range(0, 0x2b140);
            *(uint32_t *)(bufObj + 0x04) = st.range(0x2b141, 0x2b141u + 0x8000u);
        }
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds;
        break;
    }
    }
    uint32_t r = (uint32_t)st.call<MswPlay_t>(selfb, h, loop);
    st.ret((uint8_t)r);
}

// 0x00520930 Sound_Pause: __thiscall(self unused, handle), RET 4.
// valid (0x00520935-0x0052094f SETZ) else 0xff; if node+0x18 (sinfo) == 0 the
// block at 0x00520963 JZ is skipped and AL=1 still returns (0x00520977);
// otherwise Stop pair on node+0x1c (0x00520965-0x0052096b, PUSH obj RET 4) and
// sinfo+0x0c = 3 (0x00520973). node+0x1c == 0 -> fault at 0x00520969.
typedef int (__attribute__((thiscall)) *MswPause_t)(void *, void *);
RE_SELFTEST(0x00520930, "Sound_Pause", 120)
{
    uint8_t *h = (uint8_t *)st.buf(0, 8);
    uint8_t *node = (uint8_t *)st.buf(1, 0x38);  // SoundNode full size (+0x28 gen read)
    uint8_t *sinfo = (uint8_t *)st.buf(2, 0x10);
    uint8_t *ds = (uint8_t *)st.buf(3, 0x50);
    uint8_t *selfb = (uint8_t *)st.buf(4, 8);
    uint32_t vtl[20] = {0};                      // Stop cell (stack, not compared)
    uint8_t *vt = (uint8_t *)vtl;
    st.fill(node, 0x38);
    st.fill(sinfo, 0x10);
    *(uint32_t *)(vt + 0x48) = (uint32_t)(uintptr_t)&MswDs_Stop;
    *(uint32_t *)ds = (uint32_t)(uintptr_t)vt;
    uint32_t pick = st.range(0, 5);
    uint32_t tag = *(uint32_t *)(node + 0x28);
    switch (pick) {
    case 0: h[0] = 0; h[1] = st.rand(); break;
    case 1: h[0] = 0; h[1] = st.rand(); break;
    case 2: h[0] = (uint32_t)(uintptr_t)node; h[1] = tag ^ 7u; break;
    case 3: h[0] = (uint32_t)(uintptr_t)node; h[1] = tag;
        *(uint32_t *)(node + 0x18) = 0; break;            // no Stop, still 1
    case 4: h[0] = (uint32_t)(uintptr_t)node; h[1] = tag;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
        *(uint32_t *)(node + 0x1c) = 0; break;            // fault at 0x00520969
    default: h[0] = (uint32_t)(uintptr_t)node; h[1] = tag;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds; break;
    }
    uint32_t r = (uint32_t)st.call<MswPause_t>(selfb, h);
    st.ret((uint8_t)r);
}

// 0x00520980 Sound_Crossfade: __thiscall(self unused, handle, value), RET 8.
// valid else 0xff (RET 0x8 at 0x005209ab); state byte = [[node]+0x18]+0x0c is
// read WITHOUT a sinfo null check (0x005209b0-0x005209b3: sinfo==0 -> fault,
// the TEST EDX at 0x005209e6 is dead code as the rebuild note says). state 2 or
// 4 -> 0x00520a03: re-valid (always true), then node+0x09=1, node+0x0c=300,
// node+0x10=0xffffec78 (0x00520a22-0x00520a31), sinfo+0x0c=5 (0x00520a3d),
// sinfo+0x20=value (0x00520a41-0x00520a4a, arg2 at E+0x8 after the 2 pushes).
// Other states -> 0x005209c0 re-valid, then Stop pair (0x005209e6-0x005209f0)
// and sinfo+0x0c=3. Return masked.
typedef int (__attribute__((thiscall)) *MswXfade_t)(void *, void *, uint32_t);
RE_SELFTEST(0x00520980, "Sound_Crossfade", 160)
{
    uint8_t *h = (uint8_t *)st.buf(0, 8);
    uint8_t *node = (uint8_t *)st.buf(1, 0x38);  // SoundNode full size (+0x28 gen read)
    uint8_t *sinfo = (uint8_t *)st.buf(2, 0x28);
    uint8_t *ds = (uint8_t *)st.buf(3, 0x10);
    uint32_t vtl[20] = {0};                      // Stop cell (stack, not compared)
    uint8_t *vt = (uint8_t *)vtl;
    st.fill(node, 0x38);
    st.fill(sinfo, 0x28);
    *(uint32_t *)(vt + 0x48) = (uint32_t)(uintptr_t)&MswDs_Stop;
    *(uint32_t *)ds = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds;
    *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
    uint32_t tag = *(uint32_t *)(node + 0x28);
    h[0] = (uint32_t)(uintptr_t)node;
    h[1] = tag;
    uint32_t value = st.rand();
    switch (st.range(0, 5)) {
    case 0: h[0] = 0; break;                              // invalid
    case 1: h[1] = tag ^ 0x20u; break;                    // gen mismatch
    case 2: *(uint32_t *)(node + 0x18) = 0; break;        // fault at [EDX+0xc]
    case 3: sinfo[0x0c] = 2; break;                       // arm: state 2
    case 4: sinfo[0x0c] = 4; break;                       // arm: state 4
    default: sinfo[0x0c] = (uint8_t)st.range(0, 1) ? 3u : 1u; break; // Stop arm
    }
    uint32_t r = (uint32_t)st.call<MswXfade_t>((void *)st.buf(7, 0x08), h, value);
    st.ret((uint8_t)r);
}

// 0x00520a60 Sound_Stop: __thiscall(self unused, handle), RET 4.
// valid else 0xff; Stop pair on node+0x1c (0x00520a8c-0x00520a94: NO null test
// -> node+0x1c=0 faults at the vtable load 0x00520a92); then node+0x20=0
// (0x00520a9a) and AL=1. Return masked.
typedef int (__attribute__((thiscall)) *MswStop_t)(void *, void *);
RE_SELFTEST(0x00520a60, "Sound_Stop", 120)
{
    uint8_t *h = (uint8_t *)st.buf(0, 8);
    uint8_t *node = (uint8_t *)st.buf(1, 0x38);  // SoundNode full size (+0x28 gen read)
    uint8_t *ds = (uint8_t *)st.buf(2, 0x10);
    uint32_t vtl[20] = {0};                      // Stop cell (stack, not compared)
    uint8_t *vt = (uint8_t *)vtl;
    st.fill(node, 0x38);
    *(uint32_t *)(vt + 0x48) = (uint32_t)(uintptr_t)&MswDs_Stop;
    *(uint32_t *)ds = (uint32_t)(uintptr_t)vt;
    uint32_t tag = *(uint32_t *)(node + 0x28);
    uint32_t pick = st.range(0, 4);
    switch (pick) {
    case 0: h[0] = 0; h[1] = st.rand(); break;
    case 1: h[0] = (uint32_t)(uintptr_t)node; h[1] = tag ^ 3u; break;
    case 2: h[0] = (uint32_t)(uintptr_t)node; h[1] = tag;
        *(uint32_t *)(node + 0x1c) = 0; break;            // fault at 0x00520a92
    default: h[0] = (uint32_t)(uintptr_t)node; h[1] = tag;
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds; break;
    }
    uint32_t r = (uint32_t)st.call<MswStop_t>((void *)st.buf(7, 0x08), h);
    st.ret((uint8_t)r);
}

// 0x00520ab0 Sound_ReleaseNode: __thiscall(self, handle), RET 4.
// EnterCS(self+0x88c) first (0x00520abb-0x00520abc IAT [0x0060058c]); invalid
// handle -> NullSub_00403f60(0x0056f648) (0x00520ae7-0x00520aec, bare RET),
// LeaveCS (0x00520af2 [0x00600618]) and 0xff. Valid: node+0x1c != 0 -> Release
// pair (0x00520b09-0x00520b0c [EDX+0x8] PUSH obj RET 4; rebuild ds_release)
// else NullSub(0x0056f624) (0x00520b11-0x00520b16). Then the unlink:
// self+0x388 == node -> self+0x388 = node+0x34 (0x00520b1d-0x00520b2a);
// prev=node+0x30 != 0 -> prev+0x34 = node+0x34 (0x00520b32-0x00520b3c);
// next=node+0x34 != 0 -> next+0x30 = node+0x30 (0x00520b41-0x00520b4b);
// node+0x30=0 (0x00520b50), node+0x28=0 (0x00520b59); free list: head=self+0x38c
// != 0 -> head+0x30=node and node+0x34=head, else node+0x34=0
// (0x00520b60-0x00520b82); self+0x38c=node (0x00520b88); self+0x398-- (DEC at
// 0x00520b94); LeaveCS; AL=1. Return masked. The st.buf pointer cells match on
// both sides (st.buf addresses are side-stable per selftest.h).
typedef int (__attribute__((thiscall)) *MswRelNode_t)(void *, void *);
RE_SELFTEST(0x00520ab0, "Sound_ReleaseNode", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x8A4);
    uint8_t *h = (uint8_t *)st.buf(1, 8);
    uint8_t *node = (uint8_t *)st.buf(2, 0x38);
    uint8_t *prev = (uint8_t *)st.buf(3, 0x38);
    uint8_t *next = (uint8_t *)st.buf(4, 0x38);
    uint8_t *ds = (uint8_t *)st.buf(5, 0x50);
    uint32_t vtl[4] = {0};                       // Release cell (stack, not compared)
    uint8_t *vt = (uint8_t *)vtl;
    st.fill(self, 0x88c);   // NOT the CS at +0x88c: EnterCriticalSection would
                            // run on random bytes (kernel32 state; keep st.buf-zero)
    st.fill(node, 0x38);
    st.fill(prev, 0x38);
    st.fill(next, 0x38);
    *(uint32_t *)(vt + 0x08) = (uint32_t)(uintptr_t)&MswDs_Release;
    *(uint32_t *)ds = (uint32_t)(uintptr_t)vt;
    uint32_t pick = st.range(0, 3);
    uint32_t tag = *(uint32_t *)(node + 0x28);
    if (pick == 0) {                                       // invalid handle
        h[0] = 0; h[1] = st.rand();
    } else if (pick == 1) {
        h[0] = (uint32_t)(uintptr_t)node; h[1] = tag ^ 0x11u;
    } else {
        h[0] = (uint32_t)(uintptr_t)node; h[1] = tag;
        *(uint32_t *)(node + 0x1c) = st.range(0, 1) ? (uint32_t)(uintptr_t)ds : 0u;
        *(uint32_t *)(self + 0x388) = st.range(0, 1) ? (uint32_t)(uintptr_t)node
                                                     : (uint32_t)(uintptr_t)prev;
        *(uint32_t *)(node + 0x30) = st.range(0, 1) ? (uint32_t)(uintptr_t)prev : 0u;
        *(uint32_t *)(node + 0x34) = st.range(0, 1) ? (uint32_t)(uintptr_t)next : 0u;
        *(uint32_t *)(self + 0x38c) = st.range(0, 1) ? (uint32_t)(uintptr_t)next : 0u;
        *(uint32_t *)(self + 0x398) = st.rand();
    }
    uint32_t r = (uint32_t)st.call<MswRelNode_t>(self, h);
    st.ret((uint8_t)r);
    memset(self + 0x88c, 0, 0x18);
}
#endif  // M143s (session 533): still-parked node/handle tests end here

// ---------------------------------------------------------------------------
// M143s (session 533, Q87): the twin-stub block and the SoundStreamPump test
// below are UN-PARKED - the CS at self+0x88c is now initialised (the zeroed CS
// faulted in kernel32 0x76ed8f56, Q87's reported alike-fault for pump/
// ReleaseNode/PlayObject) and every dsound cell reached from a 1998 callee
// (Refill's Lock/Unlock, ReleaseNode's Release) holds the STDCALL stub on BOTH
// sides, because in default selftest mode the nested callees run as 1998 code
// on both sides; the twin-by-st.side rule is only right for cells the pump
// itself calls (rebuilt C = itcall on side 1, 1998 = stdcall on side 0).
// ---------------------------------------------------------------------------
// Twin stubs for the C++-method call sites of the rebuilt SoundStreamPump and
// SoundPlayObject. The rebuild calls MinGW IDirectSoundBuffer methods (itcall:
// ECX=this, RET = 4 * stack args); the 1998 code pushes `this` (stdcall, RET =
// 4 * (stack args incl. this)). MinGW dsound.h gives the SAME vtable slots as
// the 1998 asm (see the session-557 note above), so one mock vtable cell works
// for both sides if the body puts the stdcall twin in it for side 0 and the
// itcall twin for side 1 (st.side). Identical observable writes per method.
#define M557_KSTOP  0x504F5453u // 'S','T','O','P'
#define M557_KPLAY  0x59414C50u // 'P','L','A','Y'
#define M557_KSCP   0x30504353u // 'S','C','P','0'
#define M557_KSVOL  0x4C4F5653u // 'S','V','O','L'
#define M557_KSPAN  0x004E4150u // 'P','A','N',0
#define M557_KGVOL  0x4C4F5647u // 'G','V','O','L'
#define M557_KGST   0x30545347u // 'G','S','T','0'
#define M557_KGCP   0x30504347u // 'G','C','P','0'
#define M557_KLOCK  0x4B434F4Cu // 'L','O','C','K'
#define M557_KUNLK  0x004C4E55u // 'U','N','L',0

// M143s (session 557 helper, FIXED this session): the twin-by-side rule is wrong for
// this DLL. objdump of the COMPILED rebuild proves it: SoundStreamPump at
// 0x6d35d027-0x6d35d03f (GetCurrentPosition) and 0x6d35d077-0x6d35d087 (GetStatus)
// emits `mov 0x1c(%eax),%eax; mov (%eax),%edx; mov %eax,(%esp); call *0x10(%edx)` /
// `call *0x24(%edx)` - `this` PUSHED as the first stack argument, callee-clean, which
// is exactly the 1998 form (0x0051fc34 / 0x0051fdf8). MinGW's dsound.h declares the
// COM methods WINMETHOD-style (stdcall with an explicit This), not g++ itcall, so the
// STDCALL twin belongs in the cell for BOTH sides. Handing side 1 the itcall twin
// left the pushed `this` on the stack: the stub's RET popped it as a return address
// and the following marker store ran through a code pointer - the
// c0000005-at-dinput+0x144e90 FAIL this session chased. `fi` is kept in the
// signature so the parked bodies still compile.
static void Msw557_vt(re_st_ctx &st, uint8_t *vt, uint32_t off, uintptr_t fs,
                      uintptr_t fi)
{
    (void)st; (void)fi;
    *(uint32_t *)(vt + off) = (uint32_t)fs;
}
static int32_t __attribute__((thiscall)) Msw557_Stop_i(void *self)
{ *(uint32_t *)((uint8_t *)self + 0x08) = M557_KSTOP; return 0; }
static int32_t __attribute__((thiscall)) Msw557_Play_i(void *self, uint32_t, uint32_t,
                                                       uint32_t flags)
{
    uint8_t *d = (uint8_t *)self;
    *(uint32_t *)(d + 0x0c) = M557_KPLAY;
    *(uint32_t *)(d + 0x10) = flags;
    return 0;
}
// SetCurrentPosition: 1998 0x0051ff98-0x0051ff9a PUSH EBX/PUSH obj CALL [EDX+0x34]
// -> RET 8; rebuild SetCurrentPosition(0) itcall RET 4.
static int32_t __attribute__((stdcall)) Msw557_SCP_s(void *self, uint32_t pos)
{ uint8_t *d = (uint8_t *)self; *(uint32_t *)(d + 0x1c) = M557_KSCP; *(uint32_t *)(d + 0x20) = pos; return 0; }
static int32_t __attribute__((thiscall)) Msw557_SCP_i(void *self, uint32_t pos)
{ uint8_t *d = (uint8_t *)self; *(uint32_t *)(d + 0x1c) = M557_KSCP; *(uint32_t *)(d + 0x20) = pos; return 0; }
// SetVolume: 1998 0x0051ff10 CALL [EDX+0x3c] after PUSH vol/PUSH obj -> RET 8;
// rebuild SetVolume(v) itcall RET 4.
static int32_t __attribute__((stdcall)) Msw557_SVol_s(void *self, int32_t v)
{ uint8_t *d = (uint8_t *)self; *(uint32_t *)(d + 0x24) = M557_KSVOL; *(uint32_t *)(d + 0x28) = (uint32_t)v; return 0; }
static int32_t __attribute__((thiscall)) Msw557_SVol_i(void *self, int32_t v)
{ uint8_t *d = (uint8_t *)self; *(uint32_t *)(d + 0x24) = M557_KSVOL; *(uint32_t *)(d + 0x28) = (uint32_t)v; return 0; }
// SetPan (SoundPlayObject 0x005207c6 CALL [ECX+0x40] after PUSH pan/PUSH obj ->
// RET 8): rebuild SetPan(p) itcall RET 4.
static int32_t __attribute__((stdcall)) Msw557_SPan_s(void *self, int32_t p)
{ uint8_t *d = (uint8_t *)self; *(uint32_t *)(d + 0x2c) = M557_KSPAN; *(uint32_t *)(d + 0x30) = (uint32_t)p; return 0; }
static int32_t __attribute__((thiscall)) Msw557_SPan_i(void *self, int32_t p)
{ uint8_t *d = (uint8_t *)self; *(uint32_t *)(d + 0x2c) = M557_KSPAN; *(uint32_t *)(d + 0x30) = (uint32_t)p; return 0; }
// GetVolume: 1998 0x0051fe2d-0x0051ff10? site 0x0051fe2d CALL [ECX+0x18] after
// PUSH &g_PumpCurVolume/PUSH obj -> RET 8. The value written = the ds buffer's
// +0x20 cell (pinned by the body); Msw557_GVolE_* fails (RET non-zero) -> the
// volume block is skipped (0x0051fe32 TEST EAX,EAX JNZ -> 0x0051ff13).
static int32_t __attribute__((stdcall)) Msw557_GVol_s(void *self, int32_t *v)
{ *v = (int32_t)*(uint32_t *)((uint8_t *)self + 0x20); *(uint32_t *)((uint8_t *)self + 0x34) = M557_KGVOL; return 0; }
static int32_t __attribute__((thiscall)) Msw557_GVol_i(void *self, int32_t *v)
{ *v = (int32_t)*(uint32_t *)((uint8_t *)self + 0x20); *(uint32_t *)((uint8_t *)self + 0x34) = M557_KGVOL; return 0; }
static int32_t __attribute__((stdcall)) Msw557_GVolE_s(void *self, int32_t *v)
{ (void)v; *(uint32_t *)((uint8_t *)self + 0x34) = M557_KGVOL; return 1; }
static int32_t __attribute__((thiscall)) Msw557_GVolE_i(void *self, int32_t *v)
{ (void)v; *(uint32_t *)((uint8_t *)self + 0x34) = M557_KGVOL; return 1; }
// GetStatus: 1998 0x0051fdf8 CALL [ECX+0x24] after PUSH &g_PumpBufferStatus/
// PUSH obj -> RET 8; the value = ds buffer +0x1c cell.
static int32_t __attribute__((stdcall)) Msw557_GST_s(void *self, uint32_t *s)
{ *s = *(uint32_t *)((uint8_t *)self + 0x1c); *(uint32_t *)((uint8_t *)self + 0x38) = M557_KGST; return 0; }
static int32_t __attribute__((thiscall)) Msw557_GST_i(void *self, uint32_t *s)
{ *s = *(uint32_t *)((uint8_t *)self + 0x1c); *(uint32_t *)((uint8_t *)self + 0x38) = M557_KGST; return 0; }
// GetCurrentPosition: 1998 0x0051fc34 CALL [EDX+0x10] after PUSH &g_PumpWritePos,
// PUSH &g_PumpPlayPos, PUSH obj -> RET 0xc (arg1=&playPos, arg2=&writePos);
// rebuild itcall RET 8. Values = ds buffer +0x14/+0x18 cells.
static int32_t __attribute__((stdcall)) Msw557_GCP_s(void *self, uint32_t *pp, uint32_t *wp)
{ uint8_t *d = (uint8_t *)self; *pp = *(uint32_t *)(d + 0x14); *wp = *(uint32_t *)(d + 0x18); *(uint32_t *)(d + 0x3c) = M557_KGCP; return 0; }
static int32_t __attribute__((thiscall)) Msw557_GCP_i(void *self, uint32_t *pp, uint32_t *wp)
{ uint8_t *d = (uint8_t *)self; *pp = *(uint32_t *)(d + 0x14); *wp = *(uint32_t *)(d + 0x18); *(uint32_t *)(d + 0x3c) = M557_KGCP; return 0; }
static int32_t __attribute__((thiscall)) Msw557_Release_i(void *self)
{ *(uint32_t *)((uint8_t *)self + 0x40) = 0x454C4552u; return 0; }
// Lock (SoundStreamRefill; used here from the pump's crossfade Refill): 1998
// 0x0051f796-0x0051f79a CALL [EDX+0x2c] after 8 pushes -> RET 0x20, i.e.
// (this, offset, cb, &pv1, &cb1, &pv2, &cb2, flags) - the same 7 args MinGW
// declares. FAIL arm: returns 1 and still fills the four out-params with fixed
// values so the later Unlock args (refill's own stack slots) are defined and
// side-equal (no UNINIT class).
static int32_t __attribute__((stdcall)) Msw557_Lock_s(void *self, uint32_t off, uint32_t cb,
                                                      void **pv1, uint32_t *b1, void **pv2,
                                                      uint32_t *b2, uint32_t)
{
    uint8_t *d = (uint8_t *)self;
    (void)off;
    *pv1 = (void *)(uintptr_t)0x5A5A0000u; *b1 = cb; *pv2 = 0; *b2 = 0;
    *(uint32_t *)(d + 0x44) = M557_KLOCK;
    return 1;
}
static int32_t __attribute__((thiscall)) Msw557_Lock_i(void *self, uint32_t off, uint32_t cb,
                                                       void **pv1, uint32_t *b1, void **pv2,
                                                       uint32_t *b2, uint32_t)
{
    uint8_t *d = (uint8_t *)self;
    (void)off;
    *pv1 = (void *)(uintptr_t)0x5A5A0000u; *b1 = cb; *pv2 = 0; *b2 = 0;
    *(uint32_t *)(d + 0x44) = M557_KLOCK;
    return 1;
}
// Unlock: 1998 0x0051f940 CALL [vtable+0x4c] after 5 pushes (pv1,cb1,pv2,cb2,
// this) -> RET 0x14; rebuild itcall 4 args RET 0x10.
static int32_t __attribute__((stdcall)) Msw557_Unlock_s(void *self, void *, uint32_t,
                                                        void *, uint32_t)
{ *(uint32_t *)((uint8_t *)self + 0x48) = M557_KUNLK; return 0; }
static int32_t __attribute__((thiscall)) Msw557_Unlock_i(void *self, void *, uint32_t,
                                                         void *, uint32_t)
{ *(uint32_t *)((uint8_t *)self + 0x48) = M557_KUNLK; return 0; }

#if 0  // still parked (Q87): SoundPlayObject needs the same CS + stdcall-cell fix
// 0x005205a0 SoundPlayObject: __thiscall(self, soundObj, channelEntry,
// outHandle, volume, pan), RET 0x14 (c21400 at every exit; return byte AL:
// 1 on success, 0xff on refusal -> masked). Asm gates (pack dump):
// init-flag branch + atexit 0x005284d0 (0x005205b0-0x005205d5);
// EnterCS [0x0060058c]; ESI=[self+0x388] activeHead (0x005205ed);
// soundObj==0 -> out={0,0} (0x005205f9-0x00520605) + LeaveCS + 0xff;
// soundObj+0x00==0 -> SoundCreateBuffer 0x00520f10 (0x00520626) then re-test
// -> NOT armed (heap/dsound teardown inside, same class as the 0x00520150 skip);
// cooldown gate (0x00520646-0x0052067d): channelEntry+0x18 (retriggerCooldown)
// != 0 && soundObj+0x0c (lastPlayTime) != 0 -> clock: [0x005bd960]!=0 ->
// NOW=[0x005bd964], else GetTickCount-[0x005bd968] (the GetTickCount arm would
// be NONDET, so [0x005bd960] is pinned 1); NOW < lastPlayTime+cooldown -> 0xff.
// mode = channelEntry[0x02] & 7 (0x00520696-0x005206ac switch table 0x0052087c):
// 1/2 scan the activeHead list for node+0x00 == soundObj (0x005206b9-0x005206d5);
// found && isPlaying(+0x20 byte)==1: mode 2 (0x005206ee-0x0052075f) gate bytes:
// NOW vs node+0x2c (gateDeadline) picks channelEntry[0x05]/[0x04]
// (after/beforeGate, node+0x04 = the node's channelEntry), SETGE vs
// channelEntry[0x03] (priority, signed byte compare 0x00520723-0x0052072b),
// fail -> fail_out; pass -> GetCurrentPosition (0x00520741, locals) vs
// soundObj+0x04 (dataSize) >> 4 (0x0052074d-0x00520752 JBE -> success, else
// SetCurrentPosition(0) 0x0052075f). mode 1 found isPlaying==1 (0x00520767):
// loopCount(+0x14)=1, SetVolume, SetPan, Play(0,0,1). found isPlaying!=1
// (0x0052079c): isPlaying=1, loopCount=0, SCP(0), SetVolume, SetPan, Play(0,0,0).
// mode 0/3/4 or not-found -> SoundCreateNode 0x00520150 NOT armed (fresh heap
// node, Q63 skip note at the 0x00520150 head); modes >4 (0x005206ac JA) jump
// straight to success_out writing out={activeHead, [activeHead+0x28]} ->
// activeHead=0 + out!=0 faults at 0x0052085c (armed). ds calls use the twin
// stubs (C++ itcall sites vs 1998 push sites, slots equal per dsound.h).
typedef int (__attribute__((thiscall)) *MswPlayObj_t)(void *, void *, void *,
                                                      void *, int32_t, int32_t);
RE_SELFTEST(0x005205a0, "SoundPlayObject", 240)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x8A4);
    uint8_t *node = (uint8_t *)st.buf(1, 0x38);
    uint8_t *obj = (uint8_t *)st.buf(2, 0x18);
    uint8_t *chn = (uint8_t *)st.buf(3, 0x20);
    uint8_t *out = (uint8_t *)st.buf(4, 8);
    uint8_t *ds = (uint8_t *)st.buf(5, 0x50);
    uint32_t vtl[0x15] = {0};                    // mock dsound vtable (stack, not compared)
    uint8_t *vt = (uint8_t *)vtl;
    st.fill(self, 0x88c);           // CS at +0x88c stays zeroed (kernel state)
    st.fill(node, 0x38);
    st.fill(obj, 0x18);
    st.fill(chn, 0x20);
    st.fill(out, 8);
    memset(vt, 0, 0x54);
    *(uint32_t *)ds = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)(self + 0x388) = 0;
    // skip the first-call atexit branch (SmartHeap fault under the harness,
    // same reason as the g_PumpInitFlag note in the pump test below)
    *(uint8_t *)(uintptr_t)0x005eff98 = 1;   // g_PlayObjInitFlag
    *(uint32_t *)(uintptr_t)0x005eff68 = 0;  // g_PlayObjTempHandle
    *(uint32_t *)(uintptr_t)0x005eff6c = 0;
    // clock: never call GetTickCount (NONDET); deterministic [0x005bd964]
    *(uint32_t *)(uintptr_t)0x005bd960 = 1u;
    *(uint32_t *)(uintptr_t)0x005bd964 = st.rand();
    *(uint32_t *)(uintptr_t)0x005bd968 = st.rand();
    uint32_t pick = st.range(0, 6);
    uint32_t vol = st.rand(), pan = st.rand();
    void *outp = st.range(0, 1) ? (void *)out : (void *)0;
    uint32_t now = *(uint32_t *)(uintptr_t)0x005bd964;
    switch (pick) {
    case 0:                                            // soundObj NULL
        break;
    case 1: {                                          // cooldown gate
        *(uint32_t *)(obj + 0x00) = 0x5A5A0001u;       // dsBuffer != 0
        uint32_t L = st.range(0, 0x7FFFFFFFu), C = st.range(1, 1000);
        *(uint32_t *)(obj + 0x0c) = L;
        *(uint32_t *)(chn + 0x18) = C;
        if (st.range(0, 1))
            *(uint32_t *)(uintptr_t)0x005bd964 = L;    // NOW < L+C -> refuse
        else
            *(uint32_t *)(uintptr_t)0x005bd964 = L + C;// NOW >= L+C -> pass
        *(uint8_t *)(chn + 0x02) = 5;                  // pass -> default arm
        *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)node;
        break;
    }
    case 2:                                            // modes 5..7 via activeHead
        *(uint8_t *)(chn + 0x02) = (uint8_t)st.range(5, 7);
        *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)node;
        break;
    case 3:                                            // activeHead 0, out 0
        *(uint8_t *)(chn + 0x02) = (uint8_t)st.range(5, 7);
        outp = 0;
        break;
    case 4:                                            // activeHead 0 -> fault
        *(uint8_t *)(chn + 0x02) = (uint8_t)st.range(5, 7);
        outp = (void *)out;
        break;
    case 5: {                                          // found node, not playing
        *(uint32_t *)(obj + 0x00) = 0x5A5A0001u;
        *(uint8_t *)(chn + 0x02) = (uint8_t)st.range(1, 2);
        *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)node;
        *(uint32_t *)node = (uint32_t)(uintptr_t)obj;  // list match
        node[0x20] = 0;                                // isPlaying != 1
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds;
        Msw557_vt(st, vt, 0x34, (uintptr_t)&Msw557_SCP_s, (uintptr_t)&Msw557_SCP_i);
        Msw557_vt(st, vt, 0x3c, (uintptr_t)&Msw557_SVol_s, (uintptr_t)&Msw557_SVol_i);
        Msw557_vt(st, vt, 0x40, (uintptr_t)&Msw557_SPan_s, (uintptr_t)&Msw557_SPan_i);
        Msw557_vt(st, vt, 0x30, (uintptr_t)&MswDs_Play, (uintptr_t)&Msw557_Play_i);
        break;
    }
    default: {                                         // found node, playing=1
        *(uint32_t *)(obj + 0x00) = 0x5A5A0001u;
        *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)node;
        *(uint32_t *)node = (uint32_t)(uintptr_t)obj;
        node[0x20] = 1;
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds;
        if (st.range(0, 1)) {                          // mode 1: LV=1, Play(1)
            *(uint8_t *)(chn + 0x02) = 1;
            Msw557_vt(st, vt, 0x3c, (uintptr_t)&Msw557_SVol_s, (uintptr_t)&Msw557_SVol_i);
            Msw557_vt(st, vt, 0x40, (uintptr_t)&Msw557_SPan_s, (uintptr_t)&Msw557_SPan_i);
            Msw557_vt(st, vt, 0x30, (uintptr_t)&MswDs_Play, (uintptr_t)&Msw557_Play_i);
        } else {                                       // mode 2: gate + position
            *(uint8_t *)(chn + 0x02) = 2;
            *(uint32_t *)(node + 0x04) = (uint32_t)(uintptr_t)chn; // node chan
            *(uint32_t *)(node + 0x2c) = now;          // CMP JBE -> beforeGate byte
            if (st.range(0, 1)) {                      // refuse: priority too low
                chn[0x03] = 10;
                chn[(now <= *(uint32_t *)(node + 0x2c)) ? 0x04 : 0x05] = 5;
            } else {                                   // pass -> position test
                chn[0x03] = 0;
                chn[0x04] = chn[0x05] = 120;
                uint32_t dsz = st.range(0, 0x7FFFFFFFu);
                *(uint32_t *)(obj + 0x04) = dsz;
                Msw557_vt(st, vt, 0x10, (uintptr_t)&Msw557_GCP_s, (uintptr_t)&Msw557_GCP_i);
                if (st.range(0, 1)) {                  // playPos <= dsz>>4 -> no SCP
                    *(uint32_t *)(ds + 0x14) = dsz >> 4;
                } else {                               // > -> SetCurrentPosition(0)
                    *(uint32_t *)(ds + 0x14) = (dsz >> 4) + 1u;
                    Msw557_vt(st, vt, 0x34, (uintptr_t)&Msw557_SCP_s, (uintptr_t)&Msw557_SCP_i);
                }
                *(uint32_t *)(ds + 0x18) = 0;          // writePos cursor (unused gate)
            }
        }
        break;
    }
    }
    // channelEntry+0x18 == 0 skips the cooldown gate for every arm except 1
    if (pick != 1) *(uint32_t *)(chn + 0x18) = 0;
    uint32_t r = (uint32_t)st.call<MswPlayObj_t>(self, (pick == 0) ? (void *)0 : (void *)obj,
                                                 chn, outp, (int32_t)vol, (int32_t)pan);
    st.ret((uint8_t)r);
    memset(self + 0x88c, 0, 0x18);
}

#endif  // M143s: SoundPlayObject stays parked; the pump below is armed
// 0x0051fba0 SoundStreamPump: __thiscall(SoundManager*), RET (51fba0 PUSH ECX ->
// 5200cd POP ECX/RET; the CS pointer survives at slot E-0x4). First-call branch
// 0x0051fba1-0x0051fbd3: g_PumpInitFlag(byte [0x005eff74])&1==0 -> |=1, temp
// handle [0x005eff88/8c]={0,0}, atexit(0x005200d0 stub) 0x005284d0. EnterCS;
// EAX=[self+0x388] -> g_PumpCurNode (0x0051fbef), ==0 -> LeaveCS/RET. Loop
// 0x0051fbfa: g_PumpNextNode = node+0x34; byte node+0x20 (isPlaying)==0 ->
// 0x00520082; node+0x18 (streamInfo) != 0 -> STREAM arm:
//   [0x005effc0]=1, refillStatus [0x005eff50]=0, GetCurrentPosition pair
//   (0x0051fc34, args &g_PumpPlayPos 0x005effb4 / &g_PumpWritePos 0x005eff2c);
//   playPos==0 && sinfo state byte +0x0c==1 -> DestroyStream arm NOT armed
//   (Sound_DestroyStream 0x00520bb0 is another chunk's function, untested);
//   else (0x0051fc9d): threshold=node+0x24 writePos + sinfo+0x10 chunk;
//   playPos > threshold -> Refill(self,node,playPos); playPos < writePos ->
//   Refill(self,node,sinfo+0x14 bufferSize) (the latter would enter the Lock
//   main path of Refill - NOT armed from the stream arm; the crossfade arm
//   arms the Lock-FAIL main path instead); neither -> no Refill call.
//   stopArmed byte sinfo+0x1c + playPos > sinfo+0x18 stopCursor -> DestroyStream
//   arm (pinned stopArmed=0). refillStatus == -1 -> DestroyStream (Refill arms
//   return 0 -> skipped).
// STREAM==0 -> non-stream arm 0x0051fd95: loopCount(node+0x14) > 0 ->
//   GetCurrentPosition; g_PumpPlayPos < node+0x24 -> DEC loopCount; node+0x24 =
//   g_PumpPlayPos; loopCount==0 -> Play(0,0,0) pair (0x0051fde5 [EDX+0x30]).
//   Then GetStatus pair (0x0051fdf8 [ECX+0x24]); status 0 or 2 -> node+0x20=0.
// fadeDir byte node+0x09 != 0 (0x0051fe17) -> GetVolume pair (0x0051fe2d
// [ECX+0x18]); S_OK: vol=g_PumpCurVolume vs node+0x10 target / node+0x0c step
// (0x0051fe46 JLE -> increase arm fee6: vol+=step, clamp at target +
// fadeDir=0 0x0051fef5-0x0051fefb; fall-through decrease: vol-=step,
// newvol<=target -> fadeDir==-1 DestroyStream arm NOT armed, else clamp
// 0x0051febb-0x0051fec1); trigger check (0x0051fecf-0x0051fedf):
// sinfo+0x20 crossfadeNext != 0 && vol <= -2500 (0x0051fed7 CMP ECX,0xfffff63c
// JG) -> ESI=1; SetVolume pair (0x0051ff09 [EDX+0x3c] with g_PumpCurVolume);
// fadeDir==0 && sinfo state==5 -> Stop + state=3 (0x0051ff18-0x0051ff37,
// sinfo deref WITHOUT null test -> fadeDir must reach 0 only with sinfo != 0);
// ESI==1 -> crossfade block (0x0051ff40-0x0052007d): cf=[sinfo+0x20] handle,
// validity [ [cf] +0x28 ]==cf[4]; [cfNode+0x18]!=0 -> Stop pair + state2=3;
// state2=2 (0x0051ff79-0x0051ff7e); Sound_ResetStreamPos 0x005200e0 (direct
// CALL, differential); cfNode+0x24=0 (0x0051ff8f); SetCurrentPosition(0) pair
// (0x0051ff98-0x0051ff9a [EDX+0x34]); Refill(cfNode, sinfo2+0x14 bufferSize)
// (0x0051ffa2-0x0051ffa9 -> target==bufferSize -> Lock-FAIL path: Lock pair
// [0x2c] returns 1 + fills the out-params (keeps the Unlock args defined),
// Unlock pair [0x4c], NullSub, -1 - result unused here); state2=3 (0x0051ffb3);
// vol2 = g_MusicVolTable_56e988[[0x005ef06c]] (0x0051ffbf-0x0051ffc8),
// SetVolume(music) pair (0x0051ffe4-0x0051ffe8); validity + [cfNode+0x18]!=0 ->
// cfNode+0x20=1, cfNode+0x14=-1, state2=2, Play(0,0,1) pair (0x0052000f-
// 0x00520031); [0x005ef06c]==0 -> validity -> Stop + state2=3 (0x00520039-
// 0x0052006e); [main sinfo+0x20]=0 (0x00520077).
// End of loop 0x00520082: [node+0x18]==0 && [node+0x20]==0 && [node+0x08]==0
// -> handle from node+0x28 and CALL Sound_ReleaseNode 0x00520ab0 (direct,
// differential; node+0x1c==0 -> NullSub path inside). Next = g_PumpNextNode.
// ALL dsound cells hold the STDCALL stub on both sides (see the Msw557_vt note: the
// compiled rebuild pushes `this` exactly like the 1998 code; slots equal per dsound.h).
// M143s OUTCOME (session 533): un-parked and PASSING 300/300 with NO fault on either
// side - all six arms (empty list, release, non-stream walk, stream+Refill
// early-return, fade, full crossfade) run. Q87's "all cases faulted the same way" had
// two causes, both fixed here: (1) the CRITICAL_SECTION at self+0x88c was left zeroed
// -> kernel32 0x76ed8f56 (now InitializeCriticalSection + the memset after the call);
// (2) the per-side twin put the itcall stub in the cell for side 1, unbalancing every
// dsound call (the stub popped the pushed `this` as a return address and its marker
// store then ran through a code pointer). What stays un-armed: the pump's
// DestroyStream arms (playPos==0 && state==1, fadeDir==-1, stopArmed) and the
// Sound_DestroyStream 0x00520bb0 callee side effects, per the arm notes below.
// The 11 pump globals ([0x005eff2c..0x005effd0]) and [0x005ef06c] are pinned;
// they hold st.buf addresses / small ints, side-stable -> full .data compare.
#define A_SINFO1 0x00   // streamInfo of the main node
#define A_CFN    0x30   // crossfade target node
#define A_SINFO2 0x68   // streamInfo of the cf node
#define A_CFH    0x98   // cf SoundNodeHandle {node, generation}
#define A_FILECF 0xa0   // cf node+0x00 "file" (ResetStreamPos deref chain)
#define A_WFXCF  0xd0   // [sinfo2+0x24] WFX word-zero target
#define A_OBJ1   0xe8   // main node+0x00 SoundObject (Refill size gate +0x04)
#define A_FOBJ   0x118  // VFS-Seek arm stream object (sinfo2+0x00)
#define A_NB     0x150  // second list node (prev / free-list head)
typedef void (__attribute__((thiscall)) *MswPump_t)(void *);
static const int32_t kLc557[4] = { -2, 0, 1, 2 };  // loopCount ladder (arm 2)
RE_SELFTEST(0x0051fba0, "SoundStreamPump", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x8A4);
    uint8_t *node = (uint8_t *)st.buf(1, 0x38);
    uint8_t *ar = (uint8_t *)st.buf(2, 0x188);
    uint8_t *ds1 = (uint8_t *)st.buf(3, 0x50);
    uint32_t vtl[0x15] = {0};                    // dsound vtable twins (stack, not compared)
    uint8_t *vt = (uint8_t *)vtl;
    uint8_t *dscf = (uint8_t *)st.buf(5, 0x50);
    uint32_t fvtl[8] = {0};                      // cf-file vtable for ResetStreamPos (stack)
    uint8_t *fvt = (uint8_t *)fvtl;
    uint8_t *sinfo1 = ar + A_SINFO1, *cfn = ar + A_CFN, *sinfo2 = ar + A_SINFO2;
    uint8_t *cfh = ar + A_CFH, *fileCf = ar + A_FILECF, *wfxCf = ar + A_WFXCF;
    uint8_t *obj1 = ar + A_OBJ1, *fobj = ar + A_FOBJ, *nB = ar + A_NB;
    st.fill(self, 0x88c);
    // Q87/M143s: the pump's EnterCriticalSection(self+0x88c) on a ZEROED
    // CRITICAL_SECTION is what made every case fault alike inside kernel32
    // (0x76ed8f56, Q87's report). Initialise it like the Refill test does and
    // wipe the kernel-written internals after the call (session-530 sanitation).
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    st.fill(node, 0x38);
    st.fill(ar, 0x188);
    st.fill(ds1, 0x10);              // cells at +0x14.. are pinned below
    st.fill(dscf, 0x10);
    memset(vt, 0, 0x54);
    *(uint32_t *)ds1 = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)dscf = (uint32_t)(uintptr_t)vt;
    *(uint32_t *)fobj = (uint32_t)(uintptr_t)fvt;
    *(uint32_t *)(fvt + 0x10) = (uint32_t)(uintptr_t)&MswFile_Seek;
    // pump scratch globals (.data, reset before each side): pin 0 so the
    // compared tail state is "what the function wrote", nothing else
    // init flag PINNED 1: the first-call branch (0x0051fbb4) registers
    // Strat_atexit 0x005284d0 -> CRT _onexit -> SmartHeap (0x00523360 ->
    // 0x00524cb0) - the harness's per-side heap teardown makes that free fault
    // (observed: every pump case AV'd at 0x00524cbd). The branch's stores are
    // pinned here directly instead; the atexit registration itself is not
    // testable (Q63-class heap interaction).
    *(uint8_t *)(uintptr_t)0x005eff74 = 1;   // g_PumpInitFlag (skip atexit branch)
    *(uint32_t *)(uintptr_t)0x005eff88 = 0;  // g_PumpTempHandle.node
    *(uint32_t *)(uintptr_t)0x005eff8c = 0;  // .generation
    *(uint32_t *)(uintptr_t)0x005eff44 = 0;  // g_PumpCurNode
    *(uint32_t *)(uintptr_t)0x005effd0 = 0;  // g_PumpNextNode
    *(uint8_t *)(uintptr_t)0x005effc0 = 0;   // g_PumpStreamActive
    *(uint32_t *)(uintptr_t)0x005eff50 = 0;  // g_PumpRefillStatus
    *(uint32_t *)(uintptr_t)0x005effb4 = 0;  // g_PumpPlayPos
    *(uint32_t *)(uintptr_t)0x005eff2c = 0;  // g_PumpWritePos
    *(uint32_t *)(uintptr_t)0x005eff58 = 0;  // g_PumpBufferStatus
    *(uint32_t *)(uintptr_t)0x005eff54 = 0;  // g_PumpCurVolume
    *(uint32_t *)(uintptr_t)0x005eff70 = 0;  // g_StreamRefillInProgress
    *(uint32_t *)(uintptr_t)0x005eff94 = st.rand(); // g_StreamRefillResult
    *(uint32_t *)(uintptr_t)0x005ef06c = st.range(0, 1); // g_MusicVolumeIdx
    g_musicStreamFix = 0;            // dinput-side; rebuild-only fix gates
    // single-node list, next=0 in every armed arm
    *(uint32_t *)(node + 0x34) = 0;
    uint32_t pick = st.range(0, 5);
    switch (pick) {
    case 0:                                         // empty activeHead
        *(uint32_t *)(self + 0x388) = 0;
        break;
    case 1: {                                       // release arm (isPlaying=0)
        *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)node;
        node[0x20] = 0;
        *(uint32_t *)(node + 0x18) = 0;
        *(uint32_t *)(node + 0x1c) = 0;             // ds NULL -> NullSub inside
        node[0x08] = (uint8_t)st.range(0, 1);       // isPaused: 0 -> release
        *(uint32_t *)(self + 0x38c) = st.range(0, 1) ? (uint32_t)(uintptr_t)nB : 0u;
        *(uint32_t *)(self + 0x398) = st.rand();    // free count DEC
        *(uint32_t *)(node + 0x30) = st.range(0, 1) ? (uint32_t)(uintptr_t)nB : 0u;
        break;
    }
    case 2: {                                       // non-stream arm
        *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)node;
        node[0x20] = 1;
        *(uint32_t *)(node + 0x18) = 0;
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds1;
        node[0x09] = 0;                             // no fade (avoids GetVolume)
        *(uint32_t *)(node + 0x14) = kLc557[st.range(0, 3)];   // loopCount
        *(uint32_t *)(node + 0x24) = st.range(1, 0x200);       // writePos cell
        *(uint32_t *)(ds1 + 0x14) = st.range(1, 0x200);        // playPos out
        *(uint32_t *)(ds1 + 0x18) = st.rand();
        *(uint32_t *)(ds1 + 0x1c) = st.range(0, 2);            // status out
        Msw557_vt(st, vt, 0x10, (uintptr_t)&Msw557_GCP_s, (uintptr_t)&Msw557_GCP_i);
        Msw557_vt(st, vt, 0x24, (uintptr_t)&Msw557_GST_s, (uintptr_t)&Msw557_GST_i);
        Msw557_vt(st, vt, 0x30, (uintptr_t)&MswDs_Play, (uintptr_t)&Msw557_Play_i);
        // M143s RULE (the twin rule depends on the CALL SITE in the rebuild, not on
        // the side): cells the rebuilt SoundStreamPump calls with C++ member syntax
        // (GetCurrentPosition/GetStatus/Play/Stop/GetVolume/SetVolume/
        // SetCurrentPosition) are itcall on side 1 and 1998-stdcall on side 0 ->
        // twin by st.side. But Release is only reached through the msound.cpp
        // wrapper `ds_release` (msound.cpp:174), which mirrors the 1998 push-this
        // form on BOTH sides: ((ULONG(__stdcall *)(void *))vt[0x08/4])(ds). So this
        // cell takes the stdcall stub for side 1 as well; the itcall twin left the
        // pushed `ds` on the stack and the following RET jumped/wrote through a code
        // address (the c0000005 at dinput+0x144e90 seen in this session's FAIL).
        *(uint32_t *)(vt + 0x08) = (uint32_t)(uintptr_t)&MswDs_Release;
        break;
    }
    case 3: {                                       // stream + Refill early-return
        *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)node;
        node[0x20] = 1;
        node[0x09] = 0;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo1;
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds1;
        *(uint32_t *)(node + 0x00) = (uint32_t)(uintptr_t)obj1;
        sinfo1[0x0c] = 2;                           // state (Refill gate)
        *(uint32_t *)(sinfo1 + 0x10) = 0x20;         // chunkSize
        *(uint32_t *)(sinfo1 + 0x14) = 0x100;        // bufferSize
        *(uint32_t *)(sinfo1 + 0x1c) = 0;            // stopArmed (no Destroy)
        *(uint32_t *)(sinfo1 + 0x20) = 0;            // no crossfade
        *(uint32_t *)(sinfo1 + 0x00) = 0;
        *(uint32_t *)(obj1 + 0x04) = 0x100;          // dataSize == bufferSize
        *(uint32_t *)(node + 0x24) = 0x10;           // writePos
        *(uint32_t *)(ds1 + 0x14) = st.range(0x60, 0xF0);  // playPos > thr, != buf
        *(uint32_t *)(ds1 + 0x18) = st.rand();
        Msw557_vt(st, vt, 0x10, (uintptr_t)&Msw557_GCP_s, (uintptr_t)&Msw557_GCP_i);
        break;
    }
    case 4: {                                       // fade (stream node)
        *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)node;
        node[0x20] = 1;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo1;
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds1;
        *(uint32_t *)(node + 0x00) = (uint32_t)(uintptr_t)obj1;
        sinfo1[0x0c] = st.range(0, 1) ? 2u : 5u;     // 5 + fadeDir->0 -> Stop arm
        *(uint32_t *)(sinfo1 + 0x10) = 0x20;
        *(uint32_t *)(sinfo1 + 0x14) = 0x100;
        *(uint32_t *)(sinfo1 + 0x1c) = 0;
        *(uint32_t *)(sinfo1 + 0x20) = 0;            // fade but no crossfade
        *(uint32_t *)(obj1 + 0x04) = 0x100;
        *(uint32_t *)(node + 0x24) = 0x10;
        *(uint32_t *)(ds1 + 0x14) = st.range(0x60, 0xF0);
        *(uint32_t *)(ds1 + 0x18) = st.rand();
        node[0x09] = 1;                             // fadeDir (never 0xff: that
                                                    // is the DestroyStream arm)
        Msw557_vt(st, vt, 0x10, (uintptr_t)&Msw557_GCP_s, (uintptr_t)&Msw557_GCP_i);
        Msw557_vt(st, vt, 0x3c, (uintptr_t)&Msw557_SVol_s, (uintptr_t)&Msw557_SVol_i);
        Msw557_vt(st, vt, 0x48, (uintptr_t)&MswDs_Stop, (uintptr_t)&Msw557_Stop_i);
        if (st.range(0, 2) == 0) {                   // GetVolume FAIL sub-arm
            *(uint32_t *)(ds1 + 0x20) = st.rand();
            Msw557_vt(st, vt, 0x18, (uintptr_t)&Msw557_GVolE_s, (uintptr_t)&Msw557_GVolE_i);
        } else if (st.range(0, 1)) {                 // increase: vol + step <= tgt
            *(uint32_t *)(ds1 + 0x20) = 100u;
            *(uint32_t *)(node + 0x0c) = 50u;        // fadeStep
            *(uint32_t *)(node + 0x10) = 200u;       // fadeTargetVol
            Msw557_vt(st, vt, 0x18, (uintptr_t)&Msw557_GVol_s, (uintptr_t)&Msw557_GVol_i);
        } else {                                     // decrease + clamp, fadeDir=0
            *(uint32_t *)(ds1 + 0x20) = 200u;
            *(uint32_t *)(node + 0x0c) = 4000u;
            *(uint32_t *)(node + 0x10) = 0xFFFFF448u; // -3000 (no trigger: cf=0)
            Msw557_vt(st, vt, 0x18, (uintptr_t)&Msw557_GVol_s, (uintptr_t)&Msw557_GVol_i);
        }
        break;
    }
    default: {                                       // full crossfade arm
        *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)node;
        node[0x20] = 1;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo1;
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds1;
        *(uint32_t *)(node + 0x00) = (uint32_t)(uintptr_t)obj1;
        sinfo1[0x0c] = 2;
        *(uint32_t *)(sinfo1 + 0x10) = 0x20;
        *(uint32_t *)(sinfo1 + 0x14) = 0x100;
        *(uint32_t *)(sinfo1 + 0x1c) = 0;
        *(uint32_t *)(sinfo1 + 0x20) = (uint32_t)(uintptr_t)cfh;  // crossfadeNext
        *(uint32_t *)(obj1 + 0x04) = 0x100;
        *(uint32_t *)(node + 0x24) = 0x10;
        *(uint32_t *)(ds1 + 0x14) = st.range(0x60, 0xF0);
        *(uint32_t *)(ds1 + 0x18) = st.rand();
        node[0x09] = 1;
        *(uint32_t *)(ds1 + 0x20) = 200u;            // current volume
        *(uint32_t *)(node + 0x0c) = 4000u;          // step -> -3800 -> clamp
        *(uint32_t *)(node + 0x10) = 0xFFFFF448u;    // target -3000 <= -2500
        Msw557_vt(st, vt, 0x10, (uintptr_t)&Msw557_GCP_s, (uintptr_t)&Msw557_GCP_i);
        Msw557_vt(st, vt, 0x18, (uintptr_t)&Msw557_GVol_s, (uintptr_t)&Msw557_GVol_i);
        Msw557_vt(st, vt, 0x3c, (uintptr_t)&Msw557_SVol_s, (uintptr_t)&Msw557_SVol_i);
        Msw557_vt(st, vt, 0x48, (uintptr_t)&MswDs_Stop, (uintptr_t)&Msw557_Stop_i);
        Msw557_vt(st, vt, 0x34, (uintptr_t)&Msw557_SCP_s, (uintptr_t)&Msw557_SCP_i);
        Msw557_vt(st, vt, 0x30, (uintptr_t)&MswDs_Play, (uintptr_t)&Msw557_Play_i);
        // M143s: Lock (+0x2c) / Unlock (+0x4c) belong to SoundStreamRefill, also a
        // msound.cpp sibling -> side 0 (1998) pushes `this` (RET 0x20 / 0x14), side 1
        // (the rebuilt C) uses itcall; the twin per st.side is what balances both.
        Msw557_vt(st, vt, 0x2c, (uintptr_t)&Msw557_Lock_s, (uintptr_t)&Msw557_Lock_i);
        Msw557_vt(st, vt, 0x4c, (uintptr_t)&Msw557_Unlock_s, (uintptr_t)&Msw557_Unlock_i);
        // crossfade target: cf handle + node + streamInfo + file chain
        uint32_t cgen = st.rand();
        *(uint32_t *)(cfn + 0x28) = cgen;
        *(uint32_t *)cfh = (uint32_t)(uintptr_t)cfn;
        *(uint32_t *)(cfh + 0x04) = cgen;
        *(uint32_t *)(cfn + 0x00) = (uint32_t)(uintptr_t)fileCf;
        *(uint32_t *)(cfn + 0x18) = (uint32_t)(uintptr_t)sinfo2;
        *(uint32_t *)(cfn + 0x1c) = (uint32_t)(uintptr_t)dscf;
        *(uint32_t *)(sinfo2 + 0x10) = 0x20;
        *(uint32_t *)(sinfo2 + 0x14) = st.range(1, 0x1000); // target == bufferSize
        *(uint32_t *)(sinfo2 + 0x18) = st.rand();
        *(uint32_t *)(sinfo2 + 0x1c) = 0;
        *(uint32_t *)(sinfo2 + 0x24) = (uint32_t)(uintptr_t)wfxCf;
        if (st.range(0, 1)) {                        // VFS Seek arm
            *(uint32_t *)(fileCf + 0x28) = 1u;
            *(uint32_t *)(sinfo2 + 0x00) = (uint32_t)(uintptr_t)fobj;
            *(uint32_t *)(sinfo2 + 0x04) = st.rand();
        } else {                                     // mmio arm, handle 0
            *(uint32_t *)(fileCf + 0x28) = 0u;
            *(uint32_t *)(sinfo2 + 0x00) = 0u;
            *(uint32_t *)(sinfo2 + 0x04) = st.rand();
        }
        break;
    }
    }
    st.call<MswPump_t>(self);
    memset(self + 0x88c, 0, 0x18);   // kernel-owned CS internals, both sides equal
}

// ===========================================================================
// session 558 (M136w chunk 2): 0x00520cb0 Sound_SetVolume, 0x00520d00
// Sound_StopFade, 0x00520bb0 Sound_DestroyStream, 0x00521e90 SoundWavLength.
//
// Harness facts re-read THIS session (src/core/selftest.h): the comparison is
// st.ret values + every st.buf + the whole .data/.bss + the exception; the
// registers kept after a call are ESP delta, EBX/ESI/EDI/EBP, x87 depth, DF —
// EAX itself is NOT compared. The msound originals return -1/1 by AL only
// (upper EAX bytes are leftovers; msound.cpp header comment), so those returns
// are st.ret'd as a byte. Sound_SetVolume's -1 is full-int (OR EAX,0xffffffff
// at 0x00520cec).
// Heap fixtures use crt_malloc (= SmartHeap 0x005230f0, crt_compat.h:92) and
// are freed BY THE FUNCTION through 0x00523220 (free_ / crt_free: the same CRT
// heap); free of an st.buf address faults the pool (chunk-2 rule), so every
// free target must be heap or 0. The heap debug region gets the st_vfs.cpp
// ignore row st.ignore(0x0056f920, 0x400).
// The CS at self+0x88c is reached by both sides through IAT slots [0x0060058c]
// / [0x00600618]; it is real-initialized per body run and st.ignore'd (owner
// thread/event transient state).
// ===========================================================================

#include <string.h>   // memset (the parked block above never compiled)

// crt_malloc via crt_compat (re.h includes crt_compat.h). Zeroed fixture helper.
static void *Msw558_heap(size_t n)
{
    void *p = crt_malloc(n);
    if (p)
        memset(p, 0, n);
    return p;
}

// Temp file under %TEMP% (name identical on both sides: same process id),
// written through kernel32 (CreateFileA/WriteFile — no CRT stdio). Used for a
// REAL HMMIO (IAT slot [0x006007b8] = mmioOpenA per the 0x0051f360 skip note;
// [0x006007c8] = mmioClose) so the DestroyStream/StopFade mmioClose sites run
// instead of faulting, and for the real WAV in the SoundWavLength test.
typedef void *(__attribute__((stdcall)) *Msw558_MmioOpen_t)(char *, void *, uint32_t);
static void *Msw558_MmioOpen(const char *path)
{
    Msw558_MmioOpen_t fn = (Msw558_MmioOpen_t)(*(void **)(uintptr_t)0x006007b8);
    return fn((char *)path, 0, 0x20);   // flag 0x20 = the value SoundWavLength uses
}

static void Msw558_TempPath(char *out, unsigned cap, const char *leaf)
{
    char dir[MAX_PATH];
    if (!GetTempPathA(MAX_PATH, dir))
        dir[0] = '.', dir[1] = 0;
    wsprintfA(out, "%s%s_%u%s", dir, "st_ms558", (unsigned)GetCurrentProcessId(), leaf);
    (void)cap;
}

static void Msw558_WriteFile(const char *path, const void *bytes, unsigned n)
{
    HANDLE hf = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hf != (HANDLE)(intptr_t)-1) {
        DWORD wr = 0;
        WriteFile(hf, bytes, n, &wr, 0);
        CloseHandle(hf);
    }
}

// 0x00520cb0 Sound_SetVolume: stdcall(h, volume) RET 8. valid(h) gate
// (0x00520cb0-0x00520cce: h, h[0]=node, node[+0x28] vs h[+4] SETZ); when valid,
// ds = node+0x1c and the call is PUSH volume / PUSH ds / CALL [ds.vt+0x3c] with
// NO caller fixup before the RET 0x8 (0x00520cde-0x00520ce9) -> the slot callee
// pops BOTH pushes (stdcall(self, volume), RET 8). The rebuilt body calls the
// same slot through an explicit __stdcall cast (msound.cpp:431) -> ONE stub
// serves both sides (no twin needed here; Q85's thiscall sites are elsewhere).
// Invalid -> OR EAX,0xffffffff = full -1; valid -> EAX = the slot's HRESULT.
static uint32_t s_sv558_calls, s_sv558_vol;
static int32_t __attribute__((stdcall)) Msw558_SVol(void *self, int32_t v)
{
    (void)self;
    s_sv558_calls++;
    s_sv558_vol = (uint32_t)v;
    return (int32_t)(0x56780000u | ((uint32_t)v & 0xffffu));
}
typedef int (__attribute__((stdcall)) *Msw558_SetVol_t)(void *, int);
RE_SELFTEST(0x00520cb0, "Sound_SetVolume", 240)
{
    uint8_t *h = (uint8_t *)st.buf(0, 8);
    uint8_t *node = (uint8_t *)st.buf(1, 0x38);
    st.fill(node, 0x38);
    *(uint32_t *)(node + 0x28) = 0x11223344u;         // pinned generation
    uint8_t *ds = (uint8_t *)st.buf(2, 8);
    uint8_t *vt = (uint8_t *)st.buf(3, 0x50);
    st.fill(vt, 0x50);
    *(uint32_t *)(vt + 0x3c) = (uint32_t)(uintptr_t)&Msw558_SVol;
    *(uint32_t *)(ds + 0x00) = (uint32_t)(uintptr_t)vt;
    // 0 h NULL -> -1; 1 handle VALID but node+0x1c left at st.fill garbage ->
    // the unguarded CALL [ds.vt+0x3c] faults (0x00520ce4) identically both sides;
    // 2 gen mismatch -> -1; 3 valid -> the stub runs and its EAX is returned.
    uint32_t pick = st.range(0, 3);
    if (pick >= 1)
        *(uint32_t *)(h + 0x00) = (uint32_t)(uintptr_t)node;
    *(uint32_t *)(h + 0x04) = pick == 2 ? 0x11223345u : 0x11223344u;
    if (pick == 3)
        *(uint32_t *)(node + 0x1c) = (uint32_t)(uintptr_t)ds;
    int vol = (int)st.rand();
    s_sv558_calls = 0;
    s_sv558_vol = 0;
    int r = st.call<Msw558_SetVol_t>(pick == 0 ? (void *)0 : (void *)h, vol);
    st.ret(r);                      // -1 exactly, or the stub HRESULT (full dwords)
    st.ret(s_sv558_calls);
    st.ret(s_sv558_vol);
}

// 0x00520d00 Sound_StopFade: thiscall(self, h) RET 4. valid gate inlined
// (0x00520d00-0x00520d24, SETZ + TEST DL; invalid -> OR AL,0xff at 0x00520d26 —
// AL only, so the return is st.ret'd masked). node+0x18 deref'd unguarded at
// 0x00520d2e (sinfo=0 faults both sides). sinfo[+0x0c]==3 -> tail-call
// Sound_DestroyStream 0x00520bb0 (1998 code runs on BOTH sides: no hooks in a
// selftest); else the fade-out arm: node+0x09=0xff, node+0x0c=100,
// node+0x10=0xffffd8f0 (0x00520d41-0x00520d53) and AL=1.
static const uint8_t kSf558State[5] = { 0, 1, 2, 4, 5 };  // every state != 3
typedef int (__attribute__((thiscall)) *Msw558_StopFade_t)(void *, void *);
RE_SELFTEST(0x00520d00, "Sound_StopFade", 300)
{
    st.ignore(0x0056f920, 0x400);               // heap debug region (st_vfs precedent)
    uint8_t *self = (uint8_t *)st.buf(0, 0x8a8);
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    st.ignore((uintptr_t)(self + 0x88c), 0x18); // transient owner/event state across a fault
    uint8_t *node = (uint8_t *)st.buf(1, 0x38);
    st.fill(node, 0x38);
    *(uint32_t *)(node + 0x28) = 0x0a0b0c0du;
    uint8_t *h = (uint8_t *)st.buf(2, 8);
    *(uint32_t *)(h + 0x00) = (uint32_t)(uintptr_t)node;
    *(uint32_t *)(h + 0x04) = 0x0a0b0c0du;
    uint8_t *sinfo = (uint8_t *)st.buf(3, 0x28);
    uint32_t arm = st.range(0, 5);
    int mmioReal = 0;
    switch (arm) {
    case 0:                                        // handle NULL -> invalid
        *(uint32_t *)(h + 0x00) = 0;
        break;
    case 1:                                        // generation mismatch -> invalid
        *(uint32_t *)(h + 0x04) = 0x0a0b0c0eu;
        break;
    case 2:                                        // sinfo NULL -> fault at 0x00520d31
        *(uint32_t *)(node + 0x18) = 0;
        break;
    case 3:                                        // fade arm: state != 3, sinfo = st.buf
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
        sinfo[0x0c] = kSf558State[st.range(0, 4)];
        break;
    case 4:                                        // state 3, mmio 0 -> paired fault
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
        sinfo[0x0c] = 3;
        *(uint32_t *)(sinfo + 0x00) = 0;           // mmioClose(0) faults (or the pool free does)
        *(uint32_t *)(node + 0x00) = 0;            // keep the buffers deterministic
        break;
    default: {                                     // state 3, full valid destroy
        void *hs = Msw558_heap(0x28), *ho = Msw558_heap(0x34), *hd = Msw558_heap(0x10);
        char path[MAX_PATH + 64];
        Msw558_TempPath(path, sizeof path, ".bin");
        static const char junk[64] = { 0 };
        Msw558_WriteFile(path, junk, sizeof junk);
        void *hm = Msw558_MmioOpen(path);
        if (hm == 0) {                             // keep both sides alike even on API failure
            arm = 4;
            *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
            sinfo[0x0c] = 3;
            *(uint32_t *)(sinfo + 0x00) = 0;
            *(uint32_t *)(node + 0x00) = 0;
        } else {
            mmioReal = 1;
            *(uint32_t *)(hs + 0x00) = (uint32_t)(uintptr_t)hm;
            *(uint32_t *)(hs + 0x0c) = 3;          // state
            *(uint32_t *)(hs + 0x24) = (uint32_t)(uintptr_t)hd;  // wacDecoder, freed by the body
            *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)hs;
            *(uint32_t *)(node + 0x00) = (uint32_t)(uintptr_t)ho;  // obj, all fields 0
        }
        break;
    }
    }
    int r = st.call<Msw558_StopFade_t>(self, h);
    st.ret((uint8_t)r);                            // AL-only contract (OR AL,0xff / MOV AL,1)
    st.ret(mmioReal);
}

// 0x00520bb0 Sound_DestroyStream: thiscall(self, h) RET 4 (destroy_impl body in
// msound.cpp:365). Sequence (asm): EnterCS; valid (invalid -> OR AL,0xff at
// 0x00520be7, AL-only); mmioClose(sinfo[0], 0) UNGUARDED (0x00520bf1-0x00520bf8:
// sinfo NULL faults at 0x00520bf5; mmio handle 0 faults inside winmm);
// free sinfo[+0x24] (wacDecoder, zeroed) + free sinfo; node+0x18=0; then the
// SoundObject chain from node[0]: ds vtable slot +0x08 Release with PUSH obj /
// CALL [ECX+0x8] (0x00520c39; stdcall(self) RET 4, matches msound.cpp:174
// ds_release one-to-one), obj+0=0, free +0x30/+0x2c, the +0x10 info block and
// its [0] name, +0x24, and the object itself (all through 0x00523220);
// node[+8]=node[+0x20]=0; handle zeroed; MOV AL,1 (upper EAX = the old node
// pointer, 0x00520c95 — AL-only, masked in st.ret).
// All free targets are crt_malloc blocks (the function frees them on both
// sides) or 0. node+0/node+0x18 hold fresh heap addresses during the call but
// the function zeroes them before returning, so the compared buffers stay
// deterministic; the fault arms therefore keep 0/st.buf pins in those slots.
static uint32_t s_rel558_calls;
static uint32_t __attribute__((stdcall)) Msw558_Release(void *self)
{
    (void)self;
    s_rel558_calls++;
    return 3;
}
typedef int (__attribute__((thiscall)) *Msw558_DestroySt_t)(void *, void *);
RE_SELFTEST(0x00520bb0, "Sound_DestroyStream", 400)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x8a8);
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    st.ignore((uintptr_t)(self + 0x88c), 0x18);
    uint8_t *node = (uint8_t *)st.buf(1, 0x38);
    st.fill(node, 0x38);
    *(uint32_t *)(node + 0x28) = 0x66778899u;
    uint8_t *h = (uint8_t *)st.buf(2, 8);
    *(uint32_t *)(h + 0x00) = (uint32_t)(uintptr_t)node;
    *(uint32_t *)(h + 0x04) = 0x66778899u;
    uint8_t *sinfo = (uint8_t *)st.buf(3, 0x28);
    uint8_t *ds = (uint8_t *)st.buf(4, 8);
    uint8_t *dvt = (uint8_t *)st.buf(5, 0x50);
    st.fill(dvt, 0x50);
    *(uint32_t *)(dvt + 0x08) = (uint32_t)(uintptr_t)&Msw558_Release;
    *(uint32_t *)(ds + 0x00) = (uint32_t)(uintptr_t)dvt;
    uint32_t arm = st.range(0, 6);
    uint32_t bits = st.rand();      // obj-chain on/off bits (valid arms)
    s_rel558_calls = 0;
    switch (arm) {
    case 0:                                        // handle NULL
        *(uint32_t *)(h + 0x00) = 0;
        break;
    case 1:                                        // node NULL (0x00520bd0 EAX=[EDI], CMP EAX,EBX)
        *(uint32_t *)(h + 0x00) = 0;
        break;
    case 2:                                        // generation mismatch
        *(uint32_t *)(h + 0x04) = 0x66778898u;
        break;
    case 3:                                        // sinfo NULL -> fault at 0x00520bf5
        *(uint32_t *)(node + 0x18) = 0;
        *(uint32_t *)(node + 0x00) = 0;
        break;
    case 4:                                        // mmio 0: fault inside mmioClose (or pool free)
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
        *(uint32_t *)(sinfo + 0x00) = 0;
        *(uint32_t *)(node + 0x00) = 0;
        break;
    case 5: {                                      // valid, minimal chain (obj all-0)
        void *hs = Msw558_heap(0x28), *ho = Msw558_heap(0x34);
        char path[MAX_PATH + 64];
        Msw558_TempPath(path, sizeof path, ".bin");
        static const char junk[64] = { 0 };
        Msw558_WriteFile(path, junk, sizeof junk);
        void *hm = Msw558_MmioOpen(path);
        if (hm == 0) {
            arm = 4;                               // deterministic fallback, see StopFade
            *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
            *(uint32_t *)(sinfo + 0x00) = 0;
            *(uint32_t *)(node + 0x00) = 0;
            break;
        }
        *(uint32_t *)(hs + 0x00) = (uint32_t)(uintptr_t)hm;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)hs;
        *(uint32_t *)(node + 0x00) = (uint32_t)(uintptr_t)ho;
        break;
    }
    default: {                                     // valid, full chain (heap bits, ds fake)
        void *hs = Msw558_heap(0x28), *ho = Msw558_heap(0x34);
        void *hd = (bits & 1u) ? Msw558_heap(0x10) : 0;               // sinfo wacDecoder
        void *hwc = (bits & 2u) ? Msw558_heap(0x54) : 0;              // obj wacHeader +0x30
        void *hcd = (bits & 4u) ? Msw558_heap(64) : 0;                // obj compressedData +0x2c
        void *hif = (bits & 8u) ? Msw558_heap(0x0a) : 0;              // obj info +0x10
        void *hnm = (bits & 8u) ? Msw558_heap(8) : 0;                 // info->name [+0]
        void *hwf = (bits & 0x10u) ? Msw558_heap(0x12) : 0;           // obj dsbd.lpwfx +0x24
        char path[MAX_PATH + 64];
        Msw558_TempPath(path, sizeof path, ".bin");
        static const char junk[64] = { 0 };
        Msw558_WriteFile(path, junk, sizeof junk);
        void *hm = Msw558_MmioOpen(path);
        if (hm == 0) {
            arm = 4;
            *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)sinfo;
            *(uint32_t *)(sinfo + 0x00) = 0;
            *(uint32_t *)(node + 0x00) = 0;
            break;
        }
        if (hif)
            *(uint32_t *)((uint8_t *)hif + 0x00) = (uint32_t)(uintptr_t)hnm;
        *(uint32_t *)((uint8_t *)ho + 0x00) = (bits & 0x20u) ? (uint32_t)(uintptr_t)ds : 0u;
        *(uint32_t *)((uint8_t *)ho + 0x10) = (uint32_t)(uintptr_t)hif;
        *(uint32_t *)((uint8_t *)ho + 0x24) = (uint32_t)(uintptr_t)hwf;
        *(uint32_t *)((uint8_t *)ho + 0x2c) = (uint32_t)(uintptr_t)hcd;
        *(uint32_t *)((uint8_t *)ho + 0x30) = (uint32_t)(uintptr_t)hwc;
        *(uint32_t *)(hs + 0x00) = (uint32_t)(uintptr_t)hm;
        *(uint32_t *)(hs + 0x24) = (uint32_t)(uintptr_t)hd;
        *(uint32_t *)(node + 0x18) = (uint32_t)(uintptr_t)hs;
        *(uint32_t *)(node + 0x00) = (uint32_t)(uintptr_t)ho;
        break;
    }
    }
    int r = st.call<Msw558_DestroySt_t>(self, h);
    st.ret((uint8_t)r);                            // AL=1 / AL=0xff, upper bytes garbage
    st.ret(s_rel558_calls);
    st.ret(arm);
}

// 0x00521e90 SoundWavLength: thiscall(self, fileName) RET 4; ECX is never read
// (0x00521e96 OR ECX,0xffffffff just seeds the strlen SCASB). The name is copied
// to a local 0x84 buffer (0x00521eb9 MOV EDI,EDX - the copy is never used), then
// mmioOpenA IAT [0x006007b8] (0x00521ec8, flags 0x20, mmioinfo NULL). Open
// failure ends in Strat_sprintf 0x00528320 + Explore_FatalErrorExit 0x004ad770
// (0x00521edf-0x00521eec) = CRT exit, which KILLS the runner (same evidence as
// the 0x0051f360 skip note) -> not armable. The two mmioDescend calls
// ([0x006007b4], 0x00521f09/0x00521f20) have their results untested, and
// 0x00521f22 MOV EDI,[ESP+0x10] returns ckData.cksize: if the file is not a
// RIFF/WAVE with a 'data' chunk that slot is never written -> the original
// reads its own stack fill (UNINIT class). So only the SUCCESS arm can be
// paired: write a real temp WAV (RIFF size exact), data chunk size from
// st.range; the return is the exact cksize dword, no mask needed.
typedef uint32_t (__attribute__((thiscall)) *Msw558_WavLen_t)(void *, char *);
static void Msw558_put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
RE_SELFTEST(0x00521e90, "SoundWavLength", 200)
{
    uint32_t dataLen = st.range(0, 600);
    // LIST chunk must be >= 4 bytes ('INFO' alone): a 2-byte draw underflowed the
    // (listLen - 4) memset into a 0xFFFFFFFE size and AV'd the BODY (crashed the
    // runner, outside the st.call guard) - first run of this test, 2026-11-24.
    uint32_t listLen = st.range(0, 1) ? 4u + st.range(0, 18) * 2u : 0u;
    uint32_t total = 4 + (8 + 16) + (listLen ? 8 + listLen : 0) + 8 + dataLen;  // minus RIFF hdr
    uint8_t wav[8 + 8 + 16 + 8 + 64 + 8 + 600];
    uint8_t *w = wav;
    memcpy(w, "RIFF", 4); Msw558_put32(w + 4, total); w += 8;
    memcpy(w, "WAVE", 4); w += 4;
    memcpy(w, "fmt ", 4); Msw558_put32(w + 4, 16); w += 8;
    w[0] = 1; w[1] = 0;                 // wFormatTag = PCM
    w[2] = 2; w[3] = 0;                 // channels
    Msw558_put32(w + 4, 11025);         // samples/sec
    Msw558_put32(w + 8, 44100);         // avg bytes/sec
    w[12] = 4; w[13] = 0;               // block align
    w[14] = 16; w[15] = 0;              // bits/sample
    w += 16;
    if (listLen) {
        memcpy(w, "LIST", 4); Msw558_put32(w + 4, listLen); w += 8;
        memcpy(w, "INFO", 4); w += 4;
        memset(w, 0, listLen - 4); w += listLen - 4;
    }
    memcpy(w, "data", 4); Msw558_put32(w + 4, dataLen); w += 8;
    memset(w, 0x5a, dataLen); w += dataLen;

    char *name = (char *)st.buf(1, 0x110);
    Msw558_TempPath(name, 0x110, ".wav");
    Msw558_WriteFile(name, wav, (unsigned)(w - wav));
    uint8_t *self = (uint8_t *)st.buf(0, 0x10);   // ECX unused by the original
    uint32_t r = st.call<Msw558_WavLen_t>(self, name);
    st.ret(r);                                    // exact ckData.cksize on both sides
    st.ret(dataLen);
    if (st.side == 1)
        DeleteFileA(name);                        // last side cleans up
}

// ---------------------------------------------------------------------------
// 0x00520d60 SoundCreateObject / 0x00521200 SoundBankLoad: both go through the
// VFS manager singleton, so the test pins g_pFileManager_5eaec0 to a mock
// CFileManager (layout + conventions from the PASSING st_vfs.cpp fixtures:
// VFS_Open 0x004dbcf0 -> mgr vtable slot +0x14 open4 (ECX=mgr, 4 stack args,
// RET 0x10), success -> openFiles list add through the REAL vftable
// g_OpenFilesListVftable_53d4f0 slot +0x0c (0x004de430, heap node via
// 0x00523420); VFS_Close 0x004dbd80 (thiscall(mgr, &slot), RET 4) walks it and
// RemoveCurrent frees the node when unk_04(isRegistered)!=1? no - when !=0
// (st_vfs arm 3 precedent: heap node + reg=1), then deletes the file object
// through ITS vtable slot +0x00 (PUSH 1, RET 4) and zeroes the caller slot).
// The mock "file" lives in st.buf, so its slot-0 dtor stub must NOT free it.
// ---------------------------------------------------------------------------
static void *s_open558_ret;                        // what the open4 mock returns
static int32_t s_exists558_ret;                    // what the fileExists mock returns
static uint32_t s_open558_calls, s_dtor558, s_exists558_calls;
static void * __attribute__((fastcall)) Msw558_open4(void *self, void *edx_unused,
                                                     int32_t a0, int32_t a1, int32_t a2, int32_t a3)
{
    (void)self; (void)edx_unused;
    (void)a0;                                     // ResolveAssetPath local (stack ptr)
    (void)a1; (void)a2; (void)a3;                 // mode/src/line constants - not recorded
    s_open558_calls++;
    return s_open558_ret;
}
// mgr vtable slot +0x0c "FileExistsInArchives" (0x004db9d0): File_ResolveAssetPath
// 0x004d3f90 calls (**(mgr.vt+0xc))(candidate) RIGHT AT ENTRY (Ghidra decompile
// this session: `iVar2 = (**(code **)(*DAT_005eaec0 + 0xc))()`). A mock mgr with
// only slot +0x14 set leaves +0x0c NULL -> CALL [0] (the all-cases-BAD fault at
// address 0 of the first run of this test, 2026-11-24). Return 0 -> the
// dir/ext-list probe path; !=0 -> the name-is-already-resolved path. The
// candidate arg is a frame pointer (differs per side) -> only the call COUNT is
// recorded.
static int32_t __attribute__((thiscall)) Msw558_fileExists(void *self, void *name)
{
    (void)self; (void)name;
    s_exists558_calls++;
    return s_exists558_ret;
}
static void __attribute__((thiscall)) Msw558_filedtor(void *self, uint32_t flags)
{
    (void)self; (void)flags;                      // mock file is an st.buf: never free it
    s_dtor558++;
}
// Read through the CVirtualFile vtable slot +0x20 (thiscall(self, buf, elemSize,
// count) RET 0xc, vfs.h static_assert; call sites 0x005213e2 / 0x005214cf /
// 0x0052152d / 0x00521585 push count,elem,buf with ECX=file): copies from the
// body-filled bank fixture (DLL bss, not compared - same draws both sides).
static uint8_t s_bank558[0x400];
static uint32_t s_bank558_pos;
static int32_t __attribute__((thiscall)) Msw558_bankRead(void *self, void *buf,
                                                         int32_t elem, int32_t cnt)
{
    (void)self;
    uint8_t *b = (uint8_t *)buf;
    uint32_t n = (uint32_t)elem * (uint32_t)cnt;
    for (uint32_t i = 0; i < n; i++)
        b[i] = s_bank558[s_bank558_pos + i];
    s_bank558_pos += n;
    return cnt;
}
// Dsound-buffer vtable slots need NO st.side twin after all (objdump THIS
// session, build/obj/game__msound.o Sound_FreeSoundObject 0x44ec-0x44fd):
// MinGW-w64 dsound.h COM virtuals compile as `mov %eax,(%esp); call *0x8(%edx)`
// = PUSH this + stdcall callee (same shape as the 1998 asm PUSH/CALL/RET-4
// sites). The first version of this test used a thiscall bare-RET "_i" twin for
// the rebuilt side; its RET did not pop the pushed `this`, so FreeSoundObject
// returned into that heap pointer (crash EIP 0x02dcffe0, 2026-11-24). One
// stdcall stub serves both sides.
static uint32_t s_stop558, s_relobj558;  // s_stop558: Stop site counter (node loop pinned off)
static uint32_t __attribute__((stdcall))   Msw558_Relobj_s(void *self) { (void)self; s_relobj558++; return 1; }

// mgr on st.buf(4), its vtable (5), mock file (6), file vtable (7); sets the
// g_pFileManager_5eaec0 global to the mgr (st.buf address = same both sides).
static CFileManager *Msw558_mgr558(re_st_ctx &st)
{
    CFileManager *mgr = (CFileManager *)st.buf(4, 0x2c);
    uint32_t *mvft = (uint32_t *)st.buf(5, 0x40);
    uint8_t *file = (uint8_t *)st.buf(6, 0x40);
    uint32_t *fvft = (uint32_t *)st.buf(7, 0x50);
    mvft[0x14 / 4] = (uint32_t)(uintptr_t)&Msw558_open4;
    mvft[0x0c / 4] = (uint32_t)(uintptr_t)&Msw558_fileExists;   // ResolveAssetPath gate
    mgr->vtable = (CFileManagerVtbl *)mvft;
    mgr->openFiles.vtable = (void *)g_OpenFilesListVftable_53d4f0;
    mgr->openFiles.unk_04 = 1;                    // registered: RemoveCurrent frees the node
    mgr->openFiles.count = 0;
    mgr->openFiles.iteratorsHead = 0;
    mgr->openFiles.head = 0;
    mgr->openFiles.tail = 0;
    fvft[0x00 / 4] = (uint32_t)(uintptr_t)&Msw558_filedtor;
    fvft[0x20 / 4] = (uint32_t)(uintptr_t)&Msw558_bankRead;
    *(uint32_t *)(file + 0x00) = (uint32_t)(uintptr_t)fvft;
    *(uint32_t *)(uintptr_t)0x005eaec0 = (uint32_t)(uintptr_t)mgr;
    return mgr;
}

// 0x00520d60 SoundCreateObject: thiscall(self, record) RET 4, EAX = the new
// heap object or 0 (msound.cpp:1516). Under the CS; allocates the object (0x34),
// File_ResolveAssetPath 0x004d3f90 (1998 code both sides, g_SoundDirList
// 0x5592e8 / g_SoundExtList 0x5592f8 constants), record->name := the resolved
// LOCAL (0x00520dc7 MOV [ESI],EAX - a frame address, differs per side), info
// copy (name strlen+memcpy through 0x00523420 + field copies 0x00520e13-
// 0x00520e26), existence check = VFS_Open + VFS_Close of the mock file,
// failed -> free the object chain (0x00520e77..) and return 0,
// (record+4 & 2) -> SoundCreateBuffer 0x00520f10 at 0x00520edc-ee7.
// M145-21: BOTH row claims TRUE and now closed. (b) "st.ret(r != 0) never
// inspects fields": after the call the object's initialized fields are read
// back and derived - obj+0x00/0x24/0x28/0x2c/0x30 == 0, obj+0x10 = info != 0,
// info+4/+5/+6 == the pinned record flag/order/factor bytes (the 0x00520e13-
// 0x00520e26 copies) and the name-copy bytes at info+0 through st.ret_bytes
// (1998 File_ResolveAssetPath is deterministic on the .rdata dir/ext lists,
// so the copy content is equal across sides; the frame pointer cell itself is
// NEVER deref'd - the returned callee frame may already be rewritten).
// (a) record is a crt_malloc block now (its +0 cell always holds the side-
// specific frame address, and st.buf cells cannot be st.ignore'd). The
// PRELOAD arm was tried this session (record[4] |= 2, forced open-SUCCESS)
// and is NOT armable headless: SoundCreateBuffer 0x00520f10 reaches
// SoundWavOpen -> mmioOpen -> the CRT _splitpath-style tables that are still
// zero at attach time, and the digit/extension loop never terminates - the
// targeted 4-VA run hung on 00520d60 after the three dialogs tests printed
// PASS, and had to be killed at 10 min (same Q117 mechanism as the sprintf
// %f cap: the suite executes before strat.exe's CRT start-up has run).
// bit1 therefore stays clear again; the leg is a recorded headless cap
// (runtime lane: load a bank with a preload-flagged record).
typedef void *(__attribute__((thiscall)) *Msw558_CreateObj_t)(void *, void *);
RE_SELFTEST(0x00520d60, "SoundCreateObject", 300)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x8a8);
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    st.ignore((uintptr_t)(self + 0x88c), 0x18);
    uint8_t recFlags = (uint8_t)st.range(0, 1);   // bit1=2 preload: SPINS, stays 0 (note above)
    uint8_t rec5 = (uint8_t)st.rand();
    uint32_t rec6 = st.rand();
    uint8_t *record = (uint8_t *)crt_malloc(0x10); // heap: +0 always = a frame ptr
    memset(record, 0, 0x10);
    char *nm = (char *)st.buf(2, 0x20);
    static const char kName[] = "snd01";
    for (int i = 0; i < (int)sizeof(kName); i++)
        nm[i] = kName[i];
    *(uint32_t *)record = (uint32_t)(uintptr_t)nm;
    record[0x04] = recFlags;
    record[0x05] = rec5;
    *(uint32_t *)(record + 0x06) = rec6;          // durationFactor (CreateBuffer only)
    s_open558_ret = (st.range(0, 1) == 0) ? (void *)0 : (void *)st.buf(6, 0x40);
    s_exists558_ret = (int32_t)st.range(0, 1);    // archives-found vs dir/ext-probe path
    CFileManager *mgr = Msw558_mgr558(st);
    s_open558_calls = 0;
    s_dtor558 = 0;
    s_exists558_calls = 0;
    void *r = st.call<Msw558_CreateObj_t>(self, record);
    st.ret(r != 0);
    st.ret(s_open558_calls);                      // exactly 1 existence probe
    st.ret(s_dtor558);                            // open success -> the close deletes the mock
    st.ret(s_exists558_calls);                    // 1 ResolveAssetPath entry call
    st.ret((uint32_t)mgr->openFiles.count);       // add/remove balanced back to 0
    st.ret(mgr->openFiles.head == 0 && mgr->openFiles.tail == 0 && mgr->openFiles.iteratorsHead == 0);
    if (r != 0) {                                 // (b) the initialized fields
        uint8_t *obj = (uint8_t *)r;
        st.ret(*(uint32_t *)(obj + 0x00) == 0);
        uint32_t info = *(uint32_t *)(obj + 0x10);
        st.ret(info != 0);
        st.ret(*(uint32_t *)(obj + 0x24) == 0);
        st.ret(*(uint32_t *)(obj + 0x28) == 0);
        st.ret(*(uint32_t *)(obj + 0x2c) == 0);
        st.ret(*(uint32_t *)(obj + 0x30) == 0);
        if (info != 0) {
            st.ret(*(uint8_t *)(info + 4) == recFlags);
            st.ret(*(uint8_t *)(info + 5) == rec5);
            st.ret(*(uint32_t *)(info + 6) == rec6);
            // The name copy at info+0 must EXIST (0x00520dfb-0e0f alloc +
            // memcpy), but its CONTENT past a few bytes is not run-stable:
            // File_ResolveAssetPath leaves resolvedPath without a clean NUL
            // some cases (strlen reads frame residue), so two identical
            // original runs copy different tail bytes (seen as NONDET at
            // stream byte 35 this session). Only the pointer is derived.
            st.ret(*(const char **)(uintptr_t)info != 0);
        }
    }
    crt_free(record);
}

// 0x00521200 SoundBankLoad: thiscall(self, fileName) RET 4, AL=0 success
// (upper EAX leftovers -> st.ret masked). Success path only: EVERY failure
// goes sprintf 0x00528320 -> Explore_FatalErrorExit 0x004ad770 = CRT exit,
// which kills the runner (see the 0x0051f360/0x0051f480 skip notes), so
// version/recordSize/read-count failures cannot be armed - but a NaN version is
// NOT a failure in 1998 (C3 polarity, M144-54) and is armed as a ~1/8 success arm. Sequence: EnterCS;
// active-list release loop (0x0052121a-0x0052126b: h built on the stack, Stop
// vtbl+0x48 PUSH-this, isPlaying=0, Sound_ReleaseNode 0x00520ab0 - st.buf nodes,
// ds slot +0x48 twin); old soundTable free loop (0x0052126d-0x00521302: obj
// vtbl+0x08 delete PUSH obj twin, then the FreeSoundObject free chain through
// 0x00523220 - heap chain); free soundTable + ResetQueues (0x00521323-0x0052138c
// inline: queuePool 2x16 stride 0x20 links, queueFreeHead +0x7ac/+0x7a4 ->
// pool base, [self+0x384]-based 0x20-entry stores) vs the rebuild's
// Sound_ResetQueues call; free channelTable; VFS_Open bank; Read hdr 0x18x1;
// version FCOMP g_FloatOne + recordSize==10 gates; alloc stringTable +
// records (10n+4 cookie block, zero-init 0x00521487 name/flags/order/factor);
// alloc channelTable; Read records 0xa*n, channels 0x1c*c, strings Sx1 (each
// followed by NotifyRead 0x004de290 - the .bss listener array 0x5e94d8 is 0 at
// startup -> no-op); VFS_Close; name-bias loop (records[i].name += stringTable,
// soundTable[i]=0, loadedFlags[i]=0); flag passes ((flags&3)==3 then ==2 by
// MOVSX preloadOrder then rest) - flags pinned to {0,1} so only pass 3 runs
// (bit 1 would preload through SoundCreateBuffer); per record
// SoundCreateObject (same mock VFS, flags&2 clear); free stringTable; zero
// record names; reverse cookie free loop + free base; free loadedFlags; AL=0.
typedef uint8_t (__attribute__((thiscall)) *Msw558_BankLoad_t)(void *, char *);
RE_SELFTEST(0x00521200, "SoundBankLoad", 200)
{
    st.ignore(0x0056f920, 0x400);
    uint8_t *self = (uint8_t *)st.buf(0, 0x8a8);
    st.fill(self, 0x8a8);
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    st.ignore((uintptr_t)(self + 0x88c), 0x18);
    uint32_t n = st.range(0, 4), c = st.range(0, 3);
    const uint32_t S = 20;                        // 4 x "sfxN\0"
    // bank fixture (same bytes both sides: fixed stores + st.rand draws)
    memset(s_bank558, 0, sizeof s_bank558);
    // M144-54: ~1/8 of cases carry qNaN 0x7fc00000 in version. 1998 gate 00521429-38
    // (FCOMP + TEST AH,0x40; JZ) treats NaN as equal-or-NaN -> SUCCESS path, not the
    // fatal version error; the pre-fix rebuild took the fatal branch (runner-killing
    // CRT exit), so this arm proves the x87_c3 polarity fix.
    Msw558_put32(s_bank558 + 0x00, st.range(0, 7) == 7 ? 0x7fc00000u : 0x3f800000u);
    Msw558_put32(s_bank558 + 0x04, n);
    Msw558_put32(s_bank558 + 0x08, c);
    Msw558_put32(s_bank558 + 0x0c, 10);           // recordSize gate
    Msw558_put32(s_bank558 + 0x10, 0x1c);
    Msw558_put32(s_bank558 + 0x14, S);            // stringTableSize
    for (uint32_t i = 0; i < n; i++) {
        uint8_t *rec = s_bank558 + 0x18 + i * 0x0a;
        Msw558_put32(rec, i * 5);                 // string-table offset (biased later)
        rec[0x04] = (uint8_t)(st.range(0, 1));    // (flags&3) in {0,1}: pass 3 only
        rec[0x05] = (uint8_t)st.range(0, 9);      // preloadOrder (unused for pass 3)
        *(uint32_t *)(rec + 0x06) = st.rand();    // durationFactor (unused w/o preload)
    }
    uint32_t off = 0x18 + n * 0x0a;
    st.fill(s_bank558 + off, c * 0x1cu);          // channel table bytes
    off += c * 0x1cu;
    memcpy(s_bank558 + off, "sfx0\0sfx1\0sfx2\0sfx3\0", S);
    off += S;
    s_bank558_pos = 0;
    // mock VFS manager + file (slots 4..7 via the helper); open returns the file
    s_open558_ret = (void *)st.buf(6, 0x40);
    s_exists558_ret = (int32_t)st.range(0, 1);    // probe path inside each record's CreateObject
    CFileManager *mgr = Msw558_mgr558(st);
    (void)mgr;
    s_open558_calls = 0;
    s_dtor558 = 0;
    s_exists558_calls = 0;
    s_stop558 = 0;
    s_relobj558 = 0;
    // ---- pre-state: old tables (heap arrays + heap objects) + active nodes
    uint32_t nOld = st.range(0, 3);
    uint32_t *oldTbl = 0;
    uint8_t dso558[8];
    if (nOld) {
        oldTbl = (uint32_t *)Msw558_heap(nOld * 4);
        *(uint32_t *)(self + 0x390) = (uint32_t)(uintptr_t)oldTbl;
        *(uint32_t *)(self + 0x39c) = nOld;
        for (uint32_t i = 0; i < nOld; i++) {
            uint32_t bits = st.rand();
            if (!(bits & 1u)) {
                oldTbl[i] = 0;
                continue;
            }
            uint8_t *obj = (uint8_t *)Msw558_heap(0x34);
            uint8_t *dvt = (uint8_t *)st.buf(2, 0x50);
            *(uint32_t *)(dvt + 0x08) = (uint32_t)(uintptr_t)&Msw558_Relobj_s;  // both sides
            uint8_t *dso = dso558;                  // body stack (address only lands
            *(uint32_t *)(dso + 0x00) = (uint32_t)(uintptr_t)dvt;   // in the heap obj only
            *(uint32_t *)(obj + 0x00) = (bits & 2u) ? (uint32_t)(uintptr_t)dso : 0u;
            *(uint32_t *)(obj + 0x30) = (uint32_t)(uintptr_t)((bits & 4u) ? Msw558_heap(0x54) : 0);
            *(uint32_t *)(obj + 0x2c) = (uint32_t)(uintptr_t)((bits & 8u) ? Msw558_heap(64) : 0);
            void *hif = (bits & 0x10u) ? Msw558_heap(0x0a) : 0;
            if (hif)
                *(uint32_t *)((uint8_t *)hif + 0x00) = (uint32_t)(uintptr_t)((bits & 0x10u) ? Msw558_heap(8) : 0);
            *(uint32_t *)(obj + 0x10) = (uint32_t)(uintptr_t)hif;
            *(uint32_t *)(obj + 0x24) = (uint32_t)(uintptr_t)((bits & 0x20u) ? Msw558_heap(0x12) : 0);
            oldTbl[i] = (uint32_t)(uintptr_t)obj;
        }
    } else {
        *(uint32_t *)(self + 0x390) = 0;
        *(uint32_t *)(self + 0x39c) = 0;
    }
    *(uint32_t *)(self + 0x394) = (uint32_t)(uintptr_t)(st.range(0, 1) ? Msw558_heap(0x1cu * 2) : 0);
    // pin the walk gates st.fill randomized (an active node walk needs real
    // pool nodes; this test's node-loop coverage stays with the parked Q87 set)
    *(uint32_t *)(self + 0x388) = 0;              // activeHead
    *(uint32_t *)(self + 0x398) = 0;              // activeNodeCount
    // queuePool fields ResetQueues does not rewrite are kept at a fixed value
    // (noise reduction in the diff; st.buf contents are side-equal anyway)
    memset(self + 0x3a4, 0, 0x7a4 - 0x3a4);
    char *name = (char *)st.buf(1, 0x20);
    static const char kBank[] = "bank.slb";
    for (int i = 0; i < (int)sizeof(kBank); i++)
        name[i] = kBank[i];
    uint8_t ret = (uint8_t)st.call<Msw558_BankLoad_t>(self, name);
    st.ret(ret);
    st.ret(s_bank558_pos);                        // full file consumed (0x18 + 10n + 28c + S)
    st.ret(s_open558_calls);                      // 1 bank + n records
    st.ret(s_dtor558);                            // closes delete the mock file
    st.ret((uint32_t)mgr->openFiles.count);       // all opens registered AND removed
    st.ret(s_stop558 + s_relobj558);              // dsound slot calls taken (twins)
    st.ret(*(uint32_t *)(self + 0x39c));          // soundCount = n after the load
    // scrub fresh heap pointers the function leaves in compared self fields
    *(uint32_t *)(self + 0x390) = 0;
    *(uint32_t *)(self + 0x394) = 0;
}

// RE_SELFTEST_SKIP(0x00520f10): SoundCreateBuffer (rebuilt body msound.cpp:1557) - both entry arms run live I/O with fatal endpoints. Non-.web arm (0x0052108b): SoundWaveFormatRead/SoundWavOpen 0x0051f480/0x0051f360 (their own skip notes: real mmioOpenA/mmioDescend/mmioRead on an EXISTING WAV through the winmm IAT; every failure endpoint is Strat_sprintf 0x00528320 + Explore_FatalErrorExit 0x004ad770 = CRT exit, which KILLS the selftest runner) and WaveFormatRead RETURNS a fresh CRT_malloc WAVEFORMATEX (0x0051f5c8) - a heap pointer through obj/dsbd (Q63 class). The dsound COM chain itself (CreateSoundBuffer [self.ds+0x0c] 0x005210a1, GetCaps [buf vt+0x0c] 0x00521108, the dscaps-flag log branch 0x00521136, Lock [buf vt+0x2c] 8-push RET 0x10-shape 0x00521162, mmioRead [0x006007bc] 0x00521180, Unlock [buf vt+0x4c] 0x005211a3, Release [buf vt+0x08] 0x00521170/0x005211b2) is SINGLE-convention mockable now: session 558 objdumped build/obj/game__msound.o Sound_FreeSoundObject 0x44ec-0x44fd and the rebuilt virtual calls are `mov %eax,(%esp); call *0x8(%edx)` = push-this stdcall, exactly the 1998 PUSH/CALL shape (Q85's thiscall worry and the Q87 `_i` twins do not apply to MinGW-w64 dsound.h COM calls). The .web arm avoids COM but ends in the unconditional tail mmioClose 0x005211d6-0x005211d9 (PUSH 0, PUSH EBX=CVirtualFile*, CALL [0x006007c8]) - winmm derefs the mock object as an HMMIO header: every case faults (BAD) unless the handle is real. Next attempt recipe: %TEMP% real WAV (Msw558_WriteFile) + mock self->ds + mock buffer vtable stubs (all stdcall), then this IS armable.
// RE_SELFTEST_SKIP(0x00521810): SoundStreamCreate (rebuilt body msound.cpp:1896) - the same live trunk as 0x00520f10 (VFS_Open probe 0x0052184b, WaveFormatRead/WavOpen heap WFX + real mmio, CreateSoundBuffer [self.ds+0x0c] 0x005219df, the DS-error switch 0x00521a10-0x00521ab1 with jump table 0x00521dd8/0x00521dfc) PLUS the Q87 park tail: SoundCreateNode 0x00520150 (own skip note - fresh heap node + pools + atexit), SetCurrentPosition [buf vt+0x34] 0x00521ced, the prefill tail CALL SoundStreamRefill 0x0051f6f0 (Lock/decode EOF territory), and the outHandle write-back 0x00521d0f-0x00521d16 = {fresh heap node ptr, generation} into the caller's buffer (Q63 class; scrub + st.ret-relations possible, but the node itself must be pool/heap-shaped for the inlined handle-valid block 0x00521d14-0x00521d41). Body checked against the pack asm instead: the bufferSize/chunkSize gate 0x00521999-0x005219cb (0x2b140 cap, chunk = (size+ (size>>31 & 7))>>3), the WAC decoder init 0x0052195b-0x00521982 (bytesPerBlock from WacHeader+0x44, adpcmType from +0x3e as WORDs at dec+0xc/+0xe) and the node init block 0x00521cd1-0x00521cf7 (writes +0x18,+0x20,+0x8,+0x9,+0x10,+0x14,+0x24; NO node+0x0c fadeStep store).

// ===========================================================================
// M136w chunk 3 (session 559, LAST chunk): the channel API
// 0x005221e0 SoundQueueChannel, 0x005221c0 SoundAccumChannel,
// 0x00521fe0 SoundSetChannelVol, 0x005220f0 SoundPlayChannel.
// All offsets/addresses below come from the pack asm dumps (seen THIS session).
// Channel-entry layout (step 0x1c = idx*7*4 via SHL 3/SUB/SHL 2 at
// 0x005221f6-0x00522209): +0x00 soundIdx WORD (-1 = unused), +0x02 mode byte
// (& 7 = play/queue mode, 0x10 = accumulate instead of play), +0x03 priority
// byte, +0x06 baseVolume WORD, +0x08/+0x0c min/maxDistance float, +0x10
// rolloff float, +0x14 queueTimeout, +0x18 retriggerCooldown.
// Queue nodes (stride 0x20): +0x00 channelIdx WORD, +0x04 pan, +0x08 volume,
// +0x0c order stamp, +0x10 enqueueTime, +0x14 consumed byte, +0x18 next,
// +0x1c prev.
// Manager slots: +0x388 activeHead, +0x390 soundTable, +0x394 channelTable,
// +0x7a4/0x7a8 queueHead mode 3/4 (mov [edi+mode*4+0x798], modes 5..7 masked
// off by CMP 4/JA before the jump table), +0x7ac/0x7b0 queueFreeHead
// (mov [edi+mode*4+0x7a0]), +0x7b4 queueCounter, +0x7b8 accum rows (0x18
// stride, id WORD + left/right doubles), +0x878 accumCount, +0x88c cs.
// Clock: g_ClockPauseCount [0x005bd960] pinned != 0 so both clock reads take
// g_ClockPausedAt [0x005bd964] and CALL [0x006007b0] (timeGetTime, NONDET)
// never runs (st_component.cpp:1424 pattern).
// Play arms: soundTable entries pinned 0 -> SoundPlayObject's obj==NULL gate
// returns 0xff after only Enter/LeaveCriticalSection (msound.cpp:1385-1396);
// PlayObject is hooked, so BOTH sides run that same C code. cs is
// InitializeCriticalSection'd in the body and memset after the call
// (session-556 sanitation).

typedef void (__attribute__((thiscall)) *QueueCh_t)(void *, int, int, int);
// 0x005221e0: thiscall(self, channelIdx (WORD via MOVSX CX at 0x005221e7,
// RET 0xc; c20c00 at 0x0052236d/0x0052227b/0x00522386/0x0052239f).
// Gates: idx WORD == -1 (0x005221f0), ce+0x00 == -1 (0x0052220f),
// g_SoundVoiceVolIdx [0x005ef068] == 0 (0x0052221d), g_SoundEnabled
// [0x00544eac] == 0 (0x0052222b). Switch 0x0052224e JMP [EBX*4+0x005223a4]:
// Ghidra read_memory 0x005223a4 THIS session gave 0x00522255 x3 (play,
// modes 0/1/2) and 0x0052227e x2 (queue, modes 3/4); EBX = [ce+0x02] & 7.
// Cooldown scan 0x0052227e-0x005222d2: [ce+0x18] != 0 AND head != 0 -> walk
// node+0x18 while node+0x00 WORD != CX; on match, now (0x00522295-0x005222b3,
// pinned clock) compared UNSIGNED with [ce+0x18] + node+0x10
// (0x005222c5 CMP EAX,EDX / JC): less -> store node+0x10 = now re-read
// (0x00522370-0x00522398) and RET. Pop 0x005222d4: freeHead 0 -> RET; else
// node = freeHead, freeHead = node->next (if set: next+0x1c = 0), write
// node+0x00 = CX, +0x04 = pan ([ESP+0x20] = arg3), +0x08 = volume
// ([ESP+0x1c] = arg2 - the entry pushes PUSH ECX,EBX,EBP,ESI,EDI = 0x14 make
// E+0x8/E+0xc; the pack "?" slot comments check out), +0x0c = [self+0x7b4]
// then ++, +0x10 = now, +0x14 = 0, +0x1c = 0, +0x18 = head; head -> head->
// +0x1c = node; head = node.
// Modes 5..7 (arm 4) exit through CMP EBX,0x4 / JA 0x00522368 untouched.
RE_SELFTEST(0x005221e0, "SoundQueueChannel", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x900);
    st.fill(self, 0x900);
    uint8_t *chTbl = (uint8_t *)st.buf(1, 0x1C0);   // 16 entries x 0x1c
    st.fill(chTbl, 0x1C0);
    uint8_t *nodes = (uint8_t *)st.buf(2, 0xC0);    // 6 queue nodes x 0x20
    st.fill(nodes, 0xC0);
    uint8_t *sTbl = (uint8_t *)st.buf(3, 0x40);     // soundTable, entries 0
    memset(sTbl, 0, 0x40);
    *(uint32_t *)(self + 0x394) = (uint32_t)(uintptr_t)chTbl;
    *(uint32_t *)(self + 0x390) = (uint32_t)(uintptr_t)sTbl;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    *(uint32_t *)(uintptr_t)0x005bd960 = 1u;        // frozen clock
    uint32_t now = st.range(10000, 60000);
    *(uint32_t *)(uintptr_t)0x005bd964 = now;
    *(uint32_t *)(uintptr_t)0x00544eac = 1u;        // g_SoundEnabled
    *(uint32_t *)(uintptr_t)0x005ef068 = st.range(1, 7); // g_SoundVoiceVolIdx
    *(uint32_t *)(self + 0x7b4) = st.rand();        // queueCounter
    uint32_t arm = st.range(0, 9);
    int idx = (int)st.range(0, 15);
    uint8_t *ce = chTbl + idx * 0x1C;
    int mode = (int)st.range(0, 7);
    switch (arm) {
        case 0: idx = -1; break;                    // 0x005221f0 gate
        case 1: *(uint16_t *)ce = 0xFFFFu; break;   // soundIdx == -1
        case 2: *(uint32_t *)(uintptr_t)0x005ef068 = 0u; break;
        case 3: *(uint32_t *)(uintptr_t)0x00544eac = 0u; break;
        case 4:                                               // modes 5..7
            mode = 5 + (int)st.range(0, 2);
            *(uint16_t *)ce = (uint16_t)(idx ^ 3);
            break;
        case 5:                                               // play arms
            mode = (int)st.range(0, 2);
            *(uint16_t *)ce = (uint16_t)(idx ^ 3);
            break;
        default: {                                            // arms 6..9
            mode = 3 + (int)st.range(0, 1);                   // queue modes
            *(uint16_t *)ce = (uint16_t)(idx ^ 3);
            int slot = mode - 3;
            uint32_t *head = (uint32_t *)(self + 0x7A4 + slot * 4);
            uint32_t *freeH = (uint32_t *)(self + 0x7AC + slot * 4);
            if (arm == 6) {           // head + free empty, cd 0: pop exit
                *head = 0u;
                *freeH = 0u;
                *(uint32_t *)(ce + 0x18) = 0u;
            } else {
                // free list n0 -> n1, head chain single node n2 (pinned links)
                *(uint32_t *)(nodes + 0x18) = (uint32_t)(uintptr_t)(nodes + 0x20);
                *(uint32_t *)(nodes + 0x20 + 0x1C) = (uint32_t)(uintptr_t)nodes;
                *(uint32_t *)(nodes + 0x20 + 0x18) = 0u;
                *(uint32_t *)(nodes + 0x40 + 0x18) = 0u;
                *(uint32_t *)(nodes + 0x40 + 0x1C) = 0u;
                *head = (uint32_t)(uintptr_t)(nodes + 0x40);
                *freeH = (uint32_t)(uintptr_t)nodes;
                uint32_t sub = st.range(0, 2);
                if (arm == 7) {
                    *(uint32_t *)(ce + 0x18) = 0u;            // no scan
                } else if (sub == 0) {          // match + restamp (now < sum)
                    *(uint32_t *)(ce + 0x18) = st.range(1, 5000);
                    *(uint16_t *)(nodes + 0x40) = (uint16_t)idx;
                    *(uint32_t *)(nodes + 0x40 + 0x10) = now;
                } else if (sub == 1) {          // match, not less -> walk out
                    *(uint32_t *)(ce + 0x18) = st.range(1, 5000);
                    *(uint16_t *)(nodes + 0x40) = (uint16_t)idx;
                    *(uint32_t *)(nodes + 0x40 + 0x10) = 0u;
                } else {                        // no match -> walk out
                    *(uint32_t *)(ce + 0x18) = st.range(1, 5000);
                    *(uint16_t *)(nodes + 0x40) = (uint16_t)(idx + 100);
                    *(uint32_t *)(nodes + 0x40 + 0x10) = 0u;
                }
            }
            break;
        }
    }
    ce[0x02] = (uint8_t)mode;         // ce stays the entry for the original idx
    st.call<QueueCh_t>(self, idx, (int)st.rand(), (int)st.rand());
    memset(self + 0x88c, 0, 0x18);
}

typedef void (__attribute__((thiscall)) *AccumCh_t)(void *, int);
// 0x005221c0: thiscall(self, channelIdx), RET 0x4 (c20400). Thin wrapper, no
// gates of its own: MOV EAX,[0x005ef068] (g_SoundVoiceVolIdx); PUSH 0x0 (pan);
// MOV EDX,[EAX*4+0x0056e988] (.rdata volume table, same on both sides);
// PUSH arg1 (E+0x4 after the PUSH 0x0 - the pack slot comment checks out);
// CALL 0x005221e0 (hooked: both sides run the rebuilt QueueChannel). The
// table-index choice and the (volume, 0) forwarding are the whole diff.
// arm 7 = voiceIdx 0 (QueueChannel gate); mode always 3/4 so the queue pop
// lands the volume WORD/dword in the node (compared buffer proves the value).
RE_SELFTEST(0x005221c0, "SoundAccumChannel", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x900);
    st.fill(self, 0x900);
    uint8_t *chTbl = (uint8_t *)st.buf(1, 0x1C0);
    st.fill(chTbl, 0x1C0);
    uint8_t *nodes = (uint8_t *)st.buf(2, 0xC0);
    st.fill(nodes, 0xC0);
    *(uint32_t *)(self + 0x394) = (uint32_t)(uintptr_t)chTbl;
    *(uint32_t *)(self + 0x390) = 0u;               // never played (modes 3/4)
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    *(uint32_t *)(uintptr_t)0x005bd960 = 1u;
    *(uint32_t *)(uintptr_t)0x005bd964 = st.range(10000, 60000);
    *(uint32_t *)(uintptr_t)0x00544eac = 1u;
    int gate = (int)st.range(0, 7);
    *(uint32_t *)(uintptr_t)0x005ef068 = (uint32_t)(gate == 7 ? 0 : gate + 1);
    int idx = (int)st.range(0, 15);
    uint8_t *ce = chTbl + idx * 0x1C;
    if (st.range(0, 3) == 0) idx = -1;
    *(uint16_t *)ce = (uint16_t)(idx ^ 5);          // valid soundIdx
    ce[0x02] = (uint8_t)(3 + st.range(0, 1));       // queue modes
    *(uint32_t *)(ce + 0x18) = 0u;                  // no cooldown scan
    *(uint32_t *)(self + 0x7b4) = st.rand();
    int slot = ce[0x02] - 3;
    *(uint32_t *)(nodes + 0x18) = 0u;
    *(uint32_t *)(nodes + 0x1C) = 0u;
    *(uint32_t *)(self + 0x7A4 + slot * 4) = 0u;    // head empty
    *(uint32_t *)(self + 0x7AC + slot * 4) = (uint32_t)(uintptr_t)nodes;
    st.call<AccumCh_t>(self, idx);
    memset(self + 0x88c, 0, 0x18);
}

typedef void (__attribute__((thiscall)) *SetVol_t)(void *, int, int, int);
// 0x00521fe0: thiscall(self, channelIdx (WORD at 0x00521fe6), volume, pan),
// RET 0xc (c20c00 at 0x005220bd/0x005220e7). NO .bss gates (unlike
// PlayChannel): gates are idx -1 (0x00521ff0) and soundIdx -1 (0x0052200e),
// then TEST byte [ce+0x02],0x10 (0x00522014).
// Accum arm: pan < 0 -> left = Db(volume), right = Db(volume + pan)
// (ADD EBX,EAX 0x00522045, FILD reads the STORED slot 0x00522047);
// pan >= 0 -> left = Db(volume - pan) (SUB ECX,EBX 0x0052205b), right =
// Db(volume). Db(v): FLD qword [0x0053dc50] = 10.0, FILD v, FSUB qword
// [0x0053dc58] = -25000.0, FMUL qword [0x0053dc60] = 0.001 (constants read
// via Ghidra read_memory THIS session), CALL 0x0052a540 _CIpow - FPU-stack
// arg convention; crt_compat.cpp:2708 lists it as CRT_CLS_REIMPL with the
// naked crt_CIpow twin, so the rebuilt side gets the same values the 1998
// thunk computes. Bounded volume/pan keep 10^((v+25000)/1000) <= 10^49.
// Then SoundAccumulate(self, idx, left, right) (hooked, RET 0x14) writes the
// accum rows at self+0x7b8 (compared).
// Play arm (0x005220c0): soundTable[soundIdx] (entries pinned 0) ->
// PlayObject obj=NULL gate (cs only).
RE_SELFTEST(0x00521fe0, "SoundSetChannelVol", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x900);
    st.fill(self, 0x900);
    uint8_t *chTbl = (uint8_t *)st.buf(1, 0x1C0);
    st.fill(chTbl, 0x1C0);
    uint8_t *sTbl = (uint8_t *)st.buf(2, 0x40);
    memset(sTbl, 0, 0x40);
    *(uint32_t *)(self + 0x394) = (uint32_t)(uintptr_t)chTbl;
    *(uint32_t *)(self + 0x390) = (uint32_t)(uintptr_t)sTbl;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    *(int32_t *)(self + 0x878) = (int32_t)st.range(0, 7);  // accum append
    int idx = (int)st.range(0, 15);
    uint8_t *ce = chTbl + idx * 0x1C;
    uint32_t arm = st.range(0, 7);      // 0/1 gates, 2-5 accum, 6/7 play
    if (arm == 0) {
        idx = -1;
    } else {
        if (arm == 1) *(uint16_t *)ce = 0xFFFFu;
        else *(uint16_t *)ce = (uint16_t)(idx ^ 9);
        ce[0x02] = (arm >= 2 && arm <= 5) ? 0x10u : 0u;
    }
    int volume = (int)((int32_t)st.range(0, 40000) - 20000);
    int pan = (int)((int32_t)st.range(0, 8000) - 4000);
    st.call<SetVol_t>(self, idx, volume, pan);
    memset(self + 0x88c, 0, 0x18);
}

typedef void (__attribute__((thiscall)) *PlayCh_t)(void *, int);
// 0x005220f0: thiscall(self, channelIdx (WORD at 0x005220f5)), RET 0x4
// (c20400 at 0x00522190/0x005221b9). Gates: idx -1 (0x005220ff), soundIdx -1
// (0x0052211d), g_SoundSfxVolIdx [0x005ef064] == 0 (0x0052212b),
// g_SoundEnabled [0x00544eac] == 0 (0x00522139) - this order is the C's.
// Then TEST [ce+0x02],0x10 (0x0052213b):
// set   -> EAX = [ECX*4+0x0056e988] AFTER the mode test (0x00522141),
//          ONE Db chain (same _CIpow twin), FST + FSTP store the SAME value
//          into both qword slots (0x00522167 dd542408 / 0x0052216b dd5c2410)
//          -> SoundAccumulate(self, idx, e, e).
// clear -> 0x00522193: EDX = table[ECX*4+0x56e988] (ECX from the earlier
//          0x00522123 load; same .rdata value both sides), soundTable
//          [soundIdx] entries pinned 0 -> PlayObject obj=NULL gate.
// g_SoundSfxVolIdx pinned 1..7 except the ==0 arm (exits before the table).
RE_SELFTEST(0x005220f0, "SoundPlayChannel", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x900);
    st.fill(self, 0x900);
    uint8_t *chTbl = (uint8_t *)st.buf(1, 0x1C0);
    st.fill(chTbl, 0x1C0);
    uint8_t *sTbl = (uint8_t *)st.buf(2, 0x40);
    memset(sTbl, 0, 0x40);
    *(uint32_t *)(self + 0x394) = (uint32_t)(uintptr_t)chTbl;
    *(uint32_t *)(self + 0x390) = (uint32_t)(uintptr_t)sTbl;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    *(int32_t *)(self + 0x878) = (int32_t)st.range(0, 7);
    int idx = (int)st.range(0, 15);
    uint8_t *ce = chTbl + idx * 0x1C;
    uint32_t arm = st.range(0, 7);   // 0 idx, 1 soundIdx, 2 sfx0, 3 off,
                                     // 4-6 accum, 7 play
    if (arm == 0) {
        idx = -1;
    } else {
        if (arm == 1) *(uint16_t *)ce = 0xFFFFu;
        else *(uint16_t *)ce = (uint16_t)(idx ^ 2);
        ce[0x02] = (arm >= 4 && arm <= 6) ? 0x10u : 0u;
    }
    *(uint32_t *)(uintptr_t)0x005ef064 = (arm == 2) ? 0u : st.range(1, 7);
    *(uint32_t *)(uintptr_t)0x00544eac = (arm == 3) ? 0u : 1u;
    st.call<PlayCh_t>(self, idx);
    memset(self + 0x88c, 0, 0x18);
}

// ===========================================================================
// M136w chunk 4 (session 560, LAST 4 blind fns): SoundThreadProc 0x00521f40,
// SoundAccumFlush 0x00522a30, SoundFlushQueues 0x005227b0,
// SoundSetChannelPos 0x005223c0. Offsets from the pack asm dumps THIS session.

typedef void (__attribute__((cdecl)) *ThreadProc_t)(void *);
// 0x00521f40: thread proc; PUSH ESI then MOV ESI,[ESP+0x8] = param (a PUSHed
// arg, bare RET c3 -> cdecl, the 1998 CRT thread starter pops the param).
// Entry gate 0x00521f46-4e: mgr+0x880 (stopRequested) != 0 -> JNZ 0x00521f7f
// -> store +0x884 = 1 (threadExited, 0x00521f7f) and +0x888 = 0xffffffff
// (threadHandle, 0x00521f89), POP/RET.
// M145-24 (session 531): the review row is TRUE - the old test pinned ONLY that
// exit path, the wait+pump loop body (LAB 0x00521f56: PUSH 0xc8, PUSH mgr+0x87c
// stopEvent, CALL [0x00600574] WaitForSingleObject, re-read +0x880, CALL
// 0x0051fba0 SoundStreamPump, JZ loop) was blind. +0x880 must turn nonzero from
// WITHIN the loop (the only in-game writer is the shutdown path on another
// thread; a st_ip graft at the pump does not help: the rebuilt side calls the
// C twin directly, only the original side would hit the stub). Arm 1 now runs
// the loop with a flipper thread + inert pump (Ghidra decompile of 0x0051fba0
// THIS session; the C twin msound.cpp:1056-1070 gates identically):
//  - mgr+0x87c pinned 0: WaitForSingleObject(NULL,200) -> WAIT_FAILED, returns
//    immediately, same on both sides;
//  - mgr+0x388 (activeHead) pinned 0: the pump = EnterCriticalSection(mgr+0x88c)
//    (kernel CS Init'ed in the body, memset after the call), one scratch store
//    g_PumpCurNode 0x005eff44 = 0 (same value every iteration, so the iteration
//    count cannot change any compared state), Leave, RET;
//  - g_PumpInitFlag 0x005eff74 |= 1 up-front: the pump's first-call branch
//    (atexit(&DAT_005200d0) -> CRT _onexit/SmartHeap, the 0x00524cbd AV class -
//    same pin as the PlayObject 0x005eff98 pair above) never runs on either side;
//  - the flipper writes mgr+0x880 = 1 after 15 ms: the entry gate read 0x880
//    microseconds earlier (loop entered, body proven) and the loop terminates;
//    +0x884=1, +0x888=-1, +0x880=1 are the only final writes in the buffer.
// The join runs before the case ends, so the flipper can never wake up inside a
// later case's reused st.buf; if CreateThread ever fails, the body falls back to
// the exit-path pin (the final words are the same either way).
// +0x87c/+0x884/+0x888 prefilled by st.fill so the exit stores prove themselves.
static DWORD WINAPI st_thr_flipper(LPVOID p)
{
    Sleep(15);
    *(volatile uint32_t *)((uint8_t *)p + 0x880) = 1u;   // stopRequested
    return 0;
}
RE_SELFTEST(0x00521f40, "SoundThreadProc", 200)
{
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x900);
    st.fill(mgr, 0x900);
    uint32_t arm = st.range(0, 1);
    *(uint32_t *)(mgr + 0x388) = 0;             // activeHead: pump = cs+scratch only
    *(uint8_t *)(uintptr_t)0x005eff74 |= 1u;    // pump init flag: skip atexit branch
    if (arm == 0) {
        *(uint32_t *)(mgr + 0x880) = st.range(1, 0x7fffffffu);   // stopRequested
        st.call<ThreadProc_t>(mgr);
        // compared mgr: +0x884 == 1 and +0x888 == 0xffffffff on both sides.
    } else {
        *(uint32_t *)(mgr + 0x880) = 0;         // enter the wait+pump loop
        *(uint32_t *)(mgr + 0x87c) = 0;         // stopEvent NULL -> WAIT_FAILED
        InitializeCriticalSection((CRITICAL_SECTION *)(mgr + 0x88c));
        HANDLE th = CreateThread(0, 0, &st_thr_flipper, mgr, 0, 0);
        if (th) {
            st.call<ThreadProc_t>(mgr);
            WaitForSingleObject(th, INFINITE);
            CloseHandle(th);
        } else {
            *(uint32_t *)(mgr + 0x880) = 1u;    // no flipper: plain exit path
            st.call<ThreadProc_t>(mgr);
        }
        memset(mgr + 0x88c, 0, 0x18);           // CS bookkeeping (session-556 rule)
    }
}

typedef void (__attribute__((thiscall)) *AccumFlush_t)(void *);
// 0x00522a30: thiscall(self), RET 0. Loop 0x00522a4d..0x00522b02 while
// EBP < [ESI+0x878] (count RE-READ every iteration at 0x00522af6); row EBX =
// self+0x7b8 + i*0x18: +0x00 channelIdx WORD (MOVSX at 0x00522ac2),
// +0x08 left double ([EBX-0x8]), +0x10 right double ([EBX]). Per energy:
// FLDLG2/FYL2X log10 (rebuild twin = inline fldlg2/fxch/fyl2x, msound.cpp:
// 2184 - instruction-identical), FMUL qword [0x0053dc70] = 1000.0 and
// FCOM qword [0x0053dc78] = 25000.0 + TEST AH,0x41/JNZ keep-or-replace
// (min(value, 25000); both constants Ghidra read_memory THIS session),
// FSUB 25000.0. Then 0x00522aa2 FLD ST1 / 0x00522aa4 FCOMP compares l with r
// (stack [l, r]): TEST AH,0x41 JNZ (l <= r or UNORDERED) -> 0x00522ab1
// FLD ST0 = r; fall-through (l > r) -> 0x00522aad FLD ST1 = l: volume =
// ftol(max, right wins unordered); 0x00522ac6 FSUB ST0,ST1 = r - l ->
// CALL 0x005283d0 _ftol = pan. ce = channelTable[channelIdx WORD * 0x1c];
// SoundPlayObject(self, soundTable[[ce+0x00]WORD], ce, 0, volume, pan) at
// 0x00522af1 (pushes 0x00522ae2-0x00522af0: pan, volume (slot E-0x4 saved at
// 0x00522ab8), 0, ce, soundTable entry). Unconditional store [ESI+0x878] = 0
// at 0x00522b0a on EVERY exit (count <= 0 JLE path too, 0x00522a3f).
// M145-43 (review 1126 row 0x00522a30): the old draw [0.001,40] gave l,r <= 1602,
// so the clamp-replace legs (0x00522a67/0x00522a94) and the FYL2X <=0/NaN arms
// never ran. The row's premise (g_SoundDbClamp = 10000.0, needs e > 1e10) is
// WRONG - Ghidra read_memory 0x0053dc70 THIS session: 00 00 00 00 00 40 8f 40 =
// 1000.0 and 00 00 00 00 00 88 c3 40 = 25000.0 - but the coverage gap is real,
// and the clamp IS armable WITHOUT touching .rdata: energy 1e26 -> 26000 > 25000.
// The draw now picks per channel from {normal, 1e24 (no clamp), 1e26 (replace),
// 1e25 (boundary), 0.0 (FYL2X -> -inf), -1.0 (invalid -> NaN), NaN, +inf
// (replace, then 25000-25000 = 0)}. CAP (why the ftol-overflow half of the row
// stays uncovered): volume/pan are __ftol outputs pushed as arguments only; with
// soundTable entries pinned 0 the PlayObject obj==NULL gate returns without
// storing them (cs enter/leave), so those int values reach no compared byte -
// these arms add branch reachability, not value observation.
// cs Init in body, memset after (session-556).
static double st_accum_energy_pick(re_st_ctx &st)
{
    switch (st.range(0, 7)) {
    case 0: { uint64_t b = 0x7ff8000000000000ull; double d; memcpy(&d, &b, 8); return d; } // NaN
    case 1: return -1.0;               // FYL2X invalid -> NaN
    case 2: return 0.0;                // FYL2X(0) = -inf
    case 3: { uint64_t b = 0x7ff0000000000000ull; double d; memcpy(&d, &b, 8); return d; } // +inf
    case 4: return 1e24;               // 24000: FCOM keeps (no clamp leg)
    case 5: return 1e26;               // 26000: clamp-replace leg
    case 6: return 1e25;               // 25000.00000..: boundary of the FCOM
    default: return (double)st.range(1, 40000) / 1000.0;   // the old [0.001,40]
    }
}
RE_SELFTEST(0x00522a30, "SoundAccumFlush", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x900);
    st.fill(self, 0x900);
    uint8_t *chTbl = (uint8_t *)st.buf(1, 0x1C0);
    st.fill(chTbl, 0x1C0);
    uint8_t *sTbl = (uint8_t *)st.buf(2, 0x40);
    memset(sTbl, 0, 0x40);
    *(uint32_t *)(self + 0x394) = (uint32_t)(uintptr_t)chTbl;
    *(uint32_t *)(self + 0x390) = (uint32_t)(uintptr_t)sTbl;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    *(uint8_t *)(uintptr_t)0x005eff98 = 1u;   // g_PlayObjInitFlag: the PlayObject
    *(uint32_t *)(uintptr_t)0x005eff68 = 0u;  // entry block calls Strat_atexit ->
    // CRT _onexit -> SmartHeap, which AVs at 0x00524cbd on EVERY case
    // (RE_NOTES 19298ff; the same pin is at st_msound.cpp:850)
    int count = (int)st.range(0, 4) - 1;                    // -1..3 (JLE armable)
    *(int32_t *)(self + 0x878) = count;
    for (int i = 0; i < count && i < 3; ++i) {              // rows cap < 0x900
        uint8_t *row = self + 0x7B8 + i * 0x18;
        int idx = (int)st.range(0, 15);
        *(uint16_t *)row = (uint16_t)idx;
        *(uint32_t *)(chTbl + idx * 0x1C) = (uint32_t)(idx ^ 6); // ce+0x00 soundIdx
        *(double *)(row + 0x08) = st_accum_energy_pick(st);
        *(double *)(row + 0x10) = st_accum_energy_pick(st);
    }
    st.call<AccumFlush_t>(self);
    memset(self + 0x88c, 0, 0x18);
}

typedef void (__attribute__((thiscall)) *FlushQ_t)(void *);
// 0x005227b0: thiscall(self), RET 0. EnterCriticalSection CALL [0x0060058c]
// (LEA ESI,[EBP+0x88c] at 0x005227bd), Leave CALL [0x00600618] at 0x00522980;
// cs Init in body, memset after (session-556 pattern).
// Clock 0x005227d0-0x005227ec: g_ClockPauseCount [0x005bd960] != 0 ->
// now = g_ClockPausedAt [0x005bd964], slot E-0x14; pinned != 0 so the
// timeGetTime CALL [0x006007b0] (NONDET) never runs.
// queued: loop 0x005227fd-0x00522811 tests queueHead self+0x7a4/0x7a8 != 0
// into BL; BL == 0 jumps straight to the cs-leave tail (arm 0).
// Busy scan 0x00522817-0x00522842: ECX = self+0x388 (activeHead); node+0x04
// = channelEntry ptr; AL = [ce+0x02] & 7; JL 0x0052283d skips AL < 3,
// CMP EDX,2/JGE 0x0052283d skips AL >= 5; else byte modeBusy[E-0x16 + AL-3]
// = 1 (0x00522838). node+0x34 = next.
// Queue loop (index slot E-0x8 0..1; EDI = self+0x7ac + q*4 so [EDI-8] =
// queueHead and [EDI] = queueFreeHead): modeBusy[q] != 0 -> skip (0x0052285a
// JNZ). Candidate walk from queueHead (0x00522869): idx = [node+0x00] WORD;
// ce = channelTable[idx*0x1c]; timeout = [ce+0x14]: 0 -> candidate path;
// nonzero -> sum = [node+0x10] enqueueTime + timeout, CMP sum,now
// (0x0052288c JA = sum > now) -> candidate; else node+0x14 = 1 consumed and
// selection skipped (0x00522890). Selection 0x0052289e-0x005228c9: no best
// (ESI == 0) -> take (BL = [ce+0x03] BYTE, order slot E-0xc = [node+0x0c]);
// else CL = [ce+0x03], CMP CL,BL (SIGNED): JL take, JNZ keep, equal ->
// CMP [node+0x0c],bestOrder JNC keep else take. node+0x18 = next.
// Winner 0x005228d4: PlayObject(self, soundTable[[ce_of_winner+0x00] WORD],
// ce, 0, [winner+0x08] volume, [winner+0x04] pan) at 0x00522905 (entries
// pinned 0 -> obj==NULL gate), then winner+0x14 = 1 (0x0052290a).
// Reclaim walk 0x0052290e-0x00522965 over queueHead: node+0x14 != 0 ->
// unlink (head == node -> [EDI-8] = next; next -> next+0x1c = prev;
// prev -> prev+0x18 = next) then push on free head: node+0x1c = 0,
// node+0x18 = old [EDI], old head -> head+0x1c = node, [EDI] = node.
// Queue nodes st.buf stride 0x20 (+0x00 idx W, +0x04 pan, +0x08 volume,
// +0x0c order, +0x10 enqueueTime, +0x14 consumed, +0x18 next, +0x1c prev);
// active nodes st.buf stride 0x38 (+0x04 ce, +0x34 next).
// Arms (st.range 0..7): 0 all heads 0 (BL=0 tail); 1 busy skip (active node
// ce mode 3 -> queue0 skipped, queue1 empty 0x00522867); 2 single candidate
// -> winner play + consumed -> free push (free list was empty); 3 queue1
// expired node (sum <= now -> consumed pre-selection, 0x00522894) +
// candidate winner, both reclaimed (head-insert order); 4 free list holds
// 2 nodes -> push chains, old head+0x1c = node (0x00522957); 5 selection
// chain over 4 nodes (first-take, equal+order>= keep JNC, equal+order< take,
// signed prio< take); 6 activeHead chain modes 0..2 and 5..7 (JL + JGE
// paths) with queue0 processed anyway; 7 both queues have a winner.
RE_SELFTEST(0x005227b0, "SoundFlushQueues", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x900);
    st.fill(self, 0x900);
    uint8_t *chTbl = (uint8_t *)st.buf(1, 0x1C0);
    st.fill(chTbl, 0x1C0);
    uint8_t *nd = (uint8_t *)st.buf(2, 0xC0);      // 6 queue nodes x 0x20
    memset(nd, 0, 0xC0);
    uint8_t *act = (uint8_t *)st.buf(3, 0x70);     // 2 active nodes x 0x38
    memset(act, 0, 0x70);
    uint8_t *sTbl = (uint8_t *)st.buf(4, 0x40);
    memset(sTbl, 0, 0x40);
    *(uint32_t *)(self + 0x394) = (uint32_t)(uintptr_t)chTbl;
    *(uint32_t *)(self + 0x390) = (uint32_t)(uintptr_t)sTbl;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    *(uint8_t *)(uintptr_t)0x005eff98 = 1u;   // g_PlayObjInitFlag (skip the
    *(uint32_t *)(uintptr_t)0x005eff68 = 0u;   // _onexit/SmartHeap AV at
    // 0x00524cbd - see st_msound.cpp:850)
    *(uint32_t *)(uintptr_t)0x005bd960 = 1u;                       // frozen
    uint32_t now = st.range(10000, 60000);
    *(uint32_t *)(uintptr_t)0x005bd964 = now;
    uint32_t arm = st.range(0, 7);
    for (int i = 0; i < 6; ++i) {              // ce entries the nodes point at
        uint8_t *ce = chTbl + i * 0x1C;
        *(uint16_t *)ce = (uint16_t)(i ^ 6);   // small valid soundIdx
        *(uint32_t *)(ce + 0x14) = 0u;         // timeout: candidate
        ce[0x03] = (uint8_t)st.range(0, 255);  // random signed priority
    }
    *(uint32_t *)(self + 0x7A4) = 0u;   // queueHead mode 3
    *(uint32_t *)(self + 0x7A8) = 0u;   // queueHead mode 4
    *(uint32_t *)(self + 0x7AC) = 0u;   // queueFreeHead mode 3
    *(uint32_t *)(self + 0x7B0) = 0u;   // queueFreeHead mode 4
    *(uint32_t *)(self + 0x388) = 0u;   // activeHead
    uint32_t *head0 = (uint32_t *)(self + 0x7A4);
    uint32_t *head1 = (uint32_t *)(self + 0x7A8);
    uint32_t *free0 = (uint32_t *)(self + 0x7AC);
    uint32_t *free1 = (uint32_t *)(self + 0x7B0);
    switch (arm) {
        case 0: break;                                   // all heads 0
        case 1: {                                        // busy skip
            *head0 = (uint32_t)(uintptr_t)nd;            // candidate idx 0
            *(uint16_t *)nd = 0;
            *(uint32_t *)(nd + 0x0c) = st.range(0, 100);
            *(uint32_t *)(act + 0x04) = (uint32_t)(uintptr_t)chTbl;
            chTbl[0x02] = 3;                             // mode&7 = 3
            *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)act;
            break;
        }
        case 2: {                                        // winner play
            *head0 = (uint32_t)(uintptr_t)nd;
            *(uint16_t *)nd = 1;
            *(uint32_t *)(nd + 0x04) = st.rand();        // pan
            *(uint32_t *)(nd + 0x08) = st.rand();        // volume
            *(uint32_t *)(nd + 0x0c) = st.range(0, 100);
            *(uint32_t *)(nd + 0x10) = now;
            break;
        }
        case 3: {                                        // expired + winner
            uint8_t *a = nd, *b = nd + 0x20;
            *head1 = (uint32_t)(uintptr_t)a;
            *(uint16_t *)a = 2; *(uint16_t *)b = 3;
            *(uint32_t *)(a + 0x18) = (uint32_t)(uintptr_t)b;
            *(uint32_t *)(b + 0x1c) = (uint32_t)(uintptr_t)a;
            *(uint32_t *)(b + 0x0c) = st.range(0, 100);
            *(uint32_t *)(chTbl + 2 * 0x1C + 0x14) = 100u;
            *(uint32_t *)(a + 0x10) = now - 200u;        // sum = now-100 <= now
            break;
        }
        case 4: {                                        // free chain 2 deep
            uint8_t *f = nd + 0x60, *g = nd + 0x80, *n0 = nd;
            *free0 = (uint32_t)(uintptr_t)f;
            *(uint32_t *)(f + 0x18) = (uint32_t)(uintptr_t)g;
            *(uint32_t *)(g + 0x1c) = (uint32_t)(uintptr_t)f;
            *head0 = (uint32_t)(uintptr_t)n0;
            *(uint16_t *)n0 = 4;
            *(uint32_t *)(n0 + 0x0c) = st.range(0, 100);
            break;
        }
        case 5: {                                        // selection rule chain
            uint8_t *a = nd, *b = nd + 0x20, *c = nd + 0x40, *d = nd + 0x60;
            *head0 = (uint32_t)(uintptr_t)a;
            *(uint16_t *)a = 0; *(uint16_t *)b = 1;
            *(uint16_t *)c = 2; *(uint16_t *)d = 3;
            *(uint32_t *)(a + 0x18) = (uint32_t)(uintptr_t)b;
            *(uint32_t *)(b + 0x1c) = (uint32_t)(uintptr_t)a;
            *(uint32_t *)(b + 0x18) = (uint32_t)(uintptr_t)c;
            *(uint32_t *)(c + 0x1c) = (uint32_t)(uintptr_t)b;
            *(uint32_t *)(c + 0x18) = (uint32_t)(uintptr_t)d;
            *(uint32_t *)(d + 0x1c) = (uint32_t)(uintptr_t)c;
            *(uint32_t *)(a + 0x0c) = 10; *(uint32_t *)(b + 0x0c) = 20;
            *(uint32_t *)(c + 0x0c) = 5;  *(uint32_t *)(d + 0x0c) = 1;
            chTbl[0 * 0x1C + 0x03] = 5;   chTbl[1 * 0x1C + 0x03] = 5;
            chTbl[2 * 0x1C + 0x03] = 5;   chTbl[3 * 0x1C + 0x03] = 0x80;
            break;
        }
        case 6: {                                        // busy scan no-hits
            *head0 = (uint32_t)(uintptr_t)nd;
            *(uint16_t *)nd = 0;
            *(uint32_t *)(nd + 0x0c) = st.range(0, 100);
            *(uint32_t *)(act + 0x04) = (uint32_t)(uintptr_t)(chTbl + 4 * 0x1C);
            chTbl[4 * 0x1C + 0x02] = (uint8_t)st.range(0, 2);   // mode 0..2 (JL)
            *(uint32_t *)(act + 0x34) = (uint32_t)(uintptr_t)(act + 0x38);
            *(uint32_t *)(act + 0x38 + 0x04) = (uint32_t)(uintptr_t)(chTbl + 5 * 0x1C);
            chTbl[5 * 0x1C + 0x02] = (uint8_t)st.range(5, 7);   // mode 5..7 (JGE)
            *(uint32_t *)(self + 0x388) = (uint32_t)(uintptr_t)act;
            break;
        }
        default: {                                       // 7: two winners
            *head0 = (uint32_t)(uintptr_t)nd;
            *(uint16_t *)nd = 0;
            *(uint32_t *)(nd + 0x0c) = st.range(0, 100);
            *head1 = (uint32_t)(uintptr_t)(nd + 0x20);
            *(uint16_t *)(nd + 0x20) = 1;
            *(uint32_t *)(nd + 0x20 + 0x0c) = st.range(0, 100);
            break;
        }
    }
    st.call<FlushQ_t>(self);
    memset(self + 0x88c, 0, 0x18);
}

typedef void (__attribute__((thiscall)) *SetPos_t)(void *, int, float, float, float, int);
// 0x005223c0: thiscall(self, channelIdx, x, y, z, flag), RET 0x14 (c21400 at
// 0x00522754/0x00522777/0x00522783). Gates in asm order: (DX == -1) at
// 0x005223c7/0x005223d1; ce+0x00 soundIdx == -1 at 0x005223ea;
// g_SoundSfxVolIdx [0x005ef064] == 0 at 0x005223f5; g_SoundEnabled
// [0x00544eac] == 0 at 0x00522402; g_pCameraController_5bde80 == 0 at
// 0x0052240f. Net block 0x0052241c-0x00522440: only when g_NetSession_574644
// != 0 AND flag == 0 -> CALL 0x0040e830 with ECX = [session], EDX = raw idx
// (Sound_NetChannelPos, msound.cpp:2198 - needs a real net session object,
// so the test pins the pair so the CALL is never taken but exercises both
// JZ/JNZ gates). Listener = controller+0x70..78 (ADD EDX,0x70 at 0x0052245b;
// three FSUB slots E-0xc/E-0x8/E-0x4 = dx,dy,dz, x87expr 0x00522488/48e/49a).
// Distance gate 0x005224c5 FCOMPP: x87expr = compare (dx*dx+dy*dy+dz*dz)
// with (maxDistance*maxDistance); JZ 0x0052277a exits when distSq > maxSq
// (C0|C3 clear) -> exit only FSTP ST0 (arm 5). sqrt then FST into the x arg
// slot (0x005224d4, distF); FCOMP minDistance at 0x005224d8: AH&0x41 != 0
// (sqrt <= min or unordered) -> MOVSX EDI = ce+0x06 baseVolume (0x005224e2,
// arm 6 with min > every distance). Rolloff model CMP [ce+0x10] dword:
// 0x3f800000 linear (ftol(-20000 - delta*(1-t)), delta = 0xfffff830 -
// baseVolume), 0x40000000 quadratic (0x00522554 FMUL ST1 before 0x00522556
// FMULP), else pow(factor, rolloff) via CALL 0x0052a540 (0x0052256b; the
// _CIpow CRT twin per crt_compat.cpp - same values both sides). t =
// (distF - min)/(max - min) with distF the ROUNDED sqrt slot. volume +=
// g_MusicVolTable_56e988[sfxVolIdx] (0x0052260e, sfxVolIdx pinned 1..7).
// Pan block 0x00522592-0x005226ab (x87expr THIS session): dotRight/dotFwd
// from dx,dy,dz x view-matrix globals 0x00558e08/18/28 and 0x00558e10/20/30
// (writable .data, pinned per case); projX = raw dotR*dx + raw dotF*dx
// (FSTP slot E-0x18 at 0x0052261f - squares use the rounded float),
// projY/projZ use (float)dotRight (slot E+0x8 FST at 0x005225f0) * dy/dz +
// raw dotFwd, squared as raw*rounded (0x00522643-5b) - the rebuild C was
// fixed to that this session; projLen = sqrt(...), FSTP slot (projLenF),
// three FDIVs by projLenF, FMUL view components, FMUL [0x0053dc6c] = 2000.0,
// CALL 0x005283d0 _ftol = pan. View components pinned POSITIVE and position
// offsets positive -> dotRight+dotFwd > 0 strictly, projLen != 0 always
// (the 0x00522673 FDIV-by-zero path is deliberately unreachable).
// Tail 0x005226b3: TEST [ce+0x02],0x10: set -> Db chains (FLD 10.0, FILD,
// FSUB [0x0053dc58] = -25000.0, FMUL [0x0053dc60] = 0.001, CALL 0x0052a540)
// both sides of pan<0/JGE 0x005226be, then SoundAccumulate (0x00522748,
// hooked -> same C both sides; accum rows at self+0x7b8, count pinned
// 0..7 first); clear -> PlayObject(self, soundTable[[ce+0x00]], ce, 0,
// volume, pan) at 0x0052276b (sTbl entries pinned 0 -> obj==NULL gate).
// Bounds: volume in [-37000, +21000] + table values, pan |.| <= ~14000
// (view components <= 4.0) -> Db exponent (v+25000)/1000 <= ~46, all ftol
// inputs finite. Arms (st.range 0..9): 0 idx -1, 1 soundIdx -1, 2 sfxIdx 0,
// 3 enabled 0, 4 camera 0, 5 dist > max exit, 6 dist <= min baseVolume,
// 7 full attenuation path with rolloff sub-arm 1.0/2.0/0.5 (pow twin),
// 8/9 x87-spill arms (M145-24: the review's X87_SPILL_PRECISION row proved real
// against x87expr THIS session; the C in msound.cpp:2573-2595 was fixed from
// rounded-squared to raw-times-rounded for dx/dy - arms 8/9 are the catching
// cases, coordinates far too coarse to hit by the /2//4 quantized random fills).
RE_SELFTEST(0x005223c0, "SoundSetChannelPos", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x900);
    st.fill(self, 0x900);
    uint8_t *chTbl = (uint8_t *)st.buf(1, 0x1C0);
    st.fill(chTbl, 0x1C0);
    uint8_t *sTbl = (uint8_t *)st.buf(2, 0x40);
    memset(sTbl, 0, 0x40);
    uint8_t *cam = (uint8_t *)st.buf(3, 0x100);
    memset(cam, 0, 0x100);
    *(uint32_t *)(self + 0x394) = (uint32_t)(uintptr_t)chTbl;
    *(uint32_t *)(self + 0x390) = (uint32_t)(uintptr_t)sTbl;
    InitializeCriticalSection((CRITICAL_SECTION *)(self + 0x88c));
    *(uint8_t *)(uintptr_t)0x005eff98 = 1u;   // g_PlayObjInitFlag (skip the
    *(uint32_t *)(uintptr_t)0x005eff68 = 0u;   // _onexit/SmartHeap AV at
    // 0x00524cbd - see st_msound.cpp:850)
    *(int32_t *)(self + 0x878) = (int32_t)st.range(0, 7);   // accum rows cap
    uint32_t arm = st.range(0, 9);          // 8/9 = x87-spill arms (M145-24)
    int idx = (int)st.range(0, 15);
    uint8_t *ce = chTbl + idx * 0x1C;
    // view matrix: positive, <= 4.0 (pan bound; projLen != 0 proof)
    const uint32_t va[6] = {0x00558e08u, 0x00558e18u, 0x00558e28u,
                            0x00558e10u, 0x00558e20u, 0x00558e30u};
    for (int i = 0; i < 6; ++i)
        *(float *)(uintptr_t)va[i] = (float)st.range(1, 16) / 4.0f;
    float lx = (float)((int32_t)st.range(0, 200) - 100) / 4.0f;
    float ly = (float)((int32_t)st.range(0, 200) - 100) / 4.0f;
    float lz = (float)((int32_t)st.range(0, 200) - 100) / 4.0f;
    if (arm >= 8) { lx = 1.5f; ly = 2.5f; lz = 3.5f; }   // spill arms (see hdr)
    *(float *)(cam + 0x70) = lx;
    *(float *)(cam + 0x74) = ly;
    *(float *)(cam + 0x78) = lz;
    *(uint32_t *)(uintptr_t)0x005bde80 = (arm == 4) ? 0u : (uint32_t)(uintptr_t)cam;
    uint32_t net = st.range(0, 1);   // gate pair only; CALL never taken
    int flag = net ? 1 : (int)st.range(0, 1);
    *(uint32_t *)(uintptr_t)0x00574644 = net ? (uint32_t)(uintptr_t)cam : 0u;
    *(uint32_t *)(uintptr_t)0x00544eac = (arm == 3) ? 0u : 1u;
    *(uint32_t *)(uintptr_t)0x005ef064 = (arm == 2) ? 0u : st.range(1, 7);
    *(uint16_t *)ce = (arm == 1) ? 0xFFFFu : (uint16_t)(idx ^ 7);
    *(int16_t *)(ce + 0x06) = (int16_t)((int32_t)st.range(0, 38000) - 19000);
    float minD, maxD;
    if (arm == 5) { minD = 1.0f; maxD = 20.0f; }
    else if (arm == 6) { minD = 400.0f; maxD = 500.0f; }
    else if (arm == 8) { minD = 1.0f; maxD = 16777216.0f; }
    else if (arm == 9) { minD = 16777216.0f; maxD = 16777218.0f; }
    else { minD = (float)st.range(20, 60); maxD = minD + (float)st.range(60, 200); }
    *(float *)(ce + 0x08) = minD;
    *(float *)(ce + 0x0c) = maxD;
    float roll = 1.0f;
    if (arm == 7) {
        uint32_t sub = st.range(0, 2);
        roll = (sub == 0) ? 1.0f : (sub == 1) ? 2.0f : 0.5f;
    } else if (arm >= 2 && arm < 8) {
        roll = 0.5f;                     // pow twin 0x0052a540 on other arms too
    }                                        // (8/9 keep 1.0f: linear model)
    *(float *)(ce + 0x10) = roll;
    ce[0x02] = st.range(0, 1) ? 0x10u : 0u;
    if (arm == 0) idx = -1;
    float px, py, pz;
    if (arm >= 8) {
        // x87-spill arms (mirror the msound.cpp distance block). y/z EQUAL the
        // listener (rawDy = rawDz = 0); x - 1.5f = 16777216.5 stays exact on the
        // 80-bit stack while the rounded float slot is 16777216.0f: the asm sum
        // raw*rounded = 2^48 + 2^23, a rounded-only sum = 2^48 (2^23 apart).
        // arm 8: maxSq = 2^48 -> 1998 JZ-exits (distSq > maxSq at 005224c5); C
        //        that squares the ROUNDED slot saw distSq == maxSq and CONTINUED
        //        (accum row / PlayObject gate writes) -> catching case.
        // arm 9: maxD = 16777218 keeps both sides in; minD = 16777216.0f splits
        //        the min-gate 005224d8: raw sqrt = 16777216.25 > min -> attenu-
        //        ation, a rounded sqrt == min -> baseVolume -> catching case.
        //        distF = (float)16777216.25 = 16777216.0f on BOTH paths, so
        //        t = 0, factor = 1 (roll 1.0f = linear model bits 0x3f800000):
        //        volume/pan are bit-identical once distSq carries the raw factors.
        px = 16777218.0f; py = ly; pz = lz;
    } else {
        int lo = (arm == 5) ? 30 : 2, hi = (arm == 5) ? 1000 : 100;
        float dx = (float)st.range(lo, hi) / 2.0f;
        float dy = (float)st.range(lo, hi) / 2.0f;
        float dz = (float)st.range(lo, hi) / 2.0f;
        px = lx + dx; py = ly + dy; pz = lz + dz;
    }
    st.call<SetPos_t>(self, idx, px, py, pz, flag);
    memset(self + 0x88c, 0, 0x18);
}
