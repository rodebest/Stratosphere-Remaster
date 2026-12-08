// Differential self-tests for the FastKey keyboard library (src/game/fastkey.cpp).
// See src/core/selftest.h. T6 chunk 1, session 170; D5 renamed the fk_* locals to the
// canonical globals.h names.
// The global tables below are the same .data addresses fastkey.cpp uses; .data is
// reset before each side and compared after, so seeding and results both check without
// st.ret() unless there is a return value or an out pointer.
#include "../core/selftest.h"
#include "../data/globals.h"
#include <string.h>

#define fk_KeyLive    g_KeyLive_5ee0a0
#define fk_KeyCur     g_KeyCur_5ee1a0
#define fk_KeyPrev    g_KeyPrev_5ee5c0
#define fk_KeyAcc     g_KeyAcc_5ee3b8
#define fk_KeyAccPrev g_KeyAccPrev_5ee4b8
#define fk_KeyQueue   g_KeyQueue_5ee2a8
#define fk_QRead      g_KeyQueueRead_5ee090
#define fk_QWrite     g_KeyQueueWrite_5ee094
#define fk_FlagA      g_KeyFlagA_5ee0b0
#define fk_FlagRight  g_KeyFlagRight_5ee0b1
#define fk_FlagMid    g_KeyFlagMid_5ee0b2
#define fk_Frame      g_KeyFrame_5ee6d4

// 0x004e0150 __stdcall(float a, float b) -> uint32, RET 8:
// EAX = (trunc((a+[0x54a794])*[0x54a790]) & 0xffff) | (same(b) << 16), x87
// round-toward-zero for the FISTPs. Raw-bit draws exercise NaN/Inf (FISTP ->
// INT_MIN on both sides; the status word is not compared, the control word is
// restored by both).
typedef uint32_t (__attribute__((stdcall)) *PackPoint_t)(float, float);
RE_SELFTEST(0x004e0150, "FK_PackPoint", 400)
{
    float a, b;
    if (st.range(0, 3) == 0) {
        uint32_t bits = st.rand();
        memcpy(&a, &bits, 4);
        bits = st.rand();
        memcpy(&b, &bits, 4);
    } else {
        a = (float)((int32_t)st.range(0, 199999) - 100000) / 4.0f;
        b = (float)((int32_t)st.range(0, 199999) - 100000) / 4.0f;
    }
    st.ret(st.call<PackPoint_t>(a, b));
}

// 0x004e08f0 __stdcall(uint32 key), RET 4. Sets live[k]=cur[k]=flags and pushes
// (key,flags) on the ring unless (uint8)(w+2)==r (the overflow quirk). Flags and
// both indices are seeded so every branch runs; tables and indices live in .data.
typedef void (__attribute__((stdcall)) *KeyDown_t)(uint32_t);
RE_SELFTEST(0x004e08f0, "FK_KeyDown", 400)
{
    st.fill(&fk_KeyLive, 256);
    st.fill(&fk_KeyCur, 256);
    st.fill(&fk_KeyQueue, 256);
    // M145-41 (row t3_s0908_fastkey): claim TRUE - fk_KeyLive spans
    // 0x005ee0a0..0x005ee19f, which CONTAINS the three modifier globals at
    // 0x005ee0b0/b1/b2; the old body set the flags BEFORE this fill, so the random
    // bytes clobbered them and each zero branch (004e08fa JZ after TEST of
    // [0x005ee0b0], 004e0905 JZ for [0x005ee0b2], 004e0911 JZ for [0x005ee0b1];
    // asm.py 0x004e08f0 THIS session) saw ~1/256, leaving the CL masks
    // {1,21,41,61,81,A1,C1,E1} (MOV CL,1 004e08f8 / MOV CL,0x81 004e08fc /
    // OR CL,0x40 004e0907 / OR CL,0x20 004e0913) almost one-sided. Seed them AFTER
    // the fill, each an exact 0-or-non-0 coin flip -> all 8 combinations run.
    fk_FlagA     = (uint8_t)(st.range(0, 1) ? 0 : st.range(1, 255));
    fk_FlagRight = (uint8_t)(st.range(0, 1) ? 0 : st.range(1, 255));
    fk_FlagMid   = (uint8_t)(st.range(0, 1) ? 0 : st.range(1, 255));
    fk_QWrite = (uint8_t)st.rand();
    // M145-41: the ring-overflow skip 004e093a CMP BL,byte ptr [0x005ee090] /
    // 004e0940 JZ 0x004e096f needed (uint8)(w+2) == r, only ~1/256 of random index
    // draws; 1/3 of the cases force it exactly, the rest stay random.
    fk_QRead = (st.range(0, 2) == 0) ? (uint8_t)(fk_QWrite + 2) : (uint8_t)st.rand();
    st.call<KeyDown_t>(st.rand());
}

// 0x004e0980 __fastcall(uint32_t *counter): if *counter == g_KeyFrame, rotate the
// tables (prev=cur, accPrev=acc, cur=live, acc=0) and ++frame; *counter = frame
// always. Seed the frame counter and make the caller counter equal 2/3 of the time.
typedef void (__attribute__((fastcall)) *FrameStep_t)(uint32_t *);
RE_SELFTEST(0x004e0980, "FK_FrameStep", 300)
{
    st.fill(&fk_KeyLive, 256);
    st.fill(&fk_KeyCur, 256);
    st.fill(&fk_KeyPrev, 256);
    st.fill(&fk_KeyAcc, 256);
    st.fill(&fk_KeyAccPrev, 256);
    uint32_t f = st.rand();
    fk_Frame = f;
    uint32_t *ctr = (uint32_t *)st.buf(0, 4);
    *ctr = st.range(0, 2) ? f : f + st.range(1, 3); // equal -> rotate, else no-op
    st.call<FrameStep_t>(ctr);
    st.ret(*ctr); // also written through the pointer; compared via buf
}

// 0x004e09e0 __stdcall(key, uint8 *prev, uint8 *held, uint8 *pressed), RET 0x10.
// Any out pointer may be NULL; fill all four source tables randomly so the
// asymmetric prev/accPrev/cur/acc lookups are exercised. Out bytes compared via buf.
typedef void (__attribute__((stdcall)) *GetKey_t)(uint32_t, uint8_t *, uint8_t *, uint8_t *);
RE_SELFTEST(0x004e09e0, "FK_GetKey", 400)
{
    st.fill(&fk_KeyPrev, 256);
    st.fill(&fk_KeyCur, 256);
    st.fill(&fk_KeyAcc, 256);
    st.fill(&fk_KeyAccPrev, 256);
    uint8_t *out = (uint8_t *)st.buf(0, 3);
    uint8_t *pPrev = st.range(0, 1) ? &out[0] : 0;
    uint8_t *pHeld = st.range(0, 1) ? &out[1] : 0;
    uint8_t *pPress = st.range(0, 1) ? &out[2] : 0;
    uint32_t key = st.rand();
    // M145-41 (row t3_s0908_fastkey): claim TRUE - every branch of this body is
    // zero-vs-nonzero on ONE byte per table at k = key & 0xff (held: Prev==0 ||
    // AccPrev!=0, then Cur!=0; pressed: (Prev==0 || Cur!=0) && Acc==0). Random
    // 256-byte fills give P(entry == 0) = 1/256, so ~98.8% of non-null calls saw
    // the single all-nonzero combination (held = 1, pressed = 1 fixed). Overwrite
    // the k-th byte of each table with an exact 0/non-0 coin flip -> all 16
    // combinations run, the rest of each table stays random fill (compared via
    // .data reset/compare either way).
    uint8_t k = (uint8_t)(key & 0xffu);
    fk_KeyPrev[k]    = (uint8_t)(st.range(0, 1) ? 0 : st.range(1, 255));
    fk_KeyCur[k]     = (uint8_t)(st.range(0, 1) ? 0 : st.range(1, 255));
    fk_KeyAcc[k]     = (uint8_t)(st.range(0, 1) ? 0 : st.range(1, 255));
    fk_KeyAccPrev[k] = (uint8_t)(st.range(0, 1) ? 0 : st.range(1, 255));
    st.call<GetKey_t>(key, pPrev, pHeld, pPress);
}

// 0x004e0a80 __stdcall(uint8 *key, uint8 *flags), RET 8: zeroes both, then pops
// two queue bytes while write != read (8-bit wrap; the past-write quirk included
// by seeding read/write independently). Queue contents and both indices seeded.
typedef void (__attribute__((stdcall)) *PopKey_t)(uint8_t *, uint8_t *);
RE_SELFTEST(0x004e0a80, "FK_PopKey", 400)
{
    st.fill(&fk_KeyQueue, 256);
    fk_QRead = (uint8_t)st.rand();
    fk_QWrite = (uint8_t)st.rand();
    uint8_t *o = (uint8_t *)st.buf(0, 2);
    st.call<PopKey_t>(&o[0], &o[1]);
}
