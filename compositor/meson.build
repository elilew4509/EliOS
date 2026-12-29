# Always at full speed: without vector instructions it would be slower than pixman.
turn = static_library('turn', 'turn.c', dependencies: [pixman, dl], override_options: ['optimization=3'])
executable('elios-compositor',
  'main.c', 'apps.c', 'layers.c', 'input.c', 'typing.c', 'shortcut.c', 'clipboard.c', 'ipc.c', 'guests.c', 'lock.c', 'slide.c', 'gesture.c',
  layer_shell_header, text_input_header,
  link_whole: turn, dependencies: [pixman, dl, wlroots, wayland_server, xkbcommon, libinput, libdrm_headers, math],
  c_args: ['-DWLR_USE_UNSTABLE'], link_args: nogpu_args, link_depends: nogpu, build_rpath: nogpu_build, install_rpath: nogpu_installed,
  install: true)
