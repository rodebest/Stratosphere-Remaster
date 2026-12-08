# Stratosphere: Conquest of the Skies (1998) — the rebuild, Build 1.0

This project rebuilt *Stratosphere: Conquest of the Skies* in C++ from its published retail
executable, so the game runs on Windows 10/11 x64 without the 1998 setup: the CD check, the
display-mode enumeration, the helper-thread shutdown races, the lost first menu click, the
alt-tab black screen and the invisible-system-cursor problem are handled, and the game keeps
its own data files, save format and registry layout.

Nobody here had the original source code. Every game function of the retail image was
reimplemented from its machine code, function by function, and checked against that code
(how: `LICENSE_NOTES.md`, section 2; per-function status: `docs/STATUS.md` and
`docs/VERIFICATION_REPORT.md`).

**You still need the original game.** Nothing in this repository is game content — see
`NOTICE.md` (and `LICENSE`) before you copy, host or sell anything.

---

## 1. The two forms you can run

| Form | File | What it is | Use it for |
|---|---|---|---|
| **Proxy DLL** | `dinput.dll` | Our code, loaded by the untouched `strat.exe` in place of the system `dinput.dll`. On start it patches every game function of the 1998 image in memory with its rebuilt twin; anything it does not patch keeps running as 1998 machine code. | Play the original exe with the fixes; A/B comparison against the untouched game (every function can be switched back on). |
| **Standalone exe** | `strat_re.exe` | The whole game as one executable of our own (`build.ps1 -Standalone`, zero-asset by default). It contains **zero bytes** of 1998 machine code, data, or resources — at startup it verifies your local `strat.exe` (SHA-256) and maps `.rdata`, `.data`, and `.rsrc` directly into memory. | Playing on Windows 10/11; the intended Build 1.0 artifact. |

Both read the same `modern_patch.ini` from the folder of the **running executable**, and both
write their log (`strat_re.log`) next to it. Both are 32-bit.

---

## 2. What you need

- **The installed game.** The retail folder with `data\` (the `dataNNNN.zpr` archives), `fmv\`,
  `forts\`, `Icons\`, `smackw32.dll` and `strat.exe`. The 1998 v1.00 executable is the one this
  work targets; its SHA-256 is `3fce37909a78fc82a9c532a4f5ca06817e6a1c6774dafb8d718a607875d5de92`
  (the string inside it reads `v1.00 Copyright 1998 Kodiak Interactive`).
- **DirectPlay enabled** — Control Panel → Programs → *Turn Windows features on or off* →
  *Legacy Components* → *DirectPlay*. Without it the game can sit at start-up while Windows
  tries to install the component.
- **A DirectDraw wrapper is strongly recommended**: DDrawCompat v0.7.1
  (`github.com/narzoul/DDrawCompat`) installed in the game folder as `ddraw.dll`. Modern drivers
  report no 8/16-bit desktop modes; the wrapper does, and it also gives you the pixel filter, the
  frame limiter and the alt-tab surface handling.
- `smackw32.dll` must stay in the folder: the intro/mission movies use the Smacker runtime, and
  both forms of the port import it.
- Windows 10 or 11, 64-bit. No admin rights needed (see section 6).

---

## 3. Install A — the proxy DLL, into your existing game folder

1. Copy `dinput.dll` into the game folder, next to `strat.exe`. (Windows looks in the
   application folder before the system directory, so the game loads ours; the 1998 exe needs no
   patching and no reinstallation.)
2. Copy `docs/modern_patch.ini.v1` into the same folder as `modern_patch.ini` — optional: those
   are already the compiled-in defaults, the file only makes them visible and reviewable.
3. Start the game the way you always did (the shortcut runs `Start Stratosphere.exe` →
   `Launch.exe` → `strat.exe`). Running `strat.exe` directly works too, but start it **from**
   that folder or it will not find its data.
4. Check `strat_re.log` in the folder: it should show `installed N/N rebuilt functions` and a
   `display modes: … selected 640x480x16` line, and no `CRASH` line at the end.
5. Back to a stock game: delete `dinput.dll`. Nothing else was written; the patch never modifies
   `strat.exe`.

## 4. Install B — the standalone `strat_re.exe`

1. Copy `strat_re.exe` (and `modern_patch.ini`) into your Stratosphere game folder alongside
   `strat.exe` (v1.00), `smackw32.dll`, `data\`, `fmv\`, `forts\`, and `Icons\`. `strat_re.exe`
   reads read-only data tables and Win32 resources from your local `strat.exe` at startup (zero
   1998 machine code is executed); it does **not** need `dinput.dll`.
2. If a `dinput.dll` is present, move it out for a standalone run: the port's own recorded runs
   used a copy of the game folder *without* `dinput.dll`, so that the proxy can never be part of
   the result.
3. DDrawCompat is configured per executable name: the game copy in this checkout carries both
   `DDrawCompat-strat.ini` and `DDrawCompat-strat_re.ini`. Copy your existing
   `DDrawCompat-strat.ini` to `DDrawCompat-strat_re.ini` or the wrapper runs on its defaults and
   you lose the filter/limiter settings.
4. Start `strat_re.exe` from that folder (a shortcut is fine — set its *Start in* to the game
   folder). The log is `strat_re.log` next to the exe.
5. Saves, key layout (`Current.str`) and the fortress/screenshot files are written in the game
   folder exactly as in 1998, so the two forms and the original game share them.
6. Two copies at once (host/join tests): set `STRAT_RE_MULTI_INSTANCE=1`; the 1998
   single-instance mutex keeps its result but lets the second copy continue.
7. The standalone build deliberately maps the address range of the old 1998 code no-access, so a
   stray jump into it logs `stray 1998 address` instead of running garbage. `STRAT_RE_GUARD_1998=0`
   turns that guard off (only useful while debugging a crash).

## 5. Build it yourself

```
powershell -ExecutionPolicy Bypass -File ./build.ps1            -> build\dinput.dll
powershell -ExecutionPolicy Bypass -File ./build.ps1 -Standalone -> build\strat_re.exe
powershell -ExecutionPolicy Bypass -File ./tools/test/selftest.ps1
powershell -ExecutionPolicy Bypass -File ./tools/test/unit_tests.ps1
```

The 32-bit compiler is MinGW-w64 i686 GCC (bundled `tools\mingw32`, or any `i686-w64-mingw32-g++` / `g++`
on `PATH` such as MSYS2 MINGW32 or WinLibs). Zero-asset standalone builds (`build.ps1 -Standalone`) require
neither `original\strat.exe` nor `decomp\` to compile! Layout of the sources: `ARCHITECTURE.md` and `docs/source_layout.md`.

---

## 6. `modern_patch.ini`

Every key, its type, its default and what exactly it changes: `docs/ini_reference.md`.
Every deliberate change from the 1998 game, with its switch: `docs/deviations.md`. The settings
this build recommends (and the compiled-in defaults) are in `docs/modern_patch.ini.v1`:

```ini
[display]
;width=1920         ; forced resolution is opt-in; uncomment both to use it
;height=1080
windowed=0          ; parsed, not implemented yet
borderless=0        ; parsed, not implemented yet
[camera]
fov=1.0             ; lens multiplier, 1.0 = stock
cameradtfix=snap    ; rain/snow divide-by-zero guard
[fps]
maxfps=0            ; 0 = uncapped (stock); a cap is opt-in
spinus=0
hirestimer=1
[misc]
strict1998=0        ; 1 = run every switch as in 1998 (section 7)
nocd=0              ; 1 = skip the CD scan
registryredirect=1  ; 1 = use HKCU; a name = own sub-key for a test copy
soundinitfix=1      ; clean stop of the sound streaming thread
inputthreadfix=1    ; clean stop of the DirectInput worker
musicstreamfix=1    ; keep the music across a lost DirectSound buffer
sound3dpanfix=0     ; opt-in fix of the 1998 pan typo
cursoralttabfix=1   ; alt-tab / minimise deadlock guard in the cursor worker
menufirstclick=1    ; the first main-menu click also presses the button
[compat]
displaymodefix=1    ; fall back to a mode modern drivers do report
[graphics]
fix_smooth_vertex_normals=0   ; opt-in fix of two 1998 terrain-normal bugs
```

How the file is read (from `src/core/config.cpp`): sections and keys are case-insensitive, values
are not; `;` and `#` start a comment; a line or name that is too long is dropped and the log says
which ini line; a missing file means all defaults. Each switch is read **once** at first use, so
editing the file while the game runs does nothing (only `nocd` is re-read on every CD scan).

Resolution: at 640x480 everything is stock. A forced size (`width`/`height`, or the older
`STRAT_RES=WxH` environment variable, which wins) runs the mission view at that size with the
game's own HUD tables and a horizontal-FOV adjustment; menus and movies stay 640x480. The sizes
the parser takes are 640x480, 800x600, 1024x768, or any WxH with W≥1024 and H≥768 up to 4096x4096;
anything else is logged and ignored. 800x600, 1024x768 and 1920x1080 have been run in game.

---

## 7. Exact-1998 mode: `strict1998=1`

`[misc] strict1998=1` in the ini, or `STRAT_RE_STRICT_1998=1` in the environment, reverts **every**
switch above to its 1998 behaviour — including the ones that default to ON. `strict1998` wins over
the switch's own ini key; only a switch's own environment override
(`STRAT_RE_MENU_FIRST_CLICK`, `STRAT_RE_REGISTRY_REDIRECT`, `STRAT_RE_CURSOR_ALTTAB_FIX`,
`STRAT_RES`) beats it.

Two things this switch cannot reach:

- Changes with **no switch of their own** (`docs/deviations.md` section 1: the chat-key fix, the
  back-buffer retry after `DDERR_SURFACELOST`, the display-loss restore, the cursor handling,
  the mouse-release coordinate fix, the video-player guard, …). In the proxy build those are
  switched off per function with `STRAT_RE_DISABLE=<va,...>`, per file with
  `STRAT_RE_DISABLE_SRC=<file,...>`, per list file with `STRAT_RE_DISABLE_FILE=<path>`, and
  entirely with `STRAT_RE_DISABLE=all` (which gives you the untouched 1998 game with only our
  crash logger around it). **These switches work only in the proxy build** — the standalone exe
  has no 1998 code to fall back to.
- The CRT and heap of the original image: in the proxy build the game's own SmartHeap/MSVC6 CRT
  code keeps running; the standalone build replaces it with its own compatibility layer
  (`src/core/crt_compat.*`, inventory in `docs/crt_calls.md`), so printf/heap corner behaviour is
  the closest equivalent, not the 1998 bytes.

The differential self-test (`tools/test/selftest.ps1`) runs in strict-1998 mode on purpose: it
compares our code against the 1998 code on random inputs. It is not the game — a passing test is
evidence about that function, not a playtest.

---

## 8. Windows 11 notes

- **No admin rights.** The 1998 game stores its settings under
  `HKLM\Software\Kodiak Interactive\Stratosphere\1.00.000`; for a non-elevated user those writes
  can fail or be virtualised. With `registryredirect=1` (the default) the game reads and writes
  the same sub-key under **HKCU** instead. `registryredirect=<name>` (letters, digits, `_`, `-`,
  `.`) gives one installed copy its own key `HKCU\Software\Kodiak Interactive\Stratosphere\1.00.000\<name>`,
  seeded once from the existing values — use that when you run several copies side by side.
  `registryredirect=0` restores the 1998 HKLM path (the standalone exe is deliberately built
  without a manifest so Windows' registry virtualisation still applies there).
- **Alt-tab.** Three things cooperate: `[misc] cursoralttabfix=1` (the 1998 cursor worker and
  DirectDraw take two locks in opposite order on minimise — that inversion hangs exclusive-mode
  play), `[misc] musicstreamfix=1` (the DirectSound buffer lost across a mode change used to
  destroy the music stream for the rest of the mission), and DDrawCompat's `AltTabFix = keepvidmem`.
  If the screen does go black, `STRAT_RE_WATCHDOG=1` logs the stuck thread's registers and stack
  and, at the limit (`STRAT_RE_WATCHDOG_LIMIT`, default 20 s), ends the game so the desktop comes
  back; Ctrl+Alt+End is DDrawCompat's own emergency quit.
- **Display loss (monitor off, sleep, resolution change).** The 1998 game restored only its
  display surfaces; textures, sprites, fonts and the in-game cursor stayed lost. The rebuild
  reloads them from snapshots taken at load and asks the HUD for a full repaint. Always on, no
  switch; `STRAT_RE_TRACE_SURFACE=1` logs what is lost and restored.
- **System cursor.** The 1998 `HideCursor` replaces three *system* cursors with a blank one;
  after a crash the pointer stays invisible in every other program. The rebuild never touches
  system cursors, and if a previous run of the game did not exit cleanly (a marker file
  `strat_re.running` next to the exe survived), it reloads your cursor scheme at the next start.
  `STRAT_RE_CURSOR_REPAIR=1` reloads it on every start.
- **Settings, saves and logs live in the game folder**, not in a per-user app-data folder, as in
  1998: `strat_re.log` (the previous run is kept as `strat_re.prev.log`), `strat_re_coverage.txt`
  (with `STRAT_RE_COVERAGE=1`), `strat_re_selftest.txt` (self-test report), save games,
  `Current.str` / `Default.str`.
- **CD check.** The 1998 start-up scans the disc. With the game installed on disk and no drive
  present, that scan is the thing that can stall the launcher; `[misc] nocd=1` skips it and sets
  the game's own "no disc" state (the 1998 behaviour is kept when `strict1998=1`, so a parity run
  cannot accidentally skip the scan).

---

## 9. Troubleshooting

First, always look at `strat_re.log` next to the exe: the last lines name the phase that was
reached, and a `CRASH code=… at …` block carries the registers and a stack scan.

| Symptom | Likely cause | What to do |
|---|---|---|
| No window at all, process sits there with ~0 % CPU | Windows waiting to install DirectPlay | Enable *Legacy Components → DirectPlay*, reboot |
| `SetDisplayMode to 0x0x0 failed`, or the game exits after the intro | The driver (or an old wrapper) reports no usable 8/16-bit mode | Keep `[compat] displaymodefix=1`; use DDrawCompat 0.7.1 (the 2016-era `ddraw.dll` bundled with some shelf packages is not enough) |
| "D3D Init failed." when you press Play Game | The Direct3D device/mode could not be created — usually no working wrapper, or a mode the driver refuses | Check that `ddraw.dll` (DDrawCompat) is in the folder, try stock 640x480 (comment out `width`/`height`), then send the `strat_re.log` section |
| Game hangs after alt-tab / minimise | The 1998 cursor-worker/DirectDraw lock inversion | `[misc] cursoralttabfix=1` (default ON); with `STRAT_RE_WATCHDOG=1` you get the stuck thread's registers in the log instead of a black screen |
| Music stops for the rest of a mission after a mode change or alt-tab | The streaming buffer was lost and the refill gave up | `[misc] musicstreamfix=1` (default ON); the log marks the wrapped write position with `Sound_FillStream: …` |
| Textures, HUD or the in-game cursor go black after the monitor slept | The 1998 restore only handles the display surfaces | Automatic (no switch). Reproduce with `STRAT_RE_TRACE_SURFACE=1` and check `texture restore:` / `sprite restore:` lines |
| Rain/snow particles freeze or vanish; wind reads cell (0,0) | The 1998 particle update divides by a zero frame delta on fast CPUs | `[camera] cameradtfix=snap` (default ON); `off` = 1998 behaviour |
| Player name / tutorial flag is not remembered | HKLM writes fail for a non-admin user | `[misc] registryredirect=1` (default ON); check `HKCU\Software\Kodiak Interactive\Stratosphere\1.00.000` |
| After a crash, the Windows pointer is invisible in other programs | The 1998 cursor code replaced system cursors | Automatic cursor repair on the next start; or `STRAT_RE_CURSOR_REPAIR=1`; or restore the pointer scheme in the Windows Mouse properties applet |
| A menu click is swallowed while the tour narrates | The 1998 gate on the "Show Tutorial Menu" flag | `[misc] menufirstclick=1` (default ON) |
| Only one copy of the game will start | The 1998 single-instance mutex | `STRAT_RE_MULTI_INSTANCE=1` for host/join testing |
| You suspect one rebuilt function | — | Proxy build only: `STRAT_RE_DISABLE=<hex va,...>` (or `STRAT_RE_DISABLE_SRC=menu.cpp`, `STRAT_RE_DISABLE_FILE=<path>`, `STRAT_RE_DISABLE=all`). Hooks with a signature are checked against your image before patching and **skipped with a log line** when the bytes differ — a lot of skipped hooks means your `strat.exe` is not the v1.00 build this work targets |
| The ini seems ignored | A key before any `[section]`, or a too-long name/line | The log names the dropped line (`modern_patch.ini: line N: … dropped`); keys are read once at first use, so restart after editing |
| Something crashed and the log says `dinput.dll+0x…` | — | The address maps into our DLL: `python tools/scripts/dlladdr.py` with `build\dinput.dll.debug` resolves it to file and line |

---

## 10. Verification status (V1–V9 ALL GREEN)

Build 1.0 passed all nine automated and real-PC verification gates (`docs/VERIFICATION_REPORT.md`,
verified 2026-12-07/08 at `5cd1738e` and re-verified with the zero-asset runtime loader):

- **V1 Complete code ownership:** All 2,497/2,497 game functions replaced in C++ (0 unbound reachable ranges).
- **V2 Standalone independence:** Zero 1998 machine code (`lifted_code.cpp` removed); runtime `PAGE_NOACCESS` guard over `0x00401000..0x0053afff`.
- **V3 Data, resource & import parity:** Verified bit-exact `.rdata`/`.data`/`.rsrc` runtime load from retail `strat.exe` v1.00.
- **V4 CRT & heap parity:** `crt_oracle.py` 69,570 cases (0 unexplained, 0 faults) and `heap_poison_sweep.py` exit 0.
- **V5 Per-function equivalence:** `1,928/1,928` differential self-tests pass (0 failures); `44/44` Unicorn CPU snapshot replays pass (`E3=2,235`, `E2=0`, `E1=0`, `E0=0`, `dead=0`).
- **V6 Whole-game 3-way lockstep:** `266/266` headless campaign, skirmish, tutorial, and menu runs (up to 50,000 ticks) identical across 1998 original vs. proxy vs. standalone; byte-exact savegame cross-loading (`file_outputs.py --crossload`).
- **V7 Wire protocol:** DirectPlay loopback payload equality + live 2-instance host/join verified. (2-PC physical LAN remains optional post-1.0.)
- **V8 Real-PC Windows 11 playtest:** Verified boot, 640×480 & 1024×768 Greyvale 3D, Tutorial, Campaign, Options, Save/Load (`aa1.sav`), and 3× live 3D Alt-Tab stress (`0` crashes/hangs).
- **V9 Reproducible build:** Two clean `-Full` rebuilds produce identical binary hashes.

---

## 11. Credits

- **The 1998 game**: *Stratosphere: Conquest of the Skies*, developed by Kodiak Interactive (the
  executable's own string: `v1.00 Copyright 1998 Kodiak Interactive`) and released in 1998 by
  Ripcord Games. The game, its engine, its art, music and movies belong to whoever holds those
  rights today; this project claims none of it (see `LICENSE_NOTES.md`).
- **The shelf copy** this work started from, including its repacker's notes
  (`README - Fixes.txt`, `Quick Reference Card.txt`, the launcher chain and key layouts).
- **DDrawCompat** by narzoul — the DirectDraw wrapper that makes the 1998 display path usable.
- **Ghidra** (NSA) for the disassembly and decompilation, **binutils/MinGW-w64** for objdump, nm,
  windres and the compiler, **Smacker Video Technology** for the movie runtime that ships with the
  game.
- **AI models** did a large part of the reading and writing: Qwen3.8-Flash-Next and GLM-5.3-Flash
  ran unattended overnight loops, and Claude (Opus/Fable) and Gemini sessions contributed reviews,
  audits and code. Every commit records the model that produced it (`Model:` trailer) and how far
  it was checked (`Evidence:`); the rule throughout was that a claim only counts once it was seen
  in the assembly of the 1998 binary.
- **The maintainer** who kept the checkout alive, ran every in-game test, and refused to let an
  unverified function ship.
