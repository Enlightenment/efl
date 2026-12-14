#!/usr/bin/env python3
"""Fail when a full-static build still defines or installs a helper program.

A full-static program ships as one binary, so the helper programs that a
normal build installs next to it are not built. This test reads the meson
introspection of the build, not the file system: a stale binary left in an
old build directory does not count, a target that is still defined does.
"""

import argparse
import json
import os
import sys


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--build-root', required=True)
    ap.add_argument('--name', nargs='+', default=[])
    ap.add_argument('--installed-suffix', nargs='+', default=[])
    args = ap.parse_args()

    info = os.path.join(args.build_root, 'meson-info')
    with open(os.path.join(info, 'intro-targets.json')) as f:
        targets = json.load(f)
    with open(os.path.join(info, 'intro-installed.json')) as f:
        installed = json.load(f)

    problems = []
    for target in targets:
        if target['name'] in args.name:
            problems.append('target %s is defined' % target['name'])
    for destination in installed.values():
        for suffix in args.installed_suffix:
            if destination.endswith(suffix):
                problems.append('%s is installed' % destination)

    for problem in problems:
        print(problem)
    if problems:
        return 1
    print('ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
