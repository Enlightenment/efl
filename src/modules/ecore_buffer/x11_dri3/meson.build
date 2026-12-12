#the module is only built with libtbm and libdrm
mod_targets = []
if dependency('libtbm', required: false).found() == true and dependency('libdrm', required: false).found()
  mod_deps = [ecore, ecore_buffer, ecore_x]
  if full_static
    #the sources include the headers of what the final link needs
    dri3_deps = [libtbm, dependency('libdrm'), xshmfence, xcb, x11_xcb, xcb_sync, xcb_dri3]
    efl_one_deps += dri3_deps
    foreach dep : dri3_deps
      mod_deps += dep.partial_dependency(compile_args : true, includes : true)
    endforeach
  endif
  mod_targets = [build_target('module',
    'ecore_buffer_x11_dri3.c',
    target_type : efl_module_type,
    c_args : mod_c_args,
    name_prefix: '',
    dependencies: mod_deps,
    install: not full_static,
    install_dir: join_paths(dir_lib, 'ecore_buffer', 'modules', 'x11_dri3', version_name),
    name_suffix : efl_module_suffix
  )]
endif
