pub_eo_file_target = []

pub_eo_files = [
  'efl_io_model.eo',
]

foreach eo_file : pub_eo_files
  # Both generated files are declared, so ninja knows the .eo.c exists and puts
  # it back if it goes missing. Only the header goes into the target list: the
  # .eo.c is #included by a hand-written source, and meson would otherwise
  # compile it alone, where it cannot see the types it needs. Indexing keeps
  # the dependency on the whole target.
  _eo_ct = custom_target('eolian_gen_' + eo_file,
    input : eo_file,
    output : [eo_file + '.h', eo_file + '.c'],
    depfile : eo_file + '.d',
    install : true,
    install_dir : [dir_package_include, false],
    command : eolian_gen + [ '-I', meson.current_source_dir(), eolian_include_directories,
                           '-o', 'h:' + join_paths(
                           meson.current_build_dir(), eo_file + '.h'),
                           '-o', 'c:' + join_paths(meson.current_build_dir(), eo_file + '.c'),
                           '-o', 'D:' + join_paths(meson.current_build_dir(), eo_file + '.d'),
                           '-e', 'EIO_API',
                           '-gchD', '@INPUT@'])
  pub_eo_file_target += _eo_ct[0]
endforeach

pub_eo_types_files = []

# Built and used by eio, never installed. Efl.Io.Model is what reaches files
# through Eo, and Efl.Io.Manager is its engine; Eio.Sentry wraps eio_monitor.
# The legacy eio_file_* and eio_monitor_* API they sit on stays. See each .eo
# for why it stays out.
priv_eo_files = [
  'efl_io_manager.eo',
  'eio_sentry.eo',
]

priv_eo_file_target = []
foreach eo_file : priv_eo_files
  # Both generated files are declared, so ninja knows the .eo.c exists and puts
  # it back if it goes missing. Only the header goes into the target list: the
  # .eo.c is #included by a hand-written source, and meson would otherwise
  # compile it alone, where it cannot see the types it needs. Indexing keeps
  # the dependency on the whole target.
  _eo_ct = custom_target('eolian_gen_' + eo_file,
    input : eo_file,
    output : [eo_file + '.h', eo_file + '.c'],
    depfile : eo_file + '.d',
    command : eolian_gen + [ '-I', meson.current_source_dir(), eolian_include_directories,
                           '-o', 'h:' + join_paths(meson.current_build_dir(), eo_file + '.h'),
                           '-o', 'c:' + join_paths(meson.current_build_dir(), eo_file + '.c'),
                           '-o', 'D:' + join_paths(meson.current_build_dir(), eo_file + '.d'),
                           '-e', 'EIO_API',
                           '-gchD', '@INPUT@'])
  priv_eo_file_target += _eo_ct[0]
endforeach

eolian_include_directories += ['-I', meson.current_source_dir()]

eio_header_src = [
  'Eio.h',
  'Eio_Legacy.h',
  'Eio_Eo.h',
  'eio_inline_helper.x'
]

eio_src = files([
  'eio_dir.c',
  'eio_eet.c',
  'eio_file.c',
  'efl_io_manager.c',
  'eio_sentry.c',
  'eio_main.c',
  'eio_map.c',
  'eio_monitor.c',
  'eio_monitor_poll.c',
  'eio_single.c',
  'eio_xattr.c',
  'efl_io_model.c',
  'efl_io_model_private.h',
  'eio_private.h',
  'eio_sentry_private.h'
])

linker_args = []

if sys_windows == true
  eio_src += files(['eio_monitor_win32.c'])
elif sys_osx == true
  eio_src += files(['eio_monitor_cocoa.c'])
  linker_args = [['-framework', 'CoreServices']]
elif sys_linux == true
  eio_src += files(['eio_monitor_inotify.c'])
elif sys_bsd == true
  eio_src += files(['eio_monitor_kevent.c'])
endif

eio_deps = [ecore, ecore_file, eet, eo, eina, efl, emile, efreet]
eio_pub_deps = [eina, eet]
eio_ext_deps = [m]

eio_lib = library('eio',
    eio_src, pub_eo_file_target, priv_eo_file_target,
    dependencies: eio_deps + eio_pub_deps + eio_ext_deps,
    include_directories : config_dir + [include_directories('.')],
    install: true,
    c_args : [package_c_args, '-DEIO_BUILD'],
    link_args : linker_args,
    version : meson.project_version()
)

eio = declare_dependency(
  include_directories: [include_directories('.')],
  link_with: eio_lib,
  sources : pub_eo_file_target + priv_eo_file_target,
  dependencies: eio_pub_deps,
)


if get_option('install-eo-files')
  install_data(pub_eo_files + pub_eo_types_files,
    install_dir: join_paths(eolian_include_dir, package_version_name)
  )
endif

install_headers(eio_header_src,
  install_dir : dir_package_include,
)
