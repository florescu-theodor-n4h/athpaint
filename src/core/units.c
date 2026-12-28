/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "units.h"

#include <stdio.h>

const char *const unit_names[UNIT_COUNT] = {"px", "in", "cm"};

double units_px(Unit unit, double dpi)
{
    if (unit == UNIT_IN)
        return dpi;
    if (unit == UNIT_CM)
        return dpi / 2.54;
    return 1.0;
}

double units_ruler_step(Unit unit, double dpi, double zoom, double min_screen_px)
{
    static const double px[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000};
    static const double in[] = {0.0625, 0.125, 0.25, 0.5, 1, 2, 5, 10, 20, 50};
    static const double cm[] = {0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50, 100};
    const double *steps = unit == UNIT_IN ? in : unit == UNIT_CM ? cm : px;
    int n = unit == UNIT_PX ? 12 : 10;
    for (int i = 0; i < n; i++)
        if (steps[i] * units_px(unit, dpi) * zoom >= min_screen_px)
            return steps[i];
    return steps[n - 1];
}

int units_ui_scale(int setting, int output_scale, int width_px, int width_mm)
{
    if (setting > 0)
        return setting;
    if (output_scale > 1 || width_px <= 0 || width_mm <= 0)
        return 1;
    double dpi = width_px * 25.4 / width_mm;
    if (dpi >= 240 && width_px >= 3840)
        return 3;
    return dpi >= 144 && width_px >= 2560 ? 2 : 1;
}

void units_format(char *buf, size_t n, Unit unit, double dpi, double pixels)
{
    if (unit == UNIT_PX)
        snprintf(buf, n, "%.0fpx", pixels);
    else
        snprintf(buf, n, "%.2f%s", pixels / units_px(unit, dpi), unit_names[unit]);
}
