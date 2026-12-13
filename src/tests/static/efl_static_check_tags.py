#!/usr/bin/env python3
"""Check how efl_static_check.py reads the tags of a gaps file."""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import efl_static_check

GAPS = """\
[x11] needed:libX11.so.*
needed:libz.so.*
[gl] ?needed:libEGL.so.*
[x11,glib] ?needed:libXext.so.*
"""


def problems(events, tags):
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, 'gaps.txt')
        with open(path, 'w') as f:
            f.write(GAPS)
        gaps = efl_static_check.read_gaps(path, tags)
    return efl_static_check.compare_events(events, gaps, '/usr', False)


class GapsTags(unittest.TestCase):
    def test_tagged_line_is_ignored_without_its_tag(self):
        self.assertEqual(problems(['needed:libz.so.1'], []), [])

    def test_active_tagged_line_is_strict(self):
        self.assertEqual(problems(['needed:libz.so.1'], ['x11']),
                         ['stale gap, remove it: needed:libX11.so.*'])

    def test_active_tagged_line_matches(self):
        self.assertEqual(problems(['needed:libz.so.1',
                                   'needed:libX11.so.6'], ['x11']), [])

    def test_untagged_event_of_inactive_tag_is_unexpected(self):
        self.assertEqual(problems(['needed:libz.so.1', 'needed:libX11.so.6'], []),
                         ['unexpected: needed:libX11.so.6'])

    def test_optional_tagged_line_is_never_stale(self):
        self.assertEqual(problems(['needed:libz.so.1'], ['gl']), [])

    def test_any_tag_of_a_list_activates_line(self):
        self.assertEqual(problems(['needed:libz.so.1', 'needed:libXext.so.6'],
                                  ['glib']), [])
        self.assertEqual(problems(['needed:libz.so.1', 'needed:libXext.so.6'], []),
                         ['unexpected: needed:libXext.so.6'])

    def test_other_tag_does_not_activate_line(self):
        self.assertEqual(problems(['needed:libz.so.1', 'needed:libEGL.so.1'],
                                  ['x11']),
                         ['unexpected: needed:libEGL.so.1',
                          'stale gap, remove it: needed:libX11.so.*'])


if __name__ == '__main__':
    unittest.main()
