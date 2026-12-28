#include "ui.h"
#include "script.h"

#include <math.h>
#include <stdio.h>

#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))

const char *const ui_panel_names[PANEL_COUNT] = {"Tools", "Options", "Colors", "Turtle", "Measure"};

static const MenuEntry file_menu[] = {
    {"New...        ^N", CMD_NEW, 0},       {"Open...       ^O", CMD_OPEN, 0},
    {"Save          ^S", CMD_SAVE, 0},      {"Save As...", CMD_SAVEAS, 0},
    {"Print to PS.. ^P", CMD_PRINT, 0},     {"Run Lua...    ^L", CMD_RUNFILE, 0},
    {"Exit          ^Q", CMD_QUIT, 0},
};
static const MenuEntry edit_menu[] = {
    {"Undo          ^Z", CMD_UNDO, 0},      {"Redo          ^Y", CMD_REDO, 0},
    {"Repeat", CMD_REPEAT, 0},              {"Cut           ^X", CMD_CUT, 0},
    {"Copy          ^C", CMD_COPY, 0},      {"Paste         ^V", CMD_PASTE, 0},
    {"Clear Sel    Del", CMD_DELETE, 0},    {"Select All    ^A", CMD_SELECTALL, 0},
    {"Copy To...", CMD_COPYTO, 0},          {"Paste From...", CMD_PASTEFROM, 0},
};
static const MenuEntry view_menu[] = {
    {"Tools panel", CMD_PANEL, PANEL_TOOLS},     {"Options panel", CMD_PANEL, PANEL_OPTIONS},
    {"Color panel", CMD_PANEL, PANEL_COLORS},    {"Turtle panel", CMD_PANEL, PANEL_TURTLE},
    {"Measure panel", CMD_PANEL, PANEL_MEASURE}, {"Rulers        ^R", CMD_RULERS, 0},
    {"Pixel grid    ^G", CMD_PIXELGRID, 0},      {"Unit grid", CMD_UNITGRID, 0},
    {"Thumbnail", CMD_THUMB, 0},                 {"Zoom in        +", CMD_ZOOMIN, 0},
    {"Zoom out       -", CMD_ZOOMOUT, 0},        {"Zoom 100%      0", CMD_ZOOMRESET, 0},
};
static const MenuEntry image_menu[] = {
    {"Flip horizontal", CMD_FLIPH, 0},        {"Flip vertical", CMD_FLIPV, 0},
    {"Rotate 90", CMD_ROTATE, 1},             {"Rotate 180", CMD_ROTATE, 2},
    {"Rotate 270", CMD_ROTATE, 3},            {"Stretch/Skew...", CMD_STRETCH, 0},
    {"Invert        ^I", CMD_INVERT, 0},      {"Attributes...", CMD_ATTRIBUTES, 0},
    {"Clear image", CMD_CLEAR, 0},            {"Draw opaque", CMD_OPAQUE, 0},
};
static const MenuEntry color_menu[] = {
    {"Edit foreground...", CMD_EDITFG, 0},
    {"Edit background...", CMD_EDITBG, 0},
    {"Swap           x", CMD_SWAP, 0},
};
static const MenuEntry help_menu[] = {
    {"Keys", CMD_KEYS, 0},
    {"About", CMD_ABOUT, 0},
};

const Menu ui_menus[] = {
    {"File", file_menu, COUNT(file_menu)},    {"Edit", edit_menu, COUNT(edit_menu)},
    {"View", view_menu, COUNT(view_menu)},    {"Image", image_menu, COUNT(image_menu)},
    {"Colors", color_menu, COUNT(color_menu)}, {"Help", help_menu, COUNT(help_menu)},
};
const int ui_menu_count = COUNT(ui_menus);

bool ui_menu_checked(const App *app, const MenuEntry *e)
{
    switch (e->cmd) {
    case CMD_PANEL:
        return app->docks[e->arg].visible;
    case CMD_RULERS:
        return app->rulers;
    case CMD_PIXELGRID:
        return app->pixel_grid;
    case CMD_UNITGRID:
        return app->unit_grid;
    case CMD_THUMB:
        return app->thumbnail;
    case CMD_OPAQUE:
        return app->opaque;
    default:
        return false;
    }
}

static Item *add(Item *items, int *n, ItemKind kind, const char *label, Command cmd, int arg,
                 bool active)
{
    static Item spare;
    Item *it = *n < UI_ITEMS ? &items[(*n)++] : &spare;
    *it = (Item){.kind = kind, .cmd = cmd, .arg = arg, .active = active};
    snprintf(it->label, sizeof it->label, "%s", label);
    return it;
}

static void option_items(const App *app, Item *items, int *n)
{
    static const int sizes[] = {1, 2, 4, 8, 16, 32};
    static const char *const brushes[BRUSH_COUNT] = {"Round", "Square", "Slash", "Bslash"};
    static const char *const modes[SHAPE_COUNT] = {"Outline", "Both", "Filled"};
    Tool t = app->tool;
    char label[32];
    if (t == TOOL_BRUSH || t == TOOL_ERASER || t == TOOL_AIRBRUSH ||
        (t >= TOOL_LINE && t <= TOOL_ROUNDED))
        for (int i = 0; i < COUNT(sizes); i++) {
            snprintf(label, sizeof label, "%dpx", sizes[i]);
            add(items, n, ITEM_BUTTON, label, CMD_SIZE, sizes[i], app->size == sizes[i]);
        }
    if (t == TOOL_BRUSH)
        for (int i = 0; i < BRUSH_COUNT; i++)
            add(items, n, ITEM_BUTTON, brushes[i], CMD_BRUSHSHAPE, i, (int)app->brush == i);
    if (t >= TOOL_RECT && t <= TOOL_ROUNDED)
        for (int i = 0; i < SHAPE_COUNT; i++)
            add(items, n, ITEM_BUTTON, modes[i], CMD_SHAPEMODE, i, (int)app->shape_mode == i);
    if (t == TOOL_FILL)
        for (int i = 0; i < PAT_COUNT; i++)
            add(items, n, ITEM_BUTTON, pattern_names[i], CMD_PATTERN, i, (int)app->pattern == i);
    if (t == TOOL_SELECT || t == TOOL_FREESELECT) {
        add(items, n, ITEM_BUTTON, "Opaque", CMD_OPAQUE, 0, app->opaque);
        add(items, n, ITEM_BUTTON, "All", CMD_SELECTALL, 0, false);
    }
    if (t == TOOL_ZOOM || t == TOOL_PAN) {
        add(items, n, ITEM_BUTTON, "Zoom +", CMD_ZOOMIN, 0, false);
        add(items, n, ITEM_BUTTON, "Zoom -", CMD_ZOOMOUT, 0, false);
        add(items, n, ITEM_BUTTON, "100%", CMD_ZOOMRESET, 0, app->zoom == 1);
    }
    if (!*n)
        add(items, n, ITEM_LABEL, tool_names[t], CMD_NONE, 0, false);
}

static void measure_items(const App *app, Item *items, int *n)
{
    char label[32], a[16], b[16];
    snprintf(label, sizeof label, "Unit: %s", unit_names[app->unit]);
    add(items, n, ITEM_BUTTON, label, CMD_UNIT, 0, false);
    snprintf(label, sizeof label, "DPI: %g", app->dpi);
    add(items, n, ITEM_BUTTON, label, CMD_DPI, 0, false);
    add(items, n, ITEM_BUTTON, "Pixel grid", CMD_PIXELGRID, 0, app->pixel_grid);
    add(items, n, ITEM_BUTTON, "Unit grid", CMD_UNITGRID, 0, app->unit_grid);
    int dx = app->measure_b.x - app->measure_a.x, dy = app->measure_b.y - app->measure_a.y;
    if (!app->measuring)
        dx = dy = 0;
    units_format(a, sizeof a, app->unit, app->dpi, hypot(dx, dy));
    snprintf(label, sizeof label, "Dist %s", a);
    add(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    double angle = dx || dy ? atan2(-dy, dx) * 180 / acos(-1.0) : 0;
    snprintf(label, sizeof label, "Angle %.1f", angle);
    add(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    units_format(a, sizeof a, app->unit, app->dpi, app->has_change ? app->change.w : 0);
    units_format(b, sizeof b, app->unit, app->dpi, app->has_change ? app->change.h : 0);
    add(items, n, ITEM_LABEL, "Last change:", CMD_NONE, 0, false);
    snprintf(label, sizeof label, "%.13s x %.13s", a, b);
    add(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
}

int ui_panel_items(const App *app, Panel panel, bool horizontal, Item *items, int *w, int *h)
{
    int n = 0, cols = 2, cw = 56, ch = 22, rows = 2;
    switch (panel) {
    case PANEL_TOOLS:
        for (int i = 0; i < TOOL_COUNT; i++)
            add(items, &n, ITEM_BUTTON, tool_names[i], CMD_TOOL, i, (int)app->tool == i);
        break;
    case PANEL_OPTIONS:
        option_items(app, items, &n);
        break;
    case PANEL_COLORS: {
        cols = 4;
        cw = ch = 20;
        Item *fg = add(items, &n, ITEM_SWATCH, "F", CMD_EDITFG, 0, true);
        fg->color = app->fg;
        Item *bg = add(items, &n, ITEM_SWATCH, "B", CMD_EDITBG, 0, true);
        bg->color = app->bg;
        add(items, &n, ITEM_BUTTON, "x", CMD_SWAP, 0, false);
        add(items, &n, ITEM_BUTTON, "+", CMD_EDITFG, 0, false);
        for (int i = 0; i < PALETTE_SIZE; i++)
            add(items, &n, ITEM_SWATCH, "", CMD_FG, i, false)->color = app->palette[i];
        break;
    }
    case PANEL_TURTLE:
        cols = 1;
        cw = 84;
        rows = 3;
        for (int i = 0; i < script_builtin_count(); i++)
            add(items, &n, ITEM_BUTTON, script_builtin_name(i), CMD_SCRIPT, i, false);
        add(items, &n, ITEM_BUTTON, "Run file...", CMD_RUNFILE, 0, false);
        break;
    case PANEL_MEASURE:
        cols = 1;
        cw = 112;
        ch = 18;
        rows = 4;
        measure_items(app, items, &n);
        break;
    default:
        break;
    }
    if (horizontal) {
        cols = (n + rows - 1) / rows;
        if (cols < 1)
            cols = 1;
    }
    for (int i = 0; i < n; i++)
        items[i].rect = (Rect){2 + (i % cols) * cw, UI_TITLE_H + 2 + (i / cols) * ch, cw, ch};
    int used_rows = (n + cols - 1) / cols;
    int min_w = panel == PANEL_COLORS ? 0 : 60;
    *w = cols * cw + 4;
    if (*w < min_w)
        *w = min_w;
    *h = UI_TITLE_H + used_rows * ch + 4;
    return n;
}

static void panel_size(void *ctx, int panel, bool horizontal, int *w, int *h)
{
    Item items[UI_ITEMS];
    ui_panel_items(ctx, (Panel)panel, horizontal, items, w, h);
}

Rect ui_layout(const App *app, Rect area, Rect panels[PANEL_COUNT])
{
    return dock_layout(app->docks, PANEL_COUNT, area, panel_size, (void *)app, panels);
}

void ui_drop_panel(App *app, Panel panel, Rect area, int px, int py, int grab_x, int grab_y)
{
    Dock *d = &app->docks[panel];
    d->side = dock_drop_side(area, px, py);
    if (d->side == DOCK_FLOAT) {
        d->x = px - grab_x;
        d->y = py - grab_y;
    }
}
