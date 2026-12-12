emotion_loaders = [ 'gstreamer1' ]

foreach emotion_loader : emotion_loaders
  generic_src = []
  generic_deps = []
  mod_install_dir = join_paths(dir_lib, 'emotion', 'modules', emotion_loader, version_name)

  if get_option('gstreamer') == true
    mod_builtin_id = 'emotion_' + emotion_loader
    mod_c_args = package_c_args
    if full_static
      mod_c_args += ['-DEINA_MODULE_BUILTIN=' + mod_builtin_id]
    endif
    subdir(emotion_loader)
    if full_static
      emotion_builtin_modules += [[mod_builtin_id, 'emotion/modules', emotion_loader, true, true, false,
                                   mod_target]]
    else
      module_files += join_paths(mod_install_dir, 'lib'+emotion_loader+'.'+sys_mod_extension)
    endif
    config_h.set('EMOTION_BUILD_'+emotion_loader.to_upper(), 1)
  endif
endforeach
