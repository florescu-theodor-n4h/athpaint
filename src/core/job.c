/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "job.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define EXIT_CANCELLED 2

typedef struct {
    int (*init_check)(int *, char ***);
    void *(*chooser_new)(const char *, void *, int, const char *, ...);
    void (*set_name)(void *, const char *);
    int (*set_filename)(void *, const char *);
    void (*set_confirm)(void *, int);
    int (*dialog_run)(void *);
    char *(*get_filename)(void *);
    void (*gfree)(void *);
    void (*destroy)(void *);
    int (*pending)(void);
    int (*iteration)(void);
    void *(*print_new)(void);
    void (*print_pages)(void *, int);
    void (*print_unit)(void *, int);
    unsigned long (*connect)(void *, const char *, void (*)(void), void *, void *, int);
    int (*print_run)(void *, int, void *, void *);
    void *(*context_cairo)(void *);
    void *(*surface_new)(unsigned char *, int, int, int, int);
    void (*surface_destroy)(void *);
    void (*cairo_scale)(void *, double, double);
    void (*cairo_source)(void *, void *, double, double);
    void *(*cairo_get_source)(void *);
    void (*cairo_filter)(void *, int);
    void (*cairo_paint)(void *);
} Gtk;

static Gtk gtk;

static bool load_gtk(void)
{
    static int state;
    if (state)
        return state > 0;
    state = -1;
    if (getenv("ATHPAINT_NO_GTK"))
        return false;
    void *lib = dlopen("libgtk-3.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!lib)
        return false;
    const struct {
        void *slot;
        const char *name;
    } symbols[] = {
        {&gtk.init_check, "gtk_init_check"},
        {&gtk.chooser_new, "gtk_file_chooser_dialog_new"},
        {&gtk.set_name, "gtk_file_chooser_set_current_name"},
        {&gtk.set_filename, "gtk_file_chooser_set_filename"},
        {&gtk.set_confirm, "gtk_file_chooser_set_do_overwrite_confirmation"},
        {&gtk.dialog_run, "gtk_dialog_run"},
        {&gtk.get_filename, "gtk_file_chooser_get_filename"},
        {&gtk.gfree, "g_free"},
        {&gtk.destroy, "gtk_widget_destroy"},
        {&gtk.pending, "gtk_events_pending"},
        {&gtk.iteration, "gtk_main_iteration"},
        {&gtk.print_new, "gtk_print_operation_new"},
        {&gtk.print_pages, "gtk_print_operation_set_n_pages"},
        {&gtk.print_unit, "gtk_print_operation_set_unit"},
        {&gtk.connect, "g_signal_connect_data"},
        {&gtk.print_run, "gtk_print_operation_run"},
        {&gtk.context_cairo, "gtk_print_context_get_cairo_context"},
        {&gtk.surface_new, "cairo_image_surface_create_for_data"},
        {&gtk.surface_destroy, "cairo_surface_destroy"},
        {&gtk.cairo_scale, "cairo_scale"},
        {&gtk.cairo_source, "cairo_set_source_surface"},
        {&gtk.cairo_get_source, "cairo_get_source"},
        {&gtk.cairo_filter, "cairo_pattern_set_filter"},
        {&gtk.cairo_paint, "cairo_paint"},
    };
    for (size_t i = 0; i < sizeof symbols / sizeof symbols[0]; i++) {
        void *found = dlsym(lib, symbols[i].name);
        if (!found) {
            dlclose(lib);
            return false;
        }
        memcpy(symbols[i].slot, &found, sizeof found);
    }
    state = 1;
    return true;
}

bool job_gtk_available(void)
{
    return load_gtk();
}

static int start(Job *job, JobKind kind)
{
    if (job->kind != JOB_NONE)
        return -1;
    int fds[2];
    if (pipe(fds) != 0)
        return -1;
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        close(fds[0]);
        return fds[1];
    }
    close(fds[1]);
    fcntl(fds[0], F_SETFL, O_NONBLOCK);
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    *job = (Job){.kind = kind, .pid = (long)pid, .fd = fds[0]};
    return -2;
}

bool job_print_command(Job *job, const char *command, const char *file)
{
    char script[640];
    int n = snprintf(script, sizeof script, "%s \"$1\"; s=$?; rm -f \"$1\"; exit $s", command);
    if (n < 0 || (size_t)n >= sizeof script)
        return false;
    int out = start(job, JOB_COMMAND);
    if (out >= 0) {
        close(out);
        execl("/bin/sh", "sh", "-c", script, "athpaint-print", file, (char *)NULL);
        _exit(127);
    }
    return out == -2;
}

static void drain_events(void)
{
    while (gtk.pending())
        gtk.iteration();
}

static int choose_file(int out, bool save, const char *title, const char *current)
{
    if (!gtk.init_check(NULL, NULL))
        return 1;
    void *dialog = gtk.chooser_new(title, NULL, save ? 1 : 0, "_Cancel", -6,
                                   save ? "_Save" : "_Open", -3, (void *)NULL);
    if (!dialog)
        return 1;
    if (save)
        gtk.set_confirm(dialog, 1);
    if (current[0] == '/')
        gtk.set_filename(dialog, current);
    if (save) {
        const char *slash = strrchr(current, '/');
        gtk.set_name(dialog, slash ? slash + 1 : current);
    }
    int code = EXIT_CANCELLED;
    if (gtk.dialog_run(dialog) == -3) {
        char *path = gtk.get_filename(dialog);
        size_t len = path ? strlen(path) : 0;
        code = len && write(out, path, len) == (ssize_t)len ? 0 : 1;
        gtk.gfree(path);
    }
    gtk.destroy(dialog);
    drain_events();
    return code;
}

bool job_gtk_file(Job *job, bool save, const char *title, const char *current)
{
    if (!load_gtk())
        return false;
    int out = start(job, save ? JOB_GTK_SAVE : JOB_GTK_OPEN);
    if (out >= 0)
        _exit(choose_file(out, save, title, current));
    return out == -2;
}

typedef struct {
    const Image *img;
    double dpi;
} Page;

static void draw_page(void *operation, void *context, int number, void *data)
{
    (void)operation;
    (void)number;
    const Page *page = data;
    const Image *img = page->img;
    void *cr = gtk.context_cairo(context);
    void *surface = gtk.surface_new((unsigned char *)img->px, 0, img->w, img->h, img->w * 4);
    gtk.cairo_scale(cr, 72.0 / page->dpi, 72.0 / page->dpi);
    gtk.cairo_source(cr, surface, 0, 0);
    gtk.cairo_filter(gtk.cairo_get_source(cr), 3);
    gtk.cairo_paint(cr);
    gtk.surface_destroy(surface);
}

static int print_dialog(const Image *img, double dpi)
{
    if (!gtk.init_check(NULL, NULL))
        return 1;
    Page page = {img, dpi};
    void *operation = gtk.print_new();
    gtk.print_pages(operation, 1);
    gtk.print_unit(operation, 1);
    void (*handler)(void) = (void (*)(void))draw_page;
    gtk.connect(operation, "draw-page", handler, &page, NULL, 0);
    int result = gtk.print_run(operation, 0, NULL, NULL);
    drain_events();
    return result == 0 ? 1 : result == 2 ? EXIT_CANCELLED : 0;
}

static uint32_t on_white(uint32_t c)
{
    unsigned a = c >> 24;
    uint32_t out = 0xff000000u;
    for (int shift = 16; shift >= 0; shift -= 8)
        out |= (uint32_t)(((c >> shift & 255) * a + 255 * (255 - a)) / 255) << shift;
    return out;
}

bool job_gtk_print(Job *job, const Image *img, double dpi)
{
    if (!load_gtk() || dpi < 1)
        return false;
    int out = start(job, JOB_GTK_PRINT);
    if (out >= 0) {
        Image *opaque = img_clone(img);
        if (!opaque)
            _exit(1);
        for (size_t i = 0; i < (size_t)opaque->w * (size_t)opaque->h; i++)
            opaque->px[i] = on_white(opaque->px[i]);
        _exit(print_dialog(opaque, dpi));
    }
    return out == -2;
}

static void collect(Job *job)
{
    while (job->len + 1 < sizeof job->out) {
        ssize_t n = read(job->fd, job->out + job->len, sizeof job->out - 1 - job->len);
        if (n <= 0)
            break;
        job->len += (size_t)n;
    }
    job->out[job->len] = 0;
}

JobState job_poll(Job *job)
{
    if (job->kind == JOB_NONE)
        return JOB_RUNNING;
    collect(job);
    int status = 0;
    pid_t done = waitpid((pid_t)job->pid, &status, WNOHANG);
    if (done == 0 || (done < 0 && errno == EINTR))
        return JOB_RUNNING;
    collect(job);
    close(job->fd);
    if (done > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0)
        return JOB_OK;
    if (done > 0 && job->kind != JOB_COMMAND && WIFEXITED(status) &&
        WEXITSTATUS(status) == EXIT_CANCELLED)
        return JOB_CANCELLED;
    return JOB_FAILED;
}

void job_abort(Job *job)
{
    if (job->kind == JOB_NONE)
        return;
    if (job->kind != JOB_COMMAND) {
        kill((pid_t)job->pid, SIGTERM);
        waitpid((pid_t)job->pid, NULL, 0);
    }
    close(job->fd);
    job->kind = JOB_NONE;
}
