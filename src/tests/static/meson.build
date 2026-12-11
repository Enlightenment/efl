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
