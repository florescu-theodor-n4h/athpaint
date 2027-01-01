/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_ZOOM_H
#define ATH_ZOOM_H

#include "image.h"

uint32_t zoom_checker(uint32_t c, int x, int y);
void zoom_map(int *map, int count, int from, double zoom, int limit);
void zoom_software(Image *out, Rect vis, const Image *src, int ox, int oy, double zoom);
void zoom_blit(Image *out, Rect vis, const Image *src, int ox, int oy, double zoom);

#endif
