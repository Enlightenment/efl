ecore_cxx_suite_deps = [check, ecore_cxx]

ecore_cxx_suite_src = [
  'ecore_cxx_suite.cc',
  'ecore_cxx_suite.h',
  'ecore_cxx_test_safe_call.cc',
  'ecore_cxx_test_io_slice.cc',
  'ecore_cxx_test_class.cc',
  'ecore_cxx_test_scheduler.cc',
  'ecore_cxx_test_manual_header.cc',
  'ecore_cxx_test_future.cc',
]


# co_await needs a C++20 consumer: EFL is C++11, and eina_future.hh declares
# its coroutine support only when the consumer's compiler is in C++20 mode.
# The coroutine tests are a library of their own for that reason.
ecore_cxx_suite_args = [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
ecore_cxx_suite_link = []

if meson.get_compiler('cpp').has_header('coroutine', args : '-std=c++20')
  ecore_cxx_suite_args += '-DECORE_CXX_HAVE_COROUTINES=1'
  ecore_cxx_suite_link += static_library('ecore_cxx_coroutine_tests',
    ['ecore_cxx_test_coroutine.cc', 'ecore_cxx_test_task.cc'],
    dependencies : [ecore_cxx_suite_deps, check],
    include_directories : config_dir,
    cpp_args : ecore_cxx_suite_args,
    override_options : ['cpp_std=c++20'],
  )
endif

ecore_cxx_suite = executable('ecore_cxx_suite',
  ecore_cxx_suite_src,
  dependencies: [ecore_cxx_suite_deps, check],
  link_with : ecore_cxx_suite_link,
  cpp_args : ecore_cxx_suite_args
)

executable('ecore_cxx_suite_compile_test',
  'cxx_compile_test.cc',
  dependencies: [ecore_cxx_suite_deps, check],
  cpp_args : [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('ecore_cxx-suite', ecore_cxx_suite,
  env : test_env
)

ecore_cxx_suite_stable_compile_test = executable('ecore_cxx_suite_stable_compile_test',
  'cxx_stable_compile_test.cc',
  dependencies: [ecore_cxx_suite_deps, check],
  cpp_args : [
  '-UEFL_BETA_API_SUPPORT',
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('ecore_cxx-stable-compile', ecore_cxx_suite_stable_compile_test,
  env : test_env
)
