# AGENTS.md

## Commands

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
meson test -C build --suite unit
meson test -C build core shell script -t 30 \
    --wrapper '/opt/valgrind/bin/valgrind --error-exitcode=99 --leak-check=full --errors-for-leak-kinds=definite -q'
meson setup build/ubsan -Db_sanitize=undefined && meson test -C build/ubsan
```

AddressSanitizer crashes during its own startup on the development machine
(GCC and clang). Use Valgrind for memory checks.

## Layout

See `docs/2-design.md`. Behaviour goes in `src/core`; frontends only show pixels,
create widgets and forward input.

## Conventions

- C11 with `_POSIX_C_SOURCE=200809L`. No GNU or Linux-only APIs.
- Zero compiler warnings at `warning_level=3`.
- No comments unless asked for. No em dashes.
- Four space indent, `snake_case` functions, `CamelCase` types.
- Helper and build scripts are Lua.
- Do not add dependencies without agreement. No libdecor.
- Waterfall order: update `docs/` requirements and design before code, then tests.

## Extending

- Command: add to `Command` in `app.h`, handle it in `app_command`, and list it
  in `ui.c`. A menu holds at most `MENU_ENTRIES` (16) in the Athena frontend.
- Tool: add to `Tool` and `tool_names`, handle it in `app_pointer`, add options
  in `ui.c`. Order matters: range checks cover `TOOL_LINE` to `TOOL_ROUNDED`.
- Drawing script: add `scripts/name.lua`, list it in `meson.build`, and update the
  count in `tests/test_script.c`.

## Pitfalls

- Xt does not deliver key events for the main shell to its handler through
  `XtDispatchEvent` (dialog text fields are fine). `dispatch()` in `xaw/main.c`
  uses `XtDispatchEventToWidget`; keep the main loop going through it.
- Wayland listeners need a handler for every event of the bound version, or the
  client aborts.
- Anything that changes pixels must call `app_checkpoint` first and `app_touch`
  after. Finish pending polygons and selections before transforming the image.
- Lua: do not open more libraries or restore `setmetatable`; C loops and
  finalizers escape the instruction limit.
