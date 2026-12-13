# Runtime tests of the TypeScript binding. They run against the staged package
# in the build tree, headless (run.sh sets ELM_ENGINE=buffer). Tests marked
# 'deps' need the npm packages and skip (77) until `ninja efl-ts-deps` ran.
ts_run = files('run.sh')

# [name, file, needs npm packages]
ts_tests = [
  ['smoke', 'smoke.cjs', false],
  ['native', 'native.tsx', false],
  ['scenario', 'scenario.tsx', true],
  ['list', 'list.tsx', true],
  ['controlled', 'controlled.tsx', true],
  ['elements', 'elements.tsx', true],
  ['events', 'events.tsx', true],
  ['loop', 'loop.tsx', true],
]

# The binaries run.sh must use, as found at configure time ('' when absent).
ts_bun_path = bun.found() ? bun.full_path() : ''
ts_node_path = node.found() ? node.full_path() : ''

foreach runtime : [['bun', bun], ['node', node]]
  if not runtime[1].found()
    message('efl-ts: ' + runtime[0] + ' not found, its tests are not registered')
    continue
  endif
  foreach t : ts_tests
    # Node cannot run TypeScript: such a test is bundled by bun first.
    if runtime[0] == 'node' and not t[1].endswith('.cjs') and not bun.found()
      message('efl-ts: bun is needed to bundle ' + t[0] + ' for node, not registered')
      continue
    endif
    test('efl-ts-' + t[0] + '-' + runtime[0], find_program('sh'),
      args: [ts_run, runtime[0], t[1], ts_package_dir, t[2] ? 'deps' : 'nodeps',
           ts_bun_path, ts_node_path],
      depends: [efl_ts_package],
      suite: 'efl-ts',
      env: test_env,
      timeout: 120,
    )
  endforeach
endforeach

# Installs EFL into a temporary DESTDIR and runs the thermostat from there.
# Skipped (77) unless EFL_TS_INSTALLED_CHECK=1.
if bun.found()
  test('efl-ts-installed', find_program('sh'),
    args: [files('installed.sh'), bun.full_path(), find_program('meson').full_path(),
           meson.project_build_root()],
    depends: [efl_ts_package],
    suite: 'efl-ts',
    timeout: 300,
  )
endif
