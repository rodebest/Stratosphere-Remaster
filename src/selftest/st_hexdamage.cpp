// Hex damage (PT12, 2026-11-15): differential self-tests for the three hex-damage entry points
// rebuilt in src/game/world.cpp: 0x0049ce00 CFortress_ResolveHexOrComponentDamage, 0x0049ca70
// ApplySplashDamageAtHex and 0x0049ccb0 ApplyDirectDamageAtHex. Playtests never reached them
// (Run 10/11: no shot connected in any scenario), so these tests are their only run.
//
// Mock: a zeroed CFortress with a hex grid of up to 6 component images; the callees that run are
// original 1998 code on BOTH sides (no hooks are installed in the selftest process), so the mock
// keeps them on cheap, deterministic arms:
//   - CFortressComponent_ApplyDamage 0x00442e30: comp+0x3f0 != comp+0x3f4 (skips the 0x0043ca70
//     attribution + 0x005283a0 Crt_Rand arms), comp+0x448 != 0 (skips the timeGetTime stamp),
//     comp+0x624 = 0 (0x00443170 returns at once), comp+0x620 -> a zeroed block for 0x00443ce0.
//   - SoundSetChannelPos 0x005223c0: g_SoundMgr_5b78c8 -> a mock whose +0x394 cue table holds
//     0xffff words (returns at the first test).
//   - CFortress_ApplyDamageToHexRecursive 0x0049d3c0 (not testable: live-heap callees) is never
//     reached: an empty hex cell is only drawn when an attacker exists and fort flags bit 0x100 is
//     clear (the ce00 gate needs attacker == NULL or flags & 0x100 to call it).
//   - g_GameStats_5bc4a8 -> a stats mock in half the cases (0x0051bc00 / 0x0051b0a0 AddShotsHit);
//     g_NetSession_574644 stays NULL (the MP send arms are not reached).
// Compared: fort, comps, defs, attacker, hex and the whole .data/.bss (g_574ca8..g_574cb8 writes).
#include "../core/selftest.h"
#include "../game/component.h"
#include "../game/world.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace {

const int kComps = 6;
const size_t kCompSize = sizeof(CFortressComponent);

float hd_float(re_st_ctx &st)
{   // 1/6 raw bit patterns (NaN/Inf/huge), else a value around component health scales
    if (st.range(0, 5) == 0) { uint32_t r = st.rand(); float f; memcpy(&f, &r, 4); return f; }
    float v = (float)st.range(0, 4000u) * 0.25f;   // 0..1000
    return st.range(0, 7) ? v : -v;
}

struct HdMock {
    CFortress *fort;
    int32_t *hex;
    CProjectileOrEffect *atk;   // NULL or the attacker buffer
    float dmg;
};

// Builds the mock. edge = 1 keeps hex inside 1..30 so every neighbour of a splash stays in the grid.
HdMock hd_setup(re_st_ctx &st, int edge)
{
    HdMock m;
    CFortress *fort = (CFortress *)st.buf(0, sizeof(CFortress));
    uint8_t *comps = (uint8_t *)st.buf(1, kComps * kCompSize);
    uint8_t *defs = (uint8_t *)st.buf(2, kComps * 0x240);
    uint8_t *atk = (uint8_t *)st.buf(3, sizeof(CProjectileOrEffect));
    uint8_t *arch = (uint8_t *)st.buf(4, 0x100);
    uint8_t *snd = (uint8_t *)st.buf(5, 0x1200);   // sound mock + stats mock (+0x500)
    uint8_t *blk620 = (uint8_t *)st.buf(6, 0x2000);   // zeroed block for 0x00443ce0 (shared)
    int32_t *hex = (int32_t *)st.buf(7, 8);
    (void)blk620;

    // Sound manager mock: +0x394 -> cue table at +0x100 filled with 0xffff (no channel).
    memset(snd + 0x100, 0xff, 0x200);
    *(uint8_t **)(snd + 0x394) = snd + 0x100;
    g_SoundMgr_5b78c8 = (SoundManager *)(void *)snd;
    // Shot-stats mock (half the cases): 0x0051b0a0 adds to [[stats+0x28] + id*0xb4 + 0x24].
    *(uint8_t **)(snd + 0x500 + 0x28) = snd + 0x600;
    g_GameStats_5bc4a8 = st.range(0, 1) ? (void *)(snd + 0x500) : (void *)NULL;

    // Hex params (image 0.0f): seeded like the 0x0049d980 test so the u/v sums are real.
    k_f_5b745c = (float)((int32_t)st.range(0, 40u) - 20) * 0.5f + 0.25f;
    k_f_5b746c = (float)((int32_t)st.range(0, 40u) - 20) * 0.5f + 0.25f;
    k_f_5b7488 = (float)((int32_t)st.range(0, 40u) - 20) * 0.5f + 0.25f;

    // Attacker (2/3 of cases).
    const bool haveAtk = st.range(0, 2) != 0;
    CProjectileOrEffect *a = (CProjectileOrEffect *)(void *)atk;
    st.fill(atk, sizeof(CProjectileOrEffect));
    st.fill(arch, 0x100);
    arch[0x10] = (uint8_t)((int32_t)st.range(0, 7) - 1);   // weaponType -1..6: every switch arm
    a->arch = (ProjArchetype *)(void *)arch;
    a->ownerFort = st.range(0, 1) ? fort : (CFortress *)(void *)(arch + 0x80);
    a->collisionFlags = st.rand();
    a->ownerId = (int8_t)(st.range(0, 4) ? st.range(0, 0x1f) : 0xff);   // stats index stays in the mock

    // Fort fields the bodies read (rest zero; flags 0x100 gates tilt and the empty-hex arm).
    fort->flags = st.rand();
    fort->flags1d7c = st.range(0, 3) ? (st.rand() & ~2u) : st.rand();   // bit 2: damage zeroed
    fort->heading = hd_float(st) * 0.01f;
    fort->posX = hd_float(st);
    fort->posY = hd_float(st);
    fort->posZ = hd_float(st);
    fort->field2e8 = 0x2E82E8;
    fort->isActive = (int32_t)st.range(0, 1);
    fort->tiltPitch224 = hd_float(st) * 0.001f;
    fort->tiltRoll228 = hd_float(st) * 0.001f;
    fort->normMassBits1c30 = 0x3f800000u;   // 1.0f
    const bool nullOk = haveAtk && (fort->flags & 0x100u) == 0;   // see the header: no 0x0049d3c0

    for (int i = 0; i < kComps; ++i) {
        uint8_t *c = comps + i * kCompSize;
        uint8_t *d = defs + i * 0x240;
        CFortressComponent *cp = (CFortressComponent *)(void *)c;
        st.fill(d, 0x240);
        for (int k = 0; k < 4; ++k) { float f = hd_float(st) * 0.01f; memcpy(d + 0x5c + 4 * k, &f, 4); }
        *(int16_t *)(d + 0x48) = (int16_t)(st.range(0, 3) ? st.range(0, 0x40) : 0x30);   // 0x30 arm of 442e30
        float sz = (float)st.range(0, 10); memcpy(d + 0xc, &sz, 4);                      // death-cue 0/1/2
        cp->def = (CComponentDef *)(void *)d;
        cp->curHealth550 = hd_float(st);
        cp->unk444 = st.range(0, 5) == 0;
        *(uint32_t *)(c + 0x3f0) = 0x3F03F0u + i;
        cp->ownerFortress = st.range(0, 1) ? fort : (CFortress *)(void *)(arch + 0x80);
        *(uint32_t *)(c + 0x448) = 1;
        *(uint8_t **)(c + 0x620) = blk620;
        *(uint32_t *)(c + 0x624) = 0;
    }
    for (int x = 0; x < 32; ++x)
        for (int y = 0; y < 32; ++y) {
            uint32_t r = st.range(0, kComps);   // kComps -> empty cell
            if (r == (uint32_t)kComps && !nullOk) r = st.range(0, kComps - 1);
            fort->hexGrid[x][y] = (r == (uint32_t)kComps) ? 0
                                  : (int32_t)(uintptr_t)(comps + r * kCompSize);
            fort->hexFlags4784[x][y] = (int32_t)st.rand();   // splash neighbour mask (low 6 bits)
        }
    hex[0] = (int32_t)st.range(edge, 31 - edge);
    hex[1] = (int32_t)st.range(edge, 31 - edge);
    m.fort = fort;
    m.hex = hex;
    m.atk = haveAtk ? a : (CProjectileOrEffect *)NULL;
    m.dmg = hd_float(st);
    return m;
}

typedef void (__attribute__((thiscall)) *HexDamage_t)(CFortress *, const int32_t *, float, CProjectileOrEffect *);

} // namespace

RE_SELFTEST(0x0049ce00, "CFortress_ResolveHexOrComponentDamage", 500)
{
    HdMock m = hd_setup(st, 0);
    st.call<HexDamage_t>(m.fort, m.hex, m.dmg, m.atk);
}

RE_SELFTEST(0x0049ccb0, "ApplyDirectDamageAtHex", 400)
{
    HdMock m = hd_setup(st, 0);
    st.call<HexDamage_t>(m.fort, m.hex, m.dmg, m.atk);
}

RE_SELFTEST(0x0049ca70, "ApplySplashDamageAtHex", 400)
{
    HdMock m = hd_setup(st, 1);
    st.call<HexDamage_t>(m.fort, m.hex, m.dmg, m.atk);
}
