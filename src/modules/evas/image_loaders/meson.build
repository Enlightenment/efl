foreach loader_inst : evas_image_loaders_file
  loader = loader_inst[0]
  loader_type = loader_inst[1]
  loader_deps = loader_inst[2]
  if get_option('evas-loaders-disabler').contains(loader) == false
    #its helper programs are not built in full-static yet
    if full_static and loader == 'generic'
      message('full-static: the image loader generic is not linked in yet')
    elif loader_type == 'shared'
      config_h.set('BUILD_LOADER_'+loader.to_upper(), '1')
      file = join_paths(meson.project_source_root(), 'src', 'modules', 'evas', 'image_loaders', loader, 'evas_image_load_'+loader+'.c')
      evas_package_modules = join_paths(dir_lib, 'evas', 'modules')
      mod_install_dir = join_paths(evas_package_modules, 'image_loaders', loader, version_name)
      # The generic loader runs a helper program, so it has to be able to
      # work out where that program is -- which is a different place in a
      # build tree than in an install.
      loader_bs_deps = []
      if loader == 'generic'
        loader_bs_deps = [buildsystem]
      endif
      mod_builtin_id = 'evas_image_loaders_' + loader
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
      mod_target = build_target('shared_loader_'+loader, file,
        target_type : efl_module_type,
        c_args : mod_c_args,
        include_directories : config_dir,
        dependencies : [eina, evas, eet, evas_ext_none_static_deps] + mod_loader_deps + loader_bs_deps,
        install : not full_static,
        install_dir : mod_install_dir,
        name_suffix : efl_module_suffix
      )
      if full_static
        evas_builtin_modules += [[mod_builtin_id, 'evas/image_loaders', loader, true, true, false, mod_target]]
        efl_one_deps += loader_deps
      else
        module_files += join_paths(mod_install_dir, 'libshared_loader_'+loader + '.' + sys_mod_extension)
      endif
    endif
  else
    message('Image loader '+loader+' disabled')
  endif
endforeach
