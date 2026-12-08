# Plan: proving the recompilation is complete and accurate

Written 2026-11-21 (Claude, Opus 5.5) at the user's request: "define what tasks need to be done to verify a
complete accurate recompilation of the original". The task lines are section **M140** of `TASKS.md`.
Numbers: `docs/STATUS.md` (11-20), `docs/verification_matrix.md` (v0), TASKS 139e (11-21).

## 1. What "complete and accurate" means here

`build\strat_re.exe`, built only from `src/`, is a complete and accurate recompilation of `original\strat.exe`
when ALL nine criteria hold. Each one has a gate a script decides; "an agent said so" never counts.

| # | Criterion | Gate (script output) | State 2026-11-21 |
|---|---|---|---|
| V1 | **Complete code.** Every byte of the 1998 `.text` belongs to a rebuilt function, a replaced CRT/SmartHeap routine, padding/jump table, or a chunk proven dead. | `code_ownership.py`: 0 unowned code bytes | OPEN. Ghidra's function list is the only inventory; `LAB_004d64b0` (rain render, reached through a data slot) proved it misses code (139d-fix-1). |
| V2 | **Independent.** `strat_re.exe` never executes a 1998 code byte. | `scan_standalone.py` 0 raw refs (done, M127g) AND the `.o_resv` range is no-access at run time, so a stray jump faults with a log line | HALF. Static scan clean; runtime guard missing. |
| V3 | **Same data, resources, imports.** | `verify_image.py`: `.o_rdata`/`.o_data` bytes equal the original except listed stub stores and patched code slots; resources and import names compared | HALF. A one-off compare (11-14) found 0/554/8505 differing bytes, all explained by hand; no repeatable script. |
| V4 | **Same library behaviour.** The CRT/SmartHeap replacements give the MSVC 6 results (rounding, formatting, `rand`, `qsort` order, heap contents). | `crt_oracle.py` 0 mismatches over N random inputs per routine; heap-poison runs `same` | OPEN. `_CIpow`/`_CIfmod` were swapped until 139e-fix-1; found by accident. 139-fix-2: SmartHeap zeroes fresh blocks, ours does not. |
| V5 | **Every function equal on real inputs.** | `verification_matrix.py` v1: every replaced function at level E3 or `dead` (definitions below) | PARTIAL. v0: 1258 self-tested, 302 headless-only, 124 game-only, 555 emulator-only (170 weak), 3 none. Replay: 825 same, 249 no verdict, 0 mismatch. |
| V6 | **Whole game equal.** 1998 vs proxy vs `strat_re.exe` give identical traces (state, render hash, sound hash) in every mission, the menus, save/load; written files byte-identical. | `headless_sim.ps1` 3-way `same` on the full mission/menu/script set; `file_outputs.py` 0 diffs | PARTIAL. 11 missions + menus `same` 1998 vs proxy; `strat_re.exe` only by hand (greyvale, single:0:1); 6 valleys never launched; no file-byte compare. |
| V7 | **Same wire protocol.** | DirectPlay send payloads hashed in the trace; rebuild vs 1998 on one PC `same`; 131c LAN | OPEN (131b probe PASS only). |
| V8 | **Plays the same on a real PC.** | runtime lines 128-fix-17, 128c, 128d, 129d, 130a-g, W11 alt-tab, PT7 | OPEN (128a/b done). |
| V9 | **One report.** | `verify_all.ps1` runs every gate above and writes `docs/VERIFICATION_REPORT.md`; all green = done | OPEN |

### Evidence levels per function (V5)

| Level | Meaning |
|---|---|
| E3 strong | `RE_SELFTEST` PASS, not `weak`, block coverage >= 75%; OR `diff_emulate --replay --deep` `same` on >= 3 recorded real calls |
| E2 medium | executed in a headless run whose 3-way trace (with -AV) is `same`; OR emulator `equal` with no fault on either side |
| E1 weak | emulator `both-fault`/`limit`, in-game coverage only, skip note, or an AI Studio audit only |
| E0 | nothing |
| dead | no path from the entry point, any vtable, callback table or data slot (`reachability.py` proof), and not reached in any run |

Goal: every function E3 or `dead`. E2 is accepted only with a one-line reason in `docs/verification_exempt.tsv`
(for example: needs a real GPU), and every exempt row must be covered by a V8 runtime run.

## 2. Who does what

The rules in memory and `TASKS.md` apply: the Qwen loop only gets self-contained lines with a script gate; the
AI Studio pump is fed by Claude (the loop may not run `pump.py`) and is never a dependency of a loop line;
code methods first (generators, Unicorn, scans), LLM reading only for what a script cannot decide; one
Claude agent at a time.

- **Claude (Opus sessions)** builds the harnesses and generators: V1-V4, the matrix, replay breadth, the
  3-way runner, the report. Each generator that finds problems writes **loop fix lines** (the 127i pattern:
  `make_diffemu_tasks.py`).
- **Qwen loop** fixes the concrete, script-gated findings those generators emit (one finding group per line),
  F7, and the full self-test sweep 140-L1.
- **AI Studio pump** (fed by Claude): audits of the 66 src functions that were never audited, a pinned-Argon
  re-audit of whatever stays E0/E1 after the replay sweep, and optional hypothesis packets for mismatch
  lines (the `Prework (optional)` pattern).
- **runtime** (Opus with the user's OK, or unattended per the 11-20 ruling) and **user**: V7 LAN and V8.

## 3. Order

1. 140a (ownership), 140b (no-access guard), 140c (image compare): small, close V1-V3.
2. 140d (CRT oracle) and 140e (heap poison): V4; most likely place for hidden standalone-only bugs.
3. 140f (matrix v1) -> 140g (replay COM model) -> 140h (recording sweep) -> 140i (x87 spill check) -> 140j
   (reachability/dead): V5. Each emits loop lines.
4. 140k (3-way runner, closes 129b) -> 140l (all missions, all valleys, long runs) -> 140m (file outputs,
   cross-load) -> 140n (DirectPlay payloads): V6, V7.
5. Pump jobs 140p1 now (independent), 140p2 after 140h.
6. Runtime lane V8 in parallel whenever the user is at the PC.
7. 140z: `verify_all.ps1` + report; re-run after every fix wave. The recompilation is verified when it is all green.

## 4. Checking the asm against the C with code (added 2026-11-21, user request)

**Question:** how to find places where `src/` does not do what the 1998 asm does, with programs rather than
LLM reading. **Research** (2026-11-21): the methods in use elsewhere are

| Method | Where it comes from | What it proves | Fit here |
|---|---|---|---|
| Matching decompilation: compile the C with the ORIGINAL compiler, diff instruction by instruction | LEGO Island `reccmp` (isledecomp), `objdiff` (COFF/x86), decomp.me | byte-exact = same; any non-match is noise or a bug | Gold standard, but `src/` is GCC C++ (naked asm, `long double`, attributes); porting to MSVC 6 is a project of its own. Not now. |
| Static effect diff per function: globals, callees, constants, size | BinDiff-style; ours: `tools/scripts/bindiff_functions.py` (M127h) | catches missing calls / wrong globals / wrong constants | EXISTS; 0 real bugs in 38 checked rows: the noise layer is done. |
| Semantic block / function equivalence by symbolic execution + SMT (z3) | BinHunt (2008), D-Helix (USENIX Sec 2024: recompile decompiled functions, symbolically execute original and recompiled, compare models; found 4515 wrong functions) | for integer/pointer code: equal for ALL inputs on the explored paths, else a concrete counterexample | NEW: 140r. angr (VEX + claripy/z3), separate venv because angr pins its own unicorn. VEX models x87 as 64-bit doubles, so float rounding is NOT provable this way (the Unicorn tools cover that). |
| Lift both sides to Ghidra P-code and compare normalised dataflow | Quarkslab BSim / pcode_graph, pypcode | similarity score, not proof | Ranking only; not chosen (the symbolic route gives counterexamples). |
| Coverage-guided differential fuzzing | AFL-style feedback, PCodeTrans (differential runtime tracing of recompiled functions) | equal on inputs that reach every block | NEW: 140s, upgrades `diff_emulate.py` from random inputs (60% fault on both sides) to inputs that reach every 1998 basic block. |

**What 140q adds to the static layer:** the classic C-vs-asm defects that the effect diff does not see yet are
type errors: signedness (`JL/JG/SAR/IMUL/MOVSX/IDIV` vs `JB/JA/SHR/MUL/MOVZX/DIV`), width (byte/word/dword
access to the same field), struct field offsets relative to `this`/arguments (read vs write), `RET n` /
argument count, and the compared constant per branch. A small per-block def-use pass (register origin:
argument N, `this`, field of field) gives `(base, offset, width, R/W, signed?)` tuples on both sides.

**Pipeline:** 140q, 140r, 140s each write rows to `build/verify/asmc_findings.tsv` (VA, file, kind, evidence,
counterexample if any). Every symbolic/fuzz finding is confirmed by a concrete run (Unicorn or `selftest.ps1`)
before it counts. 140t turns confirmed rows into loop lines (one source-file group of 4-8 functions per line;
gate: an `RE_SELFTEST` case with the counterexample inputs that FAILS before and PASSES after, plus
`diff_emulate.py --fn`) and builds one AI Studio prep packet per line (asm + C + finding + counterexample, asks
for the minimal patch as a hypothesis), named in the line as `Prework (optional)`. The loop never waits for it.
Unconfirmed static rows go only to AI Studio audits, never straight to the loop.

Sources: [reccmp](https://github.com/isledecomp/reccmp), [LEGO Island decomp](https://github.com/isledecomp/isle),
[objdiff](https://github.com/encounter/objdiff), [D-Helix](https://www.usenix.org/conference/usenixsecurity24/presentation/zou)
([code](https://github.com/purseclab/D-helix)), [BinHunt](https://link.springer.com/chapter/10.1007/978-3-540-88625-9_16),
[angr claripy](https://docs.angr.io/advanced-topics/claripy), [BSim explained](https://blog.quarkslab.com/bsim-explained-once-and-for-all.html),
[PCodeTrans](https://arxiv.org/pdf/2603.14855).

## 5. Exact-Equivalence Gaps & Verified Methods Added 2026-11-23 (Section M142)

Read-only probes comparing `original/strat.exe` against `build/strat_re.exe` on 2026-11-23 surfaced ten concrete gaps not yet covered by `M140` / `M141`, along with verified automated checks and live mismatches:

1. **Standalone-only (`#ifdef STRAT_STANDALONE`) blind spot (`M142a`):** All `116` standalone-only paired functions in `build/strat_re.exe` (not `RE_REPLACE`-hooked, so `0/116` in `RE_SELFTEST`) also have `0/116` coverage in `diff_emulate.tsv`, `diff_emulate_guided.tsv`, `diff_replay_deep.tsv`, `x87_spill.tsv`, `asmc_findings.tsv`, `struct_layout_check.tsv`, `switch_vtable_check.tsv`, and `poison_diff.tsv`. A 20-run Unicorn probe immediately caught `3` live mismatches (`0x0044aaf0`, `0x0044d080`, and `0x004656e0` `LedgeBuilder_PairSharedEdges_004656e0` faulting with `UC_ERR_READ_UNMAPPED` where `orig` returns cleanly) plus `18` fault-only.
2. **Float ULP tolerance (`1e-4`), single ControlWord (`0x027f`), and edge-float injection in `diff_emulate.py` (`M142b`):** `diff_emulate.py` uses `fclose(rel=1e-4)` and fixed `FPCW=0x027F`, hiding 1-ULP diffs under `fp-precision` (`9` rows in `diff_emulate.tsv` + `2` `allowed:fp-precision`) and leaving non-selftested functions unchecked under `0x007f` (24-bit precision) and NaN/`-0.0`/`Inf`. A 30-run `0-ULP` + `CW=0x007f` probe immediately exposed 1-ULP diffs in `0x0048b900`, `0x0048b930`, `0x0048b960`, and `0x004f9580`.
3. **Bit-exact FP constant & integer `CMP` immediate parity (`M142c`):** `const_diff.py` allows `rel < 1e-5` in `fp_match()` and never compares the integer `CMP` immediates (`ocmps`/`ncmps`) extracted at line 154. A zero-tolerance probe on `build/strat_re.exe` caught `0x00462860` (`MeshColliderBuilder_SliceEdgesByPlaneY_00462860`, `src/game/terrain.cpp:3500`), where GCC 16.2.0 compiled `(ld)(double)0.01f` into `fldl 0x3f847ae147ae147b` (`(double)0.01`) instead of 1998's `qword [0x0053c278] = 0x3f847ae140000000` (`(double)0.01f`, `rel=2.24e-8`).
4. **Reverse x87 spills (`are > a98`, premature 32-bit rounding) (`M142d-1`, `M142d-2`):** `x87_spill_check.py` (M140i) only flagged `rre < r98`, ignoring `96` functions across `21` files (`27` in `world.cpp`, `69` in other subsystems; `160` with `rre > r98`) where rebuilt code spills an intermediate to a 32-bit `float` slot and reloads it while 1998 keeps it in an 80-bit/53-bit `ST(i)` register.
5. **MSVC6 `_ftol` (`0x005283d0`, 64-bit chop -> low 32) vs GCC 32-bit `fistpl` (`M142e`):** `63` paired functions replace `CALL 0x005283d0` (which returns the low 32 bits of a 64-bit chop conversion, wrapping mod `2^32`) with GCC 32-bit `fistpl` (which saturates to `0x80000000` for `|x| >= 2^31`); Unicorn confirmed a live mismatch in `0x004639c0` (`Turret_InitStats`, `0x567c9f00` vs `0x80000000`).
6. **x87 inline transcendentals & `FCOM` `TEST AH, 0x40` NaN truth-table parity (`M142f`):** `48` functions show transcendental differences (`0x00464a00`, `0x0048d2b0`, `0x00463f20` call UCRT `_sqrt(double)` instead of `fsqrt`; `0x00406660` emits `3x fprem`), and `64` functions with original `TEST AH, 0x40` (`C3` equality, where `JZ` treats NaN as equal) compile via `fcomi`/`fucomi` with zero `jp`/`jnp` checks.
7. **Un-triaged structural checks & call-multiplicity parity (`M142g`, `M142h`):** `build/verify/struct_layout_check.tsv` (`21` alloc/memset/memcpy size diffs), `build/verify/switch_vtable_check.tsv` (`102` rows plus vtable slot `RET n` parity across GCC tail-calls), `97` raw functions introducing non-1998 `.rdata` string literals, `20` heuristic `ST(0)` return diffs, and `127` untested functions whose callee call counts differ from 1998 (invisible to set-based `bindiff_functions.py`).
8. **Full dual-poison uninitialized stack/heap read sweep (`M142i`):** `tools/scripts/poison_diff.py` (Pilot B5) stopped at `--limit 50` (flagging `7/50`), leaving ~2,289 paired functions un-checked for rebuilt-only uninitialized stack or heap reads (`0xA5` vs `0x5A`).
9. **Combined `-Together -ControlWord 007f` sweep & compiler invariance (`M142j`, `M142-C1`):** Running the full `RE_SELFTEST` suite (`1,471` active tests) simultaneously in `-Together -ControlWord 007f` mode, verifying `-O0` / `-O2 -ffloat-store` / `-O2 -fno-ipa-ra` invariance on isolated build lanes, adding depth-2/3 unstubbed callee fuzzing (`--guided --deep-callees`), and triaging the `472` timed-out non-x87 `symeq` functions + remaining `symeq_results_cex.jsonl` entries.
10. **Standalone purity & completeness (`M142k`, `M142l`):** `standalone_ctor_check.py` (`0x005e1618` 1-ULP diff + `114` non-blob dwords + `6` API-calling ctors), `90` `#ifdef STRAT_STANDALONE` blocks across `29` game files, `6` undocumented env switches (`STRAT_RE_LOG_FPUCW`, `STRAT_RE_MULTI_INSTANCE`, `STRAT_RE_REGISTRY_REDIRECT`, `STRAT_RE_TRACE_MUSIC`, `STRAT_RE_TRACE_POPUP`, `STRAT_RE_TRACE_VIEW`), and `223` active raw lifted `.byte` routines (`88,573` bytes in `src/standalone/lifted_code.cpp`) still linked in `build/strat_re.exe`.
