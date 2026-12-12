#the default theme, compiled to be linked into the binary as the fallback of
#elm_theme. It cannot be part of libelementary: edje_cc is built after it.
embedded_theme_edj = custom_target('edje_cc_embedded_default',
  input : join_paths(meson.project_source_root(), 'data', 'elementary', 'themes', 'default.edc'),
  depfile : 'elm_theme_embedded.edj.d',
  output : 'elm_theme_embedded.edj',
  command : edje_cc_exe + [ '-beta', '-fastdecomp', '-no-save',
            '-deps', '@DEPFILE@',
            elm_theme_sound_args,
            '-id', join_paths(meson.project_source_root(), 'data', 'elementary', 'themes', 'img'),
            '-id', join_paths(meson.project_source_root(), 'data', 'elementary', 'themes', 'fdo'),
            '-fd', join_paths(meson.project_source_root(), 'data', 'elementary', 'themes', 'fnt'),
            '@INPUT@', '@OUTPUT@'],
  depends : edje_depends,
)

embedded_theme_source = custom_target('elm_theme_embedded_source',
  input : embedded_theme_edj,
  output : 'elm_theme_embedded.S',
  command : [python3, files('embed_theme.py'), '@INPUT@', '@OUTPUT@'],
)

embedded_theme_part = static_library('efl_one_part_elementary_theme',
  embedded_theme_source,
)
efl_one_parts += embedded_theme_part

#what links elementary from now on links the theme too
elementary = declare_dependency(
  dependencies : elementary,
  link_with : embedded_theme_part,
)
