/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef MINIGLES_H
#define MINIGLES_H

#include <stdbool.h>
#include <stddef.h>

#define MINIGLES_CHOICES 3

typedef struct {
    const char *driver;
    bool keep_environment;
} MiniglesChoice;

bool minigles_load(void);
const char *minigles_error(void);
bool minigles_has(const char *symbol);

bool minigles_imagination(const char *drm_class_dir);
int minigles_choices(bool imagination, MiniglesChoice out[MINIGLES_CHOICES]);

bool minigles_context_create(char *info, size_t n);
bool minigles_context_current(void);
void minigles_context_destroy(void);

#endif
