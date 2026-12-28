# Phase 4: Verification

## Stages

| Stage | Suite | What it covers |
|-------|-------|----------------|
| Unit | `core` | Tools, undo, selection, dialogs, transforms, files, units, docking, view |
| Integration | `shell` | Wayland widget layer driven by synthetic input |
| Integration | `script` | Built-in drawings, sandbox and resource limits |
| System | `xaw` | Real Athena widgets and keys under Xvfb |
| System | `wayland` | Window setup against a headless compositor |

Exit criteria: all suites pass, no warnings, Valgrind and UBSan clean on the unit
and integration suites.

## Traceability

| Requirement | Verified by |
|-------------|-------------|
| F1 | `shell`, `xaw`, `wayland` |
| F2, F3 | `core` |
| F4, F5 | `core` (units, view), screenshots |
| F6 | `core` (PostScript scale) |
| F7 | `core` (wheel, momentum, drag pan) |
| F8, F9 | `script` |
| F10 | `shell`, `xaw`, `core` (drop zones) |

## Manual checks still required

Automated tests do not replace hands-on use. Before a release, on a real desktop:

1. Both frontends: draw with every tool, drag each panel to all four edges.
2. Wayland: keyboard entry, key repeat, window move and resize, cursor shapes.
3. Athena: keyboard focus under your window manager.
4. Print a PostScript export and measure it with a ruler.
