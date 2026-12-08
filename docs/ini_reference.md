# `modern_patch.ini` reference (Milestone 20)

Input for G7 (`README_PATCH.md`). Written from `src/core/config.cpp`/`config.h` and every
`Config_*` call in `src/` (2026-10-26, Maya M20). Status labels follow
`gemini_antigravity_prompt.md` rule 2 (`builds` / `asm-checked` / `ran in game` /
`A/B verified`) and are backed by the commits cited; nothing here is verified by the runtime
lane yet (`docs/handoff/runtime_results.md (main checkout, master)` does not exist as of
this writing), so no key is labelled `A/B verified` on runtime evidence alone.

## The file and the loader (`src/core/config.cpp`)

- File name: `modern_patch.ini`, read from the directory of `strat.exe`
  (`GetModuleFileNameA` at `Config_Load`, `config.cpp:137`), falling back to `.\modern_patch.ini`
  (the current working directory). Missing file = all settings stock (`config.cpp:160`).
- Loaded lazily, once, on the first `Config_*` access; every lookup goes through
  `config_find` (`config.cpp:176`) which calls `Config_Load` first.
- Parser (`parse_line`, `config.cpp:68`): `[section]` headers, `key=value` lines, `;` and
  `#` comments, spaces/tabs and trailing CR trimmed. Section and key names are
  **case-insensitive** (stored lower-cased); **values keep their case**. A later duplicate
  key in the same section replaces the earlier value (also when the table is full). Limits
  (since review 2.6, 2026-11-10): section ≤ 31 chars, key ≤ 47 chars, value ≤ 259 chars, a
  line ≤ 1022 chars, 256 entries total. An entry that does not fit is dropped with a
  `strat_re.log` line that names the ini line (`modern_patch.ini: line N: ... dropped`); the
  keys under a too-long section name are dropped too. A key before any `[section]` is ignored.
- Types: `Config_Int` (decimal, or hex with a `0x` prefix; `060` is 60, never octal;
  unparsable text is 0), `Config_Float` (`strtod`), `Config_Bool` (recognised true:
  `1/on/yes/true`; false: `0/off/no/false`, any case; anything else keeps the default),
  `Config_String` (raw trimmed value, case preserved; keyword settings such as
  `cameradtfix` compare it without case).
- The load is thread-safe: a second thread that asks for a setting while the first one
  loads the file waits for the finished table.
- Every hook reads its key once at first use and caches it; changing the ini mid-run does
  nothing (except `nocd`, which is re-read on each CD scan). `fov` is read once, at the first
  projection set-up (it was re-read on every set-up before 2026-11-10).

## Key index (20 keys, exactly the `Config_*` call sites in src/)

Grep used: `Config_(Int|Float|Bool|String)\(` over `src/` (selftests excluded). 20 keys,
all listed below (`[compat] displaymodefix` added in M143-C2, 2026-11-27; `[misc] cursoralttabfix` in the W11 close-out; `[misc] strict1998` in M140-ini). The first version of this file listed 11; `[graphics]
fix_smooth_vertex_normals`, `[misc] musicstreamfix` and `[misc] sound3dpanfix` were added on
2026-11-10 (review 8.2) after a fresh grep, `[fps] spinus` and `[fps] hirestimer` with the
new frame pacer (review 2.8, same day). Every key appears in
`docs/modern_patch.ini.example` with the same default. Deliberate differences from the 1998
game, with or without a switch: `docs/deviations.md`.

### `[display]`

| Key | Type | Default | Allowed values | What it changes | Status |
|---|---|---|---|---|---|
| `width` | int | 0 (= stock 640x480) | `640x480`, `800x600`, `1024x768`, or any W≥1024,H≥768 up to 4096x4096 (both must pass `res_ok`, `resolution.cpp:20`; anything else is logged and ignored) | Forces the mission resolution: overrides the options-screen result in `Res_ApplyOptions` (hook of `0x004f43a0`, writes `0x5749a8/ac`, `0x544ea0/a4`, `0x574b7c`), selects/patches the HUD layout tables in `Res_LayoutSelect` (RE_REPLACE of `0x00477b80`), and drives the Hor+ scaling below. Menus and FMV stay 640x480. Precedence: the `STRAT_RES` env var overrides this key (`resolution.cpp:31`). | `ran in game` (env form: 800x600, 1024x768, 1920x1080 verified 2026-10-24 per `PROJECT_STATUS.md` "Progress session 2", commit `dad3e8d`; audit F6 confirms "M3 resolution/FOV hooks previously verified in game"). The ini key itself parses into the same `g_resW/g_resH` and shares the whole apply path — `asm-checked`, not separately A/B'd (added in `5d677b0`). |
| `height` | int | 0 | (as above, paired with `width`) | as above | as above |
| `windowed` | bool | 0 | 0/1 | **Parsed but does nothing yet** — the only effect is a log line ("parsed but windowed mode is not implemented yet", `config.cpp:169`). Needs the DirectDraw exclusive-mode replacement work (G3; map in `docs/subsystems/display_map.md`). | `builds` (parsed, no-op by design) |
| `borderless` | bool | 0 | 0/1 | **Parsed but does nothing yet** — log line only (`config.cpp:172`). Same G3 dependency. | `builds` (parsed, no-op by design) |

### `[camera]`

| Key | Type | Default | Allowed values | What it changes | Status |
|---|---|---|---|---|---|
| `fov` | float | 1.0 (strict1998 forces 1.0) | 0.05..∞ (values < 0.05 are replaced by 1.0, `resolution.cpp:175`); 1.0 = stock | Horizontal-FOV multiplier applied to the lens constant `[0x005bde58]` (`D0 = [0x00589a68] * k / fov`, `k = min(1, 510·vpH/(368·vpW))`, `apply_horplus` in `resolution.cpp`); read once at the first projection set-up, applied on every viewport change and projection. Written from `Res_ViewRect` (wrap of `0x0048ca40`) and `Res_Proj` (wrap of `0x004d3ea0`). Active only when a non-stock resolution is forced or fov ≠ 1; at fov = 1 and stock size nothing is written. The 3D cursor picking reads the same constant and stays correct. | `ran in game` for the Hor+ scaling (k=0.749, 3D view 1790x968 at 1920x1080, `dad3e8d`); the non-1.0 multiplier value itself is `asm-checked` (unit-tested as part of the M5/M8 work), not separately A/B'd. |
| `cameradtfix` | string | `snap` (since 2026-11-10; `skip` before; strict1998 forces `off`) | `snap` \| `skip` \| `nudge` \| `off`, any case (unknown values fall back to `snap`, `CamDt_Init` in `clock_fixes.cpp`) | **Review 2.7:** `snap` stores 0.0 into `cam+0x40` on the bug frame so the original takes its own snap path (no division), runs the whole function (wind, particle moves, `0x004721b0`/`0x00472250`), and then writes the counter (`cam+0x40` = old + 1) and the running average (`cam+0x3c` = avg + (0 − avg)/old counter) the interpolation block would have stored; the only difference from stock is that frame's extrapolated point (the target itself instead of INF/NaN), which feeds the wind-grid lookup and particle respawns. On every other frame the original runs untouched. Self-tests `st_clock_fixes.cpp` (both functions, 300 cases each, about a third of them bug frames): bit-identical to the original in everything it stores, and no x87 zero-divide (the original raises it on every bug frame). `skip` does not call the original on the bug frame, which also skips that frame's whole weather update. The weather-particle dt guard (M8/audit F7; the key keeps its legacy "camera" name — the guarded functions are the rain/snow systems, corrected 2026-10-26, commit `3720955`). Wraps the two particle updates: CamChase = snow, `0x004d79b0` (sig `83ec2c53...`) and Cam2 = rain, `0x004d5ba0` (sig `83ec3053...`), both `__thiscall` with 4 stack args, `RET 0x10`. When `dt == [cam+0x38]` on a division frame (`cam+0x40 != 0.0f`): `skip` returns without calling the original (particle holds its position one frame), `nudge` substitutes dt = dt+1e-5, `off` = stock (the FDIV `ST0,ST3` at `0x004d7a3a`/`0x004d5c2a` produces INF). | `snap`: `builds` + `self-tested` (review 2.7, 2026-11-10; not run in game). Older modes: `builds` + `asm-checked` (M8, commit `1cd2f3d`; build 119/119 hooks, unit tests pass). Not run in game: the Greyvale coverage run never fired these hooks (F6, both 0 hits — no weather there); A/B is request R2 in `docs/handoff/maya_to_runtime.md`, result pending. |

### `[fps]`

| Key | Type | Default | Allowed values | What it changes | Status |
|---|---|---|---|---|---|
| `maxfps` | int | 0 (= uncapped; strict1998 forces 0) | 0..1000 (clamped, `FrameLimit_Init` in `clock_fixes.cpp`; 0 or a value that makes the QPC interval 0 = uncapped) | Frame limiter on the two per-frame clock ticks. Since review 2.8 (2026-11-10) the pacing is `FramePacer` (`src/core/frame_pacer.h`): a grid of deadlines one interval apart (a late frame does not shift the later ones; one interval or more behind resets the grid, no catch-up burst), waited for with a high-resolution waitable timer; before, a `Sleep` loop let every frame go up to 2 ms early (63.9 fps at 60, 175 at 144, measured). Logs `fps: MaxFPS=... wait=...` once. Hooks: `Hook_Clock_MissionTick` (wrap of `0x004a3d40`, sig `83ec0853...`) and `Hook_Clock_MenuTick` (wrap of `0x00450570`, sig `8b0d2cd9...`). Paces only paths that tick a Clock (mission frames and the `DAT_0058a0d4` menu branch); NOT the front-end handler 0x0050a170, the in-mission dialog path via `FUN_0050af80`, non-tick `MainLoop_Frame` branches, or FMV (see R7/framepacing_map). The game's dt only advances in 30 ms steps, so values above ~33 change pacing/CPU, not the dt the engine sees. | `ran in game` (hook active through the whole F6 coverage session, 7237 MissionTick hits, no crash — with the default 0). A non-zero cap is `asm-checked` (`5d677b0`, M18 placement audit `9b3b917`); A/B pending as R7. The new pacer: unit-tested and measured outside the game (review 11.13), not run in game. |
| `spinus` | int | 0 | 0..2000 (clamped) | Microseconds before each deadline that are polled (`YieldProcessor`) instead of waited for with the timer. 0 = no polling. Measured on the dev PC: 0 gives 0.16/0.18 ms rms frame error at 60/144 fps for 0.1-0.2% of the wait time on CPU; 500 gives 0.007/0.014 ms for 2.2/5.3%. Read together with `maxfps`. | `builds`, measured outside the game (review 11.13). |
| `hirestimer` | bool | 1 | 0/1 | 1 = high-resolution waitable timer (`CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`, Windows 10 1803+); when Windows refuses the flag the limiter falls back by itself and logs `wait=Sleep (high-res timer not available)`. 0 = always the fallback: `Sleep(1)` while more than one system timer period + 1 ms is left, then `SwitchToThread` polling for the rest, so up to one timer period (15.6 ms at the default resolution) of every frame is polled. The process timer resolution is never changed (the game pins it with `timeBeginPeriod(30)`). | `builds`, unit-tested and measured outside the game (review 11.13). |

### `[misc]`

| Key | Type | Default | Allowed values | What it changes | Status |
|---|---|---|---|---|---|
| `nocd` | bool | 0 (strict1998 forces 0 even when set) | 0/1 (re-read on every CD scan) | `Hook_NoCD_VerifyContents` (wrap of `VerifyCDROMContents` `0x00522bd0`, sig `81ec1404...`): with 1, skips the CD scan entirely, sets the local-asset fallback flag `DAT_005f00bc = 1` and leaves the CD-drive global `DAT_005f00c0` at 0 (the game's own no-disc value). 0 = stock scan. | `ran in game` (hook installed and stable through the F6 session, 1 hit — with default 0, i.e. the stock scan path). The =1 skip path is `builds` + `asm-checked` (`5d677b0`, M2 fallback map); not A/B'd in game with =1. Audit item 6.3: consumers of `0x005f00c0` not yet enumerated. |
| `registryredirect` | bool or name | **1** (since M140-ini; `0` or strict1998 = HKLM) | 0/1, or a name (letters, digits, `_`, `-`, `.`, at most 32; other characters become `_`) = own key `HKCU\<path>\<name>` for a test copy, seeded once from the existing values (review 9.2); read once at first create | `Hook_RegCreateKey` (RE_REPLACE_SIG of the create wrapper `0x0041ab20`, sig `568bf18b4c`; `__attribute__((thiscall))`, ECX = PHKEY out-holder, stack args subKey+root, `RET 0x8`): with 1, requests with root HKLM `0x80000002` (all 11 call sites) open `HKCU` instead, same subkey `Software\Kodiak Interactive\Stratosphere\1.00.000`. Fixes the Win11 non-admin failure (`ERROR_ACCESS_DENIED` → player name and tutorial flag never persist). The close/set/query helpers need no hooking (they take the caller's handle). | `builds` + `asm-checked` (M10, commit `6a24715`; `RegFix_Root` unit-tested; objdump-checked callee-pop 8). Not run in game; A/B is request R3 (backup/restore protocol), result pending. |
| `soundinitfix` | bool | **1** (since M140-ini; `0` or strict1998 = stock spin) | 0/1 (read once at first stop) | `Hook_SoundReinit` (wrap of `0x0051ef20`, sig at `sound_fixes.cpp:94`) and `Hook_SoundShutdown` (wrap of `0x0051ed50`), both `__thiscall`: with 1 the stop of the msound streaming thread pre-stops properly before the original block — `InterlockedExchange` stop store (`obj+0x880`), `SetEvent`, then full-barrier ack reads (`obj+0x884`) for up to 10 s with `Sleep(1)` per round, instead of the stock 1500 ms bare spin. Diagnostic log lines: `sound: stop wait passed the stock 1500 ms budget...` (the race firing) and `sound: stop wait gave up after 10000 ms` (worst case). | `builds` + `asm-checked` (M11, commit `ff0e164`; build 122/122 hooks, unit tests 46/46 per R4 handoff). Not run in game; A/B is request R4 (100-boot loop), result pending. |
| `inputthreadfix` | bool | **1** (since M140-ini; `0` or strict1998 = stock spin) | 0/1 (read once at first stop) | `Hook_InputDestroy` (wrap of `CSoftwareCursorManager::Shutdown` `0x004e1f00`) and `Hook_InputCreate` (wrap of `InitializeDirectInputAndThread` `0x004e1c20`), both `__attribute__((thiscall))` (prologue lengths 9 and 10 bytes for the two RE_WRAP_SIG registrations): with 1 the stop of the DirectInput worker thread (`0x004e3300`) pre-stops properly (same interlocked pattern as `soundinitfix`) before the original block, fixing the same 1500 ms bare-spin race — at shutdown and on re-acquire (the re-acquire path clobbers the new thread's handle slot in stock). Diagnostic log lines mirror the sound ones (`input: ...`). | `builds` + `asm-checked` (M16, commit `38a6a7e`; build 124/124 hooks, unit tests 45/45 per R5 handoff). Not run in game; A/B is request R5 (quit + re-acquire crash watch), result pending. |
| `musicstreamfix` | bool | **1** (since M140-ini; the M143-C2 2026-11-27 default 0 is reversed by the 140-ini directive - owner may set `0`, see FABLE_QUEUE Q139; strict1998 = original) | 0/1 (read once, at the first stream refill) | Inside the rebuilt `SoundStreamRefill` (`0x0051f6f0`, `msound.cpp`; it was an always-on `RE_WRAP` in `music.cpp` before the msound rebuild): a stream write position at or past the buffer size is folded to 0 before and after the refill (mirroring the original's own reset block; arms the stop cursor when one is set), and a `-1` return caused by a lost DirectSound buffer becomes `Restore()` + `Play()` and returns 0, so the streaming thread does not destroy the music stream. Log lines `Sound_FillStream: pre-call/post-call write_offset wrapped` mark the wrap case. 0 = the original refill logic. `sound: MusicStreamFix=%d Sound3dPanFix=%d` is logged at the first refill. | Lost-buffer branch: `PROJECT_STATUS.md` (2026-10-24) reports the old wrap handling lost buffers after mode changes in game and a 10-minute mission without the stream being destroyed; the wrap branch never fired in game (no retail track ends on a buffer boundary). The merged form in `msound.cpp`: from reading the code. |
| `sound3dpanfix` | bool | 0 | 0/1 (read once, together with `musicstreamfix`) | `SoundSetChannelPos` (`0x005223c0`, `msound.cpp`): the original projects the listener-to-sound delta onto the camera's right/forward basis by multiplying **both** dot products by the same delta component (`FMUL [ESP+0x1c]` at `0x00522600` and `0x0052260a`, likewise `+0x20`/`+0x24`), which is only right along the camera x axis, so 3D sound pan is wrong off that axis. 1 = each dot product times its own basis vector. 0 = original. | `builds`; from reading the code, not run in game. |
| `menufirstclick` | bool | **1** (strict1998 forces 0) | 0/1 (read once, at the first main-menu frame); env `STRAT_RE_MENU_FIRST_CLICK` wins | `Menu_UpdateButtons` (`0x00509f10`, `menu.cpp`): with 1 the main-menu buttons are hit-tested while the tutorial tour narrates (`[0x005efd7c]` != 0), so the first click ends the tour AND presses the button. 0 = the 1998 gate at `0x509f29`/`0x509f2f` (`CMP byte [0x005efd7c],BL` / `JNZ`): the first click only ends the tour. | The change: reproduced in game 2026-10-23 (`docs/deviations.md`). The switch: headless menu runs `same` with 0 (139-fix-1, 2026-11-20). |

| `cursoralttabfix` | bool | **1** | 0/1; env `STRAT_RE_CURSOR_ALTTAB_FIX` beats strict1998 | `cursor.cpp` (`CursorAltTabFix`, W11 close-out): 1 = the Alt-Tab/minimise guard of the cursor worker - non-blocking `TryEnterCriticalSection`, deferred `rcScaledBounds` recalc, `WM_ACTIVATE` honouring the minimised state, `RetryBltSurface` exiting on `DDERR_SURFACELOST` - which breaks the AB-BA inversion with DirectDraw's internal lock that hangs exclusive-mode play on Windows 11. `0` or strict1998 = the stock locking. | `builds` + self-tested `4e1ff0,4e2c10` (W11 close-out); Phase 4 real-PC Alt-Tab run pending. |
| `strict1998` | bool | 0 | 0/1 | M140-ini master revert: with 1 (or env `STRAT_RE_STRICT_1998=1`, or `STRAT_RE_SELFTEST` set) EVERY fix switch runs its exact 1998 behaviour, including the default-ON ones; strict1998 beats the switch's ini key, and only the switch's own env override (`STRAT_RE_MENU_FIRST_CLICK`, `STRAT_RE_REGISTRY_REDIRECT`, `STRAT_RE_CURSOR_ALTTAB_FIX`, `STRAT_RES`) beats strict1998. Implemented by `Config_Strict1998()` (`src/core/config.cpp`, cached; every switch site calls it before reading its key). The always-on items of `docs/deviations.md` section 1 have no switch and still need `STRAT_RE_DISABLE`. | `builds` + targeted self-tests `420730,4d5ba0,4d79b0,4e1f00,4e1ff0,4e2c10,51f6f0,521f40,5223c0` all PASS with strict1998 forced by `STRAT_RE_SELFTEST` (M140-ini). |

### `[compat]`

| Key | Type | Default | Allowed values | What it changes | Status |
|---|---|---|---|---|---|
| `displaymodefix` | bool | **1** (strict1998 forces 0) | 0/1 (read once, at the first `DD_FindDisplayMode` call; logged `display: DisplayModeFix=%d`) | `DD_FindDisplayMode` (`0x00420730`, `ddraw_display.cpp`) and its enumeration callback: with 1 each reported mode is stored once, the wanted mode and 640x480 are added when the driver does not report them, and a missing wanted mode falls back to 640x480. 0 = exact 1998: every reported copy stored (up to 16, then the enumeration is cancelled), nothing added, entry 0 (the smallest mode) when the wanted mode is missing; with no 8/16-bit mode reported the game then exits with "SetDisplayMode to 0x0x0 failed". Added in M143-C2 (owner ruling 2026-11-27). | 1: the game starts on the dev PC (the driver reports all 6 modes, so nothing is added). 0: `self-tested` (`st_d3dapp.cpp`, mock EnumDisplayModes); not run in game (runtime check under 143-R1). |

### `[graphics]`

| Key | Type | Default | Allowed values | What it changes | Status |
|---|---|---|---|---|---|
| `fix_smooth_vertex_normals` | bool | 0 | 0/1 (looked up on every call; the table lookup is cheap) | `CTerrainMeshNormalBuilder_ComputeSmoothVertexNormals` (`0x004db1d0`, `scenevis.cpp`). Two 1998 bugs are kept on the default path: (a) the triangle-membership test at `0x004db537` is the residue of `tri.v1 = vIdx \|\| ...` and counts every triangle as a match whenever `vIdx != 0`, including its store to `tri.v1`; (b) the accumulation at `0x004db663` indexes the face normals by the vertex index instead of the triangle index. 1 = the intended test (`v1/v2/v3 == vIdx`) and face normals by triangle index, so smooth normals of the mesh are averaged from the triangles that really share the vertex. | `builds`; from reading the code. Not run in game, effect on the terrain look unknown. |

## Behaviour without an ini key (for completeness)

- **Display-loss restore** (`texture_restore.cpp`, `sprite_restore.cpp`, `hud_redraw.cpp`):
  always on, **no switch**. After a display loss it reloads lost textures, restores the 2D
  sprite/font/cursor surfaces from pixel snapshots and asks the HUD for a full repaint. The
  hooks named in the first version of this file (`0x00425530`, `0x00422750`, `0x004cb9c0`,
  `0x004c9930`) are no longer wraps: those functions are rebuilt (`d3dapp.cpp`,
  `texture_asset.cpp`) and call the restore code. Tracing: `STRAT_RE_TRACE_SURFACE=1`.
- Other always-on changes (menu first click, display-mode fallback, chat keys, cursor,
  mouse coordinates, video init, hang watchdog, ...): `docs/deviations.md`.

## Environment variables (read by the patch, not the ini)

Checked against `src/` on 2026-11-10 (review 8.2): every `getenv` / `GetEnvironmentVariableA`
outside the self-tests. "set" means any value, even `0` or empty: those switches only test
that the variable exists.

| Var | Where read | Effect |
|---|---|---|
| `STRAT_RE_TRACE_MENU` (set) | `trace.cpp` | Trace lines carry `sel ch tour modal eng page` (main-menu state, latched choice, tour flag, modal dialog, menu engine state, open menu.bin page) also in a mission run; menu mode (`STRAT_RE_HEADLESS_MIS=menu`) always has them. |
| `STRAT_RE_TRACE_AV` (set) | `trace.cpp`, `headless_sim.cpp` | Headless null backend hashes draw calls, blits, presented frames and sound calls; trace lines gain `rh rc sh sc` (plan step 4). `headless_sim.ps1 -AV`. |
| `STRAT_RE_TRACE_AV_DETAIL=<first>-<last>` | `headless_sim.cpp` | With `STRAT_RE_TRACE_AV`: every null-backend call of those trace lines with its arguments, caller and running hash to `strat_re_av_detail.txt` (game dir); DrawPrimitive vertices to `strat_re_av_dp_NNN.raw`. |
| `STRAT_RE_TRACE_AV_DUMP=<line>` | `headless_sim.cpp` | With `STRAT_RE_TRACE_AV`: every frame presented during that trace line as `strat_re_av_frame_NN.raw` (16-byte header w,h,pitch,bpp, then pixels). |
| `STRAT_RE_MENU_FIRST_CLICK=0\|1` | `menu.cpp` (`MenuFirstClickFix`) | Overrides `[misc] menufirstclick`. `tools/test/headless_sim.ps1` sets 0 (unless `-KeepDeviations`). |
| `STRAT_RE_REGISTRY_REDIRECT=<value>` | `registry_fixes.cpp` (`RegRedirect_Init`) | Overrides `[misc] registryredirect`, same values. `tools/test/headless_sim.ps1` sets 0 (unless `-KeepDeviations`): its 1998 pass runs with every hook off and reads HKLM, so the rebuilt pass must read the same key (139-fix-1). |
| `STRAT_RE_STRICT_1998=<non-zero>` | `src/core/config.cpp` (`Config_Strict1998`) | M140-ini master revert: every fix switch runs its exact 1998 behaviour, including the default-ON ones; beats the ini keys of those switches, and only a switch's own env override beats it. A value of 0 does NOT cancel an ini `strict1998=1`. |
| `STRAT_RE_CURSOR_ALTTAB_FIX=0|1` | `cursor.cpp` (`CursorAltTabFix`) | Overrides `[misc] cursoralttabfix`; beats strict1998. |
| `STRAT_RES=WxH` | `resolution.cpp` (`Res_ForcedWidth`) | Overrides `[display] width/height` (kept for the widescreen test scripts). Same `res_ok` rules. |
| `STRAT_RE_DISABLE=<hex,...>` | `re.cpp` `re_install_all` | Hook addresses (hex, no `0x`, any separator) left unpatched, so the original function runs (A/B testing). Logged as `disabled <va> <name>`. Any length since review 4.3 (it was cut at 511 characters without a word); a list over 511 characters logs `STRAT_RE_DISABLE: <n> characters read`. |
| `STRAT_RE_DISABLE=all` | `re.cpp` | Installs no rebuilt function at all: the untouched original game (reference screenshots). The crash logger, hang watchdog (when switched on) and screenshot thread still run. |
| `STRAT_RE_DISABLE_FILE=<path>` | `re.cpp` | Same as `STRAT_RE_DISABLE`, for lists longer than the variable holds: hex tokens with any separators, `#` comments to the end of the line, up to 256 KB. Logs `STRAT_RE_DISABLE_FILE <path>: <n> bytes`; a missing file reads as empty. Combines with `STRAT_RE_DISABLE`. |
| `STRAT_RE_DISABLE_SRC=<a,b,...>` | `re.cpp` | Leaves unpatched every hook registered in one of the named rebuilt source files: A/B a whole file at once. A name is the file's base name, whole, with or without `.cpp`, case ignored (`menu.cpp`, `world`; `world` does not match `world_editor.cpp`). `explore*` = every file whose name starts with `explore`. `tag:menu` = every hook whose 1998 tag (third macro argument) is exactly `menu`. The log says how many hooks the list switched off. (Until 2026-11-11 this was a substring search in the tag.) |
| `STRAT_RE_FORCE_ENABLE=<hex,...>`, `=untested` or `=all` | `re.cpp` | Installs hooks on the default-off lists, logged as `force-on`: `src/core/default_disabled.h` (functions with a known failing self-test) and the generated `src/core/default_disabled_untested.h` (group `untested`: no self-test and no coverage hit; empty unless `tools/scripts/gen_default_off.py --write` was run). `untested` may stand in a list with addresses. Without it they are skipped and logged as `default-off <va> <name> (<reason>; ...)`. New in review 2.3 (2026-11-10). |
| `STRAT_RE_WATCHDOG=1` | `re.cpp` (`watchdog_config`) | Starts the hang watchdog. **Off unless set** (since review 2.9, 2026-11-10; it was on for every launch before); `tools/test/run.ps1`, `go_mission.ps1`, `go_career.ps1` and `dbg_run.ps1` set it when it is not set already. A thread pings the game's main window (class `StratWinClass`, owned by the thread that loaded the DLL, i.e. the main thread) every second (`WM_NULL`, 1 s timeout); counted from the first unanswered ping it logs the window thread's registers and stack once after 5 s and once after 10 s (`HANG <n> s: ...`, n = measured seconds), and at the limit it ends the process (`TerminateProcess`, exit code `0xdead`) so the desktop comes back. Logs `watchdog on: ...` when it starts. Only the first character is tested (`1`). |
| `STRAT_RE_WATCHDOG_LIMIT=<s>` | `re.cpp` | Seconds without an answer before the watchdog ends the process; default 20, allowed 5..3600 (anything else is logged and 20 is used). |
| `STRAT_RE_NO_WATCHDOG=1` | `re.cpp` | Keeps the watchdog off even when `STRAT_RE_WATCHDOG=1` is set (e.g. a debugger run started from a test script). Only the first character is tested (`1`). |
| `STRAT_RE_CURSOR_REPAIR=1` | `startup.cpp` | Reloads the user's cursor scheme (`SPI_SETCURSORS`) at every start, as before review 2.10. Without it the reload runs only when `strat_re.running` (next to `strat.exe`, created at start, deleted on a clean exit) shows that the previous run did not exit cleanly; the log says `cursor repair: ...`. |
| `STRAT_RE_COVERAGE=1` | `re.cpp` | Counts hook hits through thunks (`lock inc`, so calls from several threads are all counted, since review 4.3); writes `strat_re_coverage.txt` next to `strat.exe` every 2 s. |
| `STRAT_RE_SHOTS=1` | `src/debug/screenshot.cpp` | Starts a thread that polls `strat_shot_req.txt` in the game folder every 100 ms; its first line is a name, the file is deleted, the primary surface is saved as `strat_shot_<name>.bmp` (24-bit) and the result is logged (`shot <name>: WxH ...` or `no primary surface yet`). Used by `tools/test/go_career.ps1`, `go_mission.ps1`. Only `1` enables it. |
| `STRAT_RE_SELFTEST` (set; `1` or a list of addresses) | `startup.cpp`, `selftest.cpp` | Runs the differential self-test instead of the game; no hook is installed. Since M140-ini this variable also switches on `Config_Strict1998()`: inside the self-test process every fix switch runs its exact-1998 behaviour. `tools/test/selftest.ps1`. The list may be any length (it was cut at 1023 characters before review 4.3); the report `strat_re_selftest.txt` is written next to `strat.exe`. |
| `STRAT_RE_SELFTEST_CW=<hex>` | `selftest.cpp` | With `STRAT_RE_SELFTEST`: every test body (both sides) starts under this x87 control word instead of the process default `027f`; `007f` is 24-bit precision. Low 12 bits only; anything else is logged and ignored. The report names the value in its second line. `tools/test/selftest.ps1 -ControlWord 007f`. Review 5.3. |
| `STRAT_RE_LOG_FPUCW=1` | `src/game/clock_fixes.cpp` (`FpuCwLog_Tick`) | Logs the x87 control word at the top of every clock tick (mission and menu): a line `fpucw: 027f (precision 53-bit, rounding nearest) in mission; 61 ticks, 0 changes since the last line` on the first tick and then once per second. Off unless set; only `1` enables it. To measure which control word the game runs with under Direct3D (review 5.3). |
| `STRAT_RE_TRACE_SURFACE` (set) | `texture_restore.cpp` | Logs lost display surfaces and texture restores. |
| `STRAT_RE_TRACE_INPUT` (set) | `src/debug/input_trace.cpp` | Logs window messages with the game's current mouse/key handlers (`wndproc msg=... mouseHandler=... keyHandler=...`). Since review 2.10 the wrap of the window procedure `0x00425900` is registered only when the variable is set at load time (`RE_WRAP_ENV`); without it the original is not patched. |
| `STRAT_RE_TRACE_VIEW` (set) | `src/debug/view_trace.cpp`, `explore.cpp` | Logs each distinct 3D view rectangle, viewport and lens block (`view: ...`). |
| `STRAT_RE_TRACE_POPUP` (set) | `src/debug/popup_trace.cpp`, `menu.cpp`, `tacmap.cpp` | Logs popup/menu state changes and sub-popup closes (`popup[mengine] ...`, `subpopup close: ...`). The dialog wrap at `0x005059a0` (`popup_trace.cpp`) is registered only when the variable is set (since review 2.10). |
| `STRAT_RE_TRACE_MUSIC` (set) | `msound.cpp` | Traces the music stream (M19; feeds R8). |
| `STRAT_RE_TRACE` (set) | `src/core/trace.cpp`, `clock_fixes.cpp` | Appends one line per COMPLETED mission simulation tick (end of the tick-loop body of `Clock_MissionTick` `0x004a3d40`) to `strat_re_trace.txt` next to `strat.exe`: `tick=<n> seed=<8hex> pfort=<x>,<z>,<y> hash=<8hex>`. `<n>` counts the traced ticks of the run; `seed` is the game CRT `rand` seed (`[ptd+0x14]`, the `rand` row of `docs/crt_calls.md`, `0x005283a0`); `pfort` is the viewed (player) fortress position `0x005bde80`'s controller `targetFortress` floats posX/posZ/posY as IEEE-754 float bits, or `-,-,-` when no fortress is viewed; `hash` is an FNV-1a-style 32-bit mix over every fortress of the list `0x00574c80` with `isActive` (+0x4700) set: its three position float bits and the summed component health (`CFortressComponent.curHealth550` +0x550). Unset: one flag test per tick, nothing opened. M129a; runtime request R44. |
| `STRAT_RE_FORCE_RADAR_GEN` (set) | `vfs.cpp` | Test-only flag that forces the radar-file generator (G1 coverage aid). |

Files the patch writes, all next to `strat.exe` since review 4.3 (2026-11-10; before, in the current directory, which is the same folder for every launch by the test scripts and the game's shortcut): `strat_re.log` (the previous run's log is kept as `strat_re.prev.log`, replacing an older one), `strat_re_coverage.txt` (`STRAT_RE_COVERAGE`), `strat_re_selftest.txt` (`STRAT_RE_SELFTEST`), `strat_re.running` (run marker, see `STRAT_RE_CURSOR_REPAIR`). The crash and hang lines name an address as `dll+<offset>` only inside `dinput.dll`, as `<module>+<offset>` (`strat.exe`, a system DLL) otherwise, or `no module`.

Read by the test scripts only (not by the patch): `STRAT_GAME_DIR` (game folder for
`run.ps1`/`go_mission.ps1`, default the checkout's `game\`) and `STRAT_GAME_RUN_LOCK` (path of
the game run lock, default `<workspace>\GAME_RUN.lock`; `tools/test/game_run.ps1`).

## Defaults at a glance

```ini
[display]
;width=1920
;height=1080
windowed=0          ; parsed, does nothing yet
borderless=0        ; parsed, does nothing yet
[camera]
fov=1.0
cameradtfix=snap
[fps]
maxfps=0
spinus=0            ; frame pacer tuning, only used with maxfps
hirestimer=1
[misc]
nocd=0
strict1998=0        ; 1 = every switch below = exact 1998 (M140-ini master revert); the nocd/fov/width keys above stay opt-in
registryredirect=1  ; on by default since M140-ini (HKCU); 0 or strict1998 = HKLM
soundinitfix=1      ; on by default since M140-ini; 0 or strict1998 = stock spin
inputthreadfix=1    ; on by default since M140-ini; 0 or strict1998 = stock spin
musicstreamfix=1    ; the old always-on music fix; default 0 from M143-C2, back to 1 in M140-ini
sound3dpanfix=0
cursoralttabfix=1   ; on by default (W11 close-out Alt-Tab guard); 0 or strict1998 = stock
menufirstclick=1    ; on by default (the old always-on first-click change); 0 = original
[compat]
displaymodefix=1    ; on by default (display-mode fallback); 0 = original
[graphics]
fix_smooth_vertex_normals=0
```

Stock except the Win11-safe default-ON set `cameradtfix=snap`, `menufirstclick=1`,
`displaymodefix=1`, `cursoralttabfix=1`, `soundinitfix=1`, `inputthreadfix=1`,
`musicstreamfix=1`, `registryredirect=1` (M140-ini), all of which change
behaviour only in the cases they guard (see `docs/deviations.md`). `docs/modern_patch.ini.example`
carries these keys with these defaults (checked key by key against the `Config_*` call sites on
2026-11-10; `[compat] displaymodefix` and the `musicstreamfix` default updated in M143-C2; M140-ini adds `strict1998` and
`cursoralttabfix` and flips four defaults).
