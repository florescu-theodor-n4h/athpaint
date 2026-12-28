# Phase 3: Implementation

## Iteration 1

Built in this order, each layer depending only on the ones before it:

1. Raster: `image`, `draw`, `font`, `io`, `units`, `dock`.
2. Behaviour: `app`, `view`, `ui`, `script` and the Lua drawings.
3. Frontends: `xaw`, then `wl`.
4. Build: Meson, with scripts embedded by `tools/embed.lua`.

| Defect | Fix |
|--------|-----|
| Escape during a selection drag could discard an undo step | Cancel only unfinished shapes |
| Clicking a panel title could float the panel | Require movement before docking |
| Save could replace another file silently | Ask before overwriting; write through a temporary file |
| Lua could loop for ever inside C code or finalizers | Remove the table library and `setmetatable` |
| Athena main window ignored all shortcuts | Deliver its key events directly |
| Wayland client aborted on startup | Handle the seat name event |

## Iteration 2

1. Pure modules with tests first: `graph`, `pixgraph`, `layers`, `hist`, `l10n`
   and the UTF-8 font, then `mesh` and `gif`.
2. Integration: `app` now holds a `Doc` and a `HistTree` instead of one image and
   two stacks; tools paint on the paint layer; structure changes snapshot the
   whole document. `ui` gained the Layers, History, Graph and Mesh panels, the
   drag logic and the dock hint. `view` composites layers and overlays graph and
   mesh.
3. Frontends: own cursor bitmaps, dock hint (dithered frame on Wayland, four
   frame windows on Athena), clipboard (`wl_data_device`, Xt selections),
   language switching.
4. Catalogs for four languages, checked against the code by `tools/catalog.lua`.

| Defect | Fix |
|--------|-----|
| Wayland cursor was always the theme default | Draw cursors from our own bitmaps, per tool and region |
| Panels did not snap and gave no hint | One shared drag with a larger drop band, edge proximity and a visible hint |
| Panels jumped when only clicked | Drag threshold kept in the shared logic |
| Test used a 4 element array for a 5 vertex graph (found by UBSan) | Fixed the test |
| Mesh looked black with a black foreground | Use a visible default colour |
| History statistics line was clipped | Shorter text |
