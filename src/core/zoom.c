/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "accel.h"
#include "zoom.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

uint32_t zoom_checker(uint32_t c, int x, int y)
{
    unsigned a = c >> 24;
    if (a == 255)
        return c;
    uint32_t back = ((x >> 3) + (y >> 3)) & 1 ? 0xffaaaaaau : 0xffffffffu;
    uint32_t out = 0xff000000u;
    for (int sh = 16; sh >= 0; sh -= 8)
        out |= (uint32_t)(((c >> sh & 255) * a + (back >> sh & 255) * (255 - a)) / 255) << sh;
    return out;
}

void zoom_map(int *map, int count, int from, double zoom, int limit)
{
    for (int i = 0; i < count; i++) {
        int at = (int)((from + i) / zoom);
        map[i] = at < 0 ? 0 : at < limit ? at : limit - 1;
    }
}

static void software(Image *out, Rect vis, const Image *src, const int *cols, const int *rows)
{
    bool clear = false;
    for (int y = 0; y < vis.h; y++) {
        int sy = vis.y + y;
        uint32_t *line = out->px + (size_t)sy * (size_t)out->w + vis.x;
        if (y && rows[y] == rows[y - 1] && (!clear || sy >> 3 == (sy - 1) >> 3)) {
            memcpy(line, line - out->w, (size_t)vis.w * sizeof *line);
            continue;
        }
        const uint32_t *from = src->px + (size_t)rows[y] * (size_t)src->w;
        clear = false;
        for (int x = 0; x < vis.w; x++) {
            uint32_t c = from[cols[x]];
            if (c >> 24 != 255) {
                clear = true;
                c = zoom_checker(c, vis.x + x, sy);
            }
            line[x] = c;
        }
    }
}

static double seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static bool hardware(Image *out, Rect vis, const Image *src, const int *cols, const int *rows)
{
    static int width, height;
    static unsigned session;
    static bool faster;
    if (!accel_active())
        return false;
    if (width == vis.w && height == vis.h && session == accel_session())
        return faster && accel_zoom(out, vis, src, cols, rows);
    width = vis.w;
    height = vis.h;
    session = accel_session();
    faster = accel_zoom(out, vis, src, cols, rows);
    if (!faster)
        return false;
    double start = seconds();
    accel_zoom(out, vis, src, cols, rows);
    double middle = seconds();
    software(out, vis, src, cols, rows);
    faster = middle - start < seconds() - middle;
    return true;
}

void zoom_software(Image *out, Rect vis, const Image *src, int ox, int oy, double zoom)
{
    if (vis.w <= 0 || vis.h <= 0)
        return;
    int *cols = malloc(((size_t)vis.w + (size_t)vis.h) * sizeof *cols);
    if (!cols)
        return;
    zoom_map(cols, vis.w, vis.x - ox, zoom, src->w);
    zoom_map(cols + vis.w, vis.h, vis.y - oy, zoom, src->h);
    software(out, vis, src, cols, cols + vis.w);
    free(cols);
}

void zoom_blit(Image *out, Rect vis, const Image *src, int ox, int oy, double zoom)
{
    if (vis.w <= 0 || vis.h <= 0)
        return;
    int *cols = malloc(((size_t)vis.w + (size_t)vis.h) * sizeof *cols);
    if (!cols)
        return;
    int *rows = cols + vis.w;
    zoom_map(cols, vis.w, vis.x - ox, zoom, src->w);
    zoom_map(rows, vis.h, vis.y - oy, zoom, src->h);
    if (!hardware(out, vis, src, cols, rows))
        software(out, vis, src, cols, rows);
    free(cols);
}
