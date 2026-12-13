# Only the library of libinput, as a static library, taken from the
# meson.build of the release: no tools, no tests, no documentation, no
# libwacom, no plugins. The device quirks are read from the datadir option,
# which the caller sets to where it installs them; the local overrides from
# the sysconfdir option.
#
# The source list is copied from the meson.build of the release: its
# variables src_libfilter, src_libinput, src_libinput_util and src_libquirks
# make src_libinput below. Compare them with this list on every version bump.
project('libinput', 'c',
  version : '1.32.0',
  license : 'MIT/Expat',
  default_options : ['c_std=gnu99'],
  meson_version : '>= 0.64.0',
)

libinput_version = meson.project_version().split('.')

dir_data = get_option('prefix') / get_option('datadir') / 'libinput'
dir_etc = get_option('prefix') / get_option('sysconfdir')

cc = meson.get_compiler('c')
add_project_arguments(cc.get_supported_arguments([
  '-Wno-error=deprecated-declarations',
  '-fvisibility=hidden',
]), language : 'c')

config_h = configuration_data()
config_h.set_quoted('HTTP_DOC_LINK', 'https://wayland.freedesktop.org/libinput/doc/@0@'.format(meson.project_version()))
config_h.set('_GNU_SOURCE', '1')
config_h.set('HAVE_MTDEV', 1)

prefix = '''#define _GNU_SOURCE 1
#include <assert.h>
'''
if cc.get_define('static_assert', prefix : prefix) == ''
  config_h.set('static_assert(...)', '/* */')
endif
if cc.has_header_symbol('dirent.h', 'versionsort', prefix : prefix)
  config_h.set('HAVE_VERSIONSORT', '1')
endif
if cc.get_define('SYS_pidfd_open', prefix : '#include <sys/syscall.h>') != ''
  config_h.set('HAVE_PIDFD_OPEN', '1')
endif
if cc.has_function('sigabbrev_np', prefix : '#define _GNU_SOURCE 1\n#include <string.h>')
  config_h.set('HAVE_SIGABBREV_NP', '1')
endif
if not cc.has_header_symbol('errno.h', 'program_invocation_short_name', prefix : prefix)
  if cc.has_header_symbol('stdlib.h', 'getprogname')
    config_h.set('program_invocation_short_name', 'getprogname()')
  endif
endif
if cc.has_header('xlocale.h')
  config_h.set('HAVE_XLOCALE_H', '1')
endif
if cc.compiles('''
#include <time.h>

void func() { auto foo = gmtime(NULL); foo->tm_sec = 0; }
''', name : 'has C23 auto keyword')
  config_h.set('HAVE_C23_AUTO', '1')
endif
if cc.links('''
#include <locale.h>
void main(void) { newlocale(LC_NUMERIC_MASK, "C", (locale_t)0); }
''', name : 'locale.h')
  config_h.set('HAVE_LOCALE_H', '1')
endif
if not cc.has_header_symbol('sys/ptrace.h', 'PTRACE_ATTACH', prefix : prefix)
  config_h.set('PTRACE_ATTACH', 'PT_ATTACH')
  config_h.set('PTRACE_CONT', 'PT_CONTINUE')
  config_h.set('PTRACE_DETACH', 'PT_DETACH')
endif
if not cc.has_header_symbol('sys/epoll.h', 'epoll_create1', prefix : prefix)
  error('libinput needs epoll')
endif

config_h.set_quoted('LIBINPUT_QUIRKS_DIR', dir_data)
config_h.set_quoted('LIBINPUT_QUIRKS_OVERRIDE_FILE', dir_etc / 'libinput' / 'local-overrides.quirks')
config_h.set_quoted('LIBINPUT_QUIRKS_SRCDIR', meson.current_source_dir() / 'quirks')
config_h.set_quoted('LIBINPUT_PLUGIN_LIBDIR', get_option('prefix') / get_option('libdir') / 'libinput' / 'plugins')
config_h.set_quoted('LIBINPUT_PLUGIN_ETCDIR', dir_etc / 'libinput' / 'plugins')
configure_file(output : 'config.h', configuration : config_h)

dep_udev = dependency('libudev')
dep_libevdev = dependency('libevdev', version : '>= 1.10.0')
dep_mtdev = dependency('mtdev', version : '>= 1.1.0')
dep_lm = cc.find_library('m', required : false)
dep_rt = cc.find_library('rt', required : false)

includes_include = include_directories('include')

libinput_version_h = configure_file(
  input : 'src/libinput-version.h.in',
  output : 'libinput-version.h',
  configuration : {
    'LIBINPUT_VERSION_MAJOR' : libinput_version[0],
    'LIBINPUT_VERSION_MINOR' : libinput_version[1],
    'LIBINPUT_VERSION_MICRO' : libinput_version[2],
    'LIBINPUT_VERSION' : meson.project_version(),
  },
)

src_libinput = files(
  'src/filter.c',
  'src/filter-custom.c',
  'src/filter-flat.c',
  'src/filter-low-dpi.c',
  'src/filter-mouse.c',
  'src/filter-touchpad.c',
  'src/filter-touchpad-flat.c',
  'src/filter-touchpad-x230.c',
  'src/filter-tablet.c',
  'src/filter-trackpoint.c',
  'src/filter-trackpoint-flat.c',
  'src/libinput.c',
  'src/libinput-plugin.c',
  'src/libinput-plugin-button-debounce.c',
  'src/libinput-plugin-mouse-wheel.c',
  'src/libinput-plugin-mouse-wheel-lowres.c',
  'src/libinput-plugin-mtdev.c',
  'src/libinput-plugin-tablet-double-tool.c',
  'src/libinput-plugin-tablet-eraser-button.c',
  'src/libinput-plugin-tablet-forced-tool.c',
  'src/libinput-plugin-tablet-proximity-timer.c',
  'src/libinput-private-config.c',
  'src/evdev.c',
  'src/evdev-fallback.c',
  'src/evdev-plugin.c',
  'src/evdev-totem.c',
  'src/evdev-middle-button.c',
  'src/evdev-mt-touchpad.c',
  'src/evdev-mt-touchpad-tap.c',
  'src/evdev-mt-touchpad-thumb.c',
  'src/evdev-mt-touchpad-buttons.c',
  'src/evdev-mt-touchpad-circular-scroll.c',
  'src/evdev-mt-touchpad-edge-scroll.c',
  'src/evdev-mt-touchpad-gestures.c',
  'src/evdev-tablet.c',
  'src/evdev-tablet-pad.c',
  'src/evdev-tablet-pad-leds.c',
  'src/path-seat.c',
  'src/udev-seat.c',
  'src/timer.c',
  'src/util-libinput.c',
  'src/quirks.c',
  'src/util-files.c',
  'src/util-list.c',
  'src/util-ratelimit.c',
  'src/util-strings.c',
  'src/util-prop-parsers.c',
)

libinput_lib = static_library('input',
  src_libinput,
  include_directories : [include_directories('.'), includes_include],
  dependencies : [dep_mtdev, dep_udev, dep_libevdev, dep_lm, dep_rt],
)

libinput_dep = declare_dependency(
  link_with : libinput_lib,
  include_directories : include_directories('src'),
  dependencies : [dep_mtdev, dep_udev, dep_libevdev, dep_lm, dep_rt],
  version : meson.project_version(),
)
meson.override_dependency('libinput', libinput_dep)

#where the release keeps its quirks, for the parent to install and to test with
libinput_quirks_dir = meson.current_source_dir() / 'quirks'
