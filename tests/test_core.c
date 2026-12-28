/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app.h"
#include "check.h"
#include "io.h"
#include "view.h"

#include <string.h>

#define BLACK 0xff000000u
#define WHITE 0xffffffffu

static void drag(App *app, int x0, int y0, int x1, int y1)
{
    app_pointer(app, PTR_DOWN, x0, y0, 1, 0);
    app_pointer(app, PTR_DRAG, x1, y1, 1, 0);
    app_pointer(app, PTR_UP, x1, y1, 1, 0);
}

static void test_tools_and_undo(void)
{
    App app;
    CHECK(app_init(&app, 64, 64));
    drag(&app, 2, 2, 20, 2);
    CHECK(img_get(app.image, 10, 2) == BLACK);
    CHECK(app.modified && app.change.w == 19 && app.change.h == 1);
    app_command(&app, CMD_UNDO, 0);
    CHECK(img_get(app.image, 10, 2) == WHITE);
    app_command(&app, CMD_REDO, 0);
    CHECK(img_get(app.image, 10, 2) == BLACK);

    app_command(&app, CMD_TOOL, TOOL_RECT);
    drag(&app, 10, 10, 30, 30);
    CHECK(img_get(app.image, 10, 20) == BLACK && img_get(app.image, 20, 20) == WHITE);
    app_command(&app, CMD_TOOL, TOOL_FILL);
    app.fg = 0xff0000aa;
    drag(&app, 20, 20, 20, 20);
    CHECK(img_get(app.image, 20, 20) == 0xff0000aa && img_get(app.image, 40, 40) == WHITE);

    for (int t = TOOL_ERASER; t < TOOL_COUNT; t++) {
        app_command(&app, CMD_TOOL, t);
        drag(&app, 5, 40, 40, 50);
        if (app.dialog.active)
            app_dialog_cancel(&app);
    }
    app_free(&app);
}

static void test_polygon_and_curve(void)
{
    App app;
    CHECK(app_init(&app, 64, 64));
    app_command(&app, CMD_TOOL, TOOL_POLYGON);
    drag(&app, 10, 10, 50, 10);
    drag(&app, 50, 50, 50, 50);
    drag(&app, 10, 10, 10, 10);
    CHECK(app.npoly == 0 && img_get(app.image, 30, 30) == BLACK);
    app_command(&app, CMD_CLEAR, 0);
    app_command(&app, CMD_TOOL, TOOL_CURVE);
    drag(&app, 5, 32, 60, 32);
    drag(&app, 20, 0, 20, 0);
    drag(&app, 40, 63, 40, 63);
    CHECK(app.curve_stage == 0 && img_get(app.image, 5, 32) == BLACK);
    app_command(&app, CMD_UNDO, 0);
    CHECK(img_get(app.image, 5, 32) == WHITE);
    app_free(&app);
}

static void test_selection_and_clipboard(void)
{
    App app;
    CHECK(app_init(&app, 64, 64));
    img_fill_rect(app.image, (Rect){0, 0, 8, 8}, BLACK);
    app_command(&app, CMD_TOOL, TOOL_SELECT);
    drag(&app, 0, 0, 8, 8);
    CHECK(app.sel.active);
    drag(&app, 2, 2, 22, 22);
    app_command(&app, CMD_TOOL, TOOL_PENCIL);
    CHECK(img_get(app.image, 0, 0) == WHITE && img_get(app.image, 24, 24) == BLACK);

    app_command(&app, CMD_SELECTALL, 0);
    app_command(&app, CMD_COPY, 0);
    app_command(&app, CMD_DELETE, 0);
    CHECK(img_get(app.image, 24, 24) == WHITE);
    app_command(&app, CMD_PASTE, 0);
    app_finish_pending(&app);
    CHECK(img_get(app.image, 24, 24) == BLACK);

    app_command(&app, CMD_TOOL, TOOL_FREESELECT);
    app_pointer(&app, PTR_DOWN, 18, 18, 1, 0);
    app_pointer(&app, PTR_DRAG, 40, 18, 1, 0);
    app_pointer(&app, PTR_DRAG, 40, 40, 1, 0);
    app_pointer(&app, PTR_UP, 18, 40, 1, 0);
    CHECK(app.sel.active && app.sel.mask);
    app_command(&app, CMD_INVERT, 0);
    app_finish_pending(&app);
    CHECK(img_get(app.image, 24, 24) == WHITE && img_get(app.image, 50, 50) == WHITE);
    app_free(&app);
}

static void test_dialogs_protect_work(void)
{
    App app;
    CHECK(app_init(&app, 32, 32));
    drag(&app, 1, 1, 5, 5);
    app_command(&app, CMD_QUIT, 0);
    CHECK(!app.quit && app.dialog.active);
    app_dialog_cancel(&app);
    app_command(&app, CMD_NEW, 0);
    CHECK(strstr(app.dialog.message, "lost") != NULL);
    strcpy(app.dialog.values[0], "junk");
    app_dialog_submit(&app);
    CHECK(app.image->w == 32 && app.modified);
    app_command(&app, CMD_STRETCH, 0);
    strcpy(app.dialog.values[0], "200");
    app_dialog_submit(&app);
    CHECK(app.image->w == 64 && app.image->h == 32);
    app_command(&app, CMD_EDITFG, 0);
    strcpy(app.dialog.values[0], "#12abEF");
    app_dialog_submit(&app);
    CHECK(app.fg == 0xff12abefu);
    app_free(&app);
}

static void test_cancel_keeps_history(void)
{
    App app;
    CHECK(app_init(&app, 32, 32));
    drag(&app, 1, 1, 9, 1);
    app_command(&app, CMD_TOOL, TOOL_FREESELECT);
    app_pointer(&app, PTR_DOWN, 2, 2, 1, 0);
    app_pointer(&app, PTR_DRAG, 20, 20, 1, 0);
    app_key(&app, KEY_ESCAPE, 0);
    CHECK(app.hist.count == 2 && img_get(app.image, 5, 1) == BLACK);
    app_free(&app);
}

static void test_overwrite_needs_confirmation(void)
{
    App app;
    CHECK(app_init(&app, 8, 8));
    CHECK(io_save(app.image, "keep.png"));
    drag(&app, 0, 0, 7, 7);
    app_command(&app, CMD_SAVEAS, 0);
    strcpy(app.dialog.values[0], "keep.png");
    app_dialog_submit(&app);
    CHECK(app.dialog.active && app.modified);
    app_dialog_submit(&app);
    CHECK(!app.dialog.active && !app.modified);
    remove("keep.png");
    app_free(&app);
}

static void test_transforms(void)
{
    Image *a = img_new(3, 2, WHITE);
    img_set(a, 0, 0, BLACK);
    Image *r = img_rotated(a, 1);
    CHECK(r->w == 2 && r->h == 3 && img_get(r, 1, 0) == BLACK);
    Image *f = img_flipped(a, true);
    CHECK(img_get(f, 2, 0) == BLACK);
    Image *k = img_skewed(a, 45, 0, WHITE);
    CHECK(k && k->w > a->w && k->h == a->h);
    CHECK(img_new(0, 1, 0) == NULL && img_new(IMG_MAX_SIDE + 1, 1, 0) == NULL);
    img_free(a);
    img_free(r);
    img_free(f);
    img_free(k);
}

static void test_files(void)
{
    static const char *const names[] = {"t.png", "t.bmp"};
    Image *a = img_new(5, 3, WHITE);
    img_set(a, 4, 2, 0xff123456u);
    for (int i = 0; i < 2; i++) {
        CHECK(io_save(a, names[i]));
        Image *b = io_load(names[i]);
        CHECK(b && b->w == 5 && b->h == 3 && img_get(b, 4, 2) == 0xff123456u);
        img_free(b);
        remove(names[i]);
    }
    CHECK(io_save(a, "t.ppm"));
    CHECK(io_save_postscript(a, "t.ps", 72));
    FILE *f = fopen("t.ps", "r");
    char text[256] = {0};
    CHECK(f && fread(text, 1, sizeof text - 1, f) > 0);
    CHECK(strstr(text, "5.0000 3.0000 scale") != NULL);
    if (f)
        fclose(f);
    CHECK(!io_save(a, "t.xyz") && !io_load("missing.png"));
    remove("t.ppm");
    remove("t.ps");
    img_free(a);
}

static void test_units_and_dock(void)
{
    char buf[32];
    units_format(buf, sizeof buf, UNIT_IN, 96, 48);
    CHECK(!strcmp(buf, "0.50in"));
    units_format(buf, sizeof buf, UNIT_CM, 254, 100);
    CHECK(!strcmp(buf, "1.00cm"));
    CHECK(units_ruler_step(UNIT_PX, 96, 1, 48) == 50);
    CHECK(units_ruler_step(UNIT_IN, 96, 1, 48) == 0.5);
    Rect area = {0, 0, 800, 600};
    CHECK(dock_drop_side(area, 5, 300) == DOCK_LEFT);
    CHECK(dock_drop_side(area, 795, 300) == DOCK_RIGHT);
    CHECK(dock_drop_side(area, 400, 5) == DOCK_TOP);
    CHECK(dock_drop_side(area, 400, 595) == DOCK_BOTTOM);
    CHECK(dock_drop_side(area, 400, 300) == DOCK_FLOAT);
}

static void test_view(void)
{
    App app;
    CHECK(app_init(&app, 400, 400));
    view_resize(&app, 200, 200);
    app_zoom_to(&app, 4, 100, 100);
    int ix, iy, vx, vy;
    view_from_image(&app, 30, 40, &vx, &vy);
    view_to_image(&app, vx + 1, vy + 1, &ix, &iy);
    CHECK(ix == 30 && iy == 40);
    view_wheel(&app, 50, 50, 0, 1, 0);
    double before = app.scroll_y;
    CHECK(view_tick(&app) && app.scroll_y > before);
    for (int i = 0; i < 100; i++)
        view_tick(&app);
    CHECK(!view_tick(&app));
    double x = app.scroll_x;
    view_input(&app, PTR_DOWN, 100, 100, 2, 0);
    view_input(&app, PTR_DRAG, 80, 100, 2, 0);
    view_input(&app, PTR_UP, 80, 100, 2, 0);
    CHECK(app.scroll_x > x && !app.modified);
    Image *out = img_new(200, 200, 0);
    app.unit_grid = app.pixel_grid = app.thumbnail = true;
    app.unit = UNIT_CM;
    view_render(&app, out);
    img_free(out);
    app_free(&app);
}

int main(void)
{
    test_tools_and_undo();
    test_polygon_and_curve();
    test_selection_and_clipboard();
    test_dialogs_protect_work();
    test_cancel_keeps_history();
    test_overwrite_needs_confirmation();
    test_transforms();
    test_files();
    test_units_and_dock();
    test_view();
    return CHECK_RESULT();
}
