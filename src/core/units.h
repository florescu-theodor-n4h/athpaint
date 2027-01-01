/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_UNITS_H
#define ATH_UNITS_H

#include <stddef.h>

typedef enum { UNIT_PX, UNIT_IN, UNIT_CM, UNIT_COUNT } Unit;

extern const char *const unit_names[UNIT_COUNT];

double units_px(Unit unit, double dpi);
double units_ruler_step(Unit unit, double dpi, double zoom, double min_screen_px);
void units_format(char *buf, size_t n, Unit unit, double dpi, double pixels);
int units_ui_scale(int setting, int output_scale, int width_px, int width_mm);

#endif
