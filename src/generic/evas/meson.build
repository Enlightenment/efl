generic_loaders = [ 'pdf', 'ps', 'raw', 'rsvg', 'xcf' ]
evas_loader_python = import('python').find_installation()
evas_loader_copy = files('../../../meson/evas_loader_copy.py')

if get_option('gstreamer') == true
  generic_loaders += [ 'gst' ]
endif

generic_src = []
generic_deps = []

subdir('common')

common = static_library('evas_loader_common',
    generic_src,
    include_directories : config_dir,
    dependencies: [generic_deps, rt],
)

bin_ext=''
if sys_exe_extension == ''
  bin_ext='.'+sys_exe_extension
endif

foreach loader : generic_loaders
  generic_src = []
  generic_deps = []
  generic_support = []

  if get_option('evas-loaders-disabler').contains(loader) == false
    subdir(loader)

    tmp = executable('evas_image_loader.'+loader,
        generic_src,
        include_directories : config_dir + [include_directories('common')],
        link_with : common,
        dependencies: [eina, generic_deps],
        install_dir : join_paths(dir_lib, 'evas', 'utils'),
        install : true,
    )

    bin = join_paths(dir_lib, 'evas', 'utils', 'evas_image_loader.'+loader+bin_ext)
    evas_loader_map += [[bin, generic_support]]

    # The generic module looks up these extension names when run uninstalled.
    # Copies also work on Windows without permission to create symlinks.
    intree_names = []
    foreach ext : generic_support
      if ext != loader or sys_exe_extension != ''
        intree_names += 'evas_image_loader.'+ext
      endif
    endforeach
    if intree_names.length() > 0
      custom_target('evas_image_loader.'+loader+'-aliases',
        input : tmp,
        output : intree_names,
        command : [evas_loader_python, evas_loader_copy, '@INPUT@', '@OUTPUT@'],
        build_by_default : true,
      )
    endif
  else
    message('Image loader '+loader+' disabled')
  endif
endforeach
