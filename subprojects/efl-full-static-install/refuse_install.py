#!/usr/bin/env python3
"""Fail the install of a full-static build that did not skip the subprojects."""

import sys

print("""
This full-static install did not use --skip-subprojects. The libraries it
bundles are inside libefl-one.a already, but this install also copied their
own headers, static libraries and .pc files to the prefix, where they can
shadow the development packages of the system.

Install with "meson install --skip-subprojects" instead, and remove what this
install copied: its list is in meson-logs/install-log.txt of the build
directory.
""")
sys.exit(1)
