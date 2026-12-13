project('efl-full-static-install', version : '1')

#Meson leaves the install scripts of a subproject out of
#"meson install --skip-subprojects", so this one runs only for an install
#that also installs the bundled libraries
meson.add_install_script('refuse_install.py')
