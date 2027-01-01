/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "script.h"

#include <stdio.h>

static bool missing(App *app)
{
    snprintf(app->message, sizeof app->message, "%s", _("Lua is not built in"));
    return false;
}

int script_builtin_count(void)
{
    return 0;
}

const char *script_builtin_name(int i)
{
    (void)i;
    return "";
}

bool script_run(App *app, const char *source, const char *chunk)
{
    (void)source;
    (void)chunk;
    return missing(app);
}

bool script_run_builtin(App *app, int i)
{
    (void)i;
    return missing(app);
}

bool script_run_file(App *app, const char *path)
{
    (void)path;
    return missing(app);
}
