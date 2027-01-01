/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "app.h"
#include "present.h"
#include "config.h"
#include "cursor.h"
#include "help.h"
#include "io.h"
#include "opticon.h"
#include "ribbon.h"
#include "script.h"
#include "ui.h"
#include "units.h"
#include "view.h"

#include <X11/IntrinsicP.h>
#include <X11/CompositeP.h>
#include <X11/Shell.h>
#include <X11/StringDefs.h>
#include <X11/Xaw/AsciiText.h>
#include <X11/Xaw/Command.h>
#include <X11/Xaw/Form.h>
#include <X11/Xaw/Label.h>
#include <X11/Xaw/MenuButton.h>
#include <X11/Xaw/SimpleMenu.h>
#include <X11/Xaw/SmeBSB.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TICK_MS 33
#define MENU_ENTRIES 24
#define MENU_MAX 16
#define CLIP_TIMEOUT_MS 1500

typedef struct {
    Widget title;
    Widget frame;
    Widget items[UI_ITEMS];
    Item shown[UI_ITEMS];
    char title_text[32];
    int n;
} XPanel;

static App app;
static XtAppContext context;
static Widget top, root, canvas, status, ribbon, dropdown;
static int ribbon_hover = -1;
static Widget menu_buttons[MENU_MAX];
static Widget menu_shells[MENU_MAX];
static Widget menu_entries[MENU_MAX][MENU_ENTRIES];
static XPanel panels[PANEL_COUNT];
static Widget dialog_shell, dialog_text[DIALOG_FIELDS];
static Display *display;
static Atom wm_delete;
static Pixmap temple_pixmap;
static Image *frame;
static GC gc;
static int root_w = 1100, root_h = 760;
static int ui = 1;
static char status_text[512];
static Widget hint[4];
static Cursor cursors[CUR_COUNT];
static CursorKind canvas_cursor = CUR_COUNT;
static int pointer_x, pointer_y;
static unsigned seen_language;
static bool paint_queued;
static Atom atom_clipboard, atom_png, atom_targets;
static unsigned char *clip_png;
static size_t clip_len;

static void refresh(void);

static XtGeometryResult geometry_manager(Widget w, XtWidgetGeometry *request,
                                         XtWidgetGeometry *reply)
{
    (void)w;
    (void)request;
    (void)reply;
    return XtGeometryNo;
}

static void change_managed(Widget w)
{
    (void)w;
}

static CompositeClassRec board_class = {
    .core_class =
        {
            .superclass = (WidgetClass)&compositeClassRec,
            .class_name = "Board",
            .widget_size = sizeof(CompositeRec),
            .realize = XtInheritRealize,
            .compress_motion = True,
            .compress_exposure = True,
            .compress_enterleave = True,
            .resize = NULL,
            .version = XtVersion,
            .query_geometry = XtInheritQueryGeometry,
        },
    .composite_class =
        {
            .geometry_manager = geometry_manager,
            .change_managed = change_managed,
            .insert_child = XtInheritInsertChild,
            .delete_child = XtInheritDeleteChild,
        },
};

static unsigned long pixel_of(uint32_t color)
{
    XColor c = {.red = (unsigned short)((color >> 16 & 255) * 257),
                .green = (unsigned short)((color >> 8 & 255) * 257),
                .blue = (unsigned short)((color & 255) * 257),
                .flags = DoRed | DoGreen | DoBlue};
    if (!XAllocColor(display, DefaultColormapOfScreen(XtScreen(top)), &c))
        return BlackPixelOfScreen(XtScreen(top));
    return c.pixel;
}

static const char *lat(const char *utf8)
{
    static char ring[8][256];
    static int next;
    char *out = ring[next++ & 7];
    l10n_latin1(utf8, out, sizeof ring[0]);
    return out;
}

static Cursor x_cursor(CursorKind kind)
{
    if (!cursors[kind]) {
        unsigned char src[32], mask[32];
        cursor_bits(kind, src, mask);
        enum { MAX_SIDE = CURSOR_SIZE * SCALE_MAX };
        unsigned char big_src[MAX_SIDE / 8 * MAX_SIDE] = {0};
        unsigned char big_mask[MAX_SIDE / 8 * MAX_SIDE] = {0};
        int side = CURSOR_SIZE * ui, stride = (side + 7) / 8;
        for (int y = 0; y < side; y++)
            for (int x = 0; x < side; x++) {
                int from = y / ui * 2 + x / ui / 8, bit = 1 << (x / ui % 8);
                if (src[from] & bit)
                    big_src[y * stride + x / 8] |= (unsigned char)(1 << (x % 8));
                if (mask[from] & bit)
                    big_mask[y * stride + x / 8] |= (unsigned char)(1 << (x % 8));
            }
        Window win = DefaultRootWindow(display);
        Pixmap shape = XCreateBitmapFromData(display, win, (char *)big_src, (unsigned)side,
                                             (unsigned)side);
        Pixmap clip = XCreateBitmapFromData(display, win, (char *)big_mask, (unsigned)side,
                                            (unsigned)side);
        XColor black = {.red = 0, .green = 0, .blue = 0};
        XColor white = {.red = 65535, .green = 65535, .blue = 65535};
        int hot_x, hot_y;
        cursor_hotspot(kind, &hot_x, &hot_y);
        cursors[kind] = XCreatePixmapCursor(display, shape, clip, &black, &white,
                                            (unsigned)(hot_x * ui), (unsigned)(hot_y * ui));
        XFreePixmap(display, shape);
        XFreePixmap(display, clip);
    }
    return cursors[kind];
}

static void update_cursor(void)
{
    if (!XtIsRealized(canvas))
        return;
    CursorKind kind = view_cursor(&app, pointer_x, pointer_y);
    if (kind != canvas_cursor) {
        canvas_cursor = kind;
        XDefineCursor(display, XtWindow(canvas), x_cursor(kind));
    }
}

static Boolean convert_selection(Widget w, Atom *selection, Atom *target, Atom *type,
                                 XtPointer *value, unsigned long *length, int *format)
{
    (void)w;
    (void)selection;
    if (*target == atom_targets) {
        Atom *list = (Atom *)XtMalloc(2 * sizeof *list);
        list[0] = atom_targets;
        list[1] = atom_png;
        *value = list;
        *type = XA_ATOM;
        *length = 2;
        *format = 32;
        return True;
    }
    if (*target == atom_png && clip_png) {
        *value = XtMalloc((Cardinal)clip_len);
        memcpy(*value, clip_png, clip_len);
        *type = atom_png;
        *length = clip_len;
        *format = 8;
        return True;
    }
    return False;
}

static void lose_selection(Widget w, Atom *selection)
{
    (void)w;
    (void)selection;
}

static bool clip_publish(void *ud, const Image *img)
{
    (void)ud;
    unsigned char *png;
    size_t len;
    if (!io_encode_png(img, &png, &len))
        return false;
    free(clip_png);
    clip_png = png;
    clip_len = len;
    return XtOwnSelection(top, atom_clipboard, XtLastTimestampProcessed(display),
                          convert_selection, lose_selection, NULL);
}

static struct {
    unsigned seq;
    bool done;
    Image *img;
} fetch_state;

static void fetch_callback(Widget w, XtPointer client, Atom *selection, Atom *type,
                           XtPointer value, unsigned long *length, int *format)
{
    (void)w;
    (void)selection;
    if ((unsigned)(uintptr_t)client == fetch_state.seq) {
        fetch_state.done = true;
        if (value && *type == atom_png && *format == 8 && *length > 0)
            fetch_state.img = io_decode_png(value, *length);
    }
    if (value)
        XtFree(value);
}

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

static bool clip_fetch(void *ud, Image **out)
{
    (void)ud;
    if (!XtIsRealized(top))
        return false;
    img_free(fetch_state.img);
    fetch_state.img = NULL;
    fetch_state.done = false;
    fetch_state.seq++;
    XtGetSelectionValue(top, atom_clipboard, atom_png, fetch_callback,
                        (XtPointer)(uintptr_t)fetch_state.seq, XtLastTimestampProcessed(display));
    long long deadline = now_ms() + CLIP_TIMEOUT_MS;
    while (!fetch_state.done && now_ms() < deadline) {
        if (XtAppPending(context))
            XtAppProcessEvent(context, XtIMAll);
        else
            nanosleep(&(struct timespec){0, 5000000}, NULL);
    }
    *out = fetch_state.img;
    fetch_state.img = NULL;
    return *out != NULL;
}

static bool screen_grab(void *ud, Image **out)
{
    (void)ud;
    Screen *screen = XtScreen(top);
    int w = WidthOfScreen(screen), h = HeightOfScreen(screen);
    XImage *x = XGetImage(display, RootWindowOfScreen(screen), 0, 0, (unsigned)w, (unsigned)h,
                          AllPlanes, ZPixmap);
    *out = x ? img_new(w, h, 0) : NULL;
    if (*out)
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++)
                img_set(*out, i, j, 0xff000000u | (uint32_t)XGetPixel(x, i, j));
    if (x)
        XDestroyImage(x);
    return *out != NULL;
}

static void put_image(Drawable target, const Image *logical)
{
    Image *big = ui > 1 ? img_scaled(logical, logical->w * ui, logical->h * ui) : NULL;
    const Image *img = big ? big : logical;
    Visual *visual = DefaultVisualOfScreen(XtScreen(top));
    int depth = DefaultDepthOfScreen(XtScreen(top));
    XImage *image = XCreateImage(display, visual, (unsigned)depth, ZPixmap, 0, (char *)img->px,
                                 (unsigned)img->w, (unsigned)img->h, 32, img->w * 4);
    if (!image) {
        img_free(big);
        return;
    }
    const uint32_t probe = 1;
    image->byte_order = *(const unsigned char *)&probe ? LSBFirst : MSBFirst;
    XPutImage(display, target, gc, image, 0, 0, 0, 0, (unsigned)img->w, (unsigned)img->h);
    image->data = NULL;
    XDestroyImage(image);
    img_free(big);
}

static void paint_ribbon(void)
{
    int height = ribbon_height(&app, root_w);
    if (!height || !XtIsRealized(ribbon))
        return;
    Image *img = img_new(root_w, height, 0);
    if (!img)
        return;
    ribbon_render(&app, img, (Rect){0, 0, root_w, height});
    put_image(XtWindow(ribbon), img);
    img_free(img);
}

static void paint_dropdown(void)
{
    Rect r = ribbon_drop_rect(&app, root_w);
    if (!r.w || !XtIsRealized(dropdown))
        return;
    Image *img = img_new(r.w, r.h, 0);
    if (!img)
        return;
    ribbon_drop_render(&app, img, (Rect){0, 0, r.w, r.h});
    put_image(XtWindow(dropdown), img);
    img_free(img);
}

static bool paint_direct(void)
{
    static int width, height;
    static unsigned session;
    static bool failed, worth;
    app.direct = accel_active() && !failed;
    if (app.direct && session == accel_session() && width == frame->w && height == frame->h)
        app.direct = worth;
    view_render(&app, frame);
    if (!app.direct)
        return false;
    if (session != accel_session() || width != frame->w || height != frame->h) {
        if (!app.layer.on)
            return false;
        session = accel_session();
        width = frame->w;
        height = frame->h;
        worth = present_worth(&app, ui);
        if (getenv("ATHPAINT_DIRECT") || getenv("ATHPAINT_PROFILE"))
            fprintf(stderr, "athpaint-xaw: direct presentation %s\n", worth ? "on" : "off");
    }
    PresentTarget target = {PRESENT_X11, display, (uintptr_t)XtWindow(canvas),
                            XVisualIDFromVisual(DefaultVisualOfScreen(XtScreen(top)))};
    if (worth && present_canvas(&app, &target, frame, ui, NULL) && present_wait())
        return true;
    failed = worth;
    app.direct = false;
    view_render(&app, frame);
    return false;
}

static void paint_canvas(void)
{
    if (!XtIsRealized(canvas) || !frame)
        return;
    if (!paint_direct())
        put_image(XtWindow(canvas), frame);
}

static void place(Widget w, Rect r, int border)
{
    int width = (r.w - 2 * border) * ui, height = (r.h - 2 * border) * ui;
    XtConfigureWidget(w, (Position)(r.x * ui), (Position)(r.y * ui),
                      (Dimension)(width > 0 ? width : 1), (Dimension)(height > 0 ? height : 1),
                      (Dimension)(border * ui));
}

static void item_callback(Widget w, XtPointer client, XtPointer call)
{
    (void)w;
    (void)call;
    int code = (int)(intptr_t)client;
    const Item *it = &panels[code / UI_ITEMS].shown[code % UI_ITEMS];
    app_command(&app, it->cmd, it->arg);
    refresh();
}

static void swatch_press(Widget w, XtPointer client, XEvent *event, Boolean *cont)
{
    (void)w;
    (void)cont;
    int code = (int)(intptr_t)client;
    const Item *it = &panels[code / UI_ITEMS].shown[code % UI_ITEMS];
    if (event->xbutton.button == Button3 && !app.dialog.active &&
        (it->cmd == CMD_FG || it->cmd == CMD_CUSTOM_COLOR)) {
        app.bg = it->cmd == CMD_FG ? app.palette[it->arg] : app.custom[it->arg];
        refresh();
    }
}

static Rect work_area(void)
{
    int y = UI_MENU_H + ribbon_height(&app, root_w);
    return (Rect){0, y, root_w, root_h - y - UI_STATUS_H};
}

static void root_coords(XEvent *event, int *x, int *y)
{
    int x_root = event->type == MotionNotify ? event->xmotion.x_root : event->xbutton.x_root;
    int y_root = event->type == MotionNotify ? event->xmotion.y_root : event->xbutton.y_root;
    Window child;
    XTranslateCoordinates(display, DefaultRootWindow(display), XtWindow(root), x_root, y_root, x,
                          y, &child);
    *x /= ui;
    *y /= ui;
}

static void title_event(Widget w, XtPointer client, XEvent *event, Boolean *cont)
{
    (void)w;
    (void)cont;
    int panel = (int)(intptr_t)client, x, y;
    root_coords(event, &x, &y);
    if (event->type == ButtonPress && event->xbutton.button == Button1) {
        Rect rects[PANEL_COUNT];
        ui_layout(&app, work_area(), rects);
        ui_drag_begin(&app, (Panel)panel, x, y, rects[panel]);
        return;
    }
    if (!app.drag.active || app.drag.panel != panel)
        return;
    if (event->type == MotionNotify)
        ui_drag_move(&app, work_area(), x, y);
    else if (event->type == ButtonRelease)
        ui_drag_end(&app, work_area(), x, y);
    refresh();
}

static void destroy_items(XPanel *p)
{
    for (int i = 0; i < p->n; i++)
        XtDestroyWidget(p->items[i]);
    p->n = 0;
}

static bool same_item(const Item *a, const Item *b)
{
    return a->kind == b->kind && a->cmd == b->cmd && a->arg == b->arg && a->active == b->active &&
           a->color == b->color && !strcmp(a->label, b->label) && a->rect.w == b->rect.w &&
           a->rect.x == b->rect.x;
}

static Pixmap option_pixmap(Command cmd, int arg)
{
    static struct {
        Command cmd;
        int arg;
        Pixmap pixmap;
    } cache[64];
    static int count;
    for (int i = 0; i < count; i++)
        if (cache[i].cmd == cmd && cache[i].arg == arg)
            return cache[i].pixmap;
    Image *img = count < 64 ? img_new(OPTION_ICON, OPTION_ICON, 0xffffffffu) : NULL;
    if (!img)
        return None;
    option_icon(img, 0, 0, cmd, arg);
    Pixmap pixmap = XCreatePixmap(display, DefaultRootWindow(display),
                                  (unsigned)(OPTION_ICON * ui), (unsigned)(OPTION_ICON * ui),
                                  (unsigned)DefaultDepthOfScreen(XtScreen(top)));
    put_image(pixmap, img);
    img_free(img);
    cache[count].cmd = cmd;
    cache[count].arg = arg;
    cache[count++].pixmap = pixmap;
    return pixmap;
}

static void style_item(Widget w, const Item *it)
{
    uint32_t back = it->active ? 0xff0000aa : it->kind == ITEM_LABEL ? 0xffffffff : 0xffaaaaaa;
    uint32_t fore = it->active ? 0xffffff55 : 0xff000000;
    if (it->kind == ITEM_SWATCH) {
        back = img_over(0xffffffffu, it->color);
        unsigned luma = (back >> 16 & 255) + (back >> 8 & 255) * 2 + (back & 255);
        fore = luma > 510 ? 0xff000000 : 0xffffffff;
    }
    XtVaSetValues(w, XtNlabel, lat(it->label), XtNbackground, pixel_of(back), XtNforeground,
                  pixel_of(fore), NULL);
    if (it->kind == ITEM_BUTTON)
        XtVaSetValues(w, XtNleftBitmap,
                      option_has_icon(it->cmd, it->arg) ? option_pixmap(it->cmd, it->arg) : None,
                      NULL);
}

static void update_panel(int index, Rect rect, bool visible)
{
    XPanel *p = &panels[index];
    if (!visible) {
        XtUnmapWidget(p->frame);
        XtUnmapWidget(p->title);
        destroy_items(p);
        return;
    }
    bool horizontal = app.docks[index].side == DOCK_TOP || app.docks[index].side == DOCK_BOTTOM;
    Item items[UI_ITEMS];
    int w, h;
    int n = ui_panel_items(&app, (Panel)index, horizontal, items, &w, &h);
    bool rebuild = n != p->n;
    for (int i = 0; !rebuild && i < n; i++)
        rebuild = items[i].kind != p->shown[i].kind;
    if (rebuild) {
        destroy_items(p);
        for (int i = 0; i < n; i++) {
            intptr_t code = index * UI_ITEMS + i;
            p->items[i] = XtVaCreateManagedWidget(
                "item", items[i].kind == ITEM_LABEL ? labelWidgetClass : commandWidgetClass, root,
                XtNresize, False, XtNhighlightThickness, 1, XtNinternalWidth, 1, XtNinternalHeight,
                1, XtNmappedWhenManaged, False, NULL);
            if (items[i].kind != ITEM_LABEL) {
                XtAddCallback(p->items[i], XtNcallback, item_callback, (XtPointer)code);
                XtAddEventHandler(p->items[i], ButtonPressMask, False, swatch_press,
                                  (XtPointer)code);
            }
        }
        p->n = n;
    }
    XtMapWidget(p->frame);
    XtMapWidget(p->title);
    place(p->frame, rect, 1);
    place(p->title, (Rect){rect.x + 1, rect.y + 1, rect.w - 2, UI_TITLE_H}, 0);
    XRaiseWindow(display, XtWindow(p->frame));
    XRaiseWindow(display, XtWindow(p->title));
    for (int i = 0; i < n; i++) {
        if (rebuild || !same_item(&items[i], &p->shown[i]))
            style_item(p->items[i], &items[i]);
        p->shown[i] = items[i];
        Rect r = items[i].rect;
        r.x += rect.x;
        r.y += rect.y;
        place(p->items[i], r, items[i].kind == ITEM_LABEL ? 0 : 1);
        XtMapWidget(p->items[i]);
        XRaiseWindow(display, XtWindow(p->items[i]));
    }
}

static void layout(void)
{
    Rect area = work_area();
    Rect rects[PANEL_COUNT];
    Rect center = ui_layout(&app, area, rects);
    if (!frame || frame->w != center.w || frame->h != center.h) {
        img_free(frame);
        frame = img_new(center.w, center.h, 0);
    }
    view_resize(&app, center.w, center.h);
    place(canvas, center, 0);
    if (area.y > UI_MENU_H) {
        XtMapWidget(ribbon);
        place(ribbon, (Rect){0, UI_MENU_H, root_w, area.y - UI_MENU_H}, 0);
    } else {
        XtUnmapWidget(ribbon);
    }
    place(status, (Rect){0, root_h - UI_STATUS_H, root_w, UI_STATUS_H}, 0);
    for (int i = 0; i < PANEL_COUNT; i++)
        update_panel(i, rects[i], ui_panel_visible(&app, (Panel)i));
    Rect drop = ribbon_drop_rect(&app, root_w);
    if (drop.w) {
        drop.y += UI_MENU_H;
        place(dropdown, drop, 0);
        XtMapWidget(dropdown);
        XRaiseWindow(display, XtWindow(dropdown));
    } else {
        XtUnmapWidget(dropdown);
    }
    if (app.drag.moving && app.drag.hint.w > 0) {
        Rect h = app.drag.hint;
        Rect strips[4] = {{h.x, h.y, h.w, 3}, {h.x, h.y + h.h - 3, h.w, 3},
                          {h.x, h.y, 3, h.h}, {h.x + h.w - 3, h.y, 3, h.h}};
        for (int i = 0; i < 4; i++) {
            place(hint[i], strips[i], 0);
            XtMapWidget(hint[i]);
            XRaiseWindow(display, XtWindow(hint[i]));
        }
    } else {
        for (int i = 0; i < 4; i++)
            XtUnmapWidget(hint[i]);
    }
}

static void close_dialog(void)
{
    if (dialog_shell) {
        XtPopdown(dialog_shell);
        XtDestroyWidget(dialog_shell);
        dialog_shell = NULL;
    }
}

static void read_fields(void)
{
    for (int i = 0; i < app.dialog.nfields; i++) {
        String value = NULL;
        XtVaGetValues(dialog_text[i], XtNstring, &value, NULL);
        snprintf(app.dialog.values[i], sizeof app.dialog.values[i], "%s", value ? value : "");
    }
}

static void submit_dialog(void)
{
    read_fields();
    app_dialog_submit(&app);
    close_dialog();
    refresh();
}

static void cancel_dialog(void)
{
    app_dialog_cancel(&app);
    close_dialog();
    refresh();
}

static void choice_callback(Widget w, XtPointer client, XtPointer call)
{
    (void)w;
    (void)call;
    app_dialog_choose(&app, (int)(intptr_t)client);
    XtVaSetValues(dialog_text[0], XtNstring, app.dialog.values[0], NULL);
}

static void extra_callback(Widget w, XtPointer client, XtPointer call)
{
    (void)w;
    (void)client;
    (void)call;
    read_fields();
    app_dialog_extra(&app);
    close_dialog();
    refresh();
}

static void ok_callback(Widget w, XtPointer client, XtPointer call)
{
    (void)w;
    (void)client;
    (void)call;
    submit_dialog();
}

static void cancel_callback(Widget w, XtPointer client, XtPointer call)
{
    (void)w;
    (void)client;
    (void)call;
    cancel_dialog();
}

static void ok_action(Widget w, XEvent *e, String *params, Cardinal *n)
{
    (void)w;
    (void)e;
    (void)params;
    (void)n;
    submit_dialog();
}

static void cancel_action(Widget w, XEvent *e, String *params, Cardinal *n)
{
    (void)w;
    (void)e;
    (void)params;
    (void)n;
    cancel_dialog();
}

static void quit_action(Widget w, XEvent *event, String *params, Cardinal *n)
{
    (void)params;
    (void)n;
    if (event->type == ClientMessage && (Atom)event->xclient.data.l[0] != wm_delete)
        return;
    if (w != top) {
        cancel_dialog();
        return;
    }
    if (app.dialog.active)
        cancel_dialog();
    app_command(&app, CMD_QUIT, 0);
    refresh();
}

static void add_temple(Widget form, Widget below)
{
    const Image *img = help_about_picture();
    if (!img)
        return;
    if (temple_pixmap)
        XFreePixmap(display, temple_pixmap);
    temple_pixmap = XCreatePixmap(display, DefaultRootWindow(display), (unsigned)(ABOUT_W * ui),
                                  (unsigned)(ABOUT_H * ui),
                                  (unsigned)DefaultDepthOfScreen(XtScreen(top)));
    put_image(temple_pixmap, img);
    XtVaCreateManagedWidget("temple", labelWidgetClass, form, XtNbitmap, temple_pixmap,
                            XtNfromVert, below, XtNborderWidth, 0, NULL);
}

static void show_dialog(void)
{
    const Dialog *d = &app.dialog;
    dialog_shell = XtVaCreatePopupShell("dialog", transientShellWidgetClass, top, XtNtitle,
                                        lat(d->title), XtNtransientFor, top,
                                        XtNallowShellResize, True, NULL);
    Widget form = XtVaCreateManagedWidget("form", formWidgetClass, dialog_shell, NULL);
    Widget above = XtVaCreateManagedWidget("message", labelWidgetClass, form, XtNlabel,
                                           lat(d->message[0] ? d->message : d->title),
                                           XtNborderWidth, 0, NULL);
    static const char translations[] = "<Key>Return: dialog-ok()\n<Key>KP_Enter: dialog-ok()\n"
                                       "<Key>Escape: dialog-cancel()";
    for (int i = 0; i < d->nchoices; i++) {
        above = XtVaCreateManagedWidget("choice", commandWidgetClass, form, XtNlabel,
                                        d->choices[i], XtNfromVert, above, XtNwidth, 260 * ui,
                                        NULL);
        XtAddCallback(above, XtNcallback, choice_callback, (XtPointer)(intptr_t)i);
    }
    for (int i = 0; i < d->nfields; i++) {
        Widget label = XtVaCreateManagedWidget("label", labelWidgetClass, form, XtNlabel,
                                               lat(d->labels[i]), XtNfromVert, above, XtNwidth,
                                               100 * ui, XtNborderWidth, 0, NULL);
        dialog_text[i] = XtVaCreateManagedWidget(
            "field", asciiTextWidgetClass, form, XtNfromVert, above, XtNfromHoriz, label,
            XtNwidth, 260 * ui, XtNeditType, XawtextEdit, XtNstring, d->values[i], NULL);
        XtOverrideTranslations(dialog_text[i], XtParseTranslationTable(translations));
        XawTextSetInsertionPoint(dialog_text[i], (XawTextPosition)strlen(d->values[i]));
        above = dialog_text[i];
    }
    Widget ok = XtVaCreateManagedWidget("ok", commandWidgetClass, form, XtNlabel, lat(_("OK")),
                                        XtNfromVert, above, NULL);
    XtAddCallback(ok, XtNcallback, ok_callback, NULL);
    if (d->icon)
        add_temple(form, ok);
    if (d->command != CMD_NONE) {
        Widget cancel = XtVaCreateManagedWidget("cancel", commandWidgetClass, form, XtNlabel,
                                                lat(_("Cancel")), XtNfromVert, above,
                                                XtNfromHoriz, ok, NULL);
        XtAddCallback(cancel, XtNcallback, cancel_callback, NULL);
        if (d->extra[0]) {
            Widget extra = XtVaCreateManagedWidget("extra", commandWidgetClass, form, XtNlabel,
                                                   lat(d->extra), XtNfromVert, above,
                                                   XtNfromHoriz, cancel, NULL);
            XtAddCallback(extra, XtNcallback, extra_callback, NULL);
        }
    }
    Position x, y;
    XtTranslateCoords(top, (Position)(root_w * ui / 4), (Position)(root_h * ui / 4), &x, &y);
    XtVaSetValues(dialog_shell, XtNx, x, XtNy, y, NULL);
    XtPopup(dialog_shell, XtGrabExclusive);
    XSetWMProtocols(display, XtWindow(dialog_shell), &wm_delete, 1);
    XtOverrideTranslations(dialog_shell,
                           XtParseTranslationTable("<Message>WM_PROTOCOLS: quit()"));
    if (d->nfields)
        XtSetKeyboardFocus(dialog_shell, dialog_text[0]);
}

static void relabel(void);

static void update_status(void)
{
    char text[512], title[256];
    app_status(&app, text, sizeof text);
    if (strcmp(text, status_text)) {
        snprintf(status_text, sizeof status_text, "%s", text);
        XtVaSetValues(status, XtNlabel, lat(status_text), NULL);
    }
    app_title(&app, title, sizeof title);
    XtVaSetValues(top, XtNtitle, lat(title), XtNiconName, lat(title), NULL);
}

static void refresh(void)
{
    if (app.quit) {
        XtAppSetExitFlag(context);
        return;
    }
    if (seen_language != l10n_generation()) {
        seen_language = l10n_generation();
        status_text[0] = 0;
        relabel();
    }
    layout();
    update_status();
    update_cursor();
    paint_canvas();
    paint_ribbon();
    paint_dropdown();
    if (app.dialog.active && !dialog_shell)
        show_dialog();
}

static void menu_callback(Widget w, XtPointer client, XtPointer call)
{
    (void)w;
    (void)call;
    int code = (int)(intptr_t)client;
    const MenuEntry *e = &ui_menus[code / MENU_ENTRIES].entries[code % MENU_ENTRIES];
    app_command(&app, e->cmd, e->arg);
    if (e->cmd == CMD_SCALE)
        snprintf(app.message, sizeof app.message, "%s", _("Restart to apply the new scale"));
    refresh();
}

static const char *menu_text(const MenuEntry *e, bool checked)
{
    static char out[160];
    char left[96];
    snprintf(left, sizeof left, "%c %s", checked ? '*' : ' ', lat(_(e->label)));
    int pad = 30 - (int)strlen(left);
    if (pad < 2)
        pad = 2;
    snprintf(out, sizeof out, "%s%*s%s", left, pad, "", e->shortcut);
    return out;
}

static void menu_popup(Widget w, XtPointer client, XtPointer call)
{
    (void)w;
    (void)call;
    int m = (int)(intptr_t)client;
    for (int i = 0; i < ui_menus[m].n; i++) {
        const MenuEntry *e = &ui_menus[m].entries[i];
        XtVaSetValues(menu_entries[m][i], XtNlabel, menu_text(e, ui_menu_checked(&app, e)), NULL);
    }
}

static Boolean paint_work(XtPointer client)
{
    (void)client;
    paint_queued = false;
    update_status();
    paint_canvas();
    return True;
}

static unsigned mods_of(unsigned state)
{
    return (state & ShiftMask ? MOD_SHIFT : 0) | (state & ControlMask ? MOD_CTRL : 0);
}

static void canvas_event(Widget w, XtPointer client, XEvent *e, Boolean *cont)
{
    (void)w;
    (void)client;
    (void)cont;
    XEvent scaled = *e;
    if (e->type == ButtonPress || e->type == ButtonRelease) {
        scaled.xbutton.x /= ui;
        scaled.xbutton.y /= ui;
    } else if (e->type == MotionNotify) {
        scaled.xmotion.x /= ui;
        scaled.xmotion.y /= ui;
    }
    e = &scaled;
    switch (e->type) {
    case Expose:
        if (!e->xexpose.count)
            paint_canvas();
        return;
    case ButtonPress:
        if (app.ribbon_open && e->xbutton.button < 4) {
            app.ribbon_open = 0;
            break;
        }
        if (e->xbutton.button >= 4) {
            int b = (int)e->xbutton.button;
            view_wheel(&app, e->xbutton.x, e->xbutton.y, b == 6 ? -1 : b == 7 ? 1 : 0,
                       b == 4 ? -1 : b == 5 ? 1 : 0, mods_of(e->xbutton.state));
        } else {
            view_input(&app, PTR_DOWN, e->xbutton.x, e->xbutton.y, (int)e->xbutton.button,
                       mods_of(e->xbutton.state));
        }
        break;
    case ButtonRelease:
        if (e->xbutton.button >= 4)
            return;
        view_input(&app, PTR_UP, e->xbutton.x, e->xbutton.y, (int)e->xbutton.button,
                   mods_of(e->xbutton.state));
        break;
    case MotionNotify: {
        bool held = e->xmotion.state & (Button1Mask | Button2Mask | Button3Mask);
        pointer_x = e->xmotion.x;
        pointer_y = e->xmotion.y;
        view_input(&app, held ? PTR_DRAG : PTR_MOVE, e->xmotion.x, e->xmotion.y, 0,
                   mods_of(e->xmotion.state));
        update_cursor();
        if (!paint_queued) {
            paint_queued = true;
            XtAppAddWorkProc(context, paint_work, NULL);
        }
        return;
    }
    default:
        return;
    }
    refresh();
}

static void ribbon_event(Widget w, XtPointer client, XEvent *e, Boolean *cont)
{
    (void)w;
    (void)client;
    (void)cont;
    if (e->type == Expose) {
        if (!e->xexpose.count)
            paint_ribbon();
    } else if (e->type == ButtonPress && e->xbutton.button < 4) {
        ribbon_click(&app, ribbon_hit(&app, root_w, e->xbutton.x / ui, e->xbutton.y / ui),
                     (int)e->xbutton.button);
        refresh();
    } else if (e->type == MotionNotify) {
        int hover = ribbon_hit(&app, root_w, e->xmotion.x / ui, e->xmotion.y / ui);
        if (hover != ribbon_hover && hover >= 0) {
            ribbon_hover = hover;
            status_text[0] = 0;
            XtVaSetValues(status, XtNlabel, lat(_(ribbon_label(hover))), NULL);
        }
    } else if (e->type == LeaveNotify) {
        ribbon_hover = -1;
        status_text[0] = 0;
        update_status();
    }
}

static void dropdown_event(Widget w, XtPointer client, XEvent *e, Boolean *cont)
{
    (void)w;
    (void)client;
    (void)cont;
    if (e->type == Expose && !e->xexpose.count) {
        paint_dropdown();
    } else if (e->type == ButtonPress && e->xbutton.button == Button1) {
        Rect r = ribbon_drop_rect(&app, root_w);
        ribbon_drop_click(&app, root_w, r.x + e->xbutton.x / ui, r.y + e->xbutton.y / ui);
        refresh();
    }
}

static void key_event(Widget w, XtPointer client, XEvent *e, Boolean *cont)
{
    (void)w;
    (void)client;
    (void)cont;
    char buf[8];
    KeySym sym = NoSymbol;
    XKeyEvent plain = e->xkey;
    plain.state &= ~(unsigned)ControlMask;
    XLookupString(&plain, buf, sizeof buf, &sym, NULL);
    int key = 0;
    if (sym == XK_Escape)
        key = KEY_ESCAPE;
    else if (sym == XK_Return || sym == XK_KP_Enter)
        key = KEY_ENTER;
    else if (sym == XK_BackSpace && app.help)
        key = 8;
    else if (sym == XK_Tab && app.help)
        key = 9;
    else if (sym == XK_Delete)
        key = KEY_DELETE;
    else if (sym == XK_Left)
        key = KEY_LEFT;
    else if (sym == XK_Right)
        key = KEY_RIGHT;
    else if (sym == XK_Up)
        key = KEY_UP;
    else if (sym == XK_Down)
        key = KEY_DOWN;
    else if (sym >= 32 && sym < 127)
        key = (int)sym;
    if (key && !app.dialog.active) {
        app_key(&app, key, mods_of(e->xkey.state));
        refresh();
    }
}

static void tick(XtPointer client, XtIntervalId *id)
{
    (void)id;
    bool moving = view_tick(&app);
    bool spraying = app.down && app.tool == TOOL_AIRBRUSH;
    bool animating = app_tick(&app);
    if (app_poll_job(&app))
        refresh();
    else if (moving || spraying || animating)
        paint_canvas();
    XtAppAddTimeOut(context, TICK_MS, tick, client);
}

static void resized(Widget w, XtPointer client, XEvent *e, Boolean *cont)
{
    (void)w;
    (void)client;
    (void)cont;
    if (e->type == ConfigureNotify &&
        (e->xconfigure.width / ui != root_w || e->xconfigure.height / ui != root_h)) {
        root_w = e->xconfigure.width / ui;
        root_h = e->xconfigure.height / ui;
        refresh();
    }
}

static void relabel(void)
{
    int x = 0;
    for (int m = 0; m < ui_menu_count; m++) {
        const char *text = lat(_(ui_menus[m].title));
        int width = (int)strlen(text) * 6 + 24;
        XtVaSetValues(menu_buttons[m], XtNlabel, text, NULL);
        place(menu_buttons[m], (Rect){x, 0, width, UI_MENU_H}, 1);
        x += width;
    }
    for (int i = 0; i < PANEL_COUNT; i++) {
        snprintf(panels[i].title_text, sizeof panels[i].title_text, "= %s =",
                 lat(_(ui_panel_names[i])));
        XtVaSetValues(panels[i].title, XtNlabel, panels[i].title_text, NULL);
    }
}

static void build(void)
{
    root = XtVaCreateManagedWidget("board", (WidgetClass)&board_class, top, XtNwidth,
                                   root_w * ui, XtNheight, root_h * ui, XtNbackground,
                                   pixel_of(0xffffffff), NULL);
    for (int m = 0; m < ui_menu_count; m++) {
        char name[16];
        snprintf(name, sizeof name, "menu%d", m);
        menu_buttons[m] = XtVaCreateManagedWidget(
            "menubutton", menuButtonWidgetClass, root, XtNlabel, lat(_(ui_menus[m].title)),
            XtNmenuName, name, XtNresize, False, NULL);
        Widget shell = XtVaCreatePopupShell(name, simpleMenuWidgetClass, menu_buttons[m], NULL);
        menu_shells[m] = shell;
        XtAddCallback(shell, XtNpopupCallback, menu_popup, (XtPointer)(intptr_t)m);
        for (int i = 0; i < ui_menus[m].n && i < MENU_ENTRIES; i++) {
            menu_entries[m][i] = XtVaCreateManagedWidget(
                "entry", smeBSBObjectClass, shell, XtNlabel,
                menu_text(&ui_menus[m].entries[i], false), NULL);
            XtAddCallback(menu_entries[m][i], XtNcallback, menu_callback,
                          (XtPointer)(intptr_t)(m * MENU_ENTRIES + i));
        }
    }
    canvas = XtVaCreateManagedWidget("canvas", coreWidgetClass, root, XtNwidth, 100, XtNheight,
                                     100, XtNborderWidth, 0, XtNbackgroundPixmap, None, NULL);
    XtAddEventHandler(canvas,
                      ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                      False, canvas_event, NULL);
    ribbon = XtVaCreateManagedWidget("ribbon", coreWidgetClass, root, XtNwidth, 10, XtNheight,
                                     10, XtNborderWidth, 0, XtNbackgroundPixmap, None,
                                     XtNmappedWhenManaged, False, NULL);
    XtAddEventHandler(ribbon,
                      ExposureMask | ButtonPressMask | PointerMotionMask | LeaveWindowMask, False,
                      ribbon_event, NULL);
    status = XtVaCreateManagedWidget("status", labelWidgetClass, root, XtNresize, False,
                                     XtNjustify, XtJustifyLeft, XtNborderWidth, 0, XtNbackground,
                                     pixel_of(0xffaaaaaa), XtNwidth, root_w, XtNheight,
                                     UI_STATUS_H, NULL);
    for (int i = 0; i < PANEL_COUNT; i++) {
        XPanel *p = &panels[i];
        p->frame = XtVaCreateManagedWidget("frame", coreWidgetClass, root, XtNwidth, 10,
                                           XtNheight, 10, XtNbackground, pixel_of(0xffffffff),
                                           XtNborderColor, pixel_of(0xff0000aa), NULL);
        snprintf(p->title_text, sizeof p->title_text, "= %s =", lat(_(ui_panel_names[i])));
        p->title = XtVaCreateManagedWidget(
            "title", labelWidgetClass, root, XtNlabel, p->title_text, XtNresize, False,
            XtNborderWidth, 0, XtNbackground, pixel_of(0xff0000aa), XtNforeground,
            pixel_of(0xffffffff), NULL);
        XtAddEventHandler(p->title, ButtonPressMask | ButtonReleaseMask | Button1MotionMask,
                          False, title_event, (XtPointer)(intptr_t)i);
    }
    for (int i = 0; i < 4; i++)
        hint[i] = XtVaCreateManagedWidget("hint", coreWidgetClass, root, XtNwidth, 4, XtNheight, 4,
                                          XtNborderWidth, 0, XtNbackground,
                                          pixel_of(0xffffff55),
                                          XtNmappedWhenManaged, False, NULL);
    dropdown = XtVaCreateManagedWidget("dropdown", coreWidgetClass, root, XtNwidth, 10,
                                       XtNheight, 10, XtNborderWidth, 0, XtNbackgroundPixmap,
                                       None, XtNmappedWhenManaged, False, NULL);
    XtAddEventHandler(dropdown, ExposureMask | ButtonPressMask, False, dropdown_event, NULL);
    atom_clipboard = XInternAtom(display, "CLIPBOARD", False);
    atom_png = XInternAtom(display, "image/png", False);
    atom_targets = XInternAtom(display, "TARGETS", False);
    app.clipboard = (Clipboard){NULL, clip_publish, clip_fetch};
    app.screen = (ScreenGrab){NULL, screen_grab};
    XtAddEventHandler(top, KeyPressMask, False, key_event, NULL);
    XtAddEventHandler(top, StructureNotifyMask, False, resized, NULL);
}

static void dispatch(XEvent *e)
{
    if (e->type == KeyPress) {
        Widget w = XtWindowToWidget(display, e->xany.window);
        while (w && !XtIsShell(w))
            w = XtParent(w);
        if (w == top) {
            XtDispatchEventToWidget(top, e);
            return;
        }
    }
    XtDispatchEvent(e);
}

static void pump(void)
{
    for (int i = 0; i < 4; i++) {
        XSync(display, False);
        while (XtAppPending(context) & XtIMXEvent) {
            XEvent e;
            XtAppNextEvent(context, &e);
            dispatch(&e);
        }
    }
}

static bool screenshot(const char *path)
{
    pump();
    paint_canvas();
    XSync(display, False);
    XImage *x = XGetImage(display, XtWindow(root), 0, 0, (unsigned)(root_w * ui),
                          (unsigned)(root_h * ui), AllPlanes, ZPixmap);
    Image *img = x ? img_new(root_w * ui, root_h * ui, 0) : NULL;
    bool ok = false;
    if (img) {
        for (int j = 0; j < img->h; j++)
            for (int i = 0; i < img->w; i++)
                img_set(img, i, j, 0xff000000u | (uint32_t)XGetPixel(x, i, j));
        ok = io_save(img, path);
    }
    img_free(img);
    if (x)
        XDestroyImage(x);
    return ok;
}

static void send_button(int type, unsigned button, int x, int y)
{
    XEvent e = {0};
    e.xbutton.type = type;
    e.xbutton.display = display;
    e.xbutton.window = XtWindow(canvas);
    e.xbutton.root = DefaultRootWindow(display);
    e.xbutton.button = button;
    e.xbutton.x = x;
    e.xbutton.y = y;
    e.xbutton.same_screen = True;
    XtDispatchEvent(&e);
}

static void send_key(KeySym sym, unsigned state)
{
    XEvent e = {0};
    e.xkey.type = KeyPress;
    e.xkey.display = display;
    e.xkey.window = XtWindow(top);
    e.xkey.root = DefaultRootWindow(display);
    e.xkey.keycode = XKeysymToKeycode(display, sym);
    e.xkey.state = state;
    e.xkey.same_screen = True;
    XSendEvent(display, XtWindow(top), False, KeyPressMask, &e);
    pump();
}

static int failures;

static void send_title(int type, int panel, int x, int y)
{
    XEvent e = {0};
    Window win = XtWindow(panels[panel].title);
    if (type == MotionNotify) {
        e.xmotion.type = MotionNotify;
        e.xmotion.display = display;
        e.xmotion.window = win;
        e.xmotion.root = DefaultRootWindow(display);
        e.xmotion.x_root = x;
        e.xmotion.y_root = y;
        e.xmotion.state = Button1Mask;
        e.xmotion.same_screen = True;
    } else {
        e.xbutton.type = type;
        e.xbutton.display = display;
        e.xbutton.window = win;
        e.xbutton.root = DefaultRootWindow(display);
        e.xbutton.button = Button1;
        e.xbutton.x_root = x;
        e.xbutton.y_root = y;
        e.xbutton.state = type == ButtonRelease ? Button1Mask : 0;
        e.xbutton.same_screen = True;
    }
    XtDispatchEvent(&e);
}

static void expect(bool ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "selftest failed: %s\n", what);
        failures++;
    }
}

static void selftest_direct(void)
{
    char info[120];
    if (!accel_enable(info, sizeof info)) {
        fprintf(stderr, "selftest: no acceleration here: %s\n", info);
        return;
    }
    paint_canvas();
    paint_canvas();
    XSync(display, False);
    XImage *shown = XGetImage(display, XtWindow(canvas), 0, 0, (unsigned)frame->w,
                              (unsigned)frame->h, AllPlanes, ZPixmap);
    app.direct = false;
    view_render(&app, frame);
    size_t wrong = 0;
    for (int y = 0; shown && ui == 1 && y < frame->h; y++)
        for (int x = 0; x < frame->w; x++)
            wrong += (XGetPixel(shown, x, y) ^ img_get(frame, x, y)) & 0xffffffu ? 1 : 0;
    expect(shown && !wrong, "direct presentation shows the same pixels");
    if (shown)
        XDestroyImage(shown);
    accel_disable();
}

static int selftest(void)
{
    pump();
    XPanel *tools = &panels[PANEL_TOOLS];
    expect(tools->n == TOOL_COUNT, "tool buttons exist");
    send_key(XK_r, ControlMask);
    expect(!app.rulers, "shortcut works before any click");
    send_key(XK_r, ControlMask);
    XtCallCallbacks(tools->items[TOOL_RECT], XtNcallback, NULL);
    expect(app.tool == TOOL_RECT, "tool button selects tool");

    int x, y;
    view_from_image(&app, 10, 10, &x, &y);
    send_button(ButtonPress, 1, x, y);
    send_button(ButtonRelease, 1, x + 40, y + 30);
    expect(img_get(app.image, 10, 10) == app.fg, "canvas events draw");
    XtCallCallbacks(menu_entries[1][0], XtNcallback, NULL);
    expect(img_get(app.image, 10, 10) == app.bg, "menu undo works");

    Position px = 0;
    Rect rects[PANEL_COUNT];
    ui_layout(&app, work_area(), rects);
    Rect lt = rects[PANEL_LAYERS];
    send_title(ButtonPress, PANEL_LAYERS, lt.x + 10, lt.y + 6);
    send_title(MotionNotify, PANEL_LAYERS, 20, 300);
    pump();
    expect(app.drag.moving && app.drag.hint_side == DOCK_LEFT && app.drag.hint.w > 0,
           "dock hint is computed near an edge");
    XWindowAttributes attr;
    XGetWindowAttributes(display, XtWindow(hint[0]), &attr);
    expect(attr.map_state == IsViewable, "dock hint is shown while dragging");
    send_title(ButtonRelease, PANEL_LAYERS, 20, 300);
    pump();
    expect(app.docks[PANEL_LAYERS].side == DOCK_LEFT, "release near an edge docks the panel");
    XGetWindowAttributes(display, XtWindow(hint[0]), &attr);
    expect(attr.map_state != IsViewable, "dock hint disappears after the drop");
    XtVaGetValues(panels[PANEL_LAYERS].title, XtNx, &px, NULL);
    expect(px < root_w / 3, "layers panel moved to the left");
    ui_layout(&app, work_area(), rects);
    lt = rects[PANEL_LAYERS];
    send_title(ButtonPress, PANEL_LAYERS, lt.x + 10, lt.y + 6);
    send_title(MotionNotify, PANEL_LAYERS, 500, 300);
    send_title(ButtonRelease, PANEL_LAYERS, 500, 300);
    expect(app.docks[PANEL_LAYERS].side == DOCK_FLOAT, "release in the middle floats the panel");
    app.docks[PANEL_LAYERS].side = DOCK_RIGHT;
    refresh();

    XtCallCallbacks(panels[PANEL_LAYERS].items[0], XtNcallback, NULL);
    expect(doc_count(&app.doc, true) == 2, "layer button adds a layer");
    XtCallCallbacks(menu_entries[1][0], XtNcallback, NULL);
    expect(doc_count(&app.doc, true) == 1, "undo removes the layer again");
    expect(panels[PANEL_HISTORY].n > 4, "history panel lists the nodes");

    XEvent move = {0};
    move.xmotion.type = MotionNotify;
    move.xmotion.display = display;
    move.xmotion.window = XtWindow(canvas);
    move.xmotion.x = 100;
    move.xmotion.y = 100;
    XtDispatchEvent(&move);
    expect(canvas_cursor == cursor_for_tool(app.tool), "canvas cursor follows the tool");

    app_command(&app, CMD_TOOL, TOOL_SELECT);
    img_set(app.image, 3, 3, 0xff123456u);
    app_command(&app, CMD_SELECTALL, 0);
    app_command(&app, CMD_COPY, 0);
    img_free(app.clip);
    app.clip = NULL;
    app_command(&app, CMD_PASTE, 0);
    expect(app.sel.active && app.sel.img && img_get(app.sel.img, 3, 3) == 0xff123456u,
           "clipboard round trip through the X selection");
    app_finish_pending(&app);

    app_command(&app, CMD_LANG, 1);
    refresh();
    char *shown = NULL;
    XtVaGetValues(menu_buttons[0], XtNlabel, &shown, NULL);
    expect(shown && !strcmp(shown, "Fisier"), "language switch relabels the menus");
    app_command(&app, CMD_LANG, 0);
    refresh();

    send_key(XK_g, ControlMask);
    expect(app.pixel_grid, "keyboard shortcut works");

    XtCallCallbacks(menu_entries[0][0], XtNcallback, NULL);
    pump();
    expect(dialog_shell != NULL, "new dialog opens");
    if (dialog_shell) {
        XEvent typed = {0};
        typed.xkey.type = KeyPress;
        typed.xkey.display = display;
        typed.xkey.window = XtWindow(dialog_text[0]);
        typed.xkey.root = DefaultRootWindow(display);
        typed.xkey.keycode = XKeysymToKeycode(display, XK_1);
        typed.xkey.same_screen = True;
        XtVaSetValues(dialog_text[0], XtNstring, "", NULL);
        XSendEvent(display, XtWindow(dialog_text[0]), False, KeyPressMask, &typed);
        pump();
        String value = NULL;
        XtVaGetValues(dialog_text[0], XtNstring, &value, NULL);
        expect(value && !strcmp(value, "1"), "typing into a dialog field works");
        XtVaSetValues(dialog_text[0], XtNstring, "33", NULL);
        submit_dialog();
        expect(app.image->w == 33, "dialog field is read");
    }
    for (int t = 0; t < TOOL_COUNT; t++) {
        app_command(&app, CMD_TOOL, t);
        refresh();
    }
    app_command(&app, CMD_THEME, THEME_RIBBON);
    refresh();
    pump();
    XGetWindowAttributes(display, XtWindow(ribbon), &attr);
    expect(attr.map_state == IsViewable, "ribbon is shown");
    Rect item = ribbon_item_rect(root_w, RIBBON_ACTIONS + TOOL_PENCIL);
    app_command(&app, CMD_TOOL, TOOL_FILL);
    XEvent press = {0};
    press.xbutton.type = ButtonPress;
    press.xbutton.display = display;
    press.xbutton.window = XtWindow(ribbon);
    press.xbutton.button = Button1;
    press.xbutton.x = item.x + 4;
    press.xbutton.y = item.y + 4;
    XtDispatchEvent(&press);
    expect(app.tool == TOOL_PENCIL, "ribbon icon selects tool");
    item = ribbon_item_rect(root_w, RIBBON_DROP + 1);
    press.xbutton.x = item.x + 4;
    press.xbutton.y = item.y + 4;
    XtDispatchEvent(&press);
    pump();
    XGetWindowAttributes(display, XtWindow(dropdown), &attr);
    expect(attr.map_state == IsViewable, "ribbon gallery opens");
    press.xbutton.window = XtWindow(dropdown);
    press.xbutton.x = 10;
    press.xbutton.y = 10;
    XtDispatchEvent(&press);
    expect(app.tool == TOOL_BRUSH && !app.ribbon_open, "gallery row selects tool");
    app_command(&app, CMD_ABOUT, 0);
    refresh();
    pump();
    expect(dialog_shell != NULL, "about dialog opens");
    cancel_dialog();
    app_command(&app, CMD_PRINTDLG, 0);
    refresh();
    pump();
    expect(dialog_shell != NULL, "print dialog opens");
    if (dialog_shell) {
        choice_callback(NULL, (XtPointer)(intptr_t)1, NULL);
        String command = NULL;
        XtVaGetValues(dialog_text[0], XtNstring, &command, NULL);
        expect(command && !strcmp(command, "lpr"), "preset fills the command field");
        cancel_dialog();
    }
    app_command(&app, CMD_MANUAL, 0);
    refresh();
    pump();
    expect(app.help != NULL, "manual opens");
    send_key(XK_Escape, 0);
    expect(app.help == NULL, "escape closes the manual");
    app_command(&app, CMD_THEME, THEME_CLASSIC);
    refresh();
    pump();
    pump();
    if (getenv("ATHPAINT_DIRECT"))
        selftest_direct();
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

static void init_scale(void)
{
    Screen *screen = XtScreen(top);
    int width = WidthOfScreen(screen), mm = WidthMMOfScreen(screen);
    const char *xft = XGetDefault(display, "Xft", "dpi");
    double dpi = xft ? atof(xft) : 0;
    ui = units_ui_scale(app.ui_scale, 1, width, mm);
    if (!app.ui_scale && dpi >= 144)
        ui = dpi >= 240 ? 3 : 2;
    if (ui < 2)
        return;
    static const char fonts[][64] = {
        "-misc-fixed-medium-r-normal--36-*-*-*-*-*-iso8859-1",
        "12x24",
        "10x20",
    };
    for (size_t i = ui > 2 ? 0 : 1; i < sizeof fonts / sizeof fonts[0]; i++) {
        XFontStruct *font = XLoadQueryFont(display, fonts[i]);
        if (!font)
            continue;
        XFreeFont(display, font);
        char line[96];
        snprintf(line, sizeof line, "*font: %s", fonts[i]);
        XrmDatabase db = XtDatabase(display);
        XrmPutLineResource(&db, line);
        break;
    }
}

int main(int argc, char **argv)
{
    static String fallback[] = {
        "*font: fixed",
        "*foreground: black",
        "*background: #aaaaaa",
        "*SimpleMenu.background: white",
        "*dialog*background: white",
        "*dialog*Command.background: #aaaaaa",
        NULL,
    };
    static XtActionsRec actions[] = {
        {"quit", quit_action},
        {"dialog-ok", ok_action},
        {"dialog-cancel", cancel_action},
    };
    top = XtVaAppInitialize(&context, "AthPaint", NULL, 0, &argc, argv, fallback,
                            XtNallowShellResize, False, XtNinput, True, NULL);
    display = XtDisplay(top);
    const char *open_path = NULL, *script = NULL, *shot = NULL, *lang = NULL;
    bool test = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--selftest"))
            test = true;
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc)
            shot = argv[++i];
        else if (!strcmp(argv[i], "--script") && i + 1 < argc)
            script = argv[++i];
        else if (!strcmp(argv[i], "--lang") && i + 1 < argc)
            lang = argv[++i];
        else if (argv[i][0] != '-' && !open_path)
            open_path = argv[i];
        else {
            fprintf(stderr, "usage: athpaint-xaw [--lang CODE] [--script FILE.lua] "
                            "[--screenshot OUT.png] [IMAGE]\n");
            return EXIT_FAILURE;
        }
    }
    l10n_init_from_env();
    if (test)
        l10n_set("en");
    if (lang && !l10n_set(lang))
        fprintf(stderr, "athpaint-xaw: unknown language %s\n", lang);
    int depth = DefaultDepthOfScreen(XtScreen(top));
    Visual *visual = DefaultVisualOfScreen(XtScreen(top));
    if ((depth != 24 && depth != 32) || visual->red_mask != 0xff0000 ||
        visual->blue_mask != 0xff) {
        fprintf(stderr, "athpaint-xaw: a 24 or 32 bit RGB TrueColor visual is required\n");
        return EXIT_FAILURE;
    }
    if (!app_init(&app, 640, 480))
        return EXIT_FAILURE;
    if (!test) {
        config_load(&app);
        init_scale();
    }
    if (open_path && !app_open(&app, open_path))
        fprintf(stderr, "athpaint-xaw: %s\n", app.message);
    if (script && !script_run_file(&app, script))
        fprintf(stderr, "athpaint-xaw: %s\n", app.message);
    if (!test && !shot && !open_path && !script)
        help_open_home(&app);

    XtAppAddActions(context, actions, XtNumber(actions));
    build();
    XtRealizeWidget(top);
    wm_delete = XInternAtom(display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(display, XtWindow(top), &wm_delete, 1);
    XtOverrideTranslations(top, XtParseTranslationTable("<Message>WM_PROTOCOLS: quit()"));
    gc = XCreateGC(display, XtWindow(top), 0, NULL);
    XDefineCursor(display, XtWindow(top), x_cursor(CUR_ARROW));
    for (int i = 0; i < PANEL_COUNT; i++)
        XDefineCursor(display, XtWindow(panels[i].title), x_cursor(CUR_MOVE));
    refresh();

    int result = EXIT_SUCCESS;
    if (test) {
        result = selftest();
    } else if (shot) {
        result = screenshot(shot) ? EXIT_SUCCESS : EXIT_FAILURE;
    } else {
        XtAppAddTimeOut(context, TICK_MS, tick, NULL);
        while (!XtAppGetExitFlag(context)) {
            XEvent e;
            XtAppNextEvent(context, &e);
            dispatch(&e);
        }
    }
    img_free(frame);
    free(clip_png);
    img_free(fetch_state.img);
    app_free(&app);
    for (int i = 0; i < CUR_COUNT; i++)
        if (cursors[i])
            XFreeCursor(display, cursors[i]);
    if (temple_pixmap)
        XFreePixmap(display, temple_pixmap);
    XFreeGC(display, gc);
    XtDestroyApplicationContext(context);
    return result;
}
