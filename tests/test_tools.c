/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app.h"
#include "check.h"
#include "help.h"
#include "io.h"
#include "opticon.h"
#include "png_mini.h"
#include "report.h"
#include "ribbon.h"
#include "scene.h"
#include "view.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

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

static void put_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    CHECK(f && fputs(text, f) >= 0);
    if (f)
        fclose(f);
}

static void test_system_graphs(void)
{
    mkdir("tree_demo", 0700);
    mkdir("tree_demo/sub", 0700);
    put_file("tree_demo/a.txt", "a");
    put_file("tree_demo/sub/b$\".txt", "b");
    mkdir("proc_demo", 0700);
    mkdir("proc_demo/1", 0700);
    mkdir("proc_demo/7", 0700);
    put_file("proc_demo/1/stat", "1 (init) S 0 1 1\n");
    put_file("proc_demo/7/stat", "7 (odd ) name) S 1 7 7\n");
    put_file("route_demo",
             "Iface\tDestination\tGateway\tFlags\tRefCnt\tUse\tMetric\tMask\n"
             "eth0\t00000000\t0101A8C0\t0003\t0\t0\t0\t00000000\n"
             "eth0\t0001A8C0\t00000000\t0001\t0\t0\t0\t00FFFFFF\n");

    static const struct {
        SysKind kind;
        const char *path;
        int n, m;
    } cases[] = {
        {SYS_FILES, "tree_demo", 4, 3},
        {SYS_PROCESSES, "proc_demo", 2, 1},
        {SYS_ROUTES, "route_demo", 5, 4},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        Graph g;
        char(*names)[GRAPH_NAME] = NULL;
        graph_init(&g, false);
        CHECK(sys_graph(cases[i].kind, cases[i].path, &g, &names));
        CHECK(g.n == cases[i].n && g.m == cases[i].m && g.directed);
        graph_free(&g);
        free(names);
    }
    Graph g;
    char(*names)[GRAPH_NAME] = NULL;
    graph_init(&g, false);
    CHECK(!sys_graph(SYS_FILES, "no_such_place", &g, &names) && !names);
    graph_free(&g);
}

static void follow(App *app, const char *target)
{
    Image *out = img_new(app->view_w, app->view_h, 0);
    view_render(app, out);
    Rect r = {0};
    CHECK(help_link_rect(app, target, &r));
    view_input(app, PTR_DOWN, r.x + r.w / 2, r.y + r.h / 2, 1, 0);
    view_input(app, PTR_UP, r.x + r.w / 2, r.y + r.h / 2, 1, 0);
    img_free(out);
}

static void test_reports(void)
{
    App app;
    CHECK(app_init(&app, 320, 240));
    app.view_w = 640;
    app.view_h = 900;

    app_command(&app, CMD_GRAPH_REPORT, 0);
    CHECK(!app.help);
    app_command(&app, CMD_GRAPH_SOURCE, SRC_FILES);
    snprintf(app.dialog.values[0], sizeof app.dialog.values[0], "tree_demo");
    app_dialog_submit(&app);
    CHECK(app.gs.g.n == 4 && app.tool == TOOL_GRAPH);
    CHECK(app.help && !strcmp(help_page(&app), REPORT_PAGE));
    CHECK(app.gs.g.pos[0].y < app.gs.g.pos[1].y);

    size_t len = 0;
    char *text = report_text(&app, &len);
    CHECK(text && strstr(text, "a.txt") && strstr(text, "b$$'.txt"));
    free(text);

    char target[32];
    snprintf(target, sizeof target, "cmd:algo:%d", GA_DFS);
    follow(&app, target);
    CHECK(app.gs.algo == GA_DFS && app.help);
    follow(&app, "cmd:report");
    CHECK(app.dialog.active);
    snprintf(app.dialog.values[0], sizeof app.dialog.values[0], "graph.DD");
    app_dialog_submit(&app);
    FILE *saved = fopen("graph.DD", "r");
    CHECK(saved != NULL);
    if (saved)
        fclose(saved);

    int layers = doc_count(&app.doc, true);
    follow(&app, "cmd:tree");
    CHECK(!app.help && doc_count(&app.doc, true) == layers + 1);
    Image *blank = img_new(320, 240, 0);
    CHECK(!same(blank, app.image));
    img_free(blank);

    app_command(&app, CMD_GRAPH_CLEAR, 0);
    CHECK(!app.gs.names);
    app_command(&app, CMD_LAYER_DEL, 0);
    img_fill_rect(app.image, (Rect){0, 0, 320, 240}, 0xffffffffu);
    img_fill_rect(app.image, (Rect){160, 0, 1, 240}, 0xff000000u);
    app.bg = 0xffffffffu;
    app_command(&app, CMD_GRAPH_SOURCE, SRC_REGIONS);
    CHECK(app.gs.g.n == 2 && app.gs.g.m == 1);
    help_close(&app);

    app_command(&app, CMD_GRAPH_SOURCE, SRC_STRUTS);
    CHECK(app.gs.g.n == 2);
    app_command(&app, CMD_SCENE_ADD, MESH_CUBE);
    Scene *s = app.ms.scene;
    CHECK(s != NULL);
    if (s) {
        int a = scene_add_node(s, (V3){0, 0, 0}), b = scene_add_node(s, (V3){2, 0, 0});
        int c = scene_add_node(s, (V3){1, 2, 0}), d = scene_add_node(s, (V3){4, 2, 0});
        scene_add_link(s, a, b, LINK_STRUT, 0);
        scene_add_link(s, b, c, LINK_STRUT, 0);
        scene_add_link(s, c, a, LINK_STRUT, 0);
        scene_add_link(s, c, d, LINK_CONNECTOR, 0);
        app_command(&app, CMD_GRAPH_SOURCE, SRC_STRUTS);
        CHECK(app.gs.g.n == 4 && app.gs.g.m == 4 && app.gs.structure);
        text = report_text(&app, &len);
        CHECK(text && strstr(text, "Maxwell count: 2") && strstr(text, "Weak joint:"));
        free(text);
    }
    app_free(&app);
}

static void glide(App *app)
{
    for (int i = 0; i < 100 && view_tick(app); i++)
        ;
}

static void test_slow_zoom(void)
{
    App app;
    CHECK(app_init(&app, 800, 600));
    view_resize(&app, 320, 240);
    app.zoom_budget = -1;
    Image *out = img_new(320, 240, 0);
    app_zoom_step(&app, 1, 100, 100);
    for (int i = 0; i < 100 && view_tick(&app); i++)
        view_render(&app, out);
    CHECK(app.zoom_whole && app.zoom == 1 && app.message[0]);
    app_zoom_step(&app, 1, 100, 100);
    CHECK(app.zoom == 2 && !view_tick(&app));
    app_zoom_step(&app, 1, 100, 100);
    CHECK(app.zoom == 3);
    for (int i = 0; i < 30; i++)
        app_zoom_step(&app, -1, 100, 100);
    CHECK(app.zoom == 1);
    app_command(&app, CMD_ZOOMRESET, 0);
    CHECK(!app.zoom_whole);
    img_free(out);
    app_free(&app);
}

static void test_zoom(void)
{
    App app;
    CHECK(app_init(&app, 800, 600));
    app.zoom_budget = 1e9;
    view_resize(&app, 320, 240);
    app.scroll_x = 200;
    app.scroll_y = 150;
    int ix, iy, jx, jy, vx, vy;
    view_to_image(&app, 170, 130, &ix, &iy);

    app_command(&app, CMD_ZOOMRESET, 0);
    app.scroll_x = 200;
    app.scroll_y = 150;
    app_zoom_step(&app, 1, 170, 130);
    CHECK(app.zoom == 1);
    CHECK(view_tick(&app) && app.zoom > 1 && app.zoom < 1.25);
    glide(&app);
    CHECK(app.zoom == 1.25 && !view_tick(&app));
    view_to_image(&app, 170, 130, &jx, &jy);
    CHECK(abs(jx - ix) <= 1 && abs(jy - iy) <= 1);

    for (int i = 0; i < 50; i++) {
        view_from_image(&app, 200 + i, 160 + i, &vx, &vy);
        view_to_image(&app, vx, vy, &jx, &jy);
        CHECK(jx == 200 + i && jy == 160 + i);
    }
    Image *out = img_new(320, 240, 0);
    view_render(&app, out);
    view_from_image(&app, 300, 240, &vx, &vy);
    img_set(app.image, 300, 240, 0xffff0000u);
    view_render(&app, out);
    CHECK(img_get(out, vx, vy) == 0xffff0000u);
    CHECK(img_get(out, vx - 1, vy) != 0xffff0000u);

    app_zoom_step(&app, -1, 170, 130);
    glide(&app);
    CHECK(app.zoom == 1);
    for (int i = 0; i < 40; i++)
        app_zoom_step(&app, 1, 170, 130);
    glide(&app);
    CHECK(app.zoom == 32);
    for (int i = 0; i < 60; i++)
        app_zoom_step(&app, -1, 170, 130);
    glide(&app);
    CHECK(app.zoom == 0.125);
    view_render(&app, out);
    app_zoom_step(&app, 1, 170, 130);
    app_command(&app, CMD_ZOOMRESET, 0);
    CHECK(app.zoom == 1 && !view_tick(&app));
    img_free(out);
    app_free(&app);
}

static void test_icons(void)
{
    static const struct {
        Command cmd;
        int n;
    } sets[] = {{CMD_BRUSHSHAPE, BRUSH_COUNT}, {CMD_PATTERN, PAT_COUNT},
                {CMD_FRACTAL, FRAC_COUNT}};
    Image *img = img_new(OPTION_ICON, OPTION_ICON, 0);
    for (size_t k = 0; k < sizeof sets / sizeof sets[0]; k++)
        for (int i = 0; i < sets[k].n; i++) {
            CHECK(option_has_icon(sets[k].cmd, i));
            img_clear(img, 0);
            option_icon(img, 0, 0, sets[k].cmd, i);
            CHECK(img_get(img, 0, 0) == 0xff000000u);
        }
    CHECK(!option_has_icon(CMD_FRACTAL, -1) && !option_has_icon(CMD_UNDO, 0));
    img_free(img);

    App app;
    CHECK(app_init(&app, 64, 64));
    app.theme = THEME_RIBBON;
    ribbon_click(&app, RIBBON_DROP + 1, 1);
    Rect r = ribbon_drop_rect(&app, 900);
    CHECK(r.h > (BRUSH_COUNT + 2) * 20);
    Image *out = img_new(900, 600, 0);
    ribbon_drop_render(&app, out, r);
    ribbon_drop_click(&app, 900, r.x + 5, r.y + 2 + (2 + BRUSH_RING) * 20 + 3);
    CHECK(app.tool == TOOL_BRUSH && app.brush == BRUSH_RING && !app.ribbon_open);
    img_free(out);
    app_free(&app);
}

int main(void)
{
    test_icons();
    test_zoom();
    test_slow_zoom();
    test_png();
    test_maze();
    test_app_tools();
    test_system_graphs();
    test_reports();
    CHECK(help_about_picture() && help_about_picture()->w == ABOUT_W);
    return CHECK_RESULT();
}
