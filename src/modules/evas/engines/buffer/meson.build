engine_src = files([
  'Evas_Engine_Buffer.h',
  'evas_engine.c',
  'evas_engine.h',
  'evas_outbuf.c'
])

evas_include_directories += include_directories('.')

install_headers('Evas_Engine_Buffer.h',
  install_dir : join_paths(dir_include, 'evas-'+version_major),
)

engine_deps += [eet]

engine_mod = build_target(mod_full_name, engine_src,
  target_type : efl_module_type,
  c_args : package_c_args + mod_c_args,
  include_directories : config_dir + [engine_include_dir],
  dependencies : engine_deps,
  install : not full_static,
  install_dir : mod_install_dir,
  name_suffix : efl_module_suffix
)
evas_engine_buffer_mod = engine_mod

if not full_static
  module_files += join_paths(mod_install_dir, 'lib'+mod_full_name + '.' + sys_mod_extension)
endif
