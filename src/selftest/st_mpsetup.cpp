// Differential self-tests for the multiplayer setup screen
// (src/game/mpsetup.cpp). See src/core/selftest.h. T10 chunk 3 (session 125).
#include "../core/selftest.h"

typedef void (__attribute__((thiscall)) *MpHitTest_t)(void *);
// 0x00511bf0: thiscall(self), RET 0 (5f 5e c3 at 0x00511c98-0x00511c9a).
// self+0x281 = old self+0x280 (0x00511bf0-0x00511bf7). EDX = [0x005b7874]
// (cursor X), EAX = [0x005b7878] (cursor Y) (0x00511c03/0x00511c0c). If
// self+0x1d0 != 0 (0x00511bfd-0x00511c11): rect1 (strict: x0=self+0x318 < X
// < x1=+0x320, y0=+0x31c < Y < y1=+0x324; JLE/JGE skips at 0x00511c13-
// 0x00511c31) -> self+0x280 = 0x26 and RET; rect2 (+0x328/+0x32c/+0x330/
// +0x334, 0x00511c3d-0x00511c5b) -> 0x27 and RET. Else (0x00511c67):
// ESI = (int16)[0x005b75e0] mask pitch and need X < ESI (JGE 0x00511c70);
// EDI = (int16)[0x005b7834] mask height and need Y < EDI (0x00511c72-
// 0x00511c7b); X >= 0, Y >= 0 (0x00511c7d-0x00511c83); then the byte at
// [self+0x284] + 0x10 + Y*pitch + X (IMUL 0x00511c85, ADD [ECX+0x284]
// 0x00511c88, MOV DL,[EAX+EDX+0x10] 0x00511c8e) is stored to self+0x280
// (0x00511c92); outside -> self+0x280 = 0 (0x00511c9c).
RE_SELFTEST(0x00511bf0, "CMultiplayerSetupScreen_HitTestMaskAtCursor", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x338);  // reads up to +0x337
    st.fill(self, 0x338);
    uint8_t *mask = (uint8_t *)st.buf(1, 0x200);
    st.fill(mask, 0x200);
    int p = (int)st.range(1, 16);                 // mask pitch  (WORD, MOVSX)
    int h = (int)st.range(1, 8);                  // mask height (WORD, MOVSX)
    int x = (int)st.range(0, (uint32_t)p + 1) - 1;  // -1..p: both bound edges
    int y = (int)st.range(0, (uint32_t)h + 1) - 1;
    *(volatile int32_t *)0x005b7874 = x;
    *(volatile int32_t *)0x005b7878 = y;
    *(volatile int16_t *)0x005b75e0 = (int16_t)p;
    *(volatile int16_t *)0x005b7834 = (int16_t)h;
    *(uint32_t *)(self + 0x284) = (uint32_t)(uintptr_t)mask;
    self[0x1d0] = st.range(0, 2) ? 1 : 0;
    for (int r = 0; r < 2; r++) {                 // rects start X/Y-disjoint
        int b = 0x318 + r * 0x10;
        *(int32_t *)(self + b)     = x + 5;
        *(int32_t *)(self + b + 4) = y + 5;
        *(int32_t *)(self + b + 8) = x + 9;
        *(int32_t *)(self + b + 12) = y + 9;
    }
    if (st.range(0, 2) != 2) {                    // 1/3: contain cursor strictly
        int b = st.range(0, 1) ? 0x318 : 0x328;
        *(int32_t *)(self + b)     = x - 1;
        *(int32_t *)(self + b + 4) = y - 1;
        *(int32_t *)(self + b + 8) = x + 1;
        *(int32_t *)(self + b + 12) = y + 1;
    }
    st.call<MpHitTest_t>(self);
}

// ---------------------------------------------------------------------------
// I54 (M106) self-tests. Struct = src/game/mpsetup.h. The selftest process has no
// CRT heap, font manager or DirectDraw, so each test keeps to the paths that need
// none of them (named per test); both sides run the same original callees.
// ---------------------------------------------------------------------------
#include "../game/mpsetup.h"
#include "../game/fastmouse.h"   // unnamed-namespace MouseRec: needed by the g_MouseLive
                                 // macro expansion (D11 s161); include BEFORE the body.
#include <string.h>
#include "../data/globals.h"

typedef void (__attribute__((thiscall)) *MpSelf_t)(CMultiplayerSetupScreen *);
// crt_malloc thunk (repeated identically at line ~684: an identical macro
// redefinition is legal in C++). Used by the 0x00514490 heap-string pool below.
// Forward declarations for the font-manager / DDraw-surface mock fixtures defined
// near 0x00518de0 (session 562): the 0x00515310 row-walk legs and the 0x005157d0
// briefing-text legs below use them.
static int32_t __attribute__((stdcall)) Smp2_QI(void *self, const void *riid, void **out);
static int32_t __attribute__((stdcall)) Smp2_GetDesc(void *self, void *desc);
static void smp_pin_sfc_mocks(uint8_t *blk);
static void smp_pin_font(uint8_t *mgr, re_st_ctx &st);
#define ST_MP_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0) // crt_malloc thunk (st_vfs.cpp:393)

// CSingleLineTextEdit vtable slot 0 (add one char; SetText 0x004058a0 calls it per
// char with PUSH MOVSX char, thiscall RET 4): test mock appending to pszText.
static void __attribute__((thiscall)) StMp_AddChar(CSingleLineTextEdit *e, int ch)
{
    e->pszText[e->nLength++] = (char)ch;
    e->pszText[e->nLength] = 0;
}
static void *g_StMpEditVtbl[1] = { (void *)&StMp_AddChar };

// One single-line edit in buffer `slot` with a 32-byte text area right after it.
static CSingleLineTextEdit *StMp_NewEdit(re_st_ctx &st, int slot)
{
    uint8_t *m = (uint8_t *)st.buf(slot, sizeof(CSingleLineTextEdit) + 32);
    CSingleLineTextEdit *e = (CSingleLineTextEdit *)m;
    e->vtable = g_StMpEditVtbl;
    e->pszText = (char *)(m + sizeof(CSingleLineTextEdit));
    return e;
}

// 0x00514490 CMultiplayerSetupScreen_AssignDefaultTeamNamesAndColors (thiscall,
// RET 0; mpsetup.cpp:1330-1357 vs asm 0x00514490..0x005145d4). Per slot: inline
// strcmp (0x005144f2..0x0051451b) of the edit text (m_apTeamEdits[slot]->+0x18)
// against m_aTeamStrings[t].pszCurrent for t < m_nTeamCount (+0x1b8, re-read per
// step); the first equal t != slot becomes m_anTeamIndex[slot] (0x0051453b).
// NO match (0x00514542..0x005145ab): Mem_Free the slot's own string (TEST guard at
// 0x00514546), NULL it, Mem_Alloc(strlen+1) 0x00523420, REP MOVSD/MOVSB copy,
// m_anTeamIndex[slot] = slot. Single player (+0x1d0 != 0) returns at 0x0051449f.
// M145-26 (review row t3_s0603): the old body made EVERY slot match (edit text =
// pool[t] with t != slot), so the whole no-match tail was never entered. Now the
// pool is 4 DISTINCT heap strings (ST_MP_MALLOC = the 0x005230f0 crt_malloc thunk,
// so the 1998 Mem_Free 0x00523220 inside the tail is a legal free on both engines)
// and the edit texts follow four modes:
//   0 = match another team's string (the old arm),
//   1 = a name no pool entry has ("Zet"; 1/4 -> the EMPTY string, len 1: the
//       REP MOVSD loop runs 0 times and only the uVar&3 MOVSB tail copies the NUL),
//   2 = the slot's OWN pool string (equal, but t == slot is rejected at 0x0051451f
//       -> tail),
//   3 = a pool string with index >= m_nTeamCount (outside the scan bound -> tail;
//       1/4 -> empty string).
// Heap leaks are left in-chunk (SmartHeap stats window st.ignore'd, 0x00511cb0
// pattern). After the call the four pszCurrent cells hold side-local heap
// pointers, so the body stages {strlen, text} of each into a fixed-layout buffer
// and NULLs the cells before the runner compares (0x00518860 normalization).
RE_SELFTEST(0x00514490, "CMultiplayerSetupScreen_AssignDefaultTeamNamesAndColors", 400)
{
    CMultiplayerSetupScreen *s = (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    memset(s, 0, sizeof(CMultiplayerSetupScreen));
    st.ignore(0x0056f930, 0x500);                    // SmartHeap stats (alloc/free)
    static const char *const kNames[4] = { "Red", "Rex", "Blue", "R" };
    int rot = (int)st.range(0, 3);                   // distinct pool, rotated
    for (int t = 0; t < 4; t++) {
        char *p = (char *)ST_MP_MALLOC(16);
        strcpy(p, kNames[(t + rot) & 3]);
        s->m_aTeamStrings[t].pszCurrent = p;
        s->m_anTeamIndex[t] = (int32_t)st.rand();
    }
    s->m_bIsSinglePlayer = st.range(0, 3) == 0 ? 1 : 0;
    int32_t n = (int32_t)st.range(2, 4);
    s->m_nTeamCount = n;
    int mode = (int)st.range(0, 3);
    for (int slot = 0; slot < 4; slot++) {
        CSingleLineTextEdit *e = StMp_NewEdit(st, 2 + slot);
        const char *src;
        if (mode == 0) {                              // match at t != slot
            int32_t t;
            do { t = (int32_t)st.range(0, (uint32_t)n - 1); } while (t == slot);
            src = s->m_aTeamStrings[t].pszCurrent;
        } else if (mode == 1) {                       // matches no pool entry
            src = (st.range(0, 3) == 0) ? "" : "Zet";
        } else if (mode == 2) {                       // equals its OWN slot string
            src = s->m_aTeamStrings[slot].pszCurrent;
        } else {                                      // equal but t >= m_nTeamCount
            int32_t t = (n < 4) ? n : (int32_t)st.range(0, (uint32_t)n - 1);
            src = (st.range(0, 3) == 0 && t >= n) ? "" : s->m_aTeamStrings[t].pszCurrent;
        }
        strcpy(e->pszText, src);
        s->m_apTeamEdits[slot] = e;
    }
    st.call<MpSelf_t>(s);
    char *stg = (char *)st.buf(6, 4 * 0x28);          // fixed-layout staging
    for (int t = 0; t < 4; t++) {
        char *p = s->m_aTeamStrings[t].pszCurrent;
        uint32_t *u = (uint32_t *)(stg + t * 0x28);
        u[0] = p ? (uint32_t)strlen(p) : 0xFFFFFFFFu;
        if (p) strcpy(stg + t * 0x28 + 4, p);
        s->m_aTeamStrings[t].pszCurrent = 0;          // side-local heap pointer
    }
    st.ret_bytes(stg, 4 * 0x28);
}

// ---------------------------------------------------------------------------
// 135b (session 341): shared net-session arena, same layout proven for
// CNetChatManager_OnKeyDown in st_net_sync.cpp:
//   P (4B, the [0x00574644] slot object) -> P[0] = S (CNetSessionGlobal = the
//   CNetTransport "this" for 0x00414650: player table S+4: players array
//   [S+0x0c], count [S+0x14], dpidLocal [S+0x2c], localSlot [S+0x30],
//   CRITICAL_SECTION [S+0x34] zeroed, nBandwidth [S+0xfc], wire opcode table
//   [S+0x240] (>=0x3b bytes, [tbl+0x3a]/[0x1d]/[0x1e]/[0x1f] read), pool
//   S+0x30c..0x320 zero -> every 0x00414650 call fails the packet alloc at
//   0x00414994 and returns 0/1 cleanly (never reaches DirectPlay).
//   Records 0x20 bytes: +0x00 dpid, +0x18 player number; 4 records, dpid != 0,
//   number = index (so FindSlotByPlayerNumber(slot) = slot for slot < 4).
//   g_GameStats_5bc4a8 = cfg (records of 45 dwords, +0x55/+0x5a pinned).
// Arena in ONE st.buf slot; P and the CDynArray struct ("kicked dpids",
// capacity > count -> no realloc, see 0x00409c40) live in it too.
struct StMpNetArena {
    uint8_t *base;
    uint8_t *P, *S, *players, *wire, *cfgHdr, *cfg, *cd, *cdData;
};
static StMpNetArena StMp_NetArena(re_st_ctx &st, int slot)
{
    StMpNetArena a;
    a.base = (uint8_t *)st.buf(slot, 0x1400);
    a.P = a.base;             a.S = a.base + 0x40;
    a.players = a.base + 0x400; a.wire = a.S + 0x200;
    a.cfgHdr = a.base + 0x500;  a.cfg = a.cfgHdr + 0x40;
    a.cd = a.base + 0xE00;      a.cdData = a.base + 0xE40;
    memset(a.base, 0, 0x1400);
    ((CRITICAL_SECTION *)(a.S + 0x34))->LockCount = -1; // static-init CS (memset 0 +
                                                        // LockCount -1, as in
                                                        // st_net_transport.cpp:1056): a
                                                        // zeroed CS reads as "held", and
                                                        // EnterCriticalSection faults inside
                                                        // ntdll (0x76ed8f56 alike-faults).
    for (int r = 0; r < 4; r++) {                       // player records
        *(uint32_t *)(a.players + r * 0x20 + 0x00) = 0x10000u + r;   // dpid != 0
        *(uint32_t *)(a.players + r * 0x20 + 0x18) = r;              // number = r
    }
    *(uint32_t *)a.P = (uint32_t)(uintptr_t)a.S;
    *(uint32_t *)(a.S + 0x0c) = (uint32_t)(uintptr_t)a.players;
    *(uint32_t *)(a.S + 0x14) = 4;
    *(uint32_t *)(a.S + 0x2c) = 0x10000u + (uint32_t)st.range(0, 3); // dpidLocal = a player
    *(int32_t  *)(a.S + 0x30) = (int32_t)st.range(0, 4) - 1;        // localSlot -1..3
    *(uint32_t *)(a.S + 0x4c) = (uint32_t)(uintptr_t)(a.base + 0xF00);
       // CNetTransport_AllocateNextReliableSeqId (0x004149a0) tail 0x00414a1a-26: EAX = [EDI+0x30] (localSlot),
       // ECX = [EDI+0x4c] + EAX*4, then MOV EAX,[ECX] / MOV [ECX],EAX+1 - the
       // 0x00414a26 alike-faults when [S+0x4c] is 0 (asm read THIS session).
       // a.base+0xF00 has room for localSlot -1..7 (arena memset 0 -> equal
       // on both sides; the +1 write lands in the compared buffer).
    *(uint32_t *)(a.S + 0xfc) = st.range(0, 1) ? 0u : 30000u;       // raw bandwidth
    *(uint32_t *)(a.cfgHdr + 0x28) = (uint32_t)(uintptr_t)a.cfg;    // [[5bc4a8]+0x28]
    for (int r = 0; r < 8; r++) {
        a.cfg[r * 180 + 0x55] = 0;                                   // color byte
        a.cfg[r * 180 + 0x5a] = (uint8_t)st.range(1, 0xFE);          // active byte
    }
    // CDynArray (kicked dpids): items/count/elemSize/capacity/grow/dtor
    *(uint32_t *)(a.cd + 0x00) = (uint32_t)(uintptr_t)a.cdData;
    *(uint32_t *)(a.cd + 0x04) = 0;                                  // count
    *(uint32_t *)(a.cd + 0x08) = 4;                                  // elem size
    *(uint32_t *)(a.cd + 0x0c) = 8;                                  // capacity > count
    *(uint32_t *)(a.cd + 0x10) = 4;                                  // grow by
    *(uint32_t *)(a.cd + 0x14) = 0;                                  // no dtor memset
    g_NetSession_574644 = (CNetWorldSyncManager *)a.P;
    g_GameStats_5bc4a8 = (void *)a.cfgHdr;
    g_bNetOpcodeTableInit_573d38 = 1;
    g_abyWireOpcodeTable_573d3c = a.wire;
    uint32_t *mask = g_PeerSlotClearMask_5423b8;
    for (int i = 0; i < 8; i++) mask[i] = st.rand() | 0xF0u;         // 0x00404720 AND gate
    mask[-1] = st.rand() | 0xF0u;      // 0x005423b4: localSlot == -1 index (0x004149e9);
                                       // a zero here ANDs the peer mask to 0
    g_5745b4 = st.rand(); g_5745b8 = st.rand(); g_5745bc = st.rand();
    return a;
}

// 0x00514ba0 (135b): FULL net arms. The screen is a file-scope STATIC (session
// 340 recipe): ResetPlayerSlotToDefault (0x00517430) calls ReplaceHeapString ->
// malloc, so the screen receives heap pointers that cannot be compared between
// the two sides; the .data globals (peer masks, modal dialog ptr, SmartHeap
// stats) still are. States per slot: unchanged / ->0 / ->1 / ->2 (kick chain:
// FindSlotByPlayerNumber + NetSend_PeerOpcode_3A (0x0040c2c0; mask from the
// static 0x5422c4 table -> 0x00414650 with zeroed pool -> 0) + kicked-pending
// + the dpid read under the session CS + CDynArray_InsertAt into the seeded
// capacity-8 array (no realloc) + "Closed" SetText + occupied=1) / ->2 (the
// ResolveLocalPlayerSlot kick, the inline dpid resolve + mask AND +
// NetPeerMask, single-player "Computer", bandwidth: raw 0 -> 0x1312d0 (JG
// skip) or raw 1..2 -> 12/25 bps <= 20000 -> ShowOkModalDialog).
// NOT covered: 0x00514be4 JNZ arms' deeper sub-arms (state 3 - loop tail only),
// and the CDynArray realloc path (grown arrays would be heap pointers).
RE_SELFTEST(0x00514ba0, "CMultiplayerSetupScreen_UpdateSlotStatesAndCheckBandwidth", 400)
{
    static uint8_t g_scr[0x3000];            // sizeof(CMultiplayerSetupScreen) ~0x2dc0
    memset(g_scr, 0, sizeof(g_scr));
    CMultiplayerSetupScreen *s = (CMultiplayerSetupScreen *)g_scr;
    StMpNetArena net = StMp_NetArena(st, 1);
    s->m_pKickedDpidArray = net.cd;
    int kickOn = (int)st.range(0, 2) != 0;   // probe: half the cases without kick
    if (!kickOn) g_NetSession_574644 = 0;
    else if (st.range(0, 1))
        *(uint32_t *)(net.S + 0x2c) = *(uint32_t *)(net.players + st.range(0, 3) * 0x20);
                                     // dpidLocal == a record dpid -> found arm
    st.ignore(0x0056f930, 0x500);            // SmartHeap stats (mallocs: reset/heap strings)
    st.ignore(0x005b9a18, 4);                // g_pModalDialog (bandwidth OK dialog)
    s->m_bIsSinglePlayer = (uint8_t)((kickOn ? 0 : (st.range(0, 2) == 0)));
    s->m_bBandwidthWarningShown = (int32_t)st.range(0, 1);
    s->m_nNeedsRefresh = (int32_t)st.rand();
    s->m_nActivePlayerCount = (int32_t)st.rand();
    for (int i = 0; i < 4; i++) {
        int32_t cur = (int32_t)st.range(0, 3);
        s->m_anSlotState[i] = cur;
        s->m_anLastSlotState[i] = st.range(0, 3) == 0 ? cur : (int32_t)((cur + 1 + st.range(0, 2)) & 3);
        s->m_abSlotOccupied[i] = (uint8_t)st.rand();
        s->m_abSlotKickedPending[i] = (int32_t)st.rand();
        CSingleLineTextEdit *e = StMp_NewEdit(st, 2 + i);   // slot 2..5
        e->nLength = (int32_t)st.range(0, 8);
        s->m_apNameEdits[i] = e;
    }
    // team edits / default names needed by ResetPlayerSlotToDefault: two shared
    // edit objects + static strings (pszCurrent NULL -> ReplaceHeapString only
    // mallocs; the string it copies is the edit's own buffer).
    static char g_defNames[4][8] = { "Red", "Blue", "Rex", "R" };
    for (int i = 0; i < 4; i++) {
        s->m_apszDefaultTeamNames[i] = g_defNames[i];
        s->m_aTeamStrings[i].pszCurrent = NULL;
    }
    s->m_apTeamEdits[0] = StMp_NewEdit(st, 6);
    s->m_apTeamEdits[1] = s->m_apTeamEdits[0];
    s->m_apTeamEdits[2] = StMp_NewEdit(st, 7);
    s->m_apTeamEdits[3] = s->m_apTeamEdits[2];
    st.call<MpSelf_t>(s);
}

// 0x00515310 CMultiplayerSetupScreen_HandleMissionListScrollAndSelect (thiscall,
// RET 0; mpsetup.cpp:1726-1790 vs asm 0x00515310..0x0051562f). Up arrow (armed by
// +0x1be/rect +0x338) and down arrow (+0x1c0/rect +0x358) legs scroll
// m_anValleyScrollOffset[m_nValleyIndex +-1] (the down leg keeps the 1998
// 0x005154a1 "address of the scroll array" quirk as an unconditional store); on a
// press with the mouse in no arrow, SelectAndLoadFont 0x004ff140(7) then the row
// walk 0x005154f1..0x0051552d over scroll..min(count, scroll+rows) with the row
// advance MOVSX byte [[0x005b7e50]+8]+0x21d.
// M145-26 (review row t3_s0601): the old body forced an armed arrow under the
// cursor whenever press==1, so the whole walk tail 0x005154cf..0x00515629 was
// never entered. Now the smp_pin_font fixture (cached record 7, g_GameMode_5ba2dc
// = 5 skips the SelectAndLoadFont id remap -> mgr+0x08 = rec7+0x0c) lets the walk
// run. The tear-down/reload block 0x00515531..0x0051561b stays OUT: it calls
// LoadValleyMissionScript 0x00516690, a documented concrete skip
// (st_mpsetup.cpp:"RE_SELFTEST_SKIP(0x00516690)" -> Mission_LoadMissionScriptFile
// 0x004ba480 fatal dialog, Q116). Every armed row leg therefore picks a row whose
// index EQUALS m_anValleySelectedMission[valley] (the JNE at 0x00515531 misses), or
// leaves the loop through one of the three returns. Legs:
//   0,1  arrow legs (press random, one armed arrow under the mouse) - as before,
//   2    walk breaks on a middle row k: cursorY = listY + (k+1)*lineH - 1,
//        selected[valley] = k  -> store + return (0x00515623),
//   3    walk breaks on the FIRST row (k = scroll): cursor above its bottom,
//   4    scroll[valley] >= count[valley] -> return at 0x005154f1 (iVar6 < iVar1
//        false),
//   5    rows >= remaining count, cursor below all -> return at the 0x00515511
//        "idx >= cnt" step,
//   6    rows < remaining count -> return at the 0x00515503 "idx >= end" step,
//   7    no press, mouse in no arrow -> return at 0x005154c2.
// The UI sound goes to a zeroed sound manager whose channel table (+0x394) is a
// zeroed entry with the sound switch [0x00544eac] = 0, so SoundPlayChannel returns
// at its gate.
RE_SELFTEST(0x00515310, "CMultiplayerSetupScreen_HandleMissionListScrollAndSelect", 400)
{
    CMultiplayerSetupScreen *s = (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    uint8_t *snd = (uint8_t *)st.buf(1, 0x400);
    uint8_t *chan = (uint8_t *)st.buf(2, 0x40);
    *(uint8_t **)(snd + 0x394) = chan;
    g_SoundMgr_5b78c8 = (SoundManager *)snd;
    g_SoundEnabled = 0;
    uint8_t *mgr = (uint8_t *)st.buf(3, 0x3320);
    smp_pin_font(mgr, st);
    int lineH = (int)(int8_t)mgr[7 * 0x220 + 0x229];     // the walk's row advance
    int mode = (int)st.range(0, 7);
    int press = (mode <= 1) ? (int)st.range(0, 1) : (mode != 7);
    g_SnapPressMods_5ee710 = (uint8_t)(st.rand() & 0xfe) | (uint8_t)press;
    int32_t v = (int32_t)st.range(0, 12);
    s->m_nValleyIndex = v;
    for (int i = 0; i < 13; i++) {
        s->m_anValleyScrollOffset[i] = (int32_t)st.range(0, 6);
        s->m_anValleyMissionCount[i] = (int32_t)st.range(0, 12);
    }
    s->m_nVisibleMissionRows = (int32_t)st.range(1, 8);
    s->m_bMouseHeldOver500ms = (uint8_t)st.range(0, 1);
    s->m_bMissionCanScrollUp = (uint8_t)st.range(0, 1);
    s->m_bMissionCanScrollDown = (uint8_t)st.range(0, 1);
    s->m_pMissionScrollUpSprite = (CSpriteSurface *)(uintptr_t)st.rand();
    s->m_pMissionScrollDownSprite = (CSpriteSurface *)(uintptr_t)st.rand();
    int32_t mx = (int32_t)st.range(50, 60), my = (int32_t)st.range(50, 60);
    g_CursorX_5b7874 = mx;
    g_CursorY_5b7878 = my;
    RECT *rs[2] = { &s->m_rcMissionScrollUp, &s->m_rcMissionScrollDown };
    for (int k = 0; k < 2; k++) {                    // random rects around the mouse:
        rs[k]->left = (int32_t)st.range(45, 62);     // edges equal to the mouse test the
        rs[k]->top = (int32_t)st.range(45, 62);      // strict compares
        rs[k]->right = (int32_t)st.range(48, 66);
        rs[k]->bottom = (int32_t)st.range(48, 66);
    }
    if (mode <= 1) {   // arrow legs: an armed arrow under the mouse
        int k = (int)st.range(0, 1);
        if (k == 0) s->m_bMissionCanScrollUp = 1; else s->m_bMissionCanScrollDown = 1;
        if (k == 1 && s->m_bMissionCanScrollUp) {   // up is tested first: move it away
            s->m_rcMissionScrollUp.left = 0; s->m_rcMissionScrollUp.right = 1;
        }
        rs[k]->left = mx - 1; rs[k]->right = mx + 1; rs[k]->top = my - 1; rs[k]->bottom = my + 1;
    } else {
        // row-walk legs: both arrows disarmed and out of the cursor's way
        s->m_bMissionCanScrollUp = (uint8_t)st.range(0, 1);
        s->m_bMissionCanScrollDown = (uint8_t)st.range(0, 1);
        for (int k = 0; k < 2; k++) {
            rs[k]->left = 0; rs[k]->top = 0; rs[k]->right = 1; rs[k]->bottom = 1;
        }
        int32_t listY = 100;
        s->m_nMissionListY = listY;                                  // +0x31c
        int32_t scr = (int32_t)st.range(0, 3);
        int32_t cnt = (int32_t)st.range(1, 6);
        if (mode == 4) {                    // scroll >= count: return 0x005154f1
            s->m_anValleyScrollOffset[v] = cnt + (int32_t)st.range(0, 3);
            s->m_anValleyMissionCount[v] = cnt;
        } else if (mode == 5) {             // walk runs out by count (rows >= rest)
            cnt = scr + (int32_t)st.range(1, 6);
            s->m_anValleyScrollOffset[v] = scr;
            s->m_anValleyMissionCount[v] = cnt;
            s->m_nVisibleMissionRows = (cnt - scr) + (int32_t)st.range(0, 2);
            g_CursorY_5b7878 = my = listY + (cnt + 2) * lineH;        // below every row
        } else if (mode == 6) {             // walk runs out by end (rows < rest)
            cnt = scr + (int32_t)st.range(2, 6);
            s->m_anValleyScrollOffset[v] = scr;
            s->m_anValleyMissionCount[v] = cnt;
            s->m_nVisibleMissionRows = (int32_t)st.range(1, cnt - scr - 1);
            g_CursorY_5b7878 = my = listY + (cnt + 2) * lineH;
        } else if (mode == 7) {             // no press, no arrow hit
            g_CursorY_5b7878 = my = listY;
        } else {                            // modes 2, 3: break on a visible row
            cnt = scr + (int32_t)st.range(1, 6);
            s->m_anValleyScrollOffset[v] = scr;
            s->m_anValleyMissionCount[v] = cnt;
            int32_t vis = cnt - scr;
            if (s->m_nVisibleMissionRows < vis) vis = s->m_nVisibleMissionRows;
            int32_t k = (mode == 2) ? (int32_t)st.range(0, (uint32_t)vis - 1) : 0;
            // break at row k: cursorY < listY + (k+1)*lineH and >= listY + (j+1)*lineH (j<k)
            g_CursorY_5b7878 = my = listY + (k + 1) * lineH - 1;
            s->m_anValleySelectedMission[v] = scr + k;               // JNE 0x00515531 misses
        }
    }
    st.call<MpSelf_t>(s);
}

// RE_SELFTEST_SKIP(0x00513f60): every path draws through the font manager and the text edits' Render (0x00404d70/0x00405410) onto the back buffer; asm re-read 0x00513f60..0x0051448e.
// RE_SELFTEST_SKIP(0x005145e0): font manager + DrawTextLine on every path; asm re-read 0x005145e0..0x005149dd.
// RE_SELFTEST_SKIP(0x005149e0): CRT clock() (time-dependent, no CRT start-up here) on every path + font manager; asm re-read 0x005149e0..0x00514b82.
// RE_SELFTEST_SKIP(0x00514f10): font manager, DirectDraw Blt and the mission-script reload on every path; asm re-read 0x00514f10..0x00515307.

// 0x00511cb0 (135b, session 341): the press arms are now driven. The screen is a
// file-scope STATIC: the press stamp 0x00511dcf calls CRT clock() (0x0052a020) and
// stores its result at screen+0x120 (time-dependent -> never comparable), and the
// dialog arms malloc heap objects; the compared .data globals
// (g_bCursorStyleTouched_5bb404, g_pFileDialog, g_pModalDialog ignored, ...) are
// still byte-checked. Press is enabled only where the arm stays
// screen/net/sound-only (session 341):
//   2 name focus; 6/0xc/0x12/0x18 chat (sound, g_SoundEnabled = 0 gate);
//   7/0xd/0x13 ready box (net: FindSlotByPlayerNumber through the StMp_NetArena
//   session, state toggle, XOR; fort class pinned != 6 below);
//   0x1d return (exit state 4); 0x21 regen (XOR); 0x26 mission list (arrow under
//   the mouse -> scroll/sound, like the 0x00515310 test).
// Press OUT, with the reason (measured 2026-11-17): the player-row zones
//   3,4,5,8,9,0xa,0xb,0xe,0xf,0x10,0x11,0x14,0x15,0x16,0x17 and 0x22..0x25 send a
//   press either to ShowOkModalDialog (locked / "ready" message) or to the dropdown
//   path (0x005171d0 / 0x00518860: heap UI objects and a font render surface). With
//   those arms forced on, 204 of 600 cases faulted alike at 0x76ed8f56 (an address
//   outside the image - the modal message loop is the same blocker that made
//   0x005158b0 NOT TESTABLE, see the note after this test). 0x1e play-game press
//   is out for the same modal-dialog reject paths,
//   0x1c for the 0x0050cae0 world-terrain load, and 0x19,0x1a,0x1b,0x1f,0x20 for
//   their dropdown (0x005171d0) render.
// 135b (session 349): the colour zones 0x22..0x25 joined the press-OUT list (their
// unlocked press opens a 0x00518860 dropdown whose CreateAndRenderSurface faults), and
// the OPEN-DROPDOWN branch (0x00511ce9..0x00511db1) is now ARMED by scenario buckets
// sc 0..3 (see the sc block below the zone setup): the menu is a game-heap
// (0x00523420/0x00523220) block owned by the test, so CloseActiveDropdownMenu's free
// chain works; the Cancel-row hover keeps Destruct (0x00518940) and UpdateMouseHover
// (0x00518de0) off the font/surface paths.
// End state (session 349): 44 of 51 blocks (86%); 157 of 600 cases fault alike on
// both sides (ntdll, outside the image) - the -Blocks mode counts only, so the 7
// unreached blocks are not individually named.
static HRESULT __stdcall StMp_BltFast(void *, DWORD, DWORD, void *, RECT *, DWORD) { return 0; }
static CSingleLineTextEdit *StMp_ArenaEditS(uint8_t *p)
{
    CSingleLineTextEdit *e = (CSingleLineTextEdit *)p;
    e->vtable = g_StMpEditVtbl;
    e->pszText = (char *)(p + sizeof(CSingleLineTextEdit));
    return e;
}
RE_SELFTEST(0x00511cb0, "CMultiplayerSetupScreen_HandleMouseAndKeyboardInput", 600)
{
    typedef void (__attribute__((thiscall)) *Fn)(CMultiplayerSetupScreen *, const char **, int32_t *);
    static uint8_t g_scr[0x3000];
    memset(g_scr, 0, sizeof(g_scr));
    CMultiplayerSetupScreen *s = (CMultiplayerSetupScreen *)g_scr;
    // dirty-rect tracker (font.cpp layout): maxRects, counts*, srcRects**, dstRects**
    uint8_t *trk = (uint8_t *)st.buf(1, 0x400);
    *(int32_t *)trk = 16;
    *(uint8_t **)(trk + 4) = trk + 0x10;            // counts[2]
    *(uint8_t **)(trk + 8) = trk + 0x18;            // srcRects[1]
    *(uint8_t **)(trk + 12) = trk + 0x1c;           // dstRects[1]
    *(uint8_t **)(trk + 0x18) = trk + 0x20;         // 16 RECTs
    *(uint8_t **)(trk + 0x1c) = trk + 0x120;        // 16 RECTs
    s->m_pDirtyRectTracker = trk;
    g_nDrawPage_5b7bd4 = 1;             // page count (page 0 valid)
    g_nBlitPage_5bc4d4 = 0;             // active page
    void **bb = (void **)st.buf(2, 0x80);           // mock IDirectDrawSurface2: [0] -> vtable
    bb[0] = (void *)(bb + 1);
    bb[1 + 0x1c / 4] = (void *)&StMp_BltFast;
    g_pBackBuffer_5fe230 = (IDirectDrawSurface3 *)bb;
    g_pCursorGallery_5b78dc = 0;              // cursor gallery NULL -> 0x004e7030 returns
    uint8_t *snd = (uint8_t *)st.buf(6, 0x400);     // sound manager (channel table gate)
    uint8_t *chan = (uint8_t *)st.buf(7, 0x40);
    *(uint8_t **)(snd + 0x394) = chan;
    g_SoundMgr_5b78c8 = (SoundManager *)snd;
    g_SoundEnabled = 0;                          // 0x005220f0 returns at its gate
    // edits: 4 name, 4 team, 4 chat in one arena (slot 4)
    uint8_t *ea = (uint8_t *)st.buf(4, 0x1000);
    for (int i = 0; i < 4; i++) {
        s->m_apNameEdits[i] = StMp_ArenaEditS(ea + i * 0x100);
        s->m_apTeamEdits[i] = StMp_ArenaEditS(ea + 0x400 + i * 0x100);
        s->m_apChatEdits[i] = (CMultiLineTextEdit *)(ea + 0x800 + i * 0x100);
    }
    // net session (ready-box host arms reach 0x0041c9b0 / MpNetMgr) - random on
    StMpNetArena net = StMp_NetArena(st, 5);
    (void)net;
    // 135b (session 349): keep BTN_LEFT (0x10) in g_MouseLive so FM_IsLeftDown
    // (0x004e1730) can be true (blocks 0x00511e07/e19: the >500 ms held flag), and
    // let the MpKeyGateB byte g_byte_5ee1ad be 1 sometimes (tail blocks
    // 0x00513d99..0x00513dd3 were never entered while it was pinned 0).
    g_SnapPressMods_5ee710 = (uint8_t)(st.rand() & 0xfe);
    *(uint8_t *)&g_MouseLive = (uint8_t)st.rand();
    g_byte_5ee1ad = (uint8_t)st.range(0, 1);
    g_byte_5ee5cd = (uint8_t)st.range(0, 1);
    g_byte_5ee4c5 = (uint8_t)st.range(0, 1);
    g_bCursorStyleTouched_5bb404 = (uint8_t)st.rand();
    st.ignore(0x005b9a18, 4);                    // g_pModalDialog (dialog arms malloc)
    st.ignore(0x0056f930, 0x500);                // SmartHeap stats
    int32_t zone;
    do { zone = (int32_t)st.range(0, 0x2a); } while (zone == 0x27);
    s->m_uHitZone = (uint8_t)zone;
    // slot the zone belongs to (-1: none); zone table at 0x00513eac, see the
    // 0x00511cb0 header comment in src/game/mpsetup.cpp
    int zslot;
    switch (zone) {
    case 2: zslot = 0; break;
    case 3: case 9: case 0xf: case 0x15: zslot = (zone - 3) / 6; break;
    case 4: case 0xa: case 0x10: case 0x16: zslot = (zone - 4) / 6; break;
    case 5: case 0xb: case 0x11: case 0x17: zslot = (zone - 5) / 6; break;
    case 6: case 0xc: case 0x12: case 0x18: zslot = zone / 6 - 1; break;
    case 7: case 0xd: case 0x13: zslot = (zone - 1) / 6; break;
    case 8: case 0xe: case 0x14: zslot = (zone - 2) / 6; break;
    case 0x22: case 0x23: case 0x24: case 0x25: zslot = zone - 0x22; break;
    default: zslot = -1; break;
    }
    // press arms that stay screen/net/sound-only (the header note above lists why
    // the player-row, colour and play-game zones are not among them)
    // 135b (session 349): the colour zones 0x22..0x25 are press-OUT now: an unlocked
    // press opens a dropdown through 0x00518860 -> CreateAndRenderSurface (font +
    // DirectDraw), which faults (part of the 93 alike-fault cases). They are NOT
    // block-table entries anyway (0x00513c8e+ is inside the switch case bodies, not
    // measured), so the press only cost faults.
    int pressOk = (zone == 2 || zone == 6 || zone == 0xc || zone == 0x12 || zone == 0x18 ||
                   zone == 7 || zone == 0xd || zone == 0x13 || zone == 0x1d || zone == 0x21 ||
                   zone == 0x26);
    int press = pressOk && (int)st.range(0, 1);
    int localHostArm = press && (zone == 7 || zone == 0xd || zone == 0x13) ? (int)st.range(0, 1) : 0;
    if (zone == 0x21)
        s->m_nLocalPlayerSlot = 0;                       // regen gate needs host
    else if (zslot >= 0 && zone != 0x1e)
        s->m_nLocalPlayerSlot = (press && localHostArm) ? 0 : zslot;
    else if (zone != 0x1e || press == 0)
        s->m_nLocalPlayerSlot = (int32_t)st.range(0, 3);
    if (zone == 0x1e)
        s->m_nLocalPlayerSlot = press ? (int32_t)st.range(1, 3) : (int32_t)st.range(0, 3);
    s->m_bIsSinglePlayer = (uint8_t)((zone == 21 ? press : 0) ? 1 : (st.range(0, 2) == 0));
    s->m_nGameMode = (int32_t)(press && ((zone == 3 || zone == 9 || zone == 0xf || zone == 0x15) &&
                                         s->m_abTeamLocked[0] == 0) ? st.range(0, 1) : st.range(0, 2));
    s->m_nValleyIndex = (int32_t)st.range(0, 12);
    for (int v = 0; v < 13; v++)
        s->m_anValleyMissionCount[v] = (int32_t)(press && (zone == 0x21) ? 1 : st.range(0, 2));
    for (int i = 0; i < 4; i++) {
        s->m_anSlotState[i] = (int32_t)st.range(0, 2);
        s->m_abSlotOccupied[i] = (uint8_t)st.range(0, 1);
        s->m_abTeamLocked[i] = (uint8_t)(st.range(0, 3) == 0);
        s->m_anTeamIndex[i] = (int32_t)st.range(0, 3);
        s->m_arcTeamBanner[i].left = (int32_t)st.range(0, 600);
        s->m_arcTeamBanner[i].top = (int32_t)st.range(0, 400);
    }
    // ready-box press arm: fort class != 6 keeps the "no fortress"
    // ShowOkModalDialog out (the modal loop: see the header note above).
    if (zone == 7 || zone == 0xd || zone == 0x13)
        s->m_aCurrentForts[zslot].nFortClass = (uint8_t)st.range(0, 5);
    s->m_nActiveTextEditId = (int8_t)st.range(0, 7);
    // 135b (session 349): the common tail blits the highlight through
    // CSpriteSurface_BlitTransparentTo 0x00503550 (self->surface NULL -> return); an
    // in-screen sprite (all-zero, surface NULL) keeps blocks 0x00513d51/0x00513d5c
    // runnable - the old random sprite pointer faulted in most non-zone-0 cases.
    s->m_pHighlightSprite = st.range(0, 1) ? (CSpriteSurface *)&s->m_asprNameBox[0] : NULL;
    static char kStTeamNames[4][4] = { "Red", "Blu", "Gre", "Yel" };
    for (int i = 0; i < 4; i++)
        s->m_aTeamStrings[i].pszCurrent = kStTeamNames[i];
    s->m_nTeamCount = 4;   // CloseActive clamps >=count; with 4 the random indices stand
    s->m_bMouseHeldOver500ms = (uint8_t)st.rand();
    s->m_bMissionCanScrollUp = (uint8_t)st.range(0, 1);
    s->m_bMissionCanScrollDown = (uint8_t)st.range(0, 1);
    if (zone == 0x26 && press) {      // keep the press on an arrow (no row pick):
        int k = (int)st.range(0, 1);  // like the 0x00515310 test
        if (k == 0) s->m_bMissionCanScrollUp = 1; else s->m_bMissionCanScrollDown = 1;
        if (k == 1 && s->m_bMissionCanScrollUp) {
            s->m_rcMissionScrollUp.left = 0; s->m_rcMissionScrollUp.right = 1;
        }
        int32_t mx = (int32_t)st.range(50, 60), my = (int32_t)st.range(50, 60);
        g_CursorX_5b7874 = mx; g_CursorY_5b7878 = my;
        RECT *r = k ? &s->m_rcMissionScrollDown : &s->m_rcMissionScrollUp;
        r->left = mx - 1; r->right = mx + 1; r->top = my - 1; r->bottom = my + 1;
    }
    // 135b (session 349): sc 0..3 drive the OPEN-DROPDOWN branch (screen +0x1c9c != 0,
    // blocks 0x00511cf1..0x00511da4 - previously "stays out", see the note above). The
    // menu object is a game-heap block (crt_operator_new = the same 0x00523420 the
    // original openers use; CloseActiveDropdownMenu frees it + its item strings/array
    // via 0x00523220 - SmartHeap stats are ignored, and the pointer lives in the
    // file-static screen, which is not compared). m_nHoveredIndex == m_nItemCount - 1
    // (the "Cancel" row) keeps Destruct 0x00518940 tame: it skips the target/screen
    // commit (hovered < count-1 false) and only frees the strings and the array.
    // UpdateMouseHover 0x00518de0 never redraws: the row under the cursor equals the
    // stored row (or the cursor is outside rcScreen -> 0xff), so the font manager is
    // never needed. sc: 0 = key gate A true (sound 0, hovered=count-1, close),
    // 1 = gate A false + gate B true (sound 0 + close), 2 = both gates false + press,
    // hovered 3 (cursor inside the rect, no row hit) -> sound 0 + close, 3 = press
    // with hovered 0xff (cursor below the rect) -> sound 1, no close (leaked menu is
    // fine: fresh buffer/screen each case).
    int sc = (int)st.range(0, 7);
    if (sc <= 3) {
        CMultiplayerDropdownMenu *dm =
            (CMultiplayerDropdownMenu *)crt_operator_new(sizeof(CMultiplayerDropdownMenu));
        memset(dm, 0, sizeof(CMultiplayerDropdownMenu));
        dm->m_nItemCount = 4;
        dm->m_pTargetValue = &s->m_anTeamIndex[0];
        dm->m_nInitialIndex = 3;
        dm->m_nHoveredIndex = 3;
        dm->m_nLineHeight = 10;
        dm->m_rcLocal.left = 0; dm->m_rcLocal.top = 0;
        dm->m_rcLocal.right = 100; dm->m_rcLocal.bottom = 60;
        dm->m_rcScreen.left = 0; dm->m_rcScreen.top = 0;
        dm->m_rcScreen.right = 100; dm->m_rcScreen.bottom = 100;
        char **items = (char **)crt_operator_new(4 * sizeof(char *));
        for (int i = 0; i < 4; i++) {
            char *one = (char *)crt_operator_new(4);
            one[0] = 'T'; one[1] = (char)('0' + i); one[2] = 0; one[3] = 0;
            items[i] = one;
        }
        dm->m_ppItems = items;
        s->m_pActiveDropdown = dm;
        g_KeyFlag_5ee5db = (uint8_t)(sc == 0);
        g_KeyFlag_5ee4d3 = (uint8_t)(sc == 0);
        g_KeyFlag_5ee1bb = (uint8_t)(sc == 0);
        g_byte_5ee5cd = (uint8_t)(sc == 1 || sc == 2);   // gate A false in sc 1..3
        g_byte_5ee4c5 = (uint8_t)(sc == 1);              // sc2: gate B false via 0x513..d68
        g_byte_5ee1ad = (uint8_t)(sc == 1);
        g_CursorX_5b7874 = 50;
        g_CursorY_5b7878 = (sc == 3) ? 150 : 99;         // 99: inside, no row (rows end
                                                        // at top+10+3*10+10 < 99 <= 100)
        press = (sc >= 2) ? 1 : 0;
    }
    g_SnapPressMods_5ee710 |= (uint8_t)press;    // bit 0 = left press edge
    const char **tip = (const char **)st.buf(3, 8);
    int32_t *zid = (int32_t *)(tip + 1);
    tip[0] = (const char *)(uintptr_t)st.rand();
    *zid = (int32_t)st.rand();
    st.call<Fn>(s, tip, zid);
}

// I55 chunk 2/6 (session 281): none of the eight functions landed in this chunk
// (0x00516500, 0x00516690, 0x00516790, 0x005171d0, 0x00517370, 0x00517430,
// 0x005177a0, 0x00517a80) is differential-testable in the uninitialised runner:
// they drive the CFileManager/virtual-file streams (open/seek/read/write/notify,
// 0x00516500/0x00516790), the script VM + Mission_LoadScript disk path
// (0x00516690/0x00516790), heap UI objects and dropdowns (0x005171d0/0x00517430),
// the filesystem fort scan + Crt_Rand (0x00517370) or the whole DirectPlay lobby
// stack - CNetWorldSyncManager, dispatcher, sound, modal dialogs, the time
// function pointer (0x005177a0/0x00517a80). All eight were instead verified
// against decomp/strat_all.asm line by line (asm-checked label).

// ---------------------------------------------------------------------------
// I55 chunk 4/4 (session 283). 0x005158b0 CMultiplayerSetupScreen_ValidateAnd-
// LaunchGame is NOT TESTABLE in this runner: the reject paths call
// ShowOkModalDialog (0x004fd390, modal loop), and the launch path allocates the
// game-stats screen, calls NetConfig_SavePlayerNameToRegistry (registry), and
// for MP walks the whole DirectPlay lobby stack (lock/unlock, dispatcher,
// 0x37 settings send, the file-transfer barrier) plus g_mainMenuSel_5bd504 = 5.
// It was instead verified against decomp/strat_all.asm line by line over its
// full 3103-byte dump (asm-checked); the reply's structure stood up with three
// corrections: the 12-byte 0x37 packet's bytes 0..3 are never written by the
// original, the slot-mask ANDs are inlined where the reply called a helper, and
// g_wCurrentBiomeId (0x005bb400) is the 16-bit mission store.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// I55 chunk 3/6 (session 282, P107i/P107n). 0x00518170
// CMultiplayerSetupScreen_TransferFortFilesAndWaitForReady is NOT TESTABLE in
// this runner: it needs a live CNetWorldSyncManager/DirectPlay session, the
// packet dispatcher with a 0x3B barrier handler, blocking file transfers and
// the timeGetTime function pointer for its 30 s wait loops. It was instead
// verified against decomp/strat_all.asm line by line (asm-checked). The two
// lobby-saved-state functions are pure buffer copies and differential:
// ---------------------------------------------------------------------------

// 0x00518ee0: thiscall(savedState), plain RET (0x00518f4a). Clears pNext/
// +0x308/+0x310 and the first bytes of class/fort/path in both 4-entry fort
// arrays, then m_bIsValid (+0x1d5) = 0 (0x00518f42).
typedef void *(__attribute__((thiscall)) *LobbySavedStateClear_t)(void *this_ptr); // returns this (MOV EAX,ECX)
RE_SELFTEST(0x00518ee0, "CMultiplayerLobbySavedState_Clear", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x1a78);
    st.fill(self, 0x1a78);
    st.ret(st.call<LobbySavedStateClear_t>(self));   // EAX = this (0x00424f18 stores it)
}

// 0x00518f50: thiscall(savedState, screen), RET 4. Copies the 13 valley
// entries, 4x(teamIndex/slotState/fortType + three strcpy'd strings + the two
// 0x314-byte fort records) and the 7 scalars. Edits live in buffer 2 (+0x18 =
// pszText), the 12 source strings (19 chars max, within the 20-byte dst) in
// buffer 3; every source pointer the function reads is planted, so both sides
// copy the same bytes.
typedef void (__attribute__((thiscall)) *LobbySavedStateSaveFromScreen_t)(void *this_ptr, const void *pScreen);
RE_SELFTEST(0x00518f50, "CMultiplayerLobbySavedState_SaveFromScreen", 300)
{
    uint8_t *this_ptr = (uint8_t *)st.buf(0, 0x1a78);
    st.fill(this_ptr, 0x1a78);
    uint8_t *screen = (uint8_t *)st.buf(1, 0x2dc8);
    st.fill(screen, 0x2dc8);
    uint8_t *edits = (uint8_t *)st.buf(2, 8 * 0x20);
    st.fill(edits, 8 * 0x20);
    char *strs = (char *)st.buf(3, 12 * 32);
    st.fill(strs, 12 * 32);

    for (int k = 0; k < 12; ++k) {
        char *s = strs + k * 32;
        int len = (int)st.range(0, 19);
        s[len] = '\0';
    }

    for (int i = 0; i < 4; ++i) {
        uint8_t *nameEdit = edits + i * 0x20;
        *(char **)(nameEdit + 0x18) = strs + i * 32;
        *(uint32_t *)(screen + 0x1c58 + i * 4) = (uint32_t)(uintptr_t)nameEdit;

        uint8_t *teamEdit = edits + (4 + i) * 0x20;
        *(char **)(teamEdit + 0x18) = strs + (4 + i) * 32;
        *(uint32_t *)(screen + 0x1c68 + i * 4) = (uint32_t)(uintptr_t)teamEdit;

        *(char **)(screen + 0x1c78 + i * 8) = strs + (8 + i) * 32;
    }

    st.call<LobbySavedStateSaveFromScreen_t>(this_ptr, screen);
}

// ---------------------------------------------------------------------------
// T19 (session 309): the two remaining I55 net-state pack/unpack helpers.
// ---------------------------------------------------------------------------

// 0x005183e0: thiscall(slot, SNetLobbyPlayerSlotPacket *out), RET 8 (0x005184a0).
// Zeroes out: REP STOSD x0x20 + STOSW = 0x82 bytes (0x005183e9-0x005183f4). Stores:
// out+5 = low byte of m_anSlotState[slot] (byte read [self+4*slot+0xec] 0x005183fc),
// out+6/+7 = bytes at +0x1c3/+0x1c7 (0x00518406/0x00518410),
// strncpy(out+8, m_apNameEdits[slot](+0x1c58)->pszText(+0x18), 0x13) (0x0051841a-
// 0x00518429), strncpy(out+0x1c, m_apTeamEdits(+0x1c68)->+0x18, 0x1f) (0x0051842e-
// 0x00518442), out+0x3c = byte at +0xc (0x00518447), out+0x3d = byte at +0x10c
// (0x00518456), out+0x3e = m_aCurrentForts[slot].nFortClass (+0x3a8 + 0x314*slot,
// 0x00518468/0x00518475), strncpy(out+0x42, fort+0x204 szClassName, 0x1f) (0x00518478-
// 0x00518480), strncpy(out+0x62, fort+0x104 szFortName, 0x1f) (0x00518488-0x00518495).
// CRT_strncpy = 0x00528220: reads src up to the first NUL or n bytes, zero-pads dst to n.
typedef void (__attribute__((thiscall)) *PackSlotNetState_t)(CMultiplayerSetupScreen *, int32_t,
                                                             SNetLobbyPlayerSlotPacket *);
RE_SELFTEST(0x005183e0, "CMultiplayerSetupScreen_PackPlayerSlotNetState", 300)
{
    CMultiplayerSetupScreen *self = (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.fill(self, sizeof(CMultiplayerSetupScreen));
    SNetLobbyPlayerSlotPacket *out = (SNetLobbyPlayerSlotPacket *)st.buf(1, sizeof(SNetLobbyPlayerSlotPacket) + 2);
    uint8_t *edits = (uint8_t *)st.buf(2, 2 * 0x20);   // two edit objects, pszText at +0x18
    st.fill(edits, 2 * 0x20);
    char *texts = (char *)st.buf(3, 2 * 0x40);         // their text buffers
    st.fill(texts, 2 * 0x40);
    int32_t slot = (int32_t)st.range(0, 3);            // the arrays are 4 entries
    *(char **)(edits + 0x18) = texts;                  // name edit -> text 0
    *(char **)(edits + 0x20 + 0x18) = texts + 0x40;    // team edit -> text 1
    texts[st.range(0, 0x18)] = 0;                      // name copy may see the NUL or the 0x13 cap
    texts[0x3f] = 0;                                   // team copy always terminates in-buffer
    texts[0x7f] = 0;
    self->m_apNameEdits[slot] = (CSingleLineTextEdit *)edits;
    self->m_apTeamEdits[slot] = (CSingleLineTextEdit *)(edits + 0x20);
    // fort strings of the chosen slot: plant NULs so strncpy takes the zero-pad path too
    self->m_aCurrentForts[slot].szFortName[st.range(0, 0x30)] = 0;
    self->m_aCurrentForts[slot].szClassName[st.range(0, 0x30)] = 0;
    st.call<PackSlotNetState_t>(self, slot, out);
}

// 0x00518680: thiscall(slot, const char *data), RET 8 (0x00518745/0x0051875d).
// m_apChatEdits[slot] at +0x1c48. CMultiLineTextEdit_Clear 0x00405200 (thiscall ECX):
// for i = 1..[+0x0c] writes 0 at *(DWORD*)([+0x24] + i*4 - 4) = terminates every line
// string (double deref; the pointer slots stay), then +0x10/+0x14/+0x18 = 0,
// +0x1c = +0x28, +0x20 = +0x2c. Then per line EBP (count [+0x0c] re-read through the
// reload at 0x0051871e each step): *p == 0 -> ppszLines[line] = NULL (0x005186bd-c0);
// else len = bytes up to the first 0x01 or NUL (0x005186cb-0x005186d7), REP MOVSD +
// MOVSB copy len bytes into ppszLines[line] (0x005186d9-0x005186f3), line[len] = 0
// (0x00518706), and only when p[len] != 0 (stop char 0x01) p += len+1 and cnt++ (local
// [ESP+0x10]); a NUL stop leaves p put, so the remaining lines re-copy the last
// segment. Caret +0x14 = cnt-1 when cnt > 0 else 0 (0x0051872f-0x0051874f).
typedef void (__attribute__((thiscall)) *UnpackChat_t)(CMultiplayerSetupScreen *, int32_t, const char *);
RE_SELFTEST(0x00518680, "CMultiplayerSetupScreen_UnpackPlayerChatTextNetState", 400)
{
    CMultiplayerSetupScreen *self = (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.fill(self, sizeof(CMultiplayerSetupScreen));
    CMultiLineTextEdit *chat = (CMultiLineTextEdit *)st.buf(1, sizeof(CMultiLineTextEdit));
    st.fill(chat, sizeof(CMultiLineTextEdit));
    uint8_t *lines = (uint8_t *)st.buf(2, 8 * 4 + 8 * 0x44); // pointer slots + line buffers
    st.fill(lines, 8 * 4 + 8 * 0x44);
    char *data = (char *)st.buf(3, 0x40);
    st.fill(data, 0x40);
    for (int i = 0; i < 8; ++i)                        // every slot points at a 0x44-byte buffer
        ((char **)lines)[i] = (char *)(lines + 8 * 4 + i * 0x44);
    chat->ppszLines = (char **)lines;                  // +0x24
    chat->nLineCount = (int32_t)st.range(0, 6);        // +0x0c; Clear keeps it, loop re-reads it
    data[st.range(0, 0x3e)] = 0;                       // a segment never runs past 0x3e
    int32_t slot = (int32_t)st.range(0, 3);
    self->m_apChatEdits[slot] = chat;
    st.call<UnpackChat_t>(self, slot, data);
}

// ===========================================================================
// M136y session 561: 8 blind mpsetup functions. No hooks run in selftest, so
// EVERY callee (dtors, SetCursorStyle, FM_*, SoundPlayChannel, font/level reads)
// is the 1998 code on both sides - divergence can only come from the function
// under test itself, and any fault inside a 1998 callee pairs identically.
// ===========================================================================
#define ST_MP_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0) // crt_malloc thunk (st_vfs.cpp:393)

// CDirtyRectTracker layout (font.cpp:842-848, ctor/dtor-verified): +00 maxRects,
// +04 counts, +08 srcRects (RECT*[pages]), +0c dstRects. The struct is private to
// font.cpp; mirror it here for the heap fixtures.
typedef struct CDirtyRectTrackerPlain {
    int32_t  maxRects;
    int32_t *counts;
    uint32_t *srcTab;
    uint32_t *dstTab;
} CDirtyRectTrackerPlain;

// Mock-DDraw vtable cells. Gate-proven THIS session: MinGW ddraw.h C++ methods
// (->Release/->Blt/->BltFast) are inline wrappers This->lpVtbl->X(This,...) =
// stdcall with `this` PUSHED - the same shape as the 1998 CALL [vt+slot] sites
// (the first side-dependent itcall twin crashed the rebuild side at case 0).
// So one stdcall stub per slot serves BOTH sides here (unlike msound's dsound
// itcall twins); the vtl arrays still live on the BODY STACK, not in buffers.
// Push-counts from the asm (re-read this session): Release sites PUSH this only
// (0x00510abd, 0x00502f3e) -> RET 4; every Blt site pushes 6 dwords incl. the
// lpBltFx - StepOpenTransition 0x00511a06 PUSH 0 is the fx arg, then
// flags/srcRect/srcSurf/dstRect/this at 0x00511a37..45 -> RET 0x18 (same at
// 0x00511a74, and FormatMissionBriefingSurface 0x005157fc..10 -> MpSurfBlt's
// explicit 6-arg __stdcall cast); BltFast sites 0x00511bba and 0x00503591 push
// 6 (this,x,y,surf,rc,flags) -> RET 0x18.
static int32_t __attribute__((stdcall)) Smp_Release_s(void *self) { (void)self; return 0; }
static int32_t __attribute__((stdcall)) Smp_Blt_fx(void *self, void *a, void *b, void *c, uint32_t d, void *e)
{ (void)self; (void)a; (void)b; (void)c; (void)d; (void)e; return 0; }
// M144-13 width arm: same shape but AL stays 0 while bits 8..31 are non-zero, so the
// caller must test ONLY AL (0x00510cf3 TEST AL,AL; 1998 epilogue 0x00511ac9 XOR AL,AL).
static int32_t __attribute__((stdcall)) Smp_Blt_fx_dirty(void *self, void *a, void *b, void *c, uint32_t d, void *e)
{ (void)self; (void)a; (void)b; (void)c; (void)d; (void)e; return 0x11220000; }
static int32_t __attribute__((stdcall)) Smp_BltFast_s(void *self, int32_t x, int32_t y, void *s, void *rc, uint32_t f)
{ (void)self; (void)x; (void)y; (void)s; (void)rc; (void)f; return 0; }

// CursorGallery object for CursorGallery_SetCursorStyle 0x004e7030 (asm read THIS
// session: with [0x00574be0]==0 it goes 0x004e70c3: style==3->0; reject DX<0 or
// DX>=[gallery]WORD; entry = [gallery+0x18] + DX*0x60; entry+4 must be !=0;
// stores gallery+2=DX, gallery+0x1c=entry, gallery+0xc=[g+4]+2*DX,
// gallery+0x10=[g+8]+2*DX; writes byte [0x005bb404]=1).
static void smp_pin_gallery(uint8_t *gal, uint8_t *ent)
{
    *(volatile uint32_t *)0x00574be0 = 0;              // take the 0x004e70c3 branch
    *(uint16_t *)(gal + 0x00) = 2;                     // style count
    *(uint32_t *)(gal + 0x04) = 40;                    // +0x04/+0x08 addends
    *(uint32_t *)(gal + 0x08) = 60;
    *(uint32_t *)(gal + 0x18) = (uint32_t)(uintptr_t)ent;
    ent[4] = 1; ent[0x64] = 1;                         // entry+4 non-NULL (0x60 stride)
}

// 0x00510970 CMultiplayerSetupScreen_Destruct (thiscall ECX, RET 0; pack asm
// 0x00510970..0x00510ca6 read THIS session). Frees (all via Mem_Free 0x00523220,
// every freed slot NULLed): kick pair +0x2db4 ([0] sub first, 0x00510985-95),
// CDaveArchive_FreeAllLoadedChunks(0x5b7cf8) 1998 no-op on the static archive,
// hit-mask +0x284 (0x005109a7-ba), tracker +0x1c98 (dtor 0x004fec50: walks the
// page byte [0x005b7bd4], frees srcRects[i]/dstRects[i] behind TEST/JZ, then the
// three tables behind TEST/JZ; tables must be non-NULL), dropdown +0x1c9c (dtor
// 0x00518940: commit *target iff hovered < count-1, then free items + array),
// chat/name/team edits +0x1c48/+0x1c58/+0x1c68 (dtors 0x00404cb0 frees lines +
// ppszLines; 0x00405330 frees pszText behind a guard; g_pMouseState_5b9cd4 is
// .bss-zero so the callback-reset arms stay skipped), m_ppDropdownStrings +0x25c
// (4 slots + the array, 0x00510a6f-87/0x00510a97-aa), briefing surface Release
// (CALL [vt+0x08], PUSH this -> RET 4; slot +0x08 = Smp_Release_s both sides -
// the 1998 pushes `this`, the rebuild's class call... mpsetup.cpp:463 does
// ->Release() = itcall no-args: RET 0 with ECX=this. TWIN by st.side.), 41
// CSpriteSurface dtors (0x00502f30: iff +0 surface !=0 CALL [surf.vt+0x08]
// Release then ZEROES +0..+0x38 - buffer-compared), and the 4 team strings via
// FreePointerIfNonNull 0x00508ce0 (thiscall(&slot): free *p + store 0).
// Children are crt_malloc'd (freed by 0x00523220 -> heap-safe); self is st.buf
// (Destruct never frees self). Freed pointers are NULLed -> no heap address
// lands in the compared buffers.
typedef void (__attribute__((thiscall)) *MpDestruct_t)(CMultiplayerSetupScreen *);
RE_SELFTEST(0x00510970, "CMultiplayerSetupScreen_Destruct", 250)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.ignore(0x0056f930, 0x500);                      // SmartHeap stats: per-case heap
    // counters (0x0056f974) drift across a full-suite process; same line as the
    // 0x005110a0/0x00514490 tests above (session 562, session-561 flake at case 133).
    uint8_t *surf = (uint8_t *)st.buf(1, 8);           // briefing surface mock
    uint32_t svt[8];
    svt[2] = (uint32_t)(uintptr_t)&Smp_Release_s;      // +0x08 Release, RET 4 both sides
    *(uint32_t *)surf = (uint32_t)(uintptr_t)svt;      // [surf] = vtable
    // Sprite surfaces (0x00502f30 is a 1998 callee on both sides: PUSH EAX; CALL
    // [vt+0x08] -> stdcall RET 4) share the same cell shape.
    uint8_t *spr2 = (uint8_t *)st.buf(2, 8);
    uint32_t svt2[8];
    svt2[2] = (uint32_t)(uintptr_t)&Smp_Release_s;
    *(uint32_t *)spr2 = (uint32_t)(uintptr_t)svt2;

    if (st.range(0, 2)) {                              // kick pair 0x00510978-95
        uint32_t *kick = (uint32_t *)ST_MP_MALLOC(0x18);
        kick[0] = (st.range(0, 1)) ? (uint32_t)(uintptr_t)ST_MP_MALLOC(0x10) : 0;
        self->m_pKickedDpidArray = kick;
    }
    if (st.range(0, 1))                               // hit mask +0x284
        *(uint32_t *)((uint8_t *)self + 0x284) = (uint32_t)(uintptr_t)ST_MP_MALLOC(8);

    uint32_t pages = st.range(0, 1);                   // g_nDrawPage byte 0x5b7bd4
    *(volatile uint8_t *)0x005b7bd4 = (uint8_t)pages;
    if (st.range(0, 1)) {                              // tracker 0x005109c0-da
        CDirtyRectTrackerPlain *trk = (CDirtyRectTrackerPlain *)ST_MP_MALLOC(0x10);
        trk->counts = (int32_t *)ST_MP_MALLOC(4 * 8);
        trk->srcTab = (uint32_t *)ST_MP_MALLOC(4 * 8);
        trk->dstTab = (uint32_t *)ST_MP_MALLOC(4 * 8);
        for (uint32_t p = 0; p < 2; p++) {             // per-page RECT arrays or 0
            trk->srcTab[p] = (st.range(0, 1)) ? (uint32_t)(uintptr_t)ST_MP_MALLOC(0x10) : 0;
            trk->dstTab[p] = (st.range(0, 1)) ? (uint32_t)(uintptr_t)ST_MP_MALLOC(0x10) : 0;
        }
        self->m_pDirtyRectTracker = trk;
    }
    if (st.range(0, 1)) {                              // dropdown 0x005109e0-fa
        // Dtor 0x00518940 (asm read THIS session): hovered >= count-1 (JGE at
        // 0x00518951) skips straight to the free-tail 0x00518b77 (free items
        // behind TEST/JZ + free+NULL m_ppItems). hovered < count-1: commits
        // *target = hovered (0x0051895a) then the screen chain reads
        // [[0x005b7cec]+0x1d1 (MOVSX slot idx)] etc. - PIN the screen global to
        // self so those reads/writes stay inside the compared buffer; target
        // (&self->unk_00) matches none of the &screen->field special cases
        // (0x00518a64 chain), so the fort-dialog/valley branches never run.
        CMultiplayerDropdownMenu *d = (CMultiplayerDropdownMenu *)ST_MP_MALLOC(sizeof(CMultiplayerDropdownMenu));
        memset(d, 0, sizeof(*d));
        char **items = (char **)ST_MP_MALLOC(4 * 8);
        for (int i = 0; i < 4; i++)
            items[i] = (st.range(0, 1)) ? (char *)ST_MP_MALLOC(4) : 0;
        d->m_ppItems = items;
        d->m_nItemCount = (int32_t)st.range(1, 4);
        d->m_nHoveredIndex = (int32_t)st.range(0, (uint32_t)d->m_nItemCount); // both arms
        self->unk_00 = (int32_t)st.rand();             // *target write target
        d->m_pTargetValue = &self->unk_00;
        self->m_nDropdownSlotIndex = (int8_t)st.range(0, 3);
        *(volatile uint32_t *)0x005b7cec = (uint32_t)(uintptr_t)self;
        self->m_pActiveDropdown = d;
    }
    for (int i = 0; i < 4; i++) {                      // edits 0x00510a19-62
        if (st.range(0, 1)) {
            CMultiLineTextEdit *c = (CMultiLineTextEdit *)ST_MP_MALLOC(sizeof(CMultiLineTextEdit));
            memset(c, 0, sizeof(*c));
            int32_t n = (int32_t)st.range(0, 3);
            c->nLineCount = n;
            char **lines = (char **)ST_MP_MALLOC(4 * 4);
            for (int k = 0; k < 4; k++)
                lines[k] = (st.range(0, 1)) ? (char *)ST_MP_MALLOC(4) : 0;
            c->ppszLines = lines;
            self->m_apChatEdits[i] = c;
        }
        if (st.range(0, 1)) {
            CSingleLineTextEdit *e = (CSingleLineTextEdit *)ST_MP_MALLOC(sizeof(CSingleLineTextEdit));
            memset(e, 0, sizeof(*e));
            e->pszText = (st.range(0, 1)) ? (char *)ST_MP_MALLOC(4) : 0;
            self->m_apNameEdits[i] = e;
        }
        if (st.range(0, 1)) {
            CSingleLineTextEdit *e = (CSingleLineTextEdit *)ST_MP_MALLOC(sizeof(CSingleLineTextEdit));
            memset(e, 0, sizeof(*e));
            e->pszText = (st.range(0, 1)) ? (char *)ST_MP_MALLOC(4) : 0;
            self->m_apTeamEdits[i] = e;
        }
        if (st.range(0, 1))                            // team strings 0x00510c87-9d
            self->m_aTeamStrings[i].pszCurrent = (st.range(0, 1)) ? (char *)ST_MP_MALLOC(4) : 0;
    }
    if (st.range(0, 1)) {                              // dropdown strings 0x00510a65-aa
        char **arr = (char **)ST_MP_MALLOC(4 * 4);
        for (int i = 0; i < 4; i++)
            arr[i] = (st.range(0, 1)) ? (char *)ST_MP_MALLOC(4) : 0;
        self->m_ppDropdownStrings = arr;
    }
    self->m_pBriefingSurface = (st.range(0, 1)) ? (IDirectDrawSurface2 *)surf : NULL;
    if (st.range(0, 3) == 0) {                         // one sprite surface -> Release
        static const int32_t kOff[4] = { 0x1ca8, 0x27ac, 0x29c8, 0x24a0 };
        *(uint32_t *)((uint8_t *)self + kOff[st.range(0, 3)]) = (uint32_t)(uintptr_t)spr2;
    }
    st.call<MpDestruct_t>(self);
}

// 0x00511970 CMultiplayerSetupScreen_StepOpenTransition (thiscall, AL return;
// pack asm read THIS session). __ftol 0x005283d0 truncations of the four float
// edges + clamps into m_rcTransition 0x288: left/top max(0), right/bottom
// min(MOVSX screen W/H words 0x5b75e0/0x5b7834). unk_00++ BEFORE the 0xa test
// (0x005119f4-ff). >=10 finish: rc = full screen, Blt (cell vtl[5]),
// 0x1bc=3, +0x04=0, SetCursorStyle(g_pCursorGallery, 0), AL=1; else Blt then the
// outward float update (FSUB/FADD + FSTP, 0x00511aa2..ad9). BOTH Blt sites push
// SIX dwords - the NULL lpBltFx is pushed FIRST (0x00511a06/0x00511a74, asm
// re-read this session) -> vtable RET 0x18 = the rebuild's 6-arg MinGW ->Blt
// shape: one stub (Smp_Blt_fx) both sides. Floats stay finite (st.range-built).
typedef uint8_t (__attribute__((thiscall)) *MpStepT_t)(CMultiplayerSetupScreen *);
RE_SELFTEST(0x00511970, "CMultiplayerSetupScreen_StepOpenTransition", 300)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    self->m_fStepX_260  = (float)((int32_t)st.range(0, 60) - 30);
    self->m_fStepX2_268 = (float)((int32_t)st.range(0, 60) - 30);
    self->m_fStepY_270  = (float)((int32_t)st.range(0, 60) - 30);
    self->m_fStepY2_278 = (float)((int32_t)st.range(0, 60) - 30);
    self->m_fCurX1_264  = (float)((int32_t)st.range(0, 800) - 60);
    self->m_fCurX2_26c  = (float)((int32_t)st.range(0, 800) - 60);
    self->m_fCurY1_274  = (float)((int32_t)st.range(0, 600) - 60);
    self->m_fCurY2_27c  = (float)((int32_t)st.range(0, 600) - 60);
    self->unk_00 = (int32_t)st.range(0, 15);           // 10..15 -> finish arm
    *(volatile uint16_t *)0x005b75e0 = (uint16_t)st.range(1, 900); // width WORD MOVSX
    *(volatile uint16_t *)0x005b7834 = (uint16_t)st.range(1, 700); // height
    uint8_t *bb = (uint8_t *)st.buf(1, 8);             // mock back buffer
    uint32_t vtl[8];
    memset(vtl, 0, sizeof(vtl));
    vtl[0x14 / 4] = (uint32_t)(uintptr_t)&Smp_Blt_fx;  // 6-arg RET 0x18 both sides
    *(uint32_t *)bb = (uint32_t)(uintptr_t)vtl;
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)bb;  // g_pBackBufferSurf2
    if (st.range(0, 1))                               // src surface arg (stub ignores)
        *(uint32_t *)((uint8_t *)self + 0x1ca8) = (uint32_t)(uintptr_t)bb;
    uint8_t *gal = (uint8_t *)st.buf(2, 0x30);         // finish-path SetCursorStyle
    uint8_t *ent = (uint8_t *)st.buf(3, 0xC0);
    smp_pin_gallery(gal, ent);
    *(volatile uint32_t *)0x005b78dc = (uint32_t)(uintptr_t)gal;
    uint8_t r = st.call<MpStepT_t>(self);
    st.ret((uint32_t)r);
}

// 0x00515630 CMultiplayerSetupScreen_HandleBriefingTextScroll (thiscall, RET 0;
// pack asm read THIS session, 0x00515630..0x005157c5). canUp byte +0x1bf:
// sprite +0x2a80 = &self+0x2a04 (normal arrow); cursor strictly inside
// m_rcBriefingScrollUp 0x348..0x357 (JLE/JGE escapes, globals g_CursorX/Y
// 0x5b7874/0x5b7878): sprite = &self+0x2a40 (hover), SetCursorStyle(gal, 1);
// FM_IsLeftDown 0x004e1730 = ([0x005ee770] & 0x10) else RETURN (0x005156ad);
// FM_GetLeftPress 0x004e1760 = (byte[0x005ee710] & 1), stdcall RET 0xc with 3
// NULL out-params -> SoundPlayChannel(g_SoundMgr 0x5b78c8, 0) iff pressed
// (1998 code: channel 0 on a zero-filled manager - plays or faults, both pair);
// then viewport +0x39c/+0x3a4 both--; iff (bottom-new) < height +0x128
// (JGE 0x005156f8 skips) sprite +0x2a88 = normal-arrow EDI. canDown byte +0x1c1:
// mirror block on m_rcBriefingScrollDown 0x368..0x377, viewport both++,
// iff top(new) > 0 (JLE 0x005157bb) +0x2a80 = normal.
typedef void (__attribute__((thiscall)) *MpScroll_t)(CMultiplayerSetupScreen *);
RE_SELFTEST(0x00515630, "CMultiplayerSetupScreen_HandleBriefingTextScroll", 400)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.ignore(0x0056f930, 0x500);  // SmartHeap stats drift, shared-process -Together (s562)
    self->m_bBriefingCanScrollUp   = (uint8_t)st.range(0, 1);
    self->m_bBriefingCanScrollDown = (uint8_t)st.range(0, 1);
    int x0 = (int)st.range(2, 60), y0 = (int)st.range(2, 60);
    int w = (int)st.range(2, 30), h = (int)st.range(2, 30);
    RECT *up = (RECT *)((uint8_t *)self + 0x348);
    up->left = x0; up->top = y0; up->right = x0 + w; up->bottom = y0 + h;
    RECT *dn = (RECT *)((uint8_t *)self + 0x368);      // disjoint rect below
    dn->left = x0; dn->top = y0 + 100; dn->right = x0 + w; dn->bottom = y0 + 100 + h;
    int cx, cy;
    switch (st.range(0, 3)) {                          // inside-up / inside-down / outside
    case 0: cx = x0 + (int)st.range(1, w); cy = y0 + (int)st.range(1, h); break;
    case 1: cx = x0 + (int)st.range(1, w); cy = y0 + 100 + (int)st.range(1, h); break;
    default: cx = (int)st.range(0, 300); cy = (int)st.range(0, 300); break;
    }
    *(volatile int32_t *)0x005b7874 = cx;
    *(volatile int32_t *)0x005b7878 = cy;
    *(volatile uint8_t *)0x005ee770 = (uint8_t)(st.range(0, 1) ? 0x10 : 0x00); // FM_IsLeftDown
    *(volatile uint8_t *)0x005ee710 = (uint8_t)(st.range(0, 1) ? 0x01 : 0x04); // FM_GetLeftPress
    uint8_t *gal = (uint8_t *)st.buf(1, 0x30);         // hover arms call SetCursorStyle
    uint8_t *ent = (uint8_t *)st.buf(2, 0xC0);
    smp_pin_gallery(gal, ent);
    *(volatile uint32_t *)0x005b78dc = (uint32_t)(uintptr_t)gal;
    uint8_t *snd = (uint8_t *)st.buf(3, 0x200);        // press arm: SoundPlayChannel mgr
    *(volatile uint32_t *)0x005b78c8 = (uint32_t)(uintptr_t)snd;
    self->m_nBriefingTextHeight = (int32_t)st.range(0, 90);
    int32_t vt = (int32_t)st.range(0, 60);
    self->m_rcBriefingViewport.top = vt;
    self->m_rcBriefingViewport.bottom = vt + (int32_t)st.range(0, 60);
    st.call<MpScroll_t>(self);
}

// 0x005157d0 CMultiplayerSetupScreen_FormatMissionBriefingSurface (thiscall,
// RET 0; pack asm read THIS session, 0x005157d0..0x005158a8). ConvertColor1555-
// ToNative16Bit(0x3e0) 0x00500d80 (1998, pure) AND 0xffff -> DDBLTFX on the frame
// (dwSize 0x64 at [ESP+8] pre-set 0x005157dc); surface Blt of m_pBriefingSurface
// +0x1ca0 (CALL [ECX+0x14] after 6 pushes -> RET 0x18; the rebuild's MpSurfBlt
// uses the same explicit stdcall cast -> single twin Smp_Blt_fx both sides),
// fill the whole rcBriefingSurface 0x378 with DDBLT_COLORFILL 0x01000400. Then
// iff m_anValleyMissionCount[m_nValleyIndex 0x34] > 0: rc pushed as the text box,
// id = m_anMissionIds[m_anValleySelectedMission[v]], rec = LEVEL_TBL_56d670 +
// id*0x18 (static table read via [EAX+0x56d670]/[EAX+0x56d674] - id 0 -> rec0=0,
// rec1=0 seen in Ghidra read_memory THIS session), text =
// g_missionTextTable_5b7e3c[rec0][rec1+4]; CFontManager_DrawWrappedTextBox
// (g_pFontManager_5b7e50 = .bss 0 -> faults in the 1998 callee: PAIRED minority),
// height = [g_pFontManager+0x3314]. Else height = rcBriefingSurface.top (0x37c).
// M145-26 (review row t3_s0604): the old body left g_pFontManager_5b7e50 = .bss 0
// and gave the briefing surface only the +0x14 Blt slot, so EVERY count>0 case
// faulted paired inside CFontManager_DrawWrappedTextBox 0x00500370 and the
// 0x0051587e-8b read of [mgr+0x3314] plus the store to m_nBriefingTextHeight (+0x128)
// never ran. Now: smp_pin_sfc_mocks + smp_pin_font (cached record 7) with the
// current-font-object slot [mgr+0x08] pinned to rec7+0x0c (0x00500370 does not
// call SelectAndLoadFont), mgr+0x3314 pinned to a random value V (the callee may
// or may not rewrite it; both engines do the same), and the briefing surface
// vtable serves QI/Release/Blt/BltFast/GetDesc (0x004ffc10's slots per the
// 0x00518de0 note). Text legs (count>0 half of the cases): 0 = NULL text cell
// (CFontManager_WrapStringIntoLines 0x00500730 returns NULL at once -> no draw),
// 1..6 = the EMPTY string (one allocated line, its width 0, the
// 0x005004c2 extent test `bottom < top + 0` is false so 0x004ffc10 runs on an
// empty line -> no glyph calls, then the free tail 0x00500502-36 runs), 7 = "x"
// (the per-glyph BltFast chain: faults IDENTICALLY if a slot is missing, kept a
// minority). The box height is >= the fixture line height so
// WrapStringIntoLines' `height / lineH` never divides by 0 and gives >= 1 line.
typedef void (__attribute__((thiscall)) *MpFmt_t)(CMultiplayerSetupScreen *);
RE_SELFTEST(0x005157d0, "CMultiplayerSetupScreen_FormatMissionBriefingSurface", 160)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.ignore(0x0056f930, 0x500);  // SmartHeap stats drift, shared-process -Together (s562)
    uint8_t *bs = (uint8_t *)st.buf(1, 8);             // briefing surface mock
    uint32_t vtl[0x60 / 4];                           // needs the +0x58 GetDesc slot
    memset(vtl, 0, sizeof(vtl));
    vtl[0x00 / 4] = (uint32_t)(uintptr_t)&Smp2_QI;
    vtl[0x08 / 4] = (uint32_t)(uintptr_t)&Smp_Release_s;
    vtl[0x14 / 4] = (uint32_t)(uintptr_t)&Smp_Blt_fx;
    vtl[0x1c / 4] = (uint32_t)(uintptr_t)&Smp_BltFast_s;
    vtl[0x58 / 4] = (uint32_t)(uintptr_t)&Smp2_GetDesc;
    *(uint32_t *)bs = (uint32_t)(uintptr_t)vtl;
    self->m_pBriefingSurface = (IDirectDrawSurface2 *)bs;
    uint8_t *mgr = (uint8_t *)st.buf(4, 0x3320);
    uint8_t *mock = (uint8_t *)st.buf(5, 0x100);
    smp_pin_sfc_mocks(mock);
    smp_pin_font(mgr, st);
    *(uint32_t *)(mgr + 0x08) = (uint32_t)(uintptr_t)(mgr + 7 * 0x220 + 0x0c);
    int lineH = (int)(int8_t)mgr[7 * 0x220 + 0x229];
    *(uint32_t *)(mgr + 0x3314) = st.range(0, 999);   // the +0x128 source
    self->m_rcBriefingSurface.left   = (int32_t)st.range(0, 40);
    self->m_rcBriefingSurface.top    = (int32_t)st.range(0, 40);
    self->m_rcBriefingSurface.right  = self->m_rcBriefingSurface.left + (int32_t)st.range(8, 60);
    self->m_rcBriefingSurface.bottom = self->m_rcBriefingSurface.top
                                     + (int32_t)st.range(lineH, 200);
    int32_t v = (int32_t)st.range(0, 2);
    self->m_nValleyIndex = v;
    uint32_t r = st.range(0, 1);                       // 1/2 -> count>0
    self->m_anValleyMissionCount[v] = (r == 0) ? (int32_t)st.range(1, 3) : 0;
    int32_t sel = (int32_t)st.range(0, 3);
    self->m_anValleySelectedMission[v] = sel;
    self->m_anMissionIds[sel] = (r == 0 && st.range(0, 1)) ? 3 : 0; // id 0/3 in LEVEL_TBL
    uint32_t leg = st.range(0, 7);
    uint8_t *rows = (uint8_t *)st.buf(2, 0x40);        // g_missionTextTable row list
    uint8_t *row0 = (uint8_t *)st.buf(3, 0x40);
    for (int i = 0; i < 16; i++)
        *(uint32_t *)(rows + i * 4) = (uint32_t)(uintptr_t)row0;
    uint32_t txt = (leg == 0) ? 0u : (uint32_t)(uintptr_t)(row0 + 0x20);
    *(uint32_t *)(row0 + 0x10) = txt;                  // id0: [row+4*4]
    *(uint32_t *)(row0 + 0x18) = txt;                  // id3: rec1=2 -> +6*4
    row0[0x20] = (leg == 7) ? 'x' : 0;                 // NULL / empty / one-char text
    row0[0x21] = 0;
    *(volatile uint32_t *)0x005b7e3c = (uint32_t)(uintptr_t)rows;
    st.call<MpFmt_t>(self);
}

// 0x00511af0 CMultiplayerSetupScreen_RenderBackgroundAndPlayerBanners (thiscall,
// RET 0; pack asm read THIS session, 0x00511af0..0x00511be8). RestoreDirtyRects
// (1998 0x004fee80: ECX tracker, PUSH page byte [0x5bc4d4], PUSH [self+0x1ca8]
// surface, RET 8; count = counts[page]: 0 -> clear only) then iff
// self+0x04 < (int8)[0x5b7bd4] (JL 0x00511b24) OR [0x5b9a18] != 0:
// BlitTransparentTo(spr(0x1ca8), bb) 0x00503550 (1998: iff sprite+0 != 0 and
// byte [0x5b7fe4]==0 -> bb.vt+0x1c CALL with this,x=spr+4,y=spr+8,surface,rc=
// spr+0x14,0x11 -> stdcall 6 = RET 0x18; sprite+0==0 -> no-op RET 4). +0x04++.
// 4-slot loop: iff SP byte 0x1d0==0 && i!=0 && occupied byte[0x1c3+i]: blit
// spr(0x22c0)+i. iff slotState self+0xec+4i in {0,2} (0x00511b81-8e): team =
// self+0xc+4i, banner = spr(0x27ac)+team*0x3c, direct bb->BltFast(left,top at
// banner dst RECT 0x298+0x10i, surface=banner+0, rc=banner+0x14, 0x10)
// CALL [EDX+0x1c] (6 pushes -> RET 0x18).
// Cell shape (re-checked in the asm THIS session): the 1998 direct banner BltFast
// (0x00511bba: 6 pushes -> RET 0x18), the 1998 CALL [ESI+0x1c] inside
// BlitTransparentTo (0x00503592: 6 pushes -> RET 0x18) and the rebuild's MinGW
// ->BltFast wrapper are ALL the 6-arg stdcall shape -> ONE stub for both sides
// (this whole subsystem runs stdcall-with-this-pushed, unlike msound's dsound
// C++ itcall calls). Sprites with surface cell 0 make BlitTransparentTo no-op
// (JZ at 0x00503558 -> RET 4), the armed ones run identically on both sides.
typedef void (__attribute__((thiscall)) *MpBanner_t)(CMultiplayerSetupScreen *);
RE_SELFTEST(0x00511af0, "CMultiplayerSetupScreen_RenderBackgroundAndPlayerBanners", 300)
{
    CMultiplayerSetupScreen *self = (CMultiplayerSetupScreen *)st.buf(0, 0x2a90);
    st.ignore(0x0056f930, 0x500);  // SmartHeap stats drift, shared-process -Together (s562)
    CDirtyRectTrackerPlain *trk = (CDirtyRectTrackerPlain *)st.buf(1, 0x10);
    int32_t *counts = (int32_t *)st.buf(2, 8);          // 2 pages
    // count != 0 with srcRects[page] = 0 faults inside 1998 Restore (PAIRED
    // minority; the DEC/TEST guard only skips count == 0): 1/8 of cases.
    counts[0] = (st.range(0, 7) == 0) ? (int32_t)st.range(1, 3) : 0;
    counts[1] = 0;                                     // page-1 restore stays clean
    trk->counts = counts;                               // src/dst tabs stay 0 (count 0 path)
    self->m_pDirtyRectTracker = trk;
    *(volatile uint8_t *)0x005bc4d4 = (uint8_t)st.range(0, 1);  // blit page
    *(volatile uint8_t *)0x005b7bd4 = (uint8_t)st.range(0, 3);  // draw page
    *(volatile uint8_t *)0x005b7fe4 = 0;                        // hardware path
    self->m_nNeedsRefresh = (int32_t)st.range(0, 4);
    *(volatile uint32_t *)0x005b9a18 = (st.range(0, 1)) ? (uint32_t)(uintptr_t)&self->unk_00 : 0;
    uint8_t *bb = (uint8_t *)st.buf(3, 8);              // mock back buffer
    uint32_t vtl[8];
    memset(vtl, 0, sizeof(vtl));
    uint32_t spr = (uint32_t)(uintptr_t)st.buf(4, 4);   // sprite surface cell value
    self->m_bIsSinglePlayer = (uint8_t)st.range(0, 1);
    for (int i = 0; i < 4; i++) {                       // slot loop inputs
        self->m_abSlotOccupied[i] = (uint8_t)st.range(0, 1);
        static const int kStates[3] = { 0, 1, 2 };
        self->m_anSlotState[i] = kStates[st.range(0, 2)];
        self->m_anTeamIndex[i] = (int32_t)st.range(0, 3);
        self->m_arcTeamBanner[i].left = (int32_t)st.range(0, 300);
        self->m_arcTeamBanner[i].top = (int32_t)st.range(0, 200);
    }
    vtl[0x1c / 4] = (uint32_t)(uintptr_t)&Smp_BltFast_s;  // 6-arg RET 0x18 both sides
    *(uint32_t *)bb = (uint32_t)(uintptr_t)vtl;
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)bb;
    if (st.range(0, 1))                                  // blit-path surfaces
        *(uint32_t *)((uint8_t *)self + 0x1ca8) = spr;
    for (int i = 0; i < 4; i++)
        if (st.range(0, 1))
            *(uint32_t *)((uint8_t *)self + 0x22c0 + i * 0x3c) = spr;
    for (int i = 0; i < 4; i++)                          // banner surfaces
        if (st.range(0, 1))
            *(uint32_t *)((uint8_t *)self + 0x27ac + i * 0x3c) = spr;
    st.call<MpBanner_t>(self);
}

// 0x00510cb0 CMultiplayerSetupScreen_UpdateAndRender (thiscall, RET 0; pack asm
// read THIS session, 0x00510cb0..0x00511084): MOVSX byte +0x1bc, CMP 4 / JA ->
// ret = the clean default arm; jump table 0x00511088.
// state 2 (majority, CLEAN both sides): CALL StepOpenTransition (1998 code on
// side 0; side 1 RE_FUNC -> the SAME 1998 code) -> needs the mock bb cell
// vtl[5] cell: UpdateAndRender itself never calls Blt (both sides reach it only
// through the 1998 StepOpenTransition, since selftest installs no hooks and the
// rebuild's RE_FUNC(0x00511970) call lands on 1998 code) -> the 6-arg stdcall
// Smp_Blt_fx serves every caller. Then 0x1bc->3 iff AL=1; SP byte pinned 1
// -> InitNetworkSyncAndCallbacks skipped (0x00510d08 JNZ).
// state >4 (10%, CLEAN: pure return). state 0 (20%): Tooltip_DestroyHover +
// CMultiplayerLobbySavedState_SaveFromScreen 1998 (saved-state pinned; its deep
// copies may fault -> paired), then 0x1bc=1 + menu-bg store + Reset/Render
// (paired faults on the unset mock cells are fine); SP=1 skips the whole net
// block; g_mainMenuSel 0x5bd504 -> 0 (0x00511073). state 4 (10%): our 4-chat-edit
// heap teardown (0x00510e12-2e), 0x1bc=0, [g_pMenuBg+4]=0, Reset/Render 1998.
// state 1 (10%): InitializeControlsAndPlayers 1998 cascade (paired).
// Fault arms stay < half of the cases (60% clean).
typedef void (__attribute__((thiscall)) *MpUpdate_t)(CMultiplayerSetupScreen *);
RE_SELFTEST(0x00510cb0, "CMultiplayerSetupScreen_UpdateAndRender", 300)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.ignore(0x0056f930, 0x500);  // SmartHeap stats drift, shared-process -Together (s562:
    // case 270 fault pair tripped on the heap-stats counter 0x0056f974, not on game state)
    uint32_t r = st.range(0, 9);                       // 0-4 state 2, 5 >4,
    if (r <= 4) self->m_uExitSubState = 2;             // 6-7 state 0, 8 state 3, 9 state 4
    else if (r == 5) self->m_uExitSubState = (uint8_t)st.range(5, 200);
    else if (r <= 7) self->m_uExitSubState = 0;
    else self->m_uExitSubState = (uint8_t)(r - 5);     // 3 and 4
    self->m_bIsSinglePlayer = 1;                       // skips every net block
    // state-2 inputs (also harmless in the other arms):
    self->m_fStepX_260  = (float)((int32_t)st.range(0, 60) - 30);
    self->m_fStepX2_268 = (float)((int32_t)st.range(0, 60) - 30);
    self->m_fStepY_270  = (float)((int32_t)st.range(0, 60) - 30);
    self->m_fStepY2_278 = (float)((int32_t)st.range(0, 60) - 30);
    self->m_fCurX1_264  = (float)((int32_t)st.range(0, 800) - 60);
    self->m_fCurX2_26c  = (float)((int32_t)st.range(0, 800) - 60);
    self->m_fCurY1_274  = (float)((int32_t)st.range(0, 600) - 60);
    self->m_fCurY2_27c  = (float)((int32_t)st.range(0, 600) - 60);
    self->unk_00 = (int32_t)st.range(0, 15);
    *(volatile uint16_t *)0x005b75e0 = (uint16_t)st.range(1, 900);
    *(volatile uint16_t *)0x005b7834 = (uint16_t)st.range(1, 700);
    uint8_t *bb = (uint8_t *)st.buf(1, 8);             // mock back buffer
    uint32_t vtl[8];
    memset(vtl, 0, sizeof(vtl));
    vtl[0x14 / 4] = (uint32_t)(uintptr_t)&Smp_Blt_fx;  // 6-arg stdcall RET 0x18
    if (r == 4)
        vtl[0x14 / 4] = (uint32_t)(uintptr_t)&Smp_Blt_fx_dirty;  // M144-13: state 2 with
        // dirty upper EAX from the Blt stub (AL=0 normal-path): the 1998 UpdateAndRender
        // tests AL only (0x00510cf3); a C++ `int` return would take the finish branch
        // and write +0x1bc=3 the ORIGINAL side does not (the 536-macro fix). Both sides
        // still RET with the identical raw EAX (test al,al leaves it; the finish arm
        // runs 1998 StepOpenTransition bytes on both sides, so EAX matches too).
    *(uint32_t *)bb = (uint32_t)(uintptr_t)vtl;
    *(volatile uint32_t *)0x005fe230 = (uint32_t)(uintptr_t)bb;
    uint8_t *gal = (uint8_t *)st.buf(2, 0x30);         // StepOpenTransition finish
    uint8_t *ent = (uint8_t *)st.buf(3, 0xC0);
    smp_pin_gallery(gal, ent);
    *(volatile uint32_t *)0x005b78dc = (uint32_t)(uintptr_t)gal;
    uint8_t *menubg = (uint8_t *)st.buf(4, 0x40);      // g_pMenuBg_5bc4ac
    *(volatile uint32_t *)0x005bc4ac = (uint32_t)(uintptr_t)menubg;
    uint8_t *saved = (uint8_t *)st.buf(5, 0x1000);     // g_pLobbySavedState_5b7e44
    *(volatile uint32_t *)0x005b7e44 = (uint32_t)(uintptr_t)saved;
    *(volatile uint32_t *)0x005b7cec = (uint32_t)(uintptr_t)self; // screen self-pointer
    if (self->m_uExitSubState == 4)                    // chat-edit teardown arm
        for (int i = 0; i < 4; i++)
            if (st.range(0, 1)) {
                CMultiLineTextEdit *c = (CMultiLineTextEdit *)ST_MP_MALLOC(sizeof(CMultiLineTextEdit));
                memset(c, 0, sizeof(*c));
                c->nLineCount = (int32_t)st.range(0, 2);
                char **lines = (char **)ST_MP_MALLOC(16);
                for (int k = 0; k < 4; k++)
                    lines[k] = (st.range(0, 1)) ? (char *)ST_MP_MALLOC(4) : 0;
                c->ppszLines = lines;
                self->m_apChatEdits[i] = c;
            }
    st.call<MpUpdate_t>(self);
}

// Concrete skips for the two Construct-sized monsters of this chunk (the asm was
// read in full this session; every reason below is visible in the pack listing):
//
// RE_SELFTEST_SKIP(0x0050ff50): CMultiplayerSetupScreen_Construct needs the
// whole un-hooked asset pipeline to return: File_ResolveAssetPath 0x004d3f90 +
// CDaveArchive_OpenAndReadDirectory 0x004fd830 open CFD\SETUP.DVA by real
// fopen/CRT stdio (selftest runs with no game init: the archive global
// 0x005b7cf8 stays empty), then 57 SpriteSheet_Load3 0x00502f80 calls,
// Load8BitMaskImageFromArchive 0x00500e80, CFontManager_SelectAndLoadFont
// 0x004ff140 on g_pFontManager_5b7e50 (.bss 0 -> the MOVSX font-byte read at
// 0x00510850 faults on EVERY case) and QuickSurfaceCreate 0x00500bc0 (DDraw,
// no device in selftest). All-fault = BAD; mocking the font-manager record tree
// + a DDraw device chain is out of scope for this batch.
//
// RE_SELFTEST_SKIP(0x005158b0): CMultiplayerSetupScreen_ValidateAndLaunchGame -
// every validation failure exit calls ShowOkModalDialog 0x004fd390 (a modal
// GetMessage loop; with no window/CRT init it hangs the selftest process), and
// the success paths run CopyPlayerFortFileToTempCFF 0x00516500 (real file IO),
// the net session lock/transfer block (g_NetSession_574644 = .bss 0 skips it but
// then CGameStatsScreen_Constructor 0x005194d0 + pPlayers/pTeams +0x28/+0x34
// writes fault at 0x00515ba0 on the 1998 callee's NULL inner pointers) and
// NetConfig_SavePlayerNameToRegistry 0x0041cb50 (registry writes). Not testable
// without a live net/file environment.

// ===========================================================================
// M136x session 562 chunk 2 (0x00516500..0x00517a80): 3 armed, 5 concrete
// skips (bottom). SetText/scan/Construct probes read THIS session.
// ===========================================================================

// CSingleLineTextEdit_SetText 0x004058a0 (asm THIS session, 50 bytes, RET 4):
// clears edit+0x0c, writes NUL byte at [edit+0x18] (NON-NULL required, no gate),
// then CALL [edit->vtable+0x00] per source char (thiscall ECX=edit, one PUSH,
// RET 4 - the real AddChar). A no-op stub keeps the text "" after every SetText,
// so every ReplaceHeapString tail in these functions copies exactly 1 byte.
static void __attribute__((thiscall)) MpEdAddChar_stub(void *self, int32_t ch)
{ (void)self; (void)ch; }

static void smp_edit_mock(uint8_t *ed, uint32_t *vtl, void *txtbuf)
{
    *(uint32_t *)ed        = (uint32_t)(uintptr_t)vtl;  // vtable, slot 0 = AddChar
    *(uint32_t *)(ed + 0x18) = (uint32_t)(uintptr_t)txtbuf; // pszText
    *(uint32_t *)(ed + 0x0c) = 0;
}

// 0x00517430 CMultiplayerSetupScreen_ResetPlayerSlotToDefault (thiscall, RET 4;
// pack asm 0x00517430..0x0051752c read THIS session). occupied byte +0x1c3+slot =
// 0 iff slot!=0 && singlePlayer(+0x1d0)==0 (0x0051743c-52) else 1; ready +0x1c7
// = 0 (0x0051745a); name-edit SetText(...,0x56ee24) iff !singlePlayer && slot!=0
// (0x00517462-7c); team-edit SetText(...,[+0x1d4+4*slot]) always (0x00517481-90);
// ReplaceHeapString inline (0x00517495-f8): free(+0x1c78+8*slot) behind TEST/JZ
// then store 0, malloc(strlen([teamEdit+0x18])+1) = 1 (stub keeps ""), store,
// copy; currentForts(+0x3a8+788*slot) = defaultForts(+0xff8+788*slot) 0xc5
// dwords (0x00517507-1b); m_anLastSlotState(+0xfc+4*slot) = -1 (0x0051751e).
typedef void (__attribute__((thiscall)) *MpResetSlot_t)(CMultiplayerSetupScreen *, int32_t);
RE_SELFTEST(0x00517430, "CMultiplayerSetupScreen_ResetPlayerSlotToDefault", 250)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    uint8_t *sb = (uint8_t *)self;
    st.fill(self, sizeof(CMultiplayerSetupScreen));
    uint8_t *nameEd = (uint8_t *)st.buf(1, 0x30);
    uint8_t *teamEd = (uint8_t *)st.buf(2, 0x30);
    char *txt = (char *)st.buf(3, 0x20);
    st.fill(txt, 0x20);
    uint32_t nvtl[4], tvtl[4];
    nvtl[0] = tvtl[0] = (uint32_t)(uintptr_t)&MpEdAddChar_stub;
    smp_edit_mock(nameEd, nvtl, txt);
    smp_edit_mock(teamEd, tvtl, txt);
    for (int i = 0; i < 4; i++) {
        self->m_apNameEdits[i] = (CSingleLineTextEdit *)nameEd;
        self->m_apTeamEdits[i] = (CSingleLineTextEdit *)teamEd;
        *(uint32_t *)(sb + 0x1d4 + 4 * i) =
            (st.range(0, 2) == 0) ? 0x574bf8u            // ADDR_EmptyStr
            : (st.range(0, 1) ? 0x56ee24u : 0x56efb0u);  // "..." / "CUSTOM FORT"
        self->m_aTeamStrings[i].pszCurrent =
            st.range(0, 1) ? (char *)ST_MP_MALLOC(4) : 0;
    }
    sb[0x1d0] = (uint8_t)st.range(0, 1);                 // m_bIsSinglePlayer
    st.ignore(0x0056f930, 0x500);                        // SmartHeap stats (free/malloc)
    st.call<MpResetSlot_t>(self, (int32_t)st.range(0, 3));
}

// 0x00516790 CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts (thiscall,
// RET 4; pack asm 0x00516790.. + tail 0x0051717f-0x005171c0 read THIS session).
// TESTED ARM: m_anValleyMissionCount(+0x74+[+0x34]*4) == 0 -> 0x005167a5 falls
// through to the no-mission path: levels +0xdc/0xe0/0xe4 + game mode +0x2c = 0,
// team count +0x1b8 = 4, then per slot 0..3 (0x005167d0-940): slot state pair
// +0xec/+0xfc (+0x1c3/+0x1cb occupied/locked bytes) per singlePlayer(+0x1d0);
// name-edit SetText 0x56ee30/0x56ee24; default fort entry (stride 0x314 off
// +0xff8): nFortClass(+0)=6, szFortName(+0x104) strcpy from [[0x005ba2e8]+0x3c]
// [1] (misc labels), szFilePath(+0x04)[0]=0; team index +0xc = slot; default
// team name +0x1d4 = [[0x005ba2e8]+0xc][slot]; team-edit SetText + inline
// ReplaceHeapString (free +0x1c78+8*i behind TEST/JZ, malloc+copy of the
// team-edit pszText - always 1 byte with the stub). Tail 0x00517190: if
// m_anFortSelectionType(+0x10c+4*i)==0 copy default->current fort 0xc5 dwords,
// m_nNeedsRefresh(+0x04)=0. The mission/VM branch (count!=0 -> CScriptVM,
// File_ResolveAssetPath 0x004d3f90, VFS fort-file reads) is NOT covered: it
// needs the loaded-mission fixture (see the 0x00516690 skip below).
typedef void (__attribute__((thiscall)) *MpInitMission_t)(CMultiplayerSetupScreen *, int32_t);
RE_SELFTEST(0x00516790, "CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts", 400)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    uint8_t *sb = (uint8_t *)self;
    st.fill(self, sizeof(CMultiplayerSetupScreen));
    uint8_t *nameEd = (uint8_t *)st.buf(1, 0x30);
    uint8_t *teamEd = (uint8_t *)st.buf(2, 0x30);
    char *txt = (char *)st.buf(3, 0x20);
    st.fill(txt, 0x20);
    uint8_t *mpObj = (uint8_t *)st.buf(4, 0x48);       // MpStrings object 0x005ba2e8
    uint32_t *arrs = (uint32_t *)st.buf(5, 0x30);      // team names[4] + misc[8]
    uint32_t nvtl[4], tvtl[4];
    nvtl[0] = tvtl[0] = (uint32_t)(uintptr_t)&MpEdAddChar_stub;
    smp_edit_mock(nameEd, nvtl, txt);
    smp_edit_mock(teamEd, tvtl, txt);
    static const uint32_t kTeam[4] = { 0x56ee24u, 0x56ef9cu, 0x56ef94u, 0x574bf8u };
    for (int i = 0; i < 4; i++) {
        self->m_apNameEdits[i] = (CSingleLineTextEdit *)nameEd;
        self->m_apTeamEdits[i] = (CSingleLineTextEdit *)teamEd;
        self->m_aTeamStrings[i].pszCurrent =
            st.range(0, 1) ? (char *)ST_MP_MALLOC(4) : 0;
        arrs[i] = kTeam[i];
        arrs[4 + i] = 0x574bf8u;
    }
    arrs[4 + 1] = 0x56efb0u;                          // misc labels[1] "CUSTOM FORT"
    *(uint32_t *)(mpObj + 0x0c) = (uint32_t)(uintptr_t)arrs;        // team names
    *(uint32_t *)(mpObj + 0x3c) = (uint32_t)(uintptr_t)(arrs + 4);  // misc labels
    *(volatile uint32_t *)0x005ba2e8 = (uint32_t)(uintptr_t)mpObj;
    int vi = (int)st.range(0, 3);
    *(uint32_t *)(sb + 0x34) = (uint32_t)vi;          // m_nValleyIndex
    for (int i = 0; i < 4; i++)
        *(uint32_t *)(sb + 0x74 + 4 * i) = 0;         // force the no-mission branch
    sb[0x1d0] = (uint8_t)st.range(0, 1);              // m_bIsSinglePlayer
    st.ignore(0x0056f930, 0x500);                     // SmartHeap stats
    st.call<MpInitMission_t>(self, (int32_t)st.range(0, 5));
}

// 0x00517370 CMultiplayerSetupScreen_SelectRandomCustomFortForPlayer (thiscall,
// RET 4; pack asm 0x00517370..0x00517424 read THIS session). ScanDirectoryAnd-
// BuildSortedFileList 0x004f3090 (fastcall ECX="forts\Random\" 0x0056efbc,
// EDX=".for" 0x005678c0, outCount; menu_widgets.h:523: it copes with
// _findfirst==-1 -> count 0, NULL list). The selftest harness runs strat.exe
// with -WorkingDirectory <private run dir> (tools/test/selftest.ps1:123) which
// holds no forts\Random\ -> count==0 on both engines, so the Crt_Rand/scan-walk
// block (0x005173ad-0x005173f6) never runs and the ORIGINAL-BUG tail
// 0x005173ff executes: fallbackIdx = totalCount = 0 (XOR EDX,EDX + JLE keep),
// currentForts[0] = defaultForts[0] (0xc5 MOVSD) regardless of arg playerSlot.
// M145-27 (row t3_s0606): the count>0 arms are ARMED with a real, controlled
// search directory in the private run dir (selftest.ps1:123 -WorkingDirectory):
// the body creates "forts\Random\" + "sub\" + "a.for"/"b.for" (fixed bytes,
// fixed SetFileTime -> the +0x304 sortKey = fd.timeWrite is identical for both
// engines) or deletes them per case arm, so the 1998 scan 0x004f3090 (menu.cpp
// rebuild; in-image CRT _findfirst/_findnext - st_vfs.cpp:2226 shows in-image
// fopen 0x00529f40 works in the child) sees identical state on both sides.
// g_pFileManager_5eaec0 is pinned to a MOCK manager: 0x004f2de0's file arm
// VFS_Open (0x4f2f49 loads the global; 0x004dbcf0 CALL [mgr->vtable+0x14],
// 4 pushes RET 0x10 -> thiscall stub) returns one shared mock CVirtualFile;
// the magic Read vt+0x20 (buf,4,1 RET 0xC, 0x4f2fb6): file #1 magic 1.2f
// -> 0x36 record classId rec[0x11] = 10, file #2 magic 0.0f -> 0x98 record
// classId rec[0x18] = -5 (both arms of the x87 compare at 0x4f2fc6,
// menu.cpp:5751-5772); both classIds are outside [0,5] -> className[0]=0, the
// g_ScrubStringTable0 lookup stays untouched. The dirs (".." survives the
// ".\" skip, "sub\") get classId -2 from 0x004f2de0's dir arm (0x4f2f16).
// VFS_CloseFile (0x4f306e) runs clean on mgr+0x08 = 0 (no Mem_Alloc iterator
// node lands anywhere). List: [..(-2), sub(-2), b.for(-5), a.for(10)] ->
// totalCount 4, validCount 2, Crt_Rand()%2 (0x005173ad) selects b.for or
// a.for after the leading -2 skip (0x005173b5); the 0xc5 MOVSD copy lands in
// the compared st.buf, so the heap-valued pPrev/pNext cells (+0x308/+0x30c,
// FortListEntry layout menu_widgets.h:315-316) are nulled after the call on
// BOTH sides (record-then-null). Arm 1 = dirs only -> validCount 0 ->
// fallbackIdx = totalCount = 2 (the ORIGINAL-BUG tail 0x005173ff with a
// NONZERO index); arm 0 = no Random dir at all -> totalCount 0, the old
// XOR-EDX-keep fallback.
static int s_frReads;
static int32_t __attribute__((thiscall)) s_fr_dtor(void *self, int32_t flag)
{ (void)self; (void)flag; return 0; }                       // RET 4
static int32_t __attribute__((thiscall)) s_fr_read(void *self, void *buf,
                                                   uint32_t size, uint32_t cnt)
{
    (void)self;
    uint8_t *p = (uint8_t *)buf;
    for (uint32_t k = 0; k < size; k++) p[k] = 0;
    if (size == 4)                                          // magic read 0x4f2fb6
        *(uint32_t *)buf = (s_frReads == 0) ? 0x3F99999Au : 0u;  // 1.2f / 0.0f
    else if (size == 0x36)
        p[0x11] = 10;                                       // classId (0x4f300f MOVSX)
    else if (size == 0x98)
        p[0x18] = (uint8_t)0xFB;                            // classId (0x4f3007 -> -5)
    s_frReads++;
    return (int32_t)cnt;                                    // RET 0xC
}
static void *s_frFileVt[9];      // +0x00 dtor, +0x20 read
static void *s_frFile[2];
static void *s_frMgrVt[6];       // index 5 = +0x14 open
static void *s_frOpenVt[4];      // index 3 = +0xc registration
static uint32_t s_frMgr[6];      // manager object: [0] vtbl, [4] openFiles vtbl, [8]/[c]/[10] = 0
static void *__attribute__((thiscall)) s_fr_open(void *self, void *p1, const char *p2,
                                                 const char *p3, uint32_t p4)
{ (void)self; (void)p1; (void)p2; (void)p3; (void)p4; return s_frFile; }
static int32_t __attribute__((thiscall)) s_fr_reg(void *self, void **slot)
{ (void)self; (void)slot; return 0; }                       // RET 4
static void s_fr_put4(char *path, const char *content)
{
    HANDLE hf = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, 0);
    if (hf != (HANDLE)(intptr_t)-1) {
        FILETIME ft; ft.dwLowDateTime = 0x12345678u; ft.dwHighDateTime = 0x01D00000u;
        DWORD wr = 0;
        WriteFile(hf, content, 4, &wr, 0);
        SetFileTime(hf, 0, 0, &ft);                         // fixed timeWrite (+0x304)
        CloseHandle(hf);
    }
}
typedef void (__attribute__((thiscall)) *MpPickRand_t)(CMultiplayerSetupScreen *, int32_t);
RE_SELFTEST(0x00517370, "CMultiplayerSetupScreen_SelectRandomCustomFortForPlayer", 100)
{
    st.ignore(0x0056f920, 0x400);       // scan nodes are leaked: SmartHeap churn (Q52)
    s_frFileVt[0] = (void *)&s_fr_dtor;
    s_frFileVt[8] = (void *)&s_fr_read;
    s_frFile[0] = (void *)(uintptr_t)s_frFileVt;
    s_frFile[1] = 0;
    s_frMgrVt[5] = (void *)&s_fr_open;
    s_frOpenVt[3] = (void *)&s_fr_reg;
    s_frMgr[0] = (uint32_t)(uintptr_t)s_frMgrVt;
    s_frMgr[1] = (uint32_t)(uintptr_t)s_frOpenVt;
    s_frMgr[2] = s_frMgr[3] = s_frMgr[4] = s_frMgr[5] = 0;
    s_frReads = 0;
    for (uint32_t la = 0x005e94d8u; la < 0x005e94e8u; la += 4)
        *(volatile uint32_t *)(uintptr_t)la = 0;            // notify: no listeners
    *(volatile uint32_t *)(uintptr_t)0x005eaec0u = (uint32_t)(uintptr_t)&s_frMgr[0];
    int arm = (int)st.range(0, 2);
    CreateDirectoryA("forts", 0);
    if (arm == 0) {
        DeleteFileA("forts\\Random\\a.for");
        DeleteFileA("forts\\Random\\b.for");
        RemoveDirectoryA("forts\\Random\\sub");
        RemoveDirectoryA("forts\\Random");
    } else {
        CreateDirectoryA("forts\\Random", 0);
        CreateDirectoryA("forts\\Random\\sub", 0);
        if (arm == 1) {
            DeleteFileA("forts\\Random\\a.for");
            DeleteFileA("forts\\Random\\b.for");
        } else {
            s_fr_put4("forts\\Random\\a.for", "F1\1");
            s_fr_put4("forts\\Random\\b.for", "F2\1");
        }
    }
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.fill(self, sizeof(CMultiplayerSetupScreen));
    int32_t slot = (int32_t)st.range(0, 3);
    st.call<MpPickRand_t>(self, slot);
    if (arm == 2) {
        uint8_t *dst = (uint8_t *)self + 0x3a8 + slot * 0x314;
        *(uint32_t *)(dst + 0x308) = 0;   // pPrev/pNext: side-local heap addresses
        *(uint32_t *)(dst + 0x30c) = 0;
    }
    // Teardown (runs on BOTH sides after their call; the next side's body
    // re-establishes the state its arm needs): leave the run dir clean so no
    // other test can be influenced by a leftover "forts\Random" fixture.
    DeleteFileA("forts\\Random\\a.for");
    DeleteFileA("forts\\Random\\b.for");
    RemoveDirectoryA("forts\\Random\\sub");
    RemoveDirectoryA("forts\\Random");
    RemoveDirectoryA("forts");            // fails (and is left) if not empty
}

// Concrete skips for this chunk (reasons visible in the pack asm of THIS
// session; the quoted addresses are asm sites I read):
//
// RE_SELFTEST_SKIP(0x00516500): CMultiplayerSetupScreen_CopyPlayerFortFileToTempCFF -
// both VFS_Open 0x004dbcf0 sites (0x00516539, 0x005165f6) take ECX =
// g_pFileManager_5eaec0, .bss 0 in selftest: the file-manager walk faults on
// EVERY case. A success-path arm would need the pinned CFileManager fixture of
// st_vfs.cpp PLUS the dest open in mode "wb" 0x005414cc which fopens a real
// "P%02d.cff" (0x56ee84) file into the run dir; the failure arms (open returns
// NULL at 0x00516542/0x005165ff) both call ShowOkModalDialog 0x004fd390
// (0x00516563/0x00516624 - modal GetMessage loop, hangs the selftest process).
// Not liftable in the differential harness without real file IO.
//
// RE_SELFTEST_SKIP(0x00516690): CMultiplayerSetupScreen_LoadValleyMissionScript -
// 0x005166cb calls Mission_LoadMissionScriptFile 0x004ba480 unconditionally;
// that callee is itself a concrete skip (st_scriptvm.cpp:1583: real file IO +
// fatal dialog 0x00425cb0/0x00425b00 when the .bin is missing, which it always
// is in the run dir), so EVERY case ends in the 1998 fatal before the VM block.
// The >30-titles arm additionally reaches Explore_FatalErrorExit 0x004ad770
// (0x0051672a) which exits the process. Not testable without mission data.
//
// RE_SELFTEST_SKIP(0x005171d0): CMultiplayerSetupScreen_OpenFortSelectionDropdown -
// the 0x44 menu alloc succeeds but 0x0051734a CALLs CMultiplayerDropdownMenu_-
// Construct 0x00518860, which at 0x00518929 unconditionally CALLs CreateAnd-
// RenderSurface 0x00518bc0: 0x00518bd1 CFontManager_SelectAndLoadFont with
// g_pFontManager_5b7e50 = .bss 0 faults on case 0 (same font-tree blocker as the
// 0x0050ff50 skip), then 0x00518bff QuickSurfaceCreate 0x00500bc0 (DDraw, no
// device) and four surface vtable calls (CALL [EDX+0x14]/[EDX+0x1c],
// 0x00518cb1..0x00518d7d). All-cases-fault = BAD; mocking the font manager + a
// DDraw surface chain is out of scope for this batch.
//
// RE_SELFTEST_SKIP(0x005177a0): CMultiplayerSetupScreen_InitNetworkSyncAndCallbacks -
// every path derefs [0x00574644] (net manager, .bss 0 -> fault at 0x005177a9 on
// every case). Arming needs the whole chain pinned: manager buffer (0x0041c990
// SetCallbacks + 0x0041cba0 ResetWorldState internals), session at [mgr],
// dispatcher at session+0x8c with bNeedsRebuild gate + a sorted handler-entry
// table readable by the 1998 0x00410fb0 binary search (layout not read), TWO
// handler objects because the dword-zeroing loops 0x00517916..3a store through
// handler37+0x3c and handler39+0x24 with NO NULL gate (fault whenever the
// search misses), plus NetOpcodeTable_Initialize 0x00407520 and the inline
// dispatcher rebuild 0x005179ab..a45 (0x00528530 realloc + InstantiateAll-
// Handlers 0x00413360 class tree). Not liftable in this chunk (four unprobed
// net-stack callees); the next mpsetup chunk covers the Pack/Unpack helpers.
//
// RE_SELFTEST_SKIP(0x00517a80): CMultiplayerSetupScreen_TickNetworkLobbySync -
// three independent blockers, each visible in the pack asm: (1) 0x00517c3d and
// 0x00518128 CALL [0x006007b0] timeGetTime - wall time differs between the two
// engine runs, so bPeriodicDue and the stored next-sync ticks (the function's
// own writes) are nondeterministic per case; (2) the kick branch at 0x00517c1f
// calls ShowOkModalDialog 0x004fd390 (modal GetMessage loop, hangs the test
// process); (3) like 0x005177a0 the handler37/39/3A objects come from the full
// dispatcher fixture, and 0x00517c09 even reads [pHandler3A+0x10] with a NULL
// pHandler3A when the dispatcher is 0 (fault), while CNetWorldSyncManager_-
// PumpNetwork 0x0041cef0 needs live DPNET session state.

// ===========================================================================
// M136x session 562 chunk 3 (0x00518170..0x00518de0): the LAST 8 blind fns.
// 7 armed, 1 concrete skip (0x00518170, bottom). The mock helpers above
// (ST_MP_MALLOC, smp_edit_mock/MpEdAddChar_stub, smp_pin_gallery, Smp_*)
// are reused; the font-manager + DDraw-factory mocks are copied from
// st_font.cpp (namespaced statics there, not shareable).
// ===========================================================================

// 0x005184b0 CMultiplayerSetupScreen_UnpackHostSettingsNetState (thiscall ECX,
// 1 stack arg pkt, RET 0x4; pack asm 0x005184b0-0x005185a3 read THIS session).
// Pure packet->screen stores: valleyIndex +0x34 = pkt[4] (byte load after
// XOR reg,reg = zero-extend), anValleySelectedMission[pkt[4]] +0xa8+4*idx =
// pkt[5], gameMode +0x2c = pkt[6], objective +0x38 = pkt[7], resource +0xdc =
// pkt[8], skill +0xe0 = pkt[9], regen +0xe4 = pkt[a].
// 0x005184fd CMP EDI(old valley),EAX(new) JZ 0x005185a1 -> VALLEY-UNCHANGED ARM
// only: the change arm (0x0051850b..5a0) runs MpDestroyMissionScriptGlobals
// (globals pinned 0 would be clean: CScriptVM_dtor guarded, free(0)) but then
// CALLs CMultiplayerSetupScreen_LoadValleyMissionScript 0x00516690, which the
// chunk-2 skip documents as process-exiting without mission data. idx is
// pinned 0..7 so the +0xa8 array writes stay inside the compared self buffer.
typedef void (__attribute__((thiscall)) *MpUnpackHost_t)(CMultiplayerSetupScreen *, const uint8_t *);
RE_SELFTEST(0x005184b0, "CMultiplayerSetupScreen_UnpackHostSettingsNetState", 250)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.fill(self, sizeof(CMultiplayerSetupScreen));
    uint8_t *pkt = (uint8_t *)st.buf(1, 0x40);
    st.fill(pkt, 0x40);
    // M145-26 (review row t3_s0596): idx now spans 0..0xff. The 1998 loads are
    // zero-extended (XOR reg,reg / MOV byte -> dword stores, 0x005184bd-0x005184e8)
    // and +0xa8 is indexed BY THAT VALUE; with the old 0..7 pin a rebuild that
    // read pkt[4] into an int8_t (sign-extended, index -128..-1) wrote the same
    // cells as the original for every case. idx stays <= 0xff so the indexed
    // store (+0xa8 + 4*idx, max +0x4a4) remains inside the compared self buffer.
    // The VALLEY-CHANGED arm (0x0051850b..0x005185a0: the five script-global frees
    // + LoadValleyMissionScript "multi" 0x00516690 + InitMissionSlotsAndDefaultForts
    // 0x00516790) stays runtime-only: 0x00516690 is the concrete skip documented
    // above (Mission_LoadMissionScriptFile 0x004ba480 needs a real .bin and ends in
    // the 0x00425cb0 modal fatal dialog, Q116), so old and new valley stay equal.
    uint8_t idx = (uint8_t)st.range(0, 255);
    pkt[4] = idx;
    *(int32_t *)((uint8_t *)self + 0x34) = (int32_t)idx;   // old == new: change arm off
    st.call<MpUnpackHost_t>(self, pkt);
}

// 0x005185b0 CMultiplayerSetupScreen_UnpackPlayerSlotNetState (thiscall ECX,
// (int slot, byte *pkt), RET 0x8; pack asm 0x005185b0-0x0051867a read THIS
// session). slot = [E+4] (ESI), pkt = [E+8] (EBX). Writes: m_anSlotState
// +0xec+4*slot = pkt[5]; occupied byte +0x1c3+slot = pkt[6] iff slot!=0 &&
// singlePlayer(+0x1d0)==0 (0x005185cb-eb) else 1; ready +0x1c7+slot = pkt[7];
// name-edit (+0x1c58+4*slot) SetText 0x004058a0 with pkt+0x8, team-edit
// (+0x1c68+4*slot) with pkt+0x1c (stub slot0 -> text unchanged, chunk-2 mock);
// m_anTeamIndex +0xc+4*slot = pkt[0x3c] (byte), m_anFortSelectionType
// +0x10c+4*slot = MOVSX pkt[0x3d], nFortClass currentForts+0x3a8+788*slot =
// [pkt+0x3e]; strncpy 0x00528220(pkt+0x42 -> +0x4ac+788*slot, 0xff) and
// (pkt+0x62 -> +0x5ac+788*slot, 0xff) at 0x00518650/668. m_nNeedsRefresh +0x04
// = 0 (0x00518670). Slot pinned 0..3; the two 0xff strncpy sources and the two
// SetText sources are NUL-terminated inside the packet buffer.
typedef void (__attribute__((thiscall)) *MpUnpackSlot_t)(CMultiplayerSetupScreen *, int32_t, const uint8_t *);
RE_SELFTEST(0x005185b0, "CMultiplayerSetupScreen_UnpackPlayerSlotNetState", 250)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.fill(self, sizeof(CMultiplayerSetupScreen));
    uint8_t *pkt = (uint8_t *)st.buf(1, 0x180);
    st.fill(pkt, 0x180);
    pkt[0x08 + 0x10] = 0;                            // name src terminate
    pkt[0x1c + 0x10] = 0;                            // team src terminate
    pkt[0x42 + 0x20] = 0;                            // strncpy #1 terminate
    pkt[0x62 + 0x20] = 0;                            // strncpy #2 terminate
    uint8_t *nameEd = (uint8_t *)st.buf(2, 0x30);
    uint8_t *teamEd = (uint8_t *)st.buf(3, 0x30);
    char *txt = (char *)st.buf(4, 0x20);
    st.fill(txt, 0x20);
    uint32_t nvtl[4], tvtl[4];
    nvtl[0] = tvtl[0] = (uint32_t)(uintptr_t)&MpEdAddChar_stub;
    smp_edit_mock(nameEd, nvtl, txt);
    smp_edit_mock(teamEd, tvtl, txt);
    for (int i = 0; i < 4; i++) {
        *(uint32_t *)((uint8_t *)self + 0x1c58 + 4 * i) = (uint32_t)(uintptr_t)nameEd;
        *(uint32_t *)((uint8_t *)self + 0x1c68 + 4 * i) = (uint32_t)(uintptr_t)teamEd;
    }
    self->m_bIsSinglePlayer = (uint8_t)st.range(0, 1);
    st.call<MpUnpackSlot_t>(self, (int32_t)st.range(0, 3), pkt);
}

// 0x00518760 CMultiplayerSetupScreen_CloseActiveDropdownMenu (thiscall ECX,
// RET 0; pack asm 0x00518760-0x00518853 read THIS session). If menu +0x1c9c !=
// 0: CALL CMultiplayerDropdownMenu_Destruct 0x00518940 (1998 on both sides),
// Mem_Free 0x00523220(menu), store 0. Fixture menus use hovered = count-1 so
// Destruct takes its free-tail only (JGE 0x00518951, no screen reads). Then
// clamp: 4 slots at +0xc: idx >= m_nTeamCount(+0x1b8) -> 0 (0x00518793-a9).
// Four team-edit SetText 0x004058a0 with m_aTeamStrings[idx].pszCurrent
// (+0x1c78+8*idx; edits +0x1c68/6c/70/74). Then m_ppDropdownStrings +0x25c:
// iff non-NULL free+NULL 4 dwords (0x0051880e-31, stride +4), then free the
// array and NULL +0x25c (0x00518833-46). Everything heap is crt-malloc'd in
// the body (per-side, body runs twice) and freed by the target; every freed
// slot is NULLed, so no heap address survives in the compared buffers.
typedef void (__attribute__((thiscall)) *MpCloseDrop_t)(CMultiplayerSetupScreen *);
RE_SELFTEST(0x00518760, "CMultiplayerSetupScreen_CloseActiveDropdownMenu", 300)
{
    CMultiplayerSetupScreen *self =
        (CMultiplayerSetupScreen *)st.buf(0, sizeof(CMultiplayerSetupScreen));
    st.fill(self, sizeof(CMultiplayerSetupScreen));
    // The st.fill leaves GARBAGE in the two free-walked pointers: +0x1c9c menu
    // and +0x25c dropdown-strings would make 1998 Mem_Free 0x00523220 free a
    // random value (heap corruption -> the process spins). Zero them; the arms
    // below install real blocks only where intended.
    *(uint32_t *)((uint8_t *)self + 0x1c9c) = 0;
    *(uint32_t *)((uint8_t *)self + 0x025c) = 0;
    st.ignore(0x0056f930, 0x500);                    // SmartHeap stats (free/malloc)
    uint8_t *teamEd = (uint8_t *)st.buf(1, 0x30);
    char *txt = (char *)st.buf(2, 0x20);
    st.fill(txt, 0x20);
    uint32_t tvtl[4];
    tvtl[0] = (uint32_t)(uintptr_t)&MpEdAddChar_stub;
    smp_edit_mock(teamEd, tvtl, txt);
    for (int i = 0; i < 4; i++)
        *(uint32_t *)((uint8_t *)self + 0x1c68 + 4 * i) = (uint32_t)(uintptr_t)teamEd;
    char *strpool = (char *)st.buf(3, 4 * 24);
    for (int t = 0; t < 4; t++) {                    // terminated pszCurrent strings
        char *p = strpool + t * 24;
        int n = (int)st.range(0, 6);
        for (int k = 0; k < n; k++) p[k] = (char)st.range(97, 122);
        p[n] = 0;
        *(uint32_t *)((uint8_t *)self + 0x1c78 + 8 * t) = (uint32_t)(uintptr_t)p;
    }
    self->m_nTeamCount = (int32_t)st.range(1, 4);
    for (int t = 0; t < 4; t++)
        self->m_anTeamIndex[t] = (int32_t)st.range(0, 3);
    if (st.range(0, 2)) {                            // active menu, free-tail arm
        int cnt = (int)st.range(1, 4);
        CMultiplayerDropdownMenu *m =
            (CMultiplayerDropdownMenu *)ST_MP_MALLOC(0x48);
        memset(m, 0, 0x48);
        m->m_nItemCount = cnt;
        m->m_nHoveredIndex = cnt - 1;                // JGE at 0x00518951 -> free tail
        char **items = (char **)ST_MP_MALLOC(4 * cnt);
        for (int i = 0; i < cnt; i++) {
            char *p = (char *)ST_MP_MALLOC(8);
            p[0] = (char)st.range(65, 90); p[1] = 0;
            items[i] = p;
        }
        m->m_ppItems = items;
        self->m_pActiveDropdown = m;
    }
    if (st.range(0, 1)) {                            // dropdown strings block +0x25c
        uint32_t *arr = (uint32_t *)ST_MP_MALLOC(0x10);
        for (int i = 0; i < 4; i++)
            arr[i] = (st.range(0, 2) == 0) ? 0 : (uint32_t)(uintptr_t)ST_MP_MALLOC(8);
        *(uint32_t *)((uint8_t *)self + 0x25c) = (uint32_t)(uintptr_t)arr;
    }
    st.call<MpCloseDrop_t>(self);
}

// 0x00518940 CMultiplayerDropdownMenu_Destruct (thiscall ECX, RET 0; pack asm
// 0x00518940-0x00518bb7 read THIS session). Gate 0x0051894f: hovered(+0x18) <
// count(+0x08)-1 else straight to the free tail 0x00518b77 (free items[i]
// behind TEST/JZ + free m_ppItems + NULL, Mem_Free 0x00523220; NO null guard
// on the array itself while count > 0 -> arrays are body heap). Committed arm
// (0x00518957): *target(+0x10) = hovered, then screen = [0x005b7cec] (PINNED
// to a body st.buf; writes land in the compared buffer):
//  target == &screen->m_anFortSelectionType[MOVSX byte +0x1d1] (0x00518965-75):
//    hovered==0 -> REP MOVSD 0xc5 dwords defaultForts(+0xff8+788*ds) ->
//      currentForts(+0x3a8+788*ds) (0x00518a3e-5f);
//    hovered==2 -> class=7 + szFilePath[0]/szFortName[0] zero bytes
//      (0x00518990-9e4); hovered==1 (0x005189e9-0x00518a39 Mem_Alloc 0x530 + CALL
//      CFileDialogScreen_Construct 0x00504ed0) ARMED in M145-26: the callee is a
//      documented concrete skip (dialogs.cpp:1082) so those cases fault alike
//      inside it, DAT_005b7a80 ignored.
//  else target == &screen->m_nValleyIndex(+0x34) or &anValleySelectedMission
//    [+0x34] (0x00518a64-76) AND m_nInitialIndex(+0x14) != hovered ->
//    MpDestroyMissionScriptGlobals + LoadValleyMissionScript 0x00516690: NOT
//    armed (chunk-2 skip: exits the process without mission data).
//  singlePlayer(+0x1d0)!=0 arm 0x00518b3d-77: target == &screen+0xf0+4*s for
//    s in 1..3 (slot-state array +0xec): value 0 -> 2 (0x00518b68), 1 -> 1,
//    else unchanged. Free tail always runs. Items are body heap -> freed and
//    NULLed; m_ppItems +0x00 NULLed at 0x00518bb0 -> no heap value survives.
typedef void (__attribute__((thiscall)) *MpDropDestruct_t)(CMultiplayerDropdownMenu *);
RE_SELFTEST(0x00518940, "CMultiplayerDropdownMenu_Destruct", 300)
{
    CMultiplayerDropdownMenu *m =
        (CMultiplayerDropdownMenu *)st.buf(0, sizeof(CMultiplayerDropdownMenu) + 8);
    memset(m, 0, sizeof(CMultiplayerDropdownMenu) + 8);
    st.ignore(0x0056f930, 0x500);                    // SmartHeap stats (free)
    CMultiplayerSetupScreen *scr =
        (CMultiplayerSetupScreen *)st.buf(1, sizeof(CMultiplayerSetupScreen));
    st.fill(scr, sizeof(CMultiplayerSetupScreen));
    g_pObj_5b7cec = (char *)scr;      // RE_GLOBAL is char*
    int ds = (int)st.range(0, 3);
    *(uint8_t *)((uint8_t *)scr + 0x1d1) = (uint8_t)ds;   // m_nDropdownSlotIndex
    uint8_t single = (uint8_t)(st.range(0, 3) == 0);
    ((uint8_t *)scr)[0x1d0] = single;                    // m_bIsSinglePlayer
    int cnt = (int)st.range(1, 5);
    // M145-26 (review row t3_s0594, Q10 signed-range wrap): the old body drew the
    // hover from st.range(0, cnt - 2) while cnt could be 1 -> (uint32)-1 -> a
    // random 0..0xffffffff hover. The legal window is 0..cnt-2 (gate 0x0051894f
    // hovered < count-1); with cnt <= 2 it is empty, so clamp instead of wrapping.
    int hiIdx = (cnt > 2) ? cnt - 2 : 0;
    m->m_nItemCount = cnt;
    m->m_nInitialIndex = (int32_t)st.range(0, 4);
    char **items = (char **)ST_MP_MALLOC(4 * cnt);
    for (int i = 0; i < cnt; i++) {
        char *p = (char *)ST_MP_MALLOC(8);
        p[0] = (char)st.range(65, 90); p[1] = 0;
        items[i] = p;
    }
    m->m_ppItems = items;
    uint8_t *sb = (uint8_t *)scr;
    uint32_t arm = st.range(0, 3);
    if (arm == 0) {                                    // free-tail only
        m->m_nHoveredIndex = cnt - 1;
        m->m_pTargetValue = &m->m_nInitialIndex;
    } else if (arm == 1) {                             // fort-selection target
        // M145-26 (review row t3_s0594): hovered == 1 (the 0x005189e9-0x00518a39
        // Mem_Alloc 0x530 + CFileDialogScreen_Construct 0x00504ed0 arm) is now
        // entered as a third of this arm (needs cnt >= 3). 0x00504ed0 is itself a
        // documented concrete skip (dialogs.cpp:1082: unconditional .blk archive
        // open through the file manager, SpriteSheet_Load3 x16, GetDriveTypeA), so
        // those cases fault IDENTICALLY on both sides inside the callee; the
        // alloc + argument pushes up to the CALL become covered. DAT_005b7a80
        // would hold a side-local heap pointer if the construct ever returned ->
        // ignore that cell.
        st.ignore(0x005b7a80, 4);                      // g_pFileDialog (dialog result)
        m->m_pTargetValue = (int32_t *)(sb + 0x10c + 4 * ds);
        uint32_t hv = st.range(0, 2);                   // 0 copy / 1 file dialog / 2 stores
        m->m_nHoveredIndex = (int32_t)(hv < (uint32_t)(cnt - 1) ? hv : 0);
    } else if (arm == 2 && single) {                   // slot-state remap
        int s = (int)st.range(1, 3);
        m->m_pTargetValue = (int32_t *)(sb + 0xec + 4 * s);
        *(m->m_pTargetValue) = (int32_t)st.range(0, 3); // pre-commit value source
        m->m_nHoveredIndex = (int32_t)st.range(0, hiIdx);   // cnt-2 (clamped, no wrap)
    } else {                                           // non-matching target
        // The 0x00518a64-0x00518b32 mission-reload arm needs target ==
        // &g_pObj_5b7cec->m_nValleyIndex (+0x34) or
        // &m_anValleySelectedMission[valley] and calls LoadValleyMissionScript
        // 0x00516690 -> the concrete skip above (modal fatal dialog, Q116): that
        // arm stays runtime-only, so no target here points at those cells.
        m->m_pTargetValue = &m->m_nInitialIndex;
        m->m_nHoveredIndex = (int32_t)st.range(0, hiIdx);
    }
    st.call<MpDropDestruct_t>(m);
}

// RE_SELFTEST_SKIP(0x00518170): CMultiplayerSetupScreen_TransferFortFilesAndWaitForReady -
// only the 0x00518186 arm (g_NetSession_574644 .bss 0 -> RET 0) is reachable without
// live net state, and it covers 6 instructions; every other path needs the same
// net-stack fixture the 0x005177a0 skip lists (dispatcher at [[0x00574644]]+0x8c
// 0x005181b2 with a handler table readable by the 1998 0x00410fb0 binary search,
// whose layout is not read), and ADDITIONALLY this function's own blockers, all
// visible in the pack asm: 0x00518228 CALL CNetWorldSyncManager_SendFileBlocking
// 0x0041d080 (1998: streams a .fort file over the DPNET session), 0x00518254/
// 0x005182ad/0x005182d3 barrier calls 0x0040ee30/0x0040efa0 (round-trip state),
// 0x005182c3 CALL CNetWorldSyncManager_PumpNetwork 0x0041cef0 (live DPNET), and
// the wait loops 0x00518308/0x00518330 CALL [0x006007b0] timeGetTime - WALL TIME
// differs between the two engine runs (bDeadline math 0x0051831f ADD EDI,0x7530),
// so even a mocked session would end NONDET. Not testable without a live network.

// --- font-manager + DDraw-factory mocks (copied from st_font.cpp's namespaced
// statics; the draw-visible layout is proven there: 24 records at self+i*0x220,
// flag byte +0x0c, SelectAndLoadFont sets self+0x08 = &record+0x0c (0x004ffb13),
// draws read rec+0x04 metrics, rec+0x08 src surface, rec+0x18 count WORD,
// bytes rec+0x21a..0x21e; GetSurfaceDesc slot +0x58 writes desc +0x08/+0x0c. ---
static uint32_t g_smpFinalSfc;                       // QueryInterface out (st.buf addr)
static uint32_t g_smpTempSfc;                        // CreateSurface out (st.buf addr)
static int32_t __attribute__((stdcall)) Smp2_QI(void *self, const void *riid, void **out)
{ (void)self; (void)riid; if (out) *out = (void *)(uintptr_t)g_smpFinalSfc; return 0; }
static int32_t __attribute__((stdcall)) Smp2_GetDesc(void *self, void *desc)
{
    (void)self;
    *(uint32_t *)((uint8_t *)desc + 0x08) = 480;
    *(uint32_t *)((uint8_t *)desc + 0x0c) = 640;
    return 0;
}
static int32_t __attribute__((stdcall)) Smp2_Palette(void *self, void *a, uint32_t b)
{ (void)self; (void)a; (void)b; return 0; }
static int32_t __attribute__((stdcall)) Smp2_CreateSurface(void *self, void *d, void **out, void *e)
{ (void)self; (void)d; (void)e; if (out) *out = (void *)(uintptr_t)g_smpTempSfc; return 0; }
// One 0x100-byte mock block: [0..0x7f]=surface vtable, +0x80 surface "final",
// +0x90 temp (unused; QI returns final for temp too). CreateSurface slot on a
// SEPARATE factory vtable at +0xC0. QuickSurfaceCreate 0x00500bc0: factory
// +0x18 CreateSurface(desc,&temp,0) -> temp QI(+0x00) -> temp Release(+0x08)
// -> final palette(+0x74) -> returns final. All slots stdcall, this on stack
// (st_font.cpp notes; the 1998 sites PUSH this).
static void smp_pin_sfc_mocks(uint8_t *blk)
{
    uint32_t *vt   = (uint32_t *)blk;              // surface vtable
    vt[0x00 / 4] = (uint32_t)(uintptr_t)&Smp2_QI;
    vt[0x08 / 4] = (uint32_t)(uintptr_t)&Smp_Release_s;
    vt[0x14 / 4] = (uint32_t)(uintptr_t)&Smp_Blt_fx;
    vt[0x1c / 4] = (uint32_t)(uintptr_t)&Smp_BltFast_s;
    vt[0x58 / 4] = (uint32_t)(uintptr_t)&Smp2_GetDesc;
    vt[0x74 / 4] = (uint32_t)(uintptr_t)&Smp2_Palette;
    uint32_t *fvt = (uint32_t *)(blk + 0xC0);      // factory vtable
    fvt[0x18 / 4] = (uint32_t)(uintptr_t)&Smp2_CreateSurface;
    *(uint32_t *)(blk + 0x80) = (uint32_t)(uintptr_t)vt;      // final surface obj
    *(uint32_t *)(blk + 0x90) = (uint32_t)(uintptr_t)vt;      // temp surface obj
    g_smpFinalSfc = (uint32_t)(uintptr_t)(blk + 0x80);
    g_smpTempSfc = (uint32_t)(uintptr_t)(blk + 0x90);
    g_pSfcFactory_5fe224 = (void *)(uintptr_t)(blk + 0xA0);   // factory object
    *(uint32_t *)(blk + 0xA0) = (uint32_t)(uintptr_t)fvt;
}
// Font manager fixture: cached records 7 and 8 (flag +0x0c = 1 -> SelectAndLoadFont
// 0x004ff140 cached arm; g_GameMode_5ba2dc = 5 skips the id remap 0x004ff155),
// both records point at metrics inside mgr (+0x2400, 96 * 0x1c glyph dwords:
// +0x04 xoff, +0x08 yoff, +0x0c adv, +0x10 h - like st_font make_mgr ranges).
static void smp_pin_font(uint8_t *mgr, re_st_ctx &st)
{
    memset(mgr, 0, 0x3320);
    uint8_t *metrics = mgr + 0x2400;
    for (int i = 0; i < 96; ++i) {
        uint32_t *m = (uint32_t *)(metrics + i * 0x1c);
        m[0] = 0;
        m[1] = (uint32_t)st.range(0, 100);          // +0x04
        m[2] = (uint32_t)st.range(0, 100);          // +0x08
        m[3] = (uint32_t)st.range(2, 12);           // +0x0c
        m[4] = (uint32_t)st.range(4, 14);           // +0x10
        m[5] = 0;
        m[6] = (uint32_t)((int32_t)st.range(0, 6) - 2);  // +0x18
    }
    for (int id = 7; id <= 8; ++id) {
        uint8_t *rec = mgr + id * 0x220;            // flag at +0x0c, rec = +0x0c
        rec[0x0c] = 1;                              // loaded (0x004ff236 JNZ -> cached)
        *(uint32_t *)(rec + 0x10) = (uint32_t)(uintptr_t)metrics;  // rec+0x04
        *(uint32_t *)(rec + 0x14) = g_smpFinalSfc;                 // rec+0x08 src sfc
        *(int16_t *)(rec + 0x24) = (int16_t)st.range(1, 96);       // rec+0x18 count
        rec[0x226] = 32;                                           // rec+0x21a first
        rec[0x227] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);             // rec+0x21b track
        rec[0x228] = (uint8_t)(int8_t)st.range(2, 8);              // rec+0x21c space
        rec[0x229] = (uint8_t)(int8_t)st.range(8, 14);             // rec+0x21d lineH
        rec[0x22A] = (uint8_t)(int8_t)((int32_t)st.range(0, 4) - 1);             // rec+0x21e vtrack
    }
    g_pFontManager_5b7e50 = (void *)(uintptr_t)mgr;
    g_GameMode_5ba2dc = 5;
}

// 0x00518de0 CMultiplayerDropdownMenu_UpdateMouseHover (thiscall ECX, RET 0,
// AL = hovered byte; pack asm 0x00518de0-0x00518ede read THIS session).
// Bounds gate first (0x00518deb-0x00518e10: X < +0x30 / X > +0x38 / Y < +0x34 /
// Y > +0x3c -> OR AL,0xff at 0x00518edb): outside arm returns 0xff with NO
// calls. In-rect: CALL CursorGallery_SetCursorStyle 0x004e7030 with
// g_pCursorGallery_5b78dc = 0 (NULL-guarded return, chunk-1 note at
// st_mpsetup.cpp:358 + st_dialogs.cpp:716). Row scan 0x00518e23-62:
// row = top+10 while row <= bottom-10; match iff top+? Y >= row && Y <
// row+lineH(+0x1c) -> hov=idx (0x00518e60); idx++ up to count(+0x08) else
// hov = old(+0x18). hov == old -> JZ 0x00518ed0, no font calls (arm B: Y=top).
// hov != old: SelectAndLoadFont 0x004ff140 (7, then 8) + DrawTextLine
// 0x004ffc10(items[old], +0x40 sfc, 6, old*lineH+10, 0, 0) and
// (items[hov], ..., hov*lineH+10) (0x00518e66-0x00518ecd), then +0x18 = hov.
// Items array is st.buf (no frees here); sfc mock vtable serves DrawTextLine's
// GetSurfaceDesc/BltFast slots; font records 7/8 cached (arm C clean).
typedef uint8_t (__attribute__((thiscall)) *MpHover_t)(CMultiplayerDropdownMenu *);
RE_SELFTEST(0x00518de0, "CMultiplayerDropdownMenu_UpdateMouseHover", 300)
{
    uint8_t *mb = (uint8_t *)st.buf(0, 0x500);      // menu + items array + strings
    memset(mb, 0, 0x500);
    CMultiplayerDropdownMenu *m = (CMultiplayerDropdownMenu *)mb;
    uint8_t *mgr = (uint8_t *)st.buf(1, 0x3320);
    uint8_t *mock = (uint8_t *)st.buf(2, 0x100);
    smp_pin_sfc_mocks(mock);
    smp_pin_font(mgr, st);
    int cnt = (int)st.range(1, 5);
    int lineH = (int)st.range(8, 14);
    m->m_nItemCount = cnt;
    m->m_nLineHeight = lineH;
    m->m_pSurface = (IDirectDrawSurface2 *)(uintptr_t)g_smpFinalSfc;
    m->m_rcScreen.left = 100;
    m->m_rcScreen.right = 300;
    m->m_rcScreen.top = 100;
    m->m_rcScreen.bottom = 100 + 20 + lineH * cnt;
    char **items = (char **)(mb + 0x50);
    for (int i = 0; i < cnt; i++) {
        char *p = (char *)(mb + 0x100 + i * 0x20);
        int n = (int)st.range(1, 12);
        for (int k = 0; k < n; k++) p[k] = (char)st.range(32, 122);
        p[n] = 0;
        items[i] = p;
    }
    m->m_ppItems = items;
    int old = (int)st.range(0, cnt - 1);
    m->m_nHoveredIndex = old;
    uint32_t arm = st.range(0, 2);
    int x = 100, y = 100;
    if (arm == 0) {                                 // outside gate (one coord)
        if (st.range(0, 1)) x = (int)st.range(0, 400);
        else                y = (int)st.range(0, 400);
    } else if (arm == 1) {                          // inside, no row match
        x = (int)st.range(100, 300);
        y = (int)st.range(m->m_rcScreen.top, m->m_rcScreen.top + 9);
    } else {                                        // inside, row match
        int row = (int)st.range(0, (uint32_t)cnt - 1);
        x = (int)st.range(100, 300);
        y = 100 + 10 + row * lineH + (int)st.range(0, (uint32_t)lineH - 1);
    }
    *(volatile int32_t *)0x005b7874 = x;            // g_CursorX_5b7874
    *(volatile int32_t *)0x005b7878 = y;            // g_CursorY_5b7878
    g_pCursorGallery_5b78dc = 0;                    // SetCursorStyle NULL-guard
    st.ret(st.call<MpHover_t>(m));
}

// 0x00518bc0 CMultiplayerDropdownMenu_CreateAndRenderSurface (thiscall ECX +
// (x, y), RET 0x8; pack asm 0x00518bc0-0x00518dd2 read THIS session).
// SelectAndLoadFont(7) (0x00518bd1) -> lineH = MOVSX [rec+0x21d] into +0x1c
// (0x00518bde-8be5); h = lineH*count + 0x14 (IMUL 0x00518be8); w =
// screen[+0x2758]; QuickSurfaceCreate 0x00500bc0 fastcall(w,h) -> +0x40
// (0x00518bff-c10). m_rcLocal +0x20: left/top=0, right=w, bottom=h
// (0x00518c13-c23). Screen clamp 0x00518c26-c78 (x/y<0 -> 0 writes back the
// ARG STACK SLOTS; +top vs MOVSX [0x005b7834], +left vs MOVSX [0x005b75e0],
// overflow -> screen-h/w) -> +0x30/+0x34, +0x38/+0x3c = +w/+h. Blt
// CALL[+0x14] with DDBLTFX (dwSize 0x64 at [ESP+0x20]=0x00518c80, dwFillColor
// 2 at 0x00518ca3) 0x00518c98-b1; four BltFast CALL[+0x1c] with the border
// sprites (screen +0x2734/+0x2748 T, +0x2770/+0x2784/+0x2798 B,
// +0x26bc/+0x26e0 L with side rect on stack 0x00518d07-48, +0x26f8/+0x271c R
// 0x00518d51-7d); text loop 0x00518d8e-c9: Select(8 iff i == +0x18 else 7) +
// DrawTextLine(items[i], sfc, 6, ty (0xa step +0x1c), 0, 0). Mocks: font
// records 7/8 cached, factory surface chain, screen = g_pObj_5b7cec pinned
// (its st.fill fields only feed push-arithmetic -> both sides identical).
typedef void (__attribute__((thiscall)) *MpMakeSurf_t)(CMultiplayerDropdownMenu *, int32_t, int32_t);
RE_SELFTEST(0x00518bc0, "CMultiplayerDropdownMenu_CreateAndRenderSurface", 200)
{
    uint8_t *mb = (uint8_t *)st.buf(0, 0x500);
    memset(mb, 0, 0x500);
    CMultiplayerDropdownMenu *m = (CMultiplayerDropdownMenu *)mb;
    CMultiplayerSetupScreen *scr =
        (CMultiplayerSetupScreen *)st.buf(1, sizeof(CMultiplayerSetupScreen));
    st.fill(scr, sizeof(CMultiplayerSetupScreen));
    g_pObj_5b7cec = (char *)scr;                    // RE_GLOBAL is char*
    uint8_t *mgr = (uint8_t *)st.buf(2, 0x3320);
    uint8_t *mock = (uint8_t *)st.buf(3, 0x100);
    smp_pin_sfc_mocks(mock);
    smp_pin_font(mgr, st);
    int cnt = (int)st.range(1, 4);
    m->m_nItemCount = cnt;
    m->m_nHoveredIndex = (int32_t)st.range(0, (uint32_t)cnt); // cnt => no 8-row
    char **items = (char **)(mb + 0x50);
    for (int i = 0; i < cnt; i++) {
        char *p = (char *)(mb + 0x100 + i * 0x20);
        int n = (int)st.range(1, 12);
        for (int k = 0; k < n; k++) p[k] = (char)st.range(32, 122);
        p[n] = 0;
        items[i] = p;
    }
    m->m_ppItems = items;
    *(volatile int16_t *)0x005b75e0 = (int16_t)st.range(1, 2000); // screen width
    *(volatile int16_t *)0x005b7834 = (int16_t)st.range(1, 1200); // screen height
    st.call<MpMakeSurf_t>(m, ((int32_t)st.range(0, 720) - 20), ((int32_t)st.range(0, 720) - 20));
}

// 0x00518860 CMultiplayerDropdownMenu_Construct (thiscall ECX=self + 5 stack
// args (items, count, x, y, target), RET 0x14, EAX = self; pack asm
// 0x00518860-0x00518934 read THIS session). +0x08 = count+1, +0x10 = target,
// +0x14 = clamp(*target, 0, count) (JGE 0x0051887e / JL 0x00518887), +0x18 =
// +0x14 (0x0051888f-896), m_ppItems = Mem_Alloc 0x00523420 (count+1)*4
// (0x00518899), loop i < +0x08: i == count -> the .rdata "Cancel" string
// 0x56e7c4 else items[i] (0x005188d4), inline strlen (SCASB 0x005188b9/8e0) +
// Mem_Alloc(len) + REP MOVSD/MOVSB copy (0x005188f7-14) -> heap pointers land
// in the self buffer and in the heap array: the body copies every string into
// a staging buffer AFTER the call (body runs per side), frees every block via
// Mem_Free 0x00523220 and NULLs +0x00 so no heap address survives. Then CALL
// CreateAndRenderSurface 0x00518bc0 (0x00518929, x/y from the args) with the
// same font/factory/screen mocks as the 0x00518bc0 test.
typedef CMultiplayerDropdownMenu *(__attribute__((thiscall)) *MpDropCtor_t)(
        CMultiplayerDropdownMenu *, char **, int32_t, int32_t, int32_t, int32_t *);
#define SMP_FREE ((void (*)(void *))(uintptr_t)0x00523220)   // Mem_Free (vfs:431 pattern)
RE_SELFTEST(0x00518860, "CMultiplayerDropdownMenu_Construct", 200)
{
    uint8_t *mb = (uint8_t *)st.buf(0, 0x500);      // menu + input items/strings + staging
    memset(mb, 0, 0x500);
    CMultiplayerDropdownMenu *m = (CMultiplayerDropdownMenu *)mb;
    CMultiplayerSetupScreen *scr =
        (CMultiplayerSetupScreen *)st.buf(1, sizeof(CMultiplayerSetupScreen));
    st.fill(scr, sizeof(CMultiplayerSetupScreen));
    g_pObj_5b7cec = (char *)scr;
    uint8_t *mgr = (uint8_t *)st.buf(2, 0x3320);
    uint8_t *mock = (uint8_t *)st.buf(3, 0x100);
    smp_pin_sfc_mocks(mock);
    smp_pin_font(mgr, st);
    *(volatile int16_t *)0x005b75e0 = (int16_t)st.range(1, 2000);
    *(volatile int16_t *)0x005b7834 = (int16_t)st.range(1, 1200);
    int cnt = (int)st.range(0, 3);                  // m_nItemCount = cnt+1 <= 4
    char **items = (char **)(mb + 0x50);
    for (int i = 0; i < cnt; i++) {
        char *p = (char *)(mb + 0x100 + i * 0x20);
        int n = (int)st.range(1, 12);
        for (int k = 0; k < n; k++) p[k] = (char)st.range(32, 122);
        p[n] = 0;
        items[i] = p;
    }
    int32_t *target = (int32_t *)(mb + 0x1C0);
    // M145-26 (review row t3_s0591, scanner signal SIGNED_ST_RANGE_WRAP/Q10): no
    // st.range here takes a negative bound (cnt >= 0, so cnt+4 >= 4); the -2 after
    // the cast stays in int. The clamp legs at 0x0051887e (JGE -> 0) and
    // 0x00518887 (JL -> count) now also get their EXACT edges (-1, 0, count,
    // count+1) instead of only the random window [-2, cnt+2].
    uint32_t edge = st.range(0, 5);
    if (edge == 0) *target = -1;
    else if (edge == 1) *target = 0;
    else if (edge == 2) *target = (int32_t)cnt;
    else if (edge == 3) *target = (int32_t)cnt + 1;
    else *target = ((int32_t)st.range(0, cnt + 4) - 2);
    st.ignore(0x0056f930, 0x500);                   // SmartHeap stats (Mem_Alloc)
    st.ret(st.call<MpDropCtor_t>(m, items, cnt,
                                 ((int32_t)st.range(0, 720) - 20), ((int32_t)st.range(0, 720) - 20),
                                 target));
    // Normalize the heap results: strings into the staging area at mb+0x200,
    // free every block the target allocated, NULL the array field.
    char **res = m->m_ppItems;                      // side-local heap pointer
    uint32_t used = 0;
    for (int i = 0; i <= cnt; i++) {
        char *s = res[i];
        uint32_t *u = (uint32_t *)(mb + 0x200 + i * 0x24);
        u[0] = (uint32_t)strlen(s);
        strcpy((char *)mb + 0x200 + i * 0x24 + 4, s);
        used += 4 + u[0] + 1;
        SMP_FREE(s);
    }
    SMP_FREE(res);
    m->m_ppItems = 0;
    st.ret_bytes(mb + 0x200, (cnt + 1) * 0x24);     // contents (fixed layout)
    (void)used;
}
