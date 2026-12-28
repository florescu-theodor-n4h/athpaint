#include "app.h"
#include "io.h"
#include "script.h"
#include "view.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

const char *const tool_names[TOOL_COUNT] = {
    "FreeSel", "Select", "Eraser", "Fill", "Pick", "Zoom", "Pencil", "Brush", "Spray",
    "Text", "Line", "Curve", "Rect", "Polygon", "Ellipse", "RRect", "Measure", "Pan",
};

static const uint32_t default_palette[PALETTE_SIZE] = {
    0xff000000, 0xff555555, 0xff0000aa, 0xff00aa00, 0xff00aaaa, 0xffaa0000, 0xffaa00aa,
    0xffaa5500, 0xff000055, 0xff005500, 0xff005555, 0xff550000, 0xff550055, 0xff555500,
    0xffffffff, 0xffaaaaaa, 0xff5555ff, 0xff55ff55, 0xff55ffff, 0xffff5555, 0xffff55ff,
    0xffffff55, 0xffaaaaff, 0xffaaffaa, 0xffaaffff, 0xffffaaaa, 0xffffaaff, 0xffffffaa,
};

bool app_init(App *app, int w, int h)
{
    memset(app, 0, sizeof *app);
    app->image = img_new(w, h, 0xffffffff);
    if (!app->image)
        return false;
    memcpy(app->palette, default_palette, sizeof default_palette);
    app->tool = app->prev_tool = TOOL_PENCIL;
    app->fg = 0xff000000;
    app->bg = 0xffffffff;
    app->size = 4;
    app->opaque = true;
    app->zoom = 1;
    app->rulers = true;
    app->dpi = 96;
    app->view_w = 640;
    app->view_h = 480;
    app->docks[PANEL_TOOLS] = (Dock){DOCK_LEFT, true, 60, 60};
    app->docks[PANEL_OPTIONS] = (Dock){DOCK_LEFT, true, 80, 80};
    app->docks[PANEL_COLORS] = (Dock){DOCK_BOTTOM, true, 100, 100};
    app->docks[PANEL_TURTLE] = (Dock){DOCK_RIGHT, true, 120, 120};
    app->docks[PANEL_MEASURE] = (Dock){DOCK_RIGHT, true, 140, 140};
    return true;
}

static void clear_stack(Image **stack, int *n)
{
    for (int i = 0; i < *n; i++)
        img_free(stack[i]);
    *n = 0;
}

static void drop_selection(App *app)
{
    img_free(app->sel.img);
    img_free(app->sel.mask);
    memset(&app->sel, 0, sizeof app->sel);
}

void app_free(App *app)
{
    clear_stack(app->undo, &app->nundo);
    clear_stack(app->redo, &app->nredo);
    drop_selection(app);
    img_free(app->image);
    img_free(app->base);
    img_free(app->clip);
    memset(app, 0, sizeof *app);
}

static void push(Image **stack, int *n, Image *img)
{
    if (!img)
        return;
    if (*n == UNDO_LIMIT) {
        img_free(stack[0]);
        memmove(stack, stack + 1, (UNDO_LIMIT - 1) * sizeof *stack);
        (*n)--;
    }
    stack[(*n)++] = img;
}

void app_checkpoint(App *app)
{
    img_free(app->base);
    app->base = img_clone(app->image);
    push(app->undo, &app->nundo, img_clone(app->image));
    clear_stack(app->redo, &app->nredo);
}

void app_touch(App *app)
{
    Rect r;
    if (app->nundo && img_diff_bounds(app->undo[app->nundo - 1], app->image, &r)) {
        app->change = r;
        app->has_change = true;
        app->modified = true;
    }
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
            if (app->opaque || c != app->bg)
                img_set(dst, s->x + x, s->y + y, c);
        }
}

static void lift_selection(App *app, bool copy)
{
    Selection *s = &app->sel;
    if (s->lifted)
        return;
    app_checkpoint(app);
    if (!copy)
        for (int y = 0; y < s->img->h; y++)
            for (int x = 0; x < s->img->w; x++)
                if (!s->mask || img_get(s->mask, x, y))
                    img_set(app->image, s->x + x, s->y + y, app->bg);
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
    Image *img = img_new(x1 - x0, y1 - y0, app->bg);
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
}

static bool building_shape(const App *app)
{
    return (app->tool == TOOL_POLYGON && app->npoly > 0) || app->curve_stage;
}

static void cancel_pending(App *app)
{
    bool dragging = app->down && (app->tool == TOOL_LINE || app->tool == TOOL_RECT ||
                                  app->tool == TOOL_ELLIPSE || app->tool == TOOL_ROUNDED);
    if (building_shape(app) || dragging) {
        restore_base(app);
        if (app->nundo)
            img_free(app->undo[--app->nundo]);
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
                draw_replace_color(app->image, x, y, size, app->fg, app->bg);
            else
                draw_stamp(app->image, x, y, size, BRUSH_SQUARE, app->bg);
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
        to = constrain(app->start, to, app->tool == TOOL_LINE);
    restore_base(app);
    if (app->tool == TOOL_LINE)
        draw_line(app->image, app->start, to, line_width(app), BRUSH_ROUND, line);
    else if (app->tool == TOOL_RECT)
        draw_rectangle(app->image, app->start, to, app->shape_mode, line_width(app), line, fill);
    else if (app->tool == TOOL_ELLIPSE)
        draw_ellipse(app->image, app->start, to, app->shape_mode, line_width(app), line, fill);
    else
        draw_rounded(app->image, app->start, to, app->shape_mode, line_width(app), line, fill);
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

static void select_pointer(App *app, PointerPhase phase, Point p, unsigned mods)
{
    Selection *s = &app->sel;
    if (phase == PTR_DOWN) {
        if (s->active && rect_contains((Rect){s->x, s->y, s->img->w, s->img->h}, p.x, p.y)) {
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
    if (app->dialog.active || phase == PTR_MOVE) {
        if (!app->dialog.active && app->tool == TOOL_POLYGON && app->npoly > 0)
            polygon_pointer(app, PTR_MOVE, p);
        return;
    }
    if (phase == PTR_DOWN) {
        if (app->down)
            return;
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
        if (phase == PTR_DOWN)
            app_checkpoint(app);
        shape(app, p, mods);
        if (phase == PTR_UP)
            app_touch(app);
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
            if (button == 3)
                app->bg = img_get(app->image, x, y);
            else
                app->fg = img_get(app->image, x, y);
        }
        if (phase == PTR_UP)
            app->tool = app->prev_tool;
        break;
    case TOOL_ZOOM:
        if (phase == PTR_DOWN) {
            int vx, vy;
            view_from_image(app, x, y, &vx, &vy);
            app_zoom_to(app, button == 3 ? app->zoom / 2 : app->zoom * 2, vx, vy);
        }
        break;
    case TOOL_TEXT:
        if (phase == PTR_DOWN) {
            app->down = false;
            open_dialog(app, CMD_TOOL, "Text", "Text is drawn at the clicked point.");
            add_field(app, "Text", "");
            add_number(app, "Scale", 2);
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

void app_tick(App *app)
{
    if (app->down && app->tool == TOOL_AIRBRUSH && !app->dialog.active)
        stroke(app, app->last, app->last);
}

void app_zoom_to(App *app, int zoom, int view_x, int view_y)
{
    if (zoom < 1)
        zoom = 1;
    if (zoom > 32)
        zoom = 32;
    int ruler = app->rulers ? RULER_SIZE : 0;
    double ix = (view_x - ruler + app->scroll_x) / app->zoom;
    double iy = (view_y - ruler + app->scroll_y) / app->zoom;
    app->zoom = zoom;
    app->scroll_x = ix * zoom - (view_x - ruler);
    app->scroll_y = iy * zoom - (view_y - ruler);
    view_clamp(app);
}

bool app_open(App *app, const char *path)
{
    Image *img = io_load(path);
    if (!img) {
        snprintf(app->message, sizeof app->message, "Cannot open %.120s", path);
        return false;
    }
    drop_selection(app);
    clear_stack(app->undo, &app->nundo);
    clear_stack(app->redo, &app->nredo);
    img_replace(app->image, img);
    app->npoly = app->curve_stage = 0;
    app->has_change = app->modified = false;
    app->scroll_x = app->scroll_y = 0;
    snprintf(app->path, sizeof app->path, "%s", path);
    snprintf(app->message, sizeof app->message, "Opened %.120s", path);
    return true;
}

bool app_save(App *app, const char *path)
{
    app_finish_pending(app);
    if (!io_save(app->image, path)) {
        snprintf(app->message, sizeof app->message, "Cannot save %.100s (png, bmp, ppm)", path);
        return false;
    }
    snprintf(app->path, sizeof app->path, "%s", path);
    snprintf(app->message, sizeof app->message, "Saved %.120s", path);
    app->modified = false;
    return true;
}

static void history_step(App *app, Image **from, int *nfrom, Image **to, int *nto)
{
    if (!*nfrom)
        return;
    push(to, nto, img_clone(app->image));
    Image *img = from[--*nfrom];
    Rect r;
    if (img_diff_bounds(app->image, img, &r)) {
        app->change = r;
        app->has_change = true;
    }
    img_replace(app->image, img);
    app->modified = true;
    view_clamp(app);
}

static void transform(App *app, Command cmd, double a, double b)
{
    bool sel = app->sel.active;
    if (!sel)
        app_finish_pending(app);
    if (sel)
        lift_selection(app, false);
    else
        app_checkpoint(app);
    Image *src = sel ? app->sel.img : app->image;
    Image *mask = sel ? app->sel.mask : NULL;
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
        snprintf(app->message, sizeof app->message, "Size out of range");
    }
    if (!sel)
        app_touch(app);
    view_clamp(app);
}

static void skew(App *app, double dx, double dy)
{
    if (dx == 0 && dy == 0)
        return;
    app_finish_pending(app);
    app_checkpoint(app);
    if (!img_replace(app->image, img_skewed(app->image, dx, dy, app->bg)))
        snprintf(app->message, sizeof app->message, "Skew out of range");
    app_touch(app);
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
                    img_set(app->clip, x, y, app->bg);
}

static void paste_image(App *app, const Image *src)
{
    app_finish_pending(app);
    Image *img = img_clone(src);
    if (!img)
        return;
    app_checkpoint(app);
    if (img->w > app->image->w || img->h > app->image->h) {
        int w = img->w > app->image->w ? img->w : app->image->w;
        int h = img->h > app->image->h ? img->h : app->image->h;
        img_replace(app->image, img_resized(app->image, w, h, app->bg));
    }
    app->tool = TOOL_SELECT;
    app->sel = (Selection){img, NULL, (int)(app->scroll_x / app->zoom),
                           (int)(app->scroll_y / app->zoom), true, true};
    app->modified = true;
}

static void delete_selection(App *app)
{
    if (!app->sel.active)
        return;
    lift_selection(app, false);
    drop_selection(app);
    app_touch(app);
}

static void new_dialog(App *app)
{
    open_dialog(app, CMD_NEW, "New image",
                app->modified ? "Unsaved changes will be lost." : "Size in pixels.");
    add_number(app, "Width", app->image->w);
    add_number(app, "Height", app->image->h);
}

static void path_dialog(App *app, Command cmd, const char *title, const char *message,
                        const char *value)
{
    open_dialog(app, cmd, title, message);
    add_field(app, "Path", value);
}

static void color_dialog(App *app, Command cmd, uint32_t color)
{
    char hex[16];
    snprintf(hex, sizeof hex, "#%06x", (unsigned)(color & 0xffffffu));
    open_dialog(app, cmd, cmd == CMD_EDITFG ? "Foreground colour" : "Background colour",
                "Enter #rrggbb.");
    add_field(app, "Colour", hex);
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
        app->prev_tool = app->tool;
        app->tool = (Tool)arg;
        break;
    case CMD_FG:
        if (arg >= 0 && arg < PALETTE_SIZE)
            app->fg = app->palette[arg];
        break;
    case CMD_SIZE:
        if (arg >= 1 && arg <= 64)
            app->size = arg;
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
        path_dialog(app, CMD_OPEN, "Open",
                    app->modified ? "Unsaved changes will be lost." : "PNG or BMP file.",
                    app->path);
        break;
    case CMD_SAVE:
        if (app->path[0])
            app_save(app, app->path);
        else
            path_dialog(app, CMD_SAVEAS, "Save as", "PNG, BMP or PPM file.", "untitled.png");
        break;
    case CMD_SAVEAS:
        path_dialog(app, CMD_SAVEAS, "Save as", "PNG, BMP or PPM file.",
                    app->path[0] ? app->path : "untitled.png");
        break;
    case CMD_PRINT: {
        char msg[200];
        snprintf(msg, sizeof msg, "PostScript at true size: %.2f x %.2f cm at %g DPI.",
                 app->image->w / units_px(UNIT_CM, app->dpi),
                 app->image->h / units_px(UNIT_CM, app->dpi), app->dpi);
        path_dialog(app, CMD_PRINT, "Print to file", msg, "print.ps");
        break;
    }
    case CMD_RUNFILE:
        path_dialog(app, CMD_RUNFILE, "Run Lua script", "Scripts run in a sandbox.", "");
        break;
    case CMD_COPYTO:
        if (app->sel.active)
            path_dialog(app, CMD_COPYTO, "Copy to", "Save selection as.", "selection.png");
        break;
    case CMD_PASTEFROM:
        path_dialog(app, CMD_PASTEFROM, "Paste from", "PNG or BMP file.", "");
        break;
    case CMD_QUIT:
        app_finish_pending(app);
        if (app->modified)
            open_dialog(app, CMD_QUIT, "Quit", "Discard unsaved changes and quit?");
        else
            app->quit = true;
        break;
    case CMD_UNDO:
        if (building_shape(app)) {
            cancel_pending(app);
            break;
        }
        app_finish_pending(app);
        history_step(app, app->undo, &app->nundo, app->redo, &app->nredo);
        break;
    case CMD_REDO:
        app_finish_pending(app);
        history_step(app, app->redo, &app->nredo, app->undo, &app->nundo);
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
    case CMD_PASTE:
        if (app->clip)
            paste_image(app, app->clip);
        break;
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
        open_dialog(app, CMD_STRETCH, "Stretch and skew",
                    "Percent stretches the selection or image. Skew applies to the image.");
        add_number(app, "Width %", 100);
        add_number(app, "Height %", 100);
        add_number(app, "Skew X deg", 0);
        add_number(app, "Skew Y deg", 0);
        break;
    case CMD_ATTRIBUTES:
        app_finish_pending(app);
        open_dialog(app, CMD_ATTRIBUTES, "Attributes", "Canvas size and print resolution.");
        add_number(app, "Width", app->image->w);
        add_number(app, "Height", app->image->h);
        add_number(app, "DPI", app->dpi);
        break;
    case CMD_CLEAR:
        app_finish_pending(app);
        app_checkpoint(app);
        img_clear(app->image, app->bg);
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
        open_dialog(app, CMD_DPI, "Resolution", "Dots per inch for rulers and printing.");
        add_number(app, "DPI", app->dpi);
        break;
    case CMD_ZOOMIN:
    case CMD_ZOOMOUT:
        app_zoom_to(app, cmd == CMD_ZOOMIN ? app->zoom * 2 : app->zoom / 2, app->view_w / 2,
                    app->view_h / 2);
        break;
    case CMD_ZOOMRESET:
        app->zoom = 1;
        app->scroll_x = app->scroll_y = 0;
        break;
    case CMD_ABOUT:
        app_info(app, "About AthPaint",
                 "AthPaint 1.0\nA small paint program for X11 and Wayland.\nC11, Athena, wl, Lua.");
        break;
    case CMD_KEYS:
        app_info(app, "Keys",
                 "Ctrl+N O S P Q : new open save print quit\n"
                 "Ctrl+Z Y : undo redo   Ctrl+X C V A : clipboard\n"
                 "Ctrl+I : invert   Ctrl+G : pixel grid\n"
                 "Ctrl+R : rulers   Ctrl+U : units\n"
                 "+ - 0 : zoom   x : swap colours\n"
                 "Middle drag or Pan tool : move canvas");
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
    if (strlen(s) != 6)
        return false;
    for (int i = 0; i < 6; i++)
        if (!isxdigit((unsigned char)s[i]))
            return false;
    *out = 0xff000000u | (uint32_t)strtoul(s, NULL, 16);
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
    if (cmd != CMD_SAVEAS && cmd != CMD_PRINT && cmd != CMD_COPYTO)
        return false;
    if (!strcmp(path, app->path) || !strcmp(path, app->confirmed) || access(path, F_OK) != 0)
        return false;
    snprintf(app->confirmed, sizeof app->confirmed, "%s", path);
    snprintf(app->dialog.message, sizeof app->dialog.message,
             "File exists. Press OK again to overwrite.");
    return true;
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
            Image *img = img_new((int)a, (int)b, app->bg);
            if (!img)
                break;
            drop_selection(app);
            clear_stack(app->undo, &app->nundo);
            clear_stack(app->redo, &app->nredo);
            img_replace(app->image, img);
            app->path[0] = 0;
            app->has_change = app->modified = false;
        } else {
            app->dpi = c;
            if ((int)a != app->image->w || (int)b != app->image->h) {
                app_checkpoint(app);
                img_replace(app->image, img_resized(app->image, (int)a, (int)b, app->bg));
                app_touch(app);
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
                 io_save_postscript(app->image, path, app->dpi) ? "Wrote %.120s"
                                                                : "Cannot write %.120s",
                 path);
        break;
    case CMD_RUNFILE:
        script_run_file(app, path);
        break;
    case CMD_COPYTO:
        if (app->sel.active)
            snprintf(app->message, sizeof app->message,
                     io_save(app->sel.img, path) ? "Wrote %.120s" : "Cannot write %.120s", path);
        break;
    case CMD_PASTEFROM: {
        Image *img = io_load(path);
        if (img)
            paste_image(app, img);
        else
            snprintf(app->message, sizeof app->message, "Cannot open %.120s", path);
        img_free(img);
        break;
    }
    case CMD_QUIT:
        app->quit = true;
        break;
    case CMD_STRETCH:
        bad = !parse_number(d.values[0], 1, 1000, &a) || !parse_number(d.values[1], 1, 1000, &b) ||
              !parse_number(d.values[2], -80, 80, &c) || !parse_number(d.values[3], -80, 80, &e);
        if (bad)
            break;
        if (a != 100 || b != 100)
            transform(app, CMD_STRETCH, a, b);
        skew(app, c, e);
        break;
    case CMD_DPI:
        bad = !parse_number(d.values[0], 1, 4800, &a);
        if (!bad)
            app->dpi = a;
        break;
    case CMD_EDITFG:
    case CMD_EDITBG: {
        uint32_t color;
        bad = !parse_color(d.values[0], &color);
        if (!bad)
            *(d.command == CMD_EDITFG ? &app->fg : &app->bg) = color;
        break;
    }
    case CMD_TOOL:
        bad = !parse_number(d.values[1], 1, 32, &a);
        if (!bad && d.values[0][0]) {
            app_checkpoint(app);
            draw_text(app->image, app->start.x, app->start.y, d.values[0], (int)a, app->fg);
            app_touch(app);
        }
        break;
    default:
        break;
    }
    if (bad)
        snprintf(app->message, sizeof app->message, "Invalid value, nothing changed");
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
    if (mods & MOD_CTRL) {
        static const struct {
            char key;
            Command cmd;
        } map[] = {
            {'n', CMD_NEW},    {'o', CMD_OPEN},      {'s', CMD_SAVE},  {'p', CMD_PRINT},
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
    const char *name = app->path[0] ? app->path : "untitled";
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
    units_format(w, sizeof w, app->unit, app->dpi, app->image->w);
    units_format(h, sizeof h, app->unit, app->dpi, app->image->h);
    int len = snprintf(buf, n, "%s | %s,%s | image %s x %s | %d00%% | %g DPI",
                       tool_names[app->tool], x, y, w, h, app->zoom, app->dpi);
    bool sizing = app->down && app->tool >= TOOL_LINE && app->tool <= TOOL_ROUNDED;
    if (len > 0 && (size_t)len < n && (sizing || (app->sel.active && app->sel.img))) {
        int sw = sizing ? abs(app->last.x - app->start.x) + 1 : app->sel.img->w;
        int sh = sizing ? abs(app->last.y - app->start.y) + 1 : app->sel.img->h;
        units_format(w, sizeof w, app->unit, app->dpi, sw);
        units_format(h, sizeof h, app->unit, app->dpi, sh);
        snprintf(buf + len, n - (size_t)len, " | %s %s x %s", sizing ? "shape" : "sel", w, h);
    }
}
