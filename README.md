# Stratosphere: Conquest of the Skies (1998) — Open-Source Engine Reimplementation & Remaster

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![Build Status](https://github.com/rodebest/Stratosphere-Remaster/actions/workflows/build.yml/badge.svg)](https://github.com/rodebest/Stratosphere-Remaster/actions/workflows/build.yml)
[![Verification: V1–V9 GREEN](https://img.shields.io/badge/Parity%20Verification-V1%E2%80%93V9%20GREEN-brightgreen.svg)](docs/VERIFICATION_REPORT.md)
[![Platform: Windows 10/11](https://img.shields.io/badge/Platform-Windows%2010%2F11-0078D6.svg)](#quick-start-for-players-windows-1011)

An open-source C++ engine reimplementation and preservation remaster of ***Stratosphere: Conquest of the Skies*** (1998), the flying-fortress real-time strategy / vehicular combat classic originally developed by **Kodiak Interactive** and published by **Ripcord Games**.

All **2,497 game functions** of the 1998 retail executable have been reimplemented in C++ from scratch and mathematically verified against the original binary (**V1–V9 ALL GREEN**). The engine ships with **zero copyrighted game files** — you bring your own copy of *Stratosphere* (1998) and drop in our modern executable to play cleanly on Windows 10/11.

| Original 1998 (`640×480`) | Remaster High-Res (`2560×1440` Hor+) |
|---|---|
| ![Original 1998 640x480 render](docs/img/render_1998_640x480.png) | ![Remaster 1440p Hor+ render](docs/img/render_remaster_1440p.png) |

---

## Two Editions: v1.0 (Exact Preservation) & v2.0 (Modern Remaster)

| Edition | Branch / Tag | Purpose | Status |
|---|---|---|---|
| **v1.0.0 — Exact-Parity Edition** | Tag `v1.0.0` / branch `v1.0-parity` | 100% faithful preservation of the 1998 game with essential Windows 10/11 fixes ON by default and a `strict1998=1` switch for bit-exact parity. | **Complete — V1–V9 ALL GREEN** |
| **v2.0.0 — Modern Remaster** | Branch `main` | Native D3D11/Vulkan renderer (no wrapper needed), texture & UI upscaling, real-time 3D shadows, multi-core CPU support, smarter tactical AI, easy map/mission/mod tools, and modern UDP multiplayer. | **Planned — see [docs/ROADMAP_V2.md](docs/ROADMAP_V2.md)** |

---

## Quick Start for Players (Windows 10/11)

> **You need your own copy of *Stratosphere: Conquest of the Skies* (1998).**
> This repository and its releases contain **zero original game data, artwork, music, movies, or executable bytes** (see [NOTICE.md](NOTICE.md)).

### 1. Prerequisites
1. An installed copy of **Stratosphere (1998) retail v1.00** containing `strat.exe`, `smackw32.dll`, `data\dataNNNN.zpr`, `fmv\`, `forts\`, and `Icons\`.
2. **Enable Windows DirectPlay** (required by the 1998 networking initialization):
   - *Control Panel → Programs → Turn Windows features on or off → Legacy Components → DirectPlay*.
3. **Install [DDrawCompat v0.7.1](https://github.com/narzoul/DDrawCompat/releases)** (strongly recommended for v1.0):
   - Place `ddraw.dll` from DDrawCompat into your Stratosphere game folder. Modern GPUs no longer expose 8/16-bit desktop modes; DDrawCompat restores them cleanly alongside scaling and frame limiting.
   - If you already have a `DDrawCompat-strat.ini`, copy it to `DDrawCompat-strat_re.ini` so DDrawCompat applies the same settings to `strat_re.exe`.

### 2. Install & Play (Standalone `strat_re.exe` — Recommended)
1. Download `Stratosphere-RE-v1.0.0-win32.zip` from the [GitHub Releases](https://github.com/rodebest/Stratosphere-Remaster/releases) page.
2. Extract `strat_re.exe` and `modern_patch.ini` into your Stratosphere game folder (next to your original `strat.exe`).
   - If an older `dinput.dll` proxy is in the folder, move it aside when running `strat_re.exe`.
3. Double-click **`strat_re.exe`** to play!
   - At startup, `strat_re.exe` verifies your local `strat.exe` (SHA-256 `3fce37909a78fc82a9c532a4f5ca06817e6a1c6774dafb8d718a607875d5de92`), loads its read-only tables and Win32 resources into memory, and runs **100% rebuilt C++ code** (zero 1998 machine code is executed).

### 3. Alternative: Proxy DLL (`dinput.dll`)
Prefer running through your original `strat.exe` launcher or doing A/B function comparison? Extract `dinput.dll` + `modern_patch.ini` into your Stratosphere folder instead and launch `strat.exe`. Delete `dinput.dll` at any time to revert to stock.

---

## Key Features in Build 1.0

- **Runs cleanly on Windows 10/11 (no admin rights required):** Automatic HKLM → HKCU registry redirection (`registryredirect=1`), modern display-mode fallback (`displaymodefix=1`), clean helper-thread shutdown (`soundinitfix=1`, `inputthreadfix=1`), and optional CD-check bypass (`nocd=1`).
- **Alt-Tab, Display-Loss & Cursor Stability:** Fixes the Windows 11 Alt-Tab AB-BA cursor/DirectDraw deadlock (`cursoralttabfix=1`), reloads lost Direct3D textures, 2D sprites, and HUD after sleep/monitor-off, preserves music across lost DirectSound buffers (`musicstreamfix=1`), and never corrupts Windows system cursors on crashes.
- **High-Resolution & Widescreen Support (Opt-In):** Uncomment `width=1920` / `height=1080` (up to `4096×4096`) in `modern_patch.ini` for native Hor+ 3D mission rendering with original HUD tables.
- **Optional Frame Rate Cap & Fast-CPU Fixes:** Built-in high-resolution frame pacer (`[fps] maxfps`) and rain/snow divide-by-zero protection (`cameradtfix=snap`).
- **Exact 1998 Parity Switch (`strict1998=1`):** Set `strict1998=1` in `modern_patch.ini` (or `STRAT_RE_STRICT_1998=1`) to revert all optional fixes to exact 1998 behaviour.
- **Full Savegame & Multiplayer Compatibility:** Shares `.sav`, `.f01` fortress blueprints, `Current.str` keybinds, and DirectPlay wire protocol with the 1998 original.

For every INI key and environment switch, see [docs/ini_reference.md](docs/ini_reference.md), [docs/deviations.md](docs/deviations.md), and [README_PORT.md](README_PORT.md).

---

## Verification Proof (V1–V9 ALL GREEN)

Build 1.0 was verified with an automated nine-gate suite ([docs/VERIFICATION_REPORT.md](docs/VERIFICATION_REPORT.md)):

| Gate | Criterion | Result |
|---|---|---|
| **V1** | Complete code ownership | **GREEN** — 2,497/2,497 game functions rebuilt (0 unbound reachable ranges) |
| **V2** | Standalone independence | **GREEN** — `PAGE_NOACCESS` guard over `0x00401000..0x0053afff`; 0 bytes of 1998 machine code |
| **V3** | Data, resource & import parity | **GREEN** — Bit-exact `.rdata`/`.data`/`.rsrc` runtime load from user's `strat.exe` |
| **V4** | CRT & SmartHeap parity | **GREEN** — 69,570 oracle fuzz cases (0 unexplained), heap poison sweeps clean |
| **V5** | Per-function equivalence | **GREEN** — `1,928/1,928` differential self-tests pass; `44/44` CPU snapshot replays pass (`E3=2235, E2=0, E1=0, E0=0`) |
| **V6** | Whole-game 3-way lockstep | **GREEN** — `266/266` headless campaign/skirmish/tutorial/menu runs identical across 1998 vs proxy vs standalone; byte-exact savegame cross-loading |
| **V7** | Multiplayer wire protocol | **GREEN** — DirectPlay loopback & 2-instance host/join verified |
| **V8** | Real-PC Windows 11 playtest | **GREEN** — Boot, 640×480 & high-res 3D missions, tutorial, campaign, save/load, 3× Alt-Tab stress |
| **V9** | Deterministic reproducible builds | **GREEN** — Clean full rebuilds produce identical output hashes |

---

## Building from Source

No original executable, Ghidra installation, or disassembly dumps are required to compile from source!

### Prerequisites
- Windows 10/11 (or CI `windows-latest`)
- **32-bit MinGW-w64 GCC (`i686-w64-mingw32-g++`)** — e.g. via [MSYS2](https://www.msys2.org/) (`pacman -S mingw-w64-i686-gcc mingw-w64-i686-binutils`) or [WinLibs i686](https://winlibs.com/).
- Python 3.10+ (optional, for hygiene checks and callee-table validation).

### Build Commands
```powershell
# Build zero-asset standalone executable -> build\strat_re.exe
powershell -ExecutionPolicy Bypass -File ./build.ps1 -Standalone

# Build optional proxy DLL -> build\dinput.dll
powershell -ExecutionPolicy Bypass -File ./build.ps1

# Run unit tests
powershell -ExecutionPolicy Bypass -File ./tools/test/unit_tests.ps1
```

---

## Headless Simulation & AI / Automated Agent Interface

`strat_re.exe` includes a built-in deterministic headless simulation mode designed for automated testing, regression replay, and AI agents:

```powershell
# Run Greyvale skirmish headlessly for 1,000 ticks with fixed RNG seed and state hashing
$env:STRAT_RE_HEADLESS_SIM = "1"
$env:STRAT_RE_HEADLESS_MIS = "single:0:0"
$env:STRAT_RE_HEADLESS_FRAME = "1000"
$env:STRAT_RE_SEED = "1"
$env:STRAT_RE_TRACE_AV = "1"
.\strat_re.exe
```

See [llms.txt](llms.txt) for a concise machine-readable project index and [METHODOLOGY.md](METHODOLOGY.md) for the complete AI-assisted reverse-engineering & verification pipeline.

---

## Documentation Index

| Document | Contents |
|---|---|
| [METHODOLOGY.md](METHODOLOGY.md) | How the 1998 binary was reverse-engineered, rebuilt with multi-model AI workflows, and verified across V1–V9 |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Engine subsystems, source layout, memory model, and proxy vs. standalone architecture |
| [docs/ROADMAP_V2.md](docs/ROADMAP_V2.md) | Technical roadmap for the v2.0 Modern Remaster (D3D11/Vulkan, upscaling, 3D shadows, multi-core, better AI, modding/editor) |
| [README_PORT.md](README_PORT.md) | Detailed user manual, Windows 11 deep-dive, and troubleshooting table |
| [docs/ini_reference.md](docs/ini_reference.md) | Complete `modern_patch.ini` and environment variable reference |
| [docs/deviations.md](docs/deviations.md) | Every deliberate difference from the 1998 original and its toggle switch |
| [docs/VERIFICATION_REPORT.md](docs/VERIFICATION_REPORT.md) | Full V1–V9 automated & runtime verification report |
| [NOTICE.md](NOTICE.md) | Legal status, zero-asset rules, and third-party license notices |
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to contribute bug fixes (v1.0) or modern features (v2.0) |
| [llms.txt](llms.txt) | Machine-readable summary for AI assistants and automated tooling |

---

## License & Legal Notice

- **Engine Source Code & Tools:** Licensed under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**. See [LICENSE](LICENSE).
- **Original Game Assets & Trademarks:** *Stratosphere: Conquest of the Skies* (1998), its artwork, 3D models, missions, audio, movies, and executable are copyright © 1998 Kodiak Interactive / Ripcord Games. This project is an independent, non-commercial preservation effort and is not affiliated with or endorsed by the original developers or publishers. **No copyrighted game files are distributed here.** See [NOTICE.md](NOTICE.md) for full details and third-party notices (including the GCC Runtime Library Exception).
