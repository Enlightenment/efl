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
full_static_meson_min = '1.11.0'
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

#the text libraries. freetype is built without harfbuzz (they would need
#each other) and harfbuzz with freetype. PNG gives freetype the color
#bitmap fonts (emoji), the zlib it reads compressed fonts with is the one
#above; EFL has no use for brotli or bzip2 fonts
freetype_project = subproject('freetype2',
  default_options : [
    'default_library=static',
    'tests=disabled',
    'harfbuzz=disabled',
    'zlib=system',
    'png=enabled',
    'brotli=disabled',
    'bzip2=disabled',
  ],
)
full_static_bundled_libs += freetype_project.get_variable('ft2_lib')

harfbuzz_project = subproject('harfbuzz',
  default_options : [
    'default_library=static',
    'freetype=enabled',
    'glib=disabled',
    'gobject=disabled',
    'cairo=disabled',
    'chafa=disabled',
    'icu=disabled',
    'subset=disabled',
    'raster=disabled',
    'vector=disabled',
    'tests=disabled',
    'docs=disabled',
    'introspection=disabled',
    'utilities=disabled',
  ],
)
full_static_bundled_libs += harfbuzz_project.get_variable('libharfbuzz')

fribidi_project = subproject('fribidi',
  default_options : [
    'default_library=static',
    'docs=false',
    'bin=false',
    'tests=false',
  ],
)
full_static_bundled_libs += fribidi_project.get_variable('libfribidi')

expat_project = subproject('expat',
  default_options : [
    'default_library=static',
    'build_tests=false',
  ],
)
full_static_bundled_libs += expat_project.get_variable('libexpat')

#fontconfig reads the configuration and the cache of the host: the
#directories are fixed to where distributions put them, not derived from the
#prefix of EFL, so that the fonts of the system are found
fontconfig_project = subproject('fontconfig',
  default_options : [
    'default_library=static',
    'tools=disabled',
    'tests=disabled',
    'doc=disabled',
    'nls=disabled',
    'cache-build=disabled',
    'xml-backend=expat',
    'baseconfig-dir=/etc/fonts',
    'config-dir=/etc/fonts/conf.d',
    'cache-dir=/var/cache/fontconfig',
  ],
)
full_static_bundled_libs += fontconfig_project.get_variable('libfontconfig')
#the fontconfig wrap only provides its dependency to a lookup that finds no
#system copy, so the override is made here
meson.override_dependency('fontconfig', fontconfig_project.get_variable('fontconfig_dep'))

#LuaJIT for the edje scripts and the evas filters, without its command line
#interpreter. Its build runs tools on the build machine, which is why
#full-static refuses a cross build
luajit_project = subproject('luajit',
  default_options : ['default_library=static', 'luajit=false'],
)
full_static_bundled_libs += luajit_project.get_variable('luajit_static_lib')

#OpenSSL for emile and ecore_con, without its command line tool. The wrap
#looks for the certificates in /etc/ssl, where the host keeps them (the
#OPENSSLDIR of Linux builds), not under the prefix of EFL
openssl_project = subproject('openssl',
  default_options : ['default_library=static'],
)
full_static_bundled_libs += [
  openssl_project.get_variable('libcrypto_lib'),
  openssl_project.get_variable('libssl_lib'),
]
