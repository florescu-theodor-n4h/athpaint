# SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
# SPDX-License-Identifier: GPL-3.0-or-later

project('athpaint', 'c',
  version: '1.0.0',
  license: 'GPL-3.0-or-later',
  meson_version: '>=1.3.0',
  default_options: ['c_std=c11', 'warning_level=3', 'buildtype=debugoptimized'])

cc = meson.get_compiler('c')
add_project_arguments('-D_POSIX_C_SOURCE=200809L', language: 'c')

m_dep = cc.find_library('m', required: false)
png_dep = dependency('libpng', required: get_option('libpng'))
lua_dep = dependency('lua5.4', 'lua-5.4', 'lua54', required: get_option('lua'))
feature_args = []
if png_dep.found()
  feature_args += '-DHAVE_LIBPNG'
endif
if lua_dep.found()
  feature_args += '-DHAVE_LUA'
endif

lua_prog = find_program('lua5.4', 'lua')
scripts = files(
  'scripts/koch.lua',
  'scripts/dragon.lua',
  'scripts/tree.lua',
  'scripts/sierpinski.lua',
  'scripts/checkers.lua',
  'scripts/doodle.lua',
)
scripts_h = custom_target('scripts_gen',
  input: scripts,
  output: 'scripts_gen.h',
  command: [lua_prog, files('tools/embed.lua'), '@OUTPUT@', '@INPUT@'])

po_files = files('po/en.txt', 'po/ro.txt', 'po/de.txt', 'po/fr.txt', 'po/es.txt')
catalogs_h = custom_target('catalogs_gen',
  input: po_files,
  output: 'catalogs_gen.h',
  command: [lua_prog, files('tools/embed_po.lua'), '@OUTPUT@', '@INPUT@'])

help_pages = ['Index', 'Start', 'Keys', 'Screen', 'Tools', 'Shapes', 'Select', 'Colors', 'View',
  'Image', 'Layers', 'History', 'Files', 'Documents', 'Print', 'Scene', 'Struts', 'Rockets',
  'Towing', 'Mesh', 'Graph', 'Lua', 'DolDoc', 'Forms', 'Library', 'Trouble', 'Build',
  'Architecture', 'Hacking', 'Testing', 'Accel', 'Effects', 'Fills', 'Demos', 'Settings',
  'Brushes', 'Patterns', 'Zoom', 'Gallery', 'Source', 'Frontends', 'Internals', 'Map']
help_files = []
foreach page : help_pages
  help_files += files('help' / page + '.DD')
endforeach
docs_h = custom_target('docs_gen',
  input: help_files + files('help/templeos.png', 'docs/1-requirements.md', 'docs/2-design.md',
    'docs/3-implementation.md', 'docs/4-verification.md'),
  output: 'docs_gen.h',
  command: [lua_prog, files('tools/embed_docs.lua'), '@OUTPUT@', '@INPUT@'])
dl_dep = cc.find_library('dl', required: false)

subdir('src/doldoc')

core_inc = include_directories('src/core')
core = static_library('athcore',
  files(
    'src/core/accel.c',
    'src/core/app.c',
    'src/core/appgraph.c',
    'src/core/appmesh.c',
    'src/core/appscene.c',
    'src/core/scene.c',
    'src/core/scene_io.c',
    'src/core/scene_link.c',
    'src/core/scene_pick.c',
    'src/core/scene_render.c',
    'src/core/scene_rig.c',
    'src/core/scene_sim.c',
    'src/core/scene_view.c',
    'src/core/config.c',
    'src/core/cursor.c',
    'src/core/dock.c',
    'src/core/draw.c',
    'src/core/gif.c',
    'src/core/graph.c',
    'src/core/help.c',
    'src/core/hist.c',
    'src/core/image.c',
    'src/core/io.c',
    'src/core/job.c',
    'src/core/l10n.c',
    'src/core/layers.c',
    'src/core/mesh.c',
    'src/core/pick.c',
    'src/core/pixgraph.c',
    'src/core/png_mini.c',
    'src/core/report.c',
    'src/core/ribbon.c',
    'src/core/sysgraph.c',
    'src/core/tools.c',
    'src/core/ui.c',
    'src/core/units.c',
    'src/core/view.c',
    'src/core/present.c',
    'src/core/zoom.c',
    'src/core/opticon.c',
  ) + files(lua_dep.found() ? 'src/core/script.c' : 'src/core/script_none.c') +
    [scripts_h, catalogs_h, docs_h],
  c_args: feature_args + ['-DACCEL_INSTALL_DIR="' + get_option('prefix') / get_option('libdir') / 'athpaint' + '"'],
  dependencies: [m_dep, png_dep, lua_dep, dl_dep, doldoc_dep])
core_dep = declare_dependency(link_with: core, include_directories: core_inc,
  dependencies: [m_dep, dl_dep, doldoc_dep])

subdir('src/gles')
subdir('src/xaw')
subdir('src/wl')
subdir('tests')
