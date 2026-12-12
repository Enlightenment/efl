src = files([
  'mod.c',
])

mod_target = build_target(mod,
    src,
    target_type : efl_module_type,
    c_args : mod_c_args,
    dependencies: [elementary],
    install: not full_static,
    install_dir : mod_install_dir,
    name_suffix : efl_module_suffix
)
