#!/usr/bin/env python3
"""Export a clean, zero-asset, privacy-audited public repository tree ready for GitHub.

Copies ONLY our authored GPL-3.0-or-later sources, curated public documentation, clean build/test
scripts, and GitHub workflows/templates into a fresh destination folder, writes a clean public
.gitignore, runs tools/scripts/check_public_hygiene.py, and optionally initializes a fresh Git
repository with an initial v1.0.0 commit (never pushes).

Your original private reverse-engineering archive checkout is never modified or deleted.

Usage:
    python tools/scripts/export_public_tree.py --out build/public_export
    python tools/scripts/export_public_tree.py --out ../Stratosphere-Remaster-Public --init-git
"""
import argparse
import os
import shutil
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

ROOT_FILES = [
    "README.md",
    "README_PORT.md",
    "LICENSE",
    "NOTICE.md",
    "METHODOLOGY.md",
    "ARCHITECTURE.md",
    "CHANGELOG.md",
    "CONTRIBUTING.md",
    "CODE_OF_CONDUCT.md",
    "SECURITY.md",
    "llms.txt",
    "CITATION.cff",
    "build.ps1",
]

SRC_SUBDIRS_FULL = [
    "src/core",
    "src/debug",
    "src/game",
    "src/loader",
    "src/selftest",
]

EXPLICIT_FILES = [
    "src/data/globals.h",
    "src/standalone/image_layout.cpp",
    "tools/build_flags.txt",
    "tools/standalone_defs/smackw32.def",
    "tools/scripts/check_public_hygiene.py",
    "tools/scripts/export_public_tree.py",
    "tools/scripts/gen_rebuilt_callees.py",
    "tools/scripts/gen_image_layout.py",
    "tools/scripts/dll_hash.py",
    "tools/scripts/dlladdr.py",
    "tools/test/unit_tests.ps1",
    "tools/test/headless_sim.ps1",
    "tools/test/selftest.ps1",
    "docs/ROADMAP_V2.md",
    "docs/VERIFICATION_REPORT.md",
    "docs/STATUS.md",
    "docs/deviations.md",
    "docs/ini_reference.md",
    "docs/modern_patch.ini.v1",
    "docs/modern_patch.ini.example",
    "docs/source_layout.md",
    "docs/crt_calls.md",
    "docs/excess_precision_audit.md",
    "docs/widescreen_spec.md",
    "docs/GITHUB_LAUNCH_CHECKLIST.md",
    "docs/img/render_1998_640x480.png",
    "docs/img/render_remaster_1440p.png",
    "docs/plans/headless_verification_plan.md",
    "docs/plans/recompilation_verification_plan.md",
]

FULL_DIRS = [
    ".github",
    "tests",
]

PUBLIC_GITIGNORE = """# Build outputs
/build/
*.o
*.d
*.a
*.exe
*.dll
*.debug

# User-supplied retail game files (NEVER commit)
/original/
/game/
*.zpr
*.smk
*.sav
*.f01
*.lyr

# Optional local toolchain
/tools/mingw32/

# Logs & caches
*.log
__pycache__/
*.pyc
.vscode/
.idea/
"""


def copy_file(rel: str, dst_root: str) -> None:
    src = os.path.join(ROOT, *rel.split("/"))
    if not os.path.isfile(src):
        raise FileNotFoundError(f"Expected source file missing: {rel}")
    dst = os.path.join(dst_root, *rel.split("/"))
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copy2(src, dst)


def copy_dir(rel: str, dst_root: str) -> int:
    src = os.path.join(ROOT, *rel.split("/"))
    if not os.path.isdir(src):
        raise FileNotFoundError(f"Expected source directory missing: {rel}")
    count = 0
    for dirpath, dirnames, filenames in os.walk(src):
        dirnames[:] = [d for d in dirnames if d != "__pycache__"]
        for fn in filenames:
            if fn.endswith(".pyc"):
                continue
            full = os.path.join(dirpath, fn)
            sub_rel = os.path.relpath(full, ROOT).replace("\\", "/")
            copy_file(sub_rel, dst_root)
            count += 1
    return count


def main() -> int:
    ap = argparse.ArgumentParser(description="Export clean public GitHub repository tree.")
    ap.add_argument("--out", required=True, help="Destination directory for clean public export")
    ap.add_argument("--init-git", action="store_true", help="Initialize a fresh clean git repo & initial commit")
    ap.add_argument("--force", action="store_true", help="Overwrite existing destination directory")
    args = ap.parse_args()

    out = os.path.abspath(args.out)
    if os.path.exists(out):
        if not args.force:
            print(f"ERROR: destination already exists: {out} (pass --force to replace)", file=sys.stderr)
            return 1
        shutil.rmtree(out)

    os.makedirs(out, exist_ok=True)

    total = 0
    for rel in ROOT_FILES:
        copy_file(rel, out)
        total += 1
    for rel in SRC_SUBDIRS_FULL + FULL_DIRS:
        total += copy_dir(rel, out)
    for rel in EXPLICIT_FILES:
        copy_file(rel, out)
        total += 1

    with open(os.path.join(out, ".gitignore"), "w", encoding="utf-8", newline="\n") as f:
        f.write(PUBLIC_GITIGNORE)
    total += 1

    # Scrub machine-specific absolute checkout paths in exported docs.
    for doc_rel in ("docs/VERIFICATION_REPORT.md", "docs/ini_reference.md", "docs/GITHUB_LAUNCH_CHECKLIST.md"):
        dp = os.path.join(out, *doc_rel.split("/"))
        if os.path.isfile(dp):
            txt = open(dp, "r", encoding="utf-8").read()
            txt = txt.replace("D:\\Projects\\Stratosphere-Remaster", "<repo>")
            txt = txt.replace("D:\\Projects\\GAME_RUN.lock", "<workspace>\\GAME_RUN.lock")
            with open(dp, "w", encoding="utf-8", newline="\n") as f:
                f.write(txt)

    print(f"Exported {total} clean files to {out}")

    hygiene_script = os.path.join(out, "tools", "scripts", "check_public_hygiene.py")
    rc = subprocess.call([sys.executable, hygiene_script, "--dir", out])
    if rc != 0:
        print("ERROR: Export failed hygiene check!", file=sys.stderr)
        return rc

    if args.init_git:
        subprocess.check_call(["git", "init", "-b", "main"], cwd=out)
        subprocess.check_call(["git", "add", "."], cwd=out)
        subprocess.check_call(
            [
                "git",
                "commit",
                "-m",
                "Initial public release: Stratosphere: Conquest of the Skies (1998) Build 1.0.0",
                "-m",
                "Clean zero-asset GPL-3.0-or-later publication (V1-V9 ALL GREEN).",
            ],
            cwd=out,
        )
        print("\nInitialized clean Git repository on branch 'main'.")
        print("Next steps (review before pushing):")
        print(f"  cd {out}")
        print("  git branch v1.0-parity")
        print('  git tag -a v1.0.0 -m "Build 1.0.0 — 100% Parity Release (V1-V9 GREEN)"')
        print("  git remote add origin https://github.com/rodebest/Stratosphere-Remaster.git")
        print("  git push -u origin main v1.0-parity")
        print("  git push origin v1.0.0")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
