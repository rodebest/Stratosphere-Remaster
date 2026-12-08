"""Generator for src/core/rebuilt_callees.h (TASKS.md Milestones 127b and 127f).

In the standalone build (build.ps1 -Standalone, compiled with -DSTRAT_STANDALONE) every
RE_FUNC(type, 0x...) address resolves through a name that this header provides:
  - a VA with an RE_REPLACE(_SIG) hook -> extern "C" void *const strat_re_callee_<va>, defined by
    the hook's own file (RE_FN_PTR_DEF_ in src/core/re.h) as (void *)&<canonical name>;
  - another spelling of a hooked VA (0x403f60 for 0x00403f60) -> a #define to the hooked name;
  - a VA with no RE_REPLACE hook (a wrap, or a function not rebuilt) -> a #define that yields the
    raw 1998 address, so the build still compiles. Those are the M127d buckets: --list-raw.

Scan rules: a hook is a line at column 0 that starts with RE_REPLACE( / RE_REPLACE_SIG( / RE_WRAP*(;
its first argument is the VA as written, the second (REPLACE) the canonical name. A callee site is an
RE_FUNC( token anywhere in src/ except src/core/re.h; its arguments are split paren-aware after
// and /* */ comments are stripped (// first) and backslash continuations are joined. A second
argument that is not a hex literal is a dynamic site and must use RE_FN_VAR instead.

M127d/Q38 (RE_NOTES session 297): RE_FUNC sites are collected as the STANDALONE build sees them.
A per-line walk over the comment-stripped text evaluates only conditionals whose condition is
exactly about STRAT_STANDALONE (#ifdef STRAT_STANDALONE -> first branch active, #ifndef ->
inactive); every other conditional (#if EXPR, #ifdef of another macro, #elif) passes through:
both of its branches stay visible, so no site can be silently dropped over an expression the
generator does not understand. Hooks (RE_REPLACE/RE_WRAP) are still collected preprocessor-blind,
so the extern-pointer section of the header never changes because of this.

Usage:
  python tools/scripts/gen_rebuilt_callees.py              write the header
  python tools/scripts/gen_rebuilt_callees.py --check      exit 1 when the header on disk is stale
  python tools/scripts/gen_rebuilt_callees.py --list-raw   callee VAs without an RE_REPLACE hook,
                                                           every caller file:line, count last
  ... --src DIR (first argument)                           use another source tree (a snapshot)

127g point 4 (asm lift stopgap): a VA listed as `lifted` in src/standalone/lifted.tsv (written by
tools/scripts/lift_asm.py) has its ORIGINAL machine code in src/standalone/lifted_code.cpp, which
defines strat_re_callee_0x<8hex>. Such a VA gets an extern too (section "lifted"), never a raw
macro; other spellings of it become aliases. gen_data.py then patches data slots holding it.
"""
import collections
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
SRC = os.path.join(ROOT, 'src')
OUT = os.path.join(SRC, 'core', 'rebuilt_callees.h')

RE_REG = re.compile(r'^RE_(REPLACE|REPLACE_SIG|WRAP|WRAP_ENV|WRAP_SIG)\s*\(', re.M)
RE_FUNC_RE = re.compile(r'\bRE_FUNC\s*\(')
HEX = re.compile(r'^0[xX][0-9a-fA-F]+$')
DIRECTIVE = re.compile(r'^[ \t]*#[ \t]*(if|ifdef|ifndef|else|elif|endif)\b')


def standalone_visible(txt):
    """M127d/Q38: per-line map (0-based index into txt.split('\\n')) of whether the
    -DSTRAT_STANDALONE build compiles that line. Only conditionals about the macro
    STRAT_STANDALONE are evaluated; any other conditional passes through with BOTH
    branches visible, so an RE_FUNC site is dropped only if it provably does not
    compile into the standalone object. txt must be strip_comments() output (its
    newlines match raw lines except where a backslash continuation joined two; no
    RE_FUNC call in src/ spans a conditional boundary)."""
    cur = True
    stack = []  # per open conditional: (visibility outside it, 'sa' or 'pass', branch-taken)
    vis = []
    for ln in txt.split('\n'):
        vis.append(cur)
        m = DIRECTIVE.match(ln)
        if not m:
            continue
        kw, rest = m.group(1), ln[m.end():].strip()
        if kw in ('if', 'ifdef', 'ifndef'):
            if kw == 'ifdef' and rest == 'STRAT_STANDALONE':
                stack.append((cur, 'sa', True))
                cur = cur and True
            elif kw == 'ifndef' and rest == 'STRAT_STANDALONE':
                stack.append((cur, 'sa', False))
                cur = cur and False
            else:
                stack.append((cur, 'pass', False))  # not evaluable: pass through
        elif kw in ('else', 'elif'):
            if not stack:
                continue
            parent, kind, taken = stack[-1]
            if kind == 'sa':
                if kw == 'elif':
                    stack[-1] = (parent, 'pass', True)
                    cur = parent          # unknown #elif: pass through
                elif taken:
                    cur = False           # #else of the active STRAT_STANDALONE branch
                else:
                    cur = parent          # #else of an inactive one: this branch is live
                    stack[-1] = (parent, kind, True)
            else:
                cur = parent
        elif kw == 'endif':
            if stack:
                cur = stack[-1][0]
                stack.pop()
    return vis


def strip_comments(s):
    # // first: a '/*' inside a // comment would otherwise open a phantom block and eat real
    # code (measured on 2026-11-14: 123 hook lines lost when the order is reversed).
    out = []
    for line in s.split('\n'):
        i = line.find('//')
        out.append(line[:i] if i >= 0 else line)
    s = re.sub(r'/\*.*?\*/', ' ', '\n'.join(out), flags=re.S)
    return re.sub(r'\\\r?\n', ' ', s)


def split_top(args):
    out, depth, cur = [], 0, []
    for ch in args:
        if ch in '([{':
            depth += 1
            cur.append(ch)
        elif ch in ')]}':
            depth -= 1
            cur.append(ch)
        elif ch == ',' and depth == 0:
            out.append(''.join(cur).strip())
            cur = []
        else:
            cur.append(ch)
    if cur:
        out.append(''.join(cur).strip())
    return out


def matching(s, i):
    depth = 0
    while i < len(s):
        if s[i] == '(':
            depth += 1
        elif s[i] == ')':
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def load_lifted():
    """VAs of the `lifted` rows of <SRC>/standalone/lifted.tsv (empty set when absent)."""
    p = os.path.join(SRC, 'standalone', 'lifted.tsv')
    out = set()
    if os.path.exists(p):
        for line in open(p, encoding='utf-8'):
            f = line.rstrip('\n').split('\t')
            if f[0] == 'lifted':
                out.add(int(f[1], 16))
    return out


def scan():
    hooks, wrapped, sites, bad = [], [], [], []
    for dirpath, dirs, files in os.walk(SRC):
        dirs.sort()
        for fn in sorted(files):
            if not fn.endswith(('.cpp', '.c', '.h')):
                continue
            p = os.path.join(dirpath, fn)
            rel = os.path.relpath(p, SRC).replace('\\', '/')
            if rel in ('core/rebuilt_callees.h', 'standalone/lifted_code.cpp'):
                continue
            txt = strip_comments(open(p, encoding='utf-8', errors='replace').read())
            for m in RE_REG.finditer(txt):
                kind = m.group(1)
                op = txt.index('(', m.start())
                cl = matching(txt, op)
                parts = split_top(txt[op + 1:cl]) if cl > 0 else []
                if kind == 'WRAP_ENV':   # RE_WRAP_ENV(env, addr, fn, orig, len, src)
                    parts = parts[1:]
                if len(parts) < 2:
                    bad.append((rel, 'registration args<2: ' + txt[op:op + 60]))
                    continue
                sp = parts[0].strip()
                if not HEX.match(sp):
                    bad.append((rel, 'registration VA not hex: ' + sp))
                    continue
                if kind.startswith('WRAP'):
                    nm = parts[2].strip() if len(parts) > 2 else '?'
                    wrapped.append((int(sp, 16), sp, nm, rel, kind))
                else:
                    hooks.append((int(sp, 16), sp, parts[1].strip(), rel, kind))
            if rel == 'core/re.h':
                continue   # defines RE_FUNC; its own text is not a call site
            vis = standalone_visible(txt)
            for m in RE_FUNC_RE.finditer(txt):
                line = txt[:m.start()].count('\n') + 1
                if line <= len(vis) and not vis[line - 1]:
                    continue   # M127d/Q38: not compiled into the standalone build
                cl = matching(txt, m.end() - 1)
                if cl < 0:
                    bad.append((rel, 'RE_FUNC unclosed'))
                    continue
                parts = split_top(txt[m.end():cl])
                if len(parts) < 2:
                    bad.append((rel, 'RE_FUNC args=%d at line %d' % (len(parts), line)))
                    continue
                sp = parts[1].strip()
                sites.append((int(sp, 16) if HEX.match(sp) else None, sp, rel, line))
    return hooks, wrapped, sites, bad


def build():
    hooks, wrapped, sites, bad = scan()
    hook_by_va, dups = {}, []
    for va, sp, nm, rel, kind in hooks:
        if va in hook_by_va:
            dups.append('duplicate hook VA %08x: %s vs %s' % (va, hook_by_va[va][1], nm))
        hook_by_va[va] = (sp, nm, rel)
    wrap_by_va = {va: (sp, nm, rel) for va, sp, nm, rel, kind in wrapped}

    spellings = collections.defaultdict(set)
    callers = collections.defaultdict(list)
    dynamic = []
    for va, sp, rel, line in sites:
        if va is None:
            dynamic.append((rel, line, sp))
            continue
        spellings[va].add(sp)
        callers[va].append('src/%s:%d' % (rel, line))

    lifted = load_lifted() - set(hook_by_va)
    alias_lines, raw = [], []
    for va in sorted(spellings):
        if va in hook_by_va or va in lifted:
            regsp = hook_by_va[va][0] if va in hook_by_va else '0x%08x' % va
            for sp in sorted(spellings[va]):
                if sp != regsp:
                    alias_lines.append((sp, regsp))
        else:
            for sp in sorted(spellings[va]):
                raw.append((va, sp))
    wrapped_callees = sorted((set(spellings) & set(wrap_by_va)) - lifted)
    raw_plain = [(va, sp) for va, sp in raw if va not in wrap_by_va]
    raw_vas = sorted({va for va, sp in raw})

    L = []
    A = L.append
    A('/* src/core/rebuilt_callees.h - GENERATED, do not edit by hand.')
    A(' * M127b: in the standalone build (build.ps1 -Standalone, compiled with -DSTRAT_STANDALONE)')
    A(' * every RE_FUNC(type, 0x...) address resolves through a name defined here:')
    A(' *   - a VA that has an RE_REPLACE(_SIG) hook   -> extern "C" void *const strat_re_callee_<va>,')
    A(' *     defined by the hook\'s own file (RE_FN_PTR_DEF_ in src/core/re.h) as (void *)&<canonical name>;')
    A(' *     so the call binds to the rebuilt function, and an unbuilt hook is a LINK error, not a')
    A(' *     jump into unrelated code (docs/standalone_link.md bucket 2).')
    A(' *   - a VA with no hook (that function is not rebuilt yet) -> a macro yielding the raw address,')
    A(' *     so the standalone build still compiles; those VAs are the M127d buckets.')
    A(' *')
    A(' * Regenerate: python tools/scripts/gen_rebuilt_callees.py   (scan rules: its docstring;')
    A(' * --check is run by build.ps1 -Standalone, --list-raw lists the raw-address callees).')
    A(' * Counts: %d RE_REPLACE(_SIG) hooks, %d RE_WRAP (deliberately not resolved, M127c),'
      % (len(hooks), len(wrapped)))
    A(' * %d distinct RE_FUNC callee VAs (%d hooked, %d not rebuilt), %d spelling aliases.'
      % (len(spellings), len(set(spellings) & set(hook_by_va)),
         len(set(spellings) - set(hook_by_va)), len(alias_lines)))
    A(' */')
    A('#pragma once')
    A('#ifdef STRAT_STANDALONE')
    A('#include <stdint.h>')
    A('')
    A('#ifdef __cplusplus')
    A('extern "C" {')
    A('#endif')
    for va in sorted(hook_by_va):
        sp, nm, rel = hook_by_va[va]
        A('/* %s  <- src/%s */' % (nm, rel))
        A('extern void *const strat_re_callee_%s;' % sp)
    if lifted:
        A('/* 127g point 4: ORIGINAL 1998 machine code copied into src/standalone/lifted_code.cpp')
        A('   (tools/scripts/lift_asm.py, rows `lifted` of src/standalone/lifted.tsv): %d entries */'
          % len(lifted))
        for va in sorted(lifted):
            A('extern void *const strat_re_callee_0x%08x;  /* lifted */' % va)
    A('#ifdef __cplusplus')
    A('}')
    A('#endif')
    A('')
    A('/* alternate spellings of a hooked VA (call sites write 0x403f60 for 0x00403f60) */')
    for sp, regsp in alias_lines:
        A('#define strat_re_callee_%s strat_re_callee_%s' % (sp, regsp))
    A('')
    A('/* RE_WRAP originals: the wrapper is not built into the standalone image (M127c), so these')
    A('   addresses stay raw - they are original entry points the exe no longer contains. */')
    for va in wrapped_callees:
        sp, nm, rel = wrap_by_va[va]
        A('#define strat_re_callee_%s ((void *)(uintptr_t)0x%08x)  /* RE_WRAP %s, src/%s */' % (sp, va, nm, rel))
    A('')
    A('/* callee VAs with no RE_REPLACE hook: not rebuilt yet (M127d/127e buckets) */')
    for va, sp in raw_plain:
        A('#define strat_re_callee_%s ((void *)(uintptr_t)0x%08x)' % (sp, va))
    A('')
    A('#endif  /* STRAT_STANDALONE */')
    A('')
    info = dict(hooks=hooks, wrapped=wrapped, sites=sites, bad=bad, dups=dups, dynamic=dynamic,
                raw_vas=raw_vas, callers=callers, wrap_by_va=wrap_by_va, lifted=lifted)
    return '\n'.join(L), info


def main(argv):
    global SRC, OUT
    argv = list(argv)
    if len(argv) > 2 and argv[1] == '--src':
        SRC = os.path.abspath(argv[2])
        OUT = os.path.join(SRC, 'core', 'rebuilt_callees.h')
        del argv[1:3]
    mode = argv[1] if len(argv) > 1 else 'write'
    if mode not in ('write', '--check', '--list-raw'):
        print(__doc__)
        return 2
    text, info = build()
    problems = info['bad'] + [(None, d) for d in info['dups']]
    for rel, msg in problems:
        print('PROBLEM %s: %s' % (rel or '', msg))
    for rel, line, sp in info['dynamic']:
        print('PROBLEM src/%s:%d: dynamic RE_FUNC address %s (use RE_FN_VAR)' % (rel, line, sp[:70]))
    if problems or info['dynamic']:
        return 1
    if mode == '--list-raw':
        lifted = info['lifted']
        for va in info['raw_vas']:
            tag = '  (RE_WRAP %s)' % info['wrap_by_va'][va][1] if va in info['wrap_by_va'] else ''
            cs = info['callers'][va]
            print('0x%08x  x%-3d %s%s' % (va, len(cs), ', '.join(cs), tag))
        for va in sorted(set(info['callers']) & lifted):
            cs = info['callers'][va]
            print('0x%08x  x%-3d %s  (lifted)' % (va, len(cs), ', '.join(cs)))
        print('%d callee VAs without an RE_REPLACE hook (raw address), %d more bound to lifted '
              '1998 code (src/standalone/lifted.tsv)'
              % (len(info['raw_vas']), len(set(info['callers']) & lifted)))
        return 0
    old = open(OUT, encoding='utf-8').read() if os.path.exists(OUT) else None
    if mode == '--check':
        if old != text:
            print('STALE: src/core/rebuilt_callees.h differs from what gen_rebuilt_callees.py writes')
            return 1
        print('rebuilt_callees.h up to date: %d hooks, %d raw-address callees'
              % (len(info['hooks']), len(info['raw_vas'])))
        return 0
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    print('wrote src/core/rebuilt_callees.h: %d hooks, %d wraps, %d RE_FUNC sites, %d raw-address callees'
          % (len(info['hooks']), len(info['wrapped']), len(info['sites']), len(info['raw_vas'])))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
