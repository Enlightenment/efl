generic_src = files([
  'emotion_gstreamer.h',
  'emotion_gstreamer.c',
  'emotion_alloc.c',
  'emotion_convert.c',
  'emotion_sink.c'
])

generic_deps = [
  dependency('gstreamer-1.0'),
  dependency('gstreamer-plugins-base-1.0'),
  dependency('gstreamer-video-1.0'),
  dependency('gstreamer-audio-1.0'),
  dependency('gstreamer-tag-1.0'),
  dependency('gstreamer-pbutils-1.0'),
  ]

# This module registers a GType, and a GType can never be unregistered. The
# name it registers is a string inside this shared object, and GLib keeps
# the pointer for the life of the process. Unloading the module unmaps the
# string while GLib is still holding it, and the next load walks the same
# hash bucket and reads through it. Tell the linker not to unload.
gstreamer1_link_args = []
if cc.has_link_argument('-Wl,-z,nodelete')
  gstreamer1_link_args += '-Wl,-z,nodelete'
endif

mod_deps = generic_deps
if full_static
  #the sources of a dependency are compiled in the library that owns it
  mod_deps = []
  foreach dep : generic_deps
    mod_deps += dep.partial_dependency(compile_args : true, includes : true)
  endforeach
  efl_one_deps += generic_deps
  gstreamer1_link_args = []
endif

mod_target = build_target(emotion_loader,
    generic_src,
    target_type : efl_module_type,
    include_directories : config_dir,
    dependencies: [eina, evas, emotion, mod_deps],
    install: not full_static,
    install_dir : mod_install_dir,
    c_args : mod_c_args,
    link_args : gstreamer1_link_args,
    name_suffix : efl_module_suffix
)
