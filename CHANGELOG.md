# Changelog

All notable changes to **Stratosphere-Remaster** are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

---

## [1.0.0] — 2026-12-08 (Exact-Parity Preservation Release)

### Highlights
- **100% Game Code Reimplementation:** All **2,497/2,497** game functions of *Stratosphere: Conquest of the Skies* (1998, retail v1.00) rebuilt in C++ (`0` bytes of 1998 machine code in `strat_re.exe`).
- **Zero-Asset Standalone Architecture:** `strat_re.exe` ships with zero copyrighted game data or resources; at startup it verifies the user's own `strat.exe` (SHA-256) and maps `.rdata`, `.data`, and `.rsrc` directly in memory.
- **V1–V9 Full Parity Verification GREEN:**
  - `1,928/1,928` per-function differential self-tests passing (`0` failures).
  - `44/44` CPU snapshot replay recordings passing (`E3=2,235`, `E2=0`, `E1=0`, `E0=0`, `dead=0`).
  - `266/266` whole-game 3-way headless lockstep runs (1998 vs. proxy vs. standalone across campaign, skirmish, tutorial, and menus) with `0` divergences.
  - `69,570` CRT oracle fuzz cases (`0` unexplained) and heap-poison sweeps clean.
  - Byte-exact `.sav` savegame cross-loading and DirectPlay multiplayer wire-protocol parity.
  - Real-PC Windows 11 playtest checklist verified (640×480 & high-res 3D, tutorial, campaign, save/load, 3× Alt-Tab stress).

### Windows 10/11 & Quality-of-Life Fixes (ON by Default; Reverted by `strict1998=1`)
- Non-elevated HKLM → HKCU registry redirection (`[misc] registryredirect=1`).
- Modern display-mode enumeration fallback (`[compat] displaymodefix=1`).
- Alt-Tab / minimize cursor-worker AB-BA deadlock fix (`[misc] cursoralttabfix=1`) and lost-surface texture/sprite/font/HUD recovery.
- Clean DirectSound and DirectInput helper-thread shutdown (`soundinitfix=1`, `inputthreadfix=1`) and lost-buffer music recovery (`musicstreamfix=1`).
- Fast-CPU rain/snow divide-by-zero protection (`[camera] cameradtfix=snap`).
- Main-menu narrated-tour first-click responsiveness (`[misc] menufirstclick=1`).
- System cursor protection & automatic post-crash cursor scheme repair.
- Single-player chat-key freeze fix and Smacker video-init crash guard.
- Opt-in high-resolution / widescreen Hor+ rendering (`[display] width`/`height`), FOV multiplier (`[camera] fov`), frame pacer (`[fps] maxfps`), CD-check bypass (`[misc] nocd=1`), 3D sound pan fix (`sound3dpanfix=1`), and terrain smooth-normal fix (`fix_smooth_vertex_normals=1`).

### Build & Publication
- Licensed under **GPL-3.0-or-later** (`LICENSE`, `NOTICE.md`).
- Public MinGW-w64 i686 build support (no original executable or Ghidra files required to compile) + GitHub Actions CI.
- Added `README.md`, `METHODOLOGY.md`, `ARCHITECTURE.md`, `docs/ROADMAP_V2.md`, `llms.txt`, and `CITATION.cff`.

---

## [Unreleased — v2.0.0 Roadmap]
See [docs/ROADMAP_V2.md](docs/ROADMAP_V2.md) for the planned Modern Remaster milestones (native D3D11/Vulkan renderer, texture/UI upscaling, real-time 3D shadows, multi-core CPU support, tactical AI, easy map/mission modding, and modern UDP multiplayer).
