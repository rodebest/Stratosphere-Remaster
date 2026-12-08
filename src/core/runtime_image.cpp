// Zero-asset runtime PE data & resource loader for standalone strat_re.exe.
//
// Reads .rdata (0x0053b000) and .data (0x0053f000) directly from the user's legally owned
// Stratosphere v1.00 strat.exe at startup and opens the same executable as a Win32 resource
// datafile so strat_re.exe itself ships with zero 1998 code, data, or resource bytes.
#include "runtime_image.h"

#if defined(STRAT_STANDALONE) && defined(STRAT_ZERO_ASSET)

#include "re.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HMODULE g_strat_res_module = NULL;

// Expected retail v1.00 Stratosphere strat.exe metadata.
static const char kExpectedSha256[] =
    "3fce37909a78fc82a9c532a4f5ca06817e6a1c6774dafb8d718a607875d5de92";
static const uint32_t kExpectedImageBase = 0x00400000u;
static const uint32_t kExpectedRdataVa   = 0x0053b000u;
static const uint32_t kExpectedRdataVsz  = 0x00003b66u;
static const uint32_t kExpectedDataVa    = 0x0053f000u;
static const uint32_t kExpectedDataVsz   = 0x000c056cu;

// ---------------------------------------------------------------------------
// Minimal self-contained SHA-256 (FIPS 180-4) — no external crypto DLL deps.
// ---------------------------------------------------------------------------
struct Sha256Ctx {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t  data[64];
    uint32_t datalen;
};

static const uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static inline uint32_t sha_rotr(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32u - n));
}

static void sha256_transform(Sha256Ctx *ctx, const uint8_t block[64])
{
    uint32_t m[64];
    for (unsigned i = 0; i < 16; ++i) {
        m[i] = ((uint32_t)block[i * 4 + 0] << 24) |
               ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8)  |
               ((uint32_t)block[i * 4 + 3]);
    }
    for (unsigned i = 16; i < 64; ++i) {
        uint32_t s0 = sha_rotr(m[i - 15], 7) ^ sha_rotr(m[i - 15], 18) ^ (m[i - 15] >> 3);
        uint32_t s1 = sha_rotr(m[i - 2], 17) ^ sha_rotr(m[i - 2], 19)  ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }

    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];

    for (unsigned i = 0; i < 64; ++i) {
        uint32_t S1 = sha_rotr(e, 6) ^ sha_rotr(e, 11) ^ sha_rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + kSha256K[i] + m[i];
        uint32_t S0 = sha_rotr(a, 2) ^ sha_rotr(a, 13) ^ sha_rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;

        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(Sha256Ctx *ctx)
{
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void sha256_update(Sha256Ctx *ctx, const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; ++i) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final_hex(Sha256Ctx *ctx, char outHex[65])
{
    uint32_t i = ctx->datalen;
    ctx->data[i++] = 0x80;
    if (i > 56) {
        while (i < 64) ctx->data[i++] = 0;
        sha256_transform(ctx, ctx->data);
        i = 0;
    }
    while (i < 56) ctx->data[i++] = 0;

    ctx->bitlen += (uint64_t)ctx->datalen * 8u;
    for (int j = 7; j >= 0; --j) {
        ctx->data[56 + (7 - j)] = (uint8_t)((ctx->bitlen >> (j * 8)) & 0xffu);
    }
    sha256_transform(ctx, ctx->data);

    static const char kHex[] = "0123456789abcdef";
    for (unsigned w = 0; w < 8; ++w) {
        for (int b = 3; b >= 0; --b) {
            uint8_t byte = (uint8_t)((ctx->state[w] >> (b * 8)) & 0xffu);
            unsigned pos = w * 8 + (unsigned)(3 - b) * 2;
            outHex[pos + 0] = kHex[byte >> 4];
            outHex[pos + 1] = kHex[byte & 0x0fu];
        }
    }
    outHex[64] = '\0';
}

// ---------------------------------------------------------------------------
// Error reporting & path resolution
// ---------------------------------------------------------------------------
static void fail_and_exit(const char *title, const char *detail)
{
    re_log_init();
    re_log("FATAL [runtime_image]: %s - %s", title, detail);
    const char *headless = getenv("STRAT_RE_HEADLESS_SIM");
    if (headless && headless[0] == '1') {
        fprintf(stderr, "FATAL: %s\n%s\n", title, detail);
    } else {
        MessageBoxA(NULL, detail, title, MB_OK | MB_ICONERROR);
    }
    ExitProcess(1);
}

static bool file_exists(const char *path)
{
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

static bool find_orig_exe(char *outPath, size_t cap)
{
    // 1. Explicit override: STRAT_ORIG_EXE
    char *envExe = re_env_dup("STRAT_ORIG_EXE");
    if (envExe) {
        bool ok = envExe[0] && file_exists(envExe) && strlen(envExe) < cap;
        if (ok) strcpy(outPath, envExe);
        free(envExe);
        if (ok) return true;
    }

    // 2. Directory override: STRAT_GAME_DIR\strat.exe
    char *envDir = re_env_dup("STRAT_GAME_DIR");
    if (envDir) {
        size_t dlen = strlen(envDir);
        if (dlen > 0 && dlen + 12 < cap) {
            snprintf(outPath, cap, "%s%sstrat.exe",
                     envDir, (envDir[dlen - 1] == '\\' || envDir[dlen - 1] == '/') ? "" : "\\");
            free(envDir);
            if (file_exists(outPath)) return true;
        } else {
            free(envDir);
        }
    }

    // 3. Same folder as strat_re.exe
    re_exe_dir_file("strat.exe", outPath, cap);
    if (file_exists(outPath)) return true;

    // 4. Current working directory
    if (GetFullPathNameA("strat.exe", (DWORD)cap, outPath, NULL) > 0 && file_exists(outPath)) {
        return true;
    }

    return false;
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool load_section_from_pe(const uint8_t *buf, size_t bufLen,
                                 const char *secName, uint32_t expectVa, uint32_t expectVsz)
{
    if (bufLen < 0x100) return false;
    if (buf[0] != 'M' || buf[1] != 'Z') return false;
    uint32_t peOff = rd32(buf + 0x3c);
    if (peOff + 24 > bufLen) return false;
    if (memcmp(buf + peOff, "PE\0\0", 4) != 0) return false;

    uint16_t numSec = rd16(buf + peOff + 6);
    uint16_t optSz  = rd16(buf + peOff + 20);
    if (peOff + 24 + optSz + (size_t)numSec * 40 > bufLen) return false;
    uint32_t imgBase = rd32(buf + peOff + 24 + 28);
    if (imgBase != kExpectedImageBase) return false;

    size_t secTab = peOff + 24 + optSz;
    for (uint16_t i = 0; i < numSec; ++i) {
        const uint8_t *sh = buf + secTab + (size_t)i * 40;
        char name[9];
        memcpy(name, sh, 8);
        name[8] = '\0';
        if (strcmp(name, secName) != 0) continue;

        uint32_t vsz    = rd32(sh + 8);
        uint32_t rva    = rd32(sh + 12);
        uint32_t rawsz  = rd32(sh + 16);
        uint32_t rawptr = rd32(sh + 20);
        uint32_t va     = imgBase + rva;

        if (va != expectVa || vsz != expectVsz) return false;
        if ((size_t)rawptr + (size_t)rawsz > bufLen) return false;

        DWORD oldProt = 0;
        if (!VirtualProtect((LPVOID)(uintptr_t)expectVa, expectVsz, PAGE_READWRITE, &oldProt)) {
            return false;
        }
        uint32_t copyLen = (rawsz < expectVsz) ? rawsz : expectVsz;
        memcpy((void *)(uintptr_t)expectVa, buf + rawptr, copyLen);
        if (copyLen < expectVsz) {
            memset((uint8_t *)(uintptr_t)expectVa + copyLen, 0, expectVsz - copyLen);
        }
        return true;
    }
    return false;
}

extern "C" void Strat_LoadRuntimeImage(void)
{
    char exePath[MAX_PATH * 2];
    if (!find_orig_exe(exePath, sizeof(exePath))) {
        fail_and_exit(
            "Stratosphere Game Files Not Found",
            "strat_re.exe does not bundle any copyrighted files from Stratosphere: Conquest of the Skies (1998).\n\n"
            "To play, copy strat_re.exe into your own Stratosphere installation folder alongside:\n"
            "  - strat.exe (retail v1.00)\n"
            "  - smackw32.dll\n"
            "  - data\\, fmv\\, forts\\, Icons\\\n\n"
            "You can also set STRAT_GAME_DIR or STRAT_ORIG_EXE to point to your game folder.");
    }

    FILE *fp = fopen(exePath, "rb");
    if (!fp) {
        fail_and_exit("Cannot Open strat.exe",
                      "Found strat.exe but could not open it for reading. Check file permissions.");
    }
    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsz <= 0 || fsz > 16 * 1024 * 1024) {
        fclose(fp);
        fail_and_exit("Invalid strat.exe",
                      "The strat.exe file size is unexpected. Retail Stratosphere v1.00 is required.");
    }

    uint8_t *buf = (uint8_t *)malloc((size_t)fsz);
    if (!buf) {
        fclose(fp);
        fail_and_exit("Out of Memory", "Could not allocate buffer to read strat.exe.");
    }
    size_t got = fread(buf, 1, (size_t)fsz, fp);
    fclose(fp);
    if (got != (size_t)fsz) {
        free(buf);
        fail_and_exit("Read Error", "Short read while loading strat.exe.");
    }

    Sha256Ctx sha;
    char actualHex[65];
    sha256_init(&sha);
    sha256_update(&sha, buf, (size_t)fsz);
    sha256_final_hex(&sha, actualHex);

    const char *allowUnverified = getenv("STRAT_ALLOW_UNVERIFIED_EXE");
    if (strcmp(actualHex, kExpectedSha256) != 0 && !(allowUnverified && allowUnverified[0] == '1')) {
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "Unsupported strat.exe version.\n\n"
                 "Expected retail v1.00 SHA-256:\n  %s\n\n"
                 "Found (%s):\n  %s\n\n"
                 "Please use the unmodified 1998 v1.00 retail executable.",
                 kExpectedSha256, exePath, actualHex);
        free(buf);
        fail_and_exit("Unsupported strat.exe Version", msg);
    }

    bool okRdata = load_section_from_pe(buf, (size_t)fsz, ".rdata", kExpectedRdataVa, kExpectedRdataVsz);
    bool okData  = load_section_from_pe(buf, (size_t)fsz, ".data",  kExpectedDataVa,  kExpectedDataVsz);
    free(buf);

    if (!okRdata || !okData) {
        fail_and_exit("PE Section Load Failed",
                      "Could not map .rdata (0x0053b000) and .data (0x0053f000) from strat.exe.");
    }

    // Load original Win32 resources (bitmaps, icons, dialogs, string table) as a datafile
    // without executing any code or resolving imports in strat.exe.
    g_strat_res_module = LoadLibraryExA(
        exePath, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!g_strat_res_module) {
        g_strat_res_module = LoadLibraryExA(exePath, NULL, LOAD_LIBRARY_AS_DATAFILE);
    }
    if (!g_strat_res_module) {
        fail_and_exit("Resource Load Failed",
                      "Could not open strat.exe as a Win32 resource datafile.");
    }
}

extern "C" HINSTANCE Strat_GetResourceModule(HINSTANCE fallback)
{
    return (g_strat_res_module != NULL) ? (HINSTANCE)g_strat_res_module : fallback;
}

#endif // STRAT_STANDALONE && STRAT_ZERO_ASSET
