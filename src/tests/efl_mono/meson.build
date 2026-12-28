# Generation of .eo.cs files and test library
eo_files = [
    'dummy_child.eo',
    'dummy_numberwrapper.eo',
    'dummy_test_object.eo',
    'dummy_test_iface.eo',
    'dummy_nullable_iface.eo',
    'dummy_lockable.eo',
    'dummy_releaser.eo',
    'dummy_engager.eo',
    'dummy_engagement.eo',
    'dummy_inherit_helper.eo',
    'dummy_inherit_iface.eo',
    'dummy_part_holder.eo',
    'dummy_event_manager.eo',
    'dummy_constructible_object.eo',
    'dummy_ctor_options.eo',
]

private_eo_files = [
    'dummy_hidden_object.eo'
]

eo_file_targets = []

foreach eo_file : eo_files + private_eo_files
  eo_file_targets += custom_target('eolian_gen_' + eo_file,
    input : eo_file,
    output : [eo_file + '.h'],
    command : eolian_gen + [ '-I', meson.current_source_dir(), eolian_include_directories,
                           '-o', 'h:' + join_paths(meson.current_build_dir(), eo_file + '.h'),
                           '-o', 'c:' + join_paths(meson.current_build_dir(), eo_file + '.c'),
                           '-gch', '@INPUT@'])
endforeach



efl_mono_native_test = library('efl_mono_native_test',
    eo_file_targets + [
        'libefl_mono_native_test.h',
        'dummy_child.c',
        'dummy_inherit_helper.c',
        'dummy_interfaces.c',
        'dummy_numberwrapper.c',
        'dummy_part_holder.c',
        'dummy_test_object.c',
        'dummy_event_manager.c',
        'dummy_constructible_object.c',
        'dummy_ctor_options.c',
        'dummy_hidden_object.c',
    ],
    dependencies : [ecore, eo, efl],
)

eo_file_targets = []

foreach mono_gen_file : eo_files
  eo_file_targets += custom_target('eolian_mono_gen_'+mono_gen_file.underscorify()+'',
    input : [mono_gen_file, eolian_include_stamp],
    depend_files : eo_files,
    output : [mono_gen_file + '.cs'],
    command : [eolian_mono_gen, beta_option, nullable_option, '-I', meson.current_source_dir(), eolian_include_directories,
                                '--dllimport', 'efl_mono_native_test',
                                '-o', join_paths(meson.current_build_dir(), mono_gen_file + '.cs'),
                                '@INPUT0@'])
endforeach

efl_mono_src = [
      'Main.cs',
      'TestUtils.cs',
      'EinaTestData.cs',
      'StructHelpers.cs',
      'BasicDirection.cs',
      'Eina.cs',
      'Eldbus.cs',
      'EldbusModel.cs',
      'Eo.cs',
      'EoPromises.cs',
      'EoConstruction.cs',
      'Errors.cs',
      'Events.cs',
      'FunctionPointers.cs',
      'FunctionPointerMarshalling.cs',
      'Model.cs',
      'Nullable.cs',
      'EventNames.cs',
      'Parts.cs',
      'Promises.cs',
      'Strbuf.cs',
      'Strings.cs',
      'Structs.cs',
      'Value.cs',
      'ValueEolian.cs',
      'Inheritance.cs',
      'Hash.cs',
      'Io.cs',
      'Observer.cs',
      'Core.cs',
      'Seat.cs',
      'ThemeConstructors.cs',
      'CtorOptions.cs',
      'CanvasConstruction.cs',
      'ConstructorOptions.cs',
      'IoModel.cs',
      'List.cs',
      'Array.cs',
]

dotnet_test_conf_data = configuration_data()

dotnet_test_conf_data.set('EFL_VERSION', meson.project_version())
dotnet_test_conf_data.set('BINDING_BUILD', join_paths(meson.current_build_dir(),
                                                      '..', '..', 'bindings', 'mono'))
dotnet_test_conf_data.set('BINDING_TEST_SRC', meson.current_source_dir())
dotnet_test_conf_data.set('CA_RULESET', join_paths(meson.build_root(), '@0@'.format(ca_ruleset)))

dotnet_test_conf_data.set('TARGET_FRAMEWORK', dotnet_target_framework)

if get_option('mono-beta')
  dotnet_test_conf_data.set('EFL_BETA', 'EFL_BETA')
else
  dotnet_test_conf_data.set('EFL_BETA', '')
endif

dotnet_test_csproj = configure_file(input: 'efl_sharp_test_suite.csproj.in',
                                    output: 'efl_sharp_test_suite.csproj',
                                    configuration: dotnet_test_conf_data,
)

efl_mono_suite = custom_target('efl_mono_test',
  input: eo_file_targets + [dotnet_test_csproj] + efl_mono_src,
  output: 'efl_sharp_test_suite.dll',
  depends: [efl_mono],
  build_by_default: true,
  command: [dotnet,
            'build',
            '-o',
            meson.current_build_dir(),
            '--framework',
            dotnet_target_framework,
            dotnet_test_csproj],
)

# Test environment
env_mono = environment()
env_mono.set('EFL_RUN_IN_TREE', '1')


# the generated C# does a DllImport by name: without the build's edje here the
# loader takes the system's and a layout registers its class twice
config_libs = ['eina', 'ecore', 'eo', 'efl', 'evas', 'edje', 'eio', 'eldbus', 'elementary', 'efl_mono']
load_lib = efl_mono_test_suite_path + ':'

foreach config : config_libs
  lib = get_variable(config+'_lib')
  path = lib.full_path().split('/')
  repaired_path = ''
  prev = ''

  foreach p : path
    repaired_path += prev
    prev = p+'/'
  endforeach

  load_lib += repaired_path+':'
endforeach

load_lib += ':' + meson.current_build_dir()

env_mono.set('LD_LIBRARY_PATH', load_lib)


test('efl-mono-suite',
  dotnet,
  args: [join_paths(meson.current_build_dir(), 'efl_sharp_test_suite.dll')],
  env: env_mono,
)

if get_option('mono-nativeaot-test')
  subdir('nativeaot')
endif

eolian_mono_helpers_suite = executable('eolian-mono-suite',
  ['eolian_mono_suite.cc'],
  include_directories : config_dir,
  dependencies: [check, eolian_cxx, eina_cxx],
  cpp_args : package_c_args + [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']
)

test('eolian-mono-suite', eolian_mono_helpers_suite)

# A @nullable parameter whose handle is read right away has no null to pass,
# so the generator refuses it instead of guarding a null the .eo allows. What
# it writes before giving up is not named .cs, the test project compiles those.
python3 = find_program('python3')
test('eolian-mono-nullable-binbuf',
  python3,
  args : [files('expect_generator_error.py'), '@nullable is not supported',
          eolian_mono_gen, nullable_option, '-I', meson.current_source_dir(), eolian_include_directories,
          '--dllimport', 'efl_mono_native_test',
          '-o', join_paths(meson.current_build_dir(), 'dummy_nullable_binbuf.refused'),
          join_paths(meson.current_source_dir(), 'dummy_nullable_binbuf.eo')])

# The generator names events after every .eo of the include path, so one that
# does not parse has to stop it rather than quietly change the names.
configure_file(input : 'unparsable.eo.in',
               output : 'unparsable.eo',
               copy : true)

test('eolian-mono-unparsable-include-path',
  python3,
  args : [files('expect_generator_error.py'), 'Failed parsing the .eo files of the include path',
          eolian_mono_gen, nullable_option, '-I', meson.current_source_dir(), eolian_include_directories,
          '-I', meson.current_build_dir(),
          '--dllimport', 'efl_mono_native_test',
          '-o', join_paths(meson.current_build_dir(), 'unparsable_include_path.refused'),
          join_paths(meson.current_source_dir(), 'dummy_releaser.eo')])

# The parameters of a constructor are positional API: an entry added to a
# constructors block later, in the class or in one it inherits, comes after the
# ones of earlier releases. The classes are not part of the test library, the
# generated constructor is only read.
test('eolian-mono-ctor-order',
  python3,
  args : [files('expect_constructor_signature.py'), 'CtorOrder',
          'ownOld,baseOld,ownNew,baseNew,ownNewest',
          eolian_mono_gen, nullable_option, '-I', meson.current_source_dir(), eolian_include_directories,
          '--dllimport', 'efl_mono_native_test',
          '-o', join_paths(meson.current_build_dir(), 'dummy_ctor_order.cs.checked'),
          join_paths(meson.current_source_dir(), 'dummy_ctor_order.eo')])

test('eolian-mono-ctor-signature-reader',
  python3,
  args : [files('test_constructor_signature.py')])

test('eolian-mono-ctor-signature-gate',
  python3,
  args : [files('test_check_constructor_signatures.py')])

# The signatures of the stable classes, as the last release generated them (a
# class that became stable since: as it was then): a new constructor option has
# to come after them, see doc/eolian/grammar.md, the types and defaults of the
# shipped ones stay, and so does a default parent. The generator runs without
# -b, the beta options are not part of them, once for each class.
mono_ctor_signatures_command = [files('check_constructor_signatures.py'),
  files('constructor_signatures.txt'), mono_class_eo_files, '--',
  eolian_mono_gen, nullable_option, '-I', meson.current_source_dir(), eolian_include_directories,
  '--dllimport', 'efl_mono_native_test']

test('eolian-mono-ctor-signatures',
  python3,
  args : mono_ctor_signatures_command,
  timeout : 900,
  priority : 10)

# Rewrites the list from the current signatures, for the release.
run_target('update-mono-ctor-signatures',
  command : [python3, files('check_constructor_signatures.py'), '--update',
             join_paths(meson.current_source_dir(), 'constructor_signatures.txt'),
             mono_class_eo_files, '--',
             eolian_mono_gen, nullable_option, '-I', meson.current_source_dir(), eolian_include_directories,
             '--dllimport', 'efl_mono_native_test'])
