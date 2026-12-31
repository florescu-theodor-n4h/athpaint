/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_PICK_H
#define ATH_PICK_H

#include "app.h"

void pick_start(App *app);
void pick_close(App *app);
bool pick_tick(App *app);
void pick_render(const App *app, Image *out);
void pick_input(App *app, PointerPhase phase, int vx, int vy, int button);

#endif
