mod_targets = [build_target('upower',
    'ecore_system_upower.c',
    target_type : efl_module_type,
    c_args : mod_c_args,
    dependencies: [ecore, eldbus],
    install: not full_static,
    install_dir: mod_install_dir,
    name_suffix : efl_module_suffix
)]
if not full_static
  module_files += join_paths(mod_install_dir, 'libupower.' + sys_mod_extension)
endif
