ecore_bench = executable('ecore_bench',
  'ecore_bench.c',
  dependencies : [ecore, eo, eina, efl],
  c_args : ['-DEFL_BETA_API_SUPPORT=1'],
)

benchmark('ecore_bench', ecore_bench,
  timeout : 600,
)
