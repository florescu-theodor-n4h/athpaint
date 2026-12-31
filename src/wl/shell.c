/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "shell.h"
#include "help.h"
#include "opticon.h"
#include "view.h"
#include "font.h"
#include "ribbon.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MENU_ROW 16
#define MENU_W 236
#define DIALOG_W 460
#define DIALOG_COLS 70
#define ROW_H 24
#define ICON_SPACE (ABOUT_H + 8)
#define CHOICE_H 18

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

static Rect ribbon_area(const Shell *s)
{
    return (Rect){0, menu_top(s) + UI_MENU_H, s->w, ribbon_height(s->app, s->w)};
}

static Rect work_area(const Shell *s)
{
    int y = menu_top(s) + UI_MENU_H + ribbon_height(s->app, s->w);
    return (Rect){0, y, s->w, s->h - y - UI_STATUS_H};
}

void shell_init(Shell *s, App *app, int w, int h, bool decorate)
{
    memset(s, 0, sizeof *s);
    s->app = app;
    s->decorate = decorate;
    s->open_menu = -1;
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

static const char *menu_title(int i)
{
    return _(ui_menus[i].title);
}

Rect shell_menu_title_rect(const Shell *s, int menu)
{
    int x = 0;
    for (int i = 0; i < menu; i++)
        x += draw_text_width(menu_title(i), 1) + 24;
    return (Rect){x, menu_top(s), draw_text_width(menu_title(menu), 1) + 24, UI_MENU_H};
}

Rect shell_menu_entry_rect(const Shell *s, int menu, int entry)
{
    Rect t = shell_menu_title_rect(s, menu);
    return (Rect){t.x + 2, t.y + t.h + 2 + entry * MENU_ROW, MENU_W, MENU_ROW};
}

static bool next_line(const char **p, char *out, size_t n)
{
    if (!**p)
        return false;
    const char *start = *p, *q = start, *space = NULL, *end;
    int count = 0;
    for (;;) {
        const char *next = q;
        int cp = utf8_next(&next);
        if (cp == 0 || cp == '\n') {
            end = q;
            *p = cp == '\n' ? next : q;
            break;
        }
        if (count == DIALOG_COLS) {
            end = space && space > start ? space : q;
            *p = end;
            while (**p == ' ')
                (*p)++;
            break;
        }
        if (cp == ' ')
            space = q;
        q = next;
        count++;
    }
    size_t len = (size_t)(end - start);
    if (len >= n)
        len = n - 1;
    memcpy(out, start, len);
    out[len] = 0;
    return true;
}

static Rect dialog_rect(const Shell *s)
{
    const Dialog *d = &s->app->dialog;
    int lines = 0;
    char line[256];
    for (const char *p = d->message; next_line(&p, line, sizeof line);)
        lines++;
    if (!lines)
        lines = 1;
    int h = SHELL_TITLE_H + 16 + lines * 12 + d->nfields * ROW_H + 40;
    if (d->icon)
        h += ICON_SPACE;
    h += d->nchoices * CHOICE_H;
    return (Rect){(s->w - DIALOG_W) / 2, (s->h - h) / 2, DIALOG_W, h};
}

Rect shell_dialog_field_rect(const Shell *s, int field)
{
    Rect r = dialog_rect(s);
    int bottom = r.y + r.h - 40 - s->app->dialog.nfields * ROW_H;
    return (Rect){r.x + 110, bottom + field * ROW_H, r.w - 122, 18};
}

Rect shell_dialog_choice_rect(const Shell *s, int choice)
{
    const Dialog *d = &s->app->dialog;
    Rect r = dialog_rect(s);
    int top = r.y + r.h - 40 - d->nfields * ROW_H - d->nchoices * CHOICE_H;
    return (Rect){r.x + 110, top + choice * CHOICE_H, r.w - 122, CHOICE_H - 2};
}

Rect shell_dialog_extra_rect(const Shell *s)
{
    Rect r = dialog_rect(s);
    return (Rect){r.x + r.w - 172, r.y + r.h - 32, 160, 22};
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
    char cut[160];
    int fit = (r.w - 4) / 6, count = 0;
    const char *p = text, *end = text;
    while (count < fit) {
        const char *next = p;
        if (utf8_next(&next) == 0)
            break;
        p = end = next;
        count++;
    }
    size_t len = (size_t)(end - text);
    if (len >= sizeof cut)
        len = sizeof cut - 1;
    memcpy(cut, text, len);
    cut[len] = 0;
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
    title_bar(out, (Rect){r.x + 1, r.y + 1, r.w - 2, UI_TITLE_H}, _(ui_panel_names[panel]), false);
    for (int i = 0; i < n; i++) {
        const Item *it = &items[i];
        Rect c = {r.x + it->rect.x, r.y + it->rect.y, it->rect.w, it->rect.h};
        if (it->kind == ITEM_LABEL) {
            label(out, c, it->label, BLACK, false);
        } else if (it->kind == ITEM_SWATCH) {
            uint32_t seen = img_over(0xffffffffu, it->color);
            bevel(out, c, seen, true);
            unsigned luma = (seen >> 16 & 255) + (seen >> 8 & 255) * 2 + (seen & 255);
            label(out, c, it->label, luma > 510 ? BLACK : WHITE, true);
        } else if (option_has_icon(it->cmd, it->arg)) {
            bevel(out, c, it->active ? BLUE : GREY, it->active);
            option_icon(out, c.x + 3, c.y + (c.h - OPTION_ICON) / 2, it->cmd, it->arg);
            label(out, (Rect){c.x + OPTION_ICON + 3, c.y, c.w - OPTION_ICON - 4, c.h}, it->label,
                  it->active ? YELLOW : BLACK, false);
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
        char text[96];
        snprintf(text, sizeof text, "%c %s",
                 ui_menu_checked(s->app, &m->entries[i]) ? '*' : ' ', _(m->entries[i].label));
        label(out, r, text, hot ? YELLOW : BLACK, false);
        if (m->entries[i].shortcut[0])
            draw_text(out, r.x + r.w - draw_text_width(m->entries[i].shortcut, 1) - 6,
                      r.y + (r.h - 7) / 2, m->entries[i].shortcut, 1, hot ? YELLOW : DARK);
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
    char line[256];
    for (const char *p = d->message; next_line(&p, line, sizeof line);) {
        draw_text(out, r.x + 12, y, line, 1, BLACK);
        y += 12;
    }
    if (d->icon && help_about_picture())
        img_blit(out, help_about_picture(), r.x + (r.w - ABOUT_W) / 2, y + 4);
    for (int i = 0; i < d->nchoices; i++) {
        Rect c = shell_dialog_choice_rect(s, i);
        bool chosen = d->nfields && !strcmp(d->choices[i], d->values[0]);
        bevel(out, c, chosen ? BLUE : GREY, chosen);
        label(out, c, d->choices[i], chosen ? YELLOW : BLACK, false);
    }
    if (d->extra[0]) {
        Rect extra = shell_dialog_extra_rect(s);
        bevel(out, extra, GREY, false);
        label(out, extra, d->extra, BLACK, true);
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
    label(out, ok, _("OK"), BLACK, true);
    if (d->command != CMD_NONE) {
        Rect cancel = shell_dialog_button_rect(s, true);
        bevel(out, cancel, GREY, false);
        label(out, cancel, _("Cancel"), BLACK, true);
    }
}

static void render_hint(Image *out, Rect r)
{
    for (int y = r.y; y < r.y + r.h; y++)
        for (int x = r.x; x < r.x + r.w; x++) {
            bool edge = x < r.x + 3 || y < r.y + 3 || x >= r.x + r.w - 3 || y >= r.y + r.h - 3;
            if (edge || ((x & 1) == 0 && (y & 1) == 0))
                img_set(out, x, y, edge && ((x + y) / 4) % 2 ? BLUE : YELLOW);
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
            if (ui_panel_visible(s->app, (Panel)i) &&
                (s->app->docks[i].side == DOCK_FLOAT) == pass)
                render_panel(s, out, (Panel)i, panels[i]);
    if (s->app->drag.moving && s->app->drag.hint.w > 0)
        render_hint(out, s->app->drag.hint);
    if (s->decorate) {
        char title[256];
        app_title(s->app, title, sizeof title);
        title_bar(out, (Rect){0, 0, s->w, SHELL_TITLE_H}, title, true);
    }
    img_fill_rect(out, (Rect){0, menu_top(s), s->w, UI_MENU_H}, GREY);
    for (int i = 0; i < ui_menu_count; i++) {
        Rect t = shell_menu_title_rect(s, i);
        bevel(out, t, s->open_menu == i ? BLUE : GREY, s->open_menu == i);
        label(out, t, menu_title(i), s->open_menu == i ? YELLOW : BLACK, true);
    }
    Rect ribbon = ribbon_area(s);
    if (ribbon.h)
        ribbon_render(s->app, out, ribbon);
    char status[512];
    app_status(s->app, status, sizeof status);
    int hover = ribbon_hit(s->app, s->w, s->hover_x, s->hover_y - ribbon.y);
    if (hover >= 0)
        snprintf(status, sizeof status, "%s", _(ribbon_label(hover)));
    Rect bar = {0, s->h - UI_STATUS_H, s->w, UI_STATUS_H};
    bevel(out, bar, GREY, true);
    label(out, bar, status, BLACK, false);
    label(out, (Rect){s->w - 18, bar.y, 18, bar.h}, "//", BLUE, true);
    Rect drop = ribbon_drop_rect(s->app, s->w);
    drop.y += ribbon.y;
    ribbon_drop_render(s->app, out, drop);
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
    for (int i = 0; i < app->dialog.nchoices; i++)
        if (rect_contains(shell_dialog_choice_rect(s, i), x, y)) {
            app_dialog_choose(app, i);
            return;
        }
    if (app->dialog.extra[0] && rect_contains(shell_dialog_extra_rect(s), x, y)) {
        app_dialog_extra(app);
    } else if (rect_contains(shell_dialog_button_rect(s, false), x, y)) {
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
            if (!ui_panel_visible(s->app, (Panel)i) || (d->side == DOCK_FLOAT) != pass ||
                !rect_contains(panels[i], x, y))
                continue;
            int lx = x - panels[i].x, ly = y - panels[i].y;
            if (ly <= UI_TITLE_H) {
                if (button == 1)
                    ui_drag_begin(s->app, (Panel)i, x, y, panels[i]);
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
                else if (button == 3 && items[k].cmd == CMD_CUSTOM_COLOR)
                    s->app->bg = s->app->custom[items[k].arg];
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
        if (s->drag_view || app->drag.active)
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
        if (menu_click(s, x, y))
            return SHELL_NONE;
        Rect ribbon = ribbon_area(s);
        Rect drop = ribbon_drop_rect(app, s->w);
        drop.y += ribbon.y;
        if (rect_contains(drop, x, y)) {
            ribbon_drop_click(app, s->w, x, y - ribbon.y);
            after_command(s, false);
            return SHELL_NONE;
        }
        if (rect_contains(ribbon, x, y)) {
            ribbon_click(app, ribbon_hit(app, s->w, x, y - ribbon.y), button);
            after_command(s, false);
            return SHELL_NONE;
        }
        if (app->ribbon_open) {
            app->ribbon_open = 0;
            return SHELL_NONE;
        }
        if (panel_click(s, x, y, button))
            return SHELL_NONE;
        if (rect_contains(c, x, y)) {
            s->drag_view = true;
            view_input(app, PTR_DOWN, x - c.x, y - c.y, button, mods);
            after_command(s, false);
        }
        return SHELL_NONE;
    }
    if (app->drag.active) {
        if (phase == PTR_UP)
            ui_drag_end(app, work_area(s), x, y);
        else
            ui_drag_move(app, work_area(s), x, y);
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

CursorKind shell_cursor(const Shell *s, int x, int y)
{
    App *app = s->app;
    if (app->dialog.active || s->open_menu >= 0)
        return CUR_ARROW;
    if (app->drag.moving)
        return CUR_MOVE;
    Rect drop = ribbon_drop_rect(app, s->w);
    drop.y += ribbon_area(s).y;
    if (rect_contains(drop, x, y))
        return CUR_ARROW;
    Rect panels[PANEL_COUNT];
    Rect c = ui_layout(app, work_area(s), panels);
    for (int i = 0; i < PANEL_COUNT; i++)
        if (ui_panel_visible(app, (Panel)i) && rect_contains(panels[i], x, y))
            return y - panels[i].y <= UI_TITLE_H ? CUR_MOVE : CUR_ARROW;
    if (!rect_contains(c, x, y))
        return CUR_ARROW;
    return view_cursor(app, x - c.x, y - c.y);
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
    if (!app->help && (key == SHELL_KEY_BACKSPACE || key == SHELL_KEY_TAB))
        return;
    app_key(app, key, mods);
    after_command(s, false);
}
