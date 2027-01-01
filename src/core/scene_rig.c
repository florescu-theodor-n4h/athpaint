/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "draw.h"
#include "scene_draw.h"

#include <stdio.h>

static double pixels_per_unit(const Scene *s, const Image *img, V3 at, double *x, double *y)
{
    double depth;
    scene_project(s, img->w, img->h, at, x, y, &depth);
    if (!isfinite(depth))
        return 0;
    double f = 1.2 * (img->w < img->h ? img->w : img->h);
    return f / (s->cam.persp ? depth : s->cam.dist) / SCENE_UNIT;
}

static void disc(Image *img, double cx, double cy, double r, uint32_t color)
{
    if (!(cx > -r && cy > -r && cx < img->w + r && cy < img->h + r))
        return;
    for (int dy = (int)-r; dy <= (int)r; dy++) {
        int half = (int)sqrt(fmax(0, r * r - dy * dy));
        img_fill_rect(img, (Rect){(int)cx - half, (int)cy + dy, half * 2 + 1, 1}, color);
    }
}

static void digit(Image *img, double x, double y, int key, uint32_t color)
{
    if (!(x > -20 && y > -20 && x < img->w && y < img->h))
        return;
    char text[2] = {(char)('0' + key), 0};
    draw_text(img, (int)x, (int)y, text, 1, color);
}

static void triangle(Image *img, double ax, double ay, double bx, double by, double cx, double cy,
                     uint32_t color)
{
    double x[3] = {ax, bx, cx}, y[3] = {ay, by, cy}, z[3] = {0, 0, 0};
    sd_triangle(img, NULL, x, y, z, color);
}

static void thruster(Scene *s, Image *img, const SceneLink *l, bool selected)
{
    double x1, y1, x2, y2;
    double k = pixels_per_unit(s, img, scene_node_pos(s, l->a), &x1, &y1);
    double k2 = pixels_per_unit(s, img, scene_node_pos(s, l->b), &x2, &y2);
    if (!(k > 0) || !(k2 > 0))
        return;
    double len = hypot(x2 - x1, y2 - y1);
    double c = len > 0 ? (x2 - x1) / len : 0, n = len > 0 ? (y2 - y1) / len : -1;
    sd_line(img, x1, y1, x2, y2, 1, selected ? 0xffffaa00u : 0xffaa8800u);
    if (s->running && (s->held >> l->key & 1)) {
        uint32_t r = (uint32_t)s->clock * 2654435761u + (uint32_t)l->a;
        for (int i = 0; i < 8; i++) {
            r = r * 1103515245u + 12345u;
            double d = 20.0 * (r >> 16 & 1023) / 1024 + 6;
            uint32_t color = d < 10 ? 0xff0000aau : d < 16 ? 0xff5555ffu : 0xffffff55u;
            for (int side = -1; side <= 1; side += 2) {
                double ex = x1 - k * (d * c - side * 0.5 * d * n);
                double ey = y1 - k * (d * n + side * 0.5 * d * c);
                sd_line(img, x1 - 3 * k * c, y1 - 3 * k * n, ex, ey, 1, color);
                sd_line(img, x1 - 2 * d * k * c, y1 - 2 * d * k * n, ex, ey, 1, color);
            }
        }
    }
    double px = -n * 5 * k, py = c * 5 * k, tx = x1 + c * 9 * k, ty = y1 + n * 9 * k;
    triangle(img, tx, ty, x1 + px, y1 + py, x1 - px, y1 - py, 0xffffff55u);
    sd_line(img, x1 - px, y1 - py, x1 + px, y1 + py, 2, 0xffaa5500u);
    if (k > 0.5)
        digit(img, (x1 * 7 + x2) / 8, (y1 * 7 + y2) / 8, l->key, 0xffaa8800u);
}

static void rocket(Scene *s, Image *img, const SceneRocket *r, bool selected)
{
    double x1, y1, x2, y2;
    V3 a = scene_node_pos(s, r->bottom), b = scene_node_pos(s, r->top);
    double k = pixels_per_unit(s, img, a, &x1, &y1);
    double k2 = pixels_per_unit(s, img, b, &x2, &y2);
    if (!(k > 0) || !(k2 > 0))
        return;
    double len = hypot(x2 - x1, y2 - y1);
    double c = len > 0 ? (x2 - x1) / len : 0, n = len > 0 ? (y2 - y1) / len : -1;
    double px = -n * k, py = c * k;
    V3 thrust = scene_rocket_thrust(s, r, s->rig.node[r->bottom].p, s->rig.node[r->top].p);
    if (vlen(thrust) > 0) {
        double nx, ny;
        pixels_per_unit(s, img, vsub(a, vmul(vunit(thrust), 14 / SCENE_UNIT)), &nx, &ny);
        for (int i = 0; i < 6; i++) {
            uint32_t color = (i ^ (int)(s->clock / 10)) & 1 ? 0xffffff55u : 0xffcc2222u;
            sd_line(img, x1 + i * px, y1 + i * py, nx, ny, 1, color);
            sd_line(img, x1 - i * px, y1 - i * py, nx, ny, 1, color);
        }
    }
    uint32_t body = selected ? 0xffffaa00u : 0xffccccd4u;
    double mx = x1 + (x2 - x1) * 0.85, my = y1 + (y2 - y1) * 0.85;
    double tip_x = x2 + c * 6 * k, tip_y = y2 + n * 6 * k;
    for (int side = -1; side <= 1; side += 2)
        triangle(img, x1 + side * 12 * px, y1 + side * 12 * py, x1 + side * 6 * px,
                 y1 + side * 6 * py, x1 + c * 14 * k + side * 6 * px,
                 y1 + n * 14 * k + side * 6 * py, 0xffcc2222u);
    triangle(img, x1 + 6 * px, y1 + 6 * py, x1 - 6 * px, y1 - 6 * py, mx - 6 * px, my - 6 * py,
             body);
    triangle(img, x1 + 6 * px, y1 + 6 * py, mx - 6 * px, my - 6 * py, mx + 6 * px, my + 6 * py,
             body);
    triangle(img, mx + 6 * px, my + 6 * py, mx - 6 * px, my - 6 * py, tip_x, tip_y, 0xffcc2222u);
    disc(img, (x1 + x2 * 2) / 3, (y1 + y2 * 2) / 3, fmax(1, 3 * k), 0xff3366ccu);
    if (r->tank > 0) {
        int full = (int)fmin(30, fmax(8, 24 * k));
        int x = (int)fmax(-100, fmin(img->w + 100, x1)), y = (int)fmax(-100, fmin(img->h + 100, y1));
        img_fill_rect(img, (Rect){x - full / 2, y + 6, full, 3}, 0xff555555u);
        img_fill_rect(img, (Rect){x - full / 2, y + 6, (int)(full * r->fuel / r->tank), 3},
                      0xff33cc33u);
    }
    if (r->guided && r->target >= 0 && r->target < s->nobjects) {
        double tx, ty;
        if (pixels_per_unit(s, img, s->object[r->target].pos, &tx, &ty) > 0)
            for (int i = 0; i < 32; i++) {
                double u = 2 * SCENE_PI * i / 32, v = 2 * SCENE_PI * (i + 1) / 32;
                sd_line(img, tx + 8 * cos(u), ty + 8 * sin(u), tx + 8 * cos(v), ty + 8 * sin(v), 1,
                        0xffcc2222u);
            }
    }
}

void scene_render_rig(Scene *s, Image *img)
{
    static const uint32_t greys[4] = {0xffffffffu, 0xffaaaaaau, 0xff555555u, 0xff222222u};
    for (int i = 0; i < s->nsmoke; i++) {
        double x, y;
        if (pixels_per_unit(s, img, s->smoke[i], &x, &y) > 0 && x >= 0 && y >= 0 && x < img->w &&
            y < img->h)
            img_fill_rect(img, (Rect){(int)x, (int)y, 2, 2}, greys[i & 3]);
    }
    for (int i = 0; i < s->rig.nlinks; i++) {
        const SceneLink *l = &s->rig.link[i];
        bool selected = s->sel == SEL_LINK && s->sel_index == i;
        if (l->type == LINK_THRUSTER) {
            thruster(s, img, l, selected);
        } else if (l->type != LINK_ROCKET) {
            V3 a = scene_node_pos(s, l->a), b = scene_node_pos(s, l->b);
            uint32_t color = selected                ? 0xffffaa00u
                             : l->type == LINK_STRUT ? 0xff33cccccu
                                                     : 0xff00aaaau;
            sd_line3(s, img, a, b, l->type == LINK_STRUT ? 3 : 2, color);
            double x, y;
            if (l->type == LINK_CONNECTOR &&
                pixels_per_unit(s, img, vmul(vadd(vmul(a, 7), b), 0.125), &x, &y) > 0.5)
                digit(img, x, y, l->key, 0xff00aaaau);
        }
    }
    for (int i = 0; i < s->rig.nnodes; i++) {
        bool selected = s->sel == SEL_NODE && s->sel_index == i;
        if (s->rig.node[i].rocket && !selected)
            continue;
        double x, y;
        double k = pixels_per_unit(s, img, scene_node_pos(s, i), &x, &y);
        if (!(k > 0))
            continue;
        double r = fmax(3, fmin(40, SCENE_RADIUS * k));
        disc(img, x, y, r, selected ? 0xffffaa00u : 0xff333333u);
        disc(img, x, y, r - 1.5, i == 0 ? 0xffcc4444u : 0xffaaaaaau);
        if (s->rig.node[i].fixed)
            img_fill_rect(img, (Rect){(int)x - 3, (int)y - 3, 7, 7}, 0xff000000u);
    }
    for (int i = 0; i < s->rig.nrockets; i++)
        rocket(s, img, &s->rig.rocket[i],
               (s->sel == SEL_ROCKET && s->sel_index == i));
    if (s->down && s->link_from >= 0 && s->link_from < s->rig.nnodes) {
        double x, y;
        if (pixels_per_unit(s, img, scene_node_pos(s, s->link_from), &x, &y) > 0)
            sd_line(img, x, y, s->last_x, s->last_y, 1, 0xffffaa00u);
    }
    if (s->tool == STOOL_THRUSTER || s->tool == STOOL_CONNECTOR)
        digit(img, 8, 8, s->action_key, s->tool == STOOL_THRUSTER ? 0xffaa8800u : 0xff00aaaau);
}
