#!/usr/bin/env python3
"""Check that doc/eolian/grammar.md still describes every eolian keyword.

The grammar reference is hand-written, so it drifts the moment someone adds a
keyword to the lexer and not to the document. This extracts the keyword
inventory from src/lib/eolian/eo_lexer.h -- the definition eolian itself
compiles against -- and asserts each keyword appears somewhere in the document.

A keyword counts as documented if the file mentions it in any of the spellings
the language uses: bare (`extends`), at-prefixed (`@nullable`), hash-prefixed
(`#version`), or as a type name inside a generic (`slice<T>`).

Usage: scripts/check-grammar-doc.py
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEXER = os.path.join(ROOT, 'src', 'lib', 'eolian', 'eo_lexer.h')
DOC = os.path.join(ROOT, 'doc', 'eolian', 'grammar.md')

# Keywords that are token machinery rather than language the user writes.
EXEMPT = {
    # every literal is covered by the "Literals" section as a group
}


def keywords():
    text = open(LEXER, encoding='utf-8').read()
    start = text.index('#define KEYWORDS')
    # the macro body runs until the first line that does not end in a backslash
    body = []
    for line in text[start:].split('\n'):
        body.append(line)
        if not line.rstrip().endswith('\\'):
            break
    body = '\n'.join(body)

    out = []
    for kind, name in re.findall(r'\b(KW|KWAT|KWH)\(([a-z_0-9]+)\)', body):
        prefix = {'KW': '', 'KWAT': '@', 'KWH': '#'}[kind]
        out.append((prefix, name))
    return out


def main():
    if not os.path.exists(DOC):
        sys.exit('%s does not exist' % DOC)

    doc = open(DOC, encoding='utf-8').read()

    missing = []
    total = 0
    for prefix, name in keywords():
        if name in EXEMPT:
            continue
        total += 1
        spellings = [prefix + name]
        if not prefix:
            # a type keyword may only ever appear as `slice<T>` or in a table cell
            spellings += ['`%s`' % name, '%s<' % name, '`%s<' % name]
        if not any(s in doc for s in spellings):
            missing.append(prefix + name)

    print('checked %d eolian keywords against %s'
          % (total, os.path.relpath(DOC, ROOT)))

    if missing:
        print('  %d keyword(s) the grammar document does not mention:' % len(missing))
        for kw in missing:
            print('       %s' % kw)
        return 1

    print('the grammar document mentions every keyword')
    return 0


if __name__ == '__main__':
    sys.exit(main())
