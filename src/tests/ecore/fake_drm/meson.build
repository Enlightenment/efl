# in a directory of its own: no other test may find this libdrm.so.2
fake_drm_lib = shared_library('drm', 'fake_drm.c',
  soversion : '2',
  # the EFL hides symbols by default
  c_args : '-fvisibility=default',
)

fake_drm = declare_dependency(
  include_directories : include_directories('.'),
  link_with : fake_drm_lib,
)
