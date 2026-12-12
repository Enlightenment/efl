config_h.set('BUILD_ECORE_EVAS_VNC_SERVER', '1')

engine_src = files([
  'ecore_evas_vnc_server.c',
  'ecore_evas_vnc_server_fb_keymap.c',
  'ecore_evas_vnc_server_fb_keymap.h'
])

engine_deps = [ecore, ecore_input, ecore_evas, evas]
vncserver = dependency('libvncserver')
engine_deps += vncserver
if full_static
  efl_one_deps += vncserver
endif
engine_available = false

engine_include_dir += include_directories(join_paths('..', '..', '..', 'lib', 'ecore_fb'))

mod_target = build_target('vnc_server', engine_src,
  target_type : efl_module_type,
  c_args : mod_c_args,
  include_directories : config_dir + [engine_include_dir],
  dependencies : [eina, ecore_evas, ecore_input_evas] + engine_deps,
  install : not full_static,
  install_dir : mod_install_dir,
  name_suffix : efl_module_suffix
)
