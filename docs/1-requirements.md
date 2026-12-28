# Phase 1: Requirements

Waterfall model. Each phase is finished and committed before the next one starts.

## Product

AthPaint is a pixel paint editor with a TempleOS colour scheme, Windows 95 bevels
and classic UNIX widgets.

## Functional requirements

| Id | Requirement |
|----|-------------|
| F1 | Two frontends over one C core: X11 Athena (Xaw) and native Wayland. |
| F2 | All jspaint tools: free-form select, select, eraser and colour eraser, fill, pick colour, magnifier, pencil, brush, airbrush, text, line, curve, rectangle, polygon, ellipse, rounded rectangle. |
| F3 | jspaint menu operations: new, open, save, save as, undo, redo, repeat, cut, copy, paste, clear selection, select all, copy to, paste from, flip, rotate, stretch and skew, invert, attributes, clear image, opaque or transparent selection, edit colours, zoom, grid, thumbnail. |
| F4 | Top and left rulers in pixels, inches or centimetres, with matching grids and a DPI setting. |
| F5 | Measure tool (distance, angle, size) and size of the last change. |
| F6 | PostScript export at true physical size for printing. |
| F7 | Scrollbars, wheel scrolling, drag panning with momentum. |
| F8 | Pattern and fractal fills, checkers, doodles and turtle graphics. |
| F9 | Scripts are written in Lua and run in a sandbox. |
| F10 | Panels can be dragged, docked to any edge, floated and hidden. |

## Non-functional requirements

- C11 and POSIX.1-2008.
- Few dependencies: libpng, Lua 5.4, libXaw/Xt/Xmu/X11, wayland-client,
  wayland-cursor, xkbcommon. No libdecor.
- Meson build with automated tests.
- Unsaved work is never discarded without confirmation.

## Out of scope

Exchange with the system clipboard, animated GIF, history tree, localisation.
