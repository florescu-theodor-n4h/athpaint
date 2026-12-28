foreach name : ['core', 'script', 'shell']
  deps = name == 'shell' ? [shell_dep] : [core_dep]
  test(name, executable('test_' + name, 'test_' + name + '.c', dependencies: deps),
    suite: name == 'core' ? 'unit' : 'integration',
    workdir: meson.current_build_dir())
endforeach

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
    suite: 'gui', is_parallel: false, timeout: 60)
endif
