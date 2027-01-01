/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "ui.h"
#include "font.h"
#include "opticon.h"
#include "scene.h"
#include "script.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
#define LIST_W 168
#define LAYER_ROWS 10
#define HIST_ROWS 11

const char *const ui_panel_names[PANEL_COUNT] = {
    "Tools", "Options", "Colors", "Layers", "History", "Graph", "Mesh", "Turtle", "Measure",
};

static const MenuEntry file_menu[] = {
    {"New...", "^N", CMD_NEW, 0},
    {"Open...", "^O", CMD_OPEN, 0},
    {"Save", "^S", CMD_SAVE, 0},
    {"Save As...", "", CMD_SAVEAS, 0},
    {"Document", "", CMD_DOCUMENT, 0},
    {"Export GIF...", "", CMD_EXPORTGIF, 0},
    {"Print...", "^P", CMD_PRINTDLG, 0},
    {"Print to PS...", "", CMD_PRINT, 0},
    {"Run Lua...", "^L", CMD_RUNFILE, 0},
    {"About", "", CMD_ABOUT, 0},
    {"Exit", "^Q", CMD_QUIT, 0},
};
static const MenuEntry edit_menu[] = {
    {"Undo", "^Z", CMD_UNDO, 0},
    {"Redo", "^Y", CMD_REDO, 0},
    {"Repeat", "", CMD_REPEAT, 0},
    {"Cut", "^X", CMD_CUT, 0},
    {"Copy", "^C", CMD_COPY, 0},
    {"Paste", "^V", CMD_PASTE, 0},
    {"Clear Sel", "Del", CMD_DELETE, 0},
    {"Select All", "^A", CMD_SELECTALL, 0},
    {"Copy To...", "", CMD_COPYTO, 0},
    {"Paste From...", "", CMD_PASTEFROM, 0},
};
static const MenuEntry view_menu[] = {
    {"Rulers", "^R", CMD_RULERS, 0},
    {"Pixel grid", "^G", CMD_PIXELGRID, 0},
    {"Unit grid", "", CMD_UNITGRID, 0},
    {"Grid", "", CMD_GRID, 0},
    {"Snap to grid", "", CMD_GRID, 1},
    {"Grid spacing...", "", CMD_GRID, 2},
    {"Thumbnail", "", CMD_THUMB, 0},
    {"Zoom in", "+", CMD_ZOOMIN, 0},
    {"Zoom out", "-", CMD_ZOOMOUT, 0},
    {"Zoom 100%", "0", CMD_ZOOMRESET, 0},
};
static const MenuEntry window_menu[] = {
    {"Tools panel", "", CMD_PANEL, PANEL_TOOLS},
    {"Options panel", "", CMD_PANEL, PANEL_OPTIONS},
    {"Color panel", "", CMD_PANEL, PANEL_COLORS},
    {"Layers panel", "", CMD_PANEL, PANEL_LAYERS},
    {"History panel", "", CMD_PANEL, PANEL_HISTORY},
    {"Graph panel", "", CMD_PANEL, PANEL_GRAPH},
    {"Mesh panel", "", CMD_PANEL, PANEL_MESH},
    {"Turtle panel", "", CMD_PANEL, PANEL_TURTLE},
    {"Measure panel", "", CMD_PANEL, PANEL_MEASURE},
};
static const MenuEntry layer_menu[] = {
    {"New layer", "", CMD_LAYER_ADD, 0},
    {"New group", "", CMD_GROUP_ADD, 0},
    {"Duplicate", "", CMD_LAYER_DUP, 0},
    {"Delete layer", "", CMD_LAYER_DEL, 0},
    {"Move up", "", CMD_LAYER_UP, 0},
    {"Move down", "", CMD_LAYER_DOWN, 0},
    {"Into group above", "", CMD_LAYER_IN, 0},
    {"Out of group", "", CMD_LAYER_OUT, 0},
    {"Merge down", "", CMD_LAYER_MERGE, 0},
    {"Flatten", "", CMD_LAYER_FLATTEN, 0},
    {"Properties...", "", CMD_LAYER_PROPS, 0},
    {"Cycle blend mode", "", CMD_LAYER_BLEND, 0},
    {"Lock layer", "", CMD_LAYER_LOCK, 0},
};
static const MenuEntry image_menu[] = {
    {"Flip horizontal", "", CMD_FLIPH, 0},
    {"Flip vertical", "", CMD_FLIPV, 0},
    {"Rotate 90", "", CMD_ROTATE, 1},
    {"Rotate 180", "", CMD_ROTATE, 2},
    {"Rotate 270", "", CMD_ROTATE, 3},
    {"Stretch/Skew...", "", CMD_STRETCH, 0},
    {"Invert", "^I", CMD_INVERT, 0},
    {"Attributes...", "", CMD_ATTRIBUTES, 0},
    {"Clear image", "", CMD_CLEAR, 0},
    {"Draw opaque", "", CMD_OPAQUE, 0},
    {"Color regions", "", CMD_REGIONS, 0},
    {"Maze fill", "", CMD_MAZE, 0},
};
static const MenuEntry effect_menu[] = {
    {"Grayscale", "", CMD_EFFECT, FX_GRAY},
    {"Sepia", "", CMD_EFFECT, FX_SEPIA},
    {"Brighter", "", CMD_EFFECT, FX_BRIGHTER},
    {"Darker", "", CMD_EFFECT, FX_DARKER},
    {"More contrast", "", CMD_EFFECT, FX_CONTRAST},
    {"Posterize", "", CMD_EFFECT, FX_POSTERIZE},
    {"Pixelate", "", CMD_EFFECT, FX_PIXELATE},
    {"Blur", "", CMD_EFFECT, FX_BLUR},
    {"Sharpen", "", CMD_EFFECT, FX_SHARPEN},
    {"Outline", "", CMD_EFFECT, FX_OUTLINE},
    {"Noise", "", CMD_EFFECT, FX_NOISE},
};
static const MenuEntry graph_menu[] = {
    {"Clear graph", "", CMD_GRAPH_CLEAR, 0},
    {"Directed edges", "", CMD_GRAPH_DIRECTED, 0},
    {"BFS", "", CMD_GRAPH_ALGO, GA_BFS},
    {"DFS", "", CMD_GRAPH_ALGO, GA_DFS},
    {"Dijkstra", "", CMD_GRAPH_ALGO, GA_DIJKSTRA},
    {"Prim", "", CMD_GRAPH_ALGO, GA_PRIM},
    {"Kruskal", "", CMD_GRAPH_ALGO, GA_KRUSKAL},
    {"Components", "", CMD_GRAPH_ALGO, GA_COMPONENTS},
    {"Strong", "", CMD_GRAPH_ALGO, GA_SCC},
    {"Color", "", CMD_GRAPH_ALGO, GA_COLOR},
    {"Bipartite", "", CMD_GRAPH_ALGO, GA_BIPARTITE},
    {"Topo", "", CMD_GRAPH_ALGO, GA_TOPO},
    {"Bridges", "", CMD_GRAPH_ALGO, GA_BRIDGES},
    {"Cuts", "", CMD_GRAPH_ALGO, GA_CUTS},
    {"Draw to layer", "", CMD_GRAPH_STAMP, 0},
    {"Report", "", CMD_GRAPH_REPORT, 0},
    {"Tree to new layer", "", CMD_GRAPH_TREE, 0},
    {"From picture regions", "", CMD_GRAPH_SOURCE, SRC_REGIONS},
    {"From 3D struts", "", CMD_GRAPH_SOURCE, SRC_STRUTS},
};
static const MenuEntry demo_menu[] = {
    {"Directory tree...", "", CMD_GRAPH_SOURCE, SRC_FILES},
    {"Process tree", "", CMD_GRAPH_SOURCE, SRC_PROCESSES},
    {"Network routes", "", CMD_GRAPH_SOURCE, SRC_ROUTES},
    {"Device tree", "", CMD_GRAPH_SOURCE, SRC_DEVICES},
};
static const MenuEntry mesh_menu[] = {
    {"Cube", "", CMD_SCENE_ADD, MESH_CUBE},
    {"Tetra", "", CMD_SCENE_ADD, MESH_TETRA},
    {"Octa", "", CMD_SCENE_ADD, MESH_OCTA},
    {"Icosa", "", CMD_SCENE_ADD, MESH_ICOSA},
    {"Sphere", "", CMD_SCENE_ADD, MESH_SPHERE},
    {"Cylinder", "", CMD_SCENE_ADD, MESH_CYLINDER},
    {"Torus", "", CMD_SCENE_ADD, MESH_TORUS},
    {"Import...", "", CMD_SCENE_OP, SOP_IMPORT},
    {"Run", " ", CMD_SCENE_OP, SOP_RUN},
    {"Analyze", "", CMD_SCENE_OP, SOP_INSPECT},
    {"Normalize", "", CMD_MESH_OP, MOP_NORMALIZE},
    {"Flip normals", "", CMD_MESH_OP, MOP_FLIP},
    {"Subdivide", "", CMD_MESH_OP, MOP_SUBDIVIDE},
    {"Face colors", "", CMD_MESH_OP, MOP_COLOR_FACES},
    {"Cycle style", "", CMD_MESH_OP, MOP_STYLE},
    {"Projection", "", CMD_MESH_OP, MOP_PROJECTION},
    {"Clear picks", "", CMD_MESH_OP, MOP_CLEAR_PICKS},
    {"Stamp to layer", "", CMD_MESH_OP, MOP_STAMP},
    {"Clear mesh", "", CMD_MESH_OP, MOP_CLEAR},
};
static const MenuEntry color_menu[] = {
    {"Edit foreground...", "", CMD_EDITFG, 0},
    {"Edit background...", "", CMD_EDITBG, 0},
    {"Swap", "x", CMD_SWAP, 0},
    {"Keep color", "", CMD_COLOR_ADD, 0},
    {"Pick from screen", "", CMD_SCREEN_PICK, 0},
};
static const MenuEntry settings_menu[] = {
    {"Classic text", "", CMD_THEME, THEME_CLASSIC},
    {"Ribbon icons", "", CMD_THEME, THEME_RIBBON},
    {"GTK file dialogs", "", CMD_GTKFILES, 0},
    {"3D API acceleration", "", CMD_ACCEL, 0},
    {"Scale: auto", "", CMD_SCALE, 0},
    {"Scale: 1x", "", CMD_SCALE, 1},
    {"Scale: 2x", "", CMD_SCALE, 2},
    {"Scale: 3x", "", CMD_SCALE, 3},
};
static const MenuEntry help_menu[] = {
    {"Manual", "", CMD_MANUAL, 0},
    {"Keys", "", CMD_KEYS, 0},
    {"About", "", CMD_ABOUT, 0},
    {"English", "", CMD_LANG, 0},
    {"Rom\xc3\xa2n\xc4\x83", "", CMD_LANG, 1},
    {"Deutsch", "", CMD_LANG, 2},
    {"Fran\xc3\xa7" "ais", "", CMD_LANG, 3},
    {"Espa\xc3\xb1ol", "", CMD_LANG, 4},
};

const Menu ui_menus[] = {
    {"File", file_menu, COUNT(file_menu)},     {"Edit", edit_menu, COUNT(edit_menu)},
    {"View", view_menu, COUNT(view_menu)},     {"Window", window_menu, COUNT(window_menu)},
    {"Layer", layer_menu, COUNT(layer_menu)},  {"Image", image_menu, COUNT(image_menu)},
    {"Effects", effect_menu, COUNT(effect_menu)},
    {"Graph", graph_menu, COUNT(graph_menu)},  {"3D", mesh_menu, COUNT(mesh_menu)},
    {"Colors", color_menu, COUNT(color_menu)}, {"Demos", demo_menu, COUNT(demo_menu)},
    {"Help", help_menu, COUNT(help_menu)},
    {"Settings", settings_menu, COUNT(settings_menu)},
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
    case CMD_GRID:
        return e->arg == 0 ? app->grid : e->arg == 1 && app->snap;
    case CMD_UNITGRID:
        return app->unit_grid;
    case CMD_THUMB:
        return app->thumbnail;
    case CMD_OPAQUE:
        return app->opaque;
    case CMD_GRAPH_DIRECTED:
        return app->gs.g.directed;
    case CMD_LANG:
        return l10n_index() == e->arg;
    case CMD_THEME:
        return (int)app->theme == e->arg;
    case CMD_ACCEL:
        return app->accel;
    case CMD_GTKFILES:
        return app->gtk_dialogs;
    case CMD_SCALE:
        return app->ui_scale == e->arg;
    default:
        return false;
    }
}

static Item *add(Item *items, int *n, ItemKind kind, const char *label, Command cmd, int arg,
                 bool active)
{
    static Item spare;
    Item *it = *n < UI_ITEMS ? &items[(*n)++] : &spare;
    *it = (Item){.kind = kind, .cmd = cmd, .arg = arg, .active = active, .span = 1};
    snprintf(it->label, sizeof it->label, "%s", label);
    return it;
}

static void add_wide(Item *items, int *n, ItemKind kind, const char *label, Command cmd, int arg,
                     bool active)
{
    add(items, n, kind, label, cmd, arg, active)->span = 99;
}

static void wrap_text(Item *items, int *n, const char *text, int limit)
{
    const char *p = text;
    while (*p) {
        const char *q = p, *space = NULL, *end;
        int count = 0;
        for (;;) {
            const char *next = q;
            int cp = utf8_next(&next);
            if (cp == 0) {
                end = q;
                break;
            }
            if (count == limit) {
                end = space && space > p ? space : q;
                break;
            }
            if (cp == ' ')
                space = q;
            q = next;
            count++;
        }
        if (end == p) {
            const char *next = p;
            utf8_next(&next);
            end = next;
        }
        char piece[48];
        int len = (int)(end - p);
        if (len > (int)sizeof piece - 1)
            len = (int)sizeof piece - 1;
        memcpy(piece, p, (size_t)len);
        piece[len] = 0;
        add_wide(items, n, ITEM_LABEL, piece, CMD_NONE, 0, false);
        p = end;
        while (*p == ' ')
            p++;
    }
}

const char *const brush_names[BRUSH_COUNT] = {"Round", "Square", "Slash", "Bslash",
    "Diamond", "Ring", "Flat", "Tall", "Speckle"};

static void option_items(const App *app, Item *items, int *n)
{
    static const int sizes[] = {1, 2, 4, 8, 16, 32};
    static const int sides[] = {3, 4, 5, 6, 8, 12};
    static const char *const modes[SHAPE_COUNT] = {"Outline", "Both", "Filled"};
    Tool t = app->tool;
    char label[32];
    bool sized = t == TOOL_BRUSH || t == TOOL_ERASER || t == TOOL_AIRBRUSH ||
                 (t >= TOOL_LINE && t <= TOOL_NGON) || t == TOOL_PATH;
    if (sized)
        for (int i = 0; i < COUNT(sizes); i++) {
            snprintf(label, sizeof label, "%dpx", sizes[i]);
            add(items, n, ITEM_BUTTON, label, CMD_SIZE, sizes[i], app->size == sizes[i]);
        }
    if (t == TOOL_BRUSH)
        for (int i = 0; i < BRUSH_COUNT; i++)
            add(items, n, ITEM_BUTTON, _(brush_names[i]), CMD_BRUSHSHAPE, i, (int)app->brush == i);
    if (t >= TOOL_RECT && t <= TOOL_NGON)
        for (int i = 0; i < SHAPE_COUNT; i++)
            add(items, n, ITEM_BUTTON, _(modes[i]), CMD_SHAPEMODE, i, (int)app->shape_mode == i);
    if (t == TOOL_STAR || t == TOOL_NGON)
        for (int i = 0; i < COUNT(sides); i++) {
            snprintf(label, sizeof label, "%d %s", sides[i], _("sides"));
            add(items, n, ITEM_BUTTON, label, CMD_SIDES, sides[i], app->sides == sides[i]);
        }
    if (t == TOOL_GRADIENT) {
        add(items, n, ITEM_BUTTON, _("Linear"), CMD_GRADMODE, 0, !app->radial);
        add(items, n, ITEM_BUTTON, _("Radial"), CMD_GRADMODE, 1, app->radial);
    }
    if (t == TOOL_FILL)
        for (int i = 0; i < PAT_COUNT; i++)
            add(items, n, ITEM_BUTTON, _(pattern_names[i]), CMD_PATTERN, i,
                (int)app->pattern == i);
    if (t == TOOL_SELECT || t == TOOL_FREESELECT) {
        add(items, n, ITEM_BUTTON, _("Opaque"), CMD_OPAQUE, 0, app->opaque);
        add(items, n, ITEM_BUTTON, _("All"), CMD_SELECTALL, 0, false);
    }
    if (t == TOOL_WAND || t == TOOL_MAZE || t == TOOL_FRACTAL) {
        static const int steps[] = {0, 16, 32, 64, 128};
        char label[48];
        for (int i = 0; i < 5; i++) {
            snprintf(label, sizeof label, _("Tol. %d"), steps[i]);
            add(items, n, ITEM_BUTTON, label, CMD_TOLERANCE, steps[i], app->tolerance == steps[i]);
        }
    }
    if (t == TOOL_FRACTAL)
        for (int i = 0; i < FRAC_COUNT; i++)
            add(items, n, ITEM_BUTTON, _(fractal_names[i]), CMD_FRACTAL, i,
                (int)app->fractal == i);
    if (t == TOOL_MAZE)
        add(items, n, ITEM_BUTTON, _("Solution"), CMD_FRACTAL, -1, app->maze_solve);
    if (t == TOOL_WAND)
        wrap_text(items, n, _("Right click: that color everywhere."), 19);
    if (t == TOOL_MAZE || t == TOOL_FRACTAL)
        wrap_text(items, n, _("Click inside a shape or selection."), 19);
    if (t == TOOL_ZOOM || t == TOOL_PAN) {
        add(items, n, ITEM_BUTTON, _("Zoom +"), CMD_ZOOMIN, 0, false);
        add(items, n, ITEM_BUTTON, _("Zoom -"), CMD_ZOOMOUT, 0, false);
        add(items, n, ITEM_BUTTON, "100%", CMD_ZOOMRESET, 0, app->zoom == 1);
    }
    if (t == TOOL_GRAPH)
        wrap_text(items, n, _("Click: vertex. Drag: edge. Right click: delete."), 19);
    if (t == TOOL_MESH)
        wrap_text(items, n,
                  app_scene_active(app) ? _("Left: use tool. Right: orbit. Wheel: zoom.")
                                        : _("Drag: rotate. Click: pick vertex."),
                  19);
    if (t == TOOL_MESH && app_scene_active(app)) {
        const Scene *s = app->ms.scene;
        char name[32], line[64];
        bool linking = s->from_kind != SEL_NONE;
        scene_describe(s, linking ? s->from_kind : s->sel,
                       linking ? s->from_index : s->sel_index, name, sizeof name);
        if (name[0]) {
            snprintf(line, sizeof line, linking ? _("From: %s") : _("Selected: %s"), name);
            wrap_text(items, n, line, 19);
        }
        if (linking)
            wrap_text(items, n, _("Now pick the other end. Esc cancels."), 19);
    }
    if (!*n)
        add_wide(items, n, ITEM_LABEL, _(tool_names[t]), CMD_NONE, 0, false);
}

static void measure_items(const App *app, Item *items, int *n)
{
    char label[48], a[24], b[24];
    snprintf(label, sizeof label, _("Unit: %s"), unit_names[app->unit]);
    add(items, n, ITEM_BUTTON, label, CMD_UNIT, 0, false);
    snprintf(label, sizeof label, _("DPI: %g"), app->dpi);
    add(items, n, ITEM_BUTTON, label, CMD_DPI, 0, false);
    add(items, n, ITEM_BUTTON, _("Pixel grid"), CMD_PIXELGRID, 0, app->pixel_grid);
    add(items, n, ITEM_BUTTON, _("Unit grid"), CMD_UNITGRID, 0, app->unit_grid);
    int dx = app->measure_b.x - app->measure_a.x, dy = app->measure_b.y - app->measure_a.y;
    if (!app->measuring)
        dx = dy = 0;
    units_format(a, sizeof a, app->unit, app->dpi, hypot(dx, dy));
    snprintf(label, sizeof label, _("Dist %s"), a);
    add(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    double angle = dx || dy ? atan2(-dy, dx) * 180 / acos(-1.0) : 0;
    snprintf(label, sizeof label, _("Angle %.1f"), angle);
    add(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    units_format(a, sizeof a, app->unit, app->dpi, app->has_change ? app->change.w : 0);
    units_format(b, sizeof b, app->unit, app->dpi, app->has_change ? app->change.h : 0);
    add(items, n, ITEM_LABEL, _("Last change:"), CMD_NONE, 0, false);
    snprintf(label, sizeof label, "%.13s x %.13s", a, b);
    add(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
}

static void graph_items(const App *app, Item *items, int *n)
{
    const GraphState *gs = &app->gs;
    for (int i = GA_BFS; i < GA_COUNT; i++)
        add(items, n, ITEM_BUTTON, _(graph_algo_names[i]), CMD_GRAPH_ALGO, i, gs->algo == (GraphAlgo)i);
    add(items, n, ITEM_BUTTON, _("Directed"), CMD_GRAPH_DIRECTED, 0, gs->g.directed);
    add(items, n, ITEM_BUTTON, _("Clear"), CMD_GRAPH_CLEAR, 0, false);
    add(items, n, ITEM_BUTTON, _("Draw"), CMD_GRAPH_STAMP, 0, false);
    add(items, n, ITEM_BUTTON, _("Report"), CMD_GRAPH_REPORT, 0, false);
    add(items, n, ITEM_BUTTON, _("Tree"), CMD_GRAPH_TREE, 0, false);
    add(items, n, ITEM_BUTTON, _("Regions"), CMD_REGIONS, 0, false);
    add(items, n, ITEM_BUTTON, _("Maze"), CMD_TOOL, TOOL_MAZE, app->tool == TOOL_MAZE);
    char label[48];
    snprintf(label, sizeof label, _("V=%d E=%d"), gs->g.n, gs->g.m);
    add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    snprintf(label, sizeof label, _("Source %d, target %d"), gs->src, gs->dst);
    add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    if (gs->info[0])
        wrap_text(items, n, gs->info, 22);
}

static void scene_items(const App *app, Item *items, int *n)
{
    const Scene *s = app->ms.scene;
    char label[48];
    add_wide(items, n, ITEM_LABEL, _("Tools"), CMD_NONE, 0, false);
    for (int i = 0; i < STOOL_COUNT; i++)
        add(items, n, ITEM_BUTTON, _(scene_tool_name((SceneTool)i)), CMD_SCENE_TOOL, i,
            (int)s->tool == i);
    add_wide(items, n, ITEM_LABEL, _("Add"), CMD_NONE, 0, false);
    for (int i = 0; i < MESH_PRIM_COUNT; i++)
        add(items, n, ITEM_BUTTON, _(mesh_prim_names[i]), CMD_SCENE_ADD, i, false);
    add(items, n, ITEM_BUTTON, _("Import..."), CMD_SCENE_OP, SOP_IMPORT, false);
    add_wide(items, n, ITEM_LABEL, _("Scene"), CMD_NONE, 0, false);
    static const char *const axes[SAXIS_COUNT] = {"Free", "X", "Y", "Z"};
    add(items, n, ITEM_BUTTON, s->running ? _("Stop") : _("Run"), CMD_SCENE_OP, SOP_RUN,
        s->running);
    add(items, n, ITEM_BUTTON, _("Step"), CMD_SCENE_OP, SOP_STEP, false);
    add(items, n, ITEM_BUTTON, _("Reset"), CMD_SCENE_OP, SOP_RESET, false);
    snprintf(label, sizeof label, "%s: %s", _("Axis"), _(axes[s->axis]));
    add(items, n, ITEM_BUTTON, label, CMD_SCENE_OP, SOP_AXIS, false);
    const struct {
        const char *label;
        SceneOp op;
        bool on;
    } toggles[] = {
        {_("Snap"), SOP_SNAP, s->snap},       {_("Gravity"), SOP_GRAVITY, s->gravity},
        {_("Ground"), SOP_GROUND, s->ground}, {_("Grid"), SOP_GRID, s->grid},
    };
    for (int i = 0; i < COUNT(toggles); i++)
        add(items, n, ITEM_BUTTON, toggles[i].label, CMD_SCENE_OP, toggles[i].op, toggles[i].on);
    add(items, n, ITEM_BUTTON, s->cam.persp ? _("Perspective") : _("Ortho"), CMD_SCENE_OP,
        SOP_PERSP, s->cam.persp);
    add(items, n, ITEM_BUTTON, _("Center"), CMD_SCENE_OP, SOP_CENTER, false);
    add(items, n, ITEM_BUTTON, _("Pin"), CMD_SCENE_OP, SOP_PIN, false);
    add(items, n, ITEM_BUTTON, _("Guide"), CMD_SCENE_OP, SOP_GUIDE, false);
    add(items, n, ITEM_BUTTON, _("Dup"), CMD_SCENE_OP, SOP_DUPLICATE, false);
    add(items, n, ITEM_BUTTON, _("Delete"), CMD_SCENE_OP, SOP_DELETE, false);
    add(items, n, ITEM_BUTTON, _("Clear"), CMD_SCENE_OP, SOP_CLEAR, false);
    add(items, n, ITEM_BUTTON, _("Analyze"), CMD_SCENE_OP, SOP_INSPECT, false);
    add(items, n, ITEM_BUTTON, _("Stamp"), CMD_SCENE_OP, SOP_STAMP, false);
    add(items, n, ITEM_BUTTON, _("Save..."), CMD_SCENE_OP, SOP_SAVE, false);
    add(items, n, ITEM_BUTTON, _("Load..."), CMD_SCENE_OP, SOP_LOAD, false);
    add(items, n, ITEM_BUTTON, _("Export..."), CMD_SCENE_OP, SOP_EXPORT, false);
}

static void mesh_items(const App *app, Item *items, int *n)
{
    const MeshState *ms = &app->ms;
    static const char *const styles[MSTYLE_COUNT] = {"Wire", "Flat", "Both"};
    if (!ms->mesh && ms->scene) {
        scene_items(app, items, n);
        return;
    }
    add_wide(items, n, ITEM_BUTTON, _("Back to scene"), CMD_MESH_OP, MOP_CLEAR, false);
    static const struct {
        const char *label;
        MeshOp op;
    } ops[] = {
        {"Normalize", MOP_NORMALIZE}, {"Flip", MOP_FLIP}, {"Subdivide", MOP_SUBDIVIDE},
        {"Bigger", MOP_BIGGER},       {"Smaller", MOP_SMALLER},
    };
    for (int i = 0; i < COUNT(ops); i++)
        add(items, n, ITEM_BUTTON, _(ops[i].label), CMD_MESH_OP, ops[i].op, false);
    add(items, n, ITEM_BUTTON, _("Faces"), CMD_MESH_OP, MOP_COLOR_FACES, ms->face_color != NULL);
    char label[48];
    snprintf(label, sizeof label, "%s: %s", _("Style"), _(styles[ms->style]));
    add(items, n, ITEM_BUTTON, label, CMD_MESH_OP, MOP_STYLE, false);
    add(items, n, ITEM_BUTTON, ms->cam.persp ? _("Perspective") : _("Ortho"), CMD_MESH_OP,
        MOP_PROJECTION, ms->cam.persp);
    add(items, n, ITEM_BUTTON, _("Clear picks"), CMD_MESH_OP, MOP_CLEAR_PICKS, false);
    add(items, n, ITEM_BUTTON, _("Stamp"), CMD_MESH_OP, MOP_STAMP, false);
    if (!ms->mesh)
        return;
    const MeshInfo *in = &ms->info;
    snprintf(label, sizeof label, "%.40s", ms->name);
    add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    snprintf(label, sizeof label, "V=%d E=%d F=%d", in->v, in->e, in->f);
    add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    char genus[16];
    if (in->genus >= 0)
        snprintf(genus, sizeof genus, "%d", in->genus);
    else
        snprintf(genus, sizeof genus, "-");
    snprintf(label, sizeof label, _("Euler %d, genus %s"), in->euler, genus);
    add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    snprintf(label, sizeof label, _("%d parts, %s"), in->components,
             in->closed ? _("closed") : _("open"));
    add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    snprintf(label, sizeof label, "%s: %s", _("Orientable"), in->orientable ? _("yes") : _("no"));
    add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    snprintf(label, sizeof label, _("BVH %d nodes, depth %d"), ms->bvh_nodes, ms->bvh_depth);
    add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    if (ms->ncolors) {
        snprintf(label, sizeof label, _("Faces need %d colors"), ms->ncolors);
        add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    }
    if (ms->npath) {
        snprintf(label, sizeof label, _("Path: %d edges"), ms->npath - 1);
        add_wide(items, n, ITEM_LABEL, label, CMD_NONE, 0, false);
    }
}

static Layer *nth_sibling(Layer *first, int i)
{
    while (i-- > 0)
        first = first->next;
    return first;
}

static void collect_layers(Layer *parent, Layer **rows, int *count, int max)
{
    int kids = 0;
    for (Layer *k = parent->first; k; k = k->next)
        kids++;
    for (int i = kids - 1; i >= 0 && *count < max; i--) {
        Layer *k = nth_sibling(parent->first, i);
        rows[(*count)++] = k;
        if (k->group && !k->collapsed)
            collect_layers(k, rows, count, max);
    }
}

static int layers_panel(const App *app, bool horizontal, Item *items, int *n)
{
    static const struct {
        const char *label;
        Command cmd;
    } actions[] = {
        {"+Layer", CMD_LAYER_ADD}, {"+Group", CMD_GROUP_ADD}, {"Dup", CMD_LAYER_DUP},
        {"Delete", CMD_LAYER_DEL}, {"Up", CMD_LAYER_UP},      {"Down", CMD_LAYER_DOWN},
        {"In", CMD_LAYER_IN},      {"Out", CMD_LAYER_OUT},    {"Merge", CMD_LAYER_MERGE},
        {"Flatten", CMD_LAYER_FLATTEN}, {"Props", CMD_LAYER_PROPS}, {"Lock", CMD_LAYER_LOCK},
    };
    const Doc *doc = &app->doc;
    const Layer *act = doc->active ? doc->active : doc->leaf;
    int cw = (LIST_W - 4) / 3, y = UI_TITLE_H + 2;
    for (int k = 0; k < COUNT(actions); k++) {
        Item *it = add(items, n, ITEM_BUTTON, _(actions[k].label), actions[k].cmd, 0,
                       actions[k].cmd == CMD_LAYER_LOCK && act->locked);
        it->rect = (Rect){2 + (k % 3) * cw, y + (k / 3) * 18, cw, 18};
    }
    y += 4 * 18 + 2;
    char text[48];
    snprintf(text, sizeof text, "%s: %s", _("Blend"), _(blend_names[act->blend]));
    add(items, n, ITEM_BUTTON, text, CMD_LAYER_BLEND, 0, false)->rect =
        (Rect){2, y, LIST_W - 4, 18};
    y += 20;
    add(items, n, ITEM_BUTTON, "-", CMD_LAYER_OPACITY, act->opacity - 10, false)->rect =
        (Rect){2, y, 20, 18};
    snprintf(text, sizeof text, "%s %d%%", _("Opacity"), act->opacity);
    add(items, n, ITEM_LABEL, text, CMD_NONE, 0, false)->rect =
        (Rect){24, y + 2, LIST_W - 48, 14};
    add(items, n, ITEM_BUTTON, "+", CMD_LAYER_OPACITY, act->opacity + 10, false)->rect =
        (Rect){LIST_W - 22, y, 20, 18};
    y += 20;
    for (int k = 0; k < 4; k++) {
        int value = 25 * (k + 1);
        snprintf(text, sizeof text, "%d%%", value);
        add(items, n, ITEM_BUTTON, text, CMD_LAYER_OPACITY, value, act->opacity == value)->rect =
            (Rect){2 + k * ((LIST_W - 4) / 4), y, (LIST_W - 4) / 4, 18};
    }
    y += 20;

    static Layer *rows[DOC_MAX_NODES];
    int count = 0, max_rows = horizontal ? 4 : LAYER_ROWS;
    collect_layers(doc->root, rows, &count, DOC_MAX_NODES);
    int at = 0;
    for (int i = 0; i < count; i++)
        if (rows[i] == doc->active)
            at = i;
    int start = at - max_rows / 2;
    if (start > count - max_rows)
        start = count - max_rows;
    if (start < 0)
        start = 0;
    for (int i = start; i < count && i < start + max_rows; i++) {
        Layer *l = rows[i];
        int x = 2 + (layer_depth(l) > 5 ? 5 : layer_depth(l)) * 8;
        Item *eye = add(items, n, ITEM_BUTTON, l->visible ? "o" : ".", CMD_LAYER_VIS, l->id, false);
        eye->rect = (Rect){x, y, 16, 16};
        x += 17;
        if (l->group) {
            Item *fold = add(items, n, ITEM_BUTTON, l->collapsed ? "+" : "-", CMD_LAYER_FOLD,
                             l->id, false);
            fold->rect = (Rect){x, y, 14, 16};
            x += 15;
        }
        snprintf(text, sizeof text, l->group ? "[%.30s]%s" : "%.30s%s", l->name,
                 l == doc->leaf && l != doc->active ? " *" : "");
        add(items, n, ITEM_BUTTON, text, CMD_LAYER_SELECT, l->id, l == doc->active)->rect =
            (Rect){x, y, LIST_W - 2 - x, 16};
        y += 17;
    }
    return y + 4;
}

static int branch_indent(const HistNode *node)
{
    int k = 0;
    for (const HistNode *p = node->parent; p; p = p->parent)
        k += p->nkids > 1;
    return k > 6 ? 6 : k;
}

static int history_panel(const App *app, bool horizontal, Item *items, int *n)
{
    int y = UI_TITLE_H + 2, half = (LIST_W - 4) / 2;
    add(items, n, ITEM_BUTTON, _("Undo"), CMD_UNDO, 0, false)->rect = (Rect){2, y, half, 18};
    add(items, n, ITEM_BUTTON, _("Redo"), CMD_REDO, 0, false)->rect = (Rect){2 + half, y, half, 18};
    y += 20;
    char text[48];
    snprintf(text, sizeof text, _("Nodes %d, leaves %d"), app->hist.count,
             hist_leaves(&app->hist));
    add(items, n, ITEM_LABEL, text, CMD_NONE, 0, false)->rect = (Rect){2, y, LIST_W - 4, 14};
    y += 16;
    static HistRow rows[4096];
    int count = hist_rows(&app->hist, rows, 4096);
    int max_rows = horizontal ? 4 : HIST_ROWS, at = 0;
    for (int i = 0; i < count; i++)
        if (rows[i].current)
            at = i;
    int start = at - max_rows / 2;
    if (start > count - max_rows)
        start = count - max_rows;
    if (start < 0)
        start = 0;
    for (int i = start; i < count && i < start + max_rows; i++) {
        const HistRow *r = &rows[i];
        snprintf(text, sizeof text, "%s%.34s", r->current ? "> " : r->on_path ? "* " : "  ",
                 _(r->node->label));
        int x = 2 + branch_indent(r->node) * 6;
        add(items, n, ITEM_BUTTON, text, CMD_HIST_GOTO, r->node->id, r->current)->rect =
            (Rect){x, y, LIST_W - 2 - x, 16};
        y += 17;
    }
    return y + 4;
}

static void place_grid(Item *items, int n, int cols, int cw, int ch, int *rows_used)
{
    int col = 0, row = 0;
    for (int i = 0; i < n; i++) {
        Item *it = &items[i];
        if (it->span >= cols) {
            if (col) {
                row++;
                col = 0;
            }
            it->rect = (Rect){2, UI_TITLE_H + 2 + row * ch, cols * cw, ch};
            row++;
        } else {
            it->rect = (Rect){2 + col * cw, UI_TITLE_H + 2 + row * ch, cw, ch};
            if (++col == cols) {
                col = 0;
                row++;
            }
        }
    }
    *rows_used = row + (col ? 1 : 0);
}

int ui_panel_items(const App *app, Panel panel, bool horizontal, Item *items, int *w, int *h)
{
    int n = 0, cols = 2, cw = 64, ch = 22, rows = 2;
    switch (panel) {
    case PANEL_TOOLS:
        for (int i = 0; i < TOOL_COUNT; i++)
            add(items, &n, ITEM_BUTTON, _(tool_names[i]), CMD_TOOL, i, (int)app->tool == i);
        cw = 64;
        rows = 3;
        break;
    case PANEL_OPTIONS:
        option_items(app, items, &n);
        cw = 62;
        for (int i = 0; i < n; i++)
            if (option_has_icon(items[i].cmd, items[i].arg))
                cw = 82;
        break;
    case PANEL_COLORS: {
        cols = 4;
        cw = ch = 20;
        Item *fg = add(items, &n, ITEM_SWATCH, "F", CMD_EDITFG, 0, true);
        fg->color = app->fg;
        Item *bg = add(items, &n, ITEM_SWATCH, "B", CMD_EDITBG, 0, true);
        bg->color = app->bg;
        add(items, &n, ITEM_BUTTON, "x", CMD_SWAP, 0, false);
        add(items, &n, ITEM_BUTTON, "+", CMD_COLOR_ADD, 0, false);
        for (int i = 0; i < PALETTE_SIZE; i++)
            add(items, &n, ITEM_SWATCH, "", CMD_FG, i, false)->color = app->palette[i];
        for (int i = 0; i < app->ncustom; i++)
            add(items, &n, ITEM_SWATCH, "", CMD_CUSTOM_COLOR, i, false)->color = app->custom[i];
        break;
    }
    case PANEL_LAYERS:
    case PANEL_HISTORY: {
        int bottom = panel == PANEL_LAYERS ? layers_panel(app, horizontal, items, &n)
                                           : history_panel(app, horizontal, items, &n);
        *w = LIST_W;
        *h = bottom;
        return n;
    }
    case PANEL_GRAPH:
        graph_items(app, items, &n);
        cw = 76;
        ch = 20;
        rows = 3;
        break;
    case PANEL_MESH:
        mesh_items(app, items, &n);
        cols = 3;
        cw = 72;
        ch = 20;
        rows = 3;
        break;
    case PANEL_TURTLE:
        cols = 1;
        cw = 96;
        rows = 3;
        for (int i = 0; i < script_builtin_count(); i++)
            add(items, &n, ITEM_BUTTON, _(script_builtin_name(i)), CMD_SCRIPT, i, false);
        add(items, &n, ITEM_BUTTON, _("Run file..."), CMD_RUNFILE, 0, false);
        break;
    case PANEL_MEASURE:
        cols = 1;
        cw = 124;
        ch = 18;
        rows = 4;
        measure_items(app, items, &n);
        break;
    default:
        break;
    }
    if (horizontal) {
        for (int i = 0; i < n; i++)
            items[i].span = 1;
        cols = (n + rows - 1) / rows;
        if (cols < 1)
            cols = 1;
    }
    int used;
    place_grid(items, n, cols, cw, ch, &used);
    int min_w = panel == PANEL_COLORS ? 0 : 60;
    *w = cols * cw + 4;
    if (*w < min_w)
        *w = min_w;
    *h = UI_TITLE_H + used * ch + 4;
    return n;
}

static void panel_size(void *ctx, int panel, bool horizontal, int *w, int *h)
{
    static Item items[UI_ITEMS];
    ui_panel_items(ctx, (Panel)panel, horizontal, items, w, h);
}

bool ui_panel_visible(const App *app, Panel panel)
{
    return app->docks[panel].visible &&
           !((panel == PANEL_TOOLS || panel == PANEL_COLORS) && app->theme == THEME_RIBBON);
}

Rect ui_layout(const App *app, Rect area, Rect panels[PANEL_COUNT])
{
    Dock docks[PANEL_COUNT];
    memcpy(docks, app->docks, sizeof docks);
    for (int i = 0; i < PANEL_COUNT; i++)
        docks[i].visible = ui_panel_visible(app, (Panel)i);
    return dock_layout(docks, PANEL_COUNT, area, panel_size, (void *)app, panels);
}

void ui_drag_begin(App *app, Panel panel, int px, int py, Rect r)
{
    app->drag = (DockDrag){.active = true,
                           .panel = (int)panel,
                           .grab_x = px - r.x,
                           .grab_y = py - r.y,
                           .start_x = px,
                           .start_y = py,
                           .hint_side = DOCK_FLOAT};
}

void ui_drag_move(App *app, Rect area, int px, int py)
{
    DockDrag *d = &app->drag;
    if (!d->active)
        return;
    if (!d->moving && abs(px - d->start_x) <= 3 && abs(py - d->start_y) <= 3)
        return;
    d->moving = true;
    Dock *dock = &app->docks[d->panel];
    dock->side = DOCK_FLOAT;
    dock->x = px - d->grab_x;
    dock->y = py - d->grab_y;
    static Item items[UI_ITEMS];
    int w, h, hw, hh;
    ui_panel_items(app, (Panel)d->panel, false, items, &w, &h);
    d->hint_side = dock_pick_side(area, (Rect){dock->x, dock->y, w, h}, px, py);
    d->hint = (Rect){0, 0, 0, 0};
    if (d->hint_side != DOCK_FLOAT) {
        ui_panel_items(app, (Panel)d->panel, true, items, &hw, &hh);
        d->hint = dock_hint_rect(area, d->hint_side, w, hh);
    }
}

bool ui_drag_end(App *app, Rect area, int px, int py)
{
    DockDrag *d = &app->drag;
    if (!d->active)
        return false;
    bool moved = d->moving;
    if (moved) {
        ui_drag_move(app, area, px, py);
        if (d->hint_side != DOCK_FLOAT) {
            Dock *dock = &app->docks[d->panel];
            dock->side = d->hint_side;
            dock->order = app->dock_counter++;
        }
    }
    memset(d, 0, sizeof *d);
    return moved;
}

void ui_drag_cancel(App *app)
{
    memset(&app->drag, 0, sizeof app->drag);
}
