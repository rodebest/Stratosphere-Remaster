// Differential self-tests for the FastMouse mouse-event recorder (src/game/fastmouse.cpp).
// Framework: src/core/selftest.h.  Every address/offset below comes from the asm of
// 0x004e0ec0..0x004e1750 and 0x004e09e0 (fnctx.py, session 98) and of 0x004e1760..0x004e1a4a
// (decomp/strat_all.asm lines 291689-291918, sed slice, session 99).
//
// IMPORTANT - intentional divergence: fastmouse.cpp FIXES the original bug that the release /
// double-click accumulators of the RIGHT button and of MIDDLE up/double got (x, x) instead of
// (x, y) (asm: 0x004e10a3-0x004e10aa, 0x004e113e-0x004e1145, 0x004e11ea-0x004e11f1 store DX into
// both words; 0x004e154a stores CX into dbl.y 0x5ee700).  A FAIL there with x != y is by design,
// so on exactly those paths (msg 0x205/0x206/0x208/0x209 of RecordMouseEvent, and FM_MiddleDouble)
// the tests draw y = x; everything else (bits, mods, last records, queue entries, order, empty-
// accumulator gate) is then still compared with independent x/y.
#include "../core/selftest.h"
#include "../game/fastmouse.h"   // MouseRec / MouseClick / ClickSet: one definition (work log 11.53)
#include "../data/globals.h"   // D5: canonical names of the .data globals below (the struct
                               // types MouseRec/ClickSet stay file-local; the macro bodies
                               // resolve them in this TU)

namespace {

#pragma pack(push, 1)
#pragma pack(pop)
static_assert(sizeof(MouseRec) == 6 && sizeof(ClickSet) == 18, "layout");

// strat.exe .data globals (the .data/.bss reset before each side makes seeding these deterministic
// on both sides; the runner compares the whole .data/.bss afterwards).
// D5: these .data addresses are the globals.h names below; &NAME is the byte/object view.
MouseRec  *const liveP    = &g_MouseLive;           // live record (0x4e12d0 entry MOV DL,[5ee770])
MouseRec  *const lastL    = &g_LastLeft;            // last left event  (0x4e1305 c6 05 08e75e00,1)
MouseRec  *const lastR    = &g_LastRight;           // last right event (0x4e13b5)
MouseRec  *const lastM    = &g_LastMiddle;          // last middle event(0x4e1465)
ClickSet  *const accL     = &g_AccLeft;             // L press 98/x9a/y9c, release 9e/a0/a2, dbl a4/a6/a8
ClickSet  *const accR     = &g_AccRight;            // R press 80/82/84, release 86/88/8a, dbl 8c/8e/90
ClickSet  *const accM     = &g_AccMiddle;           // M press f0/f2/f4, release f6/f8/fa, dbl fc/fe/00(e7)
uint8_t   *const wrIdx    = &g_MouseQueueWrite_5ee724;  // queue write index: INC byte (0x4e1370 fe 05)
uint8_t   *const rdIdx    = &g_MouseQueueRead_5eedb4;   // queue read index ("full" CMP BL,[5eedb4] 0x4e1348)
uint32_t  *const frameCnt = &g_MouseFrame_5eedc0;   // FM_FrameSnapshot counter (0x4e1580 MOV EDX,[5eedc0])
uint8_t   *const fkCur    = g_KeyPrev_5ee5c0;       // FK_GetKey 0x4e09e0: *out2 = [5ee5c0 + key&0xff] (0x4e09f5)
// Session 99: the three per-frame snapshots (written by FM_FrameSnapshot 0x4e1580) and the
// 256-entry event queue (FM_PopEvent indexes it with the read BYTE: 0x4e1965 AND EAX,0xff,
// entry at [EAX*2 + 0x5ee778], 6 bytes).
ClickSet  *const snapL    = (ClickSet *)&g_SnapPressMods_5ee710; // L: getters 0x4e1760 (press) / 0x4e1850 (rel +6)
ClickSet  *const snapR    = &g_SnapRight;           // R: 0x4e1800 / 0x4e18f0
ClickSet  *const snapM    = &g_SnapMiddle;          // M: 0x4e17b0 / 0x4e18a0
MouseRec  *const queue    = g_EventQueue;           // 0x5ee778..0x5eed77

// Seed live + the three last-event records + the three accumulators with random bytes.
void seed_rec(re_st_ctx &st)
{
    st.fill(liveP, sizeof(MouseRec));
    st.fill(lastL, sizeof(MouseRec));
    st.fill(lastR, sizeof(MouseRec));
    st.fill(lastM, sizeof(MouseRec));
    st.fill(accL, sizeof(ClickSet));
    st.fill(accR, sizeof(ClickSet));
    st.fill(accM, sizeof(ClickSet));
}

// Seed the event queue indices. idx is masked to 0xff and the entry write is [EAX*6+5ee778]
// (0x4e1350-0x4e1370), so any idx stays in .data; 0..40 keeps it in the queue array itself.
void seed_queue(re_st_ctx &st)
{
    *wrIdx = (uint8_t)st.range(0, 40);
    *rdIdx = (uint8_t)st.range(0, 40);
    if (st.range(0, 3) == 0)
        *rdIdx = (uint8_t)(*wrIdx + 1);   // exercise the queue-full drop (CMP/JZ 0x4e1348/0x4e134e)
}

// x/y as passed on the stack are stored as low WORDs only (0x4e12f7 66 89 0d etc.), so draw full
// WORD values (a negative int must sign-extend the same way on both sides: it cannot, the store
// takes the low 16 bits only - and the rebuilt (int16_t) cast does the same).
int16_t rnd_coord(re_st_ctx &st) { return (int16_t)st.range(0, 0xffff); }

// Shared body of the six snapshot getters 0x004e1760..0x004e1932 (asm seen session 99):
// every argument is TEST/JZ-guarded (0x004e1766 etc.), so a NULL out pointer just skips its
// store - exercise that. out0 (m) = mods & 0xE0 as DWORD: the press getters load the whole
// DWORD at base (0x004e1768-0x004e1774) but the AND mask keeps only bits 5-7 of the low byte;
// the release getters load only CL (0x004e1858-0x004e1864) - the same AND kills the stale
// upper ECX bits, so both give flags & 0xE0. out1/out2 = MOVSX of the WORDs at base+2/+4
// (press) or base+8/base+0xa (release). Return = MOVSX of the flags BYTE at base (press) or
// base+6 (release), AND 1. All RET 0xc.
typedef int (__attribute__((stdcall)) * Get_t)(uint32_t *, int32_t *, int32_t *);
void getter_test(re_st_ctx &st, ClickSet *snap)
{
    st.fill(snap, sizeof(ClickSet));               // press + release + dbl, all random
    uint32_t *mb = (uint32_t *)st.buf(0, 4);
    int32_t  *xb = (int32_t *)st.buf(1, 4);
    int32_t  *yb = (int32_t *)st.buf(2, 4);
    uint32_t *m = st.range(0, 3) ? mb : nullptr;   // 25% NULL per arg: the guard paths
    int32_t  *x = st.range(0, 3) ? xb : nullptr;
    int32_t  *y = st.range(0, 3) ? yb : nullptr;
    st.ret(st.call<Get_t>(m, x, y));
}

} // namespace

// ---------------------------------------------------------------------------
// 0x004e0ec0 FM_RecordMouseEvent - fastcall ECX = msg, EDX = MOUSEHOOKSTRUCT* (only pt, offsets
// 0/4, is read: 0x004e0ed8 MOV EAX,[EDX+4] / MOV EDX,[EDX]). Jump table [EAX*4+0x4e1234] over
// msg-0x200 = 0..9, JA -> 0x4e1231 = plain RET with no writes (rebuilt default: break).
// 0x201/0x204/0x207/0x209 PUSH y,x + XOR ECX,ECX + CALL 0x4e12d0/0x4e1380/0x4e1430/0x4e14e0.
// ---------------------------------------------------------------------------
typedef void (__attribute__((fastcall)) * RecEv_t)(unsigned, void *);
RE_SELFTEST(0x004e0ec0, "FM_RecordMouseEvent", 400)
{
    int32_t *hs = (int32_t *)st.buf(0, 16);
    st.fill(hs, 16);
    seed_rec(st);
    seed_queue(st);
    unsigned msg;
    if (st.range(0, 4) == 0)                 // 20%: no case in [0x200,0x209] -> default RET
        msg = st.range(0x20a, 0x2ff);
    else
        msg = st.range(0x200, 0x209);
    if (msg == 0x205 || msg == 0x206 || msg == 0x208 || msg == 0x209)
        hs[1] = hs[0];                       // see file header: (x,x) bug fixed in the rebuild
    // M145-27 (row t3_s0629, addition beyond the row): the queue byte-index WRAP
    // edge. The gate is (char)(wr + 1) != rd with wr = [0x5ee724] read at entry;
    // wr = 255 makes (char)(255+1) = 0, rd = 1 keeps it unequal, so the queue
    // write runs: entry cell (wr & 0xff) * 6 + 0x5ee778 = cell 255 and the
    // INC-BYTE update stores wr = 0. seed_queue only seeds 0..40, so the wrap
    // cell and the byte overflow were never sampled (a 32-bit or unmasked
    // rebuild would differ in [0x5eed78] / the wr byte - both compared .data).
    if (st.range(0, 4) == 0) {
        *wrIdx = 255;
        *rdIdx = 1;
    }
    st.call<RecEv_t>(msg, hs);
}

// ---------------------------------------------------------------------------
// 0x004e1260 FM_UpdateModifiers - cdecl, plain RET (PUSH ECX/EBX, RET 0). Three CALLs of
// 0x004e09e0 (PUSH 0,0,&down,key; XOR ECX,ECX; RET 0x10). 0x4e09e0 = FK_GetKey (already rebuilt
// in fastkey.cpp; in self-test mode BOTH sides run the original code at 0x4e09e0, which reads
// only the .data key tables, e.g. 0x004e09f5 MOV DL,[EDX+0x5ee5c0]) -> no API, deterministic.
// Shift 0x10 down -> v = 0x81 (MOV EBX,0x81 at 0x4e1281, SET not OR), Alt 0x12 -> |0x40,
// Ctrl 0x11 -> |0x20, result byte to live.mods [0x5ee771] at 0x4e12c0.
// Only out param #2 is used (params 3/4 pushed 0: TEST/JZ 0x004e0a03/0x004e0a3c skip them), and
// it returns fkCur[key], so seed exactly fkCur[0x10/0x11/0x12].
// ---------------------------------------------------------------------------
typedef void (*UpdMod_t)(void);
RE_SELFTEST(0x004e1260, "FM_UpdateModifiers", 300)
{
    st.fill(liveP, sizeof(MouseRec));        // live.type untouched, keep it random-but-equal
    fkCur[0x10] = (uint8_t)st.range(0, 1);   // shift
    fkCur[0x12] = (uint8_t)st.range(0, 1);   // alt
    fkCur[0x11] = (uint8_t)st.range(0, 1);   // ctrl
    st.call<UpdMod_t>();
}

// ---------------------------------------------------------------------------
// 0x004e12d0 / 0x004e1380 / 0x004e1430 FM_{Left,Right,Middle}Down - stdcall(int x, int y) RET 8.
// Shape (LeftDown asm): entry CMP word [accBase],0 (0x004e12dd, flags live to JNZ 0x004e1320),
// live.type |= 0x10/0x20/0x40, live.x/y = WORD x/y, last = {1, live.mods, x, y}, if the word at
// accBase was 0: press.x/y = x,y and press.mods = zero-ext(live.mods) (0x004e1325-0x004e1335:
// correct x,y here - NOT part of the (x,x) bug), then queue 0x11/0x21/0x41 (mods byte, x, y).
// x != y is allowed: no fixed-bug path involved.
// ---------------------------------------------------------------------------
typedef void (__attribute__((stdcall)) * Down_t)(int, int);
RE_SELFTEST(0x004e12d0, "FM_LeftDown", 300)
{
    seed_rec(st);
    seed_queue(st);
    accL->press.mods = (uint16_t)(st.range(0, 1) ? 0 : st.range(1, 0xffff));
    int x = rnd_coord(st), y = rnd_coord(st);
    st.call<Down_t>(x, y);
}
RE_SELFTEST(0x004e1380, "FM_RightDown", 300)
{
    seed_rec(st);
    seed_queue(st);
    accR->press.mods = (uint16_t)(st.range(0, 1) ? 0 : st.range(1, 0xffff));
    int x = rnd_coord(st), y = rnd_coord(st);
    st.call<Down_t>(x, y);
}
RE_SELFTEST(0x004e1430, "FM_MiddleDown", 300)
{
    seed_rec(st);
    seed_queue(st);
    accM->press.mods = (uint16_t)(st.range(0, 1) ? 0 : st.range(1, 0xffff));
    int x = rnd_coord(st), y = rnd_coord(st);
    st.call<Down_t>(x, y);
}

// ---------------------------------------------------------------------------
// 0x004e14e0 FM_MiddleDouble - stdcall RET 8. dbl.mods word 0x005ee6fc = zero-ext(live.mods)
// UNCONDITIONALLY (0x004e14f6-0x004e14fc), last = {4, mods, x, y} correct, dbl.x 0x005ee6fe = CX
// but dbl.y 0x005ee700 = CX too (0x004e1543-0x004e154a: the bug the rebuild fixes) -> y = x here.
// Queue 0x44 (mods, x, y) correct.
// ---------------------------------------------------------------------------
RE_SELFTEST(0x004e14e0, "FM_MiddleDouble", 300)
{
    seed_rec(st);
    seed_queue(st);
    // M145-27 (row t3_s0629, addition beyond the row): queue byte-index WRAP
    // edge, same shape as the 0x004e0ec0 body: gate (char)(wr+1) != rd, entry
    // cell (wr & 0xff)*6, INC byte wr 255 -> 0. The (x,x) call itself is the
    // inherent consequence of the un-gated (x,x)-fix deviation (file header).
    if (st.range(0, 4) == 0) {
        *wrIdx = 255;
        *rdIdx = 1;
    }
    int x = rnd_coord(st);
    st.call<Down_t>(x, x);
}

// ---------------------------------------------------------------------------
// 0x004e1580 FM_FrameSnapshot - thiscall ECX = uint32_t *stamp, plain RET; EDX is made inside
// (0x004e1580 MOV EDX,[0x005eedc0]), the caller's EDX is never read. Match (*stamp == counter,
// 0x004e1588 CMP/JNZ 0x004e1728): counter+1 (INC EDX at 0x004e1595, stored 0x004e1638), copy the
// three 18-byte accs to the snapshots (4,4,4,4 and one WORD), clear press.mods WORD first, THEN
// reseed if last.type == 1 (CMP 0x004e162f) and release.mods != 0 (CMP 0x004e1646): press.mods =
// zero-ext(last.mods) (MOVZX 0x004e164f), press.x/y = last.x/y; then release.mods/dbl.mods words
// cleared (0x004e1681/0x004e1687), x/y left stale (QUIRK). Non-match: just *stamp = counter
// (0x004e1728 MOV [ECX],EDX).
// ---------------------------------------------------------------------------
typedef void (__attribute__((fastcall)) * Snap_t)(uint32_t *, void *);
RE_SELFTEST(0x004e1580, "FM_FrameSnapshot", 300)
{
    seed_rec(st);
    // bias the reseed inputs (last.type == 1, release.mods != 0) toward covered combos
    lastL->type = (st.range(0, 1) ? 1 : lastL->type);
    lastR->type = (st.range(0, 1) ? 1 : lastR->type);
    lastM->type = (st.range(0, 1) ? 1 : lastM->type);
    accL->release.mods = (uint16_t)(st.range(0, 1) ? accL->release.mods : 0);
    accR->release.mods = (uint16_t)(st.range(0, 1) ? accR->release.mods : 0);
    accM->release.mods = (uint16_t)(st.range(0, 1) ? accM->release.mods : 0);
    uint32_t cnt = st.rand();
    *frameCnt = cnt;
    uint32_t *stamp = (uint32_t *)st.buf(0, 4);
    st.fill(stamp, 4);
    if (st.range(0, 1))
        *stamp = cnt;                        // match path
    else if (*stamp == cnt)
        *stamp = cnt ^ 0x5eed;               // non-match path (must actually differ)
    st.call<Snap_t>(stamp, (void *)0);
    st.ret(*stamp);                          // also compared as buffer; harmless double check
}

// ---------------------------------------------------------------------------
// 0x004e1730/0x004e1740/0x004e1750 FM_Is{Left,Right,Middle}Down - cdecl, no args:
// MOV AL,[0x005ee770]; AND EAX,0x10|0x20|0x40; RET. The AND EAX kills the untouched upper EAX
// bytes, so the return is exactly live.type & mask on both sides.
// ---------------------------------------------------------------------------
typedef int (*IsDown_t)(void);
RE_SELFTEST(0x004e1730, "FM_IsLeftDown", 200)
{
    liveP->type = (uint8_t)st.rand();
    st.ret(st.call<IsDown_t>());
}
RE_SELFTEST(0x004e1740, "FM_IsRightDown", 200)
{
    liveP->type = (uint8_t)st.rand();
    st.ret(st.call<IsDown_t>());
}
RE_SELFTEST(0x004e1750, "FM_IsMiddleDown", 200)
{
    liveP->type = (uint8_t)st.rand();
    st.ret(st.call<IsDown_t>());
}

// ---------------------------------------------------------------------------
// T2b (session 99): the six snapshot getters, each identical apart from which ClickSet it
// reads (see the getter_test comment for the shared shape):
//   0x004e1760 L press 0x5ee710   0x004e17b0 M press 0x5ee750   0x004e1800 R press 0x5ee730
//   0x004e1850 L rel +6           0x004e18a0 M rel +6           0x004e18f0 R rel +6
// ---------------------------------------------------------------------------
RE_SELFTEST(0x004e1760, "FM_GetLeftPress", 200)
{
    getter_test(st, snapL);
}
RE_SELFTEST(0x004e17b0, "FM_GetMiddlePress", 200)
{
    getter_test(st, snapM);
}
RE_SELFTEST(0x004e1800, "FM_GetRightPress", 200)
{
    getter_test(st, snapR);
}
RE_SELFTEST(0x004e1850, "FM_GetLeftRelease", 200)
{
    getter_test(st, snapL);
}
RE_SELFTEST(0x004e18a0, "FM_GetMiddleRelease", 200)
{
    getter_test(st, snapM);
}
RE_SELFTEST(0x004e18f0, "FM_GetRightRelease", 200)
{
    getter_test(st, snapR);
}

// ---------------------------------------------------------------------------
// 0x004e1940 FM_PopEvent - __stdcall(MouseRec *out, uint8_t filter), RET 0x8, returns 1/0.
// Empty queue first: CMP CL,[0x5ee724] AL,[0x5eedb4] JZ -> XOR EAX,EX; RET 0 (0x004e1959-
// 0x004e195b/0x004e19d2). Found = entry.type has BOTH a filter&0x70 bit and a filter&7 bit
// (MOV AL,[rd*6+0x5ee778]; TEST AL,DL JZ skip; TEST AL,BL JNZ found, 0x004e196d-0x004e197a);
// non-matches are consumed (INC AL byte; MOV [0x5eedb4],AL; CMP CL,AL; JNZ loop,
// 0x004e197c-0x004e1990). Found copies the entry as DWORD at 0x004e19b3 + WORD at
// 0x004e19b5-0x004e19b9 into out (NO NULL test on out - always pass a real buffer), advances
// the read byte (0x004e19bd-0x004e19c4) and returns 1. rd/wr are bytes and the entry index is
// (rd dword & 0xff)*3*2 (0x004e1965/0x004e196d), so when rd > wr the scan wraps through
// entry 255: seed the whole 256-slot queue.
// ---------------------------------------------------------------------------
typedef int (__attribute__((stdcall)) * Pop_t)(MouseRec *, uint8_t);
RE_SELFTEST(0x004e1940, "FM_PopEvent", 400)
{
    *wrIdx = (uint8_t)st.range(0, 40);
    *rdIdx = (uint8_t)st.range(0, 40);
    if (st.range(0, 3) == 0)
        *rdIdx = *wrIdx;                            // empty queue
    st.fill(queue, 256 * sizeof(MouseRec));
    uint8_t f = (uint8_t)st.rand();
    if ((f & 0x70) && (f & 0x07) && st.range(0, 1)) {
        int span = (*wrIdx - *rdIdx) & 0xff;        // 0 only when empty
        if (span > 0) {
            int i = (*rdIdx + (int)st.range(0, (uint32_t)span - 1)) & 0xff;
            queue[i].type = (uint8_t)((queue[i].type & 0x88) | (f & 0x77)); // force a match
        }
    }
    MouseRec *o = (MouseRec *)st.buf(0, 8);         // 6 bytes written on the found path
    st.fill(o, 8);
    st.ret(st.call<Pop_t>(o, f));
}

// ---------------------------------------------------------------------------
// 0x004e19e0 FM_ClearMouse - __cdecl, no args, RET at 0x004e1a4a with EAX=0 (XOR at
// 0x004e1a0c). The dead-code byte loop 0x004e19eb-0x004e1a07 just advances the read byte to
// the write byte (any byte pair terminates). live 0x5ee770 becomes {0,1,0,0}: the dword store
// at 0x004e1a0e zeroes type/mods/x, MOV byte [0x005ee771],1 (0x004e1a13) sets live.mods, the
// word store 0x004e1a20 zeroes y.  MOV ECX,[0x005ee770] at 0x004e1a1a reloads that dword AFTER
// the byte store, so ECX = 0x00000100 (AX stays 0) and lastM 0x5ee768 (0x004e1a26/0x004e1a2c),
// lastL 0x5ee708 (0x004e1a32/0x004e1a38), lastR 0x5ee6d8 (0x004e1a3e/0x004e1a44) also become
// {0,1,0,0} - mods bytes 0x5ee769/0x5ee709/0x5ee6d9 get 1, not 0. The records are seeded with
// random bytes, so a wrong mods value shows up in the .data comparison (it did, once).
// ---------------------------------------------------------------------------
typedef int (*Clear_t)(void);
RE_SELFTEST(0x004e19e0, "FM_ClearMouse", 300)
{
    *wrIdx = (uint8_t)st.rand();
    *rdIdx = (uint8_t)st.rand();
    if (st.range(0, 3) == 0)
        *rdIdx = *wrIdx;
    st.fill(liveP, sizeof(MouseRec));
    st.fill(lastL, sizeof(MouseRec));
    st.fill(lastR, sizeof(MouseRec));
    st.fill(lastM, sizeof(MouseRec));
    st.ret(st.call<Clear_t>());
}
