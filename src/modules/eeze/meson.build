sensors = [
['fake', [ecore]],
['udev', [ecore]],
]

foreach sensor_conf : sensors
  module_name = sensor_conf[0]
  mod_builtin_id = 'eeze_sensor_' + module_name
  mod_c_args = []
  if full_static
    mod_c_args += ['-DEINA_MODULE_BUILTIN=' + mod_builtin_id]
  endif
  subdir(join_paths('sensor', module_name))
  if full_static
    eeze_builtin_modules += [[mod_builtin_id, 'eeze/sensor', module_name, true, true, false,
                              mod_target]]
  endif
endforeach
