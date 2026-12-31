/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef MINIGLES_INTERNAL_H
#define MINIGLES_INTERNAL_H

#include "minigles.h"

typedef struct {
    const char *name;
    void *slot;
} MiniglesSymbol;

extern const MiniglesSymbol minigles_egl_symbols[];
extern const MiniglesSymbol minigles_gles2_symbols[];
#ifdef MINIGLES_GLES1
extern const MiniglesSymbol minigles_gles1_symbols[];
#endif

#endif
