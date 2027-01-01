elput_suite_src = [
  'elput_suite.c',
  'elput_suite.h',
  'elput_test_elput.c',
  'elput_test_async_open.c',
  'elput_test_input.c',
  'elput_test_logind.c',
  'elput_fake_logind.c',
  'elput_fake_logind.h',
]

# ecore_drm2 is the user of elput that gives a session back and takes it again
elput_suite_deps = [dependency('dbus-1')]
elput_suite_args = []
if get_option('drm')
  elput_suite_deps += [ecore_drm2] + ecore_drm2_deps + ecore_drm2_ext_deps
  elput_suite_args += '-DHAVE_ELPUT_ECORE_DRM2_TEST=1'
endif

# The library is built in, to reach the input state machine it hides
elput_suite = executable('elput_suite',
  elput_suite_src, elput_src,
  dependencies: elput_pub_deps + elput_deps + elput_ext_deps + elput_suite_deps + [check],
  include_directories : [config_dir, include_directories('../../lib/elput')],
  c_args : elput_suite_args + [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"'],
  link_args : [
  '-Wl,--wrap=eina_module_load',
  '-Wl,--wrap=eina_module_symbol_get',
  '-Wl,--wrap=ecore_thread_feedback_run',
  '-Wl,--wrap=libinput_udev_assign_seat',
  '-Wl,--wrap=libinput_device_has_capability',
  '-Wl,--wrap=libinput_device_config_tap_get_finger_count',
  '-Wl,--wrap=libinput_device_config_accel_is_available',
  '-Wl,--wrap=libinput_device_config_accel_set_speed',
  '-Wl,--wrap=libinput_device_config_scroll_has_natural_scroll',
  '-Wl,--wrap=libinput_device_config_scroll_set_natural_scroll_enabled',
  '-Wl,--wrap=libinput_device_config_scroll_get_methods',
  '-Wl,--wrap=libinput_device_config_scroll_set_method',
  '-Wl,--wrap=libinput_device_get_name',
  '-Wl,--wrap=libinput_device_get_user_data',
  '-Wl,--wrap=libinput_event_get_type',
  '-Wl,--wrap=libinput_event_get_device',
  '-Wl,--wrap=libinput_event_get_pointer_event',
  '-Wl,--wrap=libinput_event_pointer_has_axis',
  '-Wl,--wrap=libinput_event_pointer_get_axis_source',
  '-Wl,--wrap=libinput_event_pointer_get_axis_value',
  '-Wl,--wrap=libinput_event_pointer_get_axis_value_discrete',
  '-Wl,--wrap=libinput_event_pointer_get_time',
  '-Wl,--wrap=libinput_event_pointer_get_time_usec']
)

test('elput-suite', elput_suite,
  env : test_env
)
