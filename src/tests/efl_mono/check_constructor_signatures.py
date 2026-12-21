#!/usr/bin/env python3
"""Keep the C# constructors of the stable classes compatible between releases.

usage: check_constructor_signatures.py [--update [--accept-break]] <list> <class.eo>... -- <command> [<argument>...]

The generated public constructor of a class takes its parent, then its options
by position: a program that passes one by position stops compiling when a new
option lands before it. <list> records, for every non-beta class, the names
of those parameters: as the last release generated them for a class it shipped
as stable, as they were when the list was last regenerated for any other: a
class that became stable after that is checked from the next regeneration on.
The signatures are read from what <command> (the C# generator, without
-b: beta options are not stable API) writes for each <class.eo>, and each
recorded list has to be a prefix of the current one. A parameter added at the
end is fine.

With --update the list is rewritten from the current signatures instead. Do it
when preparing a release, once the new options have been reviewed. It only
records parameters added at the end and new classes: a change that breaks a
recorded signature is refused unless --accept-break is given as well, and
every change it accepts is printed.
"""
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile

from constructor_signature import constructor_parameters

HEADER = '''# The parameters, after the parent, of the public C# constructor of each stable
# class, in order. A program passes them by position: check_constructor_signatures.py
# fails when the current signature of a class does not start with the recorded one.
#
# A class that the last release shipped as stable is recorded as that release
# generated it, whatever its .eo declares now. Any other class is recorded as
# it was when the list was last regenerated; one that became stable after that
# is checked from the next regeneration on. A new option of a constructors
# block carries @since(MAJOR.MINOR) of the release that ships it, which puts it
# after the shipped ones.
#
# Regenerate when preparing a release, after reviewing the changes:
#   ninja -C build update-mono-ctor-signatures
# one line per class: <Eolian class name> <parameter>...
'''

CLASS_DECLARATION = re.compile(r'^(class|abstract)\s+(@beta\s+)?([A-Za-z_][A-Za-z_0-9.]*)', re.M)


def stable_class_name(eo_path):
    """The Eolian name of the non-beta class or abstract class the file
    declares, None for a mixin, an interface, a beta class or a type file."""
    with open(eo_path) as f:
        declaration = CLASS_DECLARATION.search(f.read())
    if not declaration or declaration.group(2):
        return None
    return declaration.group(3)


def generated_parameters(eo_path, klass, command, output_dir):
    output = os.path.join(output_dir, os.path.basename(eo_path) + '.cs')
    done = subprocess.run(command + ['-o', output, eo_path], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, universal_newlines=True)
    if done.returncode != 0:
        sys.exit('the generator failed on ' + eo_path + ':\n' + done.stdout)
    with open(output) as f:
        return constructor_parameters(f.read(), klass.split('.')[-1])


def current_signatures(eo_files, command, wanted=None):
    """The signatures of the stable classes, or only of those in wanted."""
    classes = {}
    for eo_path in eo_files:
        klass = stable_class_name(eo_path)
        if klass and ((wanted is None) or (klass in wanted)):
            classes[klass] = eo_path
    with tempfile.TemporaryDirectory() as output_dir:
        workers = min(8, os.cpu_count() or 1)
        with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
            parameters = pool.map(lambda klass: generated_parameters(classes[klass], klass,
                                                                     command, output_dir),
                                  sorted(classes))
            return {klass: names for klass, names in zip(sorted(classes), parameters)
                    if names is not None}


def recorded_signatures(path):
    recorded = {}
    with open(path) as f:
        for line in f:
            if line.strip() and not line.startswith('#'):
                klass, *names = line.split()
                recorded[klass] = names
    return recorded


def explain(klass, recorded, current):
    shown = lambda names: '(' + ', '.join(names) + ')'
    for i, name in enumerate(recorded):
        if i >= len(current):
            return '%s: was %s, is %s: %s is gone' % (klass, shown(recorded), shown(current), name)
        if current[i] != name:
            return ('%s: was %s, is %s: %s now comes before %s' %
                    (klass, shown(recorded), shown(current), current[i], name))
    return None


def breaks(recorded, current):
    problems = []
    for klass, names in sorted(recorded.items()):
        if klass not in current:
            problems.append('%s had a public constructor and has none now' % klass)
            continue
        problem = explain(klass, names, current[klass])
        if problem:
            problems.append(problem)
    return problems


def update_listing(listing, recorded, current, accept_break):
    problems = breaks(recorded, current)
    if problems and not accept_break:
        sys.exit('\n'.join(problems) + '\n\n'
                 'Not rewriting ' + listing + ': these changes break programs built against\n'
                 'the recorded signatures. Pass --accept-break as well only if the break is\n'
                 'agreed on.')
    for problem in problems:
        print('accepted break: ' + problem)
    for klass in sorted(current):
        if klass not in recorded:
            print('new: %s (%s)' % (klass, ', '.join(current[klass])))
        elif current[klass] != recorded[klass]:
            print('extended: %s (%s)' % (klass, ', '.join(current[klass])))
    with open(listing, 'w') as f:
        f.write(HEADER)
        for klass in sorted(current):
            f.write(' '.join([klass] + current[klass]) + '\n')


def main():
    arguments = sys.argv[1:]
    update = arguments[:1] == ['--update']
    if update:
        arguments = arguments[1:]
    accept_break = update and (arguments[:1] == ['--accept-break'])
    if accept_break:
        arguments = arguments[1:]
    split = arguments.index('--')
    listing, eo_files, command = arguments[0], arguments[1:split], arguments[split + 1:]

    recorded = recorded_signatures(listing)
    if update:
        update_listing(listing, recorded, current_signatures(eo_files, command), accept_break)
        return

    problems = breaks(recorded, current_signatures(eo_files, command, recorded))
    if problems:
        sys.exit('\n'.join(problems) + '\n\n'
                 'A program passes these parameters by position, so a new one must come after the ones\n'
                 'already shipped. Give its entry in the constructors block @since(MAJOR.MINOR), the\n'
                 'release that ships it (see doc/eolian/grammar.md). A break agreed on is recorded by\n'
                 'running this script with --update --accept-break.')


main()
