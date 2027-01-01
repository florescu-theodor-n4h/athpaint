/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "view.h"
#include "help.h"
#include "pick.h"
#include "zoom.h"
#include "scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define MARGIN 32
#define GRIP 8
#define EDGE_RIGHT 1
#define EDGE_BOTTOM 2

typedef enum { DRAG_NONE, DRAG_PAN, DRAG_HSCROLL, DRAG_VSCROLL, DRAG_TOOL, DRAG_RESIZE } DragKind;

static struct {
    const App *app;
    DragKind kind;
    int x, y;
    int edge, w, h;
} drag;

static int ruler_size(const App *app)
{
    return app->rulers ? RULER_SIZE : 0;
}

static void extent(const App *app, double *w, double *h, double *vw, double *vh)
{
    *w = (double)app->doc.w * app->zoom + MARGIN;
    *h = (double)app->doc.h * app->zoom + MARGIN;
    *vw = app->view_w - ruler_size(app) - SCROLL_SIZE;
    *vh = app->view_h - ruler_size(app) - SCROLL_SIZE;
}

void view_clamp(App *app)
{
    double w, h, vw, vh;
    extent(app, &w, &h, &vw, &vh);
    double mx = w - vw > 0 ? w - vw : 0, my = h - vh > 0 ? h - vh : 0;
    if (app->scroll_x > mx) {
        app->scroll_x = mx;
        app->vel_x = 0;
    }
    if (app->scroll_y > my) {
        app->scroll_y = my;
        app->vel_y = 0;
    }
    if (app->scroll_x < 0)
        app->scroll_x = app->vel_x = 0;
    if (app->scroll_y < 0)
        app->scroll_y = app->vel_y = 0;
}

void view_resize(App *app, int w, int h)
{
    app->view_w = w;
    app->view_h = h;
    view_clamp(app);
}

void view_to_image(const App *app, int vx, int vy, int *ix, int *iy)
{
    int r = ruler_size(app);
    *ix = (int)floor((vx - r + floor(app->scroll_x)) / app->zoom);
    *iy = (int)floor((vy - r + floor(app->scroll_y)) / app->zoom);
}

static int scaled(const App *app, int v)
{
    return (int)ceil(v * app->zoom - 1e-9);
}

void view_from_image(const App *app, int ix, int iy, int *vx, int *vy)
{
    int r = ruler_size(app);
    *vx = scaled(app, ix) - (int)floor(app->scroll_x) + r;
    *vy = scaled(app, iy) - (int)floor(app->scroll_y) + r;
}

static int edge_at(const App *app, int vx, int vy)
{
    int r = ruler_size(app), ox, oy;
    if (app->tool == TOOL_PAN || app->tool == TOOL_MESH || vx < r || vy < r ||
        vx >= app->view_w - SCROLL_SIZE || vy >= app->view_h - SCROLL_SIZE)
        return 0;
    view_from_image(app, 0, 0, &ox, &oy);
    int x1 = ox + scaled(app, app->doc.w), y1 = oy + scaled(app, app->doc.h);
    int edge = 0;
    if (vx >= x1 && vx < x1 + GRIP && vy >= oy && vy < y1 + GRIP)
        edge |= EDGE_RIGHT;
    if (vy >= y1 && vy < y1 + GRIP && vx >= ox && vx < x1 + GRIP)
        edge |= EDGE_BOTTOM;
    return edge;
}

static void grip(Image *out, int x, int y)
{
    img_fill_rect(out, (Rect){x, y, 6, 6}, 0xff0000aa);
    img_fill_rect(out, (Rect){x + 1, y + 1, 4, 4}, 0xffffff55);
}

CursorKind view_cursor(App *app, int vx, int vy)
{
    if (app->dialog.active)
        return CUR_ARROW;
    if (app->shot)
        return CUR_CROSS;
    if (app->help)
        return help_clickable(app, vx, vy) ? CUR_PICK : CUR_ARROW;
    int edge = drag.app == app && drag.kind == DRAG_RESIZE ? drag.edge : edge_at(app, vx, vy);
    if (edge)
        return edge == EDGE_RIGHT ? CUR_RESIZE_H
               : edge == EDGE_BOTTOM ? CUR_RESIZE_V
                                     : CUR_RESIZE_D;
    int r = ruler_size(app);
    if (vx < r || vy < r || vx >= app->view_w - SCROLL_SIZE || vy >= app->view_h - SCROLL_SIZE)
        return CUR_ARROW;
    if ((app->tool == TOOL_SELECT || app->tool == TOOL_FREESELECT) && app->sel.active) {
        int ix, iy;
        view_to_image(app, vx, vy, &ix, &iy);
        int at = app->size_edges ? app->size_edges : app_sel_edges(app, ix, iy);
        if (at)
            return at & (SEL_TOP | SEL_BOTTOM)
                       ? at & (SEL_LEFT | SEL_RIGHT) ? CUR_RESIZE_D : CUR_RESIZE_V
                       : CUR_RESIZE_H;
    }
    return cursor_for_tool(app->tool);
}

static void ants(Image *out, Rect r)
{
    for (int i = 0; i < r.w; i++) {
        uint32_t c = (i / 4) % 2 ? 0xffffffff : 0xff0000aa;
        img_set(out, r.x + i, r.y, c);
        img_set(out, r.x + i, r.y + r.h - 1, c);
    }
    for (int i = 0; i < r.h; i++) {
        uint32_t c = (i / 4) % 2 ? 0xffffffff : 0xff0000aa;
        img_set(out, r.x, r.y + i, c);
        img_set(out, r.x + r.w - 1, r.y + i, c);
    }
}

static void draw_grid(const App *app, Image *out, Rect vis, int ox, int oy, double spacing,
                      uint32_t color)
{
    double step = spacing * app->zoom;
    if (step < 4)
        return;
    for (double k = ceil((vis.x - ox) / step); ox + k * step < vis.x + vis.w; k++)
        img_fill_rect(out, (Rect){ox + (int)ceil(k * step - 1e-9), vis.y, 1, vis.h}, color);
    for (double k = ceil((vis.y - oy) / step); oy + k * step < vis.y + vis.h; k++)
        img_fill_rect(out, (Rect){vis.x, oy + (int)ceil(k * step - 1e-9), vis.w, 1}, color);
}

static void draw_rulers(const App *app, Image *out, int ox, int oy)
{
    double step = units_ruler_step(app->unit, app->dpi, app->zoom, 48);
    double unit_px = units_px(app->unit, app->dpi) * app->zoom;
    double major = step * unit_px;
    int minor = app->unit == UNIT_IN ? 8 : 10;
    while (minor > 1 && major / minor < 4)
        minor /= 2;
    img_fill_rect(out, (Rect){0, 0, out->w, RULER_SIZE}, 0xffffffaa);
    img_fill_rect(out, (Rect){0, 0, RULER_SIZE, out->h}, 0xffffffaa);
    for (int axis = 0; axis < 2; axis++) {
        int origin = axis ? oy : ox, length = axis ? out->h : out->w;
        long first = (long)floor((RULER_SIZE - origin) / major) - 1;
        for (long k = first; origin + k * major < length; k++)
            for (int i = 0; i < minor; i++) {
                int pos = origin + (int)lround((k + (double)i / minor) * major);
                if (pos < RULER_SIZE)
                    continue;
                int len = i == 0 ? RULER_SIZE - 2 : (i * 2 == minor ? 8 : 4);
                Rect tick = axis ? (Rect){RULER_SIZE - len, pos, len, 1}
                                 : (Rect){pos, RULER_SIZE - len, 1, len};
                img_fill_rect(out, tick, 0xff0000aa);
                if (i)
                    continue;
                char label[24];
                snprintf(label, sizeof label, "%g", k * step);
                if (!axis)
                    draw_text(out, pos + 2, 1, label, 1, 0xff000000);
                else
                    for (int c = 0; label[c]; c++) {
                        char one[2] = {label[c], 0};
                        draw_text(out, 1, pos + 2 + c * 8, one, 1, 0xff000000);
                    }
            }
    }
    int cx, cy;
    view_from_image(app, app->cursor.x, app->cursor.y, &cx, &cy);
    if (cx >= RULER_SIZE)
        img_fill_rect(out, (Rect){cx, 0, 1, RULER_SIZE}, 0xffff5555);
    if (cy >= RULER_SIZE)
        img_fill_rect(out, (Rect){0, cy, RULER_SIZE, 1}, 0xffff5555);
    img_fill_rect(out, (Rect){0, 0, RULER_SIZE, RULER_SIZE}, 0xff0000aa);
    draw_text(out, 4, 6, unit_names[app->unit], 1, 0xffffffff);
}

static Rect scroll_thumb(const App *app, bool vertical)
{
    double w, h, vw, vh;
    extent(app, &w, &h, &vw, &vh);
    int r = ruler_size(app);
    int track = (vertical ? app->view_h : app->view_w) - r - SCROLL_SIZE;
    double total = vertical ? h : w, shown = vertical ? vh : vw;
    double pos = vertical ? app->scroll_y : app->scroll_x;
    if (total < shown)
        total = shown;
    int len = total > 0 ? (int)(track * shown / total) : track;
    if (len < 12)
        len = 12;
    int off = total > shown ? (int)((track - len) * pos / (total - shown)) : 0;
    if (vertical)
        return (Rect){app->view_w - SCROLL_SIZE, r + off, SCROLL_SIZE, len};
    return (Rect){r + off, app->view_h - SCROLL_SIZE, len, SCROLL_SIZE};
}

static double seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

void view_render(App *app, Image *out)
{
    int r = ruler_size(app);
    double z = app->zoom;
    int half = (int)(z / 2);
    int ox, oy;
    app->layer.on = false;
    if (app->shot) {
        pick_render(app, out);
        return;
    }
    if (app->help) {
        help_render(app, out);
        return;
    }
    double start = app->zoom_goal > 0 ? seconds() : 0;
    view_from_image(app, 0, 0, &ox, &oy);
    img_clear(out, 0xffaaaaaa);
    const Image *flat = app->zoom_goal > 0 && !app->down ? app_flat_recent(app) : app_flat(app);
    if (app->tool == TOOL_MESH)
        app_mesh_refresh(app);
    const Image *mesh = app->tool == TOOL_MESH ? app->ms.render : NULL;
    int wide = scaled(app, flat->w), tall = scaled(app, flat->h);
    img_fill_rect(out, (Rect){ox + 4, oy + 4, wide, tall}, 0xff555555);

    int x0 = ox > r ? ox : r, y0 = oy > r ? oy : r;
    int x1 = ox + wide, y1 = oy + tall;
    x1 = x1 < out->w ? x1 : out->w;
    y1 = y1 < out->h ? y1 : out->h;
    const Selection *s = &app->sel;
    bool live = app->down && app->painting && app->base && flat == app->image &&
                ((app->fg & app->bg) >> 24) < 255;
    bool plain = !(s->active && s->lifted) && !mesh && !live;
    if (plain && app->direct && x1 > x0 && y1 > y0) {
        app->layer = (ViewLayer){true, flat, {x0, y0, x1 - x0, y1 - y0}, ox, oy, z};
        img_fill_rect(out, app->layer.vis, 0);
    } else if (plain) {
        zoom_blit(out, (Rect){x0, y0, x1 - x0, y1 - y0}, flat, ox, oy, z);
    }
    int *column = !plain && x1 > x0 ? malloc((size_t)(x1 - x0) * sizeof *column) : NULL;
    for (int x = x0; column && x < x1; x++) {
        int ix = (int)((x - ox) / z);
        column[x - x0] = ix < flat->w ? ix : flat->w - 1;
    }
    for (int y = y0; column && y < y1; y++) {
        int iy = (int)((y - oy) / z);
        iy = iy < flat->h ? iy : flat->h - 1;
        for (int x = x0; x < x1; x++) {
            int ix = column[x - x0];
            uint32_t c = flat->px[(size_t)iy * (size_t)flat->w + (size_t)ix];
            if (s->active && s->lifted) {
                int sx = ix - s->x, sy = iy - s->y;
                if (sx >= 0 && sy >= 0 && sx < s->img->w && sy < s->img->h &&
                    (!s->mask || img_get(s->mask, sx, sy))) {
                    uint32_t sc = img_get(s->img, sx, sy);
                    if (app->opaque || ((sc >> 24) && sc != app->bg))
                        c = sc;
                }
            }
            if (mesh) {
                uint32_t mc = img_get(mesh, ix, iy);
                if (mc >> 24)
                    c = mc;
            }
            if (live && (c >> 24) < 255 && c != img_get(app->base, ix, iy))
                c = img_over(img_get(app->base, ix, iy), c);
            out->px[(size_t)y * (size_t)out->w + (size_t)x] = zoom_checker(c, x, y);
        }
    }
    free(column);

    Rect vis = {x0, y0, x1 - x0, y1 - y0};
    if (vis.w > 0 && vis.h > 0) {
        if (app->pixel_grid && z >= 4)
            draw_grid(app, out, vis, ox, oy, 1, 0xffaaaaaa);
        if (app->grid && app->grid_size * z >= 4)
            draw_grid(app, out, vis, ox, oy, app->grid_size, 0xff5555ff);
        if (app->unit_grid) {
            double spacing = app->unit == UNIT_PX ? 16 : units_px(app->unit, app->dpi);
            draw_grid(app, out, vis, ox, oy, spacing, 0xff55aaff);
        }
    }

    if (app->gs.g.n > 0) {
        graph_draw(&app->gs, out, ox + half, oy + half, z, true);
        if (app->gs.edge_from >= 0 && app->down) {
            int fx, fy, tx, ty;
            view_from_image(app, app->gs.g.pos[app->gs.edge_from].x,
                            app->gs.g.pos[app->gs.edge_from].y, &fx, &fy);
            view_from_image(app, app->last.x, app->last.y, &tx, &ty);
            draw_line(out, (Point){fx + half, fy + half}, (Point){tx + half, ty + half}, 1,
                      BRUSH_SQUARE, 0xff0000aa);
        }
    }

    if (s->active) {
        int ax, ay, bx, by;
        view_from_image(app, s->x, s->y, &ax, &ay);
        view_from_image(app, s->x + s->img->w, s->y + s->img->h, &bx, &by);
        ants(out, (Rect){ax, ay, bx - ax, by - ay});
        if (app->tool == TOOL_SELECT || app->tool == TOOL_FREESELECT)
            for (int j = 0; j < 3; j++)
                for (int i = 0; i < 3; i++)
                    if (i != 1 || j != 1)
                        grip(out, ax + i * (bx - ax) / 2 - 3, ay + j * (by - ay) / 2 - 3);
    } else if (app->down && app->tool == TOOL_SELECT) {
        int ax, ay, bx, by;
        view_from_image(app, app->start.x, app->start.y, &ax, &ay);
        view_from_image(app, app->last.x, app->last.y, &bx, &by);
        ants(out, (Rect){ax < bx ? ax : bx, ay < by ? ay : by, abs(bx - ax), abs(by - ay)});
    } else if (app->down && app->tool == TOOL_FREESELECT) {
        for (int i = 1; i < app->npoly; i++) {
            int ax, ay, bx, by;
            view_from_image(app, app->poly[i - 1].x, app->poly[i - 1].y, &ax, &ay);
            view_from_image(app, app->poly[i].x, app->poly[i].y, &bx, &by);
            draw_line(out, (Point){ax, ay}, (Point){bx, by}, 1, BRUSH_SQUARE, 0xff0000aa);
        }
    }

    if (app->measuring) {
        int ax, ay, bx, by;
        view_from_image(app, app->measure_a.x, app->measure_a.y, &ax, &ay);
        view_from_image(app, app->measure_b.x, app->measure_b.y, &bx, &by);
        ax += half;
        ay += half;
        bx += half;
        by += half;
        draw_line(out, (Point){ax, ay}, (Point){bx, by}, 1, BRUSH_SQUARE, 0xffff5555);
        draw_stamp(out, ax, ay, 5, BRUSH_SQUARE, 0xffaa0000);
        draw_stamp(out, bx, by, 5, BRUSH_SQUARE, 0xffaa0000);
        char label[32];
        units_format(label, sizeof label, app->unit, app->dpi,
                     hypot(app->measure_b.x - app->measure_a.x,
                           app->measure_b.y - app->measure_a.y));
        img_fill_rect(out, (Rect){bx + 8, by + 8, draw_text_width(label, 1) + 4, 12}, 0xffffff55);
        draw_text(out, bx + 10, by + 10, label, 1, 0xff000000);
    }

    if (app->thumbnail) {
        int tw = 128, th = (int)((long long)128 * flat->h / flat->w);
        if (th > 128) {
            th = 128;
            tw = (int)((long long)128 * flat->w / flat->h);
        }
        Image *t = img_scaled(flat, tw > 0 ? tw : 1, th > 0 ? th : 1);
        if (t) {
            for (int y = 0; y < t->h; y++)
                for (int x = 0; x < t->w; x++)
                    t->px[(size_t)y * (size_t)t->w + (size_t)x] =
                        zoom_checker(t->px[(size_t)y * (size_t)t->w + (size_t)x], x, y);
            int tx = out->w - SCROLL_SIZE - t->w - 4, ty = r + 4;
            img_fill_rect(out, (Rect){tx - 2, ty - 2, t->w + 4, t->h + 4}, 0xff0000aa);
            img_blit(out, t, tx, ty);
            img_free(t);
        }
    }

    if (app->tool != TOOL_PAN && app->tool != TOOL_MESH) {
        grip(out, ox + wide, oy + tall / 2 - 3);
        grip(out, ox + wide / 2 - 3, oy + tall);
        grip(out, ox + wide, oy + tall);
    }
    if (drag.app == app && drag.kind == DRAG_RESIZE)
        ants(out, (Rect){ox, oy, scaled(app, drag.w), scaled(app, drag.h)});

    if (app->rulers)
        draw_rulers(app, out, ox, oy);
    img_fill_rect(out, (Rect){r, out->h - SCROLL_SIZE, out->w - r, SCROLL_SIZE}, 0xffffffff);
    img_fill_rect(out, (Rect){out->w - SCROLL_SIZE, r, SCROLL_SIZE, out->h - r}, 0xffffffff);
    double w, h, vw, vh;
    extent(app, &w, &h, &vw, &vh);
    img_fill_rect(out, scroll_thumb(app, false), w > vw ? 0xff0000aa : 0xffaaaaaa);
    img_fill_rect(out, scroll_thumb(app, true), h > vh ? 0xff0000aa : 0xffaaaaaa);
    if (start > 0)
        app->zoom_slow = seconds() - start > app->zoom_budget ? app->zoom_slow + 1 : 0;
}

static void scroll_to_bar(App *app, bool vertical, int pos)
{
    double w, h, vw, vh;
    extent(app, &w, &h, &vw, &vh);
    int r = ruler_size(app);
    Rect t = scroll_thumb(app, vertical);
    int len = vertical ? t.h : t.w;
    int track = (vertical ? app->view_h : app->view_w) - r - SCROLL_SIZE - len;
    if (track <= 0)
        return;
    double total = vertical ? h : w, shown = vertical ? vh : vw;
    double value = (double)(pos - r - len / 2) / track * (total - shown);
    *(vertical ? &app->scroll_y : &app->scroll_x) = value;
    view_clamp(app);
}

void view_input(App *app, PointerPhase phase, int vx, int vy, int button, unsigned mods)
{
    if (app->dialog.active)
        return;
    if (drag.app != app) {
        drag.app = app;
        drag.kind = DRAG_NONE;
    }
    if (app->shot) {
        drag.kind = DRAG_NONE;
        pick_input(app, phase, vx, vy, button);
        return;
    }
    if (app->help) {
        drag.kind = DRAG_NONE;
        help_input(app, phase, vx, vy);
        return;
    }
    int ix, iy;
    view_to_image(app, vx, vy, &ix, &iy);
    if (phase == PTR_DOWN) {
        if (drag.kind != DRAG_NONE)
            return;
        app->message[0] = 0;
        app->vel_x = app->vel_y = 0;
        if (vy >= app->view_h - SCROLL_SIZE)
            drag.kind = DRAG_HSCROLL;
        else if (vx >= app->view_w - SCROLL_SIZE)
            drag.kind = DRAG_VSCROLL;
        else if (button == 2 || app->tool == TOOL_PAN)
            drag.kind = DRAG_PAN;
        else if (vx < ruler_size(app) && vy < ruler_size(app)) {
            app_command(app, CMD_UNIT, 0);
            return;
        } else if (vx < ruler_size(app) || vy < ruler_size(app))
            return;
        else if (button == 1 && edge_at(app, vx, vy)) {
            drag.kind = DRAG_RESIZE;
            drag.edge = edge_at(app, vx, vy);
            drag.w = app->doc.w;
            drag.h = app->doc.h;
        } else
            drag.kind = DRAG_TOOL;
    }
    switch (drag.kind) {
    case DRAG_PAN:
        if (phase == PTR_DRAG) {
            app->vel_x = drag.x - vx;
            app->vel_y = drag.y - vy;
            app->scroll_x += app->vel_x;
            app->scroll_y += app->vel_y;
            view_clamp(app);
        }
        break;
    case DRAG_HSCROLL:
    case DRAG_VSCROLL:
        if (phase != PTR_UP)
            scroll_to_bar(app, drag.kind == DRAG_VSCROLL, drag.kind == DRAG_VSCROLL ? vy : vx);
        break;
    case DRAG_TOOL:
        app_pointer(app, phase, ix, iy, button, mods);
        break;
    case DRAG_RESIZE:
        if (phase != PTR_DOWN) {
            int ox, oy;
            view_from_image(app, 0, 0, &ox, &oy);
            int w = (int)lround((vx - ox) / app->zoom);
            int h = (int)lround((vy - oy) / app->zoom);
            if (drag.edge & EDGE_RIGHT)
                drag.w = w < 1 ? 1 : w > IMG_MAX_SIDE ? IMG_MAX_SIDE : w;
            if (drag.edge & EDGE_BOTTOM)
                drag.h = h < 1 ? 1 : h > IMG_MAX_SIDE ? IMG_MAX_SIDE : h;
            snprintf(app->message, sizeof app->message, "%d x %d px", drag.w, drag.h);
        }
        if (phase == PTR_UP) {
            app->message[0] = 0;
            app_resize_canvas(app, drag.w, drag.h);
        }
        break;
    default:
        if (phase == PTR_MOVE)
            app_pointer(app, phase, ix, iy, button, mods);
        break;
    }
    drag.x = vx;
    drag.y = vy;
    if (phase == PTR_UP)
        drag.kind = DRAG_NONE;
}

void view_wheel(App *app, int vx, int vy, int dx, int dy, unsigned mods)
{
    if (app->dialog.active)
        return;
    if (app->help) {
        help_wheel(app, dy ? dy : dx);
        return;
    }
    if (mods & MOD_CTRL) {
        app_zoom_step(app, dy < 0 ? 1 : -1, vx, vy);
        return;
    }
    if (app_scene_active(app) && dy != 0 && !(mods & MOD_SHIFT)) {
        scene_zoom(app->ms.scene, dy < 0 ? 1.25 : 0.8);
        app->ms.dirty = true;
        return;
    }
    if (app->tool == TOOL_MESH && app->ms.mesh && dy != 0 && !(mods & MOD_SHIFT)) {
        app_command(app, CMD_MESH_OP, dy < 0 ? MOP_BIGGER : MOP_SMALLER);
        return;
    }
    if (mods & MOD_SHIFT) {
        dx = dx ? dx : dy;
        dy = 0;
    }
    app->vel_x += dx * 12;
    app->vel_y += dy * 12;
    app->scroll_x += dx * 24;
    app->scroll_y += dy * 24;
    view_clamp(app);
}

bool view_tick(App *app)
{
    bool zooming = app_zoom_tick(app);
    if (app->help || (drag.app == app && drag.kind == DRAG_PAN))
        return zooming;
    if (fabs(app->vel_x) < 0.5 && fabs(app->vel_y) < 0.5) {
        app->vel_x = app->vel_y = 0;
        return zooming;
    }
    app->scroll_x += app->vel_x;
    app->scroll_y += app->vel_y;
    app->vel_x *= 0.82;
    app->vel_y *= 0.82;
    view_clamp(app);
    return true;
}
