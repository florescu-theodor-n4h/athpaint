/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app.h"
#include "check.h"
#include "config.h"
#include "doldoc.h"
#include "help.h"
#include "io.h"
#include "ui.h"
#include "units.h"
#include "view.h"

#include <string.h>
#include <time.h>
#include <unistd.h>

static void drag(App *app, int x0, int y0, int x1, int y1)
{
    view_input(app, PTR_DOWN, x0, y0, 1, 0);
    view_input(app, PTR_DRAG, x1, y1, 1, 0);
    view_input(app, PTR_UP, x1, y1, 1, 0);
}

static bool click_link(App *app, const char *target)
{
    Rect r;
    if (!help_link_rect(app, target, &r))
        return false;
    view_input(app, PTR_DOWN, r.x, r.y, 1, 0);
    view_input(app, PTR_UP, r.x, r.y, 1, 0);
    return true;
}

static void test_library(void)
{
    static const char src[] = "$TR,\"Tree\"$\n$ID,2$$LK,\"inner\",A=\"FI:a.DD\"$\n$ID,-2$"
                              "after $$5\n$FG,RED$red$FG$ $AN,\"\",A=\"here\"$\n";
    DolDoc *doc = doldoc_parse(src, sizeof src - 1);
    CHECK(doc != NULL);
    doldoc_layout(doc, 400);
    int closed = doldoc_height(doc);
    CHECK(doldoc_find_y(doc, "inner") < 0);
    CHECK(doldoc_find_y(doc, "after") > 0 && doldoc_find_y(doc, "red") > 0);
    CHECK(doldoc_find_y(doc, "$") > 0);
    CHECK(doldoc_anchor_y(doc, "here") > 0);
    const char *target;
    CHECK(doldoc_click(doc, 8, 6, &target) == DOLDOC_HIT_TREE);
    doldoc_layout(doc, 400);
    CHECK(doldoc_height(doc) > closed);
    int y = doldoc_find_y(doc, "inner");
    CHECK(y > 0);
    CHECK(doldoc_at(doc, 6 + 2 * DOLDOC_CHAR_W + 2, y + 3, &target) == DOLDOC_HIT_LINK);
    CHECK(target && !strcmp(target, "FI:a.DD"));
    doldoc_free(doc);

    FILE *f = tmpfile();
    CHECK(f != NULL);
    DolDocBin bin = {7, (const unsigned char *)"data\0more", 9};
    CHECK(doldoc_write(f, "text", 4, &bin, 1));
    char buf[64];
    rewind(f);
    size_t len = fread(buf, 1, sizeof buf, f);
    fclose(f);
    DolDoc *back = doldoc_parse(buf, len);
    size_t size = 0;
    const unsigned char *data = doldoc_bin(back, 7, &size);
    CHECK(data && size == 9 && !memcmp(data, "data\0more", 9));
    CHECK(!strcmp(doldoc_text(back, NULL), "text"));
    doldoc_free(back);

    static const char broken[] = "$$$\"unterminated $LK,\"x\" $TR$ $BM,BI=9$ $ID,-99999$x\0\1";
    DolDoc *bad = doldoc_parse(broken, sizeof broken - 1);
    doldoc_layout(bad, 10);
    DolDocImage page = {32, 32, (uint32_t[32 * 32]){0}};
    doldoc_render(bad, &page, 0, 0, 32, 32, 0);
    doldoc_free(bad);
}

static void test_view(App *app)
{
    view_resize(app, 600, 500);
    int x, y;
    view_from_image(app, app->doc.w, app->doc.h / 2, &x, &y);
    CHECK(view_cursor(app, x + 2, y) == CUR_RESIZE_H);
    drag(app, x + 2, y, x + 50, y);
    CHECK(app->doc.w == 250 && app->doc.h == 100);
    app_command(app, CMD_UNDO, 0);
    CHECK(app->doc.w == 200);
    view_from_image(app, app->doc.w, app->doc.h, &x, &y);
    CHECK(view_cursor(app, x + 2, y + 2) == CUR_RESIZE_D);
    drag(app, x + 2, y + 2, x - 50, y + 20);
    CHECK(app->doc.w == 150 && app->doc.h == 120);
    view_from_image(app, app->doc.w / 2, app->doc.h, &x, &y);
    CHECK(view_cursor(app, x, y + 2) == CUR_RESIZE_V);
    CHECK(view_cursor(app, x, y - 4) == CUR_PENCIL);

    app_resize_canvas(app, 2000, 2000);
    app->scroll_x = app->scroll_y = 0;
    view_wheel(app, 100, 100, 0, 1, MOD_SHIFT);
    CHECK(app->scroll_x > 0 && app->scroll_y == 0);
    app->scroll_x = app->vel_x = 0;
    view_wheel(app, 100, 100, 1, 0, MOD_SHIFT);
    CHECK(app->scroll_x > 0);
    app_resize_canvas(app, 200, 100);
}

static void test_opacity(App *app)
{
    Item items[UI_ITEMS];
    int w, h, n = ui_panel_items(app, PANEL_LAYERS, false, items, &w, &h), found = 0;
    for (int i = 0; i < n; i++)
        found += items[i].cmd == CMD_LAYER_OPACITY;
    CHECK(found == 6);
    app_command(app, CMD_LAYER_OPACITY, 50);
    CHECK(app->doc.active->opacity == 50);
    app_command(app, CMD_LAYER_OPACITY, 140);
    CHECK(app->doc.active->opacity == 100);
    app_command(app, CMD_UNDO, 0);
    CHECK(app->doc.active->opacity == 50);
    app_command(app, CMD_LAYER_OPACITY, 100);
}

static void test_print(App *app)
{
    app_command(app, CMD_PRINTDLG, 0);
    CHECK(app->dialog.active && app->dialog.nchoices == DIALOG_CHOICES);
    CHECK(!strcmp(app->dialog.values[0], "lp") && !app->dialog.extra[0]);
    app_dialog_choose(app, 1);
    CHECK(!strcmp(app->dialog.values[0], "lpr"));
    remove("printed.ps");
    snprintf(app->dialog.values[0], sizeof app->dialog.values[0], "%s",
             "sh -c 'cp \"$0\" printed.ps'");
    snprintf(app->config_path, sizeof app->config_path, "h_config/athpaint/settings");
    app_dialog_submit(app);
    bool done = false;
    for (int i = 0; i < 500 && !done; i++) {
        done = app_poll_job(app);
        if (!done)
            nanosleep(&(struct timespec){0, 10000000}, NULL);
    }
    CHECK(done && app->job.kind == JOB_NONE);
    CHECK(access("printed.ps", R_OK) == 0);
    char cwd[400], base[420];
    CHECK(getcwd(cwd, sizeof cwd) != NULL);
    snprintf(base, sizeof base, "%s/h_config", cwd);
    CHECK(setenv("XDG_CONFIG_HOME", base, 1) == 0);
    app_command(app, CMD_SCALE, 2);
    App loaded;
    CHECK(app_init(&loaded, 8, 8));
    config_load(&loaded);
    CHECK(!strcmp(loaded.print_command, "sh -c 'cp \"$0\" printed.ps'"));
    CHECK(loaded.ui_scale == 2 && !loaded.gtk_dialogs);
    app_free(&loaded);
    app_command(app, CMD_GTKFILES, 0);
    CHECK(!app->gtk_dialogs);
    app->config_path[0] = 0;
}

static void test_documents(App *app)
{
    app_command(app, CMD_LAYER_ADD, 0);
    img_set(app->image, 5, 5, 0xff123456u);
    app_command(app, CMD_NOTE, 0);
    snprintf(app->dialog.values[0], sizeof app->dialog.values[0], "%s", "costs 5$ only");
    app_dialog_submit(app);
    CHECK(app->notes && !strcmp(app->notes, "costs 5$$ only\n"));
    CHECK(app_save(app, "drawing.DD"));

    App other;
    CHECK(app_init(&other, 8, 8));
    view_resize(&other, 600, 500);
    CHECK(app_open(&other, "drawing.DD"));
    CHECK(other.doc.w == 200 && doc_count(&other.doc, true) == 2);
    CHECK(img_get(other.image, 5, 5) == 0xff123456u);
    CHECK(other.notes && !strcmp(other.notes, app->notes));
    CHECK(other.help && !strcmp(help_page(&other), "@home"));
    Image *out = img_new(600, 500, 0);
    view_render(&other, out);
    CHECK(click_link(&other, "tree"));
    char tool[16];
    snprintf(tool, sizeof tool, "cmd:tool:%d", TOOL_BRUSH);
    other.help ? (void)0 : help_open_home(&other);
    view_render(&other, out);
    CHECK(click_link(&other, tool));
    CHECK(other.tool == TOOL_BRUSH && !other.help);

    app_command(&other, CMD_MANUAL, 0);
    CHECK(other.help && !strcmp(help_page(&other), "Index.DD"));
    view_render(&other, out);
    int temple = 0;
    for (int y = HELP_BAR; y < 110; y++)
        for (int x = 200; x < 400; x++)
            temple += img_get(out, x, y) == 0xffffff55u;
    CHECK(temple > 30);
    CHECK(io_save(out, "manual.png"));
    static const char *const pages[] = {
        "Start", "Keys", "Screen", "Tools", "Shapes", "Select", "Colors", "View", "Image",
        "Layers", "History", "Files", "Documents", "Print", "Scene", "Struts", "Rockets",
        "Towing", "Mesh", "Graph", "Lua", "DolDoc", "Forms", "Library", "Trouble", "Build",
        "Architecture", "Hacking", "Testing", "Accel", "Requirements", "Design",
        "Implementation", "Verification", "Effects", "Fills", "Demos", "Settings", "Brushes",
        "Patterns", "Zoom", "Gallery", "Source", "Frontends", "Internals", "Map",
    };
    for (size_t i = 0; i < sizeof pages / sizeof pages[0]; i++) {
        char name[32], link[48];
        snprintf(name, sizeof name, "%s.DD", pages[i]);
        snprintf(link, sizeof link, "FI:::/help/%s", name);
        help_open_manual(&other, "Index.DD");
        view_render(&other, out);
        CHECK(click_link(&other, link));
        CHECK(!strcmp(help_page(&other), name));
        view_render(&other, out);
        CHECK(click_link(&other, "FI:::/help/Index.DD"));
    }
    help_open_manual(&other, "Index.DD");
    view_render(&other, out);
    CHECK(click_link(&other, "FI:::/help/Layers.DD"));
    CHECK(!strcmp(help_page(&other), "Layers.DD"));
    app_key(&other, KEY_LEFT, 0);
    CHECK(!strcmp(help_page(&other), "Index.DD"));
    img_set(other.image, 1, 1, 0xffffffffu);
    app_key(&other, KEY_DELETE, 0);
    app_key(&other, KEY_ESCAPE, 0);
    CHECK(!other.help);

    FILE *f = fopen("plain.DD", "w");
    CHECK(f && fputs("$TX+CX,\"just text\"$\n", f) >= 0);
    fclose(f);
    CHECK(app_open(&other, "plain.DD"));
    CHECK(other.help && !strcmp(help_page(&other), "plain.DD") && other.doc.w == 200);
    CHECK(!app_open(&other, "missing.DD"));

    f = fopen("form.DD", "w");
    CHECK(f && fputs("$DA,A=\"Name:%s\"$\n$MA,\"[Line]\",LM=\"lua:line(1,1,20,1)\"$\n", f) >= 0);
    fclose(f);
    CHECK(app_open(&other, "form.DD"));
    app_key(&other, 9, 0);
    app_key(&other, 'A', 0);
    app_key(&other, 'b', 0);
    app_key(&other, 's', MOD_CTRL);
    char text[128] = "";
    f = fopen("form.DD", "r");
    CHECK(f && fread(text, 1, sizeof text - 1, f) > 0);
    fclose(f);
    CHECK(strstr(text, "T=\"Ab\"") != NULL);
    app_key(&other, KEY_ESCAPE, 0);
    CHECK(other.help);
    img_clear(other.image, 0xffffffffu);
    view_render(&other, out);
    CHECK(click_link(&other, "lua:line(1,1,20,1)"));
#ifdef HAVE_LUA
    CHECK(img_get(other.image, 10, 1) == other.fg);
#endif
    img_free(out);
    app_free(&other);
}

int main(void)
{
    CHECK(setenv("ATHPAINT_NO_GTK", "1", 1) == 0);
    CHECK(units_ui_scale(0, 1, 1920, 344) == 1);
    CHECK(units_ui_scale(0, 1, 3840, 597) == 2);
    CHECK(units_ui_scale(0, 1, 3840, 300) == 3);
    CHECK(units_ui_scale(0, 2, 3840, 300) == 1);
    CHECK(units_ui_scale(0, 1, 3840, 0) == 1);
    CHECK(units_ui_scale(2, 1, 800, 300) == 2);
    test_library();
    App app;
    CHECK(app_init(&app, 200, 100));
    test_view(&app);
    test_opacity(&app);
    test_print(&app);
    test_documents(&app);
    app_free(&app);
    return CHECK_RESULT();
}
