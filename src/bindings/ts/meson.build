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

ts_package_conf = configuration_data()
ts_package_conf.set('VERSION', meson.project_version())
ts_package_json = configure_file(
  input: 'efl/package.json.in',
  output: 'package.json',
  configuration: ts_package_conf,
)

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

test_dirs += 'efl_ts'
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

# An addon is loaded into the host process, which provides the napi_* symbols,
# so it is a shared_module and is not linked against libnode.
#
# The addon is copied into package/ (one directory below the build dir), where
# the $ORIGIN-relative RUNPATH meson generates for the build tree no longer
# points at the in-tree libraries and the loader would fall back to a system
# EFL. build_rpath adds absolute in-tree directories; meson drops build_rpath
# when it installs the addon, so the installed one carries no build path.
ts_rpath = []
foreach d : ['elementary', 'eina', 'eet', 'emile', 'efl', 'eo', 'evas', 'ector',
             'ecore', 'ecore_evas', 'ecore_input_evas', 'ecore_input', 'eeze',
             'ecore_file', 'ecore_con', 'eldbus', 'ecore_imf', 'edje', 'embryo',
             'efreet', 'ecore_ipc', 'eio', 'ecore_audio', 'ecore_imf_evas',
             'ethumb_client', 'ethumb', 'emotion', 'ecore_x', 'ecore_wl2',
             'ecore_drm2', 'elput']
  ts_rpath += join_paths(meson.project_build_root(), 'src', 'lib', d)
endforeach

efl_ts_native = shared_module('efl_native',
  'native/loop.c',
  'native/objects.c',
  'native/module.c',
  efl_ts_gen[0],
  efl_ts_gen[1],
  include_directories: include_directories(ts_api_dir, '.', 'native'),
  dependencies: [elementary, dependency('threads')],
  name_prefix: '',
  name_suffix: 'node',
  build_rpath: ':'.join(ts_rpath),
  # Installed by meson itself, so its RPATH is rewritten for the install tree.
  install: true,
  install_dir: ts_install_dir,
)

ts_stage = files('stage.sh')
ts_package_dir = join_paths(meson.current_build_dir(), 'package')

ts_sources = files(
  'efl/index.ts',
  'efl/native.ts',
  'efl/loop.ts',
  'efl/renderer.ts',
  'efl/testing.ts',
  'efl/solid-plugin.ts',
  'efl/preload.ts',
  'efl/tsconfig.json',
  'efl/bun.lock',
  '../../examples/efl_ts/app.tsx',
  '../../examples/efl_ts/thermostat.tsx',
  '../../examples/efl_ts/snapshot.tsx',
  '../../tests/efl_ts/smoke.cjs',
  '../../tests/efl_ts/scenario.tsx',
  '../../tests/efl_ts/list.tsx',
  '../../tests/efl_ts/native.tsx',
  '../../tests/efl_ts/bundle.ts',
  '../../tests/efl_ts/controlled.tsx',
  '../../tests/efl_ts/elements.tsx',
  '../../tests/efl_ts/events.tsx',
  '../../tests/efl_ts/loop.tsx',
  '../../tests/efl_ts/valgrind.supp',
  '../../tests/efl_ts/installed.sh',
)

efl_ts_package = custom_target('efl_ts_package',
  input: [ts_package_json],
  output: 'package.stamp',
  command: [
    find_program('sh'), ts_stage, 'build', ts_package_dir,
    meson.project_source_root(), meson.current_build_dir(),
    '@OUTPUT@',
  ],
  depends: [efl_ts_native, efl_ts_gen],
  depend_files: ts_sources,
  build_by_default: true,
)

bun = find_program('bun', required: false)
node = find_program('node', required: false)

# Installs the npm packages into the staged package only, never the source tree.
if bun.found()
  run_target('efl-ts-deps',
    command: [bun, 'install', '--frozen-lockfile', '--cwd', ts_package_dir],
    depends: [efl_ts_package],
  )
else
  message('bun not found: the efl-ts-deps target is not available')
endif

meson.add_install_script(ts_stage, 'install', ts_install_dir,
                         meson.project_source_root(), meson.current_build_dir())

pkgconfig.generate(
  name: 'efl-ts',
  description: 'Efl TypeScript bindings',
  version: version_major + '.' + version_minor + '.' + version_micro,
  variables: ['package_dir=${libdir}/' + ts_package_name],
)
