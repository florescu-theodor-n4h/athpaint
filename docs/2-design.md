# Phase 2: Design

```
src/core    no GUI dependency
  image     ARGB raster and whole-image transforms
  draw      primitives, patterns, shapes, gradients, bitmap font text
  font      5x7 font with composed accents, UTF-8 decoding
  l10n      message catalogs (po/*.txt embedded at build time)
  io        PNG (alpha, files and memory), BMP, PPM, PostScript
  gif       octree colour quantiser, LZW, animated GIF writer
  layers    Doc: tree of layers and groups, compositing, .athl format
  hist      HistTree: n-ary tree of edits, LCA based navigation, pruning
  graph     Graph, CSR adjacency, union-find, heap, classic algorithms
  pixgraph  graphs over pixels: components, region colouring, maze, path
  mesh      triangle meshes, import, analysis graphs, BVH, rasteriser
  units     px/in/cm conversion and ruler steps
  dock      panel placement, drop zones, hints
  cursor    cursor bitmaps and tool mapping
  app       state, tools, selection, commands, dialogs, clipboard hooks
  view      canvas area: rulers, grid, scrolling, overlays, canvas input
  ui        menu and panel contents and their geometry, panel drag
  script    sandboxed Lua and turtle
  ribbon    icon art, ribbon layout, hit test and rendering
  config    settings file in $XDG_CONFIG_HOME or ~/.config
src/xaw     Athena widgets over the core
src/wl      shell.c (software widgets, testable headless) and main.c (Wayland)
scripts     Lua drawings, embedded at build time by tools/embed.lua
po          catalogs, embedded by tools/embed_po.lua
```

## Rules

- A frontend only creates widgets, shows pixels and forwards input.
  Behaviour lives in the core so both frontends match.
- Menus, panel items and their rectangles come from `ui`. Every user visible
  string goes through `_()`.
- Dialogs are data (`Dialog` in `app.h`); each frontend renders them.
- A drag previews by restoring the pre-stroke image and drawing again.
- Floating panels stay inside the main window, because Wayland clients cannot
  position top level windows.
- Lua gets no `io`, `os`, `package`, `load` or `setmetatable`, and has
  instruction, memory and drawing limits.

## Layers (Doc)

A `Doc` is a tree. Inner nodes are groups, leaves hold a W x H ARGB image,
transparent is `0x00000000`. All leaves share one size. Compositing is a
post-order walk: a group is rendered isolated into a temporary image and then
blended into its parent with its own opacity and blend mode. Tools paint on
`doc.leaf` (the paint layer); `doc.active` may also be a group, for moving,
properties and deletion. Layer ids are stable and are what history refers to.

## History tree (HistTree)

```
root (initial state)
 +- edit 1 - edit 2 - edit 3        <- older branch
 |     \
 |      +- edit 2b - edit 3b        <- current, after undoing twice and drawing
```

Each node stores what is needed to go both ways:

- pixel nodes: layer id, changed rectangle, pixels before and after;
- stack nodes: full clones of the `Doc` before and after (layer operations,
  resizes, transforms of the whole image).

`hist_goto` finds the lowest common ancestor of the current and the target node
and undoes up to it, then redoes down. Redo follows the most recently visited
child. When memory exceeds the limit the least recently used leaf that is not
an ancestor of the current node is evicted, repeatedly.

## Graph theory

`graph` provides undirected or directed weighted graphs with CSR adjacency, a
binary heap, union-find, BFS, DFS, Dijkstra, Kruskal and Prim (tested to agree),
connected components, Tarjan strong components, bridges and cut vertices,
bipartite test, Welsh-Powell colouring and Kahn topological sort.

Uses in the program: the Graph tool and panel; region adjacency graph colouring;
maze fill (random spanning tree of a cell grid); least-cost path on pixels; the
mesh edge graph and the mesh dual graph; the layer tree; the history tree; the
octree colour quantiser; the BVH.

## Mesh (3D mode)

A mesh is a vertex array and triangle indices. Import fans polygons into
triangles and welds duplicate vertices. The edge graph feeds Dijkstra and MST;
the dual graph (faces joined across shared edges) gives components,
orientability by BFS and face colouring. Euler characteristic V - E + F and
genus follow from the counts. A BVH over the triangles answers picking rays.
Rendering is a z-buffered flat shader and a line drawer into an image the size of
the canvas, shown as an overlay and stamped into a layer on request.

## Clipboard

The core keeps an internal clip and calls `publish` after copy or cut. On paste
it calls `fetch`; if the frontend cannot supply an image, the internal clip is
used. Wayland uses `wl_data_device` with `image/png`; X11 uses the CLIPBOARD
selection through Xt with the `image/png` target.

## Localisation

`po/<code>.txt` has lines `msgid<TAB>msgstr` (`\n` and `\t` escaped) and a
`@name` line. Missing entries fall back to English. The bitmap font composes
accents from base letters, so the Wayland frontend shows UTF-8. Athena labels use
Latin-1, so characters outside it are reduced to their base letter.

## Themes

The ribbon is rendered by the core into an image, so both frontends match. It
replaces the Tools panel, wraps on narrow windows and shows the hovered name in
the status line. Settings are `key=value` lines; only `theme` exists.

## Docking

`ui_drag_*` hold the whole drag in `App.drag`: threshold, floating position, the
candidate side and the hint rectangle. A drop zone is a band along each edge of the
work area, or any panel edge within a few pixels of it. Both frontends only draw
`App.drag.hint`.
