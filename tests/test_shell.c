/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "check.h"
#include "config.h"
#include "io.h"
#include "ribbon.h"
#include "scene.h"
#include "shell.h"
#include "view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void click(Shell *s, Rect r)
{
    shell_pointer(s, PTR_DOWN, r.x + r.w / 2, r.y + r.h / 2, 1, 0);
    shell_pointer(s, PTR_UP, r.x + r.w / 2, r.y + r.h / 2, 1, 0);
}

static void choose(Shell *s, int menu, int entry)
{
    click(s, shell_menu_title_rect(s, menu));
    click(s, shell_menu_entry_rect(s, menu, entry));
}

static void drag_panel(Shell *s, Panel panel, int x, int y)
{
    Rect r = shell_panel_rect(s, panel);
    shell_pointer(s, PTR_DOWN, r.x + 10, r.y + 6, 1, 0);
    shell_pointer(s, PTR_DRAG, x, y, 1, 0);
    shell_pointer(s, PTR_UP, x, y, 1, 0);
}

int main(void)
{
    App app;
    Shell s;
    CHECK(app_init(&app, 300, 200));
    shell_init(&s, &app, 1024, 720, true);
    Image *out = img_new(s.w, s.h, 0);
    shell_render(&s, out);

    Rect tools = shell_panel_rect(&s, PANEL_TOOLS);
    Item items[UI_ITEMS];
    int w, h;
    CHECK(ui_panel_items(&app, PANEL_TOOLS, false, items, &w, &h) == TOOL_COUNT);
    Rect b = items[TOOL_BRUSH].rect;
    click(&s, (Rect){tools.x + b.x, tools.y + b.y, b.w, b.h});
    CHECK(app.tool == TOOL_BRUSH);

    Rect c = shell_canvas_rect(&s);
    int x, y;
    view_from_image(&app, 50, 50, &x, &y);
    shell_pointer(&s, PTR_DOWN, c.x + x, c.y + y, 1, 0);
    shell_pointer(&s, PTR_UP, c.x + x, c.y + y, 1, 0);
    CHECK(img_get(app.image, 50, 50) == app.fg);
    choose(&s, 1, 0);
    CHECK(img_get(app.image, 50, 50) == app.bg);

    Rect still = shell_panel_rect(&s, PANEL_TOOLS);
    drag_panel(&s, PANEL_TOOLS, still.x + 10, still.y + 6);
    CHECK(app.docks[PANEL_TOOLS].side == DOCK_LEFT);

    drag_panel(&s, PANEL_TOOLS, 1020, 300);
    CHECK(app.docks[PANEL_TOOLS].side == DOCK_RIGHT);
    drag_panel(&s, PANEL_TOOLS, 500, 45);
    CHECK(app.docks[PANEL_TOOLS].side == DOCK_TOP);
    CHECK(shell_panel_rect(&s, PANEL_TOOLS).w > shell_panel_rect(&s, PANEL_TOOLS).h);
    drag_panel(&s, PANEL_TOOLS, 400, 300);
    CHECK(app.docks[PANEL_TOOLS].side == DOCK_FLOAT);
    CHECK(shell_panel_rect(&s, PANEL_TOOLS).x == 390);
    choose(&s, 3, 0);
    CHECK(!app.docks[PANEL_TOOLS].visible);
    choose(&s, 3, 0);
    CHECK(app.docks[PANEL_TOOLS].visible);

    Rect lay = shell_panel_rect(&s, PANEL_LAYERS);
    shell_pointer(&s, PTR_DOWN, lay.x + 10, lay.y + 6, 1, 0);
    shell_pointer(&s, PTR_DRAG, 15, 300, 1, 0);
    CHECK(app.drag.moving && app.drag.hint_side == DOCK_LEFT && app.drag.hint.w > 0);
    shell_render(&s, out);
    Rect hint = app.drag.hint;
    uint32_t edge = img_get(out, hint.x + 1, hint.y + hint.h / 2);
    CHECK(edge == 0xffffff55u || edge == 0xff0000aau);
    CHECK(io_save(out, "dock_hint.png"));
    CHECK(shell_cursor(&s, 15, 300) == CUR_MOVE);
    shell_pointer(&s, PTR_UP, 15, 300, 1, 0);
    CHECK(!app.drag.active && app.docks[PANEL_LAYERS].side == DOCK_LEFT);
    drag_panel(&s, PANEL_LAYERS, 1018, 400);
    CHECK(app.docks[PANEL_LAYERS].side == DOCK_RIGHT);

    app_command(&app, CMD_TOOL, TOOL_PENCIL);
    Rect cv = shell_canvas_rect(&s);
    CHECK(shell_cursor(&s, cv.x + 100, cv.y + 100) == CUR_PENCIL);
    CHECK(shell_cursor(&s, cv.x + 2, cv.y + 2) == CUR_ARROW);
    CHECK(shell_cursor(&s, 5, 30) == CUR_ARROW);
    app_command(&app, CMD_TOOL, TOOL_FILL);
    CHECK(shell_cursor(&s, cv.x + 100, cv.y + 100) == CUR_FILL);

    app_command(&app, CMD_MESH_PRIM, MESH_ICOSA);
    CHECK(app.tool == TOOL_MESH && app.docks[PANEL_MESH].visible);
    shell_render(&s, out);
    CHECK(io_save(out, "ui_mesh.png"));
    app_command(&app, CMD_MESH_OP, MOP_CLEAR);
    app_command(&app, CMD_SCENE_ADD, MESH_TORUS);
    app_command(&app, CMD_SCENE_OP, SOP_GRAVITY);
    CHECK(app_scene_active(&app) && app.ms.scene->nobjects == 1);
    shell_render(&s, out);
    CHECK(io_save(out, "ui_scene.png"));
    double yaw = app.ms.scene->cam.yaw;
    Rect area = shell_canvas_rect(&s);
    shell_pointer(&s, PTR_DOWN, area.x + 30, area.y + 30, 1, 0);
    shell_pointer(&s, PTR_DRAG, area.x + 90, area.y + 50, 1, 0);
    shell_pointer(&s, PTR_UP, area.x + 90, area.y + 50, 1, 0);
    CHECK(app.ms.scene->cam.yaw != yaw);
    shell_key(&s, '2', 0);
    CHECK(app.ms.scene->action_key == 2 && !app.ms.scene->held);
    shell_key(&s, 'm', 0);
    CHECK(app.ms.scene->tool == STOOL_NODE);
    shell_key(&s, ' ', 0);
    CHECK(app.ms.scene->running);
    for (int i = 0; i < 5; i++)
        app_tick(&app);
    shell_key(&s, ' ', 0);
    CHECK(!app.ms.scene->running);
    app_command(&app, CMD_SCENE_OP, SOP_CLEAR);
    app_command(&app, CMD_TOOL, TOOL_GRAPH);
    static const Point gp[4] = {{40, 40}, {150, 50}, {120, 140}, {40, 120}};
    for (int i = 0; i < 4; i++) {
        app_pointer(&app, PTR_DOWN, gp[i].x, gp[i].y, 1, 0);
        app_pointer(&app, PTR_UP, gp[i].x, gp[i].y, 1, 0);
    }
    for (int i = 0; i < 4; i++) {
        app_pointer(&app, PTR_DOWN, gp[i].x, gp[i].y, 1, 0);
        app_pointer(&app, PTR_UP, gp[(i + 1) % 4].x, gp[(i + 1) % 4].y, 1, 0);
    }
    app_command(&app, CMD_GRAPH_ALGO, GA_KRUSKAL);
    shell_render(&s, out);
    CHECK(io_save(out, "ui_graph.png"));
    app_command(&app, CMD_GRAPH_CLEAR, 0);
    app_command(&app, CMD_TOOL, TOOL_PENCIL);

    Rect layers = shell_panel_rect(&s, PANEL_LAYERS);
    Item layer_items[UI_ITEMS];
    int lw, lh;
    int ln = ui_panel_items(&app, PANEL_LAYERS, false, layer_items, &lw, &lh);
    CHECK(ln > 12 && layer_items[0].cmd == CMD_LAYER_ADD);
    click(&s, (Rect){layers.x + layer_items[0].rect.x, layers.y + layer_items[0].rect.y,
                     layer_items[0].rect.w, layer_items[0].rect.h});
    CHECK(doc_count(&app.doc, true) == 2);
    Rect history = shell_panel_rect(&s, PANEL_HISTORY);
    Item hist_items[UI_ITEMS];
    int hn = ui_panel_items(&app, PANEL_HISTORY, false, hist_items, &lw, &lh);
    int first_row = -1;
    for (int i = 0; i < hn; i++)
        if (hist_items[i].cmd == CMD_HIST_GOTO) {
            first_row = i;
            break;
        }
    CHECK(first_row >= 0);
    click(&s, (Rect){history.x + hist_items[first_row].rect.x,
                     history.y + hist_items[first_row].rect.y, hist_items[first_row].rect.w,
                     hist_items[first_row].rect.h});
    CHECK(doc_count(&app.doc, true) == 1);

    choose(&s, 0, 0);
    CHECK(app.dialog.active);
    for (int i = 0; i < 4; i++)
        shell_key(&s, SHELL_KEY_BACKSPACE, 0);
    shell_key(&s, '4', 0);
    shell_key(&s, '0', 0);
    shell_render(&s, out);
    click(&s, shell_dialog_button_rect(&s, false));
    CHECK(!app.dialog.active && app.image->w == 40);

    int settings = ui_menu_count - 1;
    int classic_top = shell_canvas_rect(&s).y;
    snprintf(app.config_path, sizeof app.config_path, "t_config/athpaint/settings");
    choose(&s, settings, THEME_RIBBON);
    CHECK(app.theme == THEME_RIBBON && !ui_panel_visible(&app, PANEL_TOOLS));
    CHECK(shell_canvas_rect(&s).y > classic_top);
    Rect icon = ribbon_item_rect(s.w, RIBBON_DROP + 1);
    icon.y += SHELL_TITLE_H + UI_MENU_H;
    click(&s, icon);
    CHECK(app.ribbon_open == 2);
    Rect gallery = ribbon_drop_rect(&app, s.w);
    gallery.y += SHELL_TITLE_H + UI_MENU_H;
    CHECK(shell_cursor(&s, gallery.x + 5, gallery.y + 5) == CUR_ARROW);
    shell_render(&s, out);
    CHECK(io_save(out, "ui_ribbon_drop.png"));
    click(&s, (Rect){gallery.x, gallery.y + 2, gallery.w, 20});
    CHECK(app.tool == TOOL_BRUSH && !app.ribbon_open);
    click(&s, icon);
    shell_key(&s, KEY_ESCAPE, 0);
    CHECK(!app.ribbon_open);
    Rect swatch = ribbon_item_rect(s.w, RIBBON_COLOR + 2);
    swatch.y += SHELL_TITLE_H + UI_MENU_H;
    shell_pointer(&s, PTR_DOWN, swatch.x + 2, swatch.y + 2, 3, 0);
    CHECK(app.bg == app.palette[2]);
    app.bg = 0xffffffff;
    CHECK(!ui_panel_visible(&app, PANEL_COLORS));
    shell_render(&s, out);
    CHECK(io_save(out, "ui_ribbon.png"));

    App loaded;
    CHECK(app_init(&loaded, 8, 8));
    CHECK(setenv("XDG_CONFIG_HOME", "/nonexistent", 1) == 0);
    config_load(&loaded);
    CHECK(loaded.theme == THEME_CLASSIC);
    char cwd[400], base[420];
    CHECK(getcwd(cwd, sizeof cwd) != NULL);
    snprintf(base, sizeof base, "%s/t_config", cwd);
    CHECK(setenv("XDG_CONFIG_HOME", base, 1) == 0);
    config_load(&loaded);
    CHECK(loaded.theme == THEME_RIBBON);
    app_free(&loaded);

    app_command(&app, CMD_ABOUT, 0);
    CHECK(app.dialog.icon);
    shell_render(&s, out);
    CHECK(io_save(out, "ui_about.png"));
    click(&s, shell_dialog_button_rect(&s, false));
    CHECK(!app.dialog.active);
    choose(&s, settings, THEME_CLASSIC);
    CHECK(shell_canvas_rect(&s).y == classic_top);

    app_command(&app, CMD_PRINTDLG, 0);
    CHECK(app.dialog.active);
    click(&s, shell_dialog_choice_rect(&s, 2));
    CHECK(!strcmp(app.dialog.values[0], "lp -o fit-to-page"));
    shell_render(&s, out);
    CHECK(io_save(out, "ui_print.png"));
    click(&s, shell_dialog_button_rect(&s, true));
    CHECK(!app.dialog.active);

    CHECK(shell_pointer(&s, PTR_DOWN, 100, 5, 1, 0) == SHELL_MOVE);
    CHECK(shell_pointer(&s, PTR_DOWN, s.w - 5, s.h - 5, 1, 0) == SHELL_RESIZE);
    shell_key(&s, 'q', MOD_CTRL);
    CHECK(app.quit);

    shell_resize(&s, 1, 1);
    CHECK(s.w == SHELL_MIN_W && s.h == SHELL_MIN_H);
    img_free(out);
    shell_free(&s);
    app_free(&app);
    return CHECK_RESULT();
}
