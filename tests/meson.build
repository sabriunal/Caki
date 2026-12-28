test_core = dependency('qt6', modules: ['Test'])

foreach name : ['coretest', 'webtest', 'potest']
  source = name + '.cpp'
  program = executable(
    name,
    source,
    qt.compile_moc(sources: source, dependencies: test_core, include_directories: source_dir),
    cpp_args: '-DSOURCE_ROOT="@0@"'.format(meson.project_source_root()),
    dependencies: [core_dep, test_core],
  )
  test(name, program, env: {'LANGUAGE': 'en'})
endforeach

if get_option('ui_tests')
  uitest = executable(
    'uitest',
    'uitest.cpp',
    qt.compile_moc(sources: 'uitest.cpp', dependencies: test_core, include_directories: source_dir),
    dependencies: [ui_dep, test_core],
  )
  ui_env = {
    'LANGUAGE': 'en',
    'QT_QPA_PLATFORM': 'offscreen',
    'QT_QUICK_BACKEND': 'software',
  }
  # The slow ones run beside the others.
  slow = ['largeInput', 'undoToLargeText', 'largePasteWithTheKeyboard']
  test('uitest-large', uitest, args: slow, env: ui_env, timeout: 120)
  test('uitest', uitest, env: ui_env + {'CAKI_SKIP': ','.join(slow)}, timeout: 120)
  test('uitest-turkish', uitest, args: 'textsOfTheLibraries', env: ui_env + {'LANGUAGE': 'tr', 'LANG': 'tr_TR.UTF-8'}, timeout: 60)

  # tools/screenshots.sh runs it.
  executable('screenshots', 'screenshots.cpp', dependencies: [ui_dep, test_core, dependency('qt6', modules: ['DBus'])])
endif
