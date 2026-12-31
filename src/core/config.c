/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "config.h"
#include "accel.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char *const theme_names[THEME_COUNT] = {"classic", "ribbon"};
static const char *const scale_names[SCALE_MAX + 1] = {"auto", "1", "2", "3"};

static bool default_path(char *out, size_t n)
{
    const char *base = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    int len = -1;
    if (base && base[0] == '/')
        len = snprintf(out, n, "%s/athpaint/settings", base);
    else if (home && home[0])
        len = snprintf(out, n, "%s/.config/athpaint/settings", home);
    return len > 0 && (size_t)len < n;
}

static void make_parents(const char *path)
{
    char dir[sizeof ((App *)0)->config_path];
    snprintf(dir, sizeof dir, "%s", path);
    for (char *p = strchr(dir + 1, '/'); p; p = strchr(p + 1, '/')) {
        *p = 0;
        mkdir(dir, 0700);
        *p = '/';
    }
}

void config_load(App *app)
{
    if (!default_path(app->config_path, sizeof app->config_path)) {
        app->config_path[0] = 0;
        return;
    }
    FILE *f = fopen(app->config_path, "r");
    if (!f)
        return;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "theme=", 6)) {
            for (int i = 0; i < THEME_COUNT; i++)
                if (!strcmp(line + 6, theme_names[i]))
                    app->theme = (Theme)i;
        } else if (!strncmp(line, "print_command=", 14) && line[14]) {
            snprintf(app->print_command, sizeof app->print_command, "%.255s", line + 14);
        } else if (!strcmp(line, "gtk_dialogs=1")) {
            app->gtk_dialogs = true;
        } else if (!strcmp(line, "accel=1")) {
            char info[120];
            app->accel = accel_enable(info, sizeof info);
        } else if (!strncmp(line, "colors=", 7)) {
            for (char *p = line + 7; *p;) {
                char *end;
                unsigned long value = strtoul(p, &end, 16);
                if (end == p)
                    break;
                app_add_color(app, (uint32_t)value);
                p = *end == ',' ? end + 1 : end;
            }
        } else if (!strncmp(line, "scale=", 6)) {
            for (int i = 0; i <= SCALE_MAX; i++)
                if (!strcmp(line + 6, scale_names[i]))
                    app->ui_scale = i;
        }
    }
    fclose(f);
}

bool config_save(const App *app)
{
    if (!app->config_path[0])
        return true;
    make_parents(app->config_path);
    FILE *f = fopen(app->config_path, "w");
    if (!f)
        return false;
    bool ok = fprintf(f, "theme=%s\nprint_command=%s\ngtk_dialogs=%d\nscale=%s\naccel=%d\n",
                      theme_names[app->theme], app->print_command, app->gtk_dialogs,
                      scale_names[app->ui_scale], app->accel) > 0;
    ok = ok && fputs("colors=", f) >= 0;
    for (int i = 0; ok && i < app->ncustom; i++)
        ok = fprintf(f, "%s%08lx", i ? "," : "", (unsigned long)app->custom[i]) > 0;
    ok = ok && fputc('\n', f) != EOF;
    return fclose(f) == 0 && ok;
}
