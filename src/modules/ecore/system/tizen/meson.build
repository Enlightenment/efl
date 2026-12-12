mod_targets = [build_target('tizen',
    'ecore_system_tizen.c',
    target_type : efl_module_type,
    c_args : mod_c_args,
    dependencies: [ecore, eldbus],
    install: not full_static,
    install_dir: mod_install_dir,
    name_suffix : efl_module_suffix
)]
if not full_static
  module_files += join_paths(mod_install_dir, 'libtizen.' + sys_mod_extension)
endif
