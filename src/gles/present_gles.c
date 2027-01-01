/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "render_gles.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>
#include <unistd.h>
#ifdef ATH_WAYLAND
#include <wayland-egl.h>
#endif

static const char *const vertex =
    "attribute vec2 p;\nvoid main() { gl_Position = vec4(p, 0.0, 1.0); }\n";

static const char *const image_fragment =
    GLES_HEAD
    "uniform sampler2D source, xmap, ymap;\n"
    "uniform vec2 view, used, origin, corner;\n"
    "uniform vec2 row;\n"
    "uniform float factor;\n"
    "float index(vec4 v) { return floor(v.r * 255.0 + 0.5) + floor(v.g * 255.0 + 0.5) * 256.0; }\n"
    "void main() {\n"
    "    vec2 px = vec2(gl_FragCoord.x, row.x + row.y * gl_FragCoord.y) - corner * factor;\n"
    "    vec2 p = floor(px / factor);\n"
    "    vec2 at = vec2(index(texture2D(xmap, vec2((p.x + 0.5) / view.x, 0.5))),\n"
    "                   index(texture2D(ymap, vec2((p.y + 0.5) / view.y, 0.5))));\n"
    "    vec4 s = texture2D(source, (at + 0.5) / used);\n"
    "    vec2 cell = floor((origin + p) / 8.0);\n"
    "    float back = mod(cell.x + cell.y, 2.0) > 0.5 ? 170.0 : 255.0;\n"
    "    float a = floor(s.a * 255.0 + 0.5);\n"
    "    vec3 v = floor(s.bgr * 255.0 + 0.5);\n"
    "    gl_FragColor = vec4(floor((v * a + back * (255.0 - a)) / 255.0 + 0.002) / 255.0, 1.0);\n"
    "}\n";

static const char *const overlay_fragment =
    GLES_HEAD
    "uniform sampler2D source;\nuniform vec2 used, row;\nuniform float factor;\n"
    "void main() {\n"
    "    vec2 p = floor(vec2(gl_FragCoord.x, row.x + row.y * gl_FragCoord.y) / factor);\n"
    "    vec4 c = texture2D(source, (p + 0.5) / used);\n"
    "    if (c == vec4(0.0)) discard;\n"
    "    gl_FragColor = vec4(c.bgr, 1.0);\n"
    "}\n";

typedef struct {
    GLuint id;
    int w, h;
    uint32_t *shadow;
} Cached;

typedef struct {
    MiniglesWindow *window;
    struct wl_egl_window *egl_window;
    PresentTarget target;
    bool ready;
    int w, h;
    GLuint image, overlay, xmap, ymap, frame, color;
    Cached source, canvas;
    unsigned long xid;
} State;

static State onscreen, offscreen;

enum { WORKER_IDLE, WORKER_SUBMITTED, WORKER_DONE, WORKER_FAILED, WORKER_QUIT };

static struct {
    thrd_t thread;
    atomic_int state;
    int wake[2], done[2];
    bool running, outstanding;
    PresentTarget target;
    PresentFrame frame;
} worker;

static bool support;
static const AccelDmabuf *dmabuf;
static bool last_result;

void present_gles_use_dmabuf(const AccelDmabuf *module)
{
    dmabuf = module;
}

static bool setup(State *s)
{
    s->image = gles_program(vertex, image_fragment);
    s->overlay = gles_program(vertex, overlay_fragment);
    if (!s->image || !s->overlay)
        return false;
    GLuint ids[5];
    glGenTextures(5, ids);
    s->source = (Cached){ids[0], 0, 0, NULL};
    s->canvas = (Cached){ids[1], 0, 0, NULL};
    s->xmap = ids[2];
    s->ymap = ids[3];
    s->color = ids[4];
    glGenFramebuffers(1, &s->frame);
    return true;
}

static void release(State *s)
{
    if (s->ready && !s->window && minigles_context_current()) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        GLuint ids[5] = {s->source.id, s->canvas.id, s->xmap, s->ymap, s->color};
        glDeleteTextures(5, ids);
        glDeleteFramebuffers(1, &s->frame);
        glDeleteProgram(s->image);
        glDeleteProgram(s->overlay);
    }
    minigles_window_close(s->window);
#ifdef ATH_WAYLAND
    if (s->egl_window)
        wl_egl_window_destroy(s->egl_window);
#endif
    free(s->source.shadow);
    free(s->canvas.shadow);
    memset(s, 0, sizeof *s);
}

static bool current(State *s, const PresentTarget *t, int w, int h)
{
    if (s->ready && (t->platform != s->target.platform || t->window != s->target.window))
        release(s);
    if (!s->ready) {
        s->target = *t;
        s->w = w;
        s->h = h;
        if (t->platform == PRESENT_OFFSCREEN) {
            if (!minigles_context_current())
                return false;
        } else {
            void *native = NULL;
            unsigned platform = PLATFORM_X11;
            if (t->platform == PRESENT_WAYLAND) {
#ifdef ATH_WAYLAND
                s->egl_window = wl_egl_window_create((struct wl_surface *)t->window, w, h);
#endif
                native = s->egl_window;
                platform = PLATFORM_WAYLAND;
            } else {
                s->xid = (unsigned long)t->window;
                native = &s->xid;
            }
            MiniglesChoice choices[MINIGLES_CHOICES];
            minigles_choices(minigles_imagination("/sys/class/drm"), choices);
            s->window = native ? minigles_window_open(platform, t->display, native, t->visual,
                                                      platform == PLATFORM_WAYLAND ? choices : NULL)
                               : NULL;
            if (!s->window)
                return false;
        }
        s->ready = setup(s);
        return s->ready;
    }
    if (!(s->window ? minigles_window_current(s->window) : minigles_context_current()))
        return false;
#ifdef ATH_WAYLAND
    if (s->egl_window && (w != s->w || h != s->h))
        wl_egl_window_resize(s->egl_window, w, h, 0, 0);
#endif
    s->w = w;
    s->h = h;
    return true;
}

static bool upload(Cached *c, const Image *img, bool unchanged)
{
    size_t row = (size_t)img->w * sizeof *img->px;
    glBindTexture(GL_TEXTURE_2D, c->id);
    if (c->w != img->w || c->h != img->h) {
        uint32_t *shadow = realloc(c->shadow, row * (size_t)img->h);
        if (!shadow)
            return false;
        c->shadow = shadow;
        c->w = img->w;
        c->h = img->h;
        memcpy(shadow, img->px, row * (size_t)img->h);
        gles_texture(c->id, img->w, img->h, img->px);
        return true;
    }
    for (int y = 0; !unchanged && y < img->h; y++) {
        int first = y;
        while (y < img->h && memcmp(c->shadow + (size_t)y * (size_t)img->w,
                                    img->px + (size_t)y * (size_t)img->w, row))
            y++;
        if (y == first)
            continue;
        const uint32_t *from = img->px + (size_t)first * (size_t)img->w;
        memcpy(c->shadow + (size_t)first * (size_t)img->w, from, row * (size_t)(y - first));
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, first, img->w, y - first, GL_RGBA,
                        GL_UNSIGNED_BYTE, from);
    }
    return true;
}

static bool map_texture(GLuint id, const int *map, int n)
{
    uint32_t *texels = malloc((size_t)n * sizeof *texels);
    if (!texels)
        return false;
    for (int i = 0; i < n; i++)
        texels[i] = 0xff000000u | (uint32_t)map[i];
    gles_texture(id, n, 1, texels);
    free(texels);
    return true;
}

static void quad(void)
{
    static const float corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, corners);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void uniform(GLuint program, const char *name, float x, float y)
{
    glUniform2f(glGetUniformLocation(program, name), x, y);
}

static void rows(GLuint program, int height, bool down)
{
    uniform(program, "row", down ? 0.0f : (float)height, down ? 1.0f : -1.0f);
}

static bool draw_image(State *s, const PresentFrame *f, int height, bool down)
{
    Rect v = f->vis;
    glActiveTexture(GL_TEXTURE0);
    if (!upload(&s->source, f->source, f->unchanged))
        return false;
    glActiveTexture(GL_TEXTURE1);
    if (!map_texture(s->xmap, f->cols, v.w))
        return false;
    glActiveTexture(GL_TEXTURE2);
    if (!map_texture(s->ymap, f->rows, v.h))
        return false;
    glUseProgram(s->image);
    glUniform1i(glGetUniformLocation(s->image, "source"), 0);
    glUniform1i(glGetUniformLocation(s->image, "xmap"), 1);
    glUniform1i(glGetUniformLocation(s->image, "ymap"), 2);
    uniform(s->image, "view", (float)v.w, (float)v.h);
    uniform(s->image, "used", (float)f->source->w, (float)f->source->h);
    uniform(s->image, "origin", (float)f->origin_x, (float)f->origin_y);
    uniform(s->image, "corner", (float)v.x, (float)v.y);
    rows(s->image, height, down);
    glUniform1f(glGetUniformLocation(s->image, "factor"), (float)f->factor);
    glViewport(v.x * f->factor, down ? v.y * f->factor : height - (v.y + v.h) * f->factor,
               v.w * f->factor, v.h * f->factor);
    quad();
    return true;
}

static void capture(Image *into, int w, int h, bool down)
{
    uint32_t *pixels = malloc((size_t)w * (size_t)h * sizeof *pixels);
    if (!pixels)
        return;
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (int y = 0; y < h && y < into->h; y++)
        for (int x = 0; x < w && x < into->w; x++) {
            uint32_t c = pixels[(size_t)(down ? y : h - 1 - y) * (size_t)w + (size_t)x];
            into->px[(size_t)y * (size_t)into->w + (size_t)x] =
                (c & 0xff00ff00u) | (c & 255) << 16 | (c >> 16 & 255);
        }
    free(pixels);
}

static bool ready(State *s, const PresentTarget *target, const PresentFrame *f)
{
    int w = f->w * f->factor, h = f->h * f->factor;
    GLint limit = 0;
    if (w < 1 || h < 1 || !current(s, target, w, h))
        return false;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    if ((f->source && (f->source->w > limit || f->source->h > limit)) ||
        (f->overlay && (f->overlay->w > limit || f->overlay->h > limit)))
        return false;
    while (glGetError() != GL_NO_ERROR)
        ;
    return true;
}

static bool compose(State *s, const PresentFrame *f, bool down, float alpha)
{
    int w = f->w * f->factor, h = f->h * f->factor;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glDisable(GL_DITHER);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisableVertexAttribArray(1);
    glClearColor(0, 0, 0, alpha);
    glClear(GL_COLOR_BUFFER_BIT);
    if (f->source && f->vis.w > 0 && f->vis.h > 0 && !draw_image(s, f, h, down))
        return false;
    if (f->overlay) {
        glActiveTexture(GL_TEXTURE0);
        if (!upload(&s->canvas, f->overlay, false))
            return false;
        glUseProgram(s->overlay);
        glUniform1i(glGetUniformLocation(s->overlay, "source"), 0);
        uniform(s->overlay, "used", (float)f->overlay->w, (float)f->overlay->h);
        rows(s->overlay, h, down);
        glUniform1f(glGetUniformLocation(s->overlay, "factor"), (float)f->factor);
        glViewport(0, 0, w, h);
        quad();
    }
    glActiveTexture(GL_TEXTURE0);
    return glGetError() == GL_NO_ERROR;
}

static bool render(State *s, const PresentTarget *target, const PresentFrame *f)
{
    int w = f->w * f->factor, h = f->h * f->factor;
    if (!ready(s, target, f))
        return false;
    if (s->window) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    } else {
        glActiveTexture(GL_TEXTURE0);
        gles_texture(s->color, w, h, NULL);
        glBindFramebuffer(GL_FRAMEBUFFER, s->frame);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->color, 0);
    }
    if (!compose(s, f, false, 1))
        return false;
    if (f->capture)
        capture(f->capture, w, h, false);
    if (s->window)
        return minigles_window_swap(s->window);
    glFinish();
    return true;
}

static bool render_dmabuf(const PresentTarget *target, const PresentFrame *f)
{
    static const PresentTarget inside = {PRESENT_OFFSCREEN, NULL, 0, 0};
    int w = f->w * f->factor, h = f->h * f->factor;
    if (!ready(&offscreen, &inside, f) || !dmabuf->begin(target, w, h) ||
        !compose(&offscreen, f, true, 0))
        return false;
    if (f->capture)
        capture(f->capture, w, h, true);
    return dmabuf->end();
}

static void signal_pipe(int fd)
{
    while (write(fd, "", 1) < 0 && errno == EINTR)
        ;
}

static void sleep_on(int fd)
{
    char byte;
    while (read(fd, &byte, 1) < 0 && errno == EINTR)
        ;
}

static int work(void *unused)
{
    (void)unused;
    for (;;) {
        sleep_on(worker.wake[0]);
        if (atomic_load_explicit(&worker.state, memory_order_acquire) == WORKER_QUIT)
            break;
        bool ok = render(&onscreen, &worker.target, &worker.frame);
        atomic_store_explicit(&worker.state, ok ? WORKER_DONE : WORKER_FAILED,
                              memory_order_release);
        signal_pipe(worker.done[1]);
    }
    release(&onscreen);
    return 0;
}

static bool finish(void)
{
    if (worker.outstanding) {
        sleep_on(worker.done[0]);
        worker.outstanding = false;
    }
    return atomic_load_explicit(&worker.state, memory_order_acquire) != WORKER_FAILED;
}

static void submit(int next)
{
    atomic_store_explicit(&worker.state, next, memory_order_release);
    signal_pipe(worker.wake[1]);
}

static void close_pipes(void)
{
    close(worker.wake[0]);
    close(worker.wake[1]);
    close(worker.done[0]);
    close(worker.done[1]);
}

static bool start(void)
{
    if (worker.running)
        return true;
    memset(&worker, 0, sizeof worker);
    atomic_init(&worker.state, WORKER_IDLE);
    if (pipe(worker.wake) != 0)
        return false;
    if (pipe(worker.done) != 0) {
        close(worker.wake[0]);
        close(worker.wake[1]);
        return false;
    }
    if (thrd_create(&worker.thread, work, NULL) != thrd_success) {
        close_pipes();
        return false;
    }
    worker.running = true;
    return true;
}

void present_gles_prepare(int platform)
{
#ifdef ATH_WAYLAND
    support = platform == PRESENT_WAYLAND && !(dmabuf && dmabuf->linear()) && probe_wayland();
#else
    (void)platform;
#endif
}

bool present_gles_supports(int platform)
{
    return platform != PRESENT_WAYLAND || support || (dmabuf && dmabuf->available());
}

bool present_gles(const PresentTarget *target, const PresentFrame *f)
{
    if (target->platform == PRESENT_DMABUF ||
        (target->platform == PRESENT_WAYLAND && !worker.running && dmabuf && dmabuf->available())) {
        if (dmabuf && render_dmabuf(target, f))
            return last_result = true;
        if (target->platform == PRESENT_DMABUF)
            return last_result = false;
    }
    if (target->platform != PRESENT_WAYLAND) {
        State *s = target->platform == PRESENT_OFFSCREEN ? &offscreen : &onscreen;
        return last_result = render(s, target, f);
    }
    if (!support || !start())
        return last_result = false;
    finish();
    worker.target = *target;
    worker.frame = *f;
    bool first = !onscreen.ready;
    submit(WORKER_SUBMITTED);
    worker.outstanding = true;
    return first ? finish() : true;
}

bool present_gles_wait(void)
{
    return worker.running ? finish() : last_result;
}

void present_gles_stop(void)
{
    if (worker.running) {
        finish();
        submit(WORKER_QUIT);
        thrd_join(worker.thread, NULL);
        close_pipes();
        worker.running = false;
    }
    if (dmabuf)
        dmabuf->close();
    release(&onscreen);
    release(&offscreen);
}
