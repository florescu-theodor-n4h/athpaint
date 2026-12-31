# AthPaint

A pixel paint editor with TempleOS colours, Windows 95 bevels and classic UNIX
widgets. One C11 core, two frontends:

- `athpaint-xaw`: X11 with Athena (Xaw) widgets.
- `athpaint-wl`: native Wayland, with its own widget layer and no libdecor.

It has the jspaint tools, layer trees, a history tree, DolDoc documents, custom
colors with alpha, a screen color picker, effects, maze and fractal fills, a
small 3D CAD with struts and rockets, graph reports, Lua drawings and five
languages.

## Quick start

```sh
sudo apt install meson gcc lua5.4 libxaw7-dev libxt-dev libxmu-dev libwayland-dev \
    wayland-protocols libxkbcommon-dev
meson setup build
meson compile -C build
build/src/wl/athpaint-wl
```

Optional packages: `liblua5.4-dev` (drawings and macros), `libpng-dev` (without
it a built-in PNG codec is used) and `libegl-dev libgles-dev` (3D API
acceleration). Install under `/usr/local` with
`sudo meson install -C build && sudo ldconfig`.

## Manual

The manual is built into the program (Help > Manual) and lives in [`help/`](help),
one DolDoc page per subject. Start at [`help/Index.DD`](help/Index.DD).

| Subject | Pages |
|---------|-------|
| Start | `Start`, `Keys`, `Screen` |
| Painting | `Tools`, `Shapes`, `Select`, `Colors`, `Effects`, `Fills`, `View`, `Image`, `Layers`, `History` |
| Saving | `Files`, `Documents`, `Print` |
| 3D | `Scene`, `Struts`, `Rockets`, `Towing`, `Mesh` |
| Extras | `Graph`, `Demos`, `Lua`, `DolDoc`, `Forms`, `Library` |
| Working on it | `Build`, `Architecture`, `Hacking`, `Testing`, `Accel`, `Trouble` |

The engineering record in [`docs/`](docs) (requirements, design, implementation,
verification) is also readable inside the manual.

## Libraries

- `libdoldoc`: TempleOS DolDoc documents and sprites (`pkg-config doldoc`).
- `libminigles` and `render_gles.so`: run-time loaded OpenGL ES acceleration,
  switched on in Settings.

GTK 3 is optional and only loaded at run time.

## License

Copyright (C) 2026 Florescu Theodor-Adrian and contributors.

AthPaint is free software: you can redistribute it and/or modify it under the
terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later
version. It is distributed without any warranty. See [LICENSE](LICENSE).

SPDX-License-Identifier: `GPL-3.0-or-later`

AthPaint is inspired by TempleOS by Terry A. Davis and is not affiliated with it.
The DolDoc code is a C translation of the public domain TempleOS sources, and
`help/templeos.png` is a TempleOS picture.
