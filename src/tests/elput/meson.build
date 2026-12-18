elput_suite_src = [
  'elput_suite.c',
  'elput_suite.h',
  'elput_test_elput.c',
  'elput_test_async_open.c',
  '../../lib/elput/elput_async_open.c'
]

elput_suite = executable('elput_suite',
  elput_suite_src,
  dependencies: [elput, ecore, check],
  c_args : [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('elput-suite', elput_suite,
  env : test_env
)
