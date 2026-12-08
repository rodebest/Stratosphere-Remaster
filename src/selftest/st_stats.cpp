// Differential self-tests for the game-stats screen and the lobby saved state
// (src/game/stats.cpp). I56 chunks 1-2/3 (sessions 285-286). See src/core/selftest.h.
//
// The selftest process has no game init: the game heap (Mem_Alloc 0x00523420 ->
// FUN_005233b0, decompiled this session) creates its arena on first use, so its
// control globals (DAT_0056f92c callback / DAT_0056f934 heap handle / DAT_0056f95c
// flags at 0x0056f92c..0x0056f95c) get DIFFERENT heap addresses on the two sides
// of every case, and fresh allocation pointers differ too. Every test here that
// touches the heap therefore (a) st.ignore()s the control block and (b) replaces
// fresh heap pointers by a 0/1 non-NULL sentinel after the call; everything else
// is still compared byte for byte.
#include "../core/selftest.h"
#include "../game/mpsetup.h"   // CMultiplayerSetupScreen + CMultiplayerLobbySavedState + CSingleLineTextEdit + SPlayerFortEntry
#include "../game/sprite.h"    // CSpriteSurface
#include "../game/strat.h"     // Mem_Alloc / Mem_Free
#include <string.h>
#include "../data/globals.h"

// Mirror of the file-local stats.cpp structs (there is no stats.h yet).
#pragma pack(push, 1)
struct StPlayerStats {
    int32_t m_nEnemyUnitsKilled, m_nEnemyUnitValueKilled;       // +0x00 +0x04
    int32_t m_nEnemyFortsKilled, m_nEnemyFortValueKilled;       // +0x08 +0x0c
    int32_t m_nOwnUnitsLost, m_nOwnUnitValueLost;               // +0x10 +0x14
    int32_t m_nOwnFortsLost, m_nOwnFortValueLost;               // +0x18 +0x1c
    int32_t m_nShotsFired, m_nShotsHit;                         // +0x20 +0x24
    int32_t m_nFloatstoneGathered, m_nOreGathered, m_nCrystalGathered; // +0x28..+0x30
    int32_t m_nObjective1Status, m_nObjective2Status, m_nObjective3Status; // +0x34..+0x3c
    int32_t m_bIsVictorious;                                    // +0x40
    int32_t m_nMissionTimeSeconds, m_nAccuracy, m_nTargetMissionTime, m_nTotalScore; // +0x44..+0x50
    uint8_t m_bCheated, m_teamId;                               // +0x54 +0x55
    uint8_t unk_56[4];                                          // +0x56
    uint8_t m_bActive;                                          // +0x5a
    uint8_t unk_5b[2];                                          // +0x5b
    char    m_szPlayerName[20];                                 // +0x5d
    char    m_szSaveFort1[32];                                  // +0x71
    char    m_szSaveFort2[35];                                  // +0x91
};
static_assert(sizeof(StPlayerStats) == 0xb4, "StPlayerStats size");

struct StTeamStats {
    int32_t m_nEnemyUnitsKilled, m_nEnemyFortsKilled;           // +0x00 +0x04
    int32_t m_nOwnUnitsLost, m_nOwnFortsLost;                   // +0x08 +0x0c
    char    m_szTeamName[48];                                   // +0x10
    int32_t m_nObjective1Status, m_nObjective2Status, m_nObjective3Status; // +0x40..+0x48
};
static_assert(sizeof(StTeamStats) == 0x4c, "StTeamStats size");

struct StGameStatsScreen {
    uint8_t m_state, m_numActivePlayers, m_localPlayerIndex, m_hasNonZeroTallyStep, m_mvpPlayerIndex, unk_05;
    uint16_t unk_06;
    int32_t *m_pColumnX;      // +0x08
    int32_t m_headerBaseY, m_titleX, m_titleY;                  // +0x0c..+0x14
    int32_t m_animTick18, m_animTick1c, m_colSpacing, m_tallyStepCount; // +0x18..+0x24
    StPlayerStats *m_pPlayerStats;                              // +0x28
    StPlayerStats *m_pDisplayedStats;                           // +0x2c
    StPlayerStats *m_pStepIncrements;                           // +0x30
    StTeamStats *m_pTeamStats;                                  // +0x34
    CSpriteSurface m_backdropSprite;                            // +0x38
};
static_assert(sizeof(StGameStatsScreen) == 0x74, "StGameStatsScreen size");
#pragma pack(pop)

// ---------------------------------------------------------------------------
// 0x0051a3a0 CGameStatsScreen_ComputeTallyStepIncrements
// thiscall ECX=self, RET 0. Pure integer math on the three 4x0xb4 stat arrays.
// (P108f test; the score-step branch shape is what the differential arbitrates.)
// ---------------------------------------------------------------------------
typedef void (__attribute__((thiscall)) *StatsComputeSteps_t)(StGameStatsScreen *);
RE_SELFTEST(0x0051a3a0, "CGameStatsScreen_ComputeTallyStepIncrements", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    st.fill(screen, sizeof(StGameStatsScreen));

    StPlayerStats *srcStats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(srcStats, 4 * sizeof(StPlayerStats));
    StPlayerStats *dstStats = (StPlayerStats *)st.buf(2, 4 * sizeof(StPlayerStats));
    st.fill(dstStats, 4 * sizeof(StPlayerStats));

    screen->m_pPlayerStats = srcStats;
    screen->m_pStepIncrements = dstStats;

    st.call<StatsComputeSteps_t>(screen);
}

// ---------------------------------------------------------------------------
// 0x0051a6e0 CGameStatsScreen_AdvanceTallyCounters
// thiscall ECX=self, RET 0. Rolls the display counters toward the targets and
// clamps (P108g test). SoundPlayChannel 0x005220f0 is guarded by g_SoundEnabled
// [0x00544eac], but only AFTER it read the manager: `MOV EDX,[ESI+0x394]`
// (0x00522108) and `CMP word [EDX+ECX*4],-1` (0x00522115, ECX = cue*7, cue 6 ->
// byte offset 0xa8) come before the guard test at 0x00522131. HC4 (2026-11-12):
// with the manager [0x005b78c8] left NULL every case that entered the tally path
// faulted there (190 of 300). The manager is now a zeroed buffer whose channel
// table (+0x394) is a zeroed buffer (the st_mpsetup.cpp 0x00515310 pattern); the
// guard = 0 still returns the stub before any sound call.
// ---------------------------------------------------------------------------
typedef void (__attribute__((thiscall)) *StatsAdvanceTally_t)(StGameStatsScreen *);
RE_SELFTEST(0x0051a6e0, "CGameStatsScreen_AdvanceTallyCounters", 300)
{
    uint8_t *snd = (uint8_t *)st.buf(4, 0x400);
    uint8_t *chan = (uint8_t *)st.buf(5, 0x100);            // entry 6 * 0x1c = +0xa8
    *(uint8_t **)(snd + 0x394) = chan;
    g_SoundMgr_5b78c8 = (SoundManager *)snd;
    *(volatile int32_t *)0x00544eac = 0;                    // g_SoundEnabled guard off

    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    st.fill(screen, sizeof(StGameStatsScreen));

    StPlayerStats *playerStats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(playerStats, 4 * sizeof(StPlayerStats));
    StPlayerStats *dispStats = (StPlayerStats *)st.buf(2, 4 * sizeof(StPlayerStats));
    st.fill(dispStats, 4 * sizeof(StPlayerStats));
    StPlayerStats *stepInc = (StPlayerStats *)st.buf(3, 4 * sizeof(StPlayerStats));
    st.fill(stepInc, 4 * sizeof(StPlayerStats));

    screen->m_pPlayerStats = playerStats;
    screen->m_pDisplayedStats = dispStats;
    screen->m_pStepIncrements = stepInc;

    // local index kept in 0..3: the MOVSX negative path reads before the array
    // (heap territory) and cannot produce a deterministic fault here.
    screen->m_localPlayerIndex = (uint8_t)st.range(0, 3);
    screen->m_hasNonZeroTallyStep = (uint8_t)st.range(0, 1);
    if (st.range(0, 1))
        screen->m_tallyStepCount = (int32_t)st.range(0, 139);
    else
        screen->m_tallyStepCount = (int32_t)st.range(139, 142);
    if (st.range(0, 3) == 0)
        playerStats[screen->m_localPlayerIndex].m_nTotalScore = 0;

    st.call<StatsAdvanceTally_t>(screen);
}

// ---------------------------------------------------------------------------
// 0x00519120 CMultiplayerLobbySavedState_RestoreToScreen (fast-path gate)
// thiscall ECX = saved state ([0x005b7e44] objects), stack arg = screen, RET 4.
// Full path covered: both CSingleLineTextEdit_SetText loops run against the
// st_mpsetup.cpp mock edit (vtable slot 0 appends one char), the old team-string
// blocks are REAL heap blocks (Mem_Alloc'd in the body) so the free/realloc
// path is real; the fresh pointers are sentinelled after the call.
// ---------------------------------------------------------------------------
typedef void (__attribute__((thiscall)) *SavedStateRestore_t)(
    CMultiplayerLobbySavedState *, CMultiplayerSetupScreen *);

// mock edit vtable slot 0 (same recipe as st_mpsetup.cpp:64): append one char.
static void __attribute__((thiscall)) StStats_AddChar(CSingleLineTextEdit *e, int ch)
{
    e->pszText[e->nLength++] = (char)ch;
    e->pszText[e->nLength] = 0;
}
static void *g_StStatsEditVtbl[1] = { (void *)&StStats_AddChar };
// st.buf has only slots 0..7: the eight mock edits live 4-per-buffer.
#define kStStatsEditStride (sizeof(CSingleLineTextEdit) + 32)
static CSingleLineTextEdit *StStats_MakeEdit(uint8_t *area, int i)
{
    uint8_t *m = area + i * kStStatsEditStride;
    CSingleLineTextEdit *e = (CSingleLineTextEdit *)m;
    e->vtable = g_StStatsEditVtbl;
    e->pszText = (char *)(m + sizeof(CSingleLineTextEdit));
    return e;
}

RE_SELFTEST(0x00519120, "CMultiplayerLobbySavedState_RestoreToScreen", 60)   // Q52 diet (136d)
{
    st.ignore(0x0056f920, 0x400);       // SmartHeap control block at 0x0056f92c..: heap handle,
                                        // arena cursors, live-bytes high-water (0x0056f974,
                                        // 0x0056fbee) - all heap-internal bookkeeping

    CMultiplayerLobbySavedState *sv =
        (CMultiplayerLobbySavedState *)st.buf(0, sizeof(CMultiplayerLobbySavedState));
    st.fill(sv, sizeof(CMultiplayerLobbySavedState));
    CMultiplayerSetupScreen *s =
        (CMultiplayerSetupScreen *)st.buf(1, sizeof(CMultiplayerSetupScreen));
    st.fill(s, sizeof(CMultiplayerSetupScreen));

    sv->m_bIsValid = 1;
    uint32_t sp = st.range(0, 1);       // half the cases mismatch -> early return
    sv->m_bIsSinglePlayer = (uint8_t)sp;
    s->m_bIsSinglePlayer = (uint8_t)(sp ^ st.range(0, 1));

    uint8_t *nameEdits = (uint8_t *)st.buf(2, 4 * kStStatsEditStride);
    uint8_t *teamEdits = (uint8_t *)st.buf(3, 4 * kStStatsEditStride);

    // cap the 20-byte source strings so SetText appends at most 20 chars into
    // the mock's 32-byte text area and strlen is bounded.
    for (int i = 0; i < 4; i++) {
        sv->m_aszPlayerNames[i][st.range(0, 19)] = 0;
        sv->m_aszTeamEditNames[i][st.range(0, 19)] = 0;
        sv->m_aszTeamStrings[i][st.range(0, 19)] = 0;
        s->m_apNameEdits[i] = StStats_MakeEdit(nameEdits, i);
        s->m_apTeamEdits[i] = StStats_MakeEdit(teamEdits, i);
        char *old = (char *)Mem_Alloc(20);      // real heap block -> free path is real
        strcpy(old, "oldString");
        s->m_aTeamStrings[i].pszCurrent = old;
    }

    st.call<SavedStateRestore_t>(sv, s);

    for (int i = 0; i < 4; i++)         // fresh heap pointer differs per side
        s->m_aTeamStrings[i].pszCurrent =
            s->m_aTeamStrings[i].pszCurrent ? (char *)1 : (char *)0;
}

// ---------------------------------------------------------------------------
// 0x005194d0 CGameStatsScreen_Constructor (fast-path gate)
// thiscall ECX = 0-byte object, RET 0, returns this. The real callees run:
// CSpriteSurface_Ctor (zeroes +0x38), Mem_Alloc x2, CDaveArchive_ClearDirectoryPointers
// (writes only [0x005b76f0+0xe0], self-tested in st_image_util.cpp) and
// CGameStatsScreen_InitCampaignSavegameFortPaths 0x0051aed0 (STILL ORIGINAL code -
// both sides run the same body over the zeroed startup .data). Fresh pointers
// sentinelled; the NULLed pointer fields are NOT (they must end up NULL).
// ---------------------------------------------------------------------------
typedef StGameStatsScreen *(__attribute__((thiscall)) *StatsCtor_t)(StGameStatsScreen *);
RE_SELFTEST(0x005194d0, "CGameStatsScreen_Constructor", 60)   // Q52 diet (136d)
{
    st.ignore(0x0056f920, 0x400);       // SmartHeap control block at 0x0056f92c..: heap handle,
                                        // arena cursors, live-bytes high-water (0x0056f974,
                                        // 0x0056fbee) - all heap-internal bookkeeping

    StGameStatsScreen *o = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    st.fill(o, sizeof(StGameStatsScreen));

    StGameStatsScreen *r = st.call<StatsCtor_t>(o);
    st.ret(r);                          // must return the same st.buf address

    o->m_pPlayerStats  = o->m_pPlayerStats  ? (StPlayerStats *)1 : (StPlayerStats *)0;
    o->m_pTeamStats    = o->m_pTeamStats    ? (StTeamStats *)1   : (StTeamStats *)0;
}

// ---------------------------------------------------------------------------
// 0x00519560 CGameStatsScreen_Destructor (fast-path gate)
// thiscall ECX = self, RET 0. All five pointer fields are REAL heap blocks
// allocated in the body, so every Mem_Free is genuine; the dtor nulls them
// (compared). The sprite at +0x38 is zeroed so CSpriteSurface_Dtor takes its
// no-surface path; [0x005b9cd4] points into an st.buf so the +4 clear is
// compared, and FreeAllLoadedChunks runs over the zeroed startup archive.
// ---------------------------------------------------------------------------
typedef void (__attribute__((thiscall)) *StatsDtor_t)(StGameStatsScreen *);
RE_SELFTEST(0x00519560, "CGameStatsScreen_Destructor", 60)   // Q52 diet (136d)
{
    st.ignore(0x0056f920, 0x400);       // SmartHeap control block at 0x0056f92c..: heap handle,
                                        // arena cursors, live-bytes high-water (0x0056f974,
                                        // 0x0056fbee) - all heap-internal bookkeeping

    StGameStatsScreen *o = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    st.fill(o, sizeof(StGameStatsScreen));
    uint8_t *mstate = (uint8_t *)st.buf(1, 0x40);
    st.fill(mstate, 0x40);
    *(volatile uint8_t **)0x005b9cd4 = mstate;              // g_pMouseState_5b9cd4

    memset(&o->m_backdropSprite, 0, sizeof(CSpriteSurface));

    o->m_pPlayerStats     = (StPlayerStats *)Mem_Alloc(4 * sizeof(StPlayerStats));
    o->m_pTeamStats       = (StTeamStats *)Mem_Alloc(4 * sizeof(StTeamStats));
    o->m_pDisplayedStats  = (StPlayerStats *)Mem_Alloc(4 * sizeof(StPlayerStats));
    o->m_pColumnX         = (int32_t *)Mem_Alloc(0x100);
    o->m_pStepIncrements  = (StPlayerStats *)Mem_Alloc(4 * sizeof(StPlayerStats));

    st.call<StatsDtor_t>(o);

    st.ret((uint32_t)mstate[4]);        // 0 iff the dtor cleared byte +4
}

// ---------------------------------------------------------------------------
// 0x0051ad30 CGameStatsScreen_CalculateAccuracyAndTotalScores
// thiscall ECX=self, RET 0. Accuracy %, bonuses/penalties and the FPU score
// total per player, running MVP into +0x04. Objective count from the constant
// table 0x0056d674 indexed by (int16)[0x005bb400] (g_wCurrentBiomeId), set
// before the call on BOTH sides. Pure read/compute: no heap, no ignores.
// (P108h test; the differential arbitrates the (diff/1000)*2 timeBonus and
// the g_Double_53dbd8/e0/e8 FPU accumulation.)
// ---------------------------------------------------------------------------
typedef void (__attribute__((thiscall)) *StatsCalcScores_t)(StGameStatsScreen *);
RE_SELFTEST(0x0051ad30, "CGameStatsScreen_CalculateAccuracyAndTotalScores", 300)
{
    *(volatile int16_t *)0x005bb400 = (int16_t)st.range(0, 15);   // g_wCurrentBiomeId

    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    st.fill(screen, sizeof(StGameStatsScreen));

    StPlayerStats *players = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(players, 4 * sizeof(StPlayerStats));

    screen->m_pPlayerStats = players;
    screen->m_mvpPlayerIndex = (uint8_t)st.range(0, 255);

    for (int i = 0; i < 4; ++i) {
        if (st.range(0, 3) == 0) {                          // accuracy divide-by-zero guard
            players[i].m_nShotsFired = 0;
            players[i].m_nShotsHit = 0;
        } else {
            players[i].m_nShotsFired = (int32_t)st.range(1, 1000);
            players[i].m_nShotsHit = (int32_t)st.range(0, (uint32_t)players[i].m_nShotsFired);
        }

        players[i].m_nMissionTimeSeconds = (int32_t)st.range(0, 3000);
        players[i].m_nTargetMissionTime = (int32_t)st.range(0, 3000);

        players[i].m_nObjective1Status = (int32_t)st.range(0, 2000) - 1000;
        players[i].m_nObjective2Status = (int32_t)st.range(0, 2000) - 1000;
        players[i].m_nObjective3Status = (int32_t)st.range(0, 2000) - 1000;

        players[i].m_nFloatstoneGathered = (int32_t)st.range(0, 2000);
        players[i].m_nOreGathered = (int32_t)st.range(0, 2000);
        players[i].m_nCrystalGathered = (int32_t)st.range(0, 2000);

        players[i].m_nEnemyFortValueKilled = (int32_t)st.range(0, 2000);
        players[i].m_nEnemyUnitValueKilled = (int32_t)st.range(0, 2000);

        players[i].m_nOwnUnitValueLost = (int32_t)st.range(0, 2000);
        players[i].m_nOwnFortValueLost = (int32_t)st.range(0, 2000);
    }

    st.call<StatsCalcScores_t>(screen);
}

// ---------------------------------------------------------------------------
// 0x0051aed0 CGameStatsScreen_InitCampaignSavegameFortPaths (P108i)
// thiscall ECX=self, RET 0. Guard g_DWord_544ea8 [0x00544ea8] != 0 and
// g_nGameType_5b9a1c [0x005b9a1c] == 1 (raw pre-call writes on both sides,
// the 0x00544eac idiom); the mission WORD [0x005bb400] (g_wCurrentBiomeId)
// picks which pair of the three char* slots at 0x0056d660/64/68 (written
// pre-call with st.buf strings on both sides) is strcpy'd into the LOCAL
// player's +0x71/+0x91; otherwise both are nulled for players 0..3. The
// differential arbitrates the 1/odd/even choice and the copy length (NUL incl.).
// ---------------------------------------------------------------------------
typedef void (__attribute__((thiscall)) *StatsInitFortPaths_t)(StGameStatsScreen *);
RE_SELFTEST(0x0051aed0, "CGameStatsScreen_InitCampaignSavegameFortPaths", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    screen->m_localPlayerIndex = (uint8_t)st.range(0, 3);

    char *s0 = (char *)st.buf(2, 32);
    char *s1 = (char *)st.buf(3, 32);
    char *s2 = (char *)st.buf(4, 32);
    st.fill(s0, 32); s0[st.range(0, 30)] = '\0'; s0[31] = '\0';
    st.fill(s1, 32); s1[st.range(0, 30)] = '\0'; s1[31] = '\0';
    st.fill(s2, 32); s2[st.range(0, 30)] = '\0'; s2[31] = '\0';
    *(volatile char **)0x0056d660 = s0;
    *(volatile char **)0x0056d664 = s1;
    *(volatile char **)0x0056d668 = s2;

    *(volatile int32_t *)0x00544ea8 = (int32_t)st.range(0, 1);   // g_DWord_544ea8
    *(volatile int32_t *)0x005b9a1c = (int32_t)st.range(0, 2);   // g_nGameType_5b9a1c
    *(volatile int16_t *)0x005bb400 = (int16_t)st.range(0, 5);   // g_wCurrentBiomeId

    st.call<StatsInitFortPaths_t>(screen);
}

// ---------------------------------------------------------------------------
// 0x0051b060/0a0/0e0/120/160 five adders, 0x0051b1a0/1d0/200/230/260/290/2c0
// seven setters (P108i). thiscall ECX=self, (player, delta/value), RET 8.
// Player kept 0..3 and g_NetSession_574644 [0x00574644] forced NULL pre-call
// both sides, so the op-3C/3D naked stubs in stats.cpp (EDX=player, RET 8 -
// asm-checked session 287) are never taken; the differential compares the
// single field write at +0x00..+0x30.
// ---------------------------------------------------------------------------
typedef void (__attribute__((thiscall)) *StatsStatOp_t)(StGameStatsScreen *, int32_t, int32_t);

// 135f: half the cases ARM the MP send tail (0x0040d970/9d0 -> 0x00414650) so the
// send-call blocks count. 135b precedent (st_net_sync.cpp:280): P[0] = session
// mock as the transport "this"; peerMask slot 0x005745b8 = 0 makes 0x00414650
// return 1 at 0x004148a5 after reading only *(&peerMask) (asm 0x0041465a-63,
// cited in st_net_sync.cpp:253); gate 0x00573d38 = 1 keeps the malloc'ing
// NetOpcodeTable_Initialize 0x00407520 out; the wire table slot 0x00573d3c is
// an st.buf so the [tbl+0x3c] byte and the PUSHed ECX high address bits
// (0040d9ae MOV CL,[EAX+0x3c] leaves them from the table pointer) are the same
// on both sides. Slots 3/4/5 stay free in every body using this helper.
static void st_stats_arm_net(re_st_ctx &st)
{
    if ((st.rand() & 1) == 0) {
        *(volatile void **)0x00574644 = NULL;
        return;
    }
    uint8_t *pMgr  = (uint8_t *)st.buf(3, 8);
    uint8_t *pSess = (uint8_t *)st.buf(4, 0x320);
    uint8_t *wire  = (uint8_t *)st.buf(5, 0x60);
    *(volatile uint32_t *)pMgr = (uint32_t)(uintptr_t)pSess;
    *(volatile void **)0x00574644 = (void *)pMgr;
    *(volatile uint32_t *)0x005745b8 = 0;
    *(volatile int32_t *)0x00573d38 = 1;
    *(volatile void **)0x00573d3c = (void *)wire;
}

RE_SELFTEST(0x0051b060, "CGameStatsScreen_AddShotsFired", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b0a0, "CGameStatsScreen_AddShotsHit", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b0e0, "CGameStatsScreen_AddFloatstoneGathered", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b120, "CGameStatsScreen_AddOreGathered", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b160, "CGameStatsScreen_AddCrystalGathered", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b1a0, "CGameStatsScreen_SetEnemyUnitsKilled", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b1d0, "CGameStatsScreen_SetEnemyUnitValueKilled", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b200, "CGameStatsScreen_SetEnemyFortsKilled", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b230, "CGameStatsScreen_SetEnemyFortValueKilled", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b260, "CGameStatsScreen_SetOwnUnitsLost", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b290, "CGameStatsScreen_SetOwnUnitValueLost", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b2c0, "CGameStatsScreen_SetOwnFortsLost", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b2f0, "CGameStatsScreen_SetOwnFortValueLost", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

// ---------------------------------------------------------------------------
// I57 chunk 1 (P109a, session 292): 0x0051b320/350/380/3b0/3e0 five player
// setters (+0x20..+0x30), 0x0051b420/4a0/520 objective setters (player
// +0x34/38/3c AND team +0x40/44/48), 0x0051b5a0/5d0 victory +0x40 /
// mission-time +0x44, 0x0051b600/640/680 team setters (TeamStats
// +0x00/04/08). Same thiscall shape; g_NetSession_574644 [0x00574644] forced
// NULL pre-call both sides, so the op-3C/3E stubs never fire. The objective
// setters read teamId +0x55 with MOVSX to index m_pTeamStats (0x4c stride),
// so that one byte is pinned to 0..3 for the chosen player. The -1-gated
// fns (0x0051b3e0/600/640/680: CMP EDX,-1 / JZ at 0x0051b3e5/0051b605 etc.)
// also get index -1 in a quarter of the cases (whole body skipped). The HUD
// gate [0x005b6dfc] is not forced: the CALL 0x0047e960 it may reach is the
// SAME original code on both sides, so it cannot diverge.
// ---------------------------------------------------------------------------
RE_SELFTEST(0x0051b320, "CGameStatsScreen_SetShotsFired", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b350, "CGameStatsScreen_SetShotsHit", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b380, "CGameStatsScreen_SetFloatstoneGathered", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b3b0, "CGameStatsScreen_SetOreGathered", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b3e0, "CGameStatsScreen_SetCrystalGathered", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    int32_t idx = (st.range(0, 3) == 0) ? -1 : (int32_t)st.range(0, 3);
    st.call<StatsStatOp_t>(screen, idx, (int32_t)st.rand());
}

RE_SELFTEST(0x0051b420, "CGameStatsScreen_SetObjective1Status", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    StTeamStats *teams = (StTeamStats *)st.buf(2, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    st.fill(teams, 4 * sizeof(StTeamStats));
    screen->m_pPlayerStats = stats;
    screen->m_pTeamStats = teams;
    int32_t player = (int32_t)st.range(0, 3);
    stats[player].m_teamId = (uint8_t)st.range(0, 3);
    // 135f: half the cases open the HUD gate (0x005b6dfc != 0) so the
    // CALL 0x0047e960(2) block 0x0051b445 runs: it reads global
    // [0x005b6f50] (screen id, unchanged both sides) and writes
    // [ECX+0x48] = 1 into the mock below (st.buf(5); the armed-net wire
    // buffer uses only +0x00..0x5f, and 0x00414650 with peerMask 0 never
    // dereferences the session mock).
    uint8_t *hud = (uint8_t *)st.buf(5, 0x100);
    *(volatile void **)0x005b6dfc = (st.rand() & 1) ? (void *)hud : (void *)NULL;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, player, (int32_t)st.rand());
}

RE_SELFTEST(0x0051b4a0, "CGameStatsScreen_SetObjective2Status", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    StTeamStats *teams = (StTeamStats *)st.buf(2, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    st.fill(teams, 4 * sizeof(StTeamStats));
    screen->m_pPlayerStats = stats;
    screen->m_pTeamStats = teams;
    int32_t player = (int32_t)st.range(0, 3);
    stats[player].m_teamId = (uint8_t)st.range(0, 3);
    // 135f: half the cases open the HUD gate (0x005b6dfc != 0) so the
    // CALL 0x0047e960(2) block 0x0051b445 runs: it reads global
    // [0x005b6f50] (screen id, unchanged both sides) and writes
    // [ECX+0x48] = 1 into the mock below (st.buf(5); the armed-net wire
    // buffer uses only +0x00..0x5f, and 0x00414650 with peerMask 0 never
    // dereferences the session mock).
    uint8_t *hud = (uint8_t *)st.buf(5, 0x100);
    *(volatile void **)0x005b6dfc = (st.rand() & 1) ? (void *)hud : (void *)NULL;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, player, (int32_t)st.rand());
}

RE_SELFTEST(0x0051b520, "CGameStatsScreen_SetObjective3Status", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    StTeamStats *teams = (StTeamStats *)st.buf(2, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    st.fill(teams, 4 * sizeof(StTeamStats));
    screen->m_pPlayerStats = stats;
    screen->m_pTeamStats = teams;
    int32_t player = (int32_t)st.range(0, 3);
    stats[player].m_teamId = (uint8_t)st.range(0, 3);
    // 135f: half the cases open the HUD gate (0x005b6dfc != 0) so the
    // CALL 0x0047e960(2) block 0x0051b445 runs: it reads global
    // [0x005b6f50] (screen id, unchanged both sides) and writes
    // [ECX+0x48] = 1 into the mock below (st.buf(5); the armed-net wire
    // buffer uses only +0x00..0x5f, and 0x00414650 with peerMask 0 never
    // dereferences the session mock).
    uint8_t *hud = (uint8_t *)st.buf(5, 0x100);
    *(volatile void **)0x005b6dfc = (st.rand() & 1) ? (void *)hud : (void *)NULL;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, player, (int32_t)st.rand());
}

RE_SELFTEST(0x0051b5a0, "CGameStatsScreen_SetPlayerVictoryFlag", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b5d0, "CGameStatsScreen_SetPlayerMissionTime", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *stats = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(stats, 4 * sizeof(StPlayerStats));
    screen->m_pPlayerStats = stats;
    st_stats_arm_net(st);
    st.call<StatsStatOp_t>(screen, (int32_t)st.range(0, 3), (int32_t)st.rand());
}

RE_SELFTEST(0x0051b600, "CGameStatsScreen_SetTeamEnemyUnitsKilled", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StTeamStats *teams = (StTeamStats *)st.buf(1, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(teams, 4 * sizeof(StTeamStats));
    screen->m_pTeamStats = teams;
    st_stats_arm_net(st);
    int32_t idx = (st.range(0, 3) == 0) ? -1 : (int32_t)st.range(0, 3);
    st.call<StatsStatOp_t>(screen, idx, (int32_t)st.rand());
}

RE_SELFTEST(0x0051b640, "CGameStatsScreen_SetTeamEnemyFortsKilled", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StTeamStats *teams = (StTeamStats *)st.buf(1, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(teams, 4 * sizeof(StTeamStats));
    screen->m_pTeamStats = teams;
    st_stats_arm_net(st);
    int32_t idx = (st.range(0, 3) == 0) ? -1 : (int32_t)st.range(0, 3);
    st.call<StatsStatOp_t>(screen, idx, (int32_t)st.rand());
}

RE_SELFTEST(0x0051b680, "CGameStatsScreen_SetTeamOwnUnitsLost", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StTeamStats *teams = (StTeamStats *)st.buf(1, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(teams, 4 * sizeof(StTeamStats));
    screen->m_pTeamStats = teams;
    st_stats_arm_net(st);
    int32_t idx = (st.range(0, 3) == 0) ? -1 : (int32_t)st.range(0, 3);
    st.call<StatsStatOp_t>(screen, idx, (int32_t)st.rand());
}

// ---------------------------------------------------------------------------
// I57 P109b/P109c (session 294): 0x0051b6c0 SetTeamOwnFortsLost, the three
// Record* hit-fitters 0x0051b700/0x0051b850/0x0051b9f0, 0x0051bb90
// GetTeamDispName, 0x0051bc00 GetActiveSlotOrDefault, 0x0051bc20
// ResetAllMatchCounters.
// ---------------------------------------------------------------------------
typedef void (__attribute__((thiscall)) *RecordFort_t)(StGameStatsScreen *, uint8_t, uint8_t);
typedef void (__attribute__((thiscall)) *RecordValue_t)(StGameStatsScreen *, uint8_t, uint8_t, int32_t);
typedef const char *(__attribute__((thiscall)) *GetTeamDispName_t)(StGameStatsScreen *, char);
typedef int32_t (__attribute__((stdcall)) *SlotOrDefault_t)(int32_t, int32_t);
typedef void (__attribute__((thiscall)) *ResetCounters_t)(StGameStatsScreen *);

// 0x0051b6c0 SetTeamOwnFortsLost (thiscall self,int team,int value, RET 8):
// exact sibling of the three team setters above (team -1 guard, gate [0x574644]).
RE_SELFTEST(0x0051b6c0, "CGameStatsScreen_SetTeamOwnFortsLost", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StTeamStats *teams = (StTeamStats *)st.buf(1, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(teams, 4 * sizeof(StTeamStats));
    screen->m_pTeamStats = teams;
    st_stats_arm_net(st);
    int32_t idx = (st.range(0, 3) == 0) ? -1 : (int32_t)st.range(0, 3);
    st.call<StatsStatOp_t>(screen, idx, (int32_t)st.rand());
}

// victim/killer byte codes exercised per call: plain 0..3 (player + team from
// +0x55), 0x10|nib (team-only) and 0xff (none) - picked below from r=0/1/2.
// m_teamId pinned to 0..3 so the team index stays inside the 4-team buffer
// (the original has NO range check on it, same as the repo setters note).

// 0x0051b700 RecordFortDestruction (thiscall self, byte victim, byte killer, RET 8)
RE_SELFTEST(0x0051b700, "CGameStatsScreen_RecordFortDestruction", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *players = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    StTeamStats *teams = (StTeamStats *)st.buf(2, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(players, 4 * sizeof(StPlayerStats));
    st.fill(teams, 4 * sizeof(StTeamStats));
    for (int i = 0; i < 4; i++)
        players[i].m_teamId = (uint8_t)st.range(0, 3);
    screen->m_pPlayerStats = players;
    screen->m_pTeamStats = teams;
    st_stats_arm_net(st);
    *(volatile void **)0x005b6dfc = NULL;
    uint32_t rv = st.range(0, 2), rk = st.range(0, 2);
    uint8_t victim = (uint8_t)((rv == 0) ? st.range(0, 3) : (rv == 1) ? (0x10 | st.range(0, 3)) : 0xff);
    uint8_t killer = (uint8_t)((rk == 0) ? st.range(0, 3) : (rk == 1) ? (0x10 | st.range(0, 3)) : 0xff);
    st.call<RecordFort_t>(screen, victim, killer);
}

// 0x0051b850 RecordUnitDestruction (thiscall self, byte, byte, int value, RET 0xc)
RE_SELFTEST(0x0051b850, "CGameStatsScreen_RecordUnitDestruction", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *players = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    StTeamStats *teams = (StTeamStats *)st.buf(2, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(players, 4 * sizeof(StPlayerStats));
    st.fill(teams, 4 * sizeof(StTeamStats));
    for (int i = 0; i < 4; i++)
        players[i].m_teamId = (uint8_t)st.range(0, 3);
    screen->m_pPlayerStats = players;
    screen->m_pTeamStats = teams;
    st_stats_arm_net(st);
    uint32_t rv = st.range(0, 2), rk = st.range(0, 2);
    uint8_t victim = (uint8_t)((rv == 0) ? st.range(0, 3) : (rv == 1) ? (0x10 | st.range(0, 3)) : 0xff);
    uint8_t killer = (uint8_t)((rk == 0) ? st.range(0, 3) : (rk == 1) ? (0x10 | st.range(0, 3)) : 0xff);
    st.call<RecordValue_t>(screen, victim, killer, (int32_t)st.range(0, 10000));
}

// 0x0051b9f0 RecordFortValueDamage (thiscall self, byte, byte, int value, RET 0xc)
RE_SELFTEST(0x0051b9f0, "CGameStatsScreen_RecordFortValueDamage", 300)
{
    // F7/A945m: 0x0051ba16/0x0051ba4a index PlayerStats with MOVSX of the RAW byte, and
    // the team guards only skip -1 (CMP EDX,-1/JZ 0x0051bac2/0x0051bafe), so teamIds of
    // 0xfe write TeamStats[-2]. Both arrays are CENTRED so those accesses stay in-bounds:
    // victim/killer 0x80..0x83 decode to player indices -128..-125 (= playersAll[0..3]).
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *playersAll = (StPlayerStats *)st.buf(1, 132 * sizeof(StPlayerStats));
    StPlayerStats *players = playersAll + 128;
    StTeamStats *teamsAll = (StTeamStats *)st.buf(2, 134 * sizeof(StTeamStats));
    StTeamStats *teams = teamsAll + 128;   // teams[-2] -> 126, teams[3] -> 131, in-bounds
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(playersAll, 132 * sizeof(StPlayerStats));
    st.fill(teamsAll, 134 * sizeof(StTeamStats));
    for (int i = 0; i < 4; i++)
        players[i].m_teamId = (uint8_t)st.range(0, 3);
    for (int i = 0; i < 4; i++)            // the teamId read at negative player indices
        playersAll[i].m_teamId = (uint8_t)(st.range(0, 1) ? 0xfe : st.range(0, 3));
    screen->m_pPlayerStats = players;      // (int8_t)0x80..0x83 -> playersAll[0..3]
    screen->m_pTeamStats = teams;          // teamId 0xfe -> TeamStats[-2] = teamsAll[126]
    st_stats_arm_net(st);
    uint32_t rv = st.range(0, 3), rk = st.range(0, 3);
    uint8_t victim = (uint8_t)((rv == 0) ? st.range(0, 3) : (rv == 1) ? (0x10 | st.range(0, 3))
                            : (rv == 2) ? (0x80 | st.range(0, 3)) : 0xff);
    uint8_t killer = (uint8_t)((rk == 0) ? st.range(0, 3) : (rk == 1) ? (0x10 | st.range(0, 3))
                            : (rk == 2) ? (0x80 | st.range(0, 3)) : 0xff);
    st.call<RecordValue_t>(screen, victim, killer, (int32_t)st.range(0, 10000));
}

// 0x0051bb90 GetTeamDispName (thiscall self, char teamId, RET 4): returns a
// pointer into one of the test buffers or the fixed fallbacks (0x00574bf8,
// [teamId*4+0x0056f038]) - st.ret records the pointer value itself.
RE_SELFTEST(0x0051bb90, "CGameStatsScreen_GetTeamDispName", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *players = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    StTeamStats *teams = (StTeamStats *)st.buf(2, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(players, 4 * sizeof(StPlayerStats));
    st.fill(teams, 4 * sizeof(StTeamStats));
    players[0].m_szPlayerName[19] = 0;                                    // returned by value when 1 player
    for (int i = 0; i < 4; i++)
    {
        teams[i].m_szTeamName[47] = 0;                                    // name must be in-bounds either way
        players[i].m_teamId = (uint8_t)st.range(0, 3);
    }
    screen->m_pPlayerStats = players;
    screen->m_pTeamStats = teams;
    screen->m_numActivePlayers = (uint8_t)st.range(0, 4);                 // 1 selects the player-0 name
    char teamId = (char)(int8_t)(st.range(0, 4) - 1);                     // -1..3
    st.ret(st.call<GetTeamDispName_t>(screen, teamId));
}

// 0x0051bc00 GetActiveSlotOrDefault (stdcall int slot, int unused, RET 8):
// g_NetSession slot set non-NULL without ever being dereferenced (0x0051bc00
// only TESTs it).
RE_SELFTEST(0x0051bc00, "CGameStatsScreen_GetActiveSlotOrDefault", 300)
{
    int32_t slot = (int32_t)st.rand();
    int32_t unused = (int32_t)st.rand();
    *(volatile void **)0x00574644 = (st.range(0, 1) == 0) ? NULL : (void *)(uintptr_t)0x11110000;
    st.ret(st.call<SlotOrDefault_t>(slot, unused));
    st_stats_arm_net(st);
}

// 0x0051bc20 ResetAllMatchCounters (thiscall self, RET 0): pure stores over the
// two 4-entry arrays; which fields keep data is what the diff arbitrates.
RE_SELFTEST(0x0051bc20, "CGameStatsScreen_ResetAllMatchCounters", 300)
{
    StGameStatsScreen *screen = (StGameStatsScreen *)st.buf(0, sizeof(StGameStatsScreen));
    StPlayerStats *players = (StPlayerStats *)st.buf(1, 4 * sizeof(StPlayerStats));
    StTeamStats *teams = (StTeamStats *)st.buf(2, 4 * sizeof(StTeamStats));
    st.fill(screen, sizeof(StGameStatsScreen));
    st.fill(players, 4 * sizeof(StPlayerStats));
    st.fill(teams, 4 * sizeof(StTeamStats));
    screen->m_pPlayerStats = players;
    screen->m_pTeamStats = teams;
    st.call<ResetCounters_t>(screen);
}

// ---------------------------------------------------------------------------
// M136ad concrete skips for the render/init hooks (the callee lists below are
// Ghidra get_function_calls output read THIS session; call_site addresses are
// its direct evidence). Each function was checked against the asm instead
// (the rebuild banners in src/game/stats.cpp).
//
// RE_SELFTEST_SKIP(0x005195f0): CGameStatsScreen_TickAndRender is a whole
// screen frame - InitScreenLayoutAndSurface (CALL 0051960d), the three render
// rows (00519675/9690/96a6), real CD-ROM reverify CDRom_ReverifySetupFiles
// (CALL 0x00522e80 at 00519752), CMultiplayerSetupScreen heap construct/free
// through CRT operator new/free (CALL 0x00523220 at 00519721/7c2/834, CALL
// 0x00523420 at 005197d5/847), CSpriteSurface_Dtor 005199b6 +
// CDaveArchive_FreeAllLoadedChunks 005199ae, and kernel32
// Enter/LeaveCriticalSection through COMPUTED_CALL (00519875/89b/9d1) -
// arming a body inside a kernel CRITICAL_SECTION is the known selftest-hang
// class; not arming.
//
// RE_SELFTEST_SKIP(0x005199f0): InitScreenLayoutAndSurface calls rand
// (0x005283a0) at 00519b14/00519b29, loads real files (File_ResolveAssetPath
// at 00519b60 -> CDaveArchive_OpenAndReadDirectory 00519b6e -> SpriteSheet_
// Load3 00519b80 for ScoreArt.blk), needs the live font manager
// (CFontManager_SelectAndLoadFont 00519b8f/00519c19, GetStringWidth
// 00519bac/c56/c80), TintSurfaceRectWithFeather 00519cf4 on surfaces and the
// main-menu bail path RenderMainMenuScreen 00519a5f (DirectDraw), plus
// kernel32 CS 00519a2d/39.
//
// RE_SELFTEST_SKIP(0x00519d40): CGameStatsScreen_RenderRowLabelsAndHeaders -
// CFontManager_SelectAndLoadFont 0x004ff140 (CALL at 00519d51) then 14 x
// CFontManager_DrawTextLine 0x004ffc10 (CALLs 00519df3..0051a042) drawing
// through the live font manager + back-buffer surface; same family as the
// 0x0051a060 skip below.
//
// RE_SELFTEST_SKIP(0x0051aab0): CGameStatsScreen_RenderTitleAndObjective-
// Statuses - CFontManager_SelectAndLoadFont at 0051aad6/b137/abc6/abe8/ac3d/
// ac5f/acb4/acd6 and CFontManager_DrawTextLine at 0051ab2a/ac07/ac7e/acf5;
// needs the live font manager and surface.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// M136ad concrete skips for the four CLoadingProgressBar hooks in this file
// (bodies read IN FULL at decomp/strat_all.asm 367009..367996 in the rebuild
// sessions; call-site evidence quoted from the src banners, verified against
// the same ranges this session where re-cited):
//
// RE_SELFTEST_SKIP(0x0051bed0): CLoadingProgressBar_Constructor queries the
// HKLM value "KMissionHash<id>" under "Software\\Kodiak Interactive\\
// Stratosphere\\1.00.000" (Hook_RegCreateKey CALL 0x0041ab20 at
// 0x0051bf36..4a, CRegistryKey_QueryValue 0x0051bf9a..ac) - a real registry
// read from the selftest child cannot be made equal on both sides - then
// DisplaySplashBitmap through DirectDraw (0x0051c02c..36) and registers a VFS
// listener (CALL 0x004de2f0 at 0x0051c06e).
//
// RE_SELFTEST_SKIP(0x0051c090): CLoadingProgressBar_Destructor fills the
// back buffer through the DDraw vtable chain (DDrawUtil_GetSurfaceRect on
// [0x005fe230] at 0x0051c0a7..b1, SafeBltWithRetry CALL 0x0051cf50 at
// 0x0051c104/0x0051c159, PresentBackBuffer CALL 0x00425530 at 0x0051c109),
// calls primary-surface vtable +0x7c / Release +0x08 (0x0051c177/0x0051c187)
// and writes the HKLM hash value (CRegistryKey_SetValue at 0x0051c22b).
//
// RE_SELFTEST_SKIP(0x0051c2b0): CLoadingProgressBar_AdvanceBarPixels draws
// the bar/border through the same DDraw chain: four FillRect calls
// (0x0051c37e/91/a2/af -> 0x0051ce50, which blits [0x005fe230] via
// SafeBltWithRetry vtable slots), the back-buffer Blt retry loops with vtable
// +0x14 (0x0051c483/cdf) and up to 200 retries that can CALL imp_Sleep
// [0x00600570] (0x0051c48c), plus PresentBackBuffer (0x0051c4fe). The pure
// RGB->pixel conversion half is separately covered by the 0x0051ced0
// ConvertRgbToSurfacePixel test in st_smack_player.cpp.
//
// RE_SELFTEST_SKIP(0x0051c530): CLoadingProgressBar_EnsureDefaultRegistry-
// Hashes runs its 78-mission loop against HKLM (Hook_RegCreateKey CALL at
// 0x0051cbb8..c6, CRegistryKey_QueryValue 0x0051cc1b..33, SetValue
// 0x0051ccb9..c7) - writing the user's registry from a selftest child is not
// allowed; the table and loop were checked line-by-line against
// decomp/strat_all.asm 367603..367868 in session 295.
//
// RE_SELFTEST_SKIP(0x0051cd00): CLoadingProgressBar_DisplaySplashBitmap loads
// the splash through the DirectDraw factory ([0x005fe224] fastcall CALL at
// 0x0051cd2a..33), then back-buffer Blt retry loops (vtable +0x14 at
// 0x0051cd77/0x0051cddf), PresentBackBuffer (0x0051cdab) and imp_Sleep
// (CALL [0x00600570] with 8/16 ms at 0x0051cdcc/95/df9).
// ---------------------------------------------------------------------------

// 0x0051c250 CLoadingProgressBar_MaybeAdvanceBar (M142l-7, session 575): the
// gap-LAB at vtable 0x0053dc04 slot +0 (loading_bar.h:10; the .rdata cell
// filler_0053dc04_4, rdata.c:3313, is its only reference). Both timeGetTime
// calls must be pinned: the 1998 side reaches timeGetTime through the game's
// IAT slot [0x006007b0] (0x0051c26f/0x0051c29c MOV EBX,[0x006007b0] / CALL
// *EBX) while the rebuild calls it directly (stats.cpp, component.cpp:2118
// idiom), so BOTH the game slot and dinput.dll's own __imp_timeGetTime are
// redirected to one fixed stub (idiom from st_d3dapp.cpp:4396-4418, read THIS
// session). Fixture: the bar object (0xc4, loading_bar.h) with
// m_stepHashIncrement (+0x30) never 0 and all hash values < 0x20000 so the
// threshold walk (loop 0x0051c286-91, uint32) terminates; m_nextTickTime
// (+0x3c) armed open (0) / closed (0xffffffff); the nested
// CLoadingProgressBar_AdvanceBarPixels runs its inert tail only:
// m_bNeedsBorderDraw (+0xac) = 0 skips the border block (0x0051c2b9 gate),
// m_barFillRect/m_barRect (+0x0c..+0x27) = 0 pin the clamp and close the
// Blt gate (right > left at 0x0051c455), and g_pBackBufferSurf2 [0x005fe230]
// is 0 in the harness (TEST EBX / JZ 0x0051c51f at 0x0051c44d).
extern "C" void *st_sts_imp_timeGetTime asm("__imp__timeGetTime@0");
static uint32_t re_st_sts_fixedTimeGetTime(void) { return 0x11223344u; }
static uint32_t st_stsSavedTimeIat;
static void *st_stsSavedOurIat;
static DWORD st_stsOurIatOldProt;
static void st_stsPinTime(void)
{
    st_stsSavedTimeIat = *(uint32_t *)(uintptr_t)0x006007b0;
    *(uint32_t *)(uintptr_t)0x006007b0 = (uint32_t)(uintptr_t)&re_st_sts_fixedTimeGetTime;
    VirtualProtect(&st_sts_imp_timeGetTime, sizeof st_sts_imp_timeGetTime, PAGE_READWRITE,
                   &st_stsOurIatOldProt);
    st_stsSavedOurIat = st_sts_imp_timeGetTime;
    st_sts_imp_timeGetTime = (void *)&re_st_sts_fixedTimeGetTime;
}
static void st_stsRestoreTime(void)
{
    DWORD tmp;
    *(uint32_t *)(uintptr_t)0x006007b0 = st_stsSavedTimeIat;
    st_sts_imp_timeGetTime = st_stsSavedOurIat;
    VirtualProtect(&st_sts_imp_timeGetTime, sizeof st_sts_imp_timeGetTime,
                   st_stsOurIatOldProt, &tmp);
}
RE_SELFTEST(0x0051c250, "CLoadingProgressBar_MaybeAdvanceBar", 120)
{
    // STATIC, not st.buf: the two sides re-run the body and st.buf slot
    // addresses/content differ between the runs (session-575 targeted run:
    // the st.buf copy on the second side carried the first run's heap).
    static uint8_t bar[0x100];                        // CLoadingProgressBar is 0xc4
    for (int off = 0; off < 0x100; off += 4) *(uint32_t *)(bar + off) = 0;
    // Cells whose FINAL value is compared must be seeded deterministically
    // (st.rand is re-seeded per side); cells only read as gates can come from
    // st.range (per-run, both sides see the SAME gate value):
    //   +0x2c not read by this function, +0xac read at 0x0051c2b9 (kept 0),
    //   +0x30 read by the loop at 0x0051c283 (per-run step is fine),
    //   +0x34 gate value (0x0051c258), +0x38 initial gate (loop start cell -
    //     its FINAL value is compared, so seed it from st.rand),
    //   +0x3c gate (its final cell is ignored, see below),
    //   +0x0c..+0x13 fill.left/.top and +0x1c..+0x27 barRect: only read.
    *(uint32_t *)(bar + 0x2c) = st.range(0, 0x2000);       // m_expectedHash (not read)
    *(uint32_t *)(bar + 0x30) = 1 + st.range(1, 0x400);    // m_stepHashIncrement != 0
    *(uint32_t *)(bar + 0x34) = st.range(2, 0x8000);       // m_accumulatedHash (gate)
    *(uint32_t *)(bar + 0x38) = st.rand() & 0x7fffu;       // m_nextHashThreshold (seeded)
    *(uint32_t *)(bar + 0x3c) = st.range(4, 1) ? 0u : 0xffffffffu;  // tick gate arm
    *(uint32_t *)(bar + 0xac) = 0;                         // m_bNeedsBorderDraw off
    for (int off = 0x0c; off < 0x14; off += 4) *(uint32_t *)(bar + off) = 0;
    for (int off = 0x14; off < 0x2c; off += 4) *(uint32_t *)(bar + off) = st.rand();
    // m_barFillRect.right (+0x14) advances by the step count: with
    // barRect.right (+0x24) seeded, the clamp value can sit ABOVE the Blt gate
    // threshold (0x0051c455: right > left), so ignore +0x14 (a real Blt on a
    // garbage surface faults identically on both sides and stops before any
    // writable cell).
    st.ignore((uintptr_t)(bar + 0x14), 4);
    st_stsPinTime();
    // RET 0xc: three stack args (arg1/arg2 unused by the original, see the
    // body); arg3 = the hash increment (gate-only -> per-run st.range OK).
    st.call<void (__attribute__((thiscall)) *)(void *, int32_t, int32_t, uint32_t)>(
        bar, (int32_t)st.rand(), (int32_t)st.rand(), st.range(5, 0x8000));
    st_stsRestoreTime();
}

// ---------------------------------------------------------------------------
// M138h (Tier A asmc finding at 0x0051a0de): the original computes the column
// centre with 0051a0d2 MOV EBX,EDX / 0051a0de SAR EBX,0x1 (ARITHMETIC shift =
// floor for a negative m_colSpacing, int32_t at +0x20); the C had `/ 2`
// (truncating toward zero) - FIXED to `>> 1`. The adjacent 0051a0e4
// MOVSX ECX,word [0x005b75e0] matches the C (g_nScreenWidth_5b75e0 is declared
// int16_t in globals.h:2880, so the (int32_t) cast already sign-extends) ->
// asmc-ok. Not self-testable:
// RE_SELFTEST_SKIP(0x0051a060): CGameStatsScreen_RenderNumericStatColumns calls
// CFontManager_SelectAndLoadFont 0x004ff140 (pack asm: CALL at 0x0051a071/
// 0x0051a10e) and reads the font height through [mgr+8]+0x21d (0x0051a087-8a);
// all 8 erase cells blit through the pSurface vtable CALL [EAX+0x1c]
// (0x0051a13b..0x0051a348) and 0x004fff50 draws with the live font manager -
// the "NOT TESTABLE" block above; checked against the asm instead.
// ---------------------------------------------------------------------------
