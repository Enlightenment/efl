#!/usr/bin/env python3
"""Check what check_constructor_signatures.py lets through, and what it refuses."""
import os
import sys
import tempfile

import check_constructor_signatures as gate
from constructor_signature import Parameter

Signature = gate.Signature


def signature(parent_optional, *parameters):
    return Signature(parent_optional, [Parameter(*p) for p in parameters])


RECORDED = {
    'Plain': signature(True),
    'Thing': signature(False, ('a', 'int?', True), ('b', 'string', False)),
    'Names': Signature(False, [Parameter('a', None, None), Parameter('b', None, None)]),
}

# (what the class looks like now, whether the gate has to refuse it)
CASES = (
    ('the same', {**RECORDED}, None),
    ('an option added at the end', {**RECORDED,
        'Thing': signature(False, ('a', 'int?', True), ('b', 'string', False), ('c', 'int?', True))}, None),
    ('a parent that gained a default', {**RECORDED,
        'Thing': signature(True, ('a', 'int?', True), ('b', 'string', False))}, None),
    ('a required parameter that became optional', {**RECORDED,
        'Thing': signature(False, ('a', 'int?', True), ('b', 'string', True))}, None),
    ('names only: their types are not read', {**RECORDED,
        'Names': signature(False, ('a', 'int', False), ('b', 'string', True))}, None),
    ('a parent that lost its default', {**RECORDED, 'Plain': signature(False)}, 'Plain: the parent'),
    ('a type that changed', {**RECORDED,
        'Thing': signature(False, ('a', 'int', True), ('b', 'string', False))}, 'a was int?'),
    ('a default that was lost', {**RECORDED,
        'Thing': signature(False, ('a', 'int?', False), ('b', 'string', False))}, 'a lost its default'),
    ('an option inserted before', {**RECORDED,
        'Thing': signature(False, ('z', 'int?', True), ('a', 'int?', True), ('b', 'string', False))},
     'z now comes before a'),
    ('an option removed', {**RECORDED, 'Thing': signature(False, ('a', 'int?', True))}, 'b is gone'),
    ('a class without a constructor', {k: v for k, v in RECORDED.items() if k != 'Plain'},
     'Plain had a public constructor'),
)

for description, current, refusal in CASES:
    problems = gate.breaks(RECORDED, current)
    if refusal is None and problems:
        sys.exit('%s: refused: %s' % (description, problems))
    if refusal is not None and not any(refusal in problem for problem in problems):
        sys.exit('%s: expected a problem with %r, got %s' % (description, refusal, problems))

# what is written is what is read back
with tempfile.TemporaryDirectory() as directory:
    listing = os.path.join(directory, 'list.txt')
    with open(listing, 'w') as f:
        f.write(gate.HEADER)
        f.write('Plain parent=null\n')
        f.write('Thing a:int?= b:System.Collections.Generic.Dictionary<string,int>\n')
        f.write('Names a b\n')
    read = gate.recorded_signatures(listing)
    expected = {
        'Plain': signature(True),
        'Thing': signature(False, ('a', 'int?', True),
                           ('b', 'System.Collections.Generic.Dictionary<string,int>', False)),
        'Names': Signature(False, [Parameter('a', None, None), Parameter('b', None, None)]),
    }
    if read != expected:
        sys.exit('read %r, expected %r' % (read, expected))
