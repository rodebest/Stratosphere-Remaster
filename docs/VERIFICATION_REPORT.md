# Verification Report (Milestone 140z / V9)

- **Date:** 2026-12-07 23:22:27
- **HEAD:** `5cd1738e`
- **Mode:** Full
- **Build dir:** `build\v10` (lane `v10`)
- **dll_hash.py --compare:** identical (against a second -Full build of the same sources: reproducibility)
- **Sources built:** working tree (0 uncommitted src/ path(s))

## V1..V9 Summary

| # | Criterion | Status | Details | Date | HEAD |
|---|---|---|---|---|---|
| V1 | **Complete code** | GREEN | unowned ranges: 18 reachable (5104 bytes, 18 bound, 0 UNBOUND), 139 dead (5904 bytes) | 2026-12-07 | `5cd1738e` |
| V2 | **Independent** | GREEN | scan_standalone findings=0, import_not_ok=0; runtime .o_resv PAGE_NOACCESS guard active by default | 2026-12-07 | `5cd1738e` |
| V3 | **Same data, resources, imports** | GREEN | verify_image: OK (0 unexplained) | 2026-12-07 | `5cd1738e` |
| V4 | **Same library behaviour** | GREEN | crt_oracle: 29 fuzzed, xdiff_routines=2 (69570 cases), unexplained=0, faults=0, exit=0; heap_poison: exit=0 | 2026-12-07 | `5cd1738e` |
| V5 | **Every function equal on real inputs** | GREEN | selftest: 1928 tests run: 1928 pass, 0 fail, 0 bad, 0 skipped, 0 uninit, 0 nondet, 0 weak; REPLAY_ALL: 44 / 44 recordings exit 0 (failed: ); matrix E3=2235, E2=0, E1=0, E0=0, dead=0 | 2026-12-07 | `5cd1738e` |
| V6 | **Whole game equal** | GREEN | 140l sweep: 266 runs, 0 not same; file_outputs: 0 problem(s); crossload exit=0 | 2026-12-07 | `5cd1738e` |
| V7 | **Same wire protocol** | GREEN | 140n loopback=[x]; 131b-v1 local-2inst=[x] | 2026-12-07 | `5cd1738e` |
| V8 | **Plays the same on a real PC** | GREEN | 4 / 4 tracked runtime lines [x] in TASKS.md | 2026-12-07 | `5cd1738e` |
| V9 | **One report** | GREEN | All V1..V8 GREEN | 2026-12-07 | `5cd1738e` |

## Check Runs

| Check | Exit | Duration (s) | Command |
|---|---|---|---|
| `build_proxy` | 0 | 22.6 | `build.ps1 -OutDir build\v10` |
| `build_standalone` | 0 | 29.6 | `build.ps1 -Standalone -OutDir build\v10` |
| `build_replay` | 0 | 27.9 | `build.ps1 -Standalone -ReplayLayout -OutDir build\v10` |
| `dll_hash_save` | 0 | 0.1 | `dll_hash.py --save --lane v10` |
| `build_proxy_full` | 0 | 35.9 | `build.ps1 -Full -OutDir build\v10` |
| `dll_hash` | 0 | 0.1 | `tools/scripts/dll_hash.py --compare --lane v10` |
| `selftest` | 0 | 406.5 | `selftest.ps1 -Chunks 8 -Lane v10` |
| `scan_standalone` | 0 | 2.7 | `scan_standalone.py --exe <repo>\build\v10\strat_re.exe --out <repo>\build\v10\scan_v9` |
| `verify_image` | 0 | 1.1 | `verify_image.py <repo>\build\v10\strat_re.exe original/strat.exe` |
| `crt_oracle` | 0 | 17.5 | `tools/scripts/crt_oracle.py --tsv <repo>\build\v10\crt_oracle.tsv --lane v10` |
| `code_ownership` | 0 | 1 | `code_ownership.py --check` |
| `diff_emulate_replay_all` | 0 | 9077.9 | `diff_emulate.py --replay <all 44 dirs> --deep --jobs 8` |
| `sweep_lane_setup` | 0 | 4 | `headless_sim.ps1 -Lane v10 -Standalone -Ticks 200` |
| `sweep_140l_probe` | 0 | 78.2 | `sweep_140l.py --probe --lane v10` |
| `sweep_140l` | 0 | 1772.2 | `tools/scripts/sweep_140l.py --lane v10 --out <repo>\build\v10\sweep140l_5cd1738e_20261207_2322 --jobs 6 --ticks 50000 --set campaign,single,tutorial,menu640,menu1024 --seeds 1,2,3 --manifest <repo>\build\menu_explore\manifest.tsv` |
| `heap_poison` | 0 | 1173.8 | `tools/scripts/heap_poison_sweep.py --tsv <repo>\build\v10\heap_poison.tsv --out <repo>\build\v10\heap_poison_report.md --lane v10` |
| `file_outputs` | 0 | 37.7 | `tools/scripts/file_outputs.py --residue --lane v10` |
| `file_outputs_crossload` | 0 | 28.6 | `tools/scripts/file_outputs.py --crossload --residue --lane v10` |
| `verification_matrix` | 0 | 1.5 | `verification_matrix.py` |
