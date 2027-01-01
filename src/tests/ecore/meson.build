
ecore_suite_src = [
  'ecore_suite.c',
  'ecore_test_ecore.c',
  'ecore_test_ecore_imf.c',
  'ecore_test_idle.c',
  'ecore_test_timer.c',
  'ecore_test_ecore_evas.c',
  'ecore_test_animator.c',
  'ecore_test_ecore_thread_eina_thread_queue.c',
  'ecore_test_ecore_input.c',
  'ecore_test_ecore_file.c',
  'ecore_test_job.c',
  'ecore_test_args.c',
  'ecore_test_pipe.c',
  'ecore_test_ecore_evas_selection.c',
  'ecore_test_model_sort_keys.c',
  'ecore_suite.h'
]

ecore_suite_deps = [m]
ecore_suite_deps += ecore
ecore_suite_deps += ecore_file
ecore_suite_deps += ecore_evas
ecore_suite_deps += ecore_input
ecore_suite_deps += ecore_input_evas
ecore_suite_deps += ecore_imf

test_eo_files = [
  'ecore_audio_out_test.eo',
]
test_eo_file_target = []

foreach eo_file : test_eo_files
    # Both generated files are declared, so ninja knows the .eo.c exists and puts
  # it back if it goes missing. Only the header goes into the target list: the
  # .eo.c is #included by a hand-written source, and meson would otherwise
  # compile it alone, where it cannot see the types it needs. Indexing keeps
  # the dependency on the whole target.
  _eo_ct = custom_target('eolian_gen_' + eo_file,
    input : eo_file,
    output : [eo_file + '.h', eo_file + '.c'],
    depfile : eo_file + '.d',
    install : false,
    command : eolian_gen + [ '-I', meson.current_source_dir(), eolian_include_directories,
                           '-o', 'h:' + join_paths(meson.current_build_dir(), eo_file + '.h'),
                           '-o', 'c:' + join_paths(meson.current_build_dir(), eo_file + '.c'),
                           '-o', 'D:' + join_paths(meson.current_build_dir(), eo_file + '.d'),
                           '-gchD', '@INPUT@'])
    test_eo_file_target += _eo_ct[0]
endforeach

if efl_opt['audio']
  ecore_suite_deps += ecore_audio
  ecore_suite_src += 'ecore_test_ecore_audio.c'
  ecore_suite_src += test_eo_file_target
endif

if get_option('fb')
  ecore_suite_deps += ecore_fb
  ecore_suite_src += 'ecore_test_ecore_fb.c'
endif

ecore_suite_drm2_args = []
if get_option('drm')
  ecore_suite_deps += [ecore_drm2] + ecore_drm2_deps + ecore_drm2_ext_deps
  ecore_suite_src += ['ecore_test_ecore_drm2_fb.c', 'ecore_test_ecore_drm2_outputs.c']
  ecore_suite_drm2_args += '-DBUILD_ECORE_DRM2_TESTS'
endif

if efl_opt['x11']
  ecore_suite_src += 'ecore_test_ecore_x.c'
  ecore_suite_deps += ecore_x
endif

# The offscreen canvas of the gl_drm engine needs the engine, and a render
# node to be had at run time.
if get_option('drm') and (get_option('opengl') == 'es-egl')
  ecore_suite_src += 'ecore_test_ecore_evas_gl_drm.c'
  ecore_suite_deps += [dependency('libdrm'), dependency('gbm')] + gl_deps
  ecore_suite_drm2_args += '-DHAVE_ECORE_EVAS_GL_DRM_TEST=1'
endif

ecore_suite = executable('ecore_suite',
  ecore_suite_src,
  dependencies: [ecore_suite_deps, check],
  c_args : ecore_suite_drm2_args + [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

efl_app_suite_src = [
  'efl_app_suite.c',
  'efl_app_suite.h',
  'efl_app_test_loop.c',
  'efl_app_test_loop_fd.c',
  'efl_app_test_interpolator.c',
  'efl_app_test_loop_timer.c',
  'efl_app_test_promise.c',
  'efl_app_test_env.c',
  'efl_app_test_cml.c',
  'efl_app_test_io.c',
  'efl_app_test_exe.c',
  'efl_app_test_thread.c',
  'efl_app_test_thread_stdio.c',
]

priv_eo_files = [
   'efl_app_test_cml.eo',
]

priv_eo_file_target = []
foreach eo_file : priv_eo_files
  # Both generated files are declared, so ninja knows the .eo.c exists and puts
  # it back if it goes missing. Only the header goes into the target list: the
  # .eo.c is #included by a hand-written source, and meson would otherwise
  # compile it alone, where it cannot see the types it needs. Indexing keeps
  # the dependency on the whole target.
  _eo_ct = custom_target('eolian_gen_' + eo_file,
    input : eo_file,
    output : [eo_file + '.h', eo_file + '.c'],
    depfile : eo_file + '.d',
    command : eolian_gen + [ '-I', meson.current_source_dir(), eolian_include_directories,
                           '-o', 'h:' + join_paths(meson.current_build_dir(), eo_file + '.h'),
                           '-o', 'c:' + join_paths(meson.current_build_dir(), eo_file + '.c'),
                           '-o', 'D:' + join_paths(meson.current_build_dir(), eo_file + '.d'),
                           '-gchD', '@INPUT@'])
  priv_eo_file_target += _eo_ct[0]
endforeach

efl_app_suite_deps = [m]
efl_app_suite_deps += ecore

efl_app_test_exe_child = executable('efl_app_test_exe_child',
  'efl_app_test_exe_child.c'
)

efl_app_suite = executable('efl_app_suite',
  efl_app_suite_src, priv_eo_file_target,
  dependencies: [efl_app_suite_deps, check],
  link_depends: efl_app_test_exe_child,
  c_args : [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('ecore-suite', ecore_suite,
  env : test_env,
  timeout : master_timeout
)

test('efl-app', efl_app_suite,
  env : test_env,
  timeout : master_timeout
)

# needs an ELF system to put a fake libdrm and a fake card under ecore_x
if efl_opt['x11'] and (host_machine.system() == 'linux')
  subdir('fake_drm')
  ecore_x_vsync_suite = executable('ecore_x_vsync_suite',
    'ecore_x_vsync_suite.c',
    dependencies: [ecore, ecore_x, fake_drm, dl, check],
    c_args : [
    # ecore_x has to see the open() and the stat() of the suite
    '-fvisibility=default',
    '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
    '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
  )

  test('ecore-x-vsync', ecore_x_vsync_suite,
    env : test_env,
    timeout : master_timeout
  )
endif

# ecore_app_scope_attach() needs eldbus for a fake user manager, which the
# ecore suite does not link. Without systemd, it moves nothing
if get_option('systemd')
  ecore_app_scope_suite = executable('ecore_app_scope_suite',
    'ecore_app_scope_suite.c',
    dependencies: [ecore, eldbus, check],
    c_args : [
    '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
    '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
  )

  test('ecore-app-scope', ecore_app_scope_suite,
    env : test_env,
    timeout : master_timeout
  )
endif
