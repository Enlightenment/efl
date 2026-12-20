eio_bench = executable('eio_bench',
  'eio_bench.c',
  dependencies : [eio, ecore, eo, eina, efl],
)

benchmark('eio_bench', eio_bench,
  timeout : 600,
)
