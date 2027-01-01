/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_SCENE_DRAW_H
#define ATH_SCENE_DRAW_H

#include "scene_internal.h"

void sd_line(Image *img, double ax, double ay, double bx, double by, int width, uint32_t color);
void sd_line3(const Scene *s, Image *img, V3 a, V3 b, int width, uint32_t color);
void sd_linez(Image *img, const float *zbuf, double ax, double ay, double az, double bx, double by,
              double bz, int width, uint32_t color);
void sd_line3z(const Scene *s, Image *img, const float *zbuf, V3 a, V3 b, int width,
               uint32_t color);
double sd_depth(const Scene *s, double view_depth);
void sd_bounds(const Scene *s, Image *img, const SceneObject *o, uint32_t color);
void sd_triangle(Image *img, float *zbuf, const double x[3], const double y[3], const double z[3],
                 uint32_t color);
void scene_render_rig(Scene *s, Image *dst);

#endif
