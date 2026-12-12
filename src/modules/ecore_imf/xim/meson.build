mod_src = files([
  'ecore_imf_xim.c',
])

mod_deps = [ecore, ecore_imf, ecore_input, ecore_x, ecore_x_ext_deps, ecore_evas]

mod_target = build_target(mod_name,
    mod_src,
    target_type : efl_module_type,
    c_args : mod_c_args,
    dependencies: mod_deps,
    install: not full_static,
    install_dir : mod_install_dir,
    name_suffix : efl_module_suffix
)
