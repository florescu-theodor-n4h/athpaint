# SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
# SPDX-License-Identifier: GPL-3.0-or-later

doldoc_inc = include_directories('.')
doldoc_lib = library('doldoc',
  files('doldoc.c', 'font.c'),
  version: '1.0.0',
  install: true)
doldoc_dep = declare_dependency(link_with: doldoc_lib, include_directories: doldoc_inc)
meson.override_dependency('doldoc', doldoc_dep)

install_headers('doldoc.h')

pkg = import('pkgconfig')
pkg.generate(doldoc_lib,
  name: 'doldoc',
  description: 'TempleOS DolDoc documents: parse, lay out, draw and save',
  url: 'https://github.com/florescu-theodor-n4h/athpaint')
