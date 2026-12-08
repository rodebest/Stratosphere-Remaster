// modern_patch.ini config loader (Milestone 5).
//
// Reads settings from the game directory (next to strat.exe): Width, Height,
// Windowed/Borderless, FOV, MaxFPS, NoCD. Missing file or missing keys = stock
// behaviour. The file is loaded lazily on first access and cached.
//
// Example (docs/modern_patch.ini.example):
//   [display]
//   width=1920
//   height=1080
//   windowed=0        ; parsed, not implemented yet (needs DDraw window-mode work)
//   borderless=0
//   [camera]
//   fov=1.0           ; horizontal FOV multiplier, >1 = wider
//   [fps]
//   maxfps=60         ; 0 = stock (uncapped)
//   [misc]
//   nocd=1            ; skip the CD-ROM scan, use the game's own local-asset fallback
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Load modern_patch.ini once (idempotent, safe to call again, also from a second
// thread: a caller that arrives while another thread loads waits for the full
// table). Missing file = no settings.
// Limits: section 31 chars, key 47, value 259, line 1022, 256 entries. An entry
// that does not fit is dropped with a strat_re.log line naming the ini line.
void Config_Load(void);
// Unit-test helper: wipe all parsed state (the next lookup loads the file again).
void Config_Reset(void);
// Unit-test helper: parse an in-memory ini buffer (same rules as the file loader)
// and mark the table loaded, so a later lookup does not read modern_patch.ini.
void Config_ParseText(const char *text);
// Unit-test helper: the next Config_Load reads this file instead of the one next
// to the exe (no current-directory fallback). "" or NULL = normal behaviour.
void Config_SetPathForTest(const char *path);
// The integer rule of Config_Int: decimal, or hex with a 0x prefix ("060" = 60,
// never octal); unparsable text = 0.
int Config_ParseInt(const char *v);

// 140-ini: the strict-1998 master revert. Returns 1 when every fix switch must give the
// exact 1998 behaviour: env STRAT_RE_SELFTEST is set (the differential self-test always
// compares against the original), or env STRAT_RE_STRICT_1998 has a non-zero value, or ini
// [misc] strict1998 is true. Cached across calls; Config_Reset / Config_ParseText clear
// the cache. Precedence at a switch: its own env override > strict > its ini key > its
// default. The always-on section 1 items of docs/deviations.md have no switch; they still
// need STRAT_RE_DISABLE=<va>.
int Config_Strict1998(void);

int Config_Int(const char *section, const char *key, int defval);
float Config_Float(const char *section, const char *key, float defval);
// Recognised true values: 1, on, yes, true. Recognised false values: 0, off, no, false.
// Anything else (including an unparsable value) keeps defval.
int Config_Bool(const char *section, const char *key, int defval);
// Raw value as written in the ini (case preserved; compare it with _stricmp
// when the setting is a keyword). The returned pointer points
// into the parsed cache, so it is only valid until the next Config_ParseText /
// Config_Reset - copy it or read it once at init (the intended use).
const char *Config_String(const char *section, const char *key, const char *defval);

#ifdef __cplusplus
}
#endif
