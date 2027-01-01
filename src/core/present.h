/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_PRESENT_H
#define ATH_PRESENT_H

#include "accel.h"
#include "app.h"

bool present_canvas(const App *app, const PresentTarget *target, const Image *overlay, int factor,
                    Image *capture);
bool present_wait(void);
bool present_worth(const App *app, int factor);
void present_punch(const App *app, Image *window, int cx, int cy);

#endif
