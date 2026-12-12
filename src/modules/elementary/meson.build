mods = [
  'access_output',
  'prefs',
  'test_entry',
  'test_map',
  join_paths('web', 'none')
]

#the modules a static EFL links in: the others are for tests and need the
#symbols test_entry hooks into, which a static EFL does not export
builtin_mods = ['access_output', 'prefs']

foreach mod : mods
  if full_static and not builtin_mods.contains(mod)
    message('full-static: the elementary module ' + mod + ' is not linked in')
    continue
  endif
  mod_install_dir = join_paths(dir_lib, 'elementary', 'modules', mod, version_name)
  mod_builtin_id = 'elementary_' + mod
  mod_c_args = package_c_args
  if full_static
    mod_c_args += ['-DEINA_MODULE_BUILTIN=' + mod_builtin_id]
  endif
  subdir(mod)
  if full_static
    elementary_builtin_modules += [[mod_builtin_id, 'elementary/modules', mod, mod == 'access_output',
                                    mod == 'access_output', true, mod_target]]
  else
    module_files += join_paths(mod_install_dir, 'lib'+mod+'.'+sys_mod_extension)
  endif
endforeach
