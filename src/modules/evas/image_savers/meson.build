foreach loader_inst : evas_image_savers_file
  loader = loader_inst[0]
  loader_type = loader_inst[1]
  loader_deps = loader_inst[2]
  if get_option('evas-loaders-disabler').contains(loader) == false
    if loader_type == 'shared'
      config_h.set('BUILD_LOADER_'+loader.to_upper(), '1')
      file = join_paths(meson.project_source_root(), 'src', 'modules', 'evas', 'image_savers', loader, 'evas_image_save_'+loader+'.c')
      evas_package_modules = join_paths(dir_lib, 'evas', 'modules')
      mod_install_dir = join_paths(evas_package_modules, 'image_savers', loader, version_name)
      mod_builtin_id = 'evas_image_savers_' + loader
      mod_c_args = package_c_args
      mod_loader_deps = loader_deps
      if full_static
        mod_c_args += ['-DEINA_MODULE_BUILTIN=' + mod_builtin_id]
        #the sources of a dependency are compiled in the library that owns it
        mod_loader_deps = []
        foreach dep : loader_deps
          mod_loader_deps += dep.partial_dependency(compile_args : true, includes : true)
        endforeach
      endif
      mod_target = build_target('shared_saver_'+loader, file,
        target_type : efl_module_type,
        c_args : mod_c_args,
        include_directories : config_dir,
        dependencies : [eina, evas, eet, evas_ext_none_static_deps] + mod_loader_deps,
        install : not full_static,
        install_dir : mod_install_dir,
        name_suffix : efl_module_suffix
      )
      if full_static
        evas_builtin_modules += [[mod_builtin_id, 'evas/image_savers', loader, true, true, false, mod_target]]
        efl_one_deps += loader_deps
      else
        module_files += join_paths(mod_install_dir, 'libshared_saver_'+loader + '.' + sys_mod_extension)
      endif
    endif
  else
    message('Image saver '+loader+' disabled')
  endif
endforeach
