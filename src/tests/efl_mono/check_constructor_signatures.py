#!/usr/bin/env python3
"""Keep the C# constructors of the stable classes compatible between releases.

usage: check_constructor_signatures.py [--update [--accept-break]] <list> <class.eo>... -- <command> [<argument>...]

The generated public constructor of a class takes its parent, then its options
by position: a program that passes one by position stops compiling when a new
option lands before it, or when the type of one changes, and one that leaves
the parent out stops compiling when the parent loses its default. <list>
records, for every non-beta class, its parameters: name, type and whether it
has a default, and whether the parent has one. These are the parameters as the
last release generated them for a class it shipped as stable, and as they were
when the list was last regenerated for any other: a class that became stable
after that is checked from the next regeneration on. The types are the
spellings of the current generator (nullable) of those parameters, so a string
of 1.29 is recorded as string?. The signatures are read from what <command>
(the C# generator, without -b: beta options are not stable API) writes for
each <class.eo>, and each recorded list has to be a prefix of the current one,
with the same types. A parameter added at the end is fine, and so is a default
that appears. A type is compared as the generator writes it, so a string that
becomes a string? is a change of type too.

With --update the list is rewritten from the current signatures instead. Do it
when preparing a release, once the new options have been reviewed. It only
records parameters added at the end and new classes: a change that breaks a
recorded signature is refused unless --accept-break is given as well, and
every change it accepts is printed.
"""
import collections
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile

from constructor_signature import Parameter, constructor_signature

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
# one line per class: <Eolian class name> [parent=null] <parameter>...
# a parameter is <name>:<type>, followed by = when it has a default; parent=null
# says the parent has one, so that a program can build the class without it.
# A line may list names only: their types are then not checked.
'''

Signature = collections.namedtuple('Signature', 'parent_optional parameters')

PARENT_DEFAULT = 'parent=null'

CLASS_DECLARATION = re.compile(r'^(class|abstract)\s+(@beta\s+)?([A-Za-z_][A-Za-z_0-9.]*)', re.M)


def stable_class_name(eo_path):
    """The Eolian name of the non-beta class or abstract class the file
    declares, None for a mixin, an interface, a beta class or a type file."""
    with open(eo_path) as f:
        declaration = CLASS_DECLARATION.search(f.read())
    if not declaration or declaration.group(2):
        return None
    return declaration.group(3)


def generated_signature(eo_path, klass, command, output_dir):
    output = os.path.join(output_dir, os.path.basename(eo_path) + '.cs')
    done = subprocess.run(command + ['-o', output, eo_path], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, universal_newlines=True)
    if done.returncode != 0:
        sys.exit('the generator failed on ' + eo_path + ':\n' + done.stdout)
    with open(output) as f:
        signature = constructor_signature(f.read(), klass.split('.')[-1])
    return Signature(*signature) if signature else None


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
            signatures = pool.map(lambda klass: generated_signature(classes[klass], klass,
                                                                    command, output_dir),
                                  sorted(classes))
            return {klass: signature for klass, signature in zip(sorted(classes), signatures)
                    if signature is not None}


def format_parameter(parameter):
    if parameter.type is None:
        return parameter.name
    return parameter.name + ':' + parameter.type + ('=' if parameter.optional else '')


def parse_parameter(token):
    name, colon, declaration = token.partition(':')
    if not colon:
        return Parameter(name, None, None)
    optional = declaration.endswith('=')
    return Parameter(name, declaration[:-1] if optional else declaration, optional)


def recorded_signatures(path):
    recorded = {}
    with open(path) as f:
        for line in f:
            if line.strip() and not line.startswith('#'):
                klass, *tokens = line.split()
                parent_optional = tokens[:1] == [PARENT_DEFAULT]
                if parent_optional:
                    tokens = tokens[1:]
                recorded[klass] = Signature(parent_optional, [parse_parameter(t) for t in tokens])
    return recorded


def explain(klass, recorded, current):
    shown = lambda parameters: '(' + ', '.join(format_parameter(p) for p in parameters) + ')'
    was, is_ = shown(recorded.parameters), shown(current.parameters)
    if recorded.parent_optional and not current.parent_optional:
        return '%s: the parent had a default and has none now: the class can no longer be built without one' % klass
    for i, old in enumerate(recorded.parameters):
        if i >= len(current.parameters):
            return '%s: was %s, is %s: %s is gone' % (klass, was, is_, old.name)
        new = current.parameters[i]
        if new.name != old.name:
            return '%s: was %s, is %s: %s now comes before %s' % (klass, was, is_, new.name, old.name)
        if old.type is not None and new.type != old.type:
            return '%s: was %s, is %s: %s was %s and is %s' % (klass, was, is_, old.name, old.type, new.type)
        if old.optional and not new.optional:
            return '%s: was %s, is %s: %s lost its default' % (klass, was, is_, old.name)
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
            print('new: %s' % klass)
        elif current[klass] != recorded[klass]:
            print('changed: %s' % klass)
    with open(listing, 'w') as f:
        f.write(HEADER)
        for klass in sorted(current):
            signature = current[klass]
            tokens = [PARENT_DEFAULT] if signature.parent_optional else []
            tokens += [format_parameter(p) for p in signature.parameters]
            f.write(' '.join([klass] + tokens) + '\n')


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


if __name__ == '__main__':
    main()
