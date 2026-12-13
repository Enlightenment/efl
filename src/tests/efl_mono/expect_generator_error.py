#!/usr/bin/env python3
"""Run a command that has to fail, and require its output to say why.

usage: expect_generator_error.py <text> <command> [<argument>...]

A test marked should_fail passes for any failure, including a generator that
crashed or could not find its input. This one passes only when the command
fails and prints <text>.
"""
import subprocess
import sys

expected = sys.argv[1]
done = subprocess.run(sys.argv[2:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                      universal_newlines=True)

if done.returncode == 0:
    sys.exit('the command succeeded, it was expected to fail:\n' + done.stdout)

if expected not in done.stdout:
    sys.exit('the command failed without saying "' + expected + '":\n' + done.stdout)
