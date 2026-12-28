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
| F11 | System clipboard for images (PNG) on X11 and Wayland, with an internal fallback. |
| F12 | History is a tree (`HistTree`): undo and redo follow a branch, any node can be visited, edits after an undo start a new branch. |
| F13 | Layers form a tree of layers and groups with visibility, opacity, blend mode and lock. Native layered file `.athl`. |
| F14 | More shapes: star, regular n-gon, linear and radial gradient. |
| F15 | Graph tool: place vertices and edges, run BFS, DFS, Dijkstra, Prim, Kruskal, components, strong components, colouring, bipartite test, topological order, bridges and cut vertices, and draw the result onto a layer. |
| F16 | Pixel graph features: least-cost path tool (Dijkstra on pixels), region colouring through a region adjacency graph, maze fill (spanning tree). |
| F17 | 3D mode: simple meshes (primitives, OBJ and STL import), rotate, scale, normalise, flip, subdivide, flat and wire rendering, stamp to layer. Mesh analysis through graph theory: edge graph, dual graph, Euler characteristic, genus, orientability, face colouring, shortest path, BVH picking. |
| F18 | Localisation: English, Romanian, German, French, Spanish; chosen from the environment or the Help menu. |
| F19 | Export the layers as an animated GIF (each layer a frame, or cumulative). |
| F20 | Cursors are drawn per tool and per region, independent of the cursor theme. |
| F21 | While dragging a panel the target dock edge is previewed, and releasing near an edge docks it. |
| F22 | Two themes chosen in the Settings menu: classic text, and a top ribbon with icons. The choice is saved under `~/.config`. |
| F23 | The About dialog shows a TempleOS inspired temple icon. |

## Non-functional requirements

- C11 and POSIX.1-2008.
- Few dependencies: libpng, Lua 5.4, libXaw/Xt/Xmu/X11, wayland-client,
  wayland-cursor, xkbcommon. No libdecor.
- Meson build with automated tests.
- Unsaved work is never discarded without confirmation.

## Out of scope

Further themes, general animation (only the layer to GIF export), right-to-left
scripts, vector (re-editable) shapes, non-image clipboard data.
