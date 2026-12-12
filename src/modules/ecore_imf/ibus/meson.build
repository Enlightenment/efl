mod_src = files([
  'ibus_module.c',
  'ibus_imcontext.c',
  'ibus_imcontext.h'
])

mod_deps = [ecore, ecore_imf, ecore_x, ecore_x_deps, dependency('ibus-1.0'), dependency('glib-2.0'), ecore_evas, dependency('x11')]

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
  efl_one_deps += [dependency('ibus-1.0'), dependency('glib-2.0')]
endif
