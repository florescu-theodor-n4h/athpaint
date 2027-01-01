/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "accel.h"
#include "help.h"
#include "shell.h"
#include "view.h"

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

static void zoom_bench(int frames)
{
    static const double zooms[] = {0.5, 1.25, 4, 16};
    App app;
    if (!app_init(&app, 2000, 1500))
        return;
    view_resize(&app, 1600, 1000);
    Image *out = img_new(1600, 1000, 0);
    char info[120] = "";
    for (int pass = 0; pass < 2; pass++) {
        if (pass && !accel_enable(info, sizeof info))
            break;
        for (int translucent = 0; translucent < 2; translucent++) {
            img_clear(app.image, translucent ? 0x80ff8800u : 0xff2266ccu);
            for (size_t i = 0; i < sizeof zooms / sizeof zooms[0]; i++) {
                app_zoom_to(&app, zooms[i], 800, 500);
                view_render(&app, out);
                double start = now();
                for (int f = 0; f < frames; f++)
                    view_render(&app, out);
                printf("zoom %-5g %-6s %-4s %.2f ms/frame\n", zooms[i],
                       translucent ? "alpha" : "opaque", pass ? "gles" : "cpu",
                       (now() - start) / frames);
            }
        }
    }
    accel_disable();
    img_free(out);
    app_free(&app);
}

int main(int argc, char **argv)
{
    int frames = argc > 1 ? atoi(argv[1]) : 200;
    zoom_bench(frames);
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
