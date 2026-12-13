#!/usr/bin/env python3
"""Link the full-static test programs the way an application does, through
the efl-one.pc of an installed EFL, and run them.

The build is installed to a scratch directory, as the generated .eo.h headers
are not tagged as development files, and pkg-config is pointed at it. The
bundled third party libraries are inside libefl-one.a: their subprojects are
not installed, so a program links with what efl-one.pc names and nothing
more. Exits 77 (skipped) without pkg-config, without a compiler or when the
.pc file is not there.
"""

import argparse
import glob
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile

SKIP = 77
MISSING_LIB = re.compile(r'cannot find -l([\w+.-]+)')


def run_capture(cmd, **kwargs):
    return subprocess.run(cmd, capture_output=True, text=True, **kwargs)


def compiler_lib_dirs(cc):
    """The directories the compiler's linker looks for libraries in."""
    out = run_capture(cc + ['-print-search-dirs']).stdout
    for line in out.splitlines():
        if line.startswith('libraries: ='):
            return [os.path.realpath(d)
                    for d in line[len('libraries: ='):].split(':')
                    if os.path.isdir(d)]
    return []


def link_dev_symlink(name, shim, lib_dirs):
    """Provide lib<name>.so in shim from the runtime library, if there is one."""
    if os.path.exists(os.path.join(shim, 'lib%s.so' % name)):
        return False
    for lib_dir in lib_dirs:
        found = sorted(glob.glob('%s/lib%s.so.*' % (lib_dir, name)))
        if found:
            os.symlink(found[0], os.path.join(shim, 'lib%s.so' % name))
            return True
    return False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--build-root', required=True)
    ap.add_argument('--meson', required=True)
    ap.add_argument('--cc', action='append', required=True,
                    help='one word of the compiler command, repeated')
    ap.add_argument('--program', action='append', default=[],
                    help='source file of a program to link and run')
    ap.add_argument('--libinput-quirks', default=None,
                    help='where the bundled libinput is built to read its '
                    'quirks, which the install must fill')
    ap.add_argument('--bundled-header', action='append', default=[],
                    help='a header of a bundled library that the install '
                    'must provide, as the headers of the system could hide '
                    'its absence')
    ap.add_argument('--only-listed-pkgs', action='store_true',
                    help='pkg-config sees nothing but efl-one.pc and the '
                    '--system-pkg packages, so that a third party library the '
                    'bundle should hold cannot come from the system')
    ap.add_argument('--system-pkg', action='append', default=[],
                    help='a package of the system that efl-one.pc may need')
    ap.add_argument('--cflag', action='append', default=[],
                    help='extra compiler flag, given for every program')
    args = ap.parse_args()

    #meson ends a test that times out with SIGTERM: unwind, so that the
    #staged install is deleted
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(1))

    pkg_config = shutil.which('pkg-config')
    if not pkg_config or not shutil.which(args.cc[0]):
        print('pkg-config or the compiler is missing')
        return SKIP

    with tempfile.TemporaryDirectory(prefix='efl-static-consumer-') as tmp:
        stage = os.path.join(tmp, 'stage')
        proc = run_capture([args.meson, 'install', '-C', args.build_root,
                            '--no-rebuild',
                            '--skip-subprojects',
                            '--destdir', stage])
        if proc.returncode != 0:
            print(proc.stdout + proc.stderr)
            print('cannot stage the development files')
            return 1

        #without --skip-subprojects the files of the bundled libraries land
        #in the prefix, which the install must refuse
        plain = run_capture([args.meson, 'install', '-C', args.build_root,
                             '--no-rebuild', '--quiet',
                             '--destdir', os.path.join(tmp, 'plain-stage')])
        if (plain.returncode == 0) or ('--skip-subprojects' not in plain.stdout + plain.stderr):
            print(plain.stdout + plain.stderr)
            print('an install of the subprojects was not refused')
            return 1

        pcs = glob.glob(os.path.join(stage, '**', 'pkgconfig', 'efl-one.pc'),
                        recursive=True)
        if not pcs:
            print('efl-one.pc was not installed')
            return SKIP
        pc_dir = os.path.dirname(pcs[0])
        #the installed .pc files are relative to their prefix, which the
        #staging directory sits under
        installed_prefix = None
        with open(pcs[0]) as f:
            for line in f:
                if line.startswith('prefix='):
                    installed_prefix = line.split('=', 1)[1].strip()
        prefix = stage + installed_prefix

        #the development packages of the system may hold the files of the
        #bundled libraries: an install that skips the subprojects must not
        #look at them
        shadow = os.path.join(tmp, 'shadow-stage')
        for path in (os.path.join(installed_prefix, 'include', 'zlib.h'),
                     os.path.join(pc_dir[len(stage):], 'zlib.pc')):
            os.makedirs(os.path.dirname(shadow + path), exist_ok=True)
            with open(shadow + path, 'w') as f:
                f.write('the system zlib\n')
        proc = run_capture([args.meson, 'install', '-C', args.build_root,
                            '--no-rebuild', '--skip-subprojects',
                            '--destdir', shadow])
        if proc.returncode != 0:
            print(proc.stdout + proc.stderr)
            print('an install into a prefix that holds the development '
                  'packages of the system failed')
            return 1

        for header in args.bundled_header:
            if not glob.glob(os.path.join(stage, '**', 'efl-*', 'bundled', header),
                             recursive=True):
                print('the install has no bundled header ' + header)
                return 1

        env = dict(os.environ)
        env['PKG_CONFIG_PATH'] = pc_dir
        env.pop('PKG_CONFIG_LIBDIR', None)
        if args.only_listed_pkgs:
            only_pc = os.path.join(tmp, 'only-pc')
            os.mkdir(only_pc)
            for pkg in args.system_pkg:
                found = run_capture([pkg_config, '--variable=pcfiledir', pkg])
                if found.returncode != 0:
                    print('pkg-config does not know ' + pkg)
                    return SKIP
                shutil.copy(os.path.join(found.stdout.strip(), pkg + '.pc'), only_pc)
            env['PKG_CONFIG_LIBDIR'] = pc_dir + os.pathsep + only_pc
            env.pop('PKG_CONFIG_PATH')
        flags = run_capture([pkg_config, '--static', '--cflags', '--libs',
                             '--define-variable=prefix=' + prefix, 'efl-one'],
                            env=env)
        if flags.returncode != 0:
            print(flags.stderr)
            print('pkg-config cannot describe efl-one')
            return 1
        pc_flags = flags.stdout.split()

        if args.libinput_quirks:
            #The staged prefix is not the one the library was configured
            #for, so a program cannot read the compiled-in path (the host
            #has nothing there): the library must carry exactly the path the
            #install fills, and the programs read the staged copy.
            staged_quirks = stage + args.libinput_quirks
            if not glob.glob(os.path.join(staged_quirks, '*.quirks')):
                print('no quirks installed in ' + args.libinput_quirks)
                return 1
            libs = glob.glob(os.path.join(stage, '**', 'libefl-one.a'),
                             recursive=True)
            needle = b'\0' + args.libinput_quirks.encode() + b'\0'
            if not libs:
                print('libefl-one.a was not installed')
                return 1
            with open(libs[0], 'rb') as f:
                if needle not in f.read():
                    print('libefl-one.a does not read the quirks from '
                          + args.libinput_quirks)
                    return 1

        run_env = {'PATH': '/usr/bin:/bin', 'HOME': os.path.join(tmp, 'home'),
                   'LANG': 'C',
                   'ELM_DATA_DIR': os.path.join(prefix, 'share', 'elementary'),
                   #the staged copy of the quirks, see above
                   'LIBINPUT_QUIRKS_DIR': staged_quirks if args.libinput_quirks else ''}
        os.mkdir(run_env['HOME'])
        shim = os.path.join(tmp, 'shim')
        os.mkdir(shim)
        lib_dirs = compiler_lib_dirs(args.cc)
        failed = False
        for source in args.program:
            name = os.path.splitext(os.path.basename(source))[0]
            exe = os.path.join(tmp, name)
            #the libraries go after the objects that use them
            cmd = args.cc + ['-L' + shim, '-o', exe, source] + args.cflag \
                + pc_flags
            proc = run_capture(cmd)
            missing = MISSING_LIB.search(proc.stderr)
            while proc.returncode != 0 and missing and \
                    link_dev_symlink(missing.group(1), shim, lib_dirs):
                print('note: lib%s.so missing (development package not '
                      'installed), linked against the runtime library'
                      % missing.group(1))
                #a third party .pc lists a library whose development package
                #is not installed, only its runtime one
                cmd = args.cc + ['-L' + shim, '-o', exe, source] + args.cflag \
                    + pc_flags
                proc = run_capture(cmd)
                missing = MISSING_LIB.search(proc.stderr)
            if proc.returncode != 0:
                print(proc.stdout + proc.stderr)
                print('%s: link through efl-one.pc failed' % name)
                failed = True
                continue
            proc = run_capture([exe], env=run_env, cwd=tmp)
            problems = [l for l in proc.stdout.splitlines()
                        if l.startswith('check:') and not l.endswith(':ok')]
            if proc.returncode != 0 or problems:
                print(proc.stdout + proc.stderr)
                print('%s: exit %d' % (name, proc.returncode))
                failed = True
            else:
                print('%s: ok' % name)
        return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
