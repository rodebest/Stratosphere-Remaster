## Summary
Describe the changes in this pull request and link any related issue.

## Target Track
- [ ] `v1.0-parity` (100% parity preservation / Win11 bugfix)
- [ ] `main` (v2.0 Modern Remaster)

## Legal & Hygiene Checklist
- [ ] Zero copyrighted 1998 game files, extracted binary blobs, bitmaps/icons, or disassembly dumps are included.
- [ ] `python tools/scripts/check_public_hygiene.py --dir .` passes.
- [ ] All submitted code is my original work licensed under `GPL-3.0-or-later`.

## Verification
- [ ] `build.ps1 -Standalone` succeeds (0 warnings/errors).
- [ ] `build.ps1` (proxy DLL) succeeds (if applicable to `v1.0-parity`).
- [ ] `tools/test/unit_tests.ps1` passes.
- [ ] Tested in-game / headless simulation (describe exact test run below):
