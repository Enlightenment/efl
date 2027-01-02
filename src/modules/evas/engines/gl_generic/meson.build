engine_src = files([
  'evas_engine.c',
  'Evas_Engine_GL_Generic.h',
  'Evas_Engine_GL_Shared.h',
  'evas_ector_gl.h',
  'evas_ector_gl_buffer.c',
  'evas_ector_gl_image_buffer.c',
  'evas_ector_gl_grad_atlas.c',
  'evas_ector_gl_span.c',
  'evas_ector_gl_span_shader.c',
  'evas_ector_gl_span_slots.h',
  'evas_ector_gl_span_slots.c',
  join_paths('filters','gl_engine_filter.h'),
  join_paths('filters','gl_filter_blend.c'),
  join_paths('filters','gl_filter_blur.c'),
  join_paths('filters','gl_filter_bump.c'),
  join_paths('filters','gl_filter_curve.c'),
  join_paths('filters','gl_filter_displace.c'),
  join_paths('filters','gl_filter_fill.c'),
  join_paths('filters','gl_filter_mask.c'),
  join_paths('filters','gl_filter_grayscale.c'),
  join_paths('filters','gl_filter_inverse_color.c'),
])
common_engine_src = [
  'evas_gl_private.h',
  'evas_gl_common.h',
  'evas_ector_gl_span_types.h',
  'evas_gl_define.h',
  'evas_gl_context.c',
  'evas_gl_native_dmabuf.c',
  'evas_gl_file_cache.c',
  'evas_gl_shader.c',
  'evas_gl_rectangle.c',
  'evas_gl_texture.c',
  'evas_gl_preload.c',
  'evas_gl_image.c',
  'evas_gl_font.c',
  'evas_gl_polygon.c',
  'evas_gl_line.c',
  'evas_gl_core.c',
  'evas_gl_api_ext.h',
  'evas_gl_api_ext_def.h',
  'evas_gl_core.h',
  'evas_gl_core_private.h',
  'evas_gl_api.c',
  'evas_gl_api_def.h',
  'evas_gl_api_gles1.c',
  'evas_gl_api_gles3_def.h',
  'evas_gl_api_ext.c',
]

foreach src : common_engine_src
  engine_src += files(join_paths('..','gl_common', src))
endforeach

pub_eo_files = [
  'evas_ector_gl_buffer.eo',
  'evas_ector_gl_image_buffer.eo'
]

foreach eo_file : pub_eo_files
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
                           '-e', 'EMODAPI',
                           '-gchD', '@INPUT@'])
  engine_src += _eo_ct[0]
endforeach

engine_deps += [gl_deps]

#the bundle carries the third party libraries of its modules
if full_static
  efl_one_deps += gl_deps
endif

engine_include_dir = include_directories(
  join_paths('..','software_generic'),
  join_paths('..', 'gl_common'),
  join_paths('..', '..', '..', '..', 'static_libs', 'freetype'),
  join_paths('..', '..', '..', '..', 'static_libs', 'draw'),
  join_paths('..', '..', '..', '..', 'lib', 'ector', 'software'),
)

engine_mod = build_target(mod_full_name, engine_src,
  target_type : efl_module_type,
  c_args : mod_c_args,
  include_directories : config_dir + [engine_include_dir],
  dependencies : engine_deps,
  install : not full_static,
  install_dir : mod_install_dir,
  name_suffix : efl_module_suffix
)
if not full_static
  module_files += join_paths(mod_install_dir, 'lib'+mod_full_name + '.' + sys_mod_extension)
endif
