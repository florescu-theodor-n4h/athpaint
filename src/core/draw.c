/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "draw.h"
#include "font.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const pattern_names[PAT_COUNT] = {
    "Solid", "Checker", "Bricks", "Hatch", "Carpet", "Triangle", "Xor", "Mandel", "Doodle",
};

void draw_stamp(Image *img, int x, int y, int size, BrushShape shape, uint32_t color)
{
    if (size <= 1) {
        img_set(img, x, y, color);
        return;
    }
    int o = size / 2;
    double c = (size - 1) / 2.0, r2 = (size / 2.0) * (size / 2.0);
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            bool on = true;
            if (shape == BRUSH_ROUND)
                on = (i - c) * (i - c) + (j - c) * (j - c) <= r2;
            else if (shape == BRUSH_SLASH)
                on = i == size - 1 - j;
            else if (shape == BRUSH_BACKSLASH)
                on = i == j;
            else if (shape == BRUSH_DIAMOND)
                on = fabs(i - c) + fabs(j - c) <= size / 2.0;
            else if (shape == BRUSH_RING) {
                double d = (i - c) * (i - c) + (j - c) * (j - c);
                on = d <= r2 && d >= (size / 2.0 - 1.5) * (size / 2.0 - 1.5);
            } else if (shape == BRUSH_FLAT)
                on = j == size / 2;
            else if (shape == BRUSH_TALL)
                on = i == size / 2;
            else if (shape == BRUSH_SPECKLE)
                on = (i * 7 + j * 3) % 5 == 0 && (i - c) * (i - c) + (j - c) * (j - c) <= r2;
            if (on)
                img_set(img, x - o + i, y - o + j, color);
        }
}

void draw_line(Image *img, Point a, Point b, int size, BrushShape shape, uint32_t color)
{
    int dx = abs(b.x - a.x), sx = a.x < b.x ? 1 : -1;
    int dy = -abs(b.y - a.y), sy = a.y < b.y ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        draw_stamp(img, a.x, a.y, size, shape, color);
        if (a.x == b.x && a.y == b.y)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            a.x += sx;
        }
        if (e2 <= dx) {
            err += dx;
            a.y += sy;
        }
    }
}

void draw_bezier(Image *img, const Point p[4], int size, uint32_t color)
{
    int span = 0;
    for (int i = 0; i < 3; i++)
        span += abs(p[i + 1].x - p[i].x) + abs(p[i + 1].y - p[i].y);
    int steps = span / 4 + 4;
    if (steps > 2000)
        steps = 2000;
    Point prev = p[0];
    for (int i = 1; i <= steps; i++) {
        double t = (double)i / steps, u = 1 - t;
        double b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
        Point q = {
            (int)lround(b0 * p[0].x + b1 * p[1].x + b2 * p[2].x + b3 * p[3].x),
            (int)lround(b0 * p[0].y + b1 * p[1].y + b2 * p[2].y + b3 * p[3].y),
        };
        draw_line(img, prev, q, size, BRUSH_ROUND, color);
        prev = q;
    }
}

static int cmp_double(const void *a, const void *b)
{
    double d = *(const double *)a - *(const double *)b;
    return (d > 0) - (d < 0);
}

static void fill_polygon(Image *img, const Point *pts, int n, uint32_t color)
{
    if (n < 3)
        return;
    double *xs = malloc((size_t)n * sizeof *xs);
    if (!xs)
        return;
    for (int y = 0; y < img->h; y++) {
        int k = 0;
        double sy = y + 0.25;
        for (int i = 0; i < n; i++) {
            Point a = pts[i], b = pts[(i + 1) % n];
            if ((a.y <= sy && b.y > sy) || (b.y <= sy && a.y > sy))
                xs[k++] = a.x + (sy - a.y) * (b.x - a.x) / (double)(b.y - a.y);
        }
        qsort(xs, (size_t)k, sizeof *xs, cmp_double);
        for (int i = 0; i + 1 < k; i += 2)
            for (int x = (int)ceil(xs[i]); x <= (int)floor(xs[i + 1]); x++)
                img_set(img, x, y, color);
    }
    free(xs);
}

void draw_polygon(Image *img, const Point *pts, int n, bool closed, ShapeMode mode,
                  int size, uint32_t line, uint32_t fill)
{
    if (closed && mode != SHAPE_OUTLINE)
        fill_polygon(img, pts, n, mode == SHAPE_FILLED ? line : fill);
    for (int i = 0; i + 1 < n; i++)
        draw_line(img, pts[i], pts[i + 1], size, BRUSH_ROUND, line);
    if (closed && n > 2)
        draw_line(img, pts[n - 1], pts[0], size, BRUSH_ROUND, line);
}

static Rect span_rect(Point a, Point b)
{
    Rect r = {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, abs(b.x - a.x) + 1,
              abs(b.y - a.y) + 1};
    return r;
}

static bool in_rounded(Rect r, double rx, double ry, int x, int y)
{
    if (!rect_contains(r, x, y))
        return false;
    double px = x - r.x + 0.5, py = y - r.y + 0.5;
    double dx = px < rx ? rx - px : (px > r.w - rx ? px - (r.w - rx) : 0);
    double dy = py < ry ? ry - py : (py > r.h - ry ? py - (r.h - ry) : 0);
    if (dx <= 0 || dy <= 0)
        return true;
    return (dx * dx) / (rx * rx) + (dy * dy) / (ry * ry) <= 1.0;
}

static void draw_round_shape(Image *img, Rect r, double rx, double ry, ShapeMode mode,
                             int size, uint32_t line, uint32_t fill)
{
    Rect in = {r.x + size, r.y + size, r.w - 2 * size, r.h - 2 * size};
    double irx = rx - size > 0 ? rx - size : 0, iry = ry - size > 0 ? ry - size : 0;
    for (int y = r.y < 0 ? 0 : r.y; y < r.y + r.h && y < img->h; y++)
        for (int x = r.x < 0 ? 0 : r.x; x < r.x + r.w && x < img->w; x++) {
            if (!in_rounded(r, rx, ry, x, y))
                continue;
            bool inside = in.w > 0 && in.h > 0 && in_rounded(in, irx, iry, x, y);
            if (mode == SHAPE_FILLED || !inside)
                img_set(img, x, y, line);
            else if (mode == SHAPE_BOTH)
                img_set(img, x, y, fill);
        }
}

void draw_rectangle(Image *img, Point a, Point b, ShapeMode mode, int size,
                    uint32_t line, uint32_t fill)
{
    draw_round_shape(img, span_rect(a, b), 0, 0, mode, size, line, fill);
}

void draw_ellipse(Image *img, Point a, Point b, ShapeMode mode, int size,
                  uint32_t line, uint32_t fill)
{
    Rect r = span_rect(a, b);
    draw_round_shape(img, r, r.w / 2.0, r.h / 2.0, mode, size, line, fill);
}

void draw_rounded(Image *img, Point a, Point b, ShapeMode mode, int size,
                  uint32_t line, uint32_t fill)
{
    Rect r = span_rect(a, b);
    double rad = 8;
    if (rad > r.w / 2.0)
        rad = r.w / 2.0;
    if (rad > r.h / 2.0)
        rad = r.h / 2.0;
    draw_round_shape(img, r, rad, rad, mode, size, line, fill);
}

static int mod(int a, int m)
{
    int r = a % m;
    return r < 0 ? r + m : r;
}

void draw_regular(Image *img, Point center, Point edge, int sides, double star_ratio,
                  ShapeMode mode, int size, uint32_t line, uint32_t fill)
{
    if (sides < 3)
        sides = 3;
    if (sides > 24)
        sides = 24;
    double radius = hypot(edge.x - center.x, edge.y - center.y);
    double angle = atan2(edge.y - center.y, edge.x - center.x);
    int count = star_ratio > 0 ? sides * 2 : sides;
    Point pts[48];
    for (int i = 0; i < count; i++) {
        double r = radius * (star_ratio > 0 && i % 2 ? star_ratio : 1.0);
        double a = angle + 2 * acos(-1.0) * i / count;
        pts[i] = (Point){center.x + (int)lround(r * cos(a)), center.y + (int)lround(r * sin(a))};
    }
    draw_polygon(img, pts, count, true, mode, size, line, fill);
}

void draw_gradient(Image *img, Point a, Point b, uint32_t from, uint32_t to, bool radial)
{
    double dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
    double len = sqrt(len2);
    for (int y = 0; y < img->h; y++)
        for (int x = 0; x < img->w; x++) {
            double t;
            if (len2 <= 0)
                t = 0;
            else if (radial)
                t = hypot(x - a.x, y - a.y) / len;
            else
                t = ((x - a.x) * dx + (y - a.y) * dy) / len2;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            uint32_t c = 0xff000000u;
            for (int sh = 16; sh >= 0; sh -= 8) {
                double ca = (double)(from >> sh & 255), cb = (double)(to >> sh & 255);
                c |= (uint32_t)lround(ca + (cb - ca) * t) << sh;
            }
            img->px[(size_t)y * (size_t)img->w + (size_t)x] = c;
        }
}

bool pattern_at(Pattern pat, int x, int y)
{
    switch (pat) {
    case PAT_CHECKER:
        return (mod(x, 16) < 8) == (mod(y, 16) < 8);
    case PAT_BRICKS:
        return mod(y, 8) != 0 && mod(x + (mod(y, 16) < 8 ? 0 : 8), 16) != 0;
    case PAT_HATCH:
        return mod(x + y, 6) == 0 || mod(x - y, 6) == 0;
    case PAT_CARPET:
        for (int u = mod(x, 243), v = mod(y, 243); u || v; u /= 3, v /= 3)
            if (u % 3 == 1 && v % 3 == 1)
                return false;
        return true;
    case PAT_TRIANGLE:
        return (mod(x, 128) & mod(y, 128)) == 0;
    case PAT_XOR:
        return ((mod(x, 64) ^ mod(y, 64)) & 8) != 0;
    case PAT_MANDEL: {
        double cr = mod(x, 160) / 64.0 - 1.9, ci = mod(y, 128) / 57.0 - 1.12;
        double zr = 0, zi = 0;
        int i = 0;
        while (i < 40 && zr * zr + zi * zi < 4) {
            double t = zr * zr - zi * zi + cr;
            zi = 2 * zr * zi + ci;
            zr = t;
            i++;
        }
        return i == 40 || i % 2;
    }
    case PAT_DOODLE: {
        int cx = mod(x, 16), cy = mod(y, 16);
        uint32_t h = (uint32_t)((x - cx) * 73856093) ^ (uint32_t)((y - cy) * 19349663);
        if ((h >> 7) & 1)
            cx = 15 - cx;
        double d1 = hypot(cx, cy), d2 = hypot(15 - cx, 15 - cy);
        return fabs(d1 - 8) < 1.2 || fabs(d2 - 8) < 1.2;
    }
    default:
        return true;
    }
}

void draw_flood(Image *img, int x, int y, Pattern pat, uint32_t fg, uint32_t bg)
{
    if (x < 0 || y < 0 || x >= img->w || y >= img->h)
        return;
    uint32_t target = img_get(img, x, y);
    size_t n = (size_t)img->w * (size_t)img->h;
    unsigned char *seen = calloc(n, 1);
    size_t *stack = malloc(n * sizeof *stack);
    if (seen && stack) {
        size_t top = 0, start = (size_t)y * (size_t)img->w + (size_t)x;
        stack[top++] = start;
        seen[start] = 1;
        while (top) {
            size_t i = stack[--top];
            int cx = (int)(i % (size_t)img->w), cy = (int)(i / (size_t)img->w);
            img->px[i] = pattern_at(pat, cx, cy) ? fg : bg;
            const Point next[4] = {{cx - 1, cy}, {cx + 1, cy}, {cx, cy - 1}, {cx, cy + 1}};
            for (int k = 0; k < 4; k++) {
                int nx = next[k].x, ny = next[k].y;
                if (nx < 0 || ny < 0 || nx >= img->w || ny >= img->h)
                    continue;
                size_t j = (size_t)ny * (size_t)img->w + (size_t)nx;
                if (!seen[j] && img->px[j] == target) {
                    seen[j] = 1;
                    stack[top++] = j;
                }
            }
        }
    }
    free(seen);
    free(stack);
}

static uint32_t next_random(uint32_t *seed)
{
    uint32_t x = *seed ? *seed : 0x2545f491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *seed = x;
}

void draw_spray(Image *img, int x, int y, int radius, int dots, uint32_t *seed, uint32_t color)
{
    for (int i = 0; i < dots; i++) {
        int dx = (int)(next_random(seed) % (uint32_t)(2 * radius + 1)) - radius;
        int dy = (int)(next_random(seed) % (uint32_t)(2 * radius + 1)) - radius;
        if (dx * dx + dy * dy <= radius * radius)
            img_set(img, x + dx, y + dy, color);
    }
}

void draw_replace_color(Image *img, int x, int y, int size, uint32_t from, uint32_t to)
{
    for (int j = y - size / 2; j < y - size / 2 + size; j++)
        for (int i = x - size / 2; i < x - size / 2 + size; i++)
            if (i >= 0 && j >= 0 && i < img->w && j < img->h && img_get(img, i, j) == from)
                img_set(img, i, j, to);
}

void draw_text(Image *img, int x, int y, const char *text, int scale, uint32_t color)
{
    DolDocImage surface = {img->w, img->h, img->px};
    doldoc_draw_text(&surface, x, y, text, scale, color);
}

int draw_text_width(const char *text, int scale)
{
    return utf8_count(text) * 6 * scale;
}

Image *polygon_mask(const Point *pts, int n, Rect *bounds)
{
    if (n < 1)
        return NULL;
    Point lo = pts[0], hi = pts[0];
    for (int i = 1; i < n; i++) {
        lo.x = pts[i].x < lo.x ? pts[i].x : lo.x;
        lo.y = pts[i].y < lo.y ? pts[i].y : lo.y;
        hi.x = pts[i].x > hi.x ? pts[i].x : hi.x;
        hi.y = pts[i].y > hi.y ? pts[i].y : hi.y;
    }
    *bounds = span_rect(lo, hi);
    Image *mask = img_new(bounds->w, bounds->h, 0);
    Point *local = malloc((size_t)n * sizeof *local);
    if (mask && local) {
        for (int i = 0; i < n; i++)
            local[i] = (Point){pts[i].x - lo.x, pts[i].y - lo.y};
        draw_polygon(mask, local, n, true, SHAPE_FILLED, 1, 1, 1);
    }
    free(local);
    return mask;
}
