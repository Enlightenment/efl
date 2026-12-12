
#each module meson file sets mod_target, and the parent adds it to the
#static table
mod_c_args = []
if full_static
  mod_c_args += ['-DEINA_MODULE_BUILTIN=ecore_buffer_shm']
endif
subdir('shm')
if full_static
  ecore_buffer_builtin_modules += [['ecore_buffer_shm', 'ecore_buffer/modules', 'shm', true, true,
                                    false, mod_target]]
endif

#common dri packages
libtbm = dependency('libtbm', required: false)

if libtbm.found() == true
  libdri2 = dependency('libdri2', required: false)
  if libdri2.found()
    mod_c_args = []
    if full_static
      mod_c_args += ['-DEINA_MODULE_BUILTIN=ecore_buffer_x11_dri2']
    endif
    subdir('x11_dri2')
    if full_static
      ecore_buffer_builtin_modules += [['ecore_buffer_x11_dri2', 'ecore_buffer/modules', 'x11_dri2',
                                        true, true, false, mod_target]]
    endif
  endif

  xshmfence = dependency('xshmfence', required: false)
  xcb = dependency('xcb', required: false)
  x11_xcb = dependency('x11_xcb', required: false)
  xcb_sync = dependency('xcb_sync', required: false)
  xcb_dri3 = dependency('xcb_dri3', required: false)
  if xshmfence.found() == true and xcb.found() == true and x11_xcb.found() and xcb_sync.found() and xcb_dri3.found()
    mod_c_args = []
    if full_static
      mod_c_args += ['-DEINA_MODULE_BUILTIN=ecore_buffer_x11_dri3']
    endif
    subdir('x11_dri3')
    if full_static and mod_targets.length() > 0
      ecore_buffer_builtin_modules += [['ecore_buffer_x11_dri3', 'ecore_buffer/modules', 'x11_dri3',
                                        true, true, false, mod_targets[0]]]
    endif
  endif
endif
