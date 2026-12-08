# Plan: test every rebuilt function against the original without booting the game

Written 2026-11-20 (Claude, Opus 5.5) at the user's request. Numbers from `docs/STATUS.md` (2026-11-19),
`docs/standalone_diffemu.md` and `docs/reviews/headless_sim_138g.md`.

## 1. The question

Can the recompiled code (`src/`, as the proxy `dinput.dll` and as `strat_re.exe`) be compared with the 1998
`strat.exe` without a window, a GPU, a person or a monitor? **Yes. Most of the machinery exists already.**
What is missing is breadth: today the headless runs only exercise the simulation tick, with no input, no
rendering and no menus, and the per-function emulator feeds random inputs that crash on both sides 60% of the time.

## 2. What exists (2026-11-20)

| Layer | Tool | What it compares | Reach today |
|---|---|---|---|
| L1 self-test | `tools/test/selftest.ps1`, `src/core/selftest.h` | rebuilt vs original function **in the same process** (strat.exe loaded, entry point patched, the game never starts), seeded random inputs, return value + memory | 1107 of 2256 functions (49%); 113 skip notes; **1036 with neither** |
| L2 differential emulation | `tools/scripts/diff_emulate.py` (Unicorn) | every rebuilt function vs its 1998 bytes, random inputs, callees stubbed, compares return, call log, written memory | 2193 pairs, 1708 "equal", 0 open mismatches; about 60% of runs fault on BOTH sides (random `this` pointers), so deep functions get few real runs |
| L3 loader fuzzing | `diff_emulate.py --fuzz` | file loaders on mutated real files (saves, .for, .lbm) | a handful of loaders |
| L4 headless mission sim | `STRAT_RE_HEADLESS_SIM`, `src/debug/headless_sim.cpp`, `tools/test/headless_sim.ps1`, `trace_diff.py` | 5,000 mission ticks in about 1 s, null DirectDraw/D3D/DSound/DInput, a per-tick state hash; 1998 vs proxy vs `strat_re.exe` | 5 missions; only `Clock_MissionTick`. No input (the null DirectInput returns nothing), `Execute` is a no-op, no menus, no save/load |
| L5 game coverage | `STRAT_RE_COVERAGE=1` | which rebuilt functions ran | 1092 of 2224 in a 3-minute real run (2026-11-15) |

## 3. The method: one harness, four extensions

The core idea: **the headless simulation becomes the test driver, and everything the original does during a
headless run is recorded and replayed against the rebuilt code**, so every function gets real inputs instead of random ones.

### H1. Drive more of the game headless (input, menus, save/load)
- **Input scripts.** The null `IDirectInputDevice2A::GetDeviceState` (headless_sim.cpp:1383; today it
  returns all zeros) and the window message hooks read a script: `tick, device, bytes` (keyboard 256-byte
  state, mouse DIMOUSESTATE). Two sources: (a) recorded from a real session (new: a recorder next to
  `src/debug/input_trace.cpp`, which today only logs mouse/activation messages and cannot be replayed),
  (b) generated: a seeded "monkey" that presses game keys and clicks the screen at random. With
  the same seed both builds get identical input, so `trace_diff.py` stays valid.
- **Menu mode.** `STRAT_RE_HEADLESS_SIM=menu:<script>`: start at the main menu instead of jumping into a
  mission, and run `MenuFrameStep` per tick. `menu.bin` lists every page and widget with its rectangle, so a
  generator script can write one input script per widget ("click it, wait, Escape"). That covers
  `menu.cpp`, `menu_widgets.cpp`, `screens.cpp`, `dialogs.cpp`, `mpsetup.cpp`, the fort builder and options.
  These are the files with the fewest self-tests (menu_widgets 2/50, dialogs 1/33, screens 7/44).
- **Save/load.** The script can say `save <slot>` at tick N and `load <slot>` later; trace the run that
  continues after the load and compare it with the straight run AND with the 1998 build.
- **All missions.** Tutorial, every campaign mission, skirmish, 50,000 ticks each (each is under 20 s).

### H2. Compare the rendering without a GPU
- The null `IDirect3DDevice2::Execute` (headless_sim.cpp:1111, now `Com_Noop3`) hashes the execute buffer's
  instruction and vertex stream; `Blt`/`BltFast`/`Flip` hash their rectangles and the source surface
  bytes; `Lock` already returns a flat RAM buffer, so the 2D surfaces (HUD, fonts, menus, tactical map,
  cursor) can be hashed on `Unlock`. These hashes go into the per-tick trace as one more column.
- Result: terrain, sky, sprites, HUD, radar, tacmap, font and blit code is compared draw call by draw call.
  A difference names the frame and the draw call, and with `STRAT_RE_DISABLE_SRC` bisection (already
  used in 138g) the function.
- The same for sound: the null DirectSound buffer records `Play`/`SetVolume`/`SetPan`/`SetFrequency` and the
  bytes written through `Lock`, and the trace hashes them.

### H3. Record and replay: real inputs for the per-function comparison
This is the step that lifts every reachable function from "random input" to "real input".
1. In a headless 1998 run (`STRAT_RE_DISABLE=all`), record for each function the first K calls (K = 20, and
   again whenever the call stack differs): the registers, the stack argument bytes, and a **full memory
   snapshot** at that moment (the process is small: about 30 MB, so `MiniDumpWriteDump` with full memory,
   or a page copy of the data sections and the heap, done every few hundred ticks plus a log of which calls
   happen after each snapshot).
2. `diff_emulate.py --replay <snapshot> <call>` maps the snapshot into Unicorn, places the arguments, and
   runs the 1998 function and the rebuilt function from the identical state. Callees can now really
   execute (the memory is real), so there are no stubs and no random `this` pointers. The comparison stays
   the same: return value, written memory, call sequence.
3. Every mismatch becomes a loop line with the snapshot as its reproducer (the same format as M127i).

This replaces "60% both-fault" with real game states for every function the headless runs reach.

### H4. One report, one gate
`tools/test/verify_all.ps1` runs L1 + H1–H3 and writes `docs/verification_matrix.md`: one row per
rebuilt function with the strongest evidence it has:
`replay-equal (n states)` > `selftest PASS (block %)` > `sim-covered, trace same` > `emulated-equal (random)` > `none`.
The goal is that every function has at least one real-input differential check; the rest are listed with a
reason (for example "only runs on a real network" or "only after a DirectDraw surface loss").

## 4. What still needs a real boot after this

A short smoke checklist instead of gates A–P: real DirectDraw/DDrawCompat modes and resolutions, alt-tab
and surface loss (the W11 hang), the mouse cursor, audible sound, FMV playback with the real codec, and a
two-PC multiplayer game over real DirectPlay (131c, also rebuild vs the 1998 game). These are hardware/driver behaviours that no null backend can show.

## 5. Order of work and who does it

| Step | Work | Lane | Done when |
|---|---|---|---|
| 0 | Apply/verify the two pending Gemini patches (self-test CRT start + heap fix; standalone + 0x0049af90 fixes) | runtime agent, running 2026-11-20 | full self-test green; 5 missions `same` on proxy AND `strat_re.exe` |
| 1 | Headless coverage: run all missions headless with `STRAT_RE_COVERAGE=1`; list rebuilt functions with no evidence of any kind | Qwen (script + runs) | `docs/verification_matrix.md` v0 exists |
| 2 | Input script support in the null DirectInput + the window-message hooks; seeded monkey generator | Claude (design) then Qwen (generator) | a monkey run of greyvale is `same` on all three builds |
| 3 | Menu mode + per-widget scripts from `menu.bin` | Claude (menu-mode entry) then Qwen (scripts) | every menu page opened headless, traces `same` |
| 4 | Render + sound hashes in the null backend | Claude | a hash column in the trace; greyvale `same` |
| 5 | Snapshot recording + `diff_emulate.py --replay` | Claude (harness), Qwen (triage lines) | every function reached in steps 1–4 has a replay verdict |
| 6 | `verify_all.ps1` + matrix; loop lines for the `none` rows (self-tests as today) | Qwen | `none` rows = only the reasons listed in section 4 |

Each mismatch from steps 1–5 becomes a self-contained bold loop line (file, VA, reproducer, gate), the way
M127i and 138g lines are written now, so Qwen does the fixing. This keeps the expensive models on the
harness and the cheap one on the volume.

Rough reach: the 1092 functions a real 3-minute game touched are a lower bound for what steps 1–3 reach;
menus and save/load add most of the UI files. A realistic target is 1,900–2,100 of the 2,256 functions with
real-input evidence, the rest named in section 4.

## 6. Status

- Step 0: done (runtime lane, 2026-11-20).
- Step 1 (139a): done 2026-11-20. 11 launchable missions `same` at 20000 ticks, 534 functions executed headless;
  valleys 2, 4, 9, 10, 11, 12 cannot be launched by the shortcut launcher (the 1998 reference itself crashes or
  hangs) - menu mode (step 3) is meant to replace that path. R46 in `docs/handoff/runtime_results.md`.
- Step 2 (139b): done 2026-11-20. Input does NOT go through DirectInput (only the joystick does): keyboard and
  mouse reach the game through two WH_KEYBOARD hooks (FastKey 0x4e0430, d3dapp 0x00428750), one WH_MOUSE hook
  (FastMouse 0x4e0e70), the window procedure and `GetAsyncKeyState`. So the design is a **frame mode** that runs
  the game's real WinMain loop and delivers script messages through those hooks the way Windows does (details in
  `src/debug/headless_sim.cpp`). Monkey run greyvale `same` on all three builds.
- Step 3 (139c): done 2026-11-20 (11 of 13 pages): menu mode + menu.bin dump; main-screen hot rectangles (dump rows page -1)
  and `tools/scripts/headless_menu_scripts.py` for the 4 main entries (all `same`, each reaches its screen); the
  `--explore` walk: pages 1, 2, 5, 7, 8, 9 and 80 widget scripts, all `same`; page 10 via Escape in a mission run.
  Mission root (`--mission greyvale`): pages 10, 11, 12, 89/89 `same`; page 4 by hand script, `same`. Step 3 done
  except pages 3 and 6 (only below 640 wide: 139c-1). The harness now snapshots/restores the game state files (Current.str, forts,
  saves, CFD) around every pass: a probe that pressed "Accept Settings" had changed Current.str and broke
  every later frame-mode mission (1998 crash at 0x004722eb). First menu finding: 139-fix-1 (one click, one extra `rand()` in the rebuild). 139-fix-1 closed the same day: harness, not code (registry redirect + the documented first-click
  deviation); `headless_sim.ps1` now switches state-changing deviations off in both passes (`-KeepDeviations` keeps them).
- Step 4 (139d): DONE 2026-11-21. `headless_sim.ps1 -AV` (render + sound hashes per trace line,
  detail log and frame dumps for triage). Findings fixed: 139d-fix-1 (rain streaks, x87 reload in sky.cpp),
  139d-fix-2 (hex effect Z sign + 3D sound y = posY in CFortress_DestroyHexAndCheckCalving), 139d-fix-3
  (g++ kept a float spill in a register in the shadow projection). greyvale, campaign:1, single:0:1 and
  single:6:0 are `same` with -AV at 1500 frames. The null GetStatus answers "playing" to the
  sound worker thread so sound hashes are deterministic.
- Step 3 addendum (139c-1, 2026-11-21): pages 3 and 6 are dead code in the 1998 game (width is never below 640); see TASKS.
- Step 5 (139e): harness DONE 2026-11-21 (recorder, `-ReplayLayout`, `diff_emulate.py --replay [--deep]`), 4 recordings replayed; one real bug (139e-fix-1). Coverage of every reached function still open (see TASKS 139e "Left").
