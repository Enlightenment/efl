engine_src = files([
  'Evas_Engine_GL_Drm.h',
  'evas_engine.c',
  'evas_engine.h',
  'evas_outbuf.c',
])

engine_deps += [ecore_drm2, libdrm, gl_deps, dependency('gbm')]

#the bundle carries the third party libraries of its modules
if full_static
  efl_one_deps += [dependency('gbm')] + gl_deps
endif

engine_mod = build_target(mod_full_name, engine_src,
  target_type : efl_module_type,
  c_args : mod_c_args,
  include_directories : config_dir + [engine_include_dir],
  dependencies : engine_deps,
  install : not full_static,
  install_dir : mod_install_dir,
  name_suffix : efl_module_suffix
)
if not full_static
  module_files += join_paths(mod_install_dir, 'lib'+mod_full_name + '.' + sys_mod_extension)
endif
