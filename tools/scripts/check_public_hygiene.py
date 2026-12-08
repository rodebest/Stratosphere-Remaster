#!/usr/bin/env python3
"""Legal, zero-asset, and privacy hygiene gate for public GitHub builds and releases.

Checks:
  1. Source tree (--dir DIR):
     - No forbidden proprietary/private directories (decomp/, original/, game/, src/res/,
       logs/, attic/, scratch/, tools/aistudio_pump/, tools/loop/, tools/watch/, etc.)
     - No extracted 1998 data blobs (src/data/{image,rdata,data,bss}.c) or lifted asm
     - No forbidden binary/asset extensions (.exe, .dll, .bmp, .ico, .cur, .zpr, .smk, .rc, ...)
     - No personal Windows user paths, local LAN endpoints, or API token patterns
  2. Built executable (--exe PATH):
     - .o_resv, .o_rdata, .o_data have SizeOfRawData == 0 (true NOLOAD, 0 bytes on disk)
     - No embedded .rsrc section with 1998 bitmaps/icons/dialogs
     - No verbatim 1998 executable signature strings embedded on disk

Usage:
    python tools/scripts/check_public_hygiene.py --dir .
    python tools/scripts/check_public_hygiene.py --dir build/public_export --exe build/ci/strat_re.exe
"""
import argparse
import os
import re
import struct
import sys

FORBIDDEN_DIRS = {
    "decomp",
    "original",
    "game",
    "logs",
    "attic",
    "scratch",
    "ghidra_proj",
    ".claude",
    "release",
    "src/res",
    "tools/aistudio_pump",
    "tools/loop",
    "tools/watch",
    "tools/review1126",
    "tools/mingw32",
    "tools/_dl",
    "tools/venv_angr",
}

FORBIDDEN_FILES = {
    "src/data/image.c",
    "src/data/rdata.c",
    "src/data/data.c",
    "src/data/bss.c",
    "src/standalone/lifted.tsv",
    "src/standalone/lifted_code.cpp",
}

FORBIDDEN_EXTS = {
    ".exe",
    ".dll",
    ".bmp",
    ".ico",
    ".cur",
    ".zpr",
    ".smk",
    ".rc",
    ".wav",
    ".f01",
    ".sav",
    ".lyr",
    ".7z",
    ".zip",
}

SKIP_WALK_DIRS = {".git", "build", "__pycache__"}

TEXT_EXTS = {
    ".c", ".cc", ".cpp", ".h", ".hpp", ".inc", ".md", ".txt", ".py", ".ps1",
    ".yml", ".yaml", ".json", ".ini", ".example", ".v1", ".cff", ".def", ".tsv",
}

# Build patterns dynamically so this script does not trigger itself.
SECRET_PATTERNS = [
    ("personal user path", re.compile(r"C:\\Users\\[A-Za-z]", re.I)),
    ("private LAN IP", re.compile(r"\b(?:192\.168\.\d+\.\d+|10\.\d+\.\d+\.\d+|172\.(?:1[6-9]|2\d|3[01])\.\d+\.\d+)\b")),
    ("OpenAI-style key", re.compile(r"\bsk-[A-Za-z0-9]{20,}\b")),
    ("Google API key", re.compile(r"\bAIza[A-Za-z0-9_-]{20,}\b")),
    ("GitHub PAT", re.compile(r"\b(ghp_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,})\b")),
]

SELF_EXEMPT = {
    "tools/scripts/check_public_hygiene.py",
    "tools/scripts/export_public_tree.py",
}

FORBIDDEN_EXE_STRINGS = [
    b"v1.00 Copyright 1998 Kodiak Interactive",
    b"Default Settings\x00",
    b"LOADINGBACKGROUND0",
]


def norm_rel(root: str, full: str) -> str:
    return os.path.relpath(full, root).replace("\\", "/")


def check_dir(root: str) -> list[str]:
    errors: list[str] = []
    root = os.path.abspath(root)

    for rel in sorted(FORBIDDEN_DIRS):
        p = os.path.join(root, *rel.split("/"))
        if os.path.exists(p):
            errors.append(f"Forbidden directory present: {rel}")

    for rel in sorted(FORBIDDEN_FILES):
        p = os.path.join(root, *rel.split("/"))
        if os.path.exists(p):
            errors.append(f"Forbidden proprietary file present: {rel}")

    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in SKIP_WALK_DIRS]
        for fn in filenames:
            full = os.path.join(dirpath, fn)
            rel = norm_rel(root, full)
            ext = os.path.splitext(fn)[1].lower()
            if ext in FORBIDDEN_EXTS:
                errors.append(f"Forbidden file extension ({ext}): {rel}")
                continue
            if rel in SELF_EXEMPT:
                continue
            if ext in TEXT_EXTS or fn in {"LICENSE", ".gitignore"}:
                try:
                    text = open(full, "r", encoding="utf-8", errors="ignore").read()
                except OSError as e:
                    errors.append(f"Could not read {rel}: {e}")
                    continue
                for label, pat in SECRET_PATTERNS:
                    m = pat.search(text)
                    if m:
                        line_no = text.count("\n", 0, m.start()) + 1
                        errors.append(f"Privacy/secret hit ({label}) at {rel}:{line_no}")
    return errors


def check_exe(exe_path: str) -> list[str]:
    errors: list[str] = []
    if not os.path.exists(exe_path):
        return [f"Executable not found: {exe_path}"]

    data = open(exe_path, "rb").read()
    if len(data) < 0x100 or data[:2] != b"MZ":
        return [f"Not a valid PE file: {exe_path}"]
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe_off : pe_off + 4] != b"PE\0\0":
        return [f"Missing PE signature: {exe_path}"]

    nsec = struct.unpack_from("<H", data, pe_off + 6)[0]
    opt_sz = struct.unpack_from("<H", data, pe_off + 20)[0]
    sec_off = pe_off + 24 + opt_sz

    found_secs = {}
    for i in range(nsec):
        o = sec_off + i * 40
        name = data[o : o + 8].rstrip(b"\0").decode("ascii", errors="replace")
        vsz, rva, rawsz, rawptr = struct.unpack_from("<IIII", data, o + 8)
        found_secs[name] = (vsz, rva, rawsz, rawptr)

    for sec in (".o_resv", ".o_rdata", ".o_data"):
        if sec not in found_secs:
            errors.append(f"Missing expected reservation section {sec} in {exe_path}")
        else:
            vsz, rva, rawsz, rawptr = found_secs[sec]
            if rawptr != 0 and rawsz != 0:
                errors.append(
                    f"Section {sec} has file-backed data (RawPtr=0x{rawptr:x}, SizeOfRawData=0x{rawsz:x}; expected 0 bytes on disk)"
                )

    if ".rsrc" in found_secs:
        vsz, rva, rawsz, rawptr = found_secs[".rsrc"]
        if rawsz > 0:
            errors.append(
                f"Section .rsrc has SizeOfRawData=0x{rawsz:x} (expected no embedded 1998 resources)"
            )

    for needle in FORBIDDEN_EXE_STRINGS:
        if needle in data:
            errors.append(f"Forbidden 1998 string found inside binary {exe_path}: {needle!r}")

    return errors


def main() -> int:
    ap = argparse.ArgumentParser(description="Verify public source & zero-asset binary hygiene.")
    ap.add_argument("--dir", help="Public repository directory to audit")
    ap.add_argument("--exe", help="Zero-asset strat_re.exe binary to audit")
    args = ap.parse_args()

    if not args.dir and not args.exe:
        ap.error("Specify at least one of --dir or --exe")

    all_errors: list[str] = []
    if args.dir:
        all_errors.extend(check_dir(args.dir))
    if args.exe:
        all_errors.extend(check_exe(args.exe))

    if all_errors:
        print(f"HYGIENE CHECK FAILED ({len(all_errors)} issue(s)):")
        for err in all_errors:
            print("  -", err)
        return 1

    parts = []
    if args.dir:
        parts.append(f"dir={args.dir}")
    if args.exe:
        parts.append(f"exe={args.exe}")
    print(f"HYGIENE CHECK PASSED ({', '.join(parts)})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
