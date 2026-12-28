#include "check.h"
#include "shell.h"
#include "view.h"

#include <string.h>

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
    choose(&s, 2, 0);
    CHECK(!app.docks[PANEL_TOOLS].visible);

    choose(&s, 0, 0);
    CHECK(app.dialog.active);
    for (int i = 0; i < 4; i++)
        shell_key(&s, SHELL_KEY_BACKSPACE, 0);
    shell_key(&s, '4', 0);
    shell_key(&s, '0', 0);
    shell_render(&s, out);
    click(&s, shell_dialog_button_rect(&s, false));
    CHECK(!app.dialog.active && app.image->w == 40);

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
