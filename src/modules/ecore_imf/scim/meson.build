mod_src = files([
  'scim_module.cpp',
  'scim_imcontext.cpp',
  'scim_imcontext.h'
])

scim_dep = dependency('scim')
if not scim_dep.found()
  scim_dep = dependency('scim-1.0')
endif

scim_1_5 = scim_dep.version().version_compare('>=1.5')

mod_deps = [ecore, ecore_imf, ecore_x, ecore_x_ext_deps, ecore_evas, scim_dep, dependency('glib-2.0')]

shared_module(mod_name,
    mod_src,
    cpp_args : scim_1_5 ? ['-DHAVE_SCIM_1_5'] : [],
    override_options : scim_1_5 ? ['cpp_std=c++17'] : [],
    dependencies: mod_deps,
    install: true,
    install_dir : mod_install_dir,
    name_suffix : sys_mod_extension
)
