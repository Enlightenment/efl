#!/usr/bin/env python3
"""Run the full-static smoke binary under strace and compare what it
touches with the gaps file.

Gaps file: one entry per line, <kind>:<glob>, '#' starts a comment.
Kinds: needed, open, exec, connect, stat, check, export. A stat is a probe of
a path by stat, access and the like: only the probes of a path with a modules
directory in it are reported, as that is how a library looks for the
modules it should have linked in. An export is a symbol that a bundled
library defines (--bundled-archive) and that the binary also exports in
its dynamic symbol table: a shared library the binary links, and that
needs the same library, would bind to the bundled copy instead of the
one it was built against. It happens when a system library depends on a
library that is bundled (libgbm on libexpat), and it is a gap to be
named, with the system library that causes it.
Path tokens: @BUILD@, @SOURCE@, @PREFIX@, @HOME@.
A line starting with '?' is optional: it may match, but is never reported
as stale. It is for what depends on the host or on the prefix contents.

A line starting with [tag] is active only when the runner gets --tag tag, as
for what a build option turns on. The tag comes before the '?':
[x11] ?needed:libX11.so.*
Several tags, separated by commas, make a line active when any of them is:
[ibus,gstreamer] ?needed:libglib-2.0.so.*

An entry is also tried with @PREFIX@ replaced by the real prefix, on both
sides, so that /usr/share/x and @PREFIX@/share/x name the same file when
the prefix is /usr.
"""

import argparse
import fnmatch
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile

SYSTEM_SONAME = re.compile(r'^(libc|libm|libdl|libpthread|librt)\.so\.[0-9]+$')
LOADER_SONAME = re.compile(r'^ld-linux')
OPTIONAL_LIB = re.compile(r'^lib(GL|EGL|GLES|GLX|gbm|drm)')
ALLOWED_PREFIXES = ('/proc/', '/sys/', '/dev/', '/etc/fonts/',
                    '/usr/share/fonts/', '/usr/local/share/fonts/',
                    '/usr/share/fontconfig/', '/var/cache/fontconfig/')
# the font directories themselves, opened without a trailing slash
ALLOWED_PATHS = ('/usr/share/fonts', '/usr/local/share/fonts')
SYSCALL_PATH = re.compile(r'\b(?:open|openat|execve)\((?:AT_FDCWD, )?"([^"]*)"')
SYSCALL_STAT = re.compile(r'\b(?:newfstatat|statx|fstatat64|stat|lstat|stat64|lstat64|'
                          r'access|faccessat2?)\((?:AT_FDCWD, |\d+, )?"([^"]*)"')
SYSCALL_CONNECT = re.compile(r'\bconnect\(.*sun_path="([^"]*)"')


def needed_events(binary):
    out = subprocess.run(['readelf', '-d', binary], capture_output=True,
                         text=True, check=True).stdout
    events = []
    for line in out.splitlines():
        m = re.search(r'\(NEEDED\).*\[(.*)\]', line)
        if not m:
            continue
        soname = m.group(1)
        if SYSTEM_SONAME.match(soname) or LOADER_SONAME.match(soname):
            continue
        events.append('needed:' + soname)
    return events


def allowed_sonames(binary):
    out = subprocess.run(['readelf', '-d', binary], capture_output=True,
                         text=True, check=True).stdout
    names = set()
    for line in out.splitlines():
        m = re.search(r'\(NEEDED\).*\[(.*)\]', line)
        if m and (SYSTEM_SONAME.match(m.group(1)) or
                  LOADER_SONAME.match(m.group(1))):
            names.add(m.group(1))
    return names


def defined_symbols(nm, path, dynamic):
    """Names of the global symbols file defines, an archive or a binary."""
    cmd = [nm, '--defined-only', '--format=posix']
    cmd += ['-D'] if dynamic else ['-g']
    out = subprocess.run(cmd + [path], capture_output=True, text=True)
    if out.returncode != 0:
        sys.exit('%s failed on %s: %s' % (nm, path, out.stderr.strip()))
    names = set()
    for line in out.stdout.splitlines():
        fields = line.split()
        #an archive member header ("member.o:") has no type column
        if len(fields) >= 2 and not line.endswith(':'):
            names.add(fields[0].split('@', 1)[0])
    return names


def export_events(exported, bundled):
    """One export event per symbol of bundled that exported contains."""
    return ['export:' + name for name in sorted(exported & bundled)]


def library_closure(binary):
    """Basenames of every library the dynamic loader maps for binary."""
    out = subprocess.run(['ldd', binary], capture_output=True, text=True,
                         check=True).stdout
    names = set()
    for line in out.splitlines():
        m = re.match(r'\s*(\S+)\s+=>', line)
        if m:
            names.add(m.group(1))
        m = re.match(r'\s*(/\S+)\s+\(', line)
        if m:
            names.add(os.path.basename(m.group(1)))
    return names


def trace_events(log, binary):
    events = []
    first_exec_seen = False
    binary_real = os.path.realpath(binary)
    with open(log, errors='replace') as f:
        for line in f:
            m = SYSCALL_CONNECT.search(line)
            if m:
                events.append(('connect', m.group(1)))
                continue
            m = SYSCALL_STAT.search(line)
            if m:
                if '/modules/' in m.group(1) or m.group(1).endswith('/modules'):
                    events.append(('stat', m.group(1)))
                continue
            m = SYSCALL_PATH.search(line)
            if not m:
                continue
            path = m.group(1)
            if 'execve(' in line:
                if not first_exec_seen and os.path.realpath(path) == binary_real:
                    first_exec_seen = True
                    continue
                events.append(('exec', path))
            else:
                events.append(('open', path))
    return events


def normalize(path, roots):
    for real, token in sorted(roots, key=lambda r: len(r[0]), reverse=True):
        if path == real:
            return token
        if path.startswith(real.rstrip('/') + '/'):
            return token + path[len(real.rstrip('/')):]
    return path


def path_allowed(kind, path, norm, sonames):
    """path is the raw path, norm the one with root tokens substituted."""
    if path == '/etc/ld.so.cache':
        return True
    if path.startswith(ALLOWED_PREFIXES):
        return True
    if path in ALLOWED_PATHS:
        return True
    if (kind == 'open') and norm.startswith('@HOME@/'):
        return True
    base = os.path.basename(path)
    if (kind == 'open') and ((base in sonames) or OPTIONAL_LIB.match(base)):
        return True
    return False


def read_gaps(path, tags=()):
    """List of (glob, optional) from the gaps file, for the active tags."""
    gaps = []
    with open(path) as f:
        for line in f:
            line = line.split('#', 1)[0].strip()
            if not line:
                continue
            m = re.match(r'^\[([^\]]+)\]\s*(.*)$', line)
            if m:
                if not any(tag in tags for tag in m.group(1).split(',')):
                    continue
                line = m.group(2)
            optional = line.startswith('?')
            gaps.append((line.lstrip('?'), optional))
    return gaps


def gap_matches(event, gap, prefix):
    if fnmatch.fnmatchcase(event, gap):
        return True
    return fnmatch.fnmatchcase(event.replace('@PREFIX@', prefix),
                               gap.replace('@PREFIX@', prefix))


def compare_events(events, gaps, prefix, allow_unused):
    """The problems found when comparing events with gaps, one text each."""
    seen = []
    for e in events:
        if e not in seen:
            seen.append(e)

    found = []
    for e in seen:
        if not any(gap_matches(e, g, prefix) for g, _ in gaps):
            found.append('unexpected: ' + e)
    for g, optional in gaps:
        if optional or allow_unused:
            continue
        if not any(gap_matches(e, g, prefix) for e in seen):
            found.append('stale gap, remove it: ' + g)
    return found


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--binary', required=True)
    ap.add_argument('--gaps', required=True, action='append',
                    help='a gaps file, may be given several times')
    ap.add_argument('--build-root', required=True)
    ap.add_argument('--source-root', required=True)
    ap.add_argument('--prefix', required=True)
    ap.add_argument('--tag', action='append', default=[],
                    help='activate the gaps tagged [tag], may be given '
                    'several times')
    ap.add_argument('--nm', help='nm, needed by --bundled-archive')
    ap.add_argument('--bundled-archive', action='append', default=[],
                    help='a static library the build bundles, whose symbols '
                    'the binary must not export, may be given several times')
    ap.add_argument('--allow-unused-gaps', action='store_true',
                    help='do not report gaps this binary does not hit')
    args = ap.parse_args()

    if shutil.which('strace') is None:
        print('strace not found')
        return 77

    home = tempfile.mkdtemp(prefix='efl-static-home-')
    try:
        return run(args, home)
    finally:
        shutil.rmtree(home, ignore_errors=True)


def run(args, home):
    binary = os.path.abspath(args.binary)
    env = {'PATH': '/usr/bin:/bin', 'HOME': home, 'LANG': 'C'}
    roots = [(os.path.realpath(args.build_root), '@BUILD@'),
             (os.path.realpath(args.source_root), '@SOURCE@'),
             (os.path.realpath(args.prefix), '@PREFIX@'),
             (os.path.realpath(home), '@HOME@'),
             (args.build_root, '@BUILD@'),
             (args.source_root, '@SOURCE@'),
             (args.prefix, '@PREFIX@'),
             (home, '@HOME@')]
    sonames = allowed_sonames(binary) | library_closure(binary)

    prefix = os.path.realpath(args.prefix)
    log = os.path.join(home, '..', 'efl-static-strace.%d.log' % os.getpid())
    log = os.path.normpath(log)
    try:
        proc = subprocess.run(
            ['strace', '-f', '-qq', '-e', 'trace=%file,connect',
             '-o', log, binary],
            env=env, cwd=os.path.realpath(args.build_root),
            capture_output=True, text=True)
        if proc.returncode != 0:
            traced = os.path.exists(log) and os.path.getsize(log) > 0
            if (not traced) and re.search(r'^strace: .*(ptrace|not permitted|denied)',
                                          proc.stderr, re.M | re.I):
                print('strace cannot trace here, skipping: ' +
                      proc.stderr.strip().splitlines()[0])
                return 77
            if proc.returncode < 0:
                sig = -proc.returncode
                print('smoke program killed by signal %d (%s)' %
                      (sig, signal.Signals(sig).name))
            else:
                print('smoke program exit status %d' % proc.returncode)
            sys.stdout.write(proc.stdout)
            sys.stderr.write(proc.stderr)
            return 1
        stdout = proc.stdout
        raw = trace_events(log, binary)
    finally:
        if os.path.exists(log):
            os.unlink(log)

    events = needed_events(binary)
    for kind, path in raw:
        norm = normalize(path, roots)
        if path_allowed(kind, path, norm, sonames):
            continue
        events.append('%s:%s' % (kind, norm))
    if args.bundled_archive:
        bundled = set()
        for archive in args.bundled_archive:
            bundled |= defined_symbols(args.nm, archive, False)
        events += export_events(defined_symbols(args.nm, binary, True), bundled)
    for line in stdout.splitlines():
        m = re.match(r'^check:(.*):fail$', line)
        if m:
            events.append('check:' + m.group(1))

    gaps = [g for path in args.gaps for g in read_gaps(path, args.tag)]
    found = compare_events(events, gaps, prefix, args.allow_unused_gaps)
    for text in found:
        print(text)
    return 1 if found else 0


if __name__ == '__main__':
    sys.exit(main())
