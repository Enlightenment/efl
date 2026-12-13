#!/usr/bin/env python3
"""Fail when the full-static archive lacks a symbol of a bundled library.

The third party libraries the build compiles from source are folded into
libefl-one.a. A library that came back from the system instead leaves its
symbols undefined in the archive, which this test reports.
"""

import argparse
import subprocess
import sys


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--nm', required=True)
    ap.add_argument('archive')
    ap.add_argument('symbols', nargs='+')
    args = ap.parse_args()

    out = subprocess.run([args.nm, '-g', '--defined-only', '--format=posix',
                          args.archive], capture_output=True, text=True)
    if out.returncode != 0:
        sys.exit('%s failed on %s: %s' % (args.nm, args.archive, out.stderr.strip()))

    defined = set()
    for line in out.stdout.splitlines():
        fields = line.split()
        #an archive member header ("member.o:") has no type column
        if len(fields) >= 2 and not line.endswith(':'):
            defined.add(fields[0])

    missing = [s for s in args.symbols if s not in defined]
    for symbol in missing:
        print('%s is not defined in %s' % (symbol, args.archive))
    return 1 if missing else 0


if __name__ == '__main__':
    sys.exit(main())
