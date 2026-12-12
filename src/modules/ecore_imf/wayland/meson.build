mod_src = files([
  'wayland_module.c',
  'wayland_imcontext.c',
  'wayland_imcontext.h'
])

libxkbcommon = dependency('xkbcommon', version : ['>=0.3.0'])

mod_deps = [ecore, ecore_imf, ecore_wl2, wayland_protocol, ecore_evas, ecore_input, libxkbcommon]

mod_target = build_target(mod_name,
    mod_src,
    target_type : efl_module_type,
    c_args : mod_c_args,
    dependencies: mod_deps,
    install: not full_static,
    install_dir : mod_install_dir,
    name_suffix : efl_module_suffix
)

if full_static
  efl_one_deps += [libxkbcommon]
endif
