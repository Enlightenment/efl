eolian_cxx_suite_deps = [check, eolian_cxx, eina_cxx, eo_cxx, efl_cxx, ecore]

eolian_cxx_suite_src = files([
  'eolian_cxx_suite.cc',
  'eolian_cxx_test_parse.cc',
  'a.c',
  'b.c',
  'c.c',
  'eolian_cxx_test_binding.cc',
  'eolian_cxx_test_address_of.cc',
  'eolian_cxx_test_wrapper.cc',
  'eolian_cxx_test_parts.cc',
  'eolian_cxx_test_parts_second.cc',
  'parts_inner.c',
  'parts_owner.c',
  'simple.c',
  'name_name.c',
  'name_name_cxx.cc',
  'generic.c',
  'name1_name2_type_generation.c',
  'eolian_cxx_test_inheritance.cc',
  'eolian_cxx_test_generate.cc',
  'eolian_cxx_test_documentation.cc',
  'eolian_cxx_test_cyclic.cc',
  'complex.c',
  'complex_cxx.cc',
  'eolian_cxx_test_callbacks.cc',
  'eolian_cxx_test_slices.cc',
  'fnptr.c',
  'slices.c',
  'eolian_cxx_suite.h'
])

pub_eo_files = [
  'a.eo',
  'b.eo',
  'c.eo',
  'complex.eo',
  'cyclic1.eo',
  'cyclic2.eo',
  'docs.eo',
  'fnptr.eo',
  'generic.eo',
  'generic_interface.eo',
  'name1_name2_type_generation.eo',
  'name_name.eo',
  'parts_inner.eo',
  'parts_owner.eo',
  'ns_name.eo',
  'ns_name_other.eo',
  'simple.eo',
  'slices.eo'
]

pub_eo_file_target = []

foreach eo_file : pub_eo_files
  pub_eo_file_target += custom_target('eolian_cxx_gen_' + eo_file,
      input : eo_file,
      output : [eo_file + '.hh'],
      command : [eolian_cxx_gen, '-I', meson.current_source_dir(), eolian_include_directories,
                                 '-o', join_paths(meson.current_build_dir(), eo_file + '.hh'),
                                 '@INPUT@'])
  pub_eo_file_target += custom_target('eolian_gen_' + eo_file,
      input : eo_file,
      output : [eo_file + '.h'],
      command : eolian_gen + [ '-I', meson.current_source_dir(), eolian_include_directories,
                             '-o', 'h:' + join_paths(meson.current_build_dir(), eo_file + '.h'),
                             '-o', 'c:' + join_paths(meson.current_build_dir(), eo_file + '.c'),
                             '-e', 'EOLIANCXXTEST_API',
                             '-gch', '@INPUT@'])
endforeach

eolian_cxx_suite = executable('eolian_cxx_suite',
  eolian_cxx_suite_src + pub_eo_file_target,
  dependencies: [eolian_cxx_suite_deps, eo_cxx, check],
  # package_c_args contains -D definitions for the package
  cpp_args : package_c_args +[
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DEO_SRC_DIR="'+join_paths(meson.project_source_root(), 'src', 'lib')+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('eolian_cxx-suite', eolian_cxx_suite,
  env : test_env
)

# Calls that must not compile. Each is compiled the way the suite's own
# callbacks test is, after the suite is built so the generated headers exist.
if python3_prog.found()
  test('eolian_cxx-compile-fail-nullptr-callback', python3_prog,
    args : [files('compile_fail/check.py'),
            meson.project_build_root(),
            files('eolian_cxx_test_callbacks.cc'),
            files('compile_fail/nullptr_callback.cc'),
            'is not @nullable'],
    depends : eolian_cxx_suite)
endif
