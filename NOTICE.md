# Legal Notice, Asset Policy & Third-Party Attributions

*This notice explains what is licensed under the GPL-3.0-or-later in this repository, what belongs to third parties, and how this project complies with copyright law. It is written in plain language for transparency and is not formal legal advice.*

---

## 1. Our Code: GNU GPL v3.0 or Later

All C++ source code under `src/`, test suites under `tests/`, build and verification scripts under `tools/`, and documentation authored in this repository are original reimplementations written by the **Stratosphere-Remaster Contributors** and are licensed under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**. See [LICENSE](LICENSE) for the full text.

No original 1998 source code, project files, symbols, or comments were ever obtained, viewed, or copied. Every function was reimplemented from scratch in C++ by studying the observable behaviour and disassembly of the published retail binary for interoperability and software preservation.

---

## 2. Original Game Assets Are NOT Included

***Stratosphere: Conquest of the Skies*** (1998) — developed by **Kodiak Interactive** and published by **Ripcord Games** (a label of Panasonic Interactive Media) — was never released into the public domain or as freeware. Regardless of commercial availability ("abandonware"), all rights to the original game's artwork, 3D models, textures, music, sound effects, FMV cutscenes, mission data, strings, Windows resources, and retail executable remain with their respective copyright holders.

**Strict Zero-Asset Separation Policy:**
- This repository and its GitHub Releases contain **zero copyrighted bytes** from the 1998 game:
  - No `strat.exe`, `smackw32.dll`, `data\dataNNNN.zpr`, `fmv\`, `forts\`, or `Icons\`.
  - No extracted `.rdata`/`.data` byte arrays, no extracted `.rsrc` bitmaps/icons/cursors/dialogs, no lifted 1998 machine code, and no raw disassembly/decompilation dumps.
- **To run the game, you must supply your own legally obtained copy of *Stratosphere* (1998) v1.00.**
  - At startup, `strat_re.exe` verifies your local `strat.exe` (SHA-256 `3fce37909a78fc82a9c532a4f5ca06817e6a1c6774dafb8d718a607875d5de92`), reads its `.rdata`/`.data` tables into zero-initialized memory reservations, and mounts its `.rsrc` resources read-only via Windows `LoadLibraryExA(..., LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)`.
  - Pre-built binaries published on GitHub Releases (`strat_re.exe` and `dinput.dll`) contain only our compiled GPL-3.0-or-later code.

---

## 3. Non-Affiliation & Rights-Holder Contact

This project is an independent, non-commercial software preservation and modernization project. It is **not** affiliated with, authorized by, or endorsed by Kodiak Interactive, Ripcord Games, Panasonic Interactive Media, or any successor rights holder. All trademarks remain the property of their respective owners.

If you hold valid intellectual property rights to *Stratosphere: Conquest of the Skies* and believe anything in this repository requires modification or removal, please open an issue or contact the repository maintainer directly. The sole goal of this project is to allow owners of the 1998 game to continue playing it on modern operating systems.

---

## 4. Third-Party Components & Acknowledgements

| Component | Role | License / Terms |
|---|---|---|
| **MinGW-w64 & GNU GCC (i686)** | Compiles and links `strat_re.exe` and `dinput.dll` (not bundled in the repository). Release binaries link `libgcc` and `libstdc++` statically (`-static-libgcc -static-libstdc++`), explicitly permitted by the **GCC Runtime Library Exception v3.1** alongside GPL-3.0. | GPL-3.0 with GCC Runtime Library Exception v3.1 / ZPL-2.1 (MinGW-w64) |
| **Windows System DLLs & UCRT** | Runtime imports (`KERNEL32`, `USER32`, `GDI32`, `WINMM`, `OLE32`, `ADVAPI32`, `COMCTL32`, `ddraw`, `dsound`, `dplayx`). Provided by Windows 10/11. | Microsoft Windows OS |
| **`smackw32.dll` (Smacker Video Technology)** | Dynamically imported by name at runtime for intro/mission video playback. **Not included**; provided by the user's retail game folder. | RAD Game Tools (proprietary, user-supplied) |
| **DDrawCompat** ([narzoul/DDrawCompat](https://github.com/narzoul/DDrawCompat)) | Recommended external DirectDraw wrapper for v1.0 on Windows 10/11. **Not bundled**; download separately under its own BSD-style license. | BSD-2-Clause (external download) |
| **MicroQuill SmartHeap 3.x & MSVC 6 CRT** | Present inside the user's 1998 `strat.exe` (never copied here). In standalone `strat_re.exe`, their calls are replaced by our original compatibility layer (`src/core/crt_compat.*`). | Original vendor binaries (not included) |
| **Ghidra (NSA) & GNU Binutils** | Analysis tools used during development to study the binary (outputs are not published in this repository). | Apache-2.0 / GPL-3.0 |
| **AI Coding & Analysis Models** | Qwen3.8, GLM, Claude (Opus/Fable), and Gemini assisted with assembly reading, drafting C++ functions, audits, and test generation under strict human verification rules (see [METHODOLOGY.md](METHODOLOGY.md)). Every function was verified against assembly and automated differential/lockstep tests. | Disclosed for full provenance |

---

## 5. Rules for Contributors

By submitting a pull request to this repository, you agree that:
1. Your contribution is your own original work licensed under **GPL-3.0-or-later**.
2. You will **never** commit copyrighted game files (`.zpr`, `.smk`, `.bmp`, `.ico`, `.cur`, `.exe`, `.dll`), extracted binary blobs, or raw disassembly/decompilation dumps. (Automated CI enforces this via `tools/scripts/check_public_hygiene.py`.)
