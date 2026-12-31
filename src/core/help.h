/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_HELP_H
#define ATH_HELP_H

#include "app.h"

#define HELP_BAR 18
#define ABOUT_W 216
#define ABOUT_H 163

const Image *help_about_picture(void);
void help_open_manual(App *app, const char *name);
void help_open_home(App *app);
bool help_open_file(App *app, const char *path);
void help_close(App *app);
void help_render(App *app, Image *out);
void help_input(App *app, PointerPhase phase, int x, int y);
void help_wheel(App *app, int dy);
bool help_key(App *app, int key);
bool help_save(App *app);
bool help_clickable(App *app, int x, int y);
bool help_link_rect(App *app, const char *target, Rect *out);
const char *help_page(const App *app);

bool dd_save(App *app, const char *path);
Doc *dd_read(const char *path, char **notes, bool *has_drawing);

#endif
