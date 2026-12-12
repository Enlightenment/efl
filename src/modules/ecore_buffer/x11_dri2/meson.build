mod_deps = [ecore, ecore_buffer, ecore_x]
if full_static
  #the sources include the headers of what the final link needs
  dri2_deps = [libtbm, libdri2]
  efl_one_deps += dri2_deps
  foreach dep : dri2_deps
    mod_deps += dep.partial_dependency(compile_args : true, includes : true)
  endforeach
endif
mod_target = build_target('module',
    'ecore_buffer_x11_dri2.c',
    target_type : efl_module_type,
    c_args : mod_c_args,
    name_prefix: '',
    dependencies: mod_deps,
    install: not full_static,
    install_dir: join_paths(dir_lib, 'ecore_buffer', 'modules', 'x11_dri2', version_name),
    name_suffix : efl_module_suffix
)
