# Phase 4: Verification

## Stages

| Stage | Suite | What it covers |
|-------|-------|----------------|
| Unit | `core` | Tools, undo, selection, dialogs, transforms, files, units, docking, view |
| Unit | `graph` | Graph algorithms (Kruskal and Prim agree), union-find, heap, pixel graphs |
| Unit | `mesh` | Primitives, topology (Euler, genus, orientability), OBJ and STL, BVH, camera, rendering |
| Unit | `gif` | Octree and LZW with an independent decoder in the test |
| Unit | `layers` | Layer tree, blend modes, groups, `.athl` format and corrupt files |
| Unit | `hist` | History tree: branches, goto, stack nodes, pruning |
| Unit | `l10n` | UTF-8, composed accents, catalogs, Latin-1 reduction |
| Unit | `help` | DolDoc library, manual links, `.DD` round trip and notes, border resize, Shift+wheel, opacity, print command and settings, scale rule |
| Unit | `features` | Clipboard hooks, layers and history through commands, shapes, graph tool, 3D tool, GIF export, cursors, dock drag, translation coverage of the UI |
| Unit | `catalogs` | Every string in the code exists in every catalog, specifiers match |
| Integration | `shell` | Wayland widget layer with synthetic input, drag hint pixels, cursors |
| Integration | `script` | Built-in drawings, sandbox and resource limits |
| System | `xaw` | Real Athena widgets, keys, dock hint windows, cursor, X selection round trip, language switch |
| System | `wayland` | Window setup against a headless compositor |

Exit criteria: all suites pass, no warnings, Valgrind and UBSan clean on the unit
and integration suites. GIF files were also read with ImageMagick `identify`.

## Traceability

| Requirement | Verified by |
|-------------|-------------|
| F1 | `shell`, `xaw`, `wayland` |
| F2, F3 | `core`, `features` |
| F4, F5 | `core` (units, view), screenshots |
| F6 | `core` (PostScript scale) |
| F7 | `core` (wheel, momentum, drag pan) |
| F8, F9 | `script` |
| F10, F21 | `shell`, `xaw`, `features` (drop zones, hint, order) |
| F11 | `features` (hooks, PNG round trip), `xaw` (X selection) |
| F12 | `hist`, `features` |
| F13 | `layers`, `features` |
| F14 | `features` |
| F15, F16 | `graph`, `features` |
| F17 | `mesh`, `features` |
| F18 | `l10n`, `catalogs`, `features`, `xaw` |
| F19 | `gif`, `features` |
| F20 | `features` (artwork), `shell` (selection by region), `xaw` |
| F22, F23 | `shell` (ribbon, saved settings, About), `xaw` (ribbon, About) |
| F24 | `help`, `shell` and `xaw` (preset list) |
| F25 | manual check under Xvfb that both GTK dialogs open; `help` covers the absent case |
| F26, F27, F29 | `help` |
| F28 | `help` (rule), `wayland` (saved 2x scale) |
| F30, F31, F33, F34 | `help`, `xaw` (manual, Escape), screenshots |
| F32 | staged `meson install` and a program built with `pkg-config doldoc` |
| F35 | `bench_shell` benchmark, `ATHPAINT_PROFILE=1` on a real screen |
| F36 | `shell`, `xaw` (galleries, swatches) |
| F37 | screenshot at 2x under Xvfb |
| F38 | `doldoc` (forms, macros, sprites, every `.DD` and `.HC` under `/opt/tos`), `help` |
| F39, F40 | `scene`, `shell` |
| F41, F42, F43 | `scene` (depth, towing, hover, two clicks) |
| F44, F47 | `help` opens every page from the index and returns |
| F45, F46 | `gles` (symbols, driver choice, blend and scene against the processor), `gles-manual-load` |
| F48 | `tools` (effects under translucent paint); `catalogs` for the new strings |
| F49 | `wayland` (screen capture from a headless compositor) |
| F50 | `tools` (built-in PNG against libpng); a build with `-Dlibpng=disabled -Dlua=disabled` |
| F51 to F54 | `tools` (picture size, grid and snap, wand, effects, maze and fractal stay inside the shape) |
| F57 | `tools` (glide, fixed anchor, limits, pixel mapping at a fractional zoom) |
| F58 | `gles` (GPU zoom equals the processor pixel for pixel), `bench_shell` |
| F59 | `tools` (every icon, brush heads in the ribbon drop-down) |
| F60 | `tools` (forced slow frames fall back to whole steps; 100% resets) |
| F61 | `gles` (presented pixels equal the processor), `wayland` (unsupported compositor falls back), `ATHPAINT_DIRECT=1 meson test -C build xaw` (X11 under Xvfb). On-screen Wayland subsurface presentation needs a manual check on a real desktop. |
| F55, F56 | `tools` (file, process and route graphs from fixtures, picture regions, struts, report links, tree layer) |

## Not covered by automation

The Wayland clipboard needs an input serial from a real seat, so it is only
reviewed, not run. Before a release, on a real desktop:

1. Both frontends: draw with every tool, drag each panel to all four edges and
   check the yellow hint appears and the panel snaps.
2. Wayland: keyboard entry, key repeat, window move and resize, the cursor shapes
   over canvas, panels, title bars and rulers, copy and paste with another program.
3. Athena: keyboard focus under your window manager, the same cursor checks.
4. Print a PostScript export and measure it with a ruler.
5. Import a real OBJ and STL model and rotate it.
6. Switch to each language and look for clipped labels.
7. Choose files and print through the GTK dialogs, and print with the command.
8. On a dense screen, check the automatic interface scale.
