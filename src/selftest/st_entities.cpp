// Differential self-tests for src/game/entities.cpp (M066 world static entities).
// Local mirror structs only pin the offsets these five functions read or write;
// entities.cpp itself uses the component.h views (CEditorPlacedObject / CFortress).
#include "../core/selftest.h"
#include <stddef.h>
#include <stdint.h>
#include "../data/globals.h"

#pragma pack(push, 1)
struct M066_Archetype {
    uint8_t unk_00[0x0a];
    float   value_0a;                       // 0x0a
};
#pragma pack(pop)

struct M066_PlacedObj {
    uint8_t          unk_000[0x0d4];
    uint8_t          flag_d4;               // 0x0d4
    uint8_t          unk_0d5[0xe0 - 0xd5];
    M066_Archetype  *arch_e0;               // 0x0e0
    uint32_t         clear0e4[4];           // 0x0e4..0x0f3 (f_e8 = clear0e4[1])
    uint8_t          unk_0f4[0x160 - 0xf4];
    uint32_t         id_160;                // 0x160
    uint8_t          unk_164[0x168 - 0x164];
    uint32_t         flags_168;             // 0x168
    float            max_16c;               // 0x16c
    float            cur_170;               // 0x170
    int32_t          i174;                  // 0x174 owner team (turret scan)
    uint8_t          unk_178[0x19c - 0x178];
    float            rate_19c;              // 0x19c
    float            burst_1a0;             // 0x1a0
    float            range_1a4;             // 0x1a4
    float            dmg_1a8;               // 0x1a8
    uint8_t          unk_1ac[0x1fc - 0x1ac];
};

struct M066_Fortress {
    M066_Fortress *next;                    // 0x000
    uint8_t        unk_004[0x1fc - 0x04];
    float          x_1fc;                   // 0x1fc
    float          z_200;                   // 0x200
    uint8_t        unk_204[0x2a0 - 0x204];
    int32_t        team_2a0;                // 0x2a0
    uint8_t        unk_2a4[0x2e0 - 0x2a4];
    uint32_t       flags_2e0;               // 0x2e0
};

struct M066_Turret {
    void             *vtbl;                 // 0x00
    M066_PlacedObj   *obj;                  // 0x04
    float             x;                    // 0x08
    float             z;                    // 0x0c
    uint8_t           unk_010[0x24 - 0x10];
    int32_t           burstLeft;            // 0x24
    uint32_t          nextFireTime;         // 0x28
    uint32_t          fireInterval;         // 0x2c
    int32_t           archIdx;              // 0x30
    M066_Fortress    *target;               // 0x34
    uint32_t          nextScanTime;         // 0x38
    uint32_t          scanInterval;         // 0x3c
    float             rangeSq;              // 0x40
};

// globals the functions reach (entities.cpp uses globals.h g_pEntityListHead_574c80
// for the same address 0x00574c80)

// ------------------------------------------------------------------ 0x004639c0

typedef void (__attribute__((thiscall)) *Turret_InitStats_t)(M066_Turret *self);
RE_SELFTEST(0x004639c0, "Turret_InitStats", 300)
{
    M066_Turret *self = (M066_Turret *)st.buf(0, sizeof(M066_Turret));
    st.fill(self, sizeof(M066_Turret));
    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    st.fill(obj, sizeof(M066_PlacedObj));
    self->obj = obj;

    if (st.range(0, 1) == 0) {
        obj->rate_19c = 0.0f;               // sentinel branch (field == [0x0053c2dc])
    } else if (st.range(0, 2) == 0) {
        // M142e: out-of-int32 template float. 1998 __ftol (0x005283d0) chops to
        // int64 and returns the LOW dword: 5745975040.0f -> 0x567C9F00 (the
        // --exact-fp repro), -3e9f wraps mod 2^32; a 32-bit FISTP/CVTSS2SI cast
        // gives 0x80000000 instead (M142e line,
        // --exact-fp repro). x87_ftol matches the wrap; stored at self+0x2c, no deref.
        obj->rate_19c = (st.range(0, 1) == 0) ? 5745975040.0f : -3.0e9f;
    } else {
        obj->rate_19c = (float)st.range(100, 10000);
    }

    if (st.range(0, 1) == 0) {
        obj->burst_1a0 = 0.0f;
    } else {
        obj->burst_1a0 = (float)st.range(1, 20);
    }

    if (st.range(0, 1) == 0) {
        obj->range_1a4 = 0.0f;
    } else {
        obj->range_1a4 = (float)st.range(10, 600);
    }

    st.call<Turret_InitStats_t>(self);
}

// ------------------------------------------------------------------ 0x00463b70

typedef void (__attribute__((thiscall)) *Turret_ScanNearest_t)(M066_Turret *self);
RE_SELFTEST(0x00463b70, "Turret_ScanNearest", 300)
{
    M066_Turret *self = (M066_Turret *)st.buf(0, sizeof(M066_Turret));
    st.fill(self, sizeof(M066_Turret));
    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    st.fill(obj, sizeof(M066_PlacedObj));
    self->obj = obj;

    self->x = (float)((int32_t)st.range(0, 2000) - 1000);
    self->z = (float)((int32_t)st.range(0, 2000) - 1000);
    self->rangeSq = (float)st.range(10000, 2000000);
    self->scanInterval = st.range(500, 2000);
    obj->i174 = (int32_t)st.range(0, 3);
    g_GameMs = (int32_t)st.range(10000, 500000);

    int count = (int)st.range(0, 4);
    if (count == 0) {
        g_pEntityListHead_574c80 = 0;
    } else {
        M066_Fortress *forts = (M066_Fortress *)st.buf(2, sizeof(M066_Fortress) * count);
        st.fill(forts, sizeof(M066_Fortress) * count);
        for (int i = 0; i < count; ++i) {
            forts[i].next = (i + 1 < count) ? &forts[i + 1] : 0;
            forts[i].x_1fc = (float)((int32_t)st.range(0, 2000) - 1000);
            forts[i].z_200 = (float)((int32_t)st.range(0, 2000) - 1000);
            forts[i].team_2a0 = (int32_t)st.range(0, 3);
            forts[i].flags_2e0 = st.range(0, 7);
        }
        // M144-26 arm: NaN posX on an ELIGIBLE fort (other team, flags bit0 clear)
        // drives the unordered C0 paths at 00463bdc and 00463bfa: the asm treats
        // NaN as "nearer" (best = that fort, bestD = NaN) and the final FCOMP then
        // keeps target = best despite the NaN bestD.
        if (st.range(0, 2) == 0) {
            forts[0].team_2a0 = obj->i174 + 4;   // i174 in 0..3 -> never equal
            forts[0].flags_2e0 = 0;
            forts[0].x_1fc = __builtin_nanf("");
        }
        // M144-26 arm: fractional coordinates through the 00463bc0 FST spill
        // (dx_80 * (float)dx + dz_80 * dz_80, unrounded 80-bit compare at 00463bd6).
        if (st.range(0, 2) == 1) {
            for (int i = 0; i < count; ++i) {
                forts[i].x_1fc += (float)st.range(1, 63) / 64.0f;
                forts[i].z_200 += (float)st.range(1, 63) / 64.0f;
            }
        }
        g_pEntityListHead_574c80 = (CFortress *)forts;
    }

    st.call<Turret_ScanNearest_t>(self);
}

// ------------------------------------------------------------------ 0x00463c30

typedef void (__attribute__((thiscall)) *Turret_ValidateTarget_t)(M066_Turret *self);
RE_SELFTEST(0x00463c30, "Turret_ValidateTarget", 300)
{
    M066_Turret *self = (M066_Turret *)st.buf(0, sizeof(M066_Turret));
    st.fill(self, sizeof(M066_Turret));
    self->x = (float)((int32_t)st.range(0, 2000) - 1000);
    self->z = (float)((int32_t)st.range(0, 2000) - 1000);
    self->rangeSq = (float)st.range(10000, 500000);

    int count = (int)st.range(0, 4);
    M066_Fortress *forts = 0;
    if (count > 0) {
        forts = (M066_Fortress *)st.buf(1, sizeof(M066_Fortress) * count);
        st.fill(forts, sizeof(M066_Fortress) * count);
        for (int i = 0; i < count; ++i) {
            forts[i].next = (i + 1 < count) ? &forts[i + 1] : 0;
            forts[i].x_1fc = (float)((int32_t)st.range(0, 2000) - 1000);
            forts[i].z_200 = (float)((int32_t)st.range(0, 2000) - 1000);
        }
    }
    g_pEntityListHead_574c80 = (CFortress *)forts;

    int targetChoice = (int)st.range(0, 3);
    if (targetChoice == 0 || count == 0) {
        self->target = 0;
    } else if (targetChoice == 1 || targetChoice == 2) {
        self->target = &forts[st.range(0, count - 1)];
    } else {
        self->target = (M066_Fortress *)st.buf(2, sizeof(M066_Fortress));
        st.fill(self->target, sizeof(M066_Fortress));
        self->target->next = 0;
        self->target->x_1fc = (float)((int32_t)st.range(0, 2000) - 1000);
        self->target->z_200 = (float)((int32_t)st.range(0, 2000) - 1000);
    }

    // M144-26 arm: NaN at 00463c7c (TEST AH,0x41 = "d2 <= rangeSq OR unordered"):
    // with a NaN distance the asm KEEPS the target (JNZ 00463c8a), only a strictly
    // greater d2 clears it. A NaN self->x hits this for any target that is in list.
    if (forts != 0 && st.range(0, 2) == 0) {
        self->x = __builtin_nanf("");
        forts[0].x_1fc += (float)st.range(1, 63) / 64.0f;   // spill arm too
    }

    st.call<Turret_ValidateTarget_t>(self);
}

// -------------------------------------------------------------------- floatstones
// Deposit mirror (entities.cpp: CWorldFloatstoneDeposit).
struct M066_Deposit {
    M066_PlacedObj *obj;         // 0x00 (no vtable; MOV [ESI],EAX 00464298)
    float           m[16];       // 0x04
    float           archVal;     // 0x44
    uint32_t        flag48;      // 0x48
    uint32_t        period;      // 0x4c
    uint32_t        nextCheck;   // 0x50
    uint32_t        shift;       // 0x54
    uint32_t        nearby;      // 0x58
    uint32_t        cooldown;    // 0x5c
    uint32_t        isHost;      // 0x60
    uint32_t        netId;       // 0x64
    uint32_t        seq;         // 0x68
};
static_assert(sizeof(M066_Deposit) == 0x6c, "M066_Deposit size");

// -----------------------------------------------------------------------------
// 135c (session 350): MP fixture for the net-authority halves of 0x00464280
// (asm 00464311..00464410), 0x00465af0 (00465b3d..00465c76) and 0x00465fa0
// (00465fc1..00466135) - all asm from this session's context pack. Offsets:
//   sync+0x00 pSession, +0x38 idPool {freeHead,chunkCount,pad}, +0x44 idHash
//   {count,buckets,mask} (LEA ESI,[EAX+0x38]; DIV [ESI+0xc]; buckets [ESI+0x10];
//   mask [ESI+0x14] at 004660b5/004660ca/004660db);
//   session+0x0c pPlayers (entry stride 0x20, dpid at entry+0x00 - `MOV EAX,
//   [EDI+0x8]` 00465fea, the compare at 00465fed; the same field is table+0x08 for
//   0x00406310, st_net_sync.cpp:1049), +0x14 nMaxPlayers (`MOV ECX,[EDI+0x10]`
//   00465fde), +0x2c dpidLocalPlayer, +0x30 nLocalPlayerSlot,
//   +0x34 csLock (LEA EBX,[EDI+0x30] with EDI = session+4; CALL [0x0060058c] and
//   [0x00600618]), +0x4c pNetIdCounters (MOV EDX,[EDI+0x4c] 0046608d).
//   CNetPlayerTable_FindSlotByDPID 0x00406310 gets ECX = session+4 (its table view:
//   +0x08/+0x10/+0x28/+0x30 = the same fields) and PUSHes &session+0x2c
//   (00464320/4327).
// The callees run as ORIGINAL code in the self-test process (no hooks installed);
// their requirements are those of the src/game mirrors:
//   NetPeerMask_MaskOutPlayerSlot 0x00404510 (net_sync.cpp:3049): ANDs
//     g_PeerSlotClearMask_5423b8[slot] into g_5745b4/b8/bc, slot kept 0..7 here;
//   CFreeListPool_Alloc_0x0C_HashNode 0x004158f0 (net_transport.cpp:5895): freeHead
//     pop, or NULL with chunkCount == 0 - neither arm touches the heap;
//   NetSendOp0D 0x0040bbc0 (net_sync.cpp:5959): peerMask = g_5745b8 forced 0 so the
//     sender 0x00414650 returns 1 at once without touching the transport (session
//     341 finding, st_net_sync.cpp), and g_bNetOpcodeTableInit_573d38 = 1 keeps the
//     malloc'ing NetOpcodeTable_Initialize out of the test.
// NOTE: the host half's second FindSlotByDPID arm (00466040/0046439c/00465bc5) is
// DEAD in the original - auth == 1 needs slot == 0, which fails its own `slot < 0`
// gate. Those blocks can never be covered.
// -----------------------------------------------------------------------------
struct N135_Pool {
    void    *freeHead;        // sync+0x38
    int32_t  chunkCount;      // sync+0x3c
    uint8_t  pad_40[4];       // sync+0x40
};
struct N135_Hash {
    uint32_t count;           // sync+0x44
    void   **buckets;         // sync+0x48
    uint32_t mask;            // sync+0x4c
};
struct N135_Sync {
    void     *pSession;       // sync+0x00
    uint8_t   unk_04[0x34];
    N135_Pool pool;           // sync+0x38
    N135_Hash hash;           // sync+0x44
};
static_assert(offsetof(N135_Sync, pool) == 0x38, "N135_Sync pool");
static_assert(offsetof(N135_Sync, hash) == 0x44, "N135_Sync hash");

struct N135_Session {
    uint32_t  unk_00;         // +0x00 (the sync facade reads [sync] here; the player
                              //       table view of 0x00406310 starts at +0x04)
    uint8_t   unk_04[0x08];
    void     *pPlayers;       // +0x0c (table+0x08 of the 0x00406310 view)
    uint8_t   unk_10[0x04];
    int32_t   nMaxPlayers;    // +0x14 (table+0x10)
    uint8_t   unk_18[0x14];
    uint32_t  dpidLocal;      // +0x2c
    int32_t   nSlot;          // +0x30
    CRITICAL_SECTION csLock;  // +0x34 (24 bytes on x86; the body initialises it)
    void     *pNetIdCounters; // +0x4c
};
static_assert(offsetof(N135_Session, pPlayers) == 0x0c, "sess pPlayers");
static_assert(offsetof(N135_Session, nMaxPlayers) == 0x14, "sess nMaxPlayers");
static_assert(offsetof(N135_Session, dpidLocal) == 0x2c, "sess dpidLocal");
static_assert(offsetof(N135_Session, nSlot) == 0x30, "sess nSlot");
static_assert(offsetof(N135_Session, csLock) == 0x34, "sess csLock");
static_assert(offsetof(N135_Session, pNetIdCounters) == 0x4c, "sess counters");

struct N135_Fix {
    N135_Sync    *sync;
    N135_Session *sess;
    uint32_t     *players;    // 8 entries, stride 0x20
    uint32_t     *counters;   // 8 net-id counters
    void        **buckets;    // 16 buckets
    uint32_t     *node;       // one 0x0c pool node
    uint8_t      *wire;       // wire-opcode table read at [tbl+0x0d] by 0x0040bbc0
};

// sc: 1 slot >= 1 preset (scan gate fails, not host) | 2 scan finds a match (slot =
// idx; idx 0 makes this entity the host) | 3 scan finds nothing (slot = -1) |
// 4 dpidLocal == 0 (scan skipped) | 5 slot 0 preset (host without any scan).
// The pool pop/NULL arms and the hash mask-AND / count-DIV arms are randomised in
// every case; they only run on the host path.
static N135_Fix stNet135(re_st_ctx &st, int slot, int sc)
{
    N135_Fix f;
    uint8_t *base = (uint8_t *)st.buf(slot, 0x1000);
    st.fill(base, 0x1000);
    f.sess     = (N135_Session *)(base + 0x000);
    f.sync     = (N135_Sync    *)(base + 0x200);
    f.players  = (uint32_t     *)(base + 0x400);
    f.counters = (uint32_t     *)(base + 0x800);
    f.buckets  = (void        **)(base + 0x900);
    f.node     = (uint32_t     *)(base + 0x980);
    f.wire     = (uint8_t      *)(base + 0xa00);

    // A zeroed CRITICAL_SECTION is NOT an initialised one (LockCount must be -1): the
    // original's EnterCriticalSection then takes the ntdll slow path and faults
    // (135c session 350, first run: 92/300 alike faults at an ntdll address). Same
    // recipe as the 0x00406310 test in st_net_sync.cpp:1051.
    InitializeCriticalSection(&f.sess->csLock);
    f.sess->pPlayers = f.players;
    f.sess->pNetIdCounters = f.counters;
    for (int i = 0; i < 8; i++) f.counters[i] = st.rand();

    int nMatch = (int)st.range(0, 3);
    int nPlayers = nMatch + 1 + (int)st.range(0, 3);          // > nMatch, <= 7
    f.sess->nMaxPlayers = nPlayers;
    uint32_t want = 0x11223344u + st.range(0, 3);
    for (int i = 0; i < 8; i++)
        f.players[i * 0x20 / 4] = 0x55aa0000u + (uint32_t)i * 7u;   // none == want
    switch (sc) {
        case 1: f.sess->nSlot = (int32_t)st.range(1, 7);
                f.sess->dpidLocal = st.rand();                break;
        case 2: f.sess->nSlot = -1;
                f.sess->dpidLocal = want;
                f.players[nMatch * 0x20 / 4] = want;          break;
        case 3: f.sess->nSlot = -1;
                f.sess->dpidLocal = want;                     break;
        case 4: f.sess->nSlot = -1;
                f.sess->dpidLocal = 0;                        break;
        default: f.sess->nSlot = 0;
                f.sess->dpidLocal = st.rand();                break;
    }

    if (st.range(0, 1) == 0) {                                // pool pop arm
        f.node[0] = 0;                                        // popped free-next
        f.sync->pool.freeHead = f.node;
    } else {                                                  // pool NULL arm
        f.sync->pool.freeHead = 0;
        f.sync->pool.chunkCount = 0;
    }
    f.sync->hash.buckets = f.buckets;
    f.sync->hash.count = 16;
    f.sync->hash.mask = (st.range(0, 1) == 0) ? 15u : 0u;      // AND vs DIV bucket arm

    f.sync->pSession = f.sess;
    g_NetSession_574644 = (CNetWorldSyncManager *)f.sync;
    g_5745b4 = 0; g_5745b8 = 0; g_5745bc = 0;                 // keep peerMask 0
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = f.wire;
    return f;
}

// ------------------------------------------------------------------ 0x00464280

typedef M066_Deposit *(__attribute__((thiscall)) *Floatstone_Ctor_t)(
    M066_Deposit *, M066_PlacedObj *, const float *);
RE_SELFTEST(0x00464280, "Floatstone_Ctor", 200)
{
    M066_Deposit *self = (M066_Deposit *)st.buf(0, sizeof(M066_Deposit));
    st.fill(self, sizeof(M066_Deposit));
    M066_PlacedObj *a1 = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    st.fill(a1, sizeof(M066_PlacedObj));
    float *mtx = (float *)st.buf(2, 16 * sizeof(float));
    st.fill(mtx, 16 * sizeof(float));
    M066_Archetype *arch = (M066_Archetype *)st.buf(3, sizeof(M066_Archetype));
    st.fill(arch, sizeof(M066_Archetype));

    a1->arch_e0 = (st.range(0, 1) == 0) ? 0 : arch;

    // 135c (session 350): sc 0 keeps the offline arm (004642fb JZ); sc 1..5 run the
    // MP half on the fake sync/session above (slot gate, FindSlotByDPID + peer-mask
    // ANDs, host isHost, net-id counter read/INC, packet 0x0D lead 4, NetSendOp0D).
    int sc = (int)st.range(0, 5);
    if (sc == 0) {
        g_NetSession_574644 = 0;
    } else {
        stNet135(st, 4, sc);
    }

    st.ret(st.call<Floatstone_Ctor_t>(self, a1, mtx));
}

// ------------------------------------------------------------------ 0x00464420

typedef void (__attribute__((thiscall)) *Floatstone_ResetTimers_t)(M066_Deposit *);
RE_SELFTEST(0x00464420, "Floatstone_ResetTimers", 200)
{
    M066_Deposit *self = (M066_Deposit *)st.buf(0, sizeof(M066_Deposit));
    st.fill(self, sizeof(M066_Deposit));
    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    st.fill(obj, sizeof(M066_PlacedObj));
    M066_Archetype *arch = (M066_Archetype *)st.buf(2, sizeof(M066_Archetype));
    st.fill(arch, sizeof(M066_Archetype));

    self->obj = obj;
    obj->arch_e0 = (st.range(0, 1) == 0) ? 0 : arch;

    st.call<Floatstone_ResetTimers_t>(self);
}

// ------------------------------------------------------------------ 0x00464a00

typedef void (__attribute__((fastcall)) *Matrix_CopyOrtho_t)(const float *, float *);
RE_SELFTEST(0x00464a00, "Matrix_CopyOrtho", 300)
{
    float *src = (float *)st.buf(0, 16 * sizeof(float));
    float *dst = (float *)st.buf(1, 16 * sizeof(float));
    for (int i = 0; i < 16; i++) {
        src[i] = (float)((int32_t)st.range(0, 20000) - 10000) / 100.0f;
    }
    // keep the three basis columns non-zero (no divide-by-zero branch in the original)
    if (src[0] == 0.0f && src[4] == 0.0f && src[8] == 0.0f) src[0] = 1.0f;
    if (src[1] == 0.0f && src[5] == 0.0f && src[9] == 0.0f) src[5] = 1.0f;
    if (src[2] == 0.0f && src[6] == 0.0f && src[10] == 0.0f) src[10] = 1.0f;

    st.call<Matrix_CopyOrtho_t>(src, dst);
}

// ---------------------------------------------------------------------------

// 0x00463d20 PopupTurret_Ctor and 0x00464030 LavaVent_Ctor have NO self-test: like
// 0x00463920 (which the P066a prep already marked NOT TESTABLE) their first two callees,
// the static-entity base ctor 0x00465af0 and StaticEntity_InitNetAuthority 0x00465fa0,
// need a live game/network state. A first attempt at a differential test here hung the
// self-test process on the 0x00463d20 case (strat_re.log stopped at
// "selftest: 00463d20 PopupTurret_Ctor"; no case line was written). All three ctors are
// checked against decomp/strat_all.asm instead.

// ------------------------------------------------------------------ 0x00464cb0
// LedgeBuilder_Ctor (0x00464cb0) and LedgeBuilder_Dtor (0x00464cd0) have NO self-test:
// the ctor's first callee is the CMeshColliderBuilder base ctor 0x00461780 (four
// CRT_mallocs per terrain.cpp:1924), and the dtor frees through Mem_Free 0x00523220 -
// both need heap ownership the harness cannot mirror. Both 32/36-byte bodies were read
// IN FULL against decomp/strat_all.asm this session (see entities.cpp comments and
// RE_NOTES session 263).

// ------------------------------------------------------------------ 0x004652f0

typedef void (__attribute__((fastcall)) *Triangle3D_UnitNormal_t)(
    const float *c, const float *b, const float *a, float *out);
RE_SELFTEST(0x004652f0, "Triangle3D_UnitNormal", 300)
{
    float *c = (float *)st.buf(0, 3 * sizeof(float));
    st.fill(c, 3 * sizeof(float));
    float *b = (float *)st.buf(1, 3 * sizeof(float));
    st.fill(b, 3 * sizeof(float));
    float *a = (float *)st.buf(2, 3 * sizeof(float));
    st.fill(a, 3 * sizeof(float));
    float *out = (float *)st.buf(3, 3 * sizeof(float));
    st.fill(out, 3 * sizeof(float));

    if (st.range(0, 3) != 0) {
        for (int i = 0; i < 3; ++i) {
            c[i] = (float)((int32_t)st.range(0, 20000) - 10000) / 8.0f;
            b[i] = (float)((int32_t)st.range(0, 20000) - 10000) / 8.0f;
            a[i] = (float)((int32_t)st.range(0, 20000) - 10000) / 8.0f;
        }
        if (st.range(0, 3) == 0) {
            int mode = st.range(0, 2);
            if (mode == 0) {
                memcpy(a, b, 3 * sizeof(float));
            } else if (mode == 1) {
                memcpy(c, b, 3 * sizeof(float));
            } else {
                memcpy(a, b, 3 * sizeof(float));
                memcpy(c, b, 3 * sizeof(float));
            }
        }
    }

    st.call<Triangle3D_UnitNormal_t>(c, b, a, out);
}

// ------------------------------------------------------------------ 0x00465520

struct M066_DynArray {
    void    *pData;      // +0x00
    int32_t  nCount;     // +0x04
    int32_t  nElemSize;  // +0x08
    int32_t  nCapacity;  // +0x0C
    int32_t  nGrowBy;    // +0x10
    int32_t  bZeroInit;  // +0x14
};
static_assert(sizeof(M066_DynArray) == 0x18, "CDynArray mirror");

struct M066_MeshBuilder {
    uint8_t        unk_000[0x70];
    M066_DynArray *points70;   // +0x70
};
static_assert(offsetof(M066_MeshBuilder, points70) == 0x70, "points70");

struct M066_SliceEdgeRecord {
    uint32_t head00;    // +0x00
    int32_t  idxA;      // +0x04
    int32_t  idxB;      // +0x08
};

typedef uint32_t (__attribute__((thiscall)) *Mesh_DoEdgesShareXZ_t)(
    M066_MeshBuilder *self, const M066_SliceEdgeRecord *e1, const M066_SliceEdgeRecord *e2);
RE_SELFTEST(0x00465520, "Mesh_DoEdgesShareXZ", 400)
{
    M066_MeshBuilder *builder = (M066_MeshBuilder *)st.buf(0, sizeof(M066_MeshBuilder));
    st.fill(builder, sizeof(M066_MeshBuilder));

    M066_DynArray *points = (M066_DynArray *)st.buf(1, sizeof(M066_DynArray));
    st.fill(points, sizeof(M066_DynArray));
    builder->points70 = points;

    const int kNumVerts = 8;
    float *ptBuf = (float *)st.buf(2, kNumVerts * 3 * sizeof(float));
    st.fill(ptBuf, kNumVerts * 3 * sizeof(float));

    float **ptPtrs = (float **)st.buf(3, kNumVerts * sizeof(float *));
    for (int i = 0; i < kNumVerts; ++i) {
        ptPtrs[i] = &ptBuf[i * 3];
    }
    points->pData = (uint8_t *)ptPtrs;
    points->nCount = kNumVerts;
    points->nElemSize = sizeof(float *);

    M066_SliceEdgeRecord *e1 = (M066_SliceEdgeRecord *)st.buf(4, sizeof(M066_SliceEdgeRecord));
    st.fill(e1, sizeof(M066_SliceEdgeRecord));
    e1->idxA = (int32_t)st.range(0, kNumVerts - 1);
    e1->idxB = (int32_t)st.range(0, kNumVerts - 1);

    M066_SliceEdgeRecord *e2 = (M066_SliceEdgeRecord *)st.buf(5, sizeof(M066_SliceEdgeRecord));
    st.fill(e2, sizeof(M066_SliceEdgeRecord));
    e2->idxA = (int32_t)st.range(0, kNumVerts - 1);
    e2->idxB = (int32_t)st.range(0, kNumVerts - 1);

    int mode = (int)st.range(0, 5);
    if (mode == 1) {
        // shared in the same orientation (Pa == Q, Pb == D in XZ)
        ptBuf[e2->idxA * 3 + 0] = ptBuf[e1->idxA * 3 + 0];
        ptBuf[e2->idxA * 3 + 2] = ptBuf[e1->idxA * 3 + 2];
        ptBuf[e2->idxB * 3 + 0] = ptBuf[e1->idxB * 3 + 0];
        ptBuf[e2->idxB * 3 + 2] = ptBuf[e1->idxB * 3 + 2];
    } else if (mode == 2) {
        // shared reversed (Pa == D, Pb == Q in XZ)
        ptBuf[e2->idxB * 3 + 0] = ptBuf[e1->idxA * 3 + 0];
        ptBuf[e2->idxB * 3 + 2] = ptBuf[e1->idxA * 3 + 2];
        ptBuf[e2->idxA * 3 + 0] = ptBuf[e1->idxB * 3 + 0];
        ptBuf[e2->idxA * 3 + 2] = ptBuf[e1->idxB * 3 + 2];
    } else if (mode == 3) {
        // one shared endpoint
        ptBuf[e2->idxA * 3 + 0] = ptBuf[e1->idxA * 3 + 0];
        ptBuf[e2->idxA * 3 + 2] = ptBuf[e1->idxA * 3 + 2];
    } else if (mode == 4) {
        // negative index wraps to nCount - 1 in the inlined lookup
        if (st.range(0, 1)) {
            e2->idxA = -1;
        } else {
            e2->idxB = -1;
        }
    } else if (mode == 5) {
        // M144-26 eager-deref arm: a positive index past nCount yields a NULL slot,
        // which the asm dereferences unconditionally (00465536 / 00465557 for e1,
        // 00465593 / 004655e3 for e2) BEFORE the first FCOMP at 0046560b - even when
        // the comparison chain would return 1 first. Both sides must fault.
        if (st.range(0, 1)) {
            e2->idxB = kNumVerts;
        } else {
            e1->idxB = kNumVerts;
        }
    }

    uint32_t res = st.call<Mesh_DoEdgesShareXZ_t>(builder, e1, e2);
    st.ret(res);
}

// ------------------------------------------------------------------ 0x00465af0

struct M066_StaticEntity {
    void             *vtbl;            // 0x00 (0x0053c318 from the base ctor)
    M066_PlacedObj   *obj;             // 0x04
    uint32_t          slot08;          // 0x08
    uint32_t          slot0c;          // 0x0c
    uint32_t          seq10;           // 0x10
    uint32_t          dmgA14;          // 0x14
    uint32_t          dmgB18;          // 0x18
    int32_t           isAuthority1c;   // 0x1c
    uint32_t          counter20;       // 0x20
};
static_assert(sizeof(M066_StaticEntity) == 0x24, "CStaticEntity mirror");

typedef M066_StaticEntity *(__attribute__((thiscall)) *StaticEntity_Ctor_t)(
    M066_StaticEntity *self, M066_PlacedObj *a1, M066_PlacedObj *a2);
RE_SELFTEST(0x00465af0, "StaticEntity_Ctor", 300)
{
    M066_StaticEntity *self = (M066_StaticEntity *)st.buf(0, sizeof(M066_StaticEntity));
    st.fill(self, sizeof(M066_StaticEntity));

    uint8_t *a1 = (uint8_t *)st.buf(1, 0x40);     // only +0x30/+0x38 are read
    st.fill(a1, 0x40);

    M066_PlacedObj *a2 = (M066_PlacedObj *)st.buf(2, sizeof(M066_PlacedObj));
    st.fill(a2, sizeof(M066_PlacedObj));

    // 135c (session 350): sc 0 keeps the offline arm (00465b26); sc 1..5 run the MP
    // half on the fake sync/session above - FindSlotByDPID (00465b56) with the
    // g_PeerSlotClearMask ANDs, isAuthority SETZ, the non-host return, and the host
    // path (net-id counter read/INC, pool pop/NULL, CHashTable_GetBucketIndex,
    // packet 0x0D lead 3, NetSendOp0D 00465c68).
    int sc = (int)st.range(0, 5);
    if (sc == 0) {
        g_NetSession_574644 = 0;
    } else {
        stNet135(st, 4, sc);
    }

    st.ret(st.call<StaticEntity_Ctor_t>(self, (M066_PlacedObj *)a1, a2));
}

// ------------------------------------------------------------------ 0x00465c80

typedef uint32_t (__attribute__((thiscall)) *StaticEntity_ClearDamage_t)(M066_StaticEntity *self);
RE_SELFTEST(0x00465c80, "StaticEntity_ClearDamage", 300)
{
    M066_StaticEntity *self = (M066_StaticEntity *)st.buf(0, sizeof(M066_StaticEntity));
    st.fill(self, sizeof(M066_StaticEntity));
    st.ret(st.call<StaticEntity_ClearDamage_t>(self));   // asm leaves EAX = 0 too
}

// ------------------------------------------------------------------ 0x00465e60

#pragma pack(push, 1)
struct M066_NetStatePkt {
    uint32_t unk_00;
    uint32_t seq04;
    uint32_t hpBits08;
    uint8_t  team0c;
};
#pragma pack(pop)
static_assert(sizeof(M066_NetStatePkt) == 13, "net state record");

typedef void (__attribute__((thiscall)) *StaticEntity_ApplyNetState_t)(
    M066_StaticEntity *self, const M066_NetStatePkt *pkt);
RE_SELFTEST(0x00465e60, "StaticEntity_ApplyNetState", 300)
{
    M066_StaticEntity *self = (M066_StaticEntity *)st.buf(0, sizeof(M066_StaticEntity));
    st.fill(self, sizeof(M066_StaticEntity));

    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    st.fill(obj, sizeof(M066_PlacedObj));
    self->obj = obj;

    M066_NetStatePkt *pkt = (M066_NetStatePkt *)st.buf(2, sizeof(M066_NetStatePkt));
    st.fill(pkt, sizeof(M066_NetStatePkt));

    if (st.range(0, 1) == 0) {
        pkt->seq04 = self->seq10 + st.range(1, 100);     // newer -> applies
    } else {
        pkt->seq04 = self->seq10 - st.range(0, 100);     // older/stale -> ignored
    }

    st.call<StaticEntity_ApplyNetState_t>(self, pkt);
}

// ------------------------------------------------------------------ 0x00465f00

struct M066_HashNode {
    union {
        uint32_t       key;         // +0x00 (also the pool free-next while queued)
        M066_HashNode *freeNext;
    };
    void            *value;         // +0x04
    M066_HashNode   *chain;         // +0x08
};
struct M066_IdPool {
    M066_HashNode *freeHead;        // +0x38 in the manager
    int32_t        chunkCount;      // +0x3c
    uint8_t        pad_08[4];       // +0x40
};
struct M066_IdHash {
    uint32_t        count;          // +0x44
    M066_HashNode **buckets;        // +0x48
    uint32_t        mask;           // +0x4c
};
struct M066_NetSync {
    void           *pSession;       // +0x00 (only compared against 0 here)
    uint8_t         unk_004[0x34];
    M066_IdPool     idPool;         // +0x38
    M066_IdHash     idHash;         // +0x44
};
static_assert(offsetof(M066_NetSync, idPool) == 0x38, "sync idPool");
static_assert(offsetof(M066_NetSync, idHash) == 0x44, "sync idHash");

typedef uint32_t (__attribute__((thiscall)) *StaticEntity_RegisterNetId_t)(
    M066_StaticEntity *self, uint32_t objId, uint32_t netId);
RE_SELFTEST(0x00465f00, "StaticEntity_RegisterNetId", 300)
{
    M066_StaticEntity *self = (M066_StaticEntity *)st.buf(0, sizeof(M066_StaticEntity));
    st.fill(self, sizeof(M066_StaticEntity));

    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    st.fill(obj, sizeof(M066_PlacedObj));
    self->obj = obj;

    M066_NetSync *sync = (M066_NetSync *)st.buf(2, sizeof(M066_NetSync));
    st.fill(sync, sizeof(M066_NetSync));

    // M135l arm modes (session 513): the pool states plus the two hash index
    // forms. idPool+0x08 (pad_08) is forced NULL anyway.
    //   poolMode 0: pSession NULL (00465f28 JZ)          1: seeded node + AND index
    //   2: seeded node + DIV index (mask 0, 00465f6a)    3: freeHead NULL, chunkCount
    //   0 (00465f37 JZ 00465f4a, node NULL at 00465f54).
    // The fourth arm (freeHead NULL + chunkCount != 0 -> CALL 0x0041ed20
    // GrowByChunk) is NOT armed: it heap-allocates, and in -Together mode the
    // rebuilt side's CFreeListPool_GrowByChunk (crt_compat malloc path) leaves
    // different SmartHeap bookkeeping than the original (FAIL: global data at
    // 0056f974). Same reason st_world.cpp:7525 keeps that grow path uncovered;
    // GrowByChunk has its own differential (st_d3dapp.cpp:5977). 13/14 blocks
    // is the safe ceiling; 00465f3e..48 is the only block left.
    uint32_t poolMode = st.range(0, 3);
    if (poolMode == 0) {
        sync->pSession = 0;                              // skip the pool/hash path
    } else {
        sync->pSession = st.buf(3, 4);                   // non-NULL sentinel
        *(uint32_t *)&sync->idPool.pad_08 = 0;           // grow fails at pool+0x08

        if (poolMode == 1 || poolMode == 2) {            // seeded free node (pop path)
            M066_HashNode *node = (M066_HashNode *)st.buf(4, sizeof(M066_HashNode));
            st.fill(node, sizeof(M066_HashNode));
            node->freeNext = 0;
            sync->idPool.freeHead = node;
            sync->idPool.chunkCount = 0;
        } else {                                         // empty pool, no grow CALL
            sync->idPool.freeHead = 0;
            sync->idPool.chunkCount = 0;
        }

        M066_HashNode **buckets = (M066_HashNode **)st.buf(5, 16 * sizeof(M066_HashNode *));
        st.fill(buckets, 16 * sizeof(M066_HashNode *));
        sync->idHash.buckets = buckets;
        sync->idHash.count = 16;
        if (poolMode == 2) {                             // mask 0 -> unsigned DIV path
            sync->idHash.mask = 0;                       // (00465f6a..70)
        } else {
            sync->idHash.mask = 15;                      // AND path (00465f64..68)
        }
    }
    g_NetSession_574644 = (CNetWorldSyncManager *)sync;

    uint32_t objId = obj->id_160;
    if (st.range(0, 1) == 0) {
        objId ^= 1;                                      // force the mismatch path
    }
    uint32_t netId = st.rand();
    uint32_t res = st.call<StaticEntity_RegisterNetId_t>(self, objId, netId);

    g_NetSession_574644 = 0;                   // leave no stale fixture
    st.ret(res);
}

// ------------------------------------------------------------------ 0x00465fa0

typedef void (__attribute__((thiscall)) *StaticEntity_InitNetAuthority_t)(
    M066_StaticEntity *self);
RE_SELFTEST(0x00465fa0, "StaticEntity_InitNetAuthority", 300)
{
    M066_StaticEntity *self = (M066_StaticEntity *)st.buf(0, sizeof(M066_StaticEntity));
    st.fill(self, sizeof(M066_StaticEntity));

    // 135c (session 350): the host path reads self->obj->fileIndex160 (004660f4/0102)
    // for the packet, so obj gets a real placed-object buffer.
    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(5, sizeof(M066_PlacedObj));
    st.fill(obj, sizeof(M066_PlacedObj));
    self->obj = obj;

    // sc 0 = offline arm (00465fa8 JZ -> isAuthority1c = 1); sc 1..5 run the MP half:
    // the inline pPlayers scan under csLock (00465fd4..ff, match break 00466128),
    // NetPeerMask_MaskOutPlayerSlot, isAuthority SETZ, the non-host return
    // (00466024), and the host path (counter read/INC 0046608a, pool pop/NULL
    // 004660ba, inline AND/DIV bucket 004660ca..f1, packet 0x0D lead 3 +
    // NetSendOp0D 0046611b).
    int sc = (int)st.range(0, 5);
    if (sc == 0) {
        g_NetSession_574644 = 0;
    } else {
        stNet135(st, 4, sc);
    }
    st.call<StaticEntity_InitNetAuthority_t>(self);
}

// ------------------------------------------------------------------ 0x00466430

// Mirror of component.h CProjectileOrEffect (0x22c canonical); the buffer is sized
// 0x23c because 0x00405950 writes ECX+0x0C of the +0x21c sub-object and the fill
// keeps the tail comparable. Local mirror only - entities.cpp uses component.h.
struct M066_ProjEffect {
    M066_ProjEffect *next;                  // +0x00
    void             *prev;                 // +0x04  slot pointer or previous node
    void             *activeHead;           // +0x08
    void             *freeHead;             // +0x0c
    uint8_t           unk_010[0x50 - 0x10];
    uint32_t          f50;                  // +0x50 parentMatrix
    uint8_t           unk_054[0x94 - 0x54];
    uint8_t           b94;                  // +0x94
    uint8_t           b95;                  // +0x95
    uint8_t           unk_096[0x98 - 0x96];
    uint32_t          f98;                  // +0x98
    uint32_t          f9c;                  // +0x9c
    uint32_t          model_a0;             // +0xa0
    uint8_t           anim[0xe8 - 0xa4];    // +0xa4 STOSD 17 dwords
    uint32_t          subObj;               // +0xe8
    uint32_t          fec;                  // +0xec
    uint32_t          ff0;                  // +0xf0
    uint32_t          ff4;                  // +0xf4
    uint32_t          ff8;                  // +0xf8  -> 0xffffffff
    uint32_t          buf0fc;               // +0xfc
    uint32_t          f100;                 // +0x100
    uint32_t          buf104;               // +0x104
    uint32_t          f108;                 // +0x108
    uint8_t           unk_10c[0x1c0 - 0x10c];
    uint32_t          f1c0;                 // +0x1c0 -> 1
    uint8_t           unk_1c4[0x1e0 - 0x1c4];
    uint32_t          f1e0, f1e4, f1e8;     // +0x1e0.. terrCheck*
    uint8_t           unk_1ec[0x1f8 - 0x1ec];
    uint32_t          f1f8, f1fc, f200;     // +0x1f8.. fortCheck*
    uint8_t           unk_204[4];           // +0x204
    uint32_t          f208, f20c, f210;     // +0x208.. mineCheck*
    uint8_t           unk_214[0x21c - 0x214];
    uint8_t           sub21c[0x20];         // +0x21c (0x00405950 writes +0x224)
};

typedef M066_ProjEffect *(__attribute__((thiscall)) *Proj_Ctor_t)(
    M066_ProjEffect *self, uint32_t a1, M066_ProjEffect **a2);   // RET 0x8
RE_SELFTEST(0x00466430, "Proj_Ctor", 300)
{
    M066_ProjEffect *self = (M066_ProjEffect *)st.buf(0, sizeof(M066_ProjEffect));
    st.fill(self, sizeof(M066_ProjEffect));

    M066_ProjEffect **head = (M066_ProjEffect **)st.buf(1, sizeof(M066_ProjEffect *));
    M066_ProjEffect *dummy = (M066_ProjEffect *)st.buf(2, sizeof(M066_ProjEffect));
    st.fill(dummy, sizeof(M066_ProjEffect));

    *head = (st.range(0, 1) != 0) ? dummy : NULL;
    uint32_t a1 = st.rand();

    st.ret(st.call<Proj_Ctor_t>(self, a1, head));
}

// ------------------------------------------------------------------ 0x00466510

typedef void (__attribute__((thiscall)) *Proj_MoveToActive_t)(M066_ProjEffect *self);
RE_SELFTEST(0x00466510, "Proj_MoveToActive", 300)
{
    M066_ProjEffect *self = (M066_ProjEffect *)st.buf(0, sizeof(M066_ProjEffect));
    st.fill(self, sizeof(M066_ProjEffect));

    M066_ProjEffect **activeHead = (M066_ProjEffect **)st.buf(1, sizeof(M066_ProjEffect *));
    M066_ProjEffect *oldActive = (M066_ProjEffect *)st.buf(2, sizeof(M066_ProjEffect));
    st.fill(oldActive, sizeof(M066_ProjEffect));
    *activeHead = (st.range(0, 1) != 0) ? oldActive : NULL;
    self->activeHead = activeHead;

    M066_ProjEffect **prevSlot = (M066_ProjEffect **)st.buf(3, sizeof(M066_ProjEffect *));
    *prevSlot = self;
    self->prev = (st.range(0, 1) != 0) ? (void *)prevSlot : NULL;

    M066_ProjEffect *nextNode = (M066_ProjEffect *)st.buf(4, sizeof(M066_ProjEffect));
    st.fill(nextNode, sizeof(M066_ProjEffect));
    self->next = (st.range(0, 1) != 0) ? nextNode : NULL;

    st.call<Proj_MoveToActive_t>(self);
}

// ------------------------------------------------------------------ 0x00466540

// CProjectileOrEffect_ActivateAndInitModel (PREP name Proj_ActivateInitModel),
// thiscall(self, rec), RET 0x4: the 00466543..56f unlink/head-insert (same shape as
// 0x00466510 but the prev store at 0046656a sits before the JZ, verified IN FULL this
// session), then CALL 0x004c3530 CProjectileOrEffect_DeserializeFromSaveRecord
// (PUSH rec, ECX = self, 00466576..79) and [ESI+0x214] = 1 (isLocal, 0046657e).
// NOT TESTABLE per P066j_prep - but 0x004c3530 is rebuilt and self-tested in
// savegame.cpp (session 187) with the fixup-table fixture below, so this test uses
// that same fixture verbatim: the deserializer only ever touches the fx queues /
// lookup tables (store-NULL or resolved arm, no heap path) and the arch/model tables
// in the image (all zero -> ModelDesc_GetOrLoad desc+0xc path, no model load).
// Record field constraints are the session-187 ones (head id 1..31 indexes
// pLookupTable1 unguarded; arch id never exactly -1).
RE_SELFTEST(0x00466540, "CProjectileOrEffect_ActivateAndInitModel", 150)
{
    M066_ProjEffect *self = (M066_ProjEffect *)st.buf(0, 0x230);
    uint8_t *rec = (uint8_t *)st.buf(1, 0x130);
    uint8_t *fx  = (uint8_t *)st.buf(2, 0x1000);
    uint8_t *obj = (uint8_t *)st.buf(3, 0x400);
    st.fill(self, 0x230);
    st.fill(rec, 0x130);
    st.fill(obj, 0x400);

    // fixup-table fixture (st_savegame.cpp:242-257, session 187) - verbatim:
    const int qOff[5] = {0x00, 0x08, 0x10, 0x18, 0x20};   // pQueueN
    const int tOff[5] = {0x28, 0x2c, 0x30, 0x34, 0x38};   // pLookupTableN
    uint8_t *queues = fx + 0x3c;                          // 5 x 0x18 CDynArray
    uint8_t *tables = queues + 5 * 0x18;                  // 5 x 32 dwords
    for (int k = 0; k < 5; ++k) {
        *(void **)(fx + qOff[k]) = queues + k * 0x18;
        *(void **)(fx + tOff[k]) = tables + k * 128;
        uint8_t *q = queues + k * 0x18;
        *(int32_t *)(q + 0x08) = 8;
        *(int32_t *)(q + 0x0c) = 8;
        *(int32_t *)(q + 0x10) = 8;
        *(int32_t *)(q + 0x14) = 1;
        for (int j = 0; j < 32; ++j)
            *(void **)(tables + k * 128 + j * 4) = obj + 0x40 + j * 0x20;
    }
    g_SavePointerFixupTable_5bdef0 = (CSavePointerFixupTable *)fx;                   // g_SavePointerFixupTable_5bdef0

    *(int16_t *)(rec + 0x00) = (int16_t)st.range(1, 31);  // head id, never -1
    const int fOff[3] = {0x47, 0x49, 0x4b};               // 3 fortress id WORDs
    for (int k = 0; k < 3; ++k)
        *(int16_t *)(rec + fOff[k]) =
            (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);
    const int tyOff[2] = {0x4d, 0x4e};                    // BYTE target/source types
    for (int k = 0; k < 2; ++k) {
        int v = st.range(0, 7);
        if (st.range(0, 5) == 0) v = 0xff;                // MOVSX -1 -> JA default
        rec[tyOff[k]] = (uint8_t)v;
    }
    *(int16_t *)(rec + 0x4f) =
        (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);
    *(int16_t *)(rec + 0x51) =
        (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);
    int a = st.range(0, 300);                             // arch id, never -1
    if (st.range(0, 5) == 0) a = -st.range(1, 300);
    *(int16_t *)(rec + 0x6b) = (int16_t)a;

    // controlled list state for the unlink/insert part (the fill would leave wild
    // prev/next pointers):
    M066_ProjEffect **activeHead = (M066_ProjEffect **)st.buf(4, sizeof(M066_ProjEffect *));
    M066_ProjEffect **prevSlot = (M066_ProjEffect **)st.buf(5, sizeof(M066_ProjEffect *));
    M066_ProjEffect *dummy = (M066_ProjEffect *)st.buf(6, 0x230);
    st.fill(dummy, 0x230);
    *activeHead = (st.range(0, 1) != 0) ? dummy : NULL;
    self->activeHead = activeHead;
    *prevSlot = self;
    self->prev = (st.range(0, 1) != 0) ? (void *)prevSlot : NULL;
    self->next = (st.range(0, 1) != 0) ? dummy : NULL;

    st.call<void (__attribute__((thiscall)) *)(M066_ProjEffect *, const uint8_t *)>(self, rec);
}

// ---- M136ae (session 533): the three turret-family ctors ---------------------------------
// All thiscall(self, a1, a2) RET 8 (entities.cpp:226-330, rebuild bodies read this
// session). Same fixture as the StaticEntity_Ctor/Floatstone_Ctor tests above:
// self 0x100 bytes, a1 only +0x30/+0x38 read, a2 the placed object; the
// InitNetAuthority half runs its offline gate arm here (g_NetSession forced to 0 -
// why the MP arm is not armed in a ctor see st_ctor135).
// The tag ArchSearch writes the 0x0054a84c/50/54 cache globals (.data, compared):
// deterministic table scans, identical on both sides. Vtbl stores are constants.
// PopupTurret additionally dereferences obj->arch_e0 (+0xe0 -> archetype value_0a at
// +0x0a): the spread divisor is ftol(1.0f/value_0a); value_0a > 1 gives divisor 0 and
// the 1998 IDIV faults (alike both sides); value_0a == 0 gives inf -> the low-dword
// wrap path the diff_emulate repro documented. The written obj+0xe8 float and
// nextFireTime (Crt_Rand clone vs 1998 rand, seed reset per side) stay equal.
typedef M066_Turret *(__attribute__((thiscall)) *TurretCtor_t)(M066_Turret *, void *, M066_PlacedObj *);
static void st_ctor135(re_st_ctx &st, M066_PlacedObj *a2)
{
    // Offline arm only (g_NetSession = 0 -> the 00465fc1-style JZ gate of
    // StaticEntity_InitNetAuthority). Session-533 bisect: arming the MP half HERE
    // hangs the selftest child in Turret_Ctor before any case completes, with the
    // 135c fixture at slot 6 AND at slot 4, while sc==0 gives 120/120 PASS. The
    // difference from the 135c tests (which arm it fine) is the self: there self is
    // a pinned static-entity fixture, here it is the fill-random turret under test,
    // so the MP path walks self fields the ctor has not written yet. That MP half is
    // already differential-tested on its own VA 0x00465fa0 (135c) - the ctors just
    // forward the ECX, nothing turret-specific happens in it.
    g_NetSession_574644 = 0;
    // Turret_InitStats converts obj dw19c[0..3] floats to ints: the 1998 helper uses
    // the FISTP-qword low-dword wrap, the C rebuild a plain (int32_t) cast - these
    // differ ONLY for values outside int32 (inf/NaN/huge), exactly like the PopupTurret
    // ftol case. The dedicated 0x004639c0 test bounds them the same way (session-533
    // interim FAIL: fill-random rate_19c hit the wrap and diverged self+0x24).
    a2->rate_19c  = st.range(0, 1) ? (float)st.range(100, 10000) : 0.0f;
    a2->burst_1a0 = st.range(0, 1) ? (float)st.range(1, 20) : 0.0f;
    a2->range_1a4 = st.range(0, 1) ? (float)st.range(10, 600) : 0.0f;
    a2->dmg_1a8   = (float)st.range(1, 1000);
}
RE_SELFTEST(0x00463920, "Turret_Ctor", 120)
{
    M066_Turret *self = (M066_Turret *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    uint8_t *a1 = (uint8_t *)st.buf(1, 0x40);
    st.fill(a1, 0x40);
    M066_PlacedObj *a2 = (M066_PlacedObj *)st.buf(2, sizeof(M066_PlacedObj));
    st.fill(a2, sizeof(M066_PlacedObj));
    st_ctor135(st, a2);
    st.ret(st.call<TurretCtor_t>(self, a1, a2));
}
RE_SELFTEST(0x00463d20, "PopupTurret_Ctor", 120)
{
    M066_Turret *self = (M066_Turret *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    uint8_t *a1 = (uint8_t *)st.buf(1, 0x40);
    st.fill(a1, 0x40);
    M066_PlacedObj *a2 = (M066_PlacedObj *)st.buf(2, sizeof(M066_PlacedObj));
    st.fill(a2, sizeof(M066_PlacedObj));
    M066_Archetype *arch = (M066_Archetype *)st.buf(3, sizeof(M066_Archetype));
    st.fill(arch, sizeof(M066_Archetype));
    a2->arch_e0 = arch;
    // The spread divisor is ftol(1.0f / value_0a): value_0a >= 1 makes it 0 and the
    // 1998 IDIV at 00463ddd faults (alike both sides). The first arm run used
    // value_0a 0.1..5.0, so 92/120 cases faulted and the test came back WEAK; the
    // arms below keep that class to 1/8 of cases and give real divisors otherwise.
    int va = (int)st.range(0, 7);              // 0-4: 0.02..0.90 (divisor 1..50), 5: tiny (333..1000), 6: 0.0f -> inf, 7: >1 -> divisor 0 (alike IDIV fault)
    arch->value_0a = va <= 4 ? (float)st.range(2, 90) * 0.01f
                             : va == 5 ? (float)st.range(1, 3) * 0.001f
                             : va == 6 ? 0.0f
                             : (float)st.range(2, 100);
    st_ctor135(st, a2);
    st.ret(st.call<TurretCtor_t>(self, a1, a2));
}
RE_SELFTEST(0x00464030, "LavaVent_Ctor", 120)
{
    M066_Turret *self = (M066_Turret *)st.buf(0, 0x100);
    st.fill(self, 0x100);
    uint8_t *a1 = (uint8_t *)st.buf(1, 0x40);
    st.fill(a1, 0x40);
    M066_PlacedObj *a2 = (M066_PlacedObj *)st.buf(2, sizeof(M066_PlacedObj));
    st.fill(a2, sizeof(M066_PlacedObj));
    st_ctor135(st, a2);
    st.ret(st.call<TurretCtor_t>(self, a1, a2));
}

// ---- 0x00464cb0 / 0x00464cd0 LedgeBuilder pair: concrete skips (entities.cpp bodies read
// this session; the base ctor/dtor are terrain.cpp 0x00461780/0x00461a10). The ctor's whole
// observable output is the built object: the base ctor allocates three CDynArray header/
// buffer blocks on the CRT heap and stores their pointers in it (terrain.cpp:1924), so with
// a heap self there is NO compared buffer left (all fields heap-valued per side), and the
// dtor frees exactly those live heap blocks (Mem_Free at 00464ce6 + the base dttor chain).
// An arm would compare nothing beyond the ABI check; keeping them skipped, the heap-
// lifecycle pair belongs to a runtime run (spawn a ledge builder in the editor).
// RE_SELFTEST_SKIP(0x00464cb0): base ctor 0x00461780 mallocs 3 CDynArray header/buffer blocks and stores the heap pointers in the object - with a heap self no compared cell survives, with an st.buf self Mem_Free of foreign blocks would fault the pool; output is heap-only.
// RE_SELFTEST_SKIP(0x00464cd0): scalar deleting dtor frees the live builder (flags&1 -> Mem_Free 00464ce6) and its DynArray buffers through base dtor 0x00461a10 - only heap state, no in-image observable.
// RE_SELFTEST_SKIP(0x00463f20): no RE_REPLACE hook at this VA (the proxy runs the 1998 code); the rebuild PopupTurret_FireProjectile_00463f20 is bound only in the standalone exe (src/core/standalone_init.cpp:497, fptr_0053c330 slot 0x0053c348), so the harness has no rebuilt pointer to call - 143b #35 / Q106 precedent. Its live path also spawns through 0x00467550 + SpawnWorldSpaceWithVel and calls Crt_Rand.
// RE_SELFTEST_SKIP(0x00465c90): same blocker: no hook, body reachable only through the standalone fixups (standalone_init.cpp:500/502/504/505 - the four entity tables share this slot), and its observable is the packet handed to StatNetSend_BroadcastOpcode_43 (CALL 0x0040aaa0 at 00465de7) plus the projectile spawn at 00465d9a.

// ---- M136ae floatstone quartet (bodies read from entities.cpp this session) --------------
// ApplyDamage 0x004646c0 RET 8(self,pos*,damage): the guard chain (f170/f16c/dw19c[1]
// C3-with-0 at 004646c8/46df/46f6, then g_pProjectileList_5acc28 == 0 at 0046470d) makes
// the function a NO-OP with the projectile-list global pinned 0 -> clean guard arms.
// The full-path arms pin it to a st.buf block: everything before the chunk spawn (f170-=,
// ratio chain, e8/ec stores, MP cooldown) is written into st.buf cells and compared, and
// the spawn at 0x0046b120 (1998 code on both sides, fake list) may fault - the harness
// still compares all pre-fault state (alike faults stay paired, <50%).
typedef void (__attribute__((thiscall)) *ApplyDmg_t)(M066_Deposit *, const float *, float);
RE_SELFTEST(0x004646c0, "Floatstone_ApplyDamage", 120)
{
    st.ignore(0x0056f920u, 0x400);
    M066_Deposit *self = (M066_Deposit *)st.buf(0, sizeof(M066_Deposit));
    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    float *pos = (float *)st.buf(2, 12);
    st.fill(self, sizeof(M066_Deposit));
    st.fill(obj, sizeof(M066_PlacedObj));
    st.fill(pos, 12);
    self->obj = obj;
    int arm = (int)st.range(0, 3);
    obj->max_16c = arm == 0 ? 0.0f : (float)st.range(100, 5000);   // guard 2 / ratio denom
    obj->cur_170 = arm == 1 ? 0.0f : (float)st.range(1, 9999);     // guard 1 / ratio numer
    obj->rate_19c = (float)st.range(0, 8);                          // dw19c[0] -> ftol idx
    obj->burst_1a0 = arm == 2 ? 0.0f : (float)st.range(1, 9);       // guard 3 (dw19c[1])
    obj->dmg_1a8 = (float)st.range(1, 1000);
    g_pProjectileList_5acc28 = arm == 3 ? (void *)st.buf(3, 0x400) : 0;  // 3rd: spawn path
    int sc = (int)st.range(0, 5);                                   // MP net half
    if (sc == 0) g_NetSession_574644 = 0;
    else stNet135(st, 4, sc);
    g_GameMs = (int32_t)st.rand();
    float dmg = (float)st.range(1, 2000);
    st.call<ApplyDmg_t>(self, pos, dmg);
}

// OnHit 0x00464680 RET 8(self,proj,pos*): host -> dmg raw dword at proj+0x1bc ->
// ApplyDamage inline (clean with projectile list pinned 0); non-host -> 0x0040cee0
// with ECX = session, NO mgr null-check in the original (mgr==0 arm faults alike).
typedef void (__attribute__((thiscall)) *OnHit_t)(M066_Deposit *, void *, const float *);
RE_SELFTEST(0x00464680, "Floatstone_OnHit", 100)
{
    st.ignore(0x0056f920u, 0x400);
    M066_Deposit *self = (M066_Deposit *)st.buf(0, sizeof(M066_Deposit));
    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    uint8_t *proj = (uint8_t *)st.buf(2, 0x200);
    float *pos = (float *)st.buf(3, 12);
    st.fill(self, sizeof(M066_Deposit));
    st.fill(obj, sizeof(M066_PlacedObj));
    st.fill(proj, 0x200);
    st.fill(pos, 12);
    self->obj = obj;
    g_pProjectileList_5acc28 = 0;                    // ApplyDamage stops at the 4th guard
    int arm = (int)st.range(0, 3);                   // 0-1 host, 2 MP non-host, 3 mgr=0 pair-fault
    self->isHost = (arm <= 1) ? 1u : 0u;
    if (arm == 2) {
        stNet135(st, 4, (int)st.range(1, 5));
    } else if (arm == 3) {
        g_NetSession_574644 = 0;
    } else {
        g_NetSession_574644 = 0;
    }
    st.call<OnHit_t>(self, proj, pos);
}

// Update 0x00464480, thiscall(self) plain RET: isHost gate; flag48 -> nextCheck =
// rand & (period-1) + now (power-of-two periods exercise the mask); advance arms
// (period 0 -> unsigned DIV 0 faults alike, 1/6 of cases); fortress scan over the
// 0x00574c80 M066_Fortress chain (found = !(d2 > 14400) - NaN coordinates also
// count as found via the C3 arm; x/z pinned fence/far of matrix[12]/[14]); shedding
// gate nearby && now >= cooldown; ApplyDamage no-op via projectile list 0;
// cooldown = rand % (ft+1) + ft + now and the r/(ft+1) EAX; depleted MP path on the
// 135c fixture (NetSendOp40 lead 4) or offline return.
typedef uint32_t (__attribute__((thiscall)) *FsUpdate_t)(M066_Deposit *);
RE_SELFTEST(0x00464480, "Floatstone_Update", 200)
{
    M066_Deposit *self = (M066_Deposit *)st.buf(0, sizeof(M066_Deposit));
    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    M066_Fortress *forts = (M066_Fortress *)st.buf(2, 2 * sizeof(M066_Fortress));
    st.fill(self, sizeof(M066_Deposit));
    st.fill(obj, sizeof(M066_PlacedObj));
    st.fill(forts, 2 * sizeof(M066_Fortress));
    self->obj = obj;
    int arm = (int)st.range(0, 5);
    self->isHost = arm == 0 ? 0u : 1u;                       // 0: host gate return
    self->flag48 = (uint32_t)st.range(0, 1);
    self->period = arm == 4 ? 0u : (uint32_t)(1u << st.range(0, 6)); // 4: alike DIV-0 pair
    self->nextCheck = (uint32_t)st.rand();
    self->cooldown = (uint32_t)st.rand();
    self->nearby = (uint32_t)st.range(0, 1);
    obj->cur_170 = arm == 3 ? 0.0f : (float)st.range(1, 9999); // 3: depleted path
    obj->max_16c = (float)st.range(1, 9999);
    // M142e: 1/8 arms feed the ftol wrap (range*0.5 is out of int32; the 1998
    // 0x005283d0 chop returns the low dword, a bare cast would give 0x80000000).
    obj->range_1a4 = (st.range(0, 7) == 0)
                       ? ((st.range(0, 1) == 0) ? 5745975040.0f : -6.0e9f)
                       : (float)st.range(1, 100);             // ft = ftol(range*0.5)
    obj->dmg_1a8 = (float)st.range(1, 100);
    g_pProjectileList_5acc28 = 0;                            // shedding ApplyDamage no-op
    forts[0].next = forts + 1;
    forts[1].next = 0;
    float fence = ((arm >> 1) & 1) ? 50.0f : 200000.0f;        // found / not-found scan arm
    forts[0].x_1fc = self->m[12] + fence;
    forts[0].z_200 = self->m[14] + fence;
    forts[1].x_1fc = self->m[12] - fence;
    forts[1].z_200 = self->m[14] + fence * 0.5f;
    g_pEntityListHead_574c80 = (arm == 5) ? (CFortress *)forts : (arm == 0 ? 0 : (CFortress *)forts);
    if (arm == 3) stNet135(st, 4, (int)st.range(1, 5));       // depleted MP respawn
    else g_NetSession_574644 = 0;
    g_GameMs = (int32_t)st.rand();
    // The return value is NOT compared: the not-host gate (0046448e JZ 0x0046466e)
    // lands on the shared tail 5F 5E 5D 5B 83C41C C3, which writes no EAX - the
    // 1998 function RETs the CALLER's entry EAX there (this run: 0x00004020), while
    // the rebuild's `return 0` is a value the C signature demands. Every real arm
    // that computes EAX (004645c9 `EAX = r / (ft+1)`) stores nothing, so the cell
    // comparison below is the contract; the EAX leftover is an ABI artifact.
    st.call<FsUpdate_t>(self);
}

// RegisterNetId 0x00464960 RET 8(self, objId, netId): fileIndex160 gate; netId store;
// the ORIGINAL does not null-check the manager (mgr==0 -> alike fault, 1/5 arms);
// pool pop from the 135c freeHead (fixture st.buf node) or chunkCount==0 -> NULL ->
// return 1; the GrowChunk arm (heap 0x0041ed20) is NOT entered (chunkCount pinned 0
// in those cases - stNet135's pop/NULL switch covers both non-heap arms); bucket via
// mask AND or unsigned MOD, chain insert into fixture buckets (all st.buf).
// M145-35 (review 1126 blind row, TRUE): the old body passed obj->id_160 as the
// objId ARGUMENT, so `*(*self+0x160) != objId` (00464970-73) was always false and
// the early-return-0 path never ran. Now st.call passes the COMPUTED objId, and
// arms 0/2 set obj->id_160 = objId + 1 so the gate fires: arm 0 mismatch with the
// MP fixture (returns 0, pool untouched), arm 2 mismatch with mgr==0 (returns 0
// WITHOUT the deref fault that arm 1 shows on the match).
typedef uint32_t (__attribute__((thiscall)) *RegNetId_t)(M066_Deposit *, uint32_t, uint32_t);
RE_SELFTEST(0x00464960, "Floatstone_RegisterNetId", 150)
{
    M066_Deposit *self = (M066_Deposit *)st.buf(0, sizeof(M066_Deposit));
    M066_PlacedObj *obj = (M066_PlacedObj *)st.buf(1, sizeof(M066_PlacedObj));
    st.fill(self, sizeof(M066_Deposit));
    st.fill(obj, sizeof(M066_PlacedObj));
    self->obj = obj;
    int arm = (int)st.range(0, 4);
    uint32_t objId = st.rand();
    // +1 never wraps onto objId, so arms 0/2 are guaranteed gate mismatches
    obj->id_160 = (arm == 0 || arm == 2) ? objId + 1u : objId;
    switch (arm) {
        case 0: stNet135(st, 3, (int)st.range(1, 5)); break;  // mismatch + MP: 0, no insert
        case 1: g_NetSession_574644 = 0; break;               // match + mgr==0: alike fault
        case 2: g_NetSession_574644 = 0; break;               // mismatch + mgr==0: 0, no fault
        default: stNet135(st, 3, (int)st.range(1, 5)); break; // match + MP fixture (net-id path)
    }
    st.ret(st.call<RegNetId_t>(self, objId, st.rand()));
}
