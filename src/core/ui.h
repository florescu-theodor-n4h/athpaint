#ifndef ATH_UI_H
#define ATH_UI_H

#include "app.h"

#define UI_ITEMS 48
#define UI_TITLE_H 16
#define UI_MENU_H 20
#define UI_STATUS_H 18

typedef enum { ITEM_BUTTON, ITEM_SWATCH, ITEM_LABEL } ItemKind;

typedef struct {
    ItemKind kind;
    char label[32];
    Command cmd;
    int arg;
    bool active;
    uint32_t color;
    Rect rect;
} Item;

typedef struct {
    const char *label;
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
Rect ui_layout(const App *app, Rect area, Rect panels[PANEL_COUNT]);
void ui_drop_panel(App *app, Panel panel, Rect area, int px, int py, int grab_x, int grab_y);

#endif
