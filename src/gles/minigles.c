/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "minigles_internal.h"

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

struct wl_egl_window;
struct wl_surface;

static struct wl_egl_window *(*p_window_create)(struct wl_surface *, int, int);
static void (*p_window_destroy)(struct wl_egl_window *);
static void (*p_window_resize)(struct wl_egl_window *, int, int, int, int);
static void (*p_window_attached)(struct wl_egl_window *, int *, int *);

struct wl_egl_window *wl_egl_window_create(struct wl_surface *surface, int width, int height);
void wl_egl_window_destroy(struct wl_egl_window *window);
void wl_egl_window_resize(struct wl_egl_window *window, int width, int height, int dx, int dy);
void wl_egl_window_get_attached_size(struct wl_egl_window *window, int *width, int *height);

struct wl_egl_window *wl_egl_window_create(struct wl_surface *surface, int width, int height)
{
    return p_window_create ? p_window_create(surface, width, height) : 0;
}

void wl_egl_window_destroy(struct wl_egl_window *window)
{
    if (p_window_destroy)
        p_window_destroy(window);
}

void wl_egl_window_resize(struct wl_egl_window *window, int width, int height, int dx, int dy)
{
    if (p_window_resize)
        p_window_resize(window, width, height, dx, dy);
}

void wl_egl_window_get_attached_size(struct wl_egl_window *window, int *width, int *height)
{
    if (p_window_attached)
        p_window_attached(window, width, height);
}

static const MiniglesSymbol window_symbols[] = {
    {"wl_egl_window_create", &p_window_create},
    {"wl_egl_window_destroy", &p_window_destroy},
    {"wl_egl_window_resize", &p_window_resize},
    {"wl_egl_window_get_attached_size", &p_window_attached},
    {NULL, NULL},
};

static char error[160];
static int state;

static bool resolve(const char *library, const MiniglesSymbol *symbols, bool required)
{
    void *handle = dlopen(library, RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        if (required)
            snprintf(error, sizeof error, "cannot load %s", library);
        return !required;
    }
    for (; symbols->name; symbols++) {
        void *address = dlsym(handle, symbols->name);
        if (address)
            memcpy(symbols->slot, &address, sizeof address);
    }
    return true;
}

bool minigles_load(void)
{
    if (state)
        return state > 0;
    bool ok = resolve("libEGL.so.1", minigles_egl_symbols, true) &&
              resolve("libGLESv2.so.2", minigles_gles2_symbols, true);
    resolve("libwayland-egl.so.1", window_symbols, false);
#ifdef MINIGLES_GLES1
    resolve("libGLESv1_CM.so.1", minigles_gles1_symbols, false);
#endif
    state = ok ? 1 : -1;
    return ok;
}

#ifndef MINIGLES_NO_CTOR
__attribute__((constructor)) static void load_on_open(void)
{
    minigles_load();
}
#endif

const char *minigles_error(void)
{
    return error;
}

static bool listed(const MiniglesSymbol *symbols, const char *name, bool *found)
{
    for (; symbols->name; symbols++)
        if (!strcmp(symbols->name, name)) {
            void *address;
            memcpy(&address, symbols->slot, sizeof address);
            *found = address != NULL;
            return true;
        }
    return false;
}

bool minigles_has(const char *name)
{
    bool found = false;
    if (listed(minigles_egl_symbols, name, &found) ||
        listed(minigles_gles2_symbols, name, &found) || listed(window_symbols, name, &found))
        return found;
#ifdef MINIGLES_GLES1
    listed(minigles_gles1_symbols, name, &found);
#endif
    return found;
}
