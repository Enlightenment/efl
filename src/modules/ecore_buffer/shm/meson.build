mod_target = build_target('module',
    'ecore_buffer_shm.c',
    target_type : efl_module_type,
    c_args : mod_c_args,
    name_prefix: '',
    dependencies: [ecore, ecore_buffer],
    install: not full_static,
    install_dir: join_paths(dir_lib, 'ecore_buffer', 'modules', 'shm', version_name),
    name_suffix : efl_module_suffix
)
