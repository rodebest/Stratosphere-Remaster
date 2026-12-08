// Options and key bindings configuration structure and declarations.
// Rebuilt from strat.exe v1.00: options.cpp (0x004f42a0 - 0x004f5020).
#pragma once
#include "../core/re.h"
#include <stdint.h>
#include <string.h>

#pragma pack(push, 1)

// 340-byte (0x154) options structure matching original Default.str / Current.str format.
struct Options {
    float version;                  // 0x000: file format version (1.6f = 0x3fcccccd)
    uint32_t size;                  // 0x004: sizeof(Options) = 340 (0x154)
    char profile_name[20];          // 0x008: "Default Settings", "Current Settings", etc.
    uint32_t val1;                  // 0x01C: default 7
    uint32_t val2;                  // 0x020: default 7
    uint32_t val3;                  // 0x024: default 5
    uint8_t keymap[256];            // 0x028: DirectInput scan code remap table (0..255)
    int32_t sound_quality;          // 0x128: 0=low, 1=medium, 2=high (default 1)
    int32_t unknown_12c;            // 0x12C: default 0 (controls 0x574b70)
    int32_t shadows;                // 0x130: shadow/rendering detail (0..2, default 2)
    int32_t color_depth;            // 0x134: color depth (0=8 bpp, 1=16 bpp, default 1)
    int32_t unknown_138;            // 0x138: default 0 (controls 0x574b74)
    int32_t resolution;             // 0x13C: screen resolution (0..2=640x480, 3=800x600, 4=1024x768, default 2)
    int32_t screen_mode;            // 0x140: 0=fullscreen, 1..2=windowed (default 0)
    int32_t unknown_144;            // 0x144: default 8
    int32_t unknown_148;            // 0x148: default 0
    int32_t unknown_14c;            // 0x14C: default 0
    int32_t unknown_150;            // 0x150: default 1 (controls 0x5eee30)

    // Reset all options and key mappings to factory defaults (0x004f42b0 / 0x004f4f40).
    void SetDefaults();

    // Mark current configuration as modified ("Current Settings") (0x004f4710).
    void SetCurrentSettingsName();

    // Save options to filename; also ensures Default.str exists (0x004f4740).
    int Save(const char *filename);

    // Load options from filename, validating size and format version (0x004f4870).
    int Load(const char *filename);

    // Try loading Current.str; fallback to Default.str; fallback to SetDefaults (0x004f4aa0).
    void LoadCurrentOrDefault();

    // Try loading Default.str; fallback to SetDefaults (0x004f4d60).
    void LoadDefault();
};

#pragma pack(pop)

static_assert(sizeof(Options) == 0x154, "Options struct must be exactly 340 (0x154) bytes");

// Initialize keymap array with 1:1 identity mapping 0..255 (0x004f42a0).
void Keymap_InitDefault(uint8_t *keymap);

// ---- Globals in strat.exe ----
// These three addresses live in src/data/globals.h (D8 task): g_OptionsLive_5ef048
// (active game options instance), g_OptionsEdit_5ef1b0 (scratch/edit copy used by
// the configuration UI dialogs) and g_ActiveKeymap (256-byte keyboard scancode
// lookup table). Field views of the options slots use `*(Options *)g_OptionsLive_5ef048`
// style casts at the use site.
