add_project_arguments(
  '-DAPP_ID="@0@"'.format(app_id),
  '-DVERSION="@0@"'.format(meson.project_version()),
  '-DLOCALEDIR="@0@"'.format(get_option('prefix') / get_option('localedir')),
  '-DQT_NO_KEYWORDS',
  '-DQT_NO_CAST_FROM_BYTEARRAY',
  language: 'cpp',
)

source_dir = include_directories('.')
resources = qt.compile_resources(sources: 'caki.qrc')

# Everything that needs no interface
core = static_library(
  'caki-core',
  'core/beautifier.cpp',
  'core/brackets.cpp',
  'core/css.cpp',
  'core/i18n.cpp',
  'core/javascript.cpp',
  'core/json.cpp',
  'core/textio.cpp',
  'core/tool.cpp',
  'core/xml.cpp',
  'core/yamlreader.cpp',
  'core/yamlwriter.cpp',
  'tools/converttools.cpp',
  'tools/jsontools.cpp',
  'tools/tools.cpp',
  'tools/webtools.cpp',
  'tools/xmltools.cpp',
  dependencies: [qt_core, libxml, libyaml],
)
core_dep = declare_dependency(
  link_with: core,
  sources: resources,
  include_directories: source_dir,
  dependencies: qt_core,
)

ui = static_library(
  'caki-ui',
  'ui/application.cpp',
  'ui/backend.cpp',
  'ui/decorations.cpp',
  'ui/theme.cpp',
  'ui/toolcontroller.cpp',
  qt.compile_moc(
    headers: ['ui/backend.h', 'ui/decorations.h', 'ui/toolcontroller.h'],
    dependencies: qt_ui,
    include_directories: source_dir,
  ),
  include_directories: source_dir,
  dependencies: [qt_ui, kde],
)
ui_dep = declare_dependency(link_with: ui, dependencies: [core_dep, qt_ui, kde])

executable('caki', 'main.cpp', dependencies: ui_dep, install: true)
