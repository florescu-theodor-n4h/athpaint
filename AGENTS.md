# AGENTS.md

## Commands

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
meson test -C build --suite unit
meson test -C build core graph mesh gif layers hist l10n features shell -t 30 \
    --wrapper '/opt/valgrind/bin/valgrind --error-exitcode=99 --leak-check=full --errors-for-leak-kinds=definite -q'
meson setup build/ubsan -Db_sanitize=undefined -Dxaw=disabled -Dwayland=disabled && meson test -C build/ubsan
lua5.4 tools/catalog.lua keys .          # every translatable string
KEEP_GIF=1 build/tests/test_gif          # keep GIFs, then check them with `identify`
```

AddressSanitizer crashes during its own startup on the development machine
(GCC and clang). Use Valgrind and UBSan.

## Layout

See `docs/2-design.md`. Behaviour goes in `src/core`; frontends only show pixels,
create widgets and forward input. `src/doldoc` is the installable DolDoc library:
keep it free of `src/core` includes and prefix its public names with `doldoc_`.
The manual is in `help/*.DD`; list new pages in `help_pages` in `meson.build` and
link them from `help/Index.DD`; write it in a short, lively TempleOS voice.
`src/gles` is the optional accelerator: build and test it alone with
`meson compile -C build render_gles test_gles` and
`meson test -C build --no-rebuild --suite gles`. Never link GL into the programs.
Presentation to the window is `core/present.c` plus `gles/present_gles.c`
(C11 atomics, no locks). The GBM/dmabuf experiment is the separate optional
module `gles/dmabuf_module.c`, loaded only with `ATHPAINT_DMABUF=1`. Panel dragging and its dock hint live in
`ui_drag_*`; both frontends just draw `App.drag.hint`.

## Conventions

- C11 with `_POSIX_C_SOURCE=200809L`. No GNU or Linux-only APIs (no `typeof`).
- Zero compiler warnings at `warning_level=3`.
- No comments unless asked for. No em dashes.
- Four space indent, `snake_case` functions, `CamelCase` types.
- Helper and build scripts are Lua. Read and edit files with the editor tools,
  not `cat` or `sed`.
- The license is GPL-3.0-or-later. New source files start with the two SPDX lines
  used in the existing ones.
- Do not add dependencies without agreement. No libdecor, no wayland-cursor.
- Waterfall order: update `docs/` requirements and design before code, then tests.
- Everything the user reads goes through `_("...")` (or sits in a table that
  `tools/catalog.lua` scans). After adding a string, add it to all of
  `po/ro.txt de.txt fr.txt es.txt`; the `catalogs` test fails until you do, and it
  also checks that printf specifiers match.

## Extending

- Command: add to `Command` in `app.h`, handle it in `app_command`, and list it
  in `ui.c`. A menu holds at most `MENU_ENTRIES` (24) in the Athena frontend.
- Tool: add to `Tool` and `tool_names`, handle it in `app_pointer`, add options in
  `ui.c`, a cursor in `cursor_for_tool`. Range checks use `is_drag_shape` and the
  `TOOL_LINE` to `TOOL_NGON` span in `ui.c`.
- Panel: add to `Panel`, `ui_panel_names`, `ui_panel_items`, and the default
  `docks` in `app_init`.
- Theme: add to `Theme` in `app.h`, `theme_names` in `config.c` and
  `settings_menu` in `ui.c`. The ribbon and its icons live in `ribbon.c`; a new
  tool needs a 16x16 icon there, in `Tool` order.
- Drawing script: add `scripts/name.lua`, list it in `meson.build`, and update the
  count in `tests/test_script.c`.
- Language: add `po/xx.txt`, list it in `meson.build` (English stays first), add a
  Help menu entry with the same index, and bump the count in `tests/test_l10n.c`.

## Pitfalls

- `tools/catalog.lua` treats `const char *const name[] = {...}` and
  `{"text", CMD_...}` as translatable strings; use `char name[][N]` or put the
  command first for tables that are not shown.
- GTK 3 is only used through `dlopen` in a forked child (`src/core/job.c`). Run
  Valgrind with `ATHPAINT_NO_GTK=1`.
- The frontends open the document screen at start; `--snapshot`, `--screenshot`,
  `--selftest` and tests must not.
- Only frontends call `config_load`; tests and `--selftest` must not read or
  write the user's settings.
- Panel visibility for drawing and hit testing is `ui_panel_visible`, not
  `docks[i].visible`: the ribbon theme hides the Tools panel.

- Anything that changes pixels calls `app_checkpoint` first and `app_touch` after;
  structure changes (layers, resize, whole-image transforms) use
  `app_stack_begin` and `app_stack_end`. History refers to layers by id.
- Finish pending polygons and selections (`app_finish_pending`) before layer
  operations or history navigation.
- All leaves of a `Doc` share one size; change it only through `doc_map_layers`
  or `doc_resize`.
- Xt does not deliver key events for the main shell to its handler through
  `XtDispatchEvent` (dialog text fields are fine). `dispatch()` in `xaw/main.c`
  uses `XtDispatchEventToWidget`; keep the main loop going through it.
- Athena clipboard fetch pumps events while waiting; late replies are ignored by
  sequence number.
- Wayland listeners need a handler for every event of the bound version, or the
  client aborts (seat name, all data device events).
- Wayland clipboard ownership needs the serial of the last key or button event.
- Lua: do not open more libraries or restore `setmetatable`; C loops and
  finalizers escape the instruction limit.
- Athena menus have no right-aligned label; shortcuts are padded with spaces.
  The menu bar holds at most `MENU_MAX` in `src/xaw/main.c`.
- GPU quirks, from `~/.local/labwc-compositor.log` (the real session): the
  compositor runs `es_drm`, GLES2, GBM on `/dev/dri/card0` with LINEAR XR24 and
  AR24, and has no render node, so it skips dmabuf import checks. Headless labwc
  picks `renderD128`, cannot render XR24 and cannot allocate an output with
  `es_drm`. Do not run a nested labwc on the user's desktop.
- Never fork with a live GL context; probe first.
- GPU: on this board only the `es_drm` Mesa driver works. `zink` aborts or takes
  the compositor down; never select it. The shell exports
  `MESA_LOADER_DRIVER_OVERRIDE=zink`, so start test compositors with it changed.
- A rejected dmabuf is a fatal Wayland protocol error. Anything new on the
  presentation path is tried in a forked child first, and never against the
  user's running compositor.
- `ATHPAINT_DIRECT=1 meson test -C build xaw` checks X11 direct presentation.
  Headless Wayland cannot check the subsurface path on this board.
- Changing `AccelModule` needs an `ACCEL_ABI` bump.
- GPU readback is slow here: time a GPU path against the processor before using
  it. CPU and GPU zoom share the same column and row maps.
- `bench_shell` needs `ATHPAINT_ACCEL_DIR=$PWD/build/src/gles`.
- Keep `-Dlibpng=disabled -Dlua=disabled` building (`build/nolibs`).
- clangd diagnostics go stale after adding files; trust `meson compile`.
- After a replacement edit, check that no line of the old text was lost.
- Set `app->painting` only for real painting. Anything that sets zoom directly
  clears `zoom_goal`. Zoom tests set `zoom_budget` (large, or `-1` to force the
  slow fallback). At fractional zoom, overlays round pixel edges with ceil.
- Tell subagents to read and write with the editor tools, not the shell.

## Working with the user

- Pull requests are stacked, one per batch, opened only when asked.
- Run Valgrind once, at the end.
- Earlier session notes are under `.crush/compaction/`.
