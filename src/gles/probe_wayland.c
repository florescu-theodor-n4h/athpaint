/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "render_gles.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-egl.h>

#define PROBE_MS 4000

typedef struct {
    struct wl_compositor *compositor;
    bool dmabuf;
} Globals;

static void global(void *data, struct wl_registry *registry, uint32_t name, const char *interface,
                   uint32_t version)
{
    Globals *g = data;
    if (!strcmp(interface, wl_compositor_interface.name) && version >= 4)
        g->compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 4);
    else if (!strcmp(interface, "zwp_linux_dmabuf_v1"))
        g->dmabuf = true;
}

static void removed(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener listener = {global, removed};

static bool attempt(void)
{
    struct wl_display *display = wl_display_connect(NULL);
    if (!display)
        return false;
    Globals g = {NULL, false};
    wl_registry_add_listener(wl_display_get_registry(display), &listener, &g);
    if (wl_display_roundtrip(display) < 0 || !g.compositor || !g.dmabuf)
        return false;
    struct wl_surface *surface = wl_compositor_create_surface(g.compositor);
    struct wl_egl_window *native = wl_egl_window_create(surface, 16, 16);
    MiniglesChoice choices[MINIGLES_CHOICES];
    minigles_choices(minigles_imagination("/sys/class/drm"), choices);
    MiniglesWindow *window =
        native ? minigles_window_open(PLATFORM_WAYLAND, display, native, 0, &choices[0]) : NULL;
    bool ok = window != NULL;
    for (int i = 0; ok && i < 3; i++) {
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ok = minigles_window_swap(window) && wl_display_roundtrip(display) >= 0;
    }
    return ok && !wl_display_get_error(display);
}

bool probe_wayland(void)
{
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0)
        return false;
    if (pid == 0) {
        int null = open("/dev/null", O_WRONLY);
        if (null >= 0 && !getenv("ATHPAINT_PROFILE"))
            dup2(null, STDERR_FILENO);
        _exit(attempt() ? 0 : 1);
    }
    int status = 0;
    for (int waited = 0; waited < PROBE_MS; waited += 10) {
        pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid)
            return WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (done < 0 && errno != EINTR)
            return false;
        nanosleep(&(struct timespec){0, 10000000}, NULL);
    }
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);
    return false;
}
