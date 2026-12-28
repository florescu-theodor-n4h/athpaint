/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "pixgraph.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAX_REGIONS 50000

int img_components(const Image *img, int *label)
{
    size_t n = (size_t)img->w * (size_t)img->h;
    if (n > PIX_MAX_AREA)
        return 0;
    UnionFind uf;
    int *name = malloc(n * sizeof *name);
    if (!name || !uf_init(&uf, (int)n)) {
        free(name);
        return 0;
    }
    for (int y = 0; y < img->h; y++)
        for (int x = 0; x < img->w; x++) {
            size_t i = (size_t)y * (size_t)img->w + (size_t)x;
            if (x > 0 && img->px[i] == img->px[i - 1])
                uf_union(&uf, (int)i, (int)i - 1);
            if (y > 0 && img->px[i] == img->px[i - (size_t)img->w])
                uf_union(&uf, (int)i, (int)(i - (size_t)img->w));
        }
    for (size_t i = 0; i < n; i++)
        name[i] = -1;
    int count = 0;
    for (size_t i = 0; i < n; i++) {
        int r = uf_find(&uf, (int)i);
        if (name[r] < 0)
            name[r] = count++;
        label[i] = name[r];
    }
    uf_free(&uf);
    free(name);
    return count;
}

typedef struct {
    unsigned long long *slot;
    size_t cap, used;
} PairSet;

static bool pair_add(PairSet *s, unsigned long long key, bool *fresh)
{
    *fresh = false;
    if ((s->used + 1) * 2 > s->cap) {
        size_t cap = s->cap ? s->cap * 2 : 1024;
        unsigned long long *slot = calloc(cap, sizeof *slot);
        if (!slot)
            return false;
        for (size_t i = 0; i < s->cap; i++)
            if (s->slot[i]) {
                size_t h = (size_t)(s->slot[i] * 0x9e3779b97f4a7c15ull) & (cap - 1);
                while (slot[h])
                    h = (h + 1) & (cap - 1);
                slot[h] = s->slot[i];
            }
        free(s->slot);
        s->slot = slot;
        s->cap = cap;
    }
    size_t h = (size_t)(key * 0x9e3779b97f4a7c15ull) & (s->cap - 1);
    while (s->slot[h]) {
        if (s->slot[h] == key)
            return true;
        h = (h + 1) & (s->cap - 1);
    }
    s->slot[h] = key;
    s->used++;
    *fresh = true;
    return true;
}

int img_regions_color(Image *img, uint32_t target, int gap, const uint32_t *palette, int npalette)
{
    size_t n = (size_t)img->w * (size_t)img->h;
    int *label = n <= PIX_MAX_AREA ? malloc(n * sizeof *label) : NULL;
    if (!label || npalette < 1) {
        free(label);
        return -1;
    }
    int k = img_components(img, label);
    if (k < 1 || k > MAX_REGIONS) {
        free(label);
        return k ? -2 : -1;
    }
    Graph g;
    PairSet set = {0};
    int result = -1;
    graph_init(&g, false);
    bool *is_target = calloc((size_t)k, sizeof *is_target);
    int *color = malloc((size_t)k * sizeof *color);
    bool ok = is_target && color;
    for (int i = 0; ok && i < k; i++)
        ok = graph_add_vertex(&g, 0, 0) >= 0;
    for (size_t i = 0; ok && i < n; i++)
        if (img->px[i] == target)
            is_target[label[i]] = true;
    for (int y = 0; ok && y < img->h; y++)
        for (int x = 0; ok && x < img->w; x++) {
            int a = label[(size_t)y * (size_t)img->w + (size_t)x];
            if (!is_target[a])
                continue;
            for (int d = 2; ok && d <= gap + 1; d++)
                for (int axis = 0; ok && axis < 2; axis++) {
                    int nx = x + (axis ? 0 : d), ny = y + (axis ? d : 0);
                    if (nx >= img->w || ny >= img->h)
                        continue;
                    int b = label[(size_t)ny * (size_t)img->w + (size_t)nx];
                    if (b == a || !is_target[b])
                        continue;
                    int lo = a < b ? a : b, hi = a < b ? b : a;
                    bool fresh;
                    ok = pair_add(&set, ((unsigned long long)lo << 32 | (unsigned)hi) + 1, &fresh);
                    if (ok && fresh)
                        ok = graph_add_edge_raw(&g, lo, hi, 1) >= 0;
                }
        }
    if (ok) {
        result = graph_color(&g, color);
        for (size_t i = 0; i < n; i++)
            if (is_target[label[i]])
                img->px[i] = palette[color[label[i]] % npalette];
    }
    free(set.slot);
    free(is_target);
    free(color);
    graph_free(&g);
    free(label);
    return ok ? result : -1;
}

static uint32_t next_random(uint32_t *seed)
{
    uint32_t x = *seed ? *seed : 0x2545f491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *seed = x;
}

bool img_maze(Image *img, Rect area, int cell, uint32_t wall, uint32_t floor_color, uint32_t *seed)
{
    if (cell < 1)
        return false;
    if (area.x < 0) {
        area.w += area.x;
        area.x = 0;
    }
    if (area.y < 0) {
        area.h += area.y;
        area.y = 0;
    }
    if (area.x + area.w > img->w)
        area.w = img->w - area.x;
    if (area.y + area.h > img->h)
        area.h = img->h - area.y;
    int bw = area.w / cell, bh = area.h / cell;
    int cols = (bw - 1) / 2, rows = (bh - 1) / 2;
    if (cols < 1 || rows < 1)
        return false;
    size_t count = (size_t)cols * (size_t)rows;
    bool *seen = calloc(count, sizeof *seen);
    int *stack = malloc(count * sizeof *stack);
    if (!seen || !stack) {
        free(seen);
        free(stack);
        return false;
    }
    img_fill_rect(img, area, wall);
#define BLOCK(bx, by) img_fill_rect(img, (Rect){area.x + (bx) * cell, area.y + (by) * cell, cell, cell}, floor_color)
    int top = 0;
    stack[top++] = 0;
    seen[0] = true;
    BLOCK(1, 1);
    while (top) {
        int c = stack[top - 1], cx = c % cols, cy = c / cols;
        int options[4], no = 0;
        static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int d = 0; d < 4; d++) {
            int nx = cx + dx[d], ny = cy + dy[d];
            if (nx >= 0 && ny >= 0 && nx < cols && ny < rows && !seen[ny * cols + nx])
                options[no++] = d;
        }
        if (!no) {
            top--;
            continue;
        }
        int d = options[next_random(seed) % (uint32_t)no];
        int nx = cx + dx[d], ny = cy + dy[d];
        BLOCK(2 * cx + 1 + dx[d], 2 * cy + 1 + dy[d]);
        BLOCK(2 * nx + 1, 2 * ny + 1);
        seen[ny * cols + nx] = true;
        stack[top++] = ny * cols + nx;
    }
#undef BLOCK
    free(seen);
    free(stack);
    return true;
}

static int luma(uint32_t c)
{
    return (int)((c >> 16 & 255) * 3 + (c >> 8 & 255) * 6 + (c & 255)) / 10;
}

int pixel_path(const Image *img, Point a, Point b, Point *out, int max)
{
    const int margin = 32;
    int x0 = (a.x < b.x ? a.x : b.x) - margin, x1 = (a.x > b.x ? a.x : b.x) + margin;
    int y0 = (a.y < b.y ? a.y : b.y) - margin, y1 = (a.y > b.y ? a.y : b.y) + margin;
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 >= img->w)
        x1 = img->w - 1;
    if (y1 >= img->h)
        y1 = img->h - 1;
    if (a.x < x0 || a.x > x1 || a.y < y0 || a.y > y1 || b.x < x0 || b.x > x1 || b.y < y0 ||
        b.y > y1)
        return 0;
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    size_t n = (size_t)w * (size_t)h;
    if (n > PIX_MAX_AREA)
        return 0;
    double *dist = malloc(n * sizeof *dist);
    int *parent = malloc(n * sizeof *parent);
    double *cost = malloc(n * sizeof *cost);
    Heap heap;
    int count = 0;
    if (!dist || !parent || !cost || !heap_init(&heap)) {
        free(dist);
        free(parent);
        free(cost);
        return 0;
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int ix = x0 + x, iy = y0 + y;
            int g = abs(luma(img_get(img, ix + 1, iy)) - luma(img_get(img, ix - 1, iy))) +
                    abs(luma(img_get(img, ix, iy + 1)) - luma(img_get(img, ix, iy - 1)));
            double edge = (g > 200 ? 200 : g) / 200.0;
            cost[(size_t)y * (size_t)w + (size_t)x] = 1.0 + 8.0 * (1.0 - edge);
            dist[(size_t)y * (size_t)w + (size_t)x] = INFINITY;
            parent[(size_t)y * (size_t)w + (size_t)x] = -1;
        }
    int start = (a.y - y0) * w + (a.x - x0), goal = (b.y - y0) * w + (b.x - x0);
    dist[start] = 0;
    heap_push(&heap, 0, start);
    double d;
    int v;
    while (heap_pop(&heap, &d, &v)) {
        if (d > dist[v])
            continue;
        if (v == goal)
            break;
        int vx = v % w, vy = v / w;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                int nx = vx + dx, ny = vy + dy;
                if ((!dx && !dy) || nx < 0 || ny < 0 || nx >= w || ny >= h)
                    continue;
                int u = ny * w + nx;
                double step = (dx && dy ? 1.41421356 : 1.0) * cost[u];
                if (d + step < dist[u]) {
                    dist[u] = d + step;
                    parent[u] = v;
                    heap_push(&heap, dist[u], u);
                }
            }
    }
    if (dist[goal] < INFINITY) {
        int len = 1;
        for (int v2 = goal; v2 != start; v2 = parent[v2])
            len++;
        if (len <= max) {
            int v2 = goal;
            for (int i = len - 1; i >= 0; i--) {
                out[i] = (Point){x0 + v2 % w, y0 + v2 / w};
                v2 = parent[v2];
            }
            count = len;
        }
    }
    heap_free(&heap);
    free(dist);
    free(parent);
    free(cost);
    return count;
}
