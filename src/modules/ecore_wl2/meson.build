ecore_wl2_engines = [
  'dmabuf'
]

foreach engine : ecore_wl2_engines
   mod_install_dir = join_paths(dir_lib, 'ecore_wl2', 'engines', engine, version_name)
   mod_builtin_id = 'ecore_wl2_engines_' + engine
   mod_c_args = []
   if full_static
      mod_c_args += ['-DEINA_MODULE_BUILTIN=' + mod_builtin_id]
   endif
   subdir(join_paths('engines', engine))
   if full_static
      ecore_wl2_builtin_modules += [[mod_builtin_id, 'ecore_wl2/engines', engine, true, true,
                                     false, mod_target]]
   else
      module_files += join_paths(mod_install_dir, 'lib'+engine+'.'+sys_mod_extension)
   endif
endforeach
