# SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
# SPDX-License-Identifier: GPL-3.0-or-later

gles_opt = get_option('gles')
fs = import('fs')
inc_dir = '/usr/include'
build_gles = not gles_opt.disabled() and \
  cc.has_header('EGL/egl.h', required: gles_opt) and \
  cc.has_header('GLES2/gl2.h', required: gles_opt) and \
  fs.is_file(inc_dir / 'EGL/egl.h') and fs.is_file(inc_dir / 'GLES2/gl2.h')

if build_gles
  gen = files('../../tools/gen_gles.lua')
  generated = [
    custom_target('minigles_egl', output: 'minigles_egl.c',
      command: [lua_prog, gen, '@OUTPUT@', 'EGLAPI', inc_dir / 'EGL/egl.h']),
    custom_target('minigles_gles2', output: 'minigles_gles2.c',
      command: [lua_prog, gen, '@OUTPUT@', 'GL_APICALL', inc_dir / 'GLES2/gl2.h']),
  ]
  gles_args = []
  if cc.has_header('GLES/gl.h')
    generated += custom_target('minigles_gles1', output: 'minigles_gles1.c',
      command: [lua_prog, gen, '@OUTPUT@', 'GL_API', inc_dir / 'GLES/gl.h',
        inc_dir / 'GLES2/gl2.h'])
    gles_args += '-DMINIGLES_GLES1'
  endif
  if not cc.has_function_attribute('constructor')
    gles_args += '-DMINIGLES_NO_CTOR'
  endif
  gles_sources = files('minigles.c', 'context.c')
  gles_inc = include_directories('.')

  minigles = shared_library('minigles', gles_sources, generated,
    c_args: gles_args, include_directories: gles_inc, dependencies: [dl_dep],
    version: '1.0.0', install: true)
  minigles_noctor = shared_library('minigles_noctor', gles_sources, generated,
    c_args: gles_args + '-DMINIGLES_NO_CTOR', include_directories: gles_inc,
    dependencies: [dl_dep], build_by_default: false)

  render_sources = files('render_gles.c', 'zoom_gles.c', 'present_gles.c')
  render_deps = [m_dep, dependency('threads')]
  render_args = []
  dmabuf_sources = files('dmabuf_module.c')
  dmabuf_deps = [dl_dep]
  dmabuf_args = []
  wl_client = dependency('wayland-client', required: false)
  wl_egl = dependency('wayland-egl', required: false)
  if wl_client.found() and wl_egl.found() and not get_option('wayland').disabled()
    render_sources += files('probe_wayland.c')
    render_deps += [wl_client, wl_egl]
    render_args += '-DATH_WAYLAND'
  endif

  wl_scanner = find_program('wayland-scanner', required: false)
  wl_protocols = dependency('wayland-protocols', required: false)
  dmabuf_xml = ''
  if wl_protocols.found()
    dmabuf_xml = wl_protocols.get_variable('pkgdatadir') / 'stable/linux-dmabuf/linux-dmabuf-v1.xml'
    if not fs.is_file(dmabuf_xml)
      dmabuf_xml = wl_protocols.get_variable('pkgdatadir') / \
        'unstable/linux-dmabuf/linux-dmabuf-unstable-v1.xml'
    endif
  endif
  if wl_client.found() and wl_scanner.found() and fs.is_file(dmabuf_xml) and \
      not get_option('wayland').disabled()
    foreach kind : [['client-header', 'linux-dmabuf-v1-client-protocol.h'],
                    ['private-code', 'linux-dmabuf-v1-protocol.c']]
      dmabuf_sources += custom_target(kind[1], input: dmabuf_xml, output: kind[1],
        command: [wl_scanner, kind[0], '@INPUT@', '@OUTPUT@'])
    endforeach
    dmabuf_deps += wl_client
    dmabuf_args += '-DATH_WAYLAND'
  endif

  render_gles = shared_module('render_gles', render_sources,
    name_prefix: '',
    c_args: render_args,
    include_directories: [gles_inc, core_inc],
    dependencies: render_deps,
    link_with: minigles,
    install: true,
    install_dir: get_option('libdir') / 'athpaint',
    install_rpath: '$ORIGIN/..')
  if get_option('dmabuf').disabled()
    dmabuf_gles = []
  else
    dmabuf_gles = shared_module('dmabuf_gles', dmabuf_sources,
      name_prefix: '',
      c_args: dmabuf_args,
      include_directories: [gles_inc, core_inc],
      dependencies: dmabuf_deps,
      link_with: minigles,
      install: true,
      install_dir: get_option('libdir') / 'athpaint',
      install_rpath: '$ORIGIN/..')
  endif
endif
