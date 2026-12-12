
if sys_windows == false and sys_osx == false

  system_modules = [
    'systemd',
    'upower',
    #'tizen',
  ]

  foreach system_module : system_modules
    mod_install_dir = join_paths(dir_lib, 'ecore', 'system', system_module, version_name)
    mod_builtin_id = 'ecore_system_' + system_module
    mod_c_args = []
    if full_static
      mod_c_args += ['-DEINA_MODULE_BUILTIN=' + mod_builtin_id]
    endif
    #a module that is not built leaves it empty
    mod_targets = []
    subdir(join_paths('system', system_module))
    if full_static and mod_targets.length() > 0
      ecore_builtin_modules += [[mod_builtin_id, 'ecore/system', system_module, true, true, false,
                                 mod_targets[0]]]
    endif
  endforeach

endif
