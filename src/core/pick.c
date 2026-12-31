/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "pick.h"
#include "draw.h"

#include <stdio.h>

#define DELAY_TICKS 90
#define LENS 9
#define LENS_ZOOM 10

void pick_start(App *app)
{
    if (!app->screen.grab) {
        snprintf(app->message, sizeof app->message, "%s", _("Screen capture is not available"));
        return;
    }
    pick_close(app);
    app_finish_pending(app);
    app->pick_wait = DELAY_TICKS;
    snprintf(app->message, sizeof app->message, "%s",
             _("Show the window you want. Grabbing in 3 seconds..."));
}

void pick_close(App *app)
{
    img_free(app->shot);
    app->shot = NULL;
    app->pick_wait = 0;
}

bool pick_tick(App *app)
{
    if (!app->pick_wait || --app->pick_wait)
        return false;
    Image *grabbed = NULL;
    if (app->screen.grab && app->screen.grab(app->screen.ud, &grabbed) && grabbed) {
        app->shot = grabbed;
        snprintf(app->message, sizeof app->message, "%s",
                 _("Click a color. Right click for background. Esc leaves."));
    } else {
        img_free(grabbed);
        snprintf(app->message, sizeof app->message, "%s", _("Screen capture failed"));
    }
    return true;
}

static double fit(const App *app, int *ox, int *oy)
{
    double sx = (double)app->view_w / app->shot->w, sy = (double)app->view_h / app->shot->h;
    double k = sx < sy ? sx : sy;
    k = k > 1 ? 1 : k;
    *ox = (app->view_w - (int)(app->shot->w * k)) / 2;
    *oy = (app->view_h - (int)(app->shot->h * k)) / 2;
    return k;
}

static bool sample(const App *app, int vx, int vy, int *x, int *y)
{
    int ox, oy;
    double k = fit(app, &ox, &oy);
    *x = (int)((vx - ox) / k);
    *y = (int)((vy - oy) / k);
    return vx >= ox && vy >= oy && *x < app->shot->w && *y < app->shot->h;
}

void pick_render(const App *app, Image *out)
{
    int ox, oy;
    double k = fit(app, &ox, &oy);
    img_clear(out, 0xff555555);
    for (int y = oy < 0 ? 0 : oy; y < out->h; y++) {
        int from = (int)((y - oy) / k);
        if (from >= app->shot->h)
            break;
        for (int x = ox < 0 ? 0 : ox; x < out->w; x++) {
            int at = (int)((x - ox) / k);
            if (at >= app->shot->w)
                break;
            img_set(out, x, y, app->shot->px[(size_t)from * (size_t)app->shot->w + (size_t)at]);
        }
    }
    int cx, cy;
    if (!sample(app, app->pick_x, app->pick_y, &cx, &cy))
        return;
    int side = LENS * LENS_ZOOM;
    int left = app->pick_x + 16, top = app->pick_y + 16;
    left = left + side + 4 > out->w ? app->pick_x - side - 16 : left;
    top = top + side + 18 > out->h ? app->pick_y - side - 30 : top;
    img_fill_rect(out, (Rect){left - 2, top - 2, side + 4, side + 18}, 0xff0000aa);
    for (int y = 0; y < LENS; y++)
        for (int x = 0; x < LENS; x++)
            img_fill_rect(out,
                          (Rect){left + x * LENS_ZOOM, top + y * LENS_ZOOM, LENS_ZOOM, LENS_ZOOM},
                          img_get(app->shot, cx + x - LENS / 2, cy + y - LENS / 2));
    img_fill_rect(out,
                  (Rect){left + LENS / 2 * LENS_ZOOM, top + LENS / 2 * LENS_ZOOM, LENS_ZOOM, 1},
                  0xffffffff);
    char hex[16];
    snprintf(hex, sizeof hex, "#%06x", (unsigned)(img_get(app->shot, cx, cy) & 0xffffffu));
    draw_text(out, left + 2, top + side + 4, hex, 1, 0xffffff55);
}

void pick_input(App *app, PointerPhase phase, int vx, int vy, int button)
{
    app->pick_x = vx;
    app->pick_y = vy;
    int x, y;
    if (phase != PTR_DOWN || !sample(app, vx, vy, &x, &y))
        return;
    uint32_t color = img_get(app->shot, x, y) | 0xff000000u;
    *(button == 3 ? &app->bg : &app->fg) = color;
    app_add_color(app, color);
    pick_close(app);
    snprintf(app->message, sizeof app->message, _("Picked #%06x"),
             (unsigned)(color & 0xffffffu));
}
