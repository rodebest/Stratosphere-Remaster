// Milestone 5 unit tests: modern_patch.ini parser and the timing/camera fix math.
// Compiled by tools/test/unit_tests.ps1 with the bundled 32-bit MinGW g++ (the same
// compiler build.ps1 uses - not a second build system) and run as a console exe.
// Linkage needs src/core/config.cpp + src/core/re.cpp (re_log).
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <windows.h>
#include "../src/core/config.h"
#include "../src/core/re.h"
#include "../src/core/timing_fix.h"
#include "../src/core/frame_pacer.h"
#include "../src/core/registry_fix.h"
#include "../src/core/thread_fix.h"
#include "../src/game/projectile.h"

// --- Table seam for the ADPCM A/B test (see the SOS_ADPCM_TABLES_HEAP note
// in msound.h); must be defined before including msound.h. g_adpcm_tables
// gets the shipped 0x3c00-byte table block copied out of original/strat.exe. ---
#define SOS_ADPCM_TABLES_HEAP
static uint16_t *g_adpcm_tables;
static inline const uint16_t *SOS_ADPCM_TABLE(uint16_t adpcmType)
{
    return g_adpcm_tables + (adpcmType == 1 ? 0x000u   // 0x00567dc4
                            : adpcmType == 2 ? 0x200u   // 0x005681c4 (+0x400 bytes)
                            : adpcmType == 4 ? 0xe00u   // 0x005699c4 (+0x1c00 bytes)
                            : 0x600u);                  // 0x005689c4 (+0x0c00 bytes; also the default)
}
#include "../src/game/msound.h"   // WacDecoderState + the inline SOS_DecompressADPCM under test

// M124f: the math/FPU compat entries live in crt_compat.cpp (a table-only
// module: tools/test/unit_tests.ps1 compiles config.cpp + re.cpp and cannot
// be edited to link a second object file - owner-owned tools), so this test
// TU #includes the source directly. All its statics/seams are visible then.
#include "../src/core/crt_compat.cpp"

// re.cpp's re_install_all calls the snapshot recorder (src/debug/snapshot_rec.cpp,
// not linked here: unit_tests.ps1 links config.cpp + re.cpp only). The tests never
// install hooks, so an empty stub is enough.
extern "C" void snaprec_install(void) {}

static int g_fail;
#define CHECK(cond, what)                                              \
    do {                                                               \
        if (!(cond)) { printf("FAIL %s (line %d)\n", what, __LINE__); g_fail++; } \
        else printf("ok   %s\n", what);                                \
        fflush(stdout); /* so a crash cannot hide which check ran last */ \
    } while (0)

static void test_config_parser(void)
{
    Config_SetPathForTest("Z:\\no\\such\\dir\\modern_patch.ini"); // hermetic: no real ini
    Config_Reset();
    Config_ParseText(
        "; comment\n"
        "[display]\n"
        "width= 1920\n"
        "height=1080\n"
        "windowed=false ; inline comment\n"
        "[Camera]\n"
        "FOV=1.25\n"
        "cameradtfix=off\n"
        "[fps]\n"
        "maxfps=0\n"
        "[misc]\n"
        "nocd=on\n"
        "orphan=yes\n"        // before any section -> ignored
        "[display]\n"
        "WIDTH=800\n"         // later duplicate overrides
    );

    CHECK(Config_Int("display", "width", 0) == 800, "ini: later duplicate key wins");
    CHECK(Config_Int("display", "height", 0) == 1080, "ini: height parsed");
    CHECK(Config_Bool("display", "windowed", 1) == 0, "ini: windowed=false");
    CHECK(Config_Bool("display", "borderless", 0) == 0, "ini: missing key -> default");
    CHECK(fabs(Config_Float("camera", "fov", 0.0f) - 1.25f) < 1e-4f, "ini: fov float");
    CHECK(Config_Int("camera", "FOV", 0) == 1, "ini: keys case-insensitive");
    CHECK(Config_Int("fps", "maxfps", 0) == 0, "ini: maxfps parsed");
    CHECK(Config_Bool("misc", "nocd", 0) == 1, "ini: bool on");
    CHECK(Config_Int("nosuch", "key", 7) == 7, "ini: unknown section -> default");
    CHECK(strcmp(Config_String("camera", "cameradtfix", "skip"), "off") == 0,
          "ini: string setting parsed (case preserved)");
    Config_Reset();
    CHECK(strcmp(Config_String("camera", "cameradtfix", "skip"), "skip") == 0,
          "ini: missing string key -> default");
    CHECK(Config_Int("display", "width", 5) == 5, "ini: reset wipes entries");
}

// ---- review 2.6: case, limits, integer base, threads ----
static const char *const kNoIni = "Z:\\no\\such\\dir\\modern_patch.ini";

struct CfgThreadArg {
    HANDLE go;
    int bad;
    int which;
};

static DWORD WINAPI cfg_bool_thread(LPVOID p)
{
    CfgThreadArg *a = (CfgThreadArg *)p;
    WaitForSingleObject(a->go, INFINITE);
    for (int i = 0; i < 20000; i++) {
        // Even threads ask for the "on" key, odd threads for the "off" key; the
        // old shared lower-case buffer could hand one thread the other's value.
        int v = (a->which & 1) ? Config_Bool("t", "b_off", 7) : Config_Bool("t", "b_on", 7);
        if (v != ((a->which & 1) ? 0 : 1))
            a->bad++;
    }
    return 0;
}

static DWORD WINAPI cfg_load_thread(LPVOID p)
{
    CfgThreadArg *a = (CfgThreadArg *)p;
    WaitForSingleObject(a->go, INFINITE);
    // The first lookup of every thread races the load: none may see a half table.
    if (Config_Int("t", "last", -1) != 7)
        a->bad++;
    return 0;
}

static int run_threads(LPTHREAD_START_ROUTINE fn, int n)
{
    HANDLE go = CreateEventA(NULL, TRUE, FALSE, NULL);
    CfgThreadArg args[8];
    HANDLE th[8];
    for (int i = 0; i < n; i++) {
        args[i].go = go;
        args[i].bad = 0;
        args[i].which = i;
        th[i] = CreateThread(NULL, 0, fn, &args[i], 0, NULL);
    }
    SetEvent(go);
    WaitForMultipleObjects((DWORD)n, th, TRUE, INFINITE);
    int bad = 0;
    for (int i = 0; i < n; i++) {
        bad += args[i].bad;
        CloseHandle(th[i]);
    }
    CloseHandle(go);
    return bad;
}

static void test_config_review26(void)
{
    char buf[4096];
    Config_SetPathForTest(kNoIni);

    // Values keep their case; keys and sections do not care.
    Config_Reset();
    Config_ParseText("[Paths]\nDir = C:\\Games\\Strat Data\nMode=Nudge\nFlag=ON\n");
    CHECK(strcmp(Config_String("paths", "dir", ""), "C:\\Games\\Strat Data") == 0,
          "ini 2.6: value case preserved");
    CHECK(strcmp(Config_String("PATHS", "MODE", ""), "Nudge") == 0,
          "ini 2.6: key lookup case-insensitive, value as written");
    CHECK(Config_Bool("paths", "flag", 0) == 1, "ini 2.6: bool ON (upper case)");

    // Integer base: decimal or 0x hex, never octal.
    CHECK(Config_ParseInt("060") == 60, "ini 2.6: 060 is decimal 60");
    CHECK(Config_ParseInt("0x10") == 16, "ini 2.6: 0x10 is hex");
    CHECK(Config_ParseInt("0X1f") == 31, "ini 2.6: 0X1f is hex");
    CHECK(Config_ParseInt("-0x10") == -16, "ini 2.6: -0x10");
    CHECK(Config_ParseInt("-012") == -12, "ini 2.6: -012 is decimal");
    CHECK(Config_ParseInt("  42") == 42, "ini 2.6: leading spaces");
    CHECK(Config_ParseInt("abc") == 0, "ini 2.6: unparsable is 0");
    Config_Reset();
    Config_ParseText("[fps]\nmaxfps=060\n");
    CHECK(Config_Int("fps", "maxfps", 0) == 60, "ini 2.6: Config_Int maxfps=060 -> 60");

    // Long values: up to 259 chars kept whole; 260+ dropped (logged).
    Config_Reset();
    strcpy(buf, "[l]\nok=");
    size_t p = strlen(buf);
    for (int i = 0; i < 259; i++) buf[p++] = (char)('a' + i % 26);
    strcpy(buf + p, "\nbig=");
    p = strlen(buf);
    for (int i = 0; i < 260; i++) buf[p++] = 'x';
    strcpy(buf + p, "\nafter=1\n");
    Config_ParseText(buf);
    CHECK(strlen(Config_String("l", "ok", "")) == 259, "ini 2.6: 259-char value kept whole");
    CHECK(strcmp(Config_String("l", "big", "dflt"), "dflt") == 0, "ini 2.6: 260-char value dropped");
    CHECK(Config_Int("l", "after", 0) == 1, "ini 2.6: parsing goes on after a dropped value");

    // Long key, long section, long line.
    Config_Reset();
    char key47[48], key48[49], sec32[33];
    memset(key47, 'k', 47); key47[47] = 0;
    memset(key48, 'q', 48); key48[48] = 0;
    memset(sec32, 's', 32); sec32[32] = 0;
    snprintf(buf, sizeof buf, "[s]\n%s=1\n%s=1\n[%s]\nunder=1\n[s2]\nok=2\nline=",
             key47, key48, sec32);
    p = strlen(buf);
    for (int i = 0; i < 1100; i++) buf[p++] = 'y';
    strcpy(buf + p, "\nnext=3\n");
    Config_ParseText(buf);
    CHECK(Config_Int("s", key47, 0) == 1, "ini 2.6: 47-char key kept");
    CHECK(Config_Int("s", key48, 0) == 0, "ini 2.6: 48-char key dropped");
    CHECK(Config_Int(sec32, "under", 0) == 0, "ini 2.6: keys of a 32-char section dropped");
    CHECK(Config_Int("s2", "ok", 0) == 2, "ini 2.6: next section parsed");
    CHECK(strcmp(Config_String("s2", "line", "dflt"), "dflt") == 0, "ini 2.6: too-long line dropped");
    CHECK(Config_Int("s2", "next", 0) == 3, "ini 2.6: line after a too-long line parsed");

    // Table full: 256 entries kept, the rest dropped; an override still works.
    Config_Reset();
    {
        static char big[300 * 24];
        char *w = big;
        w += sprintf(w, "[t]\n");
        for (int i = 0; i < 260; i++)
            w += sprintf(w, "k%d=%d\n", i, i);
        w += sprintf(w, "k0=999\n");
        Config_ParseText(big);
    }
    CHECK(Config_Int("t", "k255", -1) == 255, "ini 2.6: entry 256 kept");
    CHECK(Config_Int("t", "k256", -1) == -1, "ini 2.6: entry 257 dropped (table full)");
    CHECK(Config_Int("t", "k0", -1) == 999, "ini 2.6: override works on a full table");

    // Config_Bool from several threads at once (no shared buffer).
    Config_Reset();
    Config_ParseText("[t]\nb_on=On\nb_off=OFF\n");
    CHECK(run_threads(cfg_bool_thread, 8) == 0, "ini 2.6: Config_Bool from 8 threads");

    // The first lookups of 8 threads race the file load.
    char tmpDir[MAX_PATH], path[MAX_PATH + 40];
    GetTempPathA(MAX_PATH, tmpDir);
    snprintf(path, sizeof path,"%sstrat_cfg_unit_%lu.ini", tmpDir, GetCurrentProcessId());
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "[t]\n");
        for (int i = 0; i < 250; i++)
            fprintf(f, "k%d=%d\n", i, i);
        fprintf(f, "last=7\n");
        fclose(f);
    }
    int loadBad = 0;
    for (int round = 0; round < 20 && f; round++) {
        Config_Reset();
        Config_SetPathForTest(path);
        loadBad += run_threads(cfg_load_thread, 8);
    }
    CHECK(f && loadBad == 0, "ini 2.6: 8 threads x 20 rounds never see a half-loaded table");
    DeleteFileA(path);

    Config_Reset();
    Config_SetPathForTest(kNoIni);
}

static void test_camfix_guard(void)
{
    // Healthy consecutive frames: untouched (stock behaviour preserved).
    CHECK(CamFix_GuardDt(0.9375f, 0.0f) == 0.9375f, "camfix: distinct dt passes through");
    CHECK(CamFix_GuardDt(0.0625f, 0.03125f) == 0.0625f, "camfix: small dt passes through");

    // The bug: dt == prevDt -> FDIV divisor would be exactly 0 (INF -> NaN).
    float nudged = CamFix_GuardDt(0.9375f, 0.9375f);
    CHECK(nudged != 0.9375f && nudged - 0.9375f > 0.0f, "camfix: equal dt nudged");
    CHECK(nudged - 0.9375f < 1e-3f, "camfix: nudge is invisible");
    nudged = CamFix_GuardDt(0.0f, 0.0f);
    CHECK(nudged != 0.0f && nudged > 0.0f && nudged < 1e-3f, "camfix: dt=0 pair nudged");

    // Huge dt: 1e-5 is below the float step, the relative nudge must still differ.
    float big = 6.0e7f;
    nudged = CamFix_GuardDt(big, big);
    CHECK(nudged != big && (nudged - big) > 0.0f, "camfix: huge dt uses relative nudge");

    // Guarantee the wrapper relies on: returned value always != prevDt when equal,
    // and the resulting FDIV divisor is nonzero in every case the game can reach.
    const float samples[] = {0.0f, 0.03125f, 0.9375f, 30.0f, 1e5f, 6.0e7f};
    int prev_fail = g_fail; // compare against this loop only, not earlier tests
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 6; j++)
            if (CamFix_GuardDt(samples[i], samples[j]) == samples[j] && samples[i] == samples[j])
                { printf("FAIL camfix: guard returned prevDt (%f)\n", samples[i]); g_fail++; }
    CHECK(g_fail == prev_fail, "camfix: divisor never zero for equal pairs");
}

static void test_camfix_modes(void)
{
    // Milestone 8: the [camera] cameradtfix mode helper. Division frames are
    // cam+0x40 != 0 (the interpolation block whose FDIV divides 1.0 by
    // dt - prevDt); snap frames (cam+0x40 == 0) never divide.
    float out = 1234.5f;

    // off: stock behaviour even on the bug frame (dt == prevDt, division frame).
    CHECK(CamFix_CameraDt(0.9375f, 1.0f, 0.9375f, CAMFIX_DT_OFF, &out) == 1 &&
          out == 0.9375f, "camfix: off passes the bug frame through untouched");

    // skip: defer exactly the frames that would divide by zero.
    CHECK(CamFix_CameraDt(0.9375f, 1.0f, 0.9375f, CAMFIX_DT_SKIP, &out) == 0,
          "camfix: skip defers equal-dt division frame");
    CHECK(CamFix_CameraDt(0.0f, 5.0f, 0.0f, CAMFIX_DT_SKIP, &out) == 0,
          "camfix: skip defers 0/0 pair (dt=0 AND prevDt=0)");
    // distinct dt or snap frame: always call with dt untouched.
    CHECK(CamFix_CameraDt(30.0f, 1.0f, 0.0f, CAMFIX_DT_SKIP, &out) == 1 &&
          out == 30.0f, "camfix: distinct dt passes through (skip)");
    CHECK(CamFix_CameraDt(0.9375f, 0.0f, 0.9375f, CAMFIX_DT_SKIP, &out) == 1 &&
          out == 0.9375f, "camfix: snap frame never guarded (cam+0x40 == 0)");

    // nudge: call happens, dt differs from prevDt, change is invisible.
    CHECK(CamFix_CameraDt(0.9375f, 1.0f, 0.9375f, CAMFIX_DT_NUDGE, &out) == 1 &&
          out != 0.9375f && out - 0.9375f > 0.0f && out - 0.9375f < 1e-3f,
          "camfix: nudge substitutes 1e-5 on the bug frame");
    CHECK(CamFix_CameraDt(0.0f, 5.0f, 0.0f, CAMFIX_DT_NUDGE, &out) == 1 &&
          out > 0.0f && out < 1e-3f, "camfix: nudge fixes the 0/0 pair");
    CHECK(CamFix_CameraDt(30.0f, 5.0f, 0.0f, CAMFIX_DT_NUDGE, &out) == 1 &&
          out == 30.0f, "camfix: distinct dt passes through (nudge)");

    // snap (review 2.7): action 2 exactly on the zero-divisor division frame.
    CHECK(CamFix_CameraDt(0.03f, 4.0f, 0.03f, CAMFIX_DT_SNAP, &out) == 2 && out == 0.03f,
          "camfix: snap acts on the equal-dt division frame");
    CHECK(CamFix_CameraDt(0.03f, 4.0f, 0.06f, CAMFIX_DT_SNAP, &out) == 1 && out == 0.03f,
          "camfix: snap passes distinct dt through");
    CHECK(CamFix_CameraDt(0.03f, 0.0f, 0.03f, CAMFIX_DT_SNAP, &out) == 1,
          "camfix: snap frame (cam+0x40 == 0) passes through");
    {
        float nanv;
        uint32_t nanBits = 0x7fc00000u;
        memcpy(&nanv, &nanBits, 4);
        CHECK(CamFix_CameraDt(0.03f, nanv, 0.03f, CAMFIX_DT_SKIP, &out) == 1,
              "camfix: NaN counter is a snap frame (FCOMP unordered sets C3)");
        float inf;
        uint32_t infBits = 0x7f800000u; // not 1e30f*1e30f: excess precision keeps 1e60
        memcpy(&inf, &infBits, 4);
        CHECK(CamFix_CameraDt(inf, 3.0f, inf, CAMFIX_DT_SNAP, &out) == 1,
              "camfix: INF - INF is not a zero divisor");
    }
    {
        float c40 = 0, c3c = 0;
        CamFix_SnapState(5.0f, 0.02f, &c40, &c3c);
        volatile long double ref = (0.0L - (long double)0.02f) / 5.0L + (long double)0.02f;
        CHECK(c40 == 6.0f && c3c == (float)ref, "camfix: snap state = counter+1, avg*(1-1/n)");
    }

    // nudge must never return prevDt (else the divisor stays 0).
    const float samples[] = {0.0f, 0.03125f, 0.9375f, 30.0f, 1e5f, 6.0e7f};
    int prev_fail = g_fail;
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 6; j++) {
            float v;
            CamFix_CameraDt(samples[i], 1.0f, samples[j], CAMFIX_DT_NUDGE, &v);
            if (v == samples[j] && samples[i] == samples[j]) {
                printf("FAIL camfix: nudge returned prevDt (%f)\n", samples[i]);
                g_fail++;
            }
        }
    CHECK(g_fail == prev_fail, "camfix: nudged divisor never zero for equal pairs");
}

static void test_regfix_root(void)
{
    // Milestone 10: RegFix_Root only moves an HKLM request to HKCU under the
    // redirect flag; every other root passes through untouched.
    CHECK(RegFix_Root(0, REG_ROOT_HKLM) == REG_ROOT_HKLM, "regfix: off keeps HKLM");
    CHECK(RegFix_Root(1, REG_ROOT_HKLM) == REG_ROOT_HKCU, "regfix: redirect HKLM -> HKCU");
    CHECK(RegFix_Root(1, REG_ROOT_HKCU) == REG_ROOT_HKCU, "regfix: HKCU passes through");
    CHECK(RegFix_Root(1, 0x80000000u) == 0x80000000u, "regfix: other roots untouched");
    CHECK(RegFix_Root(0, 0) == 0, "regfix: zero root untouched");
    CHECK(RegFix_Root(2, REG_ROOT_HKLM) == REG_ROOT_HKCU, "regfix: sub-key mode also goes to HKCU");
    {
        // Review 9.2: registryredirect = <name> gives the test copy its own key.
        char nm[REGFIX_NAME_MAX + 1], key[64];
        CHECK(RegFix_ParseSetting(0, nm, sizeof nm) == 0 && !nm[0], "regfix: missing -> 0");
        CHECK(RegFix_ParseSetting("", nm, sizeof nm) == 0, "regfix: empty -> 0");
        CHECK(RegFix_ParseSetting("OFF", nm, sizeof nm) == 0, "regfix: OFF -> 0");
        CHECK(RegFix_ParseSetting("false", nm, sizeof nm) == 0, "regfix: false -> 0");
        CHECK(RegFix_ParseSetting("1", nm, sizeof nm) == 1 && !nm[0], "regfix: 1 -> 1");
        CHECK(RegFix_ParseSetting("Yes", nm, sizeof nm) == 1, "regfix: Yes -> 1");
        CHECK(RegFix_ParseSetting("Test-Copy_1.0", nm, sizeof nm) == 2 && !strcmp(nm, "Test-Copy_1.0"),
              "regfix: a name -> 2, case kept");
        CHECK(RegFix_ParseSetting("a\\b c/..", nm, sizeof nm) == 2 && !strcmp(nm, "a_b_c_.."),
              "regfix: backslash, space and slash become _");
        CHECK(RegFix_ParseSetting("0123456789012345678901234567890123456789", nm, sizeof nm) == 2 &&
                  strlen(nm) == REGFIX_NAME_MAX, "regfix: name cut at 32");
        CHECK(RegFix_ParseSetting("2", nm, sizeof nm) == 2 && !strcmp(nm, "2"), "regfix: 2 is a name");
        CHECK(RegFix_SubKey("Software\\K\\1.00", "test", key, sizeof key) == 1 &&
                  !strcmp(key, "Software\\K\\1.00\\test"), "regfix: sub-key appended");
        CHECK(RegFix_SubKey("Software\\K\\", "t", key, sizeof key) == 1 && !strcmp(key, "Software\\K\\t"),
              "regfix: trailing backslash not doubled");
        CHECK(RegFix_SubKey("Software\\K", "", key, sizeof key) == 0, "regfix: empty name refused");
        CHECK(RegFix_SubKey("", "t", key, sizeof key) == 0, "regfix: empty path refused");
        CHECK(RegFix_SubKey("Software\\K", "test", key, 15) == 0, "regfix: too long refused");
        CHECK(RegFix_SubKey("Software\\K", "test", key, 16) == 1, "regfix: exact fit accepted");
    }
}

static void test_threadfix_timeout(void)
{
    // Milestone 11: wrap-safe elapsed test for the thread-stop wait. The
    // stock loops compare now < start+1500, which breaks when the 32 ms tick
    // counter wraps (start+budget lands before now); the fix subtracts first.
    CHECK(!ThreadFix_TimeoutExpired(100000, 100000, 1500), "threadfix: t=0 not expired");
    CHECK(!ThreadFix_TimeoutExpired(100000, 100499, 1500), "threadfix: just under budget");
    CHECK(ThreadFix_TimeoutExpired(100000, 101500, 1500), "threadfix: exact budget expires");
    CHECK(ThreadFix_TimeoutExpired(100000, 101600, 1500), "threadfix: over budget expires");
    // start = 0xfffffa24 = 2^32-1500: the stock deadline start+1500 wraps to 0,
    // so stock's `now >= deadline` fires instantly at t=0; the wrap-safe math
    // must expire exactly when the tick itself wraps (1500 ms later).
    CHECK(!ThreadFix_TimeoutExpired(0xfffffa24u, 0xfffffa24u, 1500),
          "threadfix: t=0 not expired even with a wrapped stock deadline");
    CHECK(ThreadFix_TimeoutExpired(0xfffffa24u, 0x0u, 1500),
          "threadfix: expires exactly at the tick wrap");
    CHECK(ThreadFix_TimeoutExpired(0xfffffa24u, 0x3abu, 1500),
          "threadfix: expired after the wrap too");
    CHECK(ThreadFix_TimeoutExpired(4294000000u, 1000, 1500),
          "threadfix: wrap crossing the budget expires");
}

static void test_frame_limit_math(void)
{
    // Review 2.8: deadline grid of src/core/frame_pacer.h.
    CHECK(FramePacer_NextDeadline(1000, 1000, 100) == 1100, "pacer: on time -> due + interval");
    CHECK(FramePacer_NextDeadline(1000, 1040, 100) == 1100, "pacer: late wake keeps the grid");
    CHECK(FramePacer_NextDeadline(1000, 1099, 100) == 1100, "pacer: 99 of 100 late keeps the grid");
    CHECK(FramePacer_NextDeadline(1000, 1100, 100) == 1200, "pacer: one interval behind -> reset");
    CHECK(FramePacer_NextDeadline(1000, 5000, 100) == 5100, "pacer: far behind -> now + interval");

    FramePacer off;
    CHECK(FramePacer_Init(&off, 0, 0, 1) == FP_OFF && off.interval == 0, "pacer: fps 0 is off");
    FramePacer_Wait(&off);
    CHECK(off.have == 0, "pacer: off pacer does not start a grid");

    // Live: 20 frames at 100 fps from both wait modes take 200 ms (the first call
    // only starts the grid). Generous bounds: this checks the pacing, not the OS.
    for (int hr = 1; hr >= 0; hr--) {
        FramePacer p;
        int mode = FramePacer_Init(&p, 100, 0, hr);
        // high-res may be missing on old Windows; allowHighRes 0 must give FP_SLEEP
        CHECK(hr ? (mode == FP_TIMER_HIGHRES || mode == FP_SLEEP) : mode == FP_SLEEP,
              "pacer: mode follows allowHighRes");
        FramePacer_Wait(&p);
        long long t0 = FramePacer_Now();
        for (int i = 0; i < 20; i++)
            FramePacer_Wait(&p);
        double ms = (FramePacer_Now() - t0) * 1000.0 / p.freq;
        CHECK(ms > 195.0 && ms < 260.0, hr ? "pacer: 20 high-res frames at 100 fps ~200 ms"
                                           : "pacer: 20 fallback frames at 100 fps ~200 ms");
        if (p.timer)
            CloseHandle(p.timer);
    }
}

static void test_projectile_m067(void)
{
    // Milestone 67 (projectile.cpp): pure logic of 0x466a90 and 0x469b10, and the x87 flag tests.
    CHECK(Proj_PeriodShift(0) == 0 && Proj_PeriodShift(1) == 0, "proj: shift of 0/1 is 0");
    CHECK(Proj_PeriodShift(2) == 1 && Proj_PeriodShift(3) == 1, "proj: shift of 2/3 is 1");
    CHECK(Proj_PeriodShift(1024) == 10, "proj: shift of 1024 is 10");
    CHECK(Proj_PeriodShift(0x80000000u) == 31, "proj: shift is unsigned (SHR)");

    volatile float zero = 0.0f;
    float nanv = zero / zero;
    CHECK(X87_C0(1, 2) && !X87_C0(2, 2) && X87_C0(nanv, 0), "x87: C0 = below or unordered");
    CHECK(X87_C3(2, 2) && !X87_C3(1, 2) && X87_C3(nanv, 0), "x87: C3 = equal or unordered");
    CHECK(X87_C0C3(2, 2) && !X87_C0C3(3, 2) && X87_C0C3(nanv, 0), "x87: C0|C3 = below/equal/unordered");

    ProjModelData m;
    m.frames = 4.0f;
    float c, s;
    c = 0.5f; s = 0.25f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 0, &m, -2.0f) == 0 && c == 0.75f, "anim: inside range just advances");
    c = 1.875f; s = 0.25f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 0, &m, -2.0f) == 1 && c == 2.0f && s == 0.0f, "anim: mode 0 clamps at max, stops");
    c = 1.875f; s = 0.25f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.5f, 2.0f, 1, &m, -2.0f) == 1 && c == 0.625f && s == 0.25f, "anim: mode 1 wraps by max-min");
    c = 1.875f; s = 0.25f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 2, &m, -2.0f) == 1 && c == -2.125f && s == -0.25f, "anim: mode 2 forward ping-pong");
    c = 1.875f; s = 0.25f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 3, &m, -2.0f) == 1 && c == 1.625f && s == -0.25f, "anim: mode 3 bounce forward");
    c = 1.875f; s = 0.25f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 7, &m, -2.0f) == 0 && c == 2.125f, "anim: unknown mode (JA) keeps the overshoot");
    c = 0.125f; s = -0.25f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 1, &m, -2.0f) == 1 && c == 1.875f, "anim: mode 1 wraps backward");
    c = 0.125f; s = -0.25f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 2, &m, -2.0f) == 1 && c == 4.125f && s == 0.25f, "anim: mode 2 backward ping-pong");
    c = 0.125f; s = -0.25f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 0, &m, -2.0f) == 1 && c == 0.0f && s == 0.0f, "anim: mode 0 clamps at min");
    c = 1.0f; s = 0.0f;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 0, &m, -2.0f) == 0 && c == 1.0f, "anim: zero step does nothing");
    c = 1.0f; s = nanv;
    CHECK(Proj_AnimChannelStep(&c, &s, 0.0f, 2.0f, 0, &m, -2.0f) == 1 && c == 0.0f && s == 0.0f,
          "anim: NaN step takes the backward clamp like the x87 original");
}

// ---------------------------------------------------------------------------
// Milestone I8 (M032): SOS_DecompressADPCM (0x004deeb4), the HMI SOS WAC
// decoder. The rebuilt static inline in msound.h runs side by side with the
// ORIGINAL machine code (3186 bytes at 0x004deeb4..0x004dfb25) and the game's
// real step tables (0x00567dc4/0x005681c4/0x005689c4/0x005699c4), both lifted
// out of original/strat.exe's sections: every byte compared is what the
// shipped game executes. (There are no loose .wac/.sol files on disk - the
// sound archives live inside game/data/*.zpr - so the original code + tables
// are what "a real sample" can be built from.) 108 configs: adpcmType
// 1/2/3/4 x dwords-per-block 1/2/3 x block counts 1/5/71 x 3 sample/delta
// seeds (including 0xffff seeds that wrap the 16-bit accumulators), random
// payloads with forced first/last table rows. PCM AND the full 0x10-byte
// write-back state must match; block_count == 0 must leave the state alone
// on both sides.
// ---------------------------------------------------------------------------
static uint32_t adpcm_rng(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return x;
}

// File offset of a VA inside the loaded original/strat.exe image (PE walk).
static bool strat_va_to_off(const uint8_t *img, size_t fsize, uint32_t va, uint32_t *off)
{
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)img;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return false;
    const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)(img + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.ImageBase != 0x00400000u)
        return false;
    const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    uint32_t rva = va - 0x00400000u;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (rva >= sec[i].VirtualAddress && rva < sec[i].VirtualAddress + sec[i].SizeOfRawData) {
            *off = sec[i].PointerToRawData + (rva - sec[i].VirtualAddress);
            return (size_t)*off < fsize;
        }
    }
    return false;
}

static void test_adpcm_m032(void)
{
    // Copy the shipped tables (0x00567dc4..0x0056b9c4 = 0x3c00 bytes; the four
    // tables are VA-contiguous - each base + 256 rows x its row stride lands on
    // the next base, asm-checked at the decoder's ADD ESI,base sites) into a
    // process-private block. Fixed mapping at the original VAs is impossible in
    // this process (WoW64 places system DLLs in 0x56xxxxxx under ASLR), so the
    // extracted code's `81 C6 <base>` immediates are retargeted into the same
    // block: the instruction stream stays the shipped one, only data addresses
    // move, and both sides of the A/B read identical table bytes.
    FILE *f = fopen("original/strat.exe", "rb");
    if (!f) {
        printf("skip  adpcm: original/strat.exe not present (public build without retail binary)\n");
        return;
    }
    fseek(f, 0, SEEK_END);
    long fsize_l = ftell(f);
    fseek(f, 0, SEEK_SET);
    size_t fsize = (size_t)fsize_l;
    uint8_t *img = (uint8_t *)malloc(fsize);
    size_t got = img ? fread(img, 1, fsize, f) : 0;
    fclose(f);
    if (!img || got != fsize) {
        free(img);
        CHECK(false, "adpcm: read original/strat.exe");
        return;
    }
    uint32_t off;
    if (!strat_va_to_off(img, fsize, 0x00567dc4u, &off) || (size_t)off + 0x3c00 > fsize) {
        free(img);
        CHECK(false, "adpcm: table VAs (0x00567dc4) not in file");
        return;
    }
    g_adpcm_tables = (uint16_t *)VirtualAlloc(NULL, 0x3c00, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_adpcm_tables) {
        free(img);
        CHECK(false, "adpcm: VirtualAlloc table block");
        return;
    }
    memcpy(g_adpcm_tables, img + off, 0x3c00);        // all four tables (+0x400 +0x800 +0x1000 +0x2000)
    if (!strat_va_to_off(img, fsize, 0x004deeb4u, &off) || (size_t)off + 0xc72 > fsize) {
        free(img);
        CHECK(false, "adpcm: decoder code VA (0x004deeb4) not in file");
        return;
    }
    static const uint8_t kEntry[] = {0xc8, 0x00, 0x00, 0x00, 0x66, 0x83, 0x7d, 0x0c, 0x00};
    if (memcmp(img + off, kEntry, sizeof kEntry) != 0) {   // ENTER 0,0; CMP word [EBP+0xc],0
        free(img);
        CHECK(false, "adpcm: entry bytes at 0x004deeb4 differ");
        return;
    }
    void *code = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!code) {
        free(img);
        CHECK(false, "adpcm: VirtualAlloc exec buffer");
        return;
    }
    memcpy(code, img + off, 0xc72);
    free(img);

    // Relocate the table references: every 0x00567dc4/0x005681c4/0x005689c4/
    // 0x005699c4 dword in the copied bytes must sit in an `ADD ESI,imm32`
    // (81 C6) operand - two sites per bit branch (the bytesPerBlock == 1 loop
    // and the per-block first-dword loop); anything else means a data
    // reference this test does not understand.
    static const uint32_t kTableBase[4] = {0x00567dc4u, 0x005681c4u, 0x005689c4u, 0x005699c4u};
    uint8_t *cb = (uint8_t *)code;
    int patched = 0, perTable[4] = {0, 0, 0, 0};
    for (uint32_t i = 0; i + 6 <= 0xc72u; i++) {
        uint32_t imm;
        memcpy(&imm, cb + i + 2, 4);
        int k, which = -1;
        for (k = 0; k < 4; k++)
            if (imm == kTableBase[k])
                which = k;
        if (which < 0)
            continue;
        if (cb[i] != 0x81 || cb[i + 1] != 0xc6) {
            CHECK(false, "adpcm: table VA outside an ADD ESI,imm - unknown data reference");
            return;
        }
        uint32_t neu = (uint32_t)(uintptr_t)g_adpcm_tables + (imm - 0x00567dc4u);
        memcpy(cb + i + 2, &neu, 4);
        patched++;
        perTable[which]++;
        i += 5;                                     // step over the relocated immediate
    }
    if (patched < 4 || !perTable[0] || !perTable[1] || !perTable[2] || !perTable[3]) {
        printf("      adpcm: %d refs patched (1:%d 2:%d 3:%d 4:%d)\n", patched,
               perTable[0], perTable[1], perTable[2], perTable[3]);
        CHECK(false, "adpcm: expected >=1 ADD ESI,base per table in the original bytes");
        return;
    }
    DWORD old_prot;
    if (!VirtualProtect(code, 0xc72, PAGE_EXECUTE_READ, &old_prot)) {
        CHECK(false, "adpcm: VirtualProtect exec buffer");
        return;
    }
    printf("      adpcm: original code copied, %d table references relocated\n", patched);
    CHECK(true, "adpcm: original bytes (0x004deeb4, 3186 B) + shipped tables from original/strat.exe");

    void (*orig)(WacDecoderState *, uint16_t) = (void (*)(WacDecoderState *, uint16_t))code;

    static uint32_t in[71 * 3 + 8];
    static int16_t outA[8192], outB[8192];
    const uint16_t types[] = {1, 2, 3, 4};
    const uint16_t bppSet[] = {1, 2, 3};
    const uint16_t blocksSet[] = {1, 5, 71};
    const uint16_t seeds[][2] = {{0x0000, 0x0000}, {0xffff, 0x7fff}, {0x1234, 0xffff}};
    const uint8_t firstIdx[] = {0x00, 0xff, 0xa5};   // first + last + mid table row
    uint32_t rng = 0x9e3779b9u;
    int mismatches = 0, configs = 0;

    for (int ti = 0; ti < 4; ti++)
        for (int bi = 0; bi < 3; bi++)
            for (int ei = 0; ei < 3; ei++)
                for (int si = 0; si < 3; si++, configs++) {
                    uint16_t bpp = bppSet[bi], blocks = blocksSet[ei];
                    int n_dwords = (int)blocks * bpp;
                    for (int k = 0; k < n_dwords; k++)
                        in[k] = adpcm_rng(&rng);
                    in[0] = (in[0] & 0xffffff00u) | firstIdx[si];

                    WacDecoderState A, B;
                    A.srcPtr = in; A.dstPtr = outA;
                    A.sample = seeds[si][0]; A.delta = seeds[si][1];
                    A.bytesPerBlock = bpp; A.adpcmType = types[ti];
                    B = A; B.dstPtr = outB;

                    orig(&A, blocks);
                    SOS_DecompressADPCM(&B, blocks);

                    // unrolled per-dword sample counts first/extra, asm-checked:
                    // 1-bit 24/32, 2-bit 12/16, 3-bit 8/10, 4-bit 6/8
                    int perBlock = types[ti] == 1 ? 24 + (bpp - 1) * 32
                                 : types[ti] == 2 ? 12 + (bpp - 1) * 16
                                 : types[ti] == 4 ?  6 + (bpp - 1) *  8
                                 :                    8 + (bpp - 1) * 10;
                    int n_samples = (int)blocks * perBlock;
                    int bad = 0;
                    if (memcmp(outA, outB, (size_t)n_samples * sizeof(int16_t)) != 0)
                        bad++;
                    // State write-back equal field by field - dstPtr is NOT
                    // compared (two different output buffers), its ADVANCE is.
                    if (A.srcPtr != B.srcPtr || A.sample != B.sample || A.delta != B.delta ||
                        A.bytesPerBlock != B.bytesPerBlock || A.adpcmType != B.adpcmType)
                        bad++;
                    if ((uint8_t *)A.srcPtr - (uint8_t *)in != 4 * n_dwords ||
                        (uint8_t *)B.srcPtr - (uint8_t *)in != 4 * n_dwords)
                        bad++;
                    if ((int16_t *)A.dstPtr - outA != n_samples ||   // EDI advances by STOSW only
                        (int16_t *)B.dstPtr - outB != n_samples)
                        bad++;
                    if (bad) {
                        static int dumped = 0;
                        if (!dumped++) {
                            int j = 0;
                            while (j < n_samples && outA[j] == outB[j])
                                j++;
                            printf("      first mismatch: type %u bpp %u blocks %u seed %d, n=%d, firstdiff=%d\n",
                                   types[ti], bpp, blocks, si, n_samples, j);
                            printf("      in[0]=%08x in[1]=%08x\n", in[0], n_dwords > 1 ? in[1] : 0u);
                            printf("      orig A: src+%d dst+%d s=%04x d=%04x |",
                                   (int)((uint8_t *)A.srcPtr - (uint8_t *)in) / 4,
                                   (int)((int16_t *)A.dstPtr - outA), A.sample, A.delta);
                            for (int k = 0; k < n_samples; k++) printf(" %04x", (uint16_t)outA[k]);
                            printf("\n      new  B: src+%d dst+%d s=%04x d=%04x |",
                                   (int)((uint8_t *)B.srcPtr - (uint8_t *)in) / 4,
                                   (int)((int16_t *)B.dstPtr - outB), B.sample, B.delta);
                            for (int k = 0; k < n_samples; k++) printf(" %04x", (uint16_t)outB[k]);
                            printf("\n      state A vs B: src %d, dst %d, s %04x/%04x, d %04x/%04x, bpp %u/%u, type %u/%u\n",
                                   (int)((uint8_t *)A.srcPtr - (uint8_t *)in) / 4,
                                   (int)((int16_t *)A.dstPtr - outA),
                                   A.sample, B.sample, A.delta, B.delta,
                                   A.bytesPerBlock, B.bytesPerBlock, A.adpcmType, B.adpcmType);
                        }
                        mismatches++;
                    }
                }
    CHECK(mismatches == 0 && configs == 108, "adpcm: rebuilt decoder == original code, PCM + state (108 configs)");

    // block_count == 0: JZ straight to LEAVE/RET - nothing is touched.
    WacDecoderState Z, Y;
    Z.srcPtr = in; Z.dstPtr = outA; Z.sample = 0x1111; Z.delta = 0x2222;
    Z.bytesPerBlock = 3; Z.adpcmType = 2;
    Y = Z;
    orig(&Z, 0);
    SOS_DecompressADPCM(&Y, 0);
    CHECK(memcmp(&Z, &Y, sizeof Z) == 0 && Z.srcPtr == (void *)in && Z.sample == 0x1111 && Z.delta == 0x2222,
          "adpcm: block_count == 0 leaves the state untouched (both sides)");
}

// --- Review 4.2: STRAT_RE_DISABLE_SRC matches the rebuilt file (__FILE__), not the free-text tag.
// Four hooks on scratch code buffers, registered under faked file names (#line); re_install_all
// patches a JMP (0xE9) into every buffer it does not leave on the original.
static uint8_t *g_hookbuf;
static void hk_a(void) {}
static void hk_b(void) {}
static void hk_c(void) {}
static void hk_d(void) {}
static re_replacement *g_hk[4];
static void hk_register(int i, re_replacement *r)
{
    r->addr = (uintptr_t)(g_hookbuf + 16 * i);
    g_hk[i] = r;
    re_register(r);
}
#line 9000 "D:/x/src/game/world.cpp"
static re_replacement hk_ra = {0, (const void *)&hk_a, "hk_a", "world", 0, 0, 0, 0, 0, __FILE__};
#line 9001 "D:\\x\\src\\game\\world_editor.cpp"
static re_replacement hk_rb = {0, (const void *)&hk_b, "hk_b", "world", 0, 0, 0, 0, 0, __FILE__};
#line 9002 "D:/x/src/game/menu.cpp"
static re_replacement hk_rc = {0, (const void *)&hk_c, "hk_c", "menu", 0, 0, 0, 0, 0, __FILE__};
#line 9003 "D:/x/src/game/menu_widgets.cpp"
static re_replacement hk_rd = {0, (const void *)&hk_d, "hk_d", "menu", 0, 0, 0, 0, 0, __FILE__};
#line 9010 "tests/unit_tests.cpp"

// Runs re_install_all with STRAT_RE_DISABLE_SRC=list; returns a 4-letter string, one per hook
// (world.cpp, world_editor.cpp, menu.cpp, menu_widgets.cpp): 'P' patched, '-' left original.
static const char *hooks_after(const char *list)
{
    static char out[5];
    memset(g_hookbuf, 0x90, 64);
    SetEnvironmentVariableA("STRAT_RE_DISABLE_SRC", list);
    re_install_all();
    for (int i = 0; i < 4; i++)
        out[i] = g_hookbuf[16 * i] == 0xE9 ? 'P' : '-';
    return out;
}

static void test_disable_src(void)
{
    g_hookbuf = (uint8_t *)VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!g_hookbuf) {
        CHECK(false, "disable_src: VirtualAlloc");
        return;
    }
    hk_register(0, &hk_ra);
    hk_register(1, &hk_rb);
    hk_register(2, &hk_rc);
    hk_register(3, &hk_rd);
    CHECK(!strcmp(hooks_after(NULL), "PPPP"), "disable_src: unset -> all four hooks installed");
    CHECK(!strcmp(hooks_after("menu.cpp"), "PP-P"), "disable_src: menu.cpp -> only menu.cpp off");
    CHECK(!strcmp(hooks_after("world"), "-PPP"), "disable_src: world -> world.cpp off, world_editor.cpp stays");
    CHECK(!strcmp(hooks_after("WORLD.CPP,menu_widgets"), "-PP-"), "disable_src: case ignored, two names");
    CHECK(!strcmp(hooks_after("world*"), "--PP"), "disable_src: world* -> both world files");
    CHECK(!strcmp(hooks_after("tag:menu"), "PP--"), "disable_src: tag:menu -> both files with the 1998 tag menu");
    CHECK(!strcmp(hooks_after("orld,menu.c,src/game/menu.cpp"), "PPPP"),
          "disable_src: substrings and paths match nothing");
    SetEnvironmentVariableA("STRAT_RE_DISABLE_SRC", NULL);
}

// ---- M124f: math/FPU compat entries (TASKS 124f: "add a unit test that
// compares a few float results"). The test binary cannot reach the original
// image (that is the self-test harness, and CRT rows must not register
// hooks - crt_compat.h design note), so the checks pin the MSVC6 contracts
// read from asm (crt_compat.cpp, session 209) against exact IEEE values,
// and drive the naked x87-stack entries through the ABI seam. ----
static unsigned short get_fpcw(void)
{
    unsigned short c;
    __asm__ __volatile__("fnstcw %0" : "=m"(c));
    return c;
}

static int double_bits_eq(double d, uint64_t bits)
{
    uint64_t v;
    memcpy(&v, &d, sizeof v);
    return v == bits;
}

static void test_crt_math_m124f(void)
{
    crt_compat_init_fpu();
    CHECK(get_fpcw() == 0x027f, "M124f: crt_compat_init_fpu sets CW 0x027f (MSVC6 default)");

    const long long i64min = -9223372036854775807LL - 1;
    CHECK(ftol_abi_call(2.7) == 2, "M124f: _ftol chops toward zero (2.7 -> 2)");
    CHECK(ftol_abi_call(-2.7) == -2, "M124f: _ftol chops toward zero (-2.7 -> -2)");
    CHECK(ftol_abi_call(2147483648.0) == 2147483648LL, "M124f: _ftol result is 64-bit (2^31)");
    CHECK((int)ftol_abi_call(2147483648.0) == -2147483648,
          "M124f: 32-bit callers read EAX, so 2^31 wraps to 0x80000000");
    CHECK(ftol_abi_call(1e30) == i64min, "M124f: _ftol overflow -> INT64_MIN (x87 invalid result)");
    volatile double vzero = 0.0;
    double qnan = vzero / vzero;
    CHECK(ftol_abi_call(qnan) == i64min, "M124f: _ftol(NaN) -> INT64_MIN, no trap");

    CHECK(crt_floor(-2.5) == -3.0, "M124f: floor(-2.5) = -3");
    CHECK(crt_floor(2.5) == 2.0, "M124f: floor(2.5) = 2");
    CHECK(double_bits_eq(crt_floor(-0.0), 0x8000000000000000ull), "M124f: floor(-0.0) keeps -0");
    CHECK(crt_floor(1e300) == 1e300, "M124f: floor of an already-integral double is identity");

    CHECK(fmod_abi_call(7.5, 2.0) == 1.5, "M124f: _CIfmod(7.5,2) = 1.5");
    CHECK(fmod_abi_call(-7.5, 2.0) == -1.5, "M124f: _CIfmod result sign follows x");
    CHECK(fmod_abi_call(7.5, -2.0) == 1.5, "M124f: _CIfmod ignores the sign of y");
    CHECK(fmod_abi_call(5.0, 2.5) == 0.0, "M124f: _CIfmod exact remainder (5,2.5) = 0");

    CHECK(pow_abi_call(2.0, 10.0) == 1024.0, "M124f: _CIpow(2,10) exact");
    CHECK(pow_abi_call(9.0, 0.5) == 3.0, "M124f: _CIpow(9,0.5) exact");
    CHECK(pow_abi_call(-8.0, 3.0) == -512.0, "M124f: _CIpow(-8,3) odd-integer sign path");
    CHECK(pow_abi_call(0.0, 0.0) == 1.0, "M124f: _CIpow(0,0) = 1 (0052a702 FLD1 path)");
    CHECK(fabs(pow_abi_call(2.0, 0.5) - 1.4142135623730951) < 1e-15,
          "M124f: _CIpow(2,0.5) ~ sqrt(2) (UCRT vs MSVC6 ULPs noted in crt_compat.cpp)");
    double negin = pow_abi_call(-4.0, 0.5);
    CHECK(negin != negin, "M124f: _CIpow(x<0, non-integer y) = NaN");
}

// M124g: the rand/srand LCG, strtok's static state, qsort's exact MSVC6
// order, and the time/clock/getenv passthroughs. Expected rand values come
// from an independent decimal evaluation (scratch/probe.py, cross-checked
// against the compiled crt_rand) of the LCG constants verified in the binary
// this session (214013 = the LEA/SHL/SUB chain, 0x00269EC3), not from CRT
// docs; likewise the zero-seeded first value 38 for a fresh thread;
// the qsort tie expectation
// is derived from the _shortsort asm decode (selection by max, ties keep
// the earlier candidate as the max, moved to the END: [2a,1,2b] -> [1,2b,2a]).
static volatile int g_rand_child_first = -1;
static DWORD WINAPI rand_child(LPVOID)
{
    (void)0;
    g_rand_child_first = crt_rand();   // fresh thread: _initptd seed 1 (0052bddb)
    return 0;
}

static int qsort_int_cmp(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

struct Rec124g { int key; int tag; };
static int rec124g_cmp(const void *a, const void *b)
{
    int x = ((const Rec124g *)a)->key, y = ((const Rec124g *)b)->key;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static void test_crt_misc_m124g(void)
{
    // ---- rand / srand (0x00528390 / 0x005283a0) ----
    crt_srand(1);
    static const int kMsvcSeq[] = { 41, 18467, 6334, 26500, 19169,
                                    15724, 11478, 29358, 26962, 24464 };
    for (int i = 0; i < 10; i++)
        CHECK(crt_rand() == kMsvcSeq[i], "M124g: rand LCG sequence after srand(1)");
    crt_srand((unsigned int)-1);       // seed stored UNMASKED (00528399)
    // seed = 0xFFFFFFFF: 0x19660D*-1 + 0x269EC3 = 0x00233C06 (2316998);
    // SHR 16 (LOGICAL) -> 35.
    CHECK(crt_rand() == 35, "M124g: rand with negative seed uses logical SHR");
    CHECK(crt_rand() >= 0 && crt_rand() <= 32767, "M124g: rand result always 0..32767");
    // The seed is per-thread (ptd+0x14 in the original): a fresh thread's
    // first rand() = 38 (seed 0), and it must NOT touch this thread's seed.
    crt_srand(1);
    (void)crt_rand();                  // main stream now at seed #1 (41 consumed)
    HANDLE th = CreateThread(NULL, 0, rand_child, NULL, 0, NULL);
    if (th) {
        WaitForSingleObject(th, 10000);
        CloseHandle(th);
        CHECK(g_rand_child_first == 41, "140k-fix-2: fresh thread starts at seed 1 (rand=41, _initptd 0052bddb)");
        CHECK(crt_rand() == 18467, "M124g: child thread did not advance this thread's seed");
    } else {
        CHECK(0, "M124g: CreateThread failed for the per-thread seed test");
    }

    // ---- strtok (0x00528940) ----
    char b1[] = "a;b;c";
    char *t1 = crt_strtok(b1, ";");
    char *t2 = crt_strtok(NULL, ";");
    char *t3 = crt_strtok(NULL, ";");
    CHECK(t1 && t2 && t3 && !strcmp(t1, "a") && !strcmp(t2, "b") &&
          !strcmp(t3, "c") && crt_strtok(NULL, ";") == NULL,
          "M124g: strtok splits a;b;c and then returns NULL");
    char b2[] = "a;;b";
    char *u1 = crt_strtok(b2, ";");
    char *u2 = crt_strtok(NULL, ";");
    CHECK(u1 && u2 && !strcmp(u1, "a") && !strcmp(u2, "b") &&
          u2 == b2 + 3 && !b2[1] && b2[2] == ';',
          "M124g: consecutive delims collapse, ONE NUL written (a;;b -> a\\0;b)");
    char b3[] = "x;";
    CHECK(!strcmp(crt_strtok(b3, ";"), "x") && crt_strtok(NULL, ";") == NULL,
          "M124g: trailing delim yields no empty token (MS behaviour, not C99)");
    char b4[] = "one,,two;three";
    char *v1 = crt_strtok(b4, ",;");
    char *v2 = crt_strtok(NULL, ",;");
    char *v3 = crt_strtok(NULL, ",;");
    CHECK(v1 && v2 && v3 && !strcmp(v1, "one") && !strcmp(v2, "two") &&
          !strcmp(v3, "three"), "M124g: multi-char delim set works");
    (void)crt_strtok(b1, ";");         // re-arm saved pointer mid-test
    (void)crt_strtok(NULL, ";");
    (void)crt_strtok(NULL, ";");
    (void)crt_strtok(NULL, ";");

    // ---- qsort (0x00528530): correctness + EXACT MSVC6 tie order ----
    int host[12] = { 5, -3, 9, 0, 7, -8, 1, 4, 4, -8, 11, 2 };
    int arr[12];
    memcpy(arr, host, sizeof arr);
    crt_qsort(arr, 12, sizeof(int), qsort_int_cmp);
    bool sorted = true;
    for (int i = 1; i < 12; i++)
        if (arr[i - 1] > arr[i]) sorted = false;
    CHECK(sorted, "M124g: crt_qsort orders ints (12 elems -> partition path)");
    qsort(host, 12, sizeof(int), qsort_int_cmp);
    CHECK(!memcmp(arr, host, sizeof host),
          "M124g: crt_qsort output equals host qsort (distinct-position ints incl ties)");
    // _shortsort tie behaviour from the asm decode: n<=8 selection-by-max,
    // ties keep the EARLIER candidate as max and swap it to the END.
    Rec124g rec[3] = { { 2, 10 }, { 1, 20 }, { 2, 30 } };
    crt_qsort(rec, 3, sizeof(rec[0]), rec124g_cmp);
    CHECK(rec[0].key == 1 && rec[0].tag == 20 &&
          rec[1].key == 2 && rec[1].tag == 30 &&
          rec[2].key == 2 && rec[2].tag == 10,
          "M124g: qsort n<=8 path tie order matches shortsort asm (2a,1,2b -> 1,2b,2a)");
    // Determinism on a tie-heavy 30-element array (two runs byte-identical).
    Rec124g big[30], again[30];
    for (int i = 0; i < 30; i++) {
        big[i].key = (i * 7919) % 5;
        big[i].tag = i;
    }
    memcpy(again, big, sizeof big);
    crt_qsort(big, 30, sizeof(big[0]), rec124g_cmp);
    crt_qsort(again, 30, sizeof(again[0]), rec124g_cmp);
    sorted = true;
    for (int i = 1; i < 30; i++)
        if (big[i - 1].key > big[i].key) sorted = false;
    CHECK(sorted && !memcmp(big, again, sizeof big),
          "M124g: crt_qsort tie-heavy output sorted and deterministic");
    crt_qsort(NULL, 0, 4, qsort_int_cmp);     // num<2 early-out, must not fault
    int one = 7;
    crt_qsort(&one, 1, 4, qsort_int_cmp);
    crt_qsort(&one, 2, 0, qsort_int_cmp);     // width==0 early-out
    CHECK(one == 7, "M124g: qsort early-outs (num<2, width==0) leave data alone");

    // ---- time / clock (0x00528a30 / 0x0052a020) ----
    int32_t tr = 0;
    int32_t t1_ = crt_time(&tr);
    CHECK(t1_ == tr && tr > 800000000 && tr < 2000000000,
          "M124g: crt_time returns and stores a plausible 1998-2038 epoch value");
    int32_t t2_ = crt_time(NULL);
    CHECK(t2_ >= t1_ && t2_ - t1_ <= 3, "M124g: crt_time(NULL) monotonic seconds");
    int32_t c1 = crt_clock(), c2 = crt_clock();
    for (volatile int spin = 0; spin < 3000000; spin++) { }
    int32_t c3 = crt_clock();
    CHECK(c1 >= 0 && c2 >= c1 && c3 >= c2,
          "M124g: crt_clock ms since process start, non-decreasing");

    // ---- getenv (0x00529f60; 0x00529f90 = unlocked helper, no row) ----
    _putenv_s("STRAT_UNIT_124G", "hello");
    char *ge = crt_getenv("strat_unit_124g");   // case-insensitive like MSVC6
    CHECK(ge && !strcmp(ge, "hello"), "M124g: crt_getenv finds the var, name case-insensitive");
    CHECK(crt_getenv("STRAT_UNIT_NOPE") == NULL, "M124g: crt_getenv missing var -> NULL");
    _putenv_s("STRAT_UNIT_124G", "");

    // ---- the table itself: the 7 124g rows now have targets ----
    static const uint32_t kVas[] = { 0x00528390u, 0x005283a0u, 0x00528530u,
                                     0x00528940u, 0x00528a30u, 0x00529f60u,
                                     0x0052a020u };
    bool allSet = true;
    for (uint32_t va : kVas)
        if (!crt_compat_target(va)) allSet = false;
    CHECK(allSet, "M124g: all 7 crt_compat rows have non-NULL targets");
    const CrtCompatEntry *e = crt_compat_lookup(0x00528530u);
    CHECK(e && e->target == (const void *)&crt_qsort,
          "M124g: qsort row wires to the reimplementation");
}

// ---------------------------------------------------------------------------
// M124h: startup / SEH-support / process-exit compat entries.
//
// crt_chkstk has the VC6 _alloca_probe register ABI (EAX = frame bytes, the
// callee lowers the CALLER's ESP and re-pushes the return address), so it is
// driven the way the original compiler emitted it: MOV EAX,<bytes> / CALL.
// The block saves ESP, sets a sentinel in ECX, calls the probe, reads back
// ESP/ECX and then adds the frame back so the compiler's own ESP model is
// untouched (everything the asm does to ESP is undone inside the same block).
static void chkstk_abi_call(uint32_t bytes, uint32_t *esp_plain_out,
                            uint32_t *esp_after_out, uint32_t *ecx_after_out)
{
    uint32_t esp_plain = 0, esp_here = 0, ecx_here = 0;
    __asm__ __volatile__(
        "movl  %%esp, %0\n\t"              /* E = ESP right at the CALL */
        "movl  $0x5a5a5a5a, %%ecx\n\t"     /* the sentinel ECX the probe must keep */
        "movl  %3, %%eax\n\t"              /* EAX = frame bytes */
        "call  _crt_chkstk\n\t"            /* returns with ESP = (here) - bytes */
        "movl  %%esp, %1\n\t"
        "movl  %%ecx, %2\n\t"
        "addl  %3, %%esp\n\t"              /* undo the frame the probe allocated */
        : "=&r"(esp_plain), "=&r"(esp_here), "=&r"(ecx_here)
        : "r"(bytes)
        : "eax", "ecx", "cc", "memory"
    );
    *esp_plain_out = esp_plain;
    *esp_after_out = esp_here;
    *ecx_after_out = ecx_here;
}

static void h124_nop_handler(void) { }

static volatile LONG g_h124_thread_run;  /* 1 = the thread is alive, 0 = let it end */
static volatile LONG g_h124_thread_arg;
static void h124_thread(void *arg)
{
    g_h124_thread_arg = (LONG)(intptr_t)arg;
    InterlockedExchange(&g_h124_thread_run, 1);
    for (int i = 0; i < 200 && g_h124_thread_run; i++)  // stay alive for the test
        Sleep(10);
}

static void test_crt_startup_m124h(void)
{
    // ---- atexit 0x005284d0: _onexit result -> 0 on success, -1 on failure ----
    CHECK(crt_atexit(h124_nop_handler) == 0,
          "M124h: crt_atexit returns 0 on success (NEG/SBB/NEG/DEC chain 005284dd-e3)");

    // ---- crt_chkstk 0x00528d40: allocate EAX bytes of caller frame, keep ECX ----
    // e0 is ESP at the CALL site; the probe's own entry ESP is e0-4 (the return
    // address), so the original contract "ESP = entry + 4 - bytes" (crt_compat.cpp)
    // reads here as ESP = e0 - bytes. objdump of the compiled probe at
    // build/unit_tests.exe 0x00401b28 shows the 18 instructions identical to
    // 0x00528d40 (GAS writes JC/JNC as jb/jae).
    uint32_t e0, e1, cx;
    chkstk_abi_call(0x100, &e0, &e1, &cx);      // EAX < 0x1000: JC taken (00528d4a)
    CHECK(e1 == e0 - 0x100 && cx == 0x5a5a5a5au,
          "M124h: chkstk 0x100 - ESP lowered by 0x100, ECX restored, RET landed");
    chkstk_abi_call(0x1000, &e0, &e1, &cx);     // CMP equal -> one loop pass, then SUB ECX,0
    CHECK(e1 == e0 - 0x1000 && cx == 0x5a5a5a5au,
          "M124h: chkstk exactly 0x1000 - one probe pass, frame correct");
    chkstk_abi_call(0x2000, &e0, &e1, &cx);     // two probe dwords + the last partial page
    CHECK(e1 == e0 - 0x2000 && cx == 0x5a5a5a5au,
          "M124h: chkstk 0x2000 - probe loop then final page, frame correct");
    chkstk_abi_call(0, &e0, &e1, &cx);          // no frame: ESP unchanged, like a plain RET
    CHECK(e1 == e0 && cx == 0x5a5a5a5au, "M124h: chkstk 0 bytes is a no-op frame");

    // ---- _beginthread 0x005287c0 shim: handle out, the routine runs with its arg ----
    g_h124_thread_run = 0;
    g_h124_thread_arg = 0;
    uintptr_t h = crt_beginthread(h124_thread, 0, (void *)(intptr_t)0x1234);
    CHECK(h != (uintptr_t)-1 && h != 0, "M124h: crt_beginthread returns a handle, not -1");
    if (h != (uintptr_t)-1 && h != 0) {
        for (int i = 0; i < 250 && !g_h124_thread_run; i++)
            Sleep(20);
        CHECK(g_h124_thread_run == 1, "M124h: the shim's thread ran the start routine");
        CHECK(g_h124_thread_arg == 0x1234, "M124h: arg3 reached the routine as its argument");
        // the game keeps the return value and calls SetThreadPriority on it
        // (RE_NOTES:1131), so it must be a real thread HANDLE.
        CHECK(SetThreadPriority((HANDLE)h, THREAD_PRIORITY_NORMAL) != 0,
              "M124h: the return value works as a thread handle (the game's use)");
        InterlockedExchange(&g_h124_thread_run, 0);
        CloseHandle((HANDLE)h);
    }

    // ---- exit 0x00529390 / the table rows: 4 124h rows now have targets ----
    static const uint32_t kVas[] = { 0x005284d0u, 0x005287c0u, 0x00528d40u, 0x00529390u };
    bool allSet = true;
    for (uint32_t va : kVas)
        if (!crt_compat_target(va)) allSet = false;
    CHECK(allSet, "M124h: all 4 crt_compat rows have non-NULL targets");
    const CrtCompatEntry *eh = crt_compat_lookup(0x00528d40u);
    CHECK(eh && eh->target == (const void *)&crt_chkstk,
          "M124h: chkstk row wires to the naked probe reimplementation");
    const CrtCompatEntry *ex = crt_compat_lookup(0x00529390u);
    CHECK(ex && ex->target == (const void *)&crt_exit,
          "M124h: exit row wires to crt_exit (never called: it would end the test process)");
}

int main(void)
{
    printf("Stratosphere rebuild unit tests\n");
    test_config_parser();
    test_config_review26();
    test_camfix_guard();
    test_camfix_modes();
    test_regfix_root();
    test_threadfix_timeout();
    test_frame_limit_math();
    test_projectile_m067();
    test_adpcm_m032();
    test_disable_src();
    test_crt_math_m124f();
    test_crt_misc_m124g();
    test_crt_startup_m124h();
    printf(g_fail ? "\n%d FAILURES\n" : "\nAll tests passed\n", g_fail);
    return g_fail ? 1 : 0;
}
