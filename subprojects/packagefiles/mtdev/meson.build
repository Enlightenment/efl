project('mtdev', 'c',
  version : '1.1.7',
  license : 'MIT',
  meson_version : '>= 0.64.0',
)

#the library of the autotools build, without the tests and the installed files
mtdev_lib = library('mtdev',
  'src/caps.c',
  'src/core.c',
  'src/iobuf.c',
  'src/match.c',
  'src/match_four.c',
  include_directories : include_directories('include', 'src'),
)

mtdev_dep = declare_dependency(
  link_with : mtdev_lib,
  include_directories : include_directories('include'),
  version : meson.project_version(),
)
meson.override_dependency('mtdev', mtdev_dep)
