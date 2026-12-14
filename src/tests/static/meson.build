efl_static_smoke = executable('efl_static_smoke',
  'efl_static_smoke.c',
  dependencies : [efl_one]
)

#without the compiled-in theme the window needs one installed in the prefix
efl_static_smoke_gaps = ['--gaps', files('expected_gaps.txt')]
if not embed_theme
  efl_static_smoke_gaps += ['--gaps', files('expected_gaps_no_theme.txt')]
endif

#the gaps of what the build links as system libraries, see expected_gaps.txt
efl_static_gap_tags = []
if full_static_gl
  efl_static_gap_tags += ['--tag', 'gl']
endif
foreach system_option : get_option('full-static-system')
  efl_static_gap_tags += ['--tag', system_option]
endforeach

#what the binaries must not export of the bundled libraries, see expected_gaps.txt
efl_static_export_args = ['--nm', efl_nm.full_path()]
foreach bundled_lib : full_static_bundled_libs
  efl_static_export_args += ['--bundled-archive', bundled_lib]
endforeach

test('efl-static-gaps-tags', python3,
  args : [files('efl_static_check_tags.py')],
  timeout : 60
)

test('efl-static-smoke', python3,
  args : [
    files('efl_static_check.py'),
    '--binary', efl_static_smoke,
  ] + efl_static_smoke_gaps + efl_static_gap_tags + efl_static_export_args + [
    '--build-root', meson.build_root(),
    '--source-root', meson.source_root(),
    '--prefix', get_option('prefix'),
  ],
  timeout : 120
)

#the loaders that are separate modules in a normal build, and that the test
#has an image for
efl_static_loaders = []
foreach loader : ['png', 'jpeg', 'gif', 'webp', 'tiff', 'jp2k', 'eet']
  if not get_option('evas-loaders-disabler').contains(loader)
    efl_static_loaders += loader
  endif
endforeach

#the ecore_evas engines the build links in, under the names
#ecore_evas_engines_get() gives them
efl_static_ecore_evas_engines = []
if efl_opt['x11']
  efl_static_ecore_evas_engines += ['software_x11']
  if get_option('opengl') != 'none'
    efl_static_ecore_evas_engines += ['opengl_x11']
  endif
endif
if get_option('wl')
  efl_static_ecore_evas_engines += ['wayland_shm']
  if get_option('opengl') == 'es-egl'
    efl_static_ecore_evas_engines += ['wayland_egl']
  endif
endif
if get_option('drm')
  efl_static_ecore_evas_engines += ['drm']
  if get_option('opengl') != 'none'
    efl_static_ecore_evas_engines += ['gl_drm']
  endif
endif
if get_option('fb')
  efl_static_ecore_evas_engines += ['fb']
endif
if sys_windows == false
  efl_static_ecore_evas_engines += ['extn']
endif

#the ecore_evas modules and what ecore_evas.c looks up in each: <dir>=<symbol>,...
efl_static_ecore_evas_modules = []
if efl_opt['x11']
  x_symbols = ['ecore_evas_software_x11_new_internal',
               'ecore_evas_software_x11_pixmap_new_internal']
  if get_option('opengl') != 'none'
    x_symbols += ['ecore_evas_gl_x11_new_internal',
                  'ecore_evas_gl_x11_options_new_internal',
                  'ecore_evas_gl_x11_pixmap_new_internal']
  endif
  efl_static_ecore_evas_modules += ['x=' + ','.join(x_symbols)]
endif
if get_option('wl')
  wl_symbols = ['ecore_evas_wayland_shm_new_internal']
  if get_option('opengl') == 'es-egl'
    wl_symbols += ['ecore_evas_wayland_egl_new_internal']
  endif
  efl_static_ecore_evas_modules += ['wayland=' + ','.join(wl_symbols)]
endif
if get_option('drm')
  drm_symbols = ['ecore_evas_drm_new_internal']
  if get_option('opengl') != 'none'
    drm_symbols += ['ecore_evas_gl_drm_new_internal',
                    'ecore_evas_gl_drm_offscreen_new_internal']
  endif
  efl_static_ecore_evas_modules += ['drm=' + ','.join(drm_symbols)]
endif
if get_option('fb')
  efl_static_ecore_evas_modules += ['fb=ecore_evas_fb_new_internal']
endif
if sys_windows == false
  efl_static_ecore_evas_modules += ['extn=ecore_evas_extn_socket_new_internal,'
    + 'ecore_evas_extn_socket_events_block_set_internal,'
    + 'ecore_evas_extn_socket_events_block_get_internal,'
    + 'ecore_evas_extn_plug_new_internal']
endif

#the input method modules the build links in
efl_static_ecore_imf_modules = []
if efl_opt['x11']
  foreach imf_module : ['xim', 'ibus']
    if (not get_option('ecore-imf-loaders-disabler').contains(imf_module) and
        ((imf_module != 'ibus') or get_option('full-static-system').contains('ibus')))
      efl_static_ecore_imf_modules += [imf_module]
    endif
  endforeach
endif
if get_option('wl')
  efl_static_ecore_imf_modules += ['wayland']
endif

#the elementary modules and what elementary looks up in each: <name>=<symbol>,...
efl_static_elementary_modules = [
  'access_output=elm_modapi_init,elm_modapi_shutdown,out_read,out_read_done,'
    + 'out_cancel,out_done_callback_set',
  'prefs=elm_modapi_init,elm_modapi_shutdown',
]

#the emotion engines the build links in
efl_static_emotion_engines = []
if efl_opt['gstreamer']
  efl_static_emotion_engines += ['gstreamer1']
endif

#what the libraries with modules of their own need to be there
efl_static_optional_args = []
if get_option('eeze')
  efl_static_optional_args += ['-DEFL_STATIC_EEZE=1']
endif
if get_option('wl')
  efl_static_optional_args += ['-DEFL_STATIC_WL2=1']
endif
if get_option('drm')
  efl_static_optional_args += ['-DEFL_STATIC_DRM2=1']
endif
if get_option('buffer')
  efl_static_optional_args += ['-DEFL_STATIC_BUFFER=1']
endif
if full_static_xkbcommon
  efl_static_optional_args += ['-DEFL_STATIC_XKB=1']
endif
if full_static_libinput
  efl_static_optional_args += [
    '-DEFL_STATIC_LIBINPUT=1',
    '-DEFL_STATIC_LIBINPUT_QUIRKS_DIR="' + full_static_libinput_quirks_src + '"',
  ]
endif

#the ecore system modules the build links in
efl_static_ecore_system_modules = []
if sys_windows == false and sys_osx == false
  efl_static_ecore_system_modules += ['upower']
  if efl_opt['systemd']
    efl_static_ecore_system_modules += ['systemd']
  endif
endif

#the image savers that are modules the build links in, and that
#evas_common_save_image_to_file() finds by the extension of the file, which
#is their name
efl_static_savers = []
foreach module : efl_static_module_archives
  if module[0].startswith('evas_image_savers_')
    saver = module[0].substring(18)
    if ['webp', 'tgv', 'qoi', 'avif', 'jxl'].contains(saver)
      efl_static_savers += saver
    endif
  endif
endforeach

efl_static_modules_c_args = efl_static_optional_args + [
  '-DEFL_STATIC_LOADERS="' + ' '.join(efl_static_loaders) + '"',
  '-DEFL_STATIC_SAVERS="' + ' '.join(efl_static_savers) + '"',
  '-DEFL_STATIC_ECORE_EVAS_ENGINES="' + ' '.join(efl_static_ecore_evas_engines) + '"',
  '-DEFL_STATIC_ECORE_EVAS_MODULES="' + ' '.join(efl_static_ecore_evas_modules) + '"',
  '-DEFL_STATIC_ECORE_IMF_MODULES="' + ' '.join(efl_static_ecore_imf_modules) + '"',
  '-DEFL_STATIC_ELEMENTARY_MODULES="' + ' '.join(efl_static_elementary_modules) + '"',
  '-DEFL_STATIC_EMOTION_ENGINES="' + ' '.join(efl_static_emotion_engines) + '"',
  '-DEFL_STATIC_ECORE_SYSTEM_MODULES="' + ' '.join(efl_static_ecore_system_modules) + '"',
  '-DEFL_STATIC_GL_ENGINES="' + ' '.join(efl_static_gl_engines) + '"',
  '-DELM_STATIC_DATA_DIR="' + join_paths(meson.build_root(), 'data', 'elementary') + '"',
  '-DTESTS_ROOT_DIR="' + meson.source_root() + '"',
]

efl_static_modules = executable('efl_static_modules',
  'efl_static_modules.c',
  c_args : efl_static_modules_c_args,
  dependencies : [efl_one]
)

test('efl-static-modules', python3,
  args : [
    files('efl_static_check.py'),
    '--binary', efl_static_modules,
    '--gaps', files('expected_gaps.txt'),
    '--allow-unused-gaps',
  ] + efl_static_gap_tags + efl_static_export_args + [
    '--build-root', meson.build_root(),
    '--source-root', meson.source_root(),
    '--prefix', get_option('prefix'),
  ],
  timeout : 120
)

#the default theme is compiled in: found when nothing is installed, and the
#theme of the user is preferred
if embed_theme
  efl_static_theme = executable('efl_static_theme',
    'efl_static_theme.c',
    dependencies : [efl_one]
  )
  foreach theme_case : ['embedded', 'home', 'installed']
    test('efl-static-theme-' + theme_case, efl_static_theme,
      args : [theme_case, elm_default_theme],
      timeout : 60
    )
  endforeach
endif

test('efl-static-unique-symbols', python3,
  args : [
    files('efl_static_unique_symbols.py'),
    '--nm', efl_nm.full_path(),
    efl_one_lib,
  ],
  timeout : 120
)

#the symbols the bundled third party libraries of this configuration define
efl_static_bundled_symbols = [
  'inflate', 'deflate',
  'png_create_read_struct', 'png_create_write_struct',
  'jpeg_CreateDecompress', 'jpeg_start_compress',
  'FT_Init_FreeType', 'hb_shape', 'hb_ft_font_create',
  'fribidi_get_par_embedding_levels_ex', 'FcInit', 'XML_ParserCreate',
  'luaL_newstate', 'luaJIT_setmode', 'SSL_new', 'EVP_EncryptInit_ex',
  'dbus_bus_get', 'dbus_connection_send', 'mnt_new_table',
]
if not get_option('evas-loaders-disabler').contains('tiff')
  efl_static_bundled_symbols += ['TIFFOpen']
endif
if not get_option('evas-loaders-disabler').contains('webp')
  efl_static_bundled_symbols += ['WebPDecode', 'WebPAnimDecoderNewInternal']
endif
if not get_option('evas-loaders-disabler').contains('gif')
  efl_static_bundled_symbols += ['DGifOpen']
endif
if not get_option('evas-loaders-disabler').contains('jp2k')
  efl_static_bundled_symbols += ['opj_create_decompress']
endif
if full_static_xkbcommon
  efl_static_bundled_symbols += ['xkb_context_new']
endif
if full_static_xkbcommon and efl_opt['x11']
  efl_static_bundled_symbols += ['xkb_x11_keymap_new_from_device']
endif
if full_static_wayland
  efl_static_bundled_symbols += ['wl_display_connect', 'wl_display_create',
                                 'wl_cursor_theme_load', 'ffi_call']
endif
if full_static_libdrm
  efl_static_bundled_symbols += ['drmModeGetResources']
endif
if full_static_libinput
  efl_static_bundled_symbols += ['libevdev_new', 'mtdev_open', 'libinput_udev_create_context']
endif

test('efl-static-bundled', python3,
  args : [
    files('efl_static_bundled.py'),
    '--nm', efl_nm.full_path(),
    efl_one_lib,
  ] + efl_static_bundled_symbols,
  timeout : 120
)

efl_static_prefix_args = ['--nm', efl_nm.full_path()]
foreach module : efl_static_module_archives
  efl_static_prefix_args += ['--module', module[0], module[1]]
endforeach
test('efl-static-module-prefixes', python3,
  args : [files('efl_static_module_prefixes.py')] + efl_static_prefix_args,
  timeout : 120
)

test('efl-static-no-helpers', python3,
  args : [
    files('efl_static_no_helpers.py'),
    '--build-root', meson.build_root(),
    '--name',
    'efreetd', 'efreet_desktop_cache_create', 'efreet_icon_cache_create',
    'efreet_mime_cache_create', 'ethumbd', 'ethumbd_client', 'ethumbd_slave',
    'efl_debug', 'efl_debugd', 'efl_net_proxy_helper', 'bqmgr',
    'elementary_quicklaunch', 'elementary_run', 'exactness_inject',
    '--installed-suffix', 'org.enlightenment.Ethumb.service', 'ethumb.service',
  ],
  timeout : 60
)

#an application links the bundle through the installed efl-one.pc, which the
#test stages from the build
if not meson.is_cross_build()
  efl_static_consumer_args = [
    files('efl_static_pc_consumer.py'),
    '--build-root', meson.build_root(),
    '--meson', find_program('meson').full_path(),
    '--cflag=' + efl_beta_api_arg,
    '--program', files('efl_static_smoke.c'),
    '--program', files('efl_static_modules.c'),
  ]
  foreach cc_word : meson.get_compiler('c').cmd_array()
    efl_static_consumer_args += ['--cc', cc_word]
  endforeach
  #the packages efl-one.pc names are all that pkg-config may see, when the
  #build has no system library but libudev: nothing else can come in
  if (not full_static_gl) and (get_option('full-static-system').length() == 0)
    efl_static_consumer_args += ['--only-listed-pkgs']
    foreach system_pkg : efl_one_pc_requires
      efl_static_consumer_args += ['--system-pkg=' + system_pkg]
    endforeach
  endif
  if full_static_xkbcommon
    efl_static_consumer_args += ['--bundled-header=xkbcommon/xkbcommon.h']
  endif
  if full_static_wayland
    foreach header : ['wayland-util.h', 'wayland-version.h', 'wayland-client.h',
                      'wayland-client-core.h', 'wayland-client-protocol.h',
                      'wayland-server.h', 'wayland-server-core.h',
                      'wayland-server-protocol.h', 'wayland-cursor.h']
      efl_static_consumer_args += ['--bundled-header=' + header]
    endforeach
  endif
  if full_static_libinput
    efl_static_consumer_args += ['--libinput-quirks=' + full_static_libinput_quirks]
  endif
  foreach c_arg : efl_static_modules_c_args
    efl_static_consumer_args += ['--cflag=' + c_arg]
  endforeach

  test('efl-static-pc-consumer', python3,
    args : efl_static_consumer_args,
    depends : [efl_static_smoke, efl_static_modules],
    timeout : 300
  )
endif
