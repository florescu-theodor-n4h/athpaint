/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "minigles.h"

#include <EGL/egl.h>
#include <GLES2/gl2.h>

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PLATFORM_SURFACELESS 0x31DD
#define PROBE_MS 8000

static const char *const variables[2] = {"MESA_LOADER_DRIVER_OVERRIDE", "GALLIUM_DRIVER"};

static EGLDisplay display = EGL_NO_DISPLAY;
static EGLContext context = EGL_NO_CONTEXT;
static EGLSurface surface = EGL_NO_SURFACE;

bool minigles_imagination(const char *drm_class_dir)
{
    DIR *dir = opendir(drm_class_dir);
    if (!dir)
        return false;
    bool found = false;
    struct dirent *entry;
    while (!found && (entry = readdir(dir)) != NULL) {
        char path[512], target[512];
        if (strncmp(entry->d_name, "card", 4) && strncmp(entry->d_name, "renderD", 7))
            continue;
        if (snprintf(path, sizeof path, "%s/%s/device/driver", drm_class_dir, entry->d_name) >=
            (int)sizeof path)
            continue;
        ssize_t n = readlink(path, target, sizeof target - 1);
        if (n <= 0)
            continue;
        target[n] = 0;
        const char *name = strrchr(target, '/');
        name = name ? name + 1 : target;
        found = !strncmp(name, "pvr", 3) || !strncmp(name, "powervr", 7);
    }
    closedir(dir);
    return found;
}

int minigles_choices(bool imagination, MiniglesChoice out[MINIGLES_CHOICES])
{
    int n = 0;
    if (imagination)
        out[n++] = (MiniglesChoice){"es_drm", false};
    out[n++] = (MiniglesChoice){NULL, true};
    out[n++] = (MiniglesChoice){NULL, false};
    return n;
}

static bool start(void)
{
    typedef EGLDisplay (*PlatformDisplay)(EGLenum, void *, const void *);
    PlatformDisplay platform = NULL;
    __eglMustCastToProperFunctionPointerType raw = eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (raw)
        memcpy(&platform, &raw, sizeof platform);
    EGLDisplay found =
        platform ? platform(PLATFORM_SURFACELESS, (void *)EGL_DEFAULT_DISPLAY, NULL)
                 : EGL_NO_DISPLAY;
    if (found == EGL_NO_DISPLAY || !eglInitialize(found, NULL, NULL)) {
        found = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (found == EGL_NO_DISPLAY || !eglInitialize(found, NULL, NULL))
            return false;
    }
    display = found;
    const EGLint pbuffer[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE,
                              EGL_PBUFFER_BIT, EGL_NONE};
    const EGLint any[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE};
    const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    const EGLint size[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    EGLConfig config;
    EGLint count = 0;
    bool buffered = eglChooseConfig(display, pbuffer, &config, 1, &count) && count > 0;
    if (!buffered && !(eglChooseConfig(display, any, &config, 1, &count) && count > 0))
        return false;
    if (!eglBindAPI(EGL_OPENGL_ES_API))
        return false;
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
    if (context == EGL_NO_CONTEXT)
        return false;
    surface = buffered ? eglCreatePbufferSurface(display, config, size) : EGL_NO_SURFACE;
    return eglMakeCurrent(display, surface, surface, context) == EGL_TRUE;
}

static bool works(void)
{
    if (!start())
        return false;
    GLuint texture = 0, frame = 0;
    unsigned char pixel[4] = {0};
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &frame);
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glClearColor(0.0f, 1.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    glDeleteFramebuffers(1, &frame);
    glDeleteTextures(1, &texture);
    return pixel[1] == 255 && pixel[0] == 0;
}

static void apply(const MiniglesChoice *choice)
{
    if (choice->keep_environment)
        return;
    for (int i = 0; i < 2; i++) {
        if (choice->driver)
            setenv(variables[i], choice->driver, 1);
        else
            unsetenv(variables[i]);
    }
}

static bool probe(const MiniglesChoice *choice)
{
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0)
        return false;
    if (pid == 0) {
        apply(choice);
        _exit(works() ? 0 : 1);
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

bool minigles_context_current(void)
{
    return context != EGL_NO_CONTEXT && eglMakeCurrent(display, surface, surface, context);
}

void minigles_context_destroy(void)
{
    if (display == EGL_NO_DISPLAY)
        return;
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (surface != EGL_NO_SURFACE)
        eglDestroySurface(display, surface);
    if (context != EGL_NO_CONTEXT)
        eglDestroyContext(display, context);
    eglTerminate(display);
    display = EGL_NO_DISPLAY;
    context = EGL_NO_CONTEXT;
    surface = EGL_NO_SURFACE;
}

bool minigles_context_create(char *info, size_t n)
{
    if (minigles_context_current())
        return true;
    if (!minigles_load()) {
        snprintf(info, n, "%s", minigles_error());
        return false;
    }
    char *saved[2];
    for (int i = 0; i < 2; i++) {
        const char *value = getenv(variables[i]);
        saved[i] = value ? strdup(value) : NULL;
    }
    MiniglesChoice choices[MINIGLES_CHOICES];
    int count = minigles_choices(minigles_imagination("/sys/class/drm"), choices);
    bool ok = false;
    for (int i = 0; !ok && i < count; i++) {
        for (int v = 0; v < 2; v++)
            if (saved[v])
                setenv(variables[v], saved[v], 1);
            else
                unsetenv(variables[v]);
        if (!probe(&choices[i]))
            continue;
        apply(&choices[i]);
        ok = start();
        if (ok)
            snprintf(info, n, "%s", (const char *)glGetString(GL_RENDERER));
        else
            minigles_context_destroy();
    }
    for (int i = 0; i < 2; i++) {
        if (saved[i])
            setenv(variables[i], saved[i], 1);
        else
            unsetenv(variables[i]);
        free(saved[i]);
    }
    if (!ok)
        snprintf(info, n, "no usable OpenGL ES 2 driver");
    return ok;
}
