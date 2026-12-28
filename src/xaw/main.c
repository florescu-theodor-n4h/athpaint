#include "app.h"
#include "io.h"
#include "script.h"
#include "ui.h"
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
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TICK_MS 33
#define MENU_ENTRIES 16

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
static Widget top, root, canvas, status;
static Widget menu_buttons[8];
static Widget menu_entries[8][MENU_ENTRIES];
static XPanel panels[PANEL_COUNT];
static Widget dialog_shell, dialog_text[DIALOG_FIELDS];
static Display *display;
static Atom wm_delete;
static Image *frame;
static GC gc;
static int root_w = 1024, root_h = 720;
static char status_text[512];
static struct {
    int panel, x, y, start_x, start_y;
    bool moved;
} panel_drag = {.panel = -1};
static bool paint_queued;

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

static void paint_canvas(void)
{
    if (!XtIsRealized(canvas) || !frame)
        return;
    view_render(&app, frame);
    Visual *visual = DefaultVisualOfScreen(XtScreen(canvas));
    int depth = DefaultDepthOfScreen(XtScreen(canvas));
    XImage *image = XCreateImage(display, visual, (unsigned)depth, ZPixmap, 0,
                                 (char *)frame->px, (unsigned)frame->w, (unsigned)frame->h, 32,
                                 frame->w * 4);
    if (!image)
        return;
    const uint32_t probe = 1;
    image->byte_order = *(const unsigned char *)&probe ? LSBFirst : MSBFirst;
    XPutImage(display, XtWindow(canvas), gc, image, 0, 0, 0, 0, (unsigned)frame->w,
              (unsigned)frame->h);
    image->data = NULL;
    XDestroyImage(image);
}

static void place(Widget w, Rect r, int border)
{
    int width = r.w - 2 * border, height = r.h - 2 * border;
    XtConfigureWidget(w, (Position)r.x, (Position)r.y, (Dimension)(width > 0 ? width : 1),
                      (Dimension)(height > 0 ? height : 1), (Dimension)border);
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
    if (event->xbutton.button == Button3 && it->cmd == CMD_FG && !app.dialog.active) {
        app.bg = app.palette[it->arg];
        refresh();
    }
}

static void title_event(Widget w, XtPointer client, XEvent *event, Boolean *cont)
{
    (void)w;
    (void)cont;
    int panel = (int)(intptr_t)client;
    if (event->type == ButtonPress && event->xbutton.button == Button1) {
        panel_drag.panel = panel;
        panel_drag.x = event->xbutton.x + 1;
        panel_drag.y = event->xbutton.y + 1;
        panel_drag.start_x = event->xbutton.x_root;
        panel_drag.start_y = event->xbutton.y_root;
        panel_drag.moved = false;
        return;
    }
    if (panel_drag.panel != panel)
        return;
    int x_root = event->type == MotionNotify ? event->xmotion.x_root : event->xbutton.x_root;
    int y_root = event->type == MotionNotify ? event->xmotion.y_root : event->xbutton.y_root;
    if (abs(x_root - panel_drag.start_x) > 3 || abs(y_root - panel_drag.start_y) > 3)
        panel_drag.moved = true;
    if (!panel_drag.moved) {
        if (event->type == ButtonRelease)
            panel_drag.panel = -1;
        return;
    }
    int x, y;
    Window child;
    XTranslateCoordinates(display, DefaultRootWindow(display), XtWindow(root), x_root, y_root,
                          &x, &y, &child);
    Rect area = {0, UI_MENU_H, root_w, root_h - UI_MENU_H - UI_STATUS_H};
    if (event->type == MotionNotify) {
        app.docks[panel].side = DOCK_FLOAT;
        app.docks[panel].x = x - panel_drag.x;
        app.docks[panel].y = y - panel_drag.y;
        refresh();
    } else if (event->type == ButtonRelease) {
        ui_drop_panel(&app, (Panel)panel, area, x, y, panel_drag.x, panel_drag.y);
        panel_drag.panel = -1;
        refresh();
    }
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
           a->color == b->color && !strcmp(a->label, b->label) && a->rect.w == b->rect.w;
}

static void style_item(Widget w, const Item *it)
{
    uint32_t back = it->active ? 0xff0000aa : it->kind == ITEM_LABEL ? 0xffffffff : 0xffaaaaaa;
    uint32_t fore = it->active ? 0xffffff55 : 0xff000000;
    if (it->kind == ITEM_SWATCH) {
        back = it->color;
        unsigned luma = (it->color >> 16 & 255) + (it->color >> 8 & 255) * 2 + (it->color & 255);
        fore = luma > 510 ? 0xff000000 : 0xffffffff;
    }
    XtVaSetValues(w, XtNlabel, it->label, XtNbackground, pixel_of(back), XtNforeground,
                  pixel_of(fore), NULL);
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
    Rect area = {0, UI_MENU_H, root_w, root_h - UI_MENU_H - UI_STATUS_H};
    Rect rects[PANEL_COUNT];
    Rect center = ui_layout(&app, area, rects);
    if (!frame || frame->w != center.w || frame->h != center.h) {
        img_free(frame);
        frame = img_new(center.w, center.h, 0);
    }
    view_resize(&app, center.w, center.h);
    place(canvas, center, 0);
    place(status, (Rect){0, root_h - UI_STATUS_H, root_w, UI_STATUS_H}, 0);
    for (int i = 0; i < PANEL_COUNT; i++)
        update_panel(i, rects[i], app.docks[i].visible);
}

static void close_dialog(void)
{
    if (dialog_shell) {
        XtPopdown(dialog_shell);
        XtDestroyWidget(dialog_shell);
        dialog_shell = NULL;
    }
}

static void submit_dialog(void)
{
    for (int i = 0; i < app.dialog.nfields; i++) {
        String value = NULL;
        XtVaGetValues(dialog_text[i], XtNstring, &value, NULL);
        snprintf(app.dialog.values[i], sizeof app.dialog.values[i], "%s", value ? value : "");
    }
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

static void show_dialog(void)
{
    const Dialog *d = &app.dialog;
    dialog_shell = XtVaCreatePopupShell("dialog", transientShellWidgetClass, top, XtNtitle,
                                        d->title, XtNtransientFor, top, XtNallowShellResize, True,
                                        NULL);
    Widget form = XtVaCreateManagedWidget("form", formWidgetClass, dialog_shell, NULL);
    Widget above = XtVaCreateManagedWidget("message", labelWidgetClass, form, XtNlabel,
                                           d->message[0] ? d->message : d->title, XtNborderWidth,
                                           0, NULL);
    static const char translations[] = "<Key>Return: dialog-ok()\n<Key>KP_Enter: dialog-ok()\n"
                                       "<Key>Escape: dialog-cancel()";
    for (int i = 0; i < d->nfields; i++) {
        Widget label = XtVaCreateManagedWidget("label", labelWidgetClass, form, XtNlabel,
                                               d->labels[i], XtNfromVert, above, XtNwidth, 100,
                                               XtNborderWidth, 0, NULL);
        dialog_text[i] = XtVaCreateManagedWidget(
            "field", asciiTextWidgetClass, form, XtNfromVert, above, XtNfromHoriz, label,
            XtNwidth, 260, XtNeditType, XawtextEdit, XtNstring, d->values[i], NULL);
        XtOverrideTranslations(dialog_text[i], XtParseTranslationTable(translations));
        XawTextSetInsertionPoint(dialog_text[i], (XawTextPosition)strlen(d->values[i]));
        above = dialog_text[i];
    }
    Widget ok = XtVaCreateManagedWidget("ok", commandWidgetClass, form, XtNlabel, "  OK  ",
                                        XtNfromVert, above, NULL);
    XtAddCallback(ok, XtNcallback, ok_callback, NULL);
    if (d->command != CMD_NONE) {
        Widget cancel = XtVaCreateManagedWidget("cancel", commandWidgetClass, form, XtNlabel,
                                                "Cancel", XtNfromVert, above, XtNfromHoriz, ok,
                                                NULL);
        XtAddCallback(cancel, XtNcallback, cancel_callback, NULL);
    }
    Position x, y;
    XtTranslateCoords(top, (Position)(root_w / 4), (Position)(root_h / 4), &x, &y);
    XtVaSetValues(dialog_shell, XtNx, x, XtNy, y, NULL);
    XtPopup(dialog_shell, XtGrabExclusive);
    XSetWMProtocols(display, XtWindow(dialog_shell), &wm_delete, 1);
    XtOverrideTranslations(dialog_shell,
                           XtParseTranslationTable("<Message>WM_PROTOCOLS: quit()"));
    if (d->nfields)
        XtSetKeyboardFocus(dialog_shell, dialog_text[0]);
}

static void update_status(void)
{
    char text[512], title[256];
    app_status(&app, text, sizeof text);
    if (strcmp(text, status_text)) {
        snprintf(status_text, sizeof status_text, "%s", text);
        XtVaSetValues(status, XtNlabel, status_text, NULL);
    }
    app_title(&app, title, sizeof title);
    XtVaSetValues(top, XtNtitle, title, XtNiconName, title, NULL);
}

static void refresh(void)
{
    if (app.quit) {
        XtAppSetExitFlag(context);
        return;
    }
    layout();
    update_status();
    paint_canvas();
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
    refresh();
}

static void menu_popup(Widget w, XtPointer client, XtPointer call)
{
    (void)w;
    (void)call;
    int m = (int)(intptr_t)client;
    for (int i = 0; i < ui_menus[m].n; i++) {
        char label[64];
        const MenuEntry *e = &ui_menus[m].entries[i];
        snprintf(label, sizeof label, "%c %s", ui_menu_checked(&app, e) ? '*' : ' ', e->label);
        XtVaSetValues(menu_entries[m][i], XtNlabel, label, NULL);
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
    switch (e->type) {
    case Expose:
        if (!e->xexpose.count)
            paint_canvas();
        return;
    case ButtonPress:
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
        view_input(&app, held ? PTR_DRAG : PTR_MOVE, e->xmotion.x, e->xmotion.y, 0,
                   mods_of(e->xmotion.state));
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
    app_tick(&app);
    if (moving || spraying)
        paint_canvas();
    XtAppAddTimeOut(context, TICK_MS, tick, client);
}

static void resized(Widget w, XtPointer client, XEvent *e, Boolean *cont)
{
    (void)w;
    (void)client;
    (void)cont;
    if (e->type == ConfigureNotify &&
        (e->xconfigure.width != root_w || e->xconfigure.height != root_h)) {
        root_w = e->xconfigure.width;
        root_h = e->xconfigure.height;
        refresh();
    }
}

static void build(void)
{
    root = XtVaCreateManagedWidget("board", (WidgetClass)&board_class, top, XtNwidth, root_w,
                                   XtNheight, root_h, XtNbackground, pixel_of(0xffffffff), NULL);
    int x = 0;
    for (int m = 0; m < ui_menu_count; m++) {
        char name[16];
        snprintf(name, sizeof name, "menu%d", m);
        int width = draw_text_width(ui_menus[m].title, 1) + 24;
        menu_buttons[m] = XtVaCreateManagedWidget(
            "menubutton", menuButtonWidgetClass, root, XtNlabel, ui_menus[m].title, XtNmenuName,
            name, XtNresize, False, NULL);
        place(menu_buttons[m], (Rect){x, 0, width, UI_MENU_H}, 1);
        x += width;
        Widget shell = XtVaCreatePopupShell(name, simpleMenuWidgetClass, menu_buttons[m], NULL);
        XtAddCallback(shell, XtNpopupCallback, menu_popup, (XtPointer)(intptr_t)m);
        for (int i = 0; i < ui_menus[m].n && i < MENU_ENTRIES; i++) {
            menu_entries[m][i] = XtVaCreateManagedWidget("entry", smeBSBObjectClass, shell,
                                                         XtNlabel, ui_menus[m].entries[i].label,
                                                         NULL);
            XtAddCallback(menu_entries[m][i], XtNcallback, menu_callback,
                          (XtPointer)(intptr_t)(m * MENU_ENTRIES + i));
        }
    }
    canvas = XtVaCreateManagedWidget("canvas", coreWidgetClass, root, XtNwidth, 100, XtNheight,
                                     100, XtNborderWidth, 0, XtNbackgroundPixmap, None, NULL);
    XtAddEventHandler(canvas,
                      ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                      False, canvas_event, NULL);
    status = XtVaCreateManagedWidget("status", labelWidgetClass, root, XtNresize, False,
                                     XtNjustify, XtJustifyLeft, XtNborderWidth, 0, XtNbackground,
                                     pixel_of(0xffaaaaaa), XtNwidth, root_w, XtNheight,
                                     UI_STATUS_H, NULL);
    for (int i = 0; i < PANEL_COUNT; i++) {
        XPanel *p = &panels[i];
        p->frame = XtVaCreateManagedWidget("frame", coreWidgetClass, root, XtNwidth, 10,
                                           XtNheight, 10, XtNbackground, pixel_of(0xffffffff),
                                           XtNborderColor, pixel_of(0xff0000aa), NULL);
        snprintf(p->title_text, sizeof p->title_text, "= %s =", ui_panel_names[i]);
        p->title = XtVaCreateManagedWidget(
            "title", labelWidgetClass, root, XtNlabel, p->title_text, XtNresize, False,
            XtNborderWidth, 0, XtNbackground, pixel_of(0xff0000aa), XtNforeground,
            pixel_of(0xffffffff), NULL);
        XtAddEventHandler(p->title, ButtonPressMask | ButtonReleaseMask | Button1MotionMask,
                          False, title_event, (XtPointer)(intptr_t)i);
    }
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
    XImage *x = XGetImage(display, XtWindow(root), 0, 0, (unsigned)root_w, (unsigned)root_h,
                          AllPlanes, ZPixmap);
    Image *img = x ? img_new(root_w, root_h, 0) : NULL;
    bool ok = false;
    if (img) {
        for (int j = 0; j < root_h; j++)
            for (int i = 0; i < root_w; i++)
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

static void expect(bool ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "selftest failed: %s\n", what);
        failures++;
    }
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
    app.docks[PANEL_TOOLS].side = DOCK_RIGHT;
    refresh();
    XtVaGetValues(tools->title, XtNx, &px, NULL);
    expect(px > root_w / 2, "panel docks right");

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
    pump();
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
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
    const char *open_path = NULL, *script = NULL, *shot = NULL;
    bool test = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--selftest"))
            test = true;
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc)
            shot = argv[++i];
        else if (!strcmp(argv[i], "--script") && i + 1 < argc)
            script = argv[++i];
        else if (argv[i][0] != '-' && !open_path)
            open_path = argv[i];
        else {
            fprintf(stderr,
                    "usage: athpaint-xaw [--script FILE.lua] [--screenshot OUT.png] [IMAGE]\n");
            return EXIT_FAILURE;
        }
    }
    int depth = DefaultDepthOfScreen(XtScreen(top));
    Visual *visual = DefaultVisualOfScreen(XtScreen(top));
    if ((depth != 24 && depth != 32) || visual->red_mask != 0xff0000 ||
        visual->blue_mask != 0xff) {
        fprintf(stderr, "athpaint-xaw: a 24 or 32 bit RGB TrueColor visual is required\n");
        return EXIT_FAILURE;
    }
    if (!app_init(&app, 640, 480))
        return EXIT_FAILURE;
    if (open_path && !app_open(&app, open_path))
        fprintf(stderr, "athpaint-xaw: %s\n", app.message);
    if (script && !script_run_file(&app, script))
        fprintf(stderr, "athpaint-xaw: %s\n", app.message);

    XtAppAddActions(context, actions, XtNumber(actions));
    build();
    XtRealizeWidget(top);
    wm_delete = XInternAtom(display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(display, XtWindow(top), &wm_delete, 1);
    XtOverrideTranslations(top, XtParseTranslationTable("<Message>WM_PROTOCOLS: quit()"));
    gc = XCreateGC(display, XtWindow(top), 0, NULL);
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
    app_free(&app);
    XFreeGC(display, gc);
    XtDestroyApplicationContext(context);
    return result;
}
