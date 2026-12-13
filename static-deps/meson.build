#The third party libraries full-static compiles from source, as static
#subprojects. This runs before anything asks for a dependency: once a
#subproject has registered one (meson.override_dependency, or a [provide]
#section of its wrap), every later dependency('<name>') of the tree gets the
#subproject's copy and never a system one.
#
#The libraries are installed with the build only through libefl-one.a: install
#with --skip-subprojects, the efl-full-static-install subproject fails the
#install that does not.
#
#To add a library: one subproject() call with the smallest options EFL uses,
#its static library targets appended to full_static_bundled_libs, and its
#symbols added to efl_static_bundled_symbols in src/tests/static/meson.build.

#the highest meson_version of the wraps in subprojects/
full_static_meson_min = '0.64.0'
if meson.version().version_compare('<' + full_static_meson_min)
  error('full-static needs meson >= ' + full_static_meson_min + ' for its subprojects')
endif

#the static library targets linked whole into efl-one
full_static_bundled_libs = []

#The libraries live in libefl-one.a: a plain "meson install" would also put
#their headers, static libraries and .pc files in the prefix, where they
#shadow the development packages of the system. This subproject only
#refuses that install: meson skips its install script with --skip-subprojects
subproject('efl-full-static-install')
summary({'install' : 'meson install --skip-subprojects'}, section : 'full-static')

zlib_project = subproject('zlib',
  default_options : ['default_library=static', 'tests=disabled'],
)
full_static_bundled_libs += zlib_project.get_variable('zlib')

libpng_project = subproject('libpng',
  default_options : ['default_library=static', 'tests=false'],
)
full_static_bundled_libs += libpng_project.get_variable('libpng')

#EFL uses the libjpeg API, not the TurboJPEG one
libjpeg_project = subproject('libjpeg-turbo',
  default_options : ['default_library=static', 'tests=disabled', 'turbojpeg=disabled'],
)
full_static_bundled_libs += libjpeg_project.get_variable('jpeg')
