/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "present.h"
#include "zoom.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define RUNS 3

static int *maps;
static size_t maps_size;

bool present_canvas(const App *app, const PresentTarget *target, const Image *overlay, int factor,
                    Image *capture)
{
    const ViewLayer *l = &app->layer;
    Rect vis = l->on ? l->vis : (Rect){0, 0, 0, 0};
    bool drawn = vis.w > 0 && vis.h > 0;
    if (!overlay && !drawn)
        return false;
    accel_present_wait();
    if (drawn) {
        size_t need = (size_t)vis.w + (size_t)vis.h;
        if (need > maps_size) {
            int *grown = realloc(maps, need * sizeof *grown);
            if (!grown)
                return false;
            maps = grown;
            maps_size = need;
        }
        zoom_map(maps, vis.w, vis.x - l->ox, l->zoom, l->source->w);
        zoom_map(maps + vis.w, vis.h, vis.y - l->oy, l->zoom, l->source->h);
    }
    PresentFrame f = {
        .w = overlay ? overlay->w : vis.w,
        .h = overlay ? overlay->h : vis.h,
        .factor = factor,
        .source = drawn ? l->source : NULL,
        .vis = overlay ? vis : (Rect){0, 0, vis.w, vis.h},
        .cols = drawn ? maps : NULL,
        .rows = drawn ? maps + vis.w : NULL,
        .origin_x = vis.x,
        .origin_y = vis.y,
        .unchanged = app->zoom_goal > 0,
        .overlay = overlay,
        .capture = capture,
    };
    return accel_present(target, &f);
}

bool present_wait(void)
{
    return accel_present_wait();
}

static double seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

bool present_worth(const App *app, int factor)
{
    const char *forced = getenv("ATHPAINT_DIRECT");
    if (forced)
        return strcmp(forced, "0") != 0;
    const ViewLayer *l = &app->layer;
    if (!l->on || l->vis.w <= 0 || l->vis.h <= 0)
        return false;
    Image *scratch = img_new(l->vis.w * factor, l->vis.h * factor, 0);
    Image *small = img_new(l->vis.w, l->vis.h, 0);
    PresentTarget target = {PRESENT_OFFSCREEN, NULL, 0, 0};
    bool ok = scratch && small && present_canvas(app, &target, NULL, factor, NULL) && present_wait();
    double gpu = 0, cpu = 0;
    for (int i = 0; ok && i < RUNS; i++) {
        double start = seconds();
        ok = present_canvas(app, &target, NULL, factor, NULL) && present_wait();
        gpu += seconds() - start;
        start = seconds();
        zoom_software(small, (Rect){0, 0, l->vis.w, l->vis.h}, l->source, l->ox - l->vis.x,
                      l->oy - l->vis.y, l->zoom);
        for (int y = 0; ok && factor > 1 && y < scratch->h; y++)
            for (int x = 0; x < scratch->w; x++)
                scratch->px[(size_t)y * (size_t)scratch->w + (size_t)x] =
                    small->px[(size_t)(y / factor) * (size_t)small->w + (size_t)(x / factor)];
        cpu += seconds() - start;
    }
    img_free(scratch);
    img_free(small);
    return ok && gpu < cpu;
}

void present_punch(const App *app, Image *window, int cx, int cy)
{
    Rect hole = app->layer.vis;
    hole.x += cx;
    hole.y += cy;
    for (int y = 0; y < window->h; y++) {
        uint32_t *line = window->px + (size_t)y * (size_t)window->w;
        bool row = y >= hole.y && y < hole.y + hole.h;
        for (int x = 0; x < window->w; x++)
            if (!row || x < hole.x || x >= hole.x + hole.w || line[x])
                line[x] |= 0xff000000u;
    }
}
