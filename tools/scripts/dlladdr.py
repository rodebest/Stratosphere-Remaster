#!/usr/bin/env python3
"""Resolve "dll+offset" addresses of strat_re.log to function, file and line.

The shipped dinput.dll carries no debug info (review 2026-11-09, 3.5); build.ps1 keeps it
in build/dinput.dll.debug (copied to game/ too). This script feeds that file to addr2line.

  python tools/scripts/dlladdr.py dll+1a2b3 4f00            offsets (hex, with or without "dll+")
  python tools/scripts/dlladdr.py game/strat_re.log         every dll+offset in a log, in order
  python tools/scripts/dlladdr.py --debug-file X dll+1a2b3  another debug file

The debug file must come from the same build as the DLL that wrote the log: build.ps1
writes both, so resolve a crash log before the next build (or keep the .debug file).
"""
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
BIN = os.path.join(ROOT, 'tools', 'mingw32', 'bin')


def image_base(path):
    out = subprocess.run([os.path.join(BIN, 'objdump.exe'), '-p', path], capture_output=True, text=True).stdout
    m = re.search(r'^ImageBase\s+([0-9a-fA-F]+)', out, re.M)
    if not m:
        sys.exit('no ImageBase in ' + path)
    return int(m.group(1), 16)


def main():
    args = sys.argv[1:]
    dbg = os.path.join(ROOT, 'build', 'dinput.dll.debug')
    if args[:1] == ['--debug-file']:
        dbg, args = args[1], args[2:]
    if not args:
        sys.exit(__doc__)
    if not os.path.exists(dbg):
        sys.exit(dbg + ' is missing: run build.ps1')
    offs = []
    for a in args:
        if os.path.isfile(a):
            with open(a, encoding='utf-8', errors='replace') as f:
                for m in re.finditer(r'\bdll\+([0-9a-fA-F]+)', f.read()):
                    if int(m.group(1), 16) not in offs:
                        offs.append(int(m.group(1), 16))
        else:
            offs.append(int(a.lower().replace('dll+', ''), 16))
    if not offs:
        print('no dll+offset found')
        return 0
    base = image_base(dbg)
    r = subprocess.run([os.path.join(BIN, 'addr2line.exe'), '-f', '-C', '-i', '-a', '-e', dbg] +
                       ['0x%x' % (base + o) for o in offs], capture_output=True, text=True)
    cur = None
    for line in r.stdout.splitlines():
        if line.startswith('0x'):
            cur = int(line, 16) - base
            print('dll+%x' % cur)
        else:
            print('    ' + line.replace(ROOT.replace(os.sep, '/') + '/', '').replace(ROOT + os.sep, ''))
    sys.stderr.write(r.stderr)
    return r.returncode


if __name__ == '__main__':
    sys.exit(main())
