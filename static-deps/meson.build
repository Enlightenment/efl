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

#libdbus for eldbus, without the daemon, the tools and their tests. The
#session bus address comes from the environment as always, and the system
#bus is where the host keeps it, not under the prefix of EFL. Without the
#daemon, libdbus needs no XML parser
dbus_project = subproject('dbus',
  default_options : [
    'default_library=static',
    'message_bus=false',
    'tools=false',
    'modular_tests=disabled',
    'installed_tests=false',
    'x11_autolaunch=disabled',
    'selinux=disabled',
    'apparmor=disabled',
    'systemd=disabled',
    'launchd=disabled',
    'doxygen_docs=disabled',
    'ducktype_docs=disabled',
    'xml_docs=disabled',
    'runtime_dir=/run',
    'system_socket=/run/dbus/system_bus_socket',
  ],
)
full_static_bundled_libs += dbus_project.get_variable('libdbus')

#libmount for eeze (it reads the mount table and mounts disks), with the
#libblkid it needs, and none of the util-linux programs. The list is every
#build-* option of util-linux 2.42.4 but the two libraries, and every feature
#that pulls a host library in (systemd, udev, ncurses, readline, nls...),
#disabled: auto_features does not reach a subproject, so an option left out
#would build its library and use the host's. Check the list with
#meson_options.txt when the wrap is bumped. A patch of the wrap builds
#libblkid static only, as it defines both flavours and libmount would link
#the shared one
util_linux_options = ['default_library=static', 'program-tests=false']
foreach util_linux_option : [
  'nls', 'build-python', 'build-pylibmount', 'build-libuuid', 'build-liblastlog2',
  'build-pam-lastlog2', 'build-libsmartcols', 'build-libfdisk', 'build-libmount-udev-support',
  'build-bash-completion', 'systemd', 'selinux', 'audit', 'smack', 'cryptsetup',
  'econf', 'magic', 'libutil', 'libutempter', 'libuser', 'readline', 'ncurses',
  'ncursesw', 'tinfo', 'slang', 'btrfs', 'translate-docs', 'sysvinit',
  'build-fdisks', 'build-mount', 'build-swapon', 'build-swapoff', 'build-chcpu',
  'build-losetup', 'build-zramctl', 'build-lsns', 'build-mkfs', 'build-fsck',
  'build-partx', 'build-script', 'build-scriptutils', 'build-bits', 'build-col',
  'build-colcrt', 'build-colrm', 'build-rev', 'build-uuidd', 'build-choom',
  'build-isosize', 'build-waitpid', 'build-wipefs', 'build-mountpoint',
  'build-fallocate', 'build-unshare', 'build-nsenter', 'build-setpriv',
  'build-hardlink', 'build-eject', 'build-agetty', 'build-cramfs', 'build-bfs',
  'build-minix', 'build-fdformat', 'build-blockdev', 'build-hwclock',
  'build-lslogins', 'build-wdctl', 'build-cal', 'build-logger', 'build-look',
  'build-mcookie', 'build-namei', 'build-whereis', 'build-lsblk', 'build-lslocks',
  'build-findmnt', 'build-lsfd', 'build-switch_root', 'build-pivot_root',
  'build-flock', 'build-lsmem', 'build-lsirq', 'build-irqtop', 'build-chmem',
  'build-ipcmk', 'build-ipcrm', 'build-ipcs', 'build-rfkill', 'build-tunelp',
  'build-fstrim', 'build-dmesg', 'build-ctrlaltdel', 'build-exch', 'build-fsfreeze',
  'build-blkdiscard', 'build-blkzone', 'build-blkpr', 'build-ldattach',
  'build-rtcwake', 'build-setarch', 'build-kill', 'build-last', 'build-utmpdump',
  'build-line', 'build-mesg', 'build-raw', 'build-rename', 'build-vipw',
  'build-newgrp', 'build-chfn-chsh', 'build-login', 'build-nologin',
  'build-sulogin', 'build-su', 'build-runuser', 'build-ul', 'build-more',
  'build-pg', 'build-pipesz', 'build-fadvise', 'build-enosys', 'build-lsclocks',
  'build-getopt', 'build-setterm', 'build-schedutils', 'build-wall', 'build-write',
  'build-hexdump', 'build-findfs', 'build-getino', 'build-copyfilerange',
  'build-plymouth-support',
]
  util_linux_options += util_linux_option + '=disabled'
endforeach
util_linux_project = subproject('util-linux',
  default_options : util_linux_options,
)
full_static_bundled_libs += [
  util_linux_project.get_variable('lib_mount'),
  util_linux_project.get_variable('lib_blkid_static'),
  util_linux_project.get_variable('lib_common'),
]

#The directory of the xkbcommon wrap (its "directory" key, the one place that
#names it), and where the quirks of libinput are installed and read: both the
#install of meson.build and the compiled-in path of the library come from here
full_static_xkbcommon_dir = join_paths('subprojects', 'libxkbcommon-xkbcommon-1.11.0')
full_static_libinput_datadir = join_paths(get_option('datadir'), 'efl-one')
full_static_libinput_quirks = join_paths(get_option('prefix'), full_static_libinput_datadir,
                                         'libinput')

full_static_xkbcommon = (get_option('wl') or get_option('drm') or
                         get_option('wl-deprecated') or get_option('drm-deprecated'))
full_static_libinput = get_option('drm') or get_option('drm-deprecated')

#The image libraries of the loaders that are enabled: a loader that is
#disabled brings none of its library in
loaders_disabled = get_option('evas-loaders-disabler')

#libtiff takes zlib and libjpeg from the ones above, and nothing else: the
#codecs of the other libraries (jbig, lerc, lzma, webp, zstd) are left out,
#so that none of them stays a system dependency of the tiff loader
if not loaders_disabled.contains('tiff')
  libtiff_project = subproject('libtiff',
    default_options : [
      'default_library=static',
      'jbig=disabled',
      'jpeg=enabled',
      'lerc=disabled',
      'lzma=disabled',
      'webp=disabled',
      'zlib=enabled',
      'zstd=disabled',
    ],
  )
  full_static_bundled_libs += libtiff_project.get_variable('tiff4_lib')
endif

#libwebp and its demuxer (animations), which is what the webp loader and
#saver use, with the sharpyuv library the encoder needs
if not loaders_disabled.contains('webp')
  libwebp_project = subproject('libwebp',
    default_options : [
      'default_library=static',
      'libsharpyuv=enabled',
      'libwebp=enabled',
      'libwebpdemux=enabled',
      'libwebpmux=disabled',
      'libwebpdecoder=disabled',
      'cwebp=disabled',
      'dwebp=disabled',
      'webpinfo=disabled',
      'webpmux=disabled',
    ],
  )
  full_static_bundled_libs += [
    libwebp_project.get_variable('webp_lib'),
    libwebp_project.get_variable('webpdemux_lib'),
    libwebp_project.get_variable('sharpyuv_lib'),
  ]
endif

if not loaders_disabled.contains('gif')
  giflib_project = subproject('giflib',
    default_options : ['default_library=static', 'progs=disabled', 'tests=disabled'],
  )
  full_static_bundled_libs += giflib_project.get_variable('gif_lib')
endif

if not loaders_disabled.contains('jp2k')
  libopenjp2_project = subproject('libopenjp2',
    default_options : [
      'default_library=static',
      'build_codec_apps=false',
      'build_unit_tests=false',
      'build_jpip=false',
      'build_jpip_server=false',
      'build_viewer=disabled',
      'bin_png=disabled',
      'bin_tiff=disabled',
      'bin_lcms2=disabled',
    ],
  )
  full_static_bundled_libs += libopenjp2_project.get_variable('openjp2_lib')
endif

#The input libraries. xkbcommon compiles the key maps of the host, from
#the rules of xkeyboard-config where distributions install them (not under
#the prefix of EFL). Its tools, wayland utilities and registry are not built.
#With x11 in -Dfull-static-system efl_canvas_wl asks for the X11 part of it
#too, which calls xkb_x11_*: the wrap is patched to build only the objects of
#that part, as its sources repeat some of the ones of the library
if full_static_xkbcommon
  xkbcommon_project = subproject('libxkbcommon',
    default_options : [
      'default_library=static',
      'xkb-config-root=/usr/share/X11/xkb',
      'xkb-config-extra-path=/etc/xkb',
      'x-locale-root=/usr/share/X11/locale',
      'enable-tools=false',
      'enable-x11=' + (efl_opt['x11'] ? 'true' : 'false'),
      'enable-docs=false',
      'enable-wayland=false',
      'enable-xkbregistry=false',
      'enable-bash-completion=false',
    ],
  )
  full_static_bundled_libs += xkbcommon_project.get_variable('libxkbcommon')
  if efl_opt['x11']
    full_static_bundled_libs += xkbcommon_project.get_variable('libxkbcommon_x11_objects')
  endif
endif

#libinput reads its device quirks from the data directory of EFL, where
#they are installed (see meson.build), as the quirks of the host are those
#of the older libinput of the host, which the library refuses. Its local
#overrides are an administrator setting, in /etc. It has no libwacom (tablets
#are identified without it). libudev is the one of the system: no wrap
#provides it. mtdev has no meson build, the wrap has one
if full_static_libinput
  mtdev_project = subproject('mtdev', default_options : ['default_library=static'])
  full_static_bundled_libs += mtdev_project.get_variable('mtdev_lib')

  libevdev_project = subproject('libevdev',
    default_options : [
      'default_library=static',
      'tests=disabled',
      'tools=disabled',
      'documentation=disabled',
    ],
  )
  full_static_bundled_libs += libevdev_project.get_variable('lib_libevdev')
  meson.override_dependency('libevdev', libevdev_project.get_variable('dep_libevdev'))

  libinput_project = subproject('libinput',
    default_options : [
      'default_library=static',
      'datadir=' + full_static_libinput_datadir,
      'sysconfdir=/etc',
    ],
  )
  full_static_bundled_libs += libinput_project.get_variable('libinput_lib')
  full_static_libinput_quirks_src = libinput_project.get_variable('libinput_quirks_dir')
endif

#wayland and libdrm are the ones of the system while the GL drivers are
#(Mesa links them, and an application that mixes two copies of libwayland
#breaks). Without GL they are compiled from source. Only the libraries
#the build uses come in, and the wayland-scanner of the subproject, built
#for the build machine, generates the protocol code. wayland-protocols stays
#a package of the system: it is the XML of the protocols and nothing else.
#libffi is what libwayland builds on.
full_static_wayland = (not full_static_gl) and (get_option('wl') or
                       get_option('wl-deprecated') or get_option('drm-deprecated'))
full_static_libdrm = (not full_static_gl) and (get_option('drm') or get_option('drm-deprecated'))

if full_static_wayland
  libffi_project = subproject('libffi',
    default_options : [
      'default_library=static',
      'tests=false',
      'doc=false',
      'ffi-debug=false',
      'purify_safety=false',
      'pax_emutramp=false',
    ],
  )
  full_static_bundled_libs += libffi_project.get_variable('ffi_lib')

  wayland_project = subproject('wayland',
    default_options : [
      'default_library=static',
      'libraries=true',
      'scanner=true',
      'tests=false',
      'documentation=false',
      'dtd_validation=false',
    ],
  )
  full_static_bundled_libs += [
    wayland_project.get_variable('wayland_protocol'),
    wayland_project.get_variable('wayland_client'),
    wayland_project.get_variable('wayland_server'),
    wayland_project.get_variable('wayland_cursor'),
  ]
endif

#the core of libdrm, not the drivers' own libraries (the GPU drivers are
#Mesa's, and EFL uses none of them)
if full_static_libdrm
  libdrm_project = subproject('libdrm',
    default_options : [
      'default_library=static',
      'intel=disabled',
      'radeon=disabled',
      'amdgpu=disabled',
      'nouveau=disabled',
      'vmwgfx=disabled',
      'omap=disabled',
      'exynos=disabled',
      'freedreno=disabled',
      'tegra=disabled',
      'vc4=disabled',
      'etnaviv=disabled',
      'cairo-tests=disabled',
      'man-pages=disabled',
      'valgrind=disabled',
      'freedreno-kgsl=false',
      'install-test-programs=false',
      'udev=false',
      'tests=false',
    ],
  )
  full_static_bundled_libs += libdrm_project.get_variable('libdrm')
endif

#A plain "meson test" runs the tests of EFL only: the tests of a subproject
#are in a suite named after it, and a failure of a third party test on some
#host must not turn the gate red. They still run with --suite <name>.
#Every subproject() above goes in this list.
full_static_bundled_names = [
  'zlib', 'libpng', 'libjpeg-turbo', 'freetype2', 'harfbuzz', 'fribidi',
  'expat', 'fontconfig', 'luajit', 'openssl', 'dbus', 'util-linux',
  'libtiff', 'libwebp', 'giflib', 'libopenjp2', 'libxkbcommon', 'mtdev',
  'libevdev', 'libinput', 'libffi', 'wayland', 'libdrm',
]
add_test_setup('eflonly',
  exclude_suites : full_static_bundled_names,
  is_default : true,
)
