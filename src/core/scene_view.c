/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "scene_draw.h"

#define NEAR_PLANE 0.1

static double focal(int w, int h)
{
    return 1.2 * (w < h ? w : h);
}

static V3 view_of(const SceneCam *c, V3 world)
{
    V3 p = vsub(world, c->target);
    p = vmake(p.x, -p.y, -p.z);
    double yaw = c->yaw * SCENE_PI / 180, pitch = c->pitch * SCENE_PI / 180;
    double cy = cos(yaw), sy = sin(yaw), cp = cos(pitch), sp = sin(pitch);
    double x = p.x * cy + p.z * sy, z = -p.x * sy + p.z * cy;
    return vmake(x, p.y * cp - z * sp, p.y * sp + z * cp + c->dist);
}

static V3 world_dir(const SceneCam *c, V3 p)
{
    double yaw = c->yaw * SCENE_PI / 180, pitch = c->pitch * SCENE_PI / 180;
    double cy = cos(yaw), sy = sin(yaw), cp = cos(pitch), sp = sin(pitch);
    double y = p.y * cp + p.z * sp, z = -p.y * sp + p.z * cp;
    return vmake(p.x * cy - z * sy, -y, -(p.x * sy + z * cy));
}

static void to_screen(const SceneCam *c, int w, int h, V3 v, double *sx, double *sy)
{
    double f = focal(w, h) / (c->persp ? v.z : c->dist);
    *sx = w / 2.0 + v.x * f;
    *sy = h / 2.0 + v.y * f;
}

void scene_project(const Scene *s, int w, int h, V3 p, double *sx, double *sy, double *depth)
{
    V3 v = view_of(&s->cam, p);
    if (v.z < NEAR_PLANE) {
        *sx = *sy = -1e9;
        *depth = INFINITY;
        return;
    }
    to_screen(&s->cam, w, h, v, sx, sy);
    *depth = v.z;
}

void scene_ray(const Scene *s, int w, int h, double sx, double sy, V3 *origin, V3 *dir)
{
    const SceneCam *c = &s->cam;
    double f = focal(w > 0 ? w : 1, h > 0 ? h : 1);
    double px = (sx - w / 2.0) / f, py = (sy - h / 2.0) / f;
    V3 o, d;
    if (c->persp) {
        o = vmake(0, 0, -c->dist);
        d = vunit(vmake(px, py, 1));
    } else {
        o = vmake(px * c->dist, py * c->dist, -c->dist - 100);
        d = vmake(0, 0, 1);
    }
    *origin = vadd(world_dir(c, o), c->target);
    *dir = world_dir(c, d);
}

void scene_orbit(Scene *s, double dx, double dy)
{
    s->cam.yaw += dx * 0.5;
    s->cam.pitch = fmax(-89, fmin(89, s->cam.pitch + dy * 0.5));
}

void scene_pan(Scene *s, double dx, double dy, int w, int h)
{
    double k = s->cam.dist / focal(w > 0 ? w : 1, h > 0 ? h : 1);
    V3 move = world_dir(&s->cam, vmake(dx * k, dy * k, 0));
    s->cam.target = vsub(s->cam.target, move);
}

void scene_zoom(Scene *s, double factor)
{
    if (factor > 0)
        s->cam.dist = fmax(1, fmin(200, s->cam.dist / factor));
}

static bool clip_2d(const Image *img, double *x0, double *y0, double *x1, double *y1)
{
    double dx = *x1 - *x0, dy = *y1 - *y0, t0 = 0, t1 = 1;
    double p[4] = {-dx, dx, -dy, dy};
    double q[4] = {*x0 + 2, img->w + 1 - *x0, *y0 + 2, img->h + 1 - *y0};
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0) {
            if (q[i] < 0)
                return false;
            continue;
        }
        double t = q[i] / p[i];
        if (p[i] < 0)
            t0 = fmax(t0, t);
        else
            t1 = fmin(t1, t);
    }
    if (!(t0 <= t1))
        return false;
    *x1 = *x0 + t1 * dx;
    *y1 = *y0 + t1 * dy;
    *x0 += t0 * dx;
    *y0 += t0 * dy;
    return true;
}

double sd_depth(const Scene *s, double view_depth)
{
    return s->cam.persp ? 1 / fmax(NEAR_PLANE, view_depth) : -view_depth;
}

void sd_line(Image *img, double ax, double ay, double bx, double by, int width, uint32_t color)
{
    sd_linez(img, NULL, ax, ay, 0, bx, by, 0, width, color);
}

void sd_linez(Image *img, const float *zbuf, double ax, double ay, double az, double bx, double by,
              double bz, int width, uint32_t color)
{
    double x0 = ax, y0 = ay, dx = bx - ax, dy = by - ay, len = dx * dx + dy * dy;
    if (!isfinite(ax + ay + bx + by) || !clip_2d(img, &ax, &ay, &bx, &by))
        return;
    double from = len > 0 ? ((ax - x0) * dx + (ay - y0) * dy) / len : 0;
    double to = len > 0 ? ((bx - x0) * dx + (by - y0) * dy) / len : 0;
    double za = az + (bz - az) * from, zb = az + (bz - az) * to;
    bool steep = fabs(by - ay) > fabs(bx - ax);
    int n = (int)(steep ? fabs(by - ay) : fabs(bx - ax)) + 1;
    double sx = (bx - ax) / n, sy = (by - ay) / n;
    for (int i = 0; i <= n; i++) {
        int x = (int)floor(ax + sx * i), y = (int)floor(ay + sy * i);
        float z = (float)(za + (zb - za) * i / n);
        for (int k = 0; k < width; k++) {
            int px = x + (steep ? k : 0), py = y + (steep ? 0 : k);
            if (px < 0 || py < 0 || px >= img->w || py >= img->h)
                continue;
            size_t at = (size_t)py * (size_t)img->w + (size_t)px;
            if (!zbuf || z >= zbuf[at])
                img->px[at] = color;
        }
    }
}

void sd_line3(const Scene *s, Image *img, V3 a, V3 b, int width, uint32_t color)
{
    sd_line3z(s, img, NULL, a, b, width, color);
}

void sd_line3z(const Scene *s, Image *img, const float *zbuf, V3 a, V3 b, int width,
               uint32_t color)
{
    V3 p = view_of(&s->cam, a), q = view_of(&s->cam, b);
    if (p.z < NEAR_PLANE && q.z < NEAR_PLANE)
        return;
    if (p.z < NEAR_PLANE)
        p = vadd(p, vmul(vsub(q, p), (NEAR_PLANE - p.z) / (q.z - p.z)));
    if (q.z < NEAR_PLANE)
        q = vadd(q, vmul(vsub(p, q), (NEAR_PLANE - q.z) / (p.z - q.z)));
    double ax, ay, bx, by;
    to_screen(&s->cam, img->w, img->h, p, &ax, &ay);
    to_screen(&s->cam, img->w, img->h, q, &bx, &by);
    sd_linez(img, zbuf, ax, ay, sd_depth(s, p.z), bx, by, sd_depth(s, q.z), width, color);
}

void sd_triangle(Image *img, float *zbuf, const double x[3], const double y[3], const double z[3],
                 uint32_t color)
{
    double area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (!(fabs(area) > 1e-9))
        return;
    double top = fmax(0, floor(fmin(y[0], fmin(y[1], y[2]))));
    double bottom = fmin(img->h - 1, ceil(fmax(y[0], fmax(y[1], y[2]))));
    double left = fmax(0, floor(fmin(x[0], fmin(x[1], x[2]))));
    double right = fmin(img->w - 1, ceil(fmax(x[0], fmax(x[1], x[2]))));
    if (!(top <= bottom) || !(left <= right))
        return;
    double a[3], b[3], c[3], za = 0, zb = 0, zc = 0;
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3, k = (i + 2) % 3;
        a[i] = (y[j] - y[k]) / area;
        b[i] = (x[k] - x[j]) / area;
        c[i] = (x[j] * y[k] - x[k] * y[j]) / area;
        za += a[i] * z[i];
        zb += b[i] * z[i];
        zc += c[i] * z[i];
    }
    for (int row = (int)top; row <= (int)bottom; row++) {
        double py = row + 0.5, from = left, to = right;
        for (int i = 0; i < 3; i++) {
            double rest = b[i] * py + c[i];
            if (a[i] > 0)
                from = fmax(from, ceil(-rest / a[i] - 0.5 - 1e-7));
            else if (a[i] < 0)
                to = fmin(to, floor(-rest / a[i] - 0.5 + 1e-7));
            else if (rest < 0)
                to = from - 1;
        }
        if (!(from <= to))
            continue;
        size_t at = (size_t)row * (size_t)img->w + (size_t)from;
        float depth = (float)(za * (from + 0.5) + zb * py + zc), step = (float)za;
        for (int col = (int)from; col <= (int)to; col++, at++, depth += step) {
            if (zbuf) {
                if (depth < zbuf[at])
                    continue;
                zbuf[at] = depth;
            }
            img->px[at] = color;
        }
    }
}
