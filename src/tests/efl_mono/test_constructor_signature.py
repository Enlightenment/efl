#!/usr/bin/env python3
"""Check how constructor_signature reads the constructors the generator writes."""
import sys

from constructor_signature import constructor_parameters

SOURCE = '''
    public class Other : Efl.Object
    {
        public Other(Efl.Object? parent, int? wrong = null) : base(parent)
        {
        }

        public Thing(Efl.Object? parent,
                     System.Collections.Generic.Dictionary<string, int>? table = null,
                     Efl.Callback<int, (int, int)> cb = new Efl.Callback<int, (int, int)>(1, 2),
                     double[] row, Eina.Array<Eina.Array<string>> nested = null) : base(parent)
        {
        }

        public Bare(Efl.Object parent= null) : base(parent)
        {
        }

        public Plain(Efl.Object? parent, int a = 0) : base(parent)
        {
        }
    }
'''

EXPECTED = (
    ('Thing', ['table', 'cb', 'row', 'nested']),
    ('Bare', []),
    ('Plain', ['a']),
    ('Missing', None),
)

for klass, expected in EXPECTED:
    found = constructor_parameters(SOURCE, klass)
    if found != expected:
        sys.exit('%s: read %r, expected %r' % (klass, found, expected))
