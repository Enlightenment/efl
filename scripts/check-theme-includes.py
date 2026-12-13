#!/usr/bin/env python3
"""Check that every theme source file reaches the theme that gets built.

The default theme is one edje group namespace assembled by `#include` from
`data/elementary/themes/default.edc`. A widget asks for its group by name at
runtime; when the group is not in the built theme the layout loads nothing,
draws nothing, and says so only through a return code almost no caller reads:

    theme_apply = An error occurred and no theme could be set for this widget

A file dropped from the include list therefore costs a widget its appearance
and costs nobody a build error. `edc/efl/separator.edc` was dropped by the
flat theme landing in March 2021 and stayed on disk, complete and compiling,
for four and a half years -- Efl.Ui.Separator drew nothing that whole time
and its test page showed an empty window.

This walks the includes from default.edc and reports any .edc under the theme
directory that nothing reaches.

Includes are read as text, not preprocessed: a line starting with #include
counts as reached wherever it sits, even inside a block comment or under
`#if 0`, and then keeps its target from being reported.

Usage: scripts/check-theme-includes.py   (from the top of the source tree)
"""

import os
import re
import sys

THEMES = os.path.join('data', 'elementary', 'themes')
ROOT = 'default.edc'

# Files that are deliberately not part of the default theme. Each one needs a
# reason, because the whole point of this check is that "not included" is
# indistinguishable from "forgotten" unless somebody writes down which it is.
KNOWN_ORPHANS = {
    # Groups for the Enlightenment window manager (e/sys/*), not for any EFL
    # widget. Nothing in this repository asks for them.
    'edc/sys.edc': 'e/sys/* groups, for the window manager rather than EFL',
}

INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


def reachable(start):
    """Every .edc reached from start, following #include."""
    seen = set()
    todo = [start]

    while todo:
        path = os.path.normpath(todo.pop())
        if path in seen:
            continue
        seen.add(path)
        try:
            text = open(path, errors='ignore').read()
        except OSError:
            # An include that does not resolve is edje_cc's problem, not ours;
            # it fails the build, which is the outcome this check is for.
            continue
        base = os.path.dirname(path)
        for m in INCLUDE.finditer(text):
            target = m.group(1)
            if target.endswith('.edc'):
                todo.append(os.path.join(base, target))

    return seen


def on_disk(where):
    found = set()
    for dirpath, _, names in os.walk(where):
        for name in names:
            if name.endswith('.edc'):
                found.add(os.path.normpath(os.path.join(dirpath, name)))
    return found


def main():
    if not os.path.isdir(THEMES):
        print('run this from the top of the tree', file=sys.stderr)
        return 2

    cwd = os.getcwd()
    os.chdir(THEMES)
    try:
        included = reachable(ROOT)
        present = on_disk('.')
    finally:
        os.chdir(cwd)

    orphans = sorted(present - included)

    unexpected = [o for o in orphans if o not in KNOWN_ORPHANS]
    accounted = [o for o in orphans if o in KNOWN_ORPHANS]
    # An allowlist entry that no longer names an orphan is stale: either the
    # file came back into the theme or it went away.
    stale = sorted(set(KNOWN_ORPHANS) - set(orphans))

    print('%d theme sources, %d reached from %s' %
          (len(present), len(included), ROOT))
    for o in accounted:
        print('  known orphan  %-28s %s' % (o, KNOWN_ORPHANS[o]))

    if unexpected:
        print('  %d never included, so nothing they define is in the theme:'
              % len(unexpected))
        for o in unexpected:
            print('       %s' % o)
        print('  add the #include to %s/%s, or record it in KNOWN_ORPHANS '
              'with a reason.' % (THEMES, ROOT))
    if stale:
        print('  %d KNOWN_ORPHANS entries that are not orphans any more:'
              % len(stale))
        for o in stale:
            print('       %s' % o)

    if unexpected or stale:
        return 1

    print('every theme source reaches the built theme')
    return 0


if __name__ == '__main__':
    sys.exit(main())
