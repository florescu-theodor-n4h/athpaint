# AthPaint

A pixel paint editor with TempleOS colours, Windows 95 bevels and classic UNIX
widgets. One C11 core, two frontends:

- `athpaint-xaw`: X11 with Athena (Xaw) widgets.
- `athpaint-wl`: native Wayland, with its own small widget layer and no libdecor.

Highlights: all the jspaint tools, layer trees with groups and blend modes, a
history tree, system clipboard, rulers in px/in/cm, dockable panels with a drop
hint, a graph-theory tool, a simple 3D mesh mode, layer-to-GIF export, Lua
drawings, and five languages.

### Themes

Pick one in the Settings menu:

- **Classic text** (default): the Tools panel with text buttons.
- **Ribbon icons**: a bar under the menu with 16-colour icons for files,
  clipboard, undo and every tool. Hover to read the name in the status line.

The choice is saved in `$XDG_CONFIG_HOME/athpaint/settings`, by default
`~/.config/athpaint/settings`.

## Build

Ubuntu 24.04 packages:

```sh
sudo apt install meson gcc lua5.4 liblua5.4-dev libpng-dev libxaw7-dev libxt-dev \
    libxmu-dev libwayland-dev wayland-protocols libxkbcommon-dev
```

```sh
meson setup build
meson compile -C build
```

Either frontend can be turned off with `-Dxaw=disabled` or `-Dwayland=disabled`.

## Run

```sh
build/src/xaw/athpaint-xaw [--lang CODE] [--script FILE.lua] [--screenshot OUT.png] [IMAGE]
build/src/wl/athpaint-wl   [--lang CODE] [--script FILE.lua] [--snapshot OUT.png]   [IMAGE]
```

`--snapshot` needs no compositor. The language comes from `LC_ALL`, `LC_MESSAGES`
or `LANG` unless `--lang` or the Help menu says otherwise (`en`, `ro`, `de`, `fr`,
`es`).

Files: PNG (with transparency), 24-bit BMP and PPM for flat images; `.athl` keeps
all layers. Meshes: OBJ and STL (ASCII and binary).

## Using it

| Action | How |
|--------|-----|
| Foreground or background colour | Left or right click a swatch |
| Draw with the background colour | Right button |
| Colour eraser | Eraser with the right button |
| Straight lines, squares, circles | Hold Shift |
| Finish a polygon | Click near its first point, or Enter |
| Cancel a shape | Escape |
| Copy a selection while dragging | Hold Ctrl |
| Pan | Middle drag or the Pan tool; release to glide |
| Scroll, scroll sideways, zoom | Wheel, Shift+wheel, Ctrl+wheel |
| Change units (px, in, cm) | Click the ruler corner, or Ctrl+U |
| Dock or float a panel | Drag its title; a yellow frame shows the target edge |
| Hide or show a panel | Window menu |

The Help menu lists the keyboard shortcuts and switches the language.

### Clipboard

Copy and cut publish the selection as `image/png`; paste reads an image from
another program first and falls back to the internal clip. On X11 this is the
CLIPBOARD selection, on Wayland `wl_data_device`.

### Layers and history

The Layers panel shows a tree. `o` toggles visibility, `+` and `-` fold a group,
a click selects. Drawing goes to the starred layer. Groups hold layers; In and
Out move a layer into or out of the group above. Blend modes: normal, multiply,
screen, add, xor. Locked layers refuse drawing.

History is a tree. Undo and redo walk one branch. Drawing after an undo starts a
new branch; click any row in the History panel to jump there (`>` current, `*`
on the path to it). Old branches are dropped, least recently used first, when the
history grows past 96 MiB.

### More shapes

Star and Ngon (centre to edge, 3 to 12 sides), linear or radial Gradient from
foreground to background, and Path, which follows image edges between two points
(Dijkstra over pixels).

### Graph tool

Click to add a vertex, drag from one vertex to another to add an edge, right click
a vertex to delete it, click a vertex to make it the source and Shift+click for the
target. The Graph panel (or Graph menu) runs BFS, DFS, Dijkstra, Prim, Kruskal,
components, strong components, colouring, bipartite test, topological order,
bridges and cut vertices, and shows the result on the canvas. Draw puts it into the
layer. Regions colours enclosed areas using graph colouring of the region
adjacency graph. Maze fills the image or selection with a random spanning tree.

### 3D mode

Pick a shape in the Mesh panel or import an OBJ or STL file. Drag to rotate, wheel
to zoom, click to pick vertices (two picks show the shortest path along edges).
The panel shows vertices, edges, faces, Euler characteristic, genus, orientability
and BVH size. Normalize, flip normals, subdivide, face colouring (graph colouring
of the dual graph), wire, flat or both, orthographic or perspective. Stamp renders
into the active layer.

### GIF

File > Export GIF writes each visible top level layer as a frame (or cumulative
frames). Colours are reduced with an octree quantiser; transparency is kept.

### Printing

Set the DPI (Measure panel), then File > Print to PS. The page has the true
physical size. Send the file to your printer with `lp print.ps`.

## Lua turtle

The Turtle panel runs the drawings in `scripts/`. File > Run Lua runs your own.
The turtle starts in the centre, heading up, with the foreground colour.

| Function | Meaning |
|----------|---------|
| `forward(d)`, `turn(deg)`, `heading(deg)` | Move and rotate (positive is left) |
| `penup()`, `pendown()`, `moveto(x, y)` | Pen control |
| `position()` | Returns x, y, heading |
| `width(n)`, `color(0xRRGGBB)` | Pen style |
| `line(x1, y1, x2, y2)`, `rect(x, y, w, h)` | Direct drawing |
| `size()`, `colors()` | Canvas size; foreground and background |

Scripts have no file, process or module access, and are stopped if they run too
long, use more than 32 MiB or draw too much. One run is one history node.

## Test

```sh
meson test -C build --print-errorlogs
```

The `gui` suite uses `xvfb-run` and a headless `labwc`, and is skipped when they
are not installed.

## Known limits

- Clipboard carries images only.
- Text uses one built-in font with composed accents; Athena labels are Latin-1,
  so Romanian letters outside Latin-1 show as their base letter there.
- Not included from jspaint: animation (only the GIF export), its themes,
  wallpaper.
- Floating panels stay inside the main window.
- The Wayland frontend does not scale for HiDPI.
- The Athena frontend needs a 24 or 32 bit TrueColor display.
- Shapes are pixels once drawn; there are no re-editable vector objects.

## License

Copyright (C) 2026 Florescu Theodor-Adrian and contributors.

AthPaint is free software: you can redistribute it and/or modify it under the
terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later
version. It is distributed without any warranty. See [LICENSE](LICENSE).

SPDX-License-Identifier: `GPL-3.0-or-later`

AthPaint is inspired by TempleOS by Terry A. Davis and is not affiliated with it.
