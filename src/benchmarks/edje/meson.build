edje_bench_edj = custom_target('edje_cc_edje_bench_vector',
  input : 'edje_bench_vector.edc',
  output : '@BASENAME@.edj',
  command : edje_cc_exe + ['-beta', '-fastcomp', '@INPUT@', '@OUTPUT@'],
  depends : edje_depends + [edje_lib],
)

edje_bench_src = files(
  'edje_bench.c',
  'edje_bench.h',
  'edje_bench_vector.c',
)

edje_bench = executable('edje_bench',
  edje_bench_src, edje_bench_edj,
  dependencies : [edje, ecore_evas, ecore, evas, eina],
  c_args : ['-DEFL_BUILD',
            '-DBENCH_EDJ="' + join_paths(meson.current_build_dir(), 'edje_bench_vector.edj') + '"'],
  include_directories : config_dir,
)

edje_bench_env = environment()
edje_bench_env.set('EFL_RUN_IN_TREE', '1')

benchmark('edje_bench', edje_bench,
  env : edje_bench_env,
  timeout : 600,
)
