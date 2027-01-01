# Phase 2: Design

```
src/doldoc  libdoldoc: DolDoc parse, layout, drawing and saving, 5x7 font
src/core    no GUI dependency
  image     ARGB raster and whole-image transforms
  draw      primitives, patterns, shapes, gradients, bitmap font text
  font      wrappers over the library font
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
  help      manual and document viewer, links, history, .DD load and save
  job       background child processes: print command and GTK 3 dialogs
help        the manual (DolDoc), embedded by tools/embed_docs.lua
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
the status line. Settings are `key=value` lines: `theme`, `print_command`,
`gtk_dialogs` and `scale`.

## Printing and GTK 3

The print dialog writes PostScript to a temporary file and runs
`sh -c '<command> "$1"; rm -f "$1"'` with the file as `$1`, so the file name is
data and never code. The command itself is the user's own setting.

GTK 3 is found with `dlopen` and `dlsym`; there are no headers and no link
dependency. A GTK dialog runs in a forked child, so the GTK main loop never mixes
with Xt or Wayland. The child returns the chosen path through a pipe and
`app_tick` collects it. If the image changed while an Open dialog was up, the
built-in dialog asks before discarding the changes.

## Border resize

`view` owns the handles, the preview outline and the canvas cursor. Releasing the
drag resizes all layers through `doc_resize` as one history node.

## Interface scale

Only the Wayland frontend scales. The shell is rendered at logical size and each
pixel is repeated. A compositor output scale is passed to `buffer_scale`. When it
is 1, the automatic rule uses 2x for at least 144 DPI and 2560 pixels of width,
and 3x for at least 240 DPI and 3840 pixels. This is separate from the document
DPI used for printing.

## DolDoc

A C translation of the command grammar in TempleOS `Adam/DolDoc` (public
domain): a two letter code, `+`/`-` flags and arguments, with each command's
default flags deciding which arguments may be positional. Layout follows the TOS
rules for indentation, trees, centring and word wrap on a character grid. Sprites,
forms and macros are not run. `$BM,"file.bmp"$` is an AthPaint addition for
pictures. While the manual is open it is drawn in the canvas area, so both
frontends share it.

The engine is its own library, `libdoldoc`, with no dependency beyond libc; it
draws into a caller's ARGB buffer and asks a callback for pictures. A saved file
is the text, a NUL byte, then TempleOS style records (`num`, `flags`, `size`,
`use_cnt`, data). Record 1 is a PNG preview and record 2 the `.athl` layers.
Notes follow an anchor named `notes`. Links whose target starts with `cmd:` run
one of a fixed list of commands, none of which discards work without asking.

## Redraw cost

The Wayland frontend keeps a copy of what each buffer shows and only scales and
damages the row bands that changed. The manual page is cached between events.

## Scene

`scene*.c` is GUI independent: objects, camera, picking, a z-buffered renderer and
a fixed step (600 Hz) strut and rocket simulation. `appscene.c` connects it to
commands, keys and files. The older mesh viewer remains as the inspector.

The rig is depth tested against the mesh z-buffer. A link that ends on a mesh
creates a hook node (`SceneNode.body`) at its centre; the mesh follows that node.
Hooked meshes translate but do not rotate. Hooks live in the rig, so Reset and
scene files keep them.

## Acceleration

`src/gles` is separate from the core. `libminigles` holds trampolines generated
from the Khronos headers by `tools/gen_gles.lua` and fills them with `dlopen`,
from a constructor where the compiler has one. Before creating a context it
probes each driver choice in a child process, because a broken driver can abort.
`render_gles.so` links to it and exports one `AccelModule` table. `core/accel.c`
loads that module only when the setting is on; every call may return false, and
the caller then does the work itself. Nothing graphical is linked into the
programs.

### Direct presentation

With acceleration on, `view` may leave a zero-alpha hole where the zoomed
picture belongs (`App.direct`, `App.layer`) and `core/present.c` hands the
picture, the zoom maps and an optional overlay to the module. The module's API is
`supports`, `present`, `present_wait` and `present_stop`; any of them may say no,
and the frontend then draws as before.

- Wayland: the picture goes to a synchronised subsurface under the main surface,
  whose shared memory buffer is ARGB only on frames that have the hole. The
  compositor blends the two. A worker thread renders, so the main thread can copy
  the widgets meanwhile.
- X11: EGL draws into the canvas window on the main thread, widgets as an
  overlay texture.

`supports` for Wayland is decided once, when the module opens and before any GL
context exists, and only if the frontend called `accel_prefer(PRESENT_WAYLAND)`
and the optional dmabuf module is not providing buffers;
X11 never probes. A forked child opens its own connection, requires
`zwp_linux_dmabuf_v1` and draws a few frames on an unmapped surface, because a
rejected buffer is a fatal protocol error that cannot be undone. Forking with a
live context crashes the PowerVR driver, hence the timing. Only the first driver
choice is tried, and `zink` overrides are removed from the environment while a
driver starts. The Wayland surface asks for alpha because that driver cannot
render XRGB8888 on its render node. A compositor can still crash on a buffer it
accepted as valid; no client can rule that out.

The worker is a state machine held in one C11 atomic:

```
IDLE -> SUBMITTED -> DONE or FAILED -> SUBMITTED ...
any finished state -> QUIT
```

The main thread alone writes SUBMITTED and QUIT, the worker alone writes DONE and
FAILED. Release and acquire ordering hand over the frame. There are no locks; two
pipes only put the waiting side to sleep. The first frame is waited for, so a
failure is known before anything is committed.

The presenter is used only when `present_worth` times it faster than the
processor for the current view size.

### Optional dmabuf module

`gles/dmabuf_module.c` builds into its own `dmabuf_gles.so` (meson feature
`dmabuf`). `core/accel.c` loads it only with `ATHPAINT_DMABUF=1` and hands its
`AccelDmabuf` table to `render_gles`; without it GLES presents through EGL as
above. It opens `libgbm` with `dlopen`, renders into LINEAR ARGB8888 buffers of
its own and offers them with the protocol's non-fatal `create` request. It is
experimental: offscreen frames match the processor, but no compositor on the
development board has accepted one, and a broken `zink` compositor crashes on
the request.
## Tools on the picture

`core/tools.c` holds the region tools. All take an image, a mask and parameters
and change only masked pixels, so the app wraps them in one checkpoint. The mask
is the current selection, or the connected area under the click. Snapping rounds
pointer positions to the grid before the tools see them.

## Graph reports

`core/report.c` turns a graph and an algorithm result into DolDoc text, shown by
the manual viewer as a page named `graph:report`. Its links run app commands:
draw the tree on a new layer, draw the graph, save the page. `core/sysgraph.c`
fills a graph with vertex labels from the file system, `/proc` or `/sys`; a
missing file only means an empty result.

## Zoom

`core/zoom.c` turns the view into a source column and row per screen pixel and
copies repeated rows. The same maps feed `gles/zoom_gles.c`, so both sample the
same pixels. Reading frames back from the GPU is slow on some hardware, so the
two are timed once per view size and the faster one is kept. Option icons are
drawn by `core/opticon.c` for both frontends and the ribbon.

## Docking

`ui_drag_*` hold the whole drag in `App.drag`: threshold, floating position, the
candidate side and the hint rectangle. A drop zone is a band along each edge of the
work area, or any panel edge within a few pixels of it. Both frontends only draw
`App.drag.hint`.
