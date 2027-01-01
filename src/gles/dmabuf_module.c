/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "render_gles.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2ext.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef ATH_WAYLAND
#include "linux-dmabuf-v1-client-protocol.h"
#include <wayland-client.h>
#endif

#define FOURCC_ARGB8888 0x34325241u
#define BO_RENDERING (1u << 2)
#define BO_LINEAR (1u << 4)
#define MODIFIER_INVALID 0x00ffffffffffffffull
#define SLOTS 4
#define GRAIN 256

struct gbm_device;
struct gbm_bo;

static struct {
    void *library;
    struct gbm_device *(*create_device)(int);
    void (*device_destroy)(struct gbm_device *);
    struct gbm_bo *(*bo_create)(struct gbm_device *, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*bo_destroy)(struct gbm_bo *);
    int (*bo_get_fd)(struct gbm_bo *);
    uint32_t (*bo_get_stride)(struct gbm_bo *);
} gbm;

typedef struct {
    struct gbm_bo *bo;
    int fd;
    uint32_t stride;
    EGLImageKHR image;
    GLuint texture, frame;
#ifdef ATH_WAYLAND
    struct wl_buffer *buffer;
    bool busy;
#endif
} Slot;

enum { CHAIN_CLOSED, CHAIN_READY, CHAIN_REFUSED };

static struct {
    int state, node, next, w, h;
    struct gbm_device *device;
    Slot slot[SLOTS];
    PresentTarget target;
#ifdef ATH_WAYLAND
    struct wl_display *display;
    struct wl_event_queue *queue;
    struct wl_registry *registry;
    struct zwp_linux_dmabuf_v1 *dmabuf;
    uint64_t modifier;
    struct wl_buffer *made;
#endif
} chain = {.node = -1};

static void dmabuf_close(void);

static bool symbol(const char *name, void *into, size_t n)
{
    void *found = dlsym(gbm.library, name);
    memcpy(into, &found, n);
    return found != NULL;
}

static bool dmabuf_available(void)
{
    static int loaded;
    if (!loaded) {
        gbm.library = dlopen("libgbm.so.1", RTLD_NOW | RTLD_LOCAL);
        loaded = gbm.library &&
                         symbol("gbm_create_device", &gbm.create_device, sizeof gbm.create_device) &&
                         symbol("gbm_device_destroy", &gbm.device_destroy,
                                sizeof gbm.device_destroy) &&
                         symbol("gbm_bo_create", &gbm.bo_create, sizeof gbm.bo_create) &&
                         symbol("gbm_bo_destroy", &gbm.bo_destroy, sizeof gbm.bo_destroy) &&
                         symbol("gbm_bo_get_fd", &gbm.bo_get_fd, sizeof gbm.bo_get_fd) &&
                         symbol("gbm_bo_get_stride", &gbm.bo_get_stride, sizeof gbm.bo_get_stride)
                     ? 1
                     : -1;
    }
    return loaded > 0 && chain.state != CHAIN_REFUSED;
}

static void slot_free(Slot *s)
{
    EGLDisplay display = eglGetCurrentDisplay();
    PFNEGLDESTROYIMAGEKHRPROC destroy =
        (PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
#ifdef ATH_WAYLAND
    if (s->buffer)
        wl_buffer_destroy(s->buffer);
#endif
    if (s->frame)
        glDeleteFramebuffers(1, &s->frame);
    if (s->texture)
        glDeleteTextures(1, &s->texture);
    if (s->image && destroy)
        destroy(display, s->image);
    if (s->bo) {
        close(s->fd);
        gbm.bo_destroy(s->bo);
    }
    memset(s, 0, sizeof *s);
}

static bool slot_make(Slot *s, int w, int h)
{
    PFNEGLCREATEIMAGEKHRPROC create =
        (PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
    PFNGLEGLIMAGETARGETTEXTURE2DOESPROC bind =
        (PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    if (!create || !bind)
        return false;
    s->bo = gbm.bo_create(chain.device, (uint32_t)w, (uint32_t)h, FOURCC_ARGB8888,
                          BO_RENDERING | BO_LINEAR);
    if (!s->bo)
        return false;
    s->fd = gbm.bo_get_fd(s->bo);
    s->stride = gbm.bo_get_stride(s->bo);
    const EGLint attributes[] = {EGL_WIDTH,
                                 w,
                                 EGL_HEIGHT,
                                 h,
                                 EGL_LINUX_DRM_FOURCC_EXT,
                                 (EGLint)FOURCC_ARGB8888,
                                 EGL_DMA_BUF_PLANE0_FD_EXT,
                                 s->fd,
                                 EGL_DMA_BUF_PLANE0_OFFSET_EXT,
                                 0,
                                 EGL_DMA_BUF_PLANE0_PITCH_EXT,
                                 (EGLint)s->stride,
                                 EGL_NONE};
    s->image = s->fd < 0 ? EGL_NO_IMAGE_KHR
                         : create(eglGetCurrentDisplay(), EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT,
                                  NULL, attributes);
    if (s->image == EGL_NO_IMAGE_KHR)
        return false;
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1, &s->texture);
    glBindTexture(GL_TEXTURE_2D, s->texture);
    bind(GL_TEXTURE_2D, (GLeglImageOES)s->image);
    glGenFramebuffers(1, &s->frame);
    glBindFramebuffer(GL_FRAMEBUFFER, s->frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->texture, 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static void release_device(void)
{
    for (int i = 0; i < SLOTS; i++)
        slot_free(&chain.slot[i]);
    if (chain.device)
        gbm.device_destroy(chain.device);
    if (chain.node >= 0)
        close(chain.node);
    chain.device = NULL;
    chain.node = -1;
    chain.w = chain.h = 0;
}

static const char *const nodes[] = {"/dev/dri/renderD128", "/dev/dri/card0", "/dev/dri/card1"};

static bool dmabuf_linear(void)
{
    if (!dmabuf_available())
        return false;
    bool found = false;
    for (size_t i = 0; !found && i < sizeof nodes / sizeof nodes[0]; i++) {
        int node = open(nodes[i], O_RDWR | O_CLOEXEC);
        struct gbm_device *device = node < 0 ? NULL : gbm.create_device(node);
        struct gbm_bo *bo = device ? gbm.bo_create(device, GRAIN, GRAIN, FOURCC_ARGB8888,
                                                   BO_RENDERING | BO_LINEAR)
                                   : NULL;
        found = bo != NULL;
        if (bo)
            gbm.bo_destroy(bo);
        if (device)
            gbm.device_destroy(device);
        if (node >= 0)
            close(node);
    }
    return found;
}

static bool open_device(void)
{
    for (size_t i = 0; i < sizeof nodes / sizeof nodes[0]; i++) {
        chain.node = open(nodes[i], O_RDWR | O_CLOEXEC);
        if (chain.node < 0)
            continue;
        chain.device = gbm.create_device(chain.node);
        Slot trial = {0};
        bool works = chain.device && slot_make(&trial, GRAIN, GRAIN);
        slot_free(&trial);
        if (works) {
            if (getenv("ATHPAINT_PROFILE"))
                fprintf(stderr, "gles: dmabuf buffers from %s\n", nodes[i]);
            return true;
        }
        release_device();
    }
    return false;
}

#ifdef ATH_WAYLAND
static void format_event(void *data, struct zwp_linux_dmabuf_v1 *d, uint32_t format)
{
    (void)data;
    (void)d;
    (void)format;
}

static void modifier_event(void *data, struct zwp_linux_dmabuf_v1 *d, uint32_t format,
                           uint32_t high, uint32_t low)
{
    (void)data;
    (void)d;
    uint64_t modifier = (uint64_t)high << 32 | low;
    if (format != FOURCC_ARGB8888)
        return;
    if (modifier == 0 || (modifier == MODIFIER_INVALID && chain.modifier != 0))
        chain.modifier = modifier;
}

static const struct zwp_linux_dmabuf_v1_listener dmabuf_listener = {format_event, modifier_event};

static void global(void *data, struct wl_registry *registry, uint32_t name, const char *interface,
                   uint32_t version)
{
    (void)data;
    if (!strcmp(interface, zwp_linux_dmabuf_v1_interface.name) && version >= 3) {
        chain.dmabuf = wl_registry_bind(registry, name, &zwp_linux_dmabuf_v1_interface, 3);
        zwp_linux_dmabuf_v1_add_listener(chain.dmabuf, &dmabuf_listener, NULL);
    }
}

static void removed(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener registry_listener = {global, removed};

static bool connect_wayland(struct wl_display *display)
{
    chain.display = display;
    chain.modifier = 1;
    chain.queue = wl_display_create_queue(display);
    struct wl_display *wrapper = chain.queue ? wl_proxy_create_wrapper(display) : NULL;
    if (!wrapper)
        return false;
    wl_proxy_set_queue((struct wl_proxy *)wrapper, chain.queue);
    chain.registry = wl_display_get_registry(wrapper);
    wl_proxy_wrapper_destroy(wrapper);
    wl_registry_add_listener(chain.registry, &registry_listener, NULL);
    return wl_display_roundtrip_queue(display, chain.queue) >= 0 && chain.dmabuf &&
           wl_display_roundtrip_queue(display, chain.queue) >= 0 && chain.modifier != 1;
}

static void created(void *data, struct zwp_linux_buffer_params_v1 *params,
                    struct wl_buffer *buffer)
{
    (void)data;
    (void)params;
    chain.made = buffer;
}

static void failed(void *data, struct zwp_linux_buffer_params_v1 *params)
{
    (void)data;
    (void)params;
}

static const struct zwp_linux_buffer_params_v1_listener params_listener = {created, failed};

static void released(void *data, struct wl_buffer *buffer)
{
    (void)buffer;
    ((Slot *)data)->busy = false;
}

static const struct wl_buffer_listener buffer_listener = {released};

static bool share(Slot *s, int w, int h)
{
    struct zwp_linux_buffer_params_v1 *params =
        zwp_linux_dmabuf_v1_create_params(chain.dmabuf);
    zwp_linux_buffer_params_v1_add(params, s->fd, 0, 0, s->stride,
                                   (uint32_t)(chain.modifier >> 32),
                                   (uint32_t)chain.modifier);
    zwp_linux_buffer_params_v1_add_listener(params, &params_listener, NULL);
    chain.made = NULL;
    zwp_linux_buffer_params_v1_create(params, w, h, FOURCC_ARGB8888, 0);
    bool alive = wl_display_roundtrip_queue(chain.display, chain.queue) >= 0;
    zwp_linux_buffer_params_v1_destroy(params);
    if (!alive || !chain.made)
        return false;
    s->buffer = chain.made;
    wl_buffer_add_listener(s->buffer, &buffer_listener, s);
    return true;
}

static void disconnect_wayland(void)
{
    if (chain.dmabuf)
        zwp_linux_dmabuf_v1_destroy(chain.dmabuf);
    if (chain.registry)
        wl_registry_destroy(chain.registry);
    if (chain.queue)
        wl_event_queue_destroy(chain.queue);
    chain.dmabuf = NULL;
    chain.registry = NULL;
    chain.queue = NULL;
}
#endif

static bool refuse(void)
{
    dmabuf_close();
    chain.state = CHAIN_REFUSED;
    if (getenv("ATHPAINT_PROFILE"))
        fprintf(stderr, "gles: dmabuf path refused\n");
    return false;
}

static bool resize(int w, int h)
{
    for (int i = 0; i < SLOTS; i++)
        slot_free(&chain.slot[i]);
    chain.w = w;
    chain.h = h;
    chain.next = 0;
    for (int i = 0; i < SLOTS; i++) {
        if (!slot_make(&chain.slot[i], w, h))
            return false;
#ifdef ATH_WAYLAND
        if (chain.target.platform == PRESENT_WAYLAND && !share(&chain.slot[i], w, h))
            return false;
#endif
    }
    return true;
}

static bool dmabuf_begin(const PresentTarget *target, int w, int h)
{
    if (!dmabuf_available())
        return false;
    if (chain.state == CHAIN_READY &&
        (target->platform != chain.target.platform || target->display != chain.target.display))
        dmabuf_close();
    if (chain.state == CHAIN_CLOSED) {
        chain.target = *target;
#ifdef ATH_WAYLAND
        if (target->platform == PRESENT_WAYLAND && !connect_wayland(target->display))
            return refuse();
#else
        if (target->platform == PRESENT_WAYLAND)
            return refuse();
#endif
        if (!open_device())
            return refuse();
        chain.state = CHAIN_READY;
    }
    chain.target = *target;
    int wide = (w + GRAIN - 1) / GRAIN * GRAIN, tall = (h + GRAIN - 1) / GRAIN * GRAIN;
    if ((wide != chain.w || tall != chain.h) && !resize(wide, tall))
        return refuse();
#ifdef ATH_WAYLAND
    if (target->platform == PRESENT_WAYLAND) {
        wl_display_dispatch_queue_pending(chain.display, chain.queue);
        if (chain.slot[chain.next].busy)
            wl_display_roundtrip_queue(chain.display, chain.queue);
    }
#endif
    glBindFramebuffer(GL_FRAMEBUFFER, chain.slot[chain.next].frame);
    return true;
}

static bool dmabuf_end(void)
{
    glFinish();
    if (glGetError() != GL_NO_ERROR)
        return refuse();
#ifdef ATH_WAYLAND
    if (chain.target.platform == PRESENT_WAYLAND) {
        Slot *s = &chain.slot[chain.next];
        struct wl_surface *surface = (struct wl_surface *)chain.target.window;
        wl_surface_attach(surface, s->buffer, 0, 0);
        wl_surface_damage_buffer(surface, 0, 0, chain.w, chain.h);
        wl_surface_commit(surface);
        s->busy = true;
    }
#endif
    chain.next = (chain.next + 1) % SLOTS;
    return true;
}

static void dmabuf_close(void)
{
    if (chain.state == CHAIN_REFUSED)
        return;
    if (minigles_context_current())
        release_device();
#ifdef ATH_WAYLAND
    disconnect_wayland();
#endif
    chain.state = CHAIN_CLOSED;
}

const AccelDmabuf athpaint_dmabuf = {
    ACCEL_DMABUF_ABI, dmabuf_linear, dmabuf_available, dmabuf_begin, dmabuf_end, dmabuf_close,
};
