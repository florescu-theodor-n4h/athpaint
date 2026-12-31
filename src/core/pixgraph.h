/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_PIXGRAPH_H
#define ATH_PIXGRAPH_H

#include "graph.h"
#include "image.h"

#define PIX_MAX_AREA 16000000

int img_components(const Image *img, int *label);
int img_region_graph(const Image *img, uint32_t target, int gap, Graph *g, int *vertex);
int img_regions_color(Image *img, uint32_t target, int gap, const uint32_t *palette, int npalette);
int pixel_path(const Image *img, Point a, Point b, Point *out, int max);

#endif
