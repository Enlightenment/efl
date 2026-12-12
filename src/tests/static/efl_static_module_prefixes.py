#!/usr/bin/env python3
"""Fail when a module of the full-static archive defines a global without its prefix.

The modules of an EFL instance are linked in one archive, where a global of
a module is visible to every other module and to the application. Each
module archive may only define globals that start with a prefix of its own
family (one leading underscore is ignored). The names generated for the
built-in table (_eina_module_builtin_*) are always accepted.

A module not listed in PREFIXES fails the test: add its prefixes there.
"""

import argparse
import subprocess
import sys

#nm types of a strong definition in a code, data, bss or common section
DEFINITIONS = frozenset('TDBRCSAGV')

#module id (the one the build gives -DEINA_MODULE_BUILTIN) -> allowed prefixes
PREFIXES = {
    'evas_engines_buffer': ('evas_buffer_', 'evas_engine_buffer'),
    'evas_engines_drm': ('eng_drm_', 'evas_engine_drm'),
    'evas_engines_fb': ('eng_fb_', 'evas_engine_fb'),
    'evas_engines_software_x11': ('evas_software_xlib_', 'evas_xlib_',
                                  'evas_engine_software_x11',
                                  'evas_engine_soft_x11'),
    'evas_engines_wayland_shm': ('eng_wl_shm_', 'evas_engine_wayland_shm',
                                 'evas_engine_way_shm'),
    'evas_engines_gl_x11': ('gl_x11_', 'eng_gl_x11_', 'evas_engine_gl_x11',
                            'evas_engine_GL_X11'),
    'evas_engines_wayland_egl': ('wl_egl_', 'eng_wl_egl_',
                                 'evas_engine_wayland_egl',
                                 'evas_engine_wl_egl'),
    'evas_engines_gl_drm': ('gl_drm_', 'eng_gl_drm_', 'evas_engine_gl_drm'),
    #the code the GL engines share, named after the GL families it grew from
    'evas_engines_gl_generic': ('evas_gl_', 'evgl_', 'evas_engine_gl_generic',
                                'evas_ector_gl_', 'evas_engine_GL',
                                'eglsym_', 'glsym_',
                                'gl_ext_', 'gles1_ext_', 'gles3_ext_',
                                'egl_ext_', 'gl_filter_', 'secsym_'),
    'ecore_evas_vnc_server': ('ecore_evas_',),
    'ecore_imf_xim': ('ecore_imf_xim_',),
    'ecore_imf_ibus': ('ecore_imf_ibus_',),
    'ecore_imf_wayland': ('ecore_imf_wayland_',),
    'elementary_access_output': ('elm_modapi_',),
    'elementary_prefs': ('elm_prefs_', 'elm_modapi_'),
    'emotion_gstreamer1': ('emotion_gstreamer', 'emotion_video_sink_'),
    'eeze_sensor_fake': ('eeze_sensor_fake_',),
    'eeze_sensor_udev': ('eeze_sensor_udev_',),
    'ecore_buffer_shm': ('ecore_buffer_shm_',),
    'ecore_buffer_x11_dri2': ('ecore_buffer_x11_dri2_',),
    'ecore_buffer_x11_dri3': ('ecore_buffer_x11_dri3_',),
    'ecore_wl2_engines_dmabuf': ('ecore_wl2_surface_module_dmabuf',
                                 'ecore_wl2_dmabuf_'),
}

#families of modules that are named after the module they implement
FAMILY_PREFIXES = (
    ('evas_image_loaders_', lambda n: ('evas_image_load',)),
    ('evas_image_savers_', lambda n: ('evas_image_save',)),
    ('evas_vg_loaders_', lambda n: ('evas_vg_load',)),
    ('evas_vg_savers_', lambda n: ('evas_vg_save',)),
    ('ecore_evas_engines_', lambda n: ('ecore_evas_',)),
    ('ecore_system_', lambda n: ('ecore_system_%s_' % n,)),
)


def allowed_prefixes(mod_id):
    if mod_id in PREFIXES:
        return PREFIXES[mod_id]
    for family, build in FAMILY_PREFIXES:
        if mod_id.startswith(family):
            return build(mod_id[len(family):])
    return None


def globals_of(nm, archive):
    out = subprocess.run([nm, '-g', '--defined-only', '--format=posix', archive],
                         capture_output=True, text=True)
    if out.returncode != 0:
        sys.exit('%s failed on %s: %s' % (nm, archive, out.stderr.strip()))
    names = set()
    for line in out.stdout.splitlines():
        fields = line.split()
        if len(fields) >= 3 and fields[1] in DEFINITIONS:
            names.add(fields[0])
    return sorted(names)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--nm', required=True)
    ap.add_argument('--module', nargs=2, action='append', default=[],
                    metavar=('ID', 'ARCHIVE'))
    args = ap.parse_args()

    failed = False
    for mod_id, archive in args.module:
        prefixes = allowed_prefixes(mod_id)
        if prefixes is None:
            print('%s: no prefix is defined for this module' % mod_id)
            failed = True
            continue
        for name in globals_of(args.nm, archive):
            bare = name[1:] if name.startswith('_') else name
            if bare.startswith('eina_module_builtin_'):
                continue
            if not bare.startswith(prefixes):
                print('%s: global "%s" does not start with %s' %
                      (mod_id, name, ' or '.join(prefixes)))
                failed = True
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
