#include "shell.h"
#include "view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MENU_ROW 16
#define MENU_W 180
#define DIALOG_W 420
#define ROW_H 24

#define BLUE 0xff0000aa
#define GREY 0xffaaaaaa
#define DARK 0xff555555
#define WHITE 0xffffffff
#define BLACK 0xff000000
#define YELLOW 0xffffff55

static int menu_top(const Shell *s)
{
    return s->decorate ? SHELL_TITLE_H : 0;
}

static Rect work_area(const Shell *s)
{
    int y = menu_top(s) + UI_MENU_H;
    return (Rect){0, y, s->w, s->h - y - UI_STATUS_H};
}

void shell_init(Shell *s, App *app, int w, int h, bool decorate)
{
    memset(s, 0, sizeof *s);
    s->app = app;
    s->decorate = decorate;
    s->open_menu = -1;
    s->drag_panel = -1;
    shell_resize(s, w, h);
}

void shell_free(Shell *s)
{
    img_free(s->view);
    s->view = NULL;
}

Rect shell_canvas_rect(const Shell *s)
{
    Rect panels[PANEL_COUNT];
    return ui_layout(s->app, work_area(s), panels);
}

Rect shell_panel_rect(const Shell *s, Panel panel)
{
    Rect panels[PANEL_COUNT];
    ui_layout(s->app, work_area(s), panels);
    return panels[panel];
}

static void sync_view(Shell *s)
{
    Rect c = shell_canvas_rect(s);
    if (!s->view || s->view->w != c.w || s->view->h != c.h) {
        img_free(s->view);
        s->view = img_new(c.w, c.h, 0);
    }
    view_resize(s->app, c.w, c.h);
}

void shell_resize(Shell *s, int w, int h)
{
    s->w = w < SHELL_MIN_W ? SHELL_MIN_W : w;
    s->h = h < SHELL_MIN_H ? SHELL_MIN_H : h;
    sync_view(s);
}

Rect shell_menu_title_rect(const Shell *s, int menu)
{
    int x = 0;
    for (int i = 0; i < menu; i++)
        x += draw_text_width(ui_menus[i].title, 1) + 24;
    return (Rect){x, menu_top(s), draw_text_width(ui_menus[menu].title, 1) + 24, UI_MENU_H};
}

Rect shell_menu_entry_rect(const Shell *s, int menu, int entry)
{
    Rect t = shell_menu_title_rect(s, menu);
    return (Rect){t.x + 2, t.y + t.h + 2 + entry * MENU_ROW, MENU_W, MENU_ROW};
}

static Rect dialog_rect(const Shell *s)
{
    const Dialog *d = &s->app->dialog;
    int lines = 1;
    for (const char *p = d->message; *p; p++)
        if (*p == '\n')
            lines++;
    int h = SHELL_TITLE_H + 16 + lines * 12 + d->nfields * ROW_H + 40;
    return (Rect){(s->w - DIALOG_W) / 2, (s->h - h) / 2, DIALOG_W, h};
}

Rect shell_dialog_field_rect(const Shell *s, int field)
{
    Rect r = dialog_rect(s);
    int bottom = r.y + r.h - 40 - s->app->dialog.nfields * ROW_H;
    return (Rect){r.x + 110, bottom + field * ROW_H, r.w - 122, 18};
}

Rect shell_dialog_button_rect(const Shell *s, bool cancel)
{
    Rect r = dialog_rect(s);
    return (Rect){r.x + 12 + (cancel ? 90 : 0), r.y + r.h - 32, 80, 22};
}

static void bevel(Image *out, Rect r, uint32_t face, bool sunken)
{
    uint32_t hi = sunken ? DARK : WHITE, lo = sunken ? WHITE : DARK;
    img_fill_rect(out, r, face);
    img_fill_rect(out, (Rect){r.x, r.y, r.w, 1}, hi);
    img_fill_rect(out, (Rect){r.x, r.y, 1, r.h}, hi);
    img_fill_rect(out, (Rect){r.x, r.y + r.h - 1, r.w, 1}, lo);
    img_fill_rect(out, (Rect){r.x + r.w - 1, r.y, 1, r.h}, lo);
}

static void label(Image *out, Rect r, const char *text, uint32_t color, bool centred)
{
    char cut[96];
    int fit = (r.w - 4) / 6;
    if (fit < 0)
        fit = 0;
    snprintf(cut, sizeof cut, "%.*s", fit, text);
    int x = centred ? r.x + (r.w - draw_text_width(cut, 1)) / 2 : r.x + 3;
    draw_text(out, x, r.y + (r.h - 7) / 2, cut, 1, color);
}

static void title_bar(Image *out, Rect r, const char *text, bool close)
{
    img_fill_rect(out, r, BLUE);
    label(out, r, text, WHITE, false);
    if (close)
        label(out, (Rect){r.x + r.w - 24, r.y, 24, r.h}, "[X]", YELLOW, true);
}

static void render_panel(Shell *s, Image *out, Panel panel, Rect r)
{
    DockSide side = s->app->docks[panel].side;
    Item items[UI_ITEMS];
    int w, h;
    int n = ui_panel_items(s->app, panel, side == DOCK_TOP || side == DOCK_BOTTOM, items, &w, &h);
    img_fill_rect(out, r, BLUE);
    img_fill_rect(out, (Rect){r.x + 1, r.y + 1, r.w - 2, r.h - 2}, WHITE);
    title_bar(out, (Rect){r.x + 1, r.y + 1, r.w - 2, UI_TITLE_H}, ui_panel_names[panel], false);
    for (int i = 0; i < n; i++) {
        const Item *it = &items[i];
        Rect c = {r.x + it->rect.x, r.y + it->rect.y, it->rect.w, it->rect.h};
        if (it->kind == ITEM_LABEL) {
            label(out, c, it->label, BLACK, false);
        } else if (it->kind == ITEM_SWATCH) {
            bevel(out, c, it->color, true);
            unsigned luma = (it->color >> 16 & 255) + (it->color >> 8 & 255) * 2 +
                            (it->color & 255);
            label(out, c, it->label, luma > 510 ? BLACK : WHITE, true);
        } else {
            bevel(out, c, it->active ? BLUE : GREY, it->active);
            label(out, c, it->label, it->active ? YELLOW : BLACK, true);
        }
    }
}

static void render_menu(Shell *s, Image *out)
{
    const Menu *m = &ui_menus[s->open_menu];
    Rect first = shell_menu_entry_rect(s, s->open_menu, 0);
    Rect box = {first.x - 2, first.y - 2, first.w + 4, m->n * MENU_ROW + 4};
    img_fill_rect(out, box, BLUE);
    img_fill_rect(out, (Rect){box.x + 1, box.y + 1, box.w - 2, box.h - 2}, WHITE);
    for (int i = 0; i < m->n; i++) {
        Rect r = shell_menu_entry_rect(s, s->open_menu, i);
        bool hot = rect_contains(r, s->hover_x, s->hover_y);
        if (hot)
            img_fill_rect(out, r, BLUE);
        char text[64];
        snprintf(text, sizeof text, "%c %s",
                 ui_menu_checked(s->app, &m->entries[i]) ? '*' : ' ', m->entries[i].label);
        label(out, r, text, hot ? YELLOW : BLACK, false);
    }
}

static void render_dialog(Shell *s, Image *out)
{
    const Dialog *d = &s->app->dialog;
    Rect r = dialog_rect(s);
    img_fill_rect(out, (Rect){r.x + 6, r.y + 6, r.w, r.h}, DARK);
    img_fill_rect(out, r, BLUE);
    img_fill_rect(out, (Rect){r.x + 2, r.y + 2, r.w - 4, r.h - 4}, WHITE);
    title_bar(out, (Rect){r.x + 2, r.y + 2, r.w - 4, SHELL_TITLE_H}, d->title, false);
    int y = r.y + SHELL_TITLE_H + 10;
    for (const char *p = d->message; *p;) {
        int len = (int)strcspn(p, "\n");
        char line[96];
        snprintf(line, sizeof line, "%.*s", len, p);
        draw_text(out, r.x + 12, y, line, 1, BLACK);
        y += 12;
        p += len + (p[len] == '\n');
    }
    for (int i = 0; i < d->nfields; i++) {
        Rect f = shell_dialog_field_rect(s, i);
        label(out, (Rect){r.x + 10, f.y, 100, f.h}, d->labels[i], BLACK, false);
        bevel(out, f, WHITE, true);
        int fit = (f.w - 14) / 6, len = (int)strlen(d->values[i]);
        const char *tail = d->values[i] + (len > fit ? len - fit : 0);
        label(out, f, tail, BLACK, false);
        if (i == s->field)
            img_fill_rect(out, (Rect){f.x + 3 + draw_text_width(tail, 1), f.y + 4, 5, 10}, BLUE);
    }
    Rect ok = shell_dialog_button_rect(s, false);
    bevel(out, ok, GREY, false);
    label(out, ok, "OK", BLACK, true);
    if (d->command != CMD_NONE) {
        Rect cancel = shell_dialog_button_rect(s, true);
        bevel(out, cancel, GREY, false);
        label(out, cancel, "Cancel", BLACK, true);
    }
}

void shell_render(Shell *s, Image *out)
{
    sync_view(s);
    Rect panels[PANEL_COUNT];
    Rect center = ui_layout(s->app, work_area(s), panels);
    img_clear(out, WHITE);
    if (s->view) {
        view_render(s->app, s->view);
        img_blit(out, s->view, center.x, center.y);
    }
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < PANEL_COUNT; i++)
            if (s->app->docks[i].visible && (s->app->docks[i].side == DOCK_FLOAT) == pass)
                render_panel(s, out, (Panel)i, panels[i]);
    if (s->decorate) {
        char title[256];
        app_title(s->app, title, sizeof title);
        title_bar(out, (Rect){0, 0, s->w, SHELL_TITLE_H}, title, true);
    }
    img_fill_rect(out, (Rect){0, menu_top(s), s->w, UI_MENU_H}, GREY);
    for (int i = 0; i < ui_menu_count; i++) {
        Rect t = shell_menu_title_rect(s, i);
        bevel(out, t, s->open_menu == i ? BLUE : GREY, s->open_menu == i);
        label(out, t, ui_menus[i].title, s->open_menu == i ? YELLOW : BLACK, true);
    }
    char status[512];
    app_status(s->app, status, sizeof status);
    Rect bar = {0, s->h - UI_STATUS_H, s->w, UI_STATUS_H};
    bevel(out, bar, GREY, true);
    label(out, bar, status, BLACK, false);
    label(out, (Rect){s->w - 18, bar.y, 18, bar.h}, "//", BLUE, true);
    if (s->open_menu >= 0)
        render_menu(s, out);
    if (s->app->dialog.active)
        render_dialog(s, out);
}

static void after_command(Shell *s, bool had_dialog)
{
    if (!had_dialog && s->app->dialog.active)
        s->field = 0;
    sync_view(s);
}

static void dialog_click(Shell *s, int x, int y)
{
    App *app = s->app;
    for (int i = 0; i < app->dialog.nfields; i++)
        if (rect_contains(shell_dialog_field_rect(s, i), x, y))
            s->field = i;
    if (rect_contains(shell_dialog_button_rect(s, false), x, y)) {
        app_dialog_submit(app);
        s->field = 0;
    } else if (app->dialog.command != CMD_NONE &&
               rect_contains(shell_dialog_button_rect(s, true), x, y)) {
        app_dialog_cancel(app);
    }
    sync_view(s);
}

static bool panel_click(Shell *s, int x, int y, int button)
{
    Rect panels[PANEL_COUNT];
    ui_layout(s->app, work_area(s), panels);
    for (int pass = 1; pass >= 0; pass--)
        for (int i = PANEL_COUNT - 1; i >= 0; i--) {
            const Dock *d = &s->app->docks[i];
            if (!d->visible || (d->side == DOCK_FLOAT) != pass || !rect_contains(panels[i], x, y))
                continue;
            int lx = x - panels[i].x, ly = y - panels[i].y;
            if (ly <= UI_TITLE_H) {
                if (button == 1) {
                    s->drag_panel = i;
                    s->panel_moved = false;
                    s->grab_x = lx;
                    s->grab_y = ly;
                }
                return true;
            }
            Item items[UI_ITEMS];
            int w, h;
            int n = ui_panel_items(s->app, (Panel)i, d->side == DOCK_TOP || d->side == DOCK_BOTTOM,
                                   items, &w, &h);
            for (int k = 0; k < n; k++) {
                if (items[k].kind == ITEM_LABEL || !rect_contains(items[k].rect, lx, ly))
                    continue;
                if (button == 3 && items[k].cmd == CMD_FG)
                    s->app->bg = s->app->palette[items[k].arg];
                else if (button == 1)
                    app_command(s->app, items[k].cmd, items[k].arg);
                after_command(s, false);
                break;
            }
            return true;
        }
    return false;
}

static bool menu_click(Shell *s, int x, int y)
{
    for (int i = 0; i < ui_menu_count; i++)
        if (rect_contains(shell_menu_title_rect(s, i), x, y)) {
            s->open_menu = s->open_menu == i ? -1 : i;
            return true;
        }
    if (s->open_menu < 0)
        return false;
    const Menu *m = &ui_menus[s->open_menu];
    for (int i = 0; i < m->n; i++)
        if (rect_contains(shell_menu_entry_rect(s, s->open_menu, i), x, y)) {
            app_command(s->app, m->entries[i].cmd, m->entries[i].arg);
            after_command(s, false);
            break;
        }
    s->open_menu = -1;
    return true;
}

ShellAction shell_pointer(Shell *s, PointerPhase phase, int x, int y, int button, unsigned mods)
{
    App *app = s->app;
    s->hover_x = x;
    s->hover_y = y;
    Rect c = shell_canvas_rect(s);
    if (phase == PTR_DOWN) {
        if (s->drag_view || s->drag_panel >= 0)
            return SHELL_NONE;
        if (s->decorate && y < SHELL_TITLE_H) {
            if (x >= s->w - 24) {
                app_command(app, CMD_QUIT, 0);
                after_command(s, false);
                return SHELL_NONE;
            }
            return SHELL_MOVE;
        }
        if (x >= s->w - 18 && y >= s->h - UI_STATUS_H)
            return SHELL_RESIZE;
        if (app->dialog.active) {
            dialog_click(s, x, y);
            return SHELL_NONE;
        }
        if (menu_click(s, x, y) || panel_click(s, x, y, button))
            return SHELL_NONE;
        if (rect_contains(c, x, y)) {
            s->drag_view = true;
            view_input(app, PTR_DOWN, x - c.x, y - c.y, button, mods);
            after_command(s, false);
        }
        return SHELL_NONE;
    }
    if (s->drag_panel >= 0) {
        Dock *d = &app->docks[s->drag_panel];
        Rect r = shell_panel_rect(s, (Panel)s->drag_panel);
        if (abs(x - r.x - s->grab_x) > 3 || abs(y - r.y - s->grab_y) > 3)
            s->panel_moved = true;
        if (phase == PTR_UP) {
            if (s->panel_moved)
                ui_drop_panel(app, (Panel)s->drag_panel, work_area(s), x, y, s->grab_x,
                              s->grab_y);
            s->drag_panel = -1;
        } else if (s->panel_moved) {
            d->side = DOCK_FLOAT;
            d->x = x - s->grab_x;
            d->y = y - s->grab_y;
        }
        sync_view(s);
        return SHELL_NONE;
    }
    if (s->open_menu >= 0) {
        for (int i = 0; i < ui_menu_count; i++)
            if (rect_contains(shell_menu_title_rect(s, i), x, y))
                s->open_menu = i;
        return SHELL_NONE;
    }
    if (s->drag_view) {
        view_input(app, phase, x - c.x, y - c.y, button, mods);
        if (phase == PTR_UP) {
            s->drag_view = false;
            after_command(s, false);
        }
    } else if (phase == PTR_MOVE && rect_contains(c, x, y)) {
        view_input(app, PTR_MOVE, x - c.x, y - c.y, 0, mods);
    }
    return SHELL_NONE;
}

void shell_wheel(Shell *s, int x, int y, int dx, int dy, unsigned mods)
{
    Rect c = shell_canvas_rect(s);
    if (s->open_menu < 0 && rect_contains(c, x, y))
        view_wheel(s->app, x - c.x, y - c.y, dx, dy, mods);
}

void shell_key(Shell *s, int key, unsigned mods)
{
    App *app = s->app;
    if (app->dialog.active) {
        Dialog *d = &app->dialog;
        char *value = d->nfields ? d->values[s->field % d->nfields] : NULL;
        size_t len = value ? strlen(value) : 0;
        if (key == SHELL_KEY_TAB && d->nfields) {
            s->field = (s->field + 1) % d->nfields;
        } else if (key == SHELL_KEY_BACKSPACE && len) {
            value[len - 1] = 0;
        } else if (value && (mods & MOD_CTRL) && key == 'u') {
            value[0] = 0;
        } else if (value && !(mods & MOD_CTRL) && key >= 32 && key < 127 &&
                   len + 1 < sizeof d->values[0]) {
            value[len] = (char)key;
            value[len + 1] = 0;
        } else if (key == KEY_ENTER || key == KEY_ESCAPE) {
            app_key(app, key, mods);
            s->field = 0;
            sync_view(s);
        }
        return;
    }
    if (s->open_menu >= 0 && key == KEY_ESCAPE) {
        s->open_menu = -1;
        return;
    }
    if (key == SHELL_KEY_BACKSPACE || key == SHELL_KEY_TAB)
        return;
    app_key(app, key, mods);
    after_command(s, false);
}
