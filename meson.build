project('elios', 'c', 'cpp',
  version: '0.1.0', license: 'GPL-2.0-or-later', meson_version: '>=1.7',
  default_options: ['c_std=gnu11', 'cpp_std=c++20', 'warning_level=2', 'buildtype=release', 'b_ndebug=true', 'b_lto=true'])

math = meson.get_compiler('c').find_library('m', required: false)
pixman = dependency('pixman-1')
dl = meson.get_compiler('c').find_library('dl', required: false)
wayland_server = dependency('wayland-server')
wlroots = dependency('wlroots-0.20')
xkbcommon = dependency('xkbcommon')
libinput = dependency('libinput')
libdrm_headers = dependency('libdrm').partial_dependency(compile_args: true, includes: true)

scanner = find_program('wayland-scanner', native: true)
layer_shell_header = custom_target('layer-shell-header',
  input: 'protocols/wlr-layer-shell-unstable-v1.xml',
  output: 'wlr-layer-shell-unstable-v1-protocol.h',
  command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
text_input_header = custom_target('text-input-header',
  input: dependency('wayland-protocols').get_variable('pkgdatadir') / 'unstable/text-input/text-input-unstable-v3.xml',
  output: 'text-input-unstable-v3-protocol.h',
  command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'])

subdir('nogpu')
subdir('compositor')
subdir('helpers')
if get_option('shell')
  subdir('shell')
endif

test('gesture', executable('test-gesture', 'tests/test_gesture.c', 'compositor/gesture.c',
  dependencies: math, build_by_default: false))
test('shortcut', executable('test-shortcut', 'tests/test_shortcut.c', 'compositor/shortcut.c',
  dependencies: xkbcommon, build_by_default: false))
test('turn', executable('test-turn', 'tests/test_turn.c',
  link_whole: turn, dependencies: [pixman, dl], build_by_default: false))
if get_option('shell')
  test('units', executable('test-units', 'tests/test_units.cpp', backend_sources, backend_moc,
    dependencies: [qt_deps, alsa, wayland_client, xkbcommon, qrencode], cpp_args: shell_args, build_by_default: false),
    args: files('shell/apps/calc.mjs'))
endif
