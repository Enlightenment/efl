#!/usr/bin/env python3
"""Write the assembly source that places a theme file in .rodata.

The file is included by its absolute path, so the object is rebuilt only
when this source is regenerated, which happens when the theme changes.
"""

import os
import sys

TEMPLATE = '''\t.section .rodata
\t.balign 16
\t.globl _elm_theme_embedded
\t.hidden _elm_theme_embedded
\t.type _elm_theme_embedded, %%object
_elm_theme_embedded:
\t.incbin "%s"
\t.size _elm_theme_embedded, . - _elm_theme_embedded
\t.globl _elm_theme_embedded_end
\t.hidden _elm_theme_embedded_end
_elm_theme_embedded_end:
\t.section .note.GNU-stack,"",%%progbits
'''

theme, output = sys.argv[1:3]
theme = os.path.abspath(theme)
with open(output, 'w') as out:
    out.write(TEMPLATE % theme.replace('\\', '\\\\').replace('"', '\\"'))
