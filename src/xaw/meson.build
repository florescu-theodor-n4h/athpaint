# SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors
# SPDX-License-Identifier: GPL-3.0-or-later

xaw_opt = get_option('xaw')
xaw_deps = [
  dependency('xaw7', required: xaw_opt),
  dependency('xt', required: xaw_opt),
  dependency('xmu', required: xaw_opt),
  dependency('x11', required: xaw_opt),
]
build_xaw = true
foreach d : xaw_deps
  build_xaw = build_xaw and d.found()
endforeach

if build_xaw
  athpaint_xaw = executable('athpaint-xaw', files('main.c'),
    dependencies: [core_dep] + xaw_deps, install: true)
endif
