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

int img_region_graph(const Image *img, uint32_t target, int gap, Graph *g, int *vertex)
{
    size_t n = (size_t)img->w * (size_t)img->h;
    if (n > PIX_MAX_AREA)
        return -1;
    int k = img_components(img, vertex);
    if (k < 1 || k > MAX_REGIONS)
        return k ? -2 : -1;
    PairSet set = {0};
    int *id = malloc((size_t)k * sizeof *id);
    double *sum = calloc((size_t)k * 3, sizeof *sum);
    bool ok = id && sum;
    for (int i = 0; ok && i < k; i++)
        id[i] = -1;
    for (size_t i = 0; ok && i < n; i++) {
        if (img->px[i] != target) {
            vertex[i] = -1;
            continue;
        }
        if (id[vertex[i]] < 0)
            ok = (id[vertex[i]] = graph_add_vertex(g, 0, 0)) >= 0;
        vertex[i] = id[vertex[i]];
        if (ok) {
            sum[vertex[i] * 3] += (double)(i % (size_t)img->w);
            sum[vertex[i] * 3 + 1] += (double)(i / (size_t)img->w);
            sum[vertex[i] * 3 + 2]++;
        }
    }
    for (int i = 0; ok && i < g->n; i++)
        g->pos[i] = (Point){(int)(sum[i * 3] / sum[i * 3 + 2]),
                            (int)(sum[i * 3 + 1] / sum[i * 3 + 2])};
    for (int y = 0; ok && y < img->h; y++)
        for (int x = 0; ok && x < img->w; x++) {
            int a = vertex[(size_t)y * (size_t)img->w + (size_t)x];
            if (a < 0)
                continue;
            for (int d = 2; ok && d <= gap + 1; d++)
                for (int axis = 0; ok && axis < 2; axis++) {
                    int nx = x + (axis ? 0 : d), ny = y + (axis ? d : 0);
                    if (nx >= img->w || ny >= img->h)
                        continue;
                    int b = vertex[(size_t)ny * (size_t)img->w + (size_t)nx];
                    if (b == a || b < 0)
                        continue;
                    int lo = a < b ? a : b, hi = a < b ? b : a;
                    bool fresh;
                    ok = pair_add(&set, ((unsigned long long)lo << 32 | (unsigned)hi) + 1, &fresh);
                    if (ok && fresh)
                        ok = graph_add_edge_raw(g, lo, hi, 1) >= 0;
                }
        }
    free(set.slot);
    free(id);
    free(sum);
    return ok ? g->n : -1;
}

int img_regions_color(Image *img, uint32_t target, int gap, const uint32_t *palette, int npalette)
{
    size_t n = (size_t)img->w * (size_t)img->h;
    int *vertex = n <= PIX_MAX_AREA ? malloc(n * sizeof *vertex) : NULL;
    if (!vertex || npalette < 1) {
        free(vertex);
        return -1;
    }
    Graph g;
    graph_init(&g, false);
    int result = img_region_graph(img, target, gap, &g, vertex);
    if (result >= 0) {
        int *color = malloc(((size_t)g.n + 1) * sizeof *color);
        result = color ? graph_color(&g, color) : -1;
        for (size_t i = 0; color && i < n; i++)
            if (vertex[i] >= 0)
                img->px[i] = palette[color[vertex[i]] % npalette];
        free(color);
    }
    graph_free(&g);
    free(vertex);
    return result;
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
