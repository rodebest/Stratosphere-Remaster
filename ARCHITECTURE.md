# Architecture Overview

This document describes the software architecture of the **Stratosphere: Conquest of the Skies (1998)** open-source engine reimplementation (`v1.0.0`) and how its build targets and subsystems fit together.

---

## 1. Repository Layout

```text
Stratosphere-Remaster/
├── src/
│   ├── core/          # Hook engine (re.*), config parser, CRT/SmartHeap compat,
│   │                  # standalone init, zero-asset runtime PE/rsrc loader, selftest harness
│   ├── data/          # globals.h (typed global variable map; zero copyrighted bytes)
│   ├── debug/         # Headless deterministic simulator, AV/input/view/music tracers, screenshots
│   ├── game/          # All 2,497 rebuilt game functions organized by subsystem (60+ modules)
│   ├── loader/        # dinput.dll proxy entry point & DirectInput forwarding
│   ├── selftest/      # 1,928 per-function differential self-tests (proxy build only)
│   └── standalone/    # image_layout.cpp (NOLOAD section reservations + vtable code fixups)
├── tests/             # Standalone unit tests (config parser, frame pacer, timing/thread helpers)
├── tools/
│   ├── build_flags.txt
│   ├── standalone_defs/  # smackw32.def import library definition
│   ├── scripts/       # Hygiene audit, callee generator, verification tools
│   └── test/          # unit_tests.ps1, selftest.ps1, headless_sim.ps1, verify_all.ps1
├── docs/              # Ini reference, deviations, verification report, v2.0 roadmap
├── build.ps1          # Incremental parallel MinGW-w64 i686 build script
└── .github/workflows/ # Automated Windows CI & release packaging
```

---

## 2. Build Modes: Standalone (`strat_re.exe`) vs. Proxy (`dinput.dll`)

Both targets compile from the exact same `src/game/` C++ sources:

| Aspect | Zero-Asset Standalone (`build.ps1 -Standalone`) | Proxy DLL (`build.ps1`) |
|---|---|---|
| **Compiler defines** | `-DSTRAT_STANDALONE -DSTRAT_ZERO_ASSET` | *(none)* |
| **Output** | `build\strat_re.exe` (32-bit fixed-base `0x00400000`) | `build\dinput.dll` + `dinput.dll.debug` |
| **Function dispatch (`RE_FUNC`)** | Direct C++ symbol call via `src/core/rebuilt_callees.h` | Jump/call into original VA patched by `re_install_all()` |
| **CRT & SmartHeap** | Mapped to MinGW/UCRT via `src/core/crt_compat.cpp` | Uses original 1998 CRT/SmartHeap inside `strat.exe` |
| **1998 `.rdata`/`.data`/`.rsrc`** | Loaded at runtime from user's `strat.exe` (SHA-256 verified) by `src/core/runtime_image.cpp`; `.o_resv` (`0x00401000..0x0053afff`) guarded `PAGE_NOACCESS` | Provided directly by host `strat.exe` process |
| **Primary use** | Everyday playing on Windows 10/11; v2.0 modernization base | A/B comparison and per-function differential self-testing |

---

## 3. Startup Sequence (`strat_re.exe`)

1. **`WinMain` (`src/game/d3dapp.cpp`)** invokes **`Strat_StandaloneInit()` (`src/core/standalone_init.cpp`)**:
   - Verifies fixed image base `0x00400000`.
   - Calls **`Strat_LoadRuntimeImage()` (`src/core/runtime_image.cpp`)**: locates the user's `strat.exe`, validates its SHA-256, maps `.rdata` (`0x0053b000`) and `.data` (`0x0053f000`) into the `NOLOAD` reservations, and opens `strat.exe` with `LoadLibraryExA(..., LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)` for Win32 dialogs, bitmaps, icons, and strings.
   - Runs **`Strat_ApplyCodeFixups()`** (`src/standalone/image_layout.cpp`) and **`Strat_ApplyExtraVtableFixups()`** to re-point every vtable and callback slot to our rebuilt C++ functions.
   - Runs **`Strat_InitStaticCtors()`** and **`Strat_InitNetHandlerTable()`** to initialize static float tables, `CDynArray` globals, `CSceneRenderQueue`, `NetOpcodeTable`, and `timeBeginPeriod`.
   - Sets x87 precision to MSVC 6 default (`FLDCW 0x027f`) via `crt_compat_init_fpu()`.
   - Protects `0x00401000..0x0053afff` as `PAGE_NOACCESS` with Vectored Exception Handler (`Strat_Guard1998Range`).
   - Initializes headless simulation hooks if `STRAT_RE_HEADLESS_SIM=1`, runs FastKey/FastMouse ctors, and arms crash/cursor-repair markers.
2. Control continues into normal game startup: window creation, DirectDraw/Direct3D2 initialization, Smacker FMVs, main menu, and mission loop.

---

## 4. Game Subsystem Map (`src/game/`)

| Subsystem | Key Source Files | Responsibility |
|---|---|---|
| **App, Window & Graphics Setup** | `d3dapp.cpp`, `ddraw_display.cpp`, `resolution.cpp`, `texture_restore.cpp`, `sprite_restore.cpp`, `hud_redraw.cpp` | `WinMain`, message pump, DirectDraw/D3D2 device & surface lifecycle, resolution/Hor+ FOV, display-loss recovery |
| **3D Rendering & Scene Graph** | `renderqueue.cpp`, `explore_render.cpp`, `scenevis.cpp`, `camera.cpp`, `sky.cpp`, `modelmgr.cpp`, `texture_asset.cpp`, `wireframe3d.cpp`, `obb.cpp` | D3D2 execute-buffer submission, frustum/sector visibility, fortress 8-ray shadow projection, sky/fog/rain/snow, 3D models & textures |
| **Terrain & World Simulation** | `world.cpp`, `terrain.cpp`, `heightfield.cpp`, `entities.cpp`, `explore.cpp`, `projectile.cpp` | World state, terrain chunks & heightfield queries, static entities/turrets/vents, projectiles, resource chunks, physics |
| **Fortresses & Components** | `fortress.cpp`, `component.cpp`, `fortfile.cpp`, `fortress_ai.cpp` | Hex-grid fortress construction, `.f01` blueprints, 3D rock-mesh/perimeter rebuilds, propulsion/ramming physics, turrets/shields/power grid, AI maneuvers |
| **Scripting & Missions** | `scriptvm.cpp`, `savegame.cpp`, `stats.cpp`, `world_editor.cpp` | `CScriptVM` mission/AI bytecode VM, `.sav` serialization, end-of-mission statistics, built-in `pedit` world/layer editor (`.lyr`) |
| **UI, Menus & 2D Graphics** | `menu.cpp`, `menu_widgets.cpp`, `screens.cpp`, `dialogs.cpp`, `tacmap.cpp`, `sprite.cpp`, `bitmap_font.cpp`, `font.cpp`, `image_*.cpp` | Menu state machine, Fortress Yard & Chronicle screens, tactical map, LBM/PCX/GIF/FLIC decoders, DAVE bitmap fonts |
| **Input & Timing** | `input.cpp`, `fastkey.cpp`, `fastmouse.cpp`, `cursor.cpp`, `clock_fixes.cpp`, `input_fixes.cpp` | DirectInput mouse/joystick, keyboard hook, software cursor worker thread, delta-time & high-res frame pacer |
| **Audio & Video** | `msound.cpp`, `sound_fixes.cpp`, `smack_player.cpp` | DirectSound 3D/streaming audio, WAV playback, Smacker (`.smk`) video playback via `smackw32.dll` |
| **Multiplayer Networking** | `net_transport.cpp`, `net_sync.cpp`, `net_opcodes.cpp`, `net_chat.cpp`, `mpsetup.cpp` | DirectPlay transport & wizard, entity state sync, opcode dispatch, in-game chat, lobby setup |
| **Virtual File System** | `vfs.cpp`, `observer.cpp`, `options.cpp`, `registry_fixes.cpp` | `CFileManager` over `data\dataNNNN.zpr` archives & loose files, HKCU registry redirection, options persistence |

---

## 5. Looking Ahead to v2.0

In **v1.0.0**, `src/game/` preserves the original 1998 struct layouts, fixed global addresses (`src/data/globals.h`), and Direct3D2 pipeline so that 100% behavioral parity can be mathematically verified.

Starting in **v2.0.0** (on `main`), Phase 2.0 progressively decouples these subsystems from fixed 32-bit addresses and DirectX 5/6 APIs — enabling a modern D3D11/Vulkan renderer, real-time 3D shadow maps, texture/UI upscaling, multi-core worker pools, tactical AI, and a layered `mods/` + JSON/Lua map & mission ecosystem. See [docs/ROADMAP_V2.md](docs/ROADMAP_V2.md).
