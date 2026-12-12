src = files([
  'private.h',
  'prefs_iface.c',
  'elm_button.c',
  'elm_check.c',
  'elm_datetime.c',
  'elm_entry.c',
  'elm_label.c',
  'elm_separator.c',
  'elm_slider.c',
  'elm_spinner.c',
  'elm_swallow.c',
  'elm_vertical_box.c',
  'elm_horizontal_box.c',
  'elm_vertical_frame.c',
  'elm_horizontal_frame.c'
])

mod_target = build_target(mod,
    src,
    target_type : efl_module_type,
    c_args : mod_c_args,
    dependencies: [elementary],
    install: not full_static,
    install_dir : mod_install_dir,
    name_suffix : efl_module_suffix
)
