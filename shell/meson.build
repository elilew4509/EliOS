qt = import('qt6')
qt_deps = dependency('qt6', modules: ['Core', 'Gui', 'Qml', 'Quick', 'Network', 'DBus', 'Svg'], private_headers: true)
alsa = dependency('alsa')
qrencode = dependency('libqrencode')
wayland_client = dependency('wayland-client')
virtual_keyboard = [
  custom_target('virtual-keyboard-header', input: '../protocols/virtual-keyboard-unstable-v1.xml',
    output: 'virtual-keyboard-unstable-v1-client-protocol.h', command: [scanner, 'client-header', '@INPUT@', '@OUTPUT@']),
  custom_target('virtual-keyboard-code', input: '../protocols/virtual-keyboard-unstable-v1.xml',
    output: 'virtual-keyboard-unstable-v1-protocol.c', command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])]

idle_xml = dependency('wayland-protocols').get_variable('pkgdatadir') / 'unstable/idle-inhibit/idle-inhibit-unstable-v1.xml'
idle_inhibit = [
  custom_target('idle-inhibit-header', input: idle_xml, output: 'idle-inhibit-unstable-v1-client-protocol.h', command: [scanner, 'client-header', '@INPUT@', '@OUTPUT@']),
  custom_target('idle-inhibit-code', input: idle_xml, output: 'idle-inhibit-unstable-v1-protocol.c', command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])]

ui_module = qt.qml_module('EliOS.Ui', version: '1.0',
  qml_singletons: files('ui/Theme.qml', 'ui/Art.qml'),
  qml_sources: files('ui/AppIcon.qml', 'ui/AppWindow.qml', 'ui/Bars.qml', 'ui/BigText.qml', 'ui/Dialog.qml', 'ui/Cover.qml', 'ui/DotRing.qml', 'ui/Empty.qml', 'ui/Field.qml', 'ui/Frame.qml', 'ui/Glyph.qml', 'ui/History.qml',
    'ui/Label.qml', 'ui/LookUp.qml', 'ui/LevelSlider.qml', 'ui/MeterLine.qml', 'ui/PinPad.qml', 'ui/PushButton.qml', 'ui/Row2.qml', 'ui/Searching.qml', 'ui/Segments.qml', 'ui/Shade.qml', 'ui/TextTools.qml', 'ui/Toggle.qml', 'ui/Wheel.qml', 'ui/WordMeanings.qml'),
  dependencies: qt_deps)
shell_module = qt.qml_module('EliOS.Shell', version: '1.0',
  qml_singletons: files('shell/Clock.qml'),
  qml_sources: files('shell/AppTile.qml', 'shell/Banner.qml', 'shell/Battery.qml', 'shell/ControlCenter.qml',
    'shell/ControlTile.qml', 'shell/Home.qml', 'shell/NotificationCard.qml', 'shell/NotificationCenter.qml', 'shell/NowBar.qml',
    'shell/Lock.qml', 'shell/Overview.qml', 'shell/Panel.qml', 'shell/PowerMenu.qml', 'shell/Ringing.qml', 'shell/Scope.qml', 'shell/Shell.qml', 'shell/StatusBar.qml', 'shell/Today.qml', 'shell/TouchKeyboard.qml',
    'shell/VolumeHint.qml'),
  dependencies: qt_deps)
apps_module = qt.qml_module('EliOS.Apps', version: '1.0',
  qml_sources: files('apps/Calculator.qml', 'apps/Cards.qml', 'apps/CalendarApp.qml', 'apps/Choice.qml', 'apps/ClockApp.qml', 'apps/ColourSlider.qml', 'apps/Dictionary.qml', 'apps/Editor.qml', 'apps/Files.qml', 'apps/InkBar.qml',
    'apps/Meter.qml', 'apps/Monitor.qml', 'apps/MusicApp.qml', 'apps/NotesApp.qml', 'apps/OverWifi.qml', 'apps/PictureGrid.qml', 'apps/Reader.qml', 'apps/Settings.qml', 'apps/SettingsAbout.qml', 'apps/SettingsAppearance.qml',
    'apps/SettingsApps.qml', 'apps/SettingsBattery.qml', 'apps/SettingsBluetooth.qml', 'apps/SettingsDeveloper.qml', 'apps/SettingsDisplay.qml',
    'apps/SettingsFish.qml', 'apps/SettingsGestures.qml', 'apps/SettingsKeyboard.qml', 'apps/SettingsLock.qml', 'apps/SettingsSound.qml', 'apps/SettingsStorage.qml', 'apps/SettingsTime.qml', 'apps/SettingsWifi.qml', 'apps/Sketch.qml', 'apps/Store.qml', 'apps/TouchTest.qml', 'apps/Viewer.qml'),
  dependencies: qt_deps)

backend_sources = [virtual_keyboard, idle_inhibit, files('web/awake.cpp', 'src/alarms.cpp', 'src/applications.cpp', 'src/audio.cpp', 'src/backup.cpp', 'src/bluetooth.cpp', 'src/calendar.cpp', 'src/catalogue.cpp', 'src/chime.cpp', 'src/compositor.cpp',
  'src/config.cpp', 'src/device.cpp', 'src/exchange.cpp', 'src/feeds.cpp', 'src/filework.cpp', 'src/finder.cpp', 'src/document.cpp', 'src/files.cpp', 'src/headphones.cpp', 'src/helperstart.cpp', 'media/remote.cpp', 'src/images.cpp', 'src/keyboard.cpp', 'src/marks.cpp', 'src/meters.cpp',
  'src/meanings.cpp', 'src/notes.cpp', 'src/notifications.cpp', 'src/nowplaying.cpp', 'src/websound.cpp', 'src/paper.cpp', 'src/pictures.cpp', 'src/pin.cpp', 'src/player.cpp', 'src/pond.cpp', 'src/report.cpp', 'src/screenshot.cpp', 'src/arrivals.cpp', 'src/sketchpad.cpp', 'src/spelling.cpp', 'src/storage.cpp', 'src/textfile.cpp', 'src/wifi.cpp', 'src/words.cpp')]
backend_moc = qt.compile_moc(headers: files('src/alarms.h', 'src/applications.h', 'src/audio.h', 'src/bluetooth.h', 'src/calendar.h', 'src/catalogue.h', 'src/compositor.h',
  'src/config.h', 'src/device.h', 'src/document.h', 'src/exchange.h', 'web/awake.h', 'src/files.h', 'src/filework.h', 'src/finder.h', 'src/headphones.h', 'src/keyboard.h', 'src/marks.h', 'src/meanings.h', 'src/meters.h', 'src/notes.h', 'src/notifications.h', 'src/nowplaying.h', 'src/websound.h', 'src/paper.h', 'src/pin.h', 'src/player.h', 'src/pond.h', 'src/report.h', 'src/screenshot.h', 'src/shown.h', 'src/arrivals.h', 'src/sketchpad.h', 'src/spelling.h', 'src/storage.h', 'src/textfile.h', 'src/wifi.h', 'src/words.h'),
  sources: files('src/player.cpp'), dependencies: qt_deps)
shell_args = ['-DELIOS_VERSION="' + meson.project_version() + '"']

resources = qt.compile_resources(sources: 'resources.qrc') # glyphs and fonts, also for the browser

elios = executable('elios', 'src/main.cpp', backend_sources, backend_moc, ui_module, shell_module, apps_module, resources,
  dependencies: [qt_deps, alsa, wayland_client, qrencode], cpp_args: shell_args, link_args: nogpu_args, link_depends: nogpu, build_rpath: nogpu_build, install_rpath: nogpu_installed, install: true)

executable('pages', 'pages/pages.cpp', 'pages/book.cpp', 'pages/office.cpp', dependencies: [dependency('qt6', modules: ['Core', 'Gui'], private_headers: true), dependency('poppler-qt6')],
  link_args: nogpu_args, link_depends: nogpu, build_rpath: nogpu_build, install_rpath: nogpu_installed, install: true, install_dir: 'libexec/elios')
executable('stamp', 'pages/stamp.cpp', dependencies: dependency('libqpdf'), install: true, install_dir: 'libexec/elios')
executable('exchange', 'exchange/exchange.cpp', qt.compile_resources(name: 'exchange', sources: 'exchange/exchange.qrc'), dependencies: dependency('qt6', modules: ['Core', 'Network']), install: true, install_dir: 'libexec/elios')
# Helpers in the sandbox (src/helper.h) for Pictures and Music.
executable('pictures', 'pages/pictures.cpp', 'src/helper.cpp', dependencies: dependency('qt6', modules: ['Core', 'Gui', 'Quick']), link_args: nogpu_args, link_depends: nogpu, build_rpath: nogpu_build, install_rpath: nogpu_installed, install: true, install_dir: 'libexec/elios')
executable('sounds', 'media/sounds.cpp', 'media/aac.cpp', 'src/helper.cpp',
  dependencies: [dependency('qt6', modules: ['Core']), dependency('sndfile'), dependency('taglib'), dependency('faad2')], install: true, install_dir: 'libexec/elios')

# Videos: a program of its own too, so that the decoders run in the sandbox. FFmpeg is there for the browser.
executable('elios-video', 'video/main.cpp', 'video/film.cpp', 'web/awake.cpp', idle_inhibit, 'src/config.cpp', 'src/images.cpp', 'src/meanings.cpp',
  qt.compile_moc(headers: files('src/config.h', 'src/meanings.h', 'src/shown.h', 'web/awake.h', 'video/film.h'), dependencies: qt_deps), ui_module,
  qt.qml_module('EliOS.Video', version: '1.0', qml_sources: files('video/Videos.qml'), dependencies: qt_deps), resources,
  dependencies: [qt_deps, wayland_client, alsa, dependency('libavformat'), dependency('libavcodec'), dependency('libavutil'), dependency('libswscale'), dependency('libswresample')], link_args: nogpu_args, link_depends: nogpu, build_rpath: nogpu_build, install_rpath: nogpu_installed, install: true)

# The browser: a program of its own, because the engine is large. Its flags: smaller caches, as Chromium does on phones with little memory; and pages
# learn that there are fingers and no mouse (2 is coarse, 1 is none), or they make things small and hide them until something hovers.
if get_option('web')
  web_engine = dependency('qt6', modules: ['Core', 'Gui', 'Qml', 'Quick', 'WebEngineQuick'])
  executable('elios-web', 'web/main.cpp', 'web/awake.cpp', idle_inhibit, 'src/config.cpp', 'src/images.cpp', 'src/meanings.cpp', qt.compile_moc(headers: files('src/config.h', 'src/meanings.h', 'src/shown.h', 'web/awake.h', 'web/doorbell.h', 'web/shelf.h'), dependencies: qt_deps), ui_module,
    qt.qml_module('EliOS.Web', version: '1.0', qml_sources: files('web/Page.qml', 'web/Picker.qml', 'web/Web.qml'), dependencies: qt_deps),
    resources, qt.compile_resources(name: 'web', sources: 'web/web.qrc'),
    dependencies: [qt_deps, web_engine, wayland_client], cpp_args: ['-DELIOS_WEB_FLAGS="--enable-low-end-device-mode --blink-settings=primaryPointerType=2,availablePointerTypes=2,primaryHoverType=1,availableHoverTypes=1"'],
    link_args: nogpu_args, link_depends: nogpu, build_rpath: nogpu_build, install_rpath: nogpu_installed, install: true)
endif

names = ['shell', 'settings', 'files', 'monitor', 'calculator', 'text', 'viewer', 'store', 'notes', 'clock', 'calendar', 'sketch', 'music', 'reader', 'dictionary']
foreach name : names
  install_symlink('elios-' + name, pointing_to: 'elios', install_dir: get_option('bindir'))
endforeach
install_subdir('fonts', install_dir: get_option('datadir') / 'fonts/elios', strip_directory: true)
install_subdir('words', install_dir: get_option('datadir') / 'elios/words', strip_directory: true)
install_subdir('icons', install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps', strip_directory: true)
install_subdir('desktop', install_dir: get_option('datadir') / 'applications', strip_directory: true)
