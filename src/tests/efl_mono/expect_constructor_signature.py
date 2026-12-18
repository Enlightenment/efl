#!/usr/bin/env python3
"""Run the C# generator and check the parameters of one generated constructor.

usage: expect_constructor_signature.py <class> <parameter,...> <command> [<argument>...]

The command writes a .cs file, named by the argument after its -o. The public
constructor of <class> has to take exactly these parameters after the parent,
in this order: a program passes them by position, so the order is API.
"""
import subprocess
import sys

from constructor_signature import constructor_parameters

klass = sys.argv[1]
expected = sys.argv[2].split(',')
command = sys.argv[3:]
output = command[command.index('-o') + 1]

done = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                      universal_newlines=True)
if done.returncode != 0:
    sys.exit('the generator failed:\n' + done.stdout)

with open(output) as f:
    names = constructor_parameters(f.read(), klass)
if names is None:
    sys.exit('no public constructor of ' + klass + ' in ' + output)

if names != expected:
    sys.exit(klass + ' takes (' + ', '.join(names) + '), expected (' + ', '.join(expected) + ')')
