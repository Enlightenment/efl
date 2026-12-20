eio_bench = executable('eio_bench',
  'eio_bench.c',
  dependencies : [eio, ecore, eina],
)

benchmark('eio_bench', eio_bench,
  timeout : 600,
)
