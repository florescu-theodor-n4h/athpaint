# Phase 3: Implementation

Built in this order, each layer depending only on the ones before it:

1. Raster: `image`, `draw`, `font`, `io`, `units`, `dock`.
2. Behaviour: `app`, `view`, `ui`, `script` and the Lua drawings.
3. Frontends: `xaw`, then `wl`.
4. Build: Meson, with scripts embedded by `tools/embed.lua`.

## Defects found in review and verification

| Defect | Fix |
|--------|-----|
| Escape during a selection drag could discard an undo step | Cancel only unfinished shapes |
| Clicking a panel title could float the panel | Require movement before docking |
| Save could replace another file silently | Ask before overwriting; write through a temporary file |
| Lua could loop for ever inside C code or finalizers | Remove the table library and `setmetatable` |
| Athena main window ignored all shortcuts | Deliver its key events directly |
| Wayland client aborted on startup | Handle the seat name event |
