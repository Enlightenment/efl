mod_target = build_target(module_name,
    module_name+'.c',
    target_type : efl_module_type,
    c_args : mod_c_args,
    dependencies: [eina, eeze, ecore],
    install: not full_static,
    install_dir : join_paths(dir_package_modules, 'sensor', module_name, version_name),
    name_suffix : efl_module_suffix
)

if not full_static
  module_files += join_paths(dir_package_modules, 'sensor', module_name, version_name, 'lib' + module_name + '.' + sys_lib_extension)
endif
