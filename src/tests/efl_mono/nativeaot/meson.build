# The NativeAOT probe.
#
# Published rather than built: PublishAot is what removes the JIT and runs the
# trimmer, which is the whole question this asks.
#
# It lives in its own directory for a reason. Generated into the C# test
# suite's build directory, it sat beside that suite's copy of efl_sharp.dll and
# several hundred generated .eo.cs files, and picked up both: reference
# resolution looks next to the project before it reads a HintPath, so which
# binding got tested depended on which copy had been written last, and the SDK
# globbed the entire generated binding in as source. Here there is nothing to
# pick up but its own.

aot_conf_data = configuration_data()
aot_conf_data.set('TARGET_FRAMEWORK', dotnet_target_framework)
aot_conf_data.set('AOT_TEST_SRC', meson.current_source_dir())
aot_conf_data.set('EFL_BETA', get_option('mono-beta') ? 'EFL_BETA' : '')
aot_conf_data.set('BINDING_BUILD', join_paths(meson.project_build_root(), 'src', 'bindings', 'mono'))

aot_csproj = configure_file(input: 'efl_mono_aot.csproj.in',
                            output: 'efl_mono_aot.csproj',
                            configuration: aot_conf_data,
)

aot_dir = join_paths(meson.current_build_dir(), 'publish')

efl_mono_aot = custom_target('efl_mono_aot',
  input: [aot_csproj, files('Program.cs')],
  output: 'publish',
  depends: [efl_mono],
  build_by_default: true,
  command: [dotnet,
            'publish',
            '-c', 'Release',
            '-o', aot_dir,
            aot_csproj],
)

# Built fresh rather than reusing env_mono, which is shared with the C# suite
# and would carry the engine setting into it. The buffer engine is what lets
# the probe make a window with no display, and a window is where C-made
# children of classes nothing names come from.
env_aot = environment()
env_aot.set('EFL_RUN_IN_TREE', '1')
env_aot.set('LD_LIBRARY_PATH', load_lib)
env_aot.set('ELM_ENGINE', 'buffer')

# env rather than the binary itself: the binary does not exist when meson
# configures, and find_program insists that it does.
test('efl-mono-nativeaot',
  find_program('env'),
  args: [join_paths(aot_dir, 'efl_mono_aot')],
  env: env_aot,
  depends: [efl_mono_aot],
  timeout: 180,
)
