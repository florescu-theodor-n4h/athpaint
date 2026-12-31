/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define WORK_BUDGET (1L << 27)
#define FAR_LIMIT (1 << 20)
#define TURN 6.283185307179586

typedef struct {
    double x, y;
} Vec;

typedef struct {
    DolDocImage *img;
    double ox, oy;
    uint32_t c0, c1;
    int thick;
    bool mirror;
    Vec axis, dir;
    long budget;
    int x0, y0, x1, y1;
    bool measured;
} Pen;

static double limit(double v)
{
    return v < -FAR_LIMIT ? -FAR_LIMIT : v > FAR_LIMIT ? FAR_LIMIT : v;
}

static void cover(Pen *p, double x, double y)
{
    int ix = (int)floor(limit(x)), iy = (int)floor(limit(y));
    if (!p->measured) {
        p->x0 = p->x1 = ix;
        p->y0 = p->y1 = iy;
        p->measured = true;
    }
    p->x0 = ix < p->x0 ? ix : p->x0;
    p->y0 = iy < p->y0 ? iy : p->y0;
    p->x1 = ix > p->x1 ? ix : p->x1;
    p->y1 = iy > p->y1 ? iy : p->y1;
}

static Vec at(const Pen *p, double x, double y)
{
    return (Vec){limit(p->ox + x), limit(p->oy + y)};
}

static Vec reflect(const Pen *p, Vec v)
{
    double len = p->dir.x * p->dir.x + p->dir.y * p->dir.y;
    double t = ((v.x - p->axis.x) * p->dir.x + (v.y - p->axis.y) * p->dir.y) / len;
    return (Vec){limit(2 * (p->axis.x + t * p->dir.x) - v.x),
                 limit(2 * (p->axis.y + t * p->dir.y) - v.y)};
}

static void plot(Pen *p, int x, int y)
{
    DolDocImage *m = p->img;
    if (p->budget <= 0)
        return;
    p->budget--;
    uint32_t c = (x + y) & 1 ? p->c1 : p->c0;
    if (c && x >= 0 && y >= 0 && x < m->w && y < m->h)
        m->px[(size_t)y * (size_t)m->w + (size_t)x] = c;
}

static void dot(Pen *p, int x, int y)
{
    if (p->thick <= 1) {
        plot(p, x, y);
        return;
    }
    int r = p->thick / 2;
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++)
            if (i * i + j * j <= r * r)
                plot(p, x + i, y + j);
}

static bool clip_edge(double d, double q, double *t0, double *t1)
{
    if (d == 0)
        return q >= 0;
    double t = q / d;
    if (d < 0) {
        if (t > *t0)
            *t0 = t;
    } else if (t < *t1) {
        *t1 = t;
    }
    return *t0 <= *t1;
}

static void raw_line(Pen *p, Vec a, Vec b)
{
    if (!p->img) {
        cover(p, a.x - p->thick / 2, a.y - p->thick / 2);
        cover(p, b.x - p->thick / 2, b.y - p->thick / 2);
        cover(p, a.x + p->thick / 2, a.y + p->thick / 2);
        cover(p, b.x + p->thick / 2, b.y + p->thick / 2);
        return;
    }
    double dx = b.x - a.x, dy = b.y - a.y, t0 = 0, t1 = 1, pad = p->thick + 1;
    if (!clip_edge(-dx, a.x + pad, &t0, &t1) || !clip_edge(dx, p->img->w + pad - a.x, &t0, &t1) ||
        !clip_edge(-dy, a.y + pad, &t0, &t1) || !clip_edge(dy, p->img->h + pad - a.y, &t0, &t1))
        return;
    int x = (int)lround(a.x + t0 * dx), y = (int)lround(a.y + t0 * dy);
    int ex = (int)lround(a.x + t1 * dx), ey = (int)lround(a.y + t1 * dy);
    int ax = abs(ex - x), ay = -abs(ey - y), sx = x < ex ? 1 : -1, sy = y < ey ? 1 : -1;
    int err = ax + ay;
    while (p->budget > 0) {
        dot(p, x, y);
        if (x == ex && y == ey)
            break;
        int twice = 2 * err;
        if (twice >= ay) {
            err += ay;
            x += sx;
        }
        if (twice <= ax) {
            err += ax;
            y += sy;
        }
    }
}

static void line(Pen *p, Vec a, Vec b)
{
    raw_line(p, a, b);
    if (p->mirror)
        raw_line(p, reflect(p, a), reflect(p, b));
}

static void raw_fill(Pen *p, const Vec *v, int n)
{
    if (!p->img) {
        for (int i = 0; i < n; i++)
            cover(p, v[i].x, v[i].y);
        return;
    }
    double top = v[0].y, bottom = v[0].y;
    for (int i = 1; i < n; i++) {
        top = fmin(top, v[i].y);
        bottom = fmax(bottom, v[i].y);
    }
    int from = top < 0 ? 0 : (int)top;
    int to = bottom > p->img->h ? p->img->h : (int)ceil(bottom);
    for (int y = from; y < to && p->budget > 0; y++) {
        double cy = y + 0.5, lo = FAR_LIMIT * 2.0, hi = -FAR_LIMIT * 2.0;
        for (int i = 0; i < n; i++) {
            Vec a = v[i], b = v[(i + 1) % n];
            if ((a.y <= cy) == (b.y <= cy))
                continue;
            double x = a.x + (cy - a.y) / (b.y - a.y) * (b.x - a.x);
            lo = fmin(lo, x);
            hi = fmax(hi, x);
        }
        int x0 = lo < 0 ? 0 : (int)lround(lo);
        int x1 = hi > p->img->w ? p->img->w : (int)lround(hi);
        p->budget--;
        for (int x = x0; x < x1; x++)
            plot(p, x, y);
    }
}

static void fill_poly(Pen *p, const Vec *v, int n)
{
    raw_fill(p, v, n);
    if (p->mirror && n <= 4) {
        Vec m[4];
        for (int i = 0; i < n; i++)
            m[i] = reflect(p, v[i]);
        raw_fill(p, m, n);
    }
}

static void rect(Pen *p, double x, double y, double w, double h, double angle)
{
    double c = cos(angle), s = sin(angle);
    Vec o = at(p, x, y), v[4] = {{0, 0}, {w, 0}, {w, h}, {0, h}};
    for (int i = 0; i < 4; i++)
        v[i] = (Vec){limit(o.x + c * v[i].x + s * v[i].y), limit(o.y - s * v[i].x + c * v[i].y)};
    fill_poly(p, v, 4);
}

static void oval(Pen *p, const DolDocElem *e, double rx, double ry, double angle, int sides)
{
    if (rx < 0 || ry < 0 || sides < 1)
        return;
    double c = cos(angle), s = sin(angle);
    Vec o = at(p, e->x1, e->y1), last = {0, 0};
    for (int i = 0; i <= sides && p->budget > 0; i++) {
        double t = TURN * i / sides, x = rx * cos(t), y = -ry * sin(t);
        Vec v = {limit(o.x + c * x + s * y), limit(o.y - s * x + c * y)};
        if (i)
            line(p, last, v);
        last = v;
    }
}

static int smooth_sides(double radius)
{
    double n = radius * 3;
    return n < 12 ? 12 : n > 720 ? 720 : (int)n;
}

static void arrow(Pen *p, Vec a, Vec b)
{
    line(p, a, b);
    double dx = b.x - a.x, dy = b.y - a.y, d = hypot(dx, dy);
    if (d == 0)
        return;
    d = 2.75 * (p->thick > 0 ? p->thick : 1) / d;
    line(p, (Vec){limit(b.x - dx * d + dy * d), limit(b.y - dy * d - dx * d)}, b);
    line(p, (Vec){limit(b.x - dx * d - dy * d), limit(b.y - dy * d + dx * d)}, b);
}

static void text(Pen *p, const DolDocElem *e)
{
    char *utf = doldoc_int_utf8((const char *)e->data);
    if (!utf)
        return;
    int col = 0, row = 0, widest = 0, cp;
    const char *s = utf;
    Vec o = at(p, e->x1, e->y1);
    while ((cp = doldoc_utf8_next(&s)) != 0 && p->budget > 0) {
        if (cp == '\n') {
            col = 0;
            row++;
            continue;
        }
        if (cp == '\t') {
            col = (col / 8 + 1) * 8;
        } else {
            unsigned char g[5];
            doldoc_glyph(cp, g);
            double x = o.x + col * 8.0, y = o.y + row * 8.0;
            if (p->img && x < p->img->w && y < p->img->h && x > -8 && y > -8)
                for (int i = 0; i < 5; i++)
                    for (int j = 0; j < 8; j++)
                        if (g[i] >> j & 1)
                            plot(p, (int)x + 1 + i, (int)y + j);
            p->budget--;
            col++;
        }
        widest = col > widest ? col : widest;
    }
    free(utf);
    double w = widest * 8.0, h = (row + 1) * 8.0;
    if (!p->img) {
        cover(p, o.x, o.y);
        cover(p, o.x + w - 1, o.y + h - 1);
    }
    if (e->type == DOLDOC_SPT_TEXT_BOX) {
        Vec v[4] = {{o.x - 2, o.y - 2}, {o.x + w + 2, o.y - 2}, {o.x + w + 2, o.y + h + 2},
                    {o.x - 2, o.y + h + 2}};
        for (int i = 0; i < 4; i++)
            line(p, v[i], v[(i + 1) % 4]);
    } else if (e->type == DOLDOC_SPT_TEXT_DIAMOND) {
        double cx = o.x + w / 2, cy = o.y + h / 2, rx = w / 2 + h, ry = h / 2 + w / 4;
        Vec v[4] = {{cx - rx, cy}, {cx, cy - ry}, {cx + rx, cy}, {cx, cy + ry}};
        for (int i = 0; i < 4; i++)
            line(p, v[i], v[(i + 1) % 4]);
    }
}

static void flood(Pen *p, const DolDocElem *e, bool boundary)
{
    DolDocImage *m = p->img;
    Vec s = at(p, e->x1, e->y1);
    if (!m || s.x < 0 || s.y < 0 || s.x >= m->w || s.y >= m->h || !p->c0)
        return;
    size_t w = (size_t)m->w, area = w * (size_t)m->h;
    if (p->budget < (long)(area < WORK_BUDGET ? area : WORK_BUDGET))
        return;
    unsigned char *seen = calloc(area, 1);
    size_t *stack = malloc(area * sizeof *stack);
    size_t first = (size_t)s.y * w + (size_t)s.x, n = 0;
    uint32_t target = m->px[first];
    if (seen && stack) {
        stack[n++] = first;
        seen[first] = 1;
    }
    while (n && p->budget > 0) {
        size_t i = stack[--n];
        if (boundary ? m->px[i] == p->c0 : m->px[i] != target)
            continue;
        m->px[i] = p->c0;
        p->budget--;
        size_t next[4] = {i % w ? i - 1 : i, i % w + 1 < w ? i + 1 : i, i >= w ? i - w : i,
                          i + w < area ? i + w : i};
        for (int k = 0; k < 4; k++)
            if (!seen[next[k]]) {
                seen[next[k]] = 1;
                stack[n++] = next[k];
            }
    }
    free(seen);
    free(stack);
}

static void bitmap(Pen *p, const DolDocElem *e)
{
    Vec o = at(p, e->x1, e->y1);
    size_t stride = ((size_t)e->width + 7) & ~(size_t)7;
    if (!p->img) {
        if (e->width > 0 && e->height > 0) {
            cover(p, o.x, o.y);
            cover(p, o.x + e->width - 1, o.y + e->height - 1);
        }
        return;
    }
    int ox = (int)o.x, oy = (int)o.y;
    int i0 = ox < 0 ? -ox : 0, j0 = oy < 0 ? -oy : 0;
    int i1 = e->width < p->img->w - ox ? e->width : p->img->w - ox;
    int j1 = e->height < p->img->h - oy ? e->height : p->img->h - oy;
    for (int j = j0; j < j1 && p->budget > 0; j++)
        for (int i = i0; i < i1; i++) {
            uint32_t c = doldoc_color(e->data[(size_t)j * stride + (size_t)i]);
            p->budget--;
            if (c)
                p->img->px[(size_t)(oy + j) * (size_t)p->img->w + (size_t)(ox + i)] = c;
        }
}

typedef struct {
    int index;
    double depth;
} Face;

static int farther(const void *a, const void *b)
{
    double d = ((const Face *)b)->depth - ((const Face *)a)->depth;
    return d > 0 ? 1 : d < 0 ? -1 : 0;
}

static void mesh(Pen *p, const DolDocElem *e)
{
    Face *faces = malloc(((size_t)e->tri_count + 1) * sizeof *faces);
    if (!faces)
        return;
    int n = 0;
    for (int i = 0; i < e->tri_count; i++) {
        DolDocTri t;
        DolDocVec3 v;
        double depth = 0;
        int k = 0;
        doldoc_elem_triangle(e, i, &t);
        while (k < 3 && doldoc_elem_point(e, t.v[k], &v)) {
            depth += v.z;
            k++;
        }
        if (k == 3)
            faces[n++] = (Face){i, depth};
    }
    qsort(faces, (size_t)n, sizeof *faces, farther);
    uint32_t c0 = p->c0, c1 = p->c1;
    for (int i = 0; i < n && p->budget > 0; i++) {
        DolDocTri t;
        Vec corner[3];
        doldoc_elem_triangle(e, faces[i].index, &t);
        for (int k = 0; k < 3; k++) {
            DolDocVec3 v;
            doldoc_elem_point(e, t.v[k], &v);
            corner[k] = at(p, (double)v.x + e->x1, (double)v.y + e->y1);
        }
        p->c0 = p->c1 = doldoc_color(t.color & 15);
        fill_poly(p, corner, 3);
        p->budget -= 16;
    }
    p->c0 = c0;
    p->c1 = c1;
    free(faces);
}

static Vec spline_point(const DolDocElem *e, const Pen *p, long i, bool closed)
{
    long n = e->count;
    i = closed ? (i % n + n) % n : i < 0 ? 0 : i >= n ? n - 1 : i;
    DolDocVec3 v = {0, 0, 0};
    doldoc_elem_point(e, (int)i, &v);
    return at(p, v.x, v.y);
}

static void spline(Pen *p, const DolDocElem *e)
{
    bool closed = e->type == DOLDOC_SPT_BSPLINE2_CLOSED ||
                  e->type == DOLDOC_SPT_BSPLINE3_CLOSED;
    bool cubic = e->type >= DOLDOC_SPT_BSPLINE3;
    if (e->count < 2)
        return;
    long from = closed ? 0 : cubic ? -1 : 0;
    long to = closed ? e->count : cubic ? e->count : e->count - 1;
    Vec last = {0, 0};
    bool started = false;
    for (long i = from; i < to && p->budget > 0; i++) {
        Vec q[4];
        for (int k = 0; k < 4; k++)
            q[k] = spline_point(e, p, i + k - 1, closed);
        if (!cubic && !closed) {
            q[0] = i == 0 ? q[1] : (Vec){(q[0].x + q[1].x) / 2, (q[0].y + q[1].y) / 2};
            q[2] = i == to - 1 ? q[2] : (Vec){(q[1].x + q[2].x) / 2, (q[1].y + q[2].y) / 2};
        }
        for (int s = 0; s <= 16; s++) {
            double t = s / 16.0, u = 1 - t, w[4] = {0};
            if (cubic) {
                w[0] = u * u * u / 6;
                w[1] = (3 * t * t * t - 6 * t * t + 4) / 6;
                w[2] = (-3 * t * t * t + 3 * t * t + 3 * t + 1) / 6;
                w[3] = t * t * t / 6;
            } else if (closed) {
                w[0] = u * u / 2;
                w[1] = 0.5 + t * u;
                w[2] = t * t / 2;
            } else {
                w[0] = u * u;
                w[1] = 2 * t * u;
                w[2] = t * t;
            }
            Vec v = {0, 0};
            for (int k = 0; k < 4; k++) {
                v.x += w[k] * q[k].x;
                v.y += w[k] * q[k].y;
            }
            if (started)
                line(p, last, v);
            last = v;
            started = true;
        }
        p->budget -= 16;
    }
}

static void steps(Pen *p, const DolDocElem *e)
{
    static const int dx[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
    static const int dy[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
    double x = e->x1, y = e->y1;
    Vec v = at(p, x, y);
    line(p, v, v);
    for (long i = 0; i < e->count && p->budget > 0; i++) {
        unsigned j = 0;
        for (int k = 0; k < 3; k++) {
            long bit = i * 3 + k;
            j |= (unsigned)(e->data[bit / 8] >> (bit % 8) & 1) << k;
        }
        x += dx[j];
        y += dy[j];
        v = at(p, x, y);
        line(p, v, v);
    }
}

static void set_color(Pen *p, int value)
{
    p->c0 = p->c1 = doldoc_color(value);
}

static void element(Pen *p, const DolDocElem *e)
{
    Vec a = at(p, e->x1, e->y1), b = at(p, e->x2, e->y2);
    switch (e->type) {
    case DOLDOC_SPT_COLOR:
        set_color(p, e->color);
        break;
    case DOLDOC_SPT_DITHER_COLOR:
        p->c0 = doldoc_color(e->color & 255);
        p->c1 = doldoc_color(e->color >> 8);
        break;
    case DOLDOC_SPT_THICK:
        p->thick = e->thick < 0 ? 0 : e->thick > 64 ? 64 : e->thick;
        break;
    case DOLDOC_SPT_PLANAR_SYMMETRY:
        p->axis = a;
        p->dir = (Vec){b.x - a.x, b.y - a.y};
        p->mirror = p->dir.x != 0 || p->dir.y != 0;
        break;
    case DOLDOC_SPT_SHIFT:
        p->ox = limit(p->ox + e->x1);
        p->oy = limit(p->oy + e->y1);
        break;
    case DOLDOC_SPT_PT:
        line(p, a, a);
        break;
    case DOLDOC_SPT_POLYPT:
        steps(p, e);
        break;
    case DOLDOC_SPT_LINE:
        line(p, a, b);
        break;
    case DOLDOC_SPT_ARROW:
        arrow(p, a, b);
        break;
    case DOLDOC_SPT_POLYLINE:
        for (int i = 0; i < e->count && p->budget > 0; i++) {
            DolDocVec3 v;
            doldoc_elem_point(e, i, &v);
            b = at(p, v.x, v.y);
            if (i)
                line(p, a, b);
            a = b;
        }
        break;
    case DOLDOC_SPT_RECT:
        rect(p, e->x1, e->y1, (double)e->x2 - e->x1, (double)e->y2 - e->y1, 0);
        break;
    case DOLDOC_SPT_ROTATED_RECT:
        rect(p, e->x1, e->y1, (double)e->x2 - e->x1, (double)e->y2 - e->y1, e->angle);
        break;
    case DOLDOC_SPT_CIRCLE:
        oval(p, e, e->radius, e->radius, 0, smooth_sides(e->radius));
        break;
    case DOLDOC_SPT_ELLIPSE:
        oval(p, e, e->width, e->height, e->angle,
             smooth_sides(e->width > e->height ? e->width : e->height));
        break;
    case DOLDOC_SPT_POLYGON:
        oval(p, e, e->width, e->height, e->angle, e->sides > 1024 ? 1024 : e->sides);
        break;
    case DOLDOC_SPT_BSPLINE2:
    case DOLDOC_SPT_BSPLINE2_CLOSED:
    case DOLDOC_SPT_BSPLINE3:
    case DOLDOC_SPT_BSPLINE3_CLOSED:
        spline(p, e);
        break;
    case DOLDOC_SPT_FLOOD_FILL:
    case DOLDOC_SPT_FLOOD_FILL_NOT:
        flood(p, e, e->type == DOLDOC_SPT_FLOOD_FILL_NOT);
        break;
    case DOLDOC_SPT_BITMAP:
        bitmap(p, e);
        break;
    case DOLDOC_SPT_MESH:
    case DOLDOC_SPT_SHIFTABLE_MESH:
        mesh(p, e);
        break;
    case DOLDOC_SPT_TEXT:
    case DOLDOC_SPT_TEXT_BOX:
    case DOLDOC_SPT_TEXT_DIAMOND:
        text(p, e);
        break;
    default:
        break;
    }
}

static bool run(Pen *p, const void *sprite, size_t size)
{
    if (!doldoc_sprite_size(sprite, size))
        return false;
    size_t offset = 0;
    DolDocElem e;
    while (p->budget > 0 && doldoc_sprite_next(sprite, size, &offset, &e) == 1)
        element(p, &e);
    return true;
}

bool doldoc_sprite_draw(DolDocImage *out, int x, int y, const void *sprite, size_t size,
                        uint32_t color)
{
    Pen p = {.img = out, .ox = x, .oy = y, .c0 = color, .c1 = color, .thick = 1,
             .budget = WORK_BUDGET};
    return run(&p, sprite, size);
}

bool doldoc_sprite_bounds(const void *sprite, size_t size, int *x, int *y, int *w, int *h)
{
    Pen p = {.c0 = 1, .c1 = 1, .thick = 1, .budget = WORK_BUDGET};
    if (!run(&p, sprite, size) || !p.measured)
        return false;
    *x = p.x0;
    *y = p.y0;
    *w = p.x1 - p.x0 + 1;
    *h = p.y1 - p.y0 + 1;
    return true;
}
