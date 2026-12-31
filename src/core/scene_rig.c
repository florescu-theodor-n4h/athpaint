/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "draw.h"
#include "scene_draw.h"

#include <stdio.h>

typedef struct {
    double x, y, k, d;
} Spot;

static Spot spot(const Scene *s, const Image *img, V3 at)
{
    Spot p = {0, 0, 0, 0};
    scene_project(s, img->w, img->h, at, &p.x, &p.y, &p.d);
    if (isfinite(p.d)) {
        double f = 1.2 * (img->w < img->h ? img->w : img->h);
        p.k = f / (s->cam.persp ? p.d : s->cam.dist) / SCENE_UNIT;
    }
    return p;
}

static void disc(Scene *s, Image *img, double cx, double cy, double r, double z, uint32_t color)
{
    if (!(cx > -r && cy > -r && cx < img->w + r && cy < img->h + r))
        return;
    for (int dy = (int)-r; dy <= (int)r; dy++) {
        double half = (int)sqrt(fmax(0, r * r - dy * dy));
        sd_linez(img, s->zbuf, (int)cx - half, (int)cy + dy, z, (int)cx + half, (int)cy + dy, z, 1,
                 color);
    }
}

static void ring(Image *img, double cx, double cy, double r, uint32_t color)
{
    for (int i = 0; i < 24; i++) {
        double u = 2 * SCENE_PI * i / 24, v = 2 * SCENE_PI * (i + 1) / 24;
        sd_line(img, cx + r * cos(u), cy + r * sin(u), cx + r * cos(v), cy + r * sin(v), 2, color);
    }
}

static void digit(Image *img, double x, double y, int key, uint32_t color)
{
    if (!(x > -20 && y > -20 && x < img->w && y < img->h))
        return;
    char text[2] = {(char)('0' + key), 0};
    draw_text(img, (int)x, (int)y, text, 1, color);
}

static void triangle(Scene *s, Image *img, double ax, double ay, double az, double bx, double by,
                     double bz, double cx, double cy, double cz, uint32_t color)
{
    double x[3] = {ax, bx, cx}, y[3] = {ay, by, cy}, z[3] = {az, bz, cz};
    sd_triangle(img, s->zbuf, x, y, z, color);
}

static void thruster(Scene *s, Image *img, const SceneLink *l, bool selected)
{
    Spot a = spot(s, img, scene_node_pos(s, l->a)), b = spot(s, img, scene_node_pos(s, l->b));
    if (!(a.k > 0) || !(b.k > 0))
        return;
    double len = hypot(b.x - a.x, b.y - a.y), k = a.k, x1 = a.x, y1 = a.y;
    double c = len > 0 ? (b.x - x1) / len : 0, n = len > 0 ? (b.y - y1) / len : -1;
    double za = sd_depth(s, a.d - 0.2), zb = sd_depth(s, b.d - 0.2);
    sd_linez(img, s->zbuf, x1, y1, za, b.x, b.y, zb, 1, selected ? 0xffffaa00u : 0xffaa8800u);
    if (s->running && (s->held >> l->key & 1)) {
        uint32_t r = (uint32_t)s->clock * 2654435761u + (uint32_t)l->a;
        for (int i = 0; i < 8; i++) {
            r = r * 1103515245u + 12345u;
            double d = 20.0 * (r >> 16 & 1023) / 1024 + 6;
            uint32_t color = d < 10 ? 0xff0000aau : d < 16 ? 0xff5555ffu : 0xffffff55u;
            for (int side = -1; side <= 1; side += 2) {
                double ex = x1 - k * (d * c - side * 0.5 * d * n);
                double ey = y1 - k * (d * n + side * 0.5 * d * c);
                sd_linez(img, s->zbuf, x1 - 3 * k * c, y1 - 3 * k * n, za, ex, ey, za, 1, color);
                sd_linez(img, s->zbuf, x1 - 2 * d * k * c, y1 - 2 * d * k * n, za, ex, ey, za, 1,
                         color);
            }
        }
    }
    double px = -n * 5 * k, py = c * 5 * k, tx = x1 + c * 9 * k, ty = y1 + n * 9 * k;
    triangle(s, img, tx, ty, za, x1 + px, y1 + py, za, x1 - px, y1 - py, za, 0xffffff55u);
    sd_linez(img, s->zbuf, x1 - px, y1 - py, za, x1 + px, y1 + py, za, 2, 0xffaa5500u);
    if (k > 0.5)
        digit(img, (x1 * 7 + b.x) / 8, (y1 * 7 + b.y) / 8, l->key, 0xffaa8800u);
}

static void flame(Scene *s, Image *img, const SceneRocket *r, V3 a, Spot base, double px,
                  double py, double z)
{
    V3 thrust = scene_rocket_thrust(s, r, s->rig.node[r->bottom].p, s->rig.node[r->top].p);
    if (!(vlen(thrust) > 0))
        return;
    Spot nozzle = spot(s, img, vsub(a, vmul(vunit(thrust), 14 / SCENE_UNIT)));
    if (!(nozzle.k > 0))
        return;
    double zn = sd_depth(s, nozzle.d - 0.12);
    for (int i = 0; i < 6; i++) {
        uint32_t color = (i ^ (int)(s->clock / 10)) & 1 ? 0xffffff55u : 0xffcc2222u;
        sd_linez(img, s->zbuf, base.x + i * px, base.y + i * py, z, nozzle.x, nozzle.y, zn, 1,
                 color);
        sd_linez(img, s->zbuf, base.x - i * px, base.y - i * py, z, nozzle.x, nozzle.y, zn, 1,
                 color);
    }
}

static void rocket(Scene *s, Image *img, const SceneRocket *r, bool selected)
{
    V3 a = scene_node_pos(s, r->bottom);
    Spot base = spot(s, img, a), head = spot(s, img, scene_node_pos(s, r->top));
    if (!(base.k > 0) || !(head.k > 0))
        return;
    double x1 = base.x, y1 = base.y, x2 = head.x, y2 = head.y, k = base.k;
    double len = hypot(x2 - x1, y2 - y1);
    double c = len > 0 ? (x2 - x1) / len : 0, n = len > 0 ? (y2 - y1) / len : -1;
    double px = -n * k, py = c * k;
    double z1 = sd_depth(s, base.d - 0.12), z2 = sd_depth(s, head.d - 0.12);
    double zm = z1 + (z2 - z1) * 0.85;
    flame(s, img, r, a, base, px, py, z1);
    uint32_t body = selected ? 0xffffaa00u : 0xffccccd4u;
    double mx = x1 + (x2 - x1) * 0.85, my = y1 + (y2 - y1) * 0.85;
    double tip_x = x2 + c * 6 * k, tip_y = y2 + n * 6 * k;
    for (int side = -1; side <= 1; side += 2)
        triangle(s, img, x1 + side * 12 * px, y1 + side * 12 * py, z1, x1 + side * 6 * px,
                 y1 + side * 6 * py, z1, x1 + c * 14 * k + side * 6 * px,
                 y1 + n * 14 * k + side * 6 * py, z1, 0xffcc2222u);
    triangle(s, img, x1 + 6 * px, y1 + 6 * py, z1, x1 - 6 * px, y1 - 6 * py, z1, mx - 6 * px,
             my - 6 * py, zm, body);
    triangle(s, img, x1 + 6 * px, y1 + 6 * py, z1, mx - 6 * px, my - 6 * py, zm, mx + 6 * px,
             my + 6 * py, zm, body);
    triangle(s, img, mx + 6 * px, my + 6 * py, zm, mx - 6 * px, my - 6 * py, zm, tip_x, tip_y, z2,
             0xffcc2222u);
    double window = z1 + (z2 - z1) * 2 / 3;
    disc(s, img, (x1 + x2 * 2) / 3, (y1 + y2 * 2) / 3, fmax(1, 3 * k),
         s->cam.persp ? window * 1.004 : window + 0.02, 0xff3366ccu);
    if (r->tank > 0) {
        int full = (int)fmin(30, fmax(8, 24 * k));
        int x = (int)fmax(-100, fmin(img->w + 100, x1)), y = (int)fmax(-100, fmin(img->h + 100, y1));
        img_fill_rect(img, (Rect){x - full / 2, y + 6, full, 3}, 0xff555555u);
        img_fill_rect(img, (Rect){x - full / 2, y + 6, (int)(full * r->fuel / r->tank), 3},
                      0xff33cc33u);
    }
    if (r->guided && r->target >= 0 && r->target < s->nobjects) {
        Spot aim = spot(s, img, s->object[r->target].pos);
        if (aim.k > 0)
            ring(img, aim.x, aim.y, 8, 0xffcc2222u);
    }
}

static void marker(Scene *s, Image *img, SceneSelKind kind, int index, uint32_t color)
{
    if (kind == SEL_OBJECT && index >= 0 && index < s->nobjects) {
        sd_bounds(s, img, &s->object[index], color);
    } else if (kind == SEL_NODE && index >= 0 && index < s->rig.nnodes) {
        Spot p = spot(s, img, scene_node_pos(s, index));
        if (p.k > 0)
            ring(img, p.x, p.y, fmax(6, fmin(44, SCENE_RADIUS * p.k)) + 4, color);
    } else if (kind == SEL_ROCKET && index >= 0 && index < s->rig.nrockets) {
        const SceneRocket *r = &s->rig.rocket[index];
        V3 mid = vmul(vadd(scene_node_pos(s, r->bottom), scene_node_pos(s, r->top)), 0.5);
        Spot p = spot(s, img, mid);
        if (p.k > 0)
            ring(img, p.x, p.y, fmax(14, fmin(200, 30 * p.k)), color);
    } else if (kind == SEL_LINK && index >= 0 && index < s->rig.nlinks) {
        const SceneLink *l = &s->rig.link[index];
        sd_line3(s, img, scene_node_pos(s, l->a), scene_node_pos(s, l->b), 2, color);
    }
}

static void draw_link(Scene *s, Image *img, const SceneLink *l, bool selected)
{
    V3 a = scene_node_pos(s, l->a), b = scene_node_pos(s, l->b);
    uint32_t color = selected                ? 0xffffaa00u
                     : l->type == LINK_STRUT ? 0xff33ccccu
                                             : 0xff00aaaau;
    sd_line3z(s, img, s->zbuf, a, b, l->type == LINK_STRUT ? 3 : 2, color);
    Spot p = spot(s, img, vmul(vadd(vmul(a, 7), b), 0.125));
    if (l->type == LINK_CONNECTOR && p.k > 0.5)
        digit(img, p.x, p.y, l->key, 0xff00aaaau);
}

static void draw_node(Scene *s, Image *img, int i)
{
    const SceneNode *node = &s->rig.node[i];
    bool selected = s->sel == SEL_NODE && s->sel_index == i;
    if (node->rocket && !selected)
        return;
    Spot p = spot(s, img, scene_node_pos(s, i));
    if (!(p.k > 0))
        return;
    if (node->body) {
        ring(img, p.x, p.y, 4, 0xffffff55u);
    } else {
        double r = fmax(3, fmin(40, SCENE_RADIUS * p.k));
        double z = sd_depth(s, p.d - SCENE_RADIUS / SCENE_UNIT);
        disc(s, img, p.x, p.y, r, z, selected ? 0xffffaa00u : 0xff333333u);
        disc(s, img, p.x, p.y, r - 1.5, z, i == 0 ? 0xffcc4444u : 0xffaaaaaau);
    }
    if (node->fixed)
        img_fill_rect(img, (Rect){(int)p.x - 3, (int)p.y - 3, 7, 7}, 0xff000000u);
}

void scene_render_rig(Scene *s, Image *img)
{
    static const uint32_t greys[4] = {0xffffffffu, 0xffaaaaaau, 0xff555555u, 0xff222222u};
    for (int i = 0; i < s->nsmoke; i++) {
        Spot p = spot(s, img, s->smoke[i]);
        if (!(p.k > 0 && p.x >= 0 && p.y >= 0 && p.x < img->w && p.y < img->h))
            continue;
        double z = sd_depth(s, p.d);
        sd_linez(img, s->zbuf, p.x, p.y, z, p.x + 1, p.y, z, 2, greys[i & 3]);
    }
    for (int i = 0; i < s->rig.nlinks; i++) {
        const SceneLink *l = &s->rig.link[i];
        bool selected = s->sel == SEL_LINK && s->sel_index == i;
        if (l->type == LINK_THRUSTER)
            thruster(s, img, l, selected);
        else if (l->type != LINK_ROCKET)
            draw_link(s, img, l, selected);
    }
    for (int i = 0; i < s->rig.nnodes; i++)
        draw_node(s, img, i);
    for (int i = 0; i < s->rig.nrockets; i++)
        rocket(s, img, &s->rig.rocket[i], s->sel == SEL_ROCKET && s->sel_index == i);
    marker(s, img, s->hover_kind, s->hover_index, 0xff55ffffu);
    if (s->from_kind != SEL_NONE) {
        marker(s, img, s->from_kind, s->from_index, 0xffff55ffu);
        V3 from = vmake(0, 0, 0);
        if (s->from_kind == SEL_OBJECT && s->from_index < s->nobjects)
            from = s->object[s->from_index].pos;
        else if (s->from_kind == SEL_NODE)
            from = scene_node_pos(s, s->from_index);
        else if (s->from_kind == SEL_ROCKET && s->from_index < s->rig.nrockets)
            from = scene_node_pos(s, s->rig.rocket[s->from_index].bottom);
        Spot p = spot(s, img, from);
        if (p.k > 0)
            sd_line(img, p.x, p.y, s->last_x, s->last_y, 2, 0xffff55ffu);
    }
    if (s->tool == STOOL_THRUSTER || s->tool == STOOL_CONNECTOR)
        digit(img, 8, 8, s->action_key, s->tool == STOOL_THRUSTER ? 0xffaa8800u : 0xff00aaaau);
}
