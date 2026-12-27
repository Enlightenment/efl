eio_suite_src = [
  'eio_suite.c',
  'efl_io_model_test_file.c',
  'efl_io_model_test_monitor_add.c',
  'efl_io_model_test_filter.c',
  'efl_io_model_test_sort.c',
  'eio_test_monitor.c',
  'eio_test_sentry.c',
  'eio_test_file.c',
  'eio_test_manager.c',
  'eio_test_manager_xattr.c',
  'eio_test_xattr.c',
  'eio_test_common.c',
  'eio_test_common.h',
  'eio_test_map.c',
  'eio_test_eet.c',
  'eio_suite.h'
]

# eio_test_monitor.c overrides eina_file_statat(), which only works with a
# shared libeina: a static one would define it twice
eio_suite_statat_hold = []
if get_option('default_library') != 'static'
  eio_suite_statat_hold = ['-DEIO_TEST_STATAT_HOLD']
endif

eio_suite = executable('eio_suite',
  eio_suite_src,
  include_directories : [config_dir],
  dependencies: [eo, ecore, eina, ecore_file, eio, check, efreet, dl],
  c_args : eio_suite_statat_hold + [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('eio-suite', eio_suite,
  env : test_env,
  timeout : master_timeout
)
