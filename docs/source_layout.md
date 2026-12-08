# Source Layout (`src/` and 1998 Build Paths)

Inventory of all 216 files in `src/` and the 24 embedded 1998 source paths in `original/strat.exe`.

## 1. Files in `src/`

Hook counts (`RE_REPLACE` column) come from the per-file table at the end of `docs/STATUS.md` (`-` for headers, non-game modules, and `src/game/*.cpp` files with 0 hooks).

| Folder | File | Subsystem | `RE_REPLACE` hooks | Shared headers included |
|---|---|---|---:|---|
| `core` | `config.cpp` | modern_patch.ini configuration parser | - | `config.h`, `re.h` |
| `core` | `config.h` | Configuration struct and ini loader API | - | - |
| `core` | `crt_compat.cpp` | CRT / SmartHeap VA-to-compat table for standalone | - | `crt_compat.h`, `re.h` |
| `core` | `crt_compat.h` | CRT / SmartHeap compatibility declarations | - | - |
| `core` | `default_disabled.h` | Hooks kept off by default at runtime | - | - |
| `core` | `default_disabled_untested.h` | Generated list of untested hooks off by default | - | - |
| `core` | `frame_pacer.h` | Header-only frame rate limiter ([fps] maxfps) | - | - |
| `core` | `re.cpp` | Hook engine, patcher, and runtime dispatch | - | `re.h`, `hook_sigs.inc`, `default_disabled.h`, `default_disabled_untested.h` |
| `core` | `re.h` | Core rebuild macros, types, and hook helpers | - | `crt_compat.h`, `rebuilt_callees.h` |
| `core` | `rebuilt_callees.h` | Generated declarations for rebuilt callee VAs | - | - |
| `core` | `registry_fix.h` | Registry redirection helper (HKLM to local ini/HKCU) | - | - |
| `core` | `selftest.cpp` | Differential self-test runner inside strat.exe | - | `selftest.h`, `block_starts.inc` |
| `core` | `selftest.h` | Differential self-test registration macros | - | `re.h` |
| `core` | `standalone_init.cpp` | Standalone strat_re.exe startup initialization | - | `re.h`, `crt_compat.h` |
| `core` | `startup.cpp` | DLL/standalone entry initialization and hook setup | - | `re.h`, `selftest.h` |
| `core` | `thread_fix.h` | Wrap-safe timeout math for thread-stop waits | - | - |
| `core` | `timing_fix.h` | Pure math helpers for Milestone-5 timing fixes | - | - |
| `core` | `trace.cpp` | Per-simulation-tick trace logger (STRAT_RE_TRACE) | - | `trace.h`, `re.h`, `crt_compat.h`, `../data/globals.h`, `../game/component.h` |
| `core` | `trace.h` | Simulation-tick trace API | - | - |
| `data` | `bss.c` | Generated .bss section image for standalone | - | - |
| `data` | `data.c` | Generated .data section image for standalone | - | - |
| `data` | `globals.h` | Original strat.exe global variables by VA | - | `../core/re.h` |
| `data` | `image.c` | Generated PE image data for standalone | - | `../core/rebuilt_callees.h` |
| `data` | `rdata.c` | Generated .rdata section image for standalone | - | - |
| `debug` | `input_trace.cpp` | Diagnostics for window-proc mouse/activation messages | - | `../game/strat.h`, `../data/globals.h` |
| `debug` | `menu_trace.cpp` | Menu frame diagnostics (gutted/retired) | - | `../game/strat.h` |
| `debug` | `music_trace.cpp` | Diagnostics for music stream stop/EOF issues | - | `../game/strat.h` |
| `debug` | `popup_trace.cpp` | Diagnostics for tutorial popup click-loss | - | - |
| `debug` | `screenshot.cpp` | In-game DirectDraw/GDI screenshot capture | - | `../core/re.h`, `../data/globals.h` |
| `debug` | `view_trace.cpp` | Diagnostics for 3D viewport and projection | - | `../game/strat.h` |
| `game` | `bitmap_font.cpp` | 8-bit paletted bitmap-font text renderer | 6 | `bitmap_font.h`, `../core/re.h`, `../data/globals.h` |
| `game` | `bitmap_font.h` | Bitmap-font renderer structures and API | - | - |
| `game` | `camera.cpp` | 3D camera and viewport transforms | 29 | `../core/re.h`, `../data/globals.h`, `strat.h`, `component.h`, `cursor.h`, `scenevis.h`, `savegame.h`, `sky.h`, `x87.h`, `projectile.h` |
| `game` | `clock_fixes.cpp` | Timing, delta-time, and frame-pacer fixes | 5 | `../core/re.h`, `../core/config.h`, `../core/timing_fix.h`, `../core/frame_pacer.h`, `../core/trace.h`, `../data/globals.h`, `cursor.h`, `explore.h`, `x87.h` |
| `game` | `component.cpp` | Fortress components, target queue, and behaviours | 68 | `../core/re.h`, `../data/globals.h`, `strat.h`, `component.h`, `containers.h`, `mpsetup.h`, `x87.h`, `shared_structs.h` |
| `game` | `component.h` | CFortress, CFortressComponent, CComponentList types | - | `../core/re.h`, `mathtypes.h` |
| `game` | `containers.h` | Shared container templates/structs (list, array) | - | - |
| `game` | `cursor.cpp` | Software mouse cursor hide/restore and rendering | 21 | `strat.h`, `cursor.h`, `../data/globals.h` |
| `game` | `cursor.h` | Software cursor manager structures | - | `strat.h` |
| `game` | `d3dapp.cpp` | D3DApp, WinMain, DirectPlay wizard, registry, .f01 | 210 | `../core/re.h`, `containers.h`, `menu_widgets.h`, `mpsetup.h`, `net_transport.h`, `component.h`, `sky.h`, `strat.h`, `shared_structs.h`, `obb.h`, `vfs.h`, `../data/globals.h`, `cursor.h`, `loading_bar.h` |
| `game` | `ddraw_display.cpp` | DirectDraw display-mode selection | 2 | `../core/re.h`, `../data/globals.h`, `strat.h` |
| `game` | `dialogs.cpp` | Modal UI dialogs over menus and gameplay | 33 | `../data/globals.h`, `strat.h`, `dx_raw.h`, `sprite.h`, `vfs.h`, `cursor.h` |
| `game` | `dx_raw.h` | Raw DirectX / DirectDraw / D3D2 vtable layouts | - | - |
| `game` | `entities.cpp` | World entities and object management | 25 | `../core/re.h`, `../data/globals.h`, `component.h`, `containers.h`, `mpsetup.h`, `x87.h` |
| `game` | `explore.cpp` | Explore-mode simulation, unit data, and controls | 46 | `../core/re.h`, `explore.h`, `cursor.h`, `component.h`, `shared_structs.h`, `projectile.h`, `savegame.h`, `x87.h`, `model_asset.h`, `containers.h` |
| `game` | `explore.h` | Explore-mode structures and declarations | - | - |
| `game` | `explore_render.cpp` | Explore-mode 3D rendering and shadows | 40 | `../core/re.h`, `mathtypes.h`, `../data/globals.h`, `shared_structs.h`, `shadow_renderer.h`, `model_asset.h` |
| `game` | `fastkey.cpp` | Keyboard input polling and key-state helpers | 8 | `strat.h`, `fastmouse.h`, `../data/globals.h` |
| `game` | `fastmouse.cpp` | Fast mouse polling and cursor coordinate helpers | 19 | `strat.h`, `fastmouse.h`, `../data/globals.h` |
| `game` | `fastmouse.h` | Fast mouse / keyboard shared declarations | - | - |
| `game` | `font.cpp` | DAVE archive loader and font/string resources | 38 | `strat.h`, `vfs.h`, `sky.h`, `shared_structs.h` |
| `game` | `fortfile.cpp` | Fortress (.f01) file load, save, and validation | 16 | `../core/re.h`, `../data/globals.h`, `component.h`, `fortfile.h`, `strat.h` |
| `game` | `fortfile.h` | Fortress file format structures and API | - | - |
| `game` | `fortress.cpp` | Fortress construction, physics, footprint, combat | 120 | `../core/re.h`, `../data/globals.h`, `component.h`, `containers.h`, `fortfile.h`, `obb.h`, `projectile.h`, `sky.h`, `wireframe3d.h`, `x87.h`, `model_asset.h` |
| `game` | `fortress_ai.cpp` | Fortress AI targeting and behaviour | 12 | `component.h`, `scriptvm.h`, `projectile.h`, `x87.h`, `../core/re.h`, `../data/globals.h` |
| `game` | `heightfield.cpp` | Terrain heightfield queries and math | 15 | `strat.h`, `heightfield.h` |
| `game` | `heightfield.h` | Heightfield structures and inline helpers | - | `../core/re.h`, `../data/globals.h`, `x87.h`, `mathtypes.h` |
| `game` | `hud_redraw.cpp` | Full HUD repaint request after surface restore | - | `../core/re.h`, `../data/globals.h`, `hud_redraw.h` |
| `game` | `hud_redraw.h` | HUD repaint request API | - | - |
| `game` | `image_dispatch.cpp` | Image format dispatch (LBM/PCX/GIF/FLIC) | 7 | `../core/re.h`, `strat.h`, `image_flic.h` |
| `game` | `image_flic.cpp` | FLIC (.flc/.fli) animation decoder | 3 | `image_flic.h`, `../data/globals.h`, `strat.h` |
| `game` | `image_flic.h` | FLIC decoder structures and API | - | `../core/re.h` |
| `game` | `image_gif.cpp` | GIF image decoder | 9 | `image_gif.h`, `../data/globals.h`, `strat.h` |
| `game` | `image_gif.h` | GIF decoder structures and API | - | `../core/re.h` |
| `game` | `image_lbm.cpp` | ILBM/LBM image loader and saver | 5 | `../core/re.h`, `../data/globals.h`, `strat.h` |
| `game` | `image_pcx.cpp` | PCX image loader | 3 | `../core/re.h`, `../data/globals.h`, `strat.h` |
| `game` | `image_util.cpp` | 2D image surface utilities and blitting | 25 | `../data/globals.h`, `strat.h`, `vfs.h`, `menu_widgets.h`, `sprite.h`, `x87.h` |
| `game` | `input.cpp` | Input subsystem and control bindings | 18 | `strat.h`, `input.h` |
| `game` | `input.h` | Input subsystem structures and declarations | - | `../data/globals.h`, `strat.h`, `cursor.h` |
| `game` | `input_fixes.cpp` | Mouse/cursor-thread stop race fix | - | `../core/re.h`, `../core/config.h`, `../core/thread_fix.h` |
| `game` | `loading_bar.h` | CLoadingProgressBar layout | - | - |
| `game` | `mathtypes.h` | Shared 3D vector, matrix, and math types | - | `../core/re.h`, `../data/globals.h` |
| `game` | `menu.cpp` | Main menus, UI screens, and menu state machine | 89 | `../core/re.h`, `../data/globals.h`, `strat.h`, `sprite.h`, `component.h`, `projectile.h`, `input.h`, `savegame.h`, `cursor.h`, `menu_widgets.h`, `mission_spawn.h` |
| `game` | `menu_widgets.cpp` | Menu widgets, string tables, fort list entries | 50 | `menu_widgets.h`, `strat.h`, `component.h` |
| `game` | `menu_widgets.h` | Menu widget classes and shared UI types | - | `../data/globals.h`, `sprite.h` |
| `game` | `mission_spawn.h` | Fortress spawn parameter block (0x20 bytes) | - | - |
| `game` | `model_asset.h` | Shared 3D model asset types | - | - |
| `game` | `modelmgr.cpp` | 3D model manager (Modelmgr) load/save/cache | 20 | `modelmgr.h`, `../data/globals.h`, `x87.h` |
| `game` | `modelmgr.h` | Model manager structures and API | - | `strat.h`, `vfs.h`, `containers.h`, `shared_structs.h`, `dx_raw.h` |
| `game` | `mpsetup.cpp` | Multiplayer setup screen and lobby fort handling | 38 | `../core/re.h`, `sprite.h`, `strat.h`, `vfs.h`, `containers.h`, `mpsetup.h`, `scriptvm.h`, `../data/globals.h` |
| `game` | `mpsetup.h` | Multiplayer setup structures and declarations | - | `sprite.h` |
| `game` | `msound.cpp` | DirectSound / WAV audio playback and streaming | 36 | `../core/re.h`, `../core/config.h`, `strat.h`, `msound.h`, `x87.h` |
| `game` | `msound.h` | Sound subsystem structures and API | - | `../core/re.h`, `strat.h`, `vfs.h`, `../data/globals.h` |
| `game` | `music.cpp` | Retired music stream fix (intentionally empty) | - | - |
| `game` | `net_chat.cpp` | Multiplayer chat manager and text edit | 25 | `../core/re.h`, `../data/globals.h`, `mpsetup.h` |
| `game` | `net_opcodes.cpp` | Network opcode table, keep-alive, file transfer | 30 | `../core/re.h`, `cursor.h`, `mpsetup.h`, `containers.h`, `strat.h`, `component.h`, `vfs.h`, `../data/globals.h` |
| `game` | `net_sync.cpp` | Network world sync manager and entity proxies | 120 | `../core/re.h`, `x87.h`, `component.h`, `containers.h`, `mpsetup.h`, `shared_structs.h`, `../data/globals.h` |
| `game` | `net_transport.cpp` | DirectPlay transport session core | 100 | `../core/re.h`, `x87.h`, `containers.h`, `mpsetup.h`, `cursor.h`, `../data/globals.h`, `net_transport.h` |
| `game` | `net_transport.h` | DirectPlay transport structures | - | `containers.h`, `mpsetup.h` |
| `game` | `obb.cpp` | Oriented bounding box debug wireframe | 5 | `strat.h`, `obb.h` |
| `game` | `obb.h` | Oriented bounding box structures and API | - | `../core/re.h`, `../data/globals.h`, `x87.h`, `mathtypes.h` |
| `game` | `observer.cpp` | Observer list and iterator helpers | 8 | `strat.h`, `observer.h`, `../data/globals.h` |
| `game` | `observer.h` | CObserverList / CObserverListIterator types | - | `vfs.h` |
| `game` | `options.cpp` | Game configuration and options persistence | 12 | `options.h`, `sky.h` |
| `game` | `options.h` | Options structures and declarations | - | `../core/re.h` |
| `game` | `projectile.cpp` | Projectiles, resource chunks, and visual effects | 62 | `projectile.h`, `world.h`, `strat.h`, `x87.h`, `shared_structs.h`, `../data/globals.h` |
| `game` | `projectile.h` | CProjectileOrEffect structures and API | - | `../core/re.h`, `../data/globals.h`, `component.h` |
| `game` | `registry_fixes.cpp` | Registry access fixes | 1 | `../core/re.h`, `../core/config.h`, `../core/registry_fix.h` |
| `game` | `renderqueue.cpp` | Explore-mode per-frame 3D render queue & unit load | 43 | `../core/re.h`, `../data/globals.h`, `containers.h`, `sky.h`, `hud_redraw.h`, `cursor.h`, `x87.h`, `model_asset.h`, `shadow_renderer.h`, `mathtypes.h` |
| `game` | `resolution.cpp` | Opt-in fixed resolution / widescreen support | 1 | `../core/re.h`, `../core/config.h`, `../data/globals.h` |
| `game` | `savegame.cpp` | Savegame serialization, validation, and chunks | 43 | `../core/re.h`, `strat.h`, `projectile.h`, `savegame.h`, `scriptvm.h` |
| `game` | `savegame.h` | Savegame structures and API | - | `containers.h` |
| `game` | `scenevis.cpp` | Scene visibility manager and static-prop cells | 30 | `strat.h`, `scenevis.h`, `component.h`, `../core/config.h`, `../data/globals.h`, `x87.h` |
| `game` | `scenevis.h` | Scene visibility structures | - | `../core/re.h`, `mathtypes.h`, `containers.h`, `shared_structs.h`, `dx_raw.h` |
| `game` | `screens.cpp` | Chronicle / Fortress Yard screens | 44 | `strat.h`, `sprite.h`, `dx_raw.h`, `../data/globals.h` |
| `game` | `scriptvm.cpp` | Mission and AI script VM (CScriptVM) | 37 | `scriptvm.h`, `../core/re.h`, `../data/globals.h`, `strat.h`, `savegame.h`, `projectile.h`, `x87.h`, `mission_spawn.h` |
| `game` | `scriptvm.h` | Script VM structures and register accessors | - | `../core/re.h`, `component.h` |
| `game` | `shadow_renderer.h` | Fortress shadow renderer shared type | - | - |
| `game` | `shared_structs.h` | Shared cross-module game structs | - | - |
| `game` | `sky.cpp` | Sky palette, fog, rain, and snow rendering | 32 | `sky.h`, `strat.h`, `x87.h` |
| `game` | `sky.h` | Sky and weather structures | - | `../core/re.h`, `../data/globals.h`, `scenevis.h`, `shared_structs.h` |
| `game` | `smack_player.cpp` | Smacker full-motion-video player | 18 | `strat.h`, `../core/config.h`, `../data/globals.h` |
| `game` | `sound_fixes.cpp` | Sound-init race fix ([misc] soundinitfix) | - | `../core/re.h`, `../core/config.h`, `../core/thread_fix.h` |
| `game` | `sprite.cpp` | 2D sprite surfaces, animations, fog-of-war | 25 | `sprite.h`, `strat.h`, `shared_structs.h` |
| `game` | `sprite.h` | 2D sprite and surface shared types | - | `../core/re.h`, `../data/globals.h` |
| `game` | `sprite_restore.cpp` | 2D sprite/font surface restore after display loss | - | `strat.h` |
| `game` | `stats.cpp` | Game stats screen and lobby saved-state | 50 | `../core/re.h`, `sprite.h`, `loading_bar.h`, `strat.h`, `vfs.h`, `mpsetup.h`, `menu_widgets.h`, `cursor.h`, `../data/globals.h` |
| `game` | `strat.h` | Shared game globals and original callee decls | - | `../core/re.h`, `options.h` |
| `game` | `tacmap.cpp` | Tactical map and main-menu sub-menu popup | 35 | `../core/re.h`, `tacmap.h`, `dx_raw.h`, `cursor.h`, `strat.h`, `x87.h`, `menu_widgets.h`, `../data/globals.h` |
| `game` | `tacmap.h` | Tactical map and popup layouts | - | `sprite.h` |
| `game` | `terrain.cpp` | Terrain tilemap, chunks, and rendering | 56 | `world.h`, `sky.h`, `../core/re.h`, `x87.h`, `scenevis.h`, `../data/globals.h`, `containers.h`, `heightfield.h`, `mathtypes.h` |
| `game` | `texture_asset.cpp` | Texture/material asset lists and vram upgrade | 10 | `texture_asset.h`, `../data/globals.h`, `strat.h` |
| `game` | `texture_asset.h` | Texture asset structures and declarations | - | - |
| `game` | `texture_restore.cpp` | Texture restore after display loss | - | `strat.h`, `texture_asset.h`, `../data/globals.h` |
| `game` | `unit_texture.cpp` | Embedded-texture stream helpers for .unt files | 3 | `unit_texture.h`, `../data/globals.h`, `strat.h` |
| `game` | `unit_texture.h` | Unit texture stream helper declarations | - | - |
| `game` | `unit_texture2.cpp` | .unt material chunk and embedded texture loaders | 2 | `unit_texture2.h`, `unit_texture.h`, `../data/globals.h`, `dx_raw.h`, `strat.h`, `x87.h` |
| `game` | `unit_texture2.h` | Unit texture2 structures and declarations | - | - |
| `game` | `unit_texture3.cpp` | External 8-bit texture asset loader | 1 | `unit_texture3.h`, `x87.h`, `../data/globals.h`, `shared_structs.h`, `strat.h` |
| `game` | `unit_texture3.h` | Unit texture3 declarations | - | - |
| `game` | `vfs.cpp` | Virtual filesystem and archive file I/O | 40 | `../core/re.h`, `strat.h`, `../data/globals.h`, `vfs.h`, `observer.h` |
| `game` | `vfs.h` | VFS file and archive structures | - | `../core/re.h`, `../data/globals.h` |
| `game` | `wireframe3d.cpp` | 3D world-space wireframe line queue | 5 | `wireframe3d.h`, `../core/re.h`, `../data/globals.h` |
| `game` | `wireframe3d.h` | Wireframe3D queue types | - | `../core/re.h`, `../data/globals.h` |
| `game` | `world.cpp` | World simulation, collision, radar, sector maps | 315 | `world.h`, `../core/re.h`, `../data/globals.h`, `shared_structs.h`, `mathtypes.h`, `obb.h`, `component.h`, `savegame.h`, `bitmap_font.h`, `x87.h`, `heightfield.h`, `vfs.h`, `scenevis.h`, `sky.h`, `model_asset.h`, `containers.h` |
| `game` | `world.h` | World simulation shared types | - | `../core/re.h`, `component.h`, `obb.h`, `../data/globals.h` |
| `game` | `world_editor.cpp` | World/scenario editor (pedit) layer commands | 55 | `world_editor.h`, `../core/re.h`, `strat.h`, `vfs.h`, `../data/globals.h` |
| `game` | `world_editor.h` | World editor types and declarations | - | `../core/re.h`, `world.h`, `../data/globals.h` |
| `game` | `x87.h` | x87 FPU helpers for bit-faithful MSVC float math | - | - |
| `loader` | `dinput_proxy.cpp` | dinput.dll proxy loader for strat.exe | - | `../core/re.h` |
| `res/bitmap` | `ARROW.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `ARROWREDNOT.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `ATTACKFORT.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `ATTACKGROUND.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `CANCEL.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `CLOSEDGAME.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `CLOSEDGAMEMASK.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `FINGER.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `LOADINGBACKGROUND0.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `NEWGAME.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `NEWGAMEMASK.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `NOATTACKFORT.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `NOATTACKGROUND.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `OPENGAME.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `OPENGAMEMASK.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `PLAYER.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `PLAYERMASK.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `REDNOT.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `SHELLCURSOR.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `WAIT.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `WIZARD1.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `WIZARD2.bmp` | Win32 bitmap resource | - | - |
| `res/bitmap` | `WIZARD3.bmp` | Win32 bitmap resource | - | - |
| `res/cursor` | `BLANK.cur` | Win32 cursor resource | - | - |
| `res/icon` | `group_102.ico` | Win32 icon resource | - | - |
| `res` | `strat.rc` | Win32 resource script (icons, bitmaps, cursors) | - | - |
| `selftest` | `st_bitmap_font.cpp` | Differential self-tests for `bitmap_font` | - | `../core/selftest.h`, `../game/bitmap_font.h`, `../data/globals.h` |
| `selftest` | `st_camera.cpp` | Differential self-tests for `camera` | - | `../core/selftest.h`, `../game/component.h`, `../data/globals.h` |
| `selftest` | `st_clock_fixes.cpp` | Differential self-tests for `clock_fixes` | - | `../core/selftest.h`, `../core/timing_fix.h`, `../data/globals.h` |
| `selftest` | `st_component.cpp` | Differential self-tests for `component` | - | `../core/selftest.h`, `../game/component.h`, `../game/shared_structs.h`, `../data/globals.h` |
| `selftest` | `st_cursor.cpp` | Differential self-tests for `cursor` | - | `../core/selftest.h` |
| `selftest` | `st_d3dapp.cpp` | Differential self-tests for `d3dapp` | - | `../core/selftest.h`, `../game/containers.h`, `../game/component.h`, `../game/shared_structs.h`, `../data/globals.h`, `../game/mpsetup.h`, `../game/vfs.h`, `../game/fortfile.h` |
| `selftest` | `st_dialogs.cpp` | Differential self-tests for `dialogs` | - | `../core/selftest.h` |
| `selftest` | `st_entities.cpp` | Differential self-tests for `entities` | - | `../core/selftest.h`, `../data/globals.h` |
| `selftest` | `st_explore.cpp` | Differential self-tests for `explore` | - | `../core/selftest.h`, `../game/component.h`, `../data/globals.h`, `../game/containers.h`, `../game/mathtypes.h` |
| `selftest` | `st_explore_render.cpp` | Differential self-tests for `explore_render` | - | `../core/selftest.h`, `../data/globals.h` |
| `selftest` | `st_fastkey.cpp` | Differential self-tests for `fastkey` | - | `../core/selftest.h`, `../data/globals.h` |
| `selftest` | `st_fastmath.cpp` | Differential self-tests for `fastmath` | - | `../core/selftest.h` |
| `selftest` | `st_fastmouse.cpp` | Differential self-tests for `fastmouse` | - | `../core/selftest.h`, `../game/fastmouse.h`, `../data/globals.h` |
| `selftest` | `st_font.cpp` | Differential self-tests for `font` | - | `../core/selftest.h`, `../game/vfs.h`, `../data/globals.h` |
| `selftest` | `st_fortress.cpp` | Differential self-tests for `fortress` | - | `../core/selftest.h`, `../game/component.h`, `../game/shared_structs.h`, `../game/containers.h`, `../game/projectile.h`, `../game/world_editor.h`, `../data/globals.h` |
| `selftest` | `st_fortress_ai.cpp` | Differential self-tests for `fortress_ai` | - | `../core/selftest.h`, `../game/component.h` |
| `selftest` | `st_heightfield.cpp` | Differential self-tests for `heightfield` | - | `../core/selftest.h`, `../game/heightfield.h`, `../data/globals.h` |
| `selftest` | `st_hexdamage.cpp` | Differential self-tests for `hexdamage` | - | `../core/selftest.h`, `../game/component.h`, `../game/world.h` |
| `selftest` | `st_image_dispatch.cpp` | Differential self-tests for `image_dispatch` | - | `../core/selftest.h` |
| `selftest` | `st_image_util.cpp` | Differential self-tests for `image_util` | - | `../core/selftest.h`, `../game/sprite.h`, `../game/vfs.h` |
| `selftest` | `st_input.cpp` | Differential self-tests for `input` | - | `../core/selftest.h`, `../game/input.h` |
| `selftest` | `st_menu.cpp` | Differential self-tests for `menu` | - | `../core/selftest.h`, `../data/globals.h` |
| `selftest` | `st_menu_widgets.cpp` | Differential self-tests for `menu_widgets` | - | `../core/selftest.h` |
| `selftest` | `st_modelmgr.cpp` | Differential self-tests for `modelmgr` | - | `../core/selftest.h` |
| `selftest` | `st_mpsetup.cpp` | Differential self-tests for `mpsetup` | - | `../core/selftest.h`, `../game/mpsetup.h`, `../game/fastmouse.h`, `../data/globals.h` |
| `selftest` | `st_msound.cpp` | Differential self-tests for `msound` | - | `../core/selftest.h` |
| `selftest` | `st_net_chat.cpp` | Differential self-tests for `net_chat` | - | `../core/selftest.h`, `../game/mpsetup.h`, `../data/globals.h` |
| `selftest` | `st_net_opcodes.cpp` | Differential self-tests for `net_opcodes` | - | `../core/selftest.h`, `../game/mpsetup.h`, `../game/containers.h`, `../data/globals.h` |
| `selftest` | `st_net_sync.cpp` | Differential self-tests for `net_sync` | - | `../core/selftest.h`, `../game/mpsetup.h`, `../game/containers.h`, `../game/shared_structs.h`, `../data/globals.h` |
| `selftest` | `st_net_transport.cpp` | Differential self-tests for `net_transport` | - | `../core/selftest.h`, `../data/globals.h`, `../game/net_transport.h` |
| `selftest` | `st_obb.cpp` | Differential self-tests for `obb` | - | `../core/selftest.h`, `../game/obb.h` |
| `selftest` | `st_options.cpp` | Differential self-tests for `options` | - | `../core/selftest.h`, `../game/options.h` |
| `selftest` | `st_projectile.cpp` | Differential self-tests for `projectile` | - | `../core/selftest.h`, `../game/projectile.h`, `../game/shared_structs.h`, `../data/globals.h` |
| `selftest` | `st_renderqueue.cpp` | Differential self-tests for `renderqueue` | - | `../core/selftest.h`, `../data/globals.h` |
| `selftest` | `st_resolution.cpp` | Differential self-tests for `resolution` | - | `../core/selftest.h` |
| `selftest` | `st_savegame.cpp` | Differential self-tests for `savegame` | - | `../core/selftest.h`, `../data/globals.h` |
| `selftest` | `st_scenevis.cpp` | Differential self-tests for `scenevis` | - | `../core/selftest.h` |
| `selftest` | `st_screens.cpp` | Differential self-tests for `screens` | - | `../core/selftest.h`, `../data/globals.h` |
| `selftest` | `st_scriptvm.cpp` | Differential self-tests for `scriptvm` | - | `../core/selftest.h`, `../game/scriptvm.h`, `../data/globals.h` |
| `selftest` | `st_sky.cpp` | Differential self-tests for `sky` | - | `../core/selftest.h`, `../game/sky.h` |
| `selftest` | `st_smack_player.cpp` | Differential self-tests for `smack_player` | - | `../core/selftest.h`, `../game/strat.h`, `../data/globals.h` |
| `selftest` | `st_sprite.cpp` | Differential self-tests for `sprite` | - | `../core/selftest.h` |
| `selftest` | `st_stats.cpp` | Differential self-tests for `stats` | - | `../core/selftest.h`, `../game/mpsetup.h`, `../game/sprite.h`, `../game/strat.h`, `../data/globals.h` |
| `selftest` | `st_tacmap.cpp` | Differential self-tests for `tacmap` | - | `../core/selftest.h` |
| `selftest` | `st_terrain.cpp` | Differential self-tests for `terrain` | - | `../core/selftest.h`, `../game/world.h`, `../game/sky.h`, `../game/scenevis.h`, `../game/mathtypes.h`, `../game/containers.h`, `../data/globals.h` |
| `selftest` | `st_texture_asset.cpp` | Differential self-tests for `texture_asset` | - | `../core/selftest.h` |
| `selftest` | `st_vfs.cpp` | Differential self-tests for `vfs` | - | `../core/selftest.h`, `../game/vfs.h`, `../data/globals.h` |
| `selftest` | `st_wireframe3d.cpp` | Differential self-tests for `wireframe3d` | - | `../core/selftest.h`, `../game/wireframe3d.h`, `../data/globals.h` |
| `selftest` | `st_world.cpp` | Differential self-tests for `world` | - | `../core/selftest.h`, `../game/component.h`, `../game/world.h`, `../game/mathtypes.h`, `../game/scenevis.h`, `../game/heightfield.h`, `../data/globals.h`, `../game/containers.h` |
| `selftest` | `st_world_editor.cpp` | Differential self-tests for `world_editor` | - | `../core/selftest.h`, `../game/world_editor.h`, `../data/globals.h` |

## 2. Embedded 1998 Source Paths in `original/strat.exe`

Extracted by `scratch/find_1998_paths.py` searching `original/strat.exe` for `C:\strat\strat\` (case-insensitive). Each string VA in `.rdata` is cross-referenced against `.text` immediate operands and mapped to the enclosing `RE_REPLACE*` function VA(s) in `src/game/`.

| 1998 Source Path | File Offset | String VA | Referencing Function VA(s) | Refs | `src/` File(s) |
|---|---|---|---:|---:|---|
| `C:\strat\strat\network\n_file.cpp` | `0x1400a8` | `0x005414a8` | `0x00409820`..`0x00409ed0` | 2 | `src/game/net_opcodes.cpp` |
| `C:\strat\strat\asource\fortfile.cpp` | `0x144edc` | `0x005462dc` | `0x0042a520`..`0x0042a7c0` | 3 | `src/game/fortfile.cpp` |
| `C:\strat\strat\asource\Fprint.cpp` | `0x145300` | `0x00546700` | `0x0043cff0` | 1 | `src/game/fortress.cpp` |
| `C:\strat\strat\asource\pedit.cpp` | `0x1491ac` | `0x0054a5ac` | `0x00458c70`..`0x0045a090` | 4 | `src/game/world_editor.cpp`, `src/game/world.cpp` |
| `C:\strat\strat\jsource\Tilemap.cpp` | `0x149398` | `0x0054a798` | `0x00460cd0`..`0x00461030` | 2 | `src/game/terrain.cpp` |
| `C:\strat\strat\rsource\Radar.cpp` | `0x15739c` | `0x0055879c` | `0x0048b350` | 1 | `src/game/world.cpp` |
| `C:\strat\strat\jsource\Collide.cpp` | `0x15790c` | `0x00558d0c` | `0x0049f1b0`..`0x0049f4b0` | 2 | `src/game/world.cpp` |
| `C:\strat\strat\jsource\sectmap.hpp` | `0x157978` | `0x00558d78` | `0x004a1170`..`0x004a2fd0` | 3 | `src/game/world.cpp` |
| `C:\strat\strat\asource\explore.cpp` | `0x157bbc` | `0x00558fbc` | `0x004a7040` | 1 | `src/game/explore.cpp` |
| `C:\strat\strat\asource\mission.cpp` | `0x164f64` | `0x00566364` | `0x004ba480`..`0x004ba830` | 2 | `src/game/scriptvm.cpp` |
| `C:\strat\strat\asource\savegame.cpp` | `0x165254` | `0x00566654` | `0x004be140`..`0x004c6cf0` | 5 | `src/game/savegame.cpp` |
| `C:\strat\strat\esource\Loadunit.cpp` | `0x16558c` | `0x0056698c` | `0x004cc540` | 1 | `src/game/renderqueue.cpp` |
| `C:\strat\strat\jsource\Modelmgr.cpp` | `0x16565c` | `0x00566a5c` | `0x004ce8c0`..`0x004cf750` | 7 | `src/game/modelmgr.cpp` |
| `C:\strat\strat\Esource\sky.cpp` | `0x1666e0` | `0x00567ae0` | `0x004d68f0` | 1 | `src/game/sky.cpp` |
| `C:\strat\strat\rsource\Mengine.cpp` | `0x16b43c` | `0x0056c83c` | `0x004ef250`..`0x004f2de0` | 4 | `src/game/menu_widgets.cpp`, `src/game/menu.cpp` |
| `C:\strat\strat\esource\options.cpp` | `0x16b620` | `0x0056ca20` | `0x004f4740`..`0x004f4d60` | 4 | `src/game/options.cpp` |
| `C:\strat\strat\rsource\Career.cpp` | `0x16c12c` | `0x0056d52c` | `0x004fbdc0` | 1 | `src/game/screens.cpp` |
| `C:\strat\strat\rsource\dave.cpp` | `0x16ce50` | `0x0056e250` | `0x004fd830`..`0x004fdb30` | 2 | `src/game/font.cpp` |
| `C:\strat\strat\rsource\MultPlay.cpp` | `0x16db3c` | `0x0056ef3c` | `0x00516500`..`0x00516790` | 2 | `src/game/mpsetup.cpp` |
| `C:\strat\strat\rsource\msound.cpp` | `0x16dd4c` | `0x0056f14c` | `0x0051eac0`..`0x00521810` | 6 | `src/game/msound.cpp` |
| `C:\strat\strat\image\Lbm.cpp` | `0x1724c4` | `0x005738c4` | `0x00538340`..`0x00538930` | 2 | `src/game/image_lbm.cpp` |
| `C:\strat\strat\image\pcx.cpp` | `0x17253c` | `0x0057393c` | `0x00539350` | 1 | `src/game/image_pcx.cpp` |
| `C:\strat\strat\image\Gif.cpp` | `0x1726e0` | `0x00573ae0` | `0x00539a10` | 1 | `src/game/image_gif.cpp` |
| `C:\strat\strat\image\Flic.cpp` | `0x172700` | `0x00573b00` | `0x0053a400` | 1 | `src/game/image_flic.cpp` |
