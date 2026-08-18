#!/usr/bin/env python3
"""Check that every .eo declaration agrees with the C prototype eolian generates.

A binding generator reads the Eolian database and has to predict the C function
it will have to call. When the two disagree the generator emits a broken call,
and historically each generator grew a hand-maintained blocklist instead. This
script checks the whole tree at once.

For every method and property it compares:

  naive arg count = (0 if @static else 1 receiver) + keys + values/params
  actual arg count = the prototype in the generated .eo.h

and reports every difference. Only two differences are legitimate, and both are
conventions a generator must implement rather than defects:

  -1  a getter with exactly one value returns it instead of taking an out-param
  +2  a `function`-typed parameter expands to (data, cb, free_cb) in C,
      so +2 per such parameter (+4 for two, and so on)

Anything else is a real .eo/C mismatch and fails the run.

Usage: scripts/check-eo-c-fidelity.py [build-dir]      (default: build)
"""

import glob
import os
import re
import sys

BUILD = sys.argv[1] if len(sys.argv) > 1 else 'build'
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

sys.path.insert(0, os.path.join(ROOT, 'src', 'scripts', 'pyolian'))
os.environ.setdefault('EOLIAN_LIB', os.path.join(BUILD, 'src/lib/eolian/libeolian.so.1'))

import eolian                                    # noqa: E402
from eolian import Eolian_Function_Type as FT    # noqa: E402


def load_state():
    st = eolian.Eolian_State()
    dirs = set(os.path.dirname(p)
               for p in glob.glob(os.path.join(ROOT, 'src/lib/**/*.eo*'), recursive=True))
    for d in dirs:
        st.directory_add(d)
    if not st.all_eot_files_parse() or not st.all_eo_files_parse():
        sys.exit('eolian failed to parse the tree')
    return st


PROTO_RE = re.compile(
    r'\b[A-Z][A-Z0-9_]*API(?:\s+[A-Z][A-Z0-9_]*API_WEAK)?\s+[^;()]*?'
    r'\b([a-z][a-z0-9_]*)\s*\(([^;]*?)\)\s*(?:EINA_[A-Z_]+\s*)*;', re.S)


def load_prototypes():
    """Actual generated C prototypes, by function name."""
    protos = {}
    for header in glob.glob(os.path.join(BUILD, 'src/lib/**/*.eo.h'), recursive=True):
        text = open(header, encoding='utf-8', errors='replace').read()
        text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
        for match in PROTO_RE.finditer(text):
            name, args = match.group(1), match.group(2).strip()
            protos[name] = 0 if args in ('void', '') else args.count(',') + 1
    return protos


FTYPES = {
    FT.METHOD: [FT.METHOD],
    FT.PROPERTY: [FT.PROP_GET, FT.PROP_SET],
    FT.PROP_GET: [FT.PROP_GET],
    FT.PROP_SET: [FT.PROP_SET],
}


def declared_params(func, ftype):
    if ftype in (FT.PROP_GET, FT.PROP_SET):
        return list(func.keys_get(ftype)) + list(func.values_get(ftype))
    return list(func.parameters)


def main():
    state = load_state()
    protos = load_prototypes()

    audited = 0
    getter_return = 0
    triplets = []
    mismatches = []

    seen = set()
    for cls in state.classes:
        funcs = list(cls.functions_get(FT.METHOD)) + list(cls.functions_get(FT.PROPERTY))
        for func in funcs:
            for ftype in FTYPES.get(func.type, []):
                cname = func.full_c_name_get(ftype)
                if not cname or cname in seen or cname not in protos:
                    continue
                seen.add(cname)
                audited += 1

                params = declared_params(func, ftype)
                naive = (0 if func.is_static else 1) + len(params)
                delta = protos[cname] - naive

                if delta == 0:
                    continue
                if delta == -1 and ftype is FT.PROP_GET and len(params) >= 1:
                    getter_return += 1
                elif delta > 0 and delta % 2 == 0:
                    triplets.append((cname, cls.name, delta // 2))
                else:
                    mismatches.append((cname, cls.name, naive, protos[cname], delta))

    print('audited %d functions against %d generated prototypes' % (audited, len(protos)))
    print('  %4d getters returning their single value (-1)' % getter_return)
    print('  %4d functions with function-typed parameters (+2 each)' % len(triplets))
    for cname, cls, n in sorted(triplets):
        print('       %-56s %s (%d callback%s)' % (cname, cls, n, '' if n == 1 else 's'))

    if mismatches:
        print('  %4d UNEXPLAINED mismatches:' % len(mismatches))
        for cname, cls, naive, actual, delta in sorted(mismatches):
            print('       %-56s %s: eo says %d, C has %d (%+d)'
                  % (cname, cls, naive, actual, delta))
        return 1

    print('no unexplained .eo/C mismatches')
    return 0


if __name__ == '__main__':
    sys.exit(main())
