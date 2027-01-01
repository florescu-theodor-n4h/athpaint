/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "accel.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MIN_PIXELS 65536

#ifndef ACCEL_INSTALL_DIR
#define ACCEL_INSTALL_DIR "/usr/local/lib/athpaint"
#endif

static const AccelModule *module;
static unsigned session;
static int preferred;
static const char *module_name = "render_gles.so";
static void *dmabuf_handle;

void accel_prefer(int platform)
{
    preferred = platform;
}

static void *open_in(const char *dir)
{
    char path[1100];
    if (snprintf(path, sizeof path, "%s/%s", dir, module_name) >= (int)sizeof path)
        return NULL;
    return access(path, R_OK) == 0 ? dlopen(path, RTLD_NOW | RTLD_LOCAL) : NULL;
}

static void *open_module(void)
{
    const char *chosen = getenv("ATHPAINT_ACCEL_DIR");
    if (chosen && chosen[0])
        return open_in(chosen);
    char self[1024];
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n > 0) {
        self[n] = 0;
        char *slash = strrchr(self, '/');
        if (slash) {
            char dir[1060];
            *slash = 0;
            snprintf(dir, sizeof dir, "%s/../gles", self);
            void *found = open_in(dir);
            if (found)
                return found;
        }
    }
    return open_in(ACCEL_INSTALL_DIR);
}

static const AccelDmabuf *open_dmabuf(void)
{
    const char *wanted = getenv("ATHPAINT_DMABUF");
    if (!wanted || strcmp(wanted, "1"))
        return NULL;
    module_name = "dmabuf_gles.so";
    dmabuf_handle = open_module();
    module_name = "render_gles.so";
    const AccelDmabuf *found = dmabuf_handle ? dlsym(dmabuf_handle, "athpaint_dmabuf") : NULL;
    return found && found->abi == ACCEL_DMABUF_ABI ? found : NULL;
}

static void close_dmabuf(void)
{
    if (dmabuf_handle)
        dlclose(dmabuf_handle);
    dmabuf_handle = NULL;
}

bool accel_enable(char *info, size_t n)
{
    if (module)
        return true;
    void *handle = open_module();
    const AccelModule *found = handle ? dlsym(handle, "athpaint_accel") : NULL;
    if (!found || found->abi != ACCEL_ABI) {
        snprintf(info, n, "render_gles.so");
        if (handle)
            dlclose(handle);
        return false;
    }
    if (!found->open(preferred, open_dmabuf(), info, n)) {
        close_dmabuf();
        dlclose(handle);
        return false;
    }
    module = found;
    session++;
    return true;
}

unsigned accel_session(void)
{
    return session;
}

void accel_disable(void)
{
    if (module)
        module->close();
    module = NULL;
    close_dmabuf();
}

bool accel_active(void)
{
    return module != NULL;
}

bool accel_blend(Image *dst, const Image *src, int opacity, int mode)
{
    return module && (size_t)dst->w * (size_t)dst->h >= MIN_PIXELS &&
           module->blend(dst, src, opacity, mode);
}

bool accel_zoom(Image *out, Rect vis, const Image *src, const int *cols, const int *rows)
{
    return module && (size_t)vis.w * (size_t)vis.h >= MIN_PIXELS &&
           module->zoom(out, vis, src, cols, rows);
}

bool accel_supports(int platform)
{
    return module && module->supports(platform);
}

bool accel_present(const PresentTarget *target, const PresentFrame *frame)
{
    return module && module->present(target, frame);
}

bool accel_present_wait(void)
{
    return module && module->present_wait();
}

void accel_present_stop(void)
{
    if (module)
        module->present_stop();
}

bool accel_triangles(Image *dst, float *zbuf, const float *xyz, const uint32_t *colors, int count)
{
    return module && module->triangles(dst, zbuf, xyz, colors, count);
}
