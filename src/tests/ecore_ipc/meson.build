ecore_ipc_suite_src = [
  'ecore_ipc_suite.c',
  'ecore_ipc_test_ecore_ipc.c',
  'ecore_ipc_suite.h'
]

ecore_ipc_suite = executable('ecore_ipc_suite',
  ecore_ipc_suite_src,
  dependencies: [ecore_ipc, ecore_con, ecore, check],
  c_args : [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('ecore_ipc-suite', ecore_ipc_suite,
  env : test_env,
  timeout : master_timeout
)
