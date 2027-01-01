/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app.h"
#include "accel.h"
#include "app_internal.h"
#include "config.h"
#include "gif.h"
#include "help.h"
#include "io.h"
#include "pick.h"
#include "pixgraph.h"
#include "report.h"
#include "script.h"
#include "view.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

const char *const tool_names[TOOL_COUNT] = {
    "FreeSel", "Select", "Eraser", "Fill", "Pick", "Zoom", "Pencil", "Brush", "Spray", "Text",
    "Line", "Curve", "Rect", "Polygon", "Ellipse", "RRect", "Star", "Ngon", "Gradient", "Path",
    "Graph", "Wand", "Maze", "Fractal", "Mesh", "Measure", "Pan",
};

const char *const fractal_names[FRAC_COUNT] = {
    "Mandelbrot", "Julia", "Carpet", "Triangle", "Clouds",
};

static const uint32_t default_palette[PALETTE_SIZE] = {
    0xff000000, 0xff555555, 0xff0000aa, 0xff00aa00, 0xff00aaaa, 0xffaa0000, 0xffaa00aa,
    0xffaa5500, 0xff000055, 0xff005500, 0xff005555, 0xff550000, 0xff550055, 0xff555500,
    0xffffffff, 0xffaaaaaa, 0xff5555ff, 0xff55ff55, 0xff55ffff, 0xffff5555, 0xffff55ff,
    0xffffff55, 0xffaaaaff, 0xffaaffaa, 0xffaaffff, 0xffffaaaa, 0xffffaaff, 0xffffffaa,
};

static void free_doc_ptr(Doc *d)
{
    if (d) {
        doc_free(d);
        free(d);
    }
}

void app_set_label(App *app, const char *label)
{
    snprintf(app->label, sizeof app->label, "%s", label);
}

void app_sync(App *app)
{
    if (!app->doc.leaf)
        app->doc.leaf = layer_first_leaf(app->doc.root);
    if (!app->doc.active)
        app->doc.active = app->doc.leaf;
    app->image = app->doc.leaf->img;
}

bool app_init(App *app, int w, int h)
{
    memset(app, 0, sizeof *app);
    if (!doc_init(&app->doc, w, h, 0xffffffff))
        return false;
    if (!hist_init(&app->hist, HIST_LIMIT)) {
        doc_free(&app->doc);
        return false;
    }
    app->saved_id = app->hist.cur->id;
    memcpy(app->palette, default_palette, sizeof default_palette);
    app->tool = app->prev_tool = TOOL_PENCIL;
    app->fg = 0xff000000;
    app->bg = 0xffffffff;
    app->size = 4;
    app->sides = 5;
    app->grid_size = 16;
    app->tolerance = 32;
    app->opaque = true;
    app->zoom = 1;
    app->zoom_budget = 0.04;
    app->rulers = true;
    app->dpi = 96;
    snprintf(app->print_command, sizeof app->print_command, "lp");
    app->view_w = 640;
    app->view_h = 480;
    app->docks[PANEL_TOOLS] = (Dock){DOCK_LEFT, true, 60, 60, 0};
    app->docks[PANEL_OPTIONS] = (Dock){DOCK_LEFT, true, 80, 80, 1};
    app->docks[PANEL_COLORS] = (Dock){DOCK_BOTTOM, true, 100, 100, 0};
    app->docks[PANEL_LAYERS] = (Dock){DOCK_RIGHT, true, 120, 120, 0};
    app->docks[PANEL_HISTORY] = (Dock){DOCK_RIGHT, true, 140, 140, 1};
    app->docks[PANEL_GRAPH] = (Dock){DOCK_RIGHT, false, 160, 160, 2};
    app->docks[PANEL_MESH] = (Dock){DOCK_RIGHT, false, 180, 180, 3};
    app->docks[PANEL_TURTLE] = (Dock){DOCK_RIGHT, false, 200, 200, 4};
    app->docks[PANEL_MEASURE] = (Dock){DOCK_RIGHT, false, 220, 220, 5};
    app->dock_counter = 10;
    gs_init(&app->gs);
    ms_init(&app->ms);
    app_sync(app);
    return true;
}

static void end_resize(App *app)
{
    img_free(app->size_img);
    img_free(app->size_mask);
    app->size_img = app->size_mask = NULL;
    app->size_edges = 0;
}

static void drop_selection(App *app)
{
    end_resize(app);
    img_free(app->sel.img);
    img_free(app->sel.mask);
    memset(&app->sel, 0, sizeof app->sel);
}

void app_free(App *app)
{
    help_close(app);
    pick_close(app);
    job_abort(&app->job);
    free(app->notes);
    drop_selection(app);
    free_doc_ptr(app->stack_before);
    hist_free(&app->hist);
    doc_free(&app->doc);
    gs_free(&app->gs);
    ms_free(&app->ms);
    img_free(app->flat);
    img_free(app->base);
    img_free(app->clip);
    memset(app, 0, sizeof *app);
}

uint32_t app_erase_color(const App *app)
{
    return doc_is_base(&app->doc, app->doc.leaf) ? app->bg : 0;
}

bool app_writable(App *app)
{
    if (app->doc.leaf->locked) {
        snprintf(app->message, sizeof app->message, "%s", _("Layer is locked"));
        return false;
    }
    return true;
}

const Image *app_flat(App *app)
{
    const Layer *only = app->doc.root->first;
    if (only && !only->next && !only->group && only->visible && only->opacity == 100 &&
        only->blend == BLEND_NORMAL)
        return only->img;
    if (!app->flat || app->flat->w != app->doc.w || app->flat->h != app->doc.h) {
        img_free(app->flat);
        app->flat = img_new(app->doc.w, app->doc.h, 0);
    }
    if (!app->flat)
        return app->image;
    doc_render(&app->doc, app->flat);
    return app->flat;
}

static bool paints(Tool t);

const Image *app_flat_recent(App *app)
{
    const Layer *only = app->doc.root->first;
    bool single = only && !only->next && !only->group && only->visible &&
                  only->opacity == 100 && only->blend == BLEND_NORMAL;
    if (!single && app->flat && app->flat->w == app->doc.w && app->flat->h == app->doc.h)
        return app->flat;
    return app_flat(app);
}

void app_checkpoint(App *app)
{
    img_free(app->base);
    app->base = img_clone(app->image);
    app->cp_layer = app->doc.leaf->id;
    app->painting = app->down && paints(app->tool);
    app_set_label(app, tool_names[app->tool]);
}

static bool translucent(const App *app)
{
    return (app->fg >> 24) < 255 || (app->bg >> 24) < 255;
}

static void composite_paint(App *app, Image *img)
{
    if (!app->painting || !translucent(app) || app->tool == TOOL_ERASER || img->w != app->base->w ||
        img->h != app->base->h)
        return;
    for (size_t i = 0; i < (size_t)img->w * (size_t)img->h; i++) {
        uint32_t c = img->px[i];
        if (c != app->base->px[i] && (c >> 24) < 255)
            img->px[i] = img_over(app->base->px[i], c);
    }
}

void app_add_color(App *app, uint32_t color)
{
    for (int i = 0; i < app->ncustom; i++)
        if (app->custom[i] == color)
            return;
    if (app->ncustom == CUSTOM_COLORS)
        memmove(app->custom, app->custom + 1, sizeof app->custom[0] * (size_t)--app->ncustom);
    app->custom[app->ncustom++] = color;
}

void app_touch(App *app)
{
    Layer *l = doc_find(&app->doc, app->cp_layer);
    if (!app->base || !l || !l->img)
        return;
    composite_paint(app, l->img);
    int result = hist_commit_pixels(&app->hist, l->id, app->base, l->img, app->label);
    if (result == 1) {
        app->change = app->hist.cur->rect;
        app->has_change = true;
        app->modified = true;
    }
    img_free(app->base);
    app->base = NULL;
    app->cp_layer = 0;
}

bool app_stack_begin(App *app)
{
    free_doc_ptr(app->stack_before);
    app->stack_before = doc_clone(&app->doc);
    if (!app->stack_before)
        snprintf(app->message, sizeof app->message, "%s", _("Out of memory"));
    return app->stack_before != NULL;
}

static void stack_abort(App *app)
{
    free_doc_ptr(app->stack_before);
    app->stack_before = NULL;
    app_sync(app);
}

void app_stack_end(App *app, const char *label)
{
    if (!app->stack_before)
        return;
    hist_commit_stack(&app->hist, app->stack_before, &app->doc, label);
    free_doc_ptr(app->stack_before);
    app->stack_before = NULL;
    app->modified = true;
    app->has_change = true;
    app->change = (Rect){0, 0, app->doc.w, app->doc.h};
    app_sync(app);
}

static void restore_base(App *app)
{
    if (app->base && app->base->w == app->image->w && app->base->h == app->image->h)
        img_blit(app->image, app->base, 0, 0);
}

static void stamp_selection(App *app, Image *dst)
{
    const Selection *s = &app->sel;
    for (int y = 0; y < s->img->h; y++)
        for (int x = 0; x < s->img->w; x++) {
            if (s->mask && !img_get(s->mask, x, y))
                continue;
            uint32_t c = img_get(s->img, x, y);
            if (app->opaque || ((c >> 24) && c != app->bg))
                img_set(dst, s->x + x, s->y + y, c);
        }
}

static void lift_selection(App *app, bool copy)
{
    Selection *s = &app->sel;
    if (s->lifted)
        return;
    app_checkpoint(app);
    app_set_label(app, "Move");
    if (!copy)
        for (int y = 0; y < s->img->h; y++)
            for (int x = 0; x < s->img->w; x++)
                if (!s->mask || img_get(s->mask, x, y))
                    img_set(app->image, s->x + x, s->y + y, app_erase_color(app));
    s->lifted = true;
    app->modified = true;
}

void app_commit_selection(App *app)
{
    if (app->sel.active && app->sel.lifted) {
        stamp_selection(app, app->image);
        app_touch(app);
    }
    drop_selection(app);
}

static void select_region(App *app, Rect r, Image *mask)
{
    int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y;
    int x1 = r.x + r.w > app->image->w ? app->image->w : r.x + r.w;
    int y1 = r.y + r.h > app->image->h ? app->image->h : r.y + r.h;
    drop_selection(app);
    if (x1 - x0 < 1 || y1 - y0 < 1) {
        img_free(mask);
        return;
    }
    Image *img = img_new(x1 - x0, y1 - y0, 0);
    Image *cut = mask ? img_new(x1 - x0, y1 - y0, 0) : NULL;
    if (!img || (mask && !cut)) {
        img_free(img);
        img_free(cut);
        img_free(mask);
        return;
    }
    img_blit(img, app->image, -x0, -y0);
    if (cut)
        img_blit(cut, mask, r.x - x0, r.y - y0);
    img_free(mask);
    app->sel = (Selection){img, cut, x0, y0, true, false};
}

static void close_polygon(App *app)
{
    if (app->npoly < 2)
        return;
    restore_base(app);
    draw_polygon(app->image, app->poly, app->npoly, true, app->shape_mode,
                 app->size > 8 ? 8 : (app->size + 1) / 2, app->fg, app->bg);
    app->npoly = 0;
    app_touch(app);
}

static bool is_drag_shape(Tool t)
{
    return t == TOOL_LINE || t == TOOL_RECT || t == TOOL_ELLIPSE || t == TOOL_ROUNDED ||
           t == TOOL_STAR || t == TOOL_NGON || t == TOOL_GRADIENT || t == TOOL_PATH;
}

static bool paints(Tool t)
{
    return t == TOOL_ERASER || t == TOOL_FILL || t == TOOL_PENCIL || t == TOOL_BRUSH ||
           t == TOOL_AIRBRUSH || t == TOOL_TEXT || t == TOOL_CURVE || t == TOOL_POLYGON ||
           t == TOOL_MAZE || t == TOOL_FRACTAL || is_drag_shape(t);
}

Point app_snap(const App *app, Point p)
{
    bool shaped = is_drag_shape(app->tool) || app->tool == TOOL_SELECT ||
                  app->tool == TOOL_POLYGON || app->tool == TOOL_CURVE ||
                  app->tool == TOOL_GRAPH;
    if (!app->snap || !shaped || app->grid_size < 2)
        return p;
    int g = app->grid_size;
    p.x = (int)floor((double)p.x / g + 0.5) * g;
    p.y = (int)floor((double)p.y / g + 0.5) * g;
    return p;
}

static Image *selection_mask(const App *app)
{
    const Selection *s = &app->sel;
    Image *mask = img_new(app->doc.w, app->doc.h, 0);
    for (int y = 0; mask && y < s->img->h; y++)
        for (int x = 0; x < s->img->w; x++)
            if (!s->mask || img_get(s->mask, x, y))
                img_set(mask, s->x + x, s->y + y, 0xffffffffu);
    return mask;
}

static bool region_at(App *app, int x, int y, Image **mask, Rect *area)
{
    Selection *s = &app->sel;
    if (s->active) {
        if (rect_contains((Rect){s->x, s->y, s->img->w, s->img->h}, x, y)) {
            *area = (Rect){s->x, s->y, s->img->w, s->img->h};
            *mask = selection_mask(app);
        } else {
            *mask = NULL;
        }
        app_commit_selection(app);
        if (*mask)
            return true;
    }
    *mask = tool_region(app->image, x, y, app->tolerance, false, area);
    return *mask != NULL;
}

static void fill_region(App *app, Image *mask, Rect area, bool alternate)
{
    app_checkpoint(app);
    if (app->tool == TOOL_FRACTAL) {
        app->seed = app->seed * 1103515245u + 12345u;
        tool_fractal(app->image, mask, area, app->fractal, alternate ? app->bg : app->fg,
                     alternate ? app->fg : app->bg, app->seed);
    } else if (!tool_maze(app->image, mask, area, app->size * 4 + 4, app->fg,
                          app->palette[20], app->maze_solve || alternate, &app->seed)) {
        snprintf(app->message, sizeof app->message, "%s", _("Area too small for a maze"));
    }
    app_touch(app);
}

void app_finish_pending(App *app)
{
    if (app->tool == TOOL_POLYGON)
        close_polygon(app);
    if (app->curve_stage) {
        app->curve_stage = 0;
        app_touch(app);
    }
    app_commit_selection(app);
    app->down = false;
    app->measuring = false;
    app->gs.edge_from = -1;
}

static bool building_shape(const App *app)
{
    return (app->tool == TOOL_POLYGON && app->npoly > 0) || app->curve_stage;
}

static void cancel_pending(App *app)
{
    if (building_shape(app) || (app->down && is_drag_shape(app->tool))) {
        restore_base(app);
        img_free(app->base);
        app->base = NULL;
        app->npoly = 0;
        app->curve_stage = 0;
        app->down = false;
    } else {
        app_commit_selection(app);
        app->measuring = false;
    }
}

static int line_width(const App *app)
{
    return app->size > 8 ? 8 : (app->size + 1) / 2;
}

static Point constrain(Point a, Point b, bool line)
{
    int dx = b.x - a.x, dy = b.y - a.y;
    int m = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    if (line && abs(dx) > 2 * abs(dy))
        return (Point){b.x, a.y};
    if (line && abs(dy) > 2 * abs(dx))
        return (Point){a.x, b.y};
    return (Point){a.x + (dx < 0 ? -m : m), a.y + (dy < 0 ? -m : m)};
}

static void stroke(App *app, Point from, Point to)
{
    uint32_t color = app->button == 3 ? app->bg : app->fg;
    switch (app->tool) {
    case TOOL_PENCIL:
        draw_line(app->image, from, to, 1, BRUSH_SQUARE, color);
        break;
    case TOOL_BRUSH:
        draw_line(app->image, from, to, app->size, app->brush, color);
        break;
    case TOOL_ERASER: {
        int size = app->size < 4 ? 4 : app->size;
        int n = abs(to.x - from.x) > abs(to.y - from.y) ? abs(to.x - from.x) : abs(to.y - from.y);
        for (int i = 0; i <= n; i++) {
            int x = from.x + (n ? (to.x - from.x) * i / n : 0);
            int y = from.y + (n ? (to.y - from.y) * i / n : 0);
            if (app->button == 3)
                draw_replace_color(app->image, x, y, size, app->fg, app_erase_color(app));
            else
                draw_stamp(app->image, x, y, size, BRUSH_SQUARE, app_erase_color(app));
        }
        break;
    }
    case TOOL_AIRBRUSH:
        draw_spray(app->image, to.x, to.y, app->size * 2 + 2, app->size * 2 + 6, &app->seed, color);
        break;
    default:
        break;
    }
}

static void shape(App *app, Point to, unsigned mods)
{
    uint32_t line = app->button == 3 ? app->bg : app->fg;
    uint32_t fill = app->button == 3 ? app->fg : app->bg;
    if (mods & MOD_SHIFT)
        to = constrain(app->start, to,
                       app->tool == TOOL_LINE || app->tool == TOOL_GRADIENT ||
                           app->tool == TOOL_PATH);
    restore_base(app);
    switch (app->tool) {
    case TOOL_LINE:
        draw_line(app->image, app->start, to, line_width(app), BRUSH_ROUND, line);
        break;
    case TOOL_RECT:
        draw_rectangle(app->image, app->start, to, app->shape_mode, line_width(app), line, fill);
        break;
    case TOOL_ELLIPSE:
        draw_ellipse(app->image, app->start, to, app->shape_mode, line_width(app), line, fill);
        break;
    case TOOL_ROUNDED:
        draw_rounded(app->image, app->start, to, app->shape_mode, line_width(app), line, fill);
        break;
    case TOOL_STAR:
        draw_regular(app->image, app->start, to, app->sides, 0.4, app->shape_mode,
                     line_width(app), line, fill);
        break;
    case TOOL_NGON:
        draw_regular(app->image, app->start, to, app->sides, 0, app->shape_mode, line_width(app),
                     line, fill);
        break;
    case TOOL_GRADIENT:
        draw_gradient(app->image, app->start, to, line, fill, app->radial);
        break;
    case TOOL_PATH: {
        static Point pts[4096];
        int n = app->base ? pixel_path(app->base, app->start, to, pts, 4096) : 0;
        if (n > 1)
            for (int i = 1; i < n; i++)
                draw_line(app->image, pts[i - 1], pts[i], line_width(app), BRUSH_ROUND, line);
        else
            draw_line(app->image, app->start, to, line_width(app), BRUSH_ROUND, line);
        break;
    }
    default:
        break;
    }
    app->last = to;
}

static void polygon_pointer(App *app, PointerPhase phase, Point p)
{
    uint32_t color = app->button == 3 ? app->bg : app->fg;
    if (phase == PTR_DOWN) {
        if (!app->npoly) {
            app_checkpoint(app);
            app->poly[app->npoly++] = p;
        } else if (app->npoly > 2 && abs(p.x - app->poly[0].x) <= 4 &&
                   abs(p.y - app->poly[0].y) <= 4) {
            app->down = false;
            close_polygon(app);
            return;
        }
        if (app->npoly == POLY_MAX) {
            close_polygon(app);
            return;
        }
        app->poly[app->npoly++] = p;
    }
    if (!app->npoly)
        return;
    app->poly[app->npoly - 1] = p;
    restore_base(app);
    draw_polygon(app->image, app->poly, app->npoly, false, SHAPE_OUTLINE, line_width(app),
                 color, color);
}

static void curve_pointer(App *app, PointerPhase phase, Point p)
{
    uint32_t color = app->button == 3 ? app->bg : app->fg;
    if (phase == PTR_DOWN && !app->curve_stage) {
        app_checkpoint(app);
        app->curve_stage = 1;
        app->curve[0] = app->curve[1] = app->curve[2] = app->curve[3] = p;
    }
    if (!app->curve_stage)
        return;
    if (app->curve_stage == 1) {
        app->curve[2] = app->curve[3] = p;
    } else if (app->curve_stage == 2) {
        app->curve[1] = app->curve[2] = p;
    } else {
        app->curve[2] = p;
    }
    restore_base(app);
    draw_bezier(app->image, app->curve, line_width(app), color);
    if (phase == PTR_UP && ++app->curve_stage > 3) {
        app->curve_stage = 0;
        app_touch(app);
    }
}

int app_sel_edges(const App *app, int x, int y)
{
    const Selection *s = &app->sel;
    if (!s->active)
        return 0;
    int out = app->zoom < 4 ? (int)(4 / app->zoom) : 1, w = s->img->w, h = s->img->h;
    int near = (int)(3 / app->zoom);
    int in_x = near < w / 8 ? near : w / 8;
    int in_y = near < h / 8 ? near : h / 8;
    int left = x - s->x, right = s->x + w - 1 - x, top = y - s->y, bottom = s->y + h - 1 - y;
    if (left < -out || right < -out || top < -out || bottom < -out)
        return 0;
    return (left <= in_x ? SEL_LEFT : right <= in_x ? SEL_RIGHT : 0) |
           (top <= in_y ? SEL_TOP : bottom <= in_y ? SEL_BOTTOM : 0);
}

static void resize_selection(App *app, Point p)
{
    Selection *s = &app->sel;
    Rect r = app->size_from;
    int x0 = r.x, y0 = r.y, x1 = r.x + r.w, y1 = r.y + r.h, dx = p.x - app->start.x,
        dy = p.y - app->start.y;
    if (app->size_edges & SEL_LEFT)
        x0 = x0 + dx < x1 - 1 ? x0 + dx : x1 - 1;
    if (app->size_edges & SEL_RIGHT)
        x1 = x1 + dx > x0 + 1 ? x1 + dx : x0 + 1;
    if (app->size_edges & SEL_TOP)
        y0 = y0 + dy < y1 - 1 ? y0 + dy : y1 - 1;
    if (app->size_edges & SEL_BOTTOM)
        y1 = y1 + dy > y0 + 1 ? y1 + dy : y0 + 1;
    if (x1 - x0 > IMG_MAX_SIDE || y1 - y0 > IMG_MAX_SIDE)
        return;
    Image *img = img_scaled(app->size_img, x1 - x0, y1 - y0);
    Image *mask = app->size_mask ? img_scaled(app->size_mask, x1 - x0, y1 - y0) : NULL;
    if (!img || (app->size_mask && !mask)) {
        img_free(img);
        img_free(mask);
        return;
    }
    img_replace(s->img, img);
    if (mask)
        img_replace(s->mask, mask);
    s->x = x0;
    s->y = y0;
}

static void select_pointer(App *app, PointerPhase phase, Point p, unsigned mods)
{
    Selection *s = &app->sel;
    if (phase == PTR_DOWN) {
        int edges = app_sel_edges(app, p.x, p.y);
        if (edges) {
            if (!app_writable(app)) {
                app->down = false;
                return;
            }
            end_resize(app);
            lift_selection(app, mods & MOD_CTRL);
            app->size_img = img_clone(s->img);
            app->size_mask = s->mask ? img_clone(s->mask) : NULL;
            if (!app->size_img || (s->mask && !app->size_mask)) {
                end_resize(app);
                app->down = false;
                return;
            }
            app->size_from = (Rect){s->x, s->y, s->img->w, s->img->h};
            app->size_edges = edges;
            app->npoly = -1;
        } else if (s->active && rect_contains((Rect){s->x, s->y, s->img->w, s->img->h}, p.x, p.y)) {
            if (!app_writable(app)) {
                app->down = false;
                return;
            }
            lift_selection(app, mods & MOD_CTRL);
            app->grab = (Point){p.x - s->x, p.y - s->y};
            app->npoly = -1;
        } else {
            app_commit_selection(app);
            app->npoly = 0;
            if (app->tool == TOOL_FREESELECT)
                app->poly[app->npoly++] = p;
        }
        return;
    }
    if (app->size_edges) {
        resize_selection(app, p);
        if (phase == PTR_UP) {
            end_resize(app);
            app->npoly = 0;
        }
        return;
    }
    if (app->npoly == -1) {
        s->x = p.x - app->grab.x;
        s->y = p.y - app->grab.y;
    } else if (app->tool == TOOL_FREESELECT) {
        if (app->npoly < POLY_MAX && (p.x != app->poly[app->npoly - 1].x ||
                                      p.y != app->poly[app->npoly - 1].y))
            app->poly[app->npoly++] = p;
    }
    app->last = p;
    if (phase != PTR_UP)
        return;
    if (app->npoly >= 0) {
        if (app->tool == TOOL_FREESELECT) {
            Rect r;
            Image *mask = polygon_mask(app->poly, app->npoly, &r);
            if (mask && app->npoly > 2)
                select_region(app, r, mask);
            else
                img_free(mask);
        } else if (p.x != app->start.x && p.y != app->start.y) {
            Rect r = {p.x < app->start.x ? p.x : app->start.x,
                      p.y < app->start.y ? p.y : app->start.y, abs(p.x - app->start.x),
                      abs(p.y - app->start.y)};
            select_region(app, r, NULL);
        }
    }
    app->npoly = 0;
}

static void open_dialog(App *app, Command cmd, const char *title, const char *message)
{
    memset(&app->dialog, 0, sizeof app->dialog);
    app->ribbon_open = 0;
    app->down = false;
    app->dialog.active = true;
    app->dialog.command = cmd;
    snprintf(app->dialog.title, sizeof app->dialog.title, "%s", title);
    snprintf(app->dialog.message, sizeof app->dialog.message, "%s", message);
}

static void add_field(App *app, const char *label, const char *value)
{
    Dialog *d = &app->dialog;
    if (d->nfields < DIALOG_FIELDS) {
        snprintf(d->labels[d->nfields], sizeof d->labels[0], "%s", label);
        snprintf(d->values[d->nfields], sizeof d->values[0], "%s", value);
        d->nfields++;
    }
}

static void add_number(App *app, const char *label, double value)
{
    char buf[32];
    snprintf(buf, sizeof buf, "%g", value);
    add_field(app, label, buf);
}

void app_info(App *app, const char *title, const char *message)
{
    open_dialog(app, CMD_NONE, title, message);
}

void app_pointer(App *app, PointerPhase phase, int x, int y, int button, unsigned mods)
{
    Point p = {x, y};
    app->cursor = p;
    p = app_snap(app, p);
    if (app->dialog.active || phase == PTR_MOVE) {
        if (!app->dialog.active && app->tool == TOOL_POLYGON && app->npoly > 0)
            polygon_pointer(app, PTR_MOVE, p);
        if (!app->dialog.active && app_scene_active(app))
            mesh_pointer(app, PTR_MOVE, p, 0, mods);
        return;
    }
    if (phase == PTR_DOWN) {
        if (app->down)
            return;
        if (paints(app->tool) && app->doc.leaf->locked) {
            snprintf(app->message, sizeof app->message, "%s", _("Layer is locked"));
            return;
        }
        app->down = true;
        app->button = button;
        app->start = app->last = p;
    } else if (!app->down) {
        return;
    }
    button = app->button;
    if (phase == PTR_UP)
        app->down = false;

    switch (app->tool) {
    case TOOL_PENCIL:
    case TOOL_BRUSH:
    case TOOL_ERASER:
    case TOOL_AIRBRUSH:
        if (phase == PTR_DOWN)
            app_checkpoint(app);
        stroke(app, app->last, p);
        app->last = p;
        if (phase == PTR_UP)
            app_touch(app);
        break;
    case TOOL_LINE:
    case TOOL_RECT:
    case TOOL_ELLIPSE:
    case TOOL_ROUNDED:
    case TOOL_STAR:
    case TOOL_NGON:
    case TOOL_GRADIENT:
    case TOOL_PATH:
        if (phase == PTR_DOWN)
            app_checkpoint(app);
        shape(app, p, mods);
        if (phase == PTR_UP)
            app_touch(app);
        break;
    case TOOL_WAND:
        if (phase == PTR_DOWN) {
            app_commit_selection(app);
            Rect area;
            Image *mask = tool_region(app->image, x, y, app->tolerance, button == 3, &area);
            if (mask) {
                Image *part = img_new(area.w, area.h, 0);
                if (part)
                    img_blit(part, mask, -area.x, -area.y);
                img_free(mask);
                if (part)
                    select_region(app, area, part);
            }
        }
        break;
    case TOOL_MAZE:
    case TOOL_FRACTAL:
        if (phase == PTR_DOWN) {
            Image *mask;
            Rect area;
            if (region_at(app, x, y, &mask, &area)) {
                app->painting = true;
                fill_region(app, mask, area, button == 3);
                img_free(mask);
            }
        }
        break;
    case TOOL_FILL:
        if (phase == PTR_DOWN) {
            app_checkpoint(app);
            draw_flood(app->image, x, y, app->pattern, button == 3 ? app->bg : app->fg,
                       button == 3 ? app->fg : app->bg);
            app_touch(app);
        }
        break;
    case TOOL_PICK:
        if (rect_contains((Rect){0, 0, app->image->w, app->image->h}, x, y)) {
            const Image *flat = app_flat(app);
            uint32_t c = img_get(flat, x, y);
            if (button == 3)
                app->bg = c >> 24 ? c : c | 0xff000000u;
            else
                app->fg = c >> 24 ? c : c | 0xff000000u;
        }
        if (phase == PTR_UP)
            app->tool = app->prev_tool;
        break;
    case TOOL_ZOOM:
        if (phase == PTR_DOWN) {
            int vx, vy;
            view_from_image(app, x, y, &vx, &vy);
            app_zoom_step(app, button == 3 ? -1 : 1, vx, vy);
        }
        break;
    case TOOL_TEXT:
        if (phase == PTR_DOWN) {
            open_dialog(app, CMD_TOOL, _("Text"), _("Text is drawn at the clicked point."));
            add_field(app, _("Text"), "");
            add_number(app, _("Scale"), 2);
        }
        break;
    case TOOL_POLYGON:
        polygon_pointer(app, phase, p);
        break;
    case TOOL_CURVE:
        curve_pointer(app, phase, p);
        break;
    case TOOL_SELECT:
    case TOOL_FREESELECT:
        select_pointer(app, phase, p, mods);
        break;
    case TOOL_GRAPH:
        graph_pointer(app, phase, p, button, mods);
        break;
    case TOOL_MESH:
        mesh_pointer(app, phase, p, button, mods);
        break;
    case TOOL_MEASURE:
        app->measuring = true;
        if (phase == PTR_DOWN)
            app->measure_a = p;
        app->measure_b = (mods & MOD_SHIFT) ? constrain(app->measure_a, p, true) : p;
        break;
    default:
        break;
    }
}

bool app_tick(App *app)
{
    if (app->dialog.active)
        return false;
    if (app->down && app->tool == TOOL_AIRBRUSH)
        stroke(app, app->last, app->last);
    bool grabbed = pick_tick(app);
    return scene_tick(app, 0.033) || grabbed;
}

static double clamp_zoom(double zoom)
{
    return zoom < 0.125 ? 0.125 : zoom > 32 ? 32 : zoom;
}

static void zoom_anchor(App *app, int view_x, int view_y)
{
    int ruler = app->rulers ? RULER_SIZE : 0;
    app->zoom_vx = view_x - ruler;
    app->zoom_vy = view_y - ruler;
    app->zoom_x = (app->zoom_vx + app->scroll_x) / app->zoom;
    app->zoom_y = (app->zoom_vy + app->scroll_y) / app->zoom;
}

static void zoom_apply(App *app, double zoom)
{
    app->zoom = zoom;
    app->scroll_x = app->zoom_x * zoom - app->zoom_vx;
    app->scroll_y = app->zoom_y * zoom - app->zoom_vy;
    view_clamp(app);
}

void app_zoom_to(App *app, double zoom, int view_x, int view_y)
{
    app->zoom_goal = 0;
    zoom_anchor(app, view_x, view_y);
    zoom_apply(app, clamp_zoom(zoom));
}

void app_zoom_step(App *app, int direction, int view_x, int view_y)
{
    if (app->zoom_whole) {
        double z = app->zoom;
        double to = direction > 0 ? fmax(floor(z * 1.25), floor(z) + 1)
                                  : fmin(ceil(z * 0.8), ceil(z) - 1);
        app_zoom_to(app, fmax(1, to), view_x, view_y);
        return;
    }
    double from = app->zoom_goal > 0 ? app->zoom_goal : app->zoom;
    double to = from * (direction > 0 ? 1.25 : 0.8);
    if ((from - 1) * (to - 1) < 0 || fabs(to - 1) < 0.01)
        to = 1;
    zoom_anchor(app, view_x, view_y);
    app->zoom_goal = clamp_zoom(to);
}

bool app_zoom_tick(App *app)
{
    if (app->zoom_goal <= 0)
        return false;
    if (app->zoom_slow >= 2) {
        double whole = fmax(1, floor(app->zoom_goal + 0.5));
        app->zoom_whole = true;
        app->zoom_slow = 0;
        app->zoom_goal = 0;
        zoom_apply(app, whole);
        snprintf(app->message, sizeof app->message, "%s",
                 _("Zoom is slow here: whole steps only"));
        return true;
    }
    double next = app->zoom * pow(app->zoom_goal / app->zoom, 0.4);
    if (fabs(app->zoom_goal / next - 1) < 0.005) {
        next = app->zoom_goal;
        app->zoom_goal = 0;
    }
    zoom_apply(app, next);
    return true;
}

static bool has_ext(const char *path, const char *ext)
{
    size_t n = strlen(path), e = strlen(ext);
    return n >= e && strcasecmp(path + n - e, ext) == 0;
}

static void reset_history(App *app)
{
    hist_reset(&app->hist);
    app->saved_id = app->hist.cur->id;
    free_doc_ptr(app->stack_before);
    app->stack_before = NULL;
    img_free(app->base);
    app->base = NULL;
    app->has_change = app->modified = false;
    app->npoly = app->curve_stage = 0;
    app->scroll_x = app->scroll_y = 0;
    app_sync(app);
    view_clamp(app);
}

static void set_notes(App *app, char *notes)
{
    free(app->notes);
    app->notes = notes;
}

bool app_open(App *app, const char *path)
{
    app_finish_pending(app);
    char *notes = NULL;
    if (has_ext(path, ".dd")) {
        bool has_drawing;
        Doc *d = dd_read(path, &notes, &has_drawing);
        if (!d) {
            if (!has_drawing && help_open_file(app, path))
                return true;
            snprintf(app->message, sizeof app->message, _("Cannot open %.120s"), path);
            return false;
        }
        drop_selection(app);
        doc_replace(&app->doc, d);
    } else if (has_ext(path, ".athl")) {
        Doc *d = doc_load(path);
        if (!d) {
            snprintf(app->message, sizeof app->message, _("Cannot open %.120s"), path);
            return false;
        }
        drop_selection(app);
        doc_replace(&app->doc, d);
    } else {
        Image *img = io_load(path);
        Doc fresh;
        if (!img || !doc_init(&fresh, img->w, img->h, 0)) {
            img_free(img);
            snprintf(app->message, sizeof app->message, _("Cannot open %.120s"), path);
            return false;
        }
        img_replace(fresh.leaf->img, img);
        drop_selection(app);
        doc_free(&app->doc);
        app->doc = fresh;
    }
    reset_history(app);
    set_notes(app, notes);
    snprintf(app->path, sizeof app->path, "%s", path);
    if (has_ext(path, ".dd"))
        help_open_home(app);
    else
        help_close(app);
    snprintf(app->message, sizeof app->message, _("Opened %.120s"), path);
    return true;
}

bool app_save(App *app, const char *path)
{
    app_finish_pending(app);
    bool ok;
    if (has_ext(path, ".dd")) {
        ok = dd_save(app, path);
    } else if (has_ext(path, ".athl")) {
        ok = doc_save(&app->doc, path);
    } else {
        ok = io_save(app_flat(app), path);
    }
    if (!ok) {
        snprintf(app->message, sizeof app->message, "%s", _("Cannot save (dd, png, bmp, ppm, athl)"));
        return false;
    }
    snprintf(app->path, sizeof app->path, "%s", path);
    snprintf(app->message, sizeof app->message, _("Saved %.120s"), path);
    app->modified = false;
    app->saved_id = app->hist.cur->id;
    return true;
}

static void after_history(App *app, const HistNode *shown)
{
    app_sync(app);
    img_free(app->base);
    app->base = NULL;
    app->cp_layer = 0;
    app->has_change = true;
    app->change = shown && shown->kind == HK_PIXELS ? shown->rect
                                                     : (Rect){0, 0, app->doc.w, app->doc.h};
    app->modified = app->hist.cur->id != app->saved_id;
    view_clamp(app);
}

static void history_undo(App *app)
{
    HistNode *undone = app->hist.cur;
    if (hist_undo(&app->hist, &app->doc))
        after_history(app, undone);
}

static void history_redo(App *app)
{
    if (hist_redo(&app->hist, &app->doc))
        after_history(app, app->hist.cur);
}

static void history_goto(App *app, int id)
{
    HistNode *n = hist_find(&app->hist, id);
    if (n && hist_goto(&app->hist, n, &app->doc))
        after_history(app, n);
}

typedef struct {
    Command cmd;
    int quarter;
    double a, b;
    uint32_t bg;
    const Doc *doc;
} Xform;

static Image *xform_layer(const Layer *l, const Image *src, void *ud)
{
    const Xform *x = ud;
    switch (x->cmd) {
    case CMD_FLIPH:
        return img_flipped(src, true);
    case CMD_FLIPV:
        return img_flipped(src, false);
    case CMD_ROTATE:
        return img_rotated(src, x->quarter);
    case CMD_STRETCH:
        return img_scaled(src, (int)lround(src->w * x->a / 100), (int)lround(src->h * x->b / 100));
    default:
        return img_skewed(src, x->a, x->b, doc_is_base(x->doc, l) ? x->bg : 0);
    }
}

static void transform_selection(App *app, Command cmd, double a, double b)
{
    if (!app_writable(app))
        return;
    lift_selection(app, false);
    Image *src = app->sel.img, *mask = app->sel.mask;
    Image *out = NULL, *mout = NULL;
    if (cmd == CMD_FLIPH || cmd == CMD_FLIPV) {
        out = img_flipped(src, cmd == CMD_FLIPH);
        mout = mask ? img_flipped(mask, cmd == CMD_FLIPH) : NULL;
    } else if (cmd == CMD_ROTATE) {
        out = img_rotated(src, (int)a);
        mout = mask ? img_rotated(mask, (int)a) : NULL;
    } else if (cmd == CMD_STRETCH) {
        int w = (int)lround(src->w * a / 100), h = (int)lround(src->h * b / 100);
        out = img_scaled(src, w, h);
        mout = mask ? img_scaled(mask, w, h) : NULL;
    } else if (cmd == CMD_INVERT) {
        img_invert(src);
    }
    if (out) {
        img_replace(src, out);
        if (mask)
            img_replace(mask, mout);
    } else if (cmd != CMD_INVERT) {
        snprintf(app->message, sizeof app->message, "%s", _("Size out of range"));
    }
}

static void transform(App *app, Command cmd, double a, double b)
{
    if (app->sel.active) {
        transform_selection(app, cmd, a, b);
        return;
    }
    if (cmd == CMD_INVERT) {
        if (!app_writable(app))
            return;
        app_checkpoint(app);
        app_set_label(app, "Invert");
        img_invert(app->image);
        app_touch(app);
        return;
    }
    if (!app_stack_begin(app))
        return;
    Xform x = {cmd, (int)a, a, b, app->bg, &app->doc};
    static const char *const labels[] = {"Flip", "Flip", "Rotate", "Stretch", "Skew"};
    int which = cmd == CMD_FLIPH || cmd == CMD_FLIPV ? 0 : cmd == CMD_ROTATE ? 2
                : cmd == CMD_STRETCH ? 3 : 4;
    if (!doc_map_layers(&app->doc, xform_layer, &x)) {
        stack_abort(app);
        snprintf(app->message, sizeof app->message, "%s", _("Size out of range"));
        return;
    }
    app_stack_end(app, labels[which]);
    view_clamp(app);
}

static void copy_selection(App *app)
{
    if (!app->sel.active)
        return;
    img_free(app->clip);
    app->clip = img_clone(app->sel.img);
    if (app->clip && app->sel.mask)
        for (int y = 0; y < app->clip->h; y++)
            for (int x = 0; x < app->clip->w; x++)
                if (!img_get(app->sel.mask, x, y))
                    img_set(app->clip, x, y, 0);
    if (app->clip && app->clipboard.publish)
        app->clipboard.publish(app->clipboard.ud, app->clip);
}

static void paste_image(App *app, const Image *src)
{
    app_finish_pending(app);
    if (!app_writable(app))
        return;
    Image *img = img_clone(src);
    if (!img)
        return;
    if (img->w > app->doc.w || img->h > app->doc.h) {
        int w = img->w > app->doc.w ? img->w : app->doc.w;
        int h = img->h > app->doc.h ? img->h : app->doc.h;
        if (!app_stack_begin(app) || !doc_resize(&app->doc, w, h, app->bg)) {
            stack_abort(app);
            img_free(img);
            snprintf(app->message, sizeof app->message, "%s", _("Size out of range"));
            return;
        }
        app_stack_end(app, "Resize");
    }
    app_checkpoint(app);
    app_set_label(app, "Paste");
    app->tool = TOOL_SELECT;
    app->sel = (Selection){img, NULL, (int)(app->scroll_x / app->zoom),
                           (int)(app->scroll_y / app->zoom), true, true};
    app->modified = true;
}

static void delete_selection(App *app)
{
    if (!app->sel.active || !app_writable(app))
        return;
    lift_selection(app, false);
    app_set_label(app, "Delete");
    drop_selection(app);
    app_touch(app);
}

static void new_dialog(App *app)
{
    open_dialog(app, CMD_NEW, _("New image"),
                app->modified ? _("Unsaved changes will be lost.") : _("Size in pixels."));
    add_number(app, _("Width"), app->doc.w);
    add_number(app, _("Height"), app->doc.h);
}

static void path_dialog(App *app, Command cmd, const char *title, const char *message,
                        const char *value)
{
    open_dialog(app, cmd, title, message);
    add_field(app, _("Path"), value);
}

static void color_dialog(App *app, Command cmd, uint32_t color)
{
    char hex[16];
    snprintf(hex, sizeof hex, "#%06x", (unsigned)(color & 0xffffffu));
    open_dialog(app, cmd, cmd == CMD_EDITFG ? _("Foreground color") : _("Background color"),
                _("Enter #rrggbb or #rrggbbaa. Alpha 0 is clear, 255 is solid."));
    add_field(app, _("Color"), hex);
    add_number(app, _("Alpha"), color >> 24);
    snprintf(app->dialog.extra, sizeof app->dialog.extra, "%s", _("Keep color"));
}

static void layer_op(App *app, Command cmd)
{
    app_finish_pending(app);
    Layer *a = app->doc.active;
    if (!a || !app_stack_begin(app))
        return;
    bool ok = false;
    const char *label = "Layer";
    switch (cmd) {
    case CMD_LAYER_ADD:
        ok = doc_add(&app->doc, false, NULL) != NULL;
        label = "Add layer";
        break;
    case CMD_GROUP_ADD:
        ok = doc_add(&app->doc, true, NULL) != NULL;
        label = "Add group";
        break;
    case CMD_LAYER_DUP:
        ok = doc_duplicate(&app->doc, a) != NULL;
        label = "Duplicate layer";
        break;
    case CMD_LAYER_DEL:
        ok = doc_delete(&app->doc, a);
        label = "Delete layer";
        break;
    case CMD_LAYER_UP:
        ok = doc_move(&app->doc, a, 1);
        label = "Move layer";
        break;
    case CMD_LAYER_DOWN:
        ok = doc_move(&app->doc, a, -1);
        label = "Move layer";
        break;
    case CMD_LAYER_IN:
        ok = doc_indent(&app->doc, a);
        label = "Group layer";
        break;
    case CMD_LAYER_OUT:
        ok = doc_outdent(&app->doc, a);
        label = "Ungroup layer";
        break;
    case CMD_LAYER_MERGE:
        ok = doc_merge_down(&app->doc, a);
        label = "Merge down";
        break;
    case CMD_LAYER_FLATTEN:
        ok = doc_flatten(&app->doc);
        label = "Flatten";
        break;
    case CMD_LAYER_BLEND:
        a->blend = (Blend)((a->blend + 1) % BLEND_COUNT);
        ok = true;
        label = "Blend mode";
        break;
    case CMD_LAYER_LOCK:
        a->locked = !a->locked;
        ok = true;
        label = "Lock layer";
        break;
    default:
        break;
    }
    if (ok) {
        app_stack_end(app, label);
    } else {
        stack_abort(app);
        snprintf(app->message, sizeof app->message, "%s", _("Not possible here"));
    }
}

static void export_gif(App *app, const char *path, double delay_ms, bool cumulative)
{
    app_finish_pending(app);
    int count = 0;
    for (const Layer *k = app->doc.root->first; k; k = k->next)
        count += k->visible;
    if (count < 1 || count > GIF_MAX_FRAMES) {
        snprintf(app->message, sizeof app->message, "%s", _("Need 1 to 256 visible top layers"));
        return;
    }
    const Image **frames = calloc((size_t)count, sizeof *frames);
    Image *acc = img_new(app->doc.w, app->doc.h, 0);
    int n = 0;
    bool ok = frames && acc;
    for (const Layer *k = app->doc.root->first; ok && k; k = k->next) {
        if (!k->visible)
            continue;
        Image *frame = img_new(app->doc.w, app->doc.h, 0);
        if (!frame) {
            ok = false;
            break;
        }
        if (cumulative) {
            Image *one = img_new(app->doc.w, app->doc.h, 0);
            if (one) {
                doc_render_node(&app->doc, k, one);
                blend_into(acc, one, 100, BLEND_NORMAL);
                img_free(one);
            }
            img_blit(frame, acc, 0, 0);
        } else {
            doc_render_node(&app->doc, k, frame);
        }
        frames[n++] = frame;
    }
    char err[96] = {0};
    if (ok && gif_save(path, frames, n, (int)lround(delay_ms / 10), err, sizeof err))
        snprintf(app->message, sizeof app->message, _("Wrote %.120s"), path);
    else
        snprintf(app->message, sizeof app->message, _("Cannot write GIF: %.80s"),
                 err[0] ? err : "memory");
    for (int i = 0; frames && i < n; i++)
        img_free((Image *)frames[i]);
    free(frames);
    img_free(acc);
}

static void save_settings(App *app)
{
    if (!config_save(app))
        snprintf(app->message, sizeof app->message, "%s", _("Cannot save settings"));
}

static const char print_presets[DIALOG_CHOICES][24] = {
    "lp", "lpr", "lp -o fit-to-page", "lp -d PDF", "lpr -P PDF",
};

static void open_report(App *app)
{
    if (!app->gs.g.n) {
        snprintf(app->message, sizeof app->message, "%s", _("Add vertices first"));
        return;
    }
    help_open_manual(app, REPORT_PAGE);
}

static void graph_source(App *app, GraphSource source, const char *path)
{
    Graph g;
    char(*names)[GRAPH_NAME] = NULL;
    graph_init(&g, false);
    app_finish_pending(app);
    bool ok = false;
    if (source == SRC_REGIONS) {
        size_t n = (size_t)app->image->w * (size_t)app->image->h;
        int *vertex = malloc(n * sizeof *vertex);
        ok = vertex && img_region_graph(app->image, app->bg, 2, &g, vertex) > 0;
        free(vertex);
    } else if (source == SRC_STRUTS) {
        ok = report_scene(app->ms.scene, app->doc.w, app->doc.h, &g, &names);
    } else {
        ok = sys_graph((SysKind)(source - SRC_FILES), path, &g, &names);
    }
    if (!ok) {
        graph_free(&g);
        free(names);
        snprintf(app->message, sizeof app->message, "%s", _("No graph found there"));
        return;
    }
    gs_free(&app->gs);
    gs_init(&app->gs);
    app->gs.g = g;
    app->gs.names = names;
    app->gs.structure = source == SRC_STRUTS;
    if (source >= SRC_FILES)
        report_layout(&app->gs, app->doc.w, app->doc.h, app->gs.g.pos);
    app_command(app, CMD_TOOL, TOOL_GRAPH);
    open_report(app);
}

static void graph_on_layer(App *app, bool tree)
{
    if (!app->gs.g.n) {
        snprintf(app->message, sizeof app->message, "%s", _("Add vertices first"));
        return;
    }
    help_close(app);
    Layer *before = app->doc.leaf;
    layer_op(app, CMD_LAYER_ADD);
    if (app->doc.leaf == before)
        return;
    app_checkpoint(app);
    app_set_label(app, tree ? "Tree" : "Graph");
    if (tree)
        report_draw_tree(&app->gs, app->image);
    else
        graph_draw(&app->gs, app->image, 0, 0, 1, false);
    app_touch(app);
}

static void save_report(App *app, const char *path)
{
    size_t len = 0;
    char *text = report_text(app, &len);
    FILE *f = text ? fopen(path, "wb") : NULL;
    bool ok = f && fwrite(text, 1, len, f) == len;
    if (f && fclose(f) != 0)
        ok = false;
    free(text);
    snprintf(app->message, sizeof app->message, ok ? _("Wrote %.120s") : _("Cannot write %.120s"),
             path);
}

static void print_dialog(App *app)
{
    char msg[200];
    snprintf(msg, sizeof msg, _("PostScript at true size: %.2f x %.2f cm at %g DPI."),
             app->doc.w / units_px(UNIT_CM, app->dpi), app->doc.h / units_px(UNIT_CM, app->dpi),
             app->dpi);
    open_dialog(app, CMD_PRINTDLG, _("Print"), msg);
    add_field(app, _("Command"), app->print_command);
    Dialog *d = &app->dialog;
    d->nchoices = DIALOG_CHOICES;
    for (int i = 0; i < DIALOG_CHOICES; i++)
        snprintf(d->choices[i], sizeof d->choices[i], "%.23s", print_presets[i]);
    if (job_gtk_available())
        snprintf(d->extra, sizeof d->extra, "%s", _("GTK print..."));
}

static bool job_busy(App *app)
{
    if (app->job.kind == JOB_NONE)
        return false;
    snprintf(app->message, sizeof app->message, "%s", _("Another job is still running"));
    return true;
}

static void send_to_printer(App *app, const char *command)
{
    if (!command[0]) {
        snprintf(app->message, sizeof app->message, "%s", _("Invalid value, nothing changed"));
        return;
    }
    snprintf(app->print_command, sizeof app->print_command, "%s", command);
    save_settings(app);
    if (job_busy(app))
        return;
    const char *dir = getenv("TMPDIR");
    char file[512];
    int n = snprintf(file, sizeof file, "%s/athpaint-XXXXXX", dir && dir[0] ? dir : "/tmp");
    int fd = n > 0 && (size_t)n < sizeof file ? mkstemp(file) : -1;
    if (fd >= 0)
        close(fd);
    app_finish_pending(app);
    if (fd < 0 || !io_save_postscript(app_flat(app), file, app->dpi) ||
        !job_print_command(&app->job, app->print_command, file)) {
        if (fd >= 0)
            remove(file);
        snprintf(app->message, sizeof app->message, "%s", _("Printing failed"));
        return;
    }
    snprintf(app->message, sizeof app->message, "%s", _("Printing..."));
}

static bool gtk_file_dialog(App *app, bool save)
{
    if (!app->gtk_dialogs || !job_gtk_available() || job_busy(app))
        return false;
    const char *current = app->path[0] ? app->path : save ? "untitled.DD" : "";
    return job_gtk_file(&app->job, save, save ? _("Save as") : _("Open"), current);
}

static void save_as_dialog(App *app)
{
    path_dialog(app, CMD_SAVEAS, _("Save as"),
                _("DD (document), PNG, BMP, PPM or ATHL file."),
                app->path[0] ? app->path : "untitled.DD");
}

static void open_file_dialog(App *app, const char *path)
{
    path_dialog(app, CMD_OPEN, _("Open"),
                app->modified ? _("Unsaved changes will be lost.")
                              : _("DD, PNG, BMP or ATHL file."),
                path);
}

bool app_poll_job(App *app)
{
    if (app->job.kind == JOB_NONE || app->dialog.active)
        return false;
    JobState state = job_poll(&app->job);
    if (state == JOB_RUNNING)
        return false;
    JobKind kind = app->job.kind;
    app->job.kind = JOB_NONE;
    if (state == JOB_CANCELLED)
        return false;
    if (state == JOB_FAILED) {
        snprintf(app->message, sizeof app->message, "%s",
                 kind == JOB_GTK_OPEN || kind == JOB_GTK_SAVE ? _("GTK dialog failed")
                                                              : _("Printing failed"));
    } else if (kind == JOB_GTK_SAVE) {
        app_save(app, app->job.out);
    } else if (kind == JOB_GTK_OPEN) {
        if (app->modified)
            open_file_dialog(app, app->job.out);
        else
            app_open(app, app->job.out);
    } else {
        snprintf(app->message, sizeof app->message, "%s", _("Sent to the printer"));
    }
    return true;
}

void app_dialog_choose(App *app, int choice)
{
    Dialog *d = &app->dialog;
    if (d->active && choice >= 0 && choice < d->nchoices && d->nfields)
        snprintf(d->values[0], sizeof d->values[0], "%s", d->choices[choice]);
}

static bool dialog_color(const Dialog *d, uint32_t *out);

void app_dialog_extra(App *app)
{
    Dialog *d = &app->dialog;
    if (d->active && (d->command == CMD_EDITFG || d->command == CMD_EDITBG)) {
        uint32_t color;
        if (dialog_color(d, &color)) {
            app_add_color(app, color);
            *(d->command == CMD_EDITFG ? &app->fg : &app->bg) = color;
            d->active = false;
            save_settings(app);
        }
        return;
    }
    if (!d->active || !d->extra[0] || d->command != CMD_PRINTDLG)
        return;
    d->active = false;
    if (job_busy(app))
        return;
    app_finish_pending(app);
    if (!job_gtk_print(&app->job, app_flat(app), app->dpi))
        snprintf(app->message, sizeof app->message, "%s", _("Printing failed"));
}

void app_resize_canvas(App *app, int w, int h)
{
    w = w < 1 ? 1 : w > IMG_MAX_SIDE ? IMG_MAX_SIDE : w;
    h = h < 1 ? 1 : h > IMG_MAX_SIDE ? IMG_MAX_SIDE : h;
    if (w == app->doc.w && h == app->doc.h)
        return;
    app_finish_pending(app);
    if (app_stack_begin(app) && doc_resize(&app->doc, w, h, app->bg))
        app_stack_end(app, "Attributes");
    else
        stack_abort(app);
    view_clamp(app);
}

static void layer_opacity(App *app, int opacity)
{
    Layer *a = app->doc.active;
    opacity = opacity < 0 ? 0 : opacity > 100 ? 100 : opacity;
    if (!a || a->opacity == opacity)
        return;
    app_finish_pending(app);
    a = app->doc.active;
    if (!app_stack_begin(app))
        return;
    a->opacity = opacity;
    app_stack_end(app, "Opacity");
}

void app_command(App *app, Command cmd, int arg)
{
    if (app->dialog.active)
        return;
    app->message[0] = 0;
    switch (cmd) {
    case CMD_TOOL:
        if (arg < 0 || arg >= TOOL_COUNT || (Tool)arg == app->tool)
            break;
        app_finish_pending(app);
        help_close(app);
        app->prev_tool = app->tool;
        app->tool = (Tool)arg;
        if (app->tool == TOOL_GRAPH)
            app->docks[PANEL_GRAPH].visible = true;
        if (app->tool == TOOL_MESH) {
            app->docks[PANEL_MESH].visible = true;
            app->ms.dirty = true;
        }
        break;
    case CMD_SCREEN_PICK:
        pick_start(app);
        break;
    case CMD_CUSTOM_COLOR:
        if (arg >= 0 && arg < app->ncustom)
            app->fg = app->custom[arg];
        break;
    case CMD_COLOR_ADD:
        app_add_color(app, app->fg);
        save_settings(app);
        break;
    case CMD_FG:
        if (arg >= 0 && arg < PALETTE_SIZE)
            app->fg = app->palette[arg];
        break;
    case CMD_SIZE:
        if (arg >= 1 && arg <= 64)
            app->size = arg;
        break;
    case CMD_SIDES:
        if (arg >= 3 && arg <= 24)
            app->sides = arg;
        break;
    case CMD_GRADMODE:
        app->radial = arg != 0;
        break;
    case CMD_SHAPEMODE:
        app->shape_mode = (ShapeMode)(arg % SHAPE_COUNT);
        break;
    case CMD_BRUSHSHAPE:
        app->brush = (BrushShape)(arg % BRUSH_COUNT);
        break;
    case CMD_PATTERN:
        app->pattern = (Pattern)(arg % PAT_COUNT);
        break;
    case CMD_SCRIPT:
        app_finish_pending(app);
        script_run_builtin(app, arg);
        app->repeat = CMD_SCRIPT;
        app->pending = (Command)arg;
        break;
    case CMD_NEW:
        app_finish_pending(app);
        new_dialog(app);
        break;
    case CMD_OPEN:
        app_finish_pending(app);
        if (!gtk_file_dialog(app, false))
            open_file_dialog(app, app->path);
        break;
    case CMD_SAVE:
        if (app->path[0])
            app_save(app, app->path);
        else if (!gtk_file_dialog(app, true))
            save_as_dialog(app);
        break;
    case CMD_SAVEAS:
        if (!gtk_file_dialog(app, true))
            save_as_dialog(app);
        break;
    case CMD_EXPORTGIF:
        open_dialog(app, CMD_EXPORTGIF, _("Export GIF"),
                    _("Each top level layer becomes one frame."));
        add_field(app, _("Path"), "layers.gif");
        add_number(app, _("Delay ms"), 500);
        add_number(app, _("Cumulative 0/1"), 0);
        break;
    case CMD_PRINT: {
        char msg[200];
        snprintf(msg, sizeof msg, _("PostScript at true size: %.2f x %.2f cm at %g DPI."),
                 app->doc.w / units_px(UNIT_CM, app->dpi), app->doc.h / units_px(UNIT_CM, app->dpi),
                 app->dpi);
        path_dialog(app, CMD_PRINT, _("Print to file"), msg, "print.ps");
        break;
    }
    case CMD_RUNFILE:
        path_dialog(app, CMD_RUNFILE, _("Run Lua script"), _("Scripts run in a sandbox."), "");
        break;
    case CMD_COPYTO:
        if (app->sel.active)
            path_dialog(app, CMD_COPYTO, _("Copy to"), _("Save selection as."), "selection.png");
        break;
    case CMD_PASTEFROM:
        path_dialog(app, CMD_PASTEFROM, _("Paste from"), _("PNG or BMP file."), "");
        break;
    case CMD_QUIT:
        app_finish_pending(app);
        if (app->modified)
            open_dialog(app, CMD_QUIT, _("Quit"), _("Discard unsaved changes and quit?"));
        else
            app->quit = true;
        break;
    case CMD_UNDO:
        if (building_shape(app)) {
            cancel_pending(app);
            break;
        }
        app_finish_pending(app);
        history_undo(app);
        break;
    case CMD_REDO:
        app_finish_pending(app);
        history_redo(app);
        break;
    case CMD_HIST_GOTO:
        app_finish_pending(app);
        history_goto(app, arg);
        break;
    case CMD_REPEAT:
        if (app->repeat == CMD_SCRIPT)
            app_command(app, CMD_SCRIPT, (int)app->pending);
        else if (app->repeat != CMD_NONE)
            app_command(app, app->repeat, app->repeat == CMD_ROTATE ? 1 : 0);
        break;
    case CMD_CUT:
        copy_selection(app);
        delete_selection(app);
        break;
    case CMD_COPY:
        copy_selection(app);
        break;
    case CMD_PASTE: {
        Image *outside = NULL;
        if (app->clipboard.fetch && app->clipboard.fetch(app->clipboard.ud, &outside) && outside) {
            paste_image(app, outside);
            img_free(outside);
        } else if (app->clip) {
            paste_image(app, app->clip);
        }
        break;
    }
    case CMD_DELETE:
        delete_selection(app);
        break;
    case CMD_SELECTALL:
        app_finish_pending(app);
        app->tool = TOOL_SELECT;
        select_region(app, (Rect){0, 0, app->image->w, app->image->h}, NULL);
        break;
    case CMD_FLIPH:
    case CMD_FLIPV:
    case CMD_INVERT:
    case CMD_ROTATE:
        transform(app, cmd, cmd == CMD_ROTATE ? (arg ? arg : 1) : 0, 0);
        app->repeat = cmd;
        break;
    case CMD_STRETCH:
        app_finish_pending(app);
        open_dialog(app, CMD_STRETCH, _("Stretch and skew"),
                    _("Percent stretches the selection or image. Skew applies to the image."));
        add_number(app, _("Width %"), 100);
        add_number(app, _("Height %"), 100);
        add_number(app, _("Skew X deg"), 0);
        add_number(app, _("Skew Y deg"), 0);
        break;
    case CMD_ATTRIBUTES:
        app_finish_pending(app);
        open_dialog(app, CMD_ATTRIBUTES, _("Attributes"), _("Canvas size and print resolution."));
        add_number(app, _("Width"), app->doc.w);
        add_number(app, _("Height"), app->doc.h);
        add_number(app, _("DPI"), app->dpi);
        break;
    case CMD_CLEAR:
        app_finish_pending(app);
        if (!app_writable(app))
            break;
        app_checkpoint(app);
        app_set_label(app, "Clear");
        img_clear(app->image, app_erase_color(app));
        app_touch(app);
        break;
    case CMD_OPAQUE:
        app->opaque = !app->opaque;
        break;
    case CMD_EDITFG:
        color_dialog(app, CMD_EDITFG, app->fg);
        break;
    case CMD_EDITBG:
        color_dialog(app, CMD_EDITBG, app->bg);
        break;
    case CMD_SWAP: {
        uint32_t t = app->fg;
        app->fg = app->bg;
        app->bg = t;
        break;
    }
    case CMD_PANEL:
        if (arg >= 0 && arg < PANEL_COUNT)
            app->docks[arg].visible = !app->docks[arg].visible;
        break;
    case CMD_RULERS:
        app->rulers = !app->rulers;
        break;
    case CMD_PIXELGRID:
        app->pixel_grid = !app->pixel_grid;
        break;
    case CMD_UNITGRID:
        app->unit_grid = !app->unit_grid;
        break;
    case CMD_THUMB:
        app->thumbnail = !app->thumbnail;
        break;
    case CMD_UNIT:
        app->unit = (Unit)((app->unit + 1) % UNIT_COUNT);
        break;
    case CMD_DPI:
        open_dialog(app, CMD_DPI, _("Resolution"), _("Dots per inch for rulers and printing."));
        add_number(app, _("DPI"), app->dpi);
        break;
    case CMD_ZOOMIN:
    case CMD_ZOOMOUT:
        app_zoom_step(app, cmd == CMD_ZOOMIN ? 1 : -1, app->view_w / 2, app->view_h / 2);
        break;
    case CMD_ZOOMRESET:
        app->zoom = 1;
        app->zoom_goal = 0;
        app->zoom_whole = false;
        app->zoom_slow = 0;
        app->scroll_x = app->scroll_y = 0;
        break;
    case CMD_ABOUT:
        app_info(app, _("About AthPaint"),
                 _("AthPaint 2.0\nA small paint program for X11 and Wayland.\n"
                   "C11, Athena, wl, Lua. Layers, history tree, graphs, 3D."));
        app->dialog.icon = true;
        break;
    case CMD_THEME:
        if (arg < 0 || arg >= THEME_COUNT)
            break;
        app->theme = (Theme)arg;
        save_settings(app);
        break;
    case CMD_ACCEL: {
        char info[120] = "";
        if (app->accel) {
            accel_disable();
            app->accel = false;
        } else if (accel_enable(info, sizeof info)) {
            app->accel = true;
            snprintf(app->message, sizeof app->message, _("3D acceleration: %.100s"), info);
        } else {
            snprintf(app->message, sizeof app->message,
                     _("3D acceleration is not available: %.100s"), info);
            break;
        }
        app->ms.dirty = true;
        save_settings(app);
        break;
    }
    case CMD_PRINTDLG:
        print_dialog(app);
        break;
    case CMD_GTKFILES:
        if (!app->gtk_dialogs && !job_gtk_available()) {
            snprintf(app->message, sizeof app->message, "%s", _("GTK 3 is not available"));
            break;
        }
        app->gtk_dialogs = !app->gtk_dialogs;
        save_settings(app);
        break;
    case CMD_SCALE:
        if (arg < 0 || arg > SCALE_MAX)
            break;
        app->ui_scale = arg;
        save_settings(app);
        break;
    case CMD_LAYER_OPACITY:
        layer_opacity(app, arg);
        break;
    case CMD_MANUAL:
        help_open_manual(app, NULL);
        break;
    case CMD_DOCUMENT:
        help_open_home(app);
        break;
    case CMD_NOTE:
        open_dialog(app, CMD_NOTE, _("Add note..."), _("The note is saved in the document."));
        add_field(app, _("Text"), "");
        break;
    case CMD_KEYS:
        app_info(app, _("Keys"),
                 _("Ctrl+N O S P Q : new open save print quit\n"
                   "Ctrl+Z Y : undo redo   Ctrl+X C V A : clipboard\n"
                   "Ctrl+I : invert   Ctrl+G : pixel grid\n"
                   "Ctrl+R : rulers   Ctrl+U : units\n"
                   "+ - 0 : zoom   x : swap colors\n"
                   "Middle drag or Pan tool : move canvas"));
        break;
    case CMD_LAYER_SELECT: {
        Layer *l = doc_find(&app->doc, arg);
        if (l && l != app->doc.root) {
            app_finish_pending(app);
            doc_select(&app->doc, l);
            app_sync(app);
        }
        break;
    }
    case CMD_LAYER_VIS: {
        Layer *l = doc_find(&app->doc, arg);
        if (l && l != app->doc.root) {
            l->visible = !l->visible;
            app->modified = true;
        }
        break;
    }
    case CMD_LAYER_FOLD: {
        Layer *l = doc_find(&app->doc, arg);
        if (l && l->group)
            l->collapsed = !l->collapsed;
        break;
    }
    case CMD_LAYER_ADD:
    case CMD_GROUP_ADD:
    case CMD_LAYER_DUP:
    case CMD_LAYER_DEL:
    case CMD_LAYER_UP:
    case CMD_LAYER_DOWN:
    case CMD_LAYER_IN:
    case CMD_LAYER_OUT:
    case CMD_LAYER_MERGE:
    case CMD_LAYER_FLATTEN:
    case CMD_LAYER_BLEND:
    case CMD_LAYER_LOCK:
        layer_op(app, cmd);
        break;
    case CMD_LAYER_PROPS:
        if (app->doc.active) {
            open_dialog(app, CMD_LAYER_PROPS, _("Layer properties"),
                        _("Name and opacity (0 to 100)."));
            add_field(app, _("Name"), app->doc.active->name);
            add_number(app, _("Opacity"), app->doc.active->opacity);
        }
        break;
    case CMD_GRAPH_ALGO:
        graph_algo(app, (GraphAlgo)arg);
        break;
    case CMD_GRAPH_CLEAR:
        gs_free(&app->gs);
        gs_init(&app->gs);
        break;
    case CMD_GRAPH_DIRECTED:
        graph_toggle_directed(app);
        break;
    case CMD_GRAPH_REPORT:
        if (arg == 1)
            path_dialog(app, CMD_GRAPH_REPORT, _("Save report"), _("A DolDoc page."), "graph.DD");
        else
            open_report(app);
        break;
    case CMD_GRAPH_TREE:
        graph_on_layer(app, arg == 0);
        break;
    case CMD_GRAPH_SOURCE:
        if (arg == SRC_FILES)
            path_dialog(app, CMD_GRAPH_SOURCE, _("Directory tree"), _("Directory to read."), ".");
        else
            graph_source(app, (GraphSource)arg, NULL);
        break;
    case CMD_GRAPH_STAMP:
        graph_stamp(app);
        break;
    case CMD_REGIONS: {
        app_finish_pending(app);
        if (!app_writable(app))
            break;
        app_checkpoint(app);
        app_set_label(app, "Regions");
        int used = img_regions_color(app->image, app->bg, 2, &app->palette[16], 8);
        if (used == -2)
            snprintf(app->message, sizeof app->message, "%s", _("Too many regions"));
        else if (used < 0)
            snprintf(app->message, sizeof app->message, "%s", _("Cannot color regions"));
        else
            snprintf(app->message, sizeof app->message, _("Regions colored with %d colors"), used);
        app_touch(app);
        break;
    }
    case CMD_GRID:
        if (arg == 0) {
            app->grid = !app->grid;
        } else if (arg == 1) {
            app->snap = !app->snap;
            app->grid = app->grid || app->snap;
        } else {
            open_dialog(app, CMD_GRID, _("Grid spacing"), _("Pixels between grid lines."));
            add_number(app, _("Spacing"), app->grid_size);
        }
        break;
    case CMD_TOLERANCE:
        app->tolerance = arg < 0 ? 0 : arg > 255 ? 255 : arg;
        break;
    case CMD_FRACTAL:
        if (arg >= 0 && arg < FRAC_COUNT)
            app->fractal = (Fractal)arg;
        else
            app->maze_solve = !app->maze_solve;
        break;
    case CMD_EFFECT: {
        if (!app_writable(app) || arg < 0 || arg >= FX_COUNT)
            break;
        if (app->sel.active) {
            lift_selection(app, false);
            tool_effect(app->sel.img, app->sel.mask, (Effect)arg, &app->seed);
        } else {
            app_finish_pending(app);
            app_checkpoint(app);
            app_set_label(app, "Effect");
            tool_effect(app->image, NULL, (Effect)arg, &app->seed);
            app_touch(app);
        }
        break;
    }
    case CMD_MAZE: {
        if (!app_writable(app))
            break;
        if (!app->sel.active) {
            app_command(app, CMD_TOOL, TOOL_MAZE);
            break;
        }
        Rect area;
        Image *mask;
        Tool tool = app->tool;
        if (region_at(app, app->sel.x, app->sel.y, &mask, &area)) {
            app->tool = TOOL_MAZE;
            fill_region(app, mask, area, false);
            app->tool = tool;
            img_free(mask);
        }
        break;
    }
    case CMD_MESH_PRIM:
        mesh_prim(app, arg);
        if (app->tool != TOOL_MESH)
            app_command(app, CMD_TOOL, TOOL_MESH);
        break;
    case CMD_MESH_IMPORT:
        path_dialog(app, CMD_MESH_IMPORT, _("Import mesh"), _("OBJ or STL file."), "");
        break;
    case CMD_MESH_OP:
        mesh_op(app, (MeshOp)arg);
        break;
    case CMD_SCENE_TOOL:
        scene_select_tool(app, arg);
        break;
    case CMD_SCENE_ADD:
        scene_add(app, arg);
        break;
    case CMD_SCENE_OP:
        if (arg == SOP_IMPORT || arg == SOP_SAVE || arg == SOP_LOAD || arg == SOP_EXPORT) {
            app->ms.file_op = (SceneOp)arg;
            if (arg == SOP_IMPORT)
                path_dialog(app, CMD_SCENE_OP, _("Import mesh"),
                            _("OBJ, STL or a DolDoc file with a mesh sprite."), "");
            else if (arg == SOP_SAVE)
                path_dialog(app, CMD_SCENE_OP, _("Save scene"), _("Scene text file."),
                            "scene.ascene");
            else if (arg == SOP_LOAD)
                path_dialog(app, CMD_SCENE_OP, _("Load scene"), _("Scene text file."),
                            "scene.ascene");
            else
                path_dialog(app, CMD_SCENE_OP, _("Export OBJ"), _("OBJ or STL file."),
                            "scene.obj");
        } else {
            scene_op(app, (SceneOp)arg);
        }
        break;
    case CMD_LANG:
        l10n_set(l10n_lang_code(arg));
        break;
    default:
        break;
    }
}

static bool parse_number(const char *s, double lo, double hi, double *out)
{
    char *end;
    double v = strtod(s, &end);
    if (end == s || *end || !(v >= lo && v <= hi))
        return false;
    *out = v;
    return true;
}

static bool parse_color(const char *s, uint32_t *out)
{
    if (*s == '#')
        s++;
    size_t n = strlen(s);
    if (n != 6 && n != 8)
        return false;
    for (size_t i = 0; i < n; i++)
        if (!isxdigit((unsigned char)s[i]))
            return false;
    uint32_t v = (uint32_t)strtoul(s, NULL, 16);
    *out = n == 6 ? 0xff000000u | v : v >> 8 | v << 24;
    return true;
}

static bool dialog_color(const Dialog *d, uint32_t *out)
{
    double alpha;
    if (!parse_color(d->values[0], out) || !parse_number(d->values[1], 0, 255, &alpha))
        return false;
    if (strlen(d->values[0]) - (d->values[0][0] == '#') == 6)
        *out = (*out & 0xffffffu) | (uint32_t)alpha << 24;
    return true;
}

void app_dialog_cancel(App *app)
{
    app->dialog.active = false;
    app->confirmed[0] = 0;
}

static bool must_confirm_overwrite(App *app)
{
    Command cmd = app->dialog.command;
    const char *path = app->dialog.values[0];
    bool writes = cmd == CMD_SCENE_OP &&
                  (app->ms.file_op == SOP_SAVE || app->ms.file_op == SOP_EXPORT);
    if (cmd != CMD_SAVEAS && cmd != CMD_PRINT && cmd != CMD_COPYTO && cmd != CMD_EXPORTGIF &&
        !writes)
        return false;
    if (!strcmp(path, app->path) || !strcmp(path, app->confirmed) || access(path, F_OK) != 0)
        return false;
    snprintf(app->confirmed, sizeof app->confirmed, "%s", path);
    snprintf(app->dialog.message, sizeof app->dialog.message, "%s",
             _("File exists. Press OK again to overwrite."));
    return true;
}

static void apply_layer_props(App *app, const char *name, double opacity)
{
    Layer *l = app->doc.active;
    if (!l || !app_stack_begin(app))
        return;
    if (name[0])
        snprintf(l->name, sizeof l->name, "%.31s", name);
    l->opacity = (int)lround(opacity);
    app_stack_end(app, "Layer properties");
}

void app_dialog_submit(App *app)
{
    if (must_confirm_overwrite(app))
        return;
    Dialog d = app->dialog;
    app->dialog.active = false;
    app->confirmed[0] = 0;
    double a = 0, b = 0, c = 0, e = 0;
    const char *path = d.values[0];
    bool bad = false;
    switch (d.command) {
    case CMD_NEW:
    case CMD_ATTRIBUTES: {
        bad = !parse_number(d.values[0], 1, IMG_MAX_SIDE, &a) ||
              !parse_number(d.values[1], 1, IMG_MAX_SIDE, &b);
        if (d.command == CMD_ATTRIBUTES)
            bad = bad || !parse_number(d.values[2], 1, 4800, &c);
        if (bad)
            break;
        if (d.command == CMD_NEW) {
            Doc fresh;
            if (!doc_init(&fresh, (int)a, (int)b, app->bg))
                break;
            drop_selection(app);
            doc_free(&app->doc);
            app->doc = fresh;
            app->path[0] = 0;
            reset_history(app);
            set_notes(app, NULL);
        } else {
            app->dpi = c;
            if ((int)a != app->doc.w || (int)b != app->doc.h) {
                if (app_stack_begin(app) && doc_resize(&app->doc, (int)a, (int)b, app->bg))
                    app_stack_end(app, "Attributes");
                else
                    stack_abort(app);
            }
        }
        view_clamp(app);
        break;
    }
    case CMD_OPEN:
        app_open(app, path);
        break;
    case CMD_SAVEAS:
        app_save(app, path);
        break;
    case CMD_PRINT:
        app_finish_pending(app);
        snprintf(app->message, sizeof app->message,
                 io_save_postscript(app_flat(app), path, app->dpi) ? _("Wrote %.120s")
                                                                   : _("Cannot write %.120s"),
                 path);
        break;
    case CMD_PRINTDLG:
        send_to_printer(app, path);
        break;
    case CMD_NOTE: {
        if (!path[0])
            break;
        size_t old = app->notes ? strlen(app->notes) : 0;
        size_t need = old + strlen(path) * 2 + 2;
        char *grown = need < 65536 ? realloc(app->notes, need) : NULL;
        if (!grown) {
            snprintf(app->message, sizeof app->message, "%s", _("Out of memory"));
            break;
        }
        char *at = grown + old;
        for (const char *p = path; *p; p++) {
            if (*p == '$')
                *at++ = '$';
            *at++ = *p;
        }
        *at++ = '\n';
        *at = 0;
        app->notes = grown;
        app->saved_id = -1;
        app->modified = true;
        break;
    }
    case CMD_EXPORTGIF:
        bad = !parse_number(d.values[1], 20, 60000, &a) || !parse_number(d.values[2], 0, 1, &b);
        if (!bad)
            export_gif(app, path, a, b != 0);
        break;
    case CMD_RUNFILE:
        script_run_file(app, path);
        break;
    case CMD_COPYTO:
        if (app->sel.active)
            snprintf(app->message, sizeof app->message,
                     io_save(app->sel.img, path) ? _("Wrote %.120s") : _("Cannot write %.120s"),
                     path);
        break;
    case CMD_PASTEFROM: {
        Image *img = io_load(path);
        if (img)
            paste_image(app, img);
        else
            snprintf(app->message, sizeof app->message, _("Cannot open %.120s"), path);
        img_free(img);
        break;
    }
    case CMD_GRAPH_REPORT:
        save_report(app, path);
        break;
    case CMD_GRAPH_SOURCE:
        graph_source(app, SRC_FILES, path);
        break;
    case CMD_SCENE_OP:
        scene_file(app, app->ms.file_op, path);
        break;
    case CMD_MESH_IMPORT:
        mesh_import(app, path);
        break;
    case CMD_LAYER_PROPS:
        bad = !parse_number(d.values[1], 0, 100, &a);
        if (!bad)
            apply_layer_props(app, d.values[0], a);
        break;
    case CMD_QUIT:
        app->quit = true;
        break;
    case CMD_GRID:
        bad = !parse_number(d.values[0], 2, 512, &a);
        if (!bad) {
            app->grid_size = (int)a;
            app->grid = true;
        }
        break;
    case CMD_STRETCH:
        bad = !parse_number(d.values[0], 1, 1000, &a) || !parse_number(d.values[1], 1, 1000, &b) ||
              !parse_number(d.values[2], -80, 80, &c) || !parse_number(d.values[3], -80, 80, &e);
        if (bad)
            break;
        if (a != 100 || b != 100)
            transform(app, CMD_STRETCH, a, b);
        if (c != 0 || e != 0) {
            app_finish_pending(app);
            transform(app, CMD_ATTRIBUTES, c, e);
        }
        break;
    case CMD_DPI:
        bad = !parse_number(d.values[0], 1, 4800, &a);
        if (!bad)
            app->dpi = a;
        break;
    case CMD_EDITFG:
    case CMD_EDITBG: {
        uint32_t color;
        bad = !dialog_color(&d, &color);
        if (!bad)
            *(d.command == CMD_EDITFG ? &app->fg : &app->bg) = color;
        break;
    }
    case CMD_TOOL:
        bad = !parse_number(d.values[1], 1, 32, &a);
        if (!bad && d.values[0][0] && app_writable(app)) {
            app_checkpoint(app);
            app->painting = true;
            draw_text(app->image, app->start.x, app->start.y, d.values[0], (int)a, app->fg);
            app_touch(app);
        }
        break;
    default:
        break;
    }
    if (bad)
        snprintf(app->message, sizeof app->message, "%s", _("Invalid value, nothing changed"));
}

void app_key(App *app, int key, unsigned mods)
{
    if (app->dialog.active) {
        if (key == KEY_ESCAPE)
            app_dialog_cancel(app);
        else if (key == KEY_ENTER)
            app_dialog_submit(app);
        return;
    }
    if (key == KEY_ESCAPE && (app->shot || app->pick_wait)) {
        pick_close(app);
        return;
    }
    if (key == KEY_ESCAPE && app->ribbon_open) {
        app->ribbon_open = 0;
        return;
    }
    if (!(mods & MOD_CTRL) && help_key(app, key))
        return;
    if (!(mods & MOD_CTRL) && scene_key(app, key))
        return;
    if ((mods & MOD_CTRL) && key < 0x100 && tolower(key) == 's' && help_save(app))
        return;
    if (mods & MOD_CTRL) {
        static const struct {
            char key;
            Command cmd;
        } map[] = {
            {'n', CMD_NEW},    {'o', CMD_OPEN},      {'s', CMD_SAVE},  {'p', CMD_PRINTDLG},
            {'q', CMD_QUIT},   {'z', CMD_UNDO},      {'y', CMD_REDO},  {'x', CMD_CUT},
            {'c', CMD_COPY},   {'v', CMD_PASTE},     {'a', CMD_SELECTALL},
            {'i', CMD_INVERT}, {'g', CMD_PIXELGRID}, {'r', CMD_RULERS}, {'u', CMD_UNIT},
            {'l', CMD_RUNFILE},
        };
        for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
            if (tolower(key & 0xff) == map[i].key && key < 0x100) {
                app_command(app, map[i].cmd, 0);
                return;
            }
        return;
    }
    int step = (mods & MOD_SHIFT) ? 160 : 32;
    if (key == '+' || key == '=')
        app_command(app, CMD_ZOOMIN, 0);
    else if (key == '-')
        app_command(app, CMD_ZOOMOUT, 0);
    else if (key == '0')
        app_command(app, CMD_ZOOMRESET, 0);
    else if (key == 'x')
        app_command(app, CMD_SWAP, 0);
    else if (key == KEY_DELETE)
        app_command(app, CMD_DELETE, 0);
    else if (key == KEY_ESCAPE)
        cancel_pending(app);
    else if (key == KEY_ENTER)
        app_finish_pending(app);
    else if (key >= KEY_LEFT && key <= KEY_DOWN) {
        app->scroll_x += key == KEY_LEFT ? -step : key == KEY_RIGHT ? step : 0;
        app->scroll_y += key == KEY_UP ? -step : key == KEY_DOWN ? step : 0;
        view_clamp(app);
    }
}

void app_title(const App *app, char *buf, size_t n)
{
    const char *name = app->path[0] ? app->path : _("untitled");
    const char *slash = strrchr(name, '/');
    snprintf(buf, n, "%.200s%s - AthPaint", slash ? slash + 1 : name, app->modified ? " *" : "");
}

void app_status(const App *app, char *buf, size_t n)
{
    if (app->message[0]) {
        snprintf(buf, n, "%s", app->message);
        return;
    }
    char x[24], y[24], w[24], h[24];
    units_format(x, sizeof x, app->unit, app->dpi, app->cursor.x);
    units_format(y, sizeof y, app->unit, app->dpi, app->cursor.y);
    units_format(w, sizeof w, app->unit, app->dpi, app->doc.w);
    units_format(h, sizeof h, app->unit, app->dpi, app->doc.h);
    int len = snprintf(buf, n, "%s | %s,%s | %s %s x %s | %.0f%% | %g DPI | %.30s",
                       _(tool_names[app->tool]), x, y, _("image"), w, h, app->zoom * 100, app->dpi,
                       app->doc.leaf->name);
    bool sizing = app->down && is_drag_shape(app->tool);
    if (len > 0 && (size_t)len < n && (sizing || (app->sel.active && app->sel.img))) {
        int sw = sizing ? abs(app->last.x - app->start.x) + 1 : app->sel.img->w;
        int sh = sizing ? abs(app->last.y - app->start.y) + 1 : app->sel.img->h;
        units_format(w, sizeof w, app->unit, app->dpi, sw);
        units_format(h, sizeof h, app->unit, app->dpi, sh);
        snprintf(buf + len, n - (size_t)len, " | %s %s x %s", sizing ? _("shape") : _("sel"), w, h);
    }
}
