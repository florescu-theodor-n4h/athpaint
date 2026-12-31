/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "accel.h"
#include "draw.h"
#include "scene_draw.h"

#include <stdlib.h>

static bool reserve(Scene *s, Image *dst)
{
    size_t pixels = (size_t)dst->w * (size_t)dst->h;
    if (pixels > s->zcap) {
        float *z = realloc(s->zbuf, pixels * sizeof *z);
        if (!z)
            return false;
        s->zbuf = z;
        s->zcap = pixels;
    }
    int need = 0;
    for (int i = 0; i < s->nobjects; i++)
        need = s->object[i].mesh->nv > need ? s->object[i].mesh->nv : need;
    if (need > s->projcap) {
        double *p = realloc(s->proj, (size_t)need * 3 * sizeof *p);
        if (!p)
            return false;
        s->proj = p;
        s->projcap = need;
    }
    return true;
}

static uint32_t shade(uint32_t c, double k)
{
    uint32_t out = 0xff000000u;
    for (int sh = 16; sh >= 0; sh -= 8)
        out |= (uint32_t)((double)(c >> sh & 255) * fmin(1, fmax(0, k))) << sh;
    return out;
}

static void clear_depth(Scene *s, Image *dst)
{
    if (s->rig.nnodes || s->nsmoke) {
        size_t n = (size_t)dst->w * (size_t)dst->h;
        for (size_t i = 0; i < n; i++)
            s->zbuf[i] = -INFINITY;
        return;
    }
    double x0 = dst->w, y0 = dst->h, x1 = -1, y1 = -1;
    for (int i = 0; i < s->nobjects; i++) {
        const SceneObject *o = &s->object[i];
        for (int v = 0; v < o->mesh->nv; v++) {
            double x, y, d;
            scene_project(s, dst->w, dst->h, o->world[v], &x, &y, &d);
            if (!isfinite(d))
                continue;
            x0 = fmin(x0, x);
            y0 = fmin(y0, y);
            x1 = fmax(x1, x);
            y1 = fmax(y1, y);
        }
    }
    x0 = fmax(0, floor(x0));
    y0 = fmax(0, floor(y0));
    x1 = fmin(dst->w - 1, ceil(x1));
    y1 = fmin(dst->h - 1, ceil(y1));
    if (!(x0 <= x1) || !(y0 <= y1))
        return;
    for (int y = (int)y0; y <= (int)y1; y++)
        for (int x = (int)x0; x <= (int)x1; x++)
            s->zbuf[(size_t)y * (size_t)dst->w + (size_t)x] = -INFINITY;
}

typedef struct {
    float *xyz;
    uint32_t *colors;
    int count, cap;
} Batch;

static Batch batch;

static bool batch_add(const double x[3], const double y[3], const double z[3], uint32_t color)
{
    if (batch.count == batch.cap) {
        int cap = batch.cap ? batch.cap * 2 : 1024;
        float *xyz = realloc(batch.xyz, (size_t)cap * 9 * sizeof *xyz);
        if (xyz)
            batch.xyz = xyz;
        uint32_t *colors = realloc(batch.colors, (size_t)cap * sizeof *colors);
        if (colors)
            batch.colors = colors;
        if (!xyz || !colors)
            return false;
        batch.cap = cap;
    }
    float *out = batch.xyz + (size_t)batch.count * 9;
    for (int k = 0; k < 3; k++) {
        out[k * 3] = (float)x[k];
        out[k * 3 + 1] = (float)y[k];
        out[k * 3 + 2] = (float)z[k];
    }
    batch.colors[batch.count++] = color;
    return true;
}

static bool draw_object(Scene *s, Image *dst, const SceneObject *o, V3 light, bool collect)
{
    const Mesh *m = o->mesh;
    double *p = s->proj;
    for (int v = 0; v < m->nv; v++) {
        double d;
        scene_project(s, dst->w, dst->h, o->world[v], &p[v * 3], &p[v * 3 + 1], &d);
        p[v * 3 + 2] = !isfinite(d) ? NAN : s->cam.persp ? 1 / d : -d;
    }
    V3 eye, forward;
    scene_ray(s, dst->w, dst->h, dst->w / 2.0, dst->h / 2.0, &eye, &forward);
    for (int f = 0; f < m->nf; f++) {
        const int *v = m->f[f].v;
        double x[3], y[3], z[3];
        for (int k = 0; k < 3; k++) {
            x[k] = p[v[k] * 3];
            y[k] = p[v[k] * 3 + 1];
            z[k] = p[v[k] * 3 + 2];
        }
        if (isnan(z[0] + z[1] + z[2]))
            continue;
        V3 a = o->world[v[0]];
        V3 n = vunit(vcross(vsub(o->world[v[1]], a), vsub(o->world[v[2]], a)));
        if (vdot(n, s->cam.persp ? vsub(a, eye) : forward) > 0)
            n = vmul(n, -1);
        uint32_t color = shade(o->color, 0.35 + 0.65 * fmax(0, vdot(n, light)));
        if (!collect)
            sd_triangle(dst, s->zbuf, x, y, z, color);
        else if (!batch_add(x, y, z, color))
            return false;
    }
    return true;
}

static void draw_objects(Scene *s, Image *dst, V3 light)
{
    if (accel_active() && s->nobjects) {
        batch.count = 0;
        bool ok = true;
        for (int i = 0; ok && i < s->nobjects; i++)
            ok = draw_object(s, dst, &s->object[i], light, true);
        float *depth = s->rig.nnodes || s->nsmoke ? s->zbuf : NULL;
        if (ok && accel_triangles(dst, depth, batch.xyz, batch.colors, batch.count))
            return;
    }
    for (int i = 0; i < s->nobjects; i++)
        draw_object(s, dst, &s->object[i], light, false);
}

static void draw_floor(const Scene *s, Image *dst)
{
    for (int i = -10; i <= 10; i++) {
        sd_line3(s, dst, vmake(i, 0, -10), vmake(i, 0, 10), 1, 0xff9999aau);
        sd_line3(s, dst, vmake(-10, 0, i), vmake(10, 0, i), 1, 0xff9999aau);
    }
    sd_line3(s, dst, vmake(0, 0, 0), vmake(3, 0, 0), 2, 0xffcc3333u);
    sd_line3(s, dst, vmake(0, 0, 0), vmake(0, 3, 0), 2, 0xff33aa33u);
    sd_line3(s, dst, vmake(0, 0, 0), vmake(0, 0, 3), 2, 0xff3333ccu);
}

static void draw_sky(Image *dst)
{
    img_clear(dst, 0xff000000u);
    uint32_t r = 12345;
    int stars = (int)((size_t)dst->w * (size_t)dst->h / 2000);
    for (int i = 0; i < stars; i++) {
        r = r * 1103515245u + 12345u;
        int x = (int)((r >> 8) % (uint32_t)dst->w);
        r = r * 1103515245u + 12345u;
        int y = (int)((r >> 8) % (uint32_t)dst->h);
        img_set(dst, x, y, 0xffffffffu);
    }
}

void sd_bounds(const Scene *s, Image *dst, const SceneObject *o, uint32_t color)
{
    V3 lo = o->world[0], hi = o->world[0];
    for (int i = 1; i < o->mesh->nv; i++) {
        V3 p = o->world[i];
        lo = vmake(fmin(lo.x, p.x), fmin(lo.y, p.y), fmin(lo.z, p.z));
        hi = vmake(fmax(hi.x, p.x), fmax(hi.y, p.y), fmax(hi.z, p.z));
    }
    for (int corner = 0; corner < 8; corner++)
        for (int axis = 1; axis <= 4; axis *= 2) {
            if (corner & axis)
                continue;
            int to = corner | axis;
            sd_line3(s, dst, vmake(corner & 1 ? hi.x : lo.x, corner & 2 ? hi.y : lo.y,
                                   corner & 4 ? hi.z : lo.z),
                     vmake(to & 1 ? hi.x : lo.x, to & 2 ? hi.y : lo.y, to & 4 ? hi.z : lo.z), 2,
                     color);
        }
}

void scene_render(Scene *s, Image *dst)
{
    if (!dst || dst->w < 1 || dst->h < 1)
        return;
    bool space = s->running && !s->gravity;
    if ((s->follow || space) && s->rig.nnodes)
        s->cam.target = scene_node_pos(s, 0);
    if (space) {
        draw_sky(dst);
    } else {
        img_clear(dst, 0);
        if (s->grid)
            draw_floor(s, dst);
    }
    if (!reserve(s, dst))
        return;
    V3 eye, forward;
    scene_ray(s, dst->w, dst->h, dst->w / 2.0, dst->h / 2.0, &eye, &forward);
    V3 light = vunit(vsub(vmake(0.3, 0.8, 0.2), forward));
    clear_depth(s, dst);
    draw_objects(s, dst, light);
    if (s->sel == SEL_OBJECT)
        sd_bounds(s, dst, &s->object[s->sel_index], 0xffffaa00u);
    scene_render_rig(s, dst);
}
