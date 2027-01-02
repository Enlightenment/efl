evas_suite_src = [
  'evas_suite.c',
  'evas_test_new.c',
  'evas_test_init.c',
  'evas_test_object.c',
  'evas_test_object_smart.c',
  'evas_test_textblock.c',
  'evas_test_textgrid.c',
  'evas_test_textgrid_api.c',
  'evas_buffer_helper.c',
  'evas_test_text.c',
  'evas_test_font_source_file.c',
  'evas_test_callbacks.c',
  'evas_test_render_engines.c',
  'evas_test_vg.c',
  'evas_test_filters.c',
  'evas_test_filter_values.c',
  'evas_test_filter_textblock.c',
  'evas_test_image.c',
  'evas_test_buffer_scale.c',
  'evas_test_buffer_region.c',
  'evas_test_buffer_damage.c',
  'evas_test_mask.c',
  'evas_test_evasgl.c',
  'evas_test_focus.c',
  'evas_test_events.c',
  'evas_test_gfx_path.c',
  'evas_test_gesture.c',
  'evas_tests_helpers.h',
  'evas_suite.h',
  'efl_test_canvas.c',
  'efl_test_canvas2.c',
  'efl_test_canvas3.c',
  'efl_canvas_animation.c',
  'evas_test_map.c',
  'evas_test_premul.c',
  'evas_test_render_async.c',
  'evas_test_fork.c',
  'evas_test_scalecache.c',
]

test('evas-loader-copy', evas_loader_python,
  args : [files('evas_test_loader_copy.py'), evas_loader_copy],
)

evas_suite_deps = [evas_bin, evas, ecore_evas, dl, check, evas_ext_none_static_deps, eet]
evas_suite_args = [
  '-DTESTS_BUILD_DIR="'+meson.current_build_dir()+'"',
  '-DTESTS_SRC_DIR="'+meson.current_source_dir()+'"']

# Orientation on a GL native surface needs a real X11 pixmap to import, so it
# only builds where x11 does. It returns quietly when there is no GL X11
# canvas to be had at run time.
if efl_opt['x11']
  evas_suite_src += 'evas_test_native_orient.c'
  evas_suite_deps += [ecore_x, x11]
  evas_suite_args += '-DHAVE_NATIVE_ORIENT_TEST=1'
endif

if get_option('drm')
  evas_suite_src += 'evas_test_drm.c'
  evas_suite_deps += [ecore_drm2, libdrm]
  evas_suite_args += '-DHAVE_DRM_TEST=1'
endif

# gl_drm drawing on a render node without a device needs the engine and its
# private header, which pulls in gbm.
if get_option('drm') and (get_option('opengl') == 'es-egl')
  evas_suite_src += 'evas_test_gl_drm.c'
  evas_suite_src += 'evas_test_gl_drm_device.c'
  evas_suite_deps += [dependency('gbm'), dependency('libdrm')] + gl_deps
  evas_suite_args += '-DHAVE_GL_DRM_TEST=1'
endif

evas_suite = executable('evas_suite',
  evas_suite_src,
  dependencies: evas_suite_deps, #external deps needed here since tests do include internal headers
  include_directories: include_directories(join_paths('..', '..', 'modules', 'evas', 'engines', 'buffer')),
  c_args : evas_suite_args
)

test('evas-suite', evas_suite,
  env : test_env,
  timeout : master_timeout
)

# The stable Efl.Canvas.Object_Animation mixin must be reachable from
# <Efl_Canvas.h> without the beta macro, which the project adds to every
# target.
evas_stable_headers = executable('evas_stable_headers',
  'evas_test_stable_headers.c',
  dependencies: [evas],
  c_args : ['-UEFL_BETA_API_SUPPORT']
)

test('evas-stable-headers', evas_stable_headers,
  env : test_env,
  timeout : master_timeout
)

# The stable Evas classes must be reachable from <Evas.h> alone, without the
# beta macro, which the project adds to every target.
evas_stable_evas_h = executable('evas_stable_evas_h',
  'evas_test_stable_evas_h.c',
  dependencies: [evas],
  c_args : ['-UEFL_BETA_API_SUPPORT']
)

test('evas-stable-evas-h', evas_stable_evas_h,
  env : test_env,
  timeout : master_timeout
)

evas_cpu_disable = executable('evas_cpu_disable',
  ['evas_test_cpu_disable.c'],
  dependencies: [evas_bin, evas, evas_ext_none_static_deps, eet], #internal headers, as below
  c_args : ['-DEVAS_BUILD']
)

test('evas-cpu-disable', evas_cpu_disable,
  env : test_env,
  timeout : master_timeout
)

# Drives the software sample scaler directly with a mask that only partly
# covers the clip; needs the internal draw context, as above.
evas_scale_sample_mask = executable('evas_scale_sample_mask',
  ['evas_test_scale_sample_mask.c'],
  dependencies: [evas_bin, evas, evas_ext_none_static_deps, eet], #internal headers, as above
  c_args : ['-DEVAS_BUILD']
)

test('evas-scale-sample-mask', evas_scale_sample_mask,
  env : test_env,
  timeout : master_timeout
)

# The map tests again with the vector span loops of a CPU without AVX2, and
# without any.
foreach cpu_tier : [['evas-map-no-avx2', 'avx2'], ['evas-map-scalar', 'avx2,sse3']]
  map_tier_env = environment()
  map_tier_env.set('EFL_RUN_IN_TREE', '1')
  map_tier_env.set('CK_RUN_CASE', 'Map')
  map_tier_env.set('EINA_CPU_DISABLE', cpu_tier[1])

  test(cpu_tier[0], evas_suite,
    env : map_tier_env,
    timeout : master_timeout
  )
endforeach

# The vector tests again with the C span functions of the draw library.
vg_scalar_env = environment()
vg_scalar_env.set('EFL_RUN_IN_TREE', '1')
vg_scalar_env.set('CK_RUN_CASE', 'VG')
vg_scalar_env.set('EINA_CPU_DISABLE', 'sse2')

test('evas-vg-scalar', evas_suite,
  env : vg_scalar_env,
  timeout : master_timeout
)

# Renders maps once per CPU tier and requires identical pixels from each.
if host_machine.system() != 'windows'
  evas_map_simd = executable('evas_map_simd',
    ['evas_test_map_simd.c'],
    dependencies: [evas, ecore_evas]
  )

  test('evas-map-simd', evas_map_simd,
    env : test_env,
    timeout : master_timeout
  )
endif

# Draws a map through the prepare and draw halves of the software rasterizer;
# needs the internal image and map structures.
evas_map_prepare = executable('evas_map_prepare',
  ['evas_test_map_prepare.c'],
  dependencies: [evas_bin, evas, evas_ext_none_static_deps, eet], #internal headers, as above
  c_args : ['-DEVAS_BUILD']
)

test('evas-map-prepare', evas_map_prepare,
  env : test_env,
  timeout : master_timeout
)

# Compares every C/NEON pair in the evas span and point op tables. It includes
# the op translation units directly rather than linking them, because the copy
# tables are static; that keeps the library itself untouched. Skips (exit 77)
# on builds without BUILD_NEON.
if cpu_neon
  evas_neon_ops = executable('evas_neon_ops',
    ['evas_test_simd_ops.c'],
    dependencies: [evas_bin, evas, evas_ext_none_static_deps, eet], #internal headers, as above
    c_args : ['-DEVAS_BUILD', '-DSIMD_TIER=CPU_NEON', '-DSIMD_NAME="neon"']
  )

  test('evas-neon-ops', evas_neon_ops,
    env : test_env,
    timeout : master_timeout
  )

  # Same idea for the gaussian blur steps. They are static inline templates
  # rather than table entries, so this instantiates each one twice - from the
  # C file and from the NEON one - and diffs the pair.
  evas_neon_blur = executable('evas_neon_blur',
    ['evas_test_neon_blur.c'],
    dependencies: [evas_bin, evas, evas_ext_none_static_deps, eet, m],
    include_directories: include_directories(
      join_paths('..', '..', 'modules', 'evas', 'engines', 'software_generic', 'filters')),
    c_args : ['-DEVAS_BUILD']
  )

  test('evas-neon-blur', evas_neon_blur,
    env : test_env,
    timeout : master_timeout
  )
endif

# Compares every C/AVX2 pair in the evas blend op tables. Same harness as the
# NEON build, with the tier taken as a build macro. Needs -mavx2 for the AVX2
# kernels it pulls in through the op translation unit. op_blend_master_avx2.c
# is added as an extra source (not #included by evas_test_simd_ops.c) so its
# evas_common_op_blend_init_avx2() and the op_blend_span_funcs table it writes
# to resolve within this executable rather than against libevas's copy.
if cpu_avx2
  evas_avx2_ops = executable('evas_avx2_ops',
    ['evas_test_simd_ops.c',
     '../../lib/evas/common/evas_op_blend/op_blend_master_avx2.c',
     '../../lib/evas/common/evas_op_blend/op_blend_master_sse3.c',
     '../../lib/evas/common/evas_op_copy/op_copy_master_avx2.c',
     'evas_test_simd_avx2_alpha_stub.c'],
    dependencies: [evas_bin, evas, evas_ext_none_static_deps, eet],
    c_args : ['-DEVAS_BUILD', '-DSIMD_TIER=CPU_AVX2', '-DSIMD_NAME="avx2"'] + avx2_c_args
  )

  test('evas-avx2-ops', evas_avx2_ops,
    env : test_env,
    timeout : master_timeout
  )

  # Same harness, same executable sources, but compared against CPU_SSE3
  # instead of CPU_C. Some AVX2 kernels are ported operation-for-operation
  # from an SSE3 original that itself diverges from the plain-C reference
  # macros (a pre-existing property of the shipped SSE3 code, not something
  # introduced by the AVX2 port); for those kernels "bit-exact against
  # SSE3" is the correct acceptance bar, and this target answers that
  # question directly rather than folding it into the AVX2-vs-C result.
  #
  # -DSIMD_REQUIRE_EXACT makes this target's gate reject ANY in-span
  # difference, of any magnitude - this is the build meant to enforce
  # bit-exactness, so it must not tolerate the "max 1 LSB is fine" leniency
  # the vs-C build needs for the known SSE3-inherited divergence. See the
  # SIMD_REQUIRE_EXACT comment in evas_test_simd_ops.c.
  evas_avx2_vs_sse3_ops = executable('evas_avx2_vs_sse3_ops',
    ['evas_test_simd_ops.c',
     '../../lib/evas/common/evas_op_blend/op_blend_master_avx2.c',
     '../../lib/evas/common/evas_op_blend/op_blend_master_sse3.c',
     '../../lib/evas/common/evas_op_copy/op_copy_master_avx2.c',
     'evas_test_simd_avx2_alpha_stub.c'],
    dependencies: [evas_bin, evas, evas_ext_none_static_deps, eet],
    c_args : ['-DEVAS_BUILD', '-DSIMD_TIER=CPU_AVX2', '-DSIMD_NAME="avx2"',
              '-DSIMD_REF_TIER=CPU_SSE3', '-DSIMD_REF_NAME="sse3"',
              '-DSIMD_REQUIRE_EXACT=1'] + avx2_c_args
  )

  test('evas-avx2-vs-sse3-ops', evas_avx2_vs_sse3_ops,
    env : test_env,
    timeout : master_timeout
  )
endif
