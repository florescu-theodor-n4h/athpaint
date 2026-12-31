/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_RIBBON_H
#define ATH_RIBBON_H

#include "app.h"

#define ICON_SIZE 16
#define RIBBON_ACTIONS 8
#define RIBBON_COUNT (RIBBON_ACTIONS + TOOL_COUNT)
#define RIBBON_DROPS 5
#define RIBBON_DROP RIBBON_COUNT
#define RIBBON_FG (RIBBON_DROP + RIBBON_DROPS)
#define RIBBON_BG (RIBBON_FG + 1)
#define RIBBON_COLOR (RIBBON_BG + 1)
#define RIBBON_CUSTOM (RIBBON_COLOR + PALETTE_SIZE)
#define RIBBON_IDS (RIBBON_CUSTOM + CUSTOM_COLORS)

int ribbon_height(const App *app, int width);
Rect ribbon_item_rect(int width, int item);
int ribbon_hit(const App *app, int width, int x, int y);
const char *ribbon_label(int item);
void ribbon_click(App *app, int item, int button);
Rect ribbon_drop_rect(const App *app, int width);
void ribbon_drop_render(const App *app, Image *out, Rect r);
void ribbon_drop_click(App *app, int width, int x, int y);
void ribbon_render(const App *app, Image *out, Rect area);
void icon_temple(Image *out, int x, int y, int scale);

#endif
