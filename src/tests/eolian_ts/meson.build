eolian_ts_test_src = [
'eolian_ts_suite.c',
'eolian_ts_suite.h',
'eolian_ts_test_model.c',
'eolian_ts_test_emit.c',
join_paths('..', '..', 'bin', 'eolian_ts', 'model.c'),
join_paths('..', '..', 'bin', 'eolian_ts', 'emit_c.c'),
join_paths('..', '..', 'bin', 'eolian_ts', 'emit_ts.c'),
]

eolian_ts_c_args = [
  '-DEO_SRC_DIR="'+join_paths(meson.project_source_root(), 'src', 'lib')+'"',
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DCONTROLLED_TXT="'+join_paths(meson.project_source_root(), 'src', 'bindings', 'ts', 'controlled.txt')+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"',
]

# The generated efl_gen.c is syntax-checked with the include paths a module of
# the tree compiles with.
eolian_ts_inc = ''
foreach lib : ['elementary', 'eina', 'eet', 'emile', 'efl', 'eo', 'evas',
               'evas/software_generic', 'evas/common', 'evas/include',
               'evas/filters', 'evas/canvas', 'evas/gesture', 'ecore', 'ector',
               'ector/gl', 'ector/software', 'ecore_evas', 'ecore_file',
               'ecore_input', 'ecore_imf', 'ecore_con', 'edje', 'eldbus',
               'efreet', 'ethumb_client', 'ethumb', 'efl/interfaces']
  eolian_ts_inc += ' -I' + join_paths(meson.project_build_root(), 'src', 'lib', lib)
  eolian_ts_inc += ' -I' + join_paths(meson.project_source_root(), 'src', 'lib', lib)
endforeach
foreach d : [join_paths('src', 'static_libs', 'vg_common'),
             join_paths('src', 'modules', 'evas', 'engines', 'buffer'),
             join_paths('src', 'modules', 'evas', 'engines', 'software_generic', 'filters')]
  eolian_ts_inc += ' -I' + join_paths(meson.project_build_root(), d)
  eolian_ts_inc += ' -I' + join_paths(meson.project_source_root(), d)
endforeach
eolian_ts_inc += ' -I' + meson.project_build_root() + ' -I' + meson.project_source_root()
eolian_ts_c_args += '-DEFL_TS_CFLAGS="' + eolian_ts_inc + '"'

# node_api.h is optional here: without it the compile check is skipped.
if cc.has_header('node_api.h', args: '-I' + get_option('ts-node-api-include'))
  eolian_ts_c_args += '-DNODE_API_INCLUDE="' + get_option('ts-node-api-include') + '"'
endif

eolian_ts_suite = executable('eolian_ts_suite',
  eolian_ts_test_src,
  dependencies: [eolian, eina, check],
  c_args : eolian_ts_c_args
)

test('eolian_ts', eolian_ts_suite,
  env : test_env,
  timeout : 120
)
