/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "tools.h"
#include "draw.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool near_color(uint32_t a, uint32_t b, int tolerance)
{
    if (!(a >> 24) && !(b >> 24))
        return true;
    for (int shift = 0; shift < 32; shift += 8)
        if (abs((int)(a >> shift & 255) - (int)(b >> shift & 255)) > tolerance)
            return false;
    return true;
}

Image *tool_region(const Image *img, int x, int y, int tolerance, bool everywhere, Rect *bounds)
{
    if (x < 0 || y < 0 || x >= img->w || y >= img->h)
        return NULL;
    size_t w = (size_t)img->w, n = w * (size_t)img->h;
    Image *mask = img_new(img->w, img->h, 0);
    int *stack = everywhere ? NULL : malloc(n * sizeof *stack);
    if (!mask || (!everywhere && !stack)) {
        img_free(mask);
        free(stack);
        return NULL;
    }
    uint32_t target = img->px[(size_t)y * w + (size_t)x];
    int x0 = x, x1 = x, y0 = y, y1 = y;
    size_t top = 0;
    if (!everywhere) {
        mask->px[(size_t)y * w + (size_t)x] = 0xffffffffu;
        stack[top++] = y * img->w + x;
    }
    for (size_t i = 0; everywhere ? i < n : top > 0; i++) {
        int at = everywhere ? (int)i : stack[--top];
        int px = at % img->w, py = at / img->w;
        if (everywhere) {
            if (!near_color(img->px[at], target, tolerance))
                continue;
            mask->px[at] = 0xffffffffu;
        }
        x0 = px < x0 ? px : x0;
        x1 = px > x1 ? px : x1;
        y0 = py < y0 ? py : y0;
        y1 = py > y1 ? py : y1;
        if (everywhere)
            continue;
        const int next[4] = {px > 0 ? at - 1 : -1, px + 1 < img->w ? at + 1 : -1,
                             py > 0 ? at - img->w : -1, py + 1 < img->h ? at + img->w : -1};
        for (int k = 0; k < 4; k++) {
            int to = next[k];
            if (to >= 0 && !mask->px[to] && near_color(img->px[to], target, tolerance)) {
                mask->px[to] = 0xffffffffu;
                stack[top++] = to;
            }
        }
    }
    free(stack);
    *bounds = (Rect){x0, y0, x1 - x0 + 1, y1 - y0 + 1};
    return mask;
}

static uint32_t rng(uint32_t *seed)
{
    uint32_t s = *seed ? *seed : 0x9e3779b9u;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return *seed = s;
}

static uint32_t rgb(int r, int g, int b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

static int luma(uint32_t c)
{
    return (int)((c >> 16 & 255) * 77 + (c >> 8 & 255) * 150 + (c & 255) * 29) >> 8;
}

static uint32_t average(const Image *src, int x0, int y0, int x1, int y1)
{
    unsigned r = 0, g = 0, b = 0, n = 0;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < src->h; y++)
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < src->w; x++) {
            uint32_t c = src->px[(size_t)y * (size_t)src->w + (size_t)x];
            if (!(c >> 24))
                continue;
            r += c >> 16 & 255;
            g += c >> 8 & 255;
            b += c & 255;
            n++;
        }
    return n ? rgb((int)(r / n), (int)(g / n), (int)(b / n)) : 0;
}

bool tool_effect(Image *img, const Image *mask, Effect fx, uint32_t *seed)
{
    Image *src = img_clone(img);
    if (!src)
        return false;
    for (int y = 0; y < img->h; y++)
        for (int x = 0; x < img->w; x++) {
            size_t at = (size_t)y * (size_t)img->w + (size_t)x;
            uint32_t c = src->px[at];
            if ((mask && !img_get(mask, x, y)) || !(c >> 24))
                continue;
            int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255, l = luma(c);
            uint32_t out = c;
            switch (fx) {
            case FX_GRAY:
                out = rgb(l, l, l);
                break;
            case FX_SEPIA:
                out = rgb(l + 40, l + 12, l - 28);
                break;
            case FX_BRIGHTER:
                out = rgb(r + 24, g + 24, b + 24);
                break;
            case FX_DARKER:
                out = rgb(r - 24, g - 24, b - 24);
                break;
            case FX_CONTRAST:
                out = rgb((r - 128) * 5 / 4 + 128, (g - 128) * 5 / 4 + 128,
                          (b - 128) * 5 / 4 + 128);
                break;
            case FX_POSTERIZE:
                out = rgb((r + 42) / 85 * 85, (g + 42) / 85 * 85, (b + 42) / 85 * 85);
                break;
            case FX_PIXELATE:
                out = average(src, x / 8 * 8, y / 8 * 8, x / 8 * 8 + 8, y / 8 * 8 + 8);
                break;
            case FX_BLUR:
                out = average(src, x - 2, y - 2, x + 3, y + 3);
                break;
            case FX_SHARPEN: {
                uint32_t a = average(src, x - 1, y - 1, x + 2, y + 2);
                out = rgb(2 * r - (int)(a >> 16 & 255), 2 * g - (int)(a >> 8 & 255),
                          2 * b - (int)(a & 255));
                break;
            }
            case FX_OUTLINE: {
                int right = x + 1 < src->w ? luma(src->px[at + 1]) : l;
                int below = y + 1 < src->h ? luma(src->px[at + (size_t)src->w]) : l;
                out = abs(l - right) + abs(l - below) > 32 ? 0 : 0xffffff;
                break;
            }
            case FX_NOISE: {
                int d = (int)(rng(seed) % 49) - 24;
                out = rgb(r + d, g + d, b + d);
                break;
            }
            case FX_COUNT:
                break;
            }
            img->px[at] = (c & 0xff000000u) | (out & 0xffffffu);
        }
    img_free(src);
    return true;
}

typedef struct {
    int cols, rows;
    unsigned char *open;
} Maze;

enum { CELL_USED = 1, OPEN_RIGHT = 2, OPEN_DOWN = 4, CELL_SEEN = 8 };

static int neighbours(const Maze *m, int at, int out[4])
{
    int x = at % m->cols, y = at / m->cols, n = 0;
    const int next[4] = {x > 0 ? at - 1 : -1, x + 1 < m->cols ? at + 1 : -1,
                         y > 0 ? at - m->cols : -1, y + 1 < m->rows ? at + m->cols : -1};
    for (int k = 0; k < 4; k++)
        if (next[k] >= 0 && m->open[next[k]] & CELL_USED)
            out[n++] = next[k];
    return n;
}

static bool passage(const Maze *m, int a, int b)
{
    int low = a < b ? a : b, high = a < b ? b : a;
    return m->open[low] & (high == low + 1 && m->cols > 1 ? OPEN_RIGHT : OPEN_DOWN);
}

static void carve(Maze *m, int start, int *stack, uint32_t *seed)
{
    int top = 0;
    stack[top++] = start;
    m->open[start] |= CELL_SEEN;
    while (top) {
        int at = stack[top - 1], near[4], fresh[4], n = 0;
        int count = neighbours(m, at, near);
        for (int k = 0; k < count; k++)
            if (!(m->open[near[k]] & CELL_SEEN))
                fresh[n++] = near[k];
        if (!n) {
            top--;
            continue;
        }
        int to = fresh[rng(seed) % (uint32_t)n];
        int low = at < to ? at : to, high = at < to ? to : at;
        m->open[low] |= high == low + 1 && m->cols > 1 ? OPEN_RIGHT : OPEN_DOWN;
        m->open[to] |= CELL_SEEN;
        stack[top++] = to;
    }
}

static int farthest(const Maze *m, int start, int *queue, int *parent)
{
    for (int i = 0; i < m->cols * m->rows; i++)
        parent[i] = -1;
    int head = 0, tail = 0, last = start;
    queue[tail++] = start;
    parent[start] = start;
    while (head < tail) {
        int at = queue[head++], near[4];
        int count = neighbours(m, at, near);
        last = at;
        for (int k = 0; k < count; k++)
            if (parent[near[k]] < 0 && passage(m, at, near[k])) {
                parent[near[k]] = at;
                queue[tail++] = near[k];
            }
    }
    return last;
}

static bool inside(const Image *mask, int x, int y, int side)
{
    for (int j = y; j < y + side; j++)
        for (int i = x; i < x + side; i++)
            if (!img_get(mask, i, j))
                return false;
    return true;
}

bool tool_maze(Image *img, const Image *mask, Rect area, int cell, uint32_t wall, uint32_t mark,
               bool solve, uint32_t *seed)
{
    cell = cell < 4 ? 4 : cell;
    int thick = cell < 12 ? 1 : 2;
    Maze m = {(area.w - thick) / cell, (area.h - thick) / cell, NULL};
    if (m.cols < 1 || m.rows < 1)
        return false;
    size_t n = (size_t)m.cols * (size_t)m.rows;
    m.open = calloc(n, 1);
    int *work = malloc(n * 2 * sizeof *work);
    if (!m.open || !work) {
        free(m.open);
        free(work);
        return false;
    }
    int ox = area.x + (area.w - m.cols * cell - thick) / 2;
    int oy = area.y + (area.h - m.rows * cell - thick) / 2;
    int start = -1;
    for (int i = 0; i < (int)n; i++)
        if (!mask ||
            inside(mask, ox + i % m.cols * cell, oy + i / m.cols * cell, cell + thick))
            m.open[i] = CELL_USED;
    for (int i = 0; i < (int)n; i++)
        if ((m.open[i] & (CELL_USED | CELL_SEEN)) == CELL_USED) {
            start = start < 0 ? i : start;
            carve(&m, i, work, seed);
        }
    for (int i = 0; i < (int)n; i++) {
        if (!(m.open[i] & CELL_USED))
            continue;
        int x = i % m.cols, y = i / m.cols, px = ox + x * cell, py = oy + y * cell;
        if (!(x > 0 && m.open[i - 1] & OPEN_RIGHT))
            img_fill_rect(img, (Rect){px, py, thick, cell + thick}, wall);
        if (!(y > 0 && m.open[i - m.cols] & OPEN_DOWN))
            img_fill_rect(img, (Rect){px, py, cell + thick, thick}, wall);
        if (!(m.open[i] & OPEN_RIGHT))
            img_fill_rect(img, (Rect){px + cell, py, thick, cell + thick}, wall);
        if (!(m.open[i] & OPEN_DOWN))
            img_fill_rect(img, (Rect){px, py + cell, cell + thick, thick}, wall);
    }
    if (start >= 0) {
        int *parent = work + n;
        int goal = farthest(&m, start, work, parent);
        int pad = cell / 4 + thick, side = cell - 2 * pad + thick;
        side = side < 1 ? 1 : side;
        for (int at = goal; solve && at != start; at = parent[at]) {
            int to = parent[at];
            Point a = {ox + at % m.cols * cell + cell / 2, oy + at / m.cols * cell + cell / 2};
            Point b = {ox + to % m.cols * cell + cell / 2, oy + to / m.cols * cell + cell / 2};
            draw_line(img, a, b, thick, BRUSH_SQUARE, mark);
        }
        const int ends[2] = {start, goal};
        for (int k = 0; k < 2; k++)
            img_fill_rect(img,
                          (Rect){ox + ends[k] % m.cols * cell + pad,
                                 oy + ends[k] / m.cols * cell + pad, side, side},
                          mark);
    }
    free(m.open);
    free(work);
    return start >= 0;
}

static uint32_t mix(uint32_t a, uint32_t b, double t)
{
    uint32_t out = 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    for (int shift = 0; shift < 32; shift += 8)
        out |= (uint32_t)lround((a >> shift & 255) * (1 - t) + (b >> shift & 255) * t) << shift;
    return out;
}

static double escape(double x, double y, double cx, double cy)
{
    int i = 0;
    for (; i < 80 && x * x + y * y < 4; i++) {
        double next = x * x - y * y + cx;
        y = 2 * x * y + cy;
        x = next;
    }
    return i == 80 ? 1 : sqrt(i / 80.0);
}

static double lattice(int x, int y, uint32_t seed)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
    h = (h ^ h >> 13) * 1274126177u;
    return (double)(h >> 16 & 0xffff) / 65535.0;
}

static double clouds(double x, double y, uint32_t seed)
{
    double sum = 0, weight = 0.5;
    for (int octave = 0; octave < 5; octave++, weight /= 2, x *= 2, y *= 2) {
        int ix = (int)x, iy = (int)y;
        double fx = x - ix, fy = y - iy;
        fx = fx * fx * (3 - 2 * fx);
        fy = fy * fy * (3 - 2 * fy);
        double top = lattice(ix, iy, seed) * (1 - fx) + lattice(ix + 1, iy, seed) * fx;
        double low = lattice(ix, iy + 1, seed) * (1 - fx) + lattice(ix + 1, iy + 1, seed) * fx;
        sum += weight * (top * (1 - fy) + low * fy);
    }
    return sum / 0.96875;
}

static double fractal_at(Fractal kind, double u, double v, double aspect, uint32_t seed)
{
    double scale = aspect > 1.25 ? aspect / 1.25 : 1;
    double px = (u - 0.5) * 3 * (aspect > 1.25 ? scale : 1);
    double py = (v - 0.5) * 2.4 * (aspect < 1.25 ? 1.25 / aspect : 1);
    switch (kind) {
    case FRAC_MANDELBROT:
        return escape(0, 0, px - 0.7, py);
    case FRAC_JULIA:
        return escape(px * 1.1, py * 1.1, -0.8, 0.156);
    case FRAC_CARPET: {
        int x = (int)(u * 243), y = (int)(v * 243);
        for (; x || y; x /= 3, y /= 3)
            if (x % 3 == 1 && y % 3 == 1)
                return 0;
        return 1;
    }
    case FRAC_TRIANGLE: {
        int row = (int)(v * 128), a = (int)floor((u - (1 - v) / 2) * 128);
        return a >= 0 && a <= row && (a & (row - a)) == 0;
    }
    default:
        return clouds(u * 6 * (aspect > 1 ? aspect : 1), v * 6 / (aspect < 1 ? aspect : 1), seed);
    }
}

void tool_fractal(Image *img, const Image *mask, Rect area, Fractal kind, uint32_t fg,
                  uint32_t bg, uint32_t seed)
{
    if (area.w < 1 || area.h < 1)
        return;
    double aspect = (double)area.w / area.h;
    for (int y = area.y; y < area.y + area.h; y++)
        for (int x = area.x; x < area.x + area.w; x++) {
            if (mask && !img_get(mask, x, y))
                continue;
            double u = (x - area.x + 0.5) / area.w, v = (y - area.y + 0.5) / area.h;
            img_set(img, x, y, mix(bg, fg, fractal_at(kind, u, v, aspect, seed)));
        }
}
