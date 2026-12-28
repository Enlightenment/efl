# Stable-API consumer gate -- see the README in this directory.
#
# EFL builds itself with EFL_BETA_API_SUPPORT defined project wide, and so does
# everything else that lives in this tree, which means the view an application
# without that macro gets is never compiled by anyone. These translation units
# compile it: one public umbrella header each, with '-UEFL_BETA_API_SUPPORT'
# appended after the project arguments, plus a reference to one stable symbol of the
# owning library. Each consumer also #errors out when the macro survived anyway, so
# a build system change that stops cancelling it cannot go unnoticed.
#
# This is a compile-and-link gate: the built consumer is run so that the suite has
# something to report, and exits 0 unconditionally. It does not assert that its
# symbol resolved, since the class getters are declared EWAPI, that is, weak, and a
# weak undefined reference is not enough to keep the library in DT_NEEDED under
# --as-needed.

# Efl.Io.Model is an Efl.Model, which an application names through Efl_Core.h.
eio_with_ecore = declare_dependency(dependencies : [eio, ecore])

stable_api_consumers = [
  ['eina',            'consumer_eina.c',            'build_eina',       'eina'],
  ['eo',              'consumer_eo.c',              'build_eo',         'eo'],
  ['efl',             'consumer_efl.c',             'build_efl',        'efl'],
  ['efl-mvvm-common', 'consumer_efl_mvvm_common.c', 'build_efl',        'efl'],
  ['efl-core',        'consumer_efl_core.c',        'build_ecore',      'ecore'],
  ['efl-canvas',      'consumer_efl_canvas.c',      'build_evas',       'evas'],
  ['efl-layout',      'consumer_efl_layout.c',      'build_edje',       'edje'],
  ['efl-net',         'consumer_efl_net.c',         'build_ecore_con',  'ecore_con'],
  ['efl-ui',          'consumer_efl_ui.c',          'build_elementary', 'elementary'],
  # Efl.Observable/Efl.Observer: a keyed multicast. This one actually runs --
  # see the note in the file.
  ['efl-observer',    'consumer_efl_observer.c',    'build_ecore',      'ecore'],
  # not an umbrella header either: the Efl.Io family
  ['efl-io',          'consumer_efl_io.c',          'build_ecore',      'ecore'],
  # the models that sit between a source and a view: composed, stable-only
  ['efl-model-stack', 'consumer_efl_model_stack.c', 'build_elementary', 'elementary'],
  # a directory as a model: filtered while it is read, and sorting itself
  ['eio',             'consumer_eio.c',             'build_eio',        'eio_with_ecore'],
  # the D-Bus model tree, named by string rather than by C handle
  ['eldbus-model',    'consumer_eldbus_model.c',    'build_eldbus',     'eldbus'],
  # not an umbrella header: the widget trunk exercised through Efl_Ui.h, which is
  # what "the stable API is usable" has to mean in practice
  ['widget-trunk',    'consumer_widget_trunk.c',    'build_elementary', 'elementary'],
  # the canvas classes an application uses directly, below the widget layer
  ['canvas-primitives', 'consumer_canvas.c', 'build_evas', 'evas'],
  # multi-seat input: which seat clicked, and focusing for one of them
  ['efl-seat',        'consumer_efl_seat.c',        'build_elementary', 'elementary'],
  # the accessibility API, whose wrapper headers must not gate it behind beta
  ['efl-access', 'consumer_efl_access.c', 'build_elementary', 'elementary'],
  ['elementary-access', 'consumer_elementary_access.c', 'build_elementary', 'elementary'],
  # subclassing a widget, including returning a focus manager: also stable-only now
  ['widget-subclass', 'consumer_widget_subclass.c', 'build_elementary', 'elementary'],
]

foreach consumer : stable_api_consumers
  if get_variable(consumer[2], false)
    stable_api_bin = executable('stable_api_' + consumer[0].underscorify(),
      consumer[1],
      dependencies : [get_variable(consumer[3])],
      include_directories : config_dir,
      # a declaration hidden behind a guard the consumer did not define shows up
      # as an implicit declaration, which older compilers only warn about
      c_args : ['-UEFL_BETA_API_SUPPORT', '-Werror=implicit-function-declaration'],
    )

    test('stable-api-' + consumer[0], stable_api_bin,
      suite : 'stable-api',
      env : test_env,
      timeout : master_timeout,
    )
  endif
endforeach

# the C++ umbrellas, built under the same conditions as the C consumers
stable_api_cxx_consumers = [
  ['efl-layout-cxx', 'consumer_efl_layout_cxx.cc', 'edje_cxx'],
]

foreach consumer : stable_api_cxx_consumers
  if is_variable(consumer[2])
    stable_api_bin = executable('stable_api_' + consumer[0].underscorify(),
      consumer[1],
      dependencies : [get_variable(consumer[2])],
      include_directories : config_dir,
      cpp_args : ['-UEFL_BETA_API_SUPPORT'],
    )

    test('stable-api-' + consumer[0], stable_api_bin,
      suite : 'stable-api',
      env : test_env,
      timeout : master_timeout,
    )
  endif
endforeach
