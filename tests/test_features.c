/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app.h"
#include "check.h"
#include "cursor.h"
#include "io.h"
#include "ui.h"
#include "view.h"

#include <math.h>
#include <string.h>

#define BLACK 0xff000000u
#define WHITE 0xffffffffu

static Image *held;
static int published;
static bool use_held;

static bool publish(void *ud, const Image *img)
{
    (void)ud;
    img_free(held);
    held = img_clone(img);
    published++;
    return true;
}

static bool fetch(void *ud, Image **out)
{
    (void)ud;
    if (!held || !use_held)
        return false;
    *out = img_clone(held);
    return true;
}

static void drag(App *app, int x0, int y0, int x1, int y1)
{
    app_pointer(app, PTR_DOWN, x0, y0, 1, 0);
    app_pointer(app, PTR_DRAG, x1, y1, 1, 0);
    app_pointer(app, PTR_UP, x1, y1, 1, 0);
}

static void click(App *app, int x, int y, int button, unsigned mods)
{
    app_pointer(app, PTR_DOWN, x, y, button, mods);
    app_pointer(app, PTR_UP, x, y, button, mods);
}

static void test_clipboard(void)
{
    App app;
    CHECK(app_init(&app, 16, 16));
    app.clipboard = (Clipboard){NULL, publish, fetch};
    img_set(app.image, 2, 2, BLACK);
    app_command(&app, CMD_SELECTALL, 0);
    app_command(&app, CMD_COPY, 0);
    CHECK(published == 1 && held && held->w == 16 && img_get(held, 2, 2) == BLACK);
    use_held = false;
    app_command(&app, CMD_PASTE, 0);
    CHECK(app.sel.active && app.sel.img->w == 16);
    use_held = true;
    img_free(held);
    held = img_new(4, 4, 0xffff0000u);
    app_command(&app, CMD_PASTE, 0);
    CHECK(app.sel.active && app.sel.img->w == 4 && img_get(app.sel.img, 0, 0) == 0xffff0000u);
    app_command(&app, CMD_CUT, 0);
    CHECK(published == 2);
    app_finish_pending(&app);
    img_free(held);
    held = NULL;
    app_free(&app);

    Image *a = img_new(3, 2, 0x80ff0000u);
    img_set(a, 1, 1, 0xff102030u);
    unsigned char *png;
    size_t len;
    CHECK(io_encode_png(a, &png, &len) && len > 20);
    Image *b = io_decode_png(png, len);
    CHECK(b && b->w == 3 && img_get(b, 0, 0) == 0x80ff0000u && img_get(b, 1, 1) == 0xff102030u);
    CHECK(io_decode_png(png, len / 2) == NULL && io_decode_png(png, 0) == NULL);
    free(png);
    img_free(a);
    img_free(b);
}

static void test_layers(void)
{
    App app;
    CHECK(app_init(&app, 32, 32));
    Layer *base = app.doc.leaf;
    app_command(&app, CMD_LAYER_ADD, 0);
    CHECK(doc_count(&app.doc, true) == 2 && app.doc.leaf != base && app.image == app.doc.leaf->img);
    drag(&app, 2, 2, 10, 2);
    CHECK(img_get(app.image, 5, 2) == BLACK && img_get(base->img, 5, 2) == WHITE);
    CHECK(img_get(app_flat(&app), 5, 2) == BLACK);
    int top_id = app.doc.leaf->id;
    app_command(&app, CMD_LAYER_VIS, top_id);
    CHECK(img_get(app_flat(&app), 5, 2) == WHITE);
    app_command(&app, CMD_LAYER_VIS, top_id);

    app_command(&app, CMD_TOOL, TOOL_ERASER);
    drag(&app, 5, 2, 5, 2);
    CHECK((img_get(app.image, 5, 2) >> 24) == 0);
    app_command(&app, CMD_LAYER_SELECT, base->id);
    drag(&app, 5, 2, 5, 2);
    CHECK(img_get(base->img, 5, 2) == WHITE);

    app_command(&app, CMD_LAYER_SELECT, top_id);
    app_command(&app, CMD_TOOL, TOOL_PENCIL);
    app_command(&app, CMD_LAYER_LOCK, 0);
    CHECK(app.doc.leaf->locked);
    drag(&app, 12, 12, 20, 12);
    CHECK(img_get(app.image, 15, 12) == 0 && app.message[0]);
    app_command(&app, CMD_LAYER_LOCK, 0);
    drag(&app, 12, 12, 20, 12);
    CHECK(img_get(app.image, 15, 12) == BLACK);

    app_command(&app, CMD_LAYER_BLEND, 0);
    CHECK(app.doc.active->blend == BLEND_MULTIPLY);
    app_command(&app, CMD_GROUP_ADD, 0);
    app_command(&app, CMD_LAYER_ADD, 0);
    CHECK(app.doc.leaf->parent->group && app.doc.leaf->parent != app.doc.root);
    app_command(&app, CMD_LAYER_OUT, 0);
    CHECK(app.doc.leaf->parent == app.doc.root);
    app_command(&app, CMD_LAYER_MERGE, 0);
    app_command(&app, CMD_LAYER_PROPS, 0);
    CHECK(app.dialog.active && app.dialog.nfields == 2);
    strcpy(app.dialog.values[0], "Sketch");
    strcpy(app.dialog.values[1], "40");
    app_dialog_submit(&app);
    CHECK(!strcmp(app.doc.active->name, "Sketch") && app.doc.active->opacity == 40);
    strcpy(app.dialog.values[1], "500");
    app_command(&app, CMD_LAYER_PROPS, 0);
    strcpy(app.dialog.values[1], "500");
    app_dialog_submit(&app);
    CHECK(app.doc.active->opacity == 40 && app.message[0]);

    CHECK(app_save(&app, "t_feat.athl"));
    App other;
    CHECK(app_init(&other, 8, 8) && app_open(&other, "t_feat.athl"));
    CHECK(other.doc.w == 32 && doc_count(&other.doc, false) == doc_count(&app.doc, false));
    CHECK(!app.modified && !other.modified);
    CHECK(app_save(&app, "t_feat.png"));
    Image *png = io_load("t_feat.png");
    CHECK(png && png->w == 32 && img_get(png, 0, 0) == WHITE);
    img_free(png);
    CHECK(!app_open(&other, "t_feat_missing.athl"));
    app_free(&other);
    remove("t_feat.athl");
    remove("t_feat.png");

    int guard = 0;
    while (app.hist.cur->parent && guard++ < 100)
        app_command(&app, CMD_UNDO, 0);
    CHECK(doc_count(&app.doc, true) == 1);
    app_command(&app, CMD_LAYER_FLATTEN, 0);
    CHECK(doc_count(&app.doc, false) == 1);
    app_free(&app);
}

static void test_history_tree(void)
{
    App app;
    CHECK(app_init(&app, 32, 32));
    drag(&app, 2, 2, 8, 2);
    drag(&app, 2, 4, 8, 4);
    app_command(&app, CMD_UNDO, 0);
    app_command(&app, CMD_UNDO, 0);
    CHECK(img_get(app.image, 5, 2) == WHITE && !app.modified);
    drag(&app, 2, 6, 8, 6);
    HistNode *root = app.hist.root;
    CHECK(root->nkids == 2 && hist_leaves(&app.hist) == 2);
    HistNode *first = root->kids[0], *second = first->kids[0];
    app_command(&app, CMD_HIST_GOTO, second->id);
    CHECK(img_get(app.image, 5, 4) == BLACK && img_get(app.image, 5, 2) == BLACK &&
          img_get(app.image, 5, 6) == WHITE && app.modified);
    app_command(&app, CMD_HIST_GOTO, root->kids[1]->id);
    CHECK(img_get(app.image, 5, 6) == BLACK && img_get(app.image, 5, 2) == WHITE);
    app_command(&app, CMD_HIST_GOTO, root->id);
    CHECK(!app.modified);
    app_command(&app, CMD_REDO, 0);
    CHECK(img_get(app.image, 5, 6) == BLACK);
    app_command(&app, CMD_HIST_GOTO, 99999);
    CHECK(img_get(app.image, 5, 6) == BLACK);

    CHECK(app_save(&app, "t_hist.png"));
    CHECK(!app.modified);
    app_command(&app, CMD_HIST_GOTO, second->id);
    CHECK(app.modified);
    app_command(&app, CMD_HIST_GOTO, root->kids[1]->id);
    CHECK(!app.modified);
    remove("t_hist.png");
    app_free(&app);
}

static void test_shapes(void)
{
    App app;
    CHECK(app_init(&app, 64, 64));
    app_command(&app, CMD_SHAPEMODE, SHAPE_FILLED);
    app_command(&app, CMD_TOOL, TOOL_STAR);
    drag(&app, 32, 32, 52, 32);
    CHECK(img_get(app.image, 32, 32) == BLACK && img_get(app.image, 51, 32) == BLACK);
    CHECK(img_get(app.image, 2, 2) == WHITE);
    app_command(&app, CMD_UNDO, 0);
    CHECK(img_get(app.image, 32, 32) == WHITE);
    app_command(&app, CMD_SIDES, 6);
    app_command(&app, CMD_TOOL, TOOL_NGON);
    drag(&app, 32, 32, 52, 32);
    CHECK(img_get(app.image, 32, 32) == BLACK && app.sides == 6);
    app_command(&app, CMD_SIDES, 99);
    CHECK(app.sides == 6);
    app_command(&app, CMD_TOOL, TOOL_GRADIENT);
    drag(&app, 0, 0, 63, 0);
    CHECK(img_get(app.image, 0, 5) == BLACK && img_get(app.image, 63, 5) == WHITE);
    uint32_t mid = img_get(app.image, 32, 5);
    CHECK((mid >> 8 & 255) > 100 && (mid >> 8 & 255) < 160);
    app_command(&app, CMD_GRADMODE, 1);
    drag(&app, 32, 32, 63, 32);
    CHECK(img_get(app.image, 32, 32) == BLACK && img_get(app.image, 0, 0) == WHITE);
    app_command(&app, CMD_CLEAR, 0);
    app_command(&app, CMD_TOOL, TOOL_LINE);
    drag(&app, 5, 30, 50, 30);
    app_command(&app, CMD_TOOL, TOOL_PATH);
    drag(&app, 5, 26, 50, 26);
    CHECK(img_get(app.image, 27, 26) != WHITE || img_get(app.image, 27, 27) != WHITE ||
          img_get(app.image, 27, 28) != WHITE);
    app_free(&app);
}

static void test_graph_tool(void)
{
    App app;
    CHECK(app_init(&app, 100, 100));
    app_command(&app, CMD_TOOL, TOOL_GRAPH);
    CHECK(app.docks[PANEL_GRAPH].visible);
    static const Point pts[4] = {{20, 20}, {60, 20}, {60, 60}, {20, 60}};
    for (int i = 0; i < 4; i++)
        click(&app, pts[i].x, pts[i].y, 1, 0);
    CHECK(app.gs.g.n == 4);
    for (int i = 0; i < 3; i++)
        drag(&app, pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y);
    CHECK(app.gs.g.m == 3);
    drag(&app, 20, 20, 20, 20);
    app_command(&app, CMD_GRAPH_ALGO, GA_KRUSKAL);
    int marked = 0;
    for (int i = 0; i < 3; i++)
        marked += app.gs.ehi[i];
    CHECK(marked == 3 && app.gs.info[0]);
    app_command(&app, CMD_GRAPH_ALGO, GA_BRIDGES);
    marked = 0;
    for (int i = 0; i < 3; i++)
        marked += app.gs.ehi[i];
    CHECK(marked == 3);
    drag(&app, 20, 60, 20, 20);
    CHECK(app.gs.g.m == 4);
    app_command(&app, CMD_GRAPH_ALGO, GA_BRIDGES);
    marked = 0;
    for (int i = 0; i < 4; i++)
        marked += app.gs.ehi[i];
    CHECK(marked == 0);
    click(&app, 60, 60, 1, MOD_SHIFT);
    CHECK(app.gs.dst == 2 && app.gs.src == 0);
    app_command(&app, CMD_GRAPH_ALGO, GA_DIJKSTRA);
    marked = 0;
    for (int i = 0; i < 4; i++)
        marked += app.gs.ehi[i];
    CHECK(marked == 2);
    app_command(&app, CMD_GRAPH_ALGO, GA_COLOR);
    CHECK(strstr(app.gs.info, "2") != NULL);
    app_command(&app, CMD_GRAPH_ALGO, GA_BIPARTITE);
    CHECK(app.gs.vcolor[0] != app.gs.vcolor[1]);
    app_command(&app, CMD_GRAPH_DIRECTED, 0);
    CHECK(app.gs.g.directed && app.gs.algo == GA_NONE);
    app_command(&app, CMD_GRAPH_ALGO, GA_TOPO);
    CHECK(app.gs.info[0]);

    app_command(&app, CMD_GRAPH_STAMP, 0);
    CHECK(img_get(app.image, 40, 20) != WHITE && app.hist.count == 2);
    click(&app, 20, 20, 3, 0);
    CHECK(app.gs.g.n == 3 && app.gs.src == -1);
    app_command(&app, CMD_GRAPH_CLEAR, 0);
    CHECK(app.gs.g.n == 0);
    app_command(&app, CMD_GRAPH_ALGO, GA_BFS);
    CHECK(app.message[0] != 0 || app.gs.algo == GA_NONE);
    app_free(&app);

    CHECK(app_init(&app, 64, 64));
    app_command(&app, CMD_MAZE, 0);
    CHECK(app.tool == TOOL_MAZE);
    click(&app, 30, 30, 1, 0);
    int floor = 0;
    for (int i = 0; i < 64 * 64; i++)
        floor += app.image->px[i] == WHITE;
    CHECK(floor > 100 && floor < 64 * 64);
    app_command(&app, CMD_TOOL, TOOL_PENCIL);
    app_command(&app, CMD_CLEAR, 0);
    img_fill_rect(app.image, (Rect){20, 0, 2, 64}, BLACK);
    app_command(&app, CMD_REGIONS, 0);
    CHECK(img_get(app.image, 5, 5) != WHITE && img_get(app.image, 40, 5) != WHITE &&
          img_get(app.image, 5, 5) != img_get(app.image, 40, 5));
    app_free(&app);
}

static void test_mesh_tool(void)
{
    App app;
    CHECK(app_init(&app, 200, 200));
    app_command(&app, CMD_MESH_PRIM, MESH_CUBE);
    CHECK(app.tool == TOOL_MESH && app.ms.mesh && app.ms.mesh->nv == 8 && app.ms.info.euler == 2);
    CHECK(app.docks[PANEL_MESH].visible && app.ms.bvh_nodes >= 1);
    double yaw = app.ms.cam.yaw;
    drag(&app, 100, 100, 140, 100);
    CHECK(app.ms.cam.yaw > yaw && app.ms.picks == 0);
    app_mesh_refresh(&app);
    CHECK(app.ms.render && !app.ms.dirty);
    click(&app, 100, 100, 1, 0);
    CHECK(app.ms.hot_face >= 0 && app.ms.picks == 1);
    click(&app, 100, 130, 1, 0);
    CHECK(app.ms.picks == 2);
    app_command(&app, CMD_MESH_OP, MOP_CLEAR_PICKS);
    CHECK(app.ms.picks == 0 && app.ms.hot_face == -1);
    app_command(&app, CMD_MESH_OP, MOP_COLOR_FACES);
    CHECK(app.ms.ncolors >= 2);
    app_command(&app, CMD_MESH_OP, MOP_COLOR_FACES);
    CHECK(app.ms.ncolors == 0);
    app_command(&app, CMD_MESH_OP, MOP_STYLE);
    app_command(&app, CMD_MESH_OP, MOP_PROJECTION);
    CHECK(app.ms.cam.persp);
    double zoom = app.ms.cam.zoom;
    view_wheel(&app, 50, 50, 0, -1, 0);
    CHECK(app.ms.cam.zoom > zoom);
    app_command(&app, CMD_MESH_OP, MOP_SUBDIVIDE);
    CHECK(app.ms.mesh->nf == 48 && app.ms.info.euler == 2);
    app_command(&app, CMD_MESH_OP, MOP_STAMP);
    CHECK(app.hist.count == 2);
    int stamped = 0;
    for (int i = 0; i < 200 * 200; i++)
        stamped += app.image->px[i] != WHITE;
    CHECK(stamped > 50);
    app_command(&app, CMD_UNDO, 0);
    stamped = 0;
    for (int i = 0; i < 200 * 200; i++)
        stamped += app.image->px[i] != WHITE;
    CHECK(stamped == 0);

    FILE *f = fopen("t_feat.obj", "w");
    fputs("v 0 0 0\nv 4 0 0\nv 0 4 0\nv 4 4 2\nf 1 2 3\nf 2 4 3\n", f);
    fclose(f);
    app_command(&app, CMD_MESH_IMPORT, 0);
    CHECK(app.dialog.active);
    strcpy(app.dialog.values[0], "t_feat.obj");
    app_dialog_submit(&app);
    CHECK(app.ms.mesh && app.ms.mesh->nf == 2 && app.ms.info.boundary_edges == 4);
    strcpy(app.dialog.values[0], "");
    app_command(&app, CMD_MESH_IMPORT, 0);
    strcpy(app.dialog.values[0], "missing.obj");
    app_dialog_submit(&app);
    CHECK(app.ms.mesh && app.message[0]);
    remove("t_feat.obj");
    app_command(&app, CMD_MESH_OP, MOP_CLEAR);
    CHECK(app.ms.mesh == NULL);
    app_command(&app, CMD_MESH_OP, MOP_FLIP);
    CHECK(app.message[0]);
    app_free(&app);
}

static void test_gif_export(void)
{
    App app;
    CHECK(app_init(&app, 20, 20));
    app_command(&app, CMD_LAYER_ADD, 0);
    drag(&app, 2, 2, 15, 2);
    app_command(&app, CMD_LAYER_ADD, 0);
    drag(&app, 2, 6, 15, 6);
    app_command(&app, CMD_EXPORTGIF, 0);
    CHECK(app.dialog.active && app.dialog.nfields == 3);
    strcpy(app.dialog.values[0], "t_feat.gif");
    strcpy(app.dialog.values[1], "100");
    strcpy(app.dialog.values[2], "1");
    app_dialog_submit(&app);
    char head[7] = {0};
    FILE *f = fopen("t_feat.gif", "rb");
    CHECK(f && fread(head, 1, 6, f) == 6 && !strcmp(head, "GIF89a"));
    if (f)
        fclose(f);
    app_command(&app, CMD_EXPORTGIF, 0);
    strcpy(app.dialog.values[0], "t_feat.gif");
    app_dialog_submit(&app);
    CHECK(app.dialog.active && strstr(app.dialog.message, "exists"));
    app_dialog_cancel(&app);
    app_command(&app, CMD_EXPORTGIF, 0);
    strcpy(app.dialog.values[0], "t_feat2.gif");
    strcpy(app.dialog.values[1], "1");
    app_dialog_submit(&app);
    CHECK(!app.dialog.active && app.message[0]);
    remove("t_feat.gif");
    app_free(&app);
}

static void test_cursors(void)
{
    for (int k = 0; k < CUR_COUNT; k++) {
        int hx, hy, black = 0;
        cursor_hotspot((CursorKind)k, &hx, &hy);
        CHECK(hx >= 0 && hx < CURSOR_SIZE && hy >= 0 && hy < CURSOR_SIZE);
        uint32_t px[CURSOR_SIZE * CURSOR_SIZE];
        cursor_render((CursorKind)k, px);
        for (int i = 0; i < CURSOR_SIZE * CURSOR_SIZE; i++)
            black += px[i] == BLACK;
        CHECK(black >= 8);
        unsigned char src[32], mask[32];
        cursor_bits((CursorKind)k, src, mask);
        for (int i = 0; i < 32; i++)
            CHECK((src[i] & ~mask[i]) == 0);
    }
    for (int t = 0; t < TOOL_COUNT; t++)
        CHECK(cursor_for_tool(t) >= 0 && cursor_for_tool(t) < CUR_COUNT);
    CHECK(cursor_for_tool(TOOL_PENCIL) == CUR_PENCIL && cursor_for_tool(TOOL_FILL) == CUR_FILL);
    CHECK(cursor_for_tool(TOOL_RECT) == CUR_CROSS && cursor_for_tool(TOOL_PAN) == CUR_MOVE);
}

static void test_dock_drag(void)
{
    App app;
    CHECK(app_init(&app, 64, 64));
    Rect area = {0, 20, 1000, 700};
    Rect panel = {900, 100, 168, 300};
    ui_drag_begin(&app, PANEL_LAYERS, 910, 110, panel);
    ui_drag_move(&app, area, 912, 112);
    CHECK(app.drag.active && !app.drag.moving && app.docks[PANEL_LAYERS].side == DOCK_RIGHT);
    ui_drag_move(&app, area, 500, 400);
    CHECK(app.drag.moving && app.drag.hint_side == DOCK_FLOAT && app.drag.hint.w == 0);
    CHECK(app.docks[PANEL_LAYERS].side == DOCK_FLOAT);
    ui_drag_move(&app, area, 500, 690);
    CHECK(app.drag.hint_side == DOCK_BOTTOM && app.drag.hint.w == area.w &&
          app.drag.hint.y + app.drag.hint.h == area.y + area.h);
    int before = app.dock_counter;
    CHECK(ui_drag_end(&app, area, 500, 690));
    CHECK(app.docks[PANEL_LAYERS].side == DOCK_BOTTOM && app.docks[PANEL_LAYERS].order == before);
    CHECK(!app.drag.active && !app.drag.moving);

    ui_drag_begin(&app, PANEL_HISTORY, 540, 110, (Rect){440, 100, 168, 300});
    ui_drag_move(&app, area, 110, 400);
    CHECK(app.drag.hint_side == DOCK_LEFT && app.drag.hint.x == area.x && app.drag.hint.h == area.h);
    CHECK(ui_drag_end(&app, area, 110, 400));
    CHECK(app.docks[PANEL_HISTORY].side == DOCK_LEFT);
    Rect rects[PANEL_COUNT];
    ui_layout(&app, area, rects);
    CHECK(rects[PANEL_HISTORY].w > 0 && rects[PANEL_TOOLS].w > 0);
    CHECK(rects[PANEL_HISTORY].y > rects[PANEL_TOOLS].y || rects[PANEL_HISTORY].x > rects[PANEL_TOOLS].x);

    ui_drag_begin(&app, PANEL_TOOLS, 20, 30, (Rect){0, 20, 130, 200});
    ui_drag_move(&app, area, 500, 300);
    ui_drag_cancel(&app);
    CHECK(!app.drag.active);
    CHECK(!ui_drag_end(&app, area, 500, 300));
    CHECK(dock_pick_side(area, (Rect){10, 300, 100, 100}, 400, 400) == DOCK_LEFT);
    CHECK(dock_pick_side(area, (Rect){300, 300, 100, 100}, 400, 400) == DOCK_FLOAT);
    CHECK(dock_hint_rect(area, DOCK_RIGHT, 100, 50).x == 900);
    app_free(&app);
}

static void check_label(const char *label, const char *lang)
{
    if (label[0] && !l10n_has(label)) {
        fprintf(stderr, "missing %s translation: %s\n", lang, label);
        check_failures++;
    }
}

static void test_translation_coverage(void)
{
    App app;
    CHECK(app_init(&app, 32, 32));
    for (int lang = 1; lang < l10n_count(); lang++) {
        CHECK(l10n_set(l10n_lang_code(lang)));
        for (int m = 0; m < ui_menu_count; m++) {
            check_label(ui_menus[m].title, l10n_code());
            for (int i = 0; i < ui_menus[m].n; i++)
                if (ui_menus[m].entries[i].cmd != CMD_LANG)
                    check_label(ui_menus[m].entries[i].label, l10n_code());
        }
        for (int p = 0; p < PANEL_COUNT; p++)
            check_label(ui_panel_names[p], l10n_code());
        for (int t = 0; t < TOOL_COUNT; t++)
            check_label(tool_names[t], l10n_code());
        for (int g = 1; g < GA_COUNT; g++)
            check_label(graph_algo_names[g], l10n_code());
        for (int k = 0; k < PAT_COUNT; k++)
            check_label(pattern_names[k], l10n_code());
        for (int k = 0; k < MESH_PRIM_COUNT; k++)
            check_label(mesh_prim_names[k], l10n_code());
        for (int k = 0; k < BLEND_COUNT; k++)
            check_label(blend_names[k], l10n_code());
        CHECK(!strcmp(_("Layer"), l10n_tr("Layer")));
    }
    l10n_set("en");
    for (int t = 0; t < TOOL_COUNT; t++) {
        app.tool = (Tool)t;
        Item items[UI_ITEMS];
        int w, h;
        int n = ui_panel_items(&app, PANEL_OPTIONS, false, items, &w, &h);
        CHECK(n > 0 && w > 0 && h > 0);
        for (int i = 0; i < n; i++)
            if (items[i].kind != ITEM_LABEL)
                CHECK(items[i].rect.w > 0 && items[i].rect.x + items[i].rect.w <= w);
    }
    app_free(&app);
}

int main(void)
{
    l10n_set("en");
    test_translation_coverage();
    test_clipboard();
    test_layers();
    test_history_tree();
    test_shapes();
    test_graph_tool();
    test_mesh_tool();
    test_gif_export();
    test_cursors();
    test_dock_drag();
    return CHECK_RESULT();
}
