/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app.h"
#include "check.h"
#include "help.h"
#include "io.h"
#include "png_mini.h"

#include <stdlib.h>
#include <string.h>

static unsigned char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    unsigned char *data = malloc(1 << 22);
    *len = data ? fread(data, 1, 1 << 22, f) : 0;
    fclose(f);
    return data;
}

static bool same(const Image *a, const Image *b)
{
    return a && b && a->w == b->w && a->h == b->h &&
           !memcmp(a->px, b->px, (size_t)a->w * (size_t)a->h * sizeof *a->px);
}

static void test_png(void)
{
    Image *img = img_new(300, 250, 0);
    for (int y = 0; y < img->h; y++)
        for (int x = 0; x < img->w; x++)
            img_set(img, x, y, (uint32_t)(x * 859 + y * 7919) * 2654435761u);
    unsigned char *data = NULL;
    size_t len = 0;
    CHECK(png_mini_encode(img, &data, &len));
    Image *mine = png_mini_decode(data, len);
    Image *library = io_decode_png(data, len);
    CHECK(same(img, mine));
    CHECK(same(img, library));
    CHECK(!png_mini_decode(data, len / 2));
    for (size_t at = 8; at < len && at < 400; at++) {
        data[at] ^= 0x5a;
        img_free(png_mini_decode(data, len));
        data[at] ^= 0x5a;
    }
    free(data);
    img_free(mine);
    img_free(library);
    img_free(img);

    size_t size = 0;
    unsigned char *temple = slurp(TEMPLE_PNG, &size);
    CHECK(temple && size);
    if (!temple)
        return;
    mine = png_mini_decode(temple, size);
    library = io_decode_png(temple, size);
    CHECK(same(mine, library));
    img_free(mine);
    img_free(library);
    free(temple);
}

static void click(App *app, int x, int y, int button)
{
    app_pointer(app, PTR_DOWN, x, y, button, 0);
    app_pointer(app, PTR_UP, x, y, button, 0);
}

static size_t count(const Image *img, Rect r, uint32_t color)
{
    size_t n = 0;
    for (int y = r.y; y < r.y + r.h; y++)
        for (int x = r.x; x < r.x + r.w; x++)
            n += img_get(img, x, y) == color;
    return n;
}

static void test_maze(void)
{
    Image *img = img_new(100, 80, 0xffffffffu);
    Image *mask = img_new(100, 80, 0);
    img_fill_rect(mask, (Rect){10, 10, 60, 40}, 0xffffffffu);
    uint32_t seed = 5;
    CHECK(tool_maze(img, mask, (Rect){10, 10, 60, 40}, 8, 0xff000000u, 0xffff0000u, true, &seed));
    CHECK(count(img, (Rect){0, 0, 100, 80}, 0xffffffffu) < 8000);
    for (int y = 0; y < 80; y++)
        for (int x = 0; x < 100; x++)
            if (!img_get(mask, x, y))
                CHECK(img_get(img, x, y) == 0xffffffffu);
    CHECK(!tool_maze(img, mask, (Rect){0, 0, 4, 4}, 8, 0, 0, false, &seed));
    img_free(img);
    img_free(mask);
}

static void test_app_tools(void)
{
    App app;
    CHECK(app_init(&app, 128, 96));
    Rect box = {20, 20, 60, 50}, all = {0, 0, 128, 96};
    img_fill_rect(app.image, (Rect){19, 19, 62, 52}, 0xff000000u);
    img_fill_rect(app.image, box, 0xffffffffu);
    Image *before = img_clone(app.image);

    app_command(&app, CMD_TOOL, TOOL_WAND);
    click(&app, 40, 40, 1);
    CHECK(app.sel.active && app.sel.x == 20 && app.sel.y == 20);
    CHECK(app.sel.active && app.sel.img->w == 60 && app.sel.img->h == 50);
    app_commit_selection(&app);
    click(&app, 40, 40, 3);
    CHECK(app.sel.active && app.sel.x == 0 && app.sel.img->w == 128);
    app_commit_selection(&app);
    CHECK(same(before, app.image));

    for (int kind = 0; kind < FRAC_COUNT; kind++) {
        app_command(&app, CMD_FRACTAL, kind);
        app_command(&app, CMD_TOOL, TOOL_FRACTAL);
        click(&app, 40, 40, 1);
        size_t outside = 0;
        for (int y = 0; y < 96; y++)
            for (int x = 0; x < 128; x++)
                outside += !rect_contains(box, x, y) && img_get(app.image, x, y) !=
                                                            img_get(before, x, y);
        CHECK(!outside && !same(before, app.image));
        app_command(&app, CMD_UNDO, 0);
        CHECK(same(before, app.image));
    }

    app_command(&app, CMD_TOOL, TOOL_MAZE);
    click(&app, 40, 40, 1);
    CHECK(count(app.image, box, app.fg) > 100);
    CHECK(count(app.image, all, 0xffffffffu) < count(before, all, 0xffffffffu));
    app_command(&app, CMD_UNDO, 0);

    for (int fx = 0; fx < FX_COUNT; fx++) {
        app_command(&app, CMD_EFFECT, fx);
        CHECK(app.image->w == 128);
        app_command(&app, CMD_UNDO, 0);
    }
    app_command(&app, CMD_EFFECT, FX_DARKER);
    CHECK(img_get(app.image, 40, 40) == 0xffe7e7e7u);
    app.fg = 0x80ff0000u;
    app_command(&app, CMD_EFFECT, FX_BRIGHTER);
    CHECK(img_get(app.image, 40, 40) == 0xffffffffu);

    app.fg = 0xff000000u;
    app_command(&app, CMD_GRID, 1);
    CHECK(app.snap && app.grid);
    app_command(&app, CMD_TOOL, TOOL_RECT);
    Point p = app_snap(&app, (Point){23, 41});
    CHECK(p.x == 16 && p.y == 48);
    app_command(&app, CMD_TOOL, TOOL_PENCIL);
    p = app_snap(&app, (Point){23, 41});
    CHECK(p.x == 23 && p.y == 41);
    app_command(&app, CMD_GRID, 2);
    snprintf(app.dialog.values[0], sizeof app.dialog.values[0], "24");
    app_dialog_submit(&app);
    CHECK(app.grid_size == 24);
    img_free(before);
    app_free(&app);
}

int main(void)
{
    test_png();
    test_maze();
    test_app_tools();
    CHECK(help_about_picture() && help_about_picture()->w == ABOUT_W);
    return CHECK_RESULT();
}
