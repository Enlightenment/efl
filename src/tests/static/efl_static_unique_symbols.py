#!/usr/bin/env python3
"""Fail when the full-static archive defines a global symbol twice.

The modules of an EFL instance are linked in one archive, so two modules
that export the same name end up fighting for it. The symbols below are
compiled in several library parts on purpose (the archive takes the first
definition) and are the only duplicates accepted.
"""

import argparse
import subprocess
import sys

KNOWN_DUPLICATES = frozenset("""
_draw_log_dom efl_draw_alpha_func_get efl_draw_argb_premul
efl_draw_argb_unpremul efl_draw_convert_func_get efl_draw_func_argb_mix3_get
efl_draw_func_mask_span_get efl_draw_func_solid_span_get efl_draw_func_span_get
efl_draw_generate_gradient_color_table efl_draw_init efl_draw_neon_init
etc2_rgb8_block_pack etc2_rgba8_block_pack func_for_mode
func_for_mode_argb_mix3 func_for_mode_mask func_for_mode_solid
rg_etc1_optimizer_init rg_etc1_pack_block rg_etc1_pack_block_init
rg_etc1_unpack_block rg_etc2_rgb8_decode_block rg_etc2_rgba8_decode_block
""".split())

#nm types of a strong definition in a code, data, bss or common section
DEFINITIONS = frozenset('TDBRCSAG')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--nm', required=True)
    ap.add_argument('archive')
    args = ap.parse_args()

    out = subprocess.run([args.nm, '-g', '--defined-only', '--format=posix',
                          args.archive], capture_output=True, text=True)
    if out.returncode != 0:
        sys.exit('%s failed on %s: %s' % (args.nm, args.archive, out.stderr.strip()))

    counts = {}
    for line in out.stdout.splitlines():
        fields = line.split()
        if len(fields) >= 3 and fields[1] in DEFINITIONS:
            counts[fields[0]] = counts.get(fields[0], 0) + 1

    duplicates = sorted(name for name, count in counts.items()
                        if count > 1 and name not in KNOWN_DUPLICATES)
    for name in duplicates:
        print('defined more than once: %s (%d times)' % (name, counts[name]))
    return 1 if duplicates else 0


if __name__ == '__main__':
    sys.exit(main())
