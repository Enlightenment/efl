engines = [
['cocoa', ['cocoa']],
['drm', ['drm']],
['fb', ['fb']],
['sdl', ['sdl']],
['wayland', ['wl']],
['x', ['x11']],
]

if sys_windows == false
  engines += [['extn', []]]
else
  engines += [['win32', []]]
endif


foreach engine_conf : engines
  engine = engine_conf[0]
  build = true
  engine_deps = []

  if engine_conf[1].length() > 0
    build = efl_opt.get(engine_conf[1][0], get_option(engine_conf[1][0]))
  endif

  if build and full_static and ['cocoa', 'sdl', 'win32'].contains(engine)
    message('full-static: the ecore_evas engine ' + engine + ' is not linked in yet')
    build = false
  endif

  if build
    engine_include_dir = []
    engine_src = []

    config_h.set('BUILD_ECORE_EVAS_'+engine.to_upper(), '1')

    mod_full_name = engine
    mod_install_dir = join_paths(dir_lib, package_name, 'engines', engine, version_name)

    mod_builtin_id = 'ecore_evas_engines_' + engine
    mod_c_args = []
    if full_static
      mod_c_args += ['-DEINA_MODULE_BUILTIN=' + mod_builtin_id]
    endif

    subdir(join_paths('engines', engine))

    if full_static
      ecore_evas_builtin_modules += [[mod_builtin_id, 'ecore_evas/engines', mod_full_name,
                                      engine == 'extn', engine == 'extn', true, mod_target]]
    else
      module_files += join_paths(mod_install_dir, 'lib'+mod_full_name + '.' + sys_mod_extension)
    endif
  endif
endforeach


if efl_opt['vnc-server']
  mod_install_dir = join_paths(dir_lib, package_name, engine, version_name)

  mod_c_args = []
  if full_static
    mod_c_args += ['-DEINA_MODULE_BUILTIN=ecore_evas_vnc_server']
  endif

  subdir(join_paths('vnc_server'))

  if full_static
    ecore_evas_builtin_modules += [['ecore_evas_vnc_server', 'ecore_evas/vnc_server', 'vnc_server',
                                    true, true, true, mod_target]]
  endif
endif
