/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_IMAGE_H
#define ATH_IMAGE_H

#include <stdbool.h>
#include <stdint.h>

#define IMG_MAX_SIDE 8192

typedef struct {
    int w, h;
    uint32_t *px;
} Image;

typedef struct {
    int x, y, w, h;
} Rect;

Image *img_new(int w, int h, uint32_t color);
Image *img_clone(const Image *src);
void img_free(Image *img);
uint32_t img_get(const Image *img, int x, int y);
void img_set(Image *img, int x, int y, uint32_t color);
void img_clear(Image *img, uint32_t color);
void img_fill_rect(Image *img, Rect r, uint32_t color);
void img_blit(Image *dst, const Image *src, int x, int y);
bool img_replace(Image *img, Image *with);

Image *img_resized(const Image *src, int w, int h, uint32_t bg);
Image *img_scaled(const Image *src, int w, int h);
Image *img_flipped(const Image *src, bool horizontal);
Image *img_rotated(const Image *src, int quarter_turns);
Image *img_skewed(const Image *src, double deg_x, double deg_y, uint32_t bg);
void img_invert(Image *img);
bool img_diff_bounds(const Image *a, const Image *b, Rect *out);
bool img_diff_band(const Image *a, const Image *b, int *from, Rect *out);
uint32_t img_over(uint32_t under, uint32_t top);
bool rect_contains(Rect r, int x, int y);

#endif
