/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_VIEW_H
#define ATH_VIEW_H

#include "app.h"
#include "cursor.h"

#define RULER_SIZE 20
#define SCROLL_SIZE 10

void view_resize(App *app, int w, int h);
void view_clamp(App *app);
void view_to_image(const App *app, int vx, int vy, int *ix, int *iy);
void view_from_image(const App *app, int ix, int iy, int *vx, int *vy);
void view_render(App *app, Image *out);
void view_input(App *app, PointerPhase phase, int vx, int vy, int button, unsigned mods);
void view_wheel(App *app, int vx, int vy, int dx, int dy, unsigned mods);
bool view_tick(App *app);
CursorKind view_cursor(App *app, int vx, int vy);

#endif
