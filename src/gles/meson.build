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

  render_gles = shared_module('render_gles', files('render_gles.c', 'zoom_gles.c'),
    name_prefix: '',
    include_directories: [gles_inc, core_inc],
    dependencies: [m_dep],
    link_with: minigles,
    install: true,
    install_dir: get_option('libdir') / 'athpaint',
    install_rpath: '$ORIGIN/..')
endif
