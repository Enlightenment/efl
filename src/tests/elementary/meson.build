priv_eo_files = [
   'custom_gesture.eo',
   'custom_recognizer.eo',
   'custom_recognizer2.eo',
   'focus_test.eo',
   'focus_test_sub_main.eo',
   'focus_manager_test.eo',
   'widget_third_party.eo'
]

priv_eo_file_target = []
foreach eo_file : priv_eo_files
  # Both generated files are declared, so ninja knows the .eo.c exists and puts
  # it back if it goes missing. Only the header goes into the target list: the
  # .eo.c is #included by a hand-written source, and meson would otherwise
  # compile it alone, where it cannot see the types it needs. Indexing keeps
  # the dependency on the whole target.
  _eo_ct = custom_target('eolian_gen_' + eo_file,
    input : eo_file,
    output : [eo_file + '.h', eo_file + '.c'],
    depfile : eo_file + '.d',
    command : eolian_gen + [ '-I', meson.current_source_dir(), eolian_include_directories,
                           '-o', 'h:' + join_paths(meson.current_build_dir(), eo_file + '.h'),
                           '-o', 'c:' + join_paths(meson.current_build_dir(), eo_file + '.c'),
                           '-o', 'D:' + join_paths(meson.current_build_dir(), eo_file + '.d'),
                           '-gchD', '@INPUT@'])
  priv_eo_file_target += _eo_ct[0]
endforeach


elementary_suite_src = [
  'elm_suite.c',
  'elm_suite_build.c',
  'suite_helpers.c',
  'elm_test_atspi.c',
  'elm_test_check.c',
  'elm_test_colorselector.c',
  'elm_test_entry.c',
  'elm_test_init.c',
  'elm_test_list.c',
  'elm_test_button.c',
  'elm_test_image.c',
  'elm_test_photo.c',
  'elm_test_actionslider.c',
  'elm_test_box.c',
  'elm_test_table.c',
  'elm_test_textpath.c',
  'elm_test_thumb.c',
  'elm_test_menu.c',
  'elm_test_photocam.c',
  'elm_test_win.c',
  'elm_test_icon.c',
  'elm_test_prefs.c',
  'elm_test_map.c',
  'elm_test_glview.c',
  'elm_test_web.c',
  'elm_test_toolbar.c',
  'elm_test_grid.c',
  'elm_test_diskselector.c',
  'elm_test_notify.c',
  'elm_test_mapbuf.c',
  'elm_test_flip.c',
  'elm_test_layout.c',
  'elm_test_slider.c',
  'elm_test_ctxpopup.c',
  'elm_test_separator.c',
  'elm_test_calendar.c',
  'elm_test_inwin.c',
  'elm_test_gengrid.c',
  'elm_test_radio.c',
  'elm_test_scroller.c',
  'elm_test_frame.c',
  'elm_test_datetime.c',
  'elm_test_player.c',
  'elm_test_bg.c',
  'elm_test_video.c',
  'elm_test_segmentcontrol.c',
  'elm_test_progressbar.c',
  'elm_test_fileselector.c',
  'elm_test_fileselector_button.c',
  'elm_test_fileselector_entry.c',
  'elm_test_hoversel.c',
  'elm_test_multibuttonentry.c',
  'elm_test_naviframe.c',
  'elm_test_popup.c',
  'elm_test_bubble.c',
  'elm_test_clock.c',
  'elm_test_conformant.c',
  'elm_test_dayselector.c',
  'elm_test_flipselector.c',
  'elm_test_genlist.c',
  'elm_test_hover.c',
  'elm_test_index.c',
  'elm_test_label.c',
  'elm_test_panel.c',
  'elm_test_panes.c',
  'elm_test_slideshow.c',
  'elm_test_spinner.c',
  'elm_test_plug.c',
  'elm_test_config.c',
  'elm_code_file_test_load.c',
  'elm_code_file_test_memory.c',
  'elm_code_test_basic.c',
  'elm_code_test_line.c',
  'elm_code_test_parse.c',
  'elm_code_test_syntax.c',
  'elm_code_test_text.c',
  'elm_code_test_indent.c',
  'elm_code_test_widget.c',
  'elm_code_test_widget_text.c',
  'elm_code_test_widget_selection.c',
  'elm_code_test_widget_undo.c',
  'elm_test_view_list.c',
  'elm_test_widget_focus.c',
  'elm_test_widget_basics.c',
  'elm_test_store.c',
  'elm_test_quicklaunch.c'
]

elementary_suite_deps = [check, eina, eldbus, elementary, elementary_deps, intl]

if get_option('wl')
  elementary_suite_src += 'elm_test_wl_cursor.c'
  elementary_suite_deps += [wayland_protocol, dependency('wayland-server'), dependency('xkbcommon')]
endif

# The main function a quicklaunch child of elm_test_quicklaunch.c runs
elementary_suite_modules = []
if sys_windows == false
  elm_quicklaunch_test_module = shared_module('elm_quicklaunch_test_main',
    'elm_test_quicklaunch_main.c',
    name_prefix : '',
    dependencies: [eina, eldbus, elementary, elementary_deps],
    include_directories : [config_dir] + [elementary_config_dir],
  )
  elementary_suite_modules += elm_quicklaunch_test_module
endif

elementary_suite = executable('elementary_suite',
  elementary_suite_src,
  dependencies: elementary_suite_deps,
  include_directories : [config_dir] + [elementary_config_dir],
  c_args : [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"',
  '-DELM_IMAGE_DATA_DIR="'+join_paths(meson.project_source_root(), 'data', 'elementary')+'"',
  '-DELM_TEST_DATA_DIR="'+join_paths(meson.build_root(), 'data', 'elementary')+'"',
  '-DELM_QUICKLAUNCH_TEST_MODULE="'+join_paths(meson.current_build_dir(), 'elm_quicklaunch_test_main.so')+'"',
  ]
)

efl_ui_suite_src = [
  'efl_ui_suite.c',
  'efl_ui_build.c',
  'suite_helpers.c',
  'suite_helpers.h',
  'elm_test_init.c',
  'efl_ui_test_win.c',
  'efl_ui_test_caching_factory.c',
  'efl_ui_test_atspi.c',
  'efl_ui_test_atspi_bridge.c',
  'efl_ui_test_callback.c',
  'efl_ui_test_config.c',
  'efl_ui_test_focus_common.c',
  'efl_ui_test_focus_common.h',
  'efl_ui_test_focus.c',
  'efl_ui_test_focus_sub.c',
  'efl_ui_test_gesture.c',
  'efl_ui_test_box.c',
  'efl_ui_test_box_flow.c',
  'efl_ui_test_box_stack.c',
  'efl_ui_test_table.c',
  'efl_ui_test_border.c',
  'efl_ui_test_grid.c',
  'efl_ui_test_relative_container.c',
  'efl_ui_test_image.c',
  'efl_ui_test_image_zoomable.c',
  'efl_ui_test_layout.c',
  'efl_ui_suite.h',
  'efl_ui_model.c',
  'efl_ui_test_widget.c',
  'efl_ui_test_spotlight.c',
  'efl_ui_test_tab_pager.c',
  'efl_ui_test_check.c',
  'efl_ui_test_property_bind.c',
  'efl_ui_test_label.c',
  'efl_ui_test_parts.c',
  'efl_ui_test_radio_group.c',
  'efl_ui_test_button.c',
  'efl_ui_test_busy.c',
  'efl_ui_test_progressbar.c',
  'efl_ui_test_calendar.c',
  'efl_ui_test_tags.c',
  'efl_ui_test_flip.c',
  'efl_ui_test_seat.c',
  'efl_ui_test_spin.c',
  'efl_ui_test_spin_button.c',
  'efl_ui_test_slider.c',
  'efl_ui_test_collection_common.c',
  'efl_ui_test_collection.c',
  'efl_ui_test_collection_view.c',
  'efl_ui_test_list_collection.c',
  'efl_ui_test_grid_collection.c',
  'efl_ui_test_position_manager_common.c',
  'efl_ui_test_popup.c',
  'efl_ui_test_scroller.c',
  'efl_ui_test_select_model.c',
  'efl_ui_test_view_model.c',
  'efl_ui_test_group_item.c',
  'efl_ui_test_text.c',
  'efl_ui_test_textpath.c',
  'efl_ui_test_theme_pairs.c',
  'efl_ui_test_constructors.c',
  'efl_ui_test_vg_animation.c',
  'custom_gesture.c',
  'custom_recognizer.c',
  'custom_recognizer2.c',
]

efl_ui_suite = executable('efl_ui_suite',
  efl_ui_suite_src, priv_eo_file_target,
  dependencies: [check, eina, elementary, elementary_deps, intl],
  include_directories : [config_dir] + [elementary_config_dir],
  c_args : [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"',
  '-DELM_IMAGE_DATA_DIR="'+join_paths(meson.project_source_root(), 'data', 'elementary')+'"',
  '-DELM_TEST_DATA_DIR="'+join_paths(meson.build_root(), 'data', 'elementary')+'"',
  ]
)

efl_ui_compile_test = executable('efl_ui_compile_test',
  'efl_ui_compile_test.c',
  dependencies: [elementary, eio],
)

executable('efl_ui_window_cnp_dnd_slave',
  'efl_ui_window_cnp_dnd_slave.c',
  dependencies: [elementary],
)

test('elementary-suite', elementary_suite,
  depends : elementary_suite_modules,
  env : test_env,
  timeout : master_timeout
)

test('efl-ui-suite', efl_ui_suite,
  env : test_env,
  timeout : master_timeout
)

# The styles classes declare in their .eo files are all in the default theme.
efl_ui_theme_styles = executable('efl_ui_theme_styles',
  'efl_ui_theme_styles.c',
  dependencies: [eina, eolian, elementary, meson.get_compiler('c').find_library('dl', required: false)],
  include_directories : [config_dir] + [elementary_config_dir],
)

test('efl-ui-theme-styles', efl_ui_theme_styles,
  args : eolian_include_directories,
  env : test_env,
  timeout : master_timeout
)

install_data(files(['testdiff.diff', 'testfile-windows.txt', 'testfile-withblanks.txt', 'testfile.txt']),
  install_dir : join_paths(dir_data, 'elementary')
)
subdir('spec')
