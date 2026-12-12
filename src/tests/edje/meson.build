subdir('data')
subdir('tests')

edje_suite_src = [
  'edje_suite.c',
  'edje_suite.h',
  'edje_test_container.c',
  'edje_test_edje.c',
  'edje_test_features.c',
  'edje_test_signal.c',
  'edje_test_swallow.c',
  'edje_test_text.c',
  'efl_test_layout.c',
  'efl_test_layout2.c',
  'efl_test_layout3.c',
]

edje_suite = executable('edje_suite',
  edje_suite_src, themes,
  dependencies: [check, eina, eet, ecore_evas, edje, efreet],
  include_directories : config_dir,
  c_args : [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('edje-suite', edje_suite,
  env : test_env,
  timeout : master_timeout
)

sh = find_program('sh', required : false)

if sh.found()
  test('edje-cc-vector-image-without-images-block', sh,
    args : [files('edje_cc_expect_error.sh'), 'Failed to find the vector resource',
            edje_cc, files('data/test_error_vector_no_images.edc'),
            join_paths(meson.current_build_dir(), 'test_error_vector_no_images.edj')],
    env : test_env,
    depends : edje_depends,
    timeout : master_timeout
  )
endif
