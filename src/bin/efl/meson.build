if not full_static
  executable('efl_debug',
    'efl_debug.c',
    dependencies: [eina, ecore],
    install: true,
  )
  executable('efl_debugd',
    'efl_debugd.c',
    dependencies: [eina, ecore, ecore_con],
    install: true,
  )
endif
