// modern_patch.ini loader. Plain C parser: [section] headers, key=value lines,
// ';' / '#' comments, case-insensitive section and key names, values kept as
// written (case preserved). Loaded from the directory of strat.exe
// (GetModuleFileName), falling back to the current directory, at first use. See
// config.h for the recognised keys.
//
// Review 2.6 (2026-11-10): values keep their case; an entry that does not fit
// (name or value too long, line too long, table full) is logged instead of
// dropped silently; the parse buffers are per call (no shared g_lowKey); the
// load is guarded by an interlocked state so a second thread waits for the
// finished table instead of seeing a half-loaded one; Config_Int reads decimal
// (or 0x hex), never octal.
#include "config.h"
#include "re.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

namespace {
#define CFG_MAX_ENTRIES 256
#define CFG_SEC_LEN 32      // incl. terminator
#define CFG_KEY_LEN 48
#define CFG_VAL_LEN 260     // MAX_PATH: a path value fits
#define CFG_LINE_LEN 1024   // longest accepted line, incl. terminator
struct CfgEntry {
    char sec[CFG_SEC_LEN];
    char key[CFG_KEY_LEN];
    char val[CFG_VAL_LEN];
};
CfgEntry g_cfg[CFG_MAX_ENTRIES];
int g_cfgCount = 0;
char g_cfgPath[MAX_PATH] = "";
char g_testPath[MAX_PATH] = ""; // Config_SetPathForTest
// 0 = not loaded, 1 = a thread is loading, 2 = loaded. Written only through
// Interlocked* (full barriers), so a reader that sees 2 sees the whole table.
volatile LONG g_loadState = 0;
// 140-ini: cache of Config_Strict1998 (-1 = not computed). A plain int: every caller
// computes the same value, so a race only recomputes it.
int g_strict1998 = -1;

// Parse state of one Config_ParseText / file load.
struct ParseCtx {
    char sec[CFG_SEC_LEN]; // current section, lower-cased; "" = none yet
    int secBad;            // the current [section] name was too long
    int line;              // 1-based line number, for the log
};

void copy_lower(char *dst, int dstSize, const char *src, int srcLen)
{
    int n = srcLen < dstSize - 1 ? srcLen : dstSize - 1;
    for (int i = 0; i < n; i++)
        dst[i] = (char)tolower((unsigned char)src[i]);
    dst[n] = 0;
}

void copy_raw(char *dst, int dstSize, const char *src, int srcLen)
{
    int n = srcLen < dstSize - 1 ? srcLen : dstSize - 1;
    memcpy(dst, src, (size_t)n);
    dst[n] = 0;
}

// Trim spaces/tabs and a trailing CR/LF inside the first sLen bytes. Returns the
// first non-space char pointer and the length up to the last non-space char.
void trim_range(const char *s, int sLen, const char **first, int *len)
{
    while (sLen > 0 && (*s == ' ' || *s == '\t')) {
        s++;
        sLen--;
    }
    while (sLen > 0 && (s[sLen - 1] == ' ' || s[sLen - 1] == '\t' ||
                        s[sLen - 1] == '\r' || s[sLen - 1] == '\n'))
        sLen--;
    *first = s;
    *len = sLen;
}

void add_entry(ParseCtx *ctx, const char *key, int keyLen, const char *val, int valLen)
{
    if (keyLen >= CFG_KEY_LEN) {
        re_log("modern_patch.ini: line %d: key '%.*s...' is %d chars (limit %d) - dropped",
               ctx->line, 20, key, keyLen, CFG_KEY_LEN - 1);
        return;
    }
    char lowKey[CFG_KEY_LEN];
    copy_lower(lowKey, CFG_KEY_LEN, key, keyLen);
    if (valLen >= CFG_VAL_LEN) {
        re_log("modern_patch.ini: line %d: [%s] %s value is %d chars (limit %d) - dropped",
               ctx->line, ctx->sec, lowKey, valLen, CFG_VAL_LEN - 1);
        return;
    }
    // A later duplicate key in the same section replaces the earlier value
    // (checked before the table-full test, so an override always works).
    for (int i = 0; i < g_cfgCount; i++) {
        if (strcmp(g_cfg[i].sec, ctx->sec) == 0 && strcmp(g_cfg[i].key, lowKey) == 0) {
            copy_raw(g_cfg[i].val, CFG_VAL_LEN, val, valLen);
            return;
        }
    }
    if (g_cfgCount >= CFG_MAX_ENTRIES) {
        re_log("modern_patch.ini: line %d: [%s] %s dropped - table full (%d entries)",
               ctx->line, ctx->sec, lowKey, CFG_MAX_ENTRIES);
        return;
    }
    CfgEntry *e = &g_cfg[g_cfgCount++];
    strcpy(e->sec, ctx->sec);
    strcpy(e->key, lowKey);
    copy_raw(e->val, CFG_VAL_LEN, val, valLen);
}

void parse_line(ParseCtx *ctx, const char *s)
{
    // Strip comments (';' or '#'): length up to the first comment char, else the
    // whole line (0 for an empty line).
    int len = (int)strlen(s);
    for (const char *p = s; *p; p++) {
        if (*p == ';' || *p == '#') {
            len = (int)(p - s);
            break;
        }
    }
    const char *first;
    int n;
    trim_range(s, len, &first, &n);
    if (n <= 0)
        return;
    if (*first == '[') {
        const char *end = (const char *)memchr(first, ']', (size_t)n);
        if (!end)
            return;
        int secLen = (int)(end - first - 1);
        if (secLen >= CFG_SEC_LEN) {
            re_log("modern_patch.ini: line %d: section name is %d chars (limit %d) - "
                   "its keys are dropped", ctx->line, secLen, CFG_SEC_LEN - 1);
            ctx->sec[0] = 0;
            ctx->secBad = 1;
            return;
        }
        copy_lower(ctx->sec, CFG_SEC_LEN, first + 1, secLen);
        ctx->secBad = 0;
        return;
    }
    const char *eq = (const char *)memchr(first, '=', (size_t)n);
    if (!eq)
        return;
    if (!ctx->sec[0])
        return; // key before any [section], or under a dropped section
    const char *kfirst;
    int klen;
    trim_range(first, (int)(eq - first), &kfirst, &klen);
    const char *vfirst;
    int vlen;
    trim_range(eq + 1, (int)(first + n - (eq + 1)), &vfirst, &vlen);
    add_entry(ctx, kfirst, klen, vfirst, vlen);
}

void parse_text(ParseCtx *ctx, const char *text)
{
    char line[CFG_LINE_LEN];
    const char *p = text;
    while (*p) {
        const char *nl = (const char *)strchr(p, '\n');
        int n = nl ? (int)(nl - p) : (int)strlen(p);
        ctx->line++;
        if (n > CFG_LINE_LEN - 1) {
            re_log("modern_patch.ini: line %d is %d chars (limit %d) - dropped", ctx->line,
                   n, CFG_LINE_LEN - 1);
        } else {
            memcpy(line, p, (size_t)n);
            line[n] = 0;
            parse_line(ctx, line);
        }
        if (!nl)
            break;
        p = nl + 1;
    }
}

void load_file(void)
{
    if (g_testPath[0]) {
        snprintf(g_cfgPath, MAX_PATH, "%s", g_testPath);
    } else {
        char exe[MAX_PATH];
        exe[0] = 0;
        GetModuleFileNameA(NULL, exe, MAX_PATH);
        if (exe[0]) {
            char *slash = (char *)strrchr(exe, '\\');
            if (slash)
                *slash = 0;
            snprintf(g_cfgPath, MAX_PATH, "%s\\modern_patch.ini", exe);
        }
    }
    FILE *f = fopen(g_cfgPath, "r");
    if (!f && !g_testPath[0]) {
        f = fopen(".\\modern_patch.ini", "r");
        if (f)
            snprintf(g_cfgPath, MAX_PATH, ".\\modern_patch.ini");
    }
    if (!f) {
        g_cfgPath[0] = 0;
        re_log("modern_patch.ini: not found next to strat.exe - all settings stock");
        return;
    }
    ParseCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    char buf[CFG_LINE_LEN];
    while (fgets(buf, sizeof buf, f)) {
        size_t n = strlen(buf);
        if (n == sizeof buf - 1 && buf[n - 1] != '\n' && !feof(f)) {
            // Longer than the buffer: drop the whole line, not just its head.
            ctx.line++;
            re_log("modern_patch.ini: line %d is longer than %d chars - dropped", ctx.line,
                   CFG_LINE_LEN - 2);
            int c;
            while ((c = fgetc(f)) != EOF && c != '\n')
                ;
            continue;
        }
        ctx.line++;
        parse_line(&ctx, buf);
    }
    fclose(f);
    re_log("modern_patch.ini: %s (%d settings)", g_cfgPath, g_cfgCount);
}
} // namespace

extern "C" void Config_ParseText(const char *text)
{
    ParseCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    parse_text(&ctx, text);
    // 140-ini: the strict flag depends on the table, so it must be recomputed.
    g_strict1998 = -1;
    // Test helper: the parsed text stands in for the file, so a later lookup
    // must not load modern_patch.ini on top of it.
    InterlockedExchange(&g_loadState, 2);
}

extern "C" void Config_Reset(void)
{
    g_cfgCount = 0;
    memset(g_cfg, 0, sizeof g_cfg);
    g_cfgPath[0] = 0;
    g_strict1998 = -1; // 140-ini
    InterlockedExchange(&g_loadState, 0);
}

extern "C" void Config_SetPathForTest(const char *path)
{
    snprintf(g_testPath, MAX_PATH, "%s", path ? path : "");
}

// 140-ini (see config.h). The env variables are checked before the ini, so a strict run
// needs no ini file at all. STRAT_RE_STRICT_1998=0 does not cancel an ini strict1998=1,
// and an ini strict1998 does not cancel a switch's own env override - that is the exact
// precedence cursor.cpp:34-39 used by hand before this helper existed.
extern "C" int Config_Strict1998(void)
{
    if (g_strict1998 < 0) {
        const char *e = getenv("STRAT_RE_SELFTEST");
        if (e) {
            g_strict1998 = 1;
        } else {
            e = getenv("STRAT_RE_STRICT_1998");
            if (e && Config_ParseInt(e) != 0)
                g_strict1998 = 1;
            else
                g_strict1998 = Config_Bool("misc", "strict1998", 0);
        }
    }
    return g_strict1998;
}

extern "C" void Config_Load(void)
{
    for (;;) {
        LONG s = InterlockedCompareExchange(&g_loadState, 1, 0);
        if (s == 2)
            return; // loaded
        if (s == 0)
            break;  // this thread loads
        Sleep(1);   // another thread is loading: wait for the full table
    }
    load_file();
    InterlockedExchange(&g_loadState, 2);

    // After the state is 2: Config_Bool -> config_find -> Config_Load returns at once.
    if (Config_Bool("display", "windowed", 0))
        re_log("modern_patch.ini: display.windowed is parsed but windowed mode is not "
               "implemented yet (needs the DirectDraw window-mode work)");
    if (Config_Bool("display", "borderless", 0))
        re_log("modern_patch.ini: display.borderless is parsed but not implemented yet");
}

extern "C" const char *config_find(const char *section, const char *key)
{
    Config_Load();
    for (int i = 0; i < g_cfgCount; i++) {
        if (_stricmp(g_cfg[i].sec, section) == 0 && _stricmp(g_cfg[i].key, key) == 0)
            return g_cfg[i].val;
    }
    return NULL;
}

// Decimal, or hex with a 0x prefix. Not base 0: "060" is 60, not octal 48.
// Unparsable text gives 0, as strtol always did here.
extern "C" int Config_ParseInt(const char *v)
{
    const char *p = v;
    while (*p == ' ' || *p == '\t')
        p++;
    const char *q = p;
    if (*q == '+' || *q == '-')
        q++;
    int base = (q[0] == '0' && (q[1] == 'x' || q[1] == 'X')) ? 16 : 10;
    return (int)strtol(p, NULL, base);
}

extern "C" int Config_Int(const char *section, const char *key, int defval)
{
    const char *v = config_find(section, key);
    return v ? Config_ParseInt(v) : defval;
}

extern "C" float Config_Float(const char *section, const char *key, float defval)
{
    const char *v = config_find(section, key);
    return v ? (float)strtod(v, NULL) : defval;
}

extern "C" int Config_Bool(const char *section, const char *key, int defval)
{
    const char *v = config_find(section, key);
    if (!v)
        return defval;
    if (!_stricmp(v, "1") || !_stricmp(v, "on") || !_stricmp(v, "yes") || !_stricmp(v, "true"))
        return 1;
    if (!_stricmp(v, "0") || !_stricmp(v, "off") || !_stricmp(v, "no") || !_stricmp(v, "false"))
        return 0;
    return defval;
}

extern "C" const char *Config_String(const char *section, const char *key,
                                     const char *defval)
{
    const char *v = config_find(section, key);
    return v ? v : defval;
}
