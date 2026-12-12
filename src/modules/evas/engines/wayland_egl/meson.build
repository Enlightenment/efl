engine_src = files([
  'evas_engine.c',
  'evas_engine.h',
  'evas_wl_main.c'
])

engine_deps += [ecore_wl2, dependency('wayland-egl'), gl_deps]

#the bundle carries the third party libraries of its modules
if full_static
  efl_one_deps += [dependency('wayland-egl')] + gl_deps
endif

engine_include_dir = include_directories(join_paths('..','wayland_common'))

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
