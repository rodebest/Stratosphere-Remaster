# Status (generated)

Written by `python tools/scripts/status.py` on 2026-12-08 02:54, tree at `5cd1738e 2026-12-07 21:10`. **Do not edit by hand**: run the script again. What each number counts is in the script header.

| What | Count | Note |
|---|---|---|
| Functions in `strat.exe` (function list) | 2909 |  |
| of those library (SmartHeap + CRT ranges) | 412 | not rebuilt by hand |
| of those game functions | 2497 |  |
| Hook registrations in `src/` | 2499 | 2498 `RE_REPLACE`, 1 wraps |
| Game functions replaced (`RE_REPLACE`) | 2496 | 100% of the game functions |
| Library functions replaced | 2 |  |
| Hooks without a signature in the source | 94 | covered by the table `build.ps1` generates |
| Replaced functions kept off by default | 0 |  |
| Replaced functions off as "untested" (generated list) | 0 | `src/core/default_disabled_untested.h`, `tools/scripts/gen_default_off.py` |
| Addresses with a self-test (`RE_SELFTEST`, outside `#if 0`) | 1928 |  |
| Replaced functions with a self-test | 1928 | 77% |
| Replaced functions with only a skip note (`RE_SELFTEST_SKIP`) | 241 | 10% |
| Replaced functions with neither | 329 | 13% |
| Open task lines in `TASKS.md` | 4 | 3 Claude, 1 runtime |
| Closed task lines in `TASKS.md` | 21 |  |

## Last runs found on this machine

These files are from the last time someone ran the tool, not necessarily from this commit.

- Self-test: selftest: 1927 tests run: 1927 pass, 0 fail, 0 bad, 0 skipped, 0 uninit, 0 nondet, 0 weak (`build/selftest/strat_re_selftest.txt`, 2026-12-07 06:10)
- Coverage in the game (`STRAT_RE_COVERAGE=1`): (no summary line) (`game/strat_re_coverage.txt`, 2026-11-20 10:31)

## Evidence levels (verification matrix v1, M140f)

From `docs/verification_matrix.tsv` (`python tools/scripts/verification_matrix.py`; levels as in `docs/plans/recompilation_verification_plan.md` section 1):

| Level | Functions |
|---|---|
| E3 | 2235 |
| E2 | 0 |
| E1 | 0 |
| E0 | 0 |
| dead | 0 |

## Open task lines by lane

- **Claude** (3): Milestone 132a: remove `RE_REPLACE`/`RE_WRAP` scaffolding...; Milestone 132c: split big `src/game/` files into original...; Milestone 133: modern D3D11/Vulkan graphics backend (afte...
- **runtime** (1): Milestone 131c (optional): 2-PC physical LAN DirectPlay v...

## Replaced functions per source file

Sorted by the number without a self-test and without a skip note.

| File | Replaced | Self-tested | Skip note only | Neither |
|---|---|---|---|---|
| `world.cpp` | 391 | 278 | 34 | 79 |
| `d3dapp.cpp` | 222 | 127 | 25 | 70 |
| `menu.cpp` | 91 | 46 | 2 | 43 |
| `menu_widgets.cpp` | 60 | 29 | 0 | 31 |
| `screens.cpp` | 44 | 23 | 1 | 20 |
| `sky.cpp` | 42 | 31 | 0 | 11 |
| `dialogs.cpp` | 34 | 20 | 4 | 10 |
| `modelmgr.cpp` | 20 | 10 | 0 | 10 |
| `fortfile.cpp` | 16 | 9 | 1 | 6 |
| `msound.cpp` | 36 | 22 | 8 | 6 |
| `image_util.cpp` | 25 | 20 | 0 | 5 |
| `renderqueue.cpp` | 43 | 21 | 17 | 5 |
| `net_sync.cpp` | 120 | 112 | 4 | 4 |
| `fastkey.cpp` | 8 | 5 | 0 | 3 |
| `options.cpp` | 12 | 9 | 0 | 3 |
| `terrain.cpp` | 80 | 74 | 3 | 3 |
| `unit_texture.cpp` | 3 | 0 | 0 | 3 |
| `world_editor.cpp` | 55 | 43 | 9 | 3 |
| `clock_fixes.cpp` | 5 | 2 | 1 | 2 |
| `unit_texture2.cpp` | 2 | 0 | 0 | 2 |
| `ddraw_display.cpp` | 2 | 1 | 0 | 1 |
| `explore_render.cpp` | 40 | 35 | 4 | 1 |
| `fastmouse.cpp` | 19 | 18 | 0 | 1 |
| `mpsetup.cpp` | 38 | 25 | 12 | 1 |
| `net_transport.cpp` | 100 | 90 | 9 | 1 |
| `projectile.cpp` | 72 | 66 | 5 | 1 |
| `registry_fixes.cpp` | 1 | 0 | 0 | 1 |
| `sprite.cpp` | 25 | 22 | 2 | 1 |
| `tacmap.cpp` | 35 | 31 | 3 | 1 |
| `unit_texture3.cpp` | 1 | 0 | 0 | 1 |
| `bitmap_font.cpp` | 9 | 9 | 0 | 0 |
| `camera.cpp` | 29 | 26 | 3 | 0 |
| `component.cpp` | 124 | 124 | 0 | 0 |
| `cursor.cpp` | 21 | 19 | 2 | 0 |
| `entities.cpp` | 26 | 24 | 2 | 0 |
| `explore.cpp` | 46 | 42 | 4 | 0 |
| `font.cpp` | 38 | 32 | 6 | 0 |
| `fortress.cpp` | 120 | 104 | 16 | 0 |
| `fortress_ai.cpp` | 12 | 12 | 0 | 0 |
| `heightfield.cpp` | 40 | 40 | 0 | 0 |
| `image_dispatch.cpp` | 7 | 5 | 2 | 0 |
| `image_flic.cpp` | 3 | 0 | 3 | 0 |
| `image_gif.cpp` | 9 | 7 | 2 | 0 |
| `image_lbm.cpp` | 5 | 3 | 2 | 0 |
| `image_pcx.cpp` | 3 | 2 | 1 | 0 |
| `input.cpp` | 18 | 17 | 1 | 0 |
| `net_chat.cpp` | 25 | 25 | 0 | 0 |
| `net_opcodes.cpp` | 30 | 30 | 0 | 0 |
| `obb.cpp` | 5 | 5 | 0 | 0 |
| `observer.cpp` | 17 | 16 | 1 | 0 |
| `resolution.cpp` | 1 | 1 | 0 | 0 |
| `savegame.cpp` | 54 | 36 | 18 | 0 |
| `scenevis.cpp` | 30 | 29 | 1 | 0 |
| `scriptvm.cpp` | 37 | 32 | 5 | 0 |
| `smack_player.cpp` | 18 | 11 | 7 | 0 |
| `stats.cpp` | 51 | 41 | 10 | 0 |
| `texture_asset.cpp` | 10 | 9 | 1 | 0 |
| `vfs.cpp` | 63 | 54 | 9 | 0 |
| `wireframe3d.cpp` | 5 | 4 | 1 | 0 |
