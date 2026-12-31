/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "help.h"
#include "shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static double frame_ms(Shell *s, Image *out, int frames, bool cursor)
{
    shell_render(s, out);
    double start = now();
    for (int i = 0; i < frames; i++) {
        int x = 300 + i % 400, y = 200 + i % 300;
        shell_pointer(s, PTR_MOVE, x, y, 0, 0);
        if (cursor)
            shell_cursor(s, x, y);
        shell_render(s, out);
    }
    return (now() - start) / frames;
}

int main(int argc, char **argv)
{
    int frames = argc > 1 ? atoi(argv[1]) : 200;
    App app;
    Shell s;
    if (!app_init(&app, 640, 480))
        return 1;
    shell_init(&s, &app, 1100, 760, true);
    Image *out = img_new(s.w, s.h, 0);
    printf("canvas  %.2f ms/frame\n", frame_ms(&s, out, frames, true));
    help_open_home(&app);
    printf("home    %.2f ms/frame\n", frame_ms(&s, out, frames, true));
    help_open_manual(&app, "Index.DD");
    printf("manual  %.2f ms/frame\n", frame_ms(&s, out, frames, true));
    img_free(out);
    shell_free(&s);
    app_free(&app);
    return 0;
}
