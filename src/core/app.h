/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_APP_H
#define ATH_APP_H

#include "dock.h"
#include "draw.h"
#include "graph.h"
#include "hist.h"
#include "job.h"
#include "l10n.h"
#include "layers.h"
#include "mesh.h"
#include "sysgraph.h"
#include "tools.h"
#include "units.h"

#include <stddef.h>

typedef enum {
    TOOL_FREESELECT, TOOL_SELECT, TOOL_ERASER, TOOL_FILL, TOOL_PICK, TOOL_ZOOM, TOOL_PENCIL,
    TOOL_BRUSH, TOOL_AIRBRUSH, TOOL_TEXT, TOOL_LINE, TOOL_CURVE, TOOL_RECT, TOOL_POLYGON,
    TOOL_ELLIPSE, TOOL_ROUNDED, TOOL_STAR, TOOL_NGON, TOOL_GRADIENT, TOOL_PATH, TOOL_GRAPH,
    TOOL_WAND, TOOL_MAZE, TOOL_FRACTAL, TOOL_MESH, TOOL_MEASURE, TOOL_PAN, TOOL_COUNT
} Tool;

typedef enum {
    PANEL_TOOLS, PANEL_OPTIONS, PANEL_COLORS, PANEL_LAYERS, PANEL_HISTORY, PANEL_GRAPH,
    PANEL_MESH, PANEL_TURTLE, PANEL_MEASURE, PANEL_COUNT
} Panel;

typedef enum {
    GA_NONE, GA_BFS, GA_DFS, GA_DIJKSTRA, GA_PRIM, GA_KRUSKAL, GA_COMPONENTS, GA_SCC, GA_COLOR,
    GA_BIPARTITE, GA_TOPO, GA_BRIDGES, GA_CUTS, GA_COUNT
} GraphAlgo;

typedef enum {
    MOP_NORMALIZE, MOP_FLIP, MOP_SUBDIVIDE, MOP_BIGGER, MOP_SMALLER, MOP_COLOR_FACES, MOP_STYLE,
    MOP_PROJECTION, MOP_CLEAR_PICKS, MOP_STAMP, MOP_CLEAR, MOP_COUNT
} MeshOp;

typedef enum {
    CMD_NONE, CMD_TOOL, CMD_FG, CMD_SIZE, CMD_SHAPEMODE, CMD_BRUSHSHAPE, CMD_PATTERN, CMD_SCRIPT,
    CMD_NEW, CMD_OPEN, CMD_SAVE, CMD_SAVEAS, CMD_PRINT, CMD_RUNFILE, CMD_QUIT, CMD_EXPORTGIF,
    CMD_UNDO, CMD_REDO, CMD_REPEAT, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_DELETE, CMD_SELECTALL,
    CMD_COPYTO, CMD_PASTEFROM,
    CMD_FLIPH, CMD_FLIPV, CMD_ROTATE, CMD_STRETCH, CMD_INVERT, CMD_ATTRIBUTES, CMD_CLEAR,
    CMD_OPAQUE, CMD_EDITFG, CMD_EDITBG, CMD_SWAP,
    CMD_PANEL, CMD_RULERS, CMD_PIXELGRID, CMD_UNITGRID, CMD_THUMB, CMD_UNIT, CMD_DPI,
    CMD_ZOOMIN, CMD_ZOOMOUT, CMD_ZOOMRESET, CMD_ABOUT, CMD_KEYS,
    CMD_LAYER_SELECT, CMD_LAYER_VIS, CMD_LAYER_FOLD, CMD_LAYER_ADD, CMD_GROUP_ADD, CMD_LAYER_DUP,
    CMD_LAYER_DEL, CMD_LAYER_UP, CMD_LAYER_DOWN, CMD_LAYER_IN, CMD_LAYER_OUT, CMD_LAYER_MERGE,
    CMD_LAYER_FLATTEN, CMD_LAYER_PROPS, CMD_LAYER_BLEND, CMD_LAYER_LOCK,
    CMD_HIST_GOTO, CMD_SIDES, CMD_GRADMODE,
    CMD_GRAPH_ALGO, CMD_GRAPH_CLEAR, CMD_GRAPH_DIRECTED, CMD_GRAPH_STAMP, CMD_REGIONS, CMD_MAZE,
    CMD_MESH_PRIM, CMD_MESH_IMPORT, CMD_MESH_OP, CMD_LANG,
    CMD_THEME, CMD_PRINTDLG, CMD_GTKFILES, CMD_SCALE, CMD_LAYER_OPACITY, CMD_MANUAL,
    CMD_DOCUMENT, CMD_NOTE, CMD_SCENE_TOOL, CMD_SCENE_ADD, CMD_SCENE_OP, CMD_ACCEL,
    CMD_CUSTOM_COLOR, CMD_COLOR_ADD, CMD_SCREEN_PICK, CMD_GRID, CMD_EFFECT, CMD_GRAPH_REPORT,
    CMD_GRAPH_TREE, CMD_GRAPH_SOURCE, CMD_TOLERANCE, CMD_FRACTAL
} Command;

typedef enum {
    SRC_REGIONS, SRC_STRUTS, SRC_FILES, SRC_PROCESSES, SRC_ROUTES, SRC_DEVICES
} GraphSource;

typedef enum {
    SOP_RUN, SOP_STEP, SOP_RESET, SOP_AXIS, SOP_SNAP, SOP_GRAVITY, SOP_GROUND, SOP_GRID,
    SOP_PERSP, SOP_PIN, SOP_GUIDE, SOP_CENTER, SOP_DUPLICATE, SOP_DELETE, SOP_CLEAR,
    SOP_INSPECT, SOP_STAMP, SOP_IMPORT, SOP_SAVE, SOP_LOAD, SOP_EXPORT, SOP_COUNT
} SceneOp;

typedef enum { THEME_CLASSIC, THEME_RIBBON, THEME_COUNT } Theme;

enum { MOD_SHIFT = 1, MOD_CTRL = 2 };
enum { KEY_ESCAPE = 0x100, KEY_ENTER, KEY_DELETE, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN };
typedef enum { PTR_DOWN, PTR_DRAG, PTR_UP, PTR_MOVE } PointerPhase;

#define DIALOG_FIELDS 4
#define DIALOG_CHOICES 5
#define SCALE_MAX 3
#define PALETTE_SIZE 28
#define CUSTOM_COLORS 14
#define HIST_LIMIT ((size_t)96 << 20)
#define POLY_MAX 512

typedef struct {
    bool active;
    Command command;
    char title[48];
    char message[512];
    int nfields;
    char labels[DIALOG_FIELDS][32];
    char values[DIALOG_FIELDS][256];
    int nchoices;
    char choices[DIALOG_CHOICES][64];
    char extra[48];
    bool icon;
} Dialog;

typedef struct {
    Image *img;
    Image *mask;
    int x, y;
    bool active;
    bool lifted;
} Selection;

typedef struct {
    void *ud;
    bool (*publish)(void *ud, const Image *img);
    bool (*fetch)(void *ud, Image **out);
} Clipboard;

typedef struct {
    void *ud;
    bool (*grab)(void *ud, Image **out);
} ScreenGrab;

typedef struct {
    bool active, moving;
    int panel;
    int grab_x, grab_y, start_x, start_y;
    DockSide hint_side;
    Rect hint;
} DockDrag;

typedef struct {
    Graph g;
    int src, dst;
    int edge_from;
    int *vcolor;
    bool *ehi;
    int *vlabel;
    char (*names)[GRAPH_NAME];
    bool structure;
    GraphAlgo algo;
    char info[96];
} GraphState;

typedef struct {
    Mesh *mesh;
    Bvh *bvh;
    MeshInfo info;
    int bvh_nodes, bvh_leaves, bvh_depth;
    MeshCam cam;
    MeshStyle style;
    int *face_color;
    int ncolors;
    int pick[2], picks;
    int *path, npath;
    int hot_face;
    Graph edges;
    Image *render;
    bool dirty;
    bool moved;
    char name[48];
    char info_text[96];
    struct Scene *scene;
    SceneOp file_op;
} MeshState;

typedef struct Help Help;

typedef struct {
    bool on;
    const Image *source;
    Rect vis;
    int ox, oy;
    double zoom;
} ViewLayer;

typedef struct App {
    bool direct;
    ViewLayer layer;
    Doc doc;
    Image *image;
    Image *flat;
    Image *base;
    int cp_layer;
    Doc *stack_before;
    HistTree hist;
    int saved_id;
    Image *clip;
    Selection sel;
    Image *size_img, *size_mask;
    Rect size_from;
    int size_edges;
    Clipboard clipboard;
    ScreenGrab screen;
    Image *shot;
    int pick_wait, pick_x, pick_y;

    Tool tool, prev_tool;
    uint32_t fg, bg;
    uint32_t palette[PALETTE_SIZE];
    uint32_t custom[CUSTOM_COLORS];
    int ncustom;
    int size;
    int sides;
    ShapeMode shape_mode;
    BrushShape brush;
    Pattern pattern;
    bool radial;
    bool opaque;

    bool down;
    bool painting;
    bool grid, snap;
    int grid_size;
    int tolerance;
    Fractal fractal;
    bool maze_solve;
    int button;
    Point start, last, cursor, grab;
    Point poly[POLY_MAX];
    int npoly;
    int curve_stage;
    Point curve[4];
    uint32_t seed;

    bool measuring;
    Point measure_a, measure_b;
    Rect change;
    bool has_change;

    double zoom, zoom_goal, zoom_x, zoom_y;
    int zoom_vx, zoom_vy;
    double zoom_budget;
    int zoom_slow;
    bool zoom_whole;
    double scroll_x, scroll_y, vel_x, vel_y;
    int view_w, view_h;
    bool rulers, pixel_grid, unit_grid, thumbnail;
    Unit unit;
    double dpi;

    Dock docks[PANEL_COUNT];
    int dock_counter;
    DockDrag drag;
    Dialog dialog;
    GraphState gs;
    MeshState ms;
    char path[512];
    char confirmed[256];
    char message[160];
    char label[HIST_LABEL];
    bool modified;
    bool quit;
    Command repeat;
    Command pending;
    Theme theme;
    int ribbon_open;
    char config_path[512];
    char print_command[256];
    bool gtk_dialogs;
    bool accel;
    int ui_scale;
    Help *help;
    char *notes;
    Job job;
} App;

extern const char *const tool_names[TOOL_COUNT];
extern const char *const fractal_names[FRAC_COUNT];
extern const char *const graph_algo_names[GA_COUNT];

bool app_init(App *app, int w, int h);
void app_free(App *app);
void app_command(App *app, Command cmd, int arg);
void app_dialog_submit(App *app);
void app_dialog_cancel(App *app);
void app_pointer(App *app, PointerPhase phase, int x, int y, int button, unsigned mods);
bool app_tick(App *app);
bool app_poll_job(App *app);
void app_dialog_choose(App *app, int choice);
void app_dialog_extra(App *app);
void app_resize_canvas(App *app, int w, int h);
void app_key(App *app, int key, unsigned mods);
bool app_open(App *app, const char *path);
bool app_save(App *app, const char *path);
void app_checkpoint(App *app);
void app_touch(App *app);
void app_add_color(App *app, uint32_t color);
Point app_snap(const App *app, Point p);
void app_commit_selection(App *app);
void app_finish_pending(App *app);
void app_zoom_to(App *app, double zoom, int view_x, int view_y);
void app_zoom_step(App *app, int direction, int view_x, int view_y);
bool app_zoom_tick(App *app);

enum { SEL_LEFT = 1, SEL_RIGHT = 2, SEL_TOP = 4, SEL_BOTTOM = 8 };
int app_sel_edges(const App *app, int x, int y);
void app_title(const App *app, char *buf, size_t n);
void app_status(const App *app, char *buf, size_t n);
void app_info(App *app, const char *title, const char *message);
void app_sync(App *app);
const Image *app_flat(App *app);
const Image *app_flat_recent(App *app);
extern const char *const brush_names[BRUSH_COUNT];
void app_mesh_refresh(App *app);
bool app_scene_active(const App *app);
void graph_draw(const GraphState *gs, Image *dst, int ox, int oy, double zoom, bool markers);
uint32_t app_erase_color(const App *app);

#endif
