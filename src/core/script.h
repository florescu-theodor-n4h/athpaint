/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_SCRIPT_H
#define ATH_SCRIPT_H

#include "app.h"

typedef struct {
    const char *name;
    const char *source;
} Builtin;

int script_builtin_count(void);
const char *script_builtin_name(int i);
bool script_run(App *app, const char *source, const char *chunk);
bool script_run_builtin(App *app, int i);
bool script_run_file(App *app, const char *path);

#endif
