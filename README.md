# AthPaint

A small pixel paint editor with TempleOS colours, Windows 95 bevels and classic
UNIX widgets. One C11 core, two frontends:

- `athpaint-xaw`: X11 with Athena (Xaw) widgets.
- `athpaint-wl`: native Wayland, with its own small widget layer and no libdecor.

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
build/src/xaw/athpaint-xaw [--script FILE.lua] [--screenshot OUT.png] [IMAGE]
build/src/wl/athpaint-wl   [--script FILE.lua] [--snapshot OUT.png]   [IMAGE]
```

`--snapshot` needs no compositor. Images load from PNG and 24-bit BMP, and save
to PNG, BMP or PPM.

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
| Dock or float a panel | Drag its title to an edge, or elsewhere |
| Hide a panel | View menu |

The Help menu lists the keyboard shortcuts.

For printing, set the DPI (Measure panel), then use File > Print to PS. The page
has the true physical size. Send the file to your printer with `lp print.ps`.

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
long, use more than 32 MiB or draw too much. One run is one undo step.

## Test

```sh
meson test -C build --print-errorlogs
```

The `gui` suite uses `xvfb-run` and a headless `labwc`, and is skipped when they
are not installed.

## Known limits

- No system clipboard. Cut, copy and paste stay inside the program; use Copy To
  and Paste From to exchange files.
- Text uses one built-in ASCII font.
- Not included from jspaint: history tree, animation, localisation, themes and
  wallpaper.
- Floating panels stay inside the main window.
- The Wayland frontend does not scale for HiDPI.
- The Athena frontend needs a 24 or 32 bit TrueColor display.
