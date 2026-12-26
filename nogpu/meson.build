# EliOS draws on the processor, but Qt and wlroots are linked to the GPU's libraries. Loading those costs each program a compiler of 190 MB
# (LLVM): 3 MB of memory of its own, 31 MB read from the flash, and time at every start (project_log.md, D100). So EliOS's own programs
# load these in their place: the same names, and nothing behind them. LD_LIBRARY_PATH=/usr/lib brings the real ones back.
# Each program names them itself, so that they are there before Qt asks: Qt's own libraries look for others in /usr/lib first.
real = meson.get_external_property('sys_root', '') + '/usr/lib'
nogpu_build = meson.current_build_dir()
nogpu_installed = get_option('prefix') / get_option('libdir') / 'elios'
nogpu = []
nogpu_args = ['-Wl,--no-as-needed']
foreach name, number : {'EGL': '1', 'GL': '1', 'GLESv2': '2'}
  file = 'lib' + name + '.so.' + number
  source = custom_target('no' + name, output: 'no' + name + '.S', input: 'names.py',
    command: [find_program('python3', native: true), '@INPUT@', '@OUTPUT@', real / file])
  nogpu += shared_library(name, source, soversion: number, link_args: ['-nostdlib'], override_options: ['b_lto=false'], install: true, install_dir: nogpu_installed)
  nogpu_args += nogpu_build / file
endforeach
nogpu_args += '-Wl,--as-needed'
