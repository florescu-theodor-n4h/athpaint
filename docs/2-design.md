# Phase 2: Design

```
src/core    no GUI dependency
  image     ARGB raster and whole-image transforms
  draw      primitives, patterns, bitmap font
  io        PNG, BMP, PPM, PostScript
  units     px/in/cm conversion and ruler steps
  dock      panel placement
  app       state, tools, selection, undo, commands, dialogs
  view      canvas area: rulers, grid, scrolling, overlays, canvas input
  ui        menu and panel contents and their geometry
  script    sandboxed Lua and turtle
src/xaw     Athena widgets over the core
src/wl      shell.c (software widgets, testable headless) and main.c (Wayland)
scripts     Lua drawings, embedded at build time by tools/embed.lua
```

## Rules

- A frontend only creates widgets, shows pixels and forwards input.
  Behaviour lives in the core so both frontends match.
- Menus, panel items and their rectangles come from `ui`.
- Dialogs are data (`Dialog` in `app.h`); each frontend renders them.
- A drag previews by restoring the pre-stroke image and drawing again.
- Undo keeps full image snapshots, at most 48.
- Floating panels stay inside the main window, because Wayland clients cannot
  position top level windows.
- Lua gets no `io`, `os`, `package` or `load`, and has instruction and memory limits.
