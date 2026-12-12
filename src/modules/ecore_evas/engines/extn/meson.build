engine_src = files(['ecore_evas_extn.c', 'ecore_evas_extn_buf.c', 'ecore_evas_extn_engine.h'])
engine_deps = [ecore_input, ecore_ipc]

mod_target = build_target(mod_full_name, engine_src,
  target_type : efl_module_type,
  c_args : package_c_args + mod_c_args,
  include_directories : config_dir + [engine_include_dir],
  dependencies : [eina, ecore_evas, ecore_input_evas, rt] + engine_deps,
  install : not full_static,
  install_dir : mod_install_dir,
  name_suffix : efl_module_suffix
)
