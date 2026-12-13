# TypeScript/JavaScript binding: a Node-API addon (loop hosting and the object
# API) plus the Solid renderer, staged as the npm package @enlightenment/efl
# that runs on Bun and on Node.

fs = import('fs')

ts_api_dir = get_option('ts-node-api-include')
if not fs.exists(join_paths(ts_api_dir, 'node_api.h'))
  error('The TypeScript binding needs node_api.h: it was not found in "' + ts_api_dir +
        '". Install the Node.js headers or pass -Dts-node-api-include=<dir>.')
endif

ts_package_name = 'efl-ts-' + version_major
ts_install_dir = join_paths(get_option('libdir'), ts_package_name)

# The generator is plain C on libeolian and Eina, like eolian_cxx and
# eolian_mono are on theirs.
eolian_ts_gen_bin = executable('eolian_ts',
  join_paths('..', '..', 'bin', 'eolian_ts', 'main.c'),
  join_paths('..', '..', 'bin', 'eolian_ts', 'model.c'),
  join_paths('..', '..', 'bin', 'eolian_ts', 'emit_c.c'),
  join_paths('..', '..', 'bin', 'eolian_ts', 'emit_ts.c'),
  dependencies: [eolian, eina],
  install: true,
  c_args: package_c_args,
)
if meson.is_cross_build()
  eolian_ts_gen = find_program('eolian_ts', native: true)
else
  eolian_ts_gen = eolian_ts_gen_bin
endif

test_dirs += 'eolian_ts'

# The Node-API glue and the TypeScript metadata and types, generated from the
# Eolian files of the tree. efl_gen.c is compiled into the addon, which
# provides efl_native_wrap.
efl_ts_gen = custom_target('efl_ts_gen',
  output: ['efl_gen.c', 'efl_gen.h', 'meta.ts', 'jsx.d.ts', 'eolian_ts-report.txt'],
  command: [eolian_ts_gen] + eolian_include_directories + [
    '-c', files('controlled.txt'),
    '-o', 'c:@OUTDIR@', '-o', 'ts:@OUTDIR@',
    '-r', '@OUTPUT4@',
    '-d', '@DEPFILE@',
  ],
  depfile: 'efl_ts_gen.d',
  depend_files: files('controlled.txt'),
  build_by_default: true,
)

