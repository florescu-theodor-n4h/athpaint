# SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
# SPDX-License-Identifier: GPL-3.0-or-later

doldoc_inc = include_directories('.')
doldoc_lib = library('doldoc',
  files('doldoc.c', 'font.c', 'forms.c', 'items.c', 'layout.c', 'render.c', 'serialize.c',
    'sprite.c', 'sprite_draw.c'),
  version: '2.0.0',
  dependencies: meson.get_compiler('c').find_library('m', required: false),
  install: true)
doldoc_dep = declare_dependency(link_with: doldoc_lib, include_directories: doldoc_inc)
meson.override_dependency('doldoc', doldoc_dep)

install_headers('doldoc.h', 'doldoc_sprite.h')

pkg = import('pkgconfig')
pkg.generate(doldoc_lib,
  name: 'doldoc',
  description: 'TempleOS DolDoc documents: parse, lay out, draw and save',
  url: 'https://github.com/florescu-theodor-n4h/athpaint')
