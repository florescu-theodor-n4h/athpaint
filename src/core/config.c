/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char *const theme_names[THEME_COUNT] = {"classic", "ribbon"};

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
    char line[128];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (strncmp(line, "theme=", 6))
            continue;
        for (int i = 0; i < THEME_COUNT; i++)
            if (!strcmp(line + 6, theme_names[i]))
                app->theme = (Theme)i;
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
    bool ok = fprintf(f, "theme=%s\n", theme_names[app->theme]) > 0;
    return fclose(f) == 0 && ok;
}
