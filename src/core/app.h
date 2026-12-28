#ifndef ATH_APP_H
#define ATH_APP_H

#include "dock.h"
#include "draw.h"
#include "units.h"

#include <stddef.h>

typedef enum {
    TOOL_FREESELECT, TOOL_SELECT, TOOL_ERASER, TOOL_FILL, TOOL_PICK, TOOL_ZOOM, TOOL_PENCIL,
    TOOL_BRUSH, TOOL_AIRBRUSH, TOOL_TEXT, TOOL_LINE, TOOL_CURVE, TOOL_RECT, TOOL_POLYGON,
    TOOL_ELLIPSE, TOOL_ROUNDED, TOOL_MEASURE, TOOL_PAN, TOOL_COUNT
} Tool;

typedef enum { PANEL_TOOLS, PANEL_OPTIONS, PANEL_COLORS, PANEL_TURTLE, PANEL_MEASURE, PANEL_COUNT } Panel;

typedef enum {
    CMD_NONE, CMD_TOOL, CMD_FG, CMD_SIZE, CMD_SHAPEMODE, CMD_BRUSHSHAPE, CMD_PATTERN, CMD_SCRIPT,
    CMD_NEW, CMD_OPEN, CMD_SAVE, CMD_SAVEAS, CMD_PRINT, CMD_RUNFILE, CMD_QUIT,
    CMD_UNDO, CMD_REDO, CMD_REPEAT, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_DELETE, CMD_SELECTALL,
    CMD_COPYTO, CMD_PASTEFROM,
    CMD_FLIPH, CMD_FLIPV, CMD_ROTATE, CMD_STRETCH, CMD_INVERT, CMD_ATTRIBUTES, CMD_CLEAR,
    CMD_OPAQUE, CMD_EDITFG, CMD_EDITBG, CMD_SWAP,
    CMD_PANEL, CMD_RULERS, CMD_PIXELGRID, CMD_UNITGRID, CMD_THUMB, CMD_UNIT, CMD_DPI,
    CMD_ZOOMIN, CMD_ZOOMOUT, CMD_ZOOMRESET, CMD_ABOUT, CMD_KEYS
} Command;

enum { MOD_SHIFT = 1, MOD_CTRL = 2 };
enum { KEY_ESCAPE = 0x100, KEY_ENTER, KEY_DELETE, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN };
typedef enum { PTR_DOWN, PTR_DRAG, PTR_UP, PTR_MOVE } PointerPhase;

#define DIALOG_FIELDS 4
#define PALETTE_SIZE 28
#define UNDO_LIMIT 48
#define POLY_MAX 512

typedef struct {
    bool active;
    Command command;
    char title[48];
    char message[512];
    int nfields;
    char labels[DIALOG_FIELDS][32];
    char values[DIALOG_FIELDS][256];
} Dialog;

typedef struct {
    Image *img;
    Image *mask;
    int x, y;
    bool active;
    bool lifted;
} Selection;

typedef struct App {
    Image *image;
    Image *base;
    Image *undo[UNDO_LIMIT], *redo[UNDO_LIMIT];
    int nundo, nredo;
    Image *clip;
    Selection sel;

    Tool tool, prev_tool;
    uint32_t fg, bg;
    uint32_t palette[PALETTE_SIZE];
    int size;
    ShapeMode shape_mode;
    BrushShape brush;
    Pattern pattern;
    bool opaque;

    bool down;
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

    int zoom;
    double scroll_x, scroll_y, vel_x, vel_y;
    int view_w, view_h;
    bool rulers, pixel_grid, unit_grid, thumbnail;
    Unit unit;
    double dpi;

    Dock docks[PANEL_COUNT];
    Dialog dialog;
    char path[512];
    char confirmed[256];
    char message[160];
    bool modified;
    bool quit;
    Command repeat;
    Command pending;
} App;

extern const char *const tool_names[TOOL_COUNT];

bool app_init(App *app, int w, int h);
void app_free(App *app);
void app_command(App *app, Command cmd, int arg);
void app_dialog_submit(App *app);
void app_dialog_cancel(App *app);
void app_pointer(App *app, PointerPhase phase, int x, int y, int button, unsigned mods);
void app_tick(App *app);
void app_key(App *app, int key, unsigned mods);
bool app_open(App *app, const char *path);
bool app_save(App *app, const char *path);
void app_checkpoint(App *app);
void app_touch(App *app);
void app_commit_selection(App *app);
void app_finish_pending(App *app);
void app_zoom_to(App *app, int zoom, int view_x, int view_y);
void app_title(const App *app, char *buf, size_t n);
void app_status(const App *app, char *buf, size_t n);
void app_info(App *app, const char *title, const char *message);

#endif
