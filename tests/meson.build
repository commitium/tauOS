wayland_client = dependency('wayland-client')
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
endif
