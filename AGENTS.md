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
`meson test -C build --no-rebuild --suite gles`. Never link GL into the programs. Panel dragging and its dock hint live in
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
