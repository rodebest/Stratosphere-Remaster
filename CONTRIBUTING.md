# Contributing to Stratosphere-Remaster

Thank you for helping preserve and modernize *Stratosphere: Conquest of the Skies* (1998)!

---

## Two Tracks of Contribution

1. **v1.0 Parity Maintenance (`v1.0-parity` branch):**
   - Strictly preserves 100% compatibility with the 1998 game (`strict1998=1`).
   - Any behavior change **must** live behind a `modern_patch.ini` switch (defaulting to exact 1998 behavior when `strict1998=1`) and be documented in `docs/deviations.md` and `docs/ini_reference.md`.
2. **v2.0 Modern Remaster (`main` branch):**
   - Modern engine refactoring, D3D11/Vulkan graphics backend, upscaling, real-time 3D shadows, multi-core support, improved AI, modding/map editor tools, and modern multiplayer.
   - See [docs/ROADMAP_V2.md](docs/ROADMAP_V2.md) for open milestones and architectural boundaries.

---

## Legal & Zero-Asset Rule (Mandatory)

To keep this project safe and legally compliant on GitHub:
- **NEVER commit copyrighted game files** (`strat.exe`, `smackw32.dll`, `*.zpr`, `*.smk`, `*.bmp`, `*.ico`, `*.cur`, `*.rc`, original manuals, or saves).
- **NEVER commit extracted binary data arrays** (`image.c`, `data.c`, `rdata.c`, `bss.c`), lifted 1998 machine code, or raw disassembly/decompilation dumps (`decomp/`).
- Every PR runs `python tools/scripts/check_public_hygiene.py` in CI and will be rejected automatically if prohibited files or patterns are present.
- All submitted code must be your own original work licensed under **GPL-3.0-or-later**.

---

## Development Setup

1. Install **32-bit MinGW-w64 GCC (`i686-w64-mingw32-g++`)** (e.g., via MSYS2 `MINGW32` or WinLibs i686) and Python 3.10+.
2. Build both targets and run unit tests:
   ```powershell
   powershell -ExecutionPolicy Bypass -File ./build.ps1 -Standalone
   powershell -ExecutionPolicy Bypass -File ./build.ps1
   powershell -ExecutionPolicy Bypass -File ./tools/test/unit_tests.ps1
   python tools/scripts/check_public_hygiene.py --dir . --exe build/strat_re.exe
   ```
3. To test against the game locally, copy `build\strat_re.exe` into your own copy of *Stratosphere* (never commit game files into the repository).

---

## Code Quality & Commit Guidelines

- **Zero compiler warnings:** `tools/build_flags.txt` enforces `-Werror=uninitialized -Werror=maybe-uninitialized -Werror=array-bounds -Werror=return-type`. Fix the root cause; do not weaken warning flags.
- **No uninitialized locals:** Never leave a local variable uninitialized to mimic 1998 stack behavior; document fixed fallback values explicitly.
- **If you add or rename `RE_REPLACE` / `RE_FUNC` hooks (v1.0):** Run `python tools/scripts/gen_rebuilt_callees.py` so `src/core/rebuilt_callees.h` stays in sync.
- **Be honest about verification:** In your PR description, state clearly what was tested (build only, unit tests, headless sim, or live in-game playtest on Windows 10/11).
