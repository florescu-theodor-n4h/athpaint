# SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
# SPDX-License-Identifier: GPL-3.0-or-later

unit_tests = ['core', 'graph', 'mesh', 'gif', 'layers', 'hist', 'l10n', 'features', 'help',
  'doldoc', 'scene', 'tools']
integration_tests = lua_dep.found() ? ['script', 'shell'] : ['shell']

foreach name : unit_tests + integration_tests
  deps = name == 'shell' ? [shell_dep] : [core_dep]
  test(name, executable('test_' + name, 'test_' + name + '.c', dependencies: deps,
      c_args: feature_args + ['-DTEMPLE_PNG="' + meson.project_source_root() / 'help/templeos.png' + '"']),
    suite: unit_tests.contains(name) ? 'unit' : 'integration',
    workdir: meson.current_build_dir())
endforeach

if build_gles
  test('gles', executable('test_gles', 'test_gles.c', dependencies: [core_dep],
      include_directories: gles_inc, link_with: minigles),
    args: [render_gles.full_path().replace('/render_gles.so', '')], depends: [render_gles, dmabuf_gles],
    suite: 'gles', is_parallel: false, workdir: meson.current_build_dir(), timeout: 120)
  test('gles-manual-load', executable('test_gles_noctor', 'test_gles.c',
      c_args: '-DEXPECT_MANUAL_LOAD', dependencies: [core_dep],
      include_directories: gles_inc, link_with: minigles_noctor),
    suite: 'gles', workdir: meson.current_build_dir())
endif

test('catalogs', lua_prog,
  args: [files('../tools/catalog.lua'), 'check', meson.project_source_root(), po_files],
  suite: 'unit')

xvfb = find_program('xvfb-run', required: false)
if build_xaw and xvfb.found()
  test('xaw', xvfb, args: ['-a', athpaint_xaw, '--selftest'], suite: 'gui', is_parallel: false,
    timeout: 120)
endif

labwc = find_program('labwc', required: false)
if build_wl and labwc.found()
  test('wayland', lua_prog,
    args: [files('wayland_smoke.lua'), labwc.full_path(), athpaint_wl,
      meson.current_build_dir() / 'wayland'],
    suite: 'gui', is_parallel: false, timeout: 120,
    depends: build_gles ? [render_gles] : [])
endif

bench_shell = executable('bench_shell', 'bench_shell.c', dependencies: [shell_dep])
benchmark('shell frame time', bench_shell, args: ['100'], workdir: meson.current_build_dir())
