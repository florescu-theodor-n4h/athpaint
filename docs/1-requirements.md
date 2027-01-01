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
| F23 | The About dialog shows a TempleOS inspired picture (see F51). |
| F24 | Print dialog with an editable print command, a list of common CUPS commands, and a saved default. The file name is never interpreted by the shell. |
| F25 | When GTK 3 can be loaded at run time, the print dialog offers it, and a saved setting uses it for Open and Save As. Without GTK 3 everything else works. |
| F26 | Shift+wheel scrolls sideways. |
| F27 | Dragging the right edge, bottom edge or corner of the image resizes it, with resize cursors. The change can be undone. |
| F28 | The Wayland frontend scales its interface for dense screens, automatically or by a saved setting (1x, 2x, 3x). |
| F29 | Layer opacity can be changed directly in the Layers panel. |
| F30 | Built-in DolDoc viewer: colours, centring, indentation, word wrap, trees, links, anchors and BMP pictures. `.DD` files can be opened. |
| F31 | The help manual is written in DolDoc and is built into both programs. |
| F32 | The DolDoc engine is a separate library with a public header and a pkg-config file, installed with the programs under `/usr/local` by default. |
| F33 | `.DD` is the default save format: a DolDoc holding the picture and all layers, plus notes. |
| F34 | The drawing's document is the start screen when no file is given, with links for the file, edit, print and tool commands. |
| F35 | Pointer movement stays responsive on dense screens. |
| F36 | The ribbon has captioned sections, drop-down galleries and the palette. |
| F37 | The Athena frontend scales its interface. |
| F38 | DolDoc reads TempleOS documents and saves them unchanged, draws sprites, runs forms, hands macros to the host (Lua now, a HolyC runtime later) and reads and writes 2D and 3D sprites. |
| F39 | 3D scene with several objects, transforms, picking, snapping, save, load and export. |
| F40 | Strut style physics and rockets after the TempleOS Strut and rocket programs. |
| F41 | Struts, masses, rockets and smoke are hidden by meshes in front of them. |
| F42 | Springs, connectors and thrusters can end on a mesh, a rocket or a mass, so rockets can tow any of them. |
| F43 | Scene targets are highlighted under the pointer; links are made by dragging or by two clicks; Esc cancels. |
| F44 | The manual is a set of small DolDoc pages, written in plain lively English, covering every feature. |
| F45 | An optional, saved "3D API acceleration" setting offloads layer blending and scene triangles to OpenGL ES, falling back to the processor. |
| F46 | `libminigles` loads EGL, GLES and wayland-egl at run time and exports their symbols; on Imagination hardware it tries the `es_drm` Mesa driver first. |
| F47 | Build instructions, architecture, hacking, testing and these documents are readable in the DolDoc manual. |
| F48 | Colors may carry alpha and blend over the pixels below; kept swatches are saved. |
| F49 | A color can be taken from any window on screen (wlr-screencopy or the X11 root window). |
| F50 | libpng and Lua are optional at build time; PNG keeps working without libpng. |
| F51 | The About dialog shows a TempleOS picture. |
| F52 | A grid with a chosen spacing can be shown, and drawing can snap to it. |
| F53 | A magic wand selects a same-colored area with a tolerance; effects (grayscale, sepia, brightness, contrast, posterize, pixelate, blur, sharpen, outline, noise) act on the selection or the active layer. |
| F54 | Maze and fractal fill are tools: a click fills only the clicked shape or selection; a maze can show its solution. |
| F55 | Graph results open as a DolDoc report with tables and links; search and spanning trees can be drawn as tidy trees onto a new layer. |
| F56 | A graph can be read from a picture's regions, from a 3D strut structure, and, under Demos, from a directory tree, the process tree, network routes and the device tree. |
| F57 | Zoom is a fraction from 1/8 to 32; zoom steps glide toward their target and keep the point under the pointer still. |
| F58 | With 3D API acceleration on, zoomed drawing may use the GPU when that is faster. |
| F59 | Brush, size, pattern, shape and fractal choices show small preview icons. |
| F60 | If two gliding frames in a row take over 40 ms, zoom switches to whole, unanimated steps until 100% is chosen. |
| F61 | With acceleration on, the zoomed canvas may be presented straight to the Wayland or X11 window, only after a support check and when faster; any failure falls back to the processor without ending the program. |

## Non-functional requirements

- C11 and POSIX.1-2008.
- Few dependencies: libpng, Lua 5.4, libXaw/Xt/Xmu/X11, wayland-client,
  xkbcommon. No libdecor. GTK 3 is optional and only loaded at run time; it is
  not needed to build.
- Meson build with automated tests.
- Unsaved work is never discarded without confirmation.

## Out of scope

Further themes, general animation (only the layer to GIF export), right-to-left
scripts, vector (re-editable) shapes, non-image clipboard data.
