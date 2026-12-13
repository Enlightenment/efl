mods = []

if efl_opt['x11']
  mods +=['ibus', 'xim', 'scim']
endif

if get_option('wl')
  mods += ['wayland']
endif

loader_disabler = get_option('ecore-imf-loaders-disabler')

foreach mod_name : mods
  mod_src = []
  mod_deps = []

  if full_static and (mod_name == 'scim')
    #its C++ objects and libscim run their constructors when the program
    #starts, in every program: they read the scim configuration files
    message('full-static: the scim input method is not linked in')
  elif full_static and (mod_name == 'ibus') and not get_option('full-static-system').contains('ibus')
    message('full-static: the ibus input method is a system library, add ibus to -Dfull-static-system')
  elif loader_disabler.contains(mod_name) == false
    if mod_name == 'ibus'
      if efl_opt['glib'] == false
        error('Need glib enabled if ibus is enabled' +
              (full_static ? ': add glib to -Dfull-static-system' : ''))
      endif
    endif
    mod_install_dir =  join_paths(dir_package_modules, mod_name, version_name)
    mod_builtin_id = 'ecore_imf_' + mod_name
    mod_c_args = []
    if full_static
      mod_c_args += ['-DEINA_MODULE_BUILTIN=' + mod_builtin_id]
    endif
    subdir(mod_name)
    if full_static
      ecore_imf_builtin_modules += [[mod_builtin_id, 'ecore_imf/modules', mod_name, true, true, false,
                                     mod_target]]
    else
      module_files += join_paths(mod_install_dir, 'lib'+mod_name+'.'+sys_mod_extension)
    endif
    config_h.set('BUILD_ECORE_IMF_'+mod_name.to_upper(), '1')
  endif
endforeach
