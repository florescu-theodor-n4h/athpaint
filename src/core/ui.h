/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_UI_H
#define ATH_UI_H

#include "app.h"

#define UI_ITEMS 96
#define UI_TITLE_H 16
#define UI_MENU_H 20
#define UI_STATUS_H 18

typedef enum { ITEM_BUTTON, ITEM_SWATCH, ITEM_LABEL } ItemKind;

typedef struct {
    ItemKind kind;
    char label[48];
    Command cmd;
    int arg;
    bool active;
    uint32_t color;
    int span;
    Rect rect;
} Item;

typedef struct {
    const char *label;
    const char *shortcut;
    Command cmd;
    int arg;
} MenuEntry;

typedef struct {
    const char *title;
    const MenuEntry *entries;
    int n;
} Menu;

extern const Menu ui_menus[];
extern const int ui_menu_count;
extern const char *const ui_panel_names[PANEL_COUNT];

bool ui_menu_checked(const App *app, const MenuEntry *entry);
int ui_panel_items(const App *app, Panel panel, bool horizontal, Item *items, int *w, int *h);
bool ui_panel_visible(const App *app, Panel panel);
Rect ui_layout(const App *app, Rect area, Rect panels[PANEL_COUNT]);
void ui_drag_begin(App *app, Panel panel, int px, int py, Rect panel_rect);
void ui_drag_move(App *app, Rect area, int px, int py);
bool ui_drag_end(App *app, Rect area, int px, int py);
void ui_drag_cancel(App *app);

#endif
