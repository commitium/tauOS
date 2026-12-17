project(
  'tauOS',
  'c',
  version: '28.0-dev.3',
  license: 'GPL-3.0-only',
  meson_version: '>=1.3',
  default_options: ['c_std=c17', 'warning_level=3'],
)

release_config = configuration_data()
release_config.set_quoted('TAUOS_VERSION', meson.project_version())
release_config.set('TAUOS_RELEASE', meson.project_version())
configure_file(output: 'tauos-version.h', configuration: release_config)
configure_file(input: 'image/os-release.in', output: 'tauos-os-release', configuration: release_config)
configure_file(input: 'image/tauway-check.in', output: 'tauway-check', configuration: release_config)

wlroots = dependency('wlroots-0.20', version: '>=0.20.0')
wayland_server = dependency('wayland-server')
pixman = dependency('pixman-1')
xkbcommon = dependency('xkbcommon')
libinput = dependency('libinput', required: false)
protocols = dependency('wayland-protocols')
scanner = find_program('wayland-scanner', native: true)
xdg_shell_xml = protocols.get_variable(pkgconfig: 'pkgdatadir') / 'stable/xdg-shell/xdg-shell.xml'
workspace_xml = protocols.get_variable(pkgconfig: 'pkgdatadir') / 'staging/ext-workspace/ext-workspace-v1.xml'
foreign_toplevel_xml = 'protocol/wlr-foreign-toplevel-management-unstable-v1.xml'
output_management_xml = 'protocol/wlr-output-management-unstable-v1.xml'

xdg_shell_server = custom_target(
  'xdg-shell-server-header',
  input: xdg_shell_xml,
  output: 'xdg-shell-protocol.h',
  command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'],
)

layer_shell_server = custom_target(
  'layer-shell-server-header',
  input: 'protocol/wlr-layer-shell-unstable-v1.xml',
  output: 'wlr-layer-shell-unstable-v1-protocol.h',
  command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'],
)

output_management_server = custom_target(
  'output-management-server-header',
  input: output_management_xml,
  output: 'wlr-output-management-unstable-v1-protocol.h',
  command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'],
)
output_management_client_header = custom_target(
  'output-management-client-header',
  input: output_management_xml,
  output: 'wlr-output-management-unstable-v1-client-protocol.h',
  command: [scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)
output_management_client_code = custom_target(
  'output-management-client-code',
  input: output_management_xml,
  output: 'wlr-output-management-unstable-v1-protocol.c',
  command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)

tauway = executable(
  'tauway',
  ['tauway/main.c', 'tauway/output.c', 'tauway/input.c', 'tauway/layers.c', 'tauway/windows.c',
    'tauway/config.c', xdg_shell_server, layer_shell_server, output_management_server],
  dependencies: [wlroots, wayland_server, pixman, xkbcommon, libinput],
  c_args: ['-D_POSIX_C_SOURCE=200809L', '-DWLR_USE_UNSTABLE'] +
    (libinput.found() ? ['-DTAUWAY_LIBINPUT'] : []),
  install: true,
)

test('tauway help', tauway, args: ['--help'])

install_data('tap/tap.sh', install_dir: get_option('bindir'), rename: 'tap',
  install_mode: 'r-xr-xr-x')

gtk = dependency('gtk+-3.0', required: false)
gtk_layer_shell = dependency('gtk-layer-shell-0', required: false, include_type: 'system')
if gtk.found()
  gio_unix = dependency('gio-unix-2.0')
  taushell = executable('taushell', ['taushell/launcher.c', 'taushell/style.c'],
    dependencies: [gtk, gio_unix], install: true)
endif
if gtk.found() and gtk_layer_shell.found()
  panel_protocols = []
  foreach name, xml : {'foreign-toplevel': foreign_toplevel_xml, 'ext-workspace': workspace_xml}
    panel_protocols += custom_target(name + '-client-header',
      input: xml,
      output: name + '-client-protocol.h',
      command: [scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
    panel_protocols += custom_target(name + '-client-code',
      input: xml,
      output: name + '-protocol.c',
      command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
  endforeach
  taupanel = executable('taupanel', ['taushell/panel.c', 'taushell/windows.c',
    'taushell/settings.c', 'taushell/display.c', 'taushell/power.c', 'taushell/notifications.c',
    'taushell/input.c', 'taushell/style.c',
    panel_protocols, output_management_client_header, output_management_client_code],
    dependencies: [gtk, gtk_layer_shell, gio_unix, dependency('wayland-client')],
    install: true)
endif

subdir('tests')
