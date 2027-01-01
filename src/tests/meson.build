master_timeout = 240
# The failsafe clock has to expire before meson stops waiting, or it never
# gets to say which test case was still running. See src/tests/timeout.c.
executable('timeout', 'timeout.c',
           c_args: '-DEFL_TEST_MASTER_TIMEOUT=@0@'.format(master_timeout))

# Links nothing on purpose: see modules_load.c.
if not sys_windows
  modules_load = executable('modules_load', 'modules_load.c',
    dependencies : [dl],
    c_args : '-DMODULE_EXTENSION="@0@"'.format(sys_mod_extension))

  test('modules-load', modules_load,
    args : [join_paths(meson.build_root(), 'src', 'modules'),
            join_paths(meson.build_root(), 'src', 'edje_external')])
endif

if not sys_windows
  efl_check_suite = executable('efl_check_suite', 'efl_check_suite.c',
    include_directories : config_dir,
    dependencies : [check, eina],
    c_args : '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"')

  test('efl-check', efl_check_suite,
    env : test_env,
    timeout : master_timeout)
endif

# The checks that keep the .eo files honest. They read the source tree rather
# than the build, so they run from the project root.
python3_prog = find_program('python3', required: false)

if python3_prog.found()
  test('check-eo-c-fidelity', python3_prog,
       args: [join_paths(meson.project_source_root(), 'scripts', 'check-eo-c-fidelity.py')],
       workdir: meson.project_source_root(),
       suite: 'lint',
       timeout: master_timeout)

  test('check-grammar-doc', python3_prog,
       args: [join_paths(meson.project_source_root(), 'scripts', 'check-grammar-doc.py')],
       workdir: meson.project_source_root(),
       suite: 'lint',
       timeout: master_timeout)

  test('check-static-decl', python3_prog,
       args: [join_paths(meson.project_source_root(), 'scripts', 'check-static-decl.py')],
       workdir: meson.project_source_root(),
       suite: 'lint',
       timeout: master_timeout)

  # Slower than the other lints: it reads every implementation body in the
  # tree to find out what C actually does about NULL.
  test('check-nullable', python3_prog,
       args: [join_paths(meson.project_source_root(), 'scripts', 'check-nullable.py')],
       workdir: meson.project_source_root(),
       suite: 'lint',
       timeout: 600)

  test('check-theme-includes', python3_prog,
       args: [join_paths(meson.project_source_root(), 'scripts', 'check-theme-includes.py')],
       workdir: meson.project_source_root(),
       suite: 'lint',
       timeout: master_timeout)
endif

subdir('stable_api')

bash_prog = find_program('bash', required: false)

if bash_prog.found()
  # check-headers installs the headers and compiles a translation unit per
  # public header, which takes about as long as a small build. It is in its
  # own suite, left out of a plain "meson test" and run when asked for:
  #
  #   meson test -C build --suite headers
  test('check-headers', bash_prog,
       args: [join_paths(meson.project_source_root(), 'scripts', 'check-headers.sh'),
              meson.project_build_root()],
       workdir: meson.project_source_root(),
       suite: 'headers',
       is_parallel: false,
       timeout: 600)

  add_test_setup('default', exclude_suites: ['headers'], is_default: true)
endif
