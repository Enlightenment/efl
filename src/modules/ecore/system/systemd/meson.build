if get_option('systemd')
  mod_targets = [build_target('systemd',
      'ecore_system_systemd.c',
      target_type : efl_module_type,
      c_args : mod_c_args,
      dependencies: [ecore, eldbus],
      install: not full_static,
      install_dir: mod_install_dir,
      name_suffix : efl_module_suffix
  )]
  if not full_static
    module_files += join_paths(mod_install_dir, 'libsystemd.' + sys_mod_extension)
  endif
endif
