# Stratosphere: Conquest of the Skies — Version 2.0 Modern Remaster Roadmap

> **Two-track commitment:**
> - **v1.0 (`v1.0.0` tag / `v1.0-parity` branch)** remains permanently frozen as the verified **100% exact-parity preservation release** (`V1–V9 GREEN`).
> - **v2.0 (`main` branch)** evolves the rebuilt C++ engine into a **modern native remaster** — eliminating 1998 driver/DirectDraw dependencies, adding crisp upscaling, real-time 3D shadows, multi-core CPU support, smarter tactical AI, easy map/mission/mod creation, and modern multiplayer — while still loading original game assets cleanly from the user's own copy of *Stratosphere*.

---

## High-Level Architecture Progression

```mermaid
flowchart TD
    V1["v1.0.0 Frozen Parity Baseline<br/>32-bit fixed base 0x400000, DirectDraw/D3D2,<br/>single-threaded, DirectPlay, 8-ray blob shadow"]
    P20["Phase 2.0 — Modernization Foundation<br/>Strip RE_REPLACE/fixed VAs, split mega-files,<br/>CMake + x64 portability, SDL3 platform layer"]
    P21["Phase 2.1 — Modern Graphics & Upscaling<br/>Native D3D11/Vulkan RHI (no DDrawCompat),<br/>true high-res/ultrawide, HD texture pack hook + FSR1/xBRZ"]
    P22["Phase 2.2 — Real-Time 3D Shadows & Lighting<br/>Cascaded Shadow Maps (CSM) + PCF soft shadows,<br/>fortress self-shadowing, smooth normals, dynamic lights"]
    P23["Phase 2.3 — Multi-Core CPU Architecture<br/>Decoupled render thread + high-FPS interpolation,<br/>worker job pool for meshes, terrain, particles, AI & VFS"]
    P24["Phase 2.4 — Tactical AI & Bot API<br/>Flow-field/A* avoidance, weapon-arc & shield tactics,<br/>difficulty profiles + JSON/TCP AI/LLM bot bridge"]
    P25["Phase 2.5 — Easy Maps, Missions, Mods & UDP MP<br/>Layered mods/ VFS, JSON+PNG+Lua mission kit,<br/>ImGui World Editor over world_editor.cpp, ENet/UDP MP"]

    V1 --> P20
    P20 --> P21
    P20 --> P23
    P21 --> P22
    P23 --> P24
    P20 --> P25
    P22 --> V2["v2.0.0 Modern Remaster"]
    P24 --> V2
    P25 --> V2
```

---

## Phase 2.0 — Engine Decoupling & Modernization Foundation

Before adding modern rendering, threading, or scripting features, v2.0 removes the 1998 binary-layout constraints that v1.0 required for side-by-side parity testing.

### Goals & Target Modules
1. **Remove Proxy Scaffolding (`M132a`):**
   - Strip `RE_REPLACE` / `RE_WRAP` / `RE_FUNC` macros and `src/selftest/` from `main` (preserved forever on `v1.0-parity`).
   - Replace indirect `strat_re_callee_*` function-pointer calls with ordinary C++ function calls and standard virtual methods.
2. **Eliminate Fixed-Address Globals (`src/data/globals.h`):**
   - Migrate `RE_GLOBAL(type, 0x005xxxxx)` definitions into regular C++ global structs and subsystem singletons.
   - Replace raw `.rdata`/`.data` fixed-address memory mapping with a clean **Read-Only Data Table Loader** that parses only the needed static tables (unit definitions, strings, weapon stats, UI layout coordinates) from the user's `strat.exe` into standard C++ structs at startup.
   - **Unlocks:** ASLR, **native 64-bit (`x86_64`) builds**, AddressSanitizer/UBSan, and future Linux/SteamOS/macOS ports.
3. **Split Monolithic Source Files (`M132c`):**
   - Refactor `src/game/world.cpp` (2.3 MB), `d3dapp.cpp` (881 KB), `fortress.cpp` (821 KB), and `component.cpp` (659 KB) into clean, maintainable headers and compilation units matching the engine's logical subsystems.
4. **CMake + SDL3 Platform Abstraction:**
   - Introduce `CMakeLists.txt` (supporting MinGW-w64, MSVC, and Clang) alongside `build.ps1`.
   - Abstract window creation, input, timers, and audio through a thin platform layer (SDL3), replacing `DirectInput`, `DirectSound`, and raw Win32 message-pump hacks in `d3dapp.cpp`, `fastkey.cpp`, `fastmouse.cpp`, `input.cpp`, and `msound.cpp`.
   - Replace `smackw32.dll` dependency with an open-source Smacker (`.smk`) decoder (e.g., `libsmacker` / FFmpeg `libavcodec`) so 64-bit builds play original intro & mission movies natively.

### Acceptance Criteria
- Clean 64-bit native build compiles with zero warnings and passes headless mission smoke tests with original assets.

---

## Phase 2.1 — Modern Graphics Drivers, Native High-Res & Upscaling (`M133`)

### Problem Today (v1.0)
The 1998 engine uses **DirectDraw 2 + Direct3D 2 Execute Buffers** (`d3dapp.cpp`, `renderqueue.cpp`, `explore_render.cpp`), requiring `DDrawCompat` on Windows 10/11, forcing 16-bit color, lacking true windowed/borderless modes, and displaying low-resolution 1998 textures and 640×480 menus.

### Deliverables
1. **Modern Render Hardware Interface (RHI):**
   - Clean internal renderer interface (`src/render/rhi.h`) backed by **Direct3D 11 / Vulkan (via SDL_GPU or bgfx)** — completely removing DirectDraw/D3D2 and eliminating the need for `DDrawCompat`.
   - Native **Borderless Fullscreen, Windowed, and Exclusive Fullscreen** modes (`[display] windowed=1`, `borderless=1` actually wired!).
   - Native 32-bit RGBA/HDR framebuffer, VSync / Adaptive Sync (G-Sync/FreeSync), MSAA / SMAA anti-aliasing, and anisotropic texture filtering (up to 16×) + automatic mipmap generation.
   - Proper arbitrary aspect-ratio & ultrawide (`21:9`, `32:9`) HUD anchoring and HiDPI scaling for menus (`menu.cpp`, `screens.cpp`, `tacmap.cpp`) and in-game HUD.
2. **Texture & UI Upscaling (Zero-Asset Compatible):**
   - **Built-in Real-Time Upscaling:** Optional GPU shader upscaler (**AMD FSR 1.0 EASU** for 3D/HUD + **xBRZ / Lanczos** pass for 2D sprites, icons, and 8-bit/16-bit textures in `texture_asset.cpp`, `sprite.cpp`, `image_util.cpp`) so stock 1998 art looks sharp on 1440p/4K displays with zero redistributed assets.
   - **HD Texture & Sprite Pack Overrides:** Load external `.png` / `.dds` (BC7) replacement textures from `mods/<pack>/textures/` keyed by original VFS asset path — allowing community HD/AI-upscaled texture packs to drop in cleanly.
   - **Crisp Vector / SDF Fonts:** Optional TrueType/SDF font rendering replacement for `bitmap_font.cpp` / `font.cpp` at high resolutions, with classic pixel font toggleable.

### Acceptance Criteria
- Runs natively at 1080p / 1440p / 4K borderless windowed on Windows 10/11 without `ddraw.dll` wrapper; classic vs. enhanced visual toggles work live from the options menu.

---

## Phase 2.2 — Modern Real-Time Shadows & Lighting

### Problem Today (v1.0)
In 1998 (`src/game/shadow_renderer.h`, `src/game/explore_render.cpp`), each floating fortress projects only a **9-vertex flat 8-ray octagon polygon** (`center + 8 rays at 45°`) onto the terrain below via a D3D2 execute buffer. Terrain peaks, cliffs, fortress turrets, and superstructures cast no shadows, fortresses do not self-shadow, and terrain vertex normals suffer from two 1998 bugs (`scenevis.cpp`).

### Deliverables
1. **Cascaded Shadow Maps (CSM) with PCF Soft Shadows:**
   - Render actual 3D fortress rock meshes, hex decks, turrets, propellers, shields, static props, and terrain into a 2- or 3-cascade directional sun shadow map.
   - Project crisp, softly filtered shadows onto **both the terrain below and onto fortresses themselves** (true self-shadowing across multi-tier fortresses and between passing airships!).
   - Configurable shadow resolution (`1024` / `2048` / `4096`) and classic-blob fallback option.
2. **Improved Lighting & Surface Shading:**
   - Enable fixed smooth vertex normals by default (`scenevis.cpp` `fix_smooth_vertex_normals=1`), plus optional normal-map support for HD texture packs.
   - **Dynamic Point Lights:** Real-time localized lighting from weapon muzzle flashes, plasma/laser projectiles (`projectile.cpp`), lava vents (`entities.cpp`), and fortress explosions.
   - **Subtle SSAO & Atmospheric Depth:** Optional Screen-Space Ambient Occlusion (adds depth under dense fortress component clusters) and smooth volumetric/height fog replacing 1998 per-vertex fog bands (`sky.cpp`).

### Acceptance Criteria
- Real-time directional sun shadows accurately trace floating fortress silhouettes, turrets, and mountain ridges at 60+ FPS with zero shadow acne or peter-panning artifacts.

---

## Phase 2.3 — Multi-Core CPU Support & High-Refresh Smoothness

### Problem Today (v1.0)
Almost all simulation, AI, physics, mesh rebuilding, terrain culling, and rendering run synchronously on a single thread (`world.cpp`, `clock_fixes.cpp`), coupling visual framerate to the simulation tick and causing frame hitches during heavy fortress destruction or asset loading.

### Deliverables
1. **Decoupled Simulation & Render Threads (High-FPS Interpolation):**
   - Run deterministic game simulation on a fixed-timestep accumulator (`30 Hz` / `60 Hz` configurable), while the render thread submits frames at the monitor's native refresh rate (`60 / 120 / 144 / 240 Hz`) using interpolated entity transforms, camera motion, and projectile positions.
   - Double-buffered render command list between `renderqueue.cpp` and the Phase 2.1 RHI thread.
2. **Lightweight C++ Worker Job System (`src/core/job_system.h`):**
   - Parallelize independent CPU-heavy workloads across available cores:
     - **Fortress Geometry & Perimeter Rebuilds:** Parallelize `CFortress_Rebuild3DMeshAndPerimeter` / `CFortress_ComputeRockMeshVertexNormals` (`fortress.cpp`) when multiple fortresses take damage simultaneously.
     - **Terrain & Visibility Culling:** Parallelize frustum/sector culling (`scenevis.cpp`) and terrain chunk mesh updates (`terrain.cpp`).
     - **Particles, Weather & Projectiles:** Batch update rain/snow (`sky.cpp`) and non-colliding visual effects (`projectile.cpp`).
     - **Async VFS Streaming & Texture Decoding:** Offload `.zpr` decompression (`vfs.cpp`), `.lbm`/`.pcx`/`.png` decoding, and software upscaling onto background I/O threads to eliminate mission load freezes.
3. **Deterministic Lockstep Preservation:**
   - Keep a `single_thread_deterministic` mode (or deterministic barrier reduction order) so replays, headless verification, and multiplayer lockstep remain 100% bit-reproducible across machines.

### Acceptance Criteria
- Heavy multi-fortress skirmishes maintain smooth 120+ FPS without mesh-rebuild stutters; telemetry confirms multi-core utilization across worker threads; deterministic mode produces zero desyncs.

---

## Phase 2.4 — Smarter Tactical AI & External Bot / LLM API

### Problem Today (v1.0)
The 1998 AI (`src/game/fortress_ai.cpp` — 12 steering/pursuit/flanking functions + rigid `CScriptVM` triggers in `scriptvm.cpp`) frequently stalls on terrain obstacles (`CFortress_UpdateObstacleAvoidanceWaypoint`), circles predictably, ignores weapon firing arcs and shield orientations, and cannot dynamically repair or adapt its fortress layout.

### Deliverables
1. **Selectable AI Profiles (Per-Skirmish & Campaign Option):**
   - **`Classic 1998`**: Preserves exact original AI behavior for nostalgic play.
   - **`Enhanced Tactical`**: Smarter navigation, positioning, and resource management without cheating.
   - **`Adaptive / Hard`**: Coordinated multi-fortress tactics, dynamic threat prioritization, and optimal power routing.
2. **Core Tactical Improvements (`src/ai/`):**
   - **Flow-Field / A\* 3D-Height-Aware Navigation:** Uses `heightfield.cpp` and `WorldNav` (`world.cpp`) to route around mountains, lava vents, and allied fortresses cleanly — eliminating wedged AI fortresses.
   - **Weapon-Arc & Shield-Facing Awareness:** Reads actual mounted components (`component.cpp`) to turn intact armor/shields toward threats, hold optimal kiting/broadside range for mounted cannons/lasers/missiles, and avoid ramming heavier fortresses unless equipped with spikes/rams.
   - **Dynamic Energy, Repair & Targeting:** Prioritizes damaged generators/engines, focuses fire on enemy power cores or weapon clusters, and manages altitude/thrust efficiently.
   - **Squad Coordination:** Allied AI fortresses divide targets, flank opposing citadels, and escort weakened flagships.
3. **External AI / Bot / LLM Bridge (Opt-In):**
   - Expose a clean, sandboxed local JSON/TCP (or headless step-callback) observation & command protocol so researchers, modders, and LLM/RL agents can observe game state and command fortresses natively.

### Acceptance Criteria
- Automated AI-vs-AI headless tournaments show `Enhanced Tactical` AI cleanly defeats `Classic 1998` AI with zero stuck-fortress incidents across all skirmish maps.

---

## Phase 2.5 — Easy Modding, Custom Maps/Missions & Modern Multiplayer

### Problem Today (v1.0)
Original missions, maps, textures, and scripts are packed inside binary `data\dataNNNN.zpr` archives (`vfs.cpp`) using proprietary `.lyr` and compiled `CScriptVM` bytecode formats (`world_editor.cpp`, `scriptvm.cpp`). Meanwhile, multiplayer depends on legacy Windows DirectPlay (`net_transport.cpp`).

### Deliverables
1. **Layered Mod VFS (`mods/` Directory):**
   - Extend `CFileManager` (`vfs.cpp`) with a priority mount stack: `mods/<active_mod>/` → loose overrides → `data\dataNNNN.zpr`.
   - Mod manifests (`mod.json`: name, version, author, dependencies, load order) selectable from an in-game **Mod Manager** menu. Creators never have to repack `.zpr` archives!
2. **Easy Custom Maps & Missions Kit:**
   - **Human-Readable Mission Format:** Define a clean, documented folder format (`maps/<map_name>/`):
     - `heightmap.png` (16-bit grayscale terrain elevation) + `biome.json` (sky, lighting, water/lava level, textures)
     - `objects.json` (fortress spawns, resource nodes, static turrets, jumpgates, waypoints — round-trip compatible with legacy `.lyr`!)
     - `mission.lua` (optional embedded Lua 5.4 scripting bridge alongside `CScriptVM` for custom objectives, waves, briefings, and victory conditions!)
   - **Built-In Modernized Map & Mission Editor:** Expose and modernize the already-rebuilt 1998 world editor (`src/game/world_editor.cpp` / `pedit.cpp`) with a **Dear ImGui** overlay: terrain brush sculpting, drag-and-drop object/fortress placement, live preview, one-click playtest, and export to shareable `.zip` map packs.
   - **Custom Fortress Blueprint Browser (`.f01`):** Easier import/export, thumbnail preview, and validation UI for community-designed floating fortresses.
3. **Modern Multiplayer Transport (UDP / ENet):**
   - Replace legacy DirectPlay (`net_transport.cpp`, `mpsetup.cpp`) with an **ENet / UDP** transport layer (keeping the verified game sync protocol in `net_sync.cpp` & `net_opcodes.cpp`).
   - Eliminates the Windows Legacy DirectPlay prerequisite, adds clean direct-IP join, LAN broadcast discovery, NAT-friendly port configuration, and optional community lobby browser.

### Acceptance Criteria
- A community creator with zero C++ knowledge can create a new skirmish map + custom mission script in under 15 minutes using the editor or PNG+JSON+Lua files, share a single zip, and play it over LAN/Internet without DirectPlay.

---

## How to Get Involved

Want to help build v2.0? Check [CONTRIBUTING.md](../CONTRIBUTING.md), read [ARCHITECTURE.md](../ARCHITECTURE.md), and join the **v2.0 Remaster Ideas** category in GitHub Discussions or pick up an issue tagged `v2.0`!
