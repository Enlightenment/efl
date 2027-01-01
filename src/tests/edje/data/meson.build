edc_files = [
  'complex_layout.edc',
  'test_box.edc',
  'test_color_class.edc',
  'test_external.edc',
  'test_text_class.edc',
  'test_text_class_other.edc',
  'test_combine_keywords.edc',
  'test_failed_load.edc',
  'test_filters.edc',
  'test_layout.edc',
  'test_masking.edc',
  'test_messages.edc',
  'test_nested_part.edc',
  'test_parens.edc',
  'test_part_api.edc',
  'test_reentry.edc',
  'test_signal_callback_del_full.edc',
  'test_signals.edc',
  'test_size_class.edc',
  'test_snapshot.edc',
  'test_swallows.edc',
  'test_table.edc',
  'test_text_cursor.edc',
  'test_textblock.edc',
  'test_text.edc',
  'test_virtual_file.edc',
  'test_virtual_font_a.edc',
  'test_virtual_font_b.edc',
  'test_vector_states.edc',
  'test_vector_legacy.edc',
  'test_vector_behaviour.edc',
]

themes = []

# edje_cc encodes with the descriptors of libedje, but is not relinked when
# only the internals of libedje change: the files have to depend on it.
edj_depends = edje_depends + [edje_lib]

foreach edc_file : edc_files
   themes += custom_target('edje_cc_' + edc_file,
    input : edc_file,
    output : '@BASENAME@.edj',
    command : edje_cc_exe + [ '-beta', '-fastcomp',
              '-id', join_paths(meson.project_source_root(), 'src', 'tests', 'emotion', 'data'),
              '-fd', meson.current_source_dir(),
              '-sd', meson.current_source_dir(),
              '-vd', meson.current_source_dir(),
              '-dd', meson.current_source_dir(),
              '-md', meson.current_source_dir(),
              '-td', meson.current_source_dir(),
              '@INPUT@', '@OUTPUT@'],
    depends : edj_depends)
endforeach
