#!/usr/bin/env python3
"""Print every .eo and .eot file under the given directories, one per line.

Eolian scans each include directory recursively for these two suffixes,
which is what the C# generator parses before it names anything.
"""
import os
import sys

found = set()
for top in sys.argv[1:]:
    for root, _, names in os.walk(top):
        for name in names:
            if name.endswith(('.eo', '.eot')):
                found.add(os.path.join(root, name))

print('\n'.join(sorted(found)))
