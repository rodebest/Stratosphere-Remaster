# Engineering & AI-Assisted Reverse-Engineering Methodology

This document records **how** *Stratosphere: Conquest of the Skies* (1998) — a 1.3 MB, 2,497-function x86 Windows Direct3D2 game with no surviving source code or debug symbols — was completely reimplemented in C++ and verified to **100% functional equivalence (`V1–V9 ALL GREEN`)** using a hybrid proxy-DLL workflow, multi-model AI engineering loops, and automated differential verification.

---

## 1. Core Strategy: Live Incremental Replacement via Proxy DLL

Rewriting an entire 1998 game engine blind from scratch before running it almost always fails on subtle physics, floating-point, memory-layout, or timing bugs. Instead, we used a **live-swapping proxy architecture**:

1. **Zero-modification entry (`dinput.dll`):** Windows searches the application folder before `System32`. Dropping our rebuilt `dinput.dll` next to the untouched retail `strat.exe` intercepts process startup without modifying a single byte of the original executable.
2. **Function-by-function hooking (`RE_REPLACE` / `RE_WRAP`):** Every rebuilt C++ function registers its original virtual address (`0x00401000..0x0053afff`) and a 5-byte prologue signature. At startup, `src/core/re.cpp` verifies the target bytes and patches a 5-byte relative `JMP` to our C++ implementation.
3. **Playable at every commit:** From function #1 to function #2,497, the game stayed runnable and A/B-testable at every single step. Any suspected regression could be isolated immediately with `STRAT_RE_DISABLE=<va>` or automated binary search (`tools/test/bisect_hooks.py`).
4. **Transition to Standalone (`strat_re.exe`):** Once all 2,497 game functions were replaced:
   - Calls to original game functions (`RE_FUNC`) resolved directly by C++ linker symbol (`src/core/rebuilt_callees.h`) under `-DSTRAT_STANDALONE`.
   - Calls to the 1998 MSVC 6 CRT and MicroQuill SmartHeap (412 library functions) were bridged to modern MinGW/UCRT equivalents (`src/core/crt_compat.cpp`).
   - All vtable and callback tables were re-pointed at startup (`Strat_ApplyCodeFixups` + `Strat_ApplyExtraVtableFixups`).
   - The entire 1998 `.text` virtual address range (`0x00401000..0x0053afff`) was protected `PAGE_NOACCESS` with a Vectored Exception Handler (`Strat_Guard1998Range`) proving **zero stray calls or reads** into 1998 machine code.
   - Finally, for clean public distribution, the **Zero-Asset Runtime Loader** (`src/core/runtime_image.cpp`) replaced link-time embedded data/resources with SHA-256-verified runtime loading from the user's own `strat.exe`.

```mermaid
flowchart LR
    A["Phase 1: Disassembly & Map<br/>Ghidra + binutils<br/>2,497 game functions"] --> B["Phase 2: Incremental Rebuild<br/>dinput.dll proxy hooks<br/>RE_REPLACE + RE_SELFTEST"]
    B --> C["Phase 3: Standalone Exe<br/>crt_compat + vtable fixups<br/>PAGE_NOACCESS 1998 .text guard"]
    C --> D["Phase 4: V1–V9 Verification<br/>1,928 selftests + 44 CPU replays<br/>266 3-way headless lockstep runs"]
    D --> E["Phase 5: Zero-Asset v1.0.0<br/>Runtime PE/rsrc loader<br/>Clean GPLv3 GitHub release"]
```

---

## 2. Solving Classic x86 Decompilation Traps

Through disciplined post-mortems, we codified recurring 1998 MSVC 6 reverse-engineering traps into automated checks and rules:

| Trap | Root Cause in 1998 x86 Code | Engineering Solution |
|---|---|---|
| **ESP Stack-Slot Miscounts** | MSVC 6 compiles without frame pointers (`-Oy`), so `[ESP+x]` shifts after every `PUSH`/`POP`. Reading raw disassembly by hand caused subtle argument swaps. | Built `asm.py` / `fnctx.py` (`stackdepth.py`) to annotate every instruction with its **entry-relative stack slot** (`; slot E-0xd4`, `E+0x4` = arg 1). |
| **x87 Floating-Point Precision** | MSVC 6 initializes x87 to 53-bit precision (`CW = 0x027f`), whereas MinGW defaults to 64-bit (`0x007f`). Values kept in `ST(0)` remain 80-bit/53-bit while `FSTP dword` rounds to 32-bit binary32. | Explicitly initialize `FLDCW 0x027f` (`crt_compat_init_fpu`), use `long double` for live FPU register chains, `volatile float` / `RoundF32` at `FSTP` boundaries, and verify float functions under **both** `0x027f` and `0x007f`. |
| **x87 NaN & Unordered Compares** | `FCOM` + `FNSTSW AX` sets `C0` (`0x01`), `C2` (`0x04`), `C3` (`0x40`); `TEST AH, 0x41` branches on `<= OR NaN`, which plain C `<=` misses. | Standardized `X87_C0` / `X87_C3` / `X87_C0C3` helpers and explicit `x87_fsqrt` / `x87_ftol` wrappers (`src/game/x87.h`). |
| **Calling Convention Drift** | Mixing `__thiscall`, `__fastcall`, `__stdcall`, and `__cdecl` corrupts `ESP`. | Automated `check_refunc_abi.py` cross-checks every `RE_FUNC` declaration against callee `RET n` and caller `ADD ESP` on every build. |
| **Compiler Optimizations** | Modern GCC strict aliasing, UB null-pointer deletion, and signed-overflow assumptions break 1998 pointer-punning patterns. | Enforced `-fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -fno-aggressive-loop-optimizations` and `-Werror=uninitialized -Werror=maybe-uninitialized -Werror=array-bounds -Werror=return-type` (`tools/build_flags.txt`). |

---

## 3. Multi-Model AI-Assisted Engineering Workflow

A defining aspect of this project was orchestrating **multiple AI models** in specialized lanes under strict, machine-enforced epistemic rules:

- **Local Unattended Loop (`Qwen3.8` / `GLM`):** Processed structured task queues overnight — drafting function rebuilds, writing differential self-tests, and running incremental builds and test gates.
- **Frontier Interactive & Audit Sessions (`Claude Opus / Fable` & `Gemini`):** Resolved complex multi-subsystem bugs, architectural refactors, standalone link bring-up, ABI/precision audits, and independent code reviews.
- **Whole-Binary Triage Catalog:** An initial AI pass categorized all 2,633 functions into subsystems (`docs/ai_analysis_index.md`), treated strictly as an **unverified hypothesis index** — never as proof.

### Strict Evidence Rules (No Unverified AI Claims)
Every commit in the private development archive carried two mandatory Git trailers (`Model:` and `Evidence:`), enforcing an ascending evidence ladder:

1. `builds` — compiles cleanly with `-Werror` gates.
2. `asm-read` — the writer read the disassembly while authoring the C++.
3. `asm-checked` — a **second, independent read** (different model or later session) verified the C++ against disassembly.
4. `self-tested` — passed randomized differential execution (`RE_SELFTEST`) comparing original 1998 machine code vs. rebuilt C++.
5. `ran in game` — executed live inside the running game on Windows 11.
6. `A/B verified` — matched the original 1998 game bit-for-bit across deterministic headless traces or side-by-side gameplay.

---

## 4. The V1–V9 Verification Framework

To ensure **Build 1.0** is not merely "playable" but provably faithful to the 1998 release, we engineered a nine-gate verification pipeline (`tools/test/verify_all.ps1`):

1. **V1 — Complete Code Ownership (`code_ownership.py`):** Every reachable byte of the 1998 `.text` section is accounted for (`0` unbound reachable ranges).
2. **V2 — Standalone Independence (`scan_standalone.py` + `Strat_Guard1998Range`):** Zero static references to 1998 `.text`, zero lifted machine code, and runtime `PAGE_NOACCESS` guard over `0x00401000..0x0053afff`.
3. **V3 — Data, Resource & Import Parity (`verify_image.py`):** Verified exact `.rdata`, `.data`, `.rsrc`, and DLL import compatibility.
4. **V4 — Library Parity (`crt_oracle.py` + `heap_poison_sweep.py`):** Differential fuzzing of 29 CRT/math/string routines (`69,570` cases, `0` unexplained differences) plus heap-fill (`0x00`, `0xCD`) and allocation-order shuffle sweeps proving zero uninitialized-heap dependencies.
5. **V5 — Per-Function Equivalence (`selftest.ps1` + `diff_emulate.py`):**
   - **1,928/1,928** in-process differential self-tests (`0` fail, `0` bad, `0` weak, `0` nondet, `0` uninit) comparing 1998 machine code and rebuilt C++ on randomized inputs, edge floats, NaNs, and boundary structs.
   - **44/44** recorded execution snapshots replayed in a Unicorn x86 CPU emulator comparing original vs. standalone execution paths (`E3=2,235`, `E2=0`, `E1=0`, `E0=0`, `dead=0`).
6. **V6 — Whole-Game 3-Way Lockstep (`sweep_140l.py` + `file_outputs.py`):**
   - **266/266** full headless workloads (every launchable campaign, skirmish, tutorial, and 640×480 / 1024×768 menu flow across multiple RNG seeds up to 50,000 ticks) comparing **1998 original vs. proxy DLL vs. standalone exe**: **0 divergences** in simulation state, RNG stream, render hashes, and audio hashes.
   - Byte-exact cross-loading of `.sav` savegames and `.f01` fortress files between 1998 and `strat_re.exe`.
7. **V7 — Multiplayer Wire Protocol:** DirectPlay loopback payload equality and live 2-instance host/join session verification (`STRAT_RE_MULTI_INSTANCE=1`).
8. **V8 — Real-PC Windows 11 Playtest:** Live desktop verification of FMVs, 640×480 and high-res 3D gameplay, tutorial, campaign, skirmish, save/quit/relaunch/load, options, and 3× live 3D Alt-Tab stress testing.
9. **V9 — Reproducible Build (`dll_hash.py`):** Two clean `-Full` builds of the same tree produce byte-identical output hashes.

---

## 5. Lessons Learned for Future Preservation Projects

- **Start with a proxy DLL, not a standalone binary.** Continuous playability turns a 2,500-function marathon into 2,500 fast, testable checkpoints.
- **Automate stack-slot and ABI checking early.** Catching a single missed `PUSH` or `RET n` mismatch in seconds prevents weeks of silent memory corruption.
- **Make deterministic headless mode a first-class feature.** Virtualizing clocks, inputs, RNG seeds, and rendering/audio hashes lets you run 266 full missions in ~30 minutes and catch bugs no human playtester could ever spot.
- **Design for zero-asset separation before publishing.** Loading read-only tables and `.rsrc` from the user's retail executable at runtime preserves 100% compatibility while keeping the open-source repository and releases legally clean.
