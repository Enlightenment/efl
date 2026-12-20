elput_suite_src = [
  'elput_suite.c',
  'elput_suite.h',
  'elput_test_elput.c',
  'elput_test_async_open.c',
  'elput_test_input.c',
]

# The library is built in, to reach the input state machine it hides
elput_suite = executable('elput_suite',
  elput_suite_src, elput_src,
  dependencies: elput_pub_deps + elput_deps + elput_ext_deps + [check],
  include_directories : [config_dir, include_directories('../../lib/elput')],
  c_args : [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('elput-suite', elput_suite,
  env : test_env
)
