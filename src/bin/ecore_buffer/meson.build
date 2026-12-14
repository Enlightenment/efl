if not full_static
  executable('bqmgr',
    ['bq_mgr_protocol.c', 'bq_mgr.c'],
    dependencies: [ecore, ecore_buffer, ecore_buffer_deps, ecore_buffer_ext_deps],
    install: true,
    install_dir: join_paths(dir_lib, 'ecore_buffer', 'bin')
  )
endif
