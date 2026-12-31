/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "image.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

Image *img_new(int w, int h, uint32_t color)
{
    if (w < 1 || h < 1 || w > IMG_MAX_SIDE || h > IMG_MAX_SIDE)
        return NULL;
    Image *img = malloc(sizeof *img);
    if (!img)
        return NULL;
    img->w = w;
    img->h = h;
    img->px = malloc((size_t)w * (size_t)h * sizeof *img->px);
    if (!img->px) {
        free(img);
        return NULL;
    }
    img_clear(img, color);
    return img;
}

Image *img_clone(const Image *src)
{
    Image *img = img_new(src->w, src->h, 0);
    if (img)
        memcpy(img->px, src->px, (size_t)src->w * (size_t)src->h * sizeof *src->px);
    return img;
}

void img_free(Image *img)
{
    if (img) {
        free(img->px);
        free(img);
    }
}

uint32_t img_get(const Image *img, int x, int y)
{
    if (x < 0 || y < 0 || x >= img->w || y >= img->h)
        return 0;
    return img->px[(size_t)y * (size_t)img->w + (size_t)x];
}

void img_set(Image *img, int x, int y, uint32_t color)
{
    if (x >= 0 && y >= 0 && x < img->w && y < img->h)
        img->px[(size_t)y * (size_t)img->w + (size_t)x] = color;
}

void img_clear(Image *img, uint32_t color)
{
    size_t n = (size_t)img->w * (size_t)img->h;
    for (size_t i = 0; i < n; i++)
        img->px[i] = color;
}

void img_fill_rect(Image *img, Rect r, uint32_t color)
{
    int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y;
    int x1 = r.x + r.w > img->w ? img->w : r.x + r.w;
    int y1 = r.y + r.h > img->h ? img->h : r.y + r.h;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = img->px + (size_t)y * (size_t)img->w;
        for (int x = x0; x < x1; x++)
            row[x] = color;
    }
}

void img_blit(Image *dst, const Image *src, int x, int y)
{
    int i0 = x < 0 ? -x : 0, j0 = y < 0 ? -y : 0;
    int i1 = x + src->w > dst->w ? dst->w - x : src->w;
    int j1 = y + src->h > dst->h ? dst->h - y : src->h;
    if (i1 <= i0)
        return;
    for (int j = j0; j < j1; j++)
        memcpy(dst->px + (size_t)(y + j) * (size_t)dst->w + (size_t)(x + i0),
               src->px + (size_t)j * (size_t)src->w + (size_t)i0,
               (size_t)(i1 - i0) * sizeof *src->px);
}

bool img_replace(Image *img, Image *with)
{
    if (!with)
        return false;
    free(img->px);
    *img = *with;
    free(with);
    return true;
}

Image *img_resized(const Image *src, int w, int h, uint32_t bg)
{
    Image *out = img_new(w, h, bg);
    if (out)
        img_blit(out, src, 0, 0);
    return out;
}

Image *img_scaled(const Image *src, int w, int h)
{
    Image *out = img_new(w, h, 0);
    if (!out)
        return NULL;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            img_set(out, x, y, img_get(src, (int)((long long)x * src->w / w),
                                       (int)((long long)y * src->h / h)));
    return out;
}

Image *img_flipped(const Image *src, bool horizontal)
{
    Image *out = img_new(src->w, src->h, 0);
    if (!out)
        return NULL;
    for (int y = 0; y < src->h; y++)
        for (int x = 0; x < src->w; x++)
            img_set(out, x, y, img_get(src, horizontal ? src->w - 1 - x : x,
                                       horizontal ? y : src->h - 1 - y));
    return out;
}

Image *img_rotated(const Image *src, int quarter_turns)
{
    int q = ((quarter_turns % 4) + 4) % 4;
    Image *out = img_new(q % 2 ? src->h : src->w, q % 2 ? src->w : src->h, 0);
    if (!out)
        return NULL;
    for (int y = 0; y < src->h; y++)
        for (int x = 0; x < src->w; x++) {
            int nx = x, ny = y;
            if (q == 1) {
                nx = src->h - 1 - y;
                ny = x;
            } else if (q == 2) {
                nx = src->w - 1 - x;
                ny = src->h - 1 - y;
            } else if (q == 3) {
                nx = y;
                ny = src->w - 1 - x;
            }
            img_set(out, nx, ny, img_get(src, x, y));
        }
    return out;
}

Image *img_skewed(const Image *src, double deg_x, double deg_y, uint32_t bg)
{
    if (fabs(deg_x) > 80 || fabs(deg_y) > 80)
        return NULL;
    double tx = tan(deg_x * acos(-1.0) / 180), ty = tan(deg_y * acos(-1.0) / 180);
    int shx = (int)ceil(fabs(tx) * src->h), w = src->w + shx;
    int shy = (int)ceil(fabs(ty) * w), h = src->h + shy;
    Image *mid = img_new(w, src->h, bg);
    if (!mid)
        return NULL;
    for (int y = 0; y < src->h; y++) {
        int off = (int)lround(tx * y) + (tx < 0 ? shx : 0);
        for (int x = 0; x < src->w; x++)
            img_set(mid, x + off, y, img_get(src, x, y));
    }
    Image *out = img_new(w, h, bg);
    if (out)
        for (int x = 0; x < w; x++) {
            int off = (int)lround(ty * x) + (ty < 0 ? shy : 0);
            for (int y = 0; y < mid->h; y++)
                img_set(out, x, y + off, img_get(mid, x, y));
        }
    img_free(mid);
    return out;
}

void img_invert(Image *img)
{
    size_t n = (size_t)img->w * (size_t)img->h;
    for (size_t i = 0; i < n; i++)
        img->px[i] ^= 0x00ffffffu;
}

bool img_diff_bounds(const Image *a, const Image *b, Rect *out)
{
    if (a->w != b->w || a->h != b->h) {
        *out = (Rect){0, 0, b->w, b->h};
        return true;
    }
    int x0 = a->w, y0 = a->h, x1 = -1, y1 = -1;
    size_t row = (size_t)a->w;
    for (int y = 0; y < a->h; y++) {
        const uint32_t *pa = a->px + (size_t)y * row, *pb = b->px + (size_t)y * row;
        if (!memcmp(pa, pb, row * sizeof *pa))
            continue;
        int first = 0, last = a->w - 1;
        while (pa[first] == pb[first])
            first++;
        while (pa[last] == pb[last])
            last--;
        if (first < x0)
            x0 = first;
        if (last > x1)
            x1 = last;
        if (y < y0)
            y0 = y;
        y1 = y;
    }
    if (x1 < 0)
        return false;
    *out = (Rect){x0, y0, x1 - x0 + 1, y1 - y0 + 1};
    return true;
}

bool img_diff_band(const Image *a, const Image *b, int *from, Rect *out)
{
    if (a->w != b->w || a->h != b->h)
        return false;
    size_t row = (size_t)a->w;
    int y = *from, x0 = a->w, x1 = -1;
    while (y < a->h && !memcmp(a->px + (size_t)y * row, b->px + (size_t)y * row,
                               row * sizeof *a->px))
        y++;
    int top = y;
    for (; y < a->h; y++) {
        const uint32_t *pa = a->px + (size_t)y * row, *pb = b->px + (size_t)y * row;
        if (!memcmp(pa, pb, row * sizeof *pa))
            break;
        int first = 0, last = a->w - 1;
        while (pa[first] == pb[first])
            first++;
        while (pa[last] == pb[last])
            last--;
        x0 = first < x0 ? first : x0;
        x1 = last > x1 ? last : x1;
    }
    *from = y;
    if (x1 < 0)
        return false;
    *out = (Rect){x0, top, x1 - x0 + 1, y - top};
    return true;
}

uint32_t img_over(uint32_t under, uint32_t top)
{
    unsigned sa = top >> 24, da = under >> 24;
    if (sa == 255 || !da)
        return top;
    if (!sa)
        return under;
    unsigned keep = da * (255 - sa) / 255, ra = sa + keep;
    uint32_t out = (uint32_t)ra << 24;
    for (int shift = 16; shift >= 0; shift -= 8)
        out |= (uint32_t)(((top >> shift & 255) * sa + (under >> shift & 255) * keep + ra / 2) /
                          ra)
               << shift;
    return out;
}

bool rect_contains(Rect r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}
