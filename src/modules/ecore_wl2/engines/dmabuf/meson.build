mod_target = build_target('dmabuf',
    'ecore_wl2_surface_module_dmabuf.c',
    target_type : efl_module_type,
    c_args : mod_c_args,
    dependencies: [ecore_wl2, wayland_protocol],
    install: not full_static,
    install_dir : mod_install_dir,
    name_suffix : efl_module_suffix
)
