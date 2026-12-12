efl_static_smoke = executable('efl_static_smoke',
  'efl_static_smoke.c',
  dependencies : [efl_one]
)

test('efl-static-smoke', python3,
  args : [
    files('efl_static_check.py'),
    '--binary', efl_static_smoke,
    '--gaps', files('expected_gaps.txt'),
    '--build-root', meson.build_root(),
    '--source-root', meson.source_root(),
    '--prefix', get_option('prefix'),
  ],
  timeout : 120
)

#the loaders that are separate modules in a normal build, and that the test
#has an image for
efl_static_loaders = []
foreach loader : ['png', 'jpeg', 'gif', 'webp', 'eet']
  if not get_option('evas-loaders-disabler').contains(loader)
    efl_static_loaders += loader
  endif
endforeach

efl_static_modules = executable('efl_static_modules',
  'efl_static_modules.c',
  c_args : [
    '-DEFL_STATIC_LOADERS="' + ' '.join(efl_static_loaders) + '"',
    '-DEFL_STATIC_GL_ENGINES="' + ' '.join(efl_static_gl_engines) + '"',
    '-DTESTS_ROOT_DIR="' + meson.source_root() + '"',
  ],
  dependencies : [efl_one]
)

test('efl-static-modules', python3,
  args : [
    files('efl_static_check.py'),
    '--binary', efl_static_modules,
    '--gaps', files('expected_gaps.txt'),
    '--allow-unused-gaps',
    '--build-root', meson.build_root(),
    '--source-root', meson.source_root(),
    '--prefix', get_option('prefix'),
  ],
  timeout : 120
)

test('efl-static-unique-symbols', python3,
  args : [
    files('efl_static_unique_symbols.py'),
    '--nm', efl_nm.full_path(),
    efl_one_lib,
  ],
  timeout : 120
)
