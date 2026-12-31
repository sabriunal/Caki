project(
  'caki',
  'cpp',
  version: '0.2.2',
  license: 'GPL-3.0-or-later',
  meson_version: '>= 1.3.0',
  default_options: ['cpp_std=c++23', 'warning_level=2', 'buildtype=debugoptimized'],
)

app_id = 'io.github.sabriunal.caki'
i18n = import('i18n')
qt = import('qt6')

qt_core = dependency('qt6', modules: ['Core', 'Network', 'Qml'])
qt_ui = dependency('qt6', modules: ['Core', 'Gui', 'Widgets', 'Qml', 'Quick'])
libxml = dependency('libxml-2.0', version: '>= 2.13')
libyaml = dependency('yaml-0.1')
openssl = dependency('libcrypto', version: '>= 3.0')
# KDE Frameworks only come with files for CMake.
kde = []
foreach name : ['ConfigCore', 'CoreAddons', 'ColorScheme', 'WidgetsAddons']
  package = name == 'ConfigCore' ? 'KF6Config' : 'KF6' + name
  kde += dependency(package, method: 'cmake', modules: ['KF6::' + name])
endforeach

# The color themes, a submodule of git
civit = subproject('civit').get_variable('civit_dep')

install_data(
  'LICENSE',
  'LICENSES/MIT-flatpak-json2yaml.txt',
  'LICENSES/MIT-js-beautify.txt',
  'LICENSES/MIT-PyYAML.txt',
  install_dir: get_option('datadir') / 'licenses' / 'caki',
)

subdir('data')
subdir('src')
subdir('tests')
subdir('po')
