# SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
# SPDX-License-Identifier: GPL-3.0-or-later

shell_lib = static_library('athshell', files('shell.c'), dependencies: core_dep)
shell_dep = declare_dependency(link_with: shell_lib, include_directories: include_directories('.'),
  dependencies: core_dep)

wl_opt = get_option('wayland')
wl_deps = [
  dependency('wayland-client', required: wl_opt),
  dependency('xkbcommon', required: wl_opt),
]
protocols = dependency('wayland-protocols', required: wl_opt)
scanner = find_program('wayland-scanner', required: wl_opt)

build_wl = protocols.found() and scanner.found()
foreach d : wl_deps
  build_wl = build_wl and d.found()
endforeach

if build_wl
  datadir = protocols.get_variable('pkgdatadir')
  generated = []
  foreach xml : [
    datadir / 'stable/xdg-shell/xdg-shell.xml',
    datadir / 'unstable/xdg-decoration/xdg-decoration-unstable-v1.xml',
    meson.project_source_root() / 'protocols/wlr-screencopy-unstable-v1.xml',
  ]
    name = 'xdg-shell'
    if xml.contains('decoration')
      name = 'xdg-decoration'
    elif xml.contains('screencopy')
      name = 'wlr-screencopy'
    endif
    generated += custom_target(name + '-header', input: xml,
      output: name + '-client-protocol.h',
      command: [scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
    generated += custom_target(name + '-code', input: xml, output: name + '-protocol.c',
      command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
  endforeach
  cc_rt = cc.find_library('rt', required: false)
  athpaint_wl = executable('athpaint-wl', files('main.c', 'grab.c') + generated,
    dependencies: [shell_dep, cc_rt] + wl_deps, install: true)
endif
