/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_TOOLS_H
#define ATH_TOOLS_H

#include "image.h"

typedef enum {
    FX_GRAY, FX_SEPIA, FX_BRIGHTER, FX_DARKER, FX_CONTRAST, FX_POSTERIZE, FX_PIXELATE, FX_BLUR,
    FX_SHARPEN, FX_OUTLINE, FX_NOISE, FX_COUNT
} Effect;

typedef enum {
    FRAC_MANDELBROT, FRAC_JULIA, FRAC_CARPET, FRAC_TRIANGLE, FRAC_CLOUDS, FRAC_COUNT
} Fractal;

Image *tool_region(const Image *img, int x, int y, int tolerance, bool everywhere, Rect *bounds);
bool tool_effect(Image *img, const Image *mask, Effect fx, uint32_t *seed);
bool tool_maze(Image *img, const Image *mask, Rect area, int cell, uint32_t wall, uint32_t mark,
               bool solve, uint32_t *seed);
void tool_fractal(Image *img, const Image *mask, Rect area, Fractal kind, uint32_t fg,
                  uint32_t bg, uint32_t seed);

#endif
