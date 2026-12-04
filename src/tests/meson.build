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
