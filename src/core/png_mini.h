/* SPDX-FileCopyrightText: 2026 Florescu Theodor-Adrian and contributors */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef ATH_PNG_MINI_H
#define ATH_PNG_MINI_H

#include "image.h"

#include <stddef.h>

Image *png_mini_decode(const unsigned char *data, size_t len);
bool png_mini_encode(const Image *img, unsigned char **out, size_t *len);

#endif
