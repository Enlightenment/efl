#!/usr/bin/env python3
# Compiles a snippet that must not compile, and checks that it fails for the
# reason it is meant to: a static assertion whose message holds the expected
# text. A snippet that compiles, or fails for any other reason, fails the
# test. Only the diagnostic line itself counts: the compiler also prints the
# source line an error is on, and a generated line can hold the text of a
# static_assert that never fired next to an unrelated error.
#
# The snippet is compiled with the command the build uses for a reference
# source of the same test suite, read from compile_commands.json, so it sees
# the same generated headers and flags.
#
# usage: check.py BUILD_DIR REFERENCE_SOURCE SNIPPET EXPECTED_TEXT

import json
import os
import shlex
import subprocess
import sys

build_dir, reference, snippet, expected = sys.argv[1:5]

with open(os.path.join(build_dir, 'compile_commands.json')) as f:
    commands = json.load(f)

reference = os.path.realpath(reference)
entry = None
for c in commands:
    path = os.path.realpath(os.path.join(c['directory'], c['file']))
    if path == reference:
        entry = c
        break
if entry is None:
    sys.exit('no compile command for ' + reference)

args = entry['arguments'] if 'arguments' in entry else shlex.split(entry['command'])
out = []
skip = False
for a in args:
    if skip:
        skip = False
        continue
    if a in ('-o', '-MF', '-MQ', '-MT'):
        skip = True
        continue
    if a in ('-c', '-MD', '-MMD'):
        continue
    if os.path.realpath(os.path.join(entry['directory'], a)) == reference:
        continue
    out.append(a)
out += ['-fsyntax-only', '-fno-diagnostics-show-caret', os.path.realpath(snippet)]

r = subprocess.run(out, cwd=entry['directory'], stdout=subprocess.PIPE,
                   stderr=subprocess.STDOUT, universal_newlines=True)
if r.returncode == 0:
    sys.exit(snippet + ' compiled, it must not')
fired = [l for l in r.stdout.splitlines()
         if ('static assertion failed' in l or 'static_assert failed' in l)
         and expected in l]
if not fired:
    sys.stdout.write(r.stdout)
    sys.exit(snippet + ' failed without a static assertion saying: ' + expected)
print(snippet + ': refused as expected')
