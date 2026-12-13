# One generated csproj per example: the SDK builds a project, not a file list.
mono_examples = [
  # Compiled from its own assembly, which is what makes it a check and not
  # just a demonstration: a property accessor has to be reachable from
  # outside the binding for anyone to override one.
  'PropertyOverrideExample',
]

example_depends = [efl_mono]
if get_option('build-tests')
  # The test suite builds the binding project into the same obj/ directory, so
  # building both at once makes them fight over its files.
  example_depends += efl_mono_suite
endif

foreach example : mono_examples
  example_conf = configuration_data()
  example_conf.set('TARGET_FRAMEWORK', dotnet_target_framework)
  example_conf.set('EXAMPLE_NAME', example)
  example_conf.set('EXAMPLE_SRC', join_paths(meson.current_source_dir(), example + '.cs'))
  example_conf.set('BINDING_CSPROJ',
                   join_paths(meson.project_build_root(), 'src', 'bindings', 'mono',
                              'efl_sharp.csproj'))
  if get_option('mono-beta')
    example_conf.set('EFL_BETA', 'EFL_BETA')
  else
    example_conf.set('EFL_BETA', '')
  endif

  example_csproj = configure_file(input: 'efl_mono_example.csproj.in',
                                  output: example + '.csproj',
                                  configuration: example_conf)

  custom_target('efl_mono_example_' + example,
    input: [example_csproj, files(example + '.cs')],
    output: example + '.dll',
    depends: example_depends,
    build_by_default: true,
    command: [dotnet, 'build', '-o', meson.current_build_dir(),
              '--framework', dotnet_target_framework, example_csproj],
  )
endforeach
