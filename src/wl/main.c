/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "config.h"
#include "grab.h"
#include "wlr-screencopy-client-protocol.h"
#include "help.h"
#include "io.h"
#include "present.h"
#include "script.h"
#include "shell.h"
#include "view.h"
#include "xdg-decoration-client-protocol.h"
#include "xdg-shell-client-protocol.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#define TICK_MS 33
#define BUTTON_LEFT 0x110
#define BUTTON_RIGHT 0x111
#define BUTTON_MIDDLE 0x112
#define CLIP_LIMIT (64u << 20)
#define CLIP_TIMEOUT_MS 1500
#define OUTPUT_MAX 8

typedef struct {
    struct wl_buffer *buffer;
    uint32_t *data;
    int w, h;
    uint32_t format;
    bool busy;
    Image *shown;
} Buffer;

typedef struct {
    struct wl_output *output;
    int scale, width_px, width_mm;
} Output;

typedef struct {
    struct wl_display *display;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct wl_seat *seat;
    struct wl_pointer *pointer;
    struct wl_keyboard *keyboard;
    struct wl_surface *surface, *cursor_surface;
    struct wl_data_device_manager *data_manager;
    struct wl_data_device *data_device;
    struct wl_data_offer *offer;
    struct wl_data_source *source;
    unsigned char *clip_png;
    size_t clip_len;
    bool offer_png;
    uint32_t last_serial;
    Buffer cursors[CUR_COUNT];
    CursorKind cursor_kind;
    struct xdg_wm_base *wm;
    struct xdg_surface *xdg_surface;
    struct xdg_toplevel *toplevel;
    struct zxdg_decoration_manager_v1 *decorations;
    struct zxdg_toplevel_decoration_v1 *decoration;
    struct zwlr_screencopy_manager_v1 *screencopy;
    struct wl_subcompositor *subcompositor;
    struct wl_surface *overlay_surface;
    struct wl_subsurface *subsurface;
    bool direct_failed, direct_worth;
    int direct_w, direct_h;
    struct xkb_context *xkb;
    struct xkb_keymap *keymap;
    struct xkb_state *state;
    Buffer buffers[2];
    Image *image;
    Shell shell;
    App app;
    int width, height, next_w, next_h;
    int x, y, held;
    uint32_t enter_serial;
    bool configured, dirty, closed;
    int repeat_rate, repeat_delay, repeat_key;
    unsigned repeat_mods;
    long long repeat_at;
    Output outputs[OUTPUT_MAX];
    int noutputs;
    struct wl_output *current;
    int ui, out_scale;
    int surface_w, surface_h;
    char title[256];
} Client;

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

typedef struct {
    bool on;
    long long last_print;
    long long motions, draws, busy_skips, wakes;
    double motion_us, motion_max, render_us, render_max, copy_us, copy_max, age_max;
    long long first_dirty;
    double latency_max;
} Profile;

static Profile prof;

static double now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e6 + ts.tv_nsec / 1e3;
}

static void profile_report(const Client *c)
{
    long long now = now_ms();
    if (!prof.on || now - prof.last_print < 1000)
        return;
    fprintf(stderr,
            "prof: %lldx%lld surface, ui %d scale %d | motion %lld (avg %.0f max %.0f us, "
            "age max %.0f us) | draw %lld (render avg %.0f max %.0f us, copy avg %.0f max %.0f "
            "us) busy-skips %lld wakes %lld | event->frame max %.0f us\n",
            (long long)c->shell.w * c->ui * c->out_scale,
            (long long)c->shell.h * c->ui * c->out_scale, c->ui, c->out_scale, prof.motions,
            prof.motions ? prof.motion_us / (double)prof.motions : 0, prof.motion_max, prof.age_max,
            prof.draws, prof.draws ? prof.render_us / (double)prof.draws : 0, prof.render_max,
            prof.draws ? prof.copy_us / (double)prof.draws : 0, prof.copy_max, prof.busy_skips,
            prof.wakes, prof.latency_max);
    bool on = prof.on;
    memset(&prof, 0, sizeof prof);
    prof.on = on;
    prof.last_print = now;
}

static void buffer_release(void *data, struct wl_buffer *buffer)
{
    (void)buffer;
    ((Buffer *)data)->busy = false;
}

static const struct wl_buffer_listener buffer_listener = {.release = buffer_release};

static void buffer_destroy(Buffer *b)
{
    if (b->buffer)
        wl_buffer_destroy(b->buffer);
    if (b->data)
        munmap(b->data, (size_t)b->w * (size_t)b->h * 4);
    img_free(b->shown);
    memset(b, 0, sizeof *b);
}

static void upscale(const Image *src, Rect r, int factor, uint32_t *dst, int dst_w)
{
    size_t span = (size_t)r.w * (size_t)factor;
    for (int y = r.y; y < r.y + r.h; y++) {
        const uint32_t *from = src->px + (size_t)y * (size_t)src->w + (size_t)r.x;
        uint32_t *first = dst + (size_t)y * (size_t)factor * (size_t)dst_w +
                          (size_t)r.x * (size_t)factor;
        if (factor == 1) {
            memcpy(first, from, span * 4);
            continue;
        }
        uint32_t *out = first;
        for (int x = 0; x < r.w; x++) {
            uint32_t px = from[x];
            for (int k = 0; k < factor; k++)
                *out++ = px;
        }
        for (int k = 1; k < factor; k++)
            memcpy(first + (size_t)k * (size_t)dst_w, first, span * 4);
    }
}

static bool buffer_create(Client *c, Buffer *b, int w, int h, uint32_t format)
{
    static unsigned serial;
    char name[64];
    snprintf(name, sizeof name, "/athpaint-%ld-%u", (long)getpid(), serial++);
    int fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0)
        return false;
    shm_unlink(name);
    size_t size = (size_t)w * (size_t)h * 4;
    void *data = MAP_FAILED;
    if (ftruncate(fd, (off_t)size) == 0)
        data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) {
        close(fd);
        return false;
    }
    struct wl_shm_pool *pool = wl_shm_create_pool(c->shm, fd, (int32_t)size);
    b->buffer = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, format);
    wl_shm_pool_destroy(pool);
    close(fd);
    b->data = data;
    b->w = w;
    b->h = h;
    b->format = format;
    wl_buffer_add_listener(b->buffer, &buffer_listener, b);
    return true;
}

static void update_cursor(Client *c, bool force)
{
    if (!c->pointer || !c->cursor_surface)
        return;
    CursorKind kind = shell_cursor(&c->shell, c->x, c->y);
    if (!force && kind == c->cursor_kind)
        return;
    Buffer *b = &c->cursors[kind];
    int factor = c->ui * c->out_scale, side = CURSOR_SIZE * factor;
    if (b->buffer && b->w != side)
        buffer_destroy(b);
    if (!b->buffer) {
        if (!buffer_create(c, b, side, side, WL_SHM_FORMAT_ARGB8888))
            return;
        uint32_t art[CURSOR_SIZE * CURSOR_SIZE];
        cursor_render(kind, art);
        for (int y = 0; y < side; y++)
            for (int x = 0; x < side; x++)
                b->data[y * side + x] = art[y / factor * CURSOR_SIZE + x / factor];
    }
    c->cursor_kind = kind;
    int hot_x, hot_y;
    cursor_hotspot(kind, &hot_x, &hot_y);
    wl_pointer_set_cursor(c->pointer, c->enter_serial, c->cursor_surface, hot_x * c->ui,
                          hot_y * c->ui);
    wl_surface_set_buffer_scale(c->cursor_surface, c->out_scale);
    wl_surface_attach(c->cursor_surface, b->buffer, 0, 0);
    wl_surface_damage_buffer(c->cursor_surface, 0, 0, side, side);
    wl_surface_commit(c->cursor_surface);
}

static const Output *current_output(const Client *c)
{
    for (int i = 0; i < c->noutputs; i++)
        if (c->outputs[i].output == c->current)
            return &c->outputs[i];
    return c->noutputs ? &c->outputs[0] : NULL;
}

static void apply_size(Client *c)
{
    shell_resize(&c->shell, c->surface_w / c->ui, c->surface_h / c->ui);
    c->dirty = true;
}

static void rescale(Client *c)
{
    const Output *o = current_output(c);
    int scale = o && o->scale > 0 ? o->scale : 1;
    int ui = units_ui_scale(c->app.ui_scale, scale, o ? o->width_px : 0, o ? o->width_mm : 0);
    if (ui == c->ui && scale == c->out_scale)
        return;
    c->ui = ui;
    c->out_scale = scale;
    xdg_toplevel_set_min_size(c->toplevel, SHELL_MIN_W * ui, SHELL_MIN_H * ui);
    if (c->configured)
        apply_size(c);
    update_cursor(c, true);
}

static void present(Client *c, Buffer *b, int factor, int width)
{
    const Image *now = c->image;
    if (b->shown && (b->shown->w != now->w || b->shown->h != now->h)) {
        img_free(b->shown);
        b->shown = NULL;
    }
    if (!b->shown) {
        upscale(now, (Rect){0, 0, now->w, now->h}, factor, b->data, width);
        wl_surface_damage_buffer(c->surface, 0, 0, now->w * factor, now->h * factor);
        b->shown = img_clone(now);
        return;
    }
    Rect r;
    for (int from = 0; img_diff_band(b->shown, now, &from, &r);) {
        upscale(now, r, factor, b->data, width);
        wl_surface_damage_buffer(c->surface, r.x * factor, r.y * factor, r.w * factor,
                                 r.h * factor);
        for (int y = r.y; y < r.y + r.h; y++) {
            size_t at = (size_t)y * (size_t)now->w + (size_t)r.x;
            memcpy(b->shown->px + at, now->px + at, (size_t)r.w * sizeof *now->px);
        }
    }
}

static void direct_drop(Client *c)
{
    if (!c->overlay_surface)
        return;
    accel_present_stop();
    wl_subsurface_destroy(c->subsurface);
    wl_surface_destroy(c->overlay_surface);
    c->subsurface = NULL;
    c->overlay_surface = NULL;
}

static void direct_prepare(Client *c)
{
    if (!accel_active()) {
        direct_drop(c);
        c->direct_failed = false;
        c->direct_w = c->direct_h = 0;
    }
    bool judged = c->direct_w == c->shell.w && c->direct_h == c->shell.h;
    c->app.direct = c->subcompositor && accel_active() && !c->direct_failed &&
                    (!judged || c->direct_worth) && accel_supports(PRESENT_WAYLAND);
    if (!c->app.direct || c->overlay_surface)
        return;
    c->overlay_surface = wl_compositor_create_surface(c->compositor);
    c->subsurface =
        wl_subcompositor_get_subsurface(c->subcompositor, c->overlay_surface, c->surface);
    wl_subsurface_place_below(c->subsurface, c->surface);
    struct wl_region *none = wl_compositor_create_region(c->compositor);
    wl_surface_set_input_region(c->overlay_surface, none);
    wl_region_destroy(none);
}

static bool direct_start(Client *c)
{
    if (!c->app.direct || !c->app.layer.on)
        return false;
    int factor = c->ui * c->out_scale;
    if (c->direct_w != c->shell.w || c->direct_h != c->shell.h) {
        c->direct_w = c->shell.w;
        c->direct_h = c->shell.h;
        c->direct_worth = present_worth(&c->app, factor);
        if (getenv("ATHPAINT_DIRECT") || getenv("ATHPAINT_PROFILE"))
            fprintf(stderr, "athpaint-wl: direct presentation %s\n",
                    c->direct_worth ? "on" : "off");
    }
    if (c->direct_worth) {
        Rect area = shell_canvas_rect(&c->shell);
        PresentTarget target = {PRESENT_WAYLAND, c->display, (uintptr_t)c->overlay_surface, 0};
        wl_subsurface_set_position(c->subsurface, (area.x + c->app.layer.vis.x) * c->ui,
                                   (area.y + c->app.layer.vis.y) * c->ui);
        wl_surface_set_buffer_scale(c->overlay_surface, c->out_scale);
        if (present_canvas(&c->app, &target, NULL, factor, NULL))
            return true;
        c->direct_failed = true;
    }
    c->app.direct = false;
    shell_render(&c->shell, c->image);
    return false;
}

static void draw(Client *c)
{
    Buffer *b = !c->buffers[0].busy ? &c->buffers[0] : &c->buffers[1];
    if (b->busy) {
        prof.busy_skips++;
        return;
    }
    double t0 = now_us();
    int factor = c->ui * c->out_scale;
    int w = c->shell.w * factor, h = c->shell.h * factor;
    if (!c->image || c->image->w != c->shell.w || c->image->h != c->shell.h) {
        img_free(c->image);
        c->image = img_new(c->shell.w, c->shell.h, 0);
        if (!c->image)
            return;
    }
    double t1 = now_us();
    direct_prepare(c);
    shell_render(&c->shell, c->image);
    bool direct = direct_start(c);
    if (direct) {
        Rect area = shell_canvas_rect(&c->shell);
        present_punch(&c->app, c->image, area.x, area.y);
    }
    uint32_t format = direct ? WL_SHM_FORMAT_ARGB8888 : WL_SHM_FORMAT_XRGB8888;
    if (b->w != w || b->h != h || b->format != format) {
        buffer_destroy(b);
        if (!buffer_create(c, b, w, h, format)) {
            fprintf(stderr, "athpaint-wl: cannot allocate a shared memory buffer\n");
            c->closed = true;
            return;
        }
    }
    double t2 = now_us();
    wl_surface_set_buffer_scale(c->surface, c->out_scale);
    xdg_surface_set_window_geometry(c->xdg_surface, 0, 0, c->shell.w * c->ui,
                                    c->shell.h * c->ui);
    wl_surface_attach(c->surface, b->buffer, 0, 0);
    present(c, b, factor, w);
    if (direct && !present_wait()) {
        fprintf(stderr, "athpaint-wl: direct presentation failed\n");
        c->direct_failed = true;
        return;
    }
    char title[256];
    app_title(&c->app, title, sizeof title);
    if (strcmp(title, c->title)) {
        snprintf(c->title, sizeof c->title, "%s", title);
        xdg_toplevel_set_title(c->toplevel, title);
    }
    wl_surface_commit(c->surface);
    b->busy = true;
    c->dirty = false;
    if (prof.on) {
        double t3 = now_us();
        prof.draws++;
        prof.render_us += t2 - t1;
        prof.copy_us += t3 - t2;
        prof.render_max = t2 - t1 > prof.render_max ? t2 - t1 : prof.render_max;
        prof.copy_max = t3 - t2 > prof.copy_max ? t3 - t2 : prof.copy_max;
        if (prof.first_dirty) {
            double lat = (double)now_ms() - (double)prof.first_dirty;
            lat *= 1000;
            prof.latency_max = lat > prof.latency_max ? lat : prof.latency_max;
            prof.first_dirty = 0;
        }
        (void)t0;
    }
}

static unsigned modifiers(const Client *c)
{
    unsigned mods = 0;
    if (c->state) {
        if (xkb_state_mod_name_is_active(c->state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0)
            mods |= MOD_SHIFT;
        if (xkb_state_mod_name_is_active(c->state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0)
            mods |= MOD_CTRL;
    }
    return mods;
}

static void pointer_enter(void *data, struct wl_pointer *p, uint32_t serial,
                          struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y)
{
    (void)p;
    (void)surface;
    Client *c = data;
    c->enter_serial = serial;
    c->x = wl_fixed_to_int(x) / c->ui;
    c->y = wl_fixed_to_int(y) / c->ui;
    update_cursor(c, true);
}

static void pointer_leave(void *data, struct wl_pointer *p, uint32_t serial,
                          struct wl_surface *surface)
{
    (void)data;
    (void)p;
    (void)serial;
    (void)surface;
}

static void pointer_motion(void *data, struct wl_pointer *p, uint32_t time, wl_fixed_t x,
                           wl_fixed_t y)
{
    (void)p;
    Client *c = data;
    double start = prof.on ? now_us() : 0;
    c->x = wl_fixed_to_int(x) / c->ui;
    c->y = wl_fixed_to_int(y) / c->ui;
    shell_pointer(&c->shell, c->held ? PTR_DRAG : PTR_MOVE, c->x, c->y, c->held, modifiers(c));
    update_cursor(c, false);
    c->dirty = true;
    if (prof.on) {
        double spent = now_us() - start;
        double age = (double)(now_ms() - (long long)time) * 1000;
        prof.motions++;
        prof.motion_us += spent;
        prof.motion_max = spent > prof.motion_max ? spent : prof.motion_max;
        if (age >= 0 && age < 1e7)
            prof.age_max = age > prof.age_max ? age : prof.age_max;
        if (!prof.first_dirty)
            prof.first_dirty = now_ms();
    }
}

static void pointer_button(void *data, struct wl_pointer *p, uint32_t serial, uint32_t time,
                           uint32_t code, uint32_t state)
{
    (void)p;
    (void)time;
    Client *c = data;
    c->last_serial = serial;
    int button = code == BUTTON_LEFT ? 1 : code == BUTTON_MIDDLE ? 2
                 : code == BUTTON_RIGHT ? 3 : 0;
    if (!button)
        return;
    if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
        if (c->held)
            return;
        c->held = button;
        ShellAction action = shell_pointer(&c->shell, PTR_DOWN, c->x, c->y, button, modifiers(c));
        if (action == SHELL_MOVE)
            xdg_toplevel_move(c->toplevel, c->seat, serial);
        else if (action == SHELL_RESIZE)
            xdg_toplevel_resize(c->toplevel, c->seat, serial,
                                XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_RIGHT);
        if (action != SHELL_NONE)
            c->held = 0;
    } else if (button == c->held) {
        shell_pointer(&c->shell, PTR_UP, c->x, c->y, button, modifiers(c));
        c->held = 0;
    }
    rescale(c);
    update_cursor(c, false);
    c->dirty = true;
}

static void pointer_axis(void *data, struct wl_pointer *p, uint32_t time, uint32_t axis,
                         wl_fixed_t value)
{
    (void)p;
    (void)time;
    Client *c = data;
    int step = wl_fixed_to_double(value) > 0 ? 1 : -1;
    bool horizontal = axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL;
    shell_wheel(&c->shell, c->x, c->y, horizontal ? step : 0, horizontal ? 0 : step, modifiers(c));
    c->dirty = true;
}

static const struct wl_pointer_listener pointer_listener = {
    .enter = pointer_enter,
    .leave = pointer_leave,
    .motion = pointer_motion,
    .button = pointer_button,
    .axis = pointer_axis,
};

static void keyboard_keymap(void *data, struct wl_keyboard *k, uint32_t format, int32_t fd,
                            uint32_t size)
{
    (void)k;
    Client *c = data;
    if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
        char *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            xkb_state_unref(c->state);
            xkb_keymap_unref(c->keymap);
            c->keymap = xkb_keymap_new_from_buffer(c->xkb, map, strnlen(map, size),
                                                   XKB_KEYMAP_FORMAT_TEXT_V1,
                                                   XKB_KEYMAP_COMPILE_NO_FLAGS);
            c->state = c->keymap ? xkb_state_new(c->keymap) : NULL;
            munmap(map, size);
        }
    }
    close(fd);
}

static void keyboard_enter(void *data, struct wl_keyboard *k, uint32_t serial,
                           struct wl_surface *surface, struct wl_array *keys)
{
    (void)data;
    (void)k;
    (void)serial;
    (void)surface;
    (void)keys;
}

static void keyboard_leave(void *data, struct wl_keyboard *k, uint32_t serial,
                           struct wl_surface *surface)
{
    (void)k;
    (void)serial;
    (void)surface;
    ((Client *)data)->repeat_key = 0;
}

static int translate(const Client *c, uint32_t code)
{
    xkb_keysym_t sym = xkb_state_key_get_one_sym(c->state, code);
    switch (sym) {
    case XKB_KEY_Escape:
        return KEY_ESCAPE;
    case XKB_KEY_Return:
    case XKB_KEY_KP_Enter:
        return KEY_ENTER;
    case XKB_KEY_Delete:
        return KEY_DELETE;
    case XKB_KEY_Left:
        return KEY_LEFT;
    case XKB_KEY_Right:
        return KEY_RIGHT;
    case XKB_KEY_Up:
        return KEY_UP;
    case XKB_KEY_Down:
        return KEY_DOWN;
    case XKB_KEY_BackSpace:
        return SHELL_KEY_BACKSPACE;
    case XKB_KEY_Tab:
        return SHELL_KEY_TAB;
    default: {
        uint32_t u = xkb_keysym_to_utf32(sym);
        return u >= 32 && u < 127 ? (int)u : 0;
    }
    }
}

static void keyboard_key(void *data, struct wl_keyboard *k, uint32_t serial, uint32_t time,
                         uint32_t key, uint32_t state)
{
    (void)k;
    (void)time;
    Client *c = data;
    c->last_serial = serial;
    if (!c->state)
        return;
    int translated = translate(c, key + 8);
    if (state != WL_KEYBOARD_KEY_STATE_PRESSED) {
        c->repeat_key = 0;
        return;
    }
    if (!translated)
        return;
    c->repeat_mods = modifiers(c);
    shell_key(&c->shell, translated, c->repeat_mods);
    rescale(c);
    c->repeat_key = (c->repeat_mods & MOD_CTRL) ? 0 : translated;
    c->repeat_at = now_ms() + c->repeat_delay;
    c->dirty = true;
}

static void keyboard_modifiers(void *data, struct wl_keyboard *k, uint32_t serial,
                               uint32_t depressed, uint32_t latched, uint32_t locked,
                               uint32_t group)
{
    (void)k;
    (void)serial;
    Client *c = data;
    if (c->state)
        xkb_state_update_mask(c->state, depressed, latched, locked, 0, 0, group);
}

static void keyboard_repeat(void *data, struct wl_keyboard *k, int32_t rate, int32_t delay)
{
    (void)k;
    Client *c = data;
    c->repeat_rate = rate;
    c->repeat_delay = delay;
}

static const struct wl_keyboard_listener keyboard_listener = {
    .keymap = keyboard_keymap,
    .enter = keyboard_enter,
    .leave = keyboard_leave,
    .key = keyboard_key,
    .modifiers = keyboard_modifiers,
    .repeat_info = keyboard_repeat,
};

static void offer_mime(void *data, struct wl_data_offer *offer, const char *mime)
{
    (void)data;
    if (!strcmp(mime, "image/png"))
        wl_data_offer_set_user_data(offer, (void *)1);
}

static const struct wl_data_offer_listener offer_listener = {.offer = offer_mime};

static void device_data_offer(void *data, struct wl_data_device *dev, struct wl_data_offer *offer)
{
    (void)data;
    (void)dev;
    wl_data_offer_set_user_data(offer, NULL);
    wl_data_offer_add_listener(offer, &offer_listener, NULL);
}

static void device_enter(void *data, struct wl_data_device *dev, uint32_t serial,
                         struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y,
                         struct wl_data_offer *offer)
{
    (void)data;
    (void)dev;
    (void)serial;
    (void)surface;
    (void)x;
    (void)y;
    (void)offer;
}

static void device_leave(void *data, struct wl_data_device *dev)
{
    (void)data;
    (void)dev;
}

static void device_motion(void *data, struct wl_data_device *dev, uint32_t time, wl_fixed_t x,
                          wl_fixed_t y)
{
    (void)data;
    (void)dev;
    (void)time;
    (void)x;
    (void)y;
}

static void device_drop(void *data, struct wl_data_device *dev)
{
    (void)data;
    (void)dev;
}

static void device_selection(void *data, struct wl_data_device *dev, struct wl_data_offer *offer)
{
    (void)dev;
    Client *c = data;
    if (c->offer)
        wl_data_offer_destroy(c->offer);
    c->offer = offer;
    c->offer_png = offer && wl_data_offer_get_user_data(offer) != NULL;
}

static const struct wl_data_device_listener device_listener = {
    .data_offer = device_data_offer,
    .enter = device_enter,
    .leave = device_leave,
    .motion = device_motion,
    .drop = device_drop,
    .selection = device_selection,
};

static void source_target(void *data, struct wl_data_source *src, const char *mime)
{
    (void)data;
    (void)src;
    (void)mime;
}

static void source_send(void *data, struct wl_data_source *src, const char *mime, int32_t fd)
{
    (void)src;
    Client *c = data;
    if (!strcmp(mime, "image/png") && c->clip_png) {
        size_t done = 0;
        long long deadline = now_ms() + CLIP_TIMEOUT_MS * 2;
        while (done < c->clip_len && now_ms() < deadline) {
            struct pollfd out = {.fd = fd, .events = POLLOUT};
            if (poll(&out, 1, 200) <= 0)
                continue;
            ssize_t n = write(fd, c->clip_png + done, c->clip_len - done);
            if (n < 0 && errno != EINTR && errno != EAGAIN)
                break;
            if (n > 0)
                done += (size_t)n;
        }
    }
    close(fd);
}

static void source_cancelled(void *data, struct wl_data_source *src)
{
    Client *c = data;
    wl_data_source_destroy(src);
    if (c->source == src)
        c->source = NULL;
}

static const struct wl_data_source_listener source_listener = {
    .target = source_target,
    .send = source_send,
    .cancelled = source_cancelled,
};

static bool clip_publish(void *ud, const Image *img)
{
    Client *c = ud;
    if (!c->data_manager || !c->data_device)
        return false;
    unsigned char *png;
    size_t len;
    if (!io_encode_png(img, &png, &len))
        return false;
    free(c->clip_png);
    c->clip_png = png;
    c->clip_len = len;
    if (c->source)
        wl_data_source_destroy(c->source);
    c->source = wl_data_device_manager_create_data_source(c->data_manager);
    wl_data_source_add_listener(c->source, &source_listener, c);
    wl_data_source_offer(c->source, "image/png");
    wl_data_device_set_selection(c->data_device, c->source, c->last_serial);
    return true;
}

static bool clip_fetch(void *ud, Image **out)
{
    Client *c = ud;
    if (!c->offer || !c->offer_png || c->source)
        return false;
    int fds[2];
    if (pipe(fds) != 0)
        return false;
    wl_data_offer_receive(c->offer, "image/png", fds[1]);
    close(fds[1]);
    wl_display_flush(c->display);
    unsigned char *buf = NULL;
    size_t len = 0, cap = 0;
    long long deadline = now_ms() + CLIP_TIMEOUT_MS;
    bool ok = true;
    for (;;) {
        long long left = deadline - now_ms();
        struct pollfd in = {.fd = fds[0], .events = POLLIN};
        if (left <= 0 || poll(&in, 1, (int)left) <= 0) {
            ok = false;
            break;
        }
        if (len == cap) {
            size_t bigger = cap ? cap * 2 : 65536;
            unsigned char *grown = bigger <= CLIP_LIMIT ? realloc(buf, bigger) : NULL;
            if (!grown) {
                ok = false;
                break;
            }
            buf = grown;
            cap = bigger;
        }
        ssize_t n = read(fds[0], buf + len, cap - len);
        if (n < 0 && errno != EINTR) {
            ok = false;
            break;
        }
        if (n == 0)
            break;
        if (n > 0)
            len += (size_t)n;
    }
    close(fds[0]);
    *out = ok && len ? io_decode_png(buf, len) : NULL;
    free(buf);
    return *out != NULL;
}

static void maybe_data_device(Client *c)
{
    if (c->data_manager && c->seat && !c->data_device) {
        c->data_device = wl_data_device_manager_get_data_device(c->data_manager, c->seat);
        wl_data_device_add_listener(c->data_device, &device_listener, c);
    }
}

static void seat_capabilities(void *data, struct wl_seat *seat, uint32_t caps)
{
    Client *c = data;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !c->pointer) {
        c->pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(c->pointer, &pointer_listener, c);
    }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !c->keyboard) {
        c->keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(c->keyboard, &keyboard_listener, c);
    }
}

static void seat_name(void *data, struct wl_seat *seat, const char *name)
{
    (void)data;
    (void)seat;
    (void)name;
}

static const struct wl_seat_listener seat_listener = {
    .capabilities = seat_capabilities,
    .name = seat_name,
};

static void wm_ping(void *data, struct xdg_wm_base *wm, uint32_t serial)
{
    (void)data;
    xdg_wm_base_pong(wm, serial);
}

static const struct xdg_wm_base_listener wm_listener = {.ping = wm_ping};

static void surface_configure(void *data, struct xdg_surface *surface, uint32_t serial)
{
    Client *c = data;
    xdg_surface_ack_configure(surface, serial);
    c->surface_w = c->next_w ? c->next_w : c->width * c->ui;
    c->surface_h = c->next_h ? c->next_h : c->height * c->ui;
    apply_size(c);
    c->configured = true;
}

static const struct xdg_surface_listener surface_listener = {.configure = surface_configure};

static void toplevel_configure(void *data, struct xdg_toplevel *t, int32_t w, int32_t h,
                               struct wl_array *states)
{
    (void)t;
    (void)states;
    Client *c = data;
    c->next_w = w;
    c->next_h = h;
}

static void toplevel_close(void *data, struct xdg_toplevel *t)
{
    (void)t;
    Client *c = data;
    if (c->app.dialog.active)
        app_dialog_cancel(&c->app);
    app_command(&c->app, CMD_QUIT, 0);
    c->dirty = true;
}

static const struct xdg_toplevel_listener toplevel_listener = {
    .configure = toplevel_configure,
    .close = toplevel_close,
};

static void decoration_configure(void *data, struct zxdg_toplevel_decoration_v1 *d,
                                 uint32_t mode)
{
    (void)d;
    Client *c = data;
    c->shell.decorate = mode != ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE;
    c->dirty = true;
}

static const struct zxdg_toplevel_decoration_v1_listener decoration_listener = {
    .configure = decoration_configure,
};

static void output_geometry(void *data, struct wl_output *output, int32_t x, int32_t y,
                            int32_t width_mm, int32_t height_mm, int32_t subpixel,
                            const char *make, const char *model, int32_t transform)
{
    (void)output;
    (void)x;
    (void)y;
    (void)height_mm;
    (void)subpixel;
    (void)make;
    (void)model;
    (void)transform;
    ((Output *)data)->width_mm = width_mm;
}

static void output_mode(void *data, struct wl_output *output, uint32_t flags, int32_t width,
                        int32_t height, int32_t refresh)
{
    (void)output;
    (void)height;
    (void)refresh;
    if (flags & WL_OUTPUT_MODE_CURRENT)
        ((Output *)data)->width_px = width;
}

static void output_done(void *data, struct wl_output *output)
{
    (void)data;
    (void)output;
}

static void output_scale(void *data, struct wl_output *output, int32_t factor)
{
    (void)output;
    ((Output *)data)->scale = factor;
}

static const struct wl_output_listener output_listener = {
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
};

static void surface_enter(void *data, struct wl_surface *surface, struct wl_output *output)
{
    (void)surface;
    Client *c = data;
    c->current = output;
    rescale(c);
}

static void surface_leave(void *data, struct wl_surface *surface, struct wl_output *output)
{
    (void)data;
    (void)surface;
    (void)output;
}

static const struct wl_surface_listener window_listener = {
    .enter = surface_enter,
    .leave = surface_leave,
};

static void registry_global(void *data, struct wl_registry *reg, uint32_t name,
                            const char *iface, uint32_t version)
{
    Client *c = data;
    if (!strcmp(iface, wl_compositor_interface.name) && version >= 4) {
        c->compositor = wl_registry_bind(reg, name, &wl_compositor_interface, 4);
    } else if (!strcmp(iface, wl_shm_interface.name)) {
        c->shm = wl_registry_bind(reg, name, &wl_shm_interface, 1);
    } else if (!strcmp(iface, wl_output_interface.name) && c->noutputs < OUTPUT_MAX) {
        Output *o = &c->outputs[c->noutputs++];
        o->scale = 1;
        o->output = wl_registry_bind(reg, name, &wl_output_interface, version < 2 ? version : 2);
        wl_output_add_listener(o->output, &output_listener, o);
    } else if (!strcmp(iface, wl_seat_interface.name) && !c->seat) {
        c->seat = wl_registry_bind(reg, name, &wl_seat_interface, version < 4 ? version : 4);
        wl_seat_add_listener(c->seat, &seat_listener, c);
    } else if (!strcmp(iface, xdg_wm_base_interface.name)) {
        c->wm = wl_registry_bind(reg, name, &xdg_wm_base_interface, 1);
        xdg_wm_base_add_listener(c->wm, &wm_listener, c);
    } else if (!strcmp(iface, wl_data_device_manager_interface.name)) {
        c->data_manager = wl_registry_bind(reg, name, &wl_data_device_manager_interface, 1);
    } else if (!strcmp(iface, wl_subcompositor_interface.name)) {
        c->subcompositor = wl_registry_bind(reg, name, &wl_subcompositor_interface, 1);
    } else if (!strcmp(iface, zwlr_screencopy_manager_v1_interface.name)) {
        c->screencopy = wl_registry_bind(reg, name, &zwlr_screencopy_manager_v1_interface, 1);
    } else if (!strcmp(iface, zxdg_decoration_manager_v1_interface.name)) {
        c->decorations =
            wl_registry_bind(reg, name, &zxdg_decoration_manager_v1_interface, 1);
    }
}

static bool screen_grab(void *ud, Image **out)
{
    Client *c = ud;
    const Output *o = current_output(c);
    return grab_output(c->display, c->shm, c->screencopy, o ? o->output : NULL, out);
}

static void registry_remove(void *data, struct wl_registry *reg, uint32_t name)
{
    (void)data;
    (void)reg;
    (void)name;
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_remove,
};

static bool connect_window(Client *c)
{
    c->display = wl_display_connect(NULL);
    if (!c->display) {
        fprintf(stderr, "athpaint-wl: cannot connect to a Wayland compositor\n");
        return false;
    }
    c->xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    struct wl_registry *registry = wl_display_get_registry(c->display);
    wl_registry_add_listener(registry, &registry_listener, c);
    wl_display_roundtrip(c->display);
    if (!c->compositor || !c->shm || !c->wm || !c->xkb) {
        fprintf(stderr, "athpaint-wl: compositor lacks required interfaces\n");
        return false;
    }
    wl_display_roundtrip(c->display);
    c->surface = wl_compositor_create_surface(c->compositor);
    wl_surface_add_listener(c->surface, &window_listener, c);
    c->cursor_surface = wl_compositor_create_surface(c->compositor);
    maybe_data_device(c);
    c->xdg_surface = xdg_wm_base_get_xdg_surface(c->wm, c->surface);
    xdg_surface_add_listener(c->xdg_surface, &surface_listener, c);
    c->toplevel = xdg_surface_get_toplevel(c->xdg_surface);
    xdg_toplevel_add_listener(c->toplevel, &toplevel_listener, c);
    xdg_toplevel_set_app_id(c->toplevel, "athpaint");
    xdg_toplevel_set_min_size(c->toplevel, SHELL_MIN_W, SHELL_MIN_H);
    rescale(c);
    if (c->decorations) {
        c->decoration = zxdg_decoration_manager_v1_get_toplevel_decoration(c->decorations,
                                                                           c->toplevel);
        zxdg_toplevel_decoration_v1_add_listener(c->decoration, &decoration_listener, c);
        zxdg_toplevel_decoration_v1_set_mode(c->decoration,
                                             ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    }
    wl_surface_commit(c->surface);
    return true;
}

static void run(Client *c)
{
    long long tick_at = now_ms();
    while (!c->closed && !c->app.quit) {
        if (c->configured && c->dirty && (!c->buffers[0].busy || !c->buffers[1].busy))
            draw(c);
        while (wl_display_prepare_read(c->display) != 0)
            wl_display_dispatch_pending(c->display);
        if (wl_display_flush(c->display) < 0 && errno != EAGAIN) {
            wl_display_cancel_read(c->display);
            break;
        }
        struct pollfd fd = {.fd = wl_display_get_fd(c->display), .events = POLLIN};
        if (poll(&fd, 1, TICK_MS) > 0) {
            if (wl_display_read_events(c->display) < 0)
                break;
        } else {
            wl_display_cancel_read(c->display);
        }
        if (wl_display_dispatch_pending(c->display) < 0)
            break;
        long long now = now_ms();
        prof.wakes++;
        profile_report(c);
        if (c->repeat_key && c->repeat_rate > 0 && now >= c->repeat_at) {
            shell_key(&c->shell, c->repeat_key, c->repeat_mods);
            c->repeat_at = now + 1000 / c->repeat_rate;
            c->dirty = true;
        }
        if (now - tick_at >= TICK_MS) {
            tick_at = now;
            bool spraying = c->app.down && c->app.tool == TOOL_AIRBRUSH;
            bool animating = app_tick(&c->app);
            if (app_poll_job(&c->app)) {
                shell_resize(&c->shell, c->shell.w, c->shell.h);
                c->dirty = true;
            }
            if (view_tick(&c->app) || spraying || animating)
                c->dirty = true;
        }
    }
}

static void disconnect(Client *c)
{
    direct_drop(c);
    for (int i = 0; i < CUR_COUNT; i++)
        buffer_destroy(&c->cursors[i]);
    free(c->clip_png);
    c->clip_png = NULL;
    buffer_destroy(&c->buffers[0]);
    buffer_destroy(&c->buffers[1]);
    xkb_state_unref(c->state);
    xkb_keymap_unref(c->keymap);
    xkb_context_unref(c->xkb);
    if (c->display)
        wl_display_disconnect(c->display);
}

int main(int argc, char **argv)
{
    const char *open_path = NULL, *script = NULL, *shot = NULL, *lang = NULL, *grab_to = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--snapshot") && i + 1 < argc)
            shot = argv[++i];
        else if (!strcmp(argv[i], "--grab") && i + 1 < argc)
            grab_to = argv[++i];
        else if (!strcmp(argv[i], "--script") && i + 1 < argc)
            script = argv[++i];
        else if (!strcmp(argv[i], "--lang") && i + 1 < argc)
            lang = argv[++i];
        else if (argv[i][0] != '-' && !open_path)
            open_path = argv[i];
        else {
            fprintf(stderr, "usage: athpaint-wl [--lang CODE] [--script FILE.lua] "
                            "[--snapshot OUT.png] [IMAGE]\n");
            return EXIT_FAILURE;
        }
    }
    prof.on = getenv("ATHPAINT_PROFILE") != NULL;
    l10n_init_from_env();
    if (lang && !l10n_set(lang))
        fprintf(stderr, "athpaint-wl: unknown language %s\n", lang);
    static Client c;
    if (!app_init(&c.app, 640, 480))
        return EXIT_FAILURE;
    accel_prefer(PRESENT_WAYLAND);
    config_load(&c.app);
    c.app.clipboard = (Clipboard){&c, clip_publish, clip_fetch};
    c.app.screen = (ScreenGrab){&c, screen_grab};
    c.cursor_kind = CUR_COUNT;
    if (open_path && !app_open(&c.app, open_path))
        fprintf(stderr, "athpaint-wl: %s\n", c.app.message);
    if (script && !script_run_file(&c.app, script))
        fprintf(stderr, "athpaint-wl: %s\n", c.app.message);
    c.width = 1100;
    c.height = 760;
    c.repeat_rate = 25;
    c.repeat_delay = 500;
    c.ui = c.out_scale = 1;
    if (!shot && !open_path && !script)
        help_open_home(&c.app);
    shell_init(&c.shell, &c.app, c.width, c.height, true);

    int result = EXIT_SUCCESS;
    if (shot) {
        Image *img = img_new(c.shell.w, c.shell.h, 0);
        if (img)
            shell_render(&c.shell, img);
        if (!img || !io_save(img, shot))
            result = EXIT_FAILURE;
        img_free(img);
    } else if (connect_window(&c) && grab_to) {
        Image *img = NULL;
        wl_display_roundtrip(c.display);
        if (!screen_grab(&c, &img) || !io_save(img, grab_to)) {
            fprintf(stderr, "athpaint-wl: %s\n", _("Screen capture failed"));
            result = EXIT_FAILURE;
        }
        img_free(img);
    } else if (c.display && c.surface) {
        run(&c);
    } else {
        result = EXIT_FAILURE;
    }
    disconnect(&c);
    img_free(c.image);
    shell_free(&c.shell);
    app_free(&c.app);
    return result;
}
