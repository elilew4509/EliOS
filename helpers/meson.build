# Small programs that run as root, each for one task.
crypt = meson.get_compiler('c').find_library('crypt', required: false)
executable('pin', 'pin.c', dependencies: crypt, install: true, install_dir: 'libexec/elios')
executable('pin-test', 'pin.c', dependencies: crypt, c_args: '-DELIOS_PIN_TEST')
executable('kernel', 'kernel.c', install: true, install_dir: 'libexec/elios')
