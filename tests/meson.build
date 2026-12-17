wayland_client = dependency('wayland-client')
test('tap package argument forwarding', find_program('sh'),
  args: [files('tap.sh'), files('../tap/tap.sh')])
xdg_shell_client = custom_target(
  'xdg-shell-client-header',
  input: xdg_shell_xml,
  output: 'xdg-shell-client-protocol.h',
  command: [scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)
xdg_shell_code = custom_target(
  'xdg-shell-code',
  input: xdg_shell_xml,
  output: 'xdg-shell-protocol.c',
  command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)

smoke_client = executable(
  'headless-client',
  ['headless-client.c', xdg_shell_client, xdg_shell_code],
  dependencies: wayland_client,
  c_args: ['-D_POSIX_C_SOURCE=200809L'],
)

test(
  'tauway headless frame',
  find_program('sh'),
  args: [files('headless.sh'), tauway, smoke_client, meson.project_version()],
  timeout: 20,
)

test('tauway reloads input settings', find_program('sh'),
  args: [files('input.sh'), tauway], timeout: 30)

display_client = executable(
  'display-client',
  ['display-client.c', xdg_shell_client, xdg_shell_code,
    output_management_client_header, output_management_client_code],
  dependencies: wayland_client,
  c_args: ['-D_POSIX_C_SOURCE=200809L'],
)

test(
  'tauway display configuration',
  find_program('sh'),
  args: [files('headless.sh'), tauway, display_client, meson.project_version()],
  timeout: 20,
)

test(
  'tauway nested Wayland frame',
  find_program('sh'),
  args: [files('nested.sh'), 'wayland', tauway, files('headless.sh'), tauway, smoke_client,
    meson.project_version()],
  timeout: 30,
)

xvfb = find_program('Xvfb', required: false)
if xvfb.found()
  test(
    'tauway nested X11 frame',
    find_program('sh'),
    args: [files('nested.sh'), 'x11', xvfb.full_path(), files('headless.sh'), tauway, smoke_client,
      meson.project_version()],
    timeout: 30,
  )
  xdotool = find_program('xdotool', required: false)
  dbus = find_program('dbus-run-session', required: false)
  if gtk.found() and dbus.found()
    appearance_test = executable('appearance-test',
      ['appearance.c', '../taushell/settings.c', '../taushell/display.c', '../taushell/input.c',
        '../taushell/style.c',
        output_management_client_header, output_management_client_code],
      include_directories: include_directories('..', '../taushell'),
      dependencies: [gtk, wayland_client])
    test('tauShell persists appearance settings', find_program('sh'),
      args: [files('nested.sh'), 'x11', xvfb.full_path(), files('appearance.sh'),
        appearance_test, dbus.full_path()])
    notification_test = executable('notification-test',
      ['notifications.c', '../taushell/notifications.c', '../taushell/style.c'],
      include_directories: include_directories('..', '../taushell'), dependencies: gtk)
    test('tauShell notification lifecycle', find_program('sh'),
      args: [files('nested.sh'), 'x11', xvfb.full_path(), files('appearance.sh'),
        notification_test, dbus.full_path()])
  endif
  if gtk.found() and xdotool.found() and dbus.found()
    test(
      'taushell launches a desktop entry on Wayland',
      find_program('sh'),
      args: [files('nested.sh'), 'x11', xvfb.full_path(), files('launcher.sh'), tauway, taushell,
        xdotool.full_path(), dbus.full_path(), gtk.get_variable(pkgconfig: 'prefix') / 'share'],
      timeout: 30,
    )
    if gtk_layer_shell.found() and find_program('foot', required: false).found()
      test(
        'taupanel starts a desktop session and logs out',
        find_program('sh'),
        args: [files('nested.sh'), 'x11', xvfb.full_path(), files('panel.sh'), taupanel,
          files('../image/tau-session.sh'), smoke_client, xdotool.full_path()],
        depends: [taushell, tauway],
        timeout: 45,
      )
    endif
  endif
endif
