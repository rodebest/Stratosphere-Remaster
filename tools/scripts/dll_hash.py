#!/usr/bin/env python3
"""Hash the code and data sections of build/dinput.dll, to show that a change did not alter
the machine code (renames, comments, type clean-ups). Gate "same machine code" of
docs/HANDOFF.md section 6.

  python tools/scripts/dll_hash.py            print the hashes of .text, .rdata and .data
  python tools/scripts/dll_hash.py --save     remember them in build/dll_hash.json
  python tools/scripts/dll_hash.py --compare  compare with the saved ones; prints one line
                                              "identical" (exit 0) or "different: <sections>" (exit 1)

  ... --lane NAME                             last argument: use build/NAME/dinput.dll, its sources
                                              build/NAME/src and build/NAME/dll_hash.json (a lane
                                              build: build.ps1 -OutDir build/NAME -SrcDir build/NAME/src)

How to use it: run build.ps1, then --save, then edit, then build.ps1 again, then --compare.
--save refuses (exit 2) when a file under src/ is newer than the DLL: the DLL would not be
the "before" state. Only section contents are hashed, not headers or debug data, so the link
time stamp does not matter.
"""
import hashlib
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DLL = ROOT / 'build' / 'dinput.dll'
SAVED = ROOT / 'build' / 'dll_hash.json'
SRC = ROOT / 'src'
SECTIONS = ('.text', '.rdata', '.data')


def section_hashes(path):
    data = path.read_bytes()
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    if data[pe:pe + 4] != b'PE\0\0':
        sys.exit('%s is not a PE file' % path)
    nsec, = struct.unpack_from('<H', data, pe + 6)
    optsize, = struct.unpack_from('<H', data, pe + 20)
    table = pe + 24 + optsize
    out = {}
    for i in range(nsec):
        off = table + 40 * i
        name = data[off:off + 8].rstrip(b'\0').decode('ascii', 'replace')
        vsize, _va, rawsize, rawptr = struct.unpack_from('<IIII', data, off + 8)
        if name in SECTIONS:
            size = min(vsize, rawsize) if vsize else rawsize
            out[name] = {'size': size, 'sha256': hashlib.sha256(data[rawptr:rawptr + size]).hexdigest()}
    missing = [s for s in SECTIONS if s not in out]
    if missing:
        sys.exit('%s has no section %s' % (path, ', '.join(missing)))
    return out


def newer_sources():
    t = DLL.stat().st_mtime
    return [str(p.relative_to(ROOT)) for p in SRC.rglob('*')
            if p.suffix in ('.cpp', '.h', '.inc') and p.stat().st_mtime > t]


def main():
    global DLL, SAVED, SRC
    args = sys.argv[1:]
    if len(args) >= 2 and args[-2] == '--lane':
        lane = ROOT / 'build' / args[-1]
        DLL, SAVED, SRC = lane / 'dinput.dll', lane / 'dll_hash.json', lane / 'src'
        args = args[:-2]
    arg = args[0] if args else ''
    if arg not in ('', '--save', '--compare') or len(args) > 1:
        sys.exit(__doc__)
    if not DLL.is_file():
        sys.exit('no %s: run build.ps1 first' % DLL)
    now = section_hashes(DLL)
    if arg == '--save':
        stale = newer_sources()
        if stale:
            print('NOT saved: %d file(s) under %s are newer than %s (first: %s).'
                  % (len(stale), SRC.relative_to(ROOT).as_posix() + '/', DLL.relative_to(ROOT).as_posix(), stale[0]))
            print('Run build.ps1 first, then --save, then edit.')
            sys.exit(2)
        SAVED.write_text(json.dumps(now, indent=1), encoding='utf-8')
        print('saved: ' + ', '.join('%s %s' % (s, now[s]['sha256'][:12]) for s in SECTIONS))
        return
    if arg == '--compare':
        if not SAVED.is_file():
            sys.exit('no %s: run --save before the edit' % SAVED)
        old = json.loads(SAVED.read_text(encoding='utf-8'))
        diff = [s for s in SECTIONS if old.get(s) != now[s]]
        if diff:
            print('different: ' + ', '.join('%s (%d -> %d bytes)' % (s, old.get(s, {}).get('size', 0), now[s]['size'])
                                             for s in diff))
            sys.exit(1)
        print('identical')
        return
    for s in SECTIONS:
        print('%-7s %8d bytes  %s' % (s, now[s]['size'], now[s]['sha256']))


if __name__ == '__main__':
    main()
