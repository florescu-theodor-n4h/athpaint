/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_GIF_H
#define ATH_GIF_H

#include "image.h"

#include <stddef.h>

#define GIF_MAX_FRAMES 256

bool gif_save(const char *path, const Image *const *frames, int nframes, int delay_cs, char *err,
              size_t errn);

#endif
